// ui/hud.cpp — HUD de voo — navball, mapa, ADI, controles, telemetria, ações
#include "ui_internal.h"

void drawNavball(float cx, float cy, float R) {
    const Body& prim = primBody();
    Vec3 r, v; relToPrim(r, v);
    d2->FillEllipse({ { cx, cy }, R, R }, bPanel);
    ring(cx, cy, R, bBorder, 1.2f);
    // "horizonte": referencial local — radial para cima (topo do círculo)
    const double angR = std::atan2(r.z, r.x);          // radial (zenite)
    const double angV = std::atan2(v.z, v.x);          // velocidade
    const double angT = std::atan2(st.thrustDir.z, st.thrustDir.x); // nariz
    auto mark = [&](double angWorld, ID2D1Brush* b, float sz) {
        // projeção: direção relativa ao radial — 0 = topo
        const float a = (float)(angWorld - angR) - 1.5708f;
        const float mx = cx + cosf(a) * (R - 6), my = cy + sinf(a) * (R - 6);
        dot(mx, my, sz, b);
    };
    mark(angV, bGreen, 4);         // pró-grade
    mark(angV + PI, bRed, 3);      // retrógrada
    mark(angT, bOrange, 3.5f);     // nariz
    // seta radial (zenite)
    line(cx, cy, cx, cy - R + 2, bDim, 0.8f);
    txtC(fMonoS, w8(prim.nome), cx, cy + R + 5, 14, bDim);
}

// ---------- mapa 2D ----------
void drawMap() {
    // entre os chips do topo e a barra de ações — não cobre nenhum dos dois
    const float mL = uiW * 0.08f, mW = uiW * 0.84f;
    const float mT = std::max(50.f, uiH * 0.06f), mB = layout().warpY - 12;
    const float cx = uiW * 0.5f, cy = (mT + mB) / 2 + 10;
    // fundo opaco — a cena 3D não aparece por trás misturada ao mapa
    bFx->SetColor({ 0.016f, 0.027f, 0.051f, 0.97f });
    d2->FillRectangle({ mL, mT, mL + mW, mB }, bFx);
    panel(mL, mT, mW, mB - mT);
    txt(fTitle, L"MAPA DO SISTEMA", mL + 18, mT + 12, 400, 22, bGreen);
    txt(fMonoS, L"[M] fechar", mL + mW - 96, mT + 16, 90, 16, bDim);

    const int prim = st.primaryId;
    const Vec3 pp = primPosEff();        // centro: corpo primário ou farol
    // escala: caber a órbita mais distante entre filhos do primário e a nave
    double maxD = std::fabs(st.pos.x - pp.x) + std::fabs(st.pos.z - pp.z);
    maxD = std::hypot(st.pos.x - pp.x, st.pos.z - pp.z);
    for (int i = 0; i < 10; i++)
        if (st.primBcn < 0 && BODIES[i].parent == prim) maxD = std::max(maxD, BODIES[i].a * 1.08);
    if (st.targetId >= 0 && st.primBcn < 0 && BODIES[st.targetId].parent == prim)
        maxD = std::max(maxD, BODIES[st.targetId].a * 1.08);
    if (prim != 0) maxD = std::max(maxD, BODIES[prim].soi != HUGE_VAL ? BODIES[prim].soi * 1.05 : maxD);
    if (st.primBcn >= 0) maxD = std::max(maxD, WARP_DESTS[st.primBcn].rVis * 8);
    if (maxD < 1) maxD = 1;
    const double scl = std::min(mW, mB - mT - 70) * 0.47 / maxD;
    auto px = [&](double wx) { return (float)(cx + (wx - pp.x) * scl); };
    auto py = [&](double wz) { return (float)(cy + (wz - pp.z) * scl); };

    // órbitas dos filhos do primário
    for (int i = 0; i < 10; i++) {
        if (st.primBcn >= 0 || BODIES[i].parent != prim) continue;
        // pontilhada e suave, como as órbitas da cena 3D
        static ID2D1StrokeStyle* dots = nullptr;
        if (!dots) {
            const float pat[2] = { 0.1f, 5.f };
            d2f->CreateStrokeStyle({ D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                D2D1_LINE_JOIN_ROUND, 10, D2D1_DASH_STYLE_CUSTOM, 0 }, pat, 2, &dots);
        }
        const float rr = (float)(BODIES[i].a * scl);
        d2->DrawEllipse({ { cx, cy }, rr, rr }, bDim, 1.3f, dots);
    }
    // corpos (ou o farol no centro, quando ele é o primário local)
    if (st.primBcn >= 0) {
        const WarpDest& wd = WARP_DESTS[st.primBcn];
        dot(cx, cy, std::max(3.f, (float)(wd.rVis * scl)), bCyan);
        txt(fMonoS, w8(wd.nome), cx + 8, cy - 7, 120, 14, bDim);
    }
    for (int i = 0; i < 10; i++) {
        if (st.primBcn >= 0 || (BODIES[i].parent != prim && i != prim)) continue;
        const Body& b = BODIES[i];
        const float bx = i == prim ? cx : px(BP[i].x), by = i == prim ? cy : py(BP[i].z);
        const float br = std::max(3.f, (float)(b.r * scl));
        ID2D1SolidColorBrush* bb = i == st.targetId ? bGreen : bCyan;
        dot(bx, by, br, bb);
        txt(fMonoS, w8(b.nome), bx + br + 3, by - 7, 90, 14, bDim);
    }
    // nave
    const float sx = px(st.pos.x), sy = py(st.pos.z);
    dot(sx, sy, 4, bOrange);
    // trajetória prevista
    if (trajN > 1) {
        for (int i = 1; i < trajN; i++) {
            const float x1 = (float)(cx + trajPos[(i - 1) * 3] * UNIT * scl);
            const float y1 = (float)(cy + trajPos[(i - 1) * 3 + 2] * UNIT * scl);
            const float x2 = (float)(cx + trajPos[i * 3] * UNIT * scl);
            const float y2 = (float)(cy + trajPos[i * 3 + 2] * UNIT * scl);
            line(x1, y1, x2, y2, bCyan, 1);
        }
    }
    txt(fMonoS, w8(std::string("Referência: ") + primBody().nome + "   escala " + fmtKm(maxD)),
        mL + 18, mB - 24, 500, 16, bDim);
}


