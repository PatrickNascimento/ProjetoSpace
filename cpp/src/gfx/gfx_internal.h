#pragma once
// gfx_internal.h — declarações compartilhadas entre os componentes de src/gfx/.
// O módulo render é dividido em: device (contexto D3D + buffers + estados),
// shaders (HLSL embutido), textures (WIC + mapas procedurais), gltf (loader
// de modelos .glb), mesh (geometrias), frame (câmera + render da cena) e
// gfx.cpp (orquestrador: init/resize/present).
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <functional>
#include "../sim.h"
#include "../gfx.h"

extern bool uiWarp;   // painel DOBRA aberto (ui.cpp) — mostra a linha de rota

// ---------- vértice + matrizes (header-only) ----------
struct VSIn { float x, y, z, nx, ny, nz, cr, cg, cb, u, v; };
struct Mat { float m[16]; };
inline Mat matIdent() { Mat r = {}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
inline Mat matMul(const Mat& a, const Mat& b) {
    Mat r;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) {
        r.m[i * 4 + j] = a.m[i * 4 + 0] * b.m[j] + a.m[i * 4 + 1] * b.m[4 + j]
                       + a.m[i * 4 + 2] * b.m[8 + j] + a.m[i * 4 + 3] * b.m[12 + j];
    }
    return r;
}
inline Mat matTrans(float x, float y, float z) { Mat r = matIdent(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
inline Mat matScale(float s) { Mat r = matIdent(); r.m[0] = r.m[5] = r.m[10] = s; return r; }
inline Mat matRotY(float a) { Mat r = matIdent(); r.m[0] = r.m[10] = cosf(a); r.m[2] = sinf(a); r.m[8] = -r.m[2]; return r; }
inline Mat matRotX(float a) { Mat r = matIdent(); r.m[5] = r.m[10] = cosf(a); r.m[6] = sinf(a); r.m[9] = -r.m[6]; return r; }
inline Mat matRotZ(float a) { Mat r = matIdent(); r.m[0] = r.m[5] = cosf(a); r.m[4] = sinf(a); r.m[1] = -r.m[4]; return r; }
inline Mat matBasis(float rx, float ry, float rz, float ux, float uy, float uz,
                    float fx, float fy, float fz, float tx, float ty, float tz) {
    Mat r = matIdent();
    r.m[0] = rx; r.m[1] = ry; r.m[2] = rz;
    r.m[4] = ux; r.m[5] = uy; r.m[6] = uz;
    r.m[8] = fx; r.m[9] = fy; r.m[10] = fz;
    r.m[12] = tx; r.m[13] = ty; r.m[14] = tz;
    return r;
}
inline Mat matPersp(float fov, float asp, float zn, float zf) {
    // reversed-z: perto→1, longe→0. Em escalas astronômicas o mapeamento
    // normal colapsa: z_clip=z-zn arredonda p/ z em fp32 quando zn < ulp(z),
    // todo objeto além de ~1e6 unidades cai em z_ndc=1.0 e some no depth.
    Mat r = {}; const float t = 1.f / tanf(fov / 2);
    r.m[0] = t / asp; r.m[5] = t; r.m[10] = -zn / (zf - zn); r.m[11] = 1; r.m[14] = zn * zf / (zf - zn);
    return r;
}
inline Mat matLook(float ex, float ey, float ez, float tx, float ty, float tz) {
    float fx = tx - ex, fy = ty - ey, fz = tz - ez;
    const float fl = sqrtf(fx * fx + fy * fy + fz * fz); fx /= fl; fy /= fl; fz /= fl;
    float sx = -fz, sy = 0, sz = fx;
    const float sl = sqrtf(sx * sx + sy * sy + sz * sz) + 1e-9f; sx /= sl; sy /= sl; sz /= sl;
    const float ux = sy * fz - sz * fy, uy = sz * fx - sx * fz, uz = sx * fy - sy * fx;
    Mat r = matIdent();
    r.m[0] = sx; r.m[1] = ux; r.m[2] = fx;
    r.m[4] = sy; r.m[5] = uy; r.m[6] = fy;
    r.m[8] = sz; r.m[9] = uz; r.m[10] = fz;
    r.m[12] = -(sx * ex + sy * ey + sz * ez);
    r.m[13] = -(ux * ex + uy * ey + uz * ez);
    r.m[14] = -(fx * ex + fy * ey + fz * ez);
    return r;
}
inline Mat matTranspose(const Mat& a) {
    Mat r;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i * 4 + j] = a.m[j * 4 + i];
    return r;
}

// ---------- parte de modelo glTF ----------
struct GlbPart {
    ID3D11Buffer* vb = nullptr;
    int n = 0;
    ID3D11ShaderResourceView* srv = nullptr;
    bool blend = false;          // alphaMode "BLEND" do material
};

// ---------- device.cpp ----------
extern ID3D11Device* dev;
extern ID3D11DeviceContext* ctx;
extern IDXGISwapChain* swap;
extern ID3D11RenderTargetView* rtv;
extern ID3D11DepthStencilView* dsv;
extern int W, H;
extern ID3D11Buffer* cbuf;
extern ID3D11RasterizerState* rsNoCull;
extern ID3D11DepthStencilState* dsState, * dsNoWrite;
extern ID3D11BlendState* blendA, * blendAdd;
extern ID3D11SamplerState* samp;
ID3D11Buffer* mkBuf(const void* data, int bytes, UINT bind, bool dyn = false);
void mkDepth();

// ---------- shaders.cpp ----------
extern ID3D11VertexShader* vs;
extern ID3D11PixelShader* psLit, * psFlat, * psTex, * psTexFlat, * psAtmo, * psDash, * psEarth, * psClouds, * psFlow;
extern ID3D11InputLayout* layout;
bool mkShader();

// ---------- textures.cpp ----------
extern ID3D11ShaderResourceView* srvStars;
extern ID3D11ShaderResourceView* srvBody[10];
extern ID3D11ShaderResourceView* srvGlow, * srvRing, * srvMark, * srvLights, * srvClouds, * srvBH, * srvDot, * srvBetel;
ID3D11ShaderResourceView* mkTex(const unsigned char* px, int w, int h, DXGI_FORMAT fmt);
ID3D11ShaderResourceView* mkTexRGBA(const unsigned char* px, int w, int h);
ID3D11ShaderResourceView* mkTexBGRA(const unsigned char* px, int w, int h);
ID3D11ShaderResourceView* texFromFile(const wchar_t* path, UINT maxW = 2048);
ID3D11ShaderResourceView* texFromMem(const unsigned char* data, UINT len, UINT maxW = 2048);
ID3D11ShaderResourceView* texProcedural(unsigned color, bool giant);
ID3D11ShaderResourceView* texGlow();
ID3D11ShaderResourceView* texBH();
ID3D11ShaderResourceView* texDot();
ID3D11ShaderResourceView* texMarker();
ID3D11ShaderResourceView* texRing();
ID3D11ShaderResourceView* texStars();

// ---------- gltf.cpp ----------
bool glbLoad(const char* path, std::vector<VSIn>& out);
bool glbLoadModel(const char* path, std::vector<GlbPart>& parts);

// ---------- mesh.cpp ----------
extern float g_shipTailX;
extern std::vector<GlbPart> g_sunParts;
extern ID3D11Buffer* vbufSphere;
extern ID3D11Buffer* ibufSphere; extern int nSphereIdx;
extern ID3D11Buffer* vbufOrbit[10]; extern int nOrbit;
extern ID3D11Buffer* vbufShip; extern int nShip;
extern ID3D11Buffer* vbufFlame; extern int nFlame;
extern ID3D11Buffer* vbufAstro; extern int nAstro;
extern ID3D11Buffer* vbufTerr; extern int nTerr;
extern ID3D11Buffer* vbufRing; extern int nRing;
extern ID3D11Buffer* vbufQuad; extern int nQuad;
void mkSphere();
void mkOrbits();
void mkSun();
void mkShip();
void mkFlame();
void mkAstro();
void mkTerrain();
void mkRing();
void mkQuad();

// ---------- frame.cpp (buffers dinâmicos de partículas/trilhas) ----------
constexpr int TETH_N = 20, PMAX = 900, FLOW_N = 96, STREAK_N = 56, GAL_N = 1000;
constexpr int BHD_N = 720, BHA_N = 200, SUNP_N = 420;
extern ID3D11Buffer* vbufTraj;
extern ID3D11Buffer* vbufTeth;
extern ID3D11Buffer* vbufPart;
extern ID3D11Buffer* vbufFlow;
extern ID3D11Buffer* vbufStreak;
extern ID3D11Buffer* vbufGal;
extern ID3D11Buffer* vbufBHD;
extern ID3D11Buffer* vbufSunP;
