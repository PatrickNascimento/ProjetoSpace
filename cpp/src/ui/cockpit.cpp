// ui/cockpit.cpp — vista cabine — vidro HUD, dust, túnel de dobra, EVA, vinheta
#include "ui_internal.h"

std::string warnText(const Orb& el, const Body& prim) {
    static const char* QUIET[] = { "pre", "landed", "count", "ascent", "coastApo", "circ", "deorbit", "descent" };
    if (st.over) return "";
    for (auto q : QUIET) if (st.phase == q) return "";
    if (trajHit.on) {
        char b[128];
        snprintf(b, sizeof b, "IMPACTO PREVISTO — %s em T-%s",
            trajHit.bcn >= 0 ? WARP_DESTS[trajHit.bcn].nome : BODIES[trajHit.id].nome, fmtT(trajHit.t).c_str());
        return b;
    }
    if (el.bound && el.rp < prim.r) return "ÓRBITA INTERSEPTA A SUPERFÍCIE";
    if (el.bound && prim.rho0 && el.rp < prim.r + 150e3) return "PERIASTRO NA ATMOSFERA — decaimento orbital";
    // buraco negro — alertas por proximidade do horizonte de eventos (r_s)
    if (st.primBcn >= 0 && WARP_DESTS[st.primBcn].horiz > 0) {
        const WarpDest& bh = WARP_DESTS[st.primBcn];
        const double d = st.pos.dist(warpDestPosI(st.primBcn));
        const double rs = bh.horiz;
        const double h = (st.pos.x - std::cos(bh.ang) * bh.dist) * 0 +
                         st.pos.y * 0.927 + (st.pos.z - std::sin(bh.ang) * bh.dist) * 0.375;
        const double rho = std::sqrt(std::max(0.0, d * d - h * h));
        if (d < rs * 1.15) return "HORIZONTE DE EVENTOS IMINENTE — sem retorno";
        if (d < rs * 1.5)  return "ESFERA DE FÓTONS — a luz orbita aqui; escape só radial";
        if (d < rs * 6.0)  return "ABAIXO DO ISCO — nenhuma órbita circular estável";
        if (std::fabs(h) < bh.rVis * 0.03 && rho < bh.rVis * 1.05) return "DISCO DE ACREÇÃO — plasma incinerador";
        if (d < rs * 1e3) {
            static char tb[160];
            snprintf(tb, sizeof tb, "MARÉS EXTREMAS — dilatação local τ/t = %.4f",
                     std::sqrt(std::max(0.0, 1.0 - rs / d)));
            return tb;
        }
        if (d < rs * 1e5) {
            static char tb[160];
            snprintf(tb, sizeof tb, "POÇO PROFUNDO DE %s — τ/t = %.5f · horizonte a %s",
                     bh.nome, std::sqrt(std::max(0.0, 1.0 - rs / d)), fmtKm(d - rs).c_str());
            return tb;
        }
        if (d < bh.rVis * 500) return "DISCO DE ACREÇÃO RESIDUAL à frente — manter distância do plano";
    }
    return "";
}

// ---------- ADI — horizonte artificial (espelho do drawNavball canvas do JS) ----------

void drawDust(float cx, float cy, float maxR, float tt, float fade, float stretch, int n) {
    for (unsigned i = 0; i < (unsigned)n; i++) {
        const float a = hsh(i * 5 + 11) * 6.2832f, sp = 0.03f + 0.09f * hsh(i * 5 + 12);
        float u = tt * sp + hsh(i * 5 + 13); u -= floorf(u);
        const float r = u * u * maxR + 18;
        const float ca = cosf(a), sa = sinf(a);
        const float al = std::min(1.f, u * 3.f) * (0.3f + 0.7f * hsh(i * 5 + 14)) * fade;
        const float tint = hsh(i * 5 + 15);
        if (tint < 0.6f) bFx->SetColor({ 0.85f, 0.93f, 1.f, al });
        else if (tint < 0.85f) bFx->SetColor({ 0.43f, 0.9f, 1.f, al });
        else bFx->SetColor({ 1.f, 0.75f, 0.4f, al });
        const float len = r * (0.012f + 0.03f * u + stretch);
        d2->DrawLine({ cx + ca * (r - len), cy + sa * (r - len) }, { cx + ca * r, cy + sa * r }, bFx, 0.7f + 1.6f * u);
    }
}

