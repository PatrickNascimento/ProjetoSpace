// ui.cpp — HUD 2D com Direct2D + DirectWrite sobre o backbuffer D3D11
// espelha os painéis do index.html: telemetria, alvo, toasts, navball, mapa
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cmath>
#include <string>
#include <vector>
#include <deque>
#include "sim.h"
#include "ui.h"
#include "gfx.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

bool uiMap = false;
bool uiWarp = false;                                   // painel DOBRA
// v alvo do motor de dobra (frações de c) — presets do painel
static const int N_WARP_VSTEPS = 13;
static const double WARP_VSTEPS[13] = { 0.2, 0.5, 0.9, 1, 2, 5, 10, 50, 200, 1000, 10000, 50000, 100000 };
bool uiFullscreen = false;                 // janela cobrindo a tela (arte full)
bool uiSplash = true;                      // tela de abertura
bool uiStartReq = false;                   // main: entrar em tela cheia
static double g_splashOut = -1;            // instante do clique (transição de saída)
static float g_mouseX = -9999, g_mouseY = -9999;
static float g_destScr = 0;                                   // scroll da lista de destinos do menu
static float g_destView[4] = { 0, 0, 0, 0 };                  // viewport da lista (hit-test da roda)
bool uiPause = false;                      // menu do ESC (pausa a simulação)
bool uiQuitReq = false;                    // main: fechar o jogo
static bool g_cpInfo = false;              // painel INFO no vidro da cabine
static int g_dragAct = 0;                  // slider sendo arrastado (0 = nenhum)
static D2D1_RECT_F g_dragR = {};
static float g_dragOX = 0, g_dragOY = 0;   // offset do ponto de agarre (painel flutuante)
// painel DOBRA flutuante — posição arrastável; -1e9 = ainda não posicionado (centra)
static float g_wpx = -1e9f, g_wpy = -1e9f;
static bool  g_wtele = false;              // telemetria expandida (oculta por padrão)
static D2D1_RECT_F g_wPanR = {};           // retângulo atual do painel p/ engolir cliques

// configuração do menu inicial
const char* uiMat = "al";
int uiCrew = 3;
double uiFuelT = 500;
int uiO2d = 15;

static IDXGISwapChain* g_swap;
static ID2D1Factory1* d2f;
static ID2D1Device* d2dev;
static ID2D1DeviceContext* d2;
static IDWriteFactory* dw;
static IDWriteTextFormat* fMono, * fMonoS, * fTitle, * fBig;
static IDWriteTextFormat* fRow, * fRowV, * fBtnL;   // linhas da telemetria · letras do botão de abertura
static ID2D1SolidColorBrush* bFx;                   // pincel de cor variável (efeitos)
static ID2D1SolidColorBrush* bGreen, * bDim, * bCyan, * bOrange, * bRed, * bPanel, * bWhite, * bAmber;
static ID2D1SolidColorBrush* bBorder, * bBtn, * bBtnOn, * bLabel;
static ID2D1Bitmap1* bmpCpCut = nullptr, * bmpCpFull = nullptr;
static int W = 1600, H = 900;

static void txt(IDWriteTextFormat* f, const std::wstring& s, float x, float y, float w, float h, ID2D1Brush* b);
static float hsh(unsigned n);
static std::string fmtKmJ(double m);
static std::string fmtDistW(double m);   // distância p/ dobra (al/UA/km)
static float txtW(IDWriteTextFormat* f, const std::wstring& s);

// ---------- botões clicáveis ----------
enum Act {
    A_NONE,
    A_TRAVEL, A_CAP, A_LAND, A_DEP, A_EVA, A_FIX, A_RETRACE,
    A_COCKPIT, A_MAP, A_AP, A_SAS, A_HELMET,
    A_THR,                              // trilho do throttle: valor no aux
    A_LAUNCH,
    A_FUEL,                             // toggle combustível infinito
    A_CREW_D, A_CREW_I, A_FUEL_D, A_FUEL_I, A_O2_D, A_O2_I,
    A_START,                            // botão da tela de abertura
    A_QUIT, A_RESUME, A_RESET,          // menu do ESC
    A_PAUSE,                            // ✕ da abertura — abre o menu
    A_ORBITS,                           // toggle linhas orbitais
    A_THRS,                             // slider do acelerador (arrastável)
    A_CUT, A_SASTOG, A_CPINFO,
    A_MUS_P, A_MUS_N, A_MUS_T,          // pílula de música: ◂ ▸ ⏸
    A_MUS_V,                            // trilho do volume (arrastável)
    A_WPANEL,                           // botão DOBRA — abre/fecha o painel
    A_WENG,                             // engatar/desengatar a bolha
    A_WDRAG,                            // barra de título do painel (arrastável)
    A_WTELE,                            // expande/recolhe a telemetria do painel
    A_WDEST0 = 600,                     // A_WDEST0+i = destino de dobra i
    A_WV0 = 620,                        // A_WV0+i = v alvo i (WARP_VSTEPS)
    A_BURN0 = 400,                      // A_BURN0+i = modo de queima i (pro/retro/radIn/radOut/free)
    A_SASM0 = 500,                      // A_SASM0+i = modo do SAS i
    // faixas indexadas — espaçadas p/ não colidir com as ações acima
    A_WARP0 = 100,                      // A_WARP0+i = setWarpIdx(i)
    A_DEST0 = 200,                      // A_DEST0+i = destino i
    A_MAT0 = 300,                       // A_MAT0+i = material i
};
struct Btn { D2D1_RECT_F r; int act; float aux; const wchar_t* tip; };
static std::vector<Btn> g_btns;
static void btn(float x, float y, float w, float h, int act, float aux = 0) {
    g_btns.push_back({ { x, y, x + w, y + h }, act, aux, nullptr });
}
static void btnDraw(float x, float y, float w, float h, const wchar_t* s,
                    bool on, bool en, ID2D1Brush* fg) {
    D2D1_ROUNDED_RECT rr = { { x, y, x + w, y + h }, 4, 4 };
    // desabilitado: só um contorno tênue, sem preenchimento (vermelho fica p/ alertas)
    if (en) d2->FillRoundedRectangle(&rr, on ? bBtnOn : bBtn);
    d2->DrawRoundedRectangle(&rr, en ? bBorder : bBtn, 0.8f);
    IDWriteTextFormat* f = fMonoS;
    DWRITE_TEXT_METRICS m;
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s, (UINT32)wcslen(s), f, 1000, 40, &lay);
    if (lay) { lay->GetMetrics(&m); lay->Release(); } else { m.width = 0; }
    txt(fMonoS, s, x + (w - m.width) / 2, y + (h - 12) / 2, w, h, en ? fg : bDim);
}

struct Toast2 { std::wstring msg; double t; };
static std::deque<Toast2> toasts;
static double uiClock = 0;
double uiDt = 1.0 / 60;                    // tempo real do quadro (main atualiza)

// ---------- helpers ----------
static std::wstring w8(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static void txt(IDWriteTextFormat* f, const std::wstring& s, float x, float y, float w, float h, ID2D1Brush* b) {
    D2D1_RECT_F r = { x, y, x + w, y + h };
    d2->DrawText(s.c_str(), (UINT32)s.size(), f, &r, b);
}
// texto centralizado horizontalmente em cx
static void txtC(IDWriteTextFormat* f, const std::wstring& s, float cx, float y, float h, ID2D1Brush* b) {
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 1000, h + 8, &lay);
    DWRITE_TEXT_METRICS m = {};
    if (lay) { lay->GetMetrics(&m); lay->Release(); }
    D2D1_RECT_F r = { cx - m.width / 2, y, cx + m.width / 2 + 8, y + h };
    d2->DrawText(s.c_str(), (UINT32)s.size(), f, &r, b);
}
// texto com tamanho arbitrário, alinhado dentro de uma caixa
// ha: 0 esquerda · 1 centro · 2 direita — sempre centrado na vertical
static void txtS(const std::wstring& s, float x, float y, float w, float h, float px, bool bold,
                 int ha, ID2D1Brush* b) {
    static std::vector<std::pair<int, IDWriteTextFormat*>> cache;
    const int key = (int)(px * 4 + 0.5f) * 2 + (bold ? 1 : 0);
    IDWriteTextFormat* f = nullptr;
    for (auto& c : cache) if (c.first == key) { f = c.second; break; }
    if (!f) {
        dw->CreateTextFormat(L"Consolas", nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, std::max(4.f, px), L"pt-br", &f);
        if (!f) return;
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        cache.push_back({ key, f });
    }
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, std::max(1.f, w), std::max(1.f, h), &lay);
    if (!lay) return;
    lay->SetTextAlignment(ha == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : ha == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                           : DWRITE_TEXT_ALIGNMENT_LEADING);
    lay->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2->DrawTextLayout({ x, y }, lay, b, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    lay->Release();
}
static void line(float x1, float y1, float x2, float y2, ID2D1Brush* b, float w = 1) {
    d2->DrawLine({ x1, y1 }, { x2, y2 }, b, w);
}
static void dot(float x, float y, float r, ID2D1Brush* b) {
    d2->FillEllipse({ {x, y}, r, r }, b);
}
static void ring(float x, float y, float r, ID2D1Brush* b, float w = 1) {
    d2->DrawEllipse({ {x, y}, r, r }, b, w);
}
static void panel(float x, float y, float w, float h) {
    D2D1_ROUNDED_RECT rr = { { x, y, x + w, y + h }, 6, 6 };
    d2->FillRoundedRectangle(&rr, bPanel);
    d2->DrawRoundedRectangle(&rr, bBorder, 0.9f);
}
static std::string fmtMet(double s) {
    const int d = (int)(s / 86400); s -= d * 86400;
    const int h = (int)(s / 3600); s -= h * 3600;
    const int m = (int)(s / 60); s -= m * 60;
    char b[64];
    if (d) snprintf(b, sizeof b, "T+%dd %02d:%02d:%02d", d, h, m, (int)s);
    else snprintf(b, sizeof b, "T+%02d:%02d:%02d", h, m, (int)s);
    return b;
}
static std::string fmtKm(double m) {
    char b[64];
    const double a = std::fabs(m);
    if (a >= 1e9) snprintf(b, sizeof b, "%.2f Gm", m / 1e9);
    else if (a >= 1e6) snprintf(b, sizeof b, "%.1f Mm", m / 1e6);
    else snprintf(b, sizeof b, "%.1f km", m / 1e3);
    return b;
}

static const char* phasePt(const std::string& k) {
    static const char* K[] = { "pre","count","ascent","coastApo","circ","orbit","escape","tWait","tBurn",
        "cruise","capture","deorbit","descent","landed","dead" };
    static const char* P[] = { "PRÉ-LANÇAMENTO","CONTAGEM","SUBIDA","ARCO BALÍSTICO","CIRCULARIZAÇÃO","EM ÓRBITA",
        "ESCAPANDO DA SOI","AGUARDANDO JANELA","QUEIMA DE TRANSFERÊNCIA","CRUZEIRO INTERPLANETÁRIO",
        "INSERÇÃO ORBITAL","DESORBITANDO","DESCIDA — ATERRISSAGEM","NA SUPERFÍCIE","MISSÃO PERDIDA" };
    for (int i = 0; i < 15; i++) if (k == K[i]) return P[i];
    return k.c_str();
}

