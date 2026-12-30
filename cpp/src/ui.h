// ui.h — camada 2D Direct2D/DWrite (HUD, telemetria, toasts, navball, mapa)
#pragma once
#include <string>

struct ID3D11Device;
struct IDXGISwapChain;

bool uiInit(ID3D11Device* dev, IDXGISwapChain* swap);
void uiResize(int w, int h);
void uiDraw();
void uiShutdown();
void uiToast(const std::string& msg);

extern bool uiMap;      // tecla M — mapa 2D do sistema
extern bool uiWarp;     // painel DOBRA — motor de Alcubierre
extern bool uiFullscreen;   // janela em tela cheia — arte cockpitfull.png

// tela de abertura: uiSplash ativo até o clique em INICIAR; uiStartReq pede
// ao main a troca para tela cheia
extern bool uiSplash, uiStartReq;
void uiStartGame();
void uiMouse(float x, float y);   // posição do cursor (hover / partículas)
bool uiMouseDown(float x, float y);   // true = a UI capturou (arraste de slider)
bool uiWheel(int delta);              // true = consumido (scroll da lista de destinos)
void uiScrollDest(float d);           // scroll programático da lista (debug)
void uiSetCpInfo(bool on);            // painel INFO da cabine (debug)
void uiToggleAdmin();                 // F3 — painel administrativo
void uiSetComboDbg(int o);            // combobox aberto (debug)
void uiDumpBtns();                      // debug: despeja os rects dos botões
void uiToggleMissions();                // debug: abre/fecha o painel MISSÕES
extern int g_misSel;                    // missão aberta no popup (-1 = nenhuma)
void uiAchTest();                       // debug: dispara o FX de conquista
bool admTwOk(int i);                  // multiplicador de tempo i liberado?
bool admWarpOn();                     // menu dobra ativado no F3?
bool admBodyOn(int i);                // astro i disponível?
bool admDestOn(int k);                // farol de dobra k visível?
void uiMouseUp();

// menu do ESC: pausa a simulação; uiQuitReq pede ao main para fechar o jogo
extern bool uiPause, uiQuitReq;
extern double uiDt;                   // tempo real do quadro, p/ as animações da UI

// configuração do menu inicial (usada por L/Enter e pelo botão LANÇAR)
extern const char* uiMat;   // "al" | "ti" | "cf"
extern int uiShip;          // 0 = cargueiro padrão | 1 = NCC-1701
extern int uiCrew;          // 1..6
extern double uiFuelT;      // 200..1000 t
extern int uiO2d;           // 7..400 dias

// hit-test dos botões desenhados no último frame — true se consumiu o clique
bool uiClick(float mx, float my);
// validação automática (SPACE_FLYMANUAL): clica num botão pelo hit-test real
bool uiTestAct(const char* name);

// pílula de música (widget #music do JS) — implementada no main.cpp
const char* musTrackName();
bool  musIsPlaying();
int   musGetVol();
void  musSetVol(int v);
void  musSkip(int dir);   // -1 anterior · +1 próxima
void  musToggle();        // tocar / pausar
