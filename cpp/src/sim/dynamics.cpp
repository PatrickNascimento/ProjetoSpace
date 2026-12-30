// dynamics.cpp — componente do ProjetoSpace (extraído de sim.cpp)
#include "../sim.h"
#include "sim_internal.h"

double clampd(double x, double a, double b) { return std::min(b, std::max(a, x)); }
double wrapPi(double a) { return std::fmod(std::fmod(a + PI, 2 * PI) + 2 * PI, 2 * PI) - PI; }
double mod2pi(double a) { return std::fmod(std::fmod(a, 2 * PI) + 2 * PI, 2 * PI); }

// ---------- vetores relativos ----------
Vec3 _r, _v;
const Vec3& relTo_r(int id) { _r.copy(st.pos).sub(BP[id]); _v.copy(st.vel).sub(BV[id]); return _r; }
const Vec3& relTo_v(int id) { return _v; }
void relTo(int id, Vec3& r, Vec3& v) { r.copy(st.pos).sub(BP[id]); v.copy(st.vel).sub(BV[id]); }
Vec3 surfVel(int id, const Vec3& rel) {
    const double w = BODIES[id].rot;
    return Vec3(-w * rel.z, 0, w * rel.x);
}
int findPrimary() {
    int best = 0; double bestSoi = HUGE_VAL;
    for (int i = 1; i < 10; i++) {
        const Body& b = BODIES[i];
        if (b.soi < bestSoi && st.pos.dist(BP[i]) < b.soi) { best = i; bestSoi = b.soi; }
    }
    return best;
}

// ---------- elementos orbitais ----------
Orb orbElems(const Vec3& r, const Vec3& v, double mu) {
    Orb el;
    const double rm = r.len(), vm = v.len();
    const double en = vm * vm / 2 - mu / rm;
    const double rDotV = r.dot(v);
    const double k1 = vm * vm - mu / rm;
    const Vec3 ev((k1 * r.x - rDotV * v.x) / mu,
                  (k1 * r.y - rDotV * v.y) / mu,
                  (k1 * r.z - rDotV * v.z) / mu);
    const double e = ev.len();
    el.en = en; el.rm = rm; el.vm = vm; el.rDotV = rDotV; el.e = e;
    if (en >= 0) { el.bound = false; return el; }
    const double a = -mu / (2 * en);
    const double rp = a * (1 - e), ra = a * (1 + e);
    const double n = std::sqrt(mu / (a * a * a));
    double nu = e > 1e-6 ? std::acos(clampd(ev.dot(r) / (e * rm), -1, 1)) : 0;
    if (rDotV < 0) nu = 2 * PI - nu;
    double M = 0;
    if (e < 1) {
        const double E = 2 * std::atan(std::sqrt((1 - e) / (1 + e)) * std::tan(nu / 2));
        M = mod2pi(E - e * std::sin(E));
    }
    el.bound = true; el.a = a; el.e = e; el.rp = rp; el.ra = ra; el.n = n; el.nu = nu; el.M = M;
    return el;
}
double meanAnom(double nu, double e) {
    const double E = 2 * std::atan(std::sqrt((1 - e) / (1 + e)) * std::tan(nu / 2));
    return mod2pi(E - e * std::sin(E));
}
double timeToRadius(const Orb& el, double rT, bool& ok) {
    ok = false;
    if (!el.bound || el.e >= 1 || rT < el.rp || rT > el.ra) return 0;
    const double p = el.a * (1 - el.e * el.e);
    const double c = clampd((p / rT - 1) / el.e, -1, 1);
    const double nuOut = std::acos(c), nuIn = 2 * PI - nuOut;
    const double t1 = mod2pi(meanAnom(nuOut, el.e) - el.M) / el.n;
    const double t2 = mod2pi(meanAnom(nuIn, el.e) - el.M) / el.n;
    ok = true;
    return std::min(t1, t2);
}

