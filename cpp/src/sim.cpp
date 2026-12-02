// sim.cpp — port fiel do núcleo de simulação de js/main.js
#include "sim.h"
#include <cstdio>

// ---------- corpos do sistema ----------
// a = semi-eixo (m), T = período (s), r = raio (m) — mesmos valores do JS
Body BODIES[10] = {
    // id       nome       mu              r          a            T                    om par rot         ang0 solid giant color     rho0  H      atmo                                              eva     evaWhy                                          temp           soi landAlt
    { "sun",     "Sol",      MU_SUN,          6.957e8,   0,          1,                   0,-1, 0,          0,   false,false, 0xffc95e, 0,    0,     "Plasma — H ~73%, He ~25%",                       "no",   "radiação extrema e ~5.500 °C",               "5.505 °C",    0, 0 },
    { "mercury", "Mercúrio", 2.2032e13,       2.4397e6,  5.791e10,   87.969 * 86400,      0,-1, 1.240e-6,   0.7, true, false, 0x8f8a84, 0,    0,     "Exosfera ínfima — O, Na, H (traços)",            "suit", "vácuo — traje obrigatório",                "−173 a 427 °C",0, 150e3 },
    { "venus",   "Vênus",    3.24859e14,      6.0518e6,  1.0821e11,  224.701 * 86400,     0,-1, -4.05e-7,   2.1, true, false, 0xd9b98a, 65,   15900, "96,5% CO₂ · 3,5% N₂ · pressão 92 atm",         "no",   "465 °C e 92 atm destroem o traje",         "465 °C",      0, 320e3 },
    { "earth",   "Terra",    3.986004418e14,  6.371e6,   1.496e11,   365.256 * 86400,     0,-1, 7.2921159e-5,0,   true, false, 0x2a6bd4, 1.225,8500,  "78% N₂ · 21% O₂ · 1% Ar — respirável",        "free", "atmosfera respirável",                     "15 °C",       0, 300e3 },
    { "mars",    "Marte",    4.2828e13,       3.3895e6,  2.2794e11,  686.980 * 86400,     0,-1, 7.088e-5,   4.0, true, false, 0xc1562e, 0.020,11100, "95% CO₂ · 2,7% N₂ · 1,6% Ar · 0,006 atm",     "suit", "vácuo frio — traje obrigatório",         "−63 °C",      0, 250e3 },
    { "jupiter", "Júpiter",  1.26686e17,      6.9911e7,  7.7848e11,  4332.59 * 86400,     0,-1, 1.76e-4,    5.3, false,true,  0xc9a87c, 0,    0,     "90% H₂ · 10% He — sem superfície",             "no",   "gigante gasoso — sem superfície",          "−110 °C",     0, 0 },
    { "saturn",  "Saturno",  3.7931e16,       5.8232e7,  1.4267e12,  10759.2 * 86400,     0,-1, 1.63e-4,    1.2, false,true,  0xd8c191, 0,    0,     "96% H₂ · 3% He — sem superfície",             "no",   "gigante gasoso — sem superfície",          "−140 °C",     0, 0 },
    { "uranus",  "Urano",    5.7939e15,       2.5362e7,  2.8707e12,  30688.5 * 86400,     0,-1, -1.01e-4,   3.6, false,true,  0x9fd8dd, 0,    0,     "83% H₂ · 15% He · 2% CH₄ — sem superfície",  "no",   "gigante gasoso — sem superfície",          "−195 °C",     0, 0 },
    { "neptune", "Netuno",   6.8365e15,       2.4622e7,  4.4984e12,  60182.0 * 86400,     0,-1, 1.08e-4,    5.9, false,true,  0x3f66d4, 0,    0,     "80% H₂ · 19% He · 1% CH₄ — sem superfície",  "no",   "gigante gasoso — sem superfície",          "−200 °C",     0, 0 },
    { "moon",    "Lua",      4.9048695e12,    1.7374e6,  3.844e8,    27.321661 * 86400,   0, 3, 2.66e-6,    1.2, true, false, 0x9a9a9a, 0,    0,     "Sem atmosfera",                               "suit", "vácuo — traje obrigatório",                "−20 a 120 °C",0, 200e3 },
};
const char* ORDER[10] = { "sun", "mercury", "venus", "earth", "mars", "jupiter", "saturn", "uranus", "neptune", "moon" };
static const int PAR[10] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 3 };   // índice do parente

int bodyIdx(const char* id) {
    for (int i = 0; i < 10; i++) if (!strcmp(BODIES[i].id, id)) return i;
    return -1;
}
int bodyIdxStr(const std::string& s) { return bodyIdx(s.c_str()); }

static void initBodies() {
    static bool done = false;
    if (done) return; done = true;
    for (int i = 0; i < 10; i++) {
        Body& b = BODIES[i];
        b.parent = PAR[i];
        b.soi = b.parent >= 0 ? b.a * std::pow(b.mu / BODIES[b.parent].mu, 0.4) : HUGE_VAL;
        b.omega = 2 * PI / b.T;
    }
}

// ---------- efemérides analíticas ----------
Vec3 BP[10], BV[10];
// baricentro Terra–Lua (comentário físico no JS)
static const double K_EM = 4.9048695e12 / (3.986004418e14 + 4.9048695e12);
void ephem(double t) {
    initBodies();
    for (int i = 0; i < 10; i++) {
        const Body& b = BODIES[i];
        if (b.parent < 0) { BP[i].set(0, 0, 0); BV[i].set(0, 0, 0); continue; }
        const double an = b.ang0 + b.omega * t;
        const double px = std::cos(an) * b.a, pz = std::sin(an) * b.a;
        const double vx = -std::sin(an) * b.a * b.omega, vz = std::cos(an) * b.a * b.omega;
        const Vec3& pp = BP[b.parent]; const Vec3& pv = BV[b.parent];
        BP[i].set(pp.x + px, 0, pp.z + pz);
        BV[i].set(pv.x + vx, 0, pv.z + vz);
    }
    // desloca Terra e Lua juntas — baricentro na órbita circular
    const double ox = BP[9].x - BP[3].x, oz = BP[9].z - BP[3].z;
    const double ovx = BV[9].x - BV[3].x, ovz = BV[9].z - BV[3].z;
    BP[3].x -= K_EM * ox; BP[3].z -= K_EM * oz;
    BV[3].x -= K_EM * ovx; BV[3].z -= K_EM * ovz;
    BP[9].x -= K_EM * ox; BP[9].z -= K_EM * oz;
    BV[9].x -= K_EM * ovx; BV[9].z -= K_EM * ovz;
}
void bodyPosAt(int id, double t, Vec3& out) {
    const Body& b = BODIES[id];
    out.set(0, 0, 0);
    if (b.parent < 0) return;
    bodyPosAt(b.parent, t, out);
    const double an = b.ang0 + b.omega * t;
    out.x += std::cos(an) * b.a;
    out.z += std::sin(an) * b.a;
    if (id == 3) {   // mesma correção baricêntrica de ephem()
        const double man = BODIES[9].ang0 + BODIES[9].omega * t;
        out.x -= K_EM * std::cos(man) * BODIES[9].a;
        out.z -= K_EM * std::sin(man) * BODIES[9].a;
    }
}

// ---------- estado ----------
St st;
std::vector<Toast> gToasts;
std::function<void(const std::string&, const char*)> onToast;
std::function<void(const char*)> onPhaseChange;
std::function<void(double)> simHook;      // espelho do SIMHOOK do harness JS
std::function<void(const char*)> simTrace; // espelho do SIMTRACE
bool simDbg = false;                       // espelho do SIMDBG

// trajetória prevista
float trajPos[TRAJ_N * 3];
float trajBase[TRAJ_N];
float trajDist[TRAJ_N];
int trajN = 0;
TrajHit trajHit;
double trajMinRef = 1e300;

// ---------- utilidades ----------
double clampd(double x, double a, double b) { return std::min(b, std::max(a, x)); }
double wrapPi(double a) { return std::fmod(std::fmod(a + PI, 2 * PI) + 2 * PI, 2 * PI) - PI; }
double mod2pi(double a) { return std::fmod(std::fmod(a, 2 * PI) + 2 * PI, 2 * PI); }

void toast(const std::string& msg, const char* cls) {
    gToasts.push_back({ msg, cls ? cls : "", 0 });
    while (gToasts.size() > 4) gToasts.erase(gToasts.begin());
    if (onToast) onToast(msg, cls);
}
void setPhase(const char* p) {
    if (simTrace) {
        char buf[256];
        std::snprintf(buf, sizeof buf, "phase→%s clock=%.0f met=%.0f", p, st.clock, st.met);
        simTrace(buf);
    }
    st.phase = p;
    st._corrRem = 0;      // correção pendente de outra fase não se aplica mais
    trajHit.on = false; trajHit.bcn = -1;   // mudou de fase = previsão anterior não vale
    if (!std::strcmp(p, "orbit")) { st.wantAlign = false; st.aligning = false; }
    if (!std::strcmp(p, "tWait")) st._tWaitSince = st.clock;
    if (onPhaseChange) onPhaseChange(p);
}
void chime() { st.chimeReq = true; }

