// world.cpp — componente do ProjetoSpace (extraído de sim.cpp)
#include "../sim.h"
#include "sim_internal.h"

Body BODIES[10] = {
    // id       nome       mu              r          a            T                    om par rot         ang0 solid giant color     rho0  H      atmo                                              eva     evaWhy                                          temp           soi landAlt
    { "sun",     "Sol",      MU_SUN,          6.957e8,   0,          1,                   0,-1, 0,          0,   false,false, 0xffc95e, 0,    0,     "Plasma — H ~73%, He ~25%",                       "no",   "radiação extrema e ~5.500 °C",               "5.505 °C",    0, 0 },
    { "mercury", "Mercúrio", 2.2032e13,       2.4397e6,  5.791e10,   87.969 * 86400,      0,-1, 1.240e-6,   0.7, true, false, 0x8f8a84, 0,    0,     "Exosfera ínfima — O, Na, H (traços)",            "suit", "vácuo — traje obrigatório",                "−173 a 427 °C",0, 150e3 },
    { "venus",   "Vênus",    3.24859e14,      6.0518e6,  1.0821e11,  224.701 * 86400,     0,-1, -4.05e-7,   2.1, true, false, 0xd9b98a, 65,   15900, "96,5% CO₂ · 3,5% N₂ · pressão 92 atm",         "no",   "465 °C e 92 atm destroem o traje",         "465 °C",      0, 320e3 },
    { "earth",   "Terra",    3.986004418e14,  6.371e6,   1.496e11,   365.256 * 86400,     0,-1, 7.2921159e-5,0,   true, false, 0x2a6bd4, 1.225,8500,  "78% N₂ · 21% O₂ · 1% Ar — respirável",        "free", "atmosfera respirável",                     "15 °C",       0, 300e3 },
    { "mars",    "Marte",    4.2828e13,       3.3895e6,  2.2794e11,  686.980 * 86400,     0,-1, 7.088e-5,   4.0, true, false, 0xc1562e, 0.020,11100, "95% CO₂ · 2,7% N₂ · 1,6% Ar · 0,006 atm",     "suit", "vácuo frio — traje obrigatório",         "−63 °C",      0, 250e3 },
    { "jupiter", "Júpiter",  1.26686e17,      6.9911e7,  7.7848e11,  4332.59 * 86400,     0,-1, 1.76e-4,    5.3, false,true,  0xc9a87c, 0,    0,     "90% H₂ · 10% He — sem superfície",             "no",   "gigante gasoso — sem superfície",          "−110 °C",     0, 0 },
    { "saturn",  "Saturno",  3.7931e16,       5.8232e7,  1.4267e12,  10759.2 * 86400,     0,-1, 1.63e-4,    1.2, false,true,  0xd8c191, 0,    0,     "96% H₂ · 3% He — sem superfície",             "no",   "gigante gasoso — sem superfície",          "−140 °C",     0, 0 },
    { "uranus",  "Urano",    5.7939e15,       2.5362e7,  2.8707e12,  30688.5 * 86400,     0,-1, -1.01e-4,   3.6, false,true,  0x9fd8dd, 0,    0,     "83% H₂ · 15% He · 2% CH₄ — sem superfície",  "no",   "gigante gasoso — sem superfície",          "−195 °C",     0, 0 },
    { "neptune", "Netuno",   6.8365e15,       2.4622e7,  4.4984e12,  60182.0 * 86400,     0,-1, 1.08e-4,    5.9, false,true,  0x3f66d4, 0,    0,     "80% H₂ · 19% He · 1% CH₄ — sem superfície",  "no",   "gigante gasoso — sem superfície",          "−200 °C",     0, 0 },
    { "moon",    "Lua",      4.9048695e12,    1.7374e6,  3.844e8,    27.321661 * 86400,   0, 3, 2.66e-6,    1.2, true, false, 0x9a9a9a, 0,    0,     "Sem atmosfera",                               "suit", "vácuo — traje obrigatório",                "−20 a 120 °C",0, 200e3 },
};
const char* ORDER[10] = { "sun", "mercury", "venus", "earth", "mars", "jupiter", "saturn", "uranus", "neptune", "moon" };
static const int PAR[10] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 3 };   // índice do parente

int bodyIdx(const char* id) {
    for (int i = 0; i < 10; i++) if (!strcmp(BODIES[i].id, id)) return i;
    return -1;
}
int bodyIdxStr(const std::string& s) { return bodyIdx(s.c_str()); }

