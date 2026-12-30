// textures.cpp — texturas: arquivos (WIC) + mapas procedurais
#include "gfx_internal.h"

ID3D11ShaderResourceView* srvStars;
ID3D11ShaderResourceView* srvBody[10];
ID3D11ShaderResourceView* srvGlow, * srvRing, * srvMark, * srvLights, * srvClouds, * srvDot, * srvBH, * srvBetel;
ID3D11ShaderResourceView* mkTex(const unsigned char* px, int w, int h, DXGI_FORMAT fmt) {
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
ID3D11ShaderResourceView* mkTexRGBA(const unsigned char* px, int w, int h) {
    return mkTex(px, w, h, DXGI_FORMAT_R8G8B8A8_UNORM);
}
// WIC decodifica para B,G,R,A (BGRA) — a textura B8G8R8A8 lê na ordem certa
ID3D11ShaderResourceView* mkTexBGRA(const unsigned char* px, int w, int h) {
    return mkTex(px, w, h, DXGI_FORMAT_B8G8R8A8_UNORM);
}

ID3D11ShaderResourceView* texFromFile(const wchar_t* path, UINT maxW) {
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
ID3D11ShaderResourceView* texFromMem(const unsigned char* data, UINT len, UINT maxW) {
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
ID3D11ShaderResourceView* texProcedural(unsigned color, bool giant) {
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

ID3D11ShaderResourceView* texGlow() {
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
ID3D11ShaderResourceView* texBH() {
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
ID3D11ShaderResourceView* texDot() {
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
ID3D11ShaderResourceView* texMarker() {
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

ID3D11ShaderResourceView* texRing() {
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
ID3D11ShaderResourceView* texStars() {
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

