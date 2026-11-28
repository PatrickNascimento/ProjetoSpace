// simtest.cpp — harness console: repete o fluxo de test/sim_test.js
// uso: simtest [warpIdx]   (padrão 10 = ×500000)
#include "sim.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <string>

static std::string fmtMet(double s) {
    int d = (int)(s / 86400); s -= d * 86400;
    int h = (int)(s / 3600); s -= h * 3600;
    int m = (int)(s / 60); s -= m * 60;
    char buf[64];
    if (d) std::snprintf(buf, sizeof buf, "T+ %dd %02d:%02d:%02d", d, h, m, (int)s);
    else std::snprintf(buf, sizeof buf, "T+ %02d:%02d:%02d", h, m, (int)s);
    return buf;
}

static std::vector<std::string> allToasts;

static void tracePhase(const char* p) {
    ephem(st.clock);
    const Vec3& r = relTo_r(st.primaryId);
    const Vec3& v = relTo_v(st.primaryId);
    const Orb el = orbElems(r, v, BODIES[st.primaryId].mu);
    char rp[32], ra[32];
    if (el.bound) {
        std::snprintf(rp, sizeof rp, "%.1fkm", (el.rp - BODIES[st.primaryId].r) / 1e3);
        std::snprintf(ra, sizeof ra, "%.1fkm", (el.ra - BODIES[st.primaryId].r) / 1e3);
    } else { strcpy(rp, "—"); strcpy(ra, "esc"); }
    std::printf("    [trace] phase→%s clock=%.0f met=%.0f | prim=%s e=%.4f rp=%s ra=%s alt=%.1fkm v=%.2fkm/s\n",
        p, st.clock, st.met, BODIES[st.primaryId].id, el.e, rp, ra,
        (r.len() - BODIES[st.primaryId].r) / 1e3, v.len() / 1e3);
}

int main(int argc, char** argv) {
    const int warpIdx = argc > 1 ? atoi(argv[1]) : 10;
    const char* destId = argc > 2 ? argv[2] : "moon";
    const int o2days = argc > 3 ? atoi(argv[3]) : 15;
    const int dest = bodyIdx(destId);
    if (dest < 0) { std::fprintf(stderr, "destino inválido: %s\n", destId); return 2; }

    onToast = [](const std::string& m, const char*) { allToasts.push_back(m); };
    onPhaseChange = [](const char* p) { tracePhase(p); };

    // sanidade das efemérides em t=0: Terra ~29,8 km/s, Lua ~1,02 km/s rel. à Terra
    ephem(0);
    std::printf("[eph] earth pos=(%.4e,%.4e) |v|=%.1f m/s | moon pos=(%.4e,%.4e) |v_rel|=%.1f m/s d_em=%.1f km\n",
        BP[3].x, BP[3].z, BV[3].len(), BP[9].x, BP[9].z,
        std::hypot(BV[9].x - BV[3].x, BV[9].z - BV[3].z),
        std::hypot(BP[9].x - BP[3].x, BP[9].z - BP[3].z) / 1e3);

    // mesmo boot do harness JS: lançar com os defaults e ir para o warp pedido
    launch("al", 3, 500, o2days);
    st.destSel = dest;
    setWarpIdx(warpIdx);

    const char* PHASE_PT[] = { "PRÉ-LANÇAMENTO","CONTAGEM","SUBIDA","ARCO BALÍSTICO","CIRCULARIZAÇÃO","EM ÓRBITA",
        "ESCAPANDO DA SOI","AGUARDANDO JANELA","QUEIMA DE TRANSFERÊNCIA","CRUZEIRO INTERPLANETÁRIO",
        "INSERÇÃO ORBITAL","DESORBITANDO","DESCIDA — ATERRISSAGEM","NA SUPERFÍCIE","MISSÃO PERDIDA" };
    const char* PHKEYS[] = { "pre","count","ascent","coastApo","circ","orbit","escape","tWait","tBurn",
        "cruise","capture","deorbit","descent","landed","dead" };
    auto phasePt = [&](const std::string& k) -> const char* {
        for (int i = 0; i < 15; i++) if (k == PHKEYS[i]) return PHASE_PT[i];
        return k.c_str();
    };

    std::printf("warp: ×%d\nfase | corpo | MET(d) | evento\n", WARPS[warpIdx]);
    std::printf("%s | %s | %s\n", phasePt(st.phase), BODIES[st.primaryId].nome, fmtMet(st.met).c_str());

    std::string lastPhase = st.phase, lastBody = BODIES[st.primaryId].nome;
    int frames = 0;
    const int MAX_FRAMES = argc > 4 ? atoi(argv[4]) : 900000;
    std::string result = "TIMEOUT";

    while (frames++ < MAX_FRAMES) {
        simStep(0.1);                       // 100 ms reais por frame, como no raf do teste
        // updateTraj na cadência do loop de render (2 s real em warp alto)
        if (frames % (st.warp > 5000 ? 20 : 5) == 0) updateTraj();

        const char* ph = phasePt(st.phase);
        const char* bd = BODIES[st.primaryId].nome;
        if (frames % 50 == 0) {
            const Vec3& r = relTo_r(st.primaryId);
            const Vec3& v = relTo_v(st.primaryId);
            const Orb el = orbElems(r, v, BODIES[st.primaryId].mu);
            char apo[32], peri[32];
            if (el.bound) {
                std::snprintf(apo, sizeof apo, "%.1f km", (el.ra - BODIES[st.primaryId].r) / 1e3);
                std::snprintf(peri, sizeof peri, "%.1f km", (el.rp - BODIES[st.primaryId].r) / 1e3);
            } else { strcpy(apo, "escape"); strcpy(peri, "—"); }
            std::printf("   ... f%d %s | %s | %s | apo=%s peri=%s fuel=%.1f thr=%.2f warp=%d\n",
                frames, ph, bd, fmtMet(st.met).c_str(), apo, peri, st.fuel, st.thrCmd, st.warp);
        }
        if (st.phase != lastPhase || bd != lastBody) {
            std::printf("%s | %s | %s\n", ph, bd, fmtMet(st.met).c_str());
            lastPhase = st.phase; lastBody = bd;
        }
        if (!st.ovTitle.empty()) {
            result = "FALHOU: " + st.ovMsg;
            std::printf("    [fail] prim=%s pos=(%.3e,%.3e) vel=(%.0f,%.0f)\n",
                BODIES[st.primaryId].id, st.pos.x, st.pos.z, st.vel.x, st.vel.z);
            break;
        }
        if (st.primaryId == dest && st.phase == "orbit") {
            result = std::string("OK — em órbita de ") + destId;
            break;
        }
    }

    std::printf("\ntoasts:\n");
    for (const auto& t : allToasts) std::printf("  • %s\n", t.c_str());
    const Vec3& r = relTo_r(st.primaryId);
    std::printf("\n%s — %d frames, MET %s, alt %.3f km\n",
        result.c_str(), frames, fmtMet(st.met).c_str(),
        (r.len() - BODIES[st.primaryId].r) / 1e3);
    return result[0] == 'O' ? 0 : 1;
}
