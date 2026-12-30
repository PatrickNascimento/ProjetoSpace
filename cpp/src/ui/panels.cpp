// ui/panels.cpp — painéis — menu inicial, DOBRA, MISSÕES, MUDAR DESTINO, ADMIN, pausa
#include "ui_internal.h"

bool warpCanEngage() {
    const bool wSel = st.selIsWarp && warpDest().bodyId < 0;
    const bool wRoute = st.freeNav || wSel || (st.targetId >= 0 && warpDest().bodyId == st.targetId);
    return wRoute && !(st.phase == "pre" || st.phase == "count" || st.phase == "landed" || st.over);
}

// cometa de luz correndo pelo contorno do botão — mesmo efeito do INICIAR
// MISSÃO da abertura, em versão compacta para botões da barra
void glowBorder(float bx, float by, float bw, float bh) {
    const float per = 2 * (bw + bh);
    const float head = fmodf((float)uiClock * 90.f, per);
    for (int i = 0; i < 14; i++) {
        float q = head - i * (per / 14.f); if (q < 0) q += per;
        float x, y;
        if (q < bw) { x = bx + q; y = by; }
        else if (q < bw + bh) { x = bx + bw; y = by + (q - bw); }
        else if (q < 2 * bw + bh) { x = bx + bw - (q - bw - bh); y = by + bh; }
        else { x = bx; y = by + bh - (q - 2 * bw - bh); }
        const float a = 1 - i / 14.f;
        bFx->SetColor({ 0.75f, 0.96f, 1.f, a * a * 0.95f });
        d2->FillEllipse({ { x, y }, 1.1f + 1.7f * a, 1.1f + 1.7f * a }, bFx);
    }
}