// ---------- física ----------
void physStep(double h) {
    // efemérides na MESMA época da posição da nave (ver comentário no JS)
    ephem(st.clock);
    Vec3& p = st.pos; Vec3& v = st.vel;
    double ax = 0, az = 0;
    for (int i = 0; i < 10; i++) {
        const double dx = p.x - BP[i].x, dz = p.z - BP[i].z;
        const double d2 = dx * dx + dz * dz, d = std::sqrt(d2);
        const double a = -BODIES[i].mu / (d2 * d);
        ax += a * dx; az += a * dz;
    }
    // gravidade dos faróis de dobra — estrelas/planetas anões fixos com GM real;
    // a nave pode ser capturada e orbitar Proxima, Sirius etc. (guarda de 2 al
    // por desempenho: além disso o termo é desprezível). Dentro da bolha
    // (warpV>0.5) o termo não se acumula — no interior da métrica o espaço é
    // plano e sem ele a nave ganhava velocidade de queda que a estilingava
    // para fora do sistema ao desengatar perto da estrela
    for (int i = 0; i < N_WARP_DESTS && st.warpV < 0.5; i++) {
        const WarpDest& wd = WARP_DESTS[i];
        if (wd.bodyId >= 0 || wd.mu <= 0) continue;
        const double dx = p.x - std::cos(wd.ang) * wd.dist, dz = p.z - std::sin(wd.ang) * wd.dist;
        const double d2 = dx * dx + dz * dz;
        if (d2 > 9e32) continue;
        const double d = std::sqrt(d2);
        const double a = -wd.mu / (d2 * d);
        ax += a * dx; az += a * dz;
    }
    st._gx = ax; st._gz = az;
    // tempo próprio da nave: dτ/dt = √(1−r_s/d)·√(1−v²/c²) — gravitacional
    // do primário local (r_s = 2μ/c²) × cinemática. Dentro da bolha de dobra
    // (warpV ≥ 0,5) o interior da métrica é plano → τ = t, sem dilatação.
    if (st.warpV < 0.5) {
        double rs = 0, d = 1e30;
        if (st.primBcn >= 0) {
            const WarpDest& wd = WARP_DESTS[st.primBcn];
            rs = 2.0 * wd.mu / (C_LIGHT * C_LIGHT);
            d = st.pos.dist(warpDestPosI(st.primBcn));
        } else {
            const Body& pb = BODIES[st.primaryId];
            rs = 2.0 * pb.mu / (C_LIGHT * C_LIGHT);
            d = st.pos.dist(BP[st.primaryId]);
        }
        const double grav = std::sqrt(std::max(0.0, 1.0 - rs / std::max(d, 1.0)));
        const double kin = std::sqrt(std::max(0.0, 1.0 -
            std::min(0.9999, st.vel.lenSq() / (C_LIGHT * C_LIGHT))));
        st.clockShip += h * grav * kin;
    } else {
        st.clockShip += h;
    }
    // arrasto atmosférico (corpo primário com atmosfera)
    const Body& prim = BODIES[st.primaryId];
    st._drag = 0; st._thr = 0;
    if (prim.rho0) {
        Vec3 relR, relV; relTo(st.primaryId, relR, relV);
        const double alt = relR.len() - prim.r;
        st._altDrag = alt;
        if (alt < 250e3 && alt > -1e3) {
            const double rho = prim.rho0 * std::exp(-std::max(0.0, alt) / prim.H);
            const Vec3 vs = surfVel(st.primaryId, relR);
            const double vAx = relV.x - vs.x, vAz = relV.z - vs.z;
            const double vAm = std::hypot(vAx, vAz);
            const double dA = -0.5 * rho * vAm * CDA_M;
            ax += dA * vAx; az += dA * vAz;
            st._drag = std::abs(dA * vAm);
        }
    }
    if (st.thrCmd > 0 && st.fuel > 0) {
        const double aT = st.fMax * st.thrCmd / st.mass;
        st._thr = aT;
        ax += aT * st.thrustDir.x;
        az += aT * st.thrustDir.z;
        const double dm = st.fMax * st.thrCmd / VE * h;
        st.fuel = std::max(0.0, st.fuel - dm);
        st.mass -= dm;
        if (st._corrRem > 0) st._corrRem = std::max(0.0, st._corrRem - aT * h);
    }
    v.x += ax * h; v.z += az * h;
    p.x += v.x * h; p.z += v.z * h;
    st._ax = ax; st._az = az;
    st.clock += h;
}