void drawADI(float cx, float cy, float R, const Vec3& relR, const Vec3& relV) {
    const Vec3 fwd = relV.lenSq() > 1 ? relV.normed() : relR.normed();
    const Vec3 upv = relR.normed();
    const double pitch = std::asin(std::max(-1.0, std::min(1.0, fwd.dot(upv))));
    const Vec3 nose = st.thrCmd > 0 ? st.thrustDir : (st.burnMode == "free" ? st.freeDir : fwd);
    const Vec3 side = Vec3(upv.y * fwd.z - upv.z * fwd.y, upv.z * fwd.x - upv.x * fwd.z,
                           upv.x * fwd.y - upv.y * fwd.x).normed();
    const double bank = std::atan2(nose.dot(side), nose.dot(upv));
    // R = raio do círculo; o canvas do JS tem raio útil 61 px — tudo escala por k
    const float k = R / 61.f;
    ID2D1EllipseGeometry* eg = nullptr;
    d2f->CreateEllipseGeometry({ {cx, cy}, R, R }, &eg);
    D2D1_LAYER_PARAMETERS1 lp = {};
    lp.geometricMask = eg;
    lp.maskAntialiasMode = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE;
    lp.opacity = 1.f;
    lp.maskTransform = D2D1::IdentityMatrix();
    lp.contentBounds = D2D1::InfiniteRect();          // zerado = nada é desenhado na camada
    d2->PushLayer(lp, nullptr);
    D2D1_MATRIX_3X2_F c0; d2->GetTransform(&c0);
    d2->SetTransform(D2D1::Matrix3x2F::Rotation((float)(-bank * 0.7 * 57.2958f), { cx, cy }) * c0);
    const float ppd = 66.f / 90.f * 1.15f * k;
    const float hp = (float)std::max(-105.6 * k, std::min(105.6 * (double)k, pitch * 57.3 * ppd));
    // céu (azul) acima, solo (marrom) abaixo do horizonte
    D2D1_RECT_F sky = { cx - R * 3, cy - R * 3, cx + R * 3, cy + hp };
    D2D1_RECT_F gnd = { cx - R * 3, cy + hp, cx + R * 3, cy + R * 3 };
    bFx->SetColor({ 0.184f, 0.494f, 0.769f, 1 }); d2->FillRectangle(&sky, bFx);
    bFx->SetColor({ 0.42f, 0.31f, 0.19f, 1 }); d2->FillRectangle(&gnd, bFx);
    bFx->SetColor({ 1, 1, 1, 0.55f });
    for (int pd : { -45, -30, -15, 15, 30, 45 }) {
        const float w2 = (std::abs(pd) == 30 ? 20 : 12) * k;
        line(cx - w2, cy + hp + pd * ppd, cx + w2, cy + hp + pd * ppd, bFx, 1.3f * k);
    }
    line(cx - R * 3, cy + hp, cx + R * 3, cy + hp, bFx, 2 * k);
    d2->SetTransform(c0);
    d2->PopLayer();
    eg->Release();
    bFx->SetColor({ 0.431f, 0.906f, 1.f, 0.7f });
    ring(cx, cy, R, bFx, 2 * k);
    // asa fixa (nariz)
    const float w3 = 3 * k;
    line(cx - 30 * k, cy, cx - 12 * k, cy, bAmber, w3);
    line(cx - 12 * k, cy, cx - 6 * k, cy + 7 * k, bAmber, w3);
    line(cx - 6 * k, cy + 7 * k, cx, cy + 2 * k, bAmber, w3);
    line(cx, cy + 2 * k, cx + 6 * k, cy + 7 * k, bAmber, w3);
    line(cx + 6 * k, cy + 7 * k, cx + 12 * k, cy, bAmber, w3);
    line(cx + 12 * k, cy, cx + 30 * k, cy, bAmber, w3);
    char pb[16]; snprintf(pb, sizeof pb, "%.0f°", pitch * 57.3);
    bFx->SetColor({ 0.494f, 0.941f, 0.784f, 1 });
    txtS(w8(pb), cx - R, cy - R + 2 * k, 2 * R, 14 * k, 11 * k, true, 1, bFx);
}