void initBodies() {
    static bool done = false;
    if (done) return; done = true;
    for (int i = 0; i < 10; i++) {
        Body& b = BODIES[i];
        b.parent = PAR[i];
        b.soi = b.parent >= 0 ? b.a * std::pow(b.mu / BODIES[b.parent].mu, 0.4) : HUGE_VAL;
        b.omega = 2 * PI / b.T;
    }
}

// ---------- efemérides analíticas ----------
Vec3 BP[10], BV[10];
// baricentro Terra–Lua (comentário físico no JS)
const double K_EM = 4.9048695e12 / (3.986004418e14 + 4.9048695e12);
void ephem(double t) {
    initBodies();
    for (int i = 0; i < 10; i++) {
        const Body& b = BODIES[i];
        if (b.parent < 0) { BP[i].set(0, 0, 0); BV[i].set(0, 0, 0); continue; }
        const double an = b.ang0 + b.omega * t;
        const double px = std::cos(an) * b.a, pz = std::sin(an) * b.a;
        const double vx = -std::sin(an) * b.a * b.omega, vz = std::cos(an) * b.a * b.omega;
        const Vec3& pp = BP[b.parent]; const Vec3& pv = BV[b.parent];
        BP[i].set(pp.x + px, 0, pp.z + pz);
        BV[i].set(pv.x + vx, 0, pv.z + vz);
    }
    // desloca Terra e Lua juntas — baricentro na órbita circular
    const double ox = BP[9].x - BP[3].x, oz = BP[9].z - BP[3].z;
    const double ovx = BV[9].x - BV[3].x, ovz = BV[9].z - BV[3].z;
    BP[3].x -= K_EM * ox; BP[3].z -= K_EM * oz;
    BV[3].x -= K_EM * ovx; BV[3].z -= K_EM * ovz;
    BP[9].x -= K_EM * ox; BP[9].z -= K_EM * oz;
    BV[9].x -= K_EM * ovx; BV[9].z -= K_EM * ovz;
}
void bodyPosAt(int id, double t, Vec3& out) {
    const Body& b = BODIES[id];
    out.set(0, 0, 0);
    if (b.parent < 0) return;
    bodyPosAt(b.parent, t, out);
    const double an = b.ang0 + b.omega * t;
    out.x += std::cos(an) * b.a;
    out.z += std::sin(an) * b.a;
    if (id == 3) {   // mesma correção baricêntrica de ephem()
        const double man = BODIES[9].ang0 + BODIES[9].omega * t;
        out.x -= K_EM * std::cos(man) * BODIES[9].a;
        out.z -= K_EM * std::sin(man) * BODIES[9].a;
    }
}

// ---------- estado ----------
const double C_LIGHT = 299792458.0;
const double LY_M = 9.4607304725808e15;
static constexpr double G_NEWTON = 6.67430e-11;

// destinos — port de js/data.js DESTINATIONS. Lua/Marte apontam para os corpos
// reais; os demais são faróis fixos heliocêntricos (o sistema só tem 10 corpos).
WarpDest WARP_DESTS[] = {
    // id          nome                        nota                             corpo  distância (m)   ângulo  raio visual  GM (m³/s²)      cor
    { "lua",       "Lua",                     "1,28 s-luz — corpo real",        9,   0,           0,    0,       0,              0x000000 },
    { "marte",     "Marte",                   "~12,5 min-luz — corpo real",     4,   0,           0,    0,       0,              0x000000 },
    { "plutao",    "Plutão",                  "~5,5 h-luz — anão gelado",      -1,   5.913e12,    3.50, 1.19e6,  8.696e11,       0xcbb59a },
    { "proxima",   "Proxima Centauri",        "4,25 al — estrela mais próxima",-1,   4.2465*LY_M, 0.55, 1.07e7,  0.1221*MU_SUN,  0xff8050 },
    { "alfacen",   "Alpha Centauri",          "4,37 al — sistema triplo",      -1,   4.37*LY_M,   0.95, 1.30e7,  2.0*MU_SUN,     0xffd9a0 },
    { "sirius",    "Sirius",                  "8,61 al — mais brilhante do céu",-1,  8.611*LY_M,  1.70, 1.46e7,  3.06*MU_SUN,    0xd0e2ff },
    { "vega",      "Vega",                    "25,0 al — antiga estrela polar",-1,   25.04*LY_M,  2.40, 2.10e7,  2.14*MU_SUN,    0xa8c8ff },
    { "betelgeuse","Betelgeuse",              "548 al — supergigante vermelha",-1,   548.0*LY_M,  3.20, 6.40e8,  16.5*MU_SUN,    0xff5838 },
    { "centro",    "Centro Galáctico",        "26.673 al — Sgr A*",            -1,   26673.0*LY_M,4.30, 1.50e10, 4.15e6*MU_SUN,  0xff9fd0, 0 },
    { "andromeda", "Andrômeda (M31)",         "2,54 Mal — galáxia espiral",    -1,   2.537e6*LY_M,5.30, 7.50e10, 1.2e12*MU_SUN,  0xcfa8ff, 0 },
    // Gaia BH3 — buraco negro estelar mais massivo conhecido na Via Láctea
    // (33 M☉, binário adormecido em Aquila, medido pela sonda Gaia/EDR3 em
    // 2024 a 590 pc ≈ 1.926 al). horiz = r_s ≈ 97,5 km;
    // rVis aqui é o raio externo do disco de acreção residual (~22 r_s)
    { "gaiabh3",   "Gaia BH3",                "1.926 al — buraco negro, 33 M☉",-1,   1926.0*LY_M, 2.85, 2.20e6,  33.0*MU_SUN,    0x9fd4ff,
      2 * 33.0 * 1.3271244e20 / (299792458.0 * 299792458.0), 1.0e8 },
};
const int N_WARP_DESTS = (int)(sizeof(WARP_DESTS) / sizeof(WARP_DESTS[0]));