// ---------- túnel de dobra na cabine — port do ForwardView (DobraEspacial) ----------
// estrelas em túnel convergindo ao ponto de fuga (direção da bolha), com
// aberração (compress), glow central e anel tracejado da parede — tudo com
// alfa baixo para o HUD continuar legível por cima
void drawWarpTunnel() {
    struct WS { float th, a, z, s; int c; };
    static WS wst[240]; static bool wstInit = false;
    static const float COLS[5][3] = {
        { 0.81f, 0.90f, 1.f }, { 1, 1, 1 }, { 1, 0.95f, 0.81f }, { 1, 0.85f, 0.63f }, { 0.62f, 0.76f, 1.f }
    };
    auto ur = [] { return rand() / (float)RAND_MAX; };
    if (!wstInit) {
        wstInit = true;
        for (auto& s : wst) {
            s.th = 0.04f + powf(ur(), 1.6f) * 0.95f;
            s.a = ur() * 6.2832f;
            s.z = 0.06f + ur() * 0.95f;
            s.c = (int)(ur() * 5);
            s.s = 0.6f + ur() * 1.4f;
        }
    }
    // ponto de fuga = direção da bolha projetada no vidro; atrás da câmera → centro
    float pcx = uiW * 0.5f, pcy = uiH * 0.44f;
    {
        float sx, sy;
        if (gfxProject((st.pos.x + st.warpDir.x * 1e8) * SC, 0, (st.pos.z + st.warpDir.z * 1e8) * SC, &sx, &sy)) {
            pcx = std::max(uiW * 0.15f, std::min(uiW * 0.85f, sx));
            pcy = std::max(uiH * 0.10f, std::min(uiH * 0.80f, sy));
        }
    }
    const float focal = std::min((float)uiW, (float)uiH) * 0.62f;
    const float v = (float)st.warpV;
    const float compress = 1.f / (1.f + v * 0.18f);          // aberração do JS
    const float sweep = 0.02f + 2.2f * (v / (v + 4.f));
    const float dz = sweep * (float)uiDt * 60.f * 0.016f;

    // glow central à frente — elipses concêntricas de alfa baixo
    const float glow = std::min(0.5f, v * 0.02f);
    for (int g = 5; g >= 1; g--) {
        const float rr = focal * 0.5f * g / 5.f;
        bFx->SetColor({ 0.55f, 0.75f, 1.f, glow * 0.14f });
        d2->FillEllipse({ { pcx, pcy }, rr, rr * 0.75f }, bFx);
    }
    for (auto& s : wst) {
        s.z -= dz * (1.05f - s.th * 0.4f);
        if (s.z <= 0.045f) {
            s.th = 0.04f + powf(ur(), 1.6f) * 0.95f;
            s.a = ur() * 6.2832f; s.z = 1.f; s.c = (int)(ur() * 5);
        }
        const float th = s.th * compress;
        const float r1 = tanf(th) * focal / s.z;
        const float r0 = tanf(th) * focal / (s.z + dz * 8.f);
        const float x1 = pcx + cosf(s.a) * r1, y1 = pcy + sinf(s.a) * r1;
        const float x0 = pcx + cosf(s.a) * r0, y0 = pcy + sinf(s.a) * r0;
        const float bright = std::min(1.f, 1.15f - s.z) * 0.7f;
        if (bright <= 0.02f) continue;
        const auto& cc = COLS[s.c];
        bFx->SetColor({ cc[0], cc[1], cc[2], bright });
        d2->DrawLine({ x0, y0 }, { x1, y1 }, bFx, s.s * std::min(1.f, 1.3f - s.z));
    }
    // anel tracejado da parede da bolha — referência constante (como no JS)
    const float rb = std::min((float)uiW, (float)uiH) * 0.36f;
    bFx->SetColor({ 0.35f, 0.67f, 1.f, 0.3f });
    for (int i = 0; i < 48; i += 2) {
        const float a0 = i / 48.f * 6.2832f, a1 = (i + 1) / 48.f * 6.2832f;
        d2->DrawLine({ pcx + cosf(a0) * rb, pcy + sinf(a0) * rb },
                     { pcx + cosf(a1) * rb, pcy + sinf(a1) * rb }, bFx, 1.4f);
    }
}