// ---------- poeira estelar (a mesma da abertura) ----------
// riscos voando para fora de (cx,cy); tt = fase acumulada, stretch alonga (salto)

void drawControls() {
    const Lay L = layout();
    const float x0 = L.ctrlX, y0 = L.ctrlY, pw = L.ctrlW;
    panel(x0, y0, pw, L.ctrlH);
    const float ix = x0 + 10, iw = pw - 20;
    float y = y0 + 8;

    // linha 1 — ACELERADOR: trilho arrastável + valor + cortar motor
    txt(fMonoS, L"ACELERADOR", ix, y + 4, 80, 14, bDim);
    {
        const float tx = ix + 84, tw = 190, ty = y + 10;
        D2D1_ROUNDED_RECT tr = { { tx, ty - 3, tx + tw, ty + 3 }, 3, 3 };
        d2->FillRoundedRectangle(&tr, bBtn);
        d2->DrawRoundedRectangle(&tr, bBorder, 0.8f);
        const float f = (float)clampd(st.throttle, 0, 1);
        if (f > 0.003f) {
            D2D1_ROUNDED_RECT fr = { { tx, ty - 3, tx + tw * f, ty + 3 }, 3, 3 };
            d2->FillRoundedRectangle(&fr, bAmber);
        }
        d2->FillEllipse({ { tx + tw * f, ty }, 7, 7 }, bAmber);
        d2->DrawEllipse({ { tx + tw * f, ty }, 7, 7 }, bWhite, 1);
        g_btns.push_back({ { tx - 8, y - 2, tx + tw + 8, y + 22 }, A_THRS, 0, nullptr });   // aux=0 → horizontal
        wchar_t b[16]; swprintf(b, 16, L"%.0f%%", st.throttle * 100);
        txt(fMono, b, tx + tw + 14, y + 2, 50, 16, bAmber);
        const float cw = 150, cx = ix + iw - cw;
        btnDraw(cx, y - 1, cw, 22, L"✕ CORTAR MOTOR  [X]", false, true, bRed);
        btn(cx, y - 1, cw, 22, A_CUT);
    }
    y += 30;

    // linha 2 — direção da queima manual (vale com o piloto automático desligado)
    {
        static const wchar_t* BL[] = { L"PRÓ-GRADE", L"RETRÓGRADO", L"RADIAL ↓", L"RADIAL ↑", L"LIVRE ←→" };
        static const char* BK[] = { "pro", "retro", "radIn", "radOut", "free" };
        const float gap = 5, bw = (iw - 4 * gap) / 5;
        for (int i = 0; i < 5; i++) {
            const bool on = st.burnMode == BK[i];
            btnDraw(ix + i * (bw + gap), y, bw, 24, BL[i], on, true, on ? bCyan : bWhite);
            btn(ix + i * (bw + gap), y, bw, 24, A_BURN0 + i);
        }
    }
    y += 30;

    // linha 3 — SAS: liga/desliga + modo de atitude
    {
        static const wchar_t* SL[] = { L"SEGURAR", L"PRO", L"RETRO", L"R.IN", L"R.OUT", L"ALVO" };
        static const char* SK[] = { "hold", "pro", "retro", "radin", "radout", "tgt" };
        const float gap = 5, tw0 = 74, bw = (iw - tw0 - 6 * gap) / 6;
        if (st.sas) bFx->SetColor({ 0.341f, 0.91f, 0.545f, 1 }); else bFx->SetColor({ 1.f, 0.545f, 0.596f, 1 });
        btnDraw(ix, y, tw0, 24, st.sas ? L"SAS: ON" : L"SAS: OFF", st.sas, true, bFx);
        btn(ix, y, tw0, 24, A_SASTOG);
        for (int i = 0; i < 6; i++) {
            const bool on = st.sas && st.sasMode == SK[i];
            const float bx = ix + tw0 + gap + i * (bw + gap);
            btnDraw(bx, y, bw, 24, SL[i], on, true, on ? bCyan : bWhite);
            btn(bx, y, bw, 24, A_SASM0 + i);
        }
    }
}

