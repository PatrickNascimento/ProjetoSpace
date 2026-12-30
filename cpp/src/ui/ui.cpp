// ui.cpp — estado da UI, init D2D, dispatch de entrada, orquestração do uiDraw
#include "ui_internal.h"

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
const int N_WARP_VSTEPS = 13;
const double WARP_VSTEPS[13] = { 0.2, 0.5, 0.9, 1, 2, 5, 10, 50, 200, 1000, 10000, 50000, 100000 };
bool uiFullscreen = false;                 // janela cobrindo a tela (arte full)
bool uiSplash = true;                      // tela de abertura
bool uiStartReq = false;                   // main: entrar em tela cheia
double g_splashOut = -1;            // instante do clique (transição de saída)
float g_mouseX = -9999, g_mouseY = -9999;
float g_destScr = 0;                                   // scroll da lista de destinos do menu
float g_destView[4] = { 0, 0, 0, 0 };                  // viewport da lista (hit-test da roda)
bool uiPause = false;                      // menu do ESC (pausa a simulação)
bool uiQuitReq = false;                    // main: fechar o jogo
bool g_cpInfo = false;              // painel INFO no vidro da cabine
void uiSetCpInfo(bool on) { g_cpInfo = on; }
int g_dragAct = 0;                  // slider sendo arrastado (0 = nenhum)
D2D1_RECT_F g_dragR = {};
float g_dragOX = 0, g_dragOY = 0;   // offset do ponto de agarre (painel flutuante)
// painel DOBRA flutuante — posição arrastável; -1e9 = ainda não posicionado (centra)
float g_wpx = -1e9f, g_wpy = -1e9f;
bool  g_wtele = false;              // telemetria expandida (oculta por padrão)
D2D1_RECT_F g_wPanR = {};           // retângulo atual do painel p/ engolir cliques

// configuração do menu inicial
const char* uiMat = "al";
int uiShip = 0;
int uiCrew = 3;
double uiFuelT = 5000;                      // preset do combobox (t)
int uiO2d = 500;                            // preset do combobox (dias)

// ---------- painel administrativo (F3) — config persistida em admin.cfg ----------
bool g_admin = false;
bool g_misPan = false;                // painel MISSOES aberto
int g_misSel = -1;                    // missão aberta no popup de detalhe
bool g_retr = false;                  // painel MUDAR DESTINO aberto
Adm g_adm;
const double FUEL_PRE[] = { 1e3, 2e3, 5e3, 10e3, 50e3 };  // toneladas
const int    O2_PRE[]   = { 200, 500, 1000, 5000, 10000 };// dias
int g_comboOpen = 0;                 // 0 fechado · 1 propelente · 2 O₂

void admSave() {
    FILE* f = fopen("admin.cfg", "w");
    if (!f) return;
    for (int i = 1; i < 10; i++) fprintf(f, "body.%d=%d\n", i, (int)g_adm.body[i]);
    fprintf(f, "warp=%d\n", (int)g_adm.warp);
    for (int i = 0; i < N_WARP_DESTS; i++) fprintf(f, "dest.%d=%d\n", i, (int)g_adm.dest[i]);
    for (int i = 5; i < N_WARPS; i++) fprintf(f, "tw.%d=%d\n", i, (int)g_adm.tw[i]);
    fprintf(f, "infF=%d\ninfO=%d\nnoHeat=%d\nfuelP=%d\no2P=%d\n",
        (int)g_adm.infF, (int)g_adm.infO, (int)g_adm.noHeat, g_adm.fuelP, g_adm.o2P);
    fclose(f);
}
void admLoad() {
    for (int i = 1; i < 10; i++) g_adm.body[i] = true;
    for (int i = 0; i < N_WARP_DESTS; i++) g_adm.dest[i] = true;
    FILE* f = fopen("admin.cfg", "r");
    if (!f) return;
    char k[32]; int v;
    while (fscanf(f, "%31[^=]=%d\n", k, &v) == 2) {
        if (!strncmp(k, "body.", 5)) { const int i = atoi(k + 5); if (i >= 1 && i < 10) g_adm.body[i] = v; }
        else if (!strncmp(k, "dest.", 5)) { const int i = atoi(k + 5); if (i >= 0 && i < N_WARP_DESTS) g_adm.dest[i] = v; }
        else if (!strncmp(k, "tw.", 3)) { const int i = atoi(k + 3); if (i >= 0 && i < N_WARPS) g_adm.tw[i] = v; }
        else if (!strcmp(k, "warp")) g_adm.warp = v;
        else if (!strcmp(k, "infF")) g_adm.infF = v;
        else if (!strcmp(k, "infO")) g_adm.infO = v;
        else if (!strcmp(k, "noHeat")) g_adm.noHeat = v;
        else if (!strcmp(k, "fuelP")) g_adm.fuelP = v;
        else if (!strcmp(k, "o2P")) g_adm.o2P = v;
    }
    fclose(f);
    if (g_adm.fuelP >= 0 && g_adm.fuelP < 5) uiFuelT = FUEL_PRE[g_adm.fuelP];
    if (g_adm.o2P >= 0 && g_adm.o2P < 5) uiO2d = O2_PRE[g_adm.o2P];
}

