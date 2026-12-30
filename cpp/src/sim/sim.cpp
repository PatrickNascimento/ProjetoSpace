// sim.cpp — componente do ProjetoSpace (extraído de sim.cpp)
#include "../sim.h"
#include "sim_internal.h"

// sim.cpp — port fiel do núcleo de simulação de js/main.js
#include "sim.h"
#include <cstdio>

// ---------- corpos do sistema ----------
// a = semi-eixo (m), T = período (s), r = raio (m) — mesmos valores do JS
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