void drawWarpPanel() {
    const float pw = 400;
    // posição flutuante — primeira abertura centraliza; depois o usuário
    // arrasta pela barra de título para onde quiser
    if (g_wpx < -1e8f) { g_wpx = uiW * 0.5f - pw / 2; g_wpy = uiH * 0.5f - 290;
        if (getenv("SPACE_WTELE")) g_wtele = true; }   // debug: abre expandido
    const float ph = g_wtele ? 592.f : 285.f;
    const float px = std::max(8.f, std::min(g_wpx, uiW - pw - 8));
    const float py = std::max(8.f, std::min(g_wpy, uiH - ph - 8));
    g_wpx = px; g_wpy = py;
    g_wPanR = { px, py, px + pw, py + ph };
    float y = py + 14;
    panel(px, py, pw, ph);
    txt(fTitle, L"MOTOR DE DOBRA", px + 16, y, 240, 20, bCyan);
    txt(fMonoS, L"métrica de Alcubierre (1994)", px + 16, y + 20, 260, 14, bDim);
    btnDraw(px + pw - 70, py + 12, 26, 24, g_wtele ? L"▾" : L"▸", g_wtele, true, bCyan); // expandir telemetria
    btn(px + pw - 70, py + 12, 26, 24, A_WTELE);
    btnDraw(px + pw - 40, py + 12, 26, 24, L"✕", false, true, bRed);   // botão fechar
    btn(px + pw - 40, py + 12, 26, 24, A_WPANEL);
    btn(px + 4, py + 4, pw - 84, 40, A_WDRAG);                        // barra de título arrastável
    y += 44;

    // destino = o alvo marcado na página inicial — aqui só leitura
    const bool wSel = st.selIsWarp && warpDest().bodyId < 0;
    const bool wRoute = st.freeNav || wSel || (st.targetId >= 0 && warpDest().bodyId == st.targetId);
    txt(fMonoS, L"DESTINO", px + 16, y, 200, 14, bLabel); y += 18;
    {
        char db[128];
        if (st.freeNav) snprintf(db, sizeof db, "ESPAÇO LIVRE — rumo da nave");
        else if (wSel) snprintf(db, sizeof db, "%s  —  %s", warpDest().nome, fmtDistW(warpRemainingM()).c_str());
        else if (st.targetId >= 0) snprintf(db, sizeof db, "%s  —  %s", BODIES[st.targetId].nome,
            fmtKmJ(std::max(0.0, st.pos.dist(BP[st.targetId]) - BODIES[st.targetId].r)).c_str());
        else snprintf(db, sizeof db, "—");
        txt(fMono, w8(db), px + 16, y, pw - 32, 16, bAmber); y += 18;
        if (wSel) { txt(fMonoS, w8(warpDest().note), px + 16, y, pw - 32, 14, bDim); y += 16; }
        txt(fMonoS, st.freeNav ? L"a bolha segue a direção da nave no engate — desengate manual"
                    : wRoute ? L"o alvo se escolhe na página inicial (lista de destinos)"
                             : L"este alvo não tem rota de dobra — escolha outro na página inicial",
            px + 16, y, pw - 32, 14, st.freeNav ? bCyan : (wRoute ? bDim : bAmber)); y += 22;
    }

    txt(fMonoS, L"VELOCIDADE ALVO (×c)", px + 16, y, 240, 14, bLabel); y += 18;
    const float bw5 = (pw - 32 - 16) / 5;
    for (int i = 0; i < N_WARP_VSTEPS; i++) {
        const float bx = px + 16 + (i % 5) * (bw5 + 4), by = y + (i / 5) * 25;
        char vs[16];
        if (WARP_VSTEPS[i] >= 1000) snprintf(vs, 16, "%gk", WARP_VSTEPS[i] / 1000);
        else snprintf(vs, 16, "%g", WARP_VSTEPS[i]);
        btnDraw(bx, by, bw5, 21, w8(vs).c_str(), std::fabs(st.warpVTarget - WARP_VSTEPS[i]) < 1e-9, true, bGreen);
        btn(bx, by, bw5, 21, A_WV0 + i);
    }
    y += 3 * 25 + 6;

    const bool canEng = warpCanEngage();
    btnDraw(px + 16, y, pw - 32, 30, st.warpOn ? L"DESENGATAR DOBRA" : L"ENGATAR DOBRA",
            st.warpOn, canEng, st.warpOn ? bRed : bAmber);
    if (canEng) btn(px + 16, y, pw - 32, 30, A_WENG);
    y += 40;

    // telemetria fica recolhida por padrão — expande pelo botão ▸ no título
    if (!g_wtele) return;

    txt(fMonoS, L"TELEMETRIA", px + 16, y, 200, 14, bLabel); y += 17;
    {
        const double rem = warpRemainingM();
        const double eta = st.warpV > 1e-6 ? rem / (st.warpV * C_LIGHT) : HUGE_VAL;
        const double prog = st.warpDist0 > 0 ? std::min(1.0, st.warpDistM / st.warpDist0) : 0;
        char vb[96];
        auto row = [&](const wchar_t* k, const std::string& v, ID2D1Brush* b = bWhite) {
            txt(fMonoS, k, px + 16, y, 150, 14, bDim);
            txt(fMonoS, w8(v), px + 170, y, pw - 186, 14, b);
            y += 15;
        };
        snprintf(vb, 96, "%sc   (fator w = %.2f)", fmtC(st.warpV).c_str(), warpFactor(st.warpV));
        row(L"v da bolha", vb, st.warpOn ? bCyan : bWhite);
        snprintf(vb, 96, "%s", fmtAppV(warpAppSpeed()).c_str());
        row(L"v efetiva p/ alvo", vb, st.warpOn ? bCyan : bWhite);
        snprintf(vb, 96, "%s   %.1f%%", fmtDistW(st.warpDistM).c_str(), prog * 100);
        row(L"percorrido", vb);
        row(L"restante", st.freeNav ? std::string("—") : fmtDistW(rem));
        snprintf(vb, 96, "%s", (st.warpV > 1e-6 && !st.freeNav) ? fmtTimeW(eta).c_str() : "—");
        row(L"ETA", vb);
        row(L"t voo (τ = t)", fmtTimeW(st.warpT));
        row(L"energia exótica", st.exoticKg ? fmtMassW(st.exoticKg) : "—",
            st.exoticKg < 0 ? bOrange : bWhite);
    }
    y += 8;

    txt(fMonoS, L"AVISOS", px + 16, y, 200, 14, bLabel); y += 16;
    // buildWarnings() portado de js/data.js — cada aviso recebe altura real
    // (as linhas longas quebram em duas e não se sobrepõem)
    auto warn = [&](const wchar_t* s, ID2D1Brush* b, int lines = 1) {
        txt(fMonoS, s, px + 16, y, pw - 32, 14.f * lines, b); y += 14 * lines;
    };
    if (st.warpOn) {
        if (st.warpV >= 1)  warn(L"• v ≥ c — parede frontal causalmente desconectada (horizonte)", bAmber, 2);
        if (st.warpV >= 10) warn(L"• fótons blueshiftados na parede — emissão extrema no desengate", bAmber, 2);
        if (st.warpV > 0 && std::fabs(st.exoticKg) > 1e26) warn(L"• matéria exótica requerida > massa de planetas", bDim);
        if (st.warpV > 0 && st.warpV < 1) warn(L"• regime subluminal — energia negativa, sem horizonte", bDim, 2);
    } else {
        warn(L"• bolha inativa — nave em repouso relativo ao espaço local", bDim, 2);
    }
    warn(L"• trajetórias de dobra permitem curvas temporais fechadas — problema em aberto", bDim, 2);
}

// ---------- barra de ações (botões contextuais) ----------