bool admTwOk(int i) { return i >= 0 && i < N_WARPS && (i <= 4 || g_adm.tw[i]); }
bool admWarpOn() { return g_adm.warp; }
bool admBodyOn(int i) { return i >= 1 && i < 10 && g_adm.body[i]; }
bool admDestOn(int k) { return k >= 0 && k < N_WARP_DESTS && g_adm.warp && g_adm.dest[k]; }
// efeitos colaterais de cada toggle: aplica cheats, esconde a dobra,
// reseleciona destino inválido e trava o timewarp num índice liberado
void admApply() {
    st.infFuel = g_adm.infF; st.infO2 = g_adm.infO; st.noHeat = g_adm.noHeat;
    if (!g_adm.warp) uiWarp = false;
    if (st.selIsWarp && !admDestOn(st.warpDestId)) {
        st.selIsWarp = false; st.destSel = 3; st.targetId = 3;
    }
    if (!st.selIsWarp && !admBodyOn(st.destSel)) { st.destSel = 3; st.targetId = 3; }
    while (st.warpIdx > 0 && !admTwOk(st.warpIdx)) st.warpIdx--;
    st.warp = WARPS[st.warpIdx];
    admSave();
}
void uiSetComboDbg(int o) { g_comboOpen = o; }
void uiToggleAdmin() {
    g_admin = !g_admin;
    if (g_admin) admApply();              // normaliza o estado ao abrir
}

IDXGISwapChain* g_swap;
ID2D1Factory1* d2f;
ID2D1Device* d2dev;
ID2D1DeviceContext* d2;
IDWriteFactory* dw;
IDWriteTextFormat* fMono, * fMonoS, * fMonoL, * fTitle, * fBig;
IDWriteTextFormat* fRow, * fRowV, * fBtnL;   // linhas da telemetria · letras do botão de abertura
ID2D1SolidColorBrush* bFx;                   // pincel de cor variável (efeitos)
ID2D1SolidColorBrush* bGreen, * bDim, * bCyan, * bOrange, * bRed, * bPanel, * bWhite, * bAmber, * bViol;
ID2D1SolidColorBrush* bBorder, * bBtn, * bBtnOn, * bLabel;
ID2D1Bitmap1* bmpCpCut = nullptr, * bmpCpFull = nullptr, * bmpMis = nullptr;
int uiW = 1600, uiH = 900;


// ---------- botões clicáveis ----------
std::vector<Btn> g_btns;

std::deque<Toast2> toasts;
double uiClock = 0;
double uiDt = 1.0 / 60;                    // tempo real do quadro (main atualiza)

