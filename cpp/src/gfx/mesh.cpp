// mesh.cpp — geometrias: esfera, órbitas, nave, sol, astronauta, terreno
#include "gfx_internal.h"

void mkSphere() {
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
void mkOrbits() {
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
float g_shipTailX = -1.9f;      // posição do bocal em coords locais (chama/partículas)
std::vector<GlbPart> g_sunParts;
void mkSun() {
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

int gfxShipSel = 0;
void mkShip() {
    std::vector<VSIn> v;
    // tenta o modelo GLB; sem ele, a nave procedural do JS
    const char* paths[2][1] = { { "assets\\models\\Spaceship.glb" },
                                { "assets\\models\\NCC1701.glb" } };
    bool ok = false;
    for (auto& p : paths[gfxShipSel ? 1 : 0]) if (glbLoad(p, v)) { ok = true; break; }
    if (ok) {
        // normaliza: comprimento (eixo X) = 5.1 como a nave procedural, bbox centrado
        float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
        for (auto& q : v) {
            const float P[3] = { q.x, q.y, q.z };
            for (int i = 0; i < 3; i++) { mn[i] = std::min(mn[i], P[i]); mx[i] = std::max(mx[i], P[i]); }
        }
        const float s = 5.1f * (gfxShipSel ? 1.10f : 1.f) / std::max(0.001f, mx[0] - mn[0]);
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
ID3D11Buffer* vbufFlame; int nFlame;
void mkFlame() {
    std::vector<VSIn> v;
    addTubeX(v, g_shipTailX - 0.1f, 0.8f, g_shipTailX - 3.0f, 0.02f, 16, 1, 1, 1);
    nFlame = (int)v.size();
    vbufFlame = mkBuf(v.data(), (int)v.size() * sizeof(VSIn), D3D11_BIND_VERTEX_BUFFER);
}

// troca o modelo da nave em runtime (seletor do menu) — refaz as malhas
void gfxSetShip(int sel) {
    if (sel == gfxShipSel) return;
    gfxShipSel = sel;
    if (vbufShip) { vbufShip->Release(); vbufShip = nullptr; }
    if (vbufFlame) { vbufFlame->Release(); vbufFlame = nullptr; }
    mkShip(); mkFlame();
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
ID3D11Buffer* vbufAstro; int nAstro;
void mkAstro() {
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
ID3D11Buffer* vbufTerr; int nTerr;
void mkTerrain() {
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
void mkRing() {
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
void mkQuad() {
    VSIn v[] = {
        { -1,-1,0, 0,0,1, 1,1,1, 0,1 }, { 1,-1,0, 0,0,1, 1,1,1, 1,1 }, { -1,1,0, 0,0,1, 1,1,1, 0,0 },
        { -1,1,0, 0,0,1, 1,1,1, 0,0 }, { 1,-1,0, 0,0,1, 1,1,1, 1,1 }, { 1,1,0, 0,0,1, 1,1,1, 1,0 },
    };
    nQuad = 6;
    vbufQuad = mkBuf(v, sizeof(v), D3D11_BIND_VERTEX_BUFFER);
}
