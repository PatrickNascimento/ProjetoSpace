// main.cpp — janela Win32 + loop principal do simulador
// equivale ao bootstrap do index.html + requestAnimationFrame do JS
#include <windows.h>
#include <windowsx.h>
#include <mfplay.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include "sim.h"
#include "gfx.h"
#include "ui.h"
#include "app/dbg.h"

#pragma comment(lib, "mfplay.lib")
#pragma comment(lib, "mfplat.lib")

static HWND g_hwnd;
static int g_w = 0, g_h = 0;      // preenchidos com a tela inteira — janela sem moldura
static bool g_fs = true;         // nasce cobrindo a tela

// ---------- entrada ----------
static bool g_key[256];
static bool g_drag = false;
static int g_mx = 0, g_my = 0, g_dx0 = 0, g_dy0 = 0;
static bool g_spaceHold = false;
static bool g_uiDrag = false;      // arraste capturado por um slider da UI

// a janela é sempre borderless cobrindo a tela — F11 alterna para uma
// janela central SEM moldura (útil p/ depuração, continua sem barra/ícone)
static void toggleFullscreen() {
    if (!g_fs) {
        SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0,
            GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
        g_fs = true;
    } else {
        const int cw = GetSystemMetrics(SM_CXSCREEN), ch = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, cw / 10, ch / 10, cw * 4 / 5, ch * 4 / 5, SWP_FRAMECHANGED);
        g_fs = false;
    }
    uiFullscreen = g_fs;
}

static void evaToggle() {
    if (st.eva) {
        st.eva = false; st.helmet = false;
        toast("Tripulação de volta à nave — EVA encerrada");
        return;
    }
    const Body& prim = BODIES[st.primaryId];
    if (!(st.phase == "landed" || st.uiEva)) return;
    if (prim.eva && prim.eva[0] == 'n') { toast(std::string("EVA negada: ") + (prim.evaWhy ? prim.evaWhy : ""), "bad"); return; }
    st.eva = true; st.evaT0 = st.met;
    if (st.cockpit) st.cockpit = false;
    if (uiMap) uiMap = false;
    st.evaYaw = camYaw + PI; st.evaPitch = 0;
    camFocus = -1; st.autoCam = false;
    camDist = std::min(camDist, 1.2);
    toast("EVA — caminhada espacial · B = visão do capacete", "warn");
}

