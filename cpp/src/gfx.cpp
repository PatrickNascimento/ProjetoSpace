// gfx.cpp — render 3D Direct3D 11 (port da cena three.js do main.js)
// cena em unidades SC = 1e-5 (1 u = 100 km); física 2D no plano XZ (y = 0)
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
#include "sim.h"
#include "gfx.h"

extern bool uiWarp;   // painel DOBRA aberto (ui.cpp) — mostra a linha de rota

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")

// ---------- câmera ----------
double camYaw = 1.5, camPitch = 0.35, camDist = 200;   // vista inicial como no JS
int camFocus = -1;
bool gfxSkyOnly = false;
bool gfxShowOrbits = true;

// ---------- dispositivo ----------
static ID3D11Device* dev;
static ID3D11DeviceContext* ctx;
static IDXGISwapChain* swap;
static ID3D11RenderTargetView* rtv;
static ID3D11DepthStencilView* dsv;
static int W = 1600, H = 900;

// ---------- pipeline ----------
static ID3D11VertexShader* vs;
static ID3D11PixelShader* psLit, * psFlat, * psTex, * psTexFlat, * psAtmo, * psDash, * psEarth, * psClouds, * psFlow;
static ID3D11InputLayout* layout;
static ID3D11Buffer* cbuf;
static ID3D11Buffer* vbufSphere;
static ID3D11Buffer* ibufSphere; static int nSphereIdx;
static ID3D11ShaderResourceView* srvStars;
static ID3D11Buffer* vbufOrbit[10]; static int nOrbit;
static ID3D11Buffer* vbufTraj;
static ID3D11Buffer* vbufShip; static int nShip;
static ID3D11Buffer* vbufRing; static int nRing;
static ID3D11Buffer* vbufQuad; static int nQuad;
static ID3D11Buffer* vbufTeth;
static ID3D11Buffer* vbufPart;                              // quads de exaustão
static ID3D11Buffer* vbufFlow;                              // pontos fluindo na trajetória
static ID3D11Buffer* vbufStreak;                            // linhas de estrelas em dobra
static ID3D11Buffer* vbufGal;                               // partículas do disco da Via Láctea
static constexpr int TETH_N = 20, PMAX = 900, FLOW_N = 96, STREAK_N = 56, GAL_N = 1000;
static constexpr int BHD_N = 720, BHA_N = 200;                 // disco + arcos lensados do BH
static ID3D11Buffer* vbufBHD;                                  // partículas do disco de acreção
static float bhAnimT = 0;                                      // tempo real p/ girar o disco
static constexpr int SUNP_N = 420;                             // quads: erupções + brasas do sol
static ID3D11Buffer* vbufSunP;                                 // partículas das erupções solares
static ID3D11RasterizerState* rsNoCull;
static ID3D11DepthStencilState* dsState, * dsNoWrite;
static ID3D11BlendState* blendA, * blendAdd;
static ID3D11SamplerState* samp;
static ID3D11ShaderResourceView* srvBody[10];
static ID3D11ShaderResourceView* srvGlow, * srvRing, * srvMark, * srvLights, * srvClouds, * srvDot, * srvBH;

struct VSIn { float x, y, z, nx, ny, nz, cr, cg, cb, u, v; };

// ---------- matriz mínima ----------
struct Mat { float m[16]; };
static Mat matIdent() { Mat r = {}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
static Mat matMul(const Mat& a, const Mat& b) {
    Mat r;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) {
        r.m[i * 4 + j] = a.m[i * 4 + 0] * b.m[j] + a.m[i * 4 + 1] * b.m[4 + j]
                       + a.m[i * 4 + 2] * b.m[8 + j] + a.m[i * 4 + 3] * b.m[12 + j];
    }
    return r;
}
static Mat matTrans(float x, float y, float z) { Mat r = matIdent(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
static Mat matScale(float s) { Mat r = matIdent(); r.m[0] = r.m[5] = r.m[10] = s; return r; }
static Mat matRotY(float a) { Mat r = matIdent(); r.m[0] = r.m[10] = cosf(a); r.m[2] = sinf(a); r.m[8] = -r.m[2]; return r; }
static Mat matRotX(float a) { Mat r = matIdent(); r.m[5] = r.m[10] = cosf(a); r.m[6] = sinf(a); r.m[9] = -r.m[6]; return r; }
static Mat matRotZ(float a) { Mat r = matIdent(); r.m[0] = r.m[5] = cosf(a); r.m[4] = sinf(a); r.m[1] = -r.m[4]; return r; }
// linhas da matriz = imagens dos eixos locais (v' = x*r + y*u + z*f) + translação
static Mat matBasis(float rx, float ry, float rz, float ux, float uy, float uz,
                    float fx, float fy, float fz, float tx, float ty, float tz) {
    Mat r = matIdent();
    r.m[0] = rx; r.m[1] = ry; r.m[2] = rz;
    r.m[4] = ux; r.m[5] = uy; r.m[6] = uz;
    r.m[8] = fx; r.m[9] = fy; r.m[10] = fz;
    r.m[12] = tx; r.m[13] = ty; r.m[14] = tz;
    return r;
}
static Mat matPersp(float fov, float asp, float zn, float zf) {
    // reversed-z: perto→1, longe→0. Em escalas astronômicas o mapeamento
    // normal colapsa: z_clip=z-zn arredonda p/ z em fp32 quando zn < ulp(z),
    // todo objeto além de ~1e6 unidades cai em z_ndc=1.0 e some no depth.
    Mat r = {}; const float t = 1.f / tanf(fov / 2);
    r.m[0] = t / asp; r.m[5] = t; r.m[10] = -zn / (zf - zn); r.m[11] = 1; r.m[14] = zn * zf / (zf - zn);
    return r;
}
static Mat matLook(float ex, float ey, float ez, float tx, float ty, float tz) {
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
static Mat matTranspose(const Mat& a) {
    Mat r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i * 4 + j] = a.m[j * 4 + i];
    return r;
}

// ---------- shaders ----------
static const char* SRC =
    "cbuffer CB : register(b0) { float4x4 world; float4x4 viewProj; float3 light; float pad;"
    "  float4 tint; float3 camPos; float pad3; };\n"
    "Texture2D tex0 : register(t0); Texture2D tex1 : register(t1); SamplerState smp : register(s0);\n"
    "struct VIn { float3 p:POSITION; float3 n:NORMAL; float3 c:COLOR; float2 uv:TEXCOORD; };\n"
    "struct VOut { float4 p:SV_POSITION; float3 n:NORMAL; float3 c:COLOR; float2 uv:TEXCOORD; float3 wp:WPOS; };\n"
    "VOut vs_main(VIn i) { VOut o; float4 wp = mul(float4(i.p,1), world);"
    "  o.p = mul(wp, viewProj); o.n = mul(i.n, (float3x3)world); o.c = i.c * tint.rgb; o.uv = i.uv; o.wp = wp.xyz; return o; }\n"
    "float4 ps_main(VOut i) : SV_TARGET {"
    "  float nd = max(0, dot(normalize(i.n), normalize(-light)));"
    // ambiente ~0.30 (o JS usa AmbientLight 0.55 azulado) — sem ele a face
    // sombreada da nave lia ~16% do albedo e parecia cinza em vez de branca
    "  float3 col = i.c * (0.30 + 0.74 * nd); return float4(col, 1); }\n"
    "float4 ps_flat(VOut i) : SV_TARGET { return float4(i.c, tint.a); }\n"
    // órbitas pontilhadas: uv.x = índice do segmento (0..768); a frequência
    // (potência de 2, mínimo 1/256 p/ fechar sem emenda) é escolhida pela
    // derivada de tela, então o período fica em ~9-18 px em qualquer zoom
    "float4 ps_dash(VOut i) : SV_TARGET {"
    "  float fw = max(fwidth(i.uv.x), 1e-9);"
    "  float n = max(1.0 / 256.0, exp2(floor(log2(1.0 / (fw * 9.0)))));"
    "  float d = abs(frac(i.uv.x * n) - 0.5);"
    "  float a = tint.a * (1.0 - smoothstep(0.08, 0.20, d));"
    "  clip(a - 0.02);"
    "  return float4(i.c, a); }\n"
    "float4 ps_tex(VOut i) : SV_TARGET {"
    "  float3 tc = tex0.Sample(smp, i.uv).rgb;"
    "  float nd = max(0, dot(normalize(i.n), normalize(-light)));"
    "  return float4(tc * (0.15 + 0.9 * nd), 1); }\n"
    "float4 ps_texflat(VOut i) : SV_TARGET { float4 t = tex0.Sample(smp, i.uv); return float4(t.rgb, t.a * tint.a); }\n"
    // fluxo da trajetória: textura × cor do vértice — o vértice carrega o
    // brilho da partícula (cabeça da onda clara, cauda apagando)
    "float4 ps_flow(VOut i) : SV_TARGET { float4 t = tex0.Sample(smp, i.uv); return float4(t.rgb * i.c, t.a * tint.a); }\n"
    // terra: mapa diurno (t0) + luzes noturnas (t1) fundidas pelo terminador
    "float4 ps_earth(VOut i) : SV_TARGET {"
    "  float3 day = tex0.Sample(smp, i.uv).rgb;"
    "  float3 lgt = tex1.Sample(smp, i.uv).rgb;"
    "  float nd = dot(normalize(i.n), normalize(-light));"
    "  float d = saturate(nd);"
    "  float3 col = day * (0.06 + 0.94 * smoothstep(-0.08, 0.35, nd))"
    "            + lgt * 2.2 * smoothstep(0.12, -0.18, nd);"
    "  return float4(col, 1); }\n"
    // nuvens: RGB sem alpha — luminância vira o alpha (branco=nuvém, preto=céu)
    "float4 ps_clouds(VOut i) : SV_TARGET {"
    "  float3 tc = tex0.Sample(smp, i.uv).rgb;"
    "  float nd = max(0, dot(normalize(i.n), normalize(-light)));"
    "  float lum = dot(tc, float3(0.299, 0.587, 0.114));"
    "  return float4(tc * (0.10 + 0.95 * nd), lum * 0.9 * tint.a); }\n"
    "float4 ps_atmo(VOut i) : SV_TARGET {"
    "  float3 vd = normalize(camPos - i.wp);"
    "  float f = pow(saturate(1 - abs(dot(normalize(i.n), vd))), 3.0);"
    "  return float4(tint.rgb, f * tint.a); }\n";

static ID3D11Buffer* mkBuf(const void* data, int bytes, UINT bind, bool dyn = false) {
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = bytes; bd.BindFlags = bind;
    bd.Usage = dyn ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE;
    bd.CPUAccessFlags = dyn ? D3D11_CPU_ACCESS_WRITE : 0;
    D3D11_SUBRESOURCE_DATA sd = { data, 0, 0 };
    ID3D11Buffer* b = nullptr;
    dev->CreateBuffer(&bd, data ? &sd : nullptr, &b);
    return b;
}

static bool mkPS(const char* entry, ID3D11PixelShader** out) {
    ID3DBlob* blob = nullptr;
    if (FAILED(D3DCompile(SRC, strlen(SRC), "s", nullptr, nullptr, entry, "ps_4_0", 0, 0, &blob, nullptr))) return false;
    const HRESULT hr = dev->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, out);
    blob->Release();
    return SUCCEEDED(hr);
}
static bool mkShader() {
    ID3DBlob* blob = nullptr; ID3DBlob* err = nullptr;
    if (FAILED(D3DCompile(SRC, strlen(SRC), "s", nullptr, nullptr, "vs_main", "vs_4_0", 0, 0, &blob, &err))) {
        if (err) { MessageBoxA(nullptr, (const char*)err->GetBufferPointer(), "VS", 0); err->Release(); }
        return false;
    }
    dev->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &vs);
    D3D11_INPUT_ELEMENT_DESC il[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    dev->CreateInputLayout(il, 4, blob->GetBufferPointer(), blob->GetBufferSize(), &layout);
    blob->Release();
    return mkPS("ps_main", &psLit) && mkPS("ps_flat", &psFlat) && mkPS("ps_tex", &psTex)
        && mkPS("ps_texflat", &psTexFlat) && mkPS("ps_atmo", &psAtmo) && mkPS("ps_dash", &psDash)
        && mkPS("ps_earth", &psEarth) && mkPS("ps_clouds", &psClouds) && mkPS("ps_flow", &psFlow);
}

// ---------- texturas ----------
static ID3D11ShaderResourceView* mkTex(const unsigned char* px, int w, int h, DXGI_FORMAT fmt) {
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = fmt; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = { px, (UINT)(w * 4), 0 };
    ID3D11Texture2D* t = nullptr;
    if (FAILED(dev->CreateTexture2D(&td, &sd, &t))) return nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    dev->CreateShaderResourceView(t, nullptr, &srv);
    t->Release();
    return srv;
}
static ID3D11ShaderResourceView* mkTexRGBA(const unsigned char* px, int w, int h) {
    return mkTex(px, w, h, DXGI_FORMAT_R8G8B8A8_UNORM);
}
// WIC decodifica para B,G,R,A (BGRA) — a textura B8G8R8A8 lê na ordem certa
static ID3D11ShaderResourceView* mkTexBGRA(const unsigned char* px, int w, int h) {
    return mkTex(px, w, h, DXGI_FORMAT_B8G8R8A8_UNORM);
}

static ID3D11ShaderResourceView* texFromFile(const wchar_t* path, UINT maxW = 2048) {
    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&wic)))) return nullptr;
    IWICBitmapDecoder* dec = nullptr;
    ID3D11ShaderResourceView* out = nullptr;
    if (SUCCEEDED(wic->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
        WICDecodeMetadataCacheOnLoad, &dec))) {
        IWICBitmapFrameDecode* frame = nullptr;
        dec->GetFrame(0, &frame);
        IWICFormatConverter* conv = nullptr;
        wic->CreateFormatConverter(&conv);
        conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
            nullptr, 0, WICBitmapPaletteTypeCustom);
        UINT w = 0, h = 0;
        conv->GetSize(&w, &h);
        if (w > maxW) { h = h * maxW / w; w = maxW; }
        IWICBitmapScaler* sc = nullptr;
        wic->CreateBitmapScaler(&sc);
        sc->Initialize(conv, w, h, WICBitmapInterpolationModeLinear);
        std::vector<unsigned char> px((size_t)w * h * 4);
        sc->CopyPixels(nullptr, w * 4, (UINT)px.size(), px.data());
        out = mkTexBGRA(px.data(), w, h);
        sc->Release(); conv->Release(); frame->Release(); dec->Release();
    }
    wic->Release();
    return out;
}

// mesma decodificação WIC, mas a partir de memória (imagens embutidas no GLB)
static ID3D11ShaderResourceView* texFromMem(const unsigned char* data, UINT len, UINT maxW = 2048) {
    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&wic)))) return nullptr;
    IWICStream* stm = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    ID3D11ShaderResourceView* out = nullptr;
    if (SUCCEEDED(wic->CreateStream(&stm)) &&
        SUCCEEDED(stm->InitializeFromMemory((BYTE*)data, len)) &&
        SUCCEEDED(wic->CreateDecoderFromStream(stm, nullptr, WICDecodeMetadataCacheOnLoad, &dec))) {
        IWICBitmapFrameDecode* frame = nullptr;
        dec->GetFrame(0, &frame);
        IWICFormatConverter* conv = nullptr;
        wic->CreateFormatConverter(&conv);
        conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
            nullptr, 0, WICBitmapPaletteTypeCustom);
        UINT w = 0, h = 0;
        conv->GetSize(&w, &h);
        if (w > maxW) { h = h * maxW / w; w = maxW; }
        IWICBitmapScaler* sc = nullptr;
        wic->CreateBitmapScaler(&sc);
        sc->Initialize(conv, w, h, WICBitmapInterpolationModeLinear);
        std::vector<unsigned char> px((size_t)w * h * 4);
        sc->CopyPixels(nullptr, w * 4, (UINT)px.size(), px.data());
        out = mkTexBGRA(px.data(), w, h);
        sc->Release(); conv->Release(); frame->Release(); dec->Release();
    }
    if (stm) stm->Release();
    wic->Release();
    return out;
}

// textura procedural: bandas p/ gigantes, manchas p/ rochosos (espelho do canvas JS)
static ID3D11ShaderResourceView* texProcedural(unsigned color, bool giant) {
    const int w = 256, h = 128;
    std::vector<unsigned char> px((size_t)w * h * 4);
    const float br = ((color >> 16) & 255) / 255.f, bg = ((color >> 8) & 255) / 255.f, bb = (color & 255) / 255.f;
    unsigned seed = color * 2654435761u + 1;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 9) / 8388608.f; };
    // manchas: centros aleatórios
    float blotch[24][4];
    for (auto& b : blotch) { b[0] = rnd(); b[1] = rnd(); b[2] = 0.03f + rnd() * 0.12f; b[3] = rnd(); }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const float u = (float)x / w, v = (float)y / h;
            float k;
            if (giant) {
                k = 0.82f + 0.18f * sinf(v * 40.f + sinf(u * 6.28f) * 0.6f) + (rnd() - 0.5f) * 0.05f;
            } else {
                k = 0.85f + (rnd() - 0.5f) * 0.3f;
                for (auto& b : blotch) {
                    const float du = u - b[0], dv = (v - b[1]) * 2.f;
                    if (du * du + dv * dv < b[2] * b[2]) k *= (0.6f + b[3] * 0.5f);
                }
            }
            const int o = (y * w + x) * 4;
            px[o] = (unsigned char)std::min(255.f, br * k * 255.f);
            px[o + 1] = (unsigned char)std::min(255.f, bg * k * 255.f);
            px[o + 2] = (unsigned char)std::min(255.f, bb * k * 255.f);
            px[o + 3] = 255;
        }
    }
    return mkTexRGBA(px.data(), w, h);
}