void drawMenu() {
    const float mx = 14, my = 56, mw = 316;
    const float mh = std::min((float)uiH - my - 36.f, 646.f);   // justo no conteúdo · folga p/ a linha de dicas
    panel(mx, my, mw, mh);
    const float ix = mx + 14, iw = mw - 28;
    float y = my + 12;
    txt(fTitle, L"P R O J E T O   S P A C E", ix, y, iw, 20, bCyan); y += 26;
    line(ix, y, ix + iw, y, bBorder); y += 10;

    auto grpT = [&](const wchar_t* s) { txt(fMonoS, s, ix, y, iw, 14, bCyan); y += 18; };

    // MATERIAL DA ESPAÇONAVE — radios como no #cfg do JS
    grpT(L"MATERIAL DA ESPAÇONAVE");
    static const wchar_t* MATL[] = {
        L"Alumínio-lítio  · estrutura padrão",
        L"Titânio Ti-6Al-4V  · −12% massa",
        L"Compósito carbono  · −25% massa",
    };
    static const char* MATS[] = { "al", "ti", "cf" };
    for (int i = 0; i < 3; i++) {
        const bool sel = !strcmp(uiMat, MATS[i]);
        const std::wstring s = std::wstring(sel ? L"◉ " : L"○ ") + MATL[i];
        btnDraw(ix, y, iw, 22, s.c_str(), sel, true, sel ? bCyan : bWhite);
        btn(ix, y, iw, 22, A_MAT0 + i);
        y += 25;
    }
    y += 10;

    // MODELO DA ESPAÇONAVE — a malha 3D da nave (recarrega ao clicar)
    grpT(L"MODELO DA ESPAÇONAVE");
    static const wchar_t* SHPS[] = {
        L"Cargueiro orbital  · padrão",
        L"NCC-1701  · USS Enterprise",
    };
    static int nccOk = -1;
    if (nccOk < 0) { FILE* t = fopen("assets\\models\\NCC1701.glb", "rb"); nccOk = t ? (fclose(t), 1) : 0; }
    for (int i = 0; i < 2; i++) {
        const bool en = i == 0 || nccOk;
        const bool sel = uiShip == i && en;
        const std::wstring s = std::wstring(sel ? L"◉ " : L"○ ") + SHPS[i];
        btnDraw(ix, y, iw, 22, s.c_str(), sel, en, sel ? bCyan : en ? bWhite : bDim);
        if (en) btn(ix, y, iw, 22, A_SHIP0 + i);
        y += 25;
    }
    y += 10;

    // steppers (sliders do JS viram −/valor/+)
    auto stepRow = [&](const wchar_t* label, const wchar_t* val, int aD, int aI) {
        txt(fMonoS, label, ix, y + 3, iw - 104, 14, bDim);
        btnDraw(ix + iw - 104, y - 2, 24, 20, L"−", false, true, bWhite);
        btn(ix + iw - 104, y - 2, 24, 20, aD);
        txtC(fMono, val, ix + iw - 52, y, 16, bWhite);
        btnDraw(ix + iw - 24, y - 2, 24, 20, L"+", false, true, bWhite);
        btn(ix + iw - 24, y - 2, 24, 20, aI);
        y += 30;
    };
    // combobox (estilo <select>): caixa fechada com o valor + ▾; abre a
    // lista de presets ao clicar, fecha ao escolher
    auto comboRow = [&](const wchar_t* label, const wchar_t* val, int openId,
                        const wchar_t* const* items, int n, int selIdx,
                        int actOpen, int actPickBase) {
        txt(fMonoS, label, ix, y + 3, iw - 130, 14, bDim);
        const float bx = ix + iw - 128;
        D2D1_ROUNDED_RECT rr = { { bx, y - 2, bx + 128, y + 20 }, 4, 4 };
        d2->FillRoundedRectangle(&rr, bBtn);
        d2->DrawRoundedRectangle(&rr, g_comboOpen == openId ? bCyan : bBorder, 0.8f);
        wchar_t vb[80]; swprintf(vb, 80, L"%ls  ▾", val);
        txt(fMonoS, vb, bx + 8, y + 1, 120, 14, bWhite);
        btn(bx, y - 2, 128, 22, actOpen);
        y += 26;
        if (g_comboOpen == openId) {
            for (int i = 0; i < n; i++) {
                const bool sel2 = i == selIdx;
                btnDraw(bx, y, 128, 20, items[i], sel2, true, sel2 ? bAmber : bWhite);
                btn(bx, y, 128, 20, actPickBase + i);
                y += 22;
            }
            y += 4;
        }
    };
    {   wchar_t b[40];
        static const wchar_t* FU[] = { L"1k", L"2k", L"5k", L"10k", L"50k" };
        static const wchar_t* O2[] = { L"200 dias", L"500 dias", L"1k dias", L"5k dias", L"10k dias" };
        grpT(L"TRIPULANTES");
        swprintf(b, 40, L"%d", uiCrew);
        stepRow(L"cada um consome 0,84 kg O₂/dia", b, A_CREW_D, A_CREW_I);
        grpT(L"TANQUE DE PROPELENTE");
        swprintf(b, 40, L"%ls t", FU[g_adm.fuelP]);
        comboRow(L"mais propelente = mais Δv", b, 1, FU, 5, g_adm.fuelP, A_FUELCB, A_FUELP0);
        grpT(L"SUPRIMENTO DE O₂");
        swprintf(b, 40, L"%ls", O2[g_adm.o2P]);
        comboRow(L"outros planetas levam meses!", b, 2, O2, 5, g_adm.o2P, A_O2CB, A_O2P0);
    }

    // DESTINO — lista única centralizada com scroll: os 9 corpos do sistema +
    // os destinos de dobra (faróis). A escolha vale para o painel DOBRA também
    grpT(L"DESTINO");
    {
        const float rowH = 24, viewH = rowH * 5.5f;           // ~5 linhas e meia p/ sugerir o scroll
        const float vx0 = ix, vx1 = ix + iw, vy0 = y, vy1 = y + viewH;
        g_destView[0] = vx0; g_destView[1] = vy0; g_destView[2] = vx1; g_destView[3] = vy1;
        int nFarois = 0, nBod = 0;
        for (int i = 1; i < 10; i++) if (admBodyOn(i)) nBod++;
        if (admWarpOn()) for (int k = 0; k < N_WARP_DESTS; k++)
            if (WARP_DESTS[k].bodyId < 0 && admDestOn(k)) nFarois++;
        const int nRows = (nBod ? 1 + nBod : 0) + (nFarois ? 1 + nFarois : 0);   // cabeçalhos + linhas visíveis
        const float totH = nRows * rowH;
        g_destScr = std::max(0.f, std::min(totH - viewH, g_destScr));
        d2->PushAxisAlignedClip({ vx0, vy0, vx1, vy1 }, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        float ry = vy0 - g_destScr;
        auto headRow = [&](const wchar_t* s) {
            if (ry + rowH > vy0 && ry < vy1) txt(fMonoS, s, ix + 4, ry + 5, iw - 8, 14, bCyan);
            ry += rowH;
        };
        // linha de destino: fundo/borda iguais aos botões, nome à esquerda
        // e distância alinhada à direita (sem colidir com o texto central)
        auto destRow = [&](const wchar_t* nm, const std::wstring& dist, bool sel, int act) {
            if (!(ry + rowH > vy0 && ry < vy1)) { ry += rowH; return; }
            const float bx = ix, by = ry, bw = iw - 10;
            D2D1_ROUNDED_RECT rr = { { bx, by, bx + bw, by + rowH - 2 }, 4, 4 };
            d2->FillRoundedRectangle(&rr, sel ? bBtnOn : bBtn);
            d2->DrawRoundedRectangle(&rr, bBorder, 0.8f);
            txt(fMonoS, nm, bx + 9, by + 4, bw - 120, 14, sel ? bAmber : bWhite);
            const float dw2 = txtW(fMonoS, dist);
            txt(fMonoS, dist, bx + bw - dw2 - 8, by + 4, dw2 + 4, 14, bDim);
            const float cy1 = std::max(vy0, by), cy2 = std::min(vy1, by + rowH - 2);
            if (cy2 > cy1) btn(bx, cy1, bw, cy2 - cy1, act);
            ry += rowH;
        };
        if (nBod) {
            headRow(L"— SISTEMA SOLAR —");
            for (int i = 1; i < 10; i++)
                if (admBodyOn(i))
                    destRow(w8(BODIES[i].nome).c_str(),
                        w8(fmtKmJ(std::max(0.0, st.pos.dist(BP[i]) - BODIES[i].r))),
                        !st.selIsWarp && st.destSel == i, A_DEST0 + i);
        }
        if (nFarois) {
            headRow(L"— DOBRA —");
            for (int k = 0; k < N_WARP_DESTS; k++) {
                const WarpDest& d = WARP_DESTS[k];
                if (d.bodyId >= 0 || !admDestOn(k)) continue;   // desligado no F3 ou já listado acima
                destRow(w8(d.nome).c_str(), w8(fmtDistW(d.dist)),
                    st.selIsWarp && st.warpDestId == k, A_WDEST0 + k);
            }
        }
        d2->PopAxisAlignedClip();
        // barra de rolagem no canto direito do viewport
        if (totH > viewH) {
            const float tbH = viewH * viewH / totH;
            const float tbY = vy0 + (viewH - tbH) * (g_destScr / (totH - viewH));
            bFx->SetColor({ 1, 1, 1, 0.07f });
            d2->FillRectangle({ vx1 - 5, vy0, vx1 - 1, vy1 }, bFx);
            bFx->SetColor({ 0.431f, 0.906f, 1.f, 0.5f });
            d2->FillRectangle({ vx1 - 5, tbY, vx1 - 1, tbY + tbH }, bFx);
        }
        y += viewH + 10;
    }

    // toggles
    btnDraw(ix, y, iw / 2 - 3, 26, st.infFuel ? L"∞ COMBUSTÍVEL" : L"COMBUSTÍVEL REAL",
        st.infFuel, true, st.infFuel ? bAmber : bWhite);
    btn(ix, y, iw / 2 - 3, 26, A_FUEL);
    btnDraw(ix + iw / 2 + 3, y, iw / 2 - 3, 26, st.ap ? L"PILOTO AUTO: ON" : L"PILOTO: OFF",
        st.ap, true, st.ap ? bCyan : bWhite);
    btn(ix + iw / 2 + 3, y, iw / 2 - 3, 26, A_AP);
    y += 38;

    // LANÇAR — botão grande, gradiente ciano como o .big do CSS
    {
        D2D1_ROUNDED_RECT rr = { { ix, y, ix + iw, y + 42 }, 6, 6 };
        d2->FillRoundedRectangle(&rr, bBtnOn);
        d2->DrawRoundedRectangle(&rr, bCyan, 1.4f);
        txtC(fTitle, L"LANÇAR ▸", ix + iw / 2, y + 11, 20, bWhite);
        btn(ix, y, iw, 42, A_LAUNCH);
        y += 54;
    }
    txt(fMonoS, L"[L] ou Enter lança · arraste orbita · scroll zoom",
        ix, std::min(y, my + mh - 20), iw, 14, bDim);
}

// ---------- banner de impacto ----------

void drawPause() {
    g_btns.clear();                                   // só o menu responde a cliques
    bFx->SetColor({ 0.008f, 0.016f, 0.035f, 0.72f });
    d2->FillRectangle({ 0, 0, (float)uiW, (float)uiH }, bFx);
    const float pw = 400, ph = 354, px = (uiW - pw) / 2, py = (uiH - ph) / 2;
    bFx->SetColor({ 0.024f, 0.043f, 0.075f, 0.96f });
    D2D1_ROUNDED_RECT rr = { { px, py, px + pw, py + ph }, 10, 10 };
    d2->FillRoundedRectangle(&rr, bFx);
    d2->DrawRoundedRectangle(&rr, bBorder, 1.2f);
    txtS(L"M E N U", px, py + 18, pw, 30, 22, true, 1, bCyan);
    txtS(L"jogo em pausa", px, py + 48, pw, 16, 11, false, 1, bDim);
    line(px + 24, py + 76, px + pw - 24, py + 76, bBorder);
    txtS(L"CONFIGURAÇÕES", px + 28, py + 88, pw - 56, 16, 11, false, 0, bCyan);
    // LINHAS ORBITAIS — switch ON/OFF (só visual; a física não muda)
    {
        const float ry = py + 106, rh2 = 26;
        const bool hov = g_mouseX >= px + 28 && g_mouseX <= px + pw - 28 && g_mouseY >= ry && g_mouseY <= ry + rh2;
        bFx->SetColor({ 0.431f, 0.906f, 1.f, hov ? 0.10f : 0.0f });
        d2->FillRectangle({ px + 24, ry - 3, px + pw - 24, ry + rh2 + 3 }, bFx);
        txtS(L"LINHAS ORBITAIS", px + 28, ry + 2, 200, rh2 - 4, 12, false, 0,
            hov ? (ID2D1Brush*)bWhite : (ID2D1Brush*)bDim);
        // pill do switch — ciano ligado / apagado desligado
        const float sw = 52, sh = 20, sx = px + pw - 28 - sw, sy = ry + 3;
        D2D1_ROUNDED_RECT pill = { { sx, sy, sx + sw, sy + sh }, sh / 2, sh / 2 };
        bFx->SetColor(gfxShowOrbits ? D2D1_COLOR_F{ 0.431f, 0.906f, 1.f, 0.30f }
                                    : D2D1_COLOR_F{ 0.5f, 0.55f, 0.6f, 0.15f });
        d2->FillRoundedRectangle(&pill, bFx);
        d2->DrawRoundedRectangle(&pill, gfxShowOrbits ? bCyan : bDim, 1);
        const float kx = gfxShowOrbits ? sx + sw - sh / 2 : sx + sh / 2;
        bFx->SetColor(gfxShowOrbits ? D2D1_COLOR_F{ 0.431f, 0.906f, 1.f, 1.f }
                                    : D2D1_COLOR_F{ 0.5f, 0.55f, 0.6f, 0.8f });
        d2->FillEllipse({ { kx, sy + sh / 2 }, sh / 2 - 3, sh / 2 - 3 }, bFx);
        txtS(gfxShowOrbits ? L"ON" : L"OFF", sx - 34, ry + 4, 32, rh2 - 6, 10, false, 2,
            gfxShowOrbits ? (ID2D1Brush*)bCyan : (ID2D1Brush*)bDim);
        btn(px + 24, ry - 3, pw - 48, rh2 + 6, A_ORBITS);
    }
    line(px + 24, py + 132, px + pw - 24, py + 132, bBorder);
    txtS(L"Continuar, reiniciar ou sair?", px, py + 144, pw, 18, 13, true, 1, bWhite);

    const float bh = 40, bw = (pw - 68) / 2;
    const float by = py + 170;
    // CONTINUAR JOGANDO — ciano, largura total
    const bool hov0 = g_mouseX >= px + 28 && g_mouseX <= px + pw - 28 && g_mouseY >= by && g_mouseY <= by + bh;
    D2D1_ROUNDED_RECT b0 = { { px + 28, by, px + pw - 28, by + bh }, 6, 6 };
    bFx->SetColor({ 0.03f, 0.07f, 0.12f, 0.85f });
    d2->FillRoundedRectangle(&b0, bFx);
    bFx->SetColor({ 0.431f, 0.906f, 1.f, hov0 ? 0.25f : 0.08f });
    d2->FillRoundedRectangle(&b0, bFx);
    bFx->SetColor({ 0.431f, 0.906f, 1.f, hov0 ? 1.f : 0.5f });
    d2->DrawRoundedRectangle(&b0, bFx, hov0 ? 1.8f : 1.1f);
    txtS(L"CONTINUAR JOGANDO", px + 28, by, pw - 56, bh, 14, true, 1, hov0 ? (ID2D1Brush*)bWhite : (ID2D1Brush*)bCyan);
    btn(px + 28, by, pw - 56, bh, A_RESUME);
    // REINICIAR — âmbar: nova missão, volta à página inicial de configuração
    const float by2 = by + bh + 10;
    const bool hovR = g_mouseX >= px + 28 && g_mouseX <= px + 28 + bw && g_mouseY >= by2 && g_mouseY <= by2 + bh;
    D2D1_ROUNDED_RECT bR = { { px + 28, by2, px + 28 + bw, by2 + bh }, 6, 6 };
    bFx->SetColor({ 0.10f, 0.06f, 0.02f, 0.85f });
    d2->FillRoundedRectangle(&bR, bFx);
    bFx->SetColor({ 1.f, 0.69f, 0.31f, hovR ? 0.26f : 0.10f });
    d2->FillRoundedRectangle(&bR, bFx);
    d2->DrawRoundedRectangle(&bR, bAmber, hovR ? 1.8f : 1.1f);
    txtS(L"REINICIAR", px + 28, by2, bw, bh, 14, true, 1, hovR ? (ID2D1Brush*)bWhite : (ID2D1Brush*)bAmber);
    btn(px + 28, by2, bw, bh, A_RESET);
    // SAIR DO JOGO — vermelho
    const float bx1 = px + 28 + bw + 12;
    const bool hov1 = g_mouseX >= bx1 && g_mouseX <= bx1 + bw && g_mouseY >= by2 && g_mouseY <= by2 + bh;
    D2D1_ROUNDED_RECT b1 = { { bx1, by2, bx1 + bw, by2 + bh }, 6, 6 };
    bFx->SetColor({ 1.f, 0.353f, 0.431f, hov1 ? 0.30f : 0.13f });
    d2->FillRoundedRectangle(&b1, bFx);
    d2->DrawRoundedRectangle(&b1, bRed, hov1 ? 1.8f : 1.1f);
    txtS(L"SAIR DO JOGO", bx1, by2, bw, bh, 14, true, 1, hov1 ? (ID2D1Brush*)bWhite : (ID2D1Brush*)bRed);
    btn(bx1, by2, bw, bh, A_QUIT);
    txtS(L"ESC — voltar ao jogo", px, py + ph - 34, pw, 16, 11, false, 1, bDim);
}

// ---------- desenho principal ----------

// ---------- painel de missoes + progressao (XP) ----------                // painel MISSOES aberto

void drawMissions() {
    if (!g_misPan) return;
    // véu escuro atrás da tela de briefing
    bFx->SetColor({ 0.f, 0.f, 0.02f, 0.45f });
    d2->FillRectangle({ 0, 0, (float)uiW, (float)uiH }, bFx);
    // arte 1376×768 em TELA CHEIA — escala "cover" (preenche, corta o excesso)
    float bw = 1376.f, bh = 768.f;
    const float s = std::max((float)uiW / bw, (float)uiH / bh);
    bw *= s; bh *= s;
    const float px = (uiW - bw) / 2, py = (uiH - bh) / 2;
    if (bmpMis) d2->DrawBitmap(bmpMis, { px, py, px + bw, py + bh }, 1.f,
        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, { 0, 0, 1376.f, 768.f });
    else { panel(px, py, bw, bh); txt(fTitle, L"MISSÕES", px + 16, py + 12, 300, 20, bViol); }
    // X de fechar PULSANDO — sinaliza onde clicar p/ sair (canto sup. direito)
    {
        const float cx = uiW - 42, cy = 30;
        const float pulse = 0.55f + 0.45f * sinf((float)(uiClock * 5.0));
        const float rr = 16 + 4 * pulse;
        bFx->SetColor({ 1.f, 0.3f, 0.35f, 0.10f + 0.14f * pulse });
        d2->FillEllipse({ { cx, cy }, rr, rr }, bFx);
        bFx->SetColor({ 1.f, 0.35f, 0.4f, 0.35f + 0.6f * pulse });
        d2->DrawEllipse({ { cx, cy }, rr, rr }, bFx, 1.6f);
        txtC(fMono, L"✕", cx, cy - 9, 18, bWhite);
        btn(cx - 20, cy - 20, 40, 40, A_MISSX);
    }
    // área da tela azul da arte (frações medidas na imagem) — a lista
    // começa alinhada com a borda esquerda da palavra "MISSÕES"
    const float sx0 = px + bw * 0.455f, sx1 = px + bw * 0.945f;
    const float ix = sx0 + 12, iw = sx1 - sx0 - 24;
    {   wchar_t xb[64]; swprintf(xb, 64, L"XP total: %.0f", g_prog.xp);
        txt(fMonoS, xb, sx1 - 190, py + bh * 0.155f, 178, 14, bGreen); }
    float y = py + bh * 0.255f;
    const float rowH = std::min(38.f, bh * 0.52f / N_MISSIONS);
    for (int i = 0; i < N_MISSIONS; i++) {
        const Mission& m = MISSIONS[i];
        const bool done = g_prog.mission[i];
        bFx->SetColor(done ? D2D1_COLOR_F{ 0.35f, 0.95f, 0.55f, 0.12f }
                           : D2D1_COLOR_F{ 0.4f, 0.6f, 1.0f, 0.05f });
        d2->FillRectangle({ ix - 6, y, ix + iw + 6, y + rowH - 4 }, bFx);
        // estrela de luz marca a missão concluída
        if (done) {
            txt(fMonoL, L"✦", ix, y + rowH * 0.5f - 14, 26, 24, bAmber);
            bFx->SetColor({ 0.35f, 0.95f, 0.55f, 0.5f });
            dot(ix + 8, y + rowH * 0.5f - 2, 8, bFx);
        }
        wchar_t lb[160];
        swprintf(lb, 160, L"%ls — %ls", w8(m.nome).c_str(), w8(m.desc).c_str());
        txt(fMonoL, lb, ix + 30, y + rowH * 0.5f - 12, iw - 140, 24, done ? bWhite : bDim);
        wchar_t xb[24]; swprintf(xb, 24, L"+%d XP", m.xp);
        txt(fMonoL, xb, ix + iw - 100, y + rowH * 0.5f - 12, 96, 24, done ? bGreen : bDim);
        if (g_misSel < 0) btn(ix - 6, y, iw + 12, rowH - 4, A_MSEL0 + i);
        y += rowH;
    }
    if (g_prog.warpUnlocked)
        txt(fMonoS, L"✦ CONQUISTA: DESBRAVADOR DO SISTEMA EXTERIOR — dobra liberada!",
            ix, py + bh * 0.79f, iw, 14, bAmber);
    else {
        wchar_t lb[160];
        swprintf(lb, 160, L"Conquista oculta: orbite Urano %ls e Netuno %ls — libera a DOBRA",
            g_prog.orbited[7] ? L"(feito)" : L"", g_prog.orbited[8] ? L"(feito)" : L"");
        txt(fMonoS, lb, ix, py + bh * 0.79f, iw, 14, bDim);
    }
    // popup de detalhe da missão clicada
    if (g_misSel >= 0) {
        const Mission& m = MISSIONS[g_misSel];
        const bool done = g_prog.mission[g_misSel];
        const float pw2 = 430, ph2 = 216;
        const float qx = (uiW - pw2) / 2, qy = (uiH - ph2) / 2;
        panel(qx, qy, pw2, ph2);
        txt(fTitle, w8(m.nome).c_str(), qx + 16, qy + 12, pw2 - 60, 20, done ? bGreen : bCyan);
        btnDraw(qx + pw2 - 40, qy + 10, 26, 24, L"✕", false, true, bRed);
        btn(qx + pw2 - 40, qy + 10, 26, 24, A_MSCL);
        float yy = qy + 42; line(qx + 14, yy, qx + pw2 - 14, yy, bBorder); yy += 10;
        std::wstring how;
        switch (m.kind) {
        case 'o': how = L"Estabelecer órbita estável de " + w8(BODIES[m.body].nome) +
            L". Viaje até o planeta (VIAJAR → escolher alvo), entre na esfera de influência e use ÓRBITA — ou feche a órbita manualmente com queimas pró-grade/retrógrado."; break;
        case 'l': how = L"Pousar na superfície de " + w8(BODIES[m.body].nome) +
            L". Entre em órbita baixa e use POUSAR — o piloto automático conduz a descida. Manual: reduza a velocidade vertical abaixo de ~10 m/s no toque."; break;
        default:  how = L"Fazer uma saída espacial (EVA). Com a nave em órbita ou no espaço, pressione EVA para sair da cabine com o traje — atenção à temperatura e à distância da nave."; break;
        }
        txt(fMonoS, how.c_str(), qx + 16, yy, pw2 - 32, 86, bWhite); yy += 92;
        line(qx + 14, yy, qx + pw2 - 14, yy, bBorder); yy += 10;
        if (done) {
            txt(fMonoS, L"✦ MISSÃO CUMPRIDA", qx + 16, yy, 220, 14, bGreen);
            bFx->SetColor({ 0.35f, 0.95f, 0.55f, 0.5f });
            dot(qx + 21, yy + 6, 5, bFx);
        } else txt(fMonoS, L"○ PENDENTE", qx + 16, yy, 220, 14, bDim);
        wchar_t xb[32]; swprintf(xb, 32, L"recompensa: +%d XP", m.xp);
        txt(fMonoS, xb, qx + pw2 - 190, yy, 174, 14, bAmber);
    }
}

// ---------- MUDAR DESTINO — abre pelo VIAJAR quando já está viajando ----------
// corpos do sistema + faróis de dobra + ESPAÇO LIVRE (a bolha segue o rumo
// da nave, sem destino — o piloto desengata onde quiser)
void drawRetarget() {
    if (!g_retr || st.phase == "pre") return;
    const float pw = 380, rowH = 24;
    int nB = 0; for (int i = 1; i < 10; i++) if (admBodyOn(i)) nB++;
    int nW = 0; if (admWarpOn()) for (int k = 0; k < N_WARP_DESTS; k++)
        if (WARP_DESTS[k].bodyId < 0 && admDestOn(k)) nW++;
    const float ph = 60 + (nB ? nB * rowH + 22 : 0) + (nW ? nW * rowH + 22 : 0) + rowH + 14;
    const float px = 12, py = std::max(8.f, uiH - ph - 70);
    panel(px, py, pw, ph);
    const float ix = px + 14, iw = pw - 28;
    float y = py + 12;
    txt(fTitle, L"MUDAR DESTINO", ix, y, 260, 20, bCyan);
    btnDraw(px + pw - 40, py + 12, 26, 24, L"✕", false, true, bRed);
    btn(px + pw - 40, py + 12, 26, 24, A_RPAN);
    y += 28;
    line(ix, y, ix + iw, y, bBorder); y += 8;

    auto row = [&](const wchar_t* nm, const std::wstring& info, bool sel, int act, ID2D1Brush* tc = bWhite) {
        D2D1_ROUNDED_RECT rr = { { ix, y, ix + iw, y + rowH - 2 }, 4, 4 };
        d2->FillRoundedRectangle(&rr, sel ? bBtnOn : bBtn);
        d2->DrawRoundedRectangle(&rr, bBorder, 0.8f);
        txt(fMonoS, nm, ix + 9, y + 4, iw - 116, 14, sel ? bAmber : tc);
        const float dw = txtW(fMonoS, info);
        txt(fMonoS, info, ix + iw - dw - 8, y + 4, dw + 4, 14, bDim);
        btn(ix, y, iw, rowH - 2, act);
        y += rowH;
    };
    auto head = [&](const wchar_t* s) { txt(fMonoS, s, ix + 2, y + 3, iw, 14, bCyan); y += 22; };

    row(L"✦ ESPAÇO LIVRE", L"rumo da nave", st.freeNav, A_RFREE, bViol);
    if (nB) {
        head(L"— SISTEMA SOLAR —");
        for (int i = 1; i < 10; i++)
            if (admBodyOn(i))
                row(w8(BODIES[i].nome).c_str(),
                    w8(fmtKmJ(std::max(0.0, st.pos.dist(BP[i]) - BODIES[i].r))),
                    !st.freeNav && !st.selIsWarp && st.destSel == i, A_RDEST0 + i);
    }
    if (nW) {
        head(L"— DOBRA —");
        for (int k = 0; k < N_WARP_DESTS; k++) {
            const WarpDest& d = WARP_DESTS[k];
            if (d.bodyId >= 0 || !admDestOn(k)) continue;
            row(w8(d.nome).c_str(), w8(fmtDistW(d.dist)),
                !st.freeNav && st.selIsWarp && st.warpDestId == k, A_RWD0 + k);
        }
    }
}

// ---------- FX de conquista — particulas que formam o texto ----------
// brancas formam a palavra; verdes formam "+N XP" — convergem, sustentam, dissipam

void drawAdmin() {
    if (!g_admin) return;
    const float pw = 620, ph = 588;
    const float px = uiW * 0.5f - pw / 2, py = std::max(16.f, uiH * 0.5f - ph / 2);
    panel(px, py, pw, ph);
    const float ix = px + 16, iw = pw - 32;
    float y = py + 12;
    txt(fTitle, L"PAINEL ADMINISTRATIVO", ix, y, iw, 20, bCyan);
    txt(fMonoS, L"[F3] fecha", px + pw - 100, y + 5, 84, 14, bDim); y += 26;
    line(ix, y, ix + iw, y, bBorder); y += 10;

    auto chk = [&](float cx, float cw, const wchar_t* s, bool on, int act) {
        wchar_t lb[96]; swprintf(lb, 96, L"[%ls]  %ls", on ? L"x" : L" ", s);
        btnDraw(cx, y, cw, 20, lb, on, true, on ? bCyan : bWhite);
        btn(cx, y, cw, 20, act);
    };
    auto grpT = [&](const wchar_t* s) { txt(fMonoS, s, ix, y, iw, 14, bLabel); y += 20; };

    // ---- astros normais disponíveis ----
    grpT(L"ASTROS — visíveis na lista de destinos");
    for (int i = 1; i < 10; i++) {
        const int c = (i - 1) % 3, r2 = (i - 1) / 3;
        const float cy = y + r2 * 24;
        wchar_t lb[64]; { const std::wstring nm = w8(BODIES[i].nome);
            swprintf(lb, 64, L"[%ls]  %ls", g_adm.body[i] ? L"x" : L" ", nm.c_str()); }
        btnDraw(ix + c * (iw / 3), cy, iw / 3 - 8, 20, lb, g_adm.body[i], true,
            g_adm.body[i] ? (ID2D1Brush*)bCyan : (ID2D1Brush*)bDim);
        btn(ix + c * (iw / 3), cy, iw / 3 - 8, 20, A_ADM_BODY0 + i);
    }
    y += 3 * 24 + 12;

    // ---- menu dobra: master + cada farol ----
    chk(ix, iw, g_adm.warp ? L"DOBRA — menu de destinos ATIVO" : L"DOBRA — oculta (ative p/ ver os destinos)",
        g_adm.warp, A_ADM_WTOG); y += 26;
    if (g_adm.warp) {
        for (int k = 0, vi = 0; k < N_WARP_DESTS; k++) {
            if (WARP_DESTS[k].bodyId >= 0) continue;
            const int c = vi % 3, r2 = vi / 3; vi++;
            const float cy = y + r2 * 24;
            wchar_t lb[64]; { const std::wstring nm = w8(WARP_DESTS[k].nome);
                swprintf(lb, 64, L"[%ls]  %ls", g_adm.dest[k] ? L"x" : L" ", nm.c_str()); }
            btnDraw(ix + c * (iw / 3), cy, iw / 3 - 8, 20, lb, g_adm.dest[k], true,
                g_adm.dest[k] ? (ID2D1Brush*)bAmber : (ID2D1Brush*)bDim);
            btn(ix + c * (iw / 3), cy, iw / 3 - 8, 20, A_ADM_WD0 + k);
        }
        y += 3 * 24 + 4;
    }
    y += 8;

    // ---- multiplicadores de tempo ----
    grpT(L"MULTIPLICADORES DE TEMPO — ×1 ×10 ×50 ×100 ×200 sempre ativos");
    for (int i = 5; i < N_WARPS; i++) {
        const int vi = i - 5, c = vi % 3, r2 = vi / 3;
        const float cy = y + r2 * 24;
        wchar_t lb[64];
        if (WARPS[i] >= 1000) swprintf(lb, 64, L"[%ls]  ×%dk", g_adm.tw[i] ? L"x" : L" ", WARPS[i] / 1000);
        else swprintf(lb, 64, L"[%ls]  ×%d", g_adm.tw[i] ? L"x" : L" ", WARPS[i]);
        btnDraw(ix + c * (iw / 3), cy, iw / 3 - 8, 20, lb, g_adm.tw[i], true,
            g_adm.tw[i] ? (ID2D1Brush*)bCyan : (ID2D1Brush*)bDim);
        btn(ix + c * (iw / 3), cy, iw / 3 - 8, 20, A_ADM_TW0 + i);
    }
    y += 2 * 24 + 12;

    // ---- recursos ----
    grpT(L"RECURSOS");
    chk(ix, iw / 2 - 6, L"COMBUSTÍVEL infinito", g_adm.infF, A_ADM_INFF);
    chk(ix + iw / 2 + 6, iw / 2 - 6, L"O₂ infinito", g_adm.infO, A_ADM_INFO);
    y += 26;
    chk(ix, iw, L"SEM LIMITE TÉRMICO — tolera qualquer temperatura (testes)", g_adm.noHeat, A_ADM_NOHEAT);
    y += 28;

    // ---- progressão — zerar p/ re-testar o fluxo de conquista ----
    grpT(L"PROGRESSÃO");
    {
        wchar_t lb[64]; swprintf(lb, 64, L"ZERAR MISSÕES + XP  (%.0f XP)", g_prog.xp);
        btnDraw(ix, y, iw / 2 - 6, 20, lb, false, true, bRed);
        btn(ix, y, iw / 2 - 6, 20, A_ADM_ZPROG);
    }
    y += 28;
    txt(fMonoS, L"configuração salva em admin.cfg", ix, y, iw, 14, bDim);
}

