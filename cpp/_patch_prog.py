import io
src = io.open('src/ui.cpp', encoding='utf-8').read()

# 1) pincel violeta
src = src.replace(
"static ID2D1SolidColorBrush* bGreen, * bDim, * bCyan, * bOrange, * bRed, * bPanel, * bWhite, * bAmber;",
"static ID2D1SolidColorBrush* bGreen, * bDim, * bCyan, * bOrange, * bRed, * bPanel, * bWhite, * bAmber, * bViol;")
src = src.replace(
"    mk({ 1.0f, 0.702f, 0.278f, 1 }, &bAmber);      // #ffb347",
"    mk({ 1.0f, 0.702f, 0.278f, 1 }, &bAmber);      // #ffb347\n    mk({ 0.72f, 0.55f, 1.0f, 1 }, &bViol);       // violeta — MISSOES")

# 2) enum A_MISS
src = src.replace(
"    A_QUIT, A_RESUME, A_RESET,          // menu do ESC",
"    A_QUIT, A_RESUME, A_RESET, A_MISS,  // menu do ESC + MISSOES")

# 3) painel de missoes + FX de particulas — antes do drawAdmin
MISSIONS_BLOCK = r'''
// ---------- painel de missoes + progressao (XP) ----------
static bool g_misPan = false;                // painel MISSOES aberto

static void drawMissions() {
    if (!g_misPan) return;
    const float pw = 620, ph = 30 + 20 + N_MISSIONS * 24 + 70;
    const float px = W * 0.5f - pw / 2, py = std::max(16.f, H * 0.5f - ph / 2);
    panel(px, py, pw, ph);
    const float ix = px + 16, iw = pw - 32;
    float y = py + 12;
    txt(fTitle, L"MISSOES", ix, y, 200, 20, bViol);
    {   wchar_t xb[64]; swprintf(xb, 64, L"XP total: %.0f", g_prog.xp);
        txt(fMonoS, xb, px + pw - 190, y + 5, 174, 14, bGreen); }
    y += 26;
    line(ix, y, ix + iw, y, bBorder); y += 8;
    for (int i = 0; i < N_MISSIONS; i++) {
        const Mission& m = MISSIONS[i];
        const bool done = g_prog.mission[i];
        bFx->SetColor(done ? D2D1_COLOR_F{ 0.3f, 0.9f, 0.5f, 0.10f }
                           : D2D1_COLOR_F{ 0.5f, 0.55f, 0.6f, 0.04f });
        d2->FillRectangle({ ix, y, ix + iw, y + 21 }, bFx);
        wchar_t lb[160];
        swprintf(lb, 160, L"[%ls]  %ls — %ls", done ? L"x" : L" ",
            w8(m.nome).c_str(), w8(m.desc).c_str());
        txt(fMonoS, lb, ix + 6, y + 4, iw - 90, 14, done ? bGreen : bDim);
        wchar_t xb[24]; swprintf(xb, 24, L"+%d XP", m.xp);
        txt(fMonoS, xb, ix + iw - 76, y + 4, 70, 14, done ? bGreen : bAmber);
        y += 24;
    }
    y += 6; line(ix, y, ix + iw, y, bBorder); y += 8;
    if (g_prog.warpUnlocked) {
        txt(fMonoS, L"CONQUISTA: DESBRAVADOR DO SISTEMA EXTERIOR — dobra liberada!",
            ix, y, iw, 14, bAmber);
    } else {
        wchar_t lb[160];
        swprintf(lb, 160, L"Conquista oculta: orbite Urano %ls e Netuno %ls — libera a DOBRA",
            g_prog.orbited[7] ? L"(feito)" : L"", g_prog.orbited[8] ? L"(feito)" : L"");
        txt(fMonoS, lb, ix, y, iw, 14, bDim);
    }
}

// ---------- FX de conquista — particulas que formam o texto ----------
// brancas formam a palavra; verdes formam "+N XP" — convergem, sustentam, dissipam
struct Prt { float sx, sy, tx, ty, dl; };
static struct AchFx {
    bool on = false; double t0 = 0; bool ach = false;
    std::vector<Prt> pts;   // palavra (brancas)
    std::vector<Prt> gpts;  // "+N XP" (verdes)
} g_ach;

// renderiza o texto num bitmap legivel por CPU e devolve os pontos amostrados
static std::vector<D2D1_POINT_2F> textPts(const wchar_t* s, float pxH) {
    std::vector<D2D1_POINT_2F> out;
    IDWriteTextFormat* fmt = nullptr;
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_BOLD,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, pxH, L"pt-br", &fmt);
    if (!fmt) return out;
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s, (UINT32)wcslen(s), fmt, 4000, 200, &lay);
    fmt->Release();
    DWRITE_TEXT_METRICS tm = {}; if (lay) lay->GetMetrics(&tm);
    const UINT32 bw = (UINT32)std::max(1.0f, tm.width + 8), bh = (UINT32)std::max(1.0f, tm.height + 8);
    ID2D1BitmapRenderTarget* brt = nullptr;
    d2->CreateCompatibleRenderTarget(&brt, { (float)bw, (float)bh });
    if (!brt) { if (lay) lay->Release(); return out; }
    ID2D1SolidColorBrush* wb = nullptr;
    brt->CreateSolidColorBrush({ 1, 1, 1, 1 }, &wb);
    brt->BeginDraw();
    brt->Clear({ 0, 0, 0, 0 });
    if (lay) brt->DrawTextLayout({ 4, 4 }, lay, wb);
    brt->EndDraw();
    ID2D1Bitmap* srcb = nullptr; brt->GetBitmap(&srcb);
    ID2D1Bitmap1* cpu = nullptr;
    D2D1_BITMAP_PROPERTIES1 cbp = {};
    cbp.pixelFormat.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    cbp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    cbp.bitmapOptions = D2D1_BITMAP_OPTIONS_CANNOT_DRAW | D2D1_BITMAP_OPTIONS_CPU_READ;
    d2->CreateBitmap({ bw, bh }, nullptr, 0, &cbp, &cpu);
    if (cpu && srcb) cpu->CopyFromBitmap(nullptr, srcb, nullptr);
    D2D1_MAPPED_RECT mr = {};
    if (cpu && SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ, &mr))) {
        const UINT32 stride = mr.pitch;
        for (UINT32 yy = 0; yy < bh; yy += 2)
            for (UINT32 xx = 0; xx < bw; xx += 2) {
                const BYTE a = mr.bits[yy * stride + xx * 4 + 3];
                if (a > 110) out.push_back({ (float)xx, (float)yy });
            }
        cpu->Unmap();
    }
    if (cpu) cpu->Release();
    if (srcb) srcb->Release();
    if (wb) wb->Release();
    brt->Release();
    if (lay) lay->Release();
    return out;
}
void achSpawn(const std::wstring& word, int xp, bool ach) {
    g_ach.on = true; g_ach.t0 = uiClock; g_ach.ach = ach;
    g_ach.pts.clear(); g_ach.gpts.clear();
    const float cyc = ach ? 0.34f : 0.38f;
    auto scatter = [&](const std::vector<D2D1_POINT_2F>& hit, float oy, float dl0,
                       std::vector<Prt>& dst, int cap) {
        const int n = (int)hit.size(), step = std::max(1, n / cap);
        float mx = 0; for (auto& p : hit) mx = std::max(mx, p.x);
        for (int i = 0; i < n; i += step) {
            const float a = (float)(rand() % 628) / 100.f, rr = 300 + rand() % 340;
            dst.push_back({ W * 0.5f + cosf(a) * rr, H * 0.4f + sinf(a) * rr * 0.7f,
                W * 0.5f - mx / 2 + hit[i].x, oy + hit[i].y,
                dl0 + (float)(rand() % 40) / 100.f });
        }
    };
    scatter(textPts(word.c_str(), ach ? 40.f : 26.f), H * cyc, 0.0f, g_ach.pts, ach ? 900 : 600);
    wchar_t xb[32]; swprintf(xb, 32, L"+%d XP", xp);
    scatter(textPts(xb, ach ? 26.f : 19.f), H * (cyc + 0.09f), 0.5f, g_ach.gpts, 260);
}
static void achDraw() {
    if (!g_ach.on) return;
    const float t = (float)(uiClock - g_ach.t0);
    if (t > 5.0f) { g_ach.on = false; return; }
    auto run = [&](const std::vector<Prt>& v, ID2D1SolidColorBrush* br, float r0) {
        for (const Prt& p : v) {
            const float lt = t - p.dl;
            if (lt <= 0) continue;
            float x = p.tx, y = p.ty, a;
            if (lt < 1.0f) {                       // convergencia (ease-out)
                const float k = 1 - lt, e = 1 - k * k * k;
                x = p.sx + (p.tx - p.sx) * e; y = p.sy + (p.ty - p.sy) * e;
                a = lt;
            } else if (t < 4.0f) {                 // sustenta — a palavra formada
                a = 1;
            } else {                               // dissipacao
                const float k = (t - 4.0f);
                x = p.tx + (p.tx - W * 0.5f) * k * 0.5f;
                y = p.ty - k * 60.f;
                a = std::max(0.f, 1 - k);
            }
            if (a <= 0.01f) continue;
            D2D1_COLOR_F c; br->GetColor(&c); c.a *= std::min(1.f, a);
            bFx->SetColor(c);
            d2->FillEllipse({ { x, y }, r0, r0 }, bFx);
        }
    };
    run(g_ach.pts, bWhite, g_ach.ach ? 2.1f : 1.7f);
    run(g_ach.gpts, bGreen, g_ach.ach ? 1.9f : 1.6f);
}

// ---------- painel administrativo (F3) ----------'''
src = src.replace(
"// ---------- painel administrativo (F3) ----------", MISSIONS_BLOCK)