void onKey(int vk, bool down) {
    if (uiPause) {
        // menu do ESC aberto: só ESC (volta) e F11 respondem — em qualquer tela
        if (down && !g_key[vk]) {
            if (vk == VK_ESCAPE) uiPause = false;
            else if (vk == VK_F11) toggleFullscreen();
            else if (vk == VK_F3) uiToggleAdmin();   // F3 cobre até o menu do ESC
        }
        g_key[vk] = down;
        return;
    }
    if (uiSplash) {
        // abertura: Enter/Espaço iniciam · F11 alterna tela cheia · Esc abre o menu
        if (down && !g_key[vk]) {
            if (vk == VK_RETURN || vk == VK_SPACE) uiStartGame();
            else if (vk == VK_F11) toggleFullscreen();
            else if (vk == VK_ESCAPE) uiPause = true;
            else if (vk == VK_F3) uiToggleAdmin();
        }
        g_key[vk] = down;
        return;
    }
    if (down && !g_key[vk]) {
        // multiplicadores de tempo: só os liberados no painel F3 (admTwOk)
        if (vk >= '1' && vk <= '9') { if (admTwOk(vk - '1')) setWarpIdx(vk - '1'); }
        switch (vk) {
        case '0': { int i = N_WARPS - 1; while (i > 0 && !admTwOk(i)) i--; setWarpIdx(i); break; }
        case VK_OEM_PLUS: case VK_ADD: {
            int i = st.warpIdx; while (i < N_WARPS - 1 && !admTwOk(i + 1)) i++;
            setWarpIdx(i + 1); break; }
        case VK_OEM_MINUS: case VK_SUBTRACT: {
            int i = st.warpIdx; while (i > 0 && !admTwOk(i - 1)) i--;
            setWarpIdx(i - 1); break; }
        case VK_F3: uiToggleAdmin(); break;
        case 'X': cutEngine(); break;
        case 'Z': st.throttle = 1; if (!st.ap) st.thrCmd = 1; break;
        case 'L': if (st.phase == "pre") launch(uiMat, uiCrew, uiFuelT, uiO2d); break;
        case 'T': st.sas = !st.sas; toast(st.sas ? "SAS ligado" : "SAS desligado", "warn"); break;
        case 'O': capClick(); break;
        case 'D': landClick(); break;
        case 'R': retraceClick(); break;
        case 'F': fixClick(); break;
        case 'E': evaToggle(); break;
        case 'P': st.ap = !st.ap; toast(st.ap ? "Piloto automático ligado" : "Controle manual", "warn"); break;
        case 'C':
            camFocus = camFocus < 9 ? camFocus + 1 : -1;
            toast(std::string("Foco: ") + (camFocus < 0 ? "Nave" : BODIES[camFocus].nome));
            break;
        case VK_TAB: camFocus = camFocus < 9 ? camFocus + 1 : -1; break;
        case 'M': if (st.phase != "pre" && !st.over) uiMap = !uiMap; break;
        case 'V':
            if (st.phase != "pre" && !st.over) {
                st.cockpit = !st.cockpit;
                if (st.cockpit) toast("CABINE — visão em primeira pessoa · V sai");
            }
            break;
        case 'B': if (st.eva) st.helmet = !st.helmet; break;
        case VK_SPACE:
            if (!g_spaceHold && st.phase != "pre" && !st.over) {
                g_spaceHold = true;
                if (st.cockpit) {
                    // direção escolhida com ↑↓ (pró/retró) vale p/ o impulso; sem
                    // escolha, o impulso sai para onde a cabine está olhando (camDir do JS)
                    takeControl();
                    if (st.burnMode == "none" || st.burnMode == "free") {
                        float cd[3]; gfxCamDir(cd);
                        st.freeDir.set(cd[0], 0, cd[2]).norm();
                        forceBurn("free");
                    }
                }
                st.throttle = 0.3;
                if (!st.ap) st.thrCmd = 0.3;
            }
            break;
        case VK_ESCAPE:
            // mapa aberto: ESC fecha o mapa; em qualquer outra tela abre o menu
            if (uiMap) uiMap = false;
            else {
                uiPause = true;
                // nada fica "segurado" enquanto o jogo está em pausa
                if (g_spaceHold) { g_spaceHold = false; st.throttle = 0; if (!st.ap) st.thrCmd = 0; }
                for (bool& k : g_key) k = false;
                return;
            }
            break;
        case VK_F11: toggleFullscreen(); break;
        case VK_F12: {
            static int shot = 0;
            char p[64]; snprintf(p, sizeof p, "shot_%02d.png", shot++);
            gfxScreenshot(p);
            break;
        }
        case VK_RETURN: if (st.phase == "pre") launch(uiMat, uiCrew, uiFuelT, uiO2d); break;
        // na cabine: ↑ = pró-grade, ↓ = retrógrada (assume o controle)
        // com o SAS ligado o nariz (e a vista) viram junto p/ a direção pedida
        case VK_UP:
            if (st.cockpit && !st.helmet) { takeControl(); forceBurn("pro"); if (st.sas) st.sasMode = "pro"; }
            break;
        case VK_DOWN:
            if (st.cockpit && !st.helmet) { takeControl(); forceBurn("retro"); if (st.sas) st.sasMode = "retro"; }
            break;
        }
    }
    if (vk == VK_SPACE && !down && g_spaceHold) {
        g_spaceHold = false;
        st.throttle = 0;
        if (!st.ap) st.thrCmd = 0;
    }
    g_key[vk] = down;
}