// ---------- HUD do vidro (espelho do drawHUD do JS) ----------
void drawGlassHUD(const Vec3& relR, const Vec3& relV, double alt,
                         float sL, float sT, float sW, float sH, bool fsMode) {
    // geometria do vidro por arte (medida nas imagens): a recortada é quase
    // full-bleed; a full tem o vidro central entre as paredes
    const float GL = fsMode ? sL + sW * 0.26f : sL;
    const float GR_ = fsMode ? sL + sW * 0.74f : sL + sW;
    const float GT = sT + sH * (fsMode ? 0.049f : 0.075f);
    const float GB = sT + sH * (fsMode ? 0.712f : 0.59f);
    const float GC = (GT + GB) / 2;
    const float CX = uiW * 0.5f;
    // cores do canvas: CY rgba(110,231,255,.8) · GR rgba(126,240,200,.9) · AM rgba(255,179,71,.9)
    static ID2D1SolidColorBrush* cCY = nullptr, * cGR = nullptr, * cAM = nullptr, * cCYd = nullptr, * cMG = nullptr;
    if (!cCY) {
        d2->CreateSolidColorBrush({ 0.431f, 0.906f, 1.f, 0.8f }, &cCY);
        d2->CreateSolidColorBrush({ 0.494f, 0.941f, 0.784f, 0.9f }, &cGR);
        d2->CreateSolidColorBrush({ 1.f, 0.702f, 0.278f, 0.9f }, &cAM);
        d2->CreateSolidColorBrush({ 0.431f, 0.906f, 1.f, 0.55f }, &cCYd);
        d2->CreateSolidColorBrush({ 1.f, 0.55f, 0.85f, 0.9f }, &cMG);
    }
    // fillText(texto, x, y) do canvas: centrado em x, linha de base em y (11px)
    auto label = [&](const std::string& t, float x, float yBase, ID2D1Brush* b) {
        txtS(w8(t), x - 150, yBase - 12, 300, 14, 11, false, 1, b);
    };
    auto up = [](std::string t) {
        std::wstring w = w8(t);
        for (auto& ch : w) ch = (wchar_t)towupper(ch);
        return w;
    };

    // indicador de centro — direção do nariz
    ring(CX, GC, 4, cCYd, 1.4f);
    line(CX - 18, GC, CX - 8, GC, cCYd, 1.4f);
    line(CX + 8, GC, CX + 18, GC, cCYd, 1.4f);
    line(CX, GC - 18, CX, GC - 8, cCYd, 1.4f);
    line(CX, GC + 8, CX, GC + 18, cCYd, 1.4f);

    // flight path marker — vetor velocidade projetado na janela
    if (relV.lenSq() > 1) {
        float sx, sy;
        if (gfxProject((st.pos.x + relV.x * 60) * SC, 0, (st.pos.z + relV.z * 60) * SC, &sx, &sy)) {
            const float px = std::max(GL + 60, std::min(GR_ - 60, sx));
            const float py = std::max(GT + 14, std::min(GB - 18, sy));
            ring(px, py, 9, cGR, 1.4f);
            line(px - 19, py, px - 9, py, cGR, 1.4f);
            line(px + 9, py, px + 19, py, cGR, 1.4f);
            line(px, py - 9, px, py - 17, cGR, 1.4f);
            label("VETOR VEL", px, py + 26, cGR);
        }
    }
    // marcador de corpo — seta flutuante ~50 km acima da superfície (na direção
    // da nave); some quando o corpo já ocupa o vidro — você já está vendo ele
    auto bodyMark = [&](const Vec3& cpos, double r, ID2D1Brush* col, const std::wstring& txt) {
        const double dC = st.pos.dist(cpos);
        if (r / std::max(1.0, dC) > 0.26) return;            // raio aparente >~15°
        const Vec3 mk = Vec3().copy(cpos).add(
            Vec3().copy(st.pos).sub(cpos).normed().mul(r + 5e4));
        float sx, sy;
        if (!gfxProject(mk.x * SC, 0, mk.z * SC, &sx, &sy)) return;
        const float px = std::max(GL + 70, std::min(GR_ - 70, sx));
        const float py = std::max(GT + 40, std::min(GB - 18, sy));
        const float bob = sinf((float)uiClock * 4.5f) * 5.f;
        const float ay = py - 14 + bob;                      // ponta da seta
        line(px, ay - 13, px, ay, col, 1.6f);                // haste
        line(px - 7, ay - 9, px, ay, col, 1.6f);             // farpa esq
        line(px + 7, ay - 9, px, ay, col, 1.6f);             // farpa dir
        ring(px, py, 3.2f, col, 1.2f);                       // ponto na superfície
        if (!txt.empty()) txtS(txt, px - 150, py + 10, 300, 14, 11, false, 1, col);
    };
    // marcador do alvo — seta âmbar com nome e distância; suprimido quando o
    // alvo marcado é um farol de dobra (o marcador DOBRA passa a ser o alvo)
    if (st.targetId >= 0 && st.targetId != st.primaryId && !(st.selIsWarp && warpDest().bodyId < 0)) {
        const double dT = std::max(0.0, st.pos.dist(BP[st.targetId]) - BODIES[st.targetId].r);
        bodyMark(BP[st.targetId], BODIES[st.targetId].r, cAM, up(BODIES[st.targetId].nome) + L" " + w8(fmtKmJ(dT)));
    }
    // marcador do primário — seta ciano
    if (st.primaryId != 0) bodyMark(BP[st.primaryId], BODIES[st.primaryId].r, cCY, up(BODIES[st.primaryId].nome));
    // marcador do destino de dobra — faróis fora de BODIES (estrelas, Plutão);
    // magenta p/ não confundir com alvo (âmbar) nem primário (ciano)
    {
        const WarpDest& wd = warpDest();
        if (wd.bodyId < 0 && st.selIsWarp) {
            const Vec3 dp = warpDestPos();
            const double dd = std::max(0.0, st.pos.dist(dp) - wd.rVis);
            bodyMark(dp, wd.rVis, cMG, up(std::string("DOBRA ") + wd.nome) + L" " + w8(fmtDistW(dd)));
        }
    }
    // fita de rumo — ângulo da proa no plano da eclíptica
    {
        float cd[3]; gfxCamDir(cd);
        const float hdg = fmodf(atan2f(cd[0], cd[2]) * 57.2958f + 360, 360);
        const float tapeW = 320, tx = CX - tapeW / 2, ty = GT + 6;
        bFx->SetColor({ 0.039f, 0.063f, 0.102f, 0.55f });
        d2->FillRectangle({ tx, ty, tx + tapeW, ty + 20 }, bFx);
        d2->DrawRectangle({ tx, ty, tx + tapeW, ty + 20 }, cCYd, 1.4f);
        static const char* CARD[] = { "N", "L", "S", "O" };
        for (int a = -60; a <= 60; a += 15) {
            const float h2 = fmodf(hdg + a + 360, 360);
            const float sxx = CX + (a / 60.f) * (tapeW / 2 - 10);
            const bool big = fmodf(h2, 90) < 8 || fmodf(h2, 90) > 82;
            line(sxx, ty + 20, sxx, ty + (big ? 10 : 14), cCYd, 1.4f);
            if (big) label(CARD[(int)lroundf(h2 / 90) % 4], sxx, ty + 9, cCY);
        }
        char hb[24]; snprintf(hb, sizeof hb, "HDG %.0f°", hdg);
        label(hb, CX, ty - 6, cGR);
    }
    // fitas laterais — VEL (esq) e ALT (dir), 70px dentro do vidro
    bFx->SetColor({ 0.431f, 0.906f, 1.f, 0.4f });
    d2->DrawRectangle({ GL + 70, GC - 70, GL + 134, GC + 70 }, bFx, 1.4f);
    d2->DrawRectangle({ GR_ - 134, GC - 70, GR_ - 70, GC + 70 }, bFx, 1.4f);
    label("VEL", GL + 102, GC - 78, cGR);
    label(fmtVel(relV.len()), GL + 102, GC + 4, cGR);
    label("ALT", GR_ - 102, GC - 78, cGR);
    label(st.phase == "landed" ? "superfície" : fmtKmJ(std::max(0.0, alt)), GR_ - 102, GC + 4, cGR);
    // velocidade de navegação em dobra — leitura grande sob a fita de rumo,
    // igual à do painel de telemetria fora da cabine; a segunda linha mostra
    // a velocidade efetiva de aproximação ao alvo ("v real sem a bolha")
    if (st.warpV > 0.005) {
        char wb[64], vb[64];
        snprintf(wb, sizeof wb, "DOBRA %sc  w=%.2f", fmtC(st.warpV).c_str(), warpFactor(st.warpV));
        snprintf(vb, sizeof vb, "≈ %s", fmtAppV(warpAppSpeed()).c_str());
        const float bw2 = 216;
        bFx->SetColor({ 0.039f, 0.063f, 0.102f, 0.55f });
        d2->FillRectangle({ CX - bw2 / 2, GT + 34, CX + bw2 / 2, GT + 72 }, bFx);
        d2->DrawRectangle({ CX - bw2 / 2, GT + 34, CX + bw2 / 2, GT + 72 }, cMG, 1.2f);
        label(wb, CX, GT + 50, cMG);
        label(vb, CX, GT + 68, cMG);
    }
}

