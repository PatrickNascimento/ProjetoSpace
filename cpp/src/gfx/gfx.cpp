// gfx.cpp — orquestrador do módulo gfx: init/resize/present + vars públicas
#include "gfx_internal.h"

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
    srvBetel = texFromFile(L"assets\textures\betelgeuse.jpg");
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