static ID3D11ShaderResourceView* texGlow() {
    const int w = 128;
    std::vector<unsigned char> px((size_t)w * w * 4);
    for (int y = 0; y < w; y++) for (int x = 0; x < w; x++) {
        const float dx = (x + 0.5f - w / 2.f) / (w / 2.f), dy = (y + 0.5f - w / 2.f) / (w / 2.f);
        const float d = sqrtf(dx * dx + dy * dy);
        const float a = d >= 1.f ? 0.f : powf(1.f - d, 2.2f);
        const int o = (y * w + x) * 4;
        px[o] = 255; px[o + 1] = 220; px[o + 2] = 150;
        px[o + 3] = (unsigned char)(a * 255.f);
    }
    return mkTexRGBA(px.data(), w, w);
}

// buraco negro — disco de acreção inclinado + anel de fótons + arco lensado,
// tudo assado numa única textura desenhada num quad voltado à câmera em blend
// aditivo (preto = invisível; a sombra oclusora é a esfera negra separada).
// O quad cobre o raio externo do disco (~22 r_s); a sombra fica ~11,5% disso.
static ID3D11ShaderResourceView* texBH() {
    const int w = 256;
    std::vector<unsigned char> px((size_t)w * w * 4);
    const float SH = 0.115f;                        // sombra/r_disco (2,6·r_s ÷ 22·r_s)
    for (int y = 0; y < w; y++) for (int x = 0; x < w; x++) {
        const float dx = (x + 0.5f - w / 2.f) / (w / 2.f);
        const float dy = (y + 0.5f - w / 2.f) / (w / 2.f);
        float R = 0, G = 0, B = 0;
        // disco inclinado: esquacha y para formar a elipse do plano visto de lado
        const float ey = dy / 0.42f;
        const float rd = sqrtf(dx * dx + ey * ey);
        if (rd > 0.155f && rd < 1.0f) {
            const float t = (rd - 0.155f) / 0.845f;                   // 0 borda interna → 1 externa
            const float inner = std::min(1.f, (rd - 0.155f) / 0.06f); // borda interna quente
            const float outer = 1.f - std::max(0.f, (rd - 0.78f) / 0.22f);
            // temperatura do plasma: branco-azulado dentro → laranja → vermelho escuro
            const float tr = 1.f, tg = 0.97f - 0.74f * t, tb = 0.92f - 0.86f * t;
            const float dop = dx < 0.f ? 1.6f : 0.45f;                // lado que se aproxima brilha (Doppler)
            const float ang = atan2f(ey, dx);
            const float streak = 0.80f + 0.20f * sinf(ang * 23.f + rd * 40.f);
            const float I = inner * outer * dop * streak * (2.4f - 1.7f * t);
            R += tr * I; G += tg * I; B += tb * I;
        }
        // anel de fótons — círculo fino e brilhante na borda da sombra
        const float rp = sqrtf(dx * dx + dy * dy);
        const float ring = expf(-powf((rp - SH * 1.06f) / 0.028f, 2.f));
        R += ring * 1.6f; G += ring * 1.4f; B += ring * 1.1f;
        // arco lensado — a face de trás do disco dobrada por cima/baixo da sombra
        const float arc = expf(-powf((fabsf(dy) - 0.26f) / 0.085f, 2.f)) * expf(-powf(dx / 0.32f, 2.f));
        R += arc * 0.9f; G += arc * 0.55f; B += arc * 0.22f;
        const int o = (y * w + x) * 4;
        px[o]     = (unsigned char)std::min(255.f, R * 255.f);
        px[o + 1] = (unsigned char)std::min(255.f, G * 255.f);
        px[o + 2] = (unsigned char)std::min(255.f, B * 255.f);
        px[o + 3] = 255;
    }
    return mkTexRGBA(px.data(), w, w);
}

// pontinho ciano apertado p/ as partículas da trajetória (0xaef3ff)
static ID3D11ShaderResourceView* texDot() {
    const int w = 64;
    std::vector<unsigned char> px((size_t)w * w * 4);
    for (int y = 0; y < w; y++) for (int x = 0; x < w; x++) {
        const float dx = (x + 0.5f - w / 2.f) / (w / 2.f), dy = (y + 0.5f - w / 2.f) / (w / 2.f);
        const float d = sqrtf(dx * dx + dy * dy);
        const float a = d >= 1.f ? 0.f : powf(1.f - d, 4.5f);
        const int o = (y * w + x) * 4;
        px[o] = 174; px[o + 1] = 243; px[o + 2] = 255;
        px[o + 3] = (unsigned char)(a * 255.f);
    }
    return mkTexRGBA(px.data(), w, w);
}

// anel vazado p/ marcador da nave
static ID3D11ShaderResourceView* texMarker() {
    const int w = 128;
    std::vector<unsigned char> px((size_t)w * w * 4);
    for (int y = 0; y < w; y++) for (int x = 0; x < w; x++) {
        const float dx = (x + 0.5f - w / 2.f) / (w / 2.f), dy = (y + 0.5f - w / 2.f) / (w / 2.f);
        const float d = sqrtf(dx * dx + dy * dy);
        const float a = d > 0.72f && d < 0.95f ? 1.f - fabsf(d - 0.835f) / 0.115f * 0.55f : 0;
        const int o = (y * w + x) * 4;
        px[o] = 110; px[o + 1] = 231; px[o + 2] = 255;
        px[o + 3] = (unsigned char)(a * 220.f);
    }
    return mkTexRGBA(px.data(), w, w);
}

static ID3D11ShaderResourceView* texRing() {
    const int w = 256;
    std::vector<unsigned char> px((size_t)w * 4);
    unsigned seed = 777;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 9) / 8388608.f; };
    for (int x = 0; x < w; x++) {
        const float u = (float)x / w;
        const float band = 0.5f + 0.5f * sinf(u * 90.f + sinf(u * 23.f) * 3.f);
        const float edge = sinf(u * 3.14159f);
        const unsigned char a = (unsigned char)(std::min(1.f, band * edge) * 200.f);
        px[x * 4] = (unsigned char)(190 + rnd() * 30);
        px[x * 4 + 1] = (unsigned char)(175 + rnd() * 30);
        px[x * 4 + 2] = (unsigned char)(150 + rnd() * 30);
        px[x * 4 + 3] = a;
    }
    return mkTexRGBA(px.data(), w, 1);
}

// ---------- geometria ----------
static void mkSphere() {
    const int NU = 32, NV = 20;
    std::vector<VSIn> v; std::vector<unsigned> idx;
    for (int j = 0; j <= NV; j++) {
        const float ph = (float)j / NV * 3.14159265f;
        for (int i = 0; i <= NU; i++) {
            const float th = (float)i / NU * 6.2831853f;
            const float x = sinf(ph) * cosf(th), y = cosf(ph), z = sinf(ph) * sinf(th);
            v.push_back({ x, y, z, x, y, z, 1, 1, 1, (float)i / NU, 1.f - (float)j / NV });
        }
    }
    for (int j = 0; j < NV; j++) for (int i = 0; i < NU; i++) {
        const int a = j * (NU + 1) + i, b = a + NU + 1;
        idx.push_back(a); idx.push_back(b); idx.push_back(a + 1);
        idx.push_back(a + 1); idx.push_back(b); idx.push_back(b + 1);
    }
    nSphereIdx = (int)idx.size();
    vbufSphere = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
    ibufSphere = mkBuf(idx.data(), (int)idx.size() * 4, D3D11_BIND_INDEX_BUFFER);
}

// domo celeste — porta o canvas de estrelas do JS (gradiente, Via Láctea,
// poeira, nebulosas e 9000 estrelas) para uma textura equiretangular
static ID3D11ShaderResourceView* texStars() {
    const int TW = 2048, TH = 1024;
    std::vector<float> acc((size_t)TW * TH * 3);
    unsigned seed = 20240911u;
    auto rnd = [&]() { seed = (seed * 16807u) % 2147483647u; return (float)seed / 2147483647.f; };
    // base — azul profundo, quase negro (#02030a pontas → #040614 centro)
    for (int y = 0; y < TH; y++) {
        const float t = fabsf((float)y / TH * 2.f - 1.f);
        const float r = (4.f + (2.f - 4.f) * t) / 255.f;
        const float g = (6.f + (3.f - 6.f) * t) / 255.f;
        const float b = (20.f + (10.f - 20.f) * t) / 255.f;
        for (int x = 0; x < TW; x++) {
            const size_t o = ((size_t)y * TW + x) * 3;
            acc[o] = r; acc[o + 1] = g; acc[o + 2] = b;
        }
    }
    // splat aditivo (disc/halo); wrap em X p/ a emenda da equiretangular
    auto splat = [&](float px, float py, float rr, float cr, float cg, float cb, float a, bool halo) {
        const int R = (int)ceilf(rr);
        for (int y = (int)floorf(py) - R; y <= (int)floorf(py) + R; y++) {
            const int yy = ((y % TH) + TH) % TH;
            for (int x = (int)floorf(px) - R; x <= (int)floorf(px) + R; x++) {
                const int xx = ((x % TW) + TW) % TW;
                const float dx = x + .5f - px, dy = y + .5f - py;
                const float d = sqrtf(dx * dx + dy * dy);
                if (d > rr) continue;
                const float k = halo ? a * (1.f - d / rr) : a;
                const size_t o = ((size_t)yy * TW + xx) * 3;
                acc[o] += cr * k; acc[o + 1] += cg * k; acc[o + 2] += cb * k;
            }
        }
    };
    // escurece (poeira) — lerp em direção a quase-negro
    auto dim = [&](float px, float py, float rr, float a) {
        const int R = (int)ceilf(rr);
        for (int y = (int)floorf(py) - R; y <= (int)floorf(py) + R; y++) {
            const int yy = ((y % TH) + TH) % TH;
            for (int x = (int)floorf(px) - R; x <= (int)floorf(px) + R; x++) {
                const int xx = ((x % TW) + TW) % TW;
                const float dx = x + .5f - px, dy = y + .5f - py;
                const float d = sqrtf(dx * dx + dy * dy);
                if (d > rr) continue;
                const size_t o = ((size_t)yy * TW + xx) * 3;
                acc[o] *= 1.f - a; acc[o + 1] *= 1.f - a; acc[o + 2] *= 1.f - a * 0.9f;
            }
        }
    };
    // Via Láctea — faixa inclinada −0.42 rad com núcleo gaussiano
    auto gauss = [&]() { return (rnd() + rnd() + rnd() + rnd() - 2.f) * 0.5f; };
    const float ca = cosf(0.42f), sa = sinf(0.42f);
    for (int i = 0; i < 3200; i++) {
        const float px = rnd() * TW, py = TH * 0.5f + gauss() * 130;
        const float dx = px - TW * 0.5f, dy = py - TH * 0.5f;
        const float wx = TW * 0.5f + dx * ca + dy * sa;   // R(-0.42)·p
        const float wy = TH * 0.5f - dx * sa + dy * ca;
        const float a = 0.015f + rnd() * 0.08f, rr = 0.5f + rnd() * rnd() * 4.5f;
        const float hue = rnd();
        float cr, cg, cb;
        if (hue < 0.6f) { cr = 190; cg = 205; cb = 235; }
        else if (hue < 0.8f) { cr = 235; cg = 215; cb = 190; }
        else { cr = 170; cg = 190; cb = 255; }
        splat(wx, wy, rr, cr / 255.f, cg / 255.f, cb / 255.f, a, false);
    }
    // nuvens escuras de poeira correndo pela faixa
    for (int i = 0; i < 55; i++) {
        const float px = rnd() * TW, py = TH * 0.5f + gauss() * 40;
        const float dx = px - TW * 0.5f, dy = py - TH * 0.5f;
        const float wx = TW * 0.5f + dx * ca + dy * sa;
        const float wy = TH * 0.5f - dx * sa + dy * ca;
        dim(wx, wy, 5 + rnd() * 20, 0.10f + rnd() * 0.10f);
    }
    // nebulosas coloridas difusas
    static const float NEB[6][6] = {
        { 420, 300, 120, 60, 180 }, { 1500, 700, 40, 140, 160 }, { 900, 200, 180, 90, 60 },
        { 1850, 350, 70, 90, 200 }, { 600, 850, 150, 60, 110 }, { 1200, 480, 60, 160, 130 },
    };
    for (auto& n : NEB)
        splat(n[0], n[1], 70 + rnd() * 45, n[2] / 255.f, n[3] / 255.f, n[4] / 255.f, 0.035f + rnd() * 0.035f, true);
    // 9000 estrelas pequenas — campo denso e profundo
    for (int i = 0; i < 9000; i++) {
        const float px = rnd() * TW, py = rnd() * TH, m = rnd();
        const float rr = m < 0.85f ? rnd() * 0.55f + 0.2f : m < 0.98f ? rnd() * 0.9f + 0.55f : rnd() * 1.1f + 1.0f;
        const float b = 0.2f + rnd() * 0.7f, t = rnd();
        float cr, cg, cb;
        if (t < 0.62f) { cr = 255; cg = 255; cb = 255; }
        else if (t < 0.8f) { cr = 190; cg = 215; cb = 255; }
        else if (t < 0.93f) { cr = 255; cg = 230; cb = 190; }
        else { cr = 255; cg = 170; cb = 150; }
        cr /= 255.f; cg /= 255.f; cb /= 255.f;
        if (rr > 1.6f) splat(px, py, rr * 3.5f, cr, cg, cb, b * 0.25f, true);   // halo
        splat(px, py, rr, cr, cg, cb, b, false);
    }
    // empacota p/ RGBA
    std::vector<unsigned char> px((size_t)TW * TH * 4);
    for (size_t i = 0; i < (size_t)TW * TH; i++) {
        px[i * 4] = (unsigned char)(std::min(1.f, acc[i * 3]) * 255.f);          // R
        px[i * 4 + 1] = (unsigned char)(std::min(1.f, acc[i * 3 + 1]) * 255.f);  // G
        px[i * 4 + 2] = (unsigned char)(std::min(1.f, acc[i * 3 + 2]) * 255.f);  // B
        px[i * 4 + 3] = 255;
    }
    return mkTexRGBA(px.data(), TW, TH);
}

static void mkOrbits() {
    const int N = 768;
    std::vector<VSIn> v; v.reserve(N + 1);
    for (int i = 0; i <= N; i++) {
        const float a = (float)i / N * 6.2831853f;
        // u = índice do segmento — parâmetro do pontilhado (ps_dash)
        v.push_back({ cosf(a), 0, sinf(a), 0, 1, 0, 1, 1, 1, (float)i, 0 });
    }
    nOrbit = N + 1;
    for (int i = 0; i < 10; i++) vbufOrbit[i] = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
}

// ---------- construtores de malha (acumulam em vetor) ----------
static void addQuad(std::vector<VSIn>& v, VSIn a, VSIn b, VSIn c, VSIn d) {
    v.push_back(a); v.push_back(b); v.push_back(c);
    v.push_back(c); v.push_back(b); v.push_back(d);
}
// caixa centrada em (cx,cy,cz), dimensões (sx,sy,sz)
static void addBox(std::vector<VSIn>& v, float cx, float cy, float cz,
                   float sx, float sy, float sz, float r, float g, float b) {
    const float hx = sx / 2, hy = sy / 2, hz = sz / 2;
    auto P = [&](float x, float y, float z, float nx, float ny, float nz) {
        return VSIn{ cx + x, cy + y, cz + z, nx, ny, nz, r, g, b, 0, 0 };
    };
    addQuad(v, P(-hx,-hy, hz, 0,0,1), P(-hx, hy, hz, 0,0,1), P( hx,-hy, hz, 0,0,1), P( hx, hy, hz, 0,0,1));
    addQuad(v, P( hx,-hy,-hz, 0,0,-1), P( hx, hy,-hz, 0,0,-1), P(-hx,-hy,-hz, 0,0,-1), P(-hx, hy,-hz, 0,0,-1));
    addQuad(v, P(-hx, hy, hz, 0,1,0), P(-hx, hy,-hz, 0,1,0), P( hx, hy, hz, 0,1,0), P( hx, hy,-hz, 0,1,0));
    addQuad(v, P(-hx,-hy,-hz, 0,-1,0), P(-hx,-hy, hz, 0,-1,0), P( hx,-hy,-hz, 0,-1,0), P( hx,-hy, hz, 0,-1,0));
    addQuad(v, P( hx,-hy, hz, 1,0,0), P( hx, hy, hz, 1,0,0), P( hx,-hy,-hz, 1,0,0), P( hx, hy,-hz, 1,0,0));
    addQuad(v, P(-hx,-hy,-hz, -1,0,0), P(-hx, hy,-hz, -1,0,0), P(-hx,-hy, hz, -1,0,0), P(-hx, hy, hz, -1,0,0));
}
// cilindro/cone ao longo de X: de x0 (raio r0) a x1 (raio r1)
static void addTubeX(std::vector<VSIn>& v, float x0, float r0, float x1, float r1,
                     int seg, float r, float g, float b) {
    for (int i = 0; i < seg; i++) {
        const float a0 = (float)i / seg * 6.2831853f, a1 = (float)(i + 1) / seg * 6.2831853f;
        const float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        VSIn A = { x0, r0 * c0, r0 * s0, 0, c0, s0, r, g, b, 0,0 };
        VSIn B = { x0, r0 * c1, r0 * s1, 0, c1, s1, r, g, b, 0,0 };
        VSIn C = { x1, r1 * c0, r1 * s0, 0, c0, s0, r, g, b, 0,0 };
        VSIn D = { x1, r1 * c1, r1 * s1, 0, c1, s1, r, g, b, 0,0 };
        v.push_back(A); v.push_back(C); v.push_back(B);
        v.push_back(B); v.push_back(C); v.push_back(D);
    }
}
// esfera pequena (capacete do astronauta)
static void addBall(std::vector<VSIn>& v, float cx, float cy, float cz, float rad,
                    int nu, int nv, float r, float g, float b) {
    auto Pt = [&](int i, int j) {
        const float ph = (float)j / nv * 3.14159265f, th = (float)i / nu * 6.2831853f;
        const float x = sinf(ph) * cosf(th), y = cosf(ph), z = sinf(ph) * sinf(th);
        return VSIn{ cx + x * rad, cy + y * rad, cz + z * rad, x, y, z, r, g, b, 0, 0 };
    };
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) {
        v.push_back(Pt(i, j)); v.push_back(Pt(i, j + 1)); v.push_back(Pt(i + 1, j));
        v.push_back(Pt(i + 1, j)); v.push_back(Pt(i, j + 1)); v.push_back(Pt(i + 1, j + 1));
    }
}

