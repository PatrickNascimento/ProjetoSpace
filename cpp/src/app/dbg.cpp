// app/dbg.cpp — hooks de depuração por variável de ambiente
// (SPACE_AUTOSHOT/BODYSHOT/WARPSHOT/MENUSHOT/ESC/FLYTEST/SPLASHSHOT)
#include "dbg.h"

// ---------- validação do voo manual (SPACE_FLYTEST + SPACE_FLYMANUAL) ----------
// roda no loop real: AP leva à órbita; depois, com o piloto DESLIGADO, queima
// em cada direção pelos mesmos caminhos do jogador (teclas/botões) e mede o Δv
template <class F> static void flyManual(FILE*& ff, double realT, F status) {
    static int stage = 0; static double t0 = 0; static Vec3 v0; static Vec3 r0;
    static int okN = 0, badN = 0;
    auto rel = [&](Vec3& r, Vec3& v) { r = relTo_r(st.primaryId); v = relTo_v(st.primaryId); };
    auto begin = [&](const char* what) {
        rel(r0, v0); t0 = realT;
        fprintf(ff, "  [manual] %s\n", what); fflush(ff);
    };
    auto check = [&](const char* name, double got, bool ok) {
        fprintf(ff, "  [manual] %-34s %+9.2f m/s  %s\n", name, got, ok ? "OK" : "FALHOU");
        fflush(ff); (ok ? okN : badN)++;
    };
    auto act = [&](const char* n) {
        if (!uiTestAct(n)) { fprintf(ff, "  [manual] BOTAO AUSENTE NA TELA: %s\n", n); fflush(ff); badN++; }
    };
    Vec3 r, v; rel(r, v);
    const double el = realT - t0;
    switch (stage) {
    case 0:   // AP até a órbita
        if (st.warpIdx != 3) setWarpIdx(3);
        if (st.phase == "orbit" || st.phase == "tWait") {
            setWarpIdx(0);
            onKey('P', true); onKey('P', false);                 // piloto automático OFF
            onKey('X', true); onKey('X', false);                 // corta/zera tudo → fase 'orbit' manual
            fprintf(ff, "  [manual] em órbita, ap=%d phase=%s burnMode=%s\n", (int)st.ap, st.phase.c_str(), st.burnMode.c_str());
            stage = 1; t0 = realT;
        }
        break;
    case 1:   // PRÓ-GRADE via botão + acelerador 100% (Z)
        if (el > 0.5) { act("pro"); onKey('Z', true); onKey('Z', false); begin("PRÓ-GRADE 100% por 2 s"); stage = 2; }
        break;
    case 2:
        if (el > 1.0 && el < 1.1) gfxScreenshot("shot_manual_burn.png");
        if (el > 2) { check("pró-grade: Δ|v|", v.len() - v0.len(), v.len() - v0.len() > 5); onKey('X', true); onKey('X', false); stage = 3; t0 = realT; }
        break;
    case 3:   // RETRÓGRADO
        if (el > 0.5) { act("retro"); onKey('Z', true); onKey('Z', false); begin("RETRÓGRADO 100% por 2 s"); stage = 4; }
        break;
    case 4:
        if (el > 2) { check("retrógrado: Δ|v|", v.len() - v0.len(), v.len() - v0.len() < -5); onKey('X', true); onKey('X', false); stage = 5; t0 = realT; }
        break;
    case 5:   // RADIAL ↑ (para fora)
        if (el > 0.5) { act("radOut"); onKey('Z', true); onKey('Z', false); begin("RADIAL ↑ 100% por 2 s"); stage = 6; }
        break;
    case 6:
        if (el > 2) {
            const double vr0 = v0.dot(r0.normed()), vr1 = v.dot(r.normed());
            check("radial ↑: Δv radial", vr1 - vr0, vr1 - vr0 > 5);
            onKey('X', true); onKey('X', false); stage = 7; t0 = realT;
        }
        break;
    case 7:   // RADIAL ↓ (para dentro)
        if (el > 0.5) { act("radIn"); onKey('Z', true); onKey('Z', false); begin("RADIAL ↓ 100% por 2 s"); stage = 8; }
        break;
    case 8:
        if (el > 2) {
            const double vr0 = v0.dot(r0.normed()), vr1 = v.dot(r.normed());
            check("radial ↓: Δv radial", vr1 - vr0, vr1 - vr0 < -5);
            onKey('X', true); onKey('X', false); stage = 9; t0 = realT;
        }
        break;
    case 9:   // LIVRE: gira 1 s com a seta e queima — o empuxo segue o nariz
        if (el > 0.5) { act("free"); onKey(VK_RIGHT, true); begin("LIVRE: girando → por 0,6 s"); stage = 10; }
        break;
    case 10:
        if (el > 0.6) { onKey(VK_RIGHT, false); onKey('Z', true); onKey('Z', false); begin("LIVRE: queima 100% por 2 s"); stage = 11; }
        break;
    case 11:
        if (el > 2) {
            // Δv do motor = Δv total − queda livre (g·t na direção −r̂)
            const double g0 = BODIES[st.primaryId].mu / r0.lenSq();
            Vec3 dv = v - v0; dv.addScaled(r0.normed(), g0 * el);
            const double dvm = dv.len();
            const double cosA = dvm > 0 ? dv.normed().dot(st.freeDir) : 0;
            check("livre: |Δv|", dvm, dvm > 5);
            check("livre: alinhamento Δv·nariz (×100)", cosA * 100, cosA > 0.5);
            const double ang = std::acos(std::max(-1.0, std::min(1.0, st.freeDir.dot(v0.normed())))) * 57.3;
            check("livre: nariz girou (graus do pró-grade)", ang, ang > 20);
            onKey('X', true); onKey('X', false); stage = 12; t0 = realT;
        }
        break;
    case 12:  // cabine: ↓ = retrógrado, ESPAÇO segurado = 30%
        if (el > 0.5) {
            onKey('V', true); onKey('V', false);
            onKey(VK_DOWN, true); onKey(VK_DOWN, false);
            onKey(VK_SPACE, true); begin("CABINE: ↓ retrógrado + ESPAÇO segurado 2 s"); stage = 13;
            fprintf(ff, "  [manual] cabine após ↓: burnMode=%s sasMode=%s\n", st.burnMode.c_str(), st.sasMode.c_str());
        }
        break;
    case 13:
        if (el > 1.0 && el < 1.1) gfxScreenshot("shot_cockpit_burn.png");
        if (el > 2) {
            fprintf(ff, "  [manual] cabine: burnMode=%s thr=%.2f ap=%d\n", st.burnMode.c_str(), st.thrCmd, (int)st.ap);
            onKey(VK_SPACE, false);
            check("cabine ↓+espaço: Δ|v|", v.len() - v0.len(), v.len() - v0.len() < -1);
            stage = 14; t0 = realT;
        }
        break;
    case 14:  // soltar o espaço corta o motor
        if (el > 0.4) {
            check("soltar ESPAÇO: empuxo (×100)", st.thrCmd * 100, st.thrCmd == 0);
            onKey(VK_UP, true); onKey(VK_UP, false);
            onKey(VK_SPACE, true); begin("CABINE: ↑ pró-grade + ESPAÇO 2 s"); stage = 15;
        }
        break;
    case 15:
        if (el > 2) {
            onKey(VK_SPACE, false);
            check("cabine ↑+espaço: Δ|v|", v.len() - v0.len(), v.len() - v0.len() > 1);
            // girar na cabine → modo livre a partir da vista; impulso segue o nariz
            onKey(VK_LEFT, true); stage = 151; t0 = realT;
        }
        break;
    case 151:
        if (el > 0.5) {
            onKey(VK_LEFT, false);
            fprintf(ff, "  [manual] cabine após ←: burnMode=%s sasMode=%s\n", st.burnMode.c_str(), st.sasMode.c_str());
            check("cabine ←: modo livre (1=sim)", st.burnMode == "free" ? 1 : 0, st.burnMode == "free");
            onKey(VK_SPACE, true); begin("CABINE: girou ← + ESPAÇO 1,5 s"); stage = 152;
        }
        break;
    case 152:
        if (el > 0.8 && el < 0.9) gfxScreenshot("shot_cockpit_free.png");
        if (el > 1.5) {
            onKey(VK_SPACE, false);
            const double g0 = BODIES[st.primaryId].mu / r0.lenSq();
            Vec3 dv = v - v0; dv.addScaled(r0.normed(), g0 * el);
            const double cosA = dv.len() > 0 ? dv.normed().dot(st.freeDir) : 0;
            check("cabine livre: Δv·nariz (×100)", cosA * 100, cosA > 0.9);
            onKey('V', true); onKey('V', false);
            st.sas = true;
            stage = 155; t0 = realT;
        }
        break;
    case 155: // SAS: cada modo aponta o nariz para onde deve (botões já redesenhados)
        if (el > 0.3) { act("sas:retro"); stage = 16; t0 = realT; }
        break;
    case 16:
        if (el > 0.3) {
            check("SAS RETRO: nariz·v̂ (×100)", st.freeDir.dot(v.normed()) * 100, st.freeDir.dot(v.normed()) < -0.99);
            act("sas:radout"); stage = 17; t0 = realT;
        }
        break;
    case 17:
        if (el > 0.3) {
            check("SAS R.OUT: nariz·r̂ (×100)", st.freeDir.dot(r.normed()) * 100, st.freeDir.dot(r.normed()) > 0.99);
            act("sas:tgt"); stage = 18; t0 = realT;
        }
        break;
    case 18:
        if (el > 0.3) {
            const Vec3 to = (BP[st.targetId] - st.pos).normed();
            check("SAS ALVO: nariz·alvo (×100)", st.freeDir.dot(to) * 100, st.freeDir.dot(to) > 0.99);
            // ESC abre o menu e pausa; ESC de novo volta
            const double c0 = st.clock;
            onKey(VK_ESCAPE, true); onKey(VK_ESCAPE, false);
            check("ESC abre o menu (1=aberto)", uiPause ? 1 : 0, uiPause);
            v0.set(c0, 0, 0); stage = 19; t0 = realT;
        }
        break;
    case 19:
        if (el > 0.5 && el < 0.6) gfxScreenshot("shot_pause.png");
        if (el > 1) {
            check("pausa: relógio parado (Δclock)", st.clock - v0.x, st.clock == v0.x);
            onKey(VK_ESCAPE, true); onKey(VK_ESCAPE, false);
            check("ESC fecha o menu (0=fechado)", uiPause ? 1 : 0, !uiPause);
            stage = 20; t0 = realT;
        }
        break;
    case 20:
        if (el > 0.5) {
            fprintf(ff, "MANUAL: %d OK, %d FALHOU\n", okN, badN);
            status(badN ? "FALHOU" : "OK");
            fclose(ff); ff = nullptr;
            PostQuitMessage(0);
        }
        break;
    }
}

