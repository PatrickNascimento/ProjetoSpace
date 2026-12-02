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

static void onKey(int vk, bool down) {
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

// ---------- validação do voo manual (SPACE_FLYTEST + SPACE_FLYMANUAL) ----------
// roda no loop real: AP leva à órbita; depois, com o piloto DESLIGADO, queima
// em cada direção pelos mesmos caminhos do jogador (teclas/botões) e mede o Δv
template <class F> static void flyManual(FILE*& ff, double realT, F status) {
    static int stage = 0; static double t0 = 0; static Vec3 v0; static Vec3 r0;
    static int okN = 0, badN = 0;
    auto rel = [&](Vec3& r, Vec3& v) { r = relTo_r(st.primaryId); v = relTo_v(st.primaryId); };
    auto begin = [&](const char* what) {
        rel(r0, v0); t0 = realT;
        fprintf(ff, "  [manual] %s\n", what); fflush(ff);
    };
    auto check = [&](const char* name, double got, bool ok) {
        fprintf(ff, "  [manual] %-34s %+9.2f m/s  %s\n", name, got, ok ? "OK" : "FALHOU");
        fflush(ff); (ok ? okN : badN)++;
    };
    auto act = [&](const char* n) {
        if (!uiTestAct(n)) { fprintf(ff, "  [manual] BOTAO AUSENTE NA TELA: %s\n", n); fflush(ff); badN++; }
    };
    Vec3 r, v; rel(r, v);
    const double el = realT - t0;
    switch (stage) {
    case 0:   // AP até a órbita
        if (st.warpIdx != 3) setWarpIdx(3);
        if (st.phase == "orbit" || st.phase == "tWait") {
            setWarpIdx(0);
            onKey('P', true); onKey('P', false);                 // piloto automático OFF
            onKey('X', true); onKey('X', false);                 // corta/zera tudo → fase 'orbit' manual
            fprintf(ff, "  [manual] em órbita, ap=%d phase=%s burnMode=%s\n", (int)st.ap, st.phase.c_str(), st.burnMode.c_str());
            stage = 1; t0 = realT;
        }
        break;
    case 1:   // PRÓ-GRADE via botão + acelerador 100% (Z)
        if (el > 0.5) { act("pro"); onKey('Z', true); onKey('Z', false); begin("PRÓ-GRADE 100% por 2 s"); stage = 2; }
        break;
    case 2:
        if (el > 1.0 && el < 1.1) gfxScreenshot("shot_manual_burn.png");
        if (el > 2) { check("pró-grade: Δ|v|", v.len() - v0.len(), v.len() - v0.len() > 5); onKey('X', true); onKey('X', false); stage = 3; t0 = realT; }
        break;
    case 3:   // RETRÓGRADO
        if (el > 0.5) { act("retro"); onKey('Z', true); onKey('Z', false); begin("RETRÓGRADO 100% por 2 s"); stage = 4; }
        break;
    case 4:
        if (el > 2) { check("retrógrado: Δ|v|", v.len() - v0.len(), v.len() - v0.len() < -5); onKey('X', true); onKey('X', false); stage = 5; t0 = realT; }
        break;
    case 5:   // RADIAL ↑ (para fora)
        if (el > 0.5) { act("radOut"); onKey('Z', true); onKey('Z', false); begin("RADIAL ↑ 100% por 2 s"); stage = 6; }
        break;
    case 6:
        if (el > 2) {
            const double vr0 = v0.dot(r0.normed()), vr1 = v.dot(r.normed());
            check("radial ↑: Δv radial", vr1 - vr0, vr1 - vr0 > 5);
            onKey('X', true); onKey('X', false); stage = 7; t0 = realT;
        }
        break;
    case 7:   // RADIAL ↓ (para dentro)
        if (el > 0.5) { act("radIn"); onKey('Z', true); onKey('Z', false); begin("RADIAL ↓ 100% por 2 s"); stage = 8; }
        break;
    case 8:
        if (el > 2) {
            const double vr0 = v0.dot(r0.normed()), vr1 = v.dot(r.normed());
            check("radial ↓: Δv radial", vr1 - vr0, vr1 - vr0 < -5);
            onKey('X', true); onKey('X', false); stage = 9; t0 = realT;
        }
        break;
    case 9:   // LIVRE: gira 1 s com a seta e queima — o empuxo segue o nariz
        if (el > 0.5) { act("free"); onKey(VK_RIGHT, true); begin("LIVRE: girando → por 0,6 s"); stage = 10; }
        break;
    case 10:
        if (el > 0.6) { onKey(VK_RIGHT, false); onKey('Z', true); onKey('Z', false); begin("LIVRE: queima 100% por 2 s"); stage = 11; }
        break;
    case 11:
        if (el > 2) {
            // Δv do motor = Δv total − queda livre (g·t na direção −r̂)
            const double g0 = BODIES[st.primaryId].mu / r0.lenSq();
            Vec3 dv = v - v0; dv.addScaled(r0.normed(), g0 * el);
            const double dvm = dv.len();
            const double cosA = dvm > 0 ? dv.normed().dot(st.freeDir) : 0;
            check("livre: |Δv|", dvm, dvm > 5);
            check("livre: alinhamento Δv·nariz (×100)", cosA * 100, cosA > 0.5);
            const double ang = std::acos(std::max(-1.0, std::min(1.0, st.freeDir.dot(v0.normed())))) * 57.3;
            check("livre: nariz girou (graus do pró-grade)", ang, ang > 20);
            onKey('X', true); onKey('X', false); stage = 12; t0 = realT;
        }
        break;
    case 12:  // cabine: ↓ = retrógrado, ESPAÇO segurado = 30%
        if (el > 0.5) {
            onKey('V', true); onKey('V', false);
            onKey(VK_DOWN, true); onKey(VK_DOWN, false);
            onKey(VK_SPACE, true); begin("CABINE: ↓ retrógrado + ESPAÇO segurado 2 s"); stage = 13;
            fprintf(ff, "  [manual] cabine após ↓: burnMode=%s sasMode=%s\n", st.burnMode.c_str(), st.sasMode.c_str());
        }
        break;
    case 13:
        if (el > 1.0 && el < 1.1) gfxScreenshot("shot_cockpit_burn.png");
        if (el > 2) {
            fprintf(ff, "  [manual] cabine: burnMode=%s thr=%.2f ap=%d\n", st.burnMode.c_str(), st.thrCmd, (int)st.ap);
            onKey(VK_SPACE, false);
            check("cabine ↓+espaço: Δ|v|", v.len() - v0.len(), v.len() - v0.len() < -1);
            stage = 14; t0 = realT;
        }
        break;
    case 14:  // soltar o espaço corta o motor
        if (el > 0.4) {
            check("soltar ESPAÇO: empuxo (×100)", st.thrCmd * 100, st.thrCmd == 0);
            onKey(VK_UP, true); onKey(VK_UP, false);
            onKey(VK_SPACE, true); begin("CABINE: ↑ pró-grade + ESPAÇO 2 s"); stage = 15;
        }
        break;
    case 15:
        if (el > 2) {
            onKey(VK_SPACE, false);
            check("cabine ↑+espaço: Δ|v|", v.len() - v0.len(), v.len() - v0.len() > 1);
            // girar na cabine → modo livre a partir da vista; impulso segue o nariz
            onKey(VK_LEFT, true); stage = 151; t0 = realT;
        }
        break;
    case 151:
        if (el > 0.5) {
            onKey(VK_LEFT, false);
            fprintf(ff, "  [manual] cabine após ←: burnMode=%s sasMode=%s\n", st.burnMode.c_str(), st.sasMode.c_str());
            check("cabine ←: modo livre (1=sim)", st.burnMode == "free" ? 1 : 0, st.burnMode == "free");
            onKey(VK_SPACE, true); begin("CABINE: girou ← + ESPAÇO 1,5 s"); stage = 152;
        }
        break;
    case 152:
        if (el > 0.8 && el < 0.9) gfxScreenshot("shot_cockpit_free.png");
        if (el > 1.5) {
            onKey(VK_SPACE, false);
            const double g0 = BODIES[st.primaryId].mu / r0.lenSq();
            Vec3 dv = v - v0; dv.addScaled(r0.normed(), g0 * el);
            const double cosA = dv.len() > 0 ? dv.normed().dot(st.freeDir) : 0;
            check("cabine livre: Δv·nariz (×100)", cosA * 100, cosA > 0.9);
            onKey('V', true); onKey('V', false);
            st.sas = true;
            stage = 155; t0 = realT;
        }
        break;
    case 155: // SAS: cada modo aponta o nariz para onde deve (botões já redesenhados)
        if (el > 0.3) { act("sas:retro"); stage = 16; t0 = realT; }
        break;
    case 16:
        if (el > 0.3) {
            check("SAS RETRO: nariz·v̂ (×100)", st.freeDir.dot(v.normed()) * 100, st.freeDir.dot(v.normed()) < -0.99);
            act("sas:radout"); stage = 17; t0 = realT;
        }
        break;
    case 17:
        if (el > 0.3) {
            check("SAS R.OUT: nariz·r̂ (×100)", st.freeDir.dot(r.normed()) * 100, st.freeDir.dot(r.normed()) > 0.99);
            act("sas:tgt"); stage = 18; t0 = realT;
        }
        break;
    case 18:
        if (el > 0.3) {
            const Vec3 to = (BP[st.targetId] - st.pos).normed();
            check("SAS ALVO: nariz·alvo (×100)", st.freeDir.dot(to) * 100, st.freeDir.dot(to) > 0.99);
            // ESC abre o menu e pausa; ESC de novo volta
            const double c0 = st.clock;
            onKey(VK_ESCAPE, true); onKey(VK_ESCAPE, false);
            check("ESC abre o menu (1=aberto)", uiPause ? 1 : 0, uiPause);
            v0.set(c0, 0, 0); stage = 19; t0 = realT;
        }
        break;
    case 19:
        if (el > 0.5 && el < 0.6) gfxScreenshot("shot_pause.png");
        if (el > 1) {
            check("pausa: relógio parado (Δclock)", st.clock - v0.x, st.clock == v0.x);
            onKey(VK_ESCAPE, true); onKey(VK_ESCAPE, false);
            check("ESC fecha o menu (0=fechado)", uiPause ? 1 : 0, !uiPause);
            stage = 20; t0 = realT;
        }
        break;
    case 20:
        if (el > 0.5) {
            fprintf(ff, "MANUAL: %d OK, %d FALHOU\n", okN, badN);
            status(badN ? "FALHOU" : "OK");
            fclose(ff); ff = nullptr;
            PostQuitMessage(0);
        }
        break;
    }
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

        // debug visual: SPACE_AUTOSHOT grava PNGs com zooms variados
        static int frameNo = 0, shotIdx = 0;
        static const bool autoshot = getenv("SPACE_AUTOSHOT") != nullptr;
        if (autoshot) {
            frameNo++;
            static const double DZ[] = { 200, 5, 0.5, 2000, 20000000, 0.5 };
            static const int AT[] = { 60, 120, 180, 240, 300, 330 };
            if (shotIdx < 6 && frameNo == AT[shotIdx]) {
                camDist = DZ[shotIdx];
                char p[64]; snprintf(p, sizeof p, "shot_auto_%d.png", shotIdx);
                frameNo++; gfxFrame(dt); uiDraw();
                gfxScreenshot(p);
                shotIdx++;
            }
        }
        // debug visual: SPACE_BODYSHOT=<corpo> foca um corpo e captura um PNG
        static const char* bodyShot = getenv("SPACE_BODYSHOT");
        if (bodyShot) {
            static int fn2 = 0;
            fn2++;
            if (fn2 == 2) {
                char nm[64], extra[16] = ""; double dd = 400;
                sscanf(bodyShot, "%63[^,],%lf,%15s", nm, &dd, extra);
                camFocus = bodyIdx(nm); st.autoCam = false; camDist = dd; camPitch = 0.3; camYaw = 2.4;
                if (!strcmp(extra, "cp")) st.cockpit = true;
                if (strstr(bodyShot, "esc")) uiPause = true;
                if (strstr(bodyShot, "norb")) gfxShowOrbits = false;
            }
            if (fn2 == 150) { gfxScreenshot("shot_body.png"); PostQuitMessage(0); }
        }
        // debug visual: SPACE_WARPSHOT=<dest>[,v=N][,eng] — painel de dobra (+bolha)
        if (getenv("SPACE_WARPSHOT")) {
            static int fn4 = 0; fn4++;
            if (fn4 == 2) {
                const char* ws = getenv("SPACE_WARPSHOT");
                st.warpDestId = atoi(ws);
                st.selIsWarp = WARP_DESTS[st.warpDestId].bodyId < 0;
                const char* vv = strstr(ws, "v=");
                if (vv) st.warpVTarget = atof(vv + 2);
                const char* dc = strstr(ws, "d=");
                if (dc) camDist = atof(dc + 2);
                if (strstr(ws, "cp")) st.cockpit = true;
                st.phase = "cruise";                  // o engate exige voo
                if (strstr(ws, "orb")) {              // nave em órbita baixa da Terra
                    const Body& e = BODIES[3];
                    ephem(st.clock);
                    st.pos.copy(BP[3]).addScaled(Vec3(1, 0, 0), e.r + 300e3);
                    st.vel.copy(BV[3]).add(Vec3(0, 0, sqrt(e.mu / (e.r + 300e3))));
                    st.primaryId = 3; st.ap = false; st.sas = false;
                }
                uiWarp = true;
                if (strstr(ws, "eng")) {
                    st.warpOn = true;
                    st.warpV = st.warpVTarget * 0.85; // bypass da rampa p/ a captura
                    st.warpDist0 = warpRemainingM();
                }
                if (strstr(ws, "ramp")) {            // engata SEM bypass — a rampa
                    st.warpOn = true;                // real é onde o XP congelava
                    st.warpDist0 = warpRemainingM();
                }
                if (strstr(ws, "thr")) {             // motor a 50% prograde — p/
                    st.throttle = 0.5;               // testar empuxo perto do farol
                    st.burnMode = "pro";
                }
                if (strstr(ws, "reentry")) {         // reentrada terrestre ~90 km
                    const Body& e = BODIES[3];       // a velocidade orbital —
                    ephem(st.clock);                 // p/ ver o aquec. aerodinâmico
                    st.pos.copy(BP[3]).addScaled(Vec3(1, 0, 0), e.r + 90e3);
                    st.vel.copy(BV[3]).add(Vec3(0, 0, std::sqrt(e.mu / (e.r + 90e3)) * 0.97));
                    st.primaryId = 3; st.ap = false; st.phase = "cruise";
                }
                if (strstr(ws, "free")) {             // destino livre — a dobra
                    st.freeNav = true;                // segue o rumo da nave
                    st.selIsWarp = false; st.destSel = -1;
                    st.targetId = st.primaryId;
                    if (st.vel.lenSq() > 1) st.warpDir.copy(st.vel).norm();
                }
                if (strstr(ws, "fast")) setWarpIdx(10);   // ×500k p/ testar chegada
                {   const char* wv = strstr(ws, "w=");    // w=N — índice de warp p/ o teste
                    if (wv) setWarpIdx(atoi(wv + 2)); }
                const char* tp = strstr(ws, "tp=");
                if (tp) {                                 // teleporta p/ órbita do farol a <m>
                    const WarpDest& wd2 = WARP_DESTS[st.warpDestId];
                    const Vec3 bp = warpDestPosI(st.warpDestId);
                    const double rr = atof(tp + 3);
                    st.pos.copy(bp).addScaled(Vec3(1, 0, 0), rr);
                    st.pos.y = rr * 0.35;                 // fora do plano do disco p/ a captura
                    st.vel = Vec3(0, 0, -std::sqrt(wd2.mu / st.pos.dist(bp)));
                    st.primaryId = 0; st.primBcn = st.warpDestId;
                    st.phase = "orbit";
                }
            }
            if (strstr(getenv("SPACE_WARPSHOT"), "dbg") && fn4 % 30 == 0) {
                fprintf(stderr, "f%d ph=%s ap=%d thrCmd=%.2f throttle=%.2f fuel=%.0f warpV=%.3f wantAlign=%d tgt=%d primBcn=%d\n",
                    fn4, st.phase.c_str(), (int)st.ap, st.thrCmd, st.throttle, st.fuel,
                    st.warpV, (int)st.wantAlign, st.targetId, st.primBcn);
            }
            if (strstr(getenv("SPACE_WARPSHOT"), "esc") && fn4 == 40) uiPause = true;
            if (strstr(getenv("SPACE_WARPSHOT"), "info") && fn4 == 45) uiSetCpInfo(true);
            if (strstr(getenv("SPACE_WARPSHOT"), "nopan") && fn4 == 100) uiWarp = false;
            {   // clk=x,y — clique sintético p/ testar botões do painel
                const char* cl = strstr(getenv("SPACE_WARPSHOT"), "clk=");
                if (cl && fn4 == 60) {
                    float cx2 = 0, cy2 = 0;
                    if (sscanf(cl + 4, "%f,%f", &cx2, &cy2) == 2) uiClick(cx2, cy2);
                }
            }
            if (fn4 == 180) { gfxScreenshot("shot_warp.png"); PostQuitMessage(0); }
        }
        // debug visual: SPACE_MENUSHOT=<selIdx> — captura a página inicial
        // (menu pré-lançamento); selIdx <0 seleciona um farol de dobra
        if (getenv("SPACE_MENUSHOT")) {
            static int fn5 = 0; fn5++;
            if (fn5 == 2) {
                const int si = atoi(getenv("SPACE_MENUSHOT"));
                if (si < 0) { st.warpDestId = -si; st.selIsWarp = WARP_DESTS[st.warpDestId].bodyId < 0; st.destSel = -1; }
                if (strstr(getenv("SPACE_MENUSHOT"), "adm")) uiToggleAdmin();
                if (strstr(getenv("SPACE_MENUSHOT"), "combo")) uiSetComboDbg(1);
                if (strstr(getenv("SPACE_MENUSHOT"), "scroll")) uiScrollDest(1e6f);
                if (strstr(getenv("SPACE_MENUSHOT"), "mis")) uiToggleMissions();
                if (strstr(getenv("SPACE_MENUSHOT"), "fx")) uiAchTest();
                if (si > 0) { st.destSel = si; st.targetId = si; st.selIsWarp = false;
                    for (int k = 0; k < N_WARP_DESTS; k++) if (WARP_DESTS[k].bodyId == si) st.warpDestId = k; }
            }
            if (strstr(getenv("SPACE_MENUSHOT"), "rst")) {
                if (fn5 == 10) { st.clock = 5e7; ephem(st.clock); }  // simula fim de missão
                if (fn5 == 30) simReset();                          // REINICIAR
            }
            if (fn5 == 6 && strstr(getenv("SPACE_MENUSHOT"), "dump")) uiDumpBtns();
            if (fn5 == 6) {   // clk=x,y — após o painel F3 já ter registrado os botões
                const char* cl = strstr(getenv("SPACE_MENUSHOT"), "clk=");
                float cx2, cy2;
                if (cl && sscanf(cl + 4, "%f,%f", &cx2, &cy2) == 2) uiClick(cx2, cy2);
            }
            if (fn5 == 140) { gfxScreenshot("shot_menu.png"); PostQuitMessage(0); }
        }
        // debug visual: SPACE_ESC abre o menu do ESC sobre a abertura e captura
        if (getenv("SPACE_ESC")) {
            static int fn3 = 0; fn3++;
            if (fn3 == 200) uiPause = true;
            if (fn3 == 260) { gfxScreenshot("shot_esc.png"); PostQuitMessage(0); }
        }
        // validação: SPACE_FLYTEST=<destino> voa a missão inteira no loop real
        // (render + UI + input) com o piloto automático e registra em flytest.txt
        static const char* fly = getenv("SPACE_FLYTEST");
        if (fly) {
            static int fn = 0; static FILE* ff = nullptr; static double realT = 0;
            static int wantWarp = 10; static double tmax = 240;
            auto status = [&](const char* tag) {
                const Vec3 r = relTo_r(st.primaryId), v = relTo_v(st.primaryId);
                const Body& p = BODIES[st.primaryId];
                const Orb el = orbElems(r, v, p.mu);
                bool wok = false; double wt = -1; PM pm;
                if (st.phase == "tWait") { wt = windowTime(wok); pm = predictCoast(st.targetId, 0, 0); }
                fprintf(ff, "%s real=%.0fs clock=%.0f met=%.2fd ph=%s prim=%s alt=%.0fkm v=%.0f e=%.4f rp=%.0f ra=%.0f tgt=%s dTgt=%.0fkm thr=%.2f fuel=%.0f warp=%g ap=%d wt=%.1fd pN=%d pB=%.0fkm cdv=%.1f cwhy=%d pm=%.0fkm@%.1fd\n",
                    tag, realT, st.clock, st.met / 86400, st.phase.c_str(), p.id, (r.len() - p.r) / 1e3, v.len(), el.e,
                    el.bound ? (el.rp - p.r) / 1e3 : -1, el.bound ? (el.ra - p.r) / 1e3 : -1,
                    BODIES[st.targetId].id, (st.pos.dist(BP[st.targetId]) - BODIES[st.targetId].r) / 1e3,
                    st.thrCmd, st.fuel, st.warp, (int)st.ap, wt / 86400, st._probeN,
                    st._probeBest > 1e290 ? -1 : st._probeBest / 1e3, st._cruiseDvMag, st._cruiseWhy,
                    pm.d > 1e290 ? -1 : pm.d / 1e3, pm.t / 86400);
                fflush(ff);
            };
            if (fn == 0) {
                ff = fopen("flytest.txt", "w");
                if (getenv("SPACE_FLYWARP")) wantWarp = atoi(getenv("SPACE_FLYWARP"));
                if (getenv("SPACE_FLYMAX")) tmax = atof(getenv("SPACE_FLYMAX"));
                st.destSel = bodyIdx(fly);
                onToast = [](const std::string& m, const char*) { uiToast(m); if (ff) { fprintf(ff, "  toast: %s\n", m.c_str()); fflush(ff); } };
                onPhaseChange = [](const char* p) { if (ff) { fprintf(ff, "  phase→%s clock=%.0f\n", p, st.clock); fflush(ff); } };
                launch(uiMat, uiCrew, uiFuelT, getenv("SPACE_FLYO2") ? atoi(getenv("SPACE_FLYO2")) : uiO2d);
            }
            fn++; realT += dt;
            static const bool manual = getenv("SPACE_FLYMANUAL") != nullptr;
            if (manual) { flyManual(ff, realT, status); continue; }
            if (st.warpIdx != wantWarp && st.phase != "tWait" && st.phase != "tBurn") setWarpIdx(wantWarp);
            if (fn % 120 == 0) status("...");
            // captura ~1 s depois de cada troca de fase: a nave tem de estar na tela
            static std::string lastPh; static double shotAt = -1; static int shotN = 0;
            if (st.phase != lastPh) { lastPh = st.phase; shotAt = realT + 1.0; }
            if (shotAt > 0 && realT >= shotAt && getenv("SPACE_FLYSHOTS")) {
                shotAt = -1;
                char sp[64]; snprintf(sp, sizeof sp, "shot_ph%02d_%s.png", shotN++, st.phase.c_str());
                gfxScreenshot(sp);
            }
            const bool ok = st.primaryId == st.destSel && st.phase == "orbit";
            if (ok || st.over || realT > tmax) {
                status(ok ? "OK" : (st.over ? "FALHOU" : "TIMEOUT"));
                if (st.over) fprintf(ff, "  %s\n", st.ovMsg.c_str());
                gfxScreenshot("shot_fly.png");
                fclose(ff); ff = nullptr;
                PostQuitMessage(0);
            }
        }
        // debug visual: SPACE_SPLASHSHOT captura a abertura, inicia e captura o voo
        static const bool splashShot = getenv("SPACE_SPLASHSHOT") != nullptr;
        if (splashShot) {
            static int fn = 0;
            fn++;
            if (fn == 150) gfxScreenshot("shot_splash_a.png");
            if (fn == 330) gfxScreenshot("shot_splash_b.png");
            if (fn == 340) uiStartGame();
            if (fn == 360) gfxScreenshot("shot_splash_c.png");
            if (fn == 460) gfxScreenshot("shot_menu.png");
            if (fn == 470) launch(uiMat, uiCrew, uiFuelT, uiO2d);
            if (fn == 1400) gfxScreenshot("shot_flight.png");
            if (fn == 1405) { st.autoCam = false; camDist = 6e6; camPitch = 0.9; }
            if (fn == 1440) gfxScreenshot("shot_system.png");
            if (fn == 1445) { camDist = 6000; camPitch = 0.5; }
            if (fn == 1480) gfxScreenshot("shot_near.png");
            if (fn == 1485) uiMap = true;
            if (fn == 1500) gfxScreenshot("shot_map.png");
            if (fn == 1510) PostQuitMessage(0);
        }
    }
    musStop();
    uiShutdown();
    gfxShutdown();
    return 0;
}
