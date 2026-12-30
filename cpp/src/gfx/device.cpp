// device.cpp — contexto D3D11, buffers de vértice/índice e estados de render
#include "gfx_internal.h"

ID3D11Device* dev;
ID3D11DeviceContext* ctx;
IDXGISwapChain* swap;
ID3D11RenderTargetView* rtv;
ID3D11DepthStencilView* dsv;
int W = 1600, H = 900;

// ---------- pipeline ----------
ID3D11Buffer* cbuf;
ID3D11Buffer* vbufSphere;
ID3D11Buffer* ibufSphere; int nSphereIdx;
ID3D11Buffer* vbufOrbit[10]; int nOrbit;
ID3D11Buffer* vbufTraj;
ID3D11Buffer* vbufShip; int nShip;
ID3D11Buffer* vbufRing; int nRing;
ID3D11Buffer* vbufQuad; int nQuad;
ID3D11Buffer* vbufTeth;
ID3D11Buffer* vbufPart;                              // quads de exaustão
ID3D11Buffer* vbufFlow;                              // pontos fluindo na trajetória
ID3D11Buffer* vbufStreak;                            // linhas de estrelas em dobra
ID3D11Buffer* vbufGal;                               // partículas do disco da Via Láctea
ID3D11Buffer* vbufBHD;                                  // partículas do disco de acreção
ID3D11Buffer* vbufSunP;                                 // partículas das erupções solares
ID3D11RasterizerState* rsNoCull;
ID3D11DepthStencilState* dsState, * dsNoWrite;
ID3D11BlendState* blendA, * blendAdd;
ID3D11SamplerState* samp;
ID3D11Buffer* mkBuf(const void* data, int bytes, UINT bind, bool dyn) {
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = bytes; bd.BindFlags = bind;
    bd.Usage = dyn ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE;
    bd.CPUAccessFlags = dyn ? D3D11_CPU_ACCESS_WRITE : 0;
    D3D11_SUBRESOURCE_DATA sd = { data, 0, 0 };
    ID3D11Buffer* b = nullptr;
    dev->CreateBuffer(&bd, data ? &sd : nullptr, &b);
    return b;
}

void mkDepth() {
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