void dbgTick(double dt) {
        // debug visual: SPACE_AUTOSHOT grava PNGs com zooms variados
        static int frameNo = 0, shotIdx = 0;
        static const bool autoshot = getenv("SPACE_AUTOSHOT") != nullptr;
        if (autoshot) {
            frameNo++;
            static const double DZ[] = { 200, 5, 0.5, 2000, 20000000, 0.5 };
            static const int AT[] = { 60, 120, 180, 240, 300, 330 };
            if (shotIdx < 6 && frameNo == AT[shotIdx]) {
                camDist = DZ[shotIdx];
                char p[64]; snprintf(p, sizeof p, "shot_auto_%d.png", shotIdx);
                frameNo++; gfxFrame(dt); uiDraw();
                gfxScreenshot(p);
                shotIdx++;
            }
        }
        // debug visual: SPACE_BODYSHOT=<corpo> foca um corpo e captura um PNG
        static const char* bodyShot = getenv("SPACE_BODYSHOT");
        if (bodyShot) {
            static int fn2 = 0;
            fn2++;
            if (fn2 == 2) {
                char nm[64], extra[16] = ""; double dd = 400;
                sscanf(bodyShot, "%63[^,],%lf,%15s", nm, &dd, extra);
                camFocus = bodyIdx(nm); st.autoCam = false; camDist = dd; camPitch = 0.3; camYaw = 2.4;
                if (!strcmp(extra, "cp")) st.cockpit = true;
                if (strstr(bodyShot, "esc")) uiPause = true;
                if (strstr(bodyShot, "norb")) gfxShowOrbits = false;
            }
            if (fn2 == 150) { gfxScreenshot("shot_body.png"); PostQuitMessage(0); }
        }
        // debug visual: SPACE_WARPSHOT=<dest>[,v=N][,eng] — painel de dobra (+bolha)
        if (getenv("SPACE_WARPSHOT")) {
            static int fn4 = 0; fn4++;
            if (fn4 == 2) {
                const char* ws = getenv("SPACE_WARPSHOT");
                st.warpDestId = atoi(ws);
                st.selIsWarp = WARP_DESTS[st.warpDestId].bodyId < 0;
                const char* vv = strstr(ws, "v=");
                if (vv) st.warpVTarget = atof(vv + 2);
                const char* dc = strstr(ws, "d=");
                if (dc) camDist = atof(dc + 2);
                const char* sh = strstr(ws, "ship=");
                if (sh) gfxSetShip(atoi(sh + 5));

                if (strstr(ws, "cp")) st.cockpit = true;
                const char* ms = strstr(ws, "msel=");
                if (ms) { uiToggleMissions(); g_misSel = atoi(ms + 5); }
                st.phase = "cruise";                  // o engate exige voo
                if (strstr(ws, "orb")) {              // nave em órbita baixa da Terra
                    const Body& e = BODIES[3];
                    ephem(st.clock);
                    st.pos.copy(BP[3]).addScaled(Vec3(1, 0, 0), e.r + 300e3);
                    st.vel.copy(BV[3]).add(Vec3(0, 0, sqrt(e.mu / (e.r + 300e3))));
                    st.primaryId = 3; st.ap = false; st.sas = false;
                }
                uiWarp = true;
                if (strstr(ws, "eng")) {
                    st.warpOn = true;
                    st.warpV = st.warpVTarget * 0.85; // bypass da rampa p/ a captura
                    st.warpDist0 = warpRemainingM();
                }
                if (strstr(ws, "ramp")) {            // engata SEM bypass — a rampa
                    st.warpOn = true;                // real é onde o XP congelava
                    st.warpDist0 = warpRemainingM();
                }
                if (strstr(ws, "thr")) {             // motor a 50% prograde — p/
                    st.throttle = 0.5;               // testar empuxo perto do farol
                    st.burnMode = "pro";
                }
                if (strstr(ws, "reentry")) {         // reentrada terrestre ~90 km
                    const Body& e = BODIES[3];       // a velocidade orbital —
                    ephem(st.clock);                 // p/ ver o aquec. aerodinâmico
                    st.pos.copy(BP[3]).addScaled(Vec3(1, 0, 0), e.r + 90e3);
                    st.vel.copy(BV[3]).add(Vec3(0, 0, std::sqrt(e.mu / (e.r + 90e3)) * 0.97));
                    st.primaryId = 3; st.ap = false; st.phase = "cruise";
                }
                if (strstr(ws, "free")) {             // destino livre — a dobra
                    st.freeNav = true;                // segue o rumo da nave
                    st.selIsWarp = false; st.destSel = -1;
                    st.targetId = st.primaryId;
                    if (st.vel.lenSq() > 1) st.warpDir.copy(st.vel).norm();
                }
                if (strstr(ws, "fast")) setWarpIdx(10);   // ×500k p/ testar chegada
                {   const char* wv = strstr(ws, "w=");    // w=N — índice de warp p/ o teste
                    if (wv) setWarpIdx(atoi(wv + 2)); }
                const char* tp = strstr(ws, "tp=");
                if (tp) {                                 // teleporta p/ órbita do farol a <m>
                    const WarpDest& wd2 = WARP_DESTS[st.warpDestId];
                    const Vec3 bp = warpDestPosI(st.warpDestId);
                    const double rr = atof(tp + 3);
                    st.pos.copy(bp).addScaled(Vec3(1, 0, 0), rr);
                    st.pos.y = rr * 0.35;                 // fora do plano do disco p/ a captura
                    st.vel = Vec3(0, 0, -std::sqrt(wd2.mu / st.pos.dist(bp)));
                    st.primaryId = 0; st.primBcn = st.warpDestId;
                    st.phase = "orbit";
                }
            }
            {   // yaw= — mira a câmera (persiste após o reset da abertura)
                const char* yw = strstr(getenv("SPACE_WARPSHOT"), "yaw=");
                if (yw) camYaw = atof(yw + 4);
                const char* pw = strstr(getenv("SPACE_WARPSHOT"), "pch=");
                if (pw) camPitch = atof(pw + 4);
            }
            if (strstr(getenv("SPACE_WARPSHOT"), "aim")) {   // aim — câmera no
                st.autoCam = false;                          // rumo do farol
                const Vec3 tg = warpDestPosI(st.warpDestId);
                const double dx = tg.x - st.pos.x, dy = tg.y - st.pos.y, dz = tg.z - st.pos.z;
                const double L = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (L > 1) {
                    camPitch = std::asin(std::max(-1.0, std::min(1.0, -dy / L)));
                    camYaw = std::atan2(-dz, -dx);
                }
            }
            if (strstr(getenv("SPACE_WARPSHOT"), "dbg") && fn4 % 30 == 0) {
                fprintf(stderr, "f%d ph=%s ap=%d thrCmd=%.2f throttle=%.2f fuel=%.0f warpV=%.3f wantAlign=%d tgt=%d primBcn=%d\n",
                    fn4, st.phase.c_str(), (int)st.ap, st.thrCmd, st.throttle, st.fuel,
                    st.warpV, (int)st.wantAlign, st.targetId, st.primBcn);
            }
            if (strstr(getenv("SPACE_WARPSHOT"), "esc") && fn4 == 40) uiPause = true;
            if (strstr(getenv("SPACE_WARPSHOT"), "info") && fn4 == 45) uiSetCpInfo(true);
            if (strstr(getenv("SPACE_WARPSHOT"), "nopan") && fn4 == 100) uiWarp = false;
            {   // clk=x,y — clique sintético p/ testar botões do painel
                const char* cl = strstr(getenv("SPACE_WARPSHOT"), "clk=");
                if (cl && fn4 == 60) {
                    float cx2 = 0, cy2 = 0;
                    if (sscanf(cl + 4, "%f,%f", &cx2, &cy2) == 2) uiClick(cx2, cy2);
                }
            }
            if (fn4 == 180) { gfxScreenshot("shot_warp.png"); PostQuitMessage(0); }
        }
        // debug visual: SPACE_MENUSHOT=<selIdx> — captura a página inicial
        // (menu pré-lançamento); selIdx <0 seleciona um farol de dobra
        if (getenv("SPACE_MENUSHOT")) {
            static int fn5 = 0; fn5++;
            if (fn5 == 2) {
                const int si = atoi(getenv("SPACE_MENUSHOT"));
                if (si < 0) { st.warpDestId = -si; st.selIsWarp = WARP_DESTS[st.warpDestId].bodyId < 0; st.destSel = -1; }
                if (strstr(getenv("SPACE_MENUSHOT"), "adm")) uiToggleAdmin();
                if (strstr(getenv("SPACE_MENUSHOT"), "combo")) uiSetComboDbg(1);
                if (strstr(getenv("SPACE_MENUSHOT"), "scroll")) uiScrollDest(1e6f);
                if (strstr(getenv("SPACE_MENUSHOT"), "mis")) uiToggleMissions();
                if (strstr(getenv("SPACE_MENUSHOT"), "fx")) uiAchTest();
                if (si > 0) { st.destSel = si; st.targetId = si; st.selIsWarp = false;
                    for (int k = 0; k < N_WARP_DESTS; k++) if (WARP_DESTS[k].bodyId == si) st.warpDestId = k; }
            }
            if (strstr(getenv("SPACE_MENUSHOT"), "rst")) {
                if (fn5 == 10) { st.clock = 5e7; ephem(st.clock); }  // simula fim de missão
                if (fn5 == 30) simReset();                          // REINICIAR
            }
            if (fn5 == 6 && strstr(getenv("SPACE_MENUSHOT"), "dump")) uiDumpBtns();
            if (fn5 == 6) {   // clk=x,y — após o painel F3 já ter registrado os botões
                const char* cl = strstr(getenv("SPACE_MENUSHOT"), "clk=");
                float cx2, cy2;
                if (cl && sscanf(cl + 4, "%f,%f", &cx2, &cy2) == 2) uiClick(cx2, cy2);
            }
            if (fn5 == 140) { gfxScreenshot("shot_menu.png"); PostQuitMessage(0); }
        }
        // debug visual: SPACE_ESC abre o menu do ESC sobre a abertura e captura
        if (getenv("SPACE_ESC")) {
            static int fn3 = 0; fn3++;
            if (fn3 == 200) uiPause = true;
            if (fn3 == 260) { gfxScreenshot("shot_esc.png"); PostQuitMessage(0); }
        }
        // validação: SPACE_FLYTEST=<destino> voa a missão inteira no loop real
        // (render + UI + input) com o piloto automático e registra em flytest.txt
        static const char* fly = getenv("SPACE_FLYTEST");
        if (fly) {
            static int fn = 0; static FILE* ff = nullptr; static double realT = 0;
            static int wantWarp = 10; static double tmax = 240;
            auto status = [&](const char* tag) {
                const Vec3 r = relTo_r(st.primaryId), v = relTo_v(st.primaryId);
                const Body& p = BODIES[st.primaryId];
                const Orb el = orbElems(r, v, p.mu);
                bool wok = false; double wt = -1; PM pm;
                if (st.phase == "tWait") { wt = windowTime(wok); pm = predictCoast(st.targetId, 0, 0); }
                fprintf(ff, "%s real=%.0fs clock=%.0f met=%.2fd ph=%s prim=%s alt=%.0fkm v=%.0f e=%.4f rp=%.0f ra=%.0f tgt=%s dTgt=%.0fkm thr=%.2f fuel=%.0f warp=%g ap=%d wt=%.1fd pN=%d pB=%.0fkm cdv=%.1f cwhy=%d pm=%.0fkm@%.1fd\n",
                    tag, realT, st.clock, st.met / 86400, st.phase.c_str(), p.id, (r.len() - p.r) / 1e3, v.len(), el.e,
                    el.bound ? (el.rp - p.r) / 1e3 : -1, el.bound ? (el.ra - p.r) / 1e3 : -1,
                    BODIES[st.targetId].id, (st.pos.dist(BP[st.targetId]) - BODIES[st.targetId].r) / 1e3,
                    st.thrCmd, st.fuel, st.warp, (int)st.ap, wt / 86400, st._probeN,
                    st._probeBest > 1e290 ? -1 : st._probeBest / 1e3, st._cruiseDvMag, st._cruiseWhy,
                    pm.d > 1e290 ? -1 : pm.d / 1e3, pm.t / 86400);
                fflush(ff);
            };
            if (fn == 0) {
                ff = fopen("flytest.txt", "w");
                if (getenv("SPACE_FLYWARP")) wantWarp = atoi(getenv("SPACE_FLYWARP"));
                if (getenv("SPACE_FLYMAX")) tmax = atof(getenv("SPACE_FLYMAX"));
                st.destSel = bodyIdx(fly);
                onToast = [](const std::string& m, const char*) { uiToast(m); if (ff) { fprintf(ff, "  toast: %s\n", m.c_str()); fflush(ff); } };
                onPhaseChange = [](const char* p) { if (ff) { fprintf(ff, "  phase→%s clock=%.0f\n", p, st.clock); fflush(ff); } };
                launch(uiMat, uiCrew, uiFuelT, getenv("SPACE_FLYO2") ? atoi(getenv("SPACE_FLYO2")) : uiO2d);
            }
            fn++; realT += dt;
            static const bool manual = getenv("SPACE_FLYMANUAL") != nullptr;
            if (manual) { flyManual(ff, realT, status); return; }
            if (st.warpIdx != wantWarp && st.phase != "tWait" && st.phase != "tBurn") setWarpIdx(wantWarp);
            if (fn % 120 == 0) status("...");
            // captura ~1 s depois de cada troca de fase: a nave tem de estar na tela
            static std::string lastPh; static double shotAt = -1; static int shotN = 0;
            if (st.phase != lastPh) { lastPh = st.phase; shotAt = realT + 1.0; }
            if (shotAt > 0 && realT >= shotAt && getenv("SPACE_FLYSHOTS")) {
                shotAt = -1;
                char sp[64]; snprintf(sp, sizeof sp, "shot_ph%02d_%s.png", shotN++, st.phase.c_str());
                gfxScreenshot(sp);
            }
            const bool ok = st.primaryId == st.destSel && st.phase == "orbit";
            if (ok || st.over || realT > tmax) {
                status(ok ? "OK" : (st.over ? "FALHOU" : "TIMEOUT"));
                if (st.over) fprintf(ff, "  %s\n", st.ovMsg.c_str());
                gfxScreenshot("shot_fly.png");
                fclose(ff); ff = nullptr;
                PostQuitMessage(0);
            }
        }
        // debug visual: SPACE_SPLASHSHOT captura a abertura, inicia e captura o voo
        static const bool splashShot = getenv("SPACE_SPLASHSHOT") != nullptr;
        if (splashShot) {
            static int fn = 0;
            fn++;
            if (fn == 150) gfxScreenshot("shot_splash_a.png");
            if (fn == 330) gfxScreenshot("shot_splash_b.png");
            if (fn == 340) uiStartGame();
            if (fn == 360) gfxScreenshot("shot_splash_c.png");
            if (fn == 460) gfxScreenshot("shot_menu.png");
            if (fn == 470) launch(uiMat, uiCrew, uiFuelT, uiO2d);
            if (fn == 1400) gfxScreenshot("shot_flight.png");
            if (fn == 1405) { st.autoCam = false; camDist = 6e6; camPitch = 0.9; }
            if (fn == 1440) gfxScreenshot("shot_system.png");
            if (fn == 1445) { camDist = 6000; camPitch = 0.5; }
            if (fn == 1480) gfxScreenshot("shot_near.png");
            if (fn == 1485) uiMap = true;
            if (fn == 1500) gfxScreenshot("shot_map.png");
            if (fn == 1510) PostQuitMessage(0);
        }
}