// SAS — mantém a atitude automaticamente no modo escolhido (updateVisuals do JS)
static void sasUpdate() {
    if (!st.sas || st.phase == "pre") return;
    const Vec3 sr = relTo_r(st.primaryId), sv = relTo_v(st.primaryId);
    if (st.sasMode == "pro") st.freeDir = (sv.lenSq() > 1 ? sv : sr).normed();
    else if (st.sasMode == "retro") st.freeDir = (sv.lenSq() > 1 ? sv : sr).normed().negate();
    else if (st.sasMode == "radin") st.freeDir = sr.normed().negate();
    else if (st.sasMode == "radout") st.freeDir = sr.normed();
    else if (st.sasMode == "tgt" && st.targetId >= 0) st.freeDir = (BP[st.targetId] - st.pos).normed();
    // 'hold': freeDir fica travada na direção capturada
}

// input contínuo por frame (como keysHeld do JS)
static void pollInput(double dt) {
    if (g_key[VK_SHIFT]) st.throttle = std::min(1.0, st.throttle + dt * 0.5);
    if (g_key[VK_CONTROL]) st.throttle = std::max(0.0, st.throttle - dt * 0.5);
    if (!st.ap) st.thrCmd = st.throttle;

    const int rH = (g_key[VK_RIGHT] ? 1 : 0) - (g_key[VK_LEFT] ? 1 : 0);
    const int rV = (g_key[VK_UP] ? 1 : 0) - (g_key[VK_DOWN] ? 1 : 0);
    if (st.helmet && st.eva) {
        // no capacete, setas = olhar livre
        st.evaYaw -= rH * 2.2 * dt;
        st.evaPitch = std::max(-1.55, std::min(1.55, st.evaPitch + rV * 2.2 * dt));
    } else if (rH) {
        // giro livre — na cabine com SAS off vira free burn; com SAS vira hold
        // na cabine, girar = assumir o controle em modo livre a partir de onde
        // a vista está — o empuxo passa a seguir o nariz que você está virando
        if (st.cockpit && st.burnMode != "free") {
            takeControl();
            float cd[3]; gfxCamDir(cd);
            st.freeDir.set(cd[0], 0, cd[2]).norm();
            forceBurn("free");
        }
        if (rH && st.sas && st.sasMode != "hold") st.sasMode = "hold";
        if (st.sas || st.burnMode == "free") {
            const double a = rH * 2.4 * dt;
            const double c = cos(a), s = sin(a);
            const double nx = st.freeDir.x * c - st.freeDir.z * s;
            const double nz = st.freeDir.x * s + st.freeDir.z * c;
            st.freeDir.set(nx, 0, nz).norm();
        }
    }
}

// ---------- música (Media Foundation/MFPlay — playlist como no JS: intro + 01–05) ----------
// MCI não toca MP3 no Windows moderno (erro 277); MFPlay usa o decodificador
// nativo do sistema. Os eventos chegam pelo message pump do loop principal.
static const char* MUS[] = { "intro", "01", "02", "03", "04", "05" };
static const int MUS_N = 6;
static int g_mus = -1, g_musVol = 60;
static bool g_musPaused = false, g_musEnded = false;
static IMFPMediaPlayer* g_mfp = nullptr;

class MusCB : public IMFPMediaPlayerCallback {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** pp) {
        if (iid == IID_IUnknown) { *pp = this; return S_OK; }
        *pp = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() { return 1; }
    ULONG STDMETHODCALLTYPE Release() { return 1; }
    void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER* e) {
        if (e->eEventType == MFP_EVENT_TYPE_PLAYBACK_ENDED) g_musEnded = true;
    }
};
static MusCB g_musCB;

