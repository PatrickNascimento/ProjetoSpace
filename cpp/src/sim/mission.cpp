// mission.cpp — componente do ProjetoSpace (extraído de sim.cpp)
#include "../sim.h"
#include "sim_internal.h"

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