// f(r) = [tanh σ(r+R) − tanh σ(r−R)] / 2 tanh σR — degrau suave: 1 dentro, 0 fora
double alcF(double r, double R, double sigma) {
    const double tR = std::tanh(sigma * R);
    if (tR == 0) return 0;
    return (std::tanh(sigma * (r + R)) - std::tanh(sigma * (r - R))) / (2 * tR);
}

// df/dr (1/m) — só a casca contribui
double alcFDr(double r, double R, double sigma) {
    const double tR = std::tanh(sigma * R);
    if (tR == 0) return 0;
    const double c1 = std::cosh(sigma * (r + R)), c2 = std::cosh(sigma * (r - R));
    return sigma * (1 / (c1 * c1) - 1 / (c2 * c2)) / (2 * tR);
}

// θ = v_s (x_s/r_s)·f′(r_s) — expansão do volume: <0 à frente, >0 atrás (1/m)
double alcTheta(double xs, double r, double vFrac, double R, double sigma) {
    if (r < 1e-12) return 0;
    return vFrac * (xs / r) * alcFDr(r, R, sigma);
}

// ρ_E = −(c⁴/8πG)·v²·(ρ²/4r²)·f′²  (J/m³) — sempre negativa: matéria exótica
double alcRhoE(double xs, double rho, double vFrac, double R, double sigma) {
    const double r = std::sqrt(xs * xs + rho * rho);
    if (r < 1e-12) return 0;
    const double fp = alcFDr(r, R, sigma);
    return -(C_LIGHT * C_LIGHT * C_LIGHT * C_LIGHT) / (8 * PI * G_NEWTON)
         * vFrac * vFrac * (rho * rho / (4 * r * r)) * fp * fp;
}

// integral numérica da energia exótica (dV = 2πρ dρ dx, malha 220×140) → kg (E/c²)
double alcExoticKg(double R, double sigma, double vFrac) {
    if (vFrac == 0) return 0;
    const double xMax = 3 * R, rhoMax = 3 * R;
    const int nx = 220, nr = 140;
    const double dx = 2 * xMax / nx, dr = rhoMax / nr;
    double E = 0;
    for (int i = 0; i < nx; i++) {
        const double xs = -xMax + (i + 0.5) * dx;
        for (int j = 0; j < nr; j++) {
            const double rho = (j + 0.5) * dr;
            E += alcRhoE(xs, rho, vFrac, R, sigma) * 2 * PI * rho * dr * dx;
        }
    }
    return E / (C_LIGHT * C_LIGHT);   // kg (negativo)
}

// fator de dobra estilo Star Trek: v = w³c
double warpFactor(double vFrac) { return std::cbrt(std::max(vFrac, 0.0)); }

const WarpDest& warpDest() { return WARP_DESTS[st.warpDestId]; }

