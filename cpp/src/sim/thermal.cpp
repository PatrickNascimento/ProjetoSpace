// thermal.cpp — componente do ProjetoSpace (extraído de sim.cpp)
#include "../sim.h"
#include "sim_internal.h"

double starTempK(const WarpDest& d) {
    if (!std::strcmp(d.id, "proxima"))    return 3000;   // anã vermelha ~M5
    if (!std::strcmp(d.id, "alfacen"))    return 5800;   // G2V + K1V
    if (!std::strcmp(d.id, "sirius"))     return 9900;   // A1V
    if (!std::strcmp(d.id, "vega"))       return 9600;   // A0V
    if (!std::strcmp(d.id, "betelgeuse")) return 3500;   // supergigante M1-M2
    return 0;
}

// ---------- térmica por sub-passo ----------
// Roda dentro do loop de chunks do simStep com h = duração do chunk — assim a
// massa térmica do casco integra de verdade em qualquer timewarp (um frame a
// ×500k não salta pro equilíbrio num passo só)
void thermStep(double h) {
    // casco em equilíbrio radiativo (Stefan-Boltzmann) com TODOS os emissores —
    // Sol + estrelas-farol — somando os fluxos no espaço T⁴:
    // T⁴_casco = Σ Tᵢ⁴·Rᵢ²/(4·dᵢ²)   (a 1 UA do Sol dá 278 K como antes)
    double f4 = 53.14;                                    // (2,7 K)⁴ — fundo cósmico
    const double RSun = 6.957e8;
    const double dSun = std::max(st.pos.len(), RSun);
    f4 += std::pow(5778.0, 4) * RSun * RSun / (4 * dSun * dSun);
    for (int i = 0; i < N_WARP_DESTS; i++) {
        const WarpDest& wd = WARP_DESTS[i];
        const double teff = starTempK(wd);
        if (teff <= 0) continue;
        const double d = std::max(st.pos.dist(warpDestPosI(i)), wd.rVis);
        f4 += std::pow(teff, 4) * wd.rVis * wd.rVis / (4 * d * d);
    }
    // aquecimento aerodinâmico — a mesma atmosfera do arrasto aquece o casco:
    // fluxo convectivo estagnado q ≈ k·√ρ·v³ (Sutton-Graves, proa ~2 m) entra
    // como σ·T⁴_extra — reentrada rápida cozinha, descida lenta esfria
    bool aeroHeat = false;
    const Body& primT = BODIES[st.primaryId];
    if (primT.rho0) {
        Vec3 rr, rv; relTo(st.primaryId, rr, rv);
        const double alt = rr.len() - primT.r;
        if (alt < 250e3 && alt > -1e3) {
            const double rho = primT.rho0 * std::exp(-std::max(0.0, alt) / primT.H);
            const Vec3 vs = surfVel(st.primaryId, rr);
            const double vAm = rv.dist(vs);
            const double q = 1.3e-4 * std::sqrt(rho) * vAm * vAm * vAm;   // W/m²
            f4 += q / 5.670374419e-8;
            aeroHeat = q > 1e3;
        }
    }
    // massa térmica do casco — converge ao equilíbrio com τ ≈ 2 min-sim:
    // atravessar um pico breve de calor não funde a nave instantaneamente
    const double tEq = std::pow(f4, 0.25) - 273.15;
    st.extT += (tEq - st.extT) * (1 - std::exp(-h / 120.0));
    if (st.extT > 150 && !st.heatWarned) {
        st.heatWarned = true;
        char tb[160];
        std::snprintf(tb, sizeof tb, aeroHeat
            ? "Casco superaquecendo — %.0f °C — reduza a velocidade"
            : "Casco superaquecendo — %.0f °C — afaste-se da estrela", st.extT);
        toast(tb, "bad");
    } else if (st.extT < 100) st.heatWarned = false;
    // o suporte de vida rejeita calor até ~80 °C de casco; acima disso a
    // cabine deriva até a temperatura externa e a tripulação cozinha junto
    const double cabAlvo = (st.o2 > 0 && st.health > 0 && !st.over && st.extT < 80) ? 21 : st.extT;
    st.cabT += (cabAlvo - st.cabT) * (1 - std::exp(-h / 3600));
    if (!st.over) {
        // cheat do F3 (noHeat): os limites de morte sobem p/ 10.000 °C —
        // a nave ainda esquenta e a telemetria mostra, mas nada queima
        if (st.extT >= (st.noHeat ? 10000 : 1000))    // casco funde
            endMission("A MISSÃO FALHOU", "a tripulação não sobreviveu", "bad");
        else if (st.cabT >= (st.noHeat ? 9000 : 75))  // cabine cozinha a tripulação
            endMission("A MISSÃO FALHOU", "a tripulação não sobreviveu", "bad");
    }
}

// ---------- passo principal ----------