static double maxStepBase() {
    if (st.thrCmd > 0) return 0.5;
    const Body& prim = BODIES[st.primaryId];
    if (st.primaryId != 0) {
        const double d = st.pos.dist(BP[st.primaryId]);
        if (d < prim.soi) {
            const double alt = d - prim.r;
            if (alt < 2e7) return 3;
            if (alt < 1e8) return 10;
            return 30;
        }
    }
    // perto de um farol: passos curtos conforme a altitude sobre a fotosfera —
    // passos de 200 s a ~200 mil km/s de queda li o poço inteiro de uma vez
    if (st.primBcn >= 0) {
        const WarpDest& pd = WARP_DESTS[st.primBcn];
        const double pdist = st.pos.dist(warpDestPosI(st.primBcn));
        if (pd.horiz > 0) {
            // perto do horizonte a nave pode estar a ~0,2 c — passos de milisseg.
            const double alt = pdist - pd.horiz;
            if (alt < pd.horiz * 5) return 0.002;
            if (alt < pd.horiz * 30) return 0.02;
            if (alt < pd.horiz * 200) return 0.2;
            if (alt < pd.horiz * 2e3) return 2;
            if (alt < 2e7) return 5;
            if (alt < 1e9) return 30;
            if (alt < 1e10) return 60;
        }
        const double alt = pdist - pd.rVis;
        if (alt < 2e7) return 3;
        if (alt < 1e8) return 10;
        if (alt < 1e9) return 30;
        if (alt < 1e10) return 60;
    }
    return 200;
}

double maxStep() {
    double h = maxStepBase();
    // perto de um buraco negro o passo não pode exceder ~1% do tempo
    // dinâmico local √(r³/μ) — a 50 mil km a órbita dura ~1 s e um
    // passo de 2 s a destruía numericamente (a nave escapava do poço)
    if (st.primBcn >= 0 && WARP_DESTS[st.primBcn].horiz > 0) {
        const double pdist = st.pos.dist(warpDestPosI(st.primBcn));
        h = std::min(h, 0.01 * std::sqrt(pdist * pdist * pdist / WARP_DESTS[st.primBcn].mu));
    }
    return h;
}

// menor distância do ponto (cx,cz) ao segmento [ax,az]→[bx,bz] — detecta
// travessia de fotosfera mesmo quando o passo salta por cima do corpo
double segMinDist(double ax, double az, double bx, double bz, double cx, double cz) {
    const double dx = bx - ax, dz = bz - az;
    const double L2 = dx * dx + dz * dz;
    const double t = L2 > 0 ? clampd(((cx - ax) * dx + (cz - az) * dz) / L2, 0, 1) : 0;
    return std::hypot(ax + t * dx - cx, az + t * dz - cz);
}
// idem em 3D — o horizonte de um buraco negro (~97 km) é pequeno demais para a
// projeção 2D na eclíptica: passar acima/abaixo dele não pode matar
double segMinDist3(double ax, double ay, double az, double bx, double by, double bz,
                          double cx, double cy, double cz) {
    const double dx = bx - ax, dy = by - ay, dz = bz - az;
    const double L2 = dx * dx + dy * dy + dz * dz;
    const double t = L2 > 0 ? clampd(((cx - ax) * dx + (cy - ay) * dy + (cz - az) * dz) / L2, 0, 1) : 0;
    const double qx = ax + t * dx - cx, qy = ay + t * dy - cy, qz = az + t * dz - cz;
    return std::sqrt(qx * qx + qy * qy + qz * qz);
}

// ---------- buraco negro (Gaia BH3) ----------
// disco de acreção residual inclinado ~22° em relação à eclíptica — o visual
// (gfx.cpp) usa a mesma normal; atravessar a camada fina de plasma incinera
static const Vec3 BH_DISK_N(0, 0.927, 0.375);          // normal do disco
bool bhDiskHit(double rx, double ry, double rz, double rVis, double horiz) {
    const double h = rx * BH_DISK_N.x + ry * BH_DISK_N.y + rz * BH_DISK_N.z;
    const double r2 = rx * rx + ry * ry + rz * rz;
    const double rho = std::sqrt(std::max(0.0, r2 - h * h));
    return std::fabs(h) < rVis * 0.03 && rho > horiz * 2.5 && rho < rVis * 1.05;
}
// o segmento [a→b] relativo ao centro do BH cruzou o plano dentro do anel?
bool bhDiskSegHit(double ax, double ay, double az, double bx, double by, double bz,
                         double rVis, double horiz) {
    const double ha = ax * BH_DISK_N.x + ay * BH_DISK_N.y + az * BH_DISK_N.z;
    const double hb = bx * BH_DISK_N.x + by * BH_DISK_N.y + bz * BH_DISK_N.z;
    if (ha * hb > 0) return false;
    const double t = ha / (ha - hb);
    const double qx = ax + t * (bx - ax), qy = ay + t * (by - ay), qz = az + t * (bz - az);
    const double rho = std::sqrt(std::max(0.0, qx * qx + qy * qy + qz * qz - 1e-9));
    return rho > horiz * 2.5 && rho < rVis * 1.05;
}