// topo do vidro da cabine na tela (arte recortada ou full, centrada)
float cockpitGT() {
    const bool fs = uiFullscreen && bmpCpFull;
    const float AR = fs ? 16.f / 9 : 1505.f / 688;
    const float sW = std::min((float)uiW, uiH * AR), sH = sW / AR;
    return ((float)uiH - sH) / 2 + sH * (fs ? 0.049f : 0.075f);
}

// ---------- cabine ----------
// Geometria medida pixel a pixel nas duas artes. O painel de instrumentos é o
// mesmo desenho nas duas — na full (1920×1080) ele está deslocado (+207,+391.5)
// em relação à recortada (1505×688). Tudo abaixo está em px da arte recortada.
void drawCockpit(const Vec3& relR, const Vec3& relV, const Orb& el, double alt, const std::string& eta) {
    ID2D1Bitmap1* img = uiFullscreen && bmpCpFull ? bmpCpFull : bmpCpCut;
    const bool fs = img == bmpCpFull;
    const float AW = fs ? 1920.f : 1505.f, AH = fs ? 1080.f : 688.f;
    const float AR = AW / AH;
    const float sW = std::min((float)uiW, uiH * AR), sH = sW / AR;
    const float sL = ((float)uiW - sW) / 2, sT = ((float)uiH - sH) / 2;
    const float k = sW / AW;                              // px de tela por px de arte
    const float ox = sL + (fs ? 207.f : 0.f) * k, oy = sT + (fs ? 391.5f : 0.f) * k;
    auto X = [&](float ax) { return ox + ax * k; };
    auto Y = [&](float ay) { return oy + ay * k; };
    const float vw = uiW / 100.f;                           // unidade "vw" do CSS

    // vidro: centro e raio p/ a poeira estelar (atrás da arte — a moldura recorta)
    {
        const float GT = sT + sH * (fs ? 0.049f : 0.075f), GB = sT + sH * (fs ? 0.712f : 0.59f);
        float cx = uiW * 0.5f, cy = (GT + GB) / 2;
        // o ponto de fuga acompanha o vetor velocidade quando ele está à frente
        bool ahead = false;
        if (relV.lenSq() > 1) {
            float sx, sy;
            if (gfxProject((st.pos.x + relV.x * 60) * SC, 0, (st.pos.z + relV.z * 60) * SC, &sx, &sy)) {
                ahead = true;
                cx = std::max(sL + sW * 0.2f, std::min(sL + sW * 0.8f, sx));
            }
        }
        static double ph = 0, last = -1;
        const double dtu = last < 0 ? 0 : std::min(0.1, uiClock - last);
        last = uiClock;
        // ritmo: suave em costa, acelera com o motor e com o warp
        const double rate = 0.35 + 1.6 * st.thrCmd + 0.22 * std::log10(std::max(1.0, st.warp));
        ph += dtu * rate * (ahead || relV.lenSq() <= 1 ? 1 : -1);   // de ré, a poeira converge
        if (st.warpV > 0.01) drawWarpTunnel();        // túnel da dobra no vidro
        else drawDust(cx, cy, sqrtf(sW * sW + sH * sH) * 0.6f, (float)ph + 40, 0.55f,
            (float)(0.02 * st.thrCmd), 170);
    }

    if (img) d2->DrawBitmap(img, { sL, sT, sL + sW, sT + sH }, 1,
        D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);

    static ID2D1SolidColorBrush* cVal = nullptr, * cLab = nullptr, * cWarn = nullptr;
    if (!cVal) {
        d2->CreateSolidColorBrush({ 0.494f, 0.941f, 0.784f, 1 }, &cVal);    // #7ef0c8
        d2->CreateSolidColorBrush({ 0.365f, 0.478f, 0.573f, 1 }, &cLab);    // #5d7a92
        d2->CreateSolidColorBrush({ 1.f, 0.545f, 0.596f, 1 }, &cWarn);      // #ff8b98
    }

    // ---- 8 displays rotulados: valor centrado na metade de baixo de cada tela ----
    {
        const double dv = st.mass > st.dryMass ? VE * std::log(st.mass / st.dryMass) : 0;
        const double vv = relV.dot(relR.normed());
        char b[64];
        std::string v[8];
        v[0] = fmtVel(relV.len());
        v[1] = st.phase == "landed" ? "na superfície" : fmtKmJ(std::max(0.0, alt));
        v[2] = std::string(vv >= 0 ? "+" : "−") + fmtVel(std::fabs(vv));
        v[3] = fmtVel(dv);
        snprintf(b, sizeof b, "%.0f%%", 100 * st.fuel / std::max(1.0, st.fuelMax)); v[4] = b;
        snprintf(b, sizeof b, "%.0f%%", 100 * st.o2 / std::max(1e-9, st.o2Max)); v[5] = b;
        if (st.thrCmd > 0) { snprintf(b, sizeof b, "QUEIMA %.0f%%", st.thrCmd * 100); v[6] = b; } else v[6] = "off";
        if (st.warp >= 1000) snprintf(b, sizeof b, "×%gk", st.warp / 1000); else snprintf(b, sizeof b, "×%g", st.warp);
        v[7] = b;
        static const float CXS[4] = { 211, 430, 648, 866 };     // borda esquerda das 4 colunas
        static const float RYS[2] = { 514, 601 };               // topo das 2 linhas
        const float DW = 205, DH = 75;
        for (int i = 0; i < 8; i++) {
            const float x = X(CXS[i % 4]), y = Y(RYS[i / 4]);
            // rótulo impresso na arte ocupa o terço de cima; o valor fica abaixo
            txtS(w8(v[i]), x, y + DH * k * 0.50f, DW * k, DH * k * 0.44f, 0.95f * vw, true, 1,
                i == 6 && st.thrCmd > 0 ? (ID2D1Brush*)bAmber : cVal);
        }
    }

    // ---- ADI — exatamente sobre o círculo desenhado na arte ----
    {
        const float cx = X(108.75f), cy = Y(588.f), R = 64.5f * k;
        bFx->SetColor({ 0.035f, 0.055f, 0.09f, 1 });
        d2->FillEllipse({ { cx, cy }, R + 1.5f * k, R + 1.5f * k }, bFx);   // cobre o ADI estático da arte
        drawADI(cx, cy, R, relR, relV);
    }

    // ---- tela de navegação (direita): 8 linhas rótulo/valor + teclas ----
    {
        const float nx = X(1089), ny = Y(514), nw = 234 * k, nh = 162 * k;
        const float pad = 0.4f * vw + 3 * k;
        const Body& tgt = BODIES[st.targetId];
        const double dT = st.pos.dist(BP[st.targetId]);
        // farol de dobra marcado como alvo substitui as infos de alvo
        const bool wBc = st.selIsWarp && warpDest().bodyId < 0;
        const std::string alvoN = wBc ? warpDest().nome : tgt.nome;
        const std::string alvoD = wBc
            ? fmtDistW(std::max(0.0, st.pos.dist(warpDestPos()) - warpDest().rVis))
            : fmtKmJ(std::max(0.0, dT - tgt.r));
        static const char* SASP[] = { "SEGURAR", "PRÓ-GRADE", "RETRÓGRADO", "RADIAL ↓", "RADIAL ↑", "ALVO" };
        static const char* SASK[] = { "hold", "pro", "retro", "radin", "radout", "tgt" };
        const char* sasT = "OFF";
        if (st.sas) { sasT = "SEGURAR"; for (int i = 0; i < 6; i++) if (st.sasMode == SASK[i]) sasT = SASP[i]; }
        struct Row { const wchar_t* k; std::string v; };
        const Row rows[8] = {
            { L"ALVO", alvoN },
            { L"DISTÂNCIA", alvoD },
            { L"TERRA", fmtKmJ(std::max(0.0, st.pos.dist(BP[3]) - BODIES[3].r)) },
            { L"CHEGADA", eta },
            { L"FASE", phasePt(st.phase) },
            { L"SAS", sasT },
            { L"CÂMERA", std::string(camFocus < 0 ? "Nave" : BODIES[camFocus].nome) + ": " + fmtKmJ(camDist * 1e5) },
            { L"MET", "T+ " + fmtT(st.met) },
        };
        const float fRow = 0.6f * vw, rowH = fRow * 1.25f + 0.012f * nw;
        const float gapK = 0.035f * nw;
        const float bhh = 0.75f * vw + 4 * k;             // botão SAIR CABINE
        const float total = 8 * rowH + gapK + bhh;
        float y = ny + (nh - total) / 2;
        for (auto& r : rows) {
            txtS(r.k, nx + pad, y, nw - 2 * pad, rowH, fRow, false, 0, cLab);
            txtS(w8(r.v), nx + pad, y, nw - 2 * pad, rowH, fRow, true, 2, cVal);
            y += rowH;
        }
        y += gapK;
        // SAIR CABINE — pequeno, embaixo das informações (equivale à tecla V)
        {
            const float bw2 = 0.60f * nw, bx2 = nx + (nw - bw2) / 2;
            const bool hov = g_mouseX >= bx2 && g_mouseX <= bx2 + bw2 && g_mouseY >= y && g_mouseY <= y + bhh;
            D2D1_ROUNDED_RECT br = { { bx2, y, bx2 + bw2, y + bhh }, 4 * k, 4 * k };
            bFx->SetColor({ 0.039f, 0.078f, 0.071f, 0.75f });
            d2->FillRoundedRectangle(&br, bFx);
            bFx->SetColor({ 0.494f, 0.941f, 0.784f, hov ? 0.85f : 0.45f });
            d2->DrawRoundedRectangle(&br, bFx, 1);
            txtS(L"SAIR CABINE", bx2, y, bw2, bhh, 0.6f * vw, true, 1,
                hov ? (ID2D1Brush*)bWhite : (ID2D1Brush*)cVal);
            btn(bx2, y, bw2, bhh, A_COCKPIT);
        }
    }

    // ---- TEMPO — botões exatamente sobre os slots desenhados na arte ----
    {
        static ID2D1SolidColorBrush* cOff = nullptr, * cOn = nullptr;
        if (!cOff) {
            d2->CreateSolidColorBrush({ 0.49f, 0.58f, 0.66f, 1 }, &cOff);   // #7d94a8
            d2->CreateSolidColorBrush({ 1.f, 0.824f, 0.478f, 1 }, &cOn);    // #ffd27a
        }
        for (int i = 0; i < N_WARPS; i++) {
            if (!admTwOk(i)) continue;                      // travado no F3 — slot fica vazio
            const float x = X(i % 2 ? 1394.2f : 1349.4f), y = Y(547.f + (i / 2) * 20.25f);
            const float bw = 41.3f * k, bh = 16.7f * k;
            const bool on = st.warpIdx == i;
            const bool hov = g_mouseX >= x && g_mouseX <= x + bw && g_mouseY >= y && g_mouseY <= y + bh;
            if (on) {
                D2D1_ROUNDED_RECT rr = { { x, y, x + bw, y + bh }, 3 * k, 3 * k };
                bFx->SetColor({ 1.f, 0.702f, 0.278f, 0.16f }); d2->FillRoundedRectangle(&rr, bFx);
                bFx->SetColor({ 1.f, 0.702f, 0.278f, 0.55f }); d2->DrawRoundedRectangle(&rr, bFx, 1);
            }
            char b[12];
            if (WARPS[i] >= 1000) snprintf(b, sizeof b, "×%dk", WARPS[i] / 1000); else snprintf(b, sizeof b, "×%d", WARPS[i]);
            txtS(w8(b), x, y, bw, bh, 0.52f * vw, false, 1, on ? cOn : (hov ? (ID2D1SolidColorBrush*)bWhite : cOff));
            btn(x, y, bw, bh, A_WARP0 + i);
        }
    }

    // ---- THR — alavanca âmbar dentro do trilho desenhado na arte ----
    {
        const float rx = X(1480.6f), rw = 11.8f * k, ry = Y(533.f), rh = 123.f * k;
        const float lh = rh * 0.09f, ly = ry + (rh - lh) * (1 - (float)st.thrCmd);
        D2D1_ROUNDED_RECT lv = { { rx - rw * 0.35f, ly, rx + rw * 1.35f, ly + lh }, 3 * k, 3 * k };
        bFx->SetColor({ 1.f, 0.702f, 0.278f, 0.30f });
        D2D1_ROUNDED_RECT gl = { { lv.rect.left - 3 * k, lv.rect.top - 3 * k, lv.rect.right + 3 * k, lv.rect.bottom + 3 * k }, 5 * k, 5 * k };
        d2->FillRoundedRectangle(&gl, bFx);
        bFx->SetColor({ 0.93f, 0.68f, 0.33f, 1 });
        d2->FillRoundedRectangle(&lv, bFx);
        char tb[8]; snprintf(tb, sizeof tb, "%.0f%%", st.thrCmd * 100);
        txtS(w8(tb), X(1464), Y(658), 39 * k, 16 * k, 0.6f * vw, true, 1, cVal);
        g_btns.push_back({ { X(1466), ry, X(1503), ry + rh }, A_THRS, 1, nullptr });   // aux=1 → vertical
    }

    drawGlassHUD(relR, relV, alt, sL, sT, sW, sH, fs);

    // ---- aviso no topo do vidro (#cp-warn: top 9.5% do palco) ----
    {
        const std::string wt = warnText(el, primBody());
        std::wstring wtxt;
        ID2D1Brush* wBr = cWarn;
        bool blink = false;
        if (st.extT > 150 && !st.over) {
            // térmico tem prioridade máxima — vermelho pulsante
            char tb[96]; std::snprintf(tb, sizeof tb, "TEMPERATURA EXTREMA — CASCO %.0f °C", st.extT);
            wtxt = w8("⚠ " + std::string(tb));
            wBr = bRed; blink = true;
        }
        else if (!wt.empty()) wtxt = w8("⚠ " + wt);
        else if (st.aligning) {
            wtxt = L"⟳ ALINHANDO ROTA — ";
            for (wchar_t ch : w8(BODIES[st.targetId].nome)) wtxt += (wchar_t)towupper(ch);
        }
        // logo abaixo da fita de rumo — não encosta nela
        if (!wtxt.empty() && (!blink || sinf((float)(uiClock * 9.0)) > -0.5f))
            txtS(wtxt, 0, cockpitGT() + 32, (float)uiW, 0.85f * vw * 1.6f, 0.85f * vw, true, 1, wBr);
    }

    // ---- botão INFO + painel no vidro direito ----
    {
        const float GRt = fs ? sL + sW * 0.74f : sL + sW;      // borda direita do vidro
        const float bw = 5.2f * vw, bh = 1.5f * vw;
        const float bx = GRt - 0.016f * sW - bw, by = sT + sH * 0.115f;
        D2D1_ROUNDED_RECT rr = { { bx, by, bx + bw, by + bh }, 4, 4 };
        bFx->SetColor({ 0.039f, 0.078f, 0.071f, 0.75f }); d2->FillRoundedRectangle(&rr, bFx);
        bFx->SetColor({ 0.494f, 0.941f, 0.784f, 0.45f }); d2->DrawRoundedRectangle(&rr, bFx, 1);
        txtS(g_cpInfo ? L"INFO ◂" : L"INFO ▸", bx, by, bw, bh, 0.65f * vw, true, 1, cVal);
        btn(bx, by, bw, bh, A_CPINFO);
        if (g_cpInfo) {
            const Body& p2 = primBody();
            const float pw = 0.175f * sW, f = 0.62f * vw, lh = f * 1.8f;
            const float px = GRt - 0.015f * sW - pw, py = sT + sH * 0.17f;
            const float ph = lh * 10 + 0.8f * vw + 14;
            D2D1_ROUNDED_RECT pr = { { px, py, px + pw, py + ph }, 8, 8 };
            bFx->SetColor({ 0.031f, 0.055f, 0.078f, 0.82f }); d2->FillRoundedRectangle(&pr, bFx);
            bFx->SetColor({ 0.431f, 0.906f, 1.f, 0.35f }); d2->DrawRoundedRectangle(&pr, bFx, 1);
            const float ix = px + 0.01f * sW, iw = pw - 0.02f * sW;
            float y = py + 6;
            std::wstring nm = L"INFO · ";
            for (wchar_t ch : w8(p2.nome)) nm += (wchar_t)towupper(ch);
            txtS(nm, ix, y, iw, lh, 0.55f * vw, false, 0, bCyan); y += lh;
            bFx->SetColor({ 0.133f, 0.188f, 0.247f, 1 }); line(ix, y, ix + iw, y, bFx, 1); y += 5;
            char b[96];
            auto irow = [&](const wchar_t* l, const std::string& v, ID2D1Brush* fg) {
                txtS(l, ix, y, iw, lh, f, false, 0, bDim);
                txtS(w8(v), ix, y, iw, lh, f, true, 2, fg);
                y += lh;
            };
            snprintf(b, sizeof b, "%.1f m/s²", p2.mu / (p2.r * p2.r)); irow(L"Gravidade", b, cVal);
            irow(L"Atmosfera", p2.atmo ? p2.atmo : "—", cVal);
            irow(L"Temp. corpo", p2.temp ? p2.temp : "—", cVal);
            snprintf(b, sizeof b, "%.0f°C · %.0f°C", st.extT, st.cabT);
            irow(L"Casco · Cabine", b, st.extT > 80 ? (ID2D1Brush*)bRed : cVal);
            snprintf(b, sizeof b, "%.2f UA", st.pos.len() / AU); irow(L"Dist. Sol", b, cVal);
            const char e0 = p2.eva ? p2.eva[0] : 'n';
            irow(L"EVA", e0 == 'n' ? "EVA impossível" : e0 == 's' ? "EVA com traje" : "EVA livre (sem traje)",
                e0 == 'n' ? (ID2D1Brush*)bRed : e0 == 's' ? (ID2D1Brush*)bAmber : (ID2D1Brush*)cVal);
            // relógios: a Terra conta o tempo coordenado (st.clock); a nave
            // conta o tempo próprio τ — divergem perto de massas e a ~c
            irow(L"Data na nave", fmtDate(st.clockShip), cVal);
            irow(L"Data na Terra", fmtDate(st.clock), cVal);
            const double lag = st.clock - st.clockShip;
            if (std::fabs(lag) > 0.5) {
                snprintf(b, sizeof b, lag > 0 ? "−%.2f s" : "+%.2f s", std::fabs(lag));
                irow(L"Defasagem τ", b, lag > 0.5 ? (ID2D1Brush*)bAmber : (ID2D1Brush*)cVal);
            }
        }
    }
}

