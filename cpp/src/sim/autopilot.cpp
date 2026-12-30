// autopilot.cpp — componente do ProjetoSpace (extraído de sim.cpp)
#include "../sim.h"
#include "sim_internal.h"

static bool phaseIn(const char* list[], int n) {
    for (int i = 0; i < n; i++) if (st.phase == list[i]) return true;
    return false;
}
bool phaseIs(std::initializer_list<const char*> l) {
    for (const char* p : l) if (st.phase == p) return true;
    return false;
}

// correção de cruzeiro por propagação real: prevê a costa e anula o vetor de
// erro da aproximação máxima ao alvo com Δv (Newton 2×2 por diferenças
// finitas) — o mesmo solver do caso 'cruise' do JS
static Cmd cruiseSolve(const Vec3& relR, const Vec3& relV, const Body& prim) {
    const Body& tb = BODIES[st.targetId];
    if (std::isfinite(tb.soi) && st.pos.dist(BP[st.targetId]) <= tb.soi * 0.85) { st._cruiseWhy = 1; return {}; }
    // solver Newtoniano a cada ~90 s sim — a cadência vem ANTES da previsão:
    // predictFrom custa ~10 mil iterações p/ alvos solares (Netuno); avaliar
    // por chunk congelava o frame inteiro em warp alto
    if (st.clock - st._cruiseAt < 90) {
        if (st.thrCmd > 0) { Cmd c; c.thr = st.thrCmd; return c; }
        st._cruiseWhy = 4; return {};
    }
    st._cruiseAt = st.clock;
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
            // reavalia a previsão de costa durante a queima — alvos solares
            // (Netuno: ~10 mil iterações por previsão) espaçam a cadência,
            // senão o frame congela em warp alto
            const double pmCad = tgt.parent == 0 ? 120.0 : 3.0;
            PM pm;
            if (st.clock - st._pmAt >= pmCad || !st._pmLastOk) {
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