// ---------- painel DOBRA — motor de Alcubierre ----------
// formatadores portados de DobraEspacial/js/physics.js

void drawActionBar() {
    if (st.phase == "pre" || st.phase == "count") return;
    const float bw = 92, bh = 26, gap = 6;
    float x = 12, y = uiH - bh - 34;
    auto B = [&](const wchar_t* s, bool en, bool on, int act) {
        btnDraw(x, y, bw, bh, s, on, en, bGreen);
        if (en) btn(x, y, bw, bh, act);
        x += bw + gap;
    };
    B(L"VIAJAR", st.uiTravel, false, A_TRAVEL);
    B(L"ÓRBITA", st.uiCap, false, A_CAP);
    B(L"POUSAR", st.uiLand, false, A_LAND);
    B(L"DECOLAR", st.uiDep, false, A_DEP);
    B(L"CORRIGIR", st.uiFix, false, A_FIX);
    B(L"RETRAÇAR", st.uiRetrace, false, A_RETRACE);
    B(L"EVA", st.uiEva, st.eva, A_EVA);
    B(L"CABINE", true, st.cockpit, A_COCKPIT);
    B(L"MAPA", true, uiMap, A_MAP);
    if (admWarpOn()) {
        B(L"DOBRA", true, uiWarp, A_WPANEL);   // oculto quando o F3 desliga a dobra
        // bolha pronta para engatar → cometa de luz correndo no botão, como o
        // INICIAR MISSÃO: o jogo sinaliza "a dobra está esperando você"
        if (warpCanEngage() && !st.warpOn && st.phase != "pre")
            glowBorder(x - bw - gap, y, bw, bh);
    }
    {   // MISSOES — violeta: tom diferente dos botoes de acao
        btnDraw(x, y, bw, bh, L"MISSOES", g_misPan, true, bViol);
        btn(x, y, bw, bh, A_MISS);
        x += bw + gap;
    }
    B(L"AP", true, st.ap, A_AP);
    // throttle + warps compactos à direita
    // multiplicadores liberados no F3 (≤×200 sempre; os demais por checkbox)
    int nTw = 0; for (int i = 0; i < N_WARPS; i++) if (admTwOk(i)) nTw++;
    const float wx = uiW - 12 - nTw * 34, wy = layout().warpY;
    int vi = 0;
    for (int i = 0; i < N_WARPS; i++) {
        if (!admTwOk(i)) continue;
        char b[8]; snprintf(b, sizeof b, "%d", WARPS[i]);
        const std::string s = WARPS[i] >= 1000 ? std::to_string(WARPS[i] / 1000) + "k" : "×" + std::string(b);
        btnDraw(wx + vi * 34, wy, 30, bh, w8(s).c_str(), st.warpIdx == i, true, bGreen);
        btn(wx + vi * 34, wy, 30, bh, A_WARP0 + i);
        vi++;
    }
}

