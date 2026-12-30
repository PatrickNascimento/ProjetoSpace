// gfx.h — render 3D Direct3D 11 (port da cena three.js)
#pragma once

bool gfxInit(HWND hwnd, int w, int h);
void gfxResize(int w, int h);
void gfxFrame(double dt);
void gfxPresent();
void gfxShutdown();

// para a camada de UI 2D
struct ID3D11Device;
struct IDXGISwapChain;
ID3D11Device* gfxDev();
IDXGISwapChain* gfxSwap();

// câmera orbital (input ajusta)
extern double camYaw, camPitch, camDist;
extern int camFocus;        // -1 = nave; 0..9 = corpo
extern bool gfxSkyOnly;     // desenha só o domo celeste (fundo da tela de abertura)
extern bool gfxShowOrbits;  // linhas orbitais dos corpos (toggle do menu — só visual)

// projeção mundo→tela p/ HUD do vidro (false = atrás da câmera)
bool gfxProject(double wx, double wy, double wz, float* sx, float* sy);
// direção do olhar atual (fita de rumo do HUD)
void gfxCamDir(float* d);
// posição da câmera em unidades de cena (farol do alvo)
void gfxCamPos(double* p);
// debug: salva o frame atual em PNG
void gfxScreenshot(const char* path);
// modelo da nave (0 = cargueiro padrão, 1 = NCC-1701) — recria a malha ao trocar
extern int gfxShipSel;
void gfxSetShip(int sel);