static void musStop() {
    if (g_mfp) { g_mfp->Stop(); g_mfp->Shutdown(); g_mfp->Release(); g_mfp = nullptr; }
}
static void musOpen(int i) {
    g_mus = ((i % MUS_N) + MUS_N) % MUS_N;
    g_musPaused = false; g_musEnded = false;
    musStop();
    char rel[160];
    snprintf(rel, sizeof rel, "assets\\music\\%s.mp3", MUS[g_mus]);
    if (GetFileAttributesA(rel) == INVALID_FILE_ATTRIBUTES) { g_mus = -2; return; }
    wchar_t wp[320];
    MultiByteToWideChar(CP_UTF8, 0, rel, -1, wp, 320);
    if (FAILED(MFPCreateMediaPlayer(wp, TRUE, 0, &g_musCB, nullptr, &g_mfp))) { g_mus = -2; return; }
    g_mfp->SetVolume(g_musVol / 100.0f);
}
static void musNext() { musOpen(g_mus < 0 ? 0 : g_mus + 1); }
static void musTick(double) {
    if (g_mus == -2) return;              // sem música disponível
    if (g_mus < 0) { musNext(); return; }
    if (g_musEnded) musNext();
}
// controles da pílula de música (widget #music do JS) — usados pelo ui.cpp
const char* musTrackName() { return g_mus >= 0 ? MUS[g_mus] : "--"; }
bool musIsPlaying() { return g_mfp && !g_musPaused; }
int musGetVol() { return g_musVol; }
void musSetVol(int v) {
    g_musVol = v < 0 ? 0 : v > 100 ? 100 : v;
    if (g_mfp) g_mfp->SetVolume(g_musVol / 100.0f);
}
void musSkip(int dir) { if (g_mus != -2) musOpen((g_mus < 0 ? 0 : g_mus) + dir); }
void musToggle() {
    if (!g_mfp) return;
    if (g_musPaused) { g_mfp->Play(); g_musPaused = false; }
    else { g_mfp->Pause(); g_musPaused = true; }
}

