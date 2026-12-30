// ui_internal.h — declarações compartilhadas entre os arquivos de src/ui/
// (estado D2D, primitivas de desenho, painéis e orquestração)
#pragma once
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

// ---------- estado global da UI (definido em ui.cpp) ----------
extern IDXGISwapChain* g_swap;
extern ID2D1Factory1* d2f;
extern ID2D1Device* d2dev;
extern ID2D1DeviceContext* d2;
extern IDWriteFactory* dw;
extern IDWriteTextFormat* fMono, * fMonoS, * fMonoL, * fTitle, * fBig;
extern IDWriteTextFormat* fRow, * fRowV, * fBtnL;
extern ID2D1SolidColorBrush* bFx;
extern ID2D1SolidColorBrush* bGreen, * bDim, * bCyan, * bOrange, * bRed, * bPanel, * bWhite, * bAmber, * bViol;
extern ID2D1SolidColorBrush* bBorder, * bBtn, * bBtnOn, * bLabel;
extern ID2D1Bitmap1* bmpCpCut, * bmpCpFull, * bmpMis;
extern int uiW, uiH;

extern double uiClock;                       // relógio da UI (animações/pulsos)
extern float g_mouseX, g_mouseY;             // cursor (hover)
extern float g_destScr;                      // scroll da lista de destinos do menu
extern float g_destView[4];                  // viewport da lista (hit-test)
extern bool g_cpInfo;                        // painel INFO no vidro da cabine
extern int g_dragAct;                        // slider sendo arrastado
extern D2D1_RECT_F g_dragR;
extern float g_dragOX, g_dragOY;             // offset do agarre (painel flutuante)
extern float g_wpx, g_wpy;                   // posição do painel DOBRA
extern bool g_wtele;                         // telemetria expandida do painel
extern D2D1_RECT_F g_wPanR;                  // retângulo do painel p/ engolir cliques
extern double g_splashOut;                   // instante do clique INICIAR
extern bool g_misPan;                        // painel MISSÕES aberto
extern int g_misSel;                         // missão aberta no popup
extern bool g_retr;                          // painel MUDAR DESTINO aberto
extern int g_comboOpen;                      // 0 · 1 propelente · 2 O₂
extern bool g_admin;

struct Adm {
    bool body[10] = {};
    bool warp = false;
    bool dest[16] = {};
    bool tw[N_WARPS] = {};
    bool infF = true, infO = true;
    bool noHeat = false;
    int fuelP = 2, o2P = 1;
};
extern Adm g_adm;
extern const double FUEL_PRE[];
extern const int    O2_PRE[];
extern const int    N_WARP_VSTEPS;
extern const double WARP_VSTEPS[];

struct Toast2 { std::wstring msg; double t; };
extern std::deque<Toast2> toasts;

// ---------- ações dos botões ----------
enum Act {
    A_NONE,
    A_TRAVEL, A_CAP, A_LAND, A_DEP, A_EVA, A_FIX, A_RETRACE,
    A_COCKPIT, A_MAP, A_AP, A_SAS, A_HELMET,
    A_THR,
    A_LAUNCH,
    A_FUEL,
    A_CREW_D, A_CREW_I, A_FUEL_D, A_FUEL_I, A_O2_D, A_O2_I,
    A_START,
    A_QUIT, A_RESUME, A_RESET, A_MISS,
    A_MISSX, A_MSCL,
    A_PAUSE,
    A_ORBITS,
    A_THRS,
    A_CUT, A_SASTOG, A_CPINFO,
    A_MUS_P, A_MUS_N, A_MUS_T,
    A_MUS_V,
    A_WPANEL,
    A_WENG,
    A_WDRAG,
    A_WTELE,
    A_ADMIN,
    A_ADM_WTOG, A_ADM_ZPROG,
    A_ADM_INFF, A_ADM_INFO,
    A_ADM_NOHEAT,
    A_FUELCB, A_O2CB,
    A_WDEST0 = 600,
    A_ADM_BODY0 = 640,
    A_ADM_WD0 = 660,
    A_ADM_TW0 = 680,
    A_FUELP0 = 700,
    A_O2P0 = 710,
    A_RPAN,
    A_RFREE,
    A_RDEST0 = 800,
    A_RWD0 = 820,
    A_WV0 = 620,
    A_BURN0 = 400,
    A_SASM0 = 500,
    A_WARP0 = 100,
    A_DEST0 = 200,
    A_MAT0 = 300,
    A_SHIP0 = 303,
    A_MSEL0 = 305,
};

