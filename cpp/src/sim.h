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
    double t = 0, tAbs = 0, rx = 0, rz = 0;
};

struct St {
    std::string phase = "pre";
    bool over = false;
    double met = 0, clock = 0, countT = 0;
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
    int crew = 3;
    double o2 = 0, o2Max = 1, health = 100;
    double warp = 1;
    int warpIdx = 0;
    int focusId = -1;             // -1 = nave
    bool o2warned = false;
    std::string lastSOI;
    double minAlt = 1e300;
    bool userPicked = false;
    bool cockpit = false, evading = false;
    bool eva = false;
    double evaYaw = 0, evaPitch = 0, evaT0 = 0;
    bool helmet = false;
    bool wantAlign = false, aligning = false, autoCam = true;
    bool infFuel = true, infO2 = true;   // enquanto em desenvolvimento: O₂ infinito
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
    double _corrRem = 0, _tWaitEval = -1e9;   // queima de correção armada (m/s restantes)
    Vec3 _corrDir;
    bool _pmLastOk = false; double _pmLastD = 1e300;
    double _gx = 0, _gz = 0, _drag = 0, _thr = 0, _altDrag = 0, _ax = 0, _az = 0;
    bool chimeReq = false;
    // destino selecionado no menu (espelho do <select>)
    int destSel = 9;
    // fim de missão (UI lê)
    std::string ovTitle, ovMsg, ovCls;
    // botões contextuais (UI lê)
    bool uiLand = false, uiEva = false, uiDep = false, uiTravel = false, uiFix = false, uiRetrace = false, uiCap = false;
};
extern St st;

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