// nave — modelo GLB (models/Spaceship.glb) ou fallback procedural do JS
static float g_shipTailX = -1.9f;      // posição do bocal em coords locais (chama/partículas)

// ---------- JSON mínimo (só o que o GLB precisa) ----------
struct JVal {
    enum T { NUL, NUM, STR, ARR, OBJ, BOL } t = NUL;
    double n = 0; bool b = false; std::string s;
    std::vector<JVal> a;
    std::vector<std::pair<std::string, JVal>> o;
    const JVal* get(const char* k) const { for (auto& p : o) if (p.first == k) return &p.second; return nullptr; }
    double num(double d = 0) const { return t == NUM ? n : d; }
};
static const char* jsSkip(const char* p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
static const char* jsVal(const char* p, JVal& v);
static const char* jsStr(const char* p, std::string& s) {
    s.clear(); p++;
    while (*p && *p != '"') {
        if (*p == '\\') { p++; if (*p == 'u') { p += 4; s += '?'; p++; } else { s += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p; p++; } }
        else s += *p++;
    }
    return p + 1;
}
static const char* jsVal(const char* p, JVal& v) {
    p = jsSkip(p);
    if (*p == '{') {
        v.t = JVal::OBJ; p = jsSkip(p + 1);
        while (*p && *p != '}') {
            std::string k; p = jsStr(p, k); p = jsSkip(p); p++;
            JVal e; p = jsVal(p, e); v.o.push_back({ k, e });
            p = jsSkip(p); if (*p == ',') p = jsSkip(p + 1);
        }
        return p + 1;
    }
    if (*p == '[') {
        v.t = JVal::ARR; p = jsSkip(p + 1);
        while (*p && *p != ']') {
            JVal e; p = jsVal(p, e); v.a.push_back(e);
            p = jsSkip(p); if (*p == ',') p = jsSkip(p + 1);
        }
        return p + 1;
    }
    if (*p == '"') { v.t = JVal::STR; return jsStr(p, v.s); }
    if (!strncmp(p, "true", 4)) { v.t = JVal::BOL; v.b = true; return p + 4; }
    if (!strncmp(p, "false", 5)) { v.t = JVal::BOL; v.b = false; return p + 5; }
    if (!strncmp(p, "null", 4)) { v.t = JVal::NUL; return p + 4; }
    v.t = JVal::NUM; char* e; v.n = strtod(p, &e); return e;
}

// ---------- loader GLB ----------
// Extrai os triângulos do arquivo glTF binário: POSITION+NORMAL por primitiva,
// cor do material assada no vértice. Cena plana (nós sem transform).
static bool glbLoad(const char* path, std::vector<VSIn>& out) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); const long fsz = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> buf(fsz);
    if (fread(buf.data(), 1, fsz, f) != (size_t)fsz) { fclose(f); return false; }
    fclose(f);
    if (fsz < 20 || memcmp(buf.data(), "glTF", 4)) return false;
    const unsigned jlen = *(const unsigned*)(buf.data() + 12);
    const unsigned char* json = buf.data() + 20;
    const unsigned char* bin = json + jlen;
    if (bin + 8 > buf.data() + fsz) return false;
    const unsigned blen = *(const unsigned*)bin;
    bin += 8;
    if (bin + blen > buf.data() + fsz) return false;

    std::string js((const char*)json, jlen);
    JVal root;
    jsVal(js.c_str(), root);
    const JVal* meshes = root.get("meshes");
    const JVal* accs = root.get("accessors");
    const JVal* bvs = root.get("bufferViews");
    const JVal* mats = root.get("materials");
    if (!meshes || !accs || !bvs) return false;

    // ponteiro crua p/ o atributo de um accessor (componentes float32/uint16/uint32)
    auto accPtr = [&](int ai, int& comp, int& ncomp, int& cnt, int& stride) -> const unsigned char* {
        const JVal& a = accs->a[ai];
        const JVal& bv = bvs->a[(int)a.get("bufferView")->num()];
        comp = (int)a.get("componentType")->num();
        cnt = (int)a.get("count")->num();
        const char* t = a.get("type") ? a.get("type")->s.c_str() : "SCALAR";
        ncomp = t[0] == 'S' ? 1 : t[1] == 'E' ? (t[3] == '2' ? 2 : t[3] == '3' ? 3 : 4) : 16;
        const int isz = comp == 5126 || comp == 5125 ? 4 : comp == 5123 ? 2 : 1;
        stride = bv.get("byteStride") ? (int)bv.get("byteStride")->num() : ncomp * isz;
        return bin + (unsigned)bv.get("byteOffset")->num() + (unsigned)(a.get("byteOffset") ? a.get("byteOffset")->num() : 0);
    };
    auto accF3 = [&](const unsigned char* p, int stride, int i) -> const float* {
        return (const float*)(p + (size_t)i * stride);
    };

    for (auto& m : meshes->a) {
        const JVal* prims = m.get("primitives");
        if (!prims) continue;
        for (auto& pr : prims->a) {
            if (pr.get("mode") && (int)pr.get("mode")->num() != 4) continue;
            const JVal* at = pr.get("attributes");
            const JVal* pa = at->get("POSITION"); const JVal* na = at->get("NORMAL");
            if (!pa || !na) continue;
            int c1, nc1, np_, sp, c2, nc2, nn_, sn;
            const unsigned char* pp = accPtr((int)pa->num(), c1, nc1, np_, sp);
            const unsigned char* pn = accPtr((int)na->num(), c2, nc2, nn_, sn);
            if (c1 != 5126 || c2 != 5126) continue;
            float cr = 0.8f, cg = 0.8f, cb = 0.8f;
            if (pr.get("material") && mats) {
                const JVal& mt = mats->a[(int)pr.get("material")->num()];
                const JVal* pbr = mt.get("pbrMetallicRoughness");
                const JVal* bc = pbr ? pbr->get("baseColorFactor") : nullptr;
                if (bc && bc->a.size() >= 3) {
                    // glTF baseColorFactor é linear — converte p/ sRGB (exibição direta)
                    auto l2s = [](float v) {
                        return v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.f / 2.4f) - 0.055f;
                    };
                    cr = l2s((float)bc->a[0].n); cg = l2s((float)bc->a[1].n); cb = l2s((float)bc->a[2].n);
                }
            }
            std::vector<unsigned> idx;
            if (pr.get("indices")) {
                int ci, nci, ni, si;
                const unsigned char* pi = accPtr((int)pr.get("indices")->num(), ci, nci, ni, si);
                idx.reserve(ni);
                for (int i = 0; i < ni; i++) {
                    const unsigned char* q = pi + (size_t)i * si;
                    idx.push_back(ci == 5123 ? *(const unsigned short*)q : ci == 5125 ? *(const unsigned*)q : *q);
                }
            } else { idx.reserve(np_); for (int i = 0; i < np_; i++) idx.push_back(i); }
            for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                for (int k = 0; k < 3; k++) {
                    const int vi = idx[i + k];
                    const float* P = accF3(pp, sp, vi);
                    const float* N = accF3(pn, sn, vi);
                    VSIn vv;
                    // glTF: nariz +Z, asas X, topo +Y → local: nariz +X, topo +Y, asas Z
                    // (rotação +90° em Y: x'=z, y'=y, z'=-x)
                    vv.x = P[2]; vv.y = P[1]; vv.z = -P[0];
                    vv.nx = N[2]; vv.ny = N[1]; vv.nz = -N[0];
                    vv.cr = cr; vv.cg = cg; vv.cb = cb; vv.u = vv.v = 0;
                    out.push_back(vv);
                }
            }
        }
    }
    return !out.empty();
}

// ---------- loader GLB completo (modelos com textura, ex.: sun.glb) ----------
// Cada primitiva vira uma "parte": vbuffer próprio + textura do material
// (baseColorTexture embutida, decodificada via WIC). Respeita a hierarquia
// de nós (matrizes/TRS do glTF) e normaliza o modelo para raio 1.
struct GlbPart {
    ID3D11Buffer* vb = nullptr;
    int n = 0;
    ID3D11ShaderResourceView* srv = nullptr;
    bool blend = false;          // alphaMode "BLEND" do material
};

static Mat matQuat(float x, float y, float z, float w) {
    Mat r = matIdent();
    r.m[0] = 1 - 2 * (y * y + z * z); r.m[1] = 2 * (x * y + z * w);     r.m[2] = 2 * (x * z - y * w);
    r.m[4] = 2 * (x * y - z * w);     r.m[5] = 1 - 2 * (x * x + z * z); r.m[6] = 2 * (y * z + x * w);
    r.m[8] = 2 * (x * z + y * w);     r.m[9] = 2 * (y * z - x * w);     r.m[10] = 1 - 2 * (x * x + y * y);
    return r;
}

static bool glbLoadModel(const char* path, std::vector<GlbPart>& parts) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); const long fsz = ftell(f); fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> buf(fsz);
    if (fread(buf.data(), 1, fsz, f) != (size_t)fsz) { fclose(f); return false; }
    fclose(f);
    if (fsz < 20 || memcmp(buf.data(), "glTF", 4)) return false;
    const unsigned jlen = *(const unsigned*)(buf.data() + 12);
    const unsigned char* json = buf.data() + 20;
    const unsigned char* bin = json + jlen;
    if (bin + 8 > buf.data() + fsz) return false;
    const unsigned blen = *(const unsigned*)bin;
    bin += 8;
    if (bin + blen > buf.data() + fsz) return false;

    std::string js((const char*)json, jlen);
    JVal root;
    jsVal(js.c_str(), root);
    const JVal* meshes = root.get("meshes");
    const JVal* accs = root.get("accessors");
    const JVal* bvs = root.get("bufferViews");
    const JVal* mats = root.get("materials");
    const JVal* nodes = root.get("nodes");
    const JVal* scenes = root.get("scenes");
    const JVal* texs = root.get("textures");
    const JVal* imgs = root.get("images");
    if (!meshes || !accs || !bvs || !nodes || !scenes) return false;

    auto accPtr = [&](int ai, int& comp, int& ncomp, int& cnt, int& stride) -> const unsigned char* {
        const JVal& a = accs->a[ai];
        const JVal* bvp = a.get("bufferView");
        if (!bvp || (int)bvp->num() >= (int)bvs->a.size()) return (const unsigned char*)nullptr;
        const JVal& bv = bvs->a[(int)bvp->num()];
        comp = (int)a.get("componentType")->num();
        cnt = (int)a.get("count")->num();
        const char* t = a.get("type") ? a.get("type")->s.c_str() : "SCALAR";
        ncomp = t[0] == 'S' ? 1 : t[1] == 'E' ? (t[3] == '2' ? 2 : t[3] == '3' ? 3 : 4) : 16;
        const int isz = comp == 5126 || comp == 5125 ? 4 : comp == 5123 ? 2 : 1;
        stride = bv.get("byteStride") ? (int)bv.get("byteStride")->num() : ncomp * isz;
        const JVal* bo = bv.get("byteOffset");            // byteOffset é opcional (default 0)
        return bin + (unsigned)(bo ? bo->num() : 0) + (unsigned)(a.get("byteOffset") ? a.get("byteOffset")->num() : 0);
    };

    // transform local do nó: matrix (col-major glTF → transposta p/ row-vector) ou TRS
    auto nodeLocal = [](const JVal& n) -> Mat {
        const JVal* mm = n.get("matrix");
        if (mm && mm->a.size() == 16) {
            Mat r;
            for (int i = 0; i < 16; i++) r.m[(i % 4) * 4 + i / 4] = (float)mm->a[i].n;
            return r;
        }
        Mat t = matIdent(), q = matIdent(), s = matIdent();
        const JVal* tv = n.get("translation");
        if (tv && tv->a.size() == 3) t = matTrans((float)tv->a[0].n, (float)tv->a[1].n, (float)tv->a[2].n);
        const JVal* qv = n.get("rotation");
        if (qv && qv->a.size() == 4) q = matQuat((float)qv->a[0].n, (float)qv->a[1].n, (float)qv->a[2].n, (float)qv->a[3].n);
        const JVal* sv = n.get("scale");
        if (sv && sv->a.size() == 3) {
            s.m[0] = (float)sv->a[0].n; s.m[5] = (float)sv->a[1].n; s.m[10] = (float)sv->a[2].n;
        }
        return matMul(matMul(s, q), t);   // row-vector: escala → rotação → translação
    };

    // textura baseColor do material → SRV (imagem embutida no chunk BIN)
    auto matTex = [&](int mi) -> ID3D11ShaderResourceView* {
        if (!mats || !texs || !imgs || mi < 0 || mi >= (int)mats->a.size()) return nullptr;
        const JVal* pbr = mats->a[mi].get("pbrMetallicRoughness");
        const JVal* bct = pbr ? pbr->get("baseColorTexture") : nullptr;
        if (!bct || !bct->get("index")) return nullptr;
        int ti = (int)bct->get("index")->num();
        if (ti < 0 || ti >= (int)texs->a.size()) return nullptr;
        const JVal* src = texs->a[ti].get("source");
        if (!src) return nullptr;
        int ii = (int)src->num();
        if (ii < 0 || ii >= (int)imgs->a.size()) return nullptr;
        const JVal* bvi = imgs->a[ii].get("bufferView");
        if (!bvi) return nullptr;
        const JVal& bv = bvs->a[(int)bvi->num()];
        const JVal* bo = bv.get("byteOffset");            // byteOffset é opcional (default 0)
        const JVal* bl = bv.get("byteLength");
        if (!bl) return nullptr;
        const unsigned char* px = bin + (unsigned)(bo ? bo->num() : 0);
        return texFromMem(px, (UINT)bl->num());
    };

    struct RawPart { std::vector<VSIn> v; ID3D11ShaderResourceView* srv; bool blend; };
    std::vector<RawPart> raw;

    // percorre a cena acumulando world = local × parent (convenção row-vector)
    std::function<void(int, const Mat&)> walk = [&](int ni, const Mat& parent) {
        if (ni < 0 || ni >= (int)nodes->a.size()) return;
        const JVal& n = nodes->a[ni];
        const Mat w = matMul(nodeLocal(n), parent);
        const JVal* mi = n.get("mesh");
        if (mi && (int)mi->num() < (int)meshes->a.size()) {
            const JVal* prims = meshes->a[(int)mi->num()].get("primitives");
            if (prims) for (auto& pr : prims->a) {
                if (pr.get("mode") && (int)pr.get("mode")->num() != 4) continue;
                const JVal* at = pr.get("attributes");
                if (!at) continue;
                const JVal* pa = at->get("POSITION"); const JVal* na = at->get("NORMAL");
                const JVal* ta = at->get("TEXCOORD_0");
                if (!pa || !na) continue;
                int c1, nc1, np_, sp, c2, nc2, nn_, sn, c3 = 0, nc3, nt_ = 0, st_ = 0;
                const unsigned char* pp = accPtr((int)pa->num(), c1, nc1, np_, sp);
                const unsigned char* pn = accPtr((int)na->num(), c2, nc2, nn_, sn);
                const unsigned char* pt = ta ? accPtr((int)ta->num(), c3, nc3, nt_, st_) : nullptr;
                if (!pp || !pn || c1 != 5126 || c2 != 5126) continue;
                RawPart rp = {};
                if (pr.get("material")) {
                    int mii = (int)pr.get("material")->num();
                    rp.srv = matTex(mii);
                    const JVal* am = mats && mii < (int)mats->a.size() ? mats->a[mii].get("alphaMode") : nullptr;
                    rp.blend = am && am->s == "BLEND";
                }
                std::vector<unsigned> idx;
                if (pr.get("indices")) {
                    int ci, nci, ni, si;
                    const unsigned char* pi = accPtr((int)pr.get("indices")->num(), ci, nci, ni, si);
                    if (!pi) continue;
                    idx.reserve(ni);
                    for (int i = 0; i < ni; i++) {
                        const unsigned char* qp = pi + (size_t)i * si;
                        idx.push_back(ci == 5123 ? *(const unsigned short*)qp : ci == 5125 ? *(const unsigned*)qp : *qp);
                    }
                } else { idx.reserve(np_); for (int i = 0; i < np_; i++) idx.push_back(i); }
                rp.v.reserve(idx.size());
                for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                    for (int k = 0; k < 3; k++) {
                        const int vi = idx[i + k];
                        const float* P = (const float*)(pp + (size_t)vi * sp);
                        const float* N = (const float*)(pn + (size_t)vi * sn);
                        VSIn vv = {};
                        // p' = p × w (row-vector); n' = normal × 3x3 de w
                        vv.x = P[0] * w.m[0] + P[1] * w.m[4] + P[2] * w.m[8] + w.m[12];
                        vv.y = P[0] * w.m[1] + P[1] * w.m[5] + P[2] * w.m[9] + w.m[13];
                        vv.z = P[0] * w.m[2] + P[1] * w.m[6] + P[2] * w.m[10] + w.m[14];
                        float nx = N[0] * w.m[0] + N[1] * w.m[4] + N[2] * w.m[8];
                        float ny = N[0] * w.m[1] + N[1] * w.m[5] + N[2] * w.m[9];
                        float nz = N[0] * w.m[2] + N[1] * w.m[6] + N[2] * w.m[10];
                        const float nl = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
                        vv.nx = nx / nl; vv.ny = ny / nl; vv.nz = nz / nl;
                        vv.cr = vv.cg = vv.cb = 1;
                        if (pt && nt_ > 0) {
                            const float* T = (const float*)(pt + (size_t)vi * st_);
                            vv.u = T[0]; vv.v = T[1];
                        }
                        rp.v.push_back(vv);
                    }
                }
                if (!rp.v.empty()) raw.push_back(std::move(rp));
            }
        }
        const JVal* ch = n.get("children");
        if (ch) for (auto& c : ch->a) walk((int)c.num(), w);
    };
    const JVal* roots = scenes->a.size() ? scenes->a[0].get("nodes") : nullptr;
    if (!roots) return false;
    for (auto& r : roots->a) walk((int)r.num(), matIdent());
    if (raw.empty()) return false;

    // normaliza: maior distância ao centro = raio 1
    float rMax = 0;
    for (auto& rp : raw) for (auto& q : rp.v)
        rMax = std::max(rMax, sqrtf(q.x * q.x + q.y * q.y + q.z * q.z));
    if (rMax <= 0) return false;
    const float is = 1.f / rMax;
    for (auto& rp : raw) {
        for (auto& q : rp.v) { q.x *= is; q.y *= is; q.z *= is; }
        GlbPart gp;
        gp.n = (int)rp.v.size();
        gp.vb = mkBuf(rp.v.data(), (int)rp.v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
        gp.srv = rp.srv; gp.blend = rp.blend;
        parts.push_back(gp);
    }
    return !parts.empty();
}