struct Btn { D2D1_RECT_F r; int act; float aux; const wchar_t* tip; };
extern std::vector<Btn> g_btns;

struct Lay { float barY, warpY, navCx, navCy, navR, ctrlX, ctrlY, ctrlW, ctrlH; };
Lay layout();

// ---------- widgets.cpp ----------
void btn(float x, float y, float w, float h, int act, float aux = 0);
void btnDraw(float x, float y, float w, float h, const wchar_t* s, bool on, bool en, ID2D1Brush* fg);
std::wstring w8(const std::string& s);
void txt(IDWriteTextFormat* f, const std::wstring& s, float x, float y, float w, float h, ID2D1Brush* b);
void txtC(IDWriteTextFormat* f, const std::wstring& s, float cx, float y, float h, ID2D1Brush* b);
void txtS(const std::wstring& s, float x, float y, float w, float h, float px, bool bold, int ha, ID2D1Brush* b);
void line(float x1, float y1, float x2, float y2, ID2D1Brush* b, float w = 1);
void dot(float x, float y, float r, ID2D1Brush* b);
void ring(float x, float y, float r, ID2D1Brush* b, float w = 1);
void panel(float x, float y, float w, float h);
std::string fmtMet(double s);
std::string fmtKm(double m);
const char* phasePt(const std::string& k);
bool hitRect(const D2D1_RECT_F& a, const D2D1_RECT_F& b);
std::string fmtT(double s);
std::string fmtDate(double tSim);
std::string fmtVel(double ms);
double warpAppSpeed();
std::string fmtC(double v);
std::string fmtAppV(double ms);
std::string fmtDistW(double m);
std::string fmtMassW(double kg);
std::string fmtTimeW(double s);
float txtW(IDWriteTextFormat* f, const std::wstring& s);
std::string grpInt(double v);
std::string fmtKmJ(double m);

// ---------- hud.cpp ----------
void drawNavball(float cx, float cy, float R);
void drawMap();
void drawADI(float cx, float cy, float R, const Vec3& relR, const Vec3& relV);
void drawControls();
void drawActionBar();
void drawBanner(const Orb& el, const Body& prim);
std::string etaText(const Orb& el);
void drawChips();
void drawMusic();
extern const float TELE_W, TELE_Y;
float drawTelemetry(const Body& prim, const Vec3& relR, const Vec3& relV, const Orb& el, double alt, int level, bool paint, float ph = 0);

// ---------- cockpit.cpp ----------
std::string warnText(const Orb& el, const Body& prim);
void drawDust(float cx, float cy, float maxR, float tt, float fade, float stretch, int n);
void drawWarpTunnel();
void drawGlassHUD(const Vec3& relR, const Vec3& relV, double alt, float sL, float sT, float sW, float sH, bool fsMode);
float cockpitGT();
void drawCockpit(const Vec3& relR, const Vec3& relV, const Orb& el, double alt, const std::string& eta);
void drawEva();
void drawVignette();

// ---------- panels.cpp ----------
bool warpCanEngage();
void glowBorder(float bx, float by, float bw, float bh);
void drawWarpPanel();
void drawMenu();
void drawPause();
void drawMissions();
void drawRetarget();
void drawAdmin();

// ---------- splash.cpp ----------
struct TitlePt { float x, y, a, b, c; };
extern std::vector<TitlePt> g_tp;
extern float g_tpAR;
float hsh(unsigned n);
void buildTitlePts();
void drawSplash();
std::vector<D2D1_POINT_2F> textPts(const wchar_t* s, float pxH);
void achSpawn(const std::wstring& word, int xp, bool ach);
void achDraw();

// ---------- ui.cpp (helpers internos usados fora) ----------
void admSave();
void admLoad();
void admApply();
void dragApply(float mx, float my);