# 4) botao MISSOES na barra de acoes
src = src.replace(
"""    B(L"AP", true, st.ap, A_AP);""",
"""    {   // MISSOES — violeta: tom diferente dos botoes de acao
        btnDraw(x, y, bw, bh, L"MISSOES", g_misPan, true, bViol);
        btn(x, y, bw, bh, A_MISS);
        x += bw + gap;
    }
    B(L"AP", true, st.ap, A_AP);""")

# 5) caso no uiClick
src = src.replace(
"        case A_PAUSE: uiPause = true; break;",
"""        case A_MISS: g_misPan = !g_misPan; break;
        case A_PAUSE: uiPause = true; break;""")

# 6) eventos + paineis + XP no canto
src = src.replace(
"    drawAdmin();",
"""    {   // eventos de progressao: XP/missao/conquista -> toast + particulas
        char en[80]; int exp_ = 0; bool each = false;
        while (progEvent(en, &exp_, &each)) {
            if (each) {   // conquista: libera o menu dobra e todos os farois
                g_adm.warp = true;
                for (int k = 0; k < N_WARP_DESTS; k++) g_adm.dest[k] = true;
                admSave();
                toast("CONQUISTA DESBLOQUEADA — motor de dobra e todos os destinos liberados!", "warn");
                achSpawn(L"CONQUISTA DESBLOQUEADA", exp_, true);
            } else {
                toast(std::string("+") + std::to_string(exp_) + " XP — " + en, "warn");
                achSpawn(w8(en), exp_, false);
            }
        }
    }
    drawMissions();
    drawAdmin();
    achDraw();
    // XP — canto superior esquerdo
    if (!uiSplash) {
        wchar_t xb[32]; swprintf(xb, 32, L"XP %.0f", g_prog.xp);
        txt(fMonoS, xb, 14, 14, 120, 16, bGreen);
    }""")

# 7) botao MISSOES no menu do ESC — linha do switch, a esquerda
src = src.replace(
"""    line(px + 24, py + 132, px + pw - 24, py + 132, bBorder);""",
"""    {   // MISSOES — botao violeta na linha das configuracoes
        const float my = py + 106;
        D2D1_ROUNDED_RECT mb = { { px + 150, my - 1, px + 150 + 110, my + 26 }, 6, 6 };
        bFx->SetColor({ 0.16f, 0.10f, 0.28f, 0.85f });
        d2->FillRoundedRectangle(&mb, bFx);
        d2->DrawRoundedRectangle(&mb, bViol, 1.1f);
        txtS(L"MISSOES", px + 150, my - 1, 110, 26, 12, true, 1, bViol);
        btn(px + 150, my - 1, 110, 26, A_MISS);
    }
    line(px + 24, py + 132, px + pw - 24, py + 132, bBorder);""")

# 8) progLoad no init
src = src.replace("    admLoad();", "    admLoad();\n    progLoad();")

io.open('src/ui.cpp','w',encoding='utf-8').write(src)
print("ok")
