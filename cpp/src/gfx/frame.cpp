// frame.cpp — câmera orbital, helpers de desenho e o render da cena (gfxFrame)
#include "gfx_internal.h"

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
static float bhAnimT = 0;   // tempo real p/ animar disco/erupções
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
        ID3D11ShaderResourceView* stTex = (!strcmp(d.id, "betelgeuse") && srvBetel) ? srvBetel : nullptr;
        if (stTex) drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, psFlow, 2.0f, 1.7f, 1.3f, 1, stTex);
        else drawIdx(vbufSphere, ibufSphere, nSphereIdx, w, vp, psFlat, tr, tg, tb, 1);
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