// ---------- janela ----------
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_SIZE:
        g_w = LOWORD(lp); g_h = HIWORD(lp);
        gfxResize(g_w, g_h); uiResize(g_w, g_h);
        return 0;
    case WM_KEYDOWN: if (!(lp & 0x40000000)) onKey((int)wp, true); return 0;
    case WM_KEYUP: onKey((int)wp, false); return 0;
    case WM_SYSKEYDOWN: onKey((int)wp, true); return 0;
    case WM_SYSKEYUP: onKey((int)wp, false); return 0;
    case WM_ACTIVATEAPP:
        // borderless topmost: sai de cima quando perde o foco (alt-tab funciona)
        if (g_fs) SetWindowPos(g_hwnd, wp ? HWND_TOPMOST : HWND_NOTOPMOST,
            0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;
    case WM_LBUTTONDOWN:
        g_dx0 = g_mx = GET_X_LPARAM(lp); g_dy0 = g_my = GET_Y_LPARAM(lp);
        // slider (acelerador) captura o arraste; senão o arraste gira a câmera
        g_uiDrag = uiMouseDown((float)g_mx, (float)g_my);
        g_drag = !g_uiDrag;
        SetCapture(hwnd); return 0;
    case WM_LBUTTONUP: {
        g_drag = false; g_uiDrag = false; ReleaseCapture();
        uiMouseUp();
        const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        // clique = mousedown + mouseup com pouco deslocamento — mesmo quando o
        // mousedown foi capturado pela UI (painel DOBRA engole o arraste p/ a
        // câmera, mas os botões dele precisam receber o clique)
        if (abs(x - g_dx0) < 6 && abs(y - g_dy0) < 6) uiClick((float)x, (float)y);
        return 0;
    }
    case WM_MOUSEMOVE:
        uiMouse((float)GET_X_LPARAM(lp), (float)GET_Y_LPARAM(lp));
        if (g_drag && !uiSplash && !uiPause) {
            const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            if (st.helmet && st.eva) {
                st.evaYaw -= (x - g_mx) * 0.005;
                st.evaPitch = std::max(-1.55, std::min(1.55, st.evaPitch - (y - g_my) * 0.005));
            } else {
                // mesmo sentido do JS: arrastar p/ direita gira a vista,
                // arrastar p/ baixo eleva a câmera (phi diminui)
                camYaw -= (x - g_mx) * 0.006;
                camPitch += (y - g_my) * 0.006;
            }
            g_mx = x; g_my = y;
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (uiSplash || uiPause) return 0;
        if (uiWheel(GET_WHEEL_DELTA_WPARAM(wp))) return 0;   // scroll da lista de destinos
        st.autoCam = false;                    // como no JS — usuário assume o zoom
        camDist *= (GET_WHEEL_DELTA_WPARAM(wp) > 0) ? 0.85 : 1.18;
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}


// ---------- telemetria (título) ----------
static std::string g_toast;
static void updateTitle() {
    const Body& prim = BODIES[st.primaryId];
    const Vec3& r = relTo_r(st.primaryId);
    const Vec3& v = relTo_v(st.primaryId);
    char buf[512];
    const double alt = (r.len() - prim.r) / 1e3;
    const int d = (int)(st.met / 86400);
    const int hh = ((int)st.met / 3600) % 24, mm = ((int)st.met / 60) % 60;
    std::snprintf(buf, sizeof buf,
        "ProjetoSpace [C++/D3D11] | %s | %s | T+%dd %02d:%02d | alt %.1f km | v %.2f km/s | warp x%d | %s",
        st.phase.c_str(), prim.nome, d, hh, mm, alt, v.len() / 1e3, (int)st.warp, g_toast.c_str());
    SetWindowTextA(g_hwnd, buf);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nShow) {
    // sem DPI awareness o Windows bitmap-escala a janela em telas >100% —
    // os cliques do mouse caem desalinhados do que está desenhado
    SetProcessDPIAware();
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof wc;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "ProjetoSpaceDX";
    RegisterClassEx(&wc);

    g_w = GetSystemMetrics(SM_CXSCREEN); g_h = GetSystemMetrics(SM_CYSCREEN);
    g_hwnd = CreateWindowEx(WS_EX_TOPMOST, wc.lpszClassName, "ProjetoSpace",
        WS_POPUP, 0, 0, g_w, g_h,
        nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) return 1;
    ShowWindow(g_hwnd, nShow);

    if (!gfxInit(g_hwnd, g_w, g_h)) { MessageBoxA(g_hwnd, "Falha ao iniciar Direct3D 11", "Erro", MB_ICONERROR); return 1; }
    if (!uiInit(gfxDev(), gfxSwap())) { MessageBoxA(g_hwnd, "Falha ao iniciar Direct2D", "Erro", MB_ICONERROR); return 1; }

    onToast = [](const std::string& m, const char*) { g_toast = m; uiToast(m); };

    // boot como no JS: nave na plataforma, fase 'pre' (menu escolhe o destino)
    ephem(0);
    st.pos.copy(BP[3]).add(Vec3(BODIES[3].r + 10, 0, 0));
    st.vel.copy(BV[3]);
    st.destSel = bodyIdx("moon");
    st.targetId = st.destSel;
    st.ap = true;
    camDist = 200;
    const double yaw0 = camYaw, pitch0 = camPitch;
    if (getenv("SPACE_AUTOSHOT") || getenv("SPACE_FLYTEST") || getenv("SPACE_BODYSHOT") || getenv("SPACE_WARPSHOT") || getenv("SPACE_MENUSHOT")) uiSplash = false;   // debug vai direto ao jogo

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    double trajAcc = 0, simAcc = 0;
    const double SIM_DT = 1.0 / 60;

    MSG msg = {};
    while (msg.message != WM_QUIT) {
        bool quit = false;
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { quit = true; break; }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (quit) break;
        QueryPerformanceCounter(&now);
        double dt = (double)(now.QuadPart - prev.QuadPart) / freq.QuadPart;
        prev = now;
        if (dt > 0.1) dt = 0.1;

        // abertura: só o céu ao fundo, girando devagar; ao iniciar → tela cheia
        if (uiSplash) { gfxSkyOnly = true; camYaw += dt * 0.012; }
        else if (gfxSkyOnly) { gfxSkyOnly = false; camYaw = yaw0; camPitch = pitch0; }
        if (uiStartReq) { uiStartReq = false; if (!g_fs) toggleFullscreen(); }
        uiFullscreen = g_fs;

        if (uiQuitReq) break;
        uiDt = dt;
        if (!uiSplash && !uiPause) {
            pollInput(dt);
            // passo fixo de 1/60 s — a guiagem do JS (sonda de janela, trechos
            // de costa) depende do tamanho do quadro: num monitor de 144 Hz o
            // quadro simulava menos que um trecho e a sonda da janela de
            // transferência nunca rodava em warps médios. Assim o piloto
            // automático se comporta igual em qualquer taxa de atualização
            simAcc += dt;
            int nStep = 0;
            while (simAcc >= SIM_DT && nStep < 6) { simStep(SIM_DT); simAcc -= SIM_DT; nStep++; }
            if (simAcc > SIM_DT) simAcc = 0;          // travou um quadro longo: não acumula atraso
            // AGUARDANDO JANELA: a espera pela janela de Hohmann pode levar
            // dias de sim (Lua ~10 d; Marte ~26 meses). Sem auto-warp o jogo
            // ficava meses/minutos reais parado — só saía se o jogador
            // subisse a ×1k na mão. Enquanto espera, sobe ao maior
            // multiplicador liberado no F3; ao sair da fase, restaura o warp
            // que o jogador tinha escolhido
            {
                static int g_waitWarp = -1;
                if (st.phase == "tWait") {
                    if (g_waitWarp < 0) g_waitWarp = st.warpIdx;
                    int i = N_WARPS - 1; while (i > 0 && !admTwOk(i)) i--;
                    // espera local (Lua, etc.): o warp FREIA conforme o T-0 da
                    // janela — ela sempre chega em ~5 s reais de tela, sem o
                    // salto de "mal entrou em órbita e já está a caminho".
                    // Espera heliocêntrica (dias/meses) mantém o boost máximo
                    if (st.primaryId != 0) {
                        bool wok; const double wt = windowTime(wok);
                        if (wok && wt > 0) { while (i > 0 && wt / (double)WARPS[i] < 5.0) i--; }
                        else i = std::min(i, 4);
                        if (i < 2) i = 2;               // piso ×50 — a sonda pode
                        while (i > 0 && !admTwOk(i)) i--;// atrasar além do T-0
                    }
                    if (st.warpIdx != i) setWarpIdx(i);
                } else if (g_waitWarp >= 0) {
                    // a queima de saída também fica assistível (≤×100); o warp
                    // escolhido pelo jogador só volta no cruzeiro
                    if (st.phase == "tBurn") { if (st.warpIdx > 3) setWarpIdx(3); }
                    else {
                        if (st.warpIdx != g_waitWarp) setWarpIdx(g_waitWarp);
                        g_waitWarp = -1;
                    }
                }
            }
            sasUpdate();
            // previsão de trajetória na cadência do JS (espaça conforme o warp)
            trajAcc -= dt;
            if (trajAcc <= 0 && st.phase != "pre" && st.warpV < 0.5) {
                updateTraj();
                trajAcc = st.warp > 5000 ? 2.0 : (st.warp > 100 ? 1.0 : 0.5);
            }
        } else if (uiSplash) simStep(dt);             // abertura: só o relógio dos planetas
        updateTitle();
        gfxFrame(uiPause ? 0 : dt);
        uiDraw();
        gfxPresent();
        musTick(dt);

        dbgTick(dt);
    }
    musStop();
    uiShutdown();
    gfxShutdown();
    return 0;
}
