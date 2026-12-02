// sim.h — núcleo de simulação do Projeto Space (port C++ de js/main.js)
// Física 2D no plano XZ em metros/segundos; a cena 3D usa SC = 1e-5 (1 u = 100 km)
#pragma once
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>

// ---------- constantes ----------
inline constexpr double MU_SUN = 1.3271244e20;
inline constexpr double G0 = 9.80665, AU = 1.496e11;
inline constexpr double ISP = 450, VE = ISP * G0, TWR_PAD = 1.42, F_BASE = 7.2e6;
inline constexpr double O2_RATE = 0.84 / 86400;
inline constexpr double CDA_M = 7e-6;
inline constexpr double UNIT = 1e5, SC = 1 / UNIT;
inline constexpr double PI = 3.14159265358979323846;
inline const int WARPS[] = { 1, 10, 50, 100, 200, 500, 1000, 10000, 50000, 100000, 500000 };
inline constexpr int N_WARPS = 11;
inline constexpr int TRAJ_N = 3200;

// ---------- vetor ----------
struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator*(double k) const { return { x * k, y * k, z * k }; }
    Vec3& set(double a, double b, double c) { x = a; y = b; z = c; return *this; }
    Vec3& copy(const Vec3& o) { x = o.x; y = o.y; z = o.z; return *this; }
    Vec3& add(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& sub(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& addScaled(const Vec3& o, double k) { x += o.x * k; y += o.y * k; z += o.z * k; return *this; }
    Vec3& mul(double k) { x *= k; y *= k; z *= k; return *this; }
    Vec3& negate() { x = -x; y = -y; z = -z; return *this; }
    double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    double len() const { return std::sqrt(x * x + y * y + z * z); }
    double lenSq() const { return x * x + y * y + z * z; }
    double dist(const Vec3& o) const { return std::sqrt((x - o.x) * (x - o.x) + (y - o.y) * (y - o.y) + (z - o.z) * (z - o.z)); }
    Vec3& norm() { double l = len(); if (l > 0) { x /= l; y /= l; z /= l; } return *this; }
    Vec3 normed() const { Vec3 r = *this; r.norm(); return r; }
};

// ---------- corpos ----------
struct Body {
    const char* id;
    const char* nome;
    double mu, r, a, T, omega;
    int parent;              // índice em ORDER ou -1 (Sol)
    double rot, ang0;
    bool solid, giant;
    unsigned color;
    double rho0, H;
    const char* atmo;
    const char* eva;         // 'no' | 'suit' | 'free'
    const char* evaWhy;
    const char* temp;
    double soi, landAlt;
};

extern Body BODIES[10];
extern const char* ORDER[10];   // índice → id (ordem fixa)
int bodyIdx(const char* id);    // -1 se não existe
int bodyIdxStr(const std::string& id);
inline Body& B(int i) { return BODIES[i]; }
inline Body& B(const std::string& s) { return BODIES[bodyIdxStr(s)]; }

// efemérides na época st.clock
extern Vec3 BP[10], BV[10];
void ephem(double t);
void bodyPosAt(int id, double t, Vec3& out);

// ---------- estado ----------
struct Plan { std::string type; };   // 'direct' | 'parent' | 'escape'

struct TrajHit {
    bool on = false;
    int id = -1;
    int bcn = -1;             // >=0 → impacto previsto é num farol de WARP_DESTS
    double t = 0, tAbs = 0, rx = 0, rz = 0;
};

struct St {
    std::string phase = "pre";
    bool over = false;
    double met = 0, clock = 0, countT = 0;
    double clockShip = 0;   // tempo próprio acumulado da nave (τ, dilatação)
    Vec3 pos, vel;
    double mass = 0, fuel = 0, fuelMax = 500e3, fMax = F_BASE, dryMass = 22000;
    Vec3 thrustDir{ 1,0,0 };
    double thrCmd = 0, throttle = 0;
    std::string burnMode = "none";
    Vec3 freeDir{ 1,0,0 };
    bool ap = true;
    bool hasPlan = false; Plan plan;
    int targetId = 9;             // moon
    int capId = -1;
    int primaryId = 3, homeId = 3; // earth
    int primBcn = -1;             // >=0 → farol de WARP_DESTS é o primário local
    int crew = 3;
    double o2 = 0, o2Max = 1, health = 100;
    double warp = 1;
    int warpIdx = 0;
    int focusId = -1;             // -1 = nave
    bool o2warned = false;
    bool heatWarned = false;   // toast "casco superaquecendo" já emitido
    std::string lastSOI;
    double minAlt = 1e300;
    bool userPicked = false;
    bool cockpit = false, evading = false;
    bool eva = false;
    double evaYaw = 0, evaPitch = 0, evaT0 = 0;
    bool helmet = false;
    bool wantAlign = false, aligning = false, autoCam = true;
    bool infFuel = true, infO2 = true;   // enquanto em desenvolvimento: O₂ infinito
    bool noHeat = false;                 // F3: tolera qualquer temperatura (testes)
    double probeMul = 1;
    double extT = 5, cabT = 21;
    bool sas = true;
    std::string sasMode = "hold";
    Vec3 sasDir{ 0,0,1 };
    // internos do AP / preditores
    double _cruiseAt = -1e9, _pmAt = -1e9, _pmBest = 1e300, _probeAt = -1e9, _probeBest = 1e300;
    int _probeN = 0, _burnDir = 1;
    double _cruiseDvMag = -1;   // último Δv calculado pelo solver de cruzeiro (debug)
    int _cruiseWhy = -1;        // último caminho do solver (debug)
    double _corrRem = 0, _tWaitEval = -1e9, _tWaitSince = -1e9;   // correção armada + entrada no tWait
    Vec3 _corrDir;
    bool _pmLastOk = false; double _pmLastD = 1e300;
    double _gx = 0, _gz = 0, _drag = 0, _thr = 0, _altDrag = 0, _ax = 0, _az = 0;
    bool chimeReq = false;
    // destino selecionado no menu (espelho do <select>)
    int destSel = 9;
    // true → o alvo marcado é um farol de dobra (warpDestId em WARP_DESTS);
    // false → o alvo marcado é um corpo (destSel/targetId em BODIES)
    bool selIsWarp = false;
    // true → "espaço livre": sem destino — a dobra segue o rumo atual da nave
    bool freeNav = false;
    // fim de missão (UI lê)
    std::string ovTitle, ovMsg, ovCls;
    // botões contextuais (UI lê)
    bool uiLand = false, uiEva = false, uiDep = false, uiTravel = false, uiFix = false, uiRetrace = false, uiCap = false;
    // ---------- dobra de Alcubierre (viagens distantes) ----------
    bool   warpOn = false;        // bolha engajada
    double warpV = 0;             // v atual da bolha (fração de c)
    double warpVTarget = 10;      // v alvo escolhido no painel
    int    warpDestId = 0;        // índice em WARP_DESTS (0=Lua — igual ao alvo inicial)
    double warpDistM = 0;         // deslocamento acumulado em dobra (m)
    double warpDist0 = 0;         // distância ao destino no engate (progresso)
    double warpT = 0;             // relógio da viagem (s de simulação; τ = t)
    double exoticKg = 0;          // energia exótica, equivalente em massa (kg)
    double warpR = 200;           // raio da bolha (m)
    double warpShellM = 20;       // espessura da parede (m) — σ = 4/shell
    bool   warpArrived = false;
    double _exKey = -1;           // cache da energia exótica
    Vec3   warpDir{ 0,0,1 };      // rumo corrente da bolha
};
extern St st;

// ---------- destinos de dobra ----------
// Faróis fixos heliocêntricos para alvos fora do sistema (Plutão + estrelas);
// Lua e Marte apontam para os corpos reais de BODIES.
struct WarpDest {
    const char* id, * nome, * note;
    int      bodyId;    // >=0 → corpo real; -1 → farol fixo
    double   dist;      // distância heliocêntrica do farol (m)
    double   ang;       // direção eclíptica do farol (rad)
    double   rVis;      // raio visual/físico (m) — esfera emissiva p/ estrelas
    double   mu;        // parâmetro gravitacional GM (m³/s²) — faróis puxam de verdade
    unsigned color;
    double   horiz;     // raio do horizonte de eventos r_s = 2GM/c² (m); 0 = não é buraco negro
    double   rArr;      // raio de desengate da dobra (m); 0 = heurística padrão.
                        // A nave para a rArr·0.5 do centro — BH3: 1e8 → 50 mil km
};
extern WarpDest WARP_DESTS[];
extern const int N_WARP_DESTS;
double warpSafeR(const WarpDest& d);   // raio de desengate seguro da dobra (m)
extern const double C_LIGHT, LY_M;

// física da bolha — port direto de DobraEspacial/js/physics.js
double alcF(double r, double R, double sigma);
double alcFDr(double r, double R, double sigma);
double alcTheta(double xs, double r, double vFrac, double R, double sigma);
double alcRhoE(double xs, double rho, double vFrac, double R, double sigma);
double alcExoticKg(double R, double sigma, double vFrac);
double warpFactor(double vFrac);

const WarpDest& warpDest();
Vec3 warpDestPos();                // posição heliocêntrica atual do destino
Vec3 warpDestPosI(int i);          // posição heliocêntrica do farol i (corpo ou fixo)
double warpDestSOI(const WarpDest& d);  // SOI estimada do farol (m)
int  findBeaconPrim();             // índice do farol que domina a gravidade local (-1)
double warpRemainingM();
void warpEngage();
void warpDisengage();
void updateWarp(double sim, double dtReal);

// primário efetivo: farol de dobra quando st.primBcn >= 0, senão BODIES[primaryId]
const Body& primBody();            // corpo real ou Body sintetizado do farol
Vec3 primPosEff();                 // posição heliocêntrica do primário efetivo
Vec3 primVelEff();                 // velocidade do primário efetivo (0 p/ faróis)
void relToPrim(Vec3& r, Vec3& v);  // posição/velocidade relativas ao primário efetivo
double primZone(const WarpDest& d); // raio da zona de influência do farol (≤30 UA)

// trajetória prevista (compartilhada com o render)
extern float trajPos[TRAJ_N * 3];
extern float trajBase[TRAJ_N];
extern float trajDist[TRAJ_N];
extern int trajN;
extern TrajHit trajHit;
extern double trajMinRef;

// ---------- interface de UI (callbacks opcionais p/ headless) ----------
struct Toast { std::string msg, cls; double t0; };
extern std::vector<Toast> gToasts;
void toast(const std::string& msg, const char* cls = "");
void setPhase(const char* p);
void chime();
extern std::function<void(const std::string&, const char*)> onToast;
extern std::function<void(const char*)> onPhaseChange;
extern std::function<void(double)> simHook;
extern std::function<void(const char*)> simTrace;
extern bool simDbg;

// ---------- simulação ----------
double clampd(double x, double a, double b);
double wrapPi(double a);
double mod2pi(double a);
const Vec3& relTo_r(int id); const Vec3& relTo_v(int id);   // _r/_v compartilhados (como no JS)
Vec3 surfVel(int id, const Vec3& rel);
int findPrimary();
struct Orb { bool bound = false; double a = 0, e = 0, rp = 0, ra = 0, n = 0, nu = 0, M = 0, en = 0, rm = 0, vm = 0, rDotV = 0; };
Orb orbElems(const Vec3& r, const Vec3& v, double mu);
double meanAnom(double nu, double e);
double timeToRadius(const Orb& el, double rT, bool& ok);
void physStep(double h);
double maxStep();
double advance(double sim);
struct Cmd { Vec3 dir; bool hasDir = false; double thr = 0; };
Cmd autoCmd();
double windowTime(bool& ok);
double coastIgnite(bool& ok);
void simStep(double dtSim);
void consumeO2(double sim);
void postStep();
void endMission(const char* title, const std::string& msg, const char* cls);

// preditores
void ephAt(double t);
double trajH(double px, double pz);
struct PM { double d = 1e300, t = 0, mx = 0, mz = 0; int hit = -1; double rMax = 0; };
PM predictFrom(double px, double pz, double vx, double vz, double t0, int tid);
PM predictCoast(int tid, double kx, double kz);
bool probeTLI(int tid);
void updateTraj();
Vec3 interceptDv(int tid);
extern double gClosing;

// ações dos botões (espelham os handlers do index.html)
void travelClick();
void capClick();
void landClick();
void depClick();
void fixClick();
void retraceClick();
void cutEngine();
void setWarpIdx(int i);
void setBurn(const char* m);
void forceBurn(const char* m);
void takeControl();
void setInfFuel(bool on);
void refuel();
void launch(const char* mat, int crew, double fuelT, int o2days);
void simReset();

// ---------- progressão — XP, órbitas visitadas e missões (progress.cfg) ----------
struct Prog {
    double xp = 0;            // total acumulado
    bool orbited[10] = {};    // primeira órbita de cada corpo (1..9)
    bool landed[10] = {};     // pouso por corpo
    bool eva = false;         // já fez uma saída EVA
    bool mission[16] = {};    // missões concluídas (índice em MISSIONS)
    bool warpUnlocked = false;// conquista Urano+Netuno → DOBRA + todos os faróis
    double xpNav = 0;         // metros navegados p/ XP passivo (fora de dobra)
};
extern Prog g_prog;
struct Mission { const char* nome; const char* desc; int xp; int body; char kind; };
extern const Mission MISSIONS[];
extern const int N_MISSIONS;
void progLoad();                       // lê progress.cfg
void progSave();                       // grava progress.cfg
bool progEvent(char* name, int* xp, bool* ach);
void progReset();  // consome o próximo evento p/ o FX
void progStep();                       // detecta órbita/pouso/EVA → premia (chamado no postStep)