// sol — modelo Sketchfab "Unstable Star" (assets/models/src/sun.glb):
// núcleo opaco texturizado + casca de corona com alpha. Fallback: esfera flat.
static std::vector<GlbPart> g_sunParts;
static void mkSun() {
    const char* paths[] = { "assets\\models\\src\\sun.glb", "assets\\models\\sun.glb" };
    for (auto& p : paths) if (glbLoadModel(p, g_sunParts)) break;
}

static void mkShipProcedural(std::vector<VSIn>& v) {
    const float AR = 0.784f, AG = 0.800f, AB = 0.831f;      // alumínio 0xc8ccd4
    const float DR = 0.188f, DG = 0.212f, DB = 0.243f;      // escuro 0x30363e
    const float PR = 0.114f, PG = 0.247f, PB = 0.682f;      // painel 0x1d3fae
    addTubeX(v, -1.1f, 0.55f, 1.9f, 0.55f, 20, AR, AG, AB);            // corpo
    addTubeX(v, 1.9f, 0.55f, 3.2f, 0.02f, 20, AR, AG, AB);             // nariz
    addTubeX(v, -1.9f, 0.72f, -1.1f, 0.34f, 20, DR, DG, DB);           // campânula
    addBox(v, 0.7f, 0, 0, 0.04f, 4.6f, 1.3f, PR, PG, PB);              // painel solar
}

static void mkShip() {
    std::vector<VSIn> v;
    // tenta o modelo GLB; sem ele, a nave procedural do JS
    const char* paths[] = { "assets\\models\\Spaceship.glb" };
    bool ok = false;
    for (auto& p : paths) if (glbLoad(p, v)) { ok = true; break; }
    if (ok) {
        // normaliza: comprimento (eixo X) = 5.1 como a nave procedural, bbox centrado
        float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
        for (auto& q : v) {
            const float P[3] = { q.x, q.y, q.z };
            for (int i = 0; i < 3; i++) { mn[i] = std::min(mn[i], P[i]); mx[i] = std::max(mx[i], P[i]); }
        }
        const float s = 5.1f / std::max(0.001f, mx[0] - mn[0]);
        const float cx = (mn[0] + mx[0]) / 2, cy = (mn[1] + mx[1]) / 2, cz = (mn[2] + mx[2]) / 2;
        for (auto& q : v) { q.x = (q.x - cx) * s; q.y = (q.y - cy) * s; q.z = (q.z - cz) * s; }
        g_shipTailX = -(mx[0] - mn[0]) * s / 2;      // bocal na cauda normalizada
    } else {
        v.clear();
        mkShipProcedural(v);
        g_shipTailX = -1.9f;
    }
    nShip = (int)v.size();
    vbufShip = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
}

// chama do motor — cone apontando -X, saindo do bocal (g_shipTailX)
static ID3D11Buffer* vbufFlame; static int nFlame;
static void mkFlame() {
    std::vector<VSIn> v;
    addTubeX(v, g_shipTailX - 0.1f, 0.8f, g_shipTailX - 3.0f, 0.02f, 16, 1, 1, 1);
    nFlame = (int)v.size();
    vbufFlame = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
}

// tubo entre dois pontos (membros do astronauta)
static void addLimb(std::vector<VSIn>& v, float x0, float y0, float z0,
                    float x1, float y1, float z1, float rad, int seg,
                    float r, float g, float b) {
    float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
    const float len = sqrtf(dx * dx + dy * dy + dz * dz) + 1e-9f;
    dx /= len; dy /= len; dz /= len;
    // base perpendicular ao eixo
    float ax = fabsf(dy) < 0.9f ? 0 : 1, ay = fabsf(dy) < 0.9f ? 1 : 0, az = 0;
    float ux = ay * dz - az * dy, uy = az * dx - ax * dz, uz = ax * dy - ay * dx;
    const float ul = sqrtf(ux * ux + uy * uy + uz * uz) + 1e-9f;
    ux /= ul; uy /= ul; uz /= ul;
    const float wx = dy * uz - dz * uy, wy = dz * ux - dx * uz, wz = dx * uy - dy * ux;
    for (int i = 0; i < seg; i++) {
        const float a0 = (float)i / seg * 6.2831853f, a1 = (float)(i + 1) / seg * 6.2831853f;
        auto P = [&](float ax_, float ay_, float az_, float a) {
            const float c = cosf(a) * rad, s = sinf(a) * rad;
            const float nx = ux * cosf(a) + wx * sinf(a), ny = uy * cosf(a) + wy * sinf(a), nz = uz * cosf(a) + wz * sinf(a);
            return VSIn{ ax_ + ux * c + wx * s, ay_ + uy * c + wy * s, az_ + uz * c + wz * s, nx, ny, nz, r, g, b, 0, 0 };
        };
        VSIn A = P(x0, y0, z0, a0), B = P(x0, y0, z0, a1), C = P(x1, y1, z1, a0), D = P(x1, y1, z1, a1);
        v.push_back(A); v.push_back(C); v.push_back(B);
        v.push_back(B); v.push_back(C); v.push_back(D);
    }
}

// astronauta — espelho do buildAstro() do JS, frame local: +Y = "cabeça"
static ID3D11Buffer* vbufAstro; static int nAstro;
static void mkAstro() {
    std::vector<VSIn> v;
    const float SR = 0.910f, SG = 0.925f, SB = 0.957f;      // traje 0xe8ecf4
    const float GR = 0.6f, GG = 0.639f, GB = 0.690f;        // gear 0x99a3b0
    const float VR = 0.165f, VG = 0.114f, VB = 0.031f;      // visor 0x2a1d08
    addBox(v, 0, 0, 0, 0.34f, 0.46f, 0.22f, SR, SG, SB);                    // torso
    addBall(v, 0, 0.40f, 0, 0.17f, 10, 7, SR, SG, SB);                      // capacete
    addBox(v, 0, 0.40f, 0.15f, 0.20f, 0.11f, 0.07f, VR, VG, VB);            // visor
    addBox(v, 0, 0.04f, -0.19f, 0.26f, 0.34f, 0.16f, GR, GG, GB);           // mochila
    // braços inclinados ±0.4 e pernas ±0.12 em torno de Z (como no JS)
    const float at = 0.4f, lt = 0.12f, al = 0.38f / 2, ll = 0.42f / 2;
    addLimb(v, -0.24f - sinf(at) * al, 0.06f + cosf(at) * al, 0,
            -0.24f + sinf(at) * al, 0.06f - cosf(at) * al, 0, 0.05f, 8, SR, SG, SB);
    addLimb(v, 0.24f + sinf(at) * al, 0.06f + cosf(at) * al, 0,
            0.24f - sinf(at) * al, 0.06f - cosf(at) * al, 0, 0.05f, 8, SR, SG, SB);
    addLimb(v, -0.09f - sinf(lt) * ll, -0.46f + cosf(lt) * ll, 0,
            -0.09f + sinf(lt) * ll, -0.46f - cosf(lt) * ll, 0, 0.06f, 8, SR, SG, SB);
    addLimb(v, 0.09f + sinf(lt) * ll, -0.46f + cosf(lt) * ll, 0,
            0.09f - sinf(lt) * ll, -0.46f - cosf(lt) * ll, 0, 0.06f, 8, SR, SG, SB);
    nAstro = (int)v.size();
    vbufAstro = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
}

// terreno procedural — espelho do JS: grade 10x10 com relevo em +Z
static ID3D11Buffer* vbufTerr; static int nTerr;
static void mkTerrain() {
    const int N = 48;
    const float S = 10.f;
    float h[N + 1][N + 1];
    unsigned seed = 1234567;
    auto rnd = [&]() { seed = (seed * 16807) % 2147483647; return (float)seed / 2147483647.f; };
    float bx[26], by[26], br[26], bh[26];
    for (int i = 0; i < 26; i++) { bx[i] = (rnd() - 0.5f) * 9; by[i] = (rnd() - 0.5f) * 9; br[i] = 0.5f + rnd() * 2.0f; bh[i] = 0.1f + rnd() * 0.55f; }
    for (int j = 0; j <= N; j++) for (int i = 0; i <= N; i++) {
        const float x = (float)i / N * S - S / 2, y = (float)j / N * S - S / 2;
        float z = 0;
        for (int k = 0; k < 26; k++) {
            const float d = sqrtf((x - bx[k]) * (x - bx[k]) + (y - by[k]) * (y - by[k]));
            if (d < br[k]) z += bh[k] * cosf(d / br[k] * 3.14159265f / 2);
        }
        h[j][i] = z;
    }
    std::vector<VSIn> v;
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        auto Pt = [&](int i2, int j2) {
            const float x = (float)i2 / N * S - S / 2, y = (float)j2 / N * S - S / 2;
            const int il = std::max(0, i2 - 1), ir = std::min(N, i2 + 1);
            const int jd = std::max(0, j2 - 1), ju = std::min(N, j2 + 1);
            const float dzdx = (h[j2][ir] - h[j2][il]) / ((ir - il) * S / N);
            const float dzdy = (h[ju][i2] - h[jd][i2]) / ((ju - jd) * S / N);
            float nx = -dzdx, ny = -dzdy, nz = 1;
            const float l = sqrtf(nx * nx + ny * ny + nz * nz);
            return VSIn{ x, y, h[j2][i2], nx / l, ny / l, nz / l, 1, 1, 1, 0, 0 };
        };
        v.push_back(Pt(i, j)); v.push_back(Pt(i, j + 1)); v.push_back(Pt(i + 1, j));
        v.push_back(Pt(i + 1, j)); v.push_back(Pt(i, j + 1)); v.push_back(Pt(i + 1, j + 1));
    }
    nTerr = (int)v.size();
    vbufTerr = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
}

// anel plano no plano XZ (Saturno) — uv.x = fração radial p/ a textura
static void mkRing() {
    const int N = 96;
    std::vector<VSIn> v;
    for (int i = 0; i < N; i++) {
        const float a0 = (float)i / N * 6.2831853f, a1 = (float)(i + 1) / N * 6.2831853f;
        const VSIn in0 = { cosf(a0) * 1.25f, 0, sinf(a0) * 1.25f, 0,1,0, 1,1,1, 0,0 };
        const VSIn ou0 = { cosf(a0) * 2.3f, 0, sinf(a0) * 2.3f, 0,1,0, 1,1,1, 1,0 };
        const VSIn in1 = { cosf(a1) * 1.25f, 0, sinf(a1) * 1.25f, 0,1,0, 1,1,1, 0,0 };
        const VSIn ou1 = { cosf(a1) * 2.3f, 0, sinf(a1) * 2.3f, 0,1,0, 1,1,1, 1,0 };
        v.push_back(in0); v.push_back(ou0); v.push_back(in1);
        v.push_back(in1); v.push_back(ou0); v.push_back(ou1);
    }
    nRing = (int)v.size();
    vbufRing = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
}

// quad 2x2 unitário p/ billboard do glow
static void mkQuad() {
    VSIn v[] = {
        { -1,-1,0, 0,0,1, 1,1,1, 0,1 }, { 1,-1,0, 0,0,1, 1,1,1, 1,1 }, { -1,1,0, 0,0,1, 1,1,1, 0,0 },
        { -1,1,0, 0,0,1, 1,1,1, 0,0 }, { 1,-1,0, 0,0,1, 1,1,1, 1,1 }, { 1,1,0, 0,0,1, 1,1,1, 1,0 },
    };
    nQuad = 6;
    vbufQuad = mkBuf(v, sizeof(v), D3D11_BIND_VERTEX_BUFFER);
}

static void mkDepth() {
    ID3D11Texture2D* dt = nullptr;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_D32_FLOAT; td.SampleDesc.Count = 1;   // reversed-z pede depth flutuante
    td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    dev->CreateTexture2D(&td, nullptr, &dt);
    if (dsv) dsv->Release();
    dev->CreateDepthStencilView(dt, nullptr, &dsv);
    dt->Release();
}

