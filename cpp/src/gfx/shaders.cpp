// shaders.cpp — fonte HLSL embutida + compilação (vs/ps)
#include "gfx_internal.h"

ID3D11VertexShader* vs;
ID3D11PixelShader* psLit, * psFlat, * psTex, * psTexFlat, * psAtmo, * psDash, * psEarth, * psClouds, * psFlow;
ID3D11InputLayout* layout;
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

static bool mkPS(const char* entry, ID3D11PixelShader** out) {
    ID3DBlob* blob = nullptr;
    if (FAILED(D3DCompile(SRC, strlen(SRC), "s", nullptr, nullptr, entry, "ps_4_0", 0, 0, &blob, nullptr))) return false;
    const HRESULT hr = dev->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, out);
    blob->Release();
    return SUCCEEDED(hr);
}
bool mkShader() {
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