// ---------- painel EVA + vinheta do capacete ----------
void drawEva() {
    const float pw = 230, ph = 116, px = 12, py = layout().ctrlY - ph - 10;
    panel(px, py, pw, ph);
    txt(fTitle, L"ASTRONAUTA — EVA", px + 12, py + 8, pw - 20, 18, bGreen);
    char b[128];
    snprintf(b, sizeof b, "TRAJE  %.0f°C", 21 + sin(st.met * 0.02) * 0.4);
    txt(fMono, w8(b), px + 12, py + 32, pw - 20, 16, bGreen);
    snprintf(b, sizeof b, "EXTERIOR  %.0f°C", st.extT);
    txt(fMono, w8(b), px + 12, py + 52, pw - 20, 16, st.extT > 80 ? bRed : bGreen);
    snprintf(b, sizeof b, "O₂  %.0f%%", 100 * st.o2 / std::max(1.0, st.o2Max));
    txt(fMono, w8(b), px + 12, py + 72, pw - 20, 16, bGreen);
    snprintf(b, sizeof b, "CORDÃO  conectado   EVA %s", fmtT(st.met - st.evaT0).c_str());
    txt(fMonoS, w8(b), px + 12, py + 92, pw - 20, 14, bDim);
}
void drawVignette() {
    // bordas suaves do capacete — gradiente radial escurecendo nas pontas
    ID2D1GradientStopCollection* stops = nullptr;
    const D2D1_GRADIENT_STOP st_[3] = {
        { 0.f, { 0, 0, 0, 0 } }, { 0.62f, { 0, 0, 0, 0 } }, { 1.f, { 0.02f, 0.03f, 0.05f, 0.96f } } };
    d2->CreateGradientStopCollection(st_, 3, &stops);
    ID2D1RadialGradientBrush* rb = nullptr;
    const D2D1_POINT_2F ctr = { uiW / 2.f, uiH / 2.f };
    d2->CreateRadialGradientBrush({ ctr, { 0, 0 }, uiW * 0.55f, uiH * 0.55f }, stops, &rb);
    d2->FillRectangle({ 0, 0, (float)uiW, (float)uiH }, rb);
    rb->Release(); stops->Release();
    // reflexo sutil do visor
    ID2D1SolidColorBrush* bv = nullptr;
    d2->CreateSolidColorBrush({ 0.5f, 0.6f, 0.7f, 0.05f }, {}, &bv);
    d2->FillEllipse({ {uiW * 0.32f, uiH * 0.2f}, uiW * 0.2f, uiH * 0.09f }, bv);
    bv->Release();
}

// ---------- controles de voo manual (#controls + SAS do menu de voo do JS) ----------
// acelerador arrastável, direção da queima (pró/retró/radial/livre), SAS e corte