// ---------- init / resize ----------
bool gfxInit(HWND hwnd, int w, int h) {
    W = w; H = h;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = w; sd.BufferDesc.Height = h;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    const D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT, fls, 2, D3D11_SDK_VERSION, &sd, &swap, &dev, nullptr, &ctx))) return false;
    gfxResize(w, h);
    if (!mkShader()) return false;
    mkSphere(); mkOrbits(); mkShip(); mkFlame(); mkAstro(); mkTerrain(); mkRing(); mkQuad(); mkSun();
    vbufTraj = mkBuf(nullptr, TRAJ_N * 4 * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    vbufTeth = mkBuf(nullptr, (TETH_N + 1) * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    vbufPart = mkBuf(nullptr, PMAX * 6 * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    vbufFlow = mkBuf(nullptr, FLOW_N * 6 * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    vbufGal = mkBuf(nullptr, GAL_N * 6 * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    vbufBHD = mkBuf(nullptr, (BHD_N + BHA_N) * 6 * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    vbufSunP = mkBuf(nullptr, SUNP_N * 6 * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    vbufStreak = mkBuf(nullptr, STREAK_N * 2 * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER, true);
    cbuf = mkBuf(nullptr, 176, D3D11_BIND_CONSTANT_BUFFER, true);
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    dev->CreateRasterizerState(&rd, &rsNoCull);
    D3D11_DEPTH_STENCIL_DESC dd = {};
    dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dd.DepthFunc = D3D11_COMPARISON_GREATER;   // reversed-z
    dev->CreateDepthStencilState(&dd, &dsState);
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dev->CreateDepthStencilState(&dd, &dsNoWrite);
    D3D11_BLEND_DESC bd = {};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    dev->CreateBlendState(&bd, &blendA);
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;         // aditivo (glow/atmo)
    dev->CreateBlendState(&bd, &blendAdd);
    D3D11_SAMPLER_DESC sm = {};
    sm.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sm.AddressU = sm.AddressV = sm.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sm.MaxLOD = D3D11_FLOAT32_MAX;
    dev->CreateSamplerState(&sm, &samp);
    // texturas: primeiro tenta os mapas NASA da pasta models (alta resolução),
    // depois textures/; o que faltar vira procedural
    srvBody[3] = texFromFile(L"assets\\textures\\earth\\Color Map.jpg", 4096);
    if (!srvBody[3]) srvBody[3] = texFromFile(L"assets\\textures\\earth.jpg");
    srvLights = texFromFile(L"assets\\textures\\earth\\earth_lights_4800.tif");
    srvClouds = texFromFile(L"assets\\textures\\earth\\Clouds.png");
    srvBody[9] = texFromFile(L"assets\\textures\\moon\\Moon-Color-Repaired-10800x5400.png", 4096);
    if (!srvBody[9]) srvBody[9] = texFromFile(L"assets\\textures\\moon-4k.jpg");
    if (!srvBody[9]) srvBody[9] = texFromFile(L"assets\\textures\\moon.jpg");
    for (int i = 0; i < 10; i++)
        if (!srvBody[i]) srvBody[i] = texProcedural(BODIES[i].color, BODIES[i].giant);
    srvGlow = texGlow();
    srvBH = texBH();
    srvDot = texDot();
    srvRing = texRing();
    srvMark = texMarker();
    // céu: campo estelar real do Blender Earth_HDRI; senão o domo procedural
    srvStars = texFromFile(L"assets\\textures\\earth\\Startfield_8192x4096.png", 4096);
    if (!srvStars) srvStars = texStars();
    return true;
}

void gfxResize(int w, int h) {
    if (!ctx || w < 8 || h < 8) return;
    W = w; H = h;
    ctx->OMSetRenderTargets(0, nullptr, nullptr);
    if (rtv) { rtv->Release(); rtv = nullptr; }
    if (dsv) { dsv->Release(); dsv = nullptr; }
    swap->ResizeBuffers(2, w, h, DXGI_FORMAT_UNKNOWN, 0);
    ID3D11Texture2D* back = nullptr;
    swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back);
    dev->CreateRenderTargetView(back, nullptr, &rtv);
    back->Release();
    mkDepth();
}

void gfxShutdown() {}

// ---------- desenho ----------
struct CB { Mat world, viewProj; float light[4]; float tint[4]; float camPos[4]; };
static CB cbData;
static float g_camPos[3];
// origem flutuante: tudo é desenhado relativo a (g_ox, 0, g_oz) em double —
// a milhões de unidades do Sol o float32 quantiza em dezenas de km e a nave,
// o astronauta e a trajetória tremiam/sumiam de perto
static double g_ox = 0, g_oz = 0;

static void setWorld(const Mat& w, const Mat& vp, ID3D11PixelShader* ps,
                     float tr, float tg, float tb, float ta, ID3D11ShaderResourceView* srv = nullptr,
                     ID3D11ShaderResourceView* srv2 = nullptr) {
    cbData.world = matTranspose(w); cbData.viewProj = matTranspose(vp);
    // luz = direção Sol→objeto (o Sol está em −origem no referencial flutuante)
    const double lx = w.m[12] + g_ox, ly = w.m[13], lz = w.m[14] + g_oz;
    const double ll = std::sqrt(lx * lx + ly * ly + lz * lz) + 1e-9;
    cbData.light[0] = (float)(lx / ll); cbData.light[1] = (float)(ly / ll); cbData.light[2] = (float)(lz / ll); cbData.light[3] = 0;
    cbData.tint[0] = tr; cbData.tint[1] = tg; cbData.tint[2] = tb; cbData.tint[3] = ta;
    cbData.camPos[0] = g_camPos[0]; cbData.camPos[1] = g_camPos[1]; cbData.camPos[2] = g_camPos[2]; cbData.camPos[3] = 0;
    D3D11_MAPPED_SUBRESOURCE ms;
    ctx->Map(cbuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
    memcpy(ms.pData, &cbData, sizeof cbData);
    ctx->Unmap(cbuf, 0);
    ctx->PSSetShader(ps, nullptr, 0);
    ID3D11ShaderResourceView* srvs[2] = { srv, srv2 };
    ctx->PSSetShaderResources(0, srv2 ? 2 : 1, srvs);
    ctx->PSSetSamplers(0, 1, &samp);
}

static void draw(ID3D11Buffer* vb, int n, D3D11_PRIMITIVE_TOPOLOGY top, const Mat& world, const Mat& vp,
                 ID3D11PixelShader* ps, float tr = 1, float tg = 1, float tb = 1, float ta = 1,
                 ID3D11ShaderResourceView* srv = nullptr, ID3D11ShaderResourceView* srv2 = nullptr) {
    const UINT stride = sizeof(VSIn), off = 0;
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &off);
    ctx->IASetPrimitiveTopology(top);
    setWorld(world, vp, ps, tr, tg, tb, ta, srv, srv2);
    ctx->Draw(n, 0);
}

static void drawIdx(ID3D11Buffer* vb, ID3D11Buffer* ib, int n, const Mat& world, const Mat& vp,
                    ID3D11PixelShader* ps, float tr = 1, float tg = 1, float tb = 1, float ta = 1,
                    ID3D11ShaderResourceView* srv = nullptr, ID3D11ShaderResourceView* srv2 = nullptr) {
    const UINT stride = sizeof(VSIn), off = 0;
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &off);
    ctx->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    setWorld(world, vp, ps, tr, tg, tb, ta, srv, srv2);
    ctx->DrawIndexed(n, 0, 0);
}

// ---------- câmera — estados suavizados (como camTarget/camDir do JS) ----------
static double g_camTgt[3] = { 0, 0, 0 };     // alvo da câmera orbital (cena, double)
static bool g_camInit = false;
static float g_camDir[3] = { 1, 0, 0 };
static Mat g_vp;
static float g_astroW[3];                      // posição mundial do astronauta
static bool g_astroVis = false;
void gfxCamDir(float* d) { d[0] = g_camDir[0]; d[1] = g_camDir[1]; d[2] = g_camDir[2]; }
void gfxCamPos(double* p) { p[0] = g_camPos[0] + g_ox; p[1] = g_camPos[1]; p[2] = g_camPos[2] + g_oz; }

// projeta ponto de mundo p/ tela — false se atrás da câmera (p/ HUD do vidro)
bool gfxProject(double wx, double wy, double wz, float* sx, float* sy) {
    const float vx = (float)(wx - g_ox), vy = (float)wy, vz = (float)(wz - g_oz);
    float cx = vx * g_vp.m[0] + vy * g_vp.m[4] + vz * g_vp.m[8] + g_vp.m[12];
    float cy = vx * g_vp.m[1] + vy * g_vp.m[5] + vz * g_vp.m[9] + g_vp.m[13];
    float cw = vx * g_vp.m[3] + vy * g_vp.m[7] + vz * g_vp.m[11] + g_vp.m[15];
    if (cw <= 1e-6f) return false;
    *sx = (cx / cw * 0.5f + 0.5f) * W;
    *sy = (0.5f - cy / cw * 0.5f) * H;
    return true;
}

// ---------- partículas de exaustão (spawnParticles/stepParticles do JS) ----------
struct Part { double x, y, z; float vx, vy, vz, life; };
static Part g_part[PMAX];
static int g_pNext = 0;
static double g_pAcc = 0;
static double g_dashAnim = 0;      // offset animado dos traços (dashAnim do JS)
static double g_flowOff = 0;       // offset dos pontos fluindo (flowOff do JS)
static unsigned g_rnd = 987654;
static float frand() { g_rnd = g_rnd * 1664525u + 1013904223u; return (g_rnd >> 9) / 8388608.f; }
static void stepParticles(double dt) {
    for (auto& p : g_part) {
        if (p.life <= 0) continue;
        p.life -= (float)dt;
        p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt;
    }
}

void gfxFrame(double dt) {
    bhAnimT += (float)dt;                                     // rotação do disco do BH em tempo real
    const double px_ = st.pos.x * SC, pz_ = st.pos.z * SC;   // nave (cena)
    const Body& prim = BODIES[st.primaryId];
    const Vec3 relR = relTo_r(st.primaryId);
    const Vec3 relV = relTo_v(st.primaryId);

    // ---------- alvo da câmera orbital + origem flutuante ----------
    const bool camCockpit = st.cockpit && !st.over, camHelmet = !camCockpit && st.helmet && st.eva;
    if (!camCockpit && !camHelmet) {
        // autoCam enquadra planeta+nave nas fases locais
        double ftx = px_, ftz = pz_;
        if (camFocus >= 0) { ftx = BP[camFocus].x * SC; ftz = BP[camFocus].z * SC; }
        static const char* FIT[] = { "pre", "count", "ascent", "coastApo", "circ", "orbit", "tWait", "landed" };
        bool fit = st.autoCam && camFocus < 0 && prim.solid;
        if (fit) {
            fit = false;
            for (auto f : FIT) if (st.phase == f) { fit = true; break; }
        }
        static float g_reframe = 0; static bool g_fitPrev = false;
        if (fit != g_fitPrev) { g_reframe = 1.0f; g_fitPrev = fit; }
        if (g_reframe > 0) g_reframe -= (float)dt;
        if (fit) {
            const double cx_ = BP[st.primaryId].x * SC, cz_ = BP[st.primaryId].z * SC;
            const double d = std::hypot(px_ - cx_, pz_ - cz_);
            const double want = (d * 0.62 + prim.r * SC) / 0.5;
            camDist += (want - camDist) * (1 - exp(-dt * 2));
            ftx = px_ + (cx_ - px_) * 0.45; ftz = pz_ + (cz_ - pz_) * 0.45;
        }
        camPitch = std::max(-1.55, std::min(1.55, camPitch));
        camDist = std::max(0.02, std::min(3e17, camDist));   // zoom-out p/ ver faróis e o disco da Via Láctea
        if (!g_camInit) { g_camInit = true; g_camTgt[0] = ftx; g_camTgt[2] = ftz; }
        const double k = 1 - exp(-dt * 4);
        g_camTgt[0] += (ftx - g_camTgt[0]) * k;
        g_camTgt[2] += (ftz - g_camTgt[2]) * k;
        // a suavização segue um alvo que, em warp alto, anda milhares de km por
        // quadro — sem limite o foco ficava para trás e nave/planeta saíam da
        // tela ("perdida"). O atraso nunca passa de 6% da distância da câmera
        const double lgx = ftx - g_camTgt[0], lgz = ftz - g_camTgt[2], lg = std::hypot(lgx, lgz);
        const double lim = g_reframe > 0 ? camDist * 2 : camDist * 0.06;
        if (lg > lim) { g_camTgt[0] = ftx - lgx / lg * lim; g_camTgt[2] = ftz - lgz / lg * lim; }
        g_ox = g_camTgt[0]; g_oz = g_camTgt[2];
    } else { g_ox = px_; g_oz = pz_; }
    const double OX = g_ox, OZ = g_oz;
    const float spx = (float)(px_ - OX), spz = (float)(pz_ - OZ);   // nave no referencial flutuante
    auto RX = [&](double wx) { return (float)(wx - OX); };
    auto RZ = [&](double wz) { return (float)(wz - OZ); };

    // direção de referência da nave (mesma regra do JS)
    Vec3 dir;
    if (st.thrCmd > 0) dir = st.thrustDir;
    else if (st.sas || st.burnMode == "free") dir = st.freeDir;
    else if (relV.lenSq() > 1) dir = relV.normed();
    else dir = Vec3(relR.x, relR.y, relR.z).normed();
    if (st.warpV > 0.01) dir = st.warpDir;   // em dobra o nariz segue o rumo da bolha
    const float dl = sqrtf((float)(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z)) + 1e-9f;
    float dx = (float)(dir.x / dl), dy = (float)(dir.y / dl), dz = (float)(dir.z / dl);
    if (fabsf(dy) > 0.95f) { dy = 0.95f * (dy < 0 ? -1 : 1); const float hl = sqrtf(dx * dx + dz * dz) + 1e-9f; dx *= sqrtf(1 - dy * dy) / hl; dz *= sqrtf(1 - dy * dy) / hl; }

    static const float shipBig = getenv("SPACE_SHIPBIG") ? (float)atof(getenv("SPACE_SHIPBIG")) : 1.f;
    const float shipScale = std::max(0.05f, std::min(6.f, (float)camDist * 0.011f)) * shipBig;
    // base de observação: nariz (localX) → dir · topo (localY) ≈ +Y do mundo
    // asa = normalize(dir × +Y) · topo = asa × dir  — ortonormal, sem barriga p/ cima
    const float s_ = sqrtf(dx * dx + dz * dz) + 1e-9f;
    const float bx0 = dx, by0 = dy, bz0 = dz;                       // localX → dir
    const float bx2 = -dz / s_, by2 = 0, bz2 = dx / s_;             // localZ → dir × +Y
    const float bx1 = -dx * dy / s_, by1 = s_, bz1 = -dy * dz / s_; // localY → asa × dir ≈ +Y
    const float shx = spx + dx * shipScale * 1.9f;
    const float shy = dy * shipScale * 1.9f;
    const float shz = spz + dz * shipScale * 1.9f;
    Mat shipW = matBasis(bx0, by0, bz0, bx1, by1, bz1, bx2, by2, bz2, shx, shy, shz);
    shipW = matMul(matScale(shipScale), shipW);

    // astronauta — deriva lenta ao lado da nave (coords locais do JS: y=cabeça)
    float aLx = 0, aLy = 0, aLz = 0;
    Mat astroW = matIdent();
    if (st.eva) {
        const float et = (float)(st.met * 0.07);
        const float jx = 2.1f + sinf(et * 0.9f) * 0.7f;
        const float jy = 0.4f + sinf(et * 0.61f + 1.3f) * 0.8f;
        const float jz = sinf(et * 0.73f + 0.4f) * 1.2f;
        // mapa de frames: js(x,y,z) → meu local (y,z,x) — nariz continua +X
        aLx = jy; aLy = jz; aLz = jx;
        const Mat rot = matMul(matRotX(sinf(et * 0.31f) * 0.2f),
                        matMul(matRotY(sinf(et * 0.4f) * 0.25f), matRotZ(et * 0.5f)));
        astroW = matMul(rot, matTrans(aLx, aLy, aLz));
        astroW = matMul(astroW, shipW);
        // posição mundial p/ câmera do capacete
        g_astroW[0] = astroW.m[12]; g_astroW[1] = astroW.m[13]; g_astroW[2] = astroW.m[14];
    }
    g_astroVis = st.eva && !st.helmet;

    // ---------- câmera ----------
    float ex, ey, ez, tx, ty, tz;
    bool billboard = false;
    if (camCockpit) {
        // visão do piloto — olha p/ freeDir/modo/velocidade, suavizado
        Vec3 lk;
        const Vec3& rr = relR;
        if (st.sas || st.burnMode == "free") lk = st.freeDir;
        else if (st.burnMode == "retro") lk = relV.lenSq() > 1 ? Vec3(relV.x, relV.y, relV.z).negate() : Vec3(-rr.x, -rr.y, -rr.z);
        else if (st.burnMode == "radIn") lk = Vec3(-rr.x, -rr.y, -rr.z);
        else if (st.burnMode == "radOut") lk = Vec3(rr.x, rr.y, rr.z);
        else if (st.thrCmd > 0) lk = st.thrustDir;
        else lk = relV.lenSq() > 1 ? relV : rr;
        lk.y = 0; lk.norm();
        if (lk.lenSq() < 1e-6) lk.set(1, 0, 0);
        const float k = 1.f - expf(-(float)dt * 3.2f);
        const float dot = g_camDir[0] * (float)lk.x + g_camDir[2] * (float)lk.z;
        if (dot < -0.95f) { g_camDir[0] = (float)lk.x; g_camDir[1] = 0; g_camDir[2] = (float)lk.z; }
        else {
            g_camDir[0] += ((float)lk.x - g_camDir[0]) * k;
            g_camDir[1] += ((float)lk.y - g_camDir[1]) * k;
            g_camDir[2] += ((float)lk.z - g_camDir[2]) * k;
            const float l = sqrtf(g_camDir[0] * g_camDir[0] + g_camDir[2] * g_camDir[2]) + 1e-9f;
            g_camDir[0] /= l; g_camDir[2] /= l;
        }
        ex = spx; ey = 0.02f; ez = spz;
        tx = ex + g_camDir[0]; ty = ey + g_camDir[1]; tz = ez + g_camDir[2];
    } else if (camHelmet) {
        // visão do capacete — st.evaYaw/evaPitch ajustados pelo input
        ex = g_astroW[0]; ey = g_astroW[1] + shipScale * 0.45f; ez = g_astroW[2];
        const float cy_ = cosf((float)st.evaPitch);
        tx = ex + sinf((float)st.evaYaw) * cy_;
        ty = ey + sinf((float)st.evaPitch);
        tz = ez + cosf((float)st.evaYaw) * cy_;
        g_camDir[0] = tx - ex; g_camDir[1] = ty - ey; g_camDir[2] = tz - ez;
    } else {
        // câmera orbital — o alvo (já suavizado) é a própria origem flutuante
        const float cp = cosf((float)camPitch), sp_ = sinf((float)camPitch);
        ex = (float)camDist * cp * cosf((float)camYaw);
        ey = (float)camDist * sp_;
        ez = (float)camDist * cp * sinf((float)camYaw);
        tx = 0; ty = 0; tz = 0;
        billboard = true;
        g_camDir[0] = tx - ex; g_camDir[1] = ty - ey; g_camDir[2] = tz - ez;
        const float l = sqrtf(g_camDir[0] * g_camDir[0] + g_camDir[2] * g_camDir[2]) + 1e-9f;
        g_camDir[0] /= l; g_camDir[1] /= l; g_camDir[2] /= l;
    }
    g_camPos[0] = ex; g_camPos[1] = ey; g_camPos[2] = ez;

    const float zn = std::max(0.005f, (float)camDist * 1e-4f);
    const float zf = std::max(1e10f, (float)camDist * 1e5f);
    const Mat view = matLook(ex, ey, ez, tx, ty, tz);
    const Mat proj = matPersp(1.0f, (float)W / H, zn, zf);
    const Mat vp = matMul(view, proj);
    g_vp = vp;
    // eixos da câmera p/ billboards
    float rvx, rvz, uvx, uvy, uvz;
    if (billboard) {
        const float cp = cosf((float)camPitch), sp_ = sinf((float)camPitch);
        rvx = -sinf((float)camYaw); rvz = cosf((float)camYaw);
        uvx = -sp_ * cosf((float)camYaw); uvy = cp; uvz = -sp_ * sinf((float)camYaw);
    } else {
        // cabine/capacete: eixos derivados do olhar (right=up×f, up=f×right)
        const float fx_ = tx - ex, fy_ = ty - ey, fz_ = tz - ez;
        const float fl = sqrtf(fx_ * fx_ + fy_ * fy_ + fz_ * fz_) + 1e-9f;
        rvx = fz_ / fl; rvz = -fx_ / fl;
        uvx = -fx_ * fy_ / (fl * fl);
        uvy = (fx_ * fx_ + fz_ * fz_) / (fl * fl);
        uvz = -fy_ * fz_ / (fl * fl);
        const float ul = sqrtf(uvx * uvx + uvy * uvy + uvz * uvz) + 1e-9f;
        uvx /= ul; uvy /= ul; uvz /= ul;
    }

    const float clear[4] = { getenv("DBGCLR") ? 1.f : 0.004f, 0.006f, getenv("DBGCLR") ? 0.f : 0.018f, 1 };
    ctx->OMSetRenderTargets(1, &rtv, dsv);
    ctx->ClearRenderTargetView(rtv, clear);
    ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 0, 0);
    D3D11_VIEWPORT vpd = { 0, 0, (float)W, (float)H, 0, 1 };
    ctx->RSSetViewports(1, &vpd);
    ctx->RSSetState(rsNoCull);
    ctx->OMSetDepthStencilState(dsState, 0);
    const float bf[4] = { 0, 0, 0, 0 };
    ctx->OMSetBlendState(blendA, bf, ~0u);
    ctx->IASetInputLayout(layout);
    ctx->VSSetShader(vs, nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, &cbuf);
    ctx->PSSetConstantBuffers(0, 1, &cbuf);

    // domo celeste — esfera interna texturizada centrada na câmera, sempre
    // atrás de tudo (desenhada primeiro, sem escrever depth). Raio pequeno:
    // em escalas astronômicas um domo de ~1e9 quantizaria os vértices em
    // centenas de unidades → frestas pretas tremendo; centrado na câmera e
    // sem depth-write, o raio físico é irrelevante — só precisa cobrir a
    // tela (entre zn e zf) e manter precisão fp32.
    {
        const float rd = std::max(zn * 2.f, std::min(zf * 0.4f, 2e6f));
        const Mat w = matMul(matScale(rd), matTrans(ex, ey, ez));
        ctx->OMSetDepthStencilState(dsNoWrite, 0);
        drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, psTexFlat, 1, 1, 1, 1, srvStars);
        ctx->OMSetDepthStencilState(dsState, 0);
        if (gfxSkyOnly || getenv("DBGDOME")) return;   // abertura · isola o domo p/ depurar
    }

    // corpos (texturizados, lit; sol emissivo flat)
    for (int i = 0; i < 10; i++) {
        const Body& b = BODIES[i];
        const float px = RX(BP[i].x * SC), pz = RZ(BP[i].z * SC);
        const float br = (float)(b.r * SC);
        const float rDraw = std::max(br, (float)camDist * (i == 0 ? 0.02f : 0.0055f));
        const float rotA = (float)(b.rot * st.clock);
        const Mat w = matMul(matMul(matScale(rDraw), matRotY(rotA)), matTrans(px, 0, pz));
        const float tr = ((b.color >> 16) & 255) / 255.f, tg = ((b.color >> 8) & 255) / 255.f, tb = (b.color & 255) / 255.f;
        if (i == 3 && srvLights)   // Terra: mapa diurno + luzes noturnas no t1
            drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, psEarth, tr, tg, tb, 1, srvBody[i], srvLights);
        else if (i == 0 && !g_sunParts.empty()) {
            // Sol — modelo GLB texturizado (núcleo opaco + corona alpha)
            for (auto& pt : g_sunParts) {
                if (pt.blend) ctx->OMSetDepthStencilState(dsNoWrite, 0);
                draw(pt.vb, pt.n, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, w, vp,
                     psTexFlat, 1, 1, 1, 1, pt.srv);
                if (pt.blend) ctx->OMSetDepthStencilState(dsState, 0);
            }
        } else
            drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, i == 0 ? psFlat : psTex, tr, tg, tb, 1, srvBody[i]);

        // erupções solares — escalam com o disco DESENHADO (rDraw), então
        // continuam visíveis com zoom mesmo além do raio real; só somem quando
        // o Sol vira um pontinho (<~0,8% da distância da câmera). 5 sítios de
        // erupção ciclam entre dormência e atividade: faíscas balísticas
        // subindo e caindo + nuvens de plasma lentas + brasas cintilantes na
        // superfície. Aditivo, sem depth-write (o que está do lado de trás da
        // estrela é ocluído pela esfera opaca).
        if (i == 0 && rDraw >= (float)camDist * 0.008f) {
            D3D11_MAPPED_SUBRESOURCE mp;
            if (SUCCEEDED(ctx->Map(vbufSunP, 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) {
                VSIn* gp = (VSIn*)mp.pData;
                int np = 0;
                auto h1 = [](unsigned x) {           // hash determinístico 0..1
                    x = x * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
                    return (float)(x & 0xffffff) / 16777216.f;
                };
                auto emitQ = [&](float fx, float fy, float fz, float s, float cr, float cg, float cb) {
                    if (np + 6 > SUNP_N * 6) return;
                    const float qrx = rvx * s, qrz = rvz * s, qux = uvx * s, quy = uvy * s, quz = uvz * s;
                    gp[np++] = { fx - qrx - qux, fy - quy, fz - qrz - quz, 0,1,0, cr,cg,cb, 0,1 };
                    gp[np++] = { fx + qrx - qux, fy - quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                    gp[np++] = { fx - qrx + qux, fy + quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                    gp[np++] = { fx + qrx + qux, fy + quy, fz + qrz + quz, 0,1,0, cr,cg,cb, 1,0 };
                    gp[np++] = { fx + qrx - qux, fy - quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                    gp[np++] = { fx - qrx + qux, fy + quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                };
                const float rd2 = rDraw * 1.02f;                 // levemente fora do disco desenhado
                for (int s = 0; s < 5; s++) {                    // sítios de erupção
                    const float ph = h1(s * 7 + 1) * 6.2832f + bhAnimT * 0.015f;   // deriva lenta
                    const float ct = h1(s * 7 + 2) * 1.6f - 0.8f;  // mais sítios nos trópicos
                    const float stt = sqrtf(std::max(0.f, 1.f - ct * ct));
                    const float Sx = stt * cosf(ph), Sy = ct, Sz = stt * sinf(ph);
                    const float period = 7.f + 5.f * h1(s * 7 + 3);
                    const float cyc = fmodf(bhAnimT / period + h1(s * 7 + 4), 1.f);
                    if (cyc > 0.5f) continue;                    // sítio dormindo
                    const float env = cyc < 0.08f ? cyc / 0.08f
                                    : cyc > 0.42f ? (0.5f - cyc) / 0.08f : 1.f;
                    // base tangente ao sítio
                    const float Tx = -Sz, Tz = Sx;               // T = S × Y (horizontal)
                    const float Bx = Sy * Tz, By = Sz * Tx - Sx * Tz, Bz = -Sy * Tx;
                    for (int p = 0; p < 56; p++) {               // faíscas balísticas
                        const float sd = h1(s * 9176 + p * 3), sd2 = h1(s * 9176 + p * 3 + 1), sd3 = h1(s * 9176 + p * 3 + 2);
                        const float life = fmodf(bhAnimT / (1.3f + 1.1f * sd) + sd2 * 9.17f, 1.f);
                        const float y = 4.f * life * (1.f - life);               // parábola: sobe e desce
                        const float hMax = rd2 * (0.05f + 0.20f * sd3);
                        const float lat = (sd - 0.5f) * 0.14f * life * rd2;
                        const float lat2 = (sd2 - 0.5f) * 0.14f * life * rd2;
                        const float rr2 = rd2 + hMax * y;
                        const float fx = px + Sx * rr2 + Tx * lat + Bx * lat2;
                        const float fy = Sy * rr2 + By * lat2;
                        const float fz = pz + Sz * rr2 + Tz * lat + Bz * lat2;
                        const float fade = env * (life < 0.45f ? 1.f : (1.f - life) * 1.8f);
                        const float br2 = fade * (0.8f + 0.7f * sd3);
                        const float sz = std::max(rd2 * (0.006f + 0.012f * sd), (float)camDist * 0.0006f);
                        emitQ(fx, fy, fz, sz, 1.35f * br2, (0.78f - 0.48f * life) * br2, (0.26f - 0.22f * life) * br2);
                    }
                    for (int p = 0; p < 8; p++) {                // plumas — nuvens lentas subindo
                        const float sd = h1(s * 5449 + p * 11);
                        const float life = fmodf(bhAnimT / (3.5f + 2.f * sd) + sd * 3.1f, 1.f);
                        const float rr2 = rd2 * (0.99f + 0.17f * life);
                        const float lat = (sd - 0.5f) * 0.08f * rd2;
                        const float fx = px + Sx * rr2 + Tx * lat;
                        const float fy = Sy * rr2;
                        const float fz = pz + Sz * rr2 + Tz * lat;
                        const float fade = env * (life < 0.15f ? life / 0.15f : 1.f - (life - 0.15f) / 0.85f) * 0.55f;
                        emitQ(fx, fy, fz, rd2 * (0.04f + 0.09f * life), 1.15f * fade, 0.5f * fade, 0.13f * fade);
                    }
                }
                for (int p = 0; p < 100; p++) {                  // brasas — cintilação + vento
                    const float sd = h1(40000 + p * 5), sd2 = h1(40000 + p * 5 + 1), sd3 = h1(40000 + p * 5 + 2);
                    const float ph2 = sd * 6.2832f, ct2 = sd2 * 2.f - 1.f;
                    const float st2 = sqrtf(std::max(0.f, 1.f - ct2 * ct2));
                    const float life = fmodf(bhAnimT / (6.f + 6.f * sd3) + sd * 5.f, 1.f);
                    const float rr2 = rd2 * (0.99f + 0.5f * life);              // deriva p/ fora
                    const float fx = px + st2 * cosf(ph2) * rr2;
                    const float fy = ct2 * rr2;
                    const float fz = pz + st2 * sinf(ph2) * rr2;
                    const float tw = 0.5f + 0.5f * sinf(bhAnimT * (2.f + 3.f * sd) + sd2 * 40.f);
                    const float fade = (1.f - life) * tw * 0.45f;
                    const float sz = std::max(rd2 * 0.005f, (float)camDist * 0.0005f);
                    emitQ(fx, fy, fz, sz, 1.1f * fade, 0.55f * fade, 0.16f * fade);
                }
                ctx->Unmap(vbufSunP, 0);
                ctx->OMSetDepthStencilState(dsNoWrite, 0);
                ctx->OMSetBlendState(blendAdd, bf, ~0u);
                draw(vbufSunP, np, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, matIdent(), vp,
                     psTexFlat, 1, 1, 1, 1, srvGlow);
                ctx->OMSetBlendState(blendA, bf, ~0u);
                ctx->OMSetDepthStencilState(dsState, 0);
            }
        }
        if (b.parent >= 0 && gfxShowOrbits) {
            const float ax = RX(BP[b.parent].x * SC), az = RZ(BP[b.parent].z * SC);
            const Mat wo = matMul(matScale((float)(b.a * SC)), matTrans(ax, 0, az));
            // órbita pontilhada e suave — clareada p/ o tom não sumir no fundo
            draw(vbufOrbit[i], nOrbit, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP, wo, vp, psDash,
                0.35f + tr * 0.65f, 0.35f + tg * 0.65f, 0.35f + tb * 0.65f, 0.55f);
        }
    }

    // faróis de dobra — destinos fora do sistema solar (esfera emissiva + halo
    // aditivo). Mínimo angular como os corpos: de longe viram um ponto de luz.
    for (int i = 0; i < N_WARP_DESTS; i++) {
        const WarpDest& d = WARP_DESTS[i];
        if (d.bodyId >= 0) continue;
        const float px = RX(std::cos(d.ang) * d.dist * SC), pz = RZ(std::sin(d.ang) * d.dist * SC);
        const float distC = std::max(1.f, std::sqrt(px * px + pz * pz));
        if (d.horiz > 0) {
            // buraco negro: esfera-sombra que oclui as estrelas atrás + quad
            // aditivo com disco de acreção, anel de fótons e arco lensado.
            // Escala "colossal": até ~10× o real conforme a nave se aproxima —
            // travada para a sombra nunca engolfar a nave visualmente
            const double bx = std::cos(d.ang) * d.dist, bz = std::sin(d.ang) * d.dist;
            const double dShip = std::sqrt((st.pos.x - bx) * (st.pos.x - bx) +
                                           (st.pos.z - bz) * (st.pos.z - bz));
            const double rShReal = d.horiz * 2.6;
            const double vScale = std::min(10.0, std::max(1.0, dShip / (rShReal * 1.15)));
            const float rSh = std::max((float)(rShReal * vScale * SC), (float)camDist * 0.004f);
            drawIdx(vbufSphere, ibufSphere, nSphereIdx,
                    matMul(matScale(rSh), matTrans(px, 0, pz)), vp, psFlat, 0.02f, 0.02f, 0.03f, 1);
            const float rd2 = std::max((float)(d.rVis * vScale * SC), (float)camDist * 0.018f);
            Mat q = matIdent();
            q.m[0] = rvx * rd2; q.m[4] = uvx * rd2;
            q.m[1] = 0;         q.m[5] = uvy * rd2;
            q.m[2] = rvz * rd2; q.m[6] = uvz * rd2;
            q.m[12] = px; q.m[14] = pz;
            ctx->OMSetDepthStencilState(dsNoWrite, 0);
            ctx->OMSetBlendState(blendAdd, bf, ~0u);
            draw(vbufQuad, nQuad, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, q, vp, psTexFlat, 1, 1, 1, 1, srvBH);
            // disco de acreção em partículas — plasma em órbita kepleriana
            // diferencial (dentro gira mais rápido), temperatura por raio e
            // Doppler pelo lado da tela; os arcos de partículas em cima e
            // embaixo da sombra imitam a face de trás do disco dobrada pela
            // lente gravitacional (o "capacete" do Gargantua)
            if (dShip < 5e9) {
                D3D11_MAPPED_SUBRESOURCE mp;
                if (SUCCEEDED(ctx->Map(vbufBHD, 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) {
                    VSIn* gp = (VSIn*)mp.pData;
                    int np = 0;
                    const double rIn = rShReal * 1.02 * vScale * SC, rOut = d.rVis * 1.1 * vScale * SC;
                    const double wx0 = bx * SC, wz0 = bz * SC;      // centro (coords-mundo)
                    for (int i = 0; i < BHD_N; i++) {
                        const float h = i * 0.61803398875f - floorf(i * 0.61803398875f);
                        const float h2 = i * 0.7548776662f - floorf(i * 0.7548776662f);
                        const double qq = pow((double)i / BHD_N, 1.6);         // denso dentro
                        const double pr = rIn + (rOut - rIn) * qq;
                        const double om = 2.2 * pow(rIn / pr, 1.5);            // ω ∝ r^-3/2 (Kepler)
                        const double a = i * 2.39996323 + bhAnimT * om;
                        const double ca = std::cos(a), sa = std::sin(a);
                        // base do plano do disco (normal (0,0.927,0.375)):
                        // T=(1,0,0), B=(0,0.375,-0.927) + espessura na normal
                        const double th = (h2 - 0.5) * pr * 0.10;
                        const double ox = pr * ca;
                        const double oy = pr * sa * 0.375 + th * 0.927;
                        const double oz = -pr * sa * 0.927 + th * 0.375;
                        const float fx = RX(wx0 + ox), fy = (float)oy, fz = RZ(wz0 + oz);
                        // temperatura: branco-quente dentro → laranja → vermelho
                        const float dop = (ox * rvx + oz * rvz) < 0 ? 1.7f : 0.55f;
                        const float br = (float)(1.5 - qq) * dop;
                        const float cr = (1.0f - 0.38f * (float)qq) * br;
                        const float cg = (0.95f - 0.65f * (float)qq) * br;
                        const float cb = (0.90f - 0.80f * (float)qq) * br;
                        const float s = std::max((float)(pr * (0.012 + 0.030 * h)), (float)camDist * 0.0008f);
                        const float qrx = rvx * s, qrz = rvz * s, qux = uvx * s, quy = uvy * s, quz = uvz * s;
                        gp[np++] = { fx - qrx - qux, fy - quy, fz - qrz - quz, 0,1,0, cr,cg,cb, 0,1 };
                        gp[np++] = { fx + qrx - qux, fy - quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                        gp[np++] = { fx - qrx + qux, fy + quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                        gp[np++] = { fx + qrx - qux, fy - quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                        gp[np++] = { fx - qrx + qux, fy + quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                        gp[np++] = { fx + qrx + qux, fy + quy, fz + qrz + quz, 0,1,0, cr,cg,cb, 1,0 };
                    }
                    // arcos lensados — anel no plano da tela ao redor da sombra,
                    // só os trechos de cima e de baixo (a lente dobra a face
                    // de trás do disco por sobre o horizonte)
                    for (int i = 0; i < BHA_N; i++) {
                        const float t = i * (6.2831853f / BHA_N);
                        const float st2 = sinf(t);
                        if (fabsf(st2) < 0.55f) continue;
                        const float h = i * 0.61803398875f - floorf(i * 0.61803398875f);
                        const float rr2 = rSh * (1.02f + 0.10f * h);
                        const float ox = cosf(t) * rr2, oy = st2 * rr2;
                        const float fx = RX(wx0 + ox * rvx + oy * uvx);
                        const float fy = oy * uvy;
                        const float fz = RZ(wz0 + ox * rvz + oy * uvz);
                        const float br = 0.55f + 0.55f * fabsf(st2);
                        const float cr = 1.0f * br, cg = 0.72f * br, cb = 0.40f * br;
                        const float s = std::max(rSh * 0.045f, (float)camDist * 0.001f);
                        const float qrx = rvx * s, qrz = rvz * s, qux = uvx * s, quy = uvy * s, quz = uvz * s;
                        gp[np++] = { fx - qrx - qux, fy - quy, fz - qrz - quz, 0,1,0, cr,cg,cb, 0,1 };
                        gp[np++] = { fx + qrx - qux, fy - quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                        gp[np++] = { fx - qrx + qux, fy + quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                        gp[np++] = { fx + qrx - qux, fy - quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                        gp[np++] = { fx - qrx + qux, fy + quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                        gp[np++] = { fx + qrx + qux, fy + quy, fz + qrz + quz, 0,1,0, cr,cg,cb, 1,0 };
                    }
                    ctx->Unmap(vbufBHD, 0);
                    draw(vbufBHD, np, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, matIdent(), vp,
                         psFlow, 1, 1, 1, 0.9f, srvDot);
                }
            }
            ctx->OMSetBlendState(blendA, bf, ~0u);
            ctx->OMSetDepthStencilState(dsState, 0);
            continue;
        }
        const float rDraw = std::max((float)(d.rVis * SC), distC * 0.009f);
        const float tr = ((d.color >> 16) & 255) / 255.f, tg = ((d.color >> 8) & 255) / 255.f, tb = (d.color & 255) / 255.f;
        const Mat w = matMul(matScale(rDraw), matTrans(px, 0, pz));
        drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, psFlat, tr, tg, tb, 1);
        Mat q = matIdent();
        const float gs = rDraw * 6.f;
        q.m[0] = rvx * gs; q.m[4] = uvx * gs;
        q.m[1] = 0;        q.m[5] = uvy * gs;
        q.m[2] = rvz * gs; q.m[6] = uvz * gs;
        q.m[12] = px; q.m[14] = pz;
        ctx->OMSetDepthStencilState(dsNoWrite, 0);
        ctx->OMSetBlendState(blendAdd, bf, ~0u);
        draw(vbufQuad, nQuad, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, q, vp, psTexFlat, tr, tg, tb, 0.75f, srvGlow);
        ctx->OMSetBlendState(blendA, bf, ~0u);
        ctx->OMSetDepthStencilState(dsState, 0);
    }

    // anéis de referência — órbita heliocêntrica de Plutão e círculo de
    // aproximação ao redor de cada farol (aparecem conforme o zoom se aproxima,
    // como as órbitas dos planetas); respeitam o toggle LINHAS ORBITAIS
    if (gfxShowOrbits) {
        for (int i = 0; i < N_WARP_DESTS; i++) {
            const WarpDest& d = WARP_DESTS[i];
            if (d.bodyId >= 0) continue;
            const float tr = ((d.color >> 16) & 255) / 255.f, tg = ((d.color >> 8) & 255) / 255.f, tb = (d.color & 255) / 255.f;
            if (d.mu < 1e18) {   // Plutão: órbita ao redor do Sol como os planetas
                const Mat wo = matScale((float)(d.dist * SC));
                draw(vbufOrbit[0], nOrbit, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP, wo, vp, psDash,
                     0.3f + tr * 0.7f, 0.3f + tg * 0.7f, 0.3f + tb * 0.7f, 0.5f);
            }
            // círculo de aproximação ao redor do farol — mesmo raio do
            // desengate real (warpSafeR inclui o piso térmico das estrelas)
            const float bx = RX(std::cos(d.ang) * d.dist * SC), bz = RZ(std::sin(d.ang) * d.dist * SC);
            const double rApr = warpSafeR(d);
            const Mat wc = matMul(matScale((float)(rApr * SC)), matTrans(bx, 0, bz));
            draw(vbufOrbit[0], nOrbit, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP, wc, vp, psDash,
                 0.25f + tr * 0.7f, 0.25f + tg * 0.7f, 0.25f + tb * 0.7f, 0.3f);
        }
        // Via Láctea — a ~26,7 mil al o centro galáctico é o farol WARP_DESTS[8];
        // em zoom interestelar desenhamos o disco como micro-partículas finas
        // (mais densas ao centro, como a galáxia vista de cima), um anel de
        // partículas marcando o limite do disco (~55 mil al) e a órbita do Sol
        // em linha tracejada — a mesma linguagem das órbitas planetárias
        const WarpDest& gc = WARP_DESTS[8];                     // "centro"
        const double gx0 = std::cos(gc.ang) * gc.dist * SC, gz0 = std::sin(gc.ang) * gc.dist * SC;
        draw(vbufOrbit[0], nOrbit, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP,
             matMul(matScale((float)(gc.dist * SC)), matTrans(RX(gx0), 0, RZ(gz0))), vp, psDash,
             0.6f, 0.68f, 0.8f, 0.30f);
        if (camDist > 4e14) {   // o disco só entra no quadro a partir de ~40 al de vista
            const double RG = 5.5e4 * LY_M * SC;               // raio do disco
            const float gs0 = (float)camDist * 0.004f;
            D3D11_MAPPED_SUBRESOURCE ms;
            ctx->Map(vbufGal, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
            VSIn* gd = (VSIn*)ms.pData;
            int ng = 0;
            const int NDISC = 720, NEDGE = GAL_N - NDISC;      // disco + anel de limite
            for (int i = 0; i < GAL_N; i++) {
                const bool edge = i >= NDISC;
                const float h = i * 0.61803398875f - floorf(i * 0.61803398875f);  // hash fixo, sem cintilar
                const double a = edge ? (i - NDISC) * (6.2831853 / NEDGE) : i * 2.39996323;
                const double r = RG * (edge ? 0.985 + 0.03 * h : pow((double)i / NDISC, 1.7));
                const float s = gs0 * (edge ? 1.6f : 0.5f + 0.9f * h);
                const float tm = edge ? 1.f : 0.5f + 0.5f * h;
                const float cr = (0.62f + 0.30f * h) * tm, cg = (0.66f + 0.25f * h) * tm, cb = (0.82f + 0.18f * h) * tm;
                const float fx = RX(gx0 + std::cos(a) * r), fz = RZ(gz0 + std::sin(a) * r);
                const float qrx = rvx * s, qrz = rvz * s, qux = uvx * s, quy = uvy * s, quz = uvz * s;
                gd[ng++] = { fx - qrx - qux, -quy, fz - qrz - quz, 0,1,0, cr,cg,cb, 0,1 };
                gd[ng++] = { fx + qrx - qux, -quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                gd[ng++] = { fx - qrx + qux, +quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                gd[ng++] = { fx + qrx - qux, -quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                gd[ng++] = { fx - qrx + qux, +quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                gd[ng++] = { fx + qrx + qux, +quy, fz + qrz + quz, 0,1,0, cr,cg,cb, 1,0 };
            }
            ctx->Unmap(vbufGal, 0);
            ctx->OMSetBlendState(blendAdd, bf, ~0u);
            ctx->OMSetDepthStencilState(dsNoWrite, 0);
            draw(vbufGal, ng, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, matIdent(), vp,
                 psFlow, 1, 1, 1, 0.85f, srvDot);
            ctx->OMSetDepthStencilState(dsState, 0);
            ctx->OMSetBlendState(blendA, bf, ~0u);
        }
    }

    // rota de dobra — linha tracejada nave→destino enquanto o painel está
    // aberto ou a bolha ativa: "traçar rota" para o alvo marcado (farol ou
    // corpo com rota de dobra — alvos sem rota não ganham linha)
    const bool wRouteLn = (st.selIsWarp && warpDest().bodyId < 0)
        || (st.targetId >= 0 && warpDest().bodyId == st.targetId);
    if (wRouteLn && (uiWarp || st.warpV > 0.01) && st.phase != "pre" && st.phase != "count") {
        const Vec3 dp = warpDestPos();
        const float ax = spx, az = spz;
        const float bx2 = RX(dp.x * SC), bz2 = RZ(dp.z * SC);
        const float lx = bx2 - ax, lz = bz2 - az;
        const float ll = sqrtf(lx * lx + lz * lz) + 1e-6f;
        // traços escalam com o zoom (visíveis a qualquer camDist) e começam
        // no nariz — a rota "sai" da nave de forma legível
        const float dash = std::max(ll * 0.018f, (float)camDist * 0.02f);
        const float per = dash + std::max(ll * 0.016f, (float)camDist * 0.012f);
        const float ux = lx / ll, uz = lz / ll;
        const float pulse = 0.55f + 0.25f * sinf((float)(st.clock * 3.0));
        D3D11_MAPPED_SUBRESOURCE ms;
        ctx->Map(vbufTraj, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
        VSIn* dst = (VSIn*)ms.pData;
        int nv = 0;
        for (float s = 0; s + dash < ll && nv < 590; s += per) {
            dst[nv++] = { ax + ux * s, 0, az + uz * s, 0,1,0, 1,1,1, 0,0 };
            dst[nv++] = { ax + ux * (s + dash), 0, az + uz * (s + dash), 0,1,0, 1,1,1, 0,0 };
        }
        ctx->Unmap(vbufTraj, 0);
        if (nv)
            draw(vbufTraj, nv, D3D11_PRIMITIVE_TOPOLOGY_LINELIST, matIdent(), vp, psFlat,
                 0.55f, 0.85f, 1.f, 0.35f + 0.2f * pulse);
    }

    // transparentes: sem escrita de depth
    ctx->OMSetDepthStencilState(dsNoWrite, 0);

    // anel de Saturno
    {
        const int i = bodyIdx("saturn");
        const float px = RX(BP[i].x * SC), pz = RZ(BP[i].z * SC);
        const float rDraw = std::max((float)(BODIES[i].r * SC), (float)camDist * 0.004f);
        const Mat w = matMul(matScale(rDraw), matTrans(px, 0, pz));
        draw(vbufRing, nRing, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, w, vp, psTexFlat, 1, 1, 1, 0.9f, srvRing);
    }

    // nuvens da Terra — casca fina com alpha (luminância), gira ~6% mais rápido
    if (srvClouds) {
        const Body& b = BODIES[3];
        const float px = RX(BP[3].x * SC), pz = RZ(BP[3].z * SC);
        const float rDraw = std::max((float)(b.r * SC), (float)camDist * 0.0055f) * 1.013f;
        const float rotA = (float)(b.rot * st.clock * 1.06f);
        const Mat w = matMul(matMul(matScale(rDraw), matRotY(rotA)), matTrans(px, 0, pz));
        drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, psClouds, 1, 1, 1, 0.85f, srvClouds);
    }

    // atmosferas (casca fresnel aditiva)
    ctx->OMSetBlendState(blendAdd, bf, ~0u);
    static const int ATMO[][3] = {
        { 3, 105, 170 }, { 2, 220, 190 }, { 4, 200, 110 }, { 5, 160, 150 },
        { 6, 170, 140 }, { 7, 140, 190 }, { 8, 90, 130 },
    };
    for (auto& A : ATMO) {
        const Body& b = BODIES[A[0]];
        if (!b.rho0 && !b.giant) continue;
        const float px = RX(BP[A[0]].x * SC), pz = RZ(BP[A[0]].z * SC);
        const float rDraw = std::max((float)(b.r * SC), (float)camDist * 0.004f) * (b.giant ? 1.04f : 1.07f);
        // câmera dentro da casca (órbita baixa, cabine): de dentro o fresnel
        // pintava o céu inteiro de azul — a casca só existe vista de fora
        if ((px - ex) * (px - ex) + ey * ey + (pz - ez) * (pz - ez) < rDraw * rDraw * 1.0004f) continue;
        const Mat w = matMul(matScale(rDraw), matTrans(px, 0, pz));
        const float hue = A[1] / 255.f;
        drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, psAtmo,
            hue, A[2] / 255.f * hue + 0.2f, 1.0f, b.giant ? 0.35f : 0.6f);
    }

    // glow do Sol (billboard aditivo)
    {
        const float px = RX(0), pz = RZ(0);
        const float sr = std::max((float)(BODIES[0].r * SC * 3.0), (float)camDist * 0.06f);
        const VSIn* q = nullptr; (void)q;
        // quad orientado à câmera: world = translação × eixos câmera × escala
        Mat w = matIdent();
        w.m[0] = rvx * sr; w.m[4] = uvx * sr; w.m[8] = 0;
        w.m[1] = 0;        w.m[5] = uvy * sr; w.m[9] = 0;
        w.m[2] = rvz * sr; w.m[6] = uvz * sr; w.m[10] = 0;
        w.m[12] = px; w.m[13] = 0; w.m[14] = pz;
        draw(vbufQuad, nQuad, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, w, vp, psTexFlat, 1, 1, 1, 0.9f, srvGlow);
    }
    ctx->OMSetBlendState(blendA, bf, ~0u);
    ctx->OMSetDepthStencilState(dsState, 0);

    // terreno procedural perto da superfície (sólidos, alt < 400 km)
    if (prim.solid && relR.len() - prim.r < 400e3 && st.phase != "pre") {
        const float rl = (float)relR.len() + 1e-9f;
        const float nx = (float)(relR.x / rl), ny = (float)(relR.y / rl), nz = (float)(relR.z / rl);
        // base tangente: t1 = (0,1,0)×n, t2 = n×t1 (plano local XY → tangente)
        float t1x = nz, t1y = 0, t1z = -nx;
        const float t1l = sqrtf(t1x * t1x + t1z * t1z) + 1e-9f;
        t1x /= t1l; t1z /= t1l;
        const float t2x = ny * t1z - nz * t1y, t2y = nz * t1x - nx * t1z, t2z = nx * t1y - ny * t1x;
        const float sx2 = RX(BP[st.primaryId].x * SC + (double)nx * (prim.r * SC - 0.05));
        const float sz2 = RZ(BP[st.primaryId].z * SC + (double)nz * (prim.r * SC - 0.05));
        const Mat wt = matBasis(t1x, t1y, t1z, t2x, t2y, t2z, nx, ny, nz, sx2, ny * (float)(prim.r * SC - 0.05f), sz2);
        const float tr = ((prim.color >> 16) & 255) / 255.f, tg = ((prim.color >> 8) & 255) / 255.f, tb = (prim.color & 255) / 255.f;
        draw(vbufTerr, nTerr, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, wt, vp, psLit, tr, tg, tb);
    }

    // nave + marcador (escondidos na cabine — você está dentro dela)
    if (!st.cockpit) {
        draw(vbufShip, nShip, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, shipW, vp, psLit);
    }

    // casco incandescente — halo aditivo âmbar-vermelho tremulante quando a
    // temperatura passa do que o suporte de vida rejeita (>80 °C); brilho e
    // halo crescem com o calor até o vermelho-cereja da fusão (~1.000 °C)
    if (st.extT > 80 && !st.cockpit && !st.over) {
        const float heat = std::min(1.f, (float)(st.extT - 80) / 700.f);
        const float flick = 0.7f + frand() * 0.6f;
        const float gs = shipScale * (2.6f + heat * 2.2f);
        ctx->OMSetDepthStencilState(dsNoWrite, 0);
        ctx->OMSetBlendState(blendAdd, bf, ~0u);
        Mat q = matIdent();
        q.m[0] = rvx * gs; q.m[4] = uvx * gs;
        q.m[1] = 0;        q.m[5] = uvy * gs;
        q.m[2] = rvz * gs; q.m[6] = uvz * gs;
        q.m[12] = spx; q.m[13] = 0; q.m[14] = spz;
        draw(vbufQuad, nQuad, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, q, vp, psTexFlat,
             1.f, 0.42f - 0.3f * heat, 0.1f, (0.25f + 0.55f * heat) * flick, srvGlow);
        ctx->OMSetBlendState(blendA, bf, ~0u);
        ctx->OMSetDepthStencilState(dsState, 0);
    }

    // chama do motor — cone aditivo com tremulação (como no JS; filha da nave,
    // some junto com ela na cabine)
    if (st.thrCmd > 0.01 && st.fuel > 0 && !st.cockpit) {
        const float f = (float)st.thrCmd * (0.8f + frand() * 0.4f);
        const Mat wf = matMul(matScale(f * (0.9f + frand() * 0.5f)), shipW);
        ctx->OMSetBlendState(blendAdd, bf, ~0u);
        draw(vbufFlame, nFlame, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, wf, vp, psFlat, 1.f, 0.66f, 0.3f, 0.85f);
        ctx->OMSetBlendState(blendA, bf, ~0u);
    }

    // dobra de Alcubierre — casca da bolha (fresnel), tintas de contração
    // (à frente, âmbar) e expansão (atrás, azul) + rastros de estrelas
    if (st.warpV > 0.01) {
        const float wv = (float)st.warpV;
        const float inten = std::min(1.f, wv);
        const float bubR = shipScale * 3.4f;
        const float wdx = (float)st.warpDir.x, wdy = (float)st.warpDir.y, wdz = (float)st.warpDir.z;

        ctx->OMSetDepthStencilState(dsNoWrite, 0);
        ctx->OMSetBlendState(blendAdd, bf, ~0u);
        if (!st.cockpit) {
            // casca esferoidal — fresnel ciano com pulso suave
            const float puls = 1.f + sinf((float)(st.clock * 4.0)) * 0.02f;
            const Mat wB = matMul(matScale(bubR * puls), matTrans(spx, 0, spz));
            drawIdx(vbufSphere, ibufSphere, nSphereIdx, wB, vp, psAtmo,
                    0.35f, 0.7f, 1.f, 0.22f + 0.3f * inten);
            // halo de contração (+dir, âmbar) e de expansão (−dir, azul)
            for (int s = -1; s <= 1; s += 2) {
                Mat q = matIdent();
                const float gs = bubR * 1.1f;
                q.m[0] = rvx * gs; q.m[4] = uvx * gs;
                q.m[1] = 0;        q.m[5] = uvy * gs;
                q.m[2] = rvz * gs; q.m[6] = uvz * gs;
                q.m[12] = spx + wdx * bubR * 0.95f * s;
                q.m[13] = wdy * bubR * 0.95f * s;
                q.m[14] = spz + wdz * bubR * 0.95f * s;
                if (s > 0) draw(vbufQuad, nQuad, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, q, vp, psTexFlat,
                                1.f, 0.5f, 0.28f, 0.38f * inten, srvGlow);
                else       draw(vbufQuad, nQuad, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, q, vp, psTexFlat,
                                0.32f, 0.58f, 1.f, 0.38f * inten, srvGlow);
            }
        }

        // rastros de estrelas — pontos num disco ao redor da nave escorrem de
        // +dir para −dir (aparente); cauda alonga com v. Visível até na cabine.
        if (st.warpV > 0.3) {
            static float soff[STREAK_N][3];
            static bool sinit = false;
            if (!sinit) {
                sinit = true;
                for (int i = 0; i < STREAK_N; i++) {
                    soff[i][0] = frand() * 2 - 1;
                    soff[i][1] = frand() * 2 - 1;
                    soff[i][2] = frand();
                }
            }
            // eixos ⊥ ao rumo p/ distribuir os pontos no disco
            float ux = -wdz, uy = 0, uz = wdx;
            float ul = sqrtf(ux * ux + uy * uy + uz * uz);
            if (ul < 1e-4f) { ux = 0; uy = 0; uz = 1; ul = 1; }
            ux /= ul; uy /= ul; uz /= ul;
            const float vux = wdy * uz - wdz * uy, vuy = wdz * ux - wdx * uz, vuz = wdx * uy - wdy * ux;
            // efeito local à bolha: capar o domínio — em zoom interestelar os
            // rastros não devem cobrir a tela (e a linha de rota fica legível)
            const float range = std::max(bubR * 6.f, std::min((float)camDist * 0.55f, 400.f)) + 1e-6f;
            // avanço visual capado: v real atravessaria o domínio num quadro
            const float vStep = std::min((float)(st.warpV * C_LIGHT * SC * dt), range * 0.35f);
            const float sLen = range * 0.22f * std::min(1.f, wv * 0.4f);
            D3D11_MAPPED_SUBRESOURCE ms;
            ctx->Map(vbufStreak, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
            VSIn* sd = (VSIn*)ms.pData;
            int ns = 0;
            for (int i = 0; i < STREAK_N; i++) {
                float& s = soff[i][2];
                s += vStep / range;
                if (s >= 1.f) { s -= 1.f; soff[i][0] = frand() * 2 - 1; soff[i][1] = frand() * 2 - 1; }
                const float px2 = soff[i][0], py2 = soff[i][1];
                const float ox = (ux * px2 + vux * py2) * range * 0.8f + wdx * (0.5f - s) * range;
                const float oy = (uy * px2 + vuy * py2) * range * 0.8f + wdy * (0.5f - s) * range;
                const float oz = (uz * px2 + vuz * py2) * range * 0.8f + wdz * (0.5f - s) * range;
                const float fade = sinf(3.14159f * std::min(1.f, std::max(0.f, s)));
                const float c0 = 0.75f + 0.25f * fade;
                sd[ns++] = { spx + ox, oy, spz + oz, 0,1,0, c0, c0 * 0.9f + 0.1f, c0 * 0.8f + 0.2f, 0,0 };
                sd[ns++] = { spx + ox + wdx * sLen, oy + wdy * sLen, spz + oz + wdz * sLen, 0,1,0,
                             c0 * 0.12f, c0 * 0.15f, c0 * 0.2f, 0,0 };
            }
            ctx->Unmap(vbufStreak, 0);
            draw(vbufStreak, ns, D3D11_PRIMITIVE_TOPOLOGY_LINELIST, matIdent(), vp, psFlat, 1, 1, 1, 0.85f);
        }
        ctx->OMSetBlendState(blendA, bf, ~0u);
        ctx->OMSetDepthStencilState(dsState, 0);
    }

    // EVA — astronauta à deriva + cordão umbilical
    if (g_astroVis) {
        draw(vbufAstro, nAstro, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, astroW, vp, psLit);
        D3D11_MAPPED_SUBRESOURCE ms;
        ctx->Map(vbufTeth, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
        VSIn* dst = (VSIn*)ms.pData;
        const float et = (float)(st.met * 0.07);
        const float len = sqrtf(aLx * aLx + aLy * aLy + aLz * aLz);
        for (int i = 0; i <= TETH_N; i++) {
            const float u = (float)i / TETH_N;
            // interpola em coords js (âncora 0.55,-0.9,0 → astro), depois js→meu (y,z,x)
            float jx = 0.55f + (aLz - 0.55f) * u;
            float jy = -0.9f + (aLx - -0.9f) * u;
            float jz = (aLy - 0.f) * u;
            jy -= sinf(u * 3.14159f) * (0.35f + len * 0.1f);
            jz += sinf(u * 3.14159f) * 0.2f * sinf(et * 1.3f);
            dst[i].x = jy; dst[i].y = jz; dst[i].z = jx;
            dst[i].nx = 0; dst[i].ny = 1; dst[i].nz = 0;
            dst[i].cr = 0.87f; dst[i].cg = 0.90f; dst[i].cb = 0.93f;
            dst[i].u = 0; dst[i].v = 0;
        }
        ctx->Unmap(vbufTeth, 0);
        draw(vbufTeth, TETH_N + 1, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP, shipW, vp, psFlat);
    }

    // partículas de exaustão — spawn + step + quads aditivos na câmera
    if (st.thrCmd > 0 && st.fuel > 0) {
        g_pAcc += dt * 240 * st.thrCmd;
        while (g_pAcc >= 1) {
            g_pAcc--;
            Part& p = g_part[g_pNext];
            p.life = 0.35f + frand() * 0.45f;
            const float sp2 = shipScale * (2.2f + frand() * 2.2f);
            p.vx = -dx * sp2 + (frand() - 0.5f) * shipScale * 0.8f;
            p.vy = (frand() - 0.5f) * shipScale * 0.8f;
            p.vz = -dz * sp2 + (frand() - 0.5f) * shipScale * 0.8f;
            p.x = px_ - dx * shipScale * 1.6f;
            p.y = -dy * shipScale * 1.6f;
            p.z = pz_ - dz * shipScale * 1.6f;
            g_pNext = (g_pNext + 1) % PMAX;
        }
    }
    stepParticles(dt);
    {
        D3D11_MAPPED_SUBRESOURCE ms;
        ctx->Map(vbufPart, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
        VSIn* dst = (VSIn*)ms.pData;
        int n = 0;
        const float ps = shipScale * 0.35f;
        const float qrx = rvx * ps, qrz = rvz * ps;
        const float qux = uvx * ps, quy = uvy * ps, quz = uvz * ps;
        for (auto& p : g_part) {
            if (p.life <= 0) continue;
            const float qx = RX(p.x), qy = (float)p.y, qz = RZ(p.z);
            VSIn A = { qx - qrx - qux, qy - quy, qz - qrz - quz, 0,1,0, 1,0.76f,0.48f, 0,1 };
            VSIn B = { qx + qrx - qux, qy - quy, qz + qrz - quz, 0,1,0, 1,0.76f,0.48f, 1,1 };
            VSIn C = { qx - qrx + qux, qy + quy, qz - qrz + quz, 0,1,0, 1,0.76f,0.48f, 0,0 };
            VSIn D = { qx + qrx + qux, qy + quy, qz + qrz + quz, 0,1,0, 1,0.76f,0.48f, 1,0 };
            dst[n++] = A; dst[n++] = C; dst[n++] = B;
            dst[n++] = B; dst[n++] = C; dst[n++] = D;
        }
        ctx->Unmap(vbufPart, 0);
        if (n) {
            ctx->OMSetBlendState(blendAdd, bf, ~0u);
            ctx->OMSetDepthStencilState(dsNoWrite, 0);
            draw(vbufPart, n, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, matIdent(), vp, psTexFlat, 1, 1, 1, 1, srvGlow);
            ctx->OMSetDepthStencilState(dsState, 0);
            ctx->OMSetBlendState(blendA, bf, ~0u);
        }
    }

    // trajetória prevista — LINHA TRACEJADA animada como a LineDashedMaterial
    // do JS: dash/gap em unidades de cena escalando com o zoom, offset animado
    // na direção do voo, ciano (ou vermelho se a previsão termina em impacto)
    if (trajN > 1) {
        const Vec3 pref = primPosEff();          // farol vira o referencial local
        const float rx = RX(pref.x * SC), rz = RZ(pref.z * SC);
        const float dash = st.cockpit ? 0.04f : (float)camDist * 0.055f;
        const float gap = st.cockpit ? 0.20f : (float)camDist * 0.035f;
        const float per = dash + gap;
        g_dashAnim = fmod(g_dashAnim + dt * camDist * 0.12, (double)per);
        // cor do JS: 0x58c8ff normal · 0xff5a6e com impacto previsto
        const float cr = trajHit.on ? 1.f : 0.345f;
        const float cg = trajHit.on ? 0.353f : 0.784f;
        const float cb = trajHit.on ? 0.431f : 1.f;
        const float ta = st.cockpit ? 0.22f : 0.65f;

        D3D11_MAPPED_SUBRESOURCE ms;
        ctx->Map(vbufTraj, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
        VSIn* dst = (VSIn*)ms.pData;
        int nv = 0;
        const int NVMAX = TRAJ_N * 4 - 4;
        auto emit = [&](float ax, float az, float bx, float bz) {
            dst[nv] = { ax, 0, az, 0, 1, 0, cr, cg, cb, 0, 0 };
            dst[nv + 1] = { bx, 0, bz, 0, 1, 0, cr, cg, cb, 0, 0 };
            nv += 2;
        };
        for (int i = 1; i < trajN && nv < NVMAX; i++) {
            const float ax = trajPos[(i - 1) * 3] + rx, az = trajPos[(i - 1) * 3 + 2] + rz;
            const float bx = trajPos[i * 3] + rx,       bz = trajPos[i * 3 + 2] + rz;
            // comprimento de arco no padrão tracejado (trajDist = trajBase − dashAnim)
            const double d0 = trajBase[i - 1] - g_dashAnim, d1 = trajBase[i] - g_dashAnim;
            const double seg = d1 - d0 + 1e-12;
            double k = floor(d0 / per);
            for (; k * per < d1 && nv < NVMAX; k++) {
                const double w0 = std::max(d0, k * per), w1 = std::min(d1, k * per + dash);
                if (w1 <= w0) continue;
                const float f0 = (float)((w0 - d0) / seg), f1 = (float)((w1 - d0) / seg);
                emit(ax + (bx - ax) * f0, az + (bz - az) * f0,
                     ax + (bx - ax) * f1, az + (bz - az) * f1);
            }
        }
        ctx->Unmap(vbufTraj, 0);
        if (nv)
            draw(vbufTraj, nv, D3D11_PRIMITIVE_TOPOLOGY_LINELIST, matIdent(), vp, psFlat, 1, 1, 1, ta);

        // micro-partículas em ondas — NW pulsos viajam do nariz da nave ao
        // fim da trajetória em loop; cada pulso clareia até a cabeça e deixa
        // para trás uma cauda de luz que esmaece em alpha sem apagar de vez
        if (trajN > 2) {
            // offset do fluxo em FRAÇÃO do caminho (0..1) — uma volta a cada ~11s
            g_flowOff = fmod(g_flowOff + dt * 0.09, 1.0);
            const float fs2 = st.cockpit ? 0.005f : std::max(0.10f, (float)camDist * 0.013f);
            const int NW = 8, K = FLOW_N / NW;
            const double stepF = 0.0035;                 // recuo da cauda (fração do caminho)
            const double total = trajBase[trajN - 1] + 1e-9;
            ctx->Map(vbufFlow, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
            VSIn* fd = (VSIn*)ms.pData;
            int nf = 0;
            for (int w = 0; w < NW; w++) {
                const double hFrac = fmod(g_flowOff + (double)w / NW, 1.0);
                for (int k = 0; k < K; k++) {
                    const double pFrac = fmod(hFrac - k * stepF + 1.0, 1.0);
                    const double d = pFrac * total;
                    int lo = 0, hi = trajN - 1;          // interpola posição no arco
                    while (hi - lo > 1) { int mid = (lo + hi) >> 1; if (trajBase[mid] <= d) lo = mid; else hi = mid; }
                    const float f = (float)((d - trajBase[lo]) / (trajBase[hi] - trajBase[lo] + 1e-9));
                    const float b = 1.f - (float)k / K;
                    const float bb = 0.15f + 0.85f * b * b;                    // cauda com piso de luz
                    const float rp = 0.65f + 0.35f * (float)pFrac;             // clareia até o fim
                    const float lum = bb * rp;
                    const float s = fs2 * (0.55f + 1.9f * bb);
                    const float qrx = rvx * s, qrz = rvz * s;
                    const float qux = uvx * s, quy = uvy * s, quz = uvz * s;
                    const float fx = (trajPos[lo*3]   + (trajPos[hi*3]   - trajPos[lo*3])   * f) + rx;
                    const float fz = (trajPos[lo*3+2] + (trajPos[hi*3+2] - trajPos[lo*3+2]) * f) + rz;
                    const float hh = lum * 1.25f;  // cabeça pode estourar p/ branco no aditivo
                    const float cr = (trajHit.on ? 1.00f : 0.75f) * hh;
                    const float cg = (trajHit.on ? 0.42f : 0.98f) * hh;
                    const float cb = (trajHit.on ? 0.45f : 1.00f) * hh;
                    fd[nf++] = { fx - qrx - qux, -quy, fz - qrz - quz, 0,1,0, cr,cg,cb, 0,1 };
                    fd[nf++] = { fx + qrx - qux, -quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                    fd[nf++] = { fx - qrx + qux, +quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                    fd[nf++] = { fx + qrx - qux, -quy, fz + qrz - quz, 0,1,0, cr,cg,cb, 1,1 };
                    fd[nf++] = { fx - qrx + qux, +quy, fz - qrz + quz, 0,1,0, cr,cg,cb, 0,0 };
                    fd[nf++] = { fx + qrx + qux, +quy, fz + qrz + quz, 0,1,0, cr,cg,cb, 1,0 };
                }
            }
            ctx->Unmap(vbufFlow, 0);
            ctx->OMSetBlendState(blendAdd, bf, ~0u);
            ctx->OMSetDepthStencilState(dsNoWrite, 0);
            draw(vbufFlow, nf, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, matIdent(), vp,
                psFlow, 1, 1, 1, st.cockpit ? 0.45f : 1.0f, srvDot);
            ctx->OMSetDepthStencilState(dsState, 0);
            ctx->OMSetBlendState(blendA, bf, ~0u);
        }

        // marcador de impacto — billboard pulsante vermelho (impactMk do JS)
        if (trajHit.on) {
            static float pulse = 0; pulse += (float)dt;
            const int i = trajN - 1;
            const float hx2 = trajPos[i * 3] + rx, hz2 = trajPos[i * 3 + 2] + rz;
            const float sr2 = std::max(0.05f, (float)camDist * 0.02f * (1 + 0.35f * sinf(pulse * 9.f)));
            Mat wh = matIdent();
            wh.m[0] = rvx * sr2; wh.m[4] = uvx * sr2;
            wh.m[1] = 0;         wh.m[5] = uvy * sr2;
            wh.m[2] = rvz * sr2; wh.m[6] = uvz * sr2;
            wh.m[12] = hx2; wh.m[13] = 0; wh.m[14] = hz2;
            ctx->OMSetBlendState(blendAdd, bf, ~0u);
            ctx->OMSetDepthStencilState(dsNoWrite, 0);
            draw(vbufQuad, nQuad, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, wh, vp, psTexFlat, 1.f, 0.42f, 0.45f, 0.9f, srvGlow);
            ctx->OMSetDepthStencilState(dsState, 0);
            ctx->OMSetBlendState(blendA, bf, ~0u);
        }
    }
}

void gfxPresent() {
    swap->Present(1, 0);
}

ID3D11Device* gfxDev() { return dev; }
IDXGISwapChain* gfxSwap() { return swap; }

// ---------- screenshot de depuração: copia o backbuffer p/ PNG via WIC ----------
void gfxScreenshot(const char* path) {
    ID3D11Texture2D* back = nullptr;
    if (FAILED(swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back)) || !back) return;
    D3D11_TEXTURE2D_DESC bd; back->GetDesc(&bd);
    bd.Usage = D3D11_USAGE_STAGING; bd.BindFlags = 0;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; bd.MiscFlags = 0;
    ID3D11Texture2D* st2 = nullptr;
    if (FAILED(dev->CreateTexture2D(&bd, nullptr, &st2))) { back->Release(); return; }
    ctx->CopyResource(st2, back);
    back->Release();
    D3D11_MAPPED_SUBRESOURCE ms;
    if (FAILED(ctx->Map(st2, 0, D3D11_MAP_READ, 0, &ms))) { st2->Release(); return; }
    const int w = bd.Width, h = bd.Height;
    // converte BGRA→RGBA p/ o WIC (o swapchain é BGRA)
    std::vector<unsigned char> px((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        const unsigned char* s = (const unsigned char*)ms.pData + (size_t)y * ms.RowPitch;
        for (int x = 0; x < w; x++) {
            const size_t o = ((size_t)y * w + x) * 4;
            px[o] = s[x * 4 + 2]; px[o + 1] = s[x * 4 + 1]; px[o + 2] = s[x * 4]; px[o + 3] = 255;
        }
    }
    ctx->Unmap(st2, 0); st2->Release();

    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return;
    IWICStream* stm = nullptr;
    wic->CreateStream(&stm);
    wchar_t wp[512]; MultiByteToWideChar(CP_UTF8, 0, path, -1, wp, 512);
    if (SUCCEEDED(stm->InitializeFromFilename(wp, GENERIC_WRITE))) {
        IWICBitmapEncoder* enc = nullptr;
        wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc);
        enc->Initialize(stm, WICBitmapEncoderNoCache);
        IWICBitmapFrameEncode* fe = nullptr;
        enc->CreateNewFrame(&fe, nullptr);
        fe->Initialize(nullptr);
        fe->SetSize(w, h);
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppRGBA;
        fe->SetPixelFormat(&fmt);
        fe->WritePixels(h, w * 4, (UINT)px.size(), px.data());
        fe->Commit(); enc->Commit();
        fe->Release(); enc->Release();
    }
    stm->Release(); wic->Release();
}