// ---------- helpers ----------
bool uiInit(ID3D11Device* dev, IDXGISwapChain* swap) {
    admLoad();
    progLoad();                              // config do painel F3 (admin.cfg)
    st.infFuel = g_adm.infF; st.infO2 = g_adm.infO; st.noHeat = g_adm.noHeat;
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
        DWRITE_FONT_STRETCH_NORMAL, 16, L"pt-br", &fMonoL);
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
    mk({ 0.72f, 0.55f, 1.0f, 1 }, &bViol);       // violeta — MISSOES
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
        load(L"assets\\mission.png", L"assets\\textures\\mission.png", &bmpMis);
        wic->Release();
    }
    return true;
}
void uiResize(int w, int h) { uiW = w; uiH = h; }
void uiShutdown() {}
void uiToast(const std::string& m) {
    toasts.push_back({ w8(m), uiClock });
    while (toasts.size() > 4) toasts.pop_front();
}

// ---------- layout compartilhado da faixa inferior ----------
// barra de ações à esquerda, warps à direita (sobem uma linha se a janela for
// estreita), navball logo acima dos warps — nada se encosta
Lay layout() {
    Lay L;
    L.barY = uiH - 60.f;
    const bool narrow = uiW < 12 + 10 * 98 + 24 + N_WARPS * 34 + 12;
    L.warpY = narrow ? L.barY - 32 : L.barY;
    L.navR = 54;
    L.navCx = uiW - 20.f - L.navR;
    L.navCy = L.warpY - 32 - L.navR;
    L.ctrlX = 12; L.ctrlW = 486; L.ctrlH = 100;
    L.ctrlY = std::min(L.barY, L.warpY) - 10 - L.ctrlH;
    return L;
}