// ---------- init ----------
bool uiInit(ID3D11Device* dev, IDXGISwapChain* swap) {
    g_swap = swap;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), (void**)&d2f))) return false;
    IDXGIDevice* dxgi = nullptr;
    if (FAILED(dev->QueryInterface(&dxgi))) return false;
    HRESULT hr = d2f->CreateDevice(dxgi, &d2dev);
    dxgi->Release();
    if (FAILED(hr)) return false;
    if (FAILED(d2dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&dw))) return false;
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 14, L"pt-br", &fMono);
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 11, L"pt-br", &fMonoS);
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 15, L"pt-br", &fTitle);
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 42, L"pt-br", &fBig);
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 12, L"pt-br", &fRow);
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 12, L"pt-br", &fRowV);
    fRowV->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    fRowV->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 19, L"pt-br", &fBtnL);
    fBtnL->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    const auto mk = [](D2D1_COLOR_F c, ID2D1SolidColorBrush** b) {
        D2D1_BRUSH_PROPERTIES bp = {}; bp.opacity = c.a;
        d2->CreateSolidColorBrush(c, bp, b);
    };
    d2->CreateSolidColorBrush({ 1, 1, 1, 1 }, &bFx);
    // paleta do tema JS: --cy #6ee7ff · --amber #ffb347 · --danger #ff5a6e
    // --bg rgba(8,14,24,.74) · texto #eaf6ff/#9db4c4
    mk({ 0.66f, 0.87f, 1.0f, 1 }, &bGreen);        // leituras/dados — azul-gelo
    mk({ 0.49f, 0.65f, 0.76f, 0.9f }, &bDim);      // #7d97a8 ~ #8fb8cc
    mk({ 0.431f, 0.906f, 1.0f, 1 }, &bCyan);       // #6ee7ff
    mk({ 1.0f, 0.7f, 0.3f, 1 }, &bOrange);
    mk({ 1.0f, 0.353f, 0.431f, 1 }, &bRed);        // #ff5a6e
    mk({ 0.031f, 0.055f, 0.094f, 0.76f }, &bPanel);// rgba(8,14,24,.74)
    mk({ 0.918f, 0.965f, 1.0f, 1 }, &bWhite);      // #eaf6ff
    mk({ 1.0f, 0.702f, 0.278f, 1 }, &bAmber);      // #ffb347
    mk({ 0.431f, 0.906f, 1.0f, 0.28f }, &bBorder); // borda dos painéis (cy .22~.35)
    mk({ 0.431f, 0.906f, 1.0f, 0.09f }, &bBtn);    // fundo de botão (cy .08)
    mk({ 0.431f, 0.906f, 1.0f, 0.30f }, &bBtnOn);  // botão ativo (cy .28)
    mk({ 0.62f, 0.78f, 1.0f, 0.85f }, &bLabel);    // etiquetas dos corpos #9fc8ff
    // arte da cabine — recortada (janela) e full (tela cheia)
    IWICImagingFactory* wic = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
        auto load = [&](const wchar_t* p1, const wchar_t* p2, ID2D1Bitmap1** out) {
            IWICBitmapDecoder* dec = nullptr;
            if (FAILED(wic->CreateDecoderFromFilename(p1, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec))
                && FAILED(wic->CreateDecoderFromFilename(p2, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec))) return;
            IWICBitmapFrameDecode* fr = nullptr;
            dec->GetFrame(0, &fr);
            IWICFormatConverter* conv = nullptr;
            wic->CreateFormatConverter(&conv);
            conv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
            d2->CreateBitmapFromWicBitmap(conv, nullptr, out);
            conv->Release(); fr->Release(); dec->Release();
        };
        load(L"assets\\cockpit\\cockpit_cut.png", L"cockpit_cut.png", &bmpCpCut);
        load(L"assets\\cockpit\\cockpitfull.png", L"cockpitfull.png", &bmpCpFull);
        wic->Release();
    }
    return true;
}
void uiResize(int w, int h) { W = w; H = h; }
void uiShutdown() {}
void uiToast(const std::string& m) {
    toasts.push_back({ w8(m), uiClock });
    while (toasts.size() > 4) toasts.pop_front();
}