Vec3 warpDestPosI(int i) {
    const WarpDest& d = WARP_DESTS[i];
    if (d.bodyId >= 0) return BP[d.bodyId];
    return Vec3(std::cos(d.ang) * d.dist, 0, std::sin(d.ang) * d.dist);
}
Vec3 warpDestPos() { return warpDestPosI(st.warpDestId); }

// SOI estimada do farol pela fórmula de Laplace r·(m/M)^(2/5) —
// Plutão ≈ 0,02 UA, as estrelas sempre >30 UA
double warpDestSOI(const WarpDest& d) {
    if (d.bodyId >= 0) return BODIES[d.bodyId].soi;
    return d.dist * std::pow(std::max(d.mu, 1.0) / MU_SUN, 0.4);
}

// raio de desengate da dobra — a nave para a warpSafeR·0.5 do centro.
// Estrelas: a chegada É o limite térmico seguro — parada onde o casco
// equilibra ~60 °C (o suporte de vida rejeita até ~80 °C); aproximar mais
// é só a motor, com alertas. O rArr explícito só pode afastar, nunca letal.
double warpSafeR(const WarpDest& d) {
    if (d.bodyId >= 0) return std::max(BODIES[d.bodyId].r * 8.0, 2e7);
    const double teff = starTempK(d);
    if (teff > 0) {
        double r = 2.0 * d.rVis * teff * teff / (2.0 * 333 * 333);
        r = std::max(r, d.mu / (0.3 * C_LIGHT * 0.3 * C_LIGHT) * 1.2);  // órbita subluminal
        if (d.rArr > 0) r = std::max(r, d.rArr);
        return r;
    }
    if (d.rArr > 0) return d.rArr;                                     // BH3: 1e8 → 50 mil km
    double r = std::max(d.rVis * 20.0, std::min(30.0 * AU, warpDestSOI(d) * 0.5));
    return std::max(r, d.mu / (0.3 * C_LIGHT * 0.3 * C_LIGHT) * 1.2);    // órbita subluminal
}

// zona de influência do farol: dentro dela ele vira o primário local
double primZone(const WarpDest& d) { return std::min(30.0 * AU, warpDestSOI(d)); }

// farol que domina a gravidade local (o de maior aceleração dentro da zona)
int findBeaconPrim() {
    int best = -1; double bestA = 0;
    for (int i = 0; i < N_WARP_DESTS; i++) {
        const WarpDest& wd = WARP_DESTS[i];
        if (wd.bodyId >= 0 || wd.mu <= 0) continue;
        const double dd = st.pos.dist(warpDestPosI(i));
        if (dd > primZone(wd)) continue;
        const double a = wd.mu / (dd * dd);
        if (a > bestA) { bestA = a; best = i; }
    }
    return best;
}

// corpo efetivo para telemetria/elementos — farol sintetizado como Body
const Body& primBody() {
    if (st.primBcn < 0) return BODIES[st.primaryId];
    static Body bcBody;
    const WarpDest& wd = WARP_DESTS[st.primBcn];
    const bool bh = wd.horiz > 0;
    const bool star = wd.mu > 1e18 && !bh;
    bcBody.id = wd.id; bcBody.nome = wd.nome;
    bcBody.mu = wd.mu; bcBody.r = bh ? wd.horiz : wd.rVis;
    bcBody.a = wd.dist; bcBody.T = 0; bcBody.omega = 0;
    bcBody.parent = -1; bcBody.rot = 0; bcBody.ang0 = wd.ang;
    bcBody.solid = false; bcBody.giant = false;
    bcBody.color = wd.color;
    bcBody.rho0 = 0; bcBody.H = 0;
    bcBody.atmo = star ? "plasma estelar" : (bh ? "—" : nullptr);
    bcBody.eva = "n";
    bcBody.evaWhy = star ? "fotosfera incineradora"
                  : bh ? "horizonte de eventos — quem entra não sai"
                  : "sem suporte à EVA";
    bcBody.temp = nullptr;
    bcBody.soi = warpDestSOI(wd); bcBody.landAlt = 0;
    return bcBody;
}
Vec3 primPosEff() { return st.primBcn >= 0 ? warpDestPosI(st.primBcn) : BP[st.primaryId]; }
Vec3 primVelEff() { return st.primBcn >= 0 ? Vec3(0, 0, 0) : BV[st.primaryId]; }
void relToPrim(Vec3& r, Vec3& v) { r.copy(st.pos).sub(primPosEff()); v.copy(st.vel).sub(primVelEff()); }
