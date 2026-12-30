// warp.cpp — componente do ProjetoSpace (extraído de sim.cpp)
#include "../sim.h"
#include "sim_internal.h"

double warpRemainingM() { return st.freeNav ? HUGE_VAL : st.pos.dist(warpDestPos()); }

void warpEngage() {
    if (st.phase == "pre" || st.phase == "count" || st.phase == "landed" || st.over) {
        toast("Dobra indisponível agora — decole primeiro", "bad");
        return;
    }
    if (st.warpArrived) { st.warpArrived = false; st.warpDistM = 0; }
    st.warpDist0 = warpRemainingM();
    st.warpOn = true;
    if (st.freeNav) {
        // dobra livre — o rumo é a velocidade no instante do engate (a nave
        // "aponta" pela trajetória); travado aqui, segue linha reta
        if (st.vel.lenSq() > 1) st.warpDir.copy(st.vel).norm();
        else if (st.thrustDir.lenSq() > 1e-3) st.warpDir.copy(st.thrustDir).norm();
        toast(std::string("Bolha engajada — rumo livre · v = ") + std::to_string((int)st.warpVTarget) + "c", "warn");
        return;
    }
    toast(std::string("Bolha engajada — alvo v = ") + std::to_string((int)st.warpVTarget) + "c · " + warpDest().nome, "warn");
}

void warpDisengage() {
    st.warpOn = false;
    toast("Bolha desengatada — decaimento do campo", "warn");
}

// Avança a dobra. sim = segundos de simulação do frame, dtReal = segundos reais
// (a rampa de v segue o tempo real como no JS).
void updateWarp(double sim, double dtReal) {
    const double goal = st.warpOn ? st.warpVTarget : 0;
    const double rate = st.warpOn ? 0.6 : 0.9;         // desengate mais rápido
    st.warpV += (goal - st.warpV) * std::min(1.0, rate * dtReal);
    if (std::fabs(st.warpV - goal) < 1e-4) st.warpV = goal;

    if (st.warpV > 0 && !st.warpArrived) {
        if (st.freeNav) {
            // rumo livre — linha reta na direção travada no engate; nunca
            // "chega": o piloto desengata quando quiser (estrelas no caminho
            // ainda puxam gravidade e podem incinerar — física normal)
            const double ds = st.warpV * C_LIGHT * sim;
            st.pos.addScaled(st.warpDir, ds);
            st.warpDistM += ds;
            st.warpT += sim;
        } else {
        // rumo corrigido a cada passo para o destino (concessão de gameplay —
        // no JS o curso é uma linha reta; aqui o alvo pode estar em órbita)
        Vec3 to; to.copy(warpDestPos()).sub(st.pos);
        const double rem = to.len();
        if (rem > 1) st.warpDir.copy(to).mul(1.0 / rem);

        // chegada — a dobra SÓ desengata onde é seguro: warpSafeR já inclui o
        // piso térmico das estrelas (~60 °C de equilíbrio de casco). Em warp
        // de tempo alto um passo cobre ~1e13 m: capar o deslocamento na borda
        // do limiar para não saltar sobre o destino
        const WarpDest& d = warpDest();
        const double rArr = warpSafeR(d);
        double ds = st.warpV * C_LIGHT * sim;         // metros (tempo sim)
        if (rem <= ds + rArr * 0.9) ds = std::max(0.0, rem - rArr * 0.5);
        st.pos.addScaled(st.warpDir, ds);
        st.warpDistM += ds;
        st.warpT += sim;

        if (st.pos.dist(warpDestPos()) <= rArr) {
            st.warpArrived = true;
            st.warpOn = false;
            // solta a bolha de uma vez: a gravidade do destino só volta
            // com warpV < 0,5 — deixar decair de ~mil c devagar deixava a
            // nave balística por milhões de s-sim e ela escapava do poço
            st.warpV = 0.4;
            if (d.bodyId >= 0) {
                // inserção orbital como nos faróis — chegar co-movendo (vel
                // relativa zero) deixava a nave despencar no corpo: em
                // timewarp alto a queda de ~20 mil km fechava num frame e a
                // missão terminava em IMPACTO logo após "Destino alcançado"
                const Body& b = BODIES[d.bodyId];
                Vec3 u; u.copy(warpDestPos()).sub(st.pos);
                const double rr = std::max(b.r + 1.0, u.len()); u.mul(1.0 / rr);
                const double vc = std::sqrt(b.mu / rr);
                st.vel.copy(BV[d.bodyId]);
                st.vel.x -= u.z * vc; st.vel.z += u.x * vc;
                st.primaryId = d.bodyId;
                st.targetId = d.bodyId;
                st.primBcn = -1;
                if (phaseIs({ "cruise","escape","tWait","tBurn" })) setPhase("orbit");
                char ob[160];
                std::snprintf(ob, sizeof ob, "Órbita circular a %.0f km — %s", (rr - b.r) / 1e3, b.nome);
                toast(ob, "warn");
            } else if (d.mu > 0) {
                // inserção orbital: velocidade circular no raio de chegada,
                // tangente no plano eclíptico — antes a nave parava em vel=0
                // e despencava no poço, saindo estilingada pelo centro
                Vec3 u; u.copy(warpDestPos()).sub(st.pos);
                const double rr = std::max(1.0, u.len()); u.mul(1.0 / rr);
                const double vc = std::sqrt(d.mu / rr);
                st.vel.set(-u.z * vc, 0, u.x * vc);
                st.primBcn = st.warpDestId;
                if (phaseIs({ "cruise","escape","tWait","tBurn" })) setPhase("orbit");
                char ob[160];
                if (rr < 0.05 * AU)
                    std::snprintf(ob, sizeof ob, "Órbita circular a %.0f km — %s", rr / 1e3, d.nome);
                else
                    std::snprintf(ob, sizeof ob, "Órbita circular a %.1f UA — %s", rr / AU, d.nome);
                toast(ob, "warn");
                if (starTempK(d) > 0)
                    toast("Desengate no limite térmico seguro — aproximar mais é por sua conta", "warn");
            } else {
                st.vel.set(0, 0, 0);                  // farol: para no espaço
            }
            toast(std::string("Destino alcançado: ") + d.nome, "warn");
        }
        }
    }

    // energia exótica ∝ v² → zero inativa; recalcula quando v estabiliza
    progStep();

    if (st.warpV < 0.005) st.exoticKg = 0;
    else if (st.warpOn && std::fabs(st.warpV - st.warpVTarget) < 0.5
             && std::fabs(st.warpV - st._exKey) > 0.01) {
        st._exKey = st.warpV;
        st.exoticKg = alcExoticKg(st.warpR, 4.0 / st.warpShellM, st.warpV);
    }
}
