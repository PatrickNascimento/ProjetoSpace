// ui/splash.cpp — tela de abertura + FX de conquista (partículas de texto)
#include "ui_internal.h"

std::vector<TitlePt> g_tp;
float g_tpAR = 0.12f;               // altura/largura do bloco de texto
float hsh(unsigned n) {
    n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15;
    return (n & 0xFFFFFF) / 16777216.f;
}
void buildTitlePts() {
    const int bw = 1800, bh = 280;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = bw; bi.bmiHeader.biHeight = -bh;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bm || !bits) { DeleteDC(dc); return; }
    HGDIOBJ ob = SelectObject(dc, bm);
    HFONT f = CreateFontW(-170, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ of = SelectObject(dc, f);
    memset(bits, 0, (size_t)bw * bh * 4);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    RECT rc = { 0, 0, bw, bh };
    DrawTextW(dc, L"SPACE PROJECT", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    GdiFlush();
    const unsigned* px = (const unsigned*)bits;
    int x0 = bw, x1 = 0, y0 = bh, y1 = 0;
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++)
        if ((px[y * bw + x] & 0xFF) > 128) {
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
    if (x1 > x0) {
        const float wd = (float)(x1 - x0), mx = (x0 + x1) / 2.f, my = (y0 + y1) / 2.f;
        g_tpAR = (y1 - y0) / wd;
        unsigned n = 0;
        for (int y = y0; y <= y1; y += 4) for (int x = x0; x <= x1; x += 4) {
            if ((px[y * bw + x] & 0xFF) <= 128) continue;
            n++;
            g_tp.push_back({ (x - mx) / wd, (y - my) / wd, hsh(n * 3 + 1), hsh(n * 3 + 2), hsh(n * 3 + 3) });
        }
    }
    SelectObject(dc, of); DeleteObject(f);
    SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
}

void drawSplash() {
    if (g_tp.empty()) buildTitlePts();
    const float t = (float)uiClock;
    float ko = 0;                                   // 0→1 na transição de saída
    if (g_splashOut >= 0) {
        ko = (float)((uiClock - g_splashOut) / 0.9);
        if (ko >= 1) { uiSplash = false; return; }
    }
    const float fade = 1 - ko;
    const float cx = uiW * 0.5f, cy = uiH * 0.40f;

    // véu escuro sobre o céu 3D — destaca o título
    bFx->SetColor({ 0.008f, 0.014f, 0.04f, 0.42f * fade });
    d2->FillRectangle({ 0, 0, (float)uiW, (float)uiH }, bFx);

    // poeira estelar voando do centro para fora (acelera na saída → "salto")
    const float maxR = sqrtf((float)uiW * uiW + (float)uiH * uiH) * 0.6f;
    const float tt = t + ko * ko * 14;
    drawDust(cx, cy, maxR, tt, fade, ko * 0.35f, 300);

    // título em partículas — voam até a letra, brilham quando a luz passa
    const float tw = std::min(uiW * 0.80f, 1280.f);
    float sweep = t * 0.32f; sweep = (sweep - floorf(sweep)) * 1.7f - 0.85f;
    for (auto& p : g_tp) {
        float k = (t - 0.25f - p.c * 1.1f) / 1.7f;
        k = k < 0 ? 0 : (k > 1 ? 1 : k);
        const float e = 1 - (1 - k) * (1 - k) * (1 - k);                 // ease-out cúbico
        const float hx = cx + p.x * tw + sinf(t * 1.3f + p.b * 40) * 0.9f;
        const float hy = cy + p.y * tw + cosf(t * 1.1f + p.a * 40) * 0.9f;
        const float sx = cx + (p.a - 0.5f) * uiW * 1.7f, sy = cy + (p.b - 0.5f) * uiH * 1.9f;
        float x = sx + (hx - sx) * e, y = sy + (hy - sy) * e;
        // o cursor empurra as partículas
        const float dx = x - g_mouseX, dy = y - g_mouseY, d = sqrtf(dx * dx + dy * dy) + 1e-3f;
        if (d < 95) { const float f = (1 - d / 95) * 42; x += dx / d * f; y += dy / d * f; }
        // saída: explodem a partir do centro
        if (ko > 0) { const float s = 1 + ko * ko * (3 + p.c * 6); x = cx + (x - cx) * s; y = cy + (y - cy) * s; }
        const float g = expf(-(p.x - sweep) * (p.x - sweep) / (2 * 0.045f * 0.045f));
        const float tw2 = 0.62f + 0.38f * sinf(t * 2.3f + p.b * 6.28f);
        const float al = (0.25f + 0.75f * e) * (tw2 + g) * fade;
        bFx->SetColor({ 0.36f + 0.1f * p.a + 0.6f * g, 0.72f + 0.2f * p.a + 0.28f * g, 1.f, std::min(1.f, al) });
        const float s = 1.1f + 0.5f * p.c + g * 1.1f;
        d2->FillRectangle({ x - s, y - s, x + s, y + s }, bFx);
    }

    // subtítulo
    const float th = tw * g_tpAR;
    float ks = (t - 2.4f) / 0.9f; ks = (ks < 0 ? 0 : (ks > 1 ? 1 : ks)) * fade;
    if (ks > 0) {
        bFx->SetColor({ 0.62f, 0.76f, 0.86f, 0.85f * ks });
        txtC(fMono, L"S I M U L A D O R   D O   S I S T E M A   S O L A R", cx, cy + th / 2 + 26, 18, bFx);
    }

    // botão — a luz corre letra por letra e contorna a borda
    float kb = (t - 2.9f) / 0.8f; kb = (kb < 0 ? 0 : (kb > 1 ? 1 : kb)) * fade;
    if (kb <= 0) return;
    static const wchar_t* LBL = L"INICIAR MISSÃO";
    const int n = (int)wcslen(LBL);
    const float step = 19, bw = n * step + 64, bh = 54;
    const float bx = cx - bw / 2, by = cy + th / 2 + 92;
    const bool hover = g_mouseX >= bx && g_mouseX <= bx + bw && g_mouseY >= by && g_mouseY <= by + bh;
    D2D1_ROUNDED_RECT rr = { { bx, by, bx + bw, by + bh }, 8, 8 };
    bFx->SetColor({ 0.03f, 0.07f, 0.12f, 0.72f * kb });
    d2->FillRoundedRectangle(&rr, bFx);
    bFx->SetColor({ 0.431f, 0.906f, 1.f, (hover ? 0.22f : 0.07f) * kb });
    d2->FillRoundedRectangle(&rr, bFx);
    bFx->SetColor({ 0.431f, 0.906f, 1.f, (hover ? 0.95f : 0.45f) * kb });
    d2->DrawRoundedRectangle(&rr, bFx, 1.2f);
    // luz percorrendo o contorno
    {
        const float per = 2 * (bw + bh);
        for (int i = 0; i < 26; i++) {
            float q = t * 0.22f - i * 0.006f; q = (q - floorf(q)) * per;
            float x, y;
            if (q < bw) { x = bx + q; y = by; }
            else if (q < bw + bh) { x = bx + bw; y = by + (q - bw); }
            else if (q < 2 * bw + bh) { x = bx + bw - (q - bw - bh); y = by + bh; }
            else { x = bx; y = by + bh - (q - 2 * bw - bh); }
            const float a = (1 - i / 26.f);
            bFx->SetColor({ 0.75f, 0.96f, 1.f, a * a * kb });
            d2->FillEllipse({ { x, y }, 1.2f + 1.8f * a, 1.2f + 1.8f * a }, bFx);
        }
    }
    // luz correndo entre as letras
    float lp = t * 0.55f; lp = (lp - floorf(lp)) * 1.5f - 0.25f;
    const float lx0 = cx - n * step / 2, ly = by + (bh - 24) / 2;
    for (int i = 0; i < n; i++) {
        const float u = (i + 0.5f) / n;
        const float g = expf(-(u - lp) * (u - lp) / (2 * 0.075f * 0.075f));
        const float lx = lx0 + i * step;
        if (g > 0.03f) {
            bFx->SetColor({ 0.5f, 0.92f, 1.f, 0.22f * g * kb });
            d2->FillEllipse({ { lx + step / 2, by + bh / 2 }, 13 + 6 * g, 15 + 6 * g }, bFx);
        }
        const float base = hover ? 0.75f : 0.45f;
        bFx->SetColor({ 0.43f + 0.57f * g, 0.8f + 0.2f * g, 0.92f + 0.08f * g, (base + (1 - base) * g) * kb });
        d2->DrawText(LBL + i, 1, fBtnL, D2D1_RECT_F{ lx - 6, ly, lx + step + 6, ly + 26 }, bFx);
    }
    bFx->SetColor({ 0.49f, 0.65f, 0.76f, 0.7f * kb });
    txtC(fMonoS, L"clique ou ENTER  ·  abre em tela cheia", cx, by + bh + 16, 14, bFx);
    if (kb > 0.5f && g_splashOut < 0) btn(bx, by, bw, bh, A_START);

    // ✕ no canto superior direito — abre o menu para sair (mesmo estilo do botão)
    {
        const float xw = 46, xh = 44, xx = uiW - xw - 18, xy = 18;
        const bool hov = g_mouseX >= xx && g_mouseX <= xx + xw && g_mouseY >= xy && g_mouseY <= xy + xh;
        D2D1_ROUNDED_RECT xr = { { xx, xy, xx + xw, xy + xh }, 8, 8 };
        bFx->SetColor({ 0.03f, 0.07f, 0.12f, 0.72f * kb });
        d2->FillRoundedRectangle(&xr, bFx);
        bFx->SetColor({ 0.431f, 0.906f, 1.f, (hov ? 0.22f : 0.07f) * kb });
        d2->FillRoundedRectangle(&xr, bFx);
        bFx->SetColor({ 0.431f, 0.906f, 1.f, (hov ? 0.95f : 0.45f) * kb });
        d2->DrawRoundedRectangle(&xr, bFx, 1.2f);
        const float p = 14;
        bFx->SetColor({ 0.62f, 0.86f, 0.98f, (hov ? 1.f : 0.7f) * kb });
        line(xx + p, xy + p, xx + xw - p, xy + xh - p, bFx, 2);
        line(xx + xw - p, xy + p, xx + p, xy + xh - p, bFx, 2);
        if (kb > 0.5f && g_splashOut < 0) btn(xx, xy, xw, xh, A_PAUSE);
    }
}

// ---------- menu do ESC ----------

struct Prt { float sx, sy, tx, ty, dl, wx, wy; };
struct AchFx {
    bool on = false; double t0 = 0; bool ach = false;
    std::vector<Prt> pts;   // palavra (brancas)
    std::vector<Prt> gpts;  // "+N XP" (verdes)
} g_ach;

// renderiza o texto num WIC bitmap e devolve os pontos com tinta
std::vector<D2D1_POINT_2F> textPts(const wchar_t* s, float pxH) {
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
    IWICImagingFactory* wic = nullptr;
    IWICBitmap* wbmp = nullptr;
    ID2D1RenderTarget* wrt = nullptr;
    ID2D1SolidColorBrush* wb = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))))
        { if (lay) lay->Release(); return out; }
    if (FAILED(wic->CreateBitmap(bw, bh, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &wbmp)))
        { wic->Release(); if (lay) lay->Release(); return out; }
    D2D1_RENDER_TARGET_PROPERTIES rp = {};
    rp.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
    rp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    rp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    d2f->CreateWicBitmapRenderTarget(wbmp, &rp, &wrt);
    if (wrt) {
        wrt->CreateSolidColorBrush({ 1, 1, 1, 1 }, &wb);
        wrt->BeginDraw();
        wrt->Clear({ 0, 0, 0, 0 });
        if (lay) wrt->DrawTextLayout({ 4, 4 }, lay, wb);
        wrt->EndDraw();
    }
    IWICBitmapLock* lock = nullptr;
    if (wbmp && SUCCEEDED(wbmp->Lock(nullptr, WICBitmapLockRead, &lock))) {
        UINT32 sz = 0; BYTE* bits = nullptr;
        lock->GetDataPointer(&sz, &bits);
        UINT32 stride = bw * 4;
        if (bits) for (UINT32 yy = 0; yy < bh; yy += 2)
            for (UINT32 xx = 0; xx < bw; xx += 2) {
                const BYTE a = bits[yy * stride + xx * 4 + 3];
                if (a > 110) out.push_back({ (float)xx, (float)yy });
            }
        lock->Release();
    }
    if (wb) wb->Release();
    if (wrt) wrt->Release();
    if (wbmp) wbmp->Release();
    wic->Release();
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
            dst.push_back({ uiW * 0.5f + cosf(a) * rr, uiH * 0.4f + sinf(a) * rr * 0.7f,
                uiW * 0.5f - mx / 2 + hit[i].x, oy + hit[i].y,
                dl0 + (float)(rand() % 40) / 100.f,
                // vento próprio de cada partícula: deriva p/ a direita + subida
                // leve com rajada aleatória — é o que dá o efeito de dissipação
                50.f + (float)(rand() % 190), -45.f + (float)(rand() % 85) });
        }
    };
    scatter(textPts(word.c_str(), ach ? 56.f : 34.f), uiH * cyc, 0.0f, g_ach.pts, ach ? 3200 : 1800);
    wchar_t xb[32]; swprintf(xb, 32, L"+%d XP", xp);
    scatter(textPts(xb, ach ? 32.f : 23.f), uiH * (cyc + 0.10f), 0.5f, g_ach.gpts, ach ? 900 : 550);
}
void achDraw() {
    if (!g_ach.on) return;
    const float t = (float)(uiClock - g_ach.t0);
    if (t > 6.2f) { g_ach.on = false; return; }
    auto run = [&](const std::vector<Prt>& v, ID2D1SolidColorBrush* br, float r0) {
        for (const Prt& p : v) {
            const float lt = t - p.dl;
            if (lt <= 0) continue;
            float x = p.tx, y = p.ty, a;
            if (lt < 1.0f) {                       // convergencia (ease-out)
                const float k = 1 - lt, e = 1 - k * k * k;
                x = p.sx + (p.tx - p.sx) * e; y = p.sy + (p.ty - p.sy) * e;
                a = lt;
            } else if (t < 3.9f) {                 // sustenta — a palavra formada
                a = 1;
            } else {                               // dissipação — o vento leva:
                // cada partícula acelera no seu vetor (k²) e a rajada as espalha
                const float k = t - 3.9f;
                x = p.tx + p.wx * k * k * 0.85f;
                y = p.ty + p.wy * k * k * 0.55f - k * 14.f;
                a = std::max(0.f, 1.f - k * 0.55f);
            }
            if (a <= 0.01f) continue;
            D2D1_COLOR_F c; br->GetColor(&c); c.a *= std::min(1.f, a);
            bFx->SetColor(c);
            d2->FillEllipse({ { x, y }, r0, r0 }, bFx);
        }
    };
    run(g_ach.pts, bWhite, g_ach.ach ? 1.5f : 1.2f);
    run(g_ach.gpts, bGreen, g_ach.ach ? 1.3f : 1.1f);
}

// ---------- painel administrativo (F3) ----------