// ---------- layout compartilhado da faixa inferior ----------
// barra de ações à esquerda, warps à direita (sobem uma linha se a janela for
// estreita), navball logo acima dos warps — nada se encosta
struct Lay { float barY, warpY, navCx, navCy, navR, ctrlX, ctrlY, ctrlW, ctrlH; };
static Lay layout() {
    Lay L;
    L.barY = H - 60.f;
    const bool narrow = W < 12 + 10 * 98 + 24 + N_WARPS * 34 + 12;
    L.warpY = narrow ? L.barY - 32 : L.barY;
    L.navR = 54;
    L.navCx = W - 20.f - L.navR;
    L.navCy = L.warpY - 32 - L.navR;
    L.ctrlX = 12; L.ctrlW = 486; L.ctrlH = 100;
    L.ctrlY = std::min(L.barY, L.warpY) - 10 - L.ctrlH;
    return L;
}
static bool hitRect(const D2D1_RECT_F& a, const D2D1_RECT_F& b) {
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

// ---------- navball ----------
static void drawNavball(float cx, float cy, float R) {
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
static void drawMap() {
    // entre os chips do topo e a barra de ações — não cobre nenhum dos dois
    const float mL = W * 0.08f, mW = W * 0.84f;
    const float mT = std::max(50.f, H * 0.06f), mB = layout().warpY - 12;
    const float cx = W * 0.5f, cy = (mT + mB) / 2 + 10;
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

static std::string fmtT(double s) {
    const int d = (int)(s / 86400); s -= d * 86400;
    const int h = (int)(s / 3600); s -= h * 3600;
    const int m = (int)(s / 60); s -= m * 60;
    char b[64];
    if (d) snprintf(b, sizeof b, "%dd %d:%02d:%02d", d, h, m, (int)s);
    else snprintf(b, sizeof b, "%d:%02d:%02d", h, m, (int)s);
    return b;
}
static std::string fmtVel(double ms) {
    char b[64];
    if (ms >= 1000) snprintf(b, sizeof b, "%.2f km/s", ms / 1e3);
    else snprintf(b, sizeof b, "%.0f m/s", ms);
    return b;
}
// velocidade efetiva de aproximação ao alvo (m/s) — "a velocidade real que a
// nave teria se não estivesse em dobra": quanto a distância nave↔alvo encolhe
// por segundo = vel. relativa projetada no rumo do alvo + deslocamento da bolha
static double warpAppSpeed() {
    Vec3 to, tv(0, 0, 0);
    if (st.selIsWarp && warpDest().bodyId < 0) to = warpDestPos() - st.pos;
    else { to = BP[st.targetId] - st.pos; tv = BV[st.targetId]; }
    const double d = to.len();
    if (d < 1) return 0;
    const Vec3 u = to.normed();
    return st.vel.dot(u) - tv.dot(u) + st.warpV * C_LIGHT * st.warpDir.dot(u);
}
static std::string fmtAppV(double ms) {
    char b[96];
    if (ms >= 1e7) snprintf(b, sizeof b, "%.3g km/s  (%.3gc)", ms / 1e3, ms / C_LIGHT);
    else snprintf(b, sizeof b, "%s", fmtVel(ms).c_str());
    return b;
}
static std::string warnText(const Orb& el, const Body& prim) {
    static const char* QUIET[] = { "pre", "landed", "count", "ascent", "coastApo", "circ", "deorbit", "descent" };
    if (st.over) return "";
    for (auto q : QUIET) if (st.phase == q) return "";
    if (trajHit.on) {
        char b[128];
        snprintf(b, sizeof b, "IMPACTO PREVISTO — %s em T-%s",
            trajHit.bcn >= 0 ? WARP_DESTS[trajHit.bcn].nome : BODIES[trajHit.id].nome, fmtT(trajHit.t).c_str());
        return b;
    }
    if (el.bound && el.rp < prim.r) return "ÓRBITA INTERSEPTA A SUPERFÍCIE";
    if (el.bound && prim.rho0 && el.rp < prim.r + 150e3) return "PERIASTRO NA ATMOSFERA — decaimento orbital";
    return "";
}

// ---------- ADI — horizonte artificial (espelho do drawNavball canvas do JS) ----------
static void drawADI(float cx, float cy, float R, const Vec3& relR, const Vec3& relV) {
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
static void drawDust(float cx, float cy, float maxR, float tt, float fade, float stretch, int n) {
    for (unsigned i = 0; i < (unsigned)n; i++) {
        const float a = hsh(i * 5 + 11) * 6.2832f, sp = 0.03f + 0.09f * hsh(i * 5 + 12);
        float u = tt * sp + hsh(i * 5 + 13); u -= floorf(u);
        const float r = u * u * maxR + 18;
        const float ca = cosf(a), sa = sinf(a);
        const float al = std::min(1.f, u * 3.f) * (0.3f + 0.7f * hsh(i * 5 + 14)) * fade;
        const float tint = hsh(i * 5 + 15);
        if (tint < 0.6f) bFx->SetColor({ 0.85f, 0.93f, 1.f, al });
        else if (tint < 0.85f) bFx->SetColor({ 0.43f, 0.9f, 1.f, al });
        else bFx->SetColor({ 1.f, 0.75f, 0.4f, al });
        const float len = r * (0.012f + 0.03f * u + stretch);
        d2->DrawLine({ cx + ca * (r - len), cy + sa * (r - len) }, { cx + ca * r, cy + sa * r }, bFx, 0.7f + 1.6f * u);
    }
}

// ---------- túnel de dobra na cabine — port do ForwardView (DobraEspacial) ----------
// estrelas em túnel convergindo ao ponto de fuga (direção da bolha), com
// aberração (compress), glow central e anel tracejado da parede — tudo com
// alfa baixo para o HUD continuar legível por cima
static void drawWarpTunnel() {
    struct WS { float th, a, z, s; int c; };
    static WS wst[240]; static bool wstInit = false;
    static const float COLS[5][3] = {
        { 0.81f, 0.90f, 1.f }, { 1, 1, 1 }, { 1, 0.95f, 0.81f }, { 1, 0.85f, 0.63f }, { 0.62f, 0.76f, 1.f }
    };
    auto ur = [] { return rand() / (float)RAND_MAX; };
    if (!wstInit) {
        wstInit = true;
        for (auto& s : wst) {
            s.th = 0.04f + powf(ur(), 1.6f) * 0.95f;
            s.a = ur() * 6.2832f;
            s.z = 0.06f + ur() * 0.95f;
            s.c = (int)(ur() * 5);
            s.s = 0.6f + ur() * 1.4f;
        }
    }
    // ponto de fuga = direção da bolha projetada no vidro; atrás da câmera → centro
    float pcx = W * 0.5f, pcy = H * 0.44f;
    {
        float sx, sy;
        if (gfxProject((st.pos.x + st.warpDir.x * 1e8) * SC, 0, (st.pos.z + st.warpDir.z * 1e8) * SC, &sx, &sy)) {
            pcx = std::max(W * 0.15f, std::min(W * 0.85f, sx));
            pcy = std::max(H * 0.10f, std::min(H * 0.80f, sy));
        }
    }
    const float focal = std::min((float)W, (float)H) * 0.62f;
    const float v = (float)st.warpV;
    const float compress = 1.f / (1.f + v * 0.18f);          // aberração do JS
    const float sweep = 0.02f + 2.2f * (v / (v + 4.f));
    const float dz = sweep * (float)uiDt * 60.f * 0.016f;

    // glow central à frente — elipses concêntricas de alfa baixo
    const float glow = std::min(0.5f, v * 0.02f);
    for (int g = 5; g >= 1; g--) {
        const float rr = focal * 0.5f * g / 5.f;
        bFx->SetColor({ 0.55f, 0.75f, 1.f, glow * 0.14f });
        d2->FillEllipse({ { pcx, pcy }, rr, rr * 0.75f }, bFx);
    }
    for (auto& s : wst) {
        s.z -= dz * (1.05f - s.th * 0.4f);
        if (s.z <= 0.045f) {
            s.th = 0.04f + powf(ur(), 1.6f) * 0.95f;
            s.a = ur() * 6.2832f; s.z = 1.f; s.c = (int)(ur() * 5);
        }
        const float th = s.th * compress;
        const float r1 = tanf(th) * focal / s.z;
        const float r0 = tanf(th) * focal / (s.z + dz * 8.f);
        const float x1 = pcx + cosf(s.a) * r1, y1 = pcy + sinf(s.a) * r1;
        const float x0 = pcx + cosf(s.a) * r0, y0 = pcy + sinf(s.a) * r0;
        const float bright = std::min(1.f, 1.15f - s.z) * 0.7f;
        if (bright <= 0.02f) continue;
        const auto& cc = COLS[s.c];
        bFx->SetColor({ cc[0], cc[1], cc[2], bright });
        d2->DrawLine({ x0, y0 }, { x1, y1 }, bFx, s.s * std::min(1.f, 1.3f - s.z));
    }
    // anel tracejado da parede da bolha — referência constante (como no JS)
    const float rb = std::min((float)W, (float)H) * 0.36f;
    bFx->SetColor({ 0.35f, 0.67f, 1.f, 0.3f });
    for (int i = 0; i < 48; i += 2) {
        const float a0 = i / 48.f * 6.2832f, a1 = (i + 1) / 48.f * 6.2832f;
        d2->DrawLine({ pcx + cosf(a0) * rb, pcy + sinf(a0) * rb },
                     { pcx + cosf(a1) * rb, pcy + sinf(a1) * rb }, bFx, 1.4f);
    }
}

// ---------- HUD do vidro (espelho do drawHUD do JS) ----------
static void drawGlassHUD(const Vec3& relR, const Vec3& relV, double alt,
                         float sL, float sT, float sW, float sH, bool fsMode) {
    // geometria do vidro por arte (medida nas imagens): a recortada é quase
    // full-bleed; a full tem o vidro central entre as paredes
    const float GL = fsMode ? sL + sW * 0.26f : sL;
    const float GR_ = fsMode ? sL + sW * 0.74f : sL + sW;
    const float GT = sT + sH * (fsMode ? 0.049f : 0.075f);
    const float GB = sT + sH * (fsMode ? 0.712f : 0.59f);
    const float GC = (GT + GB) / 2;
    const float CX = W * 0.5f;
    // cores do canvas: CY rgba(110,231,255,.8) · GR rgba(126,240,200,.9) · AM rgba(255,179,71,.9)
    static ID2D1SolidColorBrush* cCY = nullptr, * cGR = nullptr, * cAM = nullptr, * cCYd = nullptr, * cMG = nullptr;
    if (!cCY) {
        d2->CreateSolidColorBrush({ 0.431f, 0.906f, 1.f, 0.8f }, &cCY);
        d2->CreateSolidColorBrush({ 0.494f, 0.941f, 0.784f, 0.9f }, &cGR);
        d2->CreateSolidColorBrush({ 1.f, 0.702f, 0.278f, 0.9f }, &cAM);
        d2->CreateSolidColorBrush({ 0.431f, 0.906f, 1.f, 0.55f }, &cCYd);
        d2->CreateSolidColorBrush({ 1.f, 0.55f, 0.85f, 0.9f }, &cMG);
    }
    // fillText(texto, x, y) do canvas: centrado em x, linha de base em y (11px)
    auto label = [&](const std::string& t, float x, float yBase, ID2D1Brush* b) {
        txtS(w8(t), x - 150, yBase - 12, 300, 14, 11, false, 1, b);
    };
    auto up = [](std::string t) {
        std::wstring w = w8(t);
        for (auto& ch : w) ch = (wchar_t)towupper(ch);
        return w;
    };

    // indicador de centro — direção do nariz
    ring(CX, GC, 4, cCYd, 1.4f);
    line(CX - 18, GC, CX - 8, GC, cCYd, 1.4f);
    line(CX + 8, GC, CX + 18, GC, cCYd, 1.4f);
    line(CX, GC - 18, CX, GC - 8, cCYd, 1.4f);
    line(CX, GC + 8, CX, GC + 18, cCYd, 1.4f);

    // flight path marker — vetor velocidade projetado na janela
    if (relV.lenSq() > 1) {
        float sx, sy;
        if (gfxProject((st.pos.x + relV.x * 60) * SC, 0, (st.pos.z + relV.z * 60) * SC, &sx, &sy)) {
            const float px = std::max(GL + 60, std::min(GR_ - 60, sx));
            const float py = std::max(GT + 14, std::min(GB - 18, sy));
            ring(px, py, 9, cGR, 1.4f);
            line(px - 19, py, px - 9, py, cGR, 1.4f);
            line(px + 9, py, px + 19, py, cGR, 1.4f);
            line(px, py - 9, px, py - 17, cGR, 1.4f);
            label("VETOR VEL", px, py + 26, cGR);
        }
    }
    // marcador de corpo — seta flutuante ~50 km acima da superfície (na direção
    // da nave); some quando o corpo já ocupa o vidro — você já está vendo ele
    auto bodyMark = [&](const Vec3& cpos, double r, ID2D1Brush* col, const std::wstring& txt) {
        const double dC = st.pos.dist(cpos);
        if (r / std::max(1.0, dC) > 0.26) return;            // raio aparente >~15°
        const Vec3 mk = Vec3().copy(cpos).add(
            Vec3().copy(st.pos).sub(cpos).normed().mul(r + 5e4));
        float sx, sy;
        if (!gfxProject(mk.x * SC, 0, mk.z * SC, &sx, &sy)) return;
        const float px = std::max(GL + 70, std::min(GR_ - 70, sx));
        const float py = std::max(GT + 40, std::min(GB - 18, sy));
        const float bob = sinf((float)uiClock * 4.5f) * 5.f;
        const float ay = py - 14 + bob;                      // ponta da seta
        line(px, ay - 13, px, ay, col, 1.6f);                // haste
        line(px - 7, ay - 9, px, ay, col, 1.6f);             // farpa esq
        line(px + 7, ay - 9, px, ay, col, 1.6f);             // farpa dir
        ring(px, py, 3.2f, col, 1.2f);                       // ponto na superfície
        if (!txt.empty()) txtS(txt, px - 150, py + 10, 300, 14, 11, false, 1, col);
    };
    // marcador do alvo — seta âmbar com nome e distância; suprimido quando o
    // alvo marcado é um farol de dobra (o marcador DOBRA passa a ser o alvo)
    if (st.targetId >= 0 && st.targetId != st.primaryId && !(st.selIsWarp && warpDest().bodyId < 0)) {
        const double dT = std::max(0.0, st.pos.dist(BP[st.targetId]) - BODIES[st.targetId].r);
        bodyMark(BP[st.targetId], BODIES[st.targetId].r, cAM, up(BODIES[st.targetId].nome) + L" " + w8(fmtKmJ(dT)));
    }
    // marcador do primário — seta ciano
    if (st.primaryId != 0) bodyMark(BP[st.primaryId], BODIES[st.primaryId].r, cCY, up(BODIES[st.primaryId].nome));
    // marcador do destino de dobra — faróis fora de BODIES (estrelas, Plutão);
    // magenta p/ não confundir com alvo (âmbar) nem primário (ciano)
    {
        const WarpDest& wd = warpDest();
        if (wd.bodyId < 0 && st.selIsWarp) {
            const Vec3 dp = warpDestPos();
            const double dd = std::max(0.0, st.pos.dist(dp) - wd.rVis);
            bodyMark(dp, wd.rVis, cMG, up(std::string("DOBRA ") + wd.nome) + L" " + w8(fmtDistW(dd)));
        }
    }
    // fita de rumo — ângulo da proa no plano da eclíptica
    {
        float cd[3]; gfxCamDir(cd);
        const float hdg = fmodf(atan2f(cd[0], cd[2]) * 57.2958f + 360, 360);
        const float tapeW = 320, tx = CX - tapeW / 2, ty = GT + 6;
        bFx->SetColor({ 0.039f, 0.063f, 0.102f, 0.55f });
        d2->FillRectangle({ tx, ty, tx + tapeW, ty + 20 }, bFx);
        d2->DrawRectangle({ tx, ty, tx + tapeW, ty + 20 }, cCYd, 1.4f);
        static const char* CARD[] = { "N", "L", "S", "O" };
        for (int a = -60; a <= 60; a += 15) {
            const float h2 = fmodf(hdg + a + 360, 360);
            const float sxx = CX + (a / 60.f) * (tapeW / 2 - 10);
            const bool big = fmodf(h2, 90) < 8 || fmodf(h2, 90) > 82;
            line(sxx, ty + 20, sxx, ty + (big ? 10 : 14), cCYd, 1.4f);
            if (big) label(CARD[(int)lroundf(h2 / 90) % 4], sxx, ty + 9, cCY);
        }
        char hb[24]; snprintf(hb, sizeof hb, "HDG %.0f°", hdg);
        label(hb, CX, ty - 6, cGR);
    }
    // fitas laterais — VEL (esq) e ALT (dir), 70px dentro do vidro
    bFx->SetColor({ 0.431f, 0.906f, 1.f, 0.4f });
    d2->DrawRectangle({ GL + 70, GC - 70, GL + 134, GC + 70 }, bFx, 1.4f);
    d2->DrawRectangle({ GR_ - 134, GC - 70, GR_ - 70, GC + 70 }, bFx, 1.4f);
    label("VEL", GL + 102, GC - 78, cGR);
    label(fmtVel(relV.len()), GL + 102, GC + 4, cGR);
    label("ALT", GR_ - 102, GC - 78, cGR);
    label(st.phase == "landed" ? "superfície" : fmtKmJ(std::max(0.0, alt)), GR_ - 102, GC + 4, cGR);
    // velocidade de navegação em dobra — leitura grande sob a fita de rumo,
    // igual à do painel de telemetria fora da cabine; a segunda linha mostra
    // a velocidade efetiva de aproximação ao alvo ("v real sem a bolha")
    if (st.warpV > 0.005) {
        char wb[64], vb[64];
        snprintf(wb, sizeof wb, "DOBRA %.3gc  w=%.2f", st.warpV, warpFactor(st.warpV));
        snprintf(vb, sizeof vb, "≈ %s", fmtAppV(warpAppSpeed()).c_str());
        const float bw2 = 216;
        bFx->SetColor({ 0.039f, 0.063f, 0.102f, 0.55f });
        d2->FillRectangle({ CX - bw2 / 2, GT + 34, CX + bw2 / 2, GT + 72 }, bFx);
        d2->DrawRectangle({ CX - bw2 / 2, GT + 34, CX + bw2 / 2, GT + 72 }, cMG, 1.2f);
        label(wb, CX, GT + 50, cMG);
        label(vb, CX, GT + 68, cMG);
    }
}

// topo do vidro da cabine na tela (arte recortada ou full, centrada)
static float cockpitGT() {
    const bool fs = uiFullscreen && bmpCpFull;
    const float AR = fs ? 16.f / 9 : 1505.f / 688;
    const float sW = std::min((float)W, H * AR), sH = sW / AR;
    return ((float)H - sH) / 2 + sH * (fs ? 0.049f : 0.075f);
}

// ---------- cabine ----------
// Geometria medida pixel a pixel nas duas artes. O painel de instrumentos é o
// mesmo desenho nas duas — na full (1920×1080) ele está deslocado (+207,+391.5)
// em relação à recortada (1505×688). Tudo abaixo está em px da arte recortada.
static void drawCockpit(const Vec3& relR, const Vec3& relV, const Orb& el, double alt, const std::string& eta) {
    ID2D1Bitmap1* img = uiFullscreen && bmpCpFull ? bmpCpFull : bmpCpCut;
    const bool fs = img == bmpCpFull;
    const float AW = fs ? 1920.f : 1505.f, AH = fs ? 1080.f : 688.f;
    const float AR = AW / AH;
    const float sW = std::min((float)W, H * AR), sH = sW / AR;
    const float sL = ((float)W - sW) / 2, sT = ((float)H - sH) / 2;
    const float k = sW / AW;                              // px de tela por px de arte
    const float ox = sL + (fs ? 207.f : 0.f) * k, oy = sT + (fs ? 391.5f : 0.f) * k;
    auto X = [&](float ax) { return ox + ax * k; };
    auto Y = [&](float ay) { return oy + ay * k; };
    const float vw = W / 100.f;                           // unidade "vw" do CSS

    // vidro: centro e raio p/ a poeira estelar (atrás da arte — a moldura recorta)
    {
        const float GT = sT + sH * (fs ? 0.049f : 0.075f), GB = sT + sH * (fs ? 0.712f : 0.59f);
        float cx = W * 0.5f, cy = (GT + GB) / 2;
        // o ponto de fuga acompanha o vetor velocidade quando ele está à frente
        bool ahead = false;
        if (relV.lenSq() > 1) {
            float sx, sy;
            if (gfxProject((st.pos.x + relV.x * 60) * SC, 0, (st.pos.z + relV.z * 60) * SC, &sx, &sy)) {
                ahead = true;
                cx = std::max(sL + sW * 0.2f, std::min(sL + sW * 0.8f, sx));
            }
        }
        static double ph = 0, last = -1;
        const double dtu = last < 0 ? 0 : std::min(0.1, uiClock - last);
        last = uiClock;
        // ritmo: suave em costa, acelera com o motor e com o warp
        const double rate = 0.35 + 1.6 * st.thrCmd + 0.22 * std::log10(std::max(1.0, st.warp));
        ph += dtu * rate * (ahead || relV.lenSq() <= 1 ? 1 : -1);   // de ré, a poeira converge
        if (st.warpV > 0.01) drawWarpTunnel();        // túnel da dobra no vidro
        else drawDust(cx, cy, sqrtf(sW * sW + sH * sH) * 0.6f, (float)ph + 40, 0.55f,
            (float)(0.02 * st.thrCmd), 170);
    }

    if (img) d2->DrawBitmap(img, { sL, sT, sL + sW, sT + sH }, 1,
        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);

    static ID2D1SolidColorBrush* cVal = nullptr, * cLab = nullptr, * cWarn = nullptr;
    if (!cVal) {
        d2->CreateSolidColorBrush({ 0.494f, 0.941f, 0.784f, 1 }, &cVal);    // #7ef0c8
        d2->CreateSolidColorBrush({ 0.365f, 0.478f, 0.573f, 1 }, &cLab);    // #5d7a92
        d2->CreateSolidColorBrush({ 1.f, 0.545f, 0.596f, 1 }, &cWarn);      // #ff8b98
    }

    // ---- 8 displays rotulados: valor centrado na metade de baixo de cada tela ----
    {
        const double dv = st.mass > st.dryMass ? VE * std::log(st.mass / st.dryMass) : 0;
        const double vv = relV.dot(relR.normed());
        char b[64];
        std::string v[8];
        v[0] = fmtVel(relV.len());
        v[1] = st.phase == "landed" ? "na superfície" : fmtKmJ(std::max(0.0, alt));
        v[2] = std::string(vv >= 0 ? "+" : "−") + fmtVel(std::fabs(vv));
        v[3] = fmtVel(dv);
        snprintf(b, sizeof b, "%.0f%%", 100 * st.fuel / std::max(1.0, st.fuelMax)); v[4] = b;
        snprintf(b, sizeof b, "%.0f%%", 100 * st.o2 / std::max(1e-9, st.o2Max)); v[5] = b;
        if (st.thrCmd > 0) { snprintf(b, sizeof b, "QUEIMA %.0f%%", st.thrCmd * 100); v[6] = b; } else v[6] = "off";
        if (st.warp >= 1000) snprintf(b, sizeof b, "×%gk", st.warp / 1000); else snprintf(b, sizeof b, "×%g", st.warp);
        v[7] = b;
        static const float CXS[4] = { 211, 430, 648, 866 };     // borda esquerda das 4 colunas
        static const float RYS[2] = { 514, 601 };               // topo das 2 linhas
        const float DW = 205, DH = 75;
        for (int i = 0; i < 8; i++) {
            const float x = X(CXS[i % 4]), y = Y(RYS[i / 4]);
            // rótulo impresso na arte ocupa o terço de cima; o valor fica abaixo
            txtS(w8(v[i]), x, y + DH * k * 0.50f, DW * k, DH * k * 0.44f, 0.95f * vw, true, 1,
                i == 6 && st.thrCmd > 0 ? (ID2D1Brush*)bAmber : cVal);
        }
    }

    // ---- ADI — exatamente sobre o círculo desenhado na arte ----
    {
        const float cx = X(108.75f), cy = Y(588.f), R = 64.5f * k;
        bFx->SetColor({ 0.035f, 0.055f, 0.09f, 1 });
        d2->FillEllipse({ { cx, cy }, R + 1.5f * k, R + 1.5f * k }, bFx);   // cobre o ADI estático da arte
        drawADI(cx, cy, R, relR, relV);
    }

    // ---- tela de navegação (direita): 8 linhas rótulo/valor + teclas ----
    {
        const float nx = X(1089), ny = Y(514), nw = 234 * k, nh = 162 * k;
        const float pad = 0.4f * vw + 3 * k;
        const Body& tgt = BODIES[st.targetId];
        const double dT = st.pos.dist(BP[st.targetId]);
        // farol de dobra marcado como alvo substitui as infos de alvo
        const bool wBc = st.selIsWarp && warpDest().bodyId < 0;
        const std::string alvoN = wBc ? warpDest().nome : tgt.nome;
        const std::string alvoD = wBc
            ? fmtDistW(std::max(0.0, st.pos.dist(warpDestPos()) - warpDest().rVis))
            : fmtKmJ(std::max(0.0, dT - tgt.r));
        static const char* SASP[] = { "SEGURAR", "PRÓ-GRADE", "RETRÓGRADO", "RADIAL ↓", "RADIAL ↑", "ALVO" };
        static const char* SASK[] = { "hold", "pro", "retro", "radin", "radout", "tgt" };
        const char* sasT = "OFF";
        if (st.sas) { sasT = "SEGURAR"; for (int i = 0; i < 6; i++) if (st.sasMode == SASK[i]) sasT = SASP[i]; }
        struct Row { const wchar_t* k; std::string v; };
        const Row rows[8] = {
            { L"ALVO", alvoN },
            { L"DISTÂNCIA", alvoD },
            { L"TERRA", fmtKmJ(std::max(0.0, st.pos.dist(BP[3]) - BODIES[3].r)) },
            { L"CHEGADA", eta },
            { L"FASE", phasePt(st.phase) },
            { L"SAS", sasT },
            { L"CÂMERA", std::string(camFocus < 0 ? "Nave" : BODIES[camFocus].nome) + ": " + fmtKmJ(camDist * 1e5) },
            { L"MET", "T+ " + fmtT(st.met) },
        };
        const float fRow = 0.6f * vw, rowH = fRow * 1.25f + 0.012f * nw;
        const float fKey = 0.5f * vw, keyH = fKey * 1.7f;
        const float gapK = 0.03f * nw;
        const float total = 8 * rowH + 2 * gapK + 2 * keyH;
        float y = ny + (nh - total) / 2;
        for (auto& r : rows) {
            txtS(r.k, nx + pad, y, nw - 2 * pad, rowH, fRow, false, 0, cLab);
            txtS(w8(r.v), nx + pad, y, nw - 2 * pad, rowH, fRow, true, 2, cVal);
            y += rowH;
        }
        y += gapK;
        bFx->SetColor({ 0.133f, 0.188f, 0.247f, 1 });       // #22303f tracejado
        for (float dx = nx + pad; dx < nx + nw - pad - 3; dx += 7) line(dx, y, dx + 4, y, bFx, 1);
        y += gapK;
        txtS(L"V sai · ←→ gira · ↑↓ pro/retro", nx, y, nw, keyH, fKey, false, 1, cLab); y += keyH;
        txtS(L"ESPAÇO = impulso 30% · X corta", nx, y, nw, keyH, fKey, false, 1, cLab);
    }

    // ---- TEMPO — botões exatamente sobre os slots desenhados na arte ----
    {
        static ID2D1SolidColorBrush* cOff = nullptr, * cOn = nullptr;
        if (!cOff) {
            d2->CreateSolidColorBrush({ 0.49f, 0.58f, 0.66f, 1 }, &cOff);   // #7d94a8
            d2->CreateSolidColorBrush({ 1.f, 0.824f, 0.478f, 1 }, &cOn);    // #ffd27a
        }
        for (int i = 0; i < N_WARPS; i++) {
            const float x = X(i % 2 ? 1394.2f : 1349.4f), y = Y(547.f + (i / 2) * 20.25f);
            const float bw = 41.3f * k, bh = 16.7f * k;
            const bool on = st.warpIdx == i;
            const bool hov = g_mouseX >= x && g_mouseX <= x + bw && g_mouseY >= y && g_mouseY <= y + bh;
            if (on) {
                D2D1_ROUNDED_RECT rr = { { x, y, x + bw, y + bh }, 3 * k, 3 * k };
                bFx->SetColor({ 1.f, 0.702f, 0.278f, 0.16f }); d2->FillRoundedRectangle(&rr, bFx);
                bFx->SetColor({ 1.f, 0.702f, 0.278f, 0.55f }); d2->DrawRoundedRectangle(&rr, bFx, 1);
            }
            char b[12];
            if (WARPS[i] >= 1000) snprintf(b, sizeof b, "×%dk", WARPS[i] / 1000); else snprintf(b, sizeof b, "×%d", WARPS[i]);
            txtS(w8(b), x, y, bw, bh, 0.52f * vw, false, 1, on ? cOn : (hov ? (ID2D1SolidColorBrush*)bWhite : cOff));
            btn(x, y, bw, bh, A_WARP0 + i);
        }
    }

    // ---- THR — alavanca âmbar dentro do trilho desenhado na arte ----
    {
        const float rx = X(1480.6f), rw = 11.8f * k, ry = Y(533.f), rh = 123.f * k;
        const float lh = rh * 0.09f, ly = ry + (rh - lh) * (1 - (float)st.thrCmd);
        D2D1_ROUNDED_RECT lv = { { rx - rw * 0.35f, ly, rx + rw * 1.35f, ly + lh }, 3 * k, 3 * k };
        bFx->SetColor({ 1.f, 0.702f, 0.278f, 0.30f });
        D2D1_ROUNDED_RECT gl = { { lv.rect.left - 3 * k, lv.rect.top - 3 * k, lv.rect.right + 3 * k, lv.rect.bottom + 3 * k }, 5 * k, 5 * k };
        d2->FillRoundedRectangle(&gl, bFx);
        bFx->SetColor({ 0.93f, 0.68f, 0.33f, 1 });
        d2->FillRoundedRectangle(&lv, bFx);
        char tb[8]; snprintf(tb, sizeof tb, "%.0f%%", st.thrCmd * 100);
        txtS(w8(tb), X(1464), Y(658), 39 * k, 16 * k, 0.6f * vw, true, 1, cVal);
        g_btns.push_back({ { X(1466), ry, X(1503), ry + rh }, A_THRS, 1, nullptr });   // aux=1 → vertical
    }

    drawGlassHUD(relR, relV, alt, sL, sT, sW, sH, fs);

    // ---- aviso no topo do vidro (#cp-warn: top 9.5% do palco) ----
    {
        const std::string wt = warnText(el, primBody());
        std::wstring wtxt;
        if (!wt.empty()) wtxt = w8("⚠ " + wt);
        else if (st.aligning) {
            wtxt = L"⟳ ALINHANDO ROTA — ";
            for (wchar_t ch : w8(BODIES[st.targetId].nome)) wtxt += (wchar_t)towupper(ch);
        }
        // logo abaixo da fita de rumo — não encosta nela
        if (!wtxt.empty()) txtS(wtxt, 0, cockpitGT() + 32, (float)W, 0.85f * vw * 1.6f, 0.85f * vw, true, 1, cWarn);
    }

    // ---- botão INFO + painel no vidro direito ----
    {
        const float GRt = fs ? sL + sW * 0.74f : sL + sW;      // borda direita do vidro
        const float bw = 5.2f * vw, bh = 1.5f * vw;
        const float bx = GRt - 0.016f * sW - bw, by = sT + sH * 0.115f;
        D2D1_ROUNDED_RECT rr = { { bx, by, bx + bw, by + bh }, 4, 4 };
        bFx->SetColor({ 0.039f, 0.078f, 0.071f, 0.75f }); d2->FillRoundedRectangle(&rr, bFx);
        bFx->SetColor({ 0.494f, 0.941f, 0.784f, 0.45f }); d2->DrawRoundedRectangle(&rr, bFx, 1);
        txtS(g_cpInfo ? L"INFO ◂" : L"INFO ▸", bx, by, bw, bh, 0.65f * vw, true, 1, cVal);
        btn(bx, by, bw, bh, A_CPINFO);
        if (g_cpInfo) {
            const Body& p2 = primBody();
            const float pw = 0.175f * sW, f = 0.62f * vw, lh = f * 1.8f;
            const float px = GRt - 0.015f * sW - pw, py = sT + sH * 0.17f;
            const float ph = lh * 7 + 0.8f * vw + 14;
            D2D1_ROUNDED_RECT pr = { { px, py, px + pw, py + ph }, 8, 8 };
            bFx->SetColor({ 0.031f, 0.055f, 0.078f, 0.82f }); d2->FillRoundedRectangle(&pr, bFx);
            bFx->SetColor({ 0.431f, 0.906f, 1.f, 0.35f }); d2->DrawRoundedRectangle(&pr, bFx, 1);
            const float ix = px + 0.01f * sW, iw = pw - 0.02f * sW;
            float y = py + 6;
            std::wstring nm = L"INFO · ";
            for (wchar_t ch : w8(p2.nome)) nm += (wchar_t)towupper(ch);
            txtS(nm, ix, y, iw, lh, 0.55f * vw, false, 0, bCyan); y += lh;
            bFx->SetColor({ 0.133f, 0.188f, 0.247f, 1 }); line(ix, y, ix + iw, y, bFx, 1); y += 5;
            char b[96];
            auto irow = [&](const wchar_t* l, const std::string& v, ID2D1Brush* fg) {
                txtS(l, ix, y, iw, lh, f, false, 0, bDim);
                txtS(w8(v), ix, y, iw, lh, f, true, 2, fg);
                y += lh;
            };
            snprintf(b, sizeof b, "%.1f m/s²", p2.mu / (p2.r * p2.r)); irow(L"Gravidade", b, cVal);
            irow(L"Atmosfera", p2.atmo ? p2.atmo : "—", cVal);
            irow(L"Temp. corpo", p2.temp ? p2.temp : "—", cVal);
            snprintf(b, sizeof b, "%.0f°C · %.0f°C", st.extT, st.cabT); irow(L"Casco · Cabine", b, cVal);
            snprintf(b, sizeof b, "%.2f UA", st.pos.len() / AU); irow(L"Dist. Sol", b, cVal);
            const char e0 = p2.eva ? p2.eva[0] : 'n';
            irow(L"EVA", e0 == 'n' ? "EVA impossível" : e0 == 's' ? "EVA com traje" : "EVA livre (sem traje)",
                e0 == 'n' ? (ID2D1Brush*)bRed : e0 == 's' ? (ID2D1Brush*)bAmber : (ID2D1Brush*)cVal);
        }
    }
}

// ---------- painel EVA + vinheta do capacete ----------
static void drawEva() {
    const float pw = 230, ph = 116, px = 12, py = layout().ctrlY - ph - 10;
    panel(px, py, pw, ph);
    txt(fTitle, L"ASTRONAUTA — EVA", px + 12, py + 8, pw - 20, 18, bGreen);
    char b[128];
    snprintf(b, sizeof b, "TRAJE  %.0f°C", 21 + sin(st.met * 0.02) * 0.4);
    txt(fMono, w8(b), px + 12, py + 32, pw - 20, 16, bGreen);
    snprintf(b, sizeof b, "EXTERIOR  %.0f°C", st.extT);
    txt(fMono, w8(b), px + 12, py + 52, pw - 20, 16, bGreen);
    snprintf(b, sizeof b, "O₂  %.0f%%", 100 * st.o2 / std::max(1.0, st.o2Max));
    txt(fMono, w8(b), px + 12, py + 72, pw - 20, 16, bGreen);
    snprintf(b, sizeof b, "CORDÃO  conectado   EVA %s", fmtT(st.met - st.evaT0).c_str());
    txt(fMonoS, w8(b), px + 12, py + 92, pw - 20, 14, bDim);
}
static void drawVignette() {
    // bordas suaves do capacete — gradiente radial escurecendo nas pontas
    ID2D1GradientStopCollection* stops = nullptr;
    const D2D1_GRADIENT_STOP st_[3] = {
        { 0.f, { 0, 0, 0, 0 } }, { 0.62f, { 0, 0, 0, 0 } }, { 1.f, { 0.02f, 0.03f, 0.05f, 0.96f } } };
    d2->CreateGradientStopCollection(st_, 3, &stops);
    ID2D1RadialGradientBrush* rb = nullptr;
    const D2D1_POINT_2F ctr = { W / 2.f, H / 2.f };
    d2->CreateRadialGradientBrush({ ctr, { 0, 0 }, W * 0.55f, H * 0.55f }, stops, &rb);
    d2->FillRectangle({ 0, 0, (float)W, (float)H }, rb);
    rb->Release(); stops->Release();
    // reflexo sutil do visor
    ID2D1SolidColorBrush* bv = nullptr;
    d2->CreateSolidColorBrush({ 0.5f, 0.6f, 0.7f, 0.05f }, {}, &bv);
    d2->FillEllipse({ {W * 0.32f, H * 0.2f}, W * 0.2f, H * 0.09f }, bv);
    bv->Release();
}

// ---------- controles de voo manual (#controls + SAS do menu de voo do JS) ----------
// acelerador arrastável, direção da queima (pró/retró/radial/livre), SAS e corte
static void drawControls() {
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
static std::string fmtDistW(double m) {
    const double a = std::fabs(m);
    char b[64];
    if (a >= LY_M * 0.01) snprintf(b, sizeof b, "%.3g al", m / LY_M);
    else if (a >= 1.5e11) snprintf(b, sizeof b, "%.3g UA", m / AU);
    else if (a >= 1e6)    snprintf(b, sizeof b, "%.4g km", m / 1e3);
    else                  snprintf(b, sizeof b, "%.4g m", m);
    return b;
}
static std::string fmtMassW(double kg) {
    const double a = std::fabs(kg);
    char b[64];
    if (a >= 1.98847e30 * 0.1)   snprintf(b, sizeof b, "%.3g M☉", kg / 1.98847e30);
    else if (a >= 1.89813e27 * 0.1) snprintf(b, sizeof b, "%.3g M♃", kg / 1.89813e27);
    else if (a >= 5.9722e24 * 0.1)  snprintf(b, sizeof b, "%.3g M⊕", kg / 5.9722e24);
    else                          snprintf(b, sizeof b, "%.3g kg", kg);
    return b;
}
static std::string fmtTimeW(double s) {
    if (!std::isfinite(s)) return "∞";
    const double a = std::fabs(s);
    char b[64];
    if (a < 60) snprintf(b, sizeof b, "%.1f s", s);
    else if (a < 3600) snprintf(b, sizeof b, "%d min %d s", (int)(s / 60), (int)fmod(s, 60));
    else if (a < 86400) snprintf(b, sizeof b, "%d h %d min", (int)(s / 3600), (int)fmod(s, 3600) / 60);
    else if (a < 31557600.0 * 100) snprintf(b, sizeof b, "%d d %d h", (int)(s / 86400), (int)fmod(s, 86400) / 3600);
    else snprintf(b, sizeof b, "%.3g anos", s / 31557600.0);
    return b;
}

// a bolha pode ser engatada agora? — critério único do botão e do painel:
// rota de dobra válida + fase que permite voo
static bool warpCanEngage() {
    const bool wSel = st.selIsWarp && warpDest().bodyId < 0;
    const bool wRoute = wSel || (st.targetId >= 0 && warpDest().bodyId == st.targetId);
    return wRoute && !(st.phase == "pre" || st.phase == "count" || st.phase == "landed" || st.over);
}

// cometa de luz correndo pelo contorno do botão — mesmo efeito do INICIAR
// MISSÃO da abertura, em versão compacta para botões da barra
static void glowBorder(float bx, float by, float bw, float bh) {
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

static void drawWarpPanel() {
    const float pw = 400;
    // posição flutuante — primeira abertura centraliza; depois o usuário
    // arrasta pela barra de título para onde quiser
    if (g_wpx < -1e8f) { g_wpx = W * 0.5f - pw / 2; g_wpy = H * 0.5f - 290;
        if (getenv("SPACE_WTELE")) g_wtele = true; }   // debug: abre expandido
    const float ph = g_wtele ? 592.f : 285.f;
    const float px = std::max(8.f, std::min(g_wpx, W - pw - 8));
    const float py = std::max(8.f, std::min(g_wpy, H - ph - 8));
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
    const bool wRoute = wSel || (st.targetId >= 0 && warpDest().bodyId == st.targetId);
    txt(fMonoS, L"DESTINO", px + 16, y, 200, 14, bLabel); y += 18;
    {
        char db[128];
        if (wSel) snprintf(db, sizeof db, "%s  —  %s", warpDest().nome, fmtDistW(warpRemainingM()).c_str());
        else if (st.targetId >= 0) snprintf(db, sizeof db, "%s  —  %s", BODIES[st.targetId].nome,
            fmtKmJ(std::max(0.0, st.pos.dist(BP[st.targetId]) - BODIES[st.targetId].r)).c_str());
        else snprintf(db, sizeof db, "—");
        txt(fMono, w8(db), px + 16, y, pw - 32, 16, bAmber); y += 18;
        if (wSel) { txt(fMonoS, w8(warpDest().note), px + 16, y, pw - 32, 14, bDim); y += 16; }
        txt(fMonoS, wRoute ? L"o alvo se escolhe na página inicial (lista de destinos)"
                           : L"este alvo não tem rota de dobra — escolha outro na página inicial",
            px + 16, y, pw - 32, 14, wRoute ? bDim : bAmber); y += 22;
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
        snprintf(vb, 96, "%.3gc   (fator w = %.2f)", st.warpV, warpFactor(st.warpV));
        row(L"v da bolha", vb, st.warpOn ? bCyan : bWhite);
        snprintf(vb, 96, "%s", fmtAppV(warpAppSpeed()).c_str());
        row(L"v efetiva p/ alvo", vb, st.warpOn ? bCyan : bWhite);
        snprintf(vb, 96, "%s   %.1f%%", fmtDistW(st.warpDistM).c_str(), prog * 100);
        row(L"percorrido", vb);
        row(L"restante", fmtDistW(rem));
        snprintf(vb, 96, "%s", st.warpV > 1e-6 ? fmtTimeW(eta).c_str() : "—");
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
static void drawActionBar() {
    if (st.phase == "pre" || st.phase == "count") return;
    const float bw = 92, bh = 26, gap = 6;
    float x = 12, y = H - bh - 34;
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
    B(L"DOBRA", true, uiWarp, A_WPANEL);
    // bolha pronta para engatar → cometa de luz correndo no botão, como o
    // INICIAR MISSÃO: o jogo sinaliza "a dobra está esperando você"
    if (warpCanEngage() && !st.warpOn && st.phase != "pre")
        glowBorder(x - bw - gap, y, bw, bh);
    B(L"AP", true, st.ap, A_AP);
    // throttle + warps compactos à direita
    const float wx = W - 12 - 11 * 34, wy = layout().warpY;
    for (int i = 0; i < N_WARPS; i++) {
        char b[8]; snprintf(b, sizeof b, "%d", WARPS[i]);
        const std::string s = WARPS[i] >= 1000 ? std::to_string(WARPS[i] / 1000) + "k" : "×" + std::string(b);
        btnDraw(wx + i * 34, wy, 30, bh, w8(s).c_str(), st.warpIdx == i, true, bGreen);
        btn(wx + i * 34, wy, 30, bh, A_WARP0 + i);
    }
}

// ---------- menu inicial (phase == "pre") — painel lateral estilo JS ----------
static void drawMenu() {
    const float mx = 14, my = 56, mw = 316;
    const float mh = std::min((float)H - my - 36.f, 566.f);   // justo no conteúdo · folga p/ a linha de dicas
    panel(mx, my, mw, mh);
    const float ix = mx + 14, iw = mw - 28;
    float y = my + 12;
    txt(fTitle, L"P R O J E T O   S P A C E", ix, y, iw, 20, bCyan); y += 24;
    txt(fMonoS, L"simulador orbital — C++ / DirectX 11", ix, y, iw, 14, bDim); y += 18;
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
    {   wchar_t b[32];
        grpT(L"TRIPULANTES");
        swprintf(b, 32, L"%d", uiCrew);
        stepRow(L"cada um consome 0,84 kg O₂/dia", b, A_CREW_D, A_CREW_I);
        grpT(L"TANQUE DE PROPELENTE");
        swprintf(b, 32, L"%.0f t", uiFuelT);
        stepRow(L"mais propelente = mais Δv", b, A_FUEL_D, A_FUEL_I);
        grpT(L"SUPRIMENTO DE O₂");
        swprintf(b, 32, L"%d dias", uiO2d);
        stepRow(L"outros planetas levam meses!", b, A_O2_D, A_O2_I);
    }

    // DESTINO — lista única centralizada com scroll: os 9 corpos do sistema +
    // os 8 destinos de dobra (faróis). A escolha vale para o painel DOBRA também
    grpT(L"DESTINO");
    {
        const float rowH = 24, viewH = rowH * 5.5f;           // ~5 linhas e meia p/ sugerir o scroll
        const float vx0 = ix, vx1 = ix + iw, vy0 = y, vy1 = y + viewH;
        g_destView[0] = vx0; g_destView[1] = vy0; g_destView[2] = vx1; g_destView[3] = vy1;
        const int nRows = 1 + 9 + 1 + 8;                       // cabeçalhos + corpos + faróis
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
        headRow(L"— SISTEMA SOLAR —");
        for (int i = 1; i < 10; i++)
            destRow(w8(BODIES[i].nome).c_str(),
                w8(fmtKmJ(std::max(0.0, st.pos.dist(BP[i]) - BODIES[i].r))),
                !st.selIsWarp && st.destSel == i, A_DEST0 + i);
        headRow(L"— DOBRA —");
        for (int k = 0; k < N_WARP_DESTS; k++) {
            const WarpDest& d = WARP_DESTS[k];
            if (d.bodyId >= 0) continue;                       // Lua/Marte já estão acima
            destRow(w8(d.nome).c_str(), w8(fmtDistW(d.dist)),
                st.selIsWarp && st.warpDestId == k, A_WDEST0 + k);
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
static void drawBanner(const Orb& el, const Body& prim) {
    const std::string w = warnText(el, prim);
    if (w.empty()) return;
    const float bw = 520, bx = W * 0.5f - bw / 2, by = 56;
    d2->FillRectangle({ bx, by, bx + bw, by + 30 }, bRed);
    txt(fMono, w8("⚠ " + w), bx + 12, by + 6, bw - 20, 18, bWhite);
}

// ---------- arraste de sliders (acelerador · volume) ----------
static void dragApply(float mx, float my) {
    if (g_dragAct == A_WDRAG) {          // painel DOBRA flutuante
        g_wpx = mx - g_dragOX; g_wpy = my - g_dragOY;
        return;
    }
    if (g_dragAct == A_MUS_V) {
        const double f = (mx - g_dragR.left) / (g_dragR.right - g_dragR.left);
        musSetVol((int)std::round(clampd(f, 0, 1) * 100));
        return;
    }
    if (g_dragAct != A_THRS) return;
    const bool vert = g_dragR.bottom - g_dragR.top > g_dragR.right - g_dragR.left;
    const double f = vert ? 1.0 - (my - g_dragR.top) / (g_dragR.bottom - g_dragR.top)
                          : (mx - (g_dragR.left + 8)) / (g_dragR.right - g_dragR.left - 16);
    // mesmo efeito do <input range> do JS: só ajusta o acelerador comandado
    st.throttle = clampd(f, 0, 1);
}
bool uiMouseDown(float mx, float my) {
    if (uiSplash || uiPause) return false;
    for (auto& b : g_btns) {
        if (b.act != A_THRS && b.act != A_MUS_V && b.act != A_WDRAG) continue;
        if (mx < b.r.left || mx > b.r.right || my < b.r.top || my > b.r.bottom) continue;
        g_dragAct = b.act; g_dragR = b.r;
        if (b.act == A_WDRAG) { g_dragOX = mx - g_wpx; g_dragOY = my - g_wpy; return true; }
        dragApply(mx, my);
        return true;
    }
    // dentro do painel DOBRA o clique/arraste não vaza para a câmera
    if (uiWarp && mx >= g_wPanR.left && mx <= g_wPanR.right &&
        my >= g_wPanR.top && my <= g_wPanR.bottom) return true;
    return false;
}
void uiMouseUp() { g_dragAct = 0; }
// roda do mouse sobre a lista de destinos do menu → scroll (a câmera não zooma)
bool uiWheel(int delta) {
    if (st.phase != "pre" || uiSplash) return false;
    if (g_mouseX < g_destView[0] || g_mouseX > g_destView[2] ||
        g_mouseY < g_destView[1] || g_mouseY > g_destView[3]) return false;
    g_destScr -= delta * 0.35f;
    return true;
}
void uiMouse(float x, float y) {
    g_mouseX = x; g_mouseY = y;
    if (g_dragAct) dragApply(x, y);
}

// ---------- clique ----------
bool uiClick(float mx, float my) {
    // dentro do painel DOBRA só respondem os botões do próprio painel —
    // os que ficam por trás (barra de ações, telemetria) não vazam o clique
    const bool inPan = uiWarp && !uiPause && !uiSplash &&
                       mx >= g_wPanR.left && mx <= g_wPanR.right &&
                       my >= g_wPanR.top && my <= g_wPanR.bottom;
    // percorrido de trás para frente: o botão desenhado por cima vence
    for (int bi = (int)g_btns.size() - 1; bi >= 0; bi--) {
        const Btn& b = g_btns[bi];
        if (mx < b.r.left || mx > b.r.right || my < b.r.top || my > b.r.bottom) continue;
        if (inPan) {
            const float bx = (b.r.left + b.r.right) * .5f, by = (b.r.top + b.r.bottom) * .5f;
            if (bx < g_wPanR.left || bx > g_wPanR.right || by < g_wPanR.top || by > g_wPanR.bottom) continue;
        }
        const int a = b.act;
        if (a >= A_WARP0 && a < A_WARP0 + N_WARPS) { setWarpIdx(a - A_WARP0); return true; }
        if (a >= A_MAT0 && a < A_MAT0 + 3) {
            static const char* MS[] = { "al", "ti", "cf" };
            uiMat = MS[a - A_MAT0];
            return true;
        }
        if (a >= A_DEST0 && a < A_DEST0 + 10) { st.destSel = a - A_DEST0; st.targetId = st.destSel; st.userPicked = true;
            st.selIsWarp = false;
            for (int k = 0; k < N_WARP_DESTS; k++) if (WARP_DESTS[k].bodyId == st.destSel) st.warpDestId = k;
            toast(std::string("Alvo: ") + BODIES[st.targetId].nome + (st.ap ? " — piloto automático vai conduzir a viagem" : ""), "warn");
            return true; }
        if (a >= A_BURN0 && a < A_BURN0 + 5) {
            static const char* BK[] = { "pro", "retro", "radIn", "radOut", "free" };
            const char* m = BK[a - A_BURN0];
            // LIVRE: parte da direção atual do movimento (como o free-btn do JS)
            if (a - A_BURN0 == 4 && st.burnMode != "free") {
                Vec3 _fr, v; relToPrim(_fr, v);
                if (v.lenSq() > 1) st.freeDir = v.normed(); else st.freeDir.set(0, 0, 1);
            }
            setBurn(m);
            return true;
        }
        if (a >= A_SASM0 && a < A_SASM0 + 6) {
            static const char* SK[] = { "hold", "pro", "retro", "radin", "radout", "tgt" };
            static const char* SP[] = { "SEGURAR", "PRÓ-GRADE", "RETRÓGRADO", "RADIAL ↓", "RADIAL ↑", "ALVO" };
            st.sasMode = SK[a - A_SASM0];
            if (!st.sas) { st.sas = true; toast(std::string("SAS ligado — ") + SP[a - A_SASM0], "warn"); }
            return true;
        }
        if (a >= A_WDEST0 && a < A_WDEST0 + N_WARP_DESTS) {
            st.warpDestId = a - A_WDEST0;
            st.warpArrived = false; st.warpDistM = 0; st.warpDist0 = warpRemainingM();
            const WarpDest& wd = WARP_DESTS[st.warpDestId];
            if (wd.bodyId >= 0) {   // corpo real (Lua/Marte) — alvo orbital normal
                st.targetId = wd.bodyId; st.destSel = wd.bodyId; st.selIsWarp = false; st.userPicked = true;
            } else {                // farol — o alvo marcado é a dobra; sem alvo orbital
                st.selIsWarp = true; st.destSel = -1;
            }
            toast(std::string("Dobra → ") + wd.nome, "warn");
            return true;
        }
        if (a >= A_WV0 && a < A_WV0 + N_WARP_VSTEPS) { st.warpVTarget = WARP_VSTEPS[a - A_WV0]; return true; }
        switch (a) {
        case A_START: uiStartGame(); break;
        case A_QUIT: uiQuitReq = true; break;
        case A_RESUME: uiPause = false; break;
        case A_RESET:                              // nova missão — volta à página inicial
            simReset();
            uiPause = false; uiWarp = false; uiMap = false;
            g_wpx = g_wpy = -1e9f; g_wtele = false; g_destScr = 0;
            camYaw = 1.5; camPitch = 0.35; camDist = 200; camFocus = -1;
            toast("Missão reiniciada — configure a nova nave", "warn");
            break;
        case A_PAUSE: uiPause = true; break;
        case A_ORBITS: gfxShowOrbits = !gfxShowOrbits; break;
        case A_CUT: cutEngine(); break;
        case A_MUS_P: musSkip(-1); break;
        case A_MUS_N: musSkip(+1); break;
        case A_MUS_T: musToggle(); break;
        case A_MUS_V: break;   // tratado no arraste (uiMouseDown)
        case A_SASTOG:
            st.sas = !st.sas;
            toast(st.sas ? "SAS ligado — segurando atitude" : "SAS desligado — deriva livre", "warn");
            break;
        case A_CPINFO: g_cpInfo = !g_cpInfo; break;
        case A_THRS: break;   // tratado no arraste (uiMouseDown)
        case A_LAUNCH: launch(uiMat, uiCrew, uiFuelT, uiO2d); break;
        case A_CREW_D: uiCrew = std::max(1, uiCrew - 1); break;
        case A_CREW_I: uiCrew = std::min(6, uiCrew + 1); break;
        case A_FUEL_D: uiFuelT = std::max(200.0, uiFuelT - 25); break;
        case A_FUEL_I: uiFuelT = std::min(1000.0, uiFuelT + 25); break;
        case A_O2_D: uiO2d = std::max(7, uiO2d - 1); break;
        case A_O2_I: uiO2d = std::min(400, uiO2d + 1); break;
        case A_TRAVEL: travelClick(); break;
        case A_CAP: capClick(); break;
        case A_LAND: landClick(); break;
        case A_DEP: depClick(); break;
        case A_FIX: fixClick(); break;
        case A_RETRACE: retraceClick(); break;
        case A_COCKPIT:
            st.cockpit = !st.cockpit;
            if (st.cockpit) toast("CABINE — visão em primeira pessoa · V sai", "warn");
            break;
        case A_MAP: uiMap = !uiMap; if (uiMap) uiWarp = false; break;
        case A_WPANEL: uiWarp = !uiWarp; if (uiWarp) uiMap = false; break;
        case A_WTELE: g_wtele = !g_wtele; break;
        case A_WDRAG: break;   // tratado no arraste (uiMouseDown)
        case A_WENG: if (st.warpOn) warpDisengage(); else warpEngage(); break;
        case A_AP: st.ap = !st.ap; toast(st.ap ? "Piloto automático ligado" : "Controle manual", "warn"); break;
        case A_HELMET: if (st.eva) { st.helmet = !st.helmet; } break;
        case A_FUEL: setInfFuel(!st.infFuel); break;
        case A_EVA: {
            if (st.eva) { st.eva = false; st.helmet = false; toast("Tripulação de volta à nave — EVA encerrada", ""); }
            else {
                const Body& prim = primBody();
                if (prim.eva && prim.eva[0] == 'n') { toast(std::string("EVA negada: ") + (prim.evaWhy ? prim.evaWhy : ""), "bad"); }
                else {
                    st.eva = true; st.evaT0 = st.met;
                    if (st.cockpit) st.cockpit = false;
                    if (uiMap) uiMap = false;
                    st.evaYaw = camYaw + PI; st.evaPitch = 0;
                    camFocus = -1; st.autoCam = false;
                    camDist = std::min(camDist, 1.2);
                    toast("EVA — caminhada espacial · B = visão do capacete", "warn");
                }
            }
            break;
        }
        default: break;
        }
        return true;
    }
    return false;
}

// ---------- barra superior + telemetria direita (#hud-top e #telemetry do JS) ----------
static float txtW(IDWriteTextFormat* f, const std::wstring& s) {
    IDWriteTextLayout* lay = nullptr;
    dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 2000, 40, &lay);
    DWRITE_TEXT_METRICS m = {};
    if (lay) { lay->GetMetrics(&m); lay->Release(); }
    return m.widthIncludingTrailingWhitespace;
}
// inteiro com separador de milhar pt-BR (toLocaleString do JS)
static std::string grpInt(double v) {
    char b[32]; snprintf(b, sizeof b, "%.0f", std::fabs(v));
    std::string s = b, o;
    for (size_t i = 0; i < s.size(); i++) {
        if (i && (s.size() - i) % 3 == 0) o += '.';
        o += s[i];
    }
    return v < 0 ? "-" + o : o;
}
// fmtKm do JS: UA acima de 2e7 km, milhar agrupado, 1 casa abaixo de 1000 km
static std::string fmtKmJ(double m) {
    const double k = std::fabs(m) / 1000;
    char b[64];
    if (k > 2e7) { snprintf(b, sizeof b, "%.2f UA", k * 1e3 / AU); return b; }
    if (k >= 1000) return grpInt(std::round(k)) + " km";
    snprintf(b, sizeof b, "%.1f km", k);
    return b;
}
// validação automática: aciona um botão pelo MESMO caminho do clique do mouse
// (hit-test no centro do retângulo desenhado). false = botão não está na tela
bool uiTestAct(const char* name) {
    static const char* BK[] = { "pro", "retro", "radIn", "radOut", "free" };
    static const char* SK[] = { "sas:hold", "sas:pro", "sas:retro", "sas:radin", "sas:radout", "sas:tgt" };
    int act = -1;
    for (int i = 0; i < 5; i++) if (!strcmp(name, BK[i])) act = A_BURN0 + i;
    for (int i = 0; i < 6; i++) if (!strcmp(name, SK[i])) act = A_SASM0 + i;
    if (!strcmp(name, "cut")) act = A_CUT;
    if (!strcmp(name, "quit")) act = A_QUIT;
    for (auto& b : g_btns)
        if (b.act == act) return uiClick((b.r.left + b.r.right) / 2, (b.r.top + b.r.bottom) / 2);
    return false;
}

// "Chegada ao alvo" — mesma regra do updateHUD do JS
static std::string etaText(const Orb& el) {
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
static void drawChips() {
    const double warpEff = st.thrCmd > 0 ? std::min(st.warp, 200.0) : st.warp;
    char wb[48];
    if (warpEff >= 1000) snprintf(wb, sizeof wb, "×%gk%s", warpEff / 1000, warpEff < st.warp ? " (queima)" : "");
    else snprintf(wb, sizeof wb, "×%g%s", warpEff, warpEff < st.warp ? " (queima)" : "");
    const std::wstring s[3] = { w8("T+ " + fmtT(st.met)), w8(phasePt(st.phase)), w8(wb) };
    ID2D1Brush* fg[3] = { bWhite, st.over ? bRed : bCyan, bAmber };
    float wd[3], tot = 0;
    for (int i = 0; i < 3; i++) { wd[i] = txtW(fMono, s[i]) + 28; tot += wd[i]; }
    float x = W * 0.5f - (tot + 20) / 2;
    for (int i = 0; i < 3; i++) {
        panel(x, 10, wd[i], 30);
        txt(fMono, s[i], x + 14, 16, wd[i], 18, fg[i]);
        x += wd[i] + 10;
    }
}
// pílula de som no canto superior direito — mesmo widget #music do JS
// (♪ ◂ nome ▸ ⏸ + trilho de volume)
static void drawMusic() {
    const float pw = 178, px = W - pw - 14, py = 10;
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
static const float TELE_W = 284, TELE_Y = 56;
static float drawTelemetry(const Body& prim, const Vec3& relR, const Vec3& relV, const Orb& el, double alt,
                           int level, bool paint, float ph = 0) {
    const float pw = TELE_W, px = W - pw - 14.f, py = TELE_Y;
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
    row(L"Velocidade rel.", fmtVel(relV.len()));
    if (st.warpV > 0.005) {   // velocidade de navegação em dobra — como no painel
        snprintf(b, sizeof b, "%.3gc (w = %.2f)", st.warpV, warpFactor(st.warpV));
        row(L"v da bolha", b, bCyan);
        // velocidade efetiva de aproximação ao alvo — a "velocidade real"
        // equivalente: quanto a distância nave↔alvo encolhe por segundo
        row(L"v p/ o alvo", fmtAppV(warpAppSpeed()), bCyan);
    }
    y -= 4;
    if (paint) {
        bFx->SetColor({ 0.56f, 0.66f, 0.74f, 1 });
        txt(fRowV, w8(grpInt(std::round(relV.len() * 3.6)) + " km/h"), ix, y, iw, 14, bFx);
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
    row(L"Cabine / casco", b);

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
    return y + 8 - py;
}

// ---------- tela de abertura ----------
// "SPACE PROJECT" rasterizado em GDI → nuvem de pontos; cada ponto vira uma
// partícula que voa até a sua posição na letra
struct TitlePt { float x, y, a, b, c; };
static std::vector<TitlePt> g_tp;
static float g_tpAR = 0.12f;               // altura/largura do bloco de texto
static float hsh(unsigned n) {
    n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15;
    return (n & 0xFFFFFF) / 16777216.f;
}
static void buildTitlePts() {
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
void uiStartGame() {
    if (!uiSplash || g_splashOut >= 0) return;
    g_splashOut = uiClock;
    uiStartReq = true;
}
static void drawSplash() {
    if (g_tp.empty()) buildTitlePts();
    const float t = (float)uiClock;
    float ko = 0;                                   // 0→1 na transição de saída
    if (g_splashOut >= 0) {
        ko = (float)((uiClock - g_splashOut) / 0.9);
        if (ko >= 1) { uiSplash = false; return; }
    }
    const float fade = 1 - ko;
    const float cx = W * 0.5f, cy = H * 0.40f;

    // véu escuro sobre o céu 3D — destaca o título
    bFx->SetColor({ 0.008f, 0.014f, 0.04f, 0.42f * fade });
    d2->FillRectangle({ 0, 0, (float)W, (float)H }, bFx);

    // poeira estelar voando do centro para fora (acelera na saída → "salto")
    const float maxR = sqrtf((float)W * W + (float)H * H) * 0.6f;
    const float tt = t + ko * ko * 14;
    drawDust(cx, cy, maxR, tt, fade, ko * 0.35f, 300);

    // título em partículas — voam até a letra, brilham quando a luz passa
    const float tw = std::min(W * 0.80f, 1280.f);
    float sweep = t * 0.32f; sweep = (sweep - floorf(sweep)) * 1.7f - 0.85f;
    for (auto& p : g_tp) {
        float k = (t - 0.25f - p.c * 1.1f) / 1.7f;
        k = k < 0 ? 0 : (k > 1 ? 1 : k);
        const float e = 1 - (1 - k) * (1 - k) * (1 - k);                 // ease-out cúbico
        const float hx = cx + p.x * tw + sinf(t * 1.3f + p.b * 40) * 0.9f;
        const float hy = cy + p.y * tw + cosf(t * 1.1f + p.a * 40) * 0.9f;
        const float sx = cx + (p.a - 0.5f) * W * 1.7f, sy = cy + (p.b - 0.5f) * H * 1.9f;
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
        const float xw = 46, xh = 44, xx = W - xw - 18, xy = 18;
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
static void drawPause() {
    g_btns.clear();                                   // só o menu responde a cliques
    bFx->SetColor({ 0.008f, 0.016f, 0.035f, 0.72f });
    d2->FillRectangle({ 0, 0, (float)W, (float)H }, bFx);
    const float pw = 400, ph = 354, px = (W - pw) / 2, py = (H - ph) / 2;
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
void uiDraw() {
    uiClock += uiDt;
    g_btns.clear();
    IDXGISurface* surf = nullptr;
    if (FAILED(g_swap->GetBuffer(0, __uuidof(IDXGISurface), (void**)&surf))) return;
    ID2D1Bitmap1* bmp = nullptr;
    D2D1_BITMAP_PROPERTIES1 bp = {};
    bp.pixelFormat.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    bp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    if (FAILED(d2->CreateBitmapFromDxgiSurface(surf, &bp, &bmp))) { surf->Release(); return; }
    d2->SetTarget(bmp);
    d2->BeginDraw();

    if (uiSplash) {
        drawSplash();
        if (uiPause) drawPause();     // menu do ESC também cobre a abertura
        d2->EndDraw();
        d2->SetTarget(nullptr);
        bmp->Release();
        surf->Release();
        return;
    }

    const Body& prim = primBody();          // farol de dobra quando é o primário local
    // cópias: relTo_* devolve estáticos compartilhados que windowTime() reescreve
    Vec3 r, v; relToPrim(r, v);
    const Orb el = orbElems(r, v, prim.mu);
    const double alt = r.len() - prim.r;

    const bool inCockpit = st.cockpit && !st.over;
    const bool flying = st.phase != "pre" && st.phase != "count" && !st.over;
    if (inCockpit) {
        // ---- cabine: poeira + arte + displays + HUD do vidro ----
        // (como no JS: menu, telemetria, controles e banners somem; ficam os chips)
        drawCockpit(r, v, el, alt, etaText(el));
        drawChips();
        drawMusic();
    } else {
        // ---- banner de impacto ----
        drawBanner(el, prim);

        // ---- etiquetas dos corpos + farol do alvo (sprites do JS) ----
        const Lay L = layout();
        // telemetria: o maior nível de detalhe que cabe acima da navball
        int tLevel = -1; float tH = 0;
        if (!uiMap) {
            const float limit = L.navCy - L.navR - 12 - TELE_Y;
            for (tLevel = 2; tLevel >= 0; tLevel--) {
                tH = drawTelemetry(prim, r, v, el, alt, tLevel, false);
                if (tH <= limit) break;
            }
        }
        if (!uiMap) {
            // etiquetas acima do disco de cada corpo; uma etiqueta que cairia
            // sobre um painel ou sobre outra etiqueta não é desenhada
            // (prioridade: alvo, corpo primário, depois os demais)
            std::vector<D2D1_RECT_F> occ;
            occ.push_back({ W * 0.5f - 270, 0, W * 0.5f + 270, 46 });                    // chips
            occ.push_back({ W - 200.f, 0, (float)W, 46 });                               // pílula de música
            occ.push_back({ 0, L.warpY - 8, (float)W, (float)H });                       // barra de ações + dicas
            occ.push_back({ L.navCx - L.navR - 8, L.navCy - L.navR - 8, (float)W, (float)H });   // navball
            if (tLevel >= 0) occ.push_back({ W - TELE_W - 22.f, TELE_Y - 6, (float)W, TELE_Y + tH + 6 });
            if (st.phase == "pre") occ.push_back({ 0, 48, 14 + 316 + 8.f, (float)H });   // menu
            if (flying) occ.push_back({ 0, L.ctrlY - 6, L.ctrlX + L.ctrlW + 8, (float)H });   // controles
            if (st.eva) occ.push_back({ 0, L.ctrlY - 140, 250, (float)H });              // painel EVA
            double cp[3]; gfxCamPos(cp);
            int order[10], no = 0;
            if (st.targetId >= 0) order[no++] = st.targetId;
            if (st.primaryId != st.targetId) order[no++] = st.primaryId;
            for (int i = 0; i < 10; i++) if (i != st.targetId && i != st.primaryId) order[no++] = i;
            for (int k = 0; k < no; k++) {
                const int i = order[k];
                float sx, sy;
                if (!gfxProject(BP[i].x * SC, 0, BP[i].z * SC, &sx, &sy)) continue;
                const double ddx = BP[i].x * SC - cp[0], ddy = -cp[1], ddz = BP[i].z * SC - cp[2];
                const double dCam = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz) + 1e-9;
                // mesmo raio mínimo de desenho do gfx
                const double rDraw = std::max(BODIES[i].r * SC, camDist * (i == 0 ? 0.02 : 0.0055));
                if (dCam <= rDraw * 1.02) continue;
                // raio aparente da silhueta (perspectiva) + casca da atmosfera
                float rpx = (float)(rDraw / std::sqrt(dCam * dCam - rDraw * rDraw) * H * 0.915 * 1.08);
                // o alvo tem o farol pulsante em volta — a etiqueta fica fora dele
                // e a área do farol fica reservada (nenhuma outra etiqueta entra)
                if (i == st.targetId && i != st.primaryId && st.phase != "pre") {
                    rpx = std::max(rpx, std::max(7.f,
                        (float)(std::max(BODIES[i].r * SC * 1.6, dCam * 0.035) * 1.3 / dCam * H * 0.915)));
                    occ.push_back({ sx - rpx - 2, sy - rpx - 2, sx + rpx + 2, sy + rpx + 2 });
                }
                const std::wstring nm = w8(BODIES[i].nome);
                const float tw = txtW(fMonoS, nm), ly = sy - rpx - 19;
                const D2D1_RECT_F lr = { sx - tw / 2 - 5, ly - 2, sx + tw / 2 + 5, ly + 15 };
                if (lr.right < 0 || lr.left > W || lr.top < 0 || lr.bottom > H) continue;
                bool clash = false;
                for (auto& o : occ) if (hitRect(lr, o)) { clash = true; break; }
                if (clash) continue;
                occ.push_back(lr);
                txtC(fMonoS, nm, sx, ly, 14, i == st.targetId ? bAmber : bLabel);
            }
            // farol pulsante no alvo marcado — corpo real (âmbar) ou farol de
            // dobra (magenta); sempre visível a qualquer distância, inclusive
            // na página inicial ao escolher o destino
            if (st.selIsWarp && warpDest().bodyId < 0) {
                const WarpDest& wd = warpDest();
                const Vec3 dp = warpDestPos();
                float sx, sy;
                if (gfxProject(dp.x * SC, 0, dp.z * SC, &sx, &sy)) {
                    double cp[3]; gfxCamPos(cp);
                    const double ddx = dp.x * SC - cp[0], ddy = -cp[1], ddz = dp.z * SC - cp[2];
                    const double dCam = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz) + 1e-9;
                    const double bs = std::max(wd.rVis * SC * 1.6, dCam * 0.035)
                        * (1.0 + 0.3 * std::sin(uiClock * 6.0));
                    const float rpx = std::max(7.f, (float)(bs / dCam * H * 0.915));
                    ID2D1SolidColorBrush* bMG2 = nullptr;
                    d2->CreateSolidColorBrush({ 1.f, 0.55f, 0.85f, 0.95f }, &bMG2);
                    ring(sx, sy, rpx, bMG2, 1.5f);
                    ring(sx, sy, rpx * 0.72f, bMG2, 0.8f);
                    dot(sx, sy, 1.6f, bMG2);
                    txtC(fMonoS, w8(std::string("DOBRA ") + wd.nome + " " +
                        fmtDistW(std::max(0.0, st.pos.dist(dp) - wd.rVis))), sx, sy + rpx + 8, 14, bMG2);
                    if (bMG2) bMG2->Release();
                }
            } else if (st.targetId >= 0 && st.targetId != st.primaryId) {
                float sx, sy;
                if (gfxProject(BP[st.targetId].x * SC, 0, BP[st.targetId].z * SC, &sx, &sy)) {
                    double cp[3]; gfxCamPos(cp);
                    const double ddx = BP[st.targetId].x * SC - cp[0];
                    const double ddy = -cp[1];
                    const double ddz = BP[st.targetId].z * SC - cp[2];
                    const double dCam = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz) + 1e-9;
                    const double bs = std::max(BODIES[st.targetId].r * SC * 1.6, dCam * 0.035)
                        * (1.0 + 0.3 * std::sin(uiClock * 6.0));
                    // fov = 1 rad → escala px = H / (2·tan(0.5)) ≈ H·0.915
                    const float rpx = std::max(7.f, (float)(bs / dCam * H * 0.915));
                    ring(sx, sy, rpx, bAmber, 1.5f);
                    ring(sx, sy, rpx * 0.72f, bAmber, 0.8f);
                    dot(sx, sy, 1.6f, bAmber);
                }
            }
            // marcador da nave — anel pulsante BRANCO quando o zoom está tão
            // longe que a nave é invisível; ajuda a situar a distância dela
            // em relação aos outros astros
            if (camDist > 1e4 && st.phase != "pre") {
                float sx, sy;
                if (gfxProject(st.pos.x * SC, 0, st.pos.z * SC, &sx, &sy)) {
                    double cp[3]; gfxCamPos(cp);
                    const double ddx = st.pos.x * SC - cp[0], ddy = -cp[1], ddz = st.pos.z * SC - cp[2];
                    const double dCam = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz) + 1e-9;
                    const double bs = dCam * 0.028 * (1.0 + 0.3 * std::sin(uiClock * 6.0));
                    const float rpx = std::max(6.f, (float)(bs / dCam * H * 0.915));
                    ring(sx, sy, rpx, bWhite, 1.4f);
                    ring(sx, sy, rpx * 0.72f, bWhite, 0.8f);
                    dot(sx, sy, 1.4f, bWhite);
                    txtC(fMonoS, L"NAVE", sx, sy + rpx + 7, 14, bWhite);
                }
            }
        }

        // ---- barra superior + telemetria direita (por cima das etiquetas) ----
        drawChips();
        drawMusic();
        if (tLevel >= 0) drawTelemetry(prim, r, v, el, alt, tLevel, true, tH);

        // ---- navball (canto inferior direito, acima dos warps) ----
        if (!uiMap) drawNavball(L.navCx, L.navCy, L.navR);

        // ---- painel EVA ----
        if (st.eva) drawEva();

        // ---- controles de voo manual + barra de ações ----
        if (flying && !uiMap) drawControls();
        drawActionBar();

        // ---- dicas de controle ----
        txt(fMonoS, L"[P]piloto auto [X]corta [Z]100% [ESPAÇO]30% [T]SAS [←→]gira [V]cabine [C]foco [M]mapa [1-9,0]tempo [ESC]menu",
            12, H - 24, (float)W - 24, 14, bDim);
    }

    // ---- toasts: caixas centradas (como .toast do CSS) ----
    {
        // fora da cabine: sobem a partir da faixa livre no centro inferior (como o
        // #toast-wrap do JS); janela estreita → acima do painel de controles.
        // na cabine: no alto do vidro, sem cobrir os instrumentos
        const Lay L = layout();
        int nAlive = 0;
        for (auto& t : toasts) if (uiClock - t.t < 6) nAlive++;
        const bool roomBelow = W * 0.5f - 330 > L.ctrlX + L.ctrlW + 10 && flying;
        const float base = roomBelow ? L.barY - 10 : (flying ? L.ctrlY - 8 : L.barY - 10);
        // cabine: abaixo da fita de rumo e da linha de aviso
        float ty = inCockpit ? cockpitGT() + 32 + 0.85f * (W / 100.f) * 1.6f + 10 : base - nAlive * 34;
        for (auto& t : toasts) {
            const double age = uiClock - t.t;
            if (age >= 6) continue;
            const float a = (float)std::min(1.0, std::min(age / 0.25, (6 - age) / 0.6));
            const float tw = txtW(fMono, t.msg) + 40, tx = W * 0.5f - tw / 2;
            D2D1_ROUNDED_RECT rr = { { tx, ty, tx + tw, ty + 28 }, 6, 6 };
            bFx->SetColor({ 0.039f, 0.078f, 0.125f, 0.9f * a }); d2->FillRoundedRectangle(&rr, bFx);
            bFx->SetColor({ 0.431f, 0.906f, 1.f, 0.35f * a }); d2->DrawRoundedRectangle(&rr, bFx, 1);
            bFx->SetColor({ 1.f, 0.702f, 0.278f, a }); d2->FillRectangle({ tx, ty + 3, tx + 3, ty + 25 }, bFx);
            bFx->SetColor({ 0.875f, 0.957f, 1.f, a });
            txt(fMono, t.msg, tx + 20, ty + 5, tw, 18, bFx);
            ty += 34;
        }
    }

    // ---- overlay de fim de missão ----
    if (!st.ovTitle.empty()) {
        d2->FillRectangle({ 0, 0, (float)W, (float)H }, bPanel);
        txt(fBig, w8(st.ovTitle), W * 0.5f - 400, H * 0.38f, 800, 60, bRed);
        txt(fMono, w8(st.ovMsg), W * 0.5f - 300, H * 0.5f, 600, 60, bWhite);
    }

    if (uiMap && st.phase != "pre") drawMap();
    if (uiWarp && st.phase != "pre") drawWarpPanel();

    // ---- vinheta do capacete por cima de tudo ----
    if (st.helmet && st.eva) drawVignette();

    // ---- menu inicial por cima de tudo ----
    if (st.phase == "pre") drawMenu();

    // ---- menu do ESC por cima de absolutamente tudo ----
    if (uiPause) drawPause();

    d2->EndDraw();
    d2->SetTarget(nullptr);
    bmp->Release();
    surf->Release();
}