// ---------- menu inicial (phase == "pre") — painel lateral estilo JS ----------

void drawBanner(const Orb& el, const Body& prim) {
    const std::string w = warnText(el, prim);
    if (w.empty()) return;
    const float bw = 520, bx = uiW * 0.5f - bw / 2, by = 56;
    d2->FillRectangle({ bx, by, bx + bw, by + 30 }, bRed);
    txt(fMono, w8("⚠ " + w), bx + 12, by + 6, bw - 20, 18, bWhite);
}

// ---------- arraste de sliders (acelerador · volume) ----------

std::string etaText(const Orb& el) {
    if (!(st.phase == "cruise" || st.phase == "tBurn" || st.phase == "tWait")) return "—";
    const Body& tgt = BODIES[st.targetId];
    const double dT = st.pos.dist(BP[st.targetId]);
    if (dT < tgt.soi) {
        const Vec3 vr = Vec3().copy(st.vel).sub(BV[st.targetId]);
        const Vec3 to = (BP[st.targetId] - st.pos).normed();
        const double close = vr.dot(to);
        if (close > 1) return fmtT(std::max(0.0, dT - tgt.r) / close);
    } else if (el.bound) {
        bool ok = false;
        const double t = timeToRadius(el, tgt.parent == st.primaryId ? tgt.a : tgt.soi, ok);
        if (ok && std::isfinite(t)) return fmtT(t);
    }
    return "—";
}
void drawChips() {
    const double warpEff = st.thrCmd > 0 ? std::min(st.warp, 200.0) : st.warp;
    char wb[48];
    if (warpEff >= 1000) snprintf(wb, sizeof wb, "×%gk%s", warpEff / 1000, warpEff < st.warp ? " (queima)" : "");
    else snprintf(wb, sizeof wb, "×%g%s", warpEff, warpEff < st.warp ? " (queima)" : "");
    const std::wstring s[3] = { w8("T+ " + fmtT(st.met)), w8(phasePt(st.phase)), w8(wb) };
    ID2D1Brush* fg[3] = { bWhite, st.over ? bRed : bCyan, bAmber };
    float wd[3], tot = 0;
    for (int i = 0; i < 3; i++) { wd[i] = txtW(fMono, s[i]) + 28; tot += wd[i]; }
    float x = uiW * 0.5f - (tot + 20) / 2;
    for (int i = 0; i < 3; i++) {
        panel(x, 10, wd[i], 30);
        txt(fMono, s[i], x + 14, 16, wd[i], 18, fg[i]);
        x += wd[i] + 10;
    }
}
// pílula de som no canto superior direito — mesmo widget #music do JS
// (♪ ◂ nome ▸ ⏸ + trilho de volume)
void drawMusic() {
    const float pw = 178, px = uiW - pw - 14, py = 10;
    panel(px, py, pw, 30);
    float x = px + 10;
    txt(fMono, L"\x266A", x, py + 8, 12, 14, bDim); x += 15;                       // ♪
    btn(x, py + 4, 16, 22, A_MUS_P); txt(fMono, L"\x25C2", x + 2, py + 8, 14, 14, bCyan); x += 18;  // ◂
    txtC(fMonoS, w8(musTrackName()), x + 17, py + 9, 12, bLabel); x += 36;
    btn(x, py + 4, 16, 22, A_MUS_N); txt(fMono, L"\x25B8", x + 2, py + 8, 14, 14, bCyan); x += 20;  // ▸
    btn(x, py + 4, 16, 22, A_MUS_T);                                                  // ⏸ / ▶
    txt(fMono, musIsPlaying() ? L"\x23F8" : L"\x25B6", x + 2, py + 8, 14, 14, bCyan); x += 22;
    const float tw = px + pw - 12 - x, ty = py + 15;
    g_btns.push_back({ { x - 4, py + 4, x + tw + 4, py + 26 }, A_MUS_V, 0, nullptr });
    line(x, ty, x + tw, ty, bBorder);
    const float f = musGetVol() / 100.f;
    line(x, ty, x + tw * f, ty, bCyan);
    dot(x + tw * f, ty, 3.5f, bCyan);
}
// level: 2 = tudo · 1 = sem CORPO · 0 = só TELEMETRIA. paint=false só mede.
// Devolve a altura do painel — o chamador escolhe o maior nível que cabe.
extern const float TELE_W = 284, TELE_Y = 56;
float drawTelemetry(const Body& prim, const Vec3& relR, const Vec3& relV, const Orb& el, double alt,
                           int level, bool paint, float ph ) {
    const float pw = TELE_W, px = uiW - pw - 14.f, py = TELE_Y;
    if (paint) panel(px, py, pw, ph);
    const float ix = px + 12, iw = pw - 24;
    float y = py + 10;
    char b[160];

    auto h2 = [&](const std::wstring& s) {
        if (paint) txt(fMonoS, s, ix, y, iw, 14, bCyan);
        y += 17;
        if (paint) line(ix, y, ix + iw, y, bBorder);
        y += 6;
    };
    auto row = [&](const wchar_t* label, const std::string& val, ID2D1Brush* fg = nullptr) {
        const std::wstring wv = w8(val);
        if (paint) txt(fRow, label, ix, y, iw, 15, bDim);
        // valor que não cabe ao lado do rótulo desce para a linha seguinte
        if (txtW(fRowV, wv) > iw - txtW(fRow, label) - 10) y += 15;
        if (paint) txt(fRowV, wv, ix, y, iw, 15, fg ? fg : bWhite);
        y += 17;
    };

    h2(L"TELEMETRIA");
    row(L"Corpo primário", prim.nome);
    row(L"Altitude", st.phase == "pre" ? "na plataforma" : (alt >= 0 ? fmtKmJ(alt) : "subsuperfície"));
    // velocidade de deslocamento efetiva — sem ela a leitura "congela" em
    // dobra, porque a bolha move a nave sem mudar a velocidade cinemática.
    // A bolha só conta enquanto desloca de verdade (mesma condição da física):
    // após a chegada warpV decai a 0 sem mover a nave — sem o guard a leitura
    // mostrava ~0,4 c numa nave já orbitando
    const bool bub = st.warpV > 0.005 && !st.warpArrived;
    Vec3 vShow; vShow.copy(relV);
    if (bub) vShow.addScaled(st.warpDir, st.warpV * C_LIGHT);
    const double vLen = vShow.len();
    row(L"Velocidade rel.", fmtVel(vLen));
    if (bub) {   // velocidade de navegação em dobra — como no painel
        snprintf(b, sizeof b, "%.2fc (w = %.2f)", st.warpV, warpFactor(st.warpV));
        row(L"v da bolha", b, bCyan);
        // velocidade efetiva de aproximação ao alvo — a "velocidade real"
        // equivalente: quanto a distância nave↔alvo encolhe por segundo
        row(L"v p/ o alvo", fmtAppV(warpAppSpeed()), bCyan);
    }
    y -= 4;
    if (paint) {
        bFx->SetColor({ 0.56f, 0.66f, 0.74f, 1 });
        char kb[64];
        if (vLen * 3.6 >= 1e12) snprintf(kb, sizeof kb, "%s km/h", grpInt(vLen * 3.6).c_str());
        else snprintf(kb, sizeof kb, "%s km/h", grpInt(std::round(vLen * 3.6)).c_str());
        txt(fRowV, w8(kb), ix, y, iw, 14, bFx);
    }
    y += 15;
    row(L"Apoastro", el.bound ? fmtKmJ(el.ra - prim.r) : "escape");
    row(L"Periastro", el.bound ? fmtKmJ(el.rp - prim.r) : "—",
        el.bound && el.rp < prim.r + 30e3 ? bRed : nullptr);

    const Body& tgt = BODIES[st.targetId];
    const double dT = st.pos.dist(BP[st.targetId]);
    // farol de dobra marcado como alvo substitui alvo/distância nos mostradores
    if (st.selIsWarp && warpDest().bodyId < 0) {
        row(L"Alvo", std::string(warpDest().nome) + " (dobra)", bAmber);
        row(L"Distância ao alvo", fmtDistW(std::max(0.0, st.pos.dist(warpDestPos()) - warpDest().rVis)));
    } else {
        row(L"Alvo", tgt.nome, bAmber);
        row(L"Distância ao alvo", fmtKmJ(std::max(0.0, dT - tgt.r)));
    }
    row(L"Distância da Terra", fmtKmJ(std::max(0.0, st.pos.dist(BP[3]) - BODIES[3].r)));

    const std::string eta = paint ? etaText(el) : "—";
    row(L"Chegada ao alvo", eta);

    std::string win = "—";
    if (paint && st.phase == "tWait") {
        bool ok = false;
        const double wt = windowTime(ok);
        if (ok && std::isfinite(wt)) win = fmtT(std::max(0.0, wt));
    }
    row(L"Janela em", win);

    row(L"Δv restante", fmtVel(st.mass > st.dryMass ? VE * std::log(st.mass / st.dryMass) : 0));
    snprintf(b, sizeof b, "%.1f t", st.mass / 1000);
    row(L"Massa total", b);

    {   // motor
        const bool burning = st.thrCmd > 0 && st.fuel > 0;
        static const char* GUIDED[] = { "tBurn", "capture", "deorbit", "descent", "escape", "ascent", "coastApo", "circ" };
        bool guided = st.ap;
        for (auto g : GUIDED) if (st.phase == g) guided = true;
        const char* dirPt = "pró-grade";
        if (st.burnMode == "retro") dirPt = "retrógrado";
        else if (st.burnMode == "radIn") dirPt = "radial ↓";
        else if (st.burnMode == "radOut") dirPt = "radial ↑";
        else if (st.burnMode == "free") dirPt = "livre";
        const bool dry = st.fuel <= 0 && st.phase != "pre";   // na plataforma o tanque ainda não foi abastecido
        if (burning) snprintf(b, sizeof b, "QUEIMANDO %s %d%%", guided ? "auto" : dirPt, (int)std::round(st.thrCmd * 100));
        else snprintf(b, sizeof b, "%s", dry ? "SEM PROPELENTE" : "desligado");
        row(L"Motor", b, burning ? bAmber : (dry ? bRed : nullptr));
    }
    {   // SAS
        const char* sm = "SEGURAR";
        if (st.sasMode == "pro") sm = "PRÓ-GRADE";
        else if (st.sasMode == "retro") sm = "RETRÓGRADO";
        else if (st.sasMode == "radin") sm = "RADIAL ↓";
        else if (st.sasMode == "radout") sm = "RADIAL ↑";
        else if (st.sasMode == "tgt") sm = "ALVO";
        if (st.sas) bFx->SetColor({ 0.494f, 0.941f, 0.784f, 1 });   // #7ef0c8
        else bFx->SetColor({ 1.0f, 0.545f, 0.596f, 1 });            // #ff8b98
        row(L"SAS", st.sas ? sm : "desligado", bFx);
    }
    auto ua = [&](double m) {                      // evita o "-0.000"
        const double u = m / AU;
        snprintf(b, sizeof b, "%.3f UA", std::fabs(u) < 0.0005 ? 0.0 : u);
        return std::string(b);
    };
    row(L"Posição X", ua(st.pos.x));
    row(L"Posição Y", ua(st.pos.y));
    row(L"Posição Z", ua(st.pos.z));
    snprintf(b, sizeof b, "%s: %s θ%.0f° φ%.0f°", camFocus < 0 ? "Nave" : BODIES[camFocus].nome,
        fmtKmJ(camDist * 1e5).c_str(), camYaw * 57.29, camPitch * 57.29);
    row(L"Câmera", b);
    snprintf(b, sizeof b, "%.0f°C / %.0f°C", st.cabT, st.extT);
    row(L"Cabine / casco", b, st.extT > 80 ? bRed : (st.extT > 40 ? bAmber : nullptr));

    // ---- SISTEMAS: barras ----
    if (level < 1) return y + 4 - py;
    y += 6;
    h2(L"SISTEMAS");
    auto bar = [&](const wchar_t* label, const std::string& val, double pct, bool low, D2D1_COLOR_F c) {
        if (paint) {
            txt(fMonoS, label, ix, y, iw, 13, bDim);
            txt(fRowV, w8(val), ix, y - 1, iw, 14, bWhite);
            D2D1_ROUNDED_RECT rr = { { ix, y + 15, ix + iw, y + 21 }, 3, 3 };
            d2->FillRoundedRectangle(&rr, bBtn);
            const float f = (float)clampd(pct, 0, 1);
            if (f > 0.005f) {
                D2D1_ROUNDED_RECT fr = { { ix, y + 15, ix + iw * f, y + 21 }, 3, 3 };
                if (low) bFx->SetColor({ 1.0f, 0.353f, 0.431f, 1 }); else bFx->SetColor(c);
                d2->FillRoundedRectangle(&fr, bFx);
            }
        }
        y += 29;
    };
    const double fPct = st.fuel / std::max(1.0, st.fuelMax);
    snprintf(b, sizeof b, "%.0f%%", fPct * 100);
    bar(L"PROPELENTE", b, fPct, fPct < 0.25, { 1.0f, 0.702f, 0.278f, 1 });
    const double oPct = st.o2 / std::max(1e-9, st.o2Max);
    if (st.infO2) snprintf(b, sizeof b, "∞ infinito");
    else snprintf(b, sizeof b, "%.1f kg · %s", st.o2, fmtT(st.o2 / (std::max(1, st.crew) * O2_RATE)).c_str());
    bar(L"OXIGÊNIO", b, oPct, oPct < 0.3 && !st.infO2, { 0.431f, 0.906f, 1.0f, 1 });
    snprintf(b, sizeof b, "%d pess. · %.0f%%", st.crew, st.health);
    bar(L"TRIPULAÇÃO", b, st.health / 100, st.health < 40, { 0.494f, 0.941f, 0.784f, 1 });

    // ---- CORPO: dados do corpo primário ----
    if (level < 2) return y + 2 - py;
    y += 4;
    std::wstring nm = w8(prim.nome);
    for (auto& ch : nm) ch = (wchar_t)towupper(ch);
    h2(L"CORPO: " + nm);
    snprintf(b, sizeof b, "%.1f m/s²", prim.mu / (prim.r * prim.r));
    row(L"Gravidade", b);
    row(L"Atmosfera", prim.atmo ? prim.atmo : "—");
    row(L"Temperatura", prim.temp ? prim.temp : "—");
    const char e0 = prim.eva ? prim.eva[0] : 'n';
    if (e0 == 'n') row(L"EVA", "EVA impossível", bRed);
    else if (e0 == 's') row(L"EVA", "EVA com traje", bAmber);
    else { bFx->SetColor({ 0.494f, 0.941f, 0.784f, 1 }); row(L"EVA", "EVA livre (sem traje)", bFx); }
    if (prim.evaWhy && prim.evaWhy[0]) {
        // nota explicativa — altura medida p/ o painel fechar justo no texto
        const std::wstring why = w8(prim.evaWhy);
        IDWriteTextLayout* lay = nullptr;
        dw->CreateTextLayout(why.c_str(), (UINT32)why.size(), fMonoS, iw, 200, &lay);
        DWRITE_TEXT_METRICS m = {};
        if (lay) { lay->GetMetrics(&m); lay->Release(); }
        if (paint) txt(fMonoS, why, ix, y + 1, iw, m.height + 4, bDim);
        y += m.height + 4;
    }
    // buraco negro — r_s, distância ao horizonte e dilatação de tempo local
    if (st.primBcn >= 0 && WARP_DESTS[st.primBcn].horiz > 0) {
        const WarpDest& bh = WARP_DESTS[st.primBcn];
        const double d = st.pos.dist(warpDestPosI(st.primBcn));
        snprintf(b, sizeof b, "%.1f km  (2GM/c²)", bh.horiz / 1e3);
        row(L"Horizonte r_s", b);
        row(L"Dist. horizonte", fmtKm(d - bh.horiz).c_str(),
            d < bh.horiz * 6 ? bRed : (d < bh.horiz * 200 ? bAmber : nullptr));
        snprintf(b, sizeof b, "%.5f", std::sqrt(std::max(0.0, 1.0 - bh.horiz / d)));
        row(L"Dilatação τ/t", b);
        snprintf(b, sizeof b, "%.2f c", std::sqrt(std::min(1.0, bh.horiz / d)));
        row(L"v de escape local", b);
    }
    return y + 8 - py;
}

// ---------- tela de abertura ----------
// "SPACE PROJECT" rasterizado em GDI → nuvem de pontos; cada ponto vira uma
// partícula que voa até a sua posição na letra