// ---------- vetores relativos ----------
static Vec3 _r, _v;
const Vec3& relTo_r(int id) { _r.copy(st.pos).sub(BP[id]); _v.copy(st.vel).sub(BV[id]); return _r; }
const Vec3& relTo_v(int id) { return _v; }
static void relTo(int id, Vec3& r, Vec3& v) { r.copy(st.pos).sub(BP[id]); v.copy(st.vel).sub(BV[id]); }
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
static double segMinDist(double ax, double az, double bx, double bz, double cx, double cz) {
    const double dx = bx - ax, dz = bz - az;
    const double L2 = dx * dx + dz * dz;
    const double t = L2 > 0 ? clampd(((cx - ax) * dx + (cz - az) * dz) / L2, 0, 1) : 0;
    return std::hypot(ax + t * dx - cx, az + t * dz - cz);
}
// idem em 3D — o horizonte de um buraco negro (~97 km) é pequeno demais para a
// projeção 2D na eclíptica: passar acima/abaixo dele não pode matar
static double segMinDist3(double ax, double ay, double az, double bx, double by, double bz,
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
static bool bhDiskHit(double rx, double ry, double rz, double rVis, double horiz) {
    const double h = rx * BH_DISK_N.x + ry * BH_DISK_N.y + rz * BH_DISK_N.z;
    const double r2 = rx * rx + ry * ry + rz * rz;
    const double rho = std::sqrt(std::max(0.0, r2 - h * h));
    return std::fabs(h) < rVis * 0.03 && rho > horiz * 2.5 && rho < rVis * 1.05;
}
// o segmento [a→b] relativo ao centro do BH cruzou o plano dentro do anel?
static bool bhDiskSegHit(double ax, double ay, double az, double bx, double by, double bz,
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
static Vec3 _up, _tmp, _look, _aimV, _perpV, _east, _fut, _pv1, _pv2;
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

static bool phaseIn(const char* list[], int n) {
    for (int i = 0; i < n; i++) if (st.phase == list[i]) return true;
    return false;
}
static bool phaseIs(std::initializer_list<const char*> l) {
    for (const char* p : l) if (st.phase == p) return true;
    return false;
}

// correção de cruzeiro por propagação real: prevê a costa e anula o vetor de
// erro da aproximação máxima ao alvo com Δv (Newton 2×2 por diferenças
// finitas) — o mesmo solver do caso 'cruise' do JS
static Cmd cruiseSolve(const Vec3& relR, const Vec3& relV, const Body& prim) {
    const Body& tb = BODIES[st.targetId];
    if (std::isfinite(tb.soi) && st.pos.dist(BP[st.targetId]) <= tb.soi * 0.85) { st._cruiseWhy = 1; return {}; }
    const PM m0 = predictCoast(st.targetId, 0, 0);
    if (m0.hit >= 0 && m0.hit != st.targetId) {
        const Orb elP = orbElems(relR, relV, prim.mu);
        const bool periOk = elP.bound && elP.rp > prim.r + (prim.rho0 ? 250e3 : 10e3);
        if (!periOk) {
            st._cruiseWhy = 2;
            Cmd c; c.dir.copy(st.pos).sub(BP[m0.hit]).norm(); c.hasDir = true; c.thr = 1; return c;
        }
    }
    const double reach = std::isfinite(tb.soi) ? tb.soi * 0.7 : tb.r + (tb.landAlt ? tb.landAlt : 100e3);
    if (m0.d < reach) { st._cruiseWhy = 3; return {}; }
    // solver Newtoniano a cada ~90 s sim
    if (st.clock - st._cruiseAt < 90) {
        if (st.thrCmd > 0) { Cmd c; c.thr = st.thrCmd; return c; }
        st._cruiseWhy = 4; return {};
    }
    st._cruiseAt = st.clock;
    const double EPS = 1;
    const PM mx = predictCoast(st.targetId, EPS, 0);
    const PM mz = predictCoast(st.targetId, 0, EPS);
    const double j11 = (mx.mx - m0.mx) / EPS, j12 = (mz.mx - m0.mx) / EPS;
    const double j21 = (mx.mz - m0.mz) / EPS, j22 = (mz.mz - m0.mz) / EPS;
    const double det = j11 * j22 - j12 * j21;
    double dvx, dvz;
    if (std::abs(det) > 1) {
        dvx = (j12 * m0.mz - j22 * m0.mx) / det;
        dvz = (j21 * m0.mx - j11 * m0.mz) / det;
    } else {
        const Vec3 dv = interceptDv(st.targetId); dvx = dv.x; dvz = dv.z;
    }
    double sc = 1;
    for (; sc > 0.03; sc *= 0.5) {
        const PM pm2 = predictCoast(st.targetId, dvx * sc, dvz * sc);
        if (pm2.hit < 0 || pm2.hit == st.targetId) break;
    }
    if (sc <= 0.03) { st._cruiseDvMag = -2; st._cruiseWhy = 5; return {}; }
    dvx *= sc; dvz *= sc;
    const double dvMag = std::hypot(dvx, dvz);
    st._cruiseDvMag = dvMag;
    if (dvMag < 1.5) { st._cruiseWhy = 6; return {}; }
    st._cruiseWhy = 0;
    Cmd c; c.dir.set(dvx / dvMag, 0, dvz / dvMag); c.hasDir = true; c.thr = clampd(dvMag / 300, 0.05, 1);
    return c;
}

Cmd autoCmd() {
    const Body& prim = BODIES[st.primaryId];
    relTo(st.primaryId, _r, _v);
    const Vec3& relR = _r; const Vec3& relV = _v;
    const Vec3 vhat = _tmp.copy(relV).norm();
    const bool guided = st.ap || phaseIs({ "tBurn","capture","deorbit","descent","escape","ascent","coastApo","circ" });
    const bool trajStale = trajHit.on && trajHit.tAbs && st.clock > trajHit.tAbs;
    const bool trajBlocked = trajHit.on && !trajStale && trajHit.id != st.targetId;

    // evasão automática de colisão
    if (!trajHit.on || trajStale) st.evading = false;
    if (st.ap && trajHit.on && !trajStale && !st.aligning && trajHit.id != st.targetId
        && trajHit.bcn < 0 && phaseIs({ "orbit","cruise","tWait" })) {
        const Body& b = BODIES[trajHit.id];
        const Orb el2 = orbElems(relR, relV, prim.mu);
        const bool periSafe = el2.bound && el2.rp > prim.r + (prim.rho0 ? 250e3 : 10e3);
        if (st.primaryId == trajHit.id && el2.bound && periSafe) {
            trajHit.on = false;
        } else if (st.primaryId == trajHit.id && el2.bound) {
            if (!st.evading) { st.evading = true; toast(std::string("⚠ EVASÃO AUTOMÁTICA — recircularizando em ") + b.nome, "bad"); }
            setPhase("coastApo");
        } else {
            if (!st.evading) { st.evading = true; toast(std::string("⚠ EVASÃO AUTOMÁTICA — desviando de ") + b.nome, "bad"); }
            Cmd c; c.dir.copy(st.pos).sub(BP[trajHit.id]).norm(); c.hasDir = true; c.thr = 0.8;
            return c;
        }
    }

    // retraçar rota — a mira direta só vale sem protocolo de viagem ativo
    if (st.wantAlign && st.targetId >= 0 && st.targetId != st.primaryId && st.fuel > 0
        && ((st.phase == "cruise" && !st.hasPlan) || (st.phase == "orbit" && !(st.ap && st.userPicked)))) {
        const Body& tb = BODIES[st.targetId];
        Vec3 dv = interceptDv(st.targetId);
        const double dvMag = dv.len();
        if (dvMag > std::max(2.0, gClosing * 0.002)) {
            st.aligning = true;
            Cmd c; c.dir = dv.norm(); c.hasDir = true; c.thr = clampd(dvMag / 400, 0.08, 1);
            return c;
        }
        if (st.aligning) {
            st.aligning = false; st.wantAlign = false;
            chime();
            toast(std::string("✓ ROTA NIVELADA — nave apontada para ") + tb.nome);
        }
    } else if (st.aligning) st.aligning = false;

    if (guided) {
        if (st.phase == "ascent") {
            const Orb el = orbElems(relR, relV, prim.mu);
            const double tgt = prim.r + prim.landAlt;
            if (el.bound && el.ra >= tgt) {
                setPhase("coastApo");
                toast(std::string("Apoastro em ") + std::to_string((int)std::lround(prim.landAlt / 1000)) + ".0 km — motor cortado");
                return {};
            }
            const double rm = relR.len(), alt = rm - prim.r;
            _up.copy(relR).norm();
            _east.set(-_up.z, 0, _up.x);
            if (alt < 200 || relV.len() < 80) {
                Cmd c; c.dir.copy(_up).addScaled(_east, 0.15).norm(); c.hasDir = true; c.thr = 1; return c;
            }
            const double aT = st.fMax / st.mass;
            const double vT = relV.dot(_east);
            const double gEff = std::max(0.0, prim.mu / (rm * rm) - vT * vT / rm);
            const double f = std::min(gEff * 1.05 / aT, 0.995);
            const double cc = f / std::sqrt(1 - f * f);
            double ccEff = cc, thrCap = 1;
            if (prim.rho0 && alt > 300) {
                const double rho = prim.rho0 * std::exp(-alt / prim.H);
                // no ar espesso a curva de gravidade não deita — sobe quase na
                // vertical e só fecha o pitch quando a atmosfera afina (~20 km+)
                ccEff = cc + (3.0 - cc) * clampd(rho / 0.08, 0.0, 1.0);
                // "throttle bucket" do max-q — o empuxo recua para o aquecimento
                // convectivo segurar o casco em ~550 °C de equilíbrio; o piso
                // é a sustentação dividida pela fração vertical — nunca estola
                const double vLim = std::cbrt(2.6e4 / (1.3e-4 * std::sqrt(rho)));
                const Vec3 vs = surfVel(st.primaryId, relR);
                const double vAm = relV.dist(vs);
                const double k = (vLim - vAm + 80) / 160.0;
                const double upF = ccEff / std::sqrt(ccEff * ccEff + 1.0);
                const double thrMin = std::min(0.99, f * 1.15 / std::max(0.35, upF));
                thrCap = std::max(clampd(k, 0.0, 1.0), thrMin);
            }
            Cmd c; c.dir.copy(_up).mul(ccEff).addScaled(vhat, 1).norm(); c.hasDir = true; c.thr = thrCap; return c;
        }
        if (st.phase == "coastApo") {
            const Orb el = orbElems(relR, relV, prim.mu);
            if (!el.bound) { setPhase("cruise"); return {}; }
            if (!trajBlocked && (el.rp >= prim.r + prim.landAlt - 15e3 || (el.e < 0.03 && el.rp > prim.r + 60e3))) {
                setPhase("orbit");
                toast(std::string("Órbita de ") + prim.nome + " estabelecida ✓");
                return {};
            }
            const double vApo = std::sqrt(std::max(0.0, 2 * (el.en + prim.mu / el.ra)));
            const double dv = std::max(0.0, std::sqrt(prim.mu / el.ra) - vApo);
            const double dm = st.mass * (1 - std::exp(-dv / VE));
            const double tBurn = dm * VE / st.fMax;
            const double T = 2 * PI / el.n;
            const double tApo = mod2pi(PI - el.M) / el.n;
            if (tApo <= tBurn / 2 + 3 || tApo > T * 0.55) {
                setPhase("circ");
                Cmd c; c.dir = vhat; c.hasDir = true; c.thr = 1; return c;
            }
            return {};
        }
        if (st.phase == "circ") {
            const Orb el = orbElems(relR, relV, prim.mu);
            if (!el.bound) { setPhase("escape"); return {}; }
            if (el.rp >= prim.r + prim.landAlt - 12e3 || (el.e < 0.005 && el.rp > prim.r + 60e3)) {
                setPhase("orbit");
                toast(std::string("Órbita de ") + prim.nome + " estabelecida ✓");
                return {};
            }
            const double vApoC = std::sqrt(std::max(0.0, 2 * (el.en + prim.mu / el.ra)));
            const double dvC = std::max(0.0, std::sqrt(prim.mu / el.ra) - vApoC);
            const double tBurnC = st.mass * (1 - std::exp(-dvC / VE)) * VE / st.fMax;
            const double TC = 2 * PI / el.n;
            const double tApoC = mod2pi(PI - el.M) / el.n;
            if (tApoC <= tBurnC / 2 + 3 || tApoC > TC * 0.55) {
                Cmd c; c.dir = vhat; c.hasDir = true; c.thr = 1; return c;
            }
            return {};
        }
        if (st.phase == "escape") {
            const Orb el = orbElems(relR, relV, prim.mu);
            if (!el.bound) { setPhase("cruise"); toast("SOI ultrapassada — espaço interplanetário"); return {}; }
            Cmd c; c.dir = vhat; c.hasDir = true; c.thr = 1; return c;
        }
        if (st.phase == "orbit") {
            if (st.ap && st.userPicked && st.destSel >= 0 && st.targetId >= 0 && st.targetId != st.primaryId && st.fuel > 0) travelClick();
            // o usuário no acelerador vence o piloto automático — sem isso a
            // órbita pós-dobra (AP ligado por padrão) ignorava o motor por
            // completo: thrCmd zerado a cada frame, sem fogo nem efeito
            if (st.throttle > 0) goto manual;
            return {};
        }
        if (st.phase == "cruise") {
            if (!st.ap || st.throttle > 0 || st.targetId < 0 || st.targetId == st.primaryId || st.fuel <= 0) goto manual;
            return cruiseSolve(relR, relV, prim);
        }
        if (st.phase == "tWait") {
            // queima de correção em andamento: termina o Δv armado e volta a costar
            if (st._corrRem > 0) { Cmd c; c.dir = st._corrDir; c.hasDir = true; c.thr = 1; return c; }
            // espera heliocêntrica com a janela de Hohmann longe: ficar parado
            // pode levar anos de sim (órbita de escape quase ressonante com o
            // alvo). Em vez de queimar continuamente — o que colapsa o warp
            // para ×200 — o solver é avaliado uma vez por dia-sim e cada
            // correção vira uma única queima discreta
            if (st.primaryId == 0 && st.ap && st.targetId >= 0 && st.targetId != st.primaryId && st.fuel > 0) {
                bool wok; const double wt = windowTime(wok);
                if ((!wok || wt > 20 * 86400) && st.clock - st._tWaitEval >= 86400) {
                    st._tWaitEval = st.clock;
                    const Cmd c = cruiseSolve(relR, relV, prim);
                    if (c.hasDir && c.thr > 0) {
                        st._corrDir = c.dir;
                        st._corrRem = st._cruiseDvMag > 0 ? st._cruiseDvMag : 30;
                        return c;
                    }
                }
            }
            return {};
        }
        if (st.phase == "tBurn") {
            const Orb el = orbElems(relR, relV, prim.mu);
            const Body& tgt = BODIES[st.targetId];
            if (st.hasPlan && st.plan.type == "parent") {
                const double tgtR = tgt.r + (tgt.landAlt ? tgt.landAlt : 100e3) * 1.5;
                if (el.bound && el.rp <= tgtR * 1.01) {
                    setPhase("cruise");
                    toast(std::string("Transferência para ") + tgt.nome + " — cruzeiro iniciado");
                    return {};
                }
                Cmd c; c.dir = vhat; c.dir.negate(); c.hasDir = true; c.thr = 1; return c;
            }
            if (st.targetId == 0) {   // Sol
                if (el.bound && el.rp <= AU * 0.3 * 1.01) {
                    setPhase("cruise");
                    toast(std::string("Transferência para ") + tgt.nome + " — cruzeiro iniciado");
                    return {};
                }
                Cmd c; c.dir = vhat; c.dir.negate(); c.hasDir = true; c.thr = 1; return c;
            }
            const double reach = std::isfinite(tgt.soi) ? tgt.soi : (tgt.r + (tgt.landAlt ? tgt.landAlt : 100e3)) * 2;
            // reavalia a previsão de costa a cada ~3 s de queima
            PM pm;
            if (st.clock - st._pmAt >= 3 || !st._pmLastOk) {
                st._pmAt = st.clock;
                pm = predictCoast(st.targetId, 0, 0);
                st._pmLastOk = true; st._pmLastD = pm.d;
            } else {
                pm.d = st._pmLastD;
            }
            if (st._pmBest == 0) st._pmBest = 1e300;   // nunca acontece; segurança
            const bool improved = pm.d < st._pmBest;
            if (improved) st._pmBest = pm.d;
            if (pm.d < reach || !el.bound
                || (!improved && st._pmBest < reach * 4 && pm.d > st._pmBest * 1.12)
                || el.ra >= tgt.a * 8) {
                setPhase("cruise");
                toast(std::string("Transferência para ") + tgt.nome + " — cruzeiro iniciado");
                return {};
            }
            Cmd c;
            if (st._burnDir < 0) { c.dir = vhat; c.dir.negate(); } else c.dir = vhat;
            c.hasDir = true; c.thr = 1; return c;
        }
        if (st.phase == "capture") {
            const Body& cb = BODIES[st.capId];
            Vec3 cr, cv; relTo(st.capId, cr, cv);
            const double vrm = cv.len(), rrm = cr.len();
            const double en = vrm * vrm / 2 - cb.mu / rrm;
            // passagem não ligada e fora da SOI → aborta (órbita ligada oscilando
            // para fora da SOI é captura em andamento, não falha)
            if (en >= 0 && rrm > cb.soi * 1.15) {
                Vec3 pr2, pv2; relTo(st.primaryId, pr2, pv2);
                const double enP = pv2.lenSq() / 2 - prim.mu / pr2.len();
                setPhase(enP < 0 ? "orbit" : "cruise");
                toast(std::string("Captura em ") + cb.nome + " não concluída — " +
                      (enP < 0 ? "de volta à órbita de " + std::string(prim.nome) : "seguindo em cruzeiro"), "warn");
                return {};
            }
            const double vCirc = std::sqrt(cb.mu / rrm);
            const Orb el = orbElems(cr, cv, cb.mu);
            const bool contained = el.bound && el.ra < cb.soi * 0.75;
            const bool room = el.bound && el.rp > cb.r + 60e3;
            if (en < 0 && (contained || (vrm <= vCirc * 1.08 && !room))) {
                setPhase("orbit");
                std::string msg = std::string("Órbita de ") + cb.nome + " estabelecida ✓";
                if (el.bound) {
                    char buf[64];
                    std::snprintf(buf, sizeof buf, " Periastro %.1f km", (el.rp - cb.r) / 1000);
                    msg += buf;
                }
                toast(msg);
                return {};
            }
            // captura de Oberth com projeção do periastro pós-queima
            bool nearPeri;
            if (el.bound) {
                const double vm2 = vrm ? vrm : 1;
                const double dvP = std::min(vm2 * 0.1, st.fMax / st.mass * 120);
                const Vec3 vAfter(cv.x - cv.x / vm2 * dvP, 0, cv.z - cv.z / vm2 * dvP);
                const Orb elAfter = orbElems(cr, vAfter, cb.mu);
                nearPeri = (elAfter.bound ? elAfter.rp > cb.r + 40e3 : true) || rrm < el.rp * 1.6;
            } else {
                const double h2d = cr.x * cv.z - cr.z * cv.x;
                const double rpHyp = h2d * h2d / (cb.mu * (1 + el.e));
                nearPeri = rrm < rpHyp * 1.6 || el.rDotV > 0;
            }
            if (!nearPeri) return {};
            Cmd c; c.dir = cv; c.dir.norm().negate(); c.hasDir = true; c.thr = 1; return c;
        }
        if (st.phase == "deorbit") {
            const Orb el = orbElems(relR, relV, prim.mu);
            if (el.bound && el.rp <= prim.r * 1.002) { setPhase("descent"); return {}; }
            Cmd c; c.dir = vhat; c.dir.negate(); c.hasDir = true; c.thr = 1; return c;
        }
        if (st.phase == "descent") {
            const double alt = relR.len() - prim.r;
            const Vec3 vs = surfVel(st.primaryId, relR);
            Vec3 vr = _up.copy(relV).sub(vs);
            const double vrm = vr.len();
            const double g = prim.mu / (relR.len() * relR.len());
            const double aNet = std::max(0.05, st.fMax / st.mass * 0.9 - g);
            const double vMax = std::sqrt(2 * aNet * std::max(0.0, alt)) + 4;
            if (vrm > vMax) { Cmd c; c.dir = vr.norm().negate(); c.hasDir = true; c.thr = 1; return c; }
            return {};
        }
    }
manual:
    // controle manual
    if (st.fuel > 0 && st.throttle > 0) {
        Vec3 dir;
        if (st.burnMode == "free") dir = st.freeDir;
        else if (st.burnMode == "radIn" || st.burnMode == "radOut") {
            dir.copy(relR).norm();
            if (st.burnMode == "radIn") dir.negate();
        } else {
            dir = relV.lenSq() > 1 ? vhat : Vec3().copy(relR).norm();
            if (st.burnMode == "retro") dir.negate();
        }
        Cmd c; c.dir = dir; c.hasDir = true; c.thr = st.throttle; return c;
    }
    return {};
}

// ---------- janela de transferência (genérica) ----------
double windowTime(bool& ok) {
    ok = false;
    const Body& P = BODIES[st.primaryId], & tgt = BODIES[st.targetId];
    if (tgt.parent < 0 || tgt.parent != st.primaryId) return 0;
    Vec3 relR, relV; relTo(st.primaryId, relR, relV);
    const Orb el = orbElems(relR, relV, P.mu);
    if (!el.bound || el.n <= 0) return 0;
    const double rS = el.rm;
    const double tH = PI * std::sqrt(std::pow((rS + tgt.a) / 2, 3) / P.mu);
    const double lead = PI - tgt.omega * tH;
    const double angS = std::atan2(relR.z, relR.x);
    const double angT = tgt.ang0 + tgt.omega * st.clock;
    const double err = wrapPi(angT - angS - lead);
    const double dErr = el.n - tgt.omega;
    if (std::abs(dErr) < 1e-9) return 0;
    double t = dErr > 0 ? mod2pi(err) / dErr : mod2pi(-err) / (-dErr);
    const double dvEst = std::abs(std::sqrt(P.mu * (2 / rS - 1 / ((rS + tgt.a) / 2))) - std::sqrt(P.mu / rS));
    const double dmT = st.mass * (1 - std::exp(-dvEst / VE));
    t -= dmT * VE / st.fMax / 2;
    if (t < 0) t += 2 * PI / el.n;
    ok = true;
    return t;
}

double coastIgnite(bool& ok) {
    ok = false;
    const Body& prim = BODIES[st.primaryId];
    Vec3 r, v; relTo(st.primaryId, r, v);
    const Orb el = orbElems(r, v, prim.mu);
    if (!el.bound) return 0;
    const bool trajBlocked = trajHit.on && trajHit.id != st.targetId;
    if (!trajBlocked && (el.rp >= prim.r + prim.landAlt - 15e3 || (el.e < 0.03 && el.rp > prim.r + 60e3))) return 0;
    const double vApo = std::sqrt(std::max(0.0, 2 * (el.en + prim.mu / el.ra)));
    const double dv = std::max(0.0, std::sqrt(prim.mu / el.ra) - vApo);
    const double dm = st.mass * (1 - std::exp(-dv / VE));
    const double tBurn = dm * VE / st.fMax;
    const double T = 2 * PI / el.n;
    const double tApo = mod2pi(PI - el.M) / el.n;
    if (tApo <= tBurn / 2 + 3 || tApo > T * 0.55) { ok = true; return 0; }
    ok = true;
    return tApo - tBurn / 2 - 3;
}

// T_eff das estrelas-farol pela classe espectral aproximada — 0 = não emite
// no modelo térmico (Plutão, galáxias e o buraco negro ficam de fora)
static double starTempK(const WarpDest& d) {
    if (!std::strcmp(d.id, "proxima"))    return 3000;   // anã vermelha ~M5
    if (!std::strcmp(d.id, "alfacen"))    return 5800;   // G2V + K1V
    if (!std::strcmp(d.id, "sirius"))     return 9900;   // A1V
    if (!std::strcmp(d.id, "vega"))       return 9600;   // A0V
    if (!std::strcmp(d.id, "betelgeuse")) return 3500;   // supergigante M1-M2
    return 0;
}

// ---------- térmica por sub-passo ----------
// Roda dentro do loop de chunks do simStep com h = duração do chunk — assim a
// massa térmica do casco integra de verdade em qualquer timewarp (um frame a
// ×500k não salta pro equilíbrio num passo só)
static void thermStep(double h) {
    // casco em equilíbrio radiativo (Stefan-Boltzmann) com TODOS os emissores —
    // Sol + estrelas-farol — somando os fluxos no espaço T⁴:
    // T⁴_casco = Σ Tᵢ⁴·Rᵢ²/(4·dᵢ²)   (a 1 UA do Sol dá 278 K como antes)
    double f4 = 53.14;                                    // (2,7 K)⁴ — fundo cósmico
    const double RSun = 6.957e8;
    const double dSun = std::max(st.pos.len(), RSun);
    f4 += std::pow(5778.0, 4) * RSun * RSun / (4 * dSun * dSun);
    for (int i = 0; i < N_WARP_DESTS; i++) {
        const WarpDest& wd = WARP_DESTS[i];
        const double teff = starTempK(wd);
        if (teff <= 0) continue;
        const double d = std::max(st.pos.dist(warpDestPosI(i)), wd.rVis);
        f4 += std::pow(teff, 4) * wd.rVis * wd.rVis / (4 * d * d);
    }
    // aquecimento aerodinâmico — a mesma atmosfera do arrasto aquece o casco:
    // fluxo convectivo estagnado q ≈ k·√ρ·v³ (Sutton-Graves, proa ~2 m) entra
    // como σ·T⁴_extra — reentrada rápida cozinha, descida lenta esfria
    bool aeroHeat = false;
    const Body& primT = BODIES[st.primaryId];
    if (primT.rho0) {
        Vec3 rr, rv; relTo(st.primaryId, rr, rv);
        const double alt = rr.len() - primT.r;
        if (alt < 250e3 && alt > -1e3) {
            const double rho = primT.rho0 * std::exp(-std::max(0.0, alt) / primT.H);
            const Vec3 vs = surfVel(st.primaryId, rr);
            const double vAm = rv.dist(vs);
            const double q = 1.3e-4 * std::sqrt(rho) * vAm * vAm * vAm;   // W/m²
            f4 += q / 5.670374419e-8;
            aeroHeat = q > 1e3;
        }
    }
    // massa térmica do casco — converge ao equilíbrio com τ ≈ 2 min-sim:
    // atravessar um pico breve de calor não funde a nave instantaneamente
    const double tEq = std::pow(f4, 0.25) - 273.15;
    st.extT += (tEq - st.extT) * (1 - std::exp(-h / 120.0));
    if (st.extT > 150 && !st.heatWarned) {
        st.heatWarned = true;
        char tb[160];
        std::snprintf(tb, sizeof tb, aeroHeat
            ? "Casco superaquecendo — %.0f °C — reduza a velocidade"
            : "Casco superaquecendo — %.0f °C — afaste-se da estrela", st.extT);
        toast(tb, "bad");
    } else if (st.extT < 100) st.heatWarned = false;
    // o suporte de vida rejeita calor até ~80 °C de casco; acima disso a
    // cabine deriva até a temperatura externa e a tripulação cozinha junto
    const double cabAlvo = (st.o2 > 0 && st.health > 0 && !st.over && st.extT < 80) ? 21 : st.extT;
    st.cabT += (cabAlvo - st.cabT) * (1 - std::exp(-h / 3600));
    if (!st.over) {
        // cheat do F3 (noHeat): os limites de morte sobem p/ 10.000 °C —
        // a nave ainda esquenta e a telemetria mostra, mas nada queima
        if (st.extT >= (st.noHeat ? 10000 : 1000))    // casco funde
            endMission("A MISSÃO FALHOU", "a tripulação não sobreviveu", "bad");
        else if (st.cabT >= (st.noHeat ? 9000 : 75))  // cabine cozinha a tripulação
            endMission("A MISSÃO FALHOU", "a tripulação não sobreviveu", "bad");
    }
}

// ---------- passo principal ----------
void simStep(double dtSim) {
    if (st.over) { st.clock += dtSim * st.warp; ephem(st.clock); return; }
    if (st.phase == "pre") { st.clock += dtSim * st.warp; ephem(st.clock); return; }
    if (st.phase == "count") {
        st.countT -= dtSim;
        if (st.countT <= 0) { setPhase("ascent"); toast("IGNIÇÃO — decolagem!"); }
        return;
    }
    if (st.phase == "landed") {
        const Body& prim = BODIES[st.primaryId];
        st.clock += dtSim * st.warp;
        ephem(st.clock);
        Vec3 relR, relV; relTo(st.primaryId, relR, relV);
        const Vec3 n = relR.normed();
        st.pos.copy(BP[st.primaryId]).addScaled(n, prim.r + 10);
        st.vel.copy(BV[st.primaryId]).add(surfVel(st.primaryId, relR));
        st.met += dtSim * st.warp;
        consumeO2(dtSim * st.warp);
        return;
    }

    const Vec3 p0_ = st.pos;                       // p/ o XP de navegação
    const Cmd c = autoCmd();
    st.thrCmd = c.thr;
    if (c.hasDir) st.thrustDir.copy(c.dir);

    const double warpEff = st.thrCmd > 0 ? std::min(st.warp, 200.0) : st.warp;
    double sim = dtSim * warpEff;

    // eventos programados: divide o frame no instante exato da ignição
    double pre = -1;
    if (st.phase == "coastApo") {
        bool ok; const double t = coastIgnite(ok);
        if (ok && t <= sim) pre = t;
    }
    if (pre >= 0) {
        st.met += advance(pre); sim -= pre;
        const Cmd c2 = autoCmd();
        st.thrCmd = c2.thr;
        if (c2.hasDir) st.thrustDir.copy(c2.dir);
    }
    double left = sim;
    long guard = 0;
    while (left > 1e-9) {
        if (++guard > 400000) {
            if (simTrace) simTrace("LOOPGUARD");
            break;
        }
        const bool preciso = phaseIs({ "descent","deorbit","capture","circ" });
        const bool watch = phaseIs({ "coastApo","tWait","orbit","cruise","escape","circ","capture" });
        const double coastH = st.primaryId == 0 ? 120 : 15;
        const double chunk = st.thrCmd > 0 ? std::min(left, preciso ? 0.5 : 1.5)
                                           : (watch ? std::min(left, coastH) : left);
        const double used = advance(chunk);
        st.met += used;
        left -= used;
        thermStep(used);
        if (st.over) break;    // ex.: casco fundiu no meio do frame
        // janela de transferência: a sonda simula a queima a partir de agora —
        // roda ANTES do break: em warp baixo o chunk consome todo o orçamento
        // do frame e este bloco precisa executar ao menos 1× por frame, senão
        // a sonda nunca dispara (o bug do "só sai de aguardando acima de ×1k")
        if (st.phase == "tWait") {
            const bool helio = st.primaryId == 0;
            bool wok; const double wt = windowTime(wok);
            const bool near = !wok || wt <= (helio ? 20 * 86400 : 4 * 3600);
            const double pm = st.probeMul > 0 ? st.probeMul : 1;
            const double cad = pm * (helio ? (wok && wt > 20 * 86400 ? 86400 : 3600)
                                          : (wok && wt > 4 * 3600 ? 600 : 45));
            if (st.clock - st._probeAt >= cad) {
                st._probeAt = st.clock;
                if (near && st.clock - st._tWaitSince >= 600 && probeTLI(st.targetId)) {
                    st._pmBest = 1e300; st._pmLastOk = false; st._pmAt = -1e9;
                    setPhase("tBurn"); toast("Janela de transferência — ignição!", "warn");
                }
            }
        }
        if (st.thrCmd > 0 || watch || phaseIs({ "tWait","orbit","cruise","escape","coastApo","circ","capture" })) {
            const Cmd c3 = autoCmd();
            st.thrCmd = c3.thr;
            if (c3.hasDir) st.thrustDir.copy(c3.dir);
        }
        if (left <= 1e-9 || used < chunk - 1e-9) break;
    }
    // XP de navegação mede só o deslocamento FÍSICO (propulsão+gravidade) —
    // medido antes do updateWarp deslocar a nave pela bolha. Sem isso um
    // frame em dobra+timewarp injetava ~1e15 m no contador e o while de
    // premiação rodava ~500 mil vezes com progSave() em cada uma — freeze
    const double navD = p0_.dist(st.pos);
    updateWarp(sim, dtSim);
    ephem(st.clock);
    consumeO2(sim);
    // 1 XP a cada 2 Gm navegados (Terra→Lua ≈ 0,2 XP — ganho bem pequeno)
    if (navD > 0) {
        g_prog.xpNav += navD;
        const double gain = std::floor(g_prog.xpNav / 2e9);
        if (gain > 0) { g_prog.xpNav -= gain * 2e9; g_prog.xp += gain; progSave(); }
    }
    postStep();
}

void consumeO2(double sim) {
    if (st.infO2) { st.o2 = st.o2Max; st.health = 100; return; }
    st.o2 = std::max(0.0, st.o2 - st.crew * O2_RATE * sim);
    if (st.o2 > 0 && st.o2 / st.o2Max < 0.3 && !st.o2warned) {
        st.o2warned = true;
        toast("Oxigênio abaixo de 30% — retorne ou a tripulação não sobrevive", "bad");
    }
    if (st.o2 <= 0) {
        st.health -= sim / (3 * 86400) * 100;
        if (st.health <= 0) { st.health = 0; endMission("TRIPULAÇÃO PERDIDA", "O suprimento de oxigênio acabou.", "bad"); }
    }
}

void postStep() {
    if (st.infFuel && st.fuel < st.fuelMax) {
        st.fuel = st.fuelMax;
        st.mass = st.dryMass + st.fuel;
    }
    const int primNow = findPrimary();
    if (primNow != st.primaryId) {
        st.primaryId = primNow;
        const Body& nb = BODIES[primNow];
        if (primNow == 0) {
            if (st.hasPlan && st.plan.type == "escape" && BODIES[st.targetId].parent == 0) {
                st.plan.type = "direct";
                setPhase("tWait");
                toast(std::string("Espaço interplanetário — aguardando janela para ") + BODIES[st.targetId].nome, "warn");
            } else if (phaseIs({ "cruise","escape","tWait","tBurn" })) {
                toast("Espaço interplanetário", "warn");
            }
        } else {
            Vec3 r, v; relTo(primNow, r, v);
            const double en = v.lenSq() / 2 - nb.mu / r.len();
            if (en < 0 && phaseIs({ "cruise","escape","tWait","tBurn" })) {
                setPhase("orbit");
                toast(std::string("Capturado por ") + nb.nome + " — órbita estabelecida", "warn");
            } else if (phaseIs({ "cruise","tWait","tBurn" })) {
                toast(std::string("Entrando na SOI de ") + nb.nome, "warn");
            }
            if (st.warp > 10 && !st.over) setWarpIdx(1);
        }
    }

    // farol de dobra como primário local — dentro da sua zona de influência
    // (≤30 UA) a órbita passa a ser contada em relação a ele
    const int bcnNow = st.primaryId == 0 ? findBeaconPrim() : -1;
    if (bcnNow != st.primBcn) {
        if (bcnNow >= 0) {
            const WarpDest& wd = WARP_DESTS[bcnNow];
            Vec3 br, bv; br.copy(st.pos).sub(warpDestPosI(bcnNow)); bv.copy(st.vel);
            const bool bound = orbElems(br, bv, wd.mu).bound;
            if (bound && phaseIs({ "cruise","escape","tWait","tBurn","orbit" })) {
                setPhase("orbit");
                toast(std::string("Capturado por ") + wd.nome + " — órbita estabelecida", "warn");
            } else if (!st.over) {
                toast(std::string("Influência de ") + wd.nome + " — sobrevoo do poço", "warn");
            }
        } else if (st.primBcn >= 0 && !st.over) {
            toast(std::string("Fora da influência de ") + WARP_DESTS[st.primBcn].nome, "warn");
        }
        st.primBcn = bcnNow;
    }

    const Body& prim = BODIES[st.primaryId];
    const Body& tgt = BODIES[st.targetId];
    if (tgt.parent == 0 || tgt.parent == st.primaryId) {
        const double dT = st.pos.dist(BP[st.targetId]);
        const Vec3 vrT = Vec3().copy(st.vel).sub(BV[st.targetId]);
        if (dT < tgt.soi && st.phase == "cruise" && st.lastSOI != tgt.id) {
            st.lastSOI = tgt.id;
            if (st.warp > 10) setWarpIdx(1);
            toast(std::string("SOI de ") + tgt.nome + " — pressione INSERÇÃO ORBITAL", "warn");
        }
    }

    // contato com corpos sólidos (dentro da bolha a nave surfa o espaço —
    // atravessar um corpo em dobra não é colisão física)
    for (int i = 0; i < 10 && st.warpV < 0.5; i++) {
        const Body& b = BODIES[i];
        if (!b.solid) continue;
        const double d = st.pos.dist(BP[i]);
        if (d <= b.r + 4) {
            Vec3 cr, cv; relTo(i, cr, cv);
            const Vec3 vs = surfVel(i, cr);
            const double vImp = std::hypot(cv.x - vs.x, cv.z - vs.z);
            if (vImp < 8 && st.phase != "pre" && st.phase != "count") {
                st.primaryId = i;
                setPhase("landed");
                st.thrCmd = 0; st.throttle = 0;
                char buf[256];
                std::snprintf(buf, sizeof buf, "POUSO CONCLUÍDO em %s — toque a %.1f m/s", b.nome, vImp);
                toast(buf, "warn");
            } else if (vImp >= 8) {
                char t2[64]; std::snprintf(t2, sizeof t2, "IMPACTO EM %s", b.nome);
                char msg[256]; std::snprintf(msg, sizeof msg, "A nave atingiu a superfície a %.0f m/s.", vImp);
                // uppercase manual simples — ids ASCII
                for (char* q = t2; *q; q++) *q = (char)std::toupper((unsigned char)*q);
                endMission(t2, msg, "bad");
            }
            break;
        }
    }
    // faróis de dobra: tocar a fotosfera de uma estrela incinera; Plutão tem
    // superfície sólida — toque suave encerra a missão como pouso
    for (int i = 0; i < N_WARP_DESTS && st.warpV < 0.5 && !st.over; i++) {
        const WarpDest& wd = WARP_DESTS[i];
        if (wd.bodyId >= 0 || wd.rVis <= 0) continue;
        const Vec3 bp(std::cos(wd.ang) * wd.dist, 0, std::sin(wd.ang) * wd.dist);
        if (wd.horiz > 0) {
            Vec3 rel; rel.copy(st.pos).sub(bp);
            if (rel.len() <= wd.horiz) {
                endMission("ENGOLIDA", std::string("A nave cruzou o horizonte de eventos de ") + wd.nome +
                    " — nem a luz escapa de volta.", "bad");
            } else if (bhDiskHit(rel.x, rel.y, rel.z, wd.rVis, wd.horiz)) {
                endMission("INCINERADA", std::string("A nave entrou no disco de acreção de ") + wd.nome + ".", "bad");
            }
            continue;
        }
        if (st.pos.dist(bp) > wd.rVis) continue;
        if (wd.mu > 1e18) {
            endMission("INCINERADA", std::string("A nave mergulhou na fotosfera de ") + wd.nome + ".", "bad");
        } else {
            const double vImp = st.vel.len();
            if (vImp < 8) endMission("POUSO EM PLUTÃO", "A nave pousou na planície de nitrogênio gelado.", "ok");
            else {
                char msg[256]; std::snprintf(msg, sizeof msg, "A nave atingiu a superfície a %.0f m/s.", vImp);
                endMission("IMPACTO EM PLUTÃO", msg, "bad");
            }
        }
        break;
    }
    const double dSun = st.pos.len();
    if (dSun < BODIES[0].r * 1.02) endMission("INCINERADA", "A nave mergulhou na fotosfera do Sol.", "bad");
    for (int i = 0; i < 10; i++) {
        const Body& b = BODIES[i];
        if (!b.giant) continue;
        if (st.pos.dist(BP[i]) < b.r * 0.98) {
            endMission("ESMAGADA", std::string("A nave mergulhou na atmosfera de ") + b.nome + " — sem superfície sólida.", "bad");
        }
    }

    // botões de contexto
    Vec3 pr, pv; relToPrim(pr, pv);
    const double enLoc = pv.lenSq() / 2 - primBody().mu / pr.len();
    const bool boundHere = enLoc < 0 && !phaseIs({ "pre","count","ascent","coastApo","circ","deorbit","descent","landed" });
    const bool orbitOk = st.phase == "orbit" || boundHere;
    st.uiLand = orbitOk && prim.solid;
    st.uiEva = st.phase == "landed" || orbitOk || st.eva;
    st.uiDep = st.phase == "landed";
    // VIAJAR em órbita inicia a rota; já viajando abre o MUDAR DESTINO
    st.uiTravel = phaseIs({ "orbit","cruise","escape","tWait","tBurn" });
    st.uiFix = orbitOk;
    st.uiRetrace = !st.over && st.phase != "pre" && st.phase != "count";

    // ENTRAR EM ÓRBITA: captura no alvo OU circulariza o primário
    const Orb elL = orbElems(pr, pv, prim.mu);
    const double dT2 = st.pos.dist(BP[st.targetId]);
    const Vec3 vrT2 = Vec3().copy(st.vel).sub(BV[st.targetId]);
    const double enT2 = vrT2.lenSq() / 2 - tgt.mu / std::max(dT2, 1.0);
    const bool capOkT = st.capId != st.targetId && std::isfinite(tgt.soi) && dT2 < tgt.soi && enT2 > 0
        && phaseIs({ "cruise","tWait","tBurn","escape","orbit" });
    const bool needCirc = (boundHere && st.phase == "cruise")
        || (st.phase == "orbit" && elL.bound && (elL.e > 0.08 || elL.rp < prim.r + prim.landAlt - 20e3));
    st.uiCap = capOkT || needCirc;
    if (capOkT && st.ap) capClick();
}

void endMission(const char* title, const std::string& msg, const char* cls) {
    if (st.over) return;
    st.over = true; st.thrCmd = 0; st.throttle = 0;
    st.ovTitle = title; st.ovMsg = msg; st.ovCls = cls ? cls : "";
}

// ---------- trajetória prevista ----------
struct P2 { double x, z; };
static P2 _tp[10];
static const P2 _zero = { 0, 0 };
void ephAt(double t) {
    initBodies();
    for (int i = 0; i < 10; i++) {
        const Body& b = BODIES[i];
        if (b.parent < 0) { _tp[i].x = 0; _tp[i].z = 0; continue; }
        const double an = b.ang0 + b.omega * t;
        const auto& pp = b.parent == 0 ? _zero : _tp[b.parent];
        _tp[i].x = pp.x + std::cos(an) * b.a;
        _tp[i].z = pp.z + std::sin(an) * b.a;
    }
    const double ox = _tp[9].x - _tp[3].x, oz = _tp[9].z - _tp[3].z;
    _tp[3].x -= K_EM * ox; _tp[3].z -= K_EM * oz;
    _tp[9].x -= K_EM * ox; _tp[9].z -= K_EM * oz;
}
double trajH(double px, double pz) {
    double h = HUGE_VAL;
    for (int i = 0; i < 10; i++) {
        const Body& b = BODIES[i];
        const double d = std::hypot(px - _tp[i].x, pz - _tp[i].z);
        if (d < b.r * 1.3) return 10;
        if (d < b.r * 2) { if (h > 25) h = 25; continue; }
        if (d < b.r * 4) { if (h > 80) h = 80; continue; }
        if (d < b.r * 8) { if (h > 200) h = 200; continue; }
        const double T = 2 * PI * std::sqrt(d * d * d / b.mu);
        const double c = clampd(T / 1500, 400, 30000);
        if (c < h) h = c;
    }
    // faróis de dobra — mesma escala de refinamento perto da fotosfera
    for (int i = 0; i < N_WARP_DESTS; i++) {
        const WarpDest& wd = WARP_DESTS[i];
        if (wd.bodyId >= 0 || wd.mu <= 0) continue;
        const double d = std::hypot(px - std::cos(wd.ang) * wd.dist, pz - std::sin(wd.ang) * wd.dist);
        if (d < wd.rVis * 1.3) return 10;
        if (d < wd.rVis * 2) { if (h > 25) h = 25; continue; }
        if (d < wd.rVis * 4) { if (h > 80) h = 80; continue; }
        if (d < wd.rVis * 8) { if (h > 200) h = 200; continue; }
        const double T = 2 * PI * std::sqrt(d * d * d / wd.mu);
        const double c = clampd(T / 1500, 400, 30000);
        if (c < h) h = c;
    }
    return h;
}
PM predictFrom(double px, double pz, double vx, double vz, double t0, int tid) {
    const double aTgt = BODIES[tid].a;
    double t = t0;
    PM out;
    double dMin = HUGE_VAL, rMax = 0;
    int rising = 0;
    const int maxN = BODIES[tid].parent == 0 ? TRAJ_N * 4 : TRAJ_N * 2;
    for (int i = 0; i < maxN; i++) {
        ephAt(t);
        const double h = trajH(px, pz);
        double ax = 0, az = 0;
        for (int j = 0; j < 10; j++) {
            const double dx = px - _tp[j].x, dz = pz - _tp[j].z;
            const double d2 = dx * dx + dz * dz, d = std::sqrt(d2);
            const double a = -BODIES[j].mu / (d2 * d);
            ax += a * dx; az += a * dz;
        }
        vx += ax * h; vz += az * h;
        px += vx * h; pz += vz * h;
        t += h;
        ephAt(t);
        if (std::hypot(px, pz) > 8e13) break;
        bool contact = false;
        for (int j = 0; j < 10; j++) {
            if (std::hypot(px - _tp[j].x, pz - _tp[j].z) < BODIES[j].r) { out.hit = j; contact = true; break; }
        }
        const double dx = px - _tp[tid].x, dz = pz - _tp[tid].z;
        const double d = std::hypot(dx, dz);
        const double rP = std::hypot(px - _tp[st.primaryId].x, pz - _tp[st.primaryId].z);
        if (rP > rMax) rMax = rP;
        if (d < dMin) { dMin = d; out.t = t - t0; out.mx = dx; out.mz = dz; rising = 0; }
        else if (h == 400) rising++;
        if (contact) break;
        if ((std::isfinite(dMin) && d > dMin * 4) ||
            (std::isfinite(aTgt) && std::hypot(px - _tp[st.primaryId].x, pz - _tp[st.primaryId].z) > aTgt * 1.5 && rising > 30)) break;
    }
    out.d = dMin; out.rMax = rMax;
    return out;
}
PM predictCoast(int tid, double kx, double kz) {
    return predictFrom(st.pos.x, st.pos.z, st.vel.x + kx, st.vel.z + kz, st.clock, tid);
}
bool probeTLI(int tid) {
    st._probeN++;
    const Body& tb = BODIES[tid], & par = BODIES[st.primaryId];
    const double reach = std::isfinite(tb.soi) ? tb.soi : (tb.r + (tb.landAlt ? tb.landAlt : 100e3)) * 2;
    double px = st.pos.x, pz = st.pos.z, vx = st.vel.x, vz = st.vel.z, t = st.clock;
    const double t0 = st.clock;
    const double aT = st.fMax / st.mass;
    const double pvx = BV[st.primaryId].x, pvz = BV[st.primaryId].z;
    Vec3 elr, elv; relTo(st.primaryId, elr, elv);
    const Orb el0 = orbElems(elr, elv, par.mu);
    const bool inward = el0.bound && tb.a < el0.a;
    const double sgn = inward ? -1 : 1;
    double lastChk = 0, best = HUGE_VAL;
    int nChk = 0;
    for (int i = 0; i < 400; i++) {
        ephAt(t);
        const double h = 4;
        double ax = 0, az = 0;
        for (int j = 0; j < 10; j++) {
            const double dx = px - _tp[j].x, dz = pz - _tp[j].z;
            const double d2 = dx * dx + dz * dz, d = std::sqrt(d2);
            const double a = -BODIES[j].mu / (d2 * d);
            ax += a * dx; az += a * dz;
        }
        const double rvx0 = vx - pvx, rvz0 = vz - pvz;
        const double vm = std::hypot(rvx0, rvz0) ? std::hypot(rvx0, rvz0) : 1;
        ax += sgn * aT * rvx0 / vm; az += sgn * aT * rvz0 / vm;
        vx += ax * h; vz += az * h; px += vx * h; pz += vz * h;
        t += h;
        const Orb el = orbElems(
            _pv1.set(px - _tp[st.primaryId].x, 0, pz - _tp[st.primaryId].z),
            _pv2.set(vx - pvx, 0, vz - pvz), par.mu);
        if (!el.bound) { st._probeBest = best; return false; }
        const bool crossed = inward ? el.rp <= tb.a * 1.1 : el.ra >= tb.a * 0.9;
        if (crossed && (t - t0) - lastChk >= 75 / aT) {
            if (++nChk > 14) { st._probeBest = best; return false; }
            lastChk = t - t0;
            const PM pm = predictFrom(px, pz, vx, vz, t, tid);
            if (pm.d < best) best = pm.d;
            if (pm.d < reach) { st._probeBest = best; st._burnDir = (int)sgn; return true; }
        }
    }
    st._probeBest = best;
    return false;
}
void updateTraj() {
    const int ref = st.primaryId;
    const int bref = st.primBcn;                 // farol como referencial local
    const Vec3 bp0 = bref >= 0 ? warpDestPosI(bref) : Vec3();
    double px = st.pos.x, pz = st.pos.z, vx = st.vel.x, vz = st.vel.z;
    double t = st.clock;
    int n = 0;
    trajHit.on = false; trajHit.bcn = -1; trajMinRef = 1e300;
    for (int i = 0; i < TRAJ_N; i++) {
        ephAt(t);
        const double rp = std::hypot(px, pz);
        const double h = trajH(px, pz);
        double ax = 0, az = 0;
        for (int j = 0; j < 10; j++) {
            const double dx = px - _tp[j].x, dz = pz - _tp[j].z;
            const double d2 = dx * dx + dz * dz, d = std::sqrt(d2);
            const double a = -BODIES[j].mu / (d2 * d);
            ax += a * dx; az += a * dz;
        }
        // gravidade dos faróis — sem ela a previsão perto de uma estrela de
        // dobra era uma linha reta (a estrela curva de verdade a trajetória)
        for (int j = 0; j < N_WARP_DESTS; j++) {
            const WarpDest& wd = WARP_DESTS[j];
            if (wd.bodyId >= 0 || wd.mu <= 0) continue;
            const double dx = px - std::cos(wd.ang) * wd.dist, dz = pz - std::sin(wd.ang) * wd.dist;
            const double d2 = dx * dx + dz * dz;
            if (d2 > 9e32) continue;
            const double d = std::sqrt(d2);
            const double a = -wd.mu / (d2 * d);
            ax += a * dx; az += a * dz;
        }
        const double ppx = px, ppz = pz;
        vx += ax * h; vz += az * h;
        px += vx * h; pz += vz * h;
        t += h;
        ephAt(t);
        const double rfx = bref >= 0 ? bp0.x : _tp[ref].x;
        const double rfz = bref >= 0 ? bp0.z : _tp[ref].z;
        const double dRef = std::hypot(px - rfx, pz - rfz);
        if (dRef < trajMinRef) trajMinRef = dRef;
        trajPos[i * 3] = (float)((px - rfx) * SC);
        trajPos[i * 3 + 1] = 0;
        trajPos[i * 3 + 2] = (float)((pz - rfz) * SC);
        n = i + 1;
        int hit = -1;
        // escape heliocêntrico — longe de tudo o que é modelado a reta não
        // informa mais nada (cobre Proxima→Vega; GC/Andrômeda são só de dobra)
        if (rp > 3e18) break;
        for (int j = 0; j < 10; j++) {
            if (std::hypot(px - _tp[j].x, pz - _tp[j].z) < BODIES[j].r) { hit = j; break; }
        }
        if (hit >= 0) {
            trajHit.on = true; trajHit.id = hit; trajHit.t = t - st.clock; trajHit.tAbs = t;
            trajHit.rx = rfx * SC; trajHit.rz = rfz * SC;
            break;
        }
        // fotosfera dos faróis — por segmento, a estrela é estreita demais
        // para a amostragem de extremo a ~200 mil km/s
        for (int j = 0; j < N_WARP_DESTS; j++) {
            const WarpDest& wd = WARP_DESTS[j];
            if (wd.bodyId >= 0 || wd.rVis <= 0) continue;
            const double bx = std::cos(wd.ang) * wd.dist, bz = std::sin(wd.ang) * wd.dist;
            const double hitR = wd.horiz > 0 ? wd.horiz : wd.rVis;
            if (segMinDist(ppx, ppz, px, pz, bx, bz) < hitR) {
                trajHit.on = true; trajHit.id = -1; trajHit.bcn = j;
                trajHit.t = t - st.clock; trajHit.tAbs = t;
                trajHit.rx = rfx * SC; trajHit.rz = rfz * SC;
                hit = -2;
                break;
            }
        }
        if (hit == -2) break;
    }
    trajN = n;
    double acc = 0; trajBase[0] = 0;
    for (int i = 1; i < n; i++) {
        acc += std::hypot(trajPos[i * 3] - trajPos[(i - 1) * 3],
                          trajPos[i * 3 + 2] - trajPos[(i - 1) * 3 + 2]);
        trajBase[i] = (float)acc;
    }
}

// ---------- ações dos botões ----------
void travelClick() {
    if (st.phase != "orbit") return;
    if (st.freeNav) { toast("Destino livre — viagem só pela dobra", "warn"); return; }
    const int tid = st.destSel;
    if (tid < 0) { toast("Alvo de dobra — viagem só pelo painel DOBRA", "warn"); return; }
    const Body& tgt = BODIES[tid], & prim = BODIES[st.primaryId];
    if (tid == st.primaryId) { toast(std::string("Você já está orbitando ") + tgt.nome, "warn"); return; }
    st.targetId = tid;
    st.wantAlign = true;
    if (tgt.parent == st.primaryId) {
        st.plan.type = "direct"; st.hasPlan = true;
        setPhase("tWait");
        toast(std::string("Aguardando janela para ") + tgt.nome + " — acelere o tempo", "warn");
    } else if (tid == prim.parent && prim.parent != 0) {
        st.plan.type = "parent"; st.hasPlan = true;
        setPhase("tBurn");
        toast(std::string("Descendo em direção a ") + tgt.nome, "warn");
    } else {
        st.plan.type = "escape"; st.hasPlan = true;
        setPhase("escape");
        toast(std::string("Escapando da SOI de ") + prim.nome + " rumo a " + tgt.nome, "warn");
    }
}

void cutEngine() {
    st.thrCmd = 0;
    st.throttle = 0;
    st.burnMode = "none";
    st.wantAlign = false; st.aligning = false;
    if (st.over || st.phase == "landed" || st.phase == "pre" || st.phase == "count") return;
    Vec3 r, v; relTo(st.primaryId, r, v);
    const double en = v.lenSq() / 2 - BODIES[st.primaryId].mu / r.len();
    setPhase(en < 0 ? "orbit" : "cruise");
    st.hasPlan = false;
    toast("Motor cortado — controle manual total");
}

void fixClick() {
    Vec3 r, v; relTo(st.primaryId, r, v);
    const Orb el = orbElems(r, v, BODIES[st.primaryId].mu);
    if (!el.bound) { toast("Nave não está em órbita ligada — sem correção possível", "warn"); return; }
    setPhase("coastApo");
    toast(std::string("Correção automática — recircularizando em ") + BODIES[st.primaryId].nome, "warn");
}

void retraceClick() {
    if (st.over || st.phase == "pre" || st.phase == "count") return;
    const int tid = st.destSel;
    if (tid < 0) { toast("Alvo de dobra — viagem só pelo painel DOBRA", "warn"); return; }
    if (tid == st.primaryId) { toast(std::string("Você já está orbitando ") + BODIES[tid].nome, "warn"); return; }
    st.targetId = tid;
    st.userPicked = true;
    st.wantAlign = true;
    toast(std::string("Computador retraçando rota para ") + BODIES[tid].nome + " — aguarde o nivelamento", "warn");
}

void capClick() {
    const Body& tgt = BODIES[st.targetId];
    const double dT = st.pos.dist(BP[st.targetId]);
    const Vec3 vrT = Vec3().copy(st.vel).sub(BV[st.targetId]);
    const double enT = vrT.lenSq() / 2 - tgt.mu / std::max(dT, 1.0);
    if (dT < tgt.soi && enT > 0) {
        st.capId = st.targetId;
        setPhase("capture");
        toast(std::string("Inserção orbital em ") + BODIES[st.capId].nome, "warn");
        st.uiCap = false;
        return;
    }
    Vec3 r, v; relTo(st.primaryId, r, v);
    const double enL = v.lenSq() / 2 - BODIES[st.primaryId].mu / r.len();
    if (enL < 0) {
        setPhase("coastApo");
        toast(std::string("Circularizando a órbita em ") + BODIES[st.primaryId].nome, "warn");
        st.uiCap = false;
        return;
    }
    toast("Sem captura possível aqui — aproxime-se de um corpo", "warn");
}

void landClick() {
    if (!BODIES[st.primaryId].solid) return;
    Vec3 r, v; relTo(st.primaryId, r, v);
    const double en = v.lenSq() / 2 - BODIES[st.primaryId].mu / r.len();
    if (en >= 0) { toast("Sem órbita ligada — faça a inserção orbital primeiro", "warn"); return; }
    setPhase("deorbit");
    toast("Desorbitando — queima suicida automática na descida", "warn");
}

void depClick() {
    st.homeId = st.primaryId;
    setPhase("ascent");
    toast(std::string("Decolando de ") + BODIES[st.primaryId].nome, "warn");
}

void setWarpIdx(int i) {
    if (i < 0 || i >= N_WARPS) return;
    st.warpIdx = i; st.warp = WARPS[i];
}

void setBurn(const char* m) {
    st.burnMode = st.burnMode == m ? "none" : m;
}
void forceBurn(const char* m) { st.burnMode = m; }

void takeControl() {
    if (st.ap) { st.ap = false; toast("Piloto automático OFF — controle manual", "warn"); }
}

void setInfFuel(bool on) {
    st.infFuel = on;
    if (on) { st.fuel = st.fuelMax; st.mass = st.dryMass + st.fuel; }
    toast(on ? "∞ Combustível infinito ATIVADO (teste)" : "Combustível infinito desativado", "warn");
}

void refuel() {
    st.fuel = st.fuelMax;
    st.mass = st.dryMass + st.fuel;
    toast("CHEAT — tanque reabastecido (somente para testes)", "warn");
}

void launch(const char* mat, int crew, double fuelT, int o2days) {
    initBodies();
    // materiais: al=22000, ti=19360, cf=16500 kg
    double dry = 22000;
    if (!strcmp(mat, "ti")) dry = 19360;
    else if (!strcmp(mat, "cf")) dry = 16500;
    st.dryMass = dry;
    st.crew = crew;
    st.fuelMax = fuelT * 1000;
    st.fuel = st.fuelMax;
    st.mass = st.dryMass + st.fuel;
    st.fMax = TWR_PAD * st.mass * G0;
    st.o2Max = st.crew * 0.84 * o2days;
    st.o2 = st.o2Max;
    // alvo = destino escolhido no menu (padrão do JS: Lua); farol de dobra
    // deixa sem alvo orbital — os marcadores usam selIsWarp+warpDestId
    st.homeId = 3; st.primaryId = 3;
    st.targetId = (st.selIsWarp && warpDest().bodyId < 0) ? 3
        : (st.destSel >= 0 && st.destSel != 3) ? st.destSel : 9;
    st.userPicked = true;
    const Body& b = BODIES[3];
    ephem(st.clock);
    st.pos.copy(BP[3]).addScaled(Vec3(1, 0, 0), b.r + 10);
    st.vel.copy(BV[3]).add(Vec3(0, 0, b.rot * b.r));
    st.thrustDir.set(1, 0, 0);
    st.freeDir.set(1, 0, 0);
    st.countT = 3;
    setPhase("count");
    toast("Contagem regressiva: 3…");
}

// ---------- progressão — XP, órbitas e missões (persistido em progress.cfg) ----------
Prog g_prog;
// XP da primeira órbita por corpo, escalonado pela dificuldade (índice BODIES)
static const int ORBIT_XP[10] = { 0, 60, 40, 10, 50, 80, 100, 150, 150, 20 };
const Mission MISSIONS[] = {
    { "PRIMEIRA ÓRBITA",    "Entrar em órbita da Terra",              25,  3, 'o' },
    { "CAMINHADA EVA",      "Fazer uma saída espacial (EVA)",         50, -1, 'e' },
    { "PISAR NA LUA",       "Pousar na Lua",                          120, 9, 'l' },
    { "ÓRBITA DE VÊNUS",    "Entrar em órbita de Vênus",              150, 2, 'o' },
    { "ÓRBITA DE MERCÚRIO", "Entrar em órbita de Mercúrio",           200, 1, 'o' },
    { "ÓRBITA DE MARTE",    "Entrar em órbita de Marte",              150, 4, 'o' },
    { "POUSO EM MARTE",     "Pousar em Marte",                        300, 4, 'l' },
    { "ÓRBITA DE JÚPITER",  "Entrar em órbita de Júpiter",            250, 5, 'o' },
    { "ÓRBITA DE SATURNO",  "Entrar em órbita de Saturno",            300, 6, 'o' },
    { "ÓRBITA DE URANO",    "Entrar em órbita de Urano",              400, 7, 'o' },
    { "ÓRBITA DE NETUNO",   "Entrar em órbita de Netuno",             400, 8, 'o' },
};
const int N_MISSIONS = (int)(sizeof(MISSIONS) / sizeof(MISSIONS[0]));
// eventos p/ a UI (toast + FX de partículas): fila simples de até 4
static char   g_evtName[4][80]; static int g_evtXp[4];
static bool   g_evtAch[4]; static int g_evtN = 0;
static void progEvt(const char* name, int xp, bool ach) {
    if (g_evtN >= 4) return;
    snprintf(g_evtName[g_evtN], 80, "%s", name);
    g_evtXp[g_evtN] = xp; g_evtAch[g_evtN] = ach; g_evtN++;
}
bool progEvent(char* name, int* xp, bool* ach) {
    if (g_evtN <= 0) return false;
    snprintf(name, 80, "%s", g_evtName[0]); *xp = g_evtXp[0]; *ach = g_evtAch[0];
    for (int i = 1; i < g_evtN; i++) {
        memcpy(g_evtName[i - 1], g_evtName[i], 80);
        g_evtXp[i - 1] = g_evtXp[i]; g_evtAch[i - 1] = g_evtAch[i];
    }
    g_evtN--;
    return true;
}
void progSave() {
    FILE* f = fopen("progress.cfg", "w");
    if (!f) return;
    fprintf(f, "xp=%.2f\nunlock=%d\neva=%d\n", g_prog.xp, (int)g_prog.warpUnlocked, (int)g_prog.eva);
    for (int i = 1; i < 10; i++) fprintf(f, "orbit.%d=%d\nland.%d=%d\n", i, (int)g_prog.orbited[i], i, (int)g_prog.landed[i]);
    for (int i = 0; i < N_MISSIONS; i++) fprintf(f, "mis.%d=%d\n", i, (int)g_prog.mission[i]);
    fclose(f);
}
void progLoad() {
    FILE* f = fopen("progress.cfg", "r");
    if (!f) return;
    char k[32]; double dv; int v;
    while (fscanf(f, "%31[^=]", k) == 1) {
        if (!strcmp(k, "xp") && fscanf(f, "=%lf\n", &dv) == 1) { g_prog.xp = dv; continue; }
        if (fscanf(f, "=%d\n", &v) != 1) break;
        if (!strncmp(k, "orbit.", 6)) { const int i = atoi(k + 6); if (i >= 1 && i < 10) g_prog.orbited[i] = v; }
        else if (!strncmp(k, "land.", 5)) { const int i = atoi(k + 5); if (i >= 1 && i < 10) g_prog.landed[i] = v; }
        else if (!strncmp(k, "mis.", 4)) { const int i = atoi(k + 4); if (i >= 0 && i < N_MISSIONS) g_prog.mission[i] = v; }
        else if (!strcmp(k, "unlock")) g_prog.warpUnlocked = v;
        else if (!strcmp(k, "eva")) g_prog.eva = v;
    }
    fclose(f);
}
void progReset() {               // F3: zera XP/missões/conquista p/ re-testar
    g_prog = Prog();
    progSave();
}
// premia uma missão; se Urano+Netuno estão completos, dispara a conquista
// que libera a dobra e todos os faróis
static void progCheckAch() {
    if (g_prog.warpUnlocked) return;
    int u = -1, n = -1;
    for (int i = 0; i < N_MISSIONS; i++) {
        if (MISSIONS[i].body == 7) u = i;
        if (MISSIONS[i].body == 8) n = i;
    }
    if (u >= 0 && n >= 0 && g_prog.mission[u] && g_prog.mission[n]) {
        g_prog.warpUnlocked = true;
        g_prog.xp += 1000;
        progEvt("DESBRAVADOR DO SISTEMA EXTERIOR", 1000, true);
    }
}
static void progMission(char kind, int body) {
    for (int i = 0; i < N_MISSIONS; i++) {
        const Mission& m = MISSIONS[i];
        if (g_prog.mission[i] || m.kind != kind || m.body != body) continue;
        g_prog.mission[i] = true;
        g_prog.xp += m.xp;
        progEvt(m.nome, m.xp, false);
    }
    progCheckAch();
    progSave();
}
// chamado no postStep: órbita/pouso/EVA viram XP e completam missões
void progStep() {
    if (st.over) return;
    if (st.phase == "orbit" && st.primaryId >= 1 && st.primaryId < 10) {
        const int p = st.primaryId;
        if (!g_prog.orbited[p]) {
            g_prog.orbited[p] = true;
            g_prog.xp += ORBIT_XP[p];
            char nb[80]; snprintf(nb, sizeof nb, "PRIMEIRA ÓRBITA DE %s", BODIES[p].nome);
            progEvt(nb, ORBIT_XP[p], false);
            progSave();
        }
        progMission('o', p);
    }
    if (st.phase == "landed" && st.primaryId >= 1 && st.primaryId < 10) {
        g_prog.landed[st.primaryId] = true;
        progMission('l', st.primaryId);
    }
    if (st.eva && !g_prog.eva) {
        g_prog.eva = true;
        progMission('e', -1);
    }
}
void simReset() {
    const bool infF = st.infFuel, infO = st.infO2, nHt = st.noHeat;
    const double pm = st.probeMul;
    st = St();
    st.infFuel = infF; st.infO2 = infO; st.noHeat = nHt;
    st.probeMul = pm;
    trajHit.on = false; trajN = 0; trajMinRef = 1e300;
    ephem(0);
    // posição inicial idêntica ao boot: nave na plataforma da Terra —
    // sem isso pos=(0,0,0) deixava a nave na origem (Sol) e a câmera
    // enquadrava nave↔Terra a 1 UA, abrindo num zoom galáctico
    st.pos.copy(BP[3]).add(Vec3(BODIES[3].r + 10, 0, 0));
    st.vel.copy(BV[3]);
}

// ============================================================================
// Motor de dobra — métrica de Alcubierre (1994)
// Port de DobraEspacial/js/physics.js + js/sim.js. Unidades SI; v em fração de c.
// ============================================================================
const double C_LIGHT = 299792458.0;
const double LY_M = 9.4607304725808e15;
static constexpr double G_NEWTON = 6.67430e-11;

// destinos — port de js/data.js DESTINATIONS. Lua/Marte apontam para os corpos
// reais; os demais são faróis fixos heliocêntricos (o sistema só tem 10 corpos).
WarpDest WARP_DESTS[] = {
    // id          nome                        nota                             corpo  distância (m)   ângulo  raio visual  GM (m³/s²)      cor
    { "lua",       "Lua",                     "1,28 s-luz — corpo real",        9,   0,           0,    0,       0,              0x000000 },
    { "marte",     "Marte",                   "~12,5 min-luz — corpo real",     4,   0,           0,    0,       0,              0x000000 },
    { "plutao",    "Plutão",                  "~5,5 h-luz — anão gelado",      -1,   5.913e12,    3.50, 1.19e6,  8.696e11,       0xcbb59a },
    { "proxima",   "Proxima Centauri",        "4,25 al — estrela mais próxima",-1,   4.2465*LY_M, 0.55, 1.07e7,  0.1221*MU_SUN,  0xff8050 },
    { "alfacen",   "Alpha Centauri",          "4,37 al — sistema triplo",      -1,   4.37*LY_M,   0.95, 1.30e7,  2.0*MU_SUN,     0xffd9a0 },
    { "sirius",    "Sirius",                  "8,61 al — mais brilhante do céu",-1,  8.611*LY_M,  1.70, 1.46e7,  3.06*MU_SUN,    0xd0e2ff },
    { "vega",      "Vega",                    "25,0 al — antiga estrela polar",-1,   25.04*LY_M,  2.40, 2.10e7,  2.14*MU_SUN,    0xa8c8ff },
    { "betelgeuse","Betelgeuse",              "548 al — supergigante vermelha",-1,   548.0*LY_M,  3.20, 6.40e8,  16.5*MU_SUN,    0xff5838 },
    { "centro",    "Centro Galáctico",        "26.673 al — Sgr A*",            -1,   26673.0*LY_M,4.30, 1.50e10, 4.15e6*MU_SUN,  0xff9fd0, 0 },
    { "andromeda", "Andrômeda (M31)",         "2,54 Mal — galáxia espiral",    -1,   2.537e6*LY_M,5.30, 7.50e10, 1.2e12*MU_SUN,  0xcfa8ff, 0 },
    // Gaia BH3 — buraco negro estelar mais massivo conhecido na Via Láctea
    // (33 M☉, binário adormecido em Aquila, medido pela sonda Gaia/EDR3 em
    // 2024 a 590 pc ≈ 1.926 al). horiz = r_s ≈ 97,5 km;
    // rVis aqui é o raio externo do disco de acreção residual (~22 r_s)
    { "gaiabh3",   "Gaia BH3",                "1.926 al — buraco negro, 33 M☉",-1,   1926.0*LY_M, 2.85, 2.20e6,  33.0*MU_SUN,    0x9fd4ff,
      2 * 33.0 * 1.3271244e20 / (299792458.0 * 299792458.0), 1.0e8 },
};
const int N_WARP_DESTS = (int)(sizeof(WARP_DESTS) / sizeof(WARP_DESTS[0]));

// f(r) = [tanh σ(r+R) − tanh σ(r−R)] / 2 tanh σR — degrau suave: 1 dentro, 0 fora
double alcF(double r, double R, double sigma) {
    const double tR = std::tanh(sigma * R);
    if (tR == 0) return 0;
    return (std::tanh(sigma * (r + R)) - std::tanh(sigma * (r - R))) / (2 * tR);
}

// df/dr (1/m) — só a casca contribui
double alcFDr(double r, double R, double sigma) {
    const double tR = std::tanh(sigma * R);
    if (tR == 0) return 0;
    const double c1 = std::cosh(sigma * (r + R)), c2 = std::cosh(sigma * (r - R));
    return sigma * (1 / (c1 * c1) - 1 / (c2 * c2)) / (2 * tR);
}

// θ = v_s (x_s/r_s)·f′(r_s) — expansão do volume: <0 à frente, >0 atrás (1/m)
double alcTheta(double xs, double r, double vFrac, double R, double sigma) {
    if (r < 1e-12) return 0;
    return vFrac * (xs / r) * alcFDr(r, R, sigma);
}

// ρ_E = −(c⁴/8πG)·v²·(ρ²/4r²)·f′²  (J/m³) — sempre negativa: matéria exótica
double alcRhoE(double xs, double rho, double vFrac, double R, double sigma) {
    const double r = std::sqrt(xs * xs + rho * rho);
    if (r < 1e-12) return 0;
    const double fp = alcFDr(r, R, sigma);
    return -(C_LIGHT * C_LIGHT * C_LIGHT * C_LIGHT) / (8 * PI * G_NEWTON)
         * vFrac * vFrac * (rho * rho / (4 * r * r)) * fp * fp;
}

// integral numérica da energia exótica (dV = 2πρ dρ dx, malha 220×140) → kg (E/c²)
double alcExoticKg(double R, double sigma, double vFrac) {
    if (vFrac == 0) return 0;
    const double xMax = 3 * R, rhoMax = 3 * R;
    const int nx = 220, nr = 140;
    const double dx = 2 * xMax / nx, dr = rhoMax / nr;
    double E = 0;
    for (int i = 0; i < nx; i++) {
        const double xs = -xMax + (i + 0.5) * dx;
        for (int j = 0; j < nr; j++) {
            const double rho = (j + 0.5) * dr;
            E += alcRhoE(xs, rho, vFrac, R, sigma) * 2 * PI * rho * dr * dx;
        }
    }
    return E / (C_LIGHT * C_LIGHT);   // kg (negativo)
}

// fator de dobra estilo Star Trek: v = w³c
double warpFactor(double vFrac) { return std::cbrt(std::max(vFrac, 0.0)); }

const WarpDest& warpDest() { return WARP_DESTS[st.warpDestId]; }

Vec3 warpDestPosI(int i) {
    const WarpDest& d = WARP_DESTS[i];
    if (d.bodyId >= 0) return BP[d.bodyId];
    return Vec3(std::cos(d.ang) * d.dist, 0, std::sin(d.ang) * d.dist);
}
Vec3 warpDestPos() { return warpDestPosI(st.warpDestId); }

// SOI estimada do farol pela fórmula de Laplace r·(m/M)^(2/5) —
// Plutão ≈ 0,02 UA, as estrelas sempre >30 UA
double warpDestSOI(const WarpDest& d) {
    if (d.bodyId >= 0) return BODIES[d.bodyId].soi;
    return d.dist * std::pow(std::max(d.mu, 1.0) / MU_SUN, 0.4);
}

// raio de desengate da dobra — a nave para a warpSafeR·0.5 do centro.
// Estrelas: a chegada É o limite térmico seguro — parada onde o casco
// equilibra ~60 °C (o suporte de vida rejeita até ~80 °C); aproximar mais
// é só a motor, com alertas. O rArr explícito só pode afastar, nunca letal.
double warpSafeR(const WarpDest& d) {
    if (d.bodyId >= 0) return std::max(BODIES[d.bodyId].r * 8.0, 2e7);
    const double teff = starTempK(d);
    if (teff > 0) {
        double r = 2.0 * d.rVis * teff * teff / (2.0 * 333 * 333);
        r = std::max(r, d.mu / (0.3 * C_LIGHT * 0.3 * C_LIGHT) * 1.2);  // órbita subluminal
        if (d.rArr > 0) r = std::max(r, d.rArr);
        return r;
    }
    if (d.rArr > 0) return d.rArr;                                     // BH3: 1e8 → 50 mil km
    double r = std::max(d.rVis * 20.0, std::min(30.0 * AU, warpDestSOI(d) * 0.5));
    return std::max(r, d.mu / (0.3 * C_LIGHT * 0.3 * C_LIGHT) * 1.2);    // órbita subluminal
}

// zona de influência do farol: dentro dela ele vira o primário local
double primZone(const WarpDest& d) { return std::min(30.0 * AU, warpDestSOI(d)); }

// farol que domina a gravidade local (o de maior aceleração dentro da zona)
int findBeaconPrim() {
    int best = -1; double bestA = 0;
    for (int i = 0; i < N_WARP_DESTS; i++) {
        const WarpDest& wd = WARP_DESTS[i];
        if (wd.bodyId >= 0 || wd.mu <= 0) continue;
        const double dd = st.pos.dist(warpDestPosI(i));
        if (dd > primZone(wd)) continue;
        const double a = wd.mu / (dd * dd);
        if (a > bestA) { bestA = a; best = i; }
    }
    return best;
}

// corpo efetivo para telemetria/elementos — farol sintetizado como Body
const Body& primBody() {
    if (st.primBcn < 0) return BODIES[st.primaryId];
    static Body bcBody;
    const WarpDest& wd = WARP_DESTS[st.primBcn];
    const bool bh = wd.horiz > 0;
    const bool star = wd.mu > 1e18 && !bh;
    bcBody.id = wd.id; bcBody.nome = wd.nome;
    bcBody.mu = wd.mu; bcBody.r = bh ? wd.horiz : wd.rVis;
    bcBody.a = wd.dist; bcBody.T = 0; bcBody.omega = 0;
    bcBody.parent = -1; bcBody.rot = 0; bcBody.ang0 = wd.ang;
    bcBody.solid = false; bcBody.giant = false;
    bcBody.color = wd.color;
    bcBody.rho0 = 0; bcBody.H = 0;
    bcBody.atmo = star ? "plasma estelar" : (bh ? "—" : nullptr);
    bcBody.eva = "n";
    bcBody.evaWhy = star ? "fotosfera incineradora"
                  : bh ? "horizonte de eventos — quem entra não sai"
                  : "sem suporte à EVA";
    bcBody.temp = nullptr;
    bcBody.soi = warpDestSOI(wd); bcBody.landAlt = 0;
    return bcBody;
}
Vec3 primPosEff() { return st.primBcn >= 0 ? warpDestPosI(st.primBcn) : BP[st.primaryId]; }
Vec3 primVelEff() { return st.primBcn >= 0 ? Vec3(0, 0, 0) : BV[st.primaryId]; }
void relToPrim(Vec3& r, Vec3& v) { r.copy(st.pos).sub(primPosEff()); v.copy(st.vel).sub(primVelEff()); }

double warpRemainingM() { return st.freeNav ? HUGE_VAL : st.pos.dist(warpDestPos()); }

void warpEngage() {
    if (st.phase == "pre" || st.phase == "count" || st.phase == "landed" || st.over) {
        toast("Dobra indisponível agora — decole primeiro", "bad");
        return;
    }
    if (st.warpArrived) { st.warpArrived = false; st.warpDistM = 0; }
    st.warpDist0 = warpRemainingM();
    st.warpOn = true;
    if (st.freeNav) {
        // dobra livre — o rumo é a velocidade no instante do engate (a nave
        // "aponta" pela trajetória); travado aqui, segue linha reta
        if (st.vel.lenSq() > 1) st.warpDir.copy(st.vel).norm();
        else if (st.thrustDir.lenSq() > 1e-3) st.warpDir.copy(st.thrustDir).norm();
        toast(std::string("Bolha engajada — rumo livre · v = ") + std::to_string((int)st.warpVTarget) + "c", "warn");
        return;
    }
    toast(std::string("Bolha engajada — alvo v = ") + std::to_string((int)st.warpVTarget) + "c · " + warpDest().nome, "warn");
}

void warpDisengage() {
    st.warpOn = false;
    toast("Bolha desengatada — decaimento do campo", "warn");
}

// Avança a dobra. sim = segundos de simulação do frame, dtReal = segundos reais
// (a rampa de v segue o tempo real como no JS).
void updateWarp(double sim, double dtReal) {
    const double goal = st.warpOn ? st.warpVTarget : 0;
    const double rate = st.warpOn ? 0.6 : 0.9;         // desengate mais rápido
    st.warpV += (goal - st.warpV) * std::min(1.0, rate * dtReal);
    if (std::fabs(st.warpV - goal) < 1e-4) st.warpV = goal;

    if (st.warpV > 0 && !st.warpArrived) {
        if (st.freeNav) {
            // rumo livre — linha reta na direção travada no engate; nunca
            // "chega": o piloto desengata quando quiser (estrelas no caminho
            // ainda puxam gravidade e podem incinerar — física normal)
            const double ds = st.warpV * C_LIGHT * sim;
            st.pos.addScaled(st.warpDir, ds);
            st.warpDistM += ds;
            st.warpT += sim;
        } else {
        // rumo corrigido a cada passo para o destino (concessão de gameplay —
        // no JS o curso é uma linha reta; aqui o alvo pode estar em órbita)
        Vec3 to; to.copy(warpDestPos()).sub(st.pos);
        const double rem = to.len();
        if (rem > 1) st.warpDir.copy(to).mul(1.0 / rem);

        // chegada — a dobra SÓ desengata onde é seguro: warpSafeR já inclui o
        // piso térmico das estrelas (~60 °C de equilíbrio de casco). Em warp
        // de tempo alto um passo cobre ~1e13 m: capar o deslocamento na borda
        // do limiar para não saltar sobre o destino
        const WarpDest& d = warpDest();
        const double rArr = warpSafeR(d);
        double ds = st.warpV * C_LIGHT * sim;         // metros (tempo sim)
        if (rem <= ds + rArr * 0.9) ds = std::max(0.0, rem - rArr * 0.5);
        st.pos.addScaled(st.warpDir, ds);
        st.warpDistM += ds;
        st.warpT += sim;

        if (st.pos.dist(warpDestPos()) <= rArr) {
            st.warpArrived = true;
            st.warpOn = false;
            // solta a bolha de uma vez: a gravidade do destino só volta
            // com warpV < 0,5 — deixar decair de ~mil c devagar deixava a
            // nave balística por milhões de s-sim e ela escapava do poço
            st.warpV = 0.4;
            if (d.bodyId >= 0) {
                // inserção orbital como nos faróis — chegar co-movendo (vel
                // relativa zero) deixava a nave despencar no corpo: em
                // timewarp alto a queda de ~20 mil km fechava num frame e a
                // missão terminava em IMPACTO logo após "Destino alcançado"
                const Body& b = BODIES[d.bodyId];
                Vec3 u; u.copy(warpDestPos()).sub(st.pos);
                const double rr = std::max(b.r + 1.0, u.len()); u.mul(1.0 / rr);
                const double vc = std::sqrt(b.mu / rr);
                st.vel.copy(BV[d.bodyId]);
                st.vel.x -= u.z * vc; st.vel.z += u.x * vc;
                st.primaryId = d.bodyId;
                st.targetId = d.bodyId;
                st.primBcn = -1;
                if (phaseIs({ "cruise","escape","tWait","tBurn" })) setPhase("orbit");
                char ob[160];
                std::snprintf(ob, sizeof ob, "Órbita circular a %.0f km — %s", (rr - b.r) / 1e3, b.nome);
                toast(ob, "warn");
            } else if (d.mu > 0) {
                // inserção orbital: velocidade circular no raio de chegada,
                // tangente no plano eclíptico — antes a nave parava em vel=0
                // e despencava no poço, saindo estilingada pelo centro
                Vec3 u; u.copy(warpDestPos()).sub(st.pos);
                const double rr = std::max(1.0, u.len()); u.mul(1.0 / rr);
                const double vc = std::sqrt(d.mu / rr);
                st.vel.set(-u.z * vc, 0, u.x * vc);
                st.primBcn = st.warpDestId;
                if (phaseIs({ "cruise","escape","tWait","tBurn" })) setPhase("orbit");
                char ob[160];
                if (rr < 0.05 * AU)
                    std::snprintf(ob, sizeof ob, "Órbita circular a %.0f km — %s", rr / 1e3, d.nome);
                else
                    std::snprintf(ob, sizeof ob, "Órbita circular a %.1f UA — %s", rr / AU, d.nome);
                toast(ob, "warn");
                if (starTempK(d) > 0)
                    toast("Desengate no limite térmico seguro — aproximar mais é por sua conta", "warn");
            } else {
                st.vel.set(0, 0, 0);                  // farol: para no espaço
            }
            toast(std::string("Destino alcançado: ") + d.nome, "warn");
        }
        }
    }

    // energia exótica ∝ v² → zero inativa; recalcula quando v estabiliza
    progStep();

    if (st.warpV < 0.005) st.exoticKg = 0;
    else if (st.warpOn && std::fabs(st.warpV - st.warpVTarget) < 0.5
             && std::fabs(st.warpV - st._exKey) > 0.01) {
        st._exKey = st.warpV;
        st.exoticKg = alcExoticKg(st.warpR, 4.0 / st.warpShellM, st.warpV);
    }
}