// ---------- navball ----------
void dragApply(float mx, float my) {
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
// scroll programático da lista de destinos (gancho de captura/debug)
void uiScrollDest(float d) { g_destScr += d; }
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
        if (a >= A_SHIP0 && a < A_SHIP0 + 2) { uiShip = a - A_SHIP0; gfxSetShip(uiShip); return true; }
        if (a >= A_MSEL0 && a < A_MSEL0 + N_MISSIONS) { g_misSel = a - A_MSEL0; return true; }
        if (a >= A_DEST0 && a < A_DEST0 + 10) { st.destSel = a - A_DEST0; st.targetId = st.destSel; st.userPicked = true;
            st.selIsWarp = false; st.freeNav = false;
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
            st.freeNav = false;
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
        // faixas do painel administrativo (F3) — cada toggle persiste
        if (a >= A_ADM_BODY0 && a < A_ADM_BODY0 + 10) {
            g_adm.body[a - A_ADM_BODY0] = !g_adm.body[a - A_ADM_BODY0];
            admApply(); return true;
        }
        if (a >= A_ADM_WD0 && a < A_ADM_WD0 + N_WARP_DESTS) {
            g_adm.dest[a - A_ADM_WD0] = !g_adm.dest[a - A_ADM_WD0];
            admApply(); return true;
        }
        if (a >= A_ADM_TW0 && a < A_ADM_TW0 + N_WARPS) {
            g_adm.tw[a - A_ADM_TW0] = !g_adm.tw[a - A_ADM_TW0];
            admApply(); return true;
        }
        if (a >= A_FUELP0 && a < A_FUELP0 + 5) {
            g_adm.fuelP = a - A_FUELP0; uiFuelT = FUEL_PRE[g_adm.fuelP];
            g_comboOpen = 0; admSave(); return true;
        }
        if (a >= A_O2P0 && a < A_O2P0 + 5) {
            g_adm.o2P = a - A_O2P0; uiO2d = O2_PRE[g_adm.o2P];
            g_comboOpen = 0; admSave(); return true;
        }
        // MUDAR DESTINO — retarget em pleno voo
        if (a >= A_RDEST0 && a < A_RDEST0 + 10) {
            const int i = a - A_RDEST0;
            st.freeNav = false; st.selIsWarp = false;
            st.destSel = i; st.targetId = i; st.userPicked = true;
            for (int k = 0; k < N_WARP_DESTS; k++) if (WARP_DESTS[k].bodyId == i) st.warpDestId = k;
            st.wantAlign = true;
            toast(std::string("Novo destino: ") + BODIES[i].nome + " — retraçando rota", "warn");
            g_retr = false; return true;
        }
        if (a >= A_RWD0 && a < A_RWD0 + N_WARP_DESTS) {
            st.warpDestId = a - A_RWD0;
            st.freeNav = false;
            st.warpArrived = false; st.warpDistM = 0; st.warpDist0 = warpRemainingM();
            const WarpDest& wd = WARP_DESTS[st.warpDestId];
            if (wd.bodyId >= 0) { st.targetId = wd.bodyId; st.destSel = wd.bodyId; st.selIsWarp = false; st.userPicked = true; st.wantAlign = true; }
            else { st.selIsWarp = true; st.destSel = -1; }
            toast(std::string("Dobra → ") + wd.nome + " — engate pelo painel DOBRA", "warn");
            g_retr = false; return true;
        }
        switch (a) {
        case A_RPAN: g_retr = false; break;
        case A_RFREE:
            st.freeNav = true; st.selIsWarp = false;
            st.destSel = -1; st.targetId = st.primaryId;   // "sem alvo externo"
            st.wantAlign = false; st.aligning = false; st.hasPlan = false;
            if (st.phase == "tWait" || st.phase == "tBurn" || st.phase == "escape") setPhase("cruise");
            toast("Destino livre — aponte a nave e engate a dobra", "warn");
            g_retr = false;
            break;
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
        case A_MISS: g_misPan = !g_misPan; g_misSel = -1; break;
        case A_MISSX: g_misPan = false; g_misSel = -1; break;
        case A_MSCL: g_misSel = -1; break;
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
        case A_TRAVEL:
            // em órbita inicia a rota; já viajando abre o MUDAR DESTINO
            if (st.phase == "orbit") travelClick();
            else g_retr = !g_retr;
            break;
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
        case A_FUEL: setInfFuel(!st.infFuel); g_adm.infF = st.infFuel; admSave(); break;
        case A_ADMIN: g_admin = !g_admin; break;
        case A_ADM_WTOG: g_adm.warp = !g_adm.warp; admApply(); break;
        case A_ADM_ZPROG:
            progReset();
            g_adm.warp = false;              // a conquista volta a bloquear a dobra
            admApply();
            toast("Progresso zerado — missões, XP e conquista reiniciados", "warn");
            break;
        case A_ADM_INFF: g_adm.infF = !g_adm.infF; admApply(); break;
        case A_ADM_INFO: g_adm.infO = !g_adm.infO; admApply(); break;
        case A_ADM_NOHEAT: g_adm.noHeat = !g_adm.noHeat; admApply(); break;
        case A_FUELCB: g_comboOpen = g_comboOpen == 1 ? 0 : 1; break;
        case A_O2CB: g_comboOpen = g_comboOpen == 2 ? 0 : 2; break;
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
void uiStartGame() {
    if (!uiSplash || g_splashOut >= 0) return;
    g_splashOut = uiClock;
    uiStartReq = true;
}
void uiToggleMissions() { g_misPan = !g_misPan; }
void uiAchTest() { achSpawn(L"CONQUISTA DESBLOQUEADA", 1000, true); }
void uiDumpBtns() {
    for (const Btn& b : g_btns)
        fprintf(stderr, "BTN act=%d r=(%.0f,%.0f)-(%.0f,%.0f)\n", b.act,
            b.r.left, b.r.top, b.r.right, b.r.bottom);
}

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
            occ.push_back({ uiW * 0.5f - 270, 0, uiW * 0.5f + 270, 46 });                    // chips
            occ.push_back({ uiW - 200.f, 0, (float)uiW, 46 });                               // pílula de música
            occ.push_back({ 0, L.warpY - 8, (float)uiW, (float)uiH });                       // barra de ações + dicas
            occ.push_back({ L.navCx - L.navR - 8, L.navCy - L.navR - 8, (float)uiW, (float)uiH });   // navball
            if (tLevel >= 0) occ.push_back({ uiW - TELE_W - 22.f, TELE_Y - 6, (float)uiW, TELE_Y + tH + 6 });
            if (st.phase == "pre") occ.push_back({ 0, 48, 14 + 316 + 8.f, (float)uiH });   // menu
            if (flying) occ.push_back({ 0, L.ctrlY - 6, L.ctrlX + L.ctrlW + 8, (float)uiH });   // controles
            if (st.eva) occ.push_back({ 0, L.ctrlY - 140, 250, (float)uiH });              // painel EVA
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
                float rpx = (float)(rDraw / std::sqrt(dCam * dCam - rDraw * rDraw) * uiH * 0.915 * 1.08);
                // o alvo tem o farol pulsante em volta — a etiqueta fica fora dele
                // e a área do farol fica reservada (nenhuma outra etiqueta entra)
                if (i == st.targetId && i != st.primaryId && st.phase != "pre") {
                    rpx = std::max(rpx, std::max(7.f,
                        (float)(std::max(BODIES[i].r * SC * 1.6, dCam * 0.035) * 1.3 / dCam * uiH * 0.915)));
                    occ.push_back({ sx - rpx - 2, sy - rpx - 2, sx + rpx + 2, sy + rpx + 2 });
                }
                const std::wstring nm = w8(BODIES[i].nome);
                const float tw = txtW(fMonoS, nm), ly = sy - rpx - 19;
                const D2D1_RECT_F lr = { sx - tw / 2 - 5, ly - 2, sx + tw / 2 + 5, ly + 15 };
                if (lr.right < 0 || lr.left > uiW || lr.top < 0 || lr.bottom > uiH) continue;
                bool clash = false;
                for (auto& o : occ) if (hitRect(lr, o)) { clash = true; break; }
                if (clash) continue;
                occ.push_back(lr);
                txtC(fMonoS, nm, sx, ly, 14, i == st.targetId ? bAmber : bLabel);
            }
            // farol pulsante no alvo marcado — corpo real (âmbar) ou farol de
            // dobra (magenta); sempre visível a qualquer distância, inclusive
            // na página inicial ao escolher o destino
            // marcadores 3D (farol, alvo, nave) respeitam as regiões ocupadas:
            // o painel de telemetria é translúcido — um anel sob ele vaza por
            // cima das leituras; quem colide com um painel não é desenhado
            auto occHit = [&](float x0, float y0, float x1, float y1) {
                const D2D1_RECT_F t = { x0, y0, x1, y1 };
                for (auto& o : occ) if (hitRect(t, o)) return true;
                return false;
            };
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
                    const float rpx = std::max(7.f, (float)(bs / dCam * uiH * 0.915));
                    if (!occHit(sx - rpx - 4, sy - rpx - 4, sx + rpx + 4, sy + rpx + 26)) {
                        ID2D1SolidColorBrush* bMG2 = nullptr;
                        d2->CreateSolidColorBrush({ 1.f, 0.55f, 0.85f, 0.95f }, &bMG2);
                        ring(sx, sy, rpx, bMG2, 1.5f);
                        ring(sx, sy, rpx * 0.72f, bMG2, 0.8f);
                        dot(sx, sy, 1.6f, bMG2);
                        txtC(fMonoS, w8(std::string("DOBRA ") + wd.nome + " " +
                            fmtDistW(std::max(0.0, st.pos.dist(dp) - wd.rVis))), sx, sy + rpx + 8, 14, bMG2);
                        if (bMG2) bMG2->Release();
                    }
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
                    // fov = 1 rad → escala px = uiH / (2·tan(0.5)) ≈ uiH·0.915
                    const float rpx = std::max(7.f, (float)(bs / dCam * uiH * 0.915));
                    if (!occHit(sx - rpx - 4, sy - rpx - 4, sx + rpx + 4, sy + rpx + 4)) {
                        ring(sx, sy, rpx, bAmber, 1.5f);
                        ring(sx, sy, rpx * 0.72f, bAmber, 0.8f);
                        dot(sx, sy, 1.6f, bAmber);
                    }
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
                    const float rpx = std::max(6.f, (float)(bs / dCam * uiH * 0.915));
                    if (!occHit(sx - rpx - 4, sy - rpx - 4, sx + rpx + 4, sy + rpx + 24)) {
                        ring(sx, sy, rpx, bWhite, 1.4f);
                        ring(sx, sy, rpx * 0.72f, bWhite, 0.8f);
                        dot(sx, sy, 1.4f, bWhite);
                        txtC(fMonoS, L"NAVE", sx, sy + rpx + 7, 14, bWhite);
                    }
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
            12, uiH - 24, (float)uiW - 24, 14, bDim);
    }

    // ---- alerta térmico pulsante — casco fora do limite do suporte de vida ----
    if (st.extT > 150 && !st.over && st.phase != "pre" && st.phase != "count") {
        const bool crit = st.extT >= 700 || st.cabT > 50;
        const float pulse = 0.55f + 0.45f * sinf((float)(uiClock * (crit ? 9.0 : 5.0)));
        wchar_t hb[96];
        if (crit) swprintf(hb, 96, L"⚠ TEMPERATURA EXTREMA — CASCO %.0f°C", st.extT);
        else      swprintf(hb, 96, L"⚠ CASCO SUPERAQUECENDO — %.0f°C", st.extT);
        const float aw = 430, ax = uiW * 0.5f - aw / 2;
        const float ay = inCockpit ? cockpitGT() + 70 : uiH * 0.14f;
        D2D1_ROUNDED_RECT ar = { { ax, ay, ax + aw, ay + 40 }, 8, 8 };
        bFx->SetColor({ 0.45f, 0.02f, 0.02f, 0.8f * pulse }); d2->FillRoundedRectangle(&ar, bFx);
        bFx->SetColor({ 1.f, 0.28f, 0.15f, pulse }); d2->DrawRoundedRectangle(&ar, bFx, 2);
        bFx->SetColor({ 1.f, 0.55f, 0.45f, 1 });
        txtS(hb, ax, ay, aw, 40, 17, true, 1, bFx);                        // texto pulsante na faixa
    }

    // ---- toasts: caixas centradas (como .toast do CSS) ----
    {
        // fora da cabine: sobem a partir da faixa livre no centro inferior (como o
        // #toast-wrap do JS); janela estreita → acima do painel de controles.
        // na cabine: no alto do vidro, sem cobrir os instrumentos
        const Lay L = layout();
        int nAlive = 0;
        for (auto& t : toasts) if (uiClock - t.t < 6) nAlive++;
        const bool roomBelow = uiW * 0.5f - 330 > L.ctrlX + L.ctrlW + 10 && flying;
        const float base = roomBelow ? L.barY - 10 : (flying ? L.ctrlY - 8 : L.barY - 10);
        // cabine: abaixo da fita de rumo e da linha de aviso
        float ty = inCockpit ? cockpitGT() + 32 + 0.85f * (uiW / 100.f) * 1.6f + 10 : base - nAlive * 34;
        for (auto& t : toasts) {
            const double age = uiClock - t.t;
            if (age >= 6) continue;
            const float a = (float)std::min(1.0, std::min(age / 0.25, (6 - age) / 0.6));
            const float tw = txtW(fMono, t.msg) + 40, tx = uiW * 0.5f - tw / 2;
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
        d2->FillRectangle({ 0, 0, (float)uiW, (float)uiH }, bPanel);
        txt(fBig, w8(st.ovTitle), uiW * 0.5f - 400, uiH * 0.38f, 800, 60, bRed);
        txt(fMono, w8(st.ovMsg), uiW * 0.5f - 300, uiH * 0.5f, 600, 60, bWhite);
    }

    if (uiMap && st.phase != "pre") drawMap();
    if (uiWarp && st.phase != "pre") drawWarpPanel();

    // ---- vinheta do capacete por cima de tudo ----
    if (st.helmet && st.eva) drawVignette();

    // ---- menu inicial por cima de tudo ----
    if (st.phase == "pre") drawMenu();

    // ---- menu do ESC por cima de absolutamente tudo ----
    if (uiPause) drawPause();

    // ---- painel administrativo (F3) — acima até do menu do ESC ----
    {   // eventos de progressao: XP/missao/conquista -> toast + particulas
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
    drawRetarget();
    drawAdmin();
    achDraw();
    // XP — canto superior esquerdo
    if (!uiSplash) {
        wchar_t xb[32]; swprintf(xb, 32, L"XP %.0f", g_prog.xp);
        txt(fMonoS, xb, 14, 14, 120, 16, bGreen);
    }

    d2->EndDraw();
    d2->SetTarget(nullptr);
    bmp->Release();
    surf->Release();
}