double advance(double sim) {
    double left = sim;
    // teto de sub-passos por frame: perto de um buraco negro o maxStep cai a
    // milissegundos e o timewarp alto pediria ~10⁵ integrações por quadro —
    // melhor o relógio atrasar que o frame travar (o chamador para no
    // 'used < chunk' e tenta de novo no próximo frame)
    int iter = 0;
    while (left > 1e-9 && iter++ < 4000) {
        const double h = std::min(maxStep(), left);
        const double ppx = st.pos.x, ppz = st.pos.z;
        const double ppy = st.pos.y;
        physStep(h);
        left -= h;
        if (simHook) simHook(h);
        if (findPrimary() != st.primaryId) break;
        // túnel: o segmento do passo atravessou uma fotosfera — a amostragem de
        // extremo perdia contatos a velocidade relativista perto de estrelas
        if (st.warpV < 0.5 && !st.over) {
            for (int i = 0; i < N_WARP_DESTS; i++) {
                const WarpDest& wd = WARP_DESTS[i];
                if (wd.bodyId >= 0 || wd.rVis <= 0 || wd.mu <= 1e18) continue;
                const double bx = std::cos(wd.ang) * wd.dist, bz = std::sin(wd.ang) * wd.dist;
                if (wd.horiz > 0) {
                    // buraco negro: cruzar o horizonte de eventos engole a nave;
                    // atravessar o disco de acreção incinera antes disso
                    if (segMinDist3(ppx, ppy, ppz, st.pos.x, st.pos.y, st.pos.z, bx, 0, bz) <= wd.horiz) {
                        endMission("ENGOLIDA", std::string("A nave cruzou o horizonte de eventos de ") + wd.nome +
                            " — nem a luz escapa de volta.", "bad");
                        break;
                    }
                    if (bhDiskSegHit(ppx - bx, ppy, ppz - bz, st.pos.x - bx, st.pos.y, st.pos.z - bz,
                                     wd.rVis, wd.horiz)) {
                        endMission("INCINERADA", std::string("A nave atravessou o disco de acreção de ") + wd.nome + ".", "bad");
                        break;
                    }
                    continue;
                }
                if (segMinDist(ppx, ppz, st.pos.x, st.pos.z, bx, bz) <= wd.rVis) {
                    endMission("INCINERADA", std::string("A nave mergulhou na fotosfera de ") + wd.nome + ".", "bad");
                    break;
                }
            }
            if (!st.over && segMinDist(ppx, ppz, st.pos.x, st.pos.z, 0, 0) <= BODIES[0].r)
                endMission("INCINERADA", "A nave mergulhou na fotosfera do Sol.", "bad");
        }
        if (st.over) break;
        if (st.pos.lenSq() < BODIES[0].r * BODIES[0].r * 1.05) break;
        bool contact = false;
        for (int i = 1; i < 10; i++) {
            const Body& b = BODIES[i];
            if (b.parent < 0 || !b.solid) continue;
            if (st.pos.dist(BP[i]) <= b.r + 3) { contact = true; break; }
        }
        if (contact) break;
    }
    return sim - left;
}

// ---------- piloto automático ----------
Vec3 _up, _tmp, _look, _aimV, _perpV, _east, _fut, _pv1, _pv2;
double gClosing = 0;

// Δv p/ interceptar (mesma lógica do JS)
Vec3 interceptDv(int tid) {
    const Body& tb = BODIES[tid];
    const double dT = st.pos.dist(BP[tid]);
    gClosing = _up.copy(st.vel).sub(BV[tid]).len();
    const double tGo = clampd(dT / std::max(200.0, gClosing), 30, 300 * 86400);
    bodyPosAt(tid, st.clock + tGo, _fut);
    const double peri = tb.r + (tb.landAlt ? tb.landAlt : 100e3);
    _aimV.copy(_fut).sub(st.pos).norm();
    _perpV.set(-_aimV.z, 0, _aimV.x);
    _aimV.copy(st.pos).sub(_fut);
    _fut.addScaled(_perpV, (_perpV.dot(_aimV) >= 0 ? 1 : -1) * peri);
    return _fut.sub(st.pos).mul(1 / tGo).sub(st.vel);
}

