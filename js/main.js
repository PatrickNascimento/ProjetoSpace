/* ============================================================
   PROJETO SPACE — Simulador do Sistema Solar
   N-corpos: Sol + 8 planetas + Lua em órbitas reais.
   Transferências, captura orbital, aterrissagem e EVA.
   ============================================================ */
(() => {
'use strict';

// ---------- constantes ----------
const MU_SUN = 1.3271244e20;
const G0 = 9.80665, AU = 1.496e11;
const ISP = 450, VE = ISP * G0, TWR_PAD = 1.42, F_BASE = 7.2e6;
const O2_RATE = 0.84 / 86400;
const CDA_M = 7e-6;                        // arrasto: Cd·A/massa efetiva (m²/kg)
const UNIT = 1e5, SC = 1 / UNIT;           // 1 unidade 3D = 100 km
const WARPS = [1, 10, 50, 100, 200, 500, 1000, 10000, 50000, 100000, 500000];

// ---------- corpos do sistema ----------
// a = semi-eixo da órbita ao redor do parente (m), T = período (s), r = raio (m)
const BODIES = {
  sun:     { nome: 'Sol',      mu: MU_SUN,        r: 6.957e8,  a: 0,        T: 1,              parent: null,    rot: 0,        solid: false, color: 0xffc95e, ang0: 0,
             atmo: 'Plasma — H ~73%, He ~25%', eva: 'no', evaWhy: 'radiação extrema e ~5.500 °C', temp: '5.505 °C', landAlt: 0 },
  mercury: { nome: 'Mercúrio', mu: 2.2032e13,     r: 2.4397e6, a: 5.791e10, T: 87.969 * 86400, parent: 'sun',  rot: 1.240e-6,  solid: true, color: 0x8f8a84, ang0: 0.7,
             atmo: 'Exosfera ínfima — O, Na, H (traços)', eva: 'suit', evaWhy: 'vácuo — traje obrigatório', temp: '−173 a 427 °C', landAlt: 150e3 },
  venus:   { nome: 'Vênus',    mu: 3.24859e14,    r: 6.0518e6, a: 1.0821e11, T: 224.701 * 86400, parent: 'sun', rot: -4.05e-7,  solid: true, color: 0xd9b98a, ang0: 2.1,
             atmo: '96,5% CO₂ · 3,5% N₂ · pressão 92 atm', rho0: 65, H: 15900, eva: 'no', evaWhy: '465 °C e 92 atm destroem o traje', temp: '465 °C', landAlt: 320e3 },
  earth:   { nome: 'Terra',    mu: 3.986004418e14, r: 6.371e6, a: 1.496e11,  T: 365.256 * 86400, parent: 'sun', rot: 7.2921159e-5, solid: true, color: 0x2a6bd4, ang0: 0,
             atmo: '78% N₂ · 21% O₂ · 1% Ar — respirável', rho0: 1.225, H: 8500, eva: 'free', evaWhy: 'atmosfera respirável', temp: '15 °C', landAlt: 300e3 },
  mars:    { nome: 'Marte',    mu: 4.2828e13,     r: 3.3895e6, a: 2.2794e11, T: 686.980 * 86400, parent: 'sun', rot: 7.088e-5,  solid: true, color: 0xc1562e, ang0: 4.0,
             atmo: '95% CO₂ · 2,7% N₂ · 1,6% Ar · 0,006 atm', rho0: 0.020, H: 11100, eva: 'suit', evaWhy: 'vácuo frio — traje obrigatório', temp: '−63 °C', landAlt: 250e3 },
  jupiter: { nome: 'Júpiter',  mu: 1.26686e17,    r: 6.9911e7, a: 7.7848e11, T: 4332.59 * 86400, parent: 'sun', rot: 1.76e-4,   solid: false, color: 0xc9a87c, ang0: 5.3, giant: true,
             atmo: '90% H₂ · 10% He — sem superfície', eva: 'no', evaWhy: 'gigante gasoso — sem superfície', temp: '−110 °C', landAlt: 0 },
  saturn:  { nome: 'Saturno',  mu: 3.7931e16,     r: 5.8232e7, a: 1.4267e12, T: 10759.2 * 86400, parent: 'sun', rot: 1.63e-4,   solid: false, color: 0xd8c191, ang0: 1.2, giant: true, ring: true,
             atmo: '96% H₂ · 3% He — sem superfície', eva: 'no', evaWhy: 'gigante gasoso — sem superfície', temp: '−140 °C', landAlt: 0 },
  uranus:  { nome: 'Urano',    mu: 5.7939e15,     r: 2.5362e7, a: 2.8707e12, T: 30688.5 * 86400, parent: 'sun', rot: -1.01e-4,  solid: false, color: 0x9fd8dd, ang0: 3.6, giant: true,
             atmo: '83% H₂ · 15% He · 2% CH₄ — sem superfície', eva: 'no', evaWhy: 'gigante gasoso — sem superfície', temp: '−195 °C', landAlt: 0 },
  neptune: { nome: 'Netuno',   mu: 6.8365e15,     r: 2.4622e7, a: 4.4984e12, T: 60182 * 86400,   parent: 'sun', rot: 1.08e-4,   solid: false, color: 0x3f66d4, ang0: 5.9, giant: true,
             atmo: '80% H₂ · 19% He · 1% CH₄ — sem superfície', eva: 'no', evaWhy: 'gigante gasoso — sem superfície', temp: '−200 °C', landAlt: 0 },
  moon:    { nome: 'Lua',      mu: 4.9048695e12,  r: 1.7374e6, a: 3.844e8,   T: 27.321661 * 86400, parent: 'earth', rot: 2.66e-6, solid: true, color: 0x9a9a9a, ang0: 1.2,
             atmo: 'Sem atmosfera', eva: 'suit', evaWhy: 'vácuo — traje obrigatório', temp: '−20 a 120 °C', landAlt: 200e3 },
};
const ORDER = ['sun', 'mercury', 'venus', 'earth', 'mars', 'jupiter', 'saturn', 'uranus', 'neptune', 'moon'];

// SOI = a·(μ/μ_parente)^0.4
for (const id of ORDER) {
  const b = BODIES[id];
  b.id = id;
  b.soi = b.parent ? b.a * Math.pow(b.mu / BODIES[b.parent].mu, 0.4) : Infinity;
  b.omega = 2 * Math.PI / b.T;
}
BODIES.sun.soi = Infinity;

// ---------- efemérides analíticas ----------
const BP = {}, BV = {};
for (const id of ORDER) { BP[id] = new THREE.Vector3(); BV[id] = new THREE.Vector3(); }
// baricentro Terra–Lua: a Terra real balança ~4.670 km ao redor do baricentro
// comum. Sem isso a atração lunar plena (~3e-5 m/s²) agiria na nave sem a
// compensação do movimento da Terra — uma maré ~30× maior que a real que
// bombeia a excentricidade de órbitas baixas ao longo de dias
const K_EM = BODIES.moon.mu / (BODIES.earth.mu + BODIES.moon.mu);
function ephem(t) {
  for (const id of ORDER) {
    const b = BODIES[id];
    if (!b.parent) { BP[id].set(0, 0, 0); continue; }
    const an = b.ang0 + b.omega * t;
    const px = Math.cos(an) * b.a, pz = Math.sin(an) * b.a;
    const vx = -Math.sin(an) * b.a * b.omega, vz = Math.cos(an) * b.a * b.omega;
    const pp = BP[b.parent], pv = BV[b.parent];
    BP[id].set(pp.x + px, 0, pp.z + pz);
    BV[id].set(pv.x + vx, 0, pv.z + vz);
  }
  // desloca Terra e Lua juntas para o baricentro ficar na órbita circular —
  // a distância Terra↔Lua não muda, só o conjunto gira em torno do ponto certo
  const ox = BP.moon.x - BP.earth.x, oz = BP.moon.z - BP.earth.z;
  const ovx = BV.moon.x - BV.earth.x, ovz = BV.moon.z - BV.earth.z;
  BP.earth.x -= K_EM * ox; BP.earth.z -= K_EM * oz;
  BV.earth.x -= K_EM * ovx; BV.earth.z -= K_EM * ovz;
  BP.moon.x -= K_EM * ox; BP.moon.z -= K_EM * oz;
  BV.moon.x -= K_EM * ovx; BV.moon.z -= K_EM * ovz;
}
// posição de um corpo num instante arbitrário (para rumo de interceptação)
const _fut = new THREE.Vector3();
function bodyPosAt(id, t, out) {
  const b = BODIES[id];
  out.set(0, 0, 0);
  if (!b.parent) return out;
  bodyPosAt(b.parent, t, out);
  const an = b.ang0 + b.omega * t;
  out.x += Math.cos(an) * b.a;
  out.z += Math.sin(an) * b.a;
  if (id === 'earth') {   // mesma correção baricêntrica de ephem()
    const man = BODIES.moon.ang0 + BODIES.moon.omega * t;
    out.x -= K_EM * Math.cos(man) * BODIES.moon.a;
    out.z -= K_EM * Math.sin(man) * BODIES.moon.a;
  }
  return out;
}

// ---------- estado ----------
const st = {
  phase: 'pre', over: false,
  met: 0, clock: 0, countT: 0,
  pos: new THREE.Vector3(), vel: new THREE.Vector3(),
  mass: 0, fuel: 0, fuelMax: 500e3, fMax: F_BASE, dryMass: 22000,
  thrustDir: new THREE.Vector3(1, 0, 0),
  thrCmd: 0, throttle: 0, burnMode: 'none',
  freeDir: new THREE.Vector3(1, 0, 0),
  ap: true, plan: null, targetId: 'moon', capId: null,
  primaryId: 'earth', homeId: 'earth',
  crew: 3, o2: 0, o2Max: 1, health: 100,
  warp: 1, warpIdx: 0, focusId: 'ship',
  o2warned: false, lastSOI: '',
  minAlt: Infinity, userPicked: false,
  cockpit: false, evading: false,
  eva: false, evaYaw: 0, evaPitch: 0, evaT0: 0,
  wantAlign: false, aligning: false, autoCam: true,
  infFuel: true, probeMul: 1, extT: 5, cabT: 21,
  sas: true, sasMode: 'hold', sasDir: new THREE.Vector3(0, 0, 1)
};

const SAS_PT = { hold: 'SEGURAR', pro: 'PRÓ-GRADE', retro: 'RETRÓGRADO', radin: 'RADIAL ↓', radout: 'RADIAL ↑', tgt: 'ALVO' };
const PHASE_PT = {
  pre: 'PRÉ-LANÇAMENTO', count: 'CONTAGEM', ascent: 'SUBIDA',
  coastApo: 'ARCO BALÍSTICO', circ: 'CIRCULARIZAÇÃO', orbit: 'EM ÓRBITA',
  escape: 'ESCAPANDO DA SOI', tWait: 'AGUARDANDO JANELA',
  tBurn: 'QUEIMA DE TRANSFERÊNCIA', cruise: 'CRUZEIRO INTERPLANETÁRIO',
  capture: 'INSERÇÃO ORBITAL', deorbit: 'DESORBITANDO',
  descent: 'DESCIDA — ATERRISSAGEM', landed: 'NA SUPERFÍCIE',
  dead: 'MISSÃO PERDIDA'
};

// ---------- utilidades ----------
const clamp = (x, a, b) => Math.min(b, Math.max(a, x));
const sstep = x => { x = clamp(x, 0, 1); return x * x * (3 - 2 * x); };
const wrapPi = a => ((a + Math.PI) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI) - Math.PI;
const mod2pi = a => ((a % (2 * Math.PI)) + 2 * Math.PI) % (2 * Math.PI);
const $ = id => document.getElementById(id);

function fmtKm(m) {
  const k = Math.abs(m) / 1000;
  if (k > 2e7) return (k / AU * 1e3).toFixed(2) + ' UA';
  return (k >= 1000 ? Math.round(k).toLocaleString('pt-BR') : k.toFixed(1)) + ' km';
}
function fmtVel(v) { return v >= 1000 ? (v / 1000).toFixed(2) + ' km/s' : Math.round(v) + ' m/s'; }
function fmtT(s) {
  if (!isFinite(s)) return '—';
  s = Math.max(0, Math.round(s));
  const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600),
        m = Math.floor(s % 3600 / 60), ss = s % 60;
  const hm = `${String(h).padStart(2, '0')}:${String(m).padStart(2, '0')}:${String(ss).padStart(2, '0')}`;
  return d > 0 ? `${d}d ${hm}` : hm;
}
function toast(msg, cls) {
  const el = document.createElement('div');
  el.className = 'toast' + (cls ? ' ' + cls : '');
  el.textContent = msg;
  $('toast-wrap').appendChild(el);
  setTimeout(() => el.classList.add('fade'), 4200);
  setTimeout(() => el.remove(), 5000);
  while ($('toast-wrap').children.length > 4) $('toast-wrap').firstChild.remove();
}
function setPhase(p) {
  if (globalThis.SIMTRACE) globalThis.SIMTRACE(`phase→${p} clock=${st.clock.toFixed(0)} met=${st.met.toFixed(0)}`);
  st.phase = p; $('phase').textContent = PHASE_PT[p] || p;
  st._corrRem = 0; // correção pendente de outra fase não se aplica mais
  trajHit = null; // mudou de fase = estado mudou: previsão anterior não vale mais
  if (p === 'orbit') { st.wantAlign = false; st.aligning = false; }  // viagem cumprida — não deixar mira antiga disparar depois
}

// ---------- som de confirmação (rota nivelada) ----------
let _actx = null;
function chime() {
  try {
    _actx = _actx || new (window.AudioContext || window.webkitAudioContext)();
    const o = _actx.createOscillator(), g = _actx.createGain();
    o.connect(g); g.connect(_actx.destination);
    o.type = 'sine';
    o.frequency.setValueAtTime(880, _actx.currentTime);
    o.frequency.setValueAtTime(1046.5, _actx.currentTime + 0.11);
    o.frequency.setValueAtTime(1318.5, _actx.currentTime + 0.22);
    g.gain.setValueAtTime(0.14, _actx.currentTime);
    g.gain.exponentialRampToValueAtTime(0.001, _actx.currentTime + 0.55);
    o.start(); o.stop(_actx.currentTime + 0.55);
  } catch (e) { }
}

// ---------- vetores relativos ----------
const _r = new THREE.Vector3(), _v = new THREE.Vector3();
function relTo(id) {
  _r.copy(st.pos).sub(BP[id]);
  _v.copy(st.vel).sub(BV[id]);
  return { r: _r, v: _v };
}
function surfVel(id, rel) {
  const w = BODIES[id].rot;
  return new THREE.Vector3(-w * rel.z, 0, w * rel.x);   // ω × r no plano XZ
}
function findPrimary() {
  let best = 'sun', bestSoi = Infinity;
  for (const id of ORDER) {
    if (id === 'sun') continue;
    const b = BODIES[id];
    if (b.soi < bestSoi && st.pos.distanceTo(BP[id]) < b.soi) { best = id; bestSoi = b.soi; }
  }
  return best;
}

// ---------- elementos orbitais ----------
function orbElems(r, v, mu) {
  const rm = r.length(), vm = v.length();
  const en = vm * vm / 2 - mu / rm;
  const rDotV = r.dot(v);
  const k1 = vm * vm - mu / rm;
  const ev = new THREE.Vector3(
    (k1 * r.x - rDotV * v.x) / mu,
    (k1 * r.y - rDotV * v.y) / mu,
    (k1 * r.z - rDotV * v.z) / mu);
  const e = ev.length();
  if (en >= 0) return { bound: false, e, en, rm, vm, rDotV };
  const a = -mu / (2 * en);
  const rp = a * (1 - e), ra = a * (1 + e);
  const n = Math.sqrt(mu / (a * a * a));
  let nu = e > 1e-6 ? Math.acos(clamp(ev.dot(r) / (e * rm), -1, 1)) : 0;
  if (rDotV < 0) nu = 2 * Math.PI - nu;
  let M = 0;
  if (e < 1) {
    const E = 2 * Math.atan(Math.sqrt((1 - e) / (1 + e)) * Math.tan(nu / 2));
    M = mod2pi(E - e * Math.sin(E));
  }
  return { bound: true, a, e, rp, ra, n, nu, M, en, rm, vm, rDotV };
}
function meanAnom(nu, e) {
  const E = 2 * Math.atan(Math.sqrt((1 - e) / (1 + e)) * Math.tan(nu / 2));
  return mod2pi(E - e * Math.sin(E));
}
function timeToRadius(el, rT) {
  if (!el.bound || el.e >= 1 || rT < el.rp || rT > el.ra) return null;
  const p = el.a * (1 - el.e * el.e);
  const c = clamp((p / rT - 1) / el.e, -1, 1);
  const nuOut = Math.acos(c), nuIn = 2 * Math.PI - nuOut;
  const t1 = mod2pi(meanAnom(nuOut, el.e) - el.M) / el.n;
  const t2 = mod2pi(meanAnom(nuIn, el.e) - el.M) / el.n;
  return Math.min(t1, t2);
}

// ---------- cena 3D ----------
const canvas = $('scene');
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, logarithmicDepthBuffer: true });
renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
renderer.setSize(innerWidth, innerHeight);
renderer.outputEncoding = THREE.sRGBEncoding;

const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(55, innerWidth / innerHeight, 0.02, 5e10);
scene.add(new THREE.AmbientLight(0x334455, 0.55));
const sunLight = new THREE.PointLight(0xfff4e0, 1.9, 0, 0);
scene.add(sunLight);

// esfera celeste — o universo pintado dentro de uma esfera gigante oca.
// raio 4e10 unidades: inalcançável — as estrelas nunca chegam perto.
(function skybox() {
  const c = document.createElement('canvas');
  c.width = 2048; c.height = 1024;
  const x = c.getContext('2d');
  let seed = 424243;
  const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  // base — azul profundo, quase negro
  const g0 = x.createLinearGradient(0, 0, 0, 1024);
  g0.addColorStop(0, '#02030a'); g0.addColorStop(0.5, '#040614'); g0.addColorStop(1, '#02030a');
  x.fillStyle = g0; x.fillRect(0, 0, 2048, 1024);
  // Via Láctea — faixa inclinada de nebulosidade com núcleo mais denso
  x.save();
  x.translate(1024, 512); x.rotate(-0.42); x.translate(-1024, -512);
  const gauss = () => (rnd() + rnd() + rnd() + rnd() - 2) * 0.5;
  for (let i = 0; i < 3200; i++) {
    const px = rnd() * 2048, py = 512 + gauss() * 130;
    const a = 0.015 + rnd() * 0.08, rr = 0.5 + rnd() * rnd() * 4.5, hue = rnd();
    x.fillStyle = hue < 0.6 ? `rgba(190,205,235,${a})` : hue < 0.8 ? `rgba(235,215,190,${a})` : `rgba(170,190,255,${a})`;
    x.beginPath(); x.arc(px, py, rr, 0, 7); x.fill();
  }
  // nuvens escuras de poeira correndo pela faixa
  for (let i = 0; i < 55; i++) {
    const px = rnd() * 2048, py = 512 + gauss() * 40;
    x.fillStyle = `rgba(2,3,8,${0.04 + rnd() * 0.08})`;
    x.beginPath(); x.arc(px, py, 5 + rnd() * 20, 0, 7); x.fill();
  }
  x.restore();
  // nebulas coloridas difusas
  const nebs = [
    [420, 300, '120,60,180'], [1500, 700, '40,140,160'], [900, 200, '180,90,60'],
    [1850, 350, '70,90,200'], [600, 850, '150,60,110'], [1200, 480, '60,160,130']
  ];
  for (const [nx, ny, col] of nebs) {
    const g = x.createRadialGradient(nx, ny, 0, nx, ny, 70 + rnd() * 45);
    g.addColorStop(0, `rgba(${col},${0.035 + rnd() * 0.035})`);
    g.addColorStop(1, `rgba(${col},0)`);
    x.fillStyle = g; x.fillRect(nx - 160, ny - 160, 320, 320);
  }
  // 9000 estrelas pequenas — um campo mais denso e mais profundo
  for (let i = 0; i < 9000; i++) {
    const px = rnd() * 2048, py = rnd() * 1024, m = rnd();
    const rr = m < 0.85 ? rnd() * 0.55 + 0.2 : m < 0.98 ? rnd() * 0.9 + 0.55 : rnd() * 1.1 + 1.0;
    const b = 0.2 + rnd() * 0.7, t = rnd();
    const col = t < 0.62 ? '255,255,255' : t < 0.8 ? '190,215,255' : t < 0.93 ? '255,230,190' : '255,170,150';
    x.fillStyle = `rgba(${col},${b})`;
    x.beginPath(); x.arc(px, py, rr, 0, 7); x.fill();
    if (rr > 1.6) {
      const g = x.createRadialGradient(px, py, 0, px, py, rr * 3.5);
      g.addColorStop(0, `rgba(${col},0.25)`); g.addColorStop(1, `rgba(${col},0)`);
      x.fillStyle = g; x.fillRect(px - rr * 3.5, py - rr * 3.5, rr * 7, rr * 7);
    }
  }
  const tex = new THREE.CanvasTexture(c);
  tex.encoding = THREE.sRGBEncoding;
  const dome = new THREE.Mesh(
    new THREE.SphereGeometry(4e10, 64, 32),
    new THREE.MeshBasicMaterial({ map: tex, side: THREE.BackSide, depthWrite: false })
  );
  dome.renderOrder = -10;
  scene.add(dome);
})();

// texturas procedurais
const texLoader = new THREE.TextureLoader();
function canvasTex(id) {
  const b = BODIES[id], c = document.createElement('canvas');
  c.width = 256; c.height = 128;
  const x = c.getContext('2d');
  const hex = n => '#' + n.toString(16).padStart(6, '0');
  x.fillStyle = hex(b.color); x.fillRect(0, 0, 256, 128);
  let seed = id.length * 977 + 13;
  const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  if (b.giant) {
    for (let i = 0; i < 14; i++) {
      const y = rnd() * 128, h = 4 + rnd() * 12;
      x.fillStyle = `rgba(${100 + rnd() * 155 | 0},${80 + rnd() * 120 | 0},${60 + rnd() * 100 | 0},${0.25 + rnd() * 0.4})`;
      x.fillRect(0, y, 256, h);
    }
  } else {
    for (let i = 0; i < 260; i++) {
      x.fillStyle = `rgba(${rnd() * 60 | 0},${rnd() * 60 | 0},${rnd() * 60 | 0},${0.1 + rnd() * 0.25})`;
      const rr = 1 + rnd() * 7;
      x.beginPath(); x.arc(rnd() * 256, rnd() * 128, rr, 0, 7); x.fill();
    }
    if (id === 'mars' || id === 'earth') {
      x.fillStyle = 'rgba(255,255,255,.85)';
      x.fillRect(0, 0, 256, 8); x.fillRect(0, 120, 256, 8);
    }
    if (id === 'venus') {
      x.fillStyle = 'rgba(255,244,214,.35)';
      for (let i = 0; i < 10; i++) x.fillRect(0, rnd() * 128, 256, 3 + rnd() * 8);
    }
  }
  const t = new THREE.CanvasTexture(c);
  t.encoding = THREE.sRGBEncoding;
  return t;
}

// corpos: esferas + órbitas feitas de pequenas partículas (~20% alpha)
const bodyMesh = {};
const orbitLines = {};
const orbitPtsMat = new THREE.PointsMaterial({
  color: 0x9fc8ff, size: 0.5, transparent: true, opacity: 0.2,
  depthWrite: false, sizeAttenuation: true });
for (const id of ORDER) {
  const b = BODIES[id];
  if (b.parent) {
    const N = 420, pos = new Float32Array(N * 3);
    for (let i = 0; i < N; i++) {
      const a2 = i / N * 2 * Math.PI;
      pos[i * 3] = Math.cos(a2) * b.a * SC;
      pos[i * 3 + 2] = Math.sin(a2) * b.a * SC;
    }
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
    const l = new THREE.Points(g, orbitPtsMat);
    orbitLines[id] = l;
    scene.add(l);
  }
  const seg = b.r * SC > 100 ? 64 : 48;
  const mat = id === 'sun'
    ? new THREE.MeshBasicMaterial({ color: 0xffd76e })
    : new THREE.MeshPhongMaterial({ color: b.color, shininess: 12 });
  const mesh = new THREE.Mesh(new THREE.SphereGeometry(b.r * SC, seg, seg), mat);
  if (id === 'earth') texLoader.load(TEX_EARTH, t => { t.encoding = THREE.sRGBEncoding; mat.map = t; mat.color.set(0xffffff); mat.needsUpdate = true; });
  else if (id === 'moon') texLoader.load(TEX_MOON, t => { t.encoding = THREE.sRGBEncoding; mat.map = t; mat.color.set(0xffffff); mat.needsUpdate = true; });
  else if (id !== 'sun') { mat.map = canvasTex(id); mat.color.set(0xffffff); }
  bodyMesh[id] = mesh;
  scene.add(mesh);
}
// brilho do Sol
(function sunGlow() {
  const c = document.createElement('canvas'); c.width = c.height = 128;
  const x = c.getContext('2d');
  const g = x.createRadialGradient(64, 64, 4, 64, 64, 64);
  g.addColorStop(0, 'rgba(255,220,140,1)'); g.addColorStop(0.3, 'rgba(255,170,60,.5)'); g.addColorStop(1, 'rgba(255,140,40,0)');
  x.fillStyle = g; x.fillRect(0, 0, 128, 128);
  const spr = new THREE.Sprite(new THREE.SpriteMaterial({ map: new THREE.CanvasTexture(c), blending: THREE.AdditiveBlending, depthWrite: false }));
  spr.scale.setScalar(BODIES.sun.r * SC * 3.2);
  bodyMesh.sun.add(spr);
})();
// anel de Saturno
(function saturnRing() {
  const ring = new THREE.Mesh(
    new THREE.RingGeometry(BODIES.saturn.r * SC * 1.25, BODIES.saturn.r * SC * 2.3, 96),
    new THREE.MeshBasicMaterial({ color: 0xcbb98d, transparent: true, opacity: 0.5, side: THREE.DoubleSide })
  );
  ring.rotation.x = Math.PI / 2 - 0.35;
  bodyMesh.saturn.add(ring);
})();
// atmosferas visíveis (Terra, Vênus e gigantes)
for (const id of ['earth', 'venus', 'jupiter', 'saturn', 'uranus', 'neptune']) {
  const b = BODIES[id];
  const mat = new THREE.ShaderMaterial({
    uniforms: { c: { value: new THREE.Color(id === 'earth' || id === 'uranus' || id === 'neptune' ? 0x5e9fff : 0xffd9a0) } },
    vertexShader: `varying vec3 vN; void main(){ vN = normalize(normalMatrix * normal);
      gl_Position = projectionMatrix * modelViewMatrix * vec4(position,1.0); }`,
    fragmentShader: `uniform vec3 c; varying vec3 vN; void main(){
      float i = pow(0.7 - dot(vN, vec3(0.,0.,1.)), 3.5);
      gl_FragColor = vec4(c, 1.0) * i; }`,
    blending: THREE.AdditiveBlending, side: THREE.BackSide, transparent: true, depthWrite: false
  });
  bodyMesh[id].add(new THREE.Mesh(new THREE.SphereGeometry(b.r * SC * (b.giant ? 1.012 : 1.03), 64, 64), mat));
}

// terreno procedural (aparece perto da superfície)
const terrain = (() => {
  const geo = new THREE.PlaneGeometry(10, 10, 48, 48);
  const pos = geo.attributes.position;
  let seed = 1234567;
  const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  const bumps = [];
  for (let i = 0; i < 26; i++) bumps.push({ x: (rnd() - 0.5) * 9, y: (rnd() - 0.5) * 9, r: 0.5 + rnd() * 2.0, h: 0.1 + rnd() * 0.55 });
  for (let i = 0; i < pos.count; i++) {
    let z = 0;
    for (const b of bumps) {
      const d = Math.hypot(pos.getX(i) - b.x, pos.getY(i) - b.y);
      if (d < b.r) z += b.h * Math.cos(d / b.r * Math.PI / 2);
    }
    pos.setZ(i, z);
  }
  geo.computeVertexNormals();
  const m = new THREE.Mesh(geo, new THREE.MeshLambertMaterial({ color: 0x888888 }));
  m.visible = false;
  scene.add(m);
  return m;
})();

// nave
const ship = new THREE.Group();
(function buildShip() {
  const alu = new THREE.MeshStandardMaterial({ color: 0xc8ccd4, metalness: 0.75, roughness: 0.35 });
  const dark = new THREE.MeshStandardMaterial({ color: 0x30363e, metalness: 0.6, roughness: 0.5 });
  const body = new THREE.Mesh(new THREE.CylinderGeometry(0.55, 0.55, 3.0, 24), alu);
  body.position.y = 0.4;
  const nose = new THREE.Mesh(new THREE.ConeGeometry(0.55, 1.3, 24), alu);
  nose.position.y = 2.55;
  const bell = new THREE.Mesh(new THREE.CylinderGeometry(0.34, 0.75, 0.9, 24, 1, true), dark);
  bell.position.y = -1.5;
  const panMat = new THREE.MeshStandardMaterial({ color: 0x1d3fae, metalness: 0.4, roughness: 0.5, emissive: 0x0a1550 });
  const p1 = new THREE.Mesh(new THREE.BoxGeometry(4.6, 0.04, 1.3), panMat);
  p1.position.y = 0.7;
  ship.add(body, nose, bell, p1);
})();
scene.add(ship);

const flame = new THREE.Mesh(
  new THREE.ConeGeometry(0.6, 2.6, 20, 1, true),
  new THREE.MeshBasicMaterial({ color: 0xffa845, transparent: true, opacity: 0.85, blending: THREE.AdditiveBlending, depthWrite: false, side: THREE.DoubleSide }));
flame.position.y = -3.0;
flame.rotation.x = Math.PI;
flame.visible = false;
ship.add(flame);

const marker = new THREE.Mesh(
  new THREE.RingGeometry(0.8, 1.0, 32),
  new THREE.MeshBasicMaterial({ color: 0x6ee7ff, transparent: true, opacity: 0.8, side: THREE.DoubleSide, depthWrite: false }));
scene.add(marker);

// astronauta de EVA — boneco de polígonos preso por cordão; filho da nave
// herda posição/escala/orientação, então fica à deriva junto ao casco
const astro = new THREE.Group();
(function buildAstro() {
  const suit = new THREE.MeshStandardMaterial({ color: 0xe8ecf4, roughness: 0.75, metalness: 0.05 });
  const gear = new THREE.MeshStandardMaterial({ color: 0x99a3b0, roughness: 0.6, metalness: 0.25 });
  const visorM = new THREE.MeshStandardMaterial({ color: 0x2a1d08, roughness: 0.15, metalness: 0.9, emissive: 0x201100 });
  const torso = new THREE.Mesh(new THREE.BoxGeometry(0.34, 0.46, 0.22), suit);
  const helmet = new THREE.Mesh(new THREE.SphereGeometry(0.17, 12, 10), suit);
  helmet.position.y = 0.40;
  const visor = new THREE.Mesh(new THREE.BoxGeometry(0.20, 0.11, 0.07), visorM);
  visor.position.set(0, 0.40, 0.15);
  const pack = new THREE.Mesh(new THREE.BoxGeometry(0.26, 0.34, 0.16), gear);
  pack.position.set(0, 0.04, -0.19);
  const armL = new THREE.Mesh(new THREE.CylinderGeometry(0.05, 0.05, 0.38, 8), suit);
  armL.position.set(-0.24, 0.06, 0); armL.rotation.z = 0.4;
  const armR = new THREE.Mesh(new THREE.CylinderGeometry(0.05, 0.05, 0.38, 8), suit);
  armR.position.set(0.24, 0.06, 0); armR.rotation.z = -0.4;
  const legL = new THREE.Mesh(new THREE.CylinderGeometry(0.06, 0.06, 0.42, 8), suit);
  legL.position.set(-0.09, -0.46, 0); legL.rotation.z = 0.12;
  const legR = new THREE.Mesh(new THREE.CylinderGeometry(0.06, 0.06, 0.42, 8), suit);
  legR.position.set(0.09, -0.46, 0); legR.rotation.z = -0.12;
  astro.add(torso, helmet, visor, pack, armL, armR, legL, legR);
  astro.visible = false;
})();
ship.add(astro);

// cordão umbilical — curva com folga do casco até o astronauta
const TETH_N = 20;
const tethGeo = new THREE.BufferGeometry();
const tethPos = new Float32Array((TETH_N + 1) * 3);
tethGeo.setAttribute('position', new THREE.BufferAttribute(tethPos, 3));
const tether = new THREE.Line(tethGeo, new THREE.LineBasicMaterial({ color: 0xdfe6ee }));
tether.visible = false;
tether.frustumCulled = false;
ship.add(tether);
const _tAnchor = new THREE.Vector3(0.55, -0.9, 0);   // ponto de ancoragem no casco
const _te = new THREE.Vector3();

// etiquetas com o nome de cada corpo — sempre visíveis, pra localizar os planetas
function makeLabel(text) {
  const c = document.createElement('canvas'); c.width = 256; c.height = 64;
  const x = c.getContext('2d');
  x.font = 'bold 30px Consolas, monospace';
  x.textAlign = 'center'; x.textBaseline = 'middle';
  x.fillStyle = 'rgba(159,216,255,.95)';
  x.shadowColor = '#000'; x.shadowBlur = 8;
  x.fillText(text, 128, 32);
  const spr = new THREE.Sprite(new THREE.SpriteMaterial({
    map: new THREE.CanvasTexture(c), transparent: true, depthTest: false, opacity: 0.9 }));
  scene.add(spr);
  return spr;
}
const labels = {};
for (const id of ORDER) labels[id] = makeLabel(BODIES[id].nome.toUpperCase());

// farol pulsante no corpo-alvo selecionado
const beacon = (() => {
  const c = document.createElement('canvas'); c.width = c.height = 128;
  const x = c.getContext('2d');
  const g = x.createRadialGradient(64, 64, 2, 64, 64, 64);
  g.addColorStop(0, 'rgba(150,255,190,1)');
  g.addColorStop(0.25, 'rgba(110,255,160,.65)');
  g.addColorStop(1, 'rgba(60,255,140,0)');
  x.fillStyle = g; x.fillRect(0, 0, 128, 128);
  const spr = new THREE.Sprite(new THREE.SpriteMaterial({
    map: new THREE.CanvasTexture(c), blending: THREE.AdditiveBlending, depthTest: false, transparent: true }));
  spr.visible = false;
  scene.add(spr);
  return spr;
})();

// partículas de exaustão
const PMAX = 900;
const pGeo = new THREE.BufferGeometry();
const pPos = new Float32Array(PMAX * 3);
pGeo.setAttribute('position', new THREE.BufferAttribute(pPos, 3));
const pMat = new THREE.PointsMaterial({ color: 0xffc27a, size: 0.05, transparent: true, opacity: 0.9, blending: THREE.AdditiveBlending, depthWrite: false });
const parts = new THREE.Points(pGeo, pMat);
parts.frustumCulled = false;
scene.add(parts);
const pDat = []; for (let i = 0; i < PMAX; i++) pDat.push({ life: 0, vx: 0, vy: 0, vz: 0 });
let pNext = 0, pAcc = 0;

// trajetória prevista — linha tracejada animada mostrando a direção do voo
const TRAJ_N = 3200;
const trajGeo = new THREE.BufferGeometry();
const trajPos = new Float32Array(TRAJ_N * 3);
trajGeo.setAttribute('position', new THREE.BufferAttribute(trajPos, 3));
const trajDist = new Float32Array(TRAJ_N);      // distância acumulada p/ o tracejado
const trajBase = new Float32Array(TRAJ_N);      // base sem o offset de animação
trajGeo.setAttribute('lineDistance', new THREE.BufferAttribute(trajDist, 1));
const trajMat = new THREE.LineDashedMaterial({ color: 0x58c8ff, dashSize: 1, gapSize: 1, transparent: true, opacity: 0.65 });
const traj = new THREE.Line(trajGeo, trajMat);
traj.frustumCulled = false;
trajGeo.setDrawRange(0, 0);
scene.add(traj);
let trajHit = null, trajN = 0, dashAnim = 0, flowOff = 0;

// pontos que fluem ao longo da trajetória — deixam a direção inequívoca
const FLOW_N = 16;
const flowGeo = new THREE.BufferGeometry();
const flowPos = new Float32Array(FLOW_N * 3);
flowGeo.setAttribute('position', new THREE.BufferAttribute(flowPos, 3));
const flowMat = new THREE.PointsMaterial({ color: 0xaef3ff, size: 0.3, transparent: true, opacity: 0.95, depthWrite: false, blending: THREE.AdditiveBlending });
const flow = new THREE.Points(flowGeo, flowMat);
flow.frustumCulled = false;
flow.visible = false;
scene.add(flow);

// marcador pulsante no ponto de impacto previsto
const impactMk = new THREE.Mesh(
  new THREE.SphereGeometry(0.5, 14, 14),
  new THREE.MeshBasicMaterial({ color: 0xff4455, transparent: true, opacity: 0.9 }));
impactMk.visible = false;
scene.add(impactMk);

// ---------- câmera ----------
let camTheta = 1.484, camPhi = 1.641, camDist = 200;   // vista inicial: planeta inteiro + nave
const camTarget = new THREE.Vector3();
const camDir = new THREE.Vector3(0, 0, 1);   // direção que a cabine olha (plano da eclíptica)
let dragging = false, px = 0, py = 0;
canvas.addEventListener('pointerdown', e => { dragging = true; px = e.clientX; py = e.clientY; });
addEventListener('pointerup', () => dragging = false);
addEventListener('pointermove', e => {
  if (!dragging) return;
  if (st.eva === 'helmet') {   // no capacete o arraste é o olhar, não a órbita da câmera
    st.evaYaw -= (e.clientX - px) * 0.005;
    st.evaPitch = clamp(st.evaPitch - (e.clientY - py) * 0.005, -1.55, 1.55);
  } else {
    camTheta -= (e.clientX - px) * 0.006;
    camPhi = clamp(camPhi - (e.clientY - py) * 0.006, 0.08, Math.PI - 0.08);
  }
  px = e.clientX; py = e.clientY;
});
canvas.addEventListener('wheel', e => {
  st.autoCam = false;
  camDist = clamp(camDist * Math.exp(e.deltaY * 0.0013), 0.02, 3e8);
}, { passive: true });

// ---------- física ----------
function physStep(h) {
  // efemérides na MESMA época da posição da nave: avaliar a gravidade com
  // corpos em t+h e a nave em t cria uma força fantasma ~a·(v_corpo·h)/r
  // (ex.: Terra anda ~90 km num passo de 3 s) que bombeia a excentricidade
  // da órbita até ela decair — órbitas nunca eram estáveis
  ephem(st.clock);
  const p = st.pos, v = st.vel;
  let ax = 0, az = 0;
  for (const id of ORDER) {
    const dx = p.x - BP[id].x, dz = p.z - BP[id].z;
    const d2 = dx * dx + dz * dz, d = Math.sqrt(d2);
    const a = -BODIES[id].mu / (d2 * d);
    ax += a * dx; az += a * dz;
  }
  st._gx = ax; st._gz = az;
  // arrasto atmosférico (corpo primário com atmosfera)
  const prim = BODIES[st.primaryId];
  st._drag = 0; st._thr = 0;
  if (prim.rho0) {
    const rel = relTo(st.primaryId);
    const alt = rel.r.length() - prim.r;
    st._altDrag = alt;
    if (alt < 250e3 && alt > -1e3) {
      const rho = prim.rho0 * Math.exp(-Math.max(0, alt) / prim.H);
      const vs = surfVel(st.primaryId, rel.r);
      const vAx = rel.v.x - vs.x, vAz = rel.v.z - vs.z;
      const vAm = Math.hypot(vAx, vAz);
      const dA = -0.5 * rho * vAm * CDA_M;
      ax += dA * vAx; az += dA * vAz;
      st._drag = Math.abs(dA * vAm);
    }
  }
  if (st.thrCmd > 0 && st.fuel > 0) {
    const aT = st.fMax * st.thrCmd / st.mass;
    st._thr = aT;
    ax += aT * st.thrustDir.x;
    az += aT * st.thrustDir.z;
    const dm = st.fMax * st.thrCmd / VE * h;
    st.fuel = Math.max(0, st.fuel - dm);
    st.mass -= dm;
    if (st._corrRem > 0) st._corrRem = Math.max(0, st._corrRem - aT * h);
  }
  v.x += ax * h; v.z += az * h;
  p.x += v.x * h; p.z += v.z * h;
  st._ax = ax; st._az = az;
  st.clock += h;
}

function maxStep() {
  if (st.thrCmd > 0) return 0.5;
  const prim = BODIES[st.primaryId];
  if (st.primaryId !== 'sun') {
    const d = st.pos.distanceTo(BP[st.primaryId]);
    if (d < prim.soi) {
      const alt = d - prim.r;
      if (alt < 2e7) return 3;
      if (alt < 1e8) return 10;
      return 30;
    }
  }
  return 200;
}

// ---------- avanço da simulação ----------
function advance(sim) {
  let left = sim;
  while (left > 1e-9) {
    const h = Math.min(maxStep(), left);
    physStep(h);
    left -= h;
    if (globalThis.SIMHOOK) globalThis.SIMHOOK(h);
    // parada antecipada em eventos (mudança de SOI, contato com corpo)
    if (findPrimary() !== st.primaryId) break;
    if (st.pos.lengthSq() < BODIES.sun.r * BODIES.sun.r * 1.05) break;
    let contact = false;
    for (const id of ORDER) {
      const b = BODIES[id];
      if (!b.parent || !b.solid) continue;
      if (st.pos.distanceTo(BP[id]) <= b.r + 3) { contact = true; break; }
    }
    if (contact) break;
  }
  return sim - left;
}

// ---------- piloto automático ----------
const _up = new THREE.Vector3(), _tmp = new THREE.Vector3();
const _look = new THREE.Vector3();
const AXIS_Y = new THREE.Vector3(0, 1, 0);
const _aimV = new THREE.Vector3(), _perpV = new THREE.Vector3();
const _east = new THREE.Vector3();
let _closing = 0;

// Δv p/ interceptar: velocidade média até o ponto de encontro menos a atual.
// O ponto de encontro é deslocado ~landAlt do centro, no lado da nave — a
// trajetória chega tangente (periastro de sobrevoo), nunca na superfície.
function interceptDv(tid) {
  const tb = BODIES[tid];
  const dT = st.pos.distanceTo(BP[tid]);
  _closing = _up.copy(st.vel).sub(BV[tid]).length();
  const tGo = clamp(dT / Math.max(200, _closing), 30, 300 * 86400);
  bodyPosAt(tid, st.clock + tGo, _fut);
  const peri = tb.r + (tb.landAlt || 100e3);
  _aimV.copy(_fut).sub(st.pos).normalize();
  _perpV.set(-_aimV.z, 0, _aimV.x);
  _aimV.copy(st.pos).sub(_fut);
  _fut.addScaledVector(_perpV, (_perpV.dot(_aimV) >= 0 ? 1 : -1) * peri);
  return _fut.sub(st.pos).multiplyScalar(1 / tGo).sub(st.vel);
}

// correção de cruzeiro por propagação real: prevê a costa e anula o vetor de
// erro da aproximação máxima ao alvo com Δv (Newton 2×2 por diferenças
// finitas). Apontar reto ao alvo ignora a gravidade e falha em rota real —
// e com combustível infinito queimava até reentrar na Terra
function cruiseSolve(relR, relV, prim) {
  const tb = BODIES[st.targetId];
  if (isFinite(tb.soi) && st.pos.distanceTo(BP[st.targetId]) <= tb.soi * 0.85) return { dir: null, thr: 0 };   // SOI do alvo: AP assume a captura
  const m0 = predictCoast(st.targetId, 0, 0);
  if (m0.hit && m0.hit !== st.targetId) {
    // a própria costa já mergulha num corpo — sobrevivência antes de
    // rota: queima radial para fora dele até a previsão limpar. Exceto
    // quando a órbita osculante está ligada e limpa — o preditor grosso
    // perde energia ao longo de dias e "prevê" impactos falsos
    const elP = orbElems(relR, relV, prim.mu);
    const periOk = elP.bound && elP.rp > prim.r + (prim.rho0 ? 250e3 : 10e3);
    if (!periOk) {
      const dir = _up.copy(st.pos).sub(BP[m0.hit]).normalize().clone();
      return { dir, thr: 1 };
    }
  }
  const reach = isFinite(tb.soi) ? tb.soi * 0.7 : tb.r + (tb.landAlt || 100e3);
  if (m0.d < reach) return { dir: null, thr: 0 };  // costa já penetra a SOI
  // o solver Newtoniano custa 3-8 previsões completas — recalcular a cada
  // trecho derrubava o desempenho. Reavalia a cada ~90 s de sim; entre
  // avaliações mantém a correção em curso ou a costa
  if (st.clock - (st._cruiseAt ?? -1e9) < 90) {
    return st.thrCmd > 0 ? { dir: null, thr: st.thrCmd } : { dir: null, thr: 0 };
  }
  st._cruiseAt = st.clock;
  const EPS = 1;
  const mx = predictCoast(st.targetId, EPS, 0);
  const mz = predictCoast(st.targetId, 0, EPS);
  const j11 = (mx.mx - m0.mx) / EPS, j12 = (mz.mx - m0.mx) / EPS;
  const j21 = (mx.mz - m0.mz) / EPS, j22 = (mz.mz - m0.mz) / EPS;
  const det = j11 * j22 - j12 * j21;
  let dvx, dvz;
  if (Math.abs(det) > 1) {
    dvx = (j12 * m0.mz - j22 * m0.mx) / det;
    dvz = (j21 * m0.mx - j11 * m0.mz) / det;
  } else {
    const dv = interceptDv(st.targetId); dvx = dv.x; dvz = dv.z;
  }
  // segurança: a correção linearizada perto do perigeu pode pedir um Δv
  // que mergulha no primário — simula a rota corrigida e reduz a
  // magnitude até ela ficar limpa; se nada servir, espera a próxima
  // avaliação mais longe do poço de gravidade
  let sc = 1;
  for (; sc > 0.03; sc *= 0.5) {
    const pm2 = predictCoast(st.targetId, dvx * sc, dvz * sc);
    if (!pm2.hit || pm2.hit === st.targetId) break;
  }
  if (sc <= 0.03) return { dir: null, thr: 0 };
  dvx *= sc; dvz *= sc;
  const dvMag = Math.hypot(dvx, dvz);
  st._cruiseDv = { dvx, dvz, sc, det };
  if (dvMag < 1.5) return { dir: null, thr: 0 };
  return { dir: new THREE.Vector3(dvx / dvMag, 0, dvz / dvMag), thr: clamp(dvMag / 300, 0.05, 1), _dvMag: dvMag };
}

function autoCmd() {
  const prim = BODIES[st.primaryId];
  const { r: relR, v: relV } = relTo(st.primaryId);
  const vhat = _tmp.copy(relV).normalize();
  const guided = st.ap || ['tBurn', 'capture', 'deorbit', 'descent', 'escape', 'ascent', 'coastApo', 'circ'].includes(st.phase);
  // impacto previsto que bloqueia manobras: corpos que NÃO são o alvo —
  // mirar num corpo sempre "prevê impacto" nele, isso é chegada, não colisão.
  // em warp alto o frame inteiro corre entre recálculos do preditor — uma
  // previsão cuja época de impacto já passou é obsoleta e não pode valer
  const trajStale = trajHit && trajHit.tAbs && st.clock > trajHit.tAbs;
  const trajBlocked = trajHit && !trajStale && trajHit.id !== st.targetId;

  // evasão automática de colisão: a previsão interceptou um corpo → o AP corrige sozinho
  // não dispara durante uma queima guiada, nem contra o próprio alvo — rota de interceptação
  // sempre "prevê impacto" no corpo de destino; quem assume ali é o protocolo de captura
  if (!trajHit || trajStale) st.evading = false;
  if (st.ap && trajHit && !trajStale && !st.aligning && trajHit.id !== st.targetId
      && ['orbit', 'cruise', 'tWait'].includes(st.phase)) {
    const b = BODIES[trajHit.id];
    const el2 = orbElems(relR, relV, prim.mu);
    // órbita osculante ligada com periastro acima da superfície não pode estar
    // em queda iminente — o preditor grosso perde energia ao longo de dias e
    // "prevê" impactos em órbitas estáveis. Confiar no osculante, não nele
    const periSafe = el2.bound && el2.rp > prim.r + (prim.rho0 ? 250e3 : 10e3);
    if (st.primaryId === trajHit.id && el2.bound && periSafe) {
      trajHit = null;
    } else if (st.primaryId === trajHit.id && el2.bound) {
      // órbita colidindo: recirculariza usando a sequência normal do AP
      if (!st.evading) { st.evading = true; toast(`⚠ EVASÃO AUTOMÁTICA — recircularizando em ${b.nome}`, 'bad'); }
      setPhase('coastApo');
    } else {
      // rota direta de impacto: queima radial para fora do corpo → desvia
      if (!st.evading) { st.evading = true; toast(`⚠ EVASÃO AUTOMÁTICA — desviando de ${b.nome}`, 'bad'); }
      const dir = _up.copy(st.pos).sub(BP[trajHit.id]).normalize().clone();
      return { dir, thr: 0.8 };
    }
  }

  // retraçar rota: o computador queima até o vetor velocidade apontar pro alvo.
  // em órbita ou cruzeiro COM viagem armada, quem comanda é o protocolo
  // (janela → transferência → correção por propagação) — a mira direta
  // ignoraria a gravidade e derrubaria o periastro, como já aconteceu
  if (st.wantAlign && st.targetId && st.targetId !== st.primaryId && st.fuel > 0
      && ((st.phase === 'cruise' && !st.plan) || (st.phase === 'orbit' && !(st.ap && st.userPicked)))) {
    const tb = BODIES[st.targetId];
    const dv = interceptDv(st.targetId);
    const dvMag = dv.length();
    if (dvMag > Math.max(2, _closing * 0.002)) {
      st.aligning = true;
      return { dir: dv.normalize(), thr: clamp(dvMag / 400, 0.08, 1) };
    }
    if (st.aligning) {
      st.aligning = false; st.wantAlign = false;
      chime();
      toast('✓ ROTA NIVELADA — nave apontada para ' + tb.nome);
    }
  } else if (st.aligning) st.aligning = false;

  if (guided) switch (st.phase) {
    case 'ascent': {
      const el = orbElems(relR, relV, prim.mu);
      const tgt = prim.r + prim.landAlt;
      if (el.bound && el.ra >= tgt) { setPhase('coastApo'); toast(`Apoastro em ${fmtKm(prim.landAlt)} — motor cortado`); return { dir: null, thr: 0 }; }
      const rm = relR.length(), alt = rm - prim.r;
      _up.copy(relR).normalize();
      _east.set(-_up.z, 0, _up.x);                    // tangente pró-grade local
      if (alt < 200 || relV.length() < 80)
        return { dir: _up.addScaledVector(_east, 0.15).normalize(), thr: 1 };   // pitch kick
      // curva gravitacional compensada: a componente vertical do empuxo segura
      // ~1,05·g_efetiva enquanto a tangencial acelera — funciona com qualquer TWR ≥ 1
      const aT = st.fMax / st.mass;
      const vT = relV.dot(_east);
      const gEff = Math.max(0, prim.mu / (rm * rm) - vT * vT / rm);
      const f = Math.min(gEff * 1.05 / aT, 0.995);
      const c = f / Math.sqrt(1 - f * f);
      const dir = _up.multiplyScalar(c).addScaledVector(vhat, 1).normalize();
      return { dir, thr: 1 };
    }
    case 'coastApo': {
      const el = orbElems(relR, relV, prim.mu);
      if (!el.bound) { setPhase('cruise'); return { dir: null, thr: 0 }; }
      // órbita já aceitável → não vale esperar o apoastro: entra em órbita direto
      if (!trajBlocked && (el.rp >= prim.r + prim.landAlt - 15e3 || (el.e < 0.03 && el.rp > prim.r + 60e3))) {
        setPhase('orbit');
        toast(`Órbita de ${prim.nome} estabelecida ✓`);
        return { dir: null, thr: 0 };
      }
      const vApo = Math.sqrt(Math.max(0, 2 * (el.en + prim.mu / el.ra)));
      const dv = Math.max(0, Math.sqrt(prim.mu / el.ra) - vApo);
      const dm = st.mass * (1 - Math.exp(-dv / VE));
      const tBurn = dm * VE / st.fMax;
      const T = 2 * Math.PI / el.n;
      const tApo = mod2pi(Math.PI - el.M) / el.n;
      // no apoastro OU acabou de passar → queima já, sem esperar uma volta inteira
      if (tApo <= tBurn / 2 + 3 || tApo > T * 0.55) { setPhase('circ'); return { dir: vhat, thr: 1 }; }
      return { dir: null, thr: 0 };
    }
    case 'circ': {
      const el = orbElems(relR, relV, prim.mu);
      // energia positiva: a órbita abriu — corta o motor imediatamente e deixa
      // a fase de escape assumir; circularização nunca deve gerar escape
      if (!el.bound) { setPhase('escape'); return { dir: null, thr: 0 }; }
      // trajBlocked NÃO pode bloquear a circularização: um periastro baixo
      // prevê impacto justamente porque a órbita ainda não está circular
      if (el.rp >= prim.r + prim.landAlt - 12e3 || (el.e < 0.005 && el.rp > prim.r + 60e3)) {
        setPhase('orbit');
        toast(`Órbita de ${prim.nome} estabelecida ✓`);
        return { dir: null, thr: 0 };
      }
      // queima só na janela do apoastro — pró-grade fora dela infla o
      // apoastro em vez de subir o periastro (órbita gigante e excêntrica)
      const vApoC = Math.sqrt(Math.max(0, 2 * (el.en + prim.mu / el.ra)));
      const dvC = Math.max(0, Math.sqrt(prim.mu / el.ra) - vApoC);
      const tBurnC = st.mass * (1 - Math.exp(-dvC / VE)) * VE / st.fMax;
      const TC = 2 * Math.PI / el.n;
      const tApoC = mod2pi(Math.PI - el.M) / el.n;
      if (tApoC <= tBurnC / 2 + 3 || tApoC > TC * 0.55) return { dir: vhat, thr: 1 };
      return { dir: null, thr: 0 };
    }
    case 'escape': {
      const el = orbElems(relR, relV, prim.mu);
      if (!el.bound) { setPhase('cruise'); toast('SOI ultrapassada — espaço interplanetário'); return { dir: null, thr: 0 }; }
      return { dir: vhat, thr: 1 };   // escape é sempre pró-grade — retrógrado só desorbita
    }
    case 'orbit': {
      // AP de verdade: alvo escolhido pelo usuário → arma a viagem sozinho
      if (st.ap && st.userPicked && st.targetId && st.targetId !== st.primaryId && st.fuel > 0) $('travel-btn').click();
      return { dir: null, thr: 0 };
    }
    case 'cruise': {
      if (!st.ap || !st.targetId || st.targetId === st.primaryId || st.fuel <= 0) break;
      return cruiseSolve(relR, relV, prim);
    }
    case 'tWait': {
      // queima de correção em andamento: termina o Δv armado e volta a costar
      if (st._corrRem > 0) return { dir: st._corrDir, thr: 1 };
      // espera heliocêntrica com a janela de Hohmann longe: ficar parado pode
      // levar anos de sim (órbita de escape quase ressonante com o alvo e a
      // tripulação morre de fome de O₂). Em vez de queimar continuamente —
      // o que colapsa o warp para ×200 — o solver é avaliado uma vez por
      // dia-sim e cada correção vira uma única queima discreta
      if (st.primaryId === 'sun' && st.ap && st.targetId && st.targetId !== st.primaryId && st.fuel > 0) {
        const wt = windowTime();
        if ((wt === null || wt > 20 * 86400) && st.clock - (st._tWaitEval ?? -1e9) >= 86400) {
          st._tWaitEval = st.clock;
          const c = cruiseSolve(relR, relV, prim);
          if (c.dir && c.thr > 0) {
            st._corrDir = c.dir; st._corrRem = c._dvMag || 30;
            return c;
          }
        }
      }
      return { dir: null, thr: 0 };
    }
    case 'tBurn': {
      const el = orbElems(relR, relV, prim.mu);
      const tgt = BODIES[st.targetId];
      if (st.plan && st.plan.type === 'parent') {
        const tgtR = tgt.r + (tgt.landAlt || 100e3) * 1.5;
        if (el.bound && el.rp <= tgtR * 1.01) {
          setPhase('cruise');
          toast(`Transferência para ${tgt.nome} — cruzeiro iniciado`);
          return { dir: null, thr: 0 };
        }
        return { dir: vhat.clone().negate(), thr: 1 };
      }
      if (tgt.id === 'sun') {
        if (el.bound && el.rp <= AU * 0.3 * 1.01) {
          setPhase('cruise');
          toast(`Transferência para ${tgt.nome} — cruzeiro iniciado`);
          return { dir: null, thr: 0 };
        }
        return { dir: vhat.clone().negate(), thr: 1 };
      }
      // alvo externo (Lua, planetas): o corte físico correto é a costa
      // prevista penetrar a SOI do alvo. Cada m/s a mais muda a hora de
      // chegada — a miss prevista melhora até o ponto ótimo e depois piora:
      // cortar ali, não num limiar de apoastro (perto do parabólico ra
      // diverge e um corte fixo aborta antes do ponto que a sonda validou)
      const reach = isFinite(tgt.soi) ? tgt.soi : (tgt.r + (tgt.landAlt || 100e3)) * 2;
      // a previsão de costa é o cálculo mais caro do AP — reavaliar a cada
      // ~3 s de queima basta (o miss não muda significativamente entre elas)
      const pm = (st.clock - (st._pmAt ?? -1e9) >= 3 || !st._pmLast)
        ? (st._pmAt = st.clock, st._pmLast = predictCoast(st.targetId, 0, 0))
        : st._pmLast;
      if (st._pmBest === undefined) st._pmBest = Infinity;
      const improved = pm.d < st._pmBest;
      if (improved) st._pmBest = pm.d;
      if (pm.d < reach || !el.bound
          || (!improved && st._pmBest < reach * 4 && pm.d > st._pmBest * 1.12)
          || el.ra >= tgt.a * 8) {
        setPhase('cruise');
        toast(`Transferência para ${tgt.nome} — cruzeiro iniciado`);
        return { dir: null, thr: 0 };
      }
      // alvo interior: queima retrógrada derruba o periastro até o alvo
      return { dir: st._burnDir < 0 ? vhat.clone().negate() : vhat, thr: 1 };
    }
    case 'capture': {
      const cb = BODIES[st.capId];
      const { r: cr, v: cv } = relTo(st.capId);
      const vrm = cv.length(), rrm = cr.length();
      const en = vrm * vrm / 2 - cb.mu / rrm;
      // a passagem não ligou: desligada E fora da SOI do corpo — aborta, senão
      // ela ficaria "freando" em relação a um corpo já distante para sempre.
      // órbita LIGADA com apoastro além da SOI oscila para fora e volta —
      // isso é captura em andamento, não falha
      if (en >= 0 && rrm > cb.soi * 1.15) {
        const { r: pr2, v: pv2 } = relTo(st.primaryId);   // _r/_v já foram sobrescritos por relTo(capId)
        const enP = pv2.lengthSq() / 2 - prim.mu / pr2.length();
        setPhase(enP < 0 ? 'orbit' : 'cruise');
        toast(`Captura em ${cb.nome} não concluída — ${enP < 0 ? 'de volta à órbita de ' + prim.nome : 'seguindo em cruzeiro'}`, 'warn');
        return { dir: null, thr: 0 };
      }
      const vCirc = Math.sqrt(cb.mu / rrm);
      const el = orbElems(cr, cv, cb.mu);
      // captura de verdade: a órbita precisa caber na SOI (apoastro < 0,75·SOI)
      // — parar só por estar "ligada e lenta" deixava apoastro > SOI e a nave
      // escapava na próxima passagem
      const contained = el.bound && el.ra < cb.soi * 0.75;
      const room = el.bound && el.rp > cb.r + 60e3;
      if (en < 0 && (contained || (vrm <= vCirc * 1.08 && !room))) {
        setPhase('orbit');
        toast(`Órbita de ${cb.nome} estabelecida ✓ ${el.bound ? 'Periastro ' + fmtKm(el.rp - cb.r) : ''}`);
        return { dir: null, thr: 0 };
      }
      // captura de Oberth: retrógrado só PERTO do periastro — lá o freio
      // abaixa o apoastro preservando a altura do periastro; frear longe
      // também derruba o periastro e a nave mergulhava na superfície.
      // com a órbita ligada e gigante a janela era estreita demais (a nave
      // costava dias sem frear) — agora freia sempre que a projeção do
      // periastro pós-queima continuar acima da margem de segurança
      let nearPeri;
      if (el.bound) {
        const vm2 = vrm || 1;
        const dvP = Math.min(vm2 * 0.1, st.fMax / st.mass * 120);   // ~2 min de freio
        const elAfter = orbElems(cr, _pv1.set(cv.x - cv.x / vm2 * dvP, 0, cv.z - cv.z / vm2 * dvP), cb.mu);
        nearPeri = (elAfter.bound ? elAfter.rp > cb.r + 40e3 : true) || rrm < el.rp * 1.6;
      } else {
        const h2d = cr.x * cv.z - cr.z * cv.x;
        const rpHyp = h2d * h2d / (cb.mu * (1 + el.e));
        nearPeri = rrm < rpHyp * 1.6 || el.rDotV > 0;   // perto do periastro ou já saindo
      }
      if (!nearPeri) return { dir: null, thr: 0 };
      return { dir: cv.clone().normalize().negate(), thr: 1 };
    }
    case 'deorbit': {
      const el = orbElems(relR, relV, prim.mu);
      if (el.bound && el.rp <= prim.r * 1.002) { setPhase('descent'); return { dir: null, thr: 0 }; }
      return { dir: vhat.clone().negate(), thr: 1 };
    }
    case 'descent': {
      const alt = relR.length() - prim.r;
      const vs = surfVel(st.primaryId, relR);
      const vr = _up.copy(relV).sub(vs);
      const vrm = vr.length();
      const g = prim.mu / (relR.length() * relR.length());
      const aNet = Math.max(0.05, st.fMax / st.mass * 0.9 - g);
      const vMax = Math.sqrt(2 * aNet * Math.max(0, alt)) + 4;
      if (vrm > vMax) return { dir: vr.normalize().negate(), thr: 1 };
      return { dir: null, thr: 0 };
    }
  }
  // controle manual
  if (st.fuel > 0 && st.throttle > 0) {
    let dir;
    if (st.burnMode === 'free') dir = st.freeDir.clone();
    else if (st.burnMode === 'radIn' || st.burnMode === 'radOut') {
      dir = _up.copy(relR).normalize().clone();
      if (st.burnMode === 'radIn') dir.negate();
    } else {
      dir = relV.lengthSq() > 1 ? vhat.clone() : _up.copy(relR).normalize().clone();
      if (st.burnMode === 'retro') dir.negate();
    }
    return { dir, thr: st.throttle };
  }
  return { dir: null, thr: 0 };
}

// ---------- janela de transferência (genérica) ----------
// Retorna segundos até o cruzamento da janela (ignição), ou null
function windowTime() {
  const P = BODIES[st.primaryId], tgt = BODIES[st.targetId];
  if (!tgt.parent || tgt.parent !== st.primaryId) return null;
  const { r: relR, v: relV } = relTo(st.primaryId);
  const el = orbElems(relR, relV, P.mu);
  if (!el.bound || el.n <= 0) return null;
  const rS = el.rm;
  const tH = Math.PI * Math.sqrt(Math.pow((rS + tgt.a) / 2, 3) / P.mu);
  const lead = Math.PI - tgt.omega * tH;
  const angS = Math.atan2(relR.z, relR.x);
  const angT = tgt.ang0 + tgt.omega * st.clock;
  const err = wrapPi(angT - angS - lead);
  const dErr = el.n - tgt.omega;                 // taxa de fechamento do erro
  if (Math.abs(dErr) < 1e-9) return null;
  let t = dErr > 0 ? mod2pi(err) / dErr : mod2pi(-err) / (-dErr);
  // queima centrada na janela
  const dvEst = Math.abs(Math.sqrt(P.mu * (2 / rS - 1 / ((rS + tgt.a) / 2))) - Math.sqrt(P.mu / rS));
  const dmT = st.mass * (1 - Math.exp(-dvEst / VE));
  t -= dmT * VE / st.fMax / 2;
  if (t < 0) t += 2 * Math.PI / el.n;
  return t;
}

// segundos até a ignição da circularização em coastApo (null se não deve queimar)
function coastIgnite() {
  const prim = BODIES[st.primaryId];
  const { r, v } = relTo(st.primaryId);
  const el = orbElems(r, v, prim.mu);
  if (!el.bound) return null;
  if (!(trajHit && trajHit.id !== st.targetId)
      && (el.rp >= prim.r + prim.landAlt - 15e3 || (el.e < 0.03 && el.rp > prim.r + 60e3))) return null;
  const vApo = Math.sqrt(Math.max(0, 2 * (el.en + prim.mu / el.ra)));
  const dv = Math.max(0, Math.sqrt(prim.mu / el.ra) - vApo);
  const dm = st.mass * (1 - Math.exp(-dv / VE));
  const tBurn = dm * VE / st.fMax;
  const T = 2 * Math.PI / el.n;
  const tApo = mod2pi(Math.PI - el.M) / el.n;
  if (tApo <= tBurn / 2 + 3 || tApo > T * 0.55) return 0;
  return tApo - tBurn / 2 - 3;
}

// ---------- passo principal ----------
function simStep(dtSim) {
  if (st.over) { st.clock += dtSim * st.warp; ephem(st.clock); return; }
  if (st.phase === 'pre') { st.clock += dtSim * st.warp; ephem(st.clock); return; }
  if (st.phase === 'count') {
    st.countT -= dtSim;
    if (st.countT <= 0) { setPhase('ascent'); toast('IGNIÇÃO — decolagem!'); }
    return;
  }
  if (st.phase === 'landed') {
    // nave repousa na superfície: acompanha a rotação do corpo
    const prim = BODIES[st.primaryId];
    st.clock += dtSim * st.warp;
    ephem(st.clock);
    const { r: relR } = relTo(st.primaryId);
    const n = _up.copy(relR).normalize();
    st.pos.copy(BP[st.primaryId]).addScaledVector(n, prim.r + 10);
    st.vel.copy(BV[st.primaryId]).add(surfVel(st.primaryId, relR));
    st.met += dtSim * st.warp;
    consumeO2(dtSim * st.warp);
    return;
  }

  const c = autoCmd();
  st.thrCmd = c.thr;
  if (c.dir) st.thrustDir.copy(c.dir);

  const warpEff = st.thrCmd > 0 ? Math.min(st.warp, 200) : st.warp;
  let sim = dtSim * warpEff;

  // eventos programados: divide o frame no instante exato da ignição —
  // o início da circularização não pode ser saltado por um frame inteiro
  // em warp alto (a janela de transferência é testada por sonda nos trechos)
  let pre = -1;
  if (st.phase === 'coastApo') {
    const t = coastIgnite();
    if (t !== null && t <= sim) pre = t;
  }
  if (pre >= 0) {
    st.met += advance(pre); sim -= pre;
    const c2 = autoCmd();
    st.thrCmd = c2.thr;
    if (c2.dir) st.thrustDir.copy(c2.dir);
  }
  // reavalia a guiagem a cada trecho do frame — queima: passo fino para não
  // perder o corte; costa em fase crítica: passo moderado para não saltar
  // apoastro/janela mesmo que a previsão de ignição erre por alguns segundos
  let left = sim, _guard = 0;
  while (left > 1e-9) {
    if (++_guard > 400000) {
      if (globalThis.SIMTRACE) globalThis.SIMTRACE(`LOOPGUARD phase=${st.phase} left=${left} pos=(${st.pos.x.toExponential(2)},${st.pos.z.toExponential(2)}) vel=(${st.vel.x.toExponential(2)},${st.vel.z.toExponential(2)}) thr=${st.thrCmd}`);
      break;
    }
    const preciso = ['descent', 'deorbit', 'capture', 'circ'].includes(st.phase);
    const watch = ['coastApo', 'tWait', 'orbit', 'cruise', 'escape', 'circ', 'capture'].includes(st.phase);
    const coastH = st.primaryId === 'sun' ? 120 : 15;
    const chunk = st.thrCmd > 0 ? Math.min(left, preciso ? 0.5 : 1.5)
                              : (watch ? Math.min(left, coastH) : left);
    const used = advance(chunk);
    st.met += used;
    left -= used;
    if (left <= 1e-9 || used < chunk - 1e-9) break;
    // janela de transferência: a sonda simula a queima a partir de agora —
    // ignição só quando a costa resultante realmente penetra a SOI do alvo.
    // Em espera heliocêntrica a janela pode estar a meses: filtra pela fase
    // de Hohmann (barata) e só chama a sonda pesada perto dela
    if (st.phase === 'tWait') {
      const helio = st.primaryId === 'sun';
      const wt = windowTime();
      // perto da janela a sonda precisa de cadência fina; longe dela, sondar
      // a cada 45 s era CPU jogada fora — varre espaçado até se aproximar
      const near = wt === null || wt <= (helio ? 20 * 86400 : 4 * 3600);
      // probeMul: multiplicador configurável no menu — espaçar a sonda poupa
      // CPU mas atrasa a detecção do instante exato da janela
      const pm = globalThis.PROBE_MUL || st.probeMul || 1;
      const cad = pm * (helio ? (wt !== null && wt > 20 * 86400 ? 86400 : 3600)
                              : (wt !== null && wt > 4 * 3600 ? 600 : 45));
      if (st.clock - (st._probeAt ?? -1e9) >= cad) {
        st._probeAt = st.clock;
        if (near && probeTLI(st.targetId)) {
          st._pmBest = Infinity; st._pmLast = null; st._pmAt = -1e9;
          setPhase('tBurn'); toast('Janela de transferência — ignição!', 'warn');
        }
      }
    }
    if (st.thrCmd > 0 || watch) {
      const c3 = autoCmd();
      st.thrCmd = c3.thr;
      if (c3.dir) st.thrustDir.copy(c3.dir);
    }
  }
  ephem(st.clock);
  consumeO2(sim);
  // térmica: casco = equilíbrio radiativo com o Sol; cabine = suporte de vida ~21°C
  const rAU = Math.max(0.05, st.pos.length() / AU);
  st.extT = 278 / Math.sqrt(rAU) - 273;
  const cabAlvo = (st.o2 > 0 && st.health > 0 && !st.over) ? 21 : st.extT;
  st.cabT += (cabAlvo - st.cabT) * (1 - Math.exp(-sim / 3600));
  postStep();
}

function consumeO2(sim) {
  st.o2 = Math.max(0, st.o2 - st.crew * O2_RATE * sim);
  if (st.o2 > 0 && st.o2 / st.o2Max < 0.3 && !st.o2warned) {
    st.o2warned = true;
    toast('Oxigênio abaixo de 30% — retorne ou a tripulação não sobrevive', 'bad');
  }
  if (st.o2 <= 0) {
    st.health -= sim / (3 * 86400) * 100;
    if (st.health <= 0) { st.health = 0; endMission('TRIPULAÇÃO PERDIDA', 'O suprimento de oxigênio acabou.', 'bad'); }
  }
}

function postStep() {
  // cheat de teste: tanque sempre cheio
  if (st.infFuel && st.fuel < st.fuelMax) {
    st.fuel = st.fuelMax;
    st.mass = st.dryMass + st.fuel;
  }
  // mudança de corpo primário
  const primNow = findPrimary();
  if (primNow !== st.primaryId) {
    st.primaryId = primNow;
    const nb = BODIES[primNow];
    if (primNow === 'sun') {
      if (st.plan && st.plan.type === 'escape' && BODIES[st.targetId].parent === 'sun') {
        st.plan.type = 'direct';
        setPhase('tWait');
        toast(`Espaço interplanetário — aguardando janela para ${BODIES[st.targetId].nome}`, 'warn');
      } else if (['cruise', 'escape', 'tWait', 'tBurn'].includes(st.phase)) {
        toast('Espaço interplanetário', 'warn');
      }
    } else {
      const { r, v } = relTo(primNow);
      const en = v.lengthSq() / 2 - nb.mu / r.length();
      if (en < 0 && ['cruise', 'escape', 'tWait', 'tBurn'].includes(st.phase)) {
        setPhase('orbit');
        toast(`Capturado por ${nb.nome} — órbita estabelecida`, 'warn');
      } else if (['cruise', 'tWait', 'tBurn'].includes(st.phase)) {
        toast(`Entrando na SOI de ${nb.nome}`, 'warn');
      }
      if (st.warp > 10 && !st.over) setWarp(1);
    }
  }

  const prim = BODIES[st.primaryId];

  // alvo dentro da SOI → habilita captura
  const tgt = BODIES[st.targetId];
  if (tgt.parent === 'sun' || tgt.parent === st.primaryId) {
    const dT = st.pos.distanceTo(BP[st.targetId]);
    const vrT = _tmp.copy(st.vel).sub(BV[st.targetId]);
    const enT = vrT.lengthSq() / 2 - tgt.mu / Math.max(dT, 1);
    if (dT < tgt.soi && st.phase === 'cruise' && st.lastSOI !== st.targetId) {
      st.lastSOI = st.targetId;
      if (st.warp > 10) setWarp(1);
      toast(`SOI de ${tgt.nome} — pressione INSERÇÃO ORBITAL`, 'warn');
    }
  }

  // contato com corpos sólidos
  for (const id of ORDER) {
    const b = BODIES[id];
    if (!b.solid) continue;
    const d = st.pos.distanceTo(BP[id]);
    if (d <= b.r + 4) {
      const { r: cr, v: cv } = relTo(id);
      const vs = surfVel(id, cr);
      const vImp = Math.hypot(cv.x - vs.x, cv.z - vs.z);
      if (vImp < 8 && st.phase !== 'pre' && st.phase !== 'count') {
        st.primaryId = id;
        setPhase('landed');
        st.thrCmd = 0; st.throttle = 0; $('throttle').value = 0; $('thr-val').textContent = '0%';
        toast(`POUSO CONCLUÍDO em ${b.nome} — toque a ${vImp.toFixed(1)} m/s`, 'warn');
      } else if (vImp >= 8) {
        endMission(`IMPACTO EM ${b.nome.toUpperCase()}`, `A nave atingiu a superfície a ${fmtVel(vImp)}.`, 'bad');
      }
      break;
    }
  }
  // Sol e gigantes: sem superfície
  const dSun = st.pos.length();
  if (dSun < BODIES.sun.r * 1.02) endMission('INCINERADA', 'A nave mergulhou na fotosfera do Sol.', 'bad');
  for (const id of ORDER) {
    const b = BODIES[id];
    if (!b.giant) continue;
    if (st.pos.distanceTo(BP[id]) < b.r * 0.98) {
      endMission('ESMAGADA', `A nave mergulhou na atmosfera de ${b.nome} — sem superfície sólida.`, 'bad');
    }
  }

  // botões de contexto — "em órbita" = fase orbit OU ligado gravitacionalmente ao primário
  const { r: pr, v: pv } = relTo(st.primaryId);
  const enLoc = pv.lengthSq() / 2 - prim.mu / pr.length();
  const boundHere = enLoc < 0 && !['pre', 'count', 'ascent', 'coastApo', 'circ', 'deorbit', 'descent', 'landed'].includes(st.phase);
  const orbitOk = st.phase === 'orbit' || boundHere;
  $('land-btn').disabled = !(orbitOk && prim.solid);
  $('eva-btn').disabled = !(st.phase === 'landed' || orbitOk || st.eva);
  $('dep-btn').disabled = st.phase !== 'landed';
  $('travel-btn').disabled = st.phase !== 'orbit';
  $('fix-btn').disabled = !orbitOk;
  // RETRAÇAR ROTA fica sempre ativo em voo — lê o destino escolhido no clique
  $('retrace-btn').disabled = st.over || st.phase === 'pre' || st.phase === 'count';

  // ENTRAR EM ÓRBITA: captura no alvo (SOI, velocidade livre) OU circulariza o primário
  const elL = orbElems(pr, pv, prim.mu);
  const dT2 = st.pos.distanceTo(BP[st.targetId]);
  const enT2 = _tmp.copy(st.vel).sub(BV[st.targetId]).lengthSq() / 2 - tgt.mu / Math.max(dT2, 1);
  // ao cruzar a SOI do alvo, primaryId já vira o próprio alvo — a condição
  // não pode exigir targetId !== primaryId senão a captura nunca dispara
  const capOkT = st.capId !== st.targetId && isFinite(tgt.soi) && dT2 < tgt.soi && enT2 > 0
    && ['cruise', 'tWait', 'tBurn', 'escape', 'orbit'].includes(st.phase);
  const needCirc = (boundHere && st.phase === 'cruise')
    || (st.phase === 'orbit' && elL.bound && (elL.e > 0.08 || elL.rp < prim.r + prim.landAlt - 20e3));
  $('cap-btn').disabled = !(capOkT || needCirc);
  if (capOkT && st.ap) $('cap-btn').click();   // AP ligado: faz a inserção sozinho
}

// ---------- fim de missão ----------
function endMission(title, msg, cls) {
  if (st.over) return;
  st.over = true; st.thrCmd = 0; st.throttle = 0;
  $('ov-title').textContent = title;
  $('ov-title').className = cls || '';
  $('ov-msg').textContent = msg;
  $('overlay').classList.remove('hidden');
}

// ---------- trajetória prevista ----------
let trajT = 0;
const _tp = {};
const _zero = { x: 0, z: 0 };
for (const id of ORDER) _tp[id] = { x: 0, z: 0 };
let _trajMinRef = Infinity;
// efemérides numa época arbitrária para os preditores (posições em _tp)
function ephAt(t) {
  for (const id of ORDER) {
    const b = BODIES[id];
    if (!b.parent) { _tp[id].x = 0; _tp[id].z = 0; continue; }
    const an = b.ang0 + b.omega * t;
    const pp = b.parent === 'sun' ? _zero : _tp[b.parent];
    _tp[id].x = pp.x + Math.cos(an) * b.a;
    _tp[id].z = pp.z + Math.sin(an) * b.a;
  }
  const ox = _tp.moon.x - _tp.earth.x, oz = _tp.moon.z - _tp.earth.z;
  _tp.earth.x -= K_EM * ox; _tp.earth.z -= K_EM * oz;
  _tp.moon.x -= K_EM * ox; _tp.moon.z -= K_EM * oz;
}
// passo adaptativo da previsão: fração do período orbital LOCAL (~T/1500) —
// escala sozinho de LEO (~4 s) ao espaço heliocêntrico profundo (~20-80 mil s,
// onde um passo fixo de 400 s limitava o horizonte a ~15 dias e jamais
// alcançava uma transferência interplanetária). Pisos rígidos perto das
// superfícies continuam resolvendo periastro e impacto
function trajH(px, pz) {
  let h = Infinity;
  for (const id of ORDER) {
    const b = BODIES[id];
    const d = Math.hypot(px - _tp[id].x, pz - _tp[id].z);
    if (d < b.r * 1.3) return 10;
    if (d < b.r * 2) { if (h > 25) h = 25; continue; }
    if (d < b.r * 4) { if (h > 80) h = 80; continue; }
    if (d < b.r * 8) { if (h > 200) h = 200; continue; }
    const T = 2 * Math.PI * Math.sqrt(d * d * d / b.mu);
    const c = clamp(T / 1500, 400, 30000);
    if (c < h) h = c;
  }
  return h;
}
// integra a costa a partir de um estado arbitrário e devolve a
// aproximação máxima prevista ao corpo tid: {d, t, mx, mz, hit}
function predictFrom(px, pz, vx, vz, t0, tid, trail) {
  const aTgt = BODIES[tid].a;
  let t = t0;
  let dMin = Infinity, tMin = 0, mx = 0, mz = 0, hit = null, rising = 0, rMax = 0, tr = 0;
  // sem array p/ preencher — pode integrar bem além do horizonte desenhado.
  // orçamento por alvo: filhos de corpos (Lua etc.) pedem dias de previsão;
  // alvos heliocêntricos pedem meses/anos — pagar 4× o custo em todo cálculo
  // derrubava o desempenho
  const maxN = BODIES[tid].parent === 'sun' ? TRAJ_N * 4 : TRAJ_N * 2;
  for (let i = 0; i < maxN; i++) {
    ephAt(t);
    const h = trajH(px, pz);
    // gravidade na MESMA época da posição prevista (início do passo)
    let ax = 0, az = 0;
    for (const id of ORDER) {
      const dx = px - _tp[id].x, dz = pz - _tp[id].z;
      const d2 = dx * dx + dz * dz, d = Math.sqrt(d2);
      const a = -BODIES[id].mu / (d2 * d);
      ax += a * dx; az += a * dz;
    }
    vx += ax * h; vz += az * h;
    px += vx * h; pz += vz * h;
    t += h;
    ephAt(t);
    if (Math.hypot(px, pz) > 8e13) break;
    let contact = false;
    for (const id of ORDER) {
      const b = BODIES[id];
      if (Math.hypot(px - _tp[id].x, pz - _tp[id].z) < b.r) { hit = id; contact = true; break; }
    }
    const dx = px - _tp[tid].x, dz = pz - _tp[tid].z;
    const d = Math.hypot(dx, dz);
    const rP = Math.hypot(px - _tp[st.primaryId].x, pz - _tp[st.primaryId].z);
    if (rP > rMax) rMax = rP;
    if (trail && ++tr % 5 === 0) trail.push([t - t0, rP, d, Math.atan2(pz - _tp[st.primaryId].z, px - _tp[st.primaryId].x)]);
    if (d < dMin) { dMin = d; tMin = t - t0; mx = dx; mz = dz; rising = 0; }
    else if (h === 400) rising++;          // só conta no passo grosso — na zona
    if (contact) break;                    // fina (perto de corpos) nunca corta
    // encontro decidido: já longe demais (4× o mínimo, ou além de 1,5× a
    // órbita do alvo ainda subindo); sem limite de tempo porque a
    // separação pode subir por dias em pleno trânsito antes de cair
    if ((isFinite(dMin) && d > dMin * 4) ||
        (isFinite(aTgt) && Math.hypot(px - _tp[st.primaryId].x, pz - _tp[st.primaryId].z) > aTgt * 1.5 && rising > 30)) break;
  }
  return { d: dMin, t: tMin, mx, mz, hit, rMax };
}
// atalho: previsão da costa a partir do estado atual (+Δv opcional)
function predictCoast(tid, kx, kz) {
  return predictFrom(st.pos.x, st.pos.z, st.vel.x + (kx || 0), st.vel.z + (kz || 0), st.clock, tid);
}
// sonda de ignição: simula uma queima pró-grade a partir de AGORA; quando
// o apoastro osculante alcança a órbita do alvo, prevê a costa e responde
// se ela penetra a SOI. Checagens extras em níveis de energia maiores
// cobrem chegadas mais rápidas. É assim que a janela é validada de verdade
// — fórmula de Hohmann assume órbita circular e ignição instantânea
const _pv1 = new THREE.Vector3(), _pv2 = new THREE.Vector3();
function probeTLI(tid) {
  st._probeN = (st._probeN || 0) + 1;
  const tb = BODIES[tid], par = BODIES[st.primaryId];
  const reach = isFinite(tb.soi) ? tb.soi : (tb.r + (tb.landAlt || 100e3)) * 2;
  let px = st.pos.x, pz = st.pos.z, vx = st.vel.x, vz = st.vel.z, t = st.clock;
  const t0 = st.clock;
  const aT = st.fMax / st.mass;
  const pvx = BV[st.primaryId].x, pvz = BV[st.primaryId].z;
  // alvo interior à órbita atual (Vênus, Mercúrio): a transferência abaixa o
  // periastro — a queima certa é RETRÓGRADA, não pró-grade
  const { r: elr, v: elv } = relTo(st.primaryId);
  const el0 = orbElems(elr, elv, par.mu);
  const inward = el0.bound && tb.a < el0.a;
  const sgn = inward ? -1 : 1;
  let lastChk = 0, best = Infinity, nChk = 0;
  for (let i = 0; i < 400; i++) {          // até ~1.600 s de queima simulada
    ephAt(t);
    const h = 4;
    let ax = 0, az = 0;
    for (const id of ORDER) {
      const dx = px - _tp[id].x, dz = pz - _tp[id].z;
      const d2 = dx * dx + dz * dz, d = Math.sqrt(d2);
      const a = -BODIES[id].mu / (d2 * d);
      ax += a * dx; az += a * dz;
    }
    const rvx0 = vx - pvx, rvz0 = vz - pvz;
    const vm = Math.hypot(rvx0, rvz0) || 1;
    ax += sgn * aT * rvx0 / vm; az += sgn * aT * rvz0 / vm;   // pró/retró-grade no referencial do primário
    vx += ax * h; vz += az * h; px += vx * h; pz += vz * h;
    t += h;
    // avalia a cada passo: perto do parabólico o apoastro diverge com Δv
    // minúsculo — avaliar a cada 10 passos saltava a banda útil inteira
    // (~200 m/s) entre duas medições e a sonda nunca enxergava a janela
    const el = orbElems(
      _pv1.set(px - _tp[st.primaryId].x, 0, pz - _tp[st.primaryId].z),
      _pv2.set(vx - pvx, 0, vz - pvz), par.mu);
    if (!el.bound) { st._probeBest = best; return false; }   // escapou sem interceptar
    // primeira checagem quando a trajetória cruza a órbita do alvo (apoastro
    // p/ fora, periastro p/ dentro); depois a cada +75 m/s de queima — cada
    // Δv = tempo de chegada diferente = geometria de encontro diferente
    const crossed = inward ? el.rp <= tb.a * 1.1 : el.ra >= tb.a * 0.9;
    if (crossed && (t - t0) - lastChk >= 75 / aT) {
      if (++nChk > 14) { st._probeBest = best; return false; }
      lastChk = t - t0;
      const pm = predictFrom(px, pz, vx, vz, t, tid, globalThis.SIMDBG ? [] : undefined);
      if (globalThis.SIMDBG) st._probeDbg = { t, pm, vx, vz, px, pz, ra: el.ra };
      if (pm.d < best) best = pm.d;
      if (pm.d < reach) { st._probeBest = best; st._burnDir = sgn; return true; }
    }
  }
  st._probeBest = best;
  return false;
}
function updateTraj() {
  const ref = st.primaryId;
  let px = st.pos.x, pz = st.pos.z, vx = st.vel.x, vz = st.vel.z;
  let t = st.clock, n = 0;
  trajHit = null; _trajMinRef = Infinity;
  for (let i = 0; i < TRAJ_N; i++) {
    // efemérides no instante atual — só para escolher o passo
    ephAt(t);
    const rp = Math.hypot(px, pz);
    const h = trajH(px, pz);
    // gravidade na MESMA época da posição prevista (início do passo) —
    // corpos em t+h injetam uma força fantasma que distorce a previsão
    let ax = 0, az = 0;
    for (const id of ORDER) {
      const dx = px - _tp[id].x, dz = pz - _tp[id].z;
      const d2 = dx * dx + dz * dz, d = Math.sqrt(d2);
      const a = -BODIES[id].mu / (d2 * d);
      ax += a * dx; az += a * dz;
    }
    vx += ax * h; vz += az * h;
    px += vx * h; pz += vz * h;
    // efemérides no fim do passo — impacto e desenho usam posições consistentes
    t += h;
    ephAt(t);
    const dRef = Math.hypot(px - _tp[ref].x, pz - _tp[ref].z);
    if (dRef < _trajMinRef) _trajMinRef = dRef;
    // posições relativas ao corpo de referência: órbitas viram elipses fechadas
    trajPos[i * 3] = (px - _tp[ref].x) * SC;
    trajPos[i * 3 + 1] = 0;
    trajPos[i * 3 + 2] = (pz - _tp[ref].z) * SC;
    n = i + 1;
    let hit = null;
    if (rp > 8e13) break;
    for (const id of ORDER) {
      const b = BODIES[id];
      if (Math.hypot(px - _tp[id].x, pz - _tp[id].z) < b.r) { hit = id; break; }
    }
    if (hit) { trajHit = { id: hit, t: t - st.clock, tAbs: t, rx: _tp[ref].x * SC, rz: _tp[ref].z * SC }; break; }
  }
  trajN = n;
  // distâncias acumuladas para o material tracejado
  let acc = 0; trajBase[0] = 0;
  for (let i = 1; i < n; i++) {
    acc += Math.hypot(trajPos[i * 3] - trajPos[(i - 1) * 3],
                      trajPos[i * 3 + 2] - trajPos[(i - 1) * 3 + 2]);
    trajBase[i] = acc;
  }
  trajGeo.attributes.position.needsUpdate = true;
  trajGeo.setDrawRange(0, trajN);
}

// ---------- partículas ----------
function spawnParticles(dtReal, shipScale) {
  if (st.thrCmd <= 0 || st.fuel <= 0) return;
  pAcc += dtReal * 240 * st.thrCmd;
  const sp = st.pos.clone().multiplyScalar(SC);
  const dir = st.thrustDir;
  while (pAcc >= 1) {
    pAcc--;
    const d = pDat[pNext];
    d.life = 0.35 + Math.random() * 0.45;
    const sp2 = shipScale * (2.2 + Math.random() * 2.2);
    d.vx = -dir.x * sp2 + (Math.random() - 0.5) * shipScale * 0.8;
    d.vy = (Math.random() - 0.5) * shipScale * 0.8;
    d.vz = -dir.z * sp2 + (Math.random() - 0.5) * shipScale * 0.8;
    pPos[pNext * 3] = sp.x - dir.x * shipScale * 1.6;
    pPos[pNext * 3 + 1] = sp.y;
    pPos[pNext * 3 + 2] = sp.z - dir.z * shipScale * 1.6;
    pNext = (pNext + 1) % PMAX;
  }
}
function stepParticles(dtReal) {
  for (let i = 0; i < PMAX; i++) {
    const d = pDat[i];
    if (d.life <= 0) { pPos[i * 3 + 1] = -1e9; continue; }
    d.life -= dtReal;
    pPos[i * 3] += d.vx * dtReal;
    pPos[i * 3 + 1] += d.vy * dtReal;
    pPos[i * 3 + 2] += d.vz * dtReal;
  }
  pGeo.attributes.position.needsUpdate = true;
}

// ---------- HUD ----------
const EVA_PT = { no: ['EVA impossível', 'no'], suit: ['EVA com traje', 'suit'], free: ['EVA livre (sem traje)', 'ok'] };
function updateHUD() {
  $('met').textContent = 'T+ ' + fmtT(st.met);
  const warpEff = st.thrCmd > 0 ? Math.min(st.warp, 200) : st.warp;
  $('warp-ind').textContent = '×' + (warpEff >= 1000 ? (warpEff / 1000) + 'k' : warpEff) + (warpEff < st.warp ? ' (queima)' : '');

  const prim = BODIES[st.primaryId];
  const { r: relR, v: relV } = relTo(st.primaryId);
  const el = orbElems(relR, relV, prim.mu);
  const alt = relR.length() - prim.r;

  $('t-body').textContent = prim.nome;
  $('t-alt').textContent = st.phase === 'pre' ? 'na plataforma' : (alt >= 0 ? fmtKm(alt) : 'subsuperfície');
  $('t-spd').textContent = fmtVel(relV.length());
  $('t-kmh').textContent = Math.round(relV.length() * 3.6).toLocaleString('pt-BR') + ' km/h';
  $('t-apo').textContent = el.bound ? fmtKm(el.ra - prim.r) : 'escape';
  $('t-peri').textContent = el.bound ? fmtKm(el.rp - prim.r) : '—';
  if (el.bound && el.rp < prim.r + 30e3) $('t-peri').style.color = '#ff5a6e';
  else $('t-peri').style.color = '';

  // alerta de colisão: previsão de impacto ou periastro perigoso
  const quiet = ['pre', 'landed', 'count', 'ascent', 'coastApo', 'circ', 'deorbit', 'descent'].includes(st.phase);
  let warnTxt = null;
  if (!st.over && !quiet) {
    if (trajHit) warnTxt = `⚠ IMPACTO PREVISTO — ${BODIES[trajHit.id].nome.toUpperCase()} em T−${fmtT(trajHit.t)}`;
    else if (el.bound && el.rp < prim.r) warnTxt = '⚠ ÓRBITA INTERSEPTA A SUPERFÍCIE';
    else if (el.bound && prim.rho0 && el.rp < prim.r + 150e3) warnTxt = '⚠ PERIASTRO NA ATMOSFERA — decaimento orbital';
  }
  $('impact-banner').classList.toggle('hidden', !warnTxt);
  if (warnTxt) $('impact-banner').textContent = warnTxt;

  const tgt = BODIES[st.targetId];
  const dT = st.pos.distanceTo(BP[st.targetId]);
  $('t-tgt').textContent = tgt.nome;
  $('t-dtgt').textContent = fmtKm(Math.max(0, dT - tgt.r));
  $('t-dterra').textContent = fmtKm(Math.max(0, st.pos.distanceTo(BP.earth) - BODIES.earth.r));

  let eta = null;
  if (['cruise', 'tBurn', 'tWait'].includes(st.phase)) {
    if (dT < tgt.soi) {
      const close = _tmp.copy(relTo(st.targetId).v).dot(_up.copy(BP[st.targetId]).sub(st.pos).normalize());
      if (close > 1) eta = Math.max(0, dT - tgt.r) / close;
    } else if (el.bound) {
      eta = timeToRadius(el, tgt.parent === st.primaryId ? tgt.a : tgt.soi);
    }
  }
  $('t-eta').textContent = eta != null ? fmtT(eta) : '—';

  const wt = st.phase === 'tWait' ? windowTime() : null;
  $('t-win').textContent = wt != null ? fmtT(Math.max(0, wt)) : '—';

  const dv = st.mass > st.dryMass ? VE * Math.log(st.mass / st.dryMass) : 0;
  $('t-dv').textContent = fmtVel(dv);
  $('t-mass').textContent = (st.mass / 1000).toFixed(1) + ' t';

  const DIR_PT = { none: 'pró-grade', pro: 'pró-grade', retro: 'retrógrado', radIn: 'radial ↓', radOut: 'radial ↑', free: 'livre' };
  const burning = st.thrCmd > 0 && st.fuel > 0;
  const guided = st.ap || ['tBurn', 'capture', 'deorbit', 'descent', 'escape', 'ascent', 'coastApo', 'circ'].includes(st.phase);
  $('t-eng').textContent = burning
    ? `QUEIMANDO ${guided ? 'auto' : DIR_PT[st.burnMode]} ${Math.round(st.thrCmd * 100)}%`
    : (st.fuel <= 0 ? 'SEM PROPELENTE' : 'desligado');
  $('t-eng').style.color = burning ? '#ffb347' : (st.fuel <= 0 ? '#ff5a6e' : '');
  $('t-sas').textContent = st.sas ? SAS_PT[st.sasMode] : 'desligado';
  $('t-sas').style.color = st.sas ? '#7ef0c8' : '#ff8b98';

  // coordenadas heliocêntricas
  $('t-x').textContent = (st.pos.x / AU).toFixed(3) + ' UA';
  $('t-y').textContent = (st.pos.y / AU).toFixed(3) + ' UA';
  $('t-z').textContent = (st.pos.z / AU).toFixed(3) + ' UA';
  // distância real da câmera ao objeto em foco + ângulos (pra anotar vistas)
  const foco = st.focusId === 'ship' ? 'Nave' : BODIES[st.focusId].nome;
  $('t-cam').textContent = `${foco}: ${fmtKm(camDist * 1e5)} · θ${(camTheta * 57.29).toFixed(0)}° φ${(camPhi * 57.29).toFixed(0)}°`;
  $('t-temp').textContent = `${st.cabT.toFixed(0)}°C / ${st.extT.toFixed(0)}°C`;

  const fPct = st.fuel / st.fuelMax;
  $('bar-fuel').style.width = (fPct * 100) + '%';
  $('bar-fuel').classList.toggle('low', fPct < 0.25);
  $('t-fuel-pct').textContent = (fPct * 100).toFixed(0) + '%';

  const oPct = st.o2 / st.o2Max;
  $('bar-o2').style.width = (oPct * 100) + '%';
  $('bar-o2').classList.toggle('low', oPct < 0.3);
  $('t-o2-txt').textContent = st.o2.toFixed(1) + ' kg · ' + fmtT(st.o2 / (st.crew * O2_RATE));

  $('bar-crew').style.width = st.health + '%';
  $('bar-crew').classList.toggle('low', st.health < 40);
  $('t-crew-txt').textContent = st.crew + ' pess. · ' + Math.round(st.health) + '%';

  // painel do corpo
  $('b-name').textContent = prim.nome.toUpperCase();
  const [evaTxt, evaCls] = EVA_PT[prim.eva];
  $('b-info').innerHTML =
    `Gravidade: <b>${(prim.mu / (prim.r * prim.r)).toFixed(1)} m/s²</b><br>` +
    `Atmosfera: <b>${prim.atmo}</b><br>` +
    `Temperatura: <b>${prim.temp}</b><br>` +
    `EVA: <b class="${evaCls}">${evaTxt}</b><br>` +
    `<span style="font-size:10px">${prim.evaWhy}</span>`;

  // aviso de perímetro: chegando rápido demais na SOI do corpo-alvo
  let awTxt = null;
  if (!st.over && ['cruise', 'tWait', 'tBurn', 'escape', 'orbit'].includes(st.phase)
      && st.targetId && st.targetId !== st.primaryId && isFinite(BODIES[st.targetId].soi)) {
    const b = BODIES[st.targetId];
    const d = st.pos.distanceTo(BP[st.targetId]);
    if (d < b.soi * 1.15) {
      const vr = _tmp.copy(st.vel).sub(BV[st.targetId]).length();
      const vEsc = Math.sqrt(2 * b.mu / d);
      if (vr > vEsc * 0.55)
        awTxt = `⚠ PERÍMETRO DE ${b.nome.toUpperCase()} — ${fmtVel(vr)} — reduza / faça INSERÇÃO ORBITAL`;
    }
  }
  $('approach-banner').classList.toggle('hidden', !awTxt);
  if (awTxt) $('approach-banner').textContent = awTxt;

  // banner de nivelamento — pisca até a rota estar apontada ao alvo
  const ab = $('align-banner');
  ab.classList.toggle('hidden', !st.aligning);
  if (st.aligning) ab.textContent = `⟳ ALINHANDO ROTA — ${BODIES[st.targetId].nome.toUpperCase()} — aguarde`;

  // instrumentos da cabine
  if (st.cockpit) updateCockpit(relR, relV, el, alt, warnTxt, awTxt);

  // painel do astronauta em EVA — traje, O₂ e tempo fora
  if (st.eva) {
    $('ep-name').textContent = BODIES[st.primaryId].nome.toUpperCase();
    $('ep-temp').textContent = (21 + Math.sin(st.met * 0.04) * 1.4).toFixed(1) + ' °C';
    $('ep-ext').textContent = st.extT.toFixed(0) + ' °C';
    $('ep-o2').textContent = Math.round(st.o2 / st.o2Max * 100) + '%';
    $('ep-met').textContent = fmtT(st.met - st.evaT0);
  }
}

// ---------- cabine (primeira pessoa) ----------
function setCockpit(on) {
  st.cockpit = on;
  document.body.classList.toggle('cockpit', on);
  $('cockpit').classList.toggle('hidden', !on);
  if (on) toast('CABINE — visão em primeira pessoa · V sai');
}

// ---------- EVA — caminhada espacial ----------
function setEva(on) {
  if (!!st.eva === on) return;
  st.eva = on ? 'walk' : false;
  if (on) {
    if (st.cockpit) setCockpit(false);
    if (mapOpen) setMap(false);
    st.evaT0 = st.met;
    st.evaYaw = camTheta + Math.PI; st.evaPitch = 0;   // olha de volta p/ a nave
    st.focusId = 'ship'; st.autoCam = false;
    camDist = Math.min(camDist, 1.2);                // zoom até o casco p/ vê-lo
  }
  $('eva-panel').classList.toggle('hidden', !on);
  $('helmet').classList.add('hidden');
  $('eva-btn').textContent = on ? 'VOLTAR À NAVE' : 'SAÍDA EVA';
}
function setHelmet(on) {
  if (!st.eva) return;
  st.eva = on ? 'helmet' : 'walk';
  $('helmet').classList.toggle('hidden', !on);
  if (on) toast('CAPACETE — setas ou arraste olham ao redor · B volta');
}

function updateCockpit(relR, relV, el, alt, warnTxt, awTxt) {
  $('cp-vel').textContent = fmtVel(relV.length());
  $('cp-alt').textContent = st.phase === 'landed' ? 'na superfície' : fmtKm(Math.max(0, alt));
  const vv = relV.dot(_up.copy(relR).normalize());
  $('cp-vv').textContent = (vv >= 0 ? '+' : '−') + fmtVel(Math.abs(vv));
  $('cp-dv').textContent = $('t-dv').textContent;
  $('cp-fuel').textContent = $('t-fuel-pct').textContent;
  $('cp-o2').textContent = Math.round(st.o2 / st.o2Max * 100) + '%';
  $('cp-eng').textContent = st.thrCmd > 0 ? 'QUEIMA ' + Math.round(st.thrCmd * 100) + '%' : 'off';
  $('cp-eng').style.color = st.thrCmd > 0 ? '#ffb347' : '';
  $('cp-warp').textContent = '×' + (st.warp >= 1000 ? st.warp / 1000 + 'k' : st.warp);
  $('cp-tgt').textContent = BODIES[st.targetId].nome;
  $('cp-tdist').textContent = $('t-dtgt').textContent;
  $('cp-dterra').textContent = $('t-dterra').textContent;
  $('cp-eta').textContent = $('t-eta').textContent;
  $('cp-phase').textContent = PHASE_PT[st.phase] || st.phase;
  $('cp-sas').textContent = st.sas ? SAS_PT[st.sasMode] : 'OFF';
  const foco2 = st.focusId === 'ship' ? 'Nave' : BODIES[st.focusId].nome;
  $('cp-cam').textContent = `${foco2}: ${fmtKm(camDist * 1e5)}`;
  $('cp-met').textContent = 'T+ ' + fmtT(st.met);
  $('cp-warn').textContent = warnTxt || awTxt
    || (st.aligning ? `⟳ ALINHANDO ROTA — ${BODIES[st.targetId].nome.toUpperCase()}` : '');
  // painel INFO no vidro direito — dados do corpo primário + térmica da nave
  if (!$('cp-info').classList.contains('hidden')) {
    const prim2 = BODIES[st.primaryId];
    const [evaTxt2, evaCls2] = EVA_PT[prim2.eva];
    $('cp-i-name').textContent = prim2.nome.toUpperCase();
    $('cp-i-body').innerHTML =
      `Gravidade: <b>${(prim2.mu / (prim2.r * prim2.r)).toFixed(1)} m/s²</b><br>` +
      `Atmosfera: <b>${prim2.atmo}</b><br>` +
      `Temp. corpo: <b>${prim2.temp}</b><br>` +
      `Casco: <b>${st.extT.toFixed(0)}°C</b> · Cabine: <b>${st.cabT.toFixed(0)}°C</b><br>` +
      `Dist. Sol: <b>${(st.pos.length() / AU).toFixed(2)} UA</b><br>` +
      `EVA: <b class="${evaCls2}">${evaTxt2}</b>`;
  }
  $('cp-thr-lever').style.bottom = (st.thrCmd * 88) + '%';
  $('cp-thr-v').textContent = Math.round(st.thrCmd * 100) + '%';
  drawNavball(relR, relV);
  drawHUD(relR, relV, alt);
}

// ---------- HUD projetado no vidro ----------
const _pv = new THREE.Vector3();
function hudPt(wx, wz, W, H) {
  // ponto físico (m) → coordenada de tela; null se atrás da câmera
  _pv.set(wx * SC, 0, wz * SC).project(camera);
  if (_pv.z > 1) return null;
  return [_pv.x * W * 0.5 + W * 0.5, -_pv.y * H * 0.5 + H * 0.5];
}
function drawHUD(relR, relV, alt) {
  const c = $('cp-hud');
  if (c.width !== innerWidth || c.height !== innerHeight) { c.width = innerWidth; c.height = innerHeight; }
  const W = c.width, H = c.height, x = c.getContext('2d');
  camera.updateMatrixWorld();
  x.clearRect(0, 0, W, H);
  const CY = 'rgba(110,231,255,.8)', GR = 'rgba(126,240,200,.9)', AM = 'rgba(255,179,71,.9)';
  x.font = '11px monospace'; x.textAlign = 'center'; x.lineWidth = 1.4;

  // geometria do vidro por arte: a recortada é quase full-bleed; a full
  // (1920×1080) tem o vidro central entre as paredes — x 26-74%, y 4.9-71.2%
  const fsMode = document.body.classList.contains('cockpit-fs');
  const AR = fsMode ? 16 / 9 : 1505 / 688;
  const sW = Math.min(W, H * AR), sH = sW / AR;
  const sL = (W - sW) / 2, sT = (H - sH) / 2;
  const GL = fsMode ? sL + sW * 0.26 : 0;
  const GR_ = fsMode ? sL + sW * 0.74 : W;
  const GT = sT + sH * (fsMode ? 0.049 : 0.075);
  const GB = sT + sH * (fsMode ? 0.712 : 0.59);
  const GC = (GT + GB) / 2;

  // indicador de centro — direção do nariz (centro do vidro)
  x.strokeStyle = 'rgba(110,231,255,.55)';
  x.beginPath(); x.arc(W / 2, GC, 4, 0, 7); x.stroke();
  x.beginPath();
  x.moveTo(W / 2 - 18, GC); x.lineTo(W / 2 - 8, GC);
  x.moveTo(W / 2 + 8, GC); x.lineTo(W / 2 + 18, GC);
  x.moveTo(W / 2, GC - 18); x.lineTo(W / 2, GC - 8);
  x.moveTo(W / 2, GC + 8); x.lineTo(W / 2, GC + 18);
  x.stroke();

  // flight path marker — onde a velocidade aponta na janela (como em cápsulas/caças)
  if (relV.lengthSq() > 1) {
    const p = hudPt(st.pos.x + relV.x * 60, st.pos.z + relV.z * 60, W, H);
    if (p) {
      const px = clamp(p[0], GL + 60, GR_ - 60), py = clamp(p[1], GT + 14, GB - 18);
      x.strokeStyle = GR;
      x.beginPath(); x.arc(px, py, 9, 0, 7); x.stroke();
      x.beginPath();
      x.moveTo(px - 19, py); x.lineTo(px - 9, py);
      x.moveTo(px + 9, py); x.lineTo(px + 19, py);
      x.moveTo(px, py - 9); x.lineTo(px, py - 17);
      x.stroke();
      x.fillStyle = GR; x.fillText('VETOR VEL', px, py + 26);
    }
  }

  // marcador do alvo — losango âmbar com nome e distância
  if (st.targetId && st.targetId !== st.primaryId) {
    const p = hudPt(BP[st.targetId].x, BP[st.targetId].z, W, H);
    if (p) {
      const px = clamp(p[0], GL + 70, GR_ - 70), py = clamp(p[1], GT + 14, GB - 18);
      x.strokeStyle = AM;
      x.beginPath();
      x.moveTo(px, py - 11); x.lineTo(px + 11, py); x.lineTo(px, py + 11); x.lineTo(px - 11, py);
      x.closePath(); x.stroke();
      const dT = st.pos.distanceTo(BP[st.targetId]) - BODIES[st.targetId].r;
      x.fillStyle = AM;
      x.fillText(`${BODIES[st.targetId].nome.toUpperCase()} ${fmtKm(Math.max(0, dT))}`, px, py - 18);
    }
  }

  // marcador do corpo primário — quadrado ciano
  if (st.primaryId !== 'sun') {
    const p = hudPt(BP[st.primaryId].x, BP[st.primaryId].z, W, H);
    if (p) {
      const px = clamp(p[0], GL + 60, GR_ - 60), py = clamp(p[1], GT + 14, GB - 18);
      x.strokeStyle = CY;
      x.strokeRect(px - 7, py - 7, 14, 14);
      x.fillStyle = CY;
      x.fillText(BODIES[st.primaryId].nome.toUpperCase(), px, py + 24);
    }
  }

  // fita de rumo no topo do vidro — ângulo da proa no plano da eclíptica
  const hdg = (Math.atan2(camDir.x, camDir.z) * 57.29 + 360) % 360;
  const tapeW = 320, tx = W / 2 - tapeW / 2, ty = GT + 6;
  x.strokeStyle = 'rgba(110,231,255,.55)';
  x.strokeRect(tx, ty, tapeW, 20);
  x.fillStyle = 'rgba(10,16,26,.55)'; x.fillRect(tx, ty, tapeW, 20);
  for (let a = -60; a <= 60; a += 15) {
    const h2 = (hdg + a + 360) % 360;
    const sx = W / 2 + (a / 60) * (tapeW / 2 - 10);
    const big = h2 % 90 < 8 || h2 % 90 > 82;
    x.beginPath(); x.moveTo(sx, ty + 20); x.lineTo(sx, ty + (big ? 10 : 14)); x.stroke();
    if (big) {
      const card = Math.round(h2 / 90) % 4;
      x.fillStyle = CY; x.fillText(['N', 'L', 'S', 'O'][card], sx, ty + 9);
    }
  }
  x.fillStyle = GR; x.fillText('HDG ' + hdg.toFixed(0) + '°', W / 2, ty - 6);

  // fitas laterais — velocidade (esq) e altitude (dir), 70px para dentro do vidro
  x.strokeStyle = 'rgba(110,231,255,.4)';
  x.strokeRect(GL + 70, GC - 70, 64, 140); x.strokeRect(GR_ - 134, GC - 70, 64, 140);
  x.fillStyle = GR;
  x.fillText('VEL', GL + 102, GC - 78);
  x.fillText(fmtVel(relV.length()), GL + 102, GC + 4);
  x.fillText('ALT', GR_ - 102, GC - 78);
  x.fillText(st.phase === 'landed' ? 'superfície' : fmtKm(Math.max(0, alt)), GR_ - 102, GC + 4);
}

function drawNavball(relR, relV) {
  const c = $('navball'), x = c.getContext('2d');
  const W = c.width, R = W / 2;
  const fwd = _tmp.copy(relV.lengthSq() > 1 ? relV : relR).normalize();
  const upv = _up.copy(relR).normalize();
  const pitch = Math.asin(clamp(fwd.dot(upv), -1, 1));
  const nose = st.thrCmd > 0 ? st.thrustDir : (st.burnMode === 'free' ? st.freeDir : fwd);
  const side = _look.copy(upv).cross(fwd).normalize();
  const bank = Math.atan2(nose.dot(side), nose.dot(upv));
  x.clearRect(0, 0, W, W);
  x.save();
  x.beginPath(); x.arc(R, R, R - 5, 0, 7); x.clip();
  x.translate(R, R); x.rotate(-bank * 0.7);
  const ppd = (R / 90) * 1.15, hp = clamp(pitch * 57.3 * ppd, -W * 0.8, W * 0.8);
  x.fillStyle = '#2f7ec4'; x.fillRect(-W, -W, 2 * W, W + hp);
  x.fillStyle = '#6b4f30'; x.fillRect(-W, hp, 2 * W, W);
  x.strokeStyle = 'rgba(255,255,255,.55)'; x.lineWidth = 1.3;
  for (const pd of [-45, -30, -15, 15, 30, 45]) {
    const w2 = Math.abs(pd) === 30 ? 20 : 12;
    x.beginPath(); x.moveTo(-w2, hp + pd * ppd); x.lineTo(w2, hp + pd * ppd); x.stroke();
  }
  x.lineWidth = 2;
  x.beginPath(); x.moveTo(-W, hp); x.lineTo(W, hp); x.stroke();
  x.restore();
  x.strokeStyle = 'rgba(110,231,255,.7)'; x.lineWidth = 2;
  x.beginPath(); x.arc(R, R, R - 5, 0, 7); x.stroke();
  x.strokeStyle = '#ffb347'; x.lineWidth = 3;
  x.beginPath();
  x.moveTo(R - 30, R); x.lineTo(R - 12, R); x.lineTo(R - 6, R + 7); x.lineTo(R, R + 2);
  x.lineTo(R + 6, R + 7); x.lineTo(R + 12, R); x.lineTo(R + 30, R);
  x.stroke();
  x.fillStyle = '#7ef0c8'; x.font = 'bold 11px monospace'; x.textAlign = 'center';
  x.fillText((pitch * 57.3).toFixed(0) + '°', R, 13);
}

// ---------- mapa orbital 2D ----------
let mapOpen = false, mapMode = 'sys', mapZoom = 1;
const mapHits = [];
function setMap(on) {
  mapOpen = on;
  $('map-wrap').classList.toggle('hidden', !on);
  if (on) setMapMode(st.primaryId === 'sun' ? 'sys' : 'loc');
}
function setMapMode(m) {
  mapMode = m;
  $('map-sys').classList.toggle('on', m === 'sys');
  $('map-loc').classList.toggle('on', m === 'loc');
}
function drawMap() {
  const c = $('map'), x = c.getContext('2d');
  const W = c.width = c.clientWidth, H = c.height = c.clientHeight;
  const cx = W / 2, cy = H / 2;
  const loc = mapMode === 'loc';
  const refId = loc ? st.primaryId : 'sun';
  const refP = BP[refId], refB = BODIES[refId];
  // enquadramento: no sistema cabe Netuno (+ nave), local cabe a SOI + filhos + nave
  let fit = refB.a * 1.15;
  for (const id of ORDER)
    if (BODIES[id].parent === refId) fit = Math.max(fit, BODIES[id].a * 1.12);
  fit = Math.max(fit, st.pos.distanceTo(refP) * 1.12);
  if (loc) fit = Math.max(fit, isFinite(refB.soi) ? refB.soi * 1.05 : fit);
  else fit = Math.max(fit, BODIES.neptune.a * 1.05);
  const ppm = (Math.min(W, H) / 2 * 0.92 * mapZoom) / fit;
  const tx = wx => cx + (wx - refP.x) * ppm, ty = wz => cy + (wz - refP.z) * ppm;

  // fundo
  const bg = x.createRadialGradient(cx, cy, 0, cx, cy, Math.max(W, H) * 0.7);
  bg.addColorStop(0, '#070d18'); bg.addColorStop(1, '#01030a');
  x.fillStyle = bg; x.fillRect(0, 0, W, H);
  mapHits.length = 0;

  // órbitas dos filhos do referencial
  for (const id of ORDER) {
    const b = BODIES[id];
    if (b.parent !== refId) continue;
    x.strokeStyle = 'rgba(120,170,220,.22)';
    x.setLineDash([2, 5]);
    x.beginPath(); x.arc(cx, cy, b.a * ppm, 0, 7); x.stroke();
    x.setLineDash([]);
  }
  // SOI do corpo local
  if (loc && isFinite(refB.soi) && refB.soi * ppm > 6) {
    x.strokeStyle = 'rgba(255,179,71,.25)';
    x.setLineDash([4, 7]);
    x.beginPath(); x.arc(cx, cy, refB.soi * ppm, 0, 7); x.stroke();
    x.setLineDash([]);
    x.fillStyle = 'rgba(255,179,71,.5)'; x.font = '10px monospace'; x.textAlign = 'left';
    x.fillText('SOI', cx + refB.soi * ppm * 0.72, cy - refB.soi * ppm * 0.72);
  }
  // trajetória prevista (armazenada relativa ao primário, em unidades de cena)
  if (trajN > 2) {
    x.strokeStyle = trajHit ? 'rgba(255,90,110,.85)' : 'rgba(88,200,255,.7)';
    x.setLineDash([6, 6]); x.lineWidth = 1.4;
    x.beginPath();
    const px0 = BP[st.primaryId].x, pz0 = BP[st.primaryId].z;
    for (let i = 0; i < trajN; i += 2) {
      const X = tx(px0 + trajPos[i * 3] / SC), Y = ty(pz0 + trajPos[i * 3 + 2] / SC);
      i === 0 ? x.moveTo(X, Y) : x.lineTo(X, Y);
    }
    x.stroke(); x.setLineDash([]); x.lineWidth = 1;
  }
  // corpos
  for (const id of ORDER) {
    const b = BODIES[id];
    if (loc && id !== refId && b.parent !== refId && id !== st.targetId) continue;
    const X = tx(BP[id].x), Y = ty(BP[id].z);
    const rr = Math.max(3, Math.min(14, b.r * ppm));
    mapHits.push({ id, X, Y, rr: Math.max(10, rr + 6) });
    x.fillStyle = '#' + b.color.toString(16).padStart(6, '0');
    x.beginPath(); x.arc(X, Y, rr, 0, 7); x.fill();
    if (id === st.targetId) {
      x.strokeStyle = '#ffb347'; x.lineWidth = 2;
      x.beginPath(); x.arc(X, Y, rr + 6, 0, 7); x.stroke(); x.lineWidth = 1;
      x.setLineDash([3, 4]);
      x.beginPath(); x.moveTo(X, Y); x.lineTo(tx(st.pos.x), ty(st.pos.z)); x.stroke();
      x.setLineDash([]);
    }
    x.fillStyle = 'rgba(190,225,255,.85)'; x.font = '11px monospace'; x.textAlign = 'center';
    x.fillText(b.nome, X, Y - rr - 7);
  }
  // corpo de referência no centro
  const rb = Math.max(5, Math.min(16, refB.r * ppm));
  const gl = x.createRadialGradient(cx, cy, 0, cx, cy, rb * 3);
  gl.addColorStop(0, 'rgba(255,220,140,.4)'); gl.addColorStop(1, 'rgba(255,220,140,0)');
  x.fillStyle = gl; x.fillRect(cx - rb * 3, cy - rb * 3, rb * 6, rb * 6);
  x.fillStyle = '#' + refB.color.toString(16).padStart(6, '0');
  x.beginPath(); x.arc(cx, cy, rb, 0, 7); x.fill();
  x.fillStyle = '#fff'; x.font = 'bold 12px monospace'; x.textAlign = 'center';
  x.fillText(refB.nome, cx, cy - rb - 8);
  // nave — triângulo apontando na direção da velocidade
  const sx = tx(st.pos.x), sy = ty(st.pos.z);
  const { v: mvv } = relTo(refId);
  const ang = Math.atan2(mvv.z, mvv.x);
  x.save(); x.translate(sx, sy); x.rotate(ang);
  x.fillStyle = '#7ef0c8';
  x.beginPath(); x.moveTo(11, 0); x.lineTo(-7, -6); x.lineTo(-4, 0); x.lineTo(-7, 6); x.closePath(); x.fill();
  x.restore();
  x.strokeStyle = 'rgba(126,240,200,.4)';
  x.beginPath(); x.arc(sx, sy, 15, 0, 7); x.stroke();
  x.fillStyle = 'rgba(126,240,200,.9)'; x.font = '10px monospace'; x.textAlign = 'center';
  x.fillText('NAVE', sx, sy + 27);
  // régua de escala
  const nice = [1e7, 5e7, 1e8, 5e8, 1e9, 5e9, 1e10, 5e10, 1e11, 5e11, 1e12];
  const pick = nice.find(n => n * ppm > 40 && n * ppm < 220) || 1e9;
  const bl = pick * ppm;
  x.strokeStyle = 'rgba(140,190,230,.6)';
  x.beginPath(); x.moveTo(24, H - 30); x.lineTo(24 + bl, H - 30); x.stroke();
  x.beginPath(); x.moveTo(24, H - 35); x.lineTo(24, H - 25);
  x.moveTo(24 + bl, H - 35); x.lineTo(24 + bl, H - 25); x.stroke();
  x.fillStyle = 'rgba(140,190,230,.85)'; x.textAlign = 'left';
  x.fillText(fmtKm(pick), 24, H - 42);
}
// clique no mapa: corpo clicado vira o alvo
$('map').addEventListener('click', e => {
  const rect = $('map').getBoundingClientRect();
  const mx = e.clientX - rect.left, my = e.clientY - rect.top;
  for (const h of mapHits) {
    if (Math.hypot(mx - h.X, my - h.Y) < h.rr) {
      $('dest').value = h.id;
      $('dest').dispatchEvent(new Event('change'));
      return;
    }
  }
});
$('map').addEventListener('wheel', e => {
  e.preventDefault();
  mapZoom = clamp(mapZoom * (e.deltaY < 0 ? 1.25 : 0.8), 0.1, 200);
}, { passive: false });
$('map-btn').addEventListener('click', () => setMap(!mapOpen));
$('map-close').addEventListener('click', () => setMap(false));
$('map-sys').addEventListener('click', () => setMapMode('sys'));
$('map-loc').addEventListener('click', () => setMapMode('loc'));

// ---------- SAS ----------
function syncSasBtns() {
  $('sas-btn').textContent = st.sas ? 'ON' : 'OFF';
  $('sas-btn').classList.toggle('on', st.sas);
  document.querySelectorAll('[data-sas]').forEach(b =>
    b.classList.toggle('on', st.sas && b.dataset.sas === st.sasMode));
}
$('sas-btn').addEventListener('click', () => {
  st.sas = !st.sas;
  syncSasBtns();
  toast('SAS ' + (st.sas ? 'ligado — segurando atitude' : 'desligado — deriva livre'), 'warn');
});
document.querySelectorAll('[data-sas]').forEach(b => b.addEventListener('click', () => {
  st.sasMode = b.dataset.sas;
  if (!st.sas) { st.sas = true; toast('SAS ligado — ' + SAS_PT[st.sasMode], 'warn'); }
  syncSasBtns();
}));

// ---------- visuais ----------
function updateVisuals(dtReal) {
  const sp = st.pos.clone().multiplyScalar(SC);
  marker.position.copy(sp);
  for (const id of ORDER) {
    bodyMesh[id].position.copy(BP[id]).multiplyScalar(SC);
    bodyMesh[id].rotation.y += dtReal * BODIES[id].rot * 2;
    const op = BODIES[id].parent;
    if (op && op !== 'sun' && orbitLines[id]) orbitLines[id].position.copy(BP[op]).multiplyScalar(SC);
    // etiqueta do corpo, tamanho constante na tela
    labels[id].position.copy(bodyMesh[id].position);
    labels[id].position.y += camDist * 0.045;
    labels[id].scale.set(camDist * 0.24, camDist * 0.06, 1);
  }
  // farol no alvo — pulsando e SEMPRE visível, em qualquer distância
  beacon.visible = st.phase !== 'pre' && !!st.targetId && st.targetId !== st.primaryId;
  if (beacon.visible) {
    beacon.position.copy(BP[st.targetId]).multiplyScalar(SC);
    const dCam = camera.position.distanceTo(beacon.position);
    const bs = Math.max(BODIES[st.targetId].r * SC * 1.6, dCam * 0.035);
    beacon.scale.setScalar(bs * (1 + 0.3 * Math.sin(performance.now() * 0.006)));
  }

  // SAS — mantém a atitude automaticamente no modo escolhido
  if (st.sas && st.phase !== 'pre') {
    const { r: sr, v: sv } = relTo(st.primaryId);
    if (st.sasMode === 'pro') st.freeDir.copy(sv.lengthSq() > 1 ? sv : sr).normalize();
    else if (st.sasMode === 'retro') st.freeDir.copy(sv.lengthSq() > 1 ? sv : sr).normalize().negate();
    else if (st.sasMode === 'radin') st.freeDir.copy(sr).normalize().negate();
    else if (st.sasMode === 'radout') st.freeDir.copy(sr).normalize();
    else if (st.sasMode === 'tgt' && st.targetId)
      st.freeDir.copy(BP[st.targetId]).sub(st.pos).normalize();
    // 'hold': freeDir fica travada na direção capturada — a nave segura a atitude
  }

  // orientação da nave
  const { v: relV } = relTo(st.primaryId);
  const dir = st.thrCmd > 0 ? st.thrustDir
    : (st.sas || st.burnMode === 'free') ? st.freeDir
    : (relV.lengthSq() > 1 ? relV : _up.copy(st.pos).sub(BP[st.primaryId]).normalize());
  _tmp.set(dir.x, dir.y, dir.z).normalize();
  ship.quaternion.setFromUnitVectors(AXIS_Y, _tmp);
  ship.visible = !st.cockpit;   // na cabine a nave some (você está dentro dela)
  marker.visible = !st.cockpit;

  // abaixo de ~4,5 a nave mantém tamanho real — a câmera consegue chegar
  // perto do casco (EVA, inspeção); acima, escala p/ continuar visível
  const shipScale = clamp(camDist * 0.011, 0.05, 6);
  ship.scale.setScalar(shipScale);
  ship.position.copy(sp).addScaledVector(_tmp, shipScale * 1.9);
  marker.scale.setScalar(shipScale * 2.6);
  marker.lookAt(camera.position);

  // EVA — astronauta à deriva preso pelo cordão (coordenadas locais da nave)
  astro.visible = !!st.eva && st.eva !== 'helmet';
  tether.visible = astro.visible;
  if (astro.visible) {
    const et = st.met * 0.07;
    astro.position.set(
      2.1 + Math.sin(et * 0.9) * 0.7,
      0.4 + Math.sin(et * 0.61 + 1.3) * 0.8,
      Math.sin(et * 0.73 + 0.4) * 1.2);
    astro.rotation.set(Math.sin(et * 0.4) * 0.25, et * 0.5, Math.sin(et * 0.31) * 0.2);
    for (let i = 0; i <= TETH_N; i++) {
      const u = i / TETH_N;
      _te.copy(_tAnchor).lerp(astro.position, u);
      _te.y -= Math.sin(u * Math.PI) * (0.35 + astro.position.length() * 0.1);
      _te.z += Math.sin(u * Math.PI) * 0.2 * Math.sin(et * 1.3);
      tethPos[i * 3] = _te.x; tethPos[i * 3 + 1] = _te.y; tethPos[i * 3 + 2] = _te.z;
    }
    tethGeo.attributes.position.needsUpdate = true;
  }

  pMat.size = shipScale * 0.35;
  orbitPtsMat.size = camDist * 0.005;   // partículas dos anéis de órbita

  flame.visible = st.thrCmd > 0 && st.fuel > 0;
  if (flame.visible) {
    const f = st.thrCmd * (0.8 + Math.random() * 0.4);
    flame.scale.set(f, f * (0.9 + Math.random() * 0.5), f);
  }

  // giro livre — na cabine, girar esq/dir = assumir o controle manual;
  // no capacete as setas são o olhar do astronauta, não atitude da nave
  const rot = st.eva === 'helmet' ? 0
    : (keysHeld['ArrowRight'] ? 1 : 0) - (keysHeld['ArrowLeft'] ? 1 : 0);
  if (rot && st.cockpit && st.burnMode !== 'free' && !st.sas) { takeControl(); forceBurn('free'); }
  // girando com SAS ligado → vira modo SEGURAR na direção atual (trim manual)
  if (rot && st.sas && st.sasMode !== 'hold') { st.sasMode = 'hold'; syncSasBtns(); }
  if ((st.sas || st.burnMode === 'free') && rot)
    st.freeDir.applyAxisAngle(AXIS_Y, rot * 2.4 * dtReal).normalize();

  // terreno perto da superfície
  const prim = BODIES[st.primaryId];
  const { r: relR } = relTo(st.primaryId);
  const alt = relR.length() - prim.r;
  if (prim.solid && alt < 400e3 && st.phase !== 'pre') {
    terrain.visible = true;
    terrain.material.color.setHex(prim.color);
    const n = _up.copy(relR).normalize();
    const surfP = _tmp.copy(BP[st.primaryId]).addScaledVector(n, prim.r - 5e3);
    terrain.position.copy(surfP).multiplyScalar(SC);
    terrain.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, 1), new THREE.Vector3(n.x, n.y, n.z));
  } else terrain.visible = false;

  spawnParticles(dtReal, shipScale);
  stepParticles(dtReal);

  // câmera
  if (st.cockpit) {
    // cabine: "up" = eixo Y mundial → a eclíptica fica na horizontal e
    // girar esq/dir varre o plano onde estão TODOS os corpos (visão real)
    const { r: rr, v: rv } = relTo(st.primaryId);
    _tmp.copy(rv.lengthSq() > 1 ? rv : rr).normalize();
    if (st.sas || st.burnMode === 'free') _look.copy(st.freeDir);
    else if (st.burnMode === 'retro') _look.copy(_tmp).negate();
    else if (st.burnMode === 'radIn') _look.copy(rr).normalize().negate();
    else if (st.burnMode === 'radOut') _look.copy(rr).normalize();
    else if (st.thrCmd > 0) _look.copy(st.thrustDir);
    else _look.copy(_tmp);
    _look.y = 0;
    if (_look.lengthSq() < 1e-6) _look.copy(_tmp).setY(0);
    _look.normalize();
    if (camDir.dot(_look) < -0.95) camDir.copy(_look);   // reversão: não passa pelo zero
    else camDir.lerp(_look, 1 - Math.exp(-dtReal * 3.2)).normalize();
    camera.up.set(0, 1, 0);
    camera.position.copy(sp);
    camera.lookAt(_tmp.copy(sp).add(camDir));
  } else if (st.eva === 'helmet') {
    // visão do capacete — setas ou arraste olham livremente ao redor
    const rH = (keysHeld['ArrowRight'] ? 1 : 0) - (keysHeld['ArrowLeft'] ? 1 : 0);
    const rV = (keysHeld['ArrowUp'] ? 1 : 0) - (keysHeld['ArrowDown'] ? 1 : 0);
    st.evaYaw -= rH * 2.2 * dtReal;
    st.evaPitch = clamp(st.evaPitch + rV * 2.2 * dtReal, -1.55, 1.55);
    astro.getWorldPosition(camera.position);
    _tmp.set(Math.sin(st.evaYaw) * Math.cos(st.evaPitch),
             Math.sin(st.evaPitch),
             Math.cos(st.evaYaw) * Math.cos(st.evaPitch));
    camera.up.set(0, 1, 0);
    camera.lookAt(_tmp.add(camera.position));
  } else {
    camera.up.set(0, 1, 0);
    let target = st.focusId === 'ship' ? sp : _tmp.copy(BP[st.focusId]).multiplyScalar(SC);
    const prim2 = BODIES[st.primaryId];
    // enquadramento automático: planeta inteiro + nave saindo dele
    if (st.autoCam && st.focusId === 'ship' && prim2.solid
        && ['pre', 'count', 'ascent', 'coastApo', 'circ', 'orbit', 'landed'].includes(st.phase)) {
      _look.copy(BP[st.primaryId]).multiplyScalar(SC);           // centro do planeta
      const fit = (_look.distanceTo(sp) * 0.62 + prim2.r * SC) / 0.5;
      camDist += (fit - camDist) * (1 - Math.exp(-dtReal * 2));  // zoom que acompanha a subida
      target = _tmp.copy(sp).lerp(_look, 0.45);                  // mira entre nave e planeta
    }
    camTarget.lerp(target, 1 - Math.exp(-dtReal * 4));
    camera.position.set(
      camTarget.x + camDist * Math.sin(camPhi) * Math.cos(camTheta),
      camTarget.y + camDist * Math.cos(camPhi),
      camTarget.z + camDist * Math.sin(camPhi) * Math.sin(camTheta));
    camera.lookAt(camTarget);
  }

  trajT -= dtReal;
  if (trajT <= 0 && st.phase !== 'pre') {
    updateTraj();
    // em warp alto a linha muda devagar demais na tela p/ justificar 3200
    // passos de propagação 2× por segundo — espaça conforme o warp
    trajT = st.warp > 5000 ? 2 : (st.warp > 100 ? 1 : 0.5);
  }

  // trajetória: segue o corpo de referência + tracejado animado na direção do voo
  traj.position.copy(BP[st.primaryId]).multiplyScalar(SC);
  flow.position.copy(traj.position);
  // na cabine o pontilhado fica minimalista — guia sutil, não obstrui a visão
  trajMat.dashSize = st.cockpit ? 0.04 : camDist * 0.055;
  trajMat.gapSize = st.cockpit ? 0.2 : camDist * 0.035;
  trajMat.opacity = st.cockpit ? 0.22 : 0.65;
  trajMat.color.setHex(trajHit ? 0xff5a6e : 0x58c8ff);
  dashAnim += dtReal * camDist * 0.12;
  for (let i = 0; i < trajN; i++) trajDist[i] = trajBase[i] - dashAnim;
  trajGeo.attributes.lineDistance.needsUpdate = true;

  // pontos fluindo ao longo do caminho desenhado — a direção do movimento
  flow.visible = trajN > 2;
  if (flow.visible) {
    flowMat.size = st.cockpit ? 0.012 : camDist * 0.014;
    flowMat.opacity = st.cockpit ? 0.35 : 0.95;
    flowOff = (flowOff + dtReal * trajN * 0.035) % trajN;
    for (let i = 0; i < FLOW_N; i++) {
      const idx = Math.floor((flowOff + i * trajN / FLOW_N) % trajN);
      flowPos[i * 3] = trajPos[idx * 3];
      flowPos[i * 3 + 1] = trajPos[idx * 3 + 1];
      flowPos[i * 3 + 2] = trajPos[idx * 3 + 2];
    }
    flowGeo.attributes.position.needsUpdate = true;
  }

  // marcador no ponto de impacto previsto
  impactMk.visible = !!trajHit;
  if (trajHit) {
    const li = trajN - 1;
    impactMk.position.set(trajPos[li * 3] + trajHit.rx, trajPos[li * 3 + 1], trajPos[li * 3 + 2] + trajHit.rz);
    impactMk.scale.setScalar(camDist * 0.02 * (1 + 0.35 * Math.sin(performance.now() * 0.009)));
  }
}

// ---------- loop ----------
let last = performance.now();
function frame(now) {
  const dtReal = Math.min((now - last) / 1000, 0.1);
  last = now;
  simStep(dtReal);
  updateVisuals(dtReal);
  updateHUD();
  if (mapOpen) drawMap();
  renderer.render(scene, camera);
  requestAnimationFrame(frame);
}
addEventListener('resize', () => {
  camera.aspect = innerWidth / innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(innerWidth, innerHeight);
});

// ---------- UI ----------
const MATERIALS = {
  al: { dry: 22000, nome: 'Alumínio-lítio' },
  ti: { dry: 19360, nome: 'Titânio Ti-6Al-4V' },
  cf: { dry: 16500, nome: 'Compósito de carbono' }
};
function cfgStats() {
  const mat = document.querySelector('input[name=mat]:checked').value;
  const crew = +$('crew').value, days = +$('o2days').value;
  const dry = MATERIALS[mat].dry;
  const fuelKg = +$('fuel').value * 1000;
  const dv = VE * Math.log((dry + fuelKg) / dry);
  $('cfg-stats').textContent =
    `Massa seca      ${(dry / 1000).toFixed(1)} t\n` +
    `Propelente      ${(fuelKg / 1000).toFixed(0)} t\n` +
    `Δv disponível   ${(dv / 1000).toFixed(2)} km/s\n` +
    `TWR decolagem   ${TWR_PAD.toFixed(2)}\n` +
    `O₂ a bordo      ${(crew * 0.84 * days).toFixed(0)} kg (${days} d × ${crew})`;
}
document.querySelectorAll('input[name=mat], #crew, #o2days, #fuel').forEach(el =>
  el.addEventListener('input', cfgStats));
$('crew').addEventListener('input', () => $('crew-val').textContent = $('crew').value);
$('o2days').addEventListener('input', () => $('o2-val').textContent = $('o2days').value);
$('fuel').addEventListener('input', () => $('fuel-val').textContent = $('fuel').value);

// sonda de janela — multiplicador do intervalo (ajuste de teste/desempenho)
const PROBE_STEPS = [0.5, 1, 2, 4, 8];
const PROBE_LBL = [
  '×½ · ~22 s / ~30 min', '×1 · ~45 s / ~1 h', '×2 · ~1,5 min / ~2 h',
  '×4 · ~3 min / ~4 h', '×8 · ~6 min / ~8 h'
];
function setProbeStep(i) {
  i = clamp(i, 0, PROBE_STEPS.length - 1);
  st.probeMul = PROBE_STEPS[i];
  $('probe-cad').value = i;
  $('probe-val').textContent = PROBE_LBL[i];
  try { localStorage.probeMul = i; } catch (e) {}
}
$('probe-cad').addEventListener('input', e => setProbeStep(+e.target.value));
setProbeStep(localStorage.probeMul !== undefined ? +localStorage.probeMul : 1);

// destinos
for (const id of ORDER) {
  const o = document.createElement('option');
  o.value = id; o.textContent = BODIES[id].nome;
  if (id === 'moon') o.selected = true;
  $('dest').appendChild(o);
}
$('dest').addEventListener('change', () => {
  st.targetId = $('dest').value;
  st.userPicked = true;
  toast('Alvo: ' + BODIES[st.targetId].nome + (st.ap ? ' — piloto automático vai conduzir a viagem' : ''));
});

$('launch').addEventListener('click', () => {
  const mat = document.querySelector('input[name=mat]:checked').value;
  st.dryMass = MATERIALS[mat].dry;
  st.crew = +$('crew').value;
  st.fuelMax = +$('fuel').value * 1000;
  st.fuel = st.fuelMax;
  st.mass = st.dryMass + st.fuel;
  st.fMax = TWR_PAD * st.mass * G0;
  st.o2Max = st.crew * 0.84 * +$('o2days').value;
  st.o2 = st.o2Max;
  st.homeId = 'earth'; st.primaryId = 'earth'; st.targetId = 'moon';
  st.userPicked = true;   // missão padrão: o AP conduz órbita → janela → Lua sozinho
  const b = BODIES.earth;
  ephem(st.clock);
  st.pos.copy(BP.earth).add(new THREE.Vector3(b.r + 10, 0, 0));
  st.vel.copy(BV.earth).add(new THREE.Vector3(0, 0, b.rot * b.r));
  st.thrustDir.set(1, 0, 0);
  st.freeDir.set(1, 0, 0);
  st.countT = 3;
  setPhase('count');
  toast('Contagem regressiva: 3…');
  $('cfg').classList.add('hidden');
  $('flight').classList.remove('hidden');
});

$('ap-btn').addEventListener('click', () => {
  st.ap = !st.ap;
  $('ap-btn').textContent = 'PILOTO AUTOMÁTICO: ' + (st.ap ? 'ON' : 'OFF');
  $('ap-btn').classList.toggle('on', st.ap);
});

$('travel-btn').addEventListener('click', () => {
  if (st.phase !== 'orbit') return;
  const tid = $('dest').value;
  const tgt = BODIES[tid], prim = BODIES[st.primaryId];
  if (tid === st.primaryId) { toast('Você já está orbitando ' + tgt.nome, 'warn'); return; }
  st.targetId = tid;
  st.wantAlign = true;      // o computador aponta a nave pro alvo assim que possível
  st.autoCam = false;       // viagem começou → usuário assume o enquadramento
  if (tgt.parent === st.primaryId) {          // mesmo referencial (ex.: Terra→Lua)
    st.plan = { type: 'direct' };
    setPhase('tWait');
    toast(`Aguardando janela para ${tgt.nome} — acelere o tempo`, 'warn');
  } else if (tid === prim.parent && prim.parent !== 'sun') {  // descer ao corpo pai (ex.: Lua→Terra)
    st.plan = { type: 'parent' };
    setPhase('tBurn');
    toast(`Descendo em direção a ${tgt.nome}`, 'warn');
  } else {                                     // escape → referencial heliocêntrico
    st.plan = { type: 'escape' };
    setPhase('escape');
    toast(`Escapando da SOI de ${prim.nome} rumo a ${tgt.nome}`, 'warn');
  }
});

// aborta qualquer queima (automática ou manual) e devolve o controle
function cutEngine() {
  st.thrCmd = 0;
  st.throttle = 0;
  $('throttle').value = 0; $('thr-val').textContent = '0%';
  st.burnMode = 'none';
  st.wantAlign = false; st.aligning = false;
  for (const k in BURN_BTNS) $(BURN_BTNS[k]).classList.remove('on');
  if (st.over || st.phase === 'landed' || st.phase === 'pre' || st.phase === 'count') return;
  const { r, v } = relTo(st.primaryId);
  const en = v.lengthSq() / 2 - BODIES[st.primaryId].mu / r.length();
  setPhase(en < 0 ? 'orbit' : 'cruise');
  st.plan = null;
  toast('Motor cortado — controle manual total');
}
$('cut-btn').addEventListener('click', cutEngine);

// correção automática: recirculariza a órbita usando o próprio AP
$('fix-btn').addEventListener('click', () => {
  const { r, v } = relTo(st.primaryId);
  const el = orbElems(r, v, BODIES[st.primaryId].mu);
  if (!el.bound) { toast('Nave não está em órbita ligada — sem correção possível', 'warn'); return; }
  setPhase('coastApo');
  toast(`Correção automática — recircularizando em ${BODIES[st.primaryId].nome}`, 'warn');
});

// retraçar rota: sempre usa o destino SELECIONADO agora no menu
$('retrace-btn').addEventListener('click', () => {
  if (st.over || st.phase === 'pre' || st.phase === 'count') return;
  const tid = $('dest').value;
  if (tid === st.primaryId) { toast('Você já está orbitando ' + BODIES[tid].nome, 'warn'); return; }
  st.targetId = tid;
  st.userPicked = true;
  st.wantAlign = true;
  toast(`Computador retraçando rota para ${BODIES[tid].nome} — aguarde o nivelamento`, 'warn');
});

// cheat de teste: combustível infinito
$('inf-fuel').addEventListener('change', e => {
  st.infFuel = e.target.checked;
  if (st.infFuel) { st.fuel = st.fuelMax; st.mass = st.dryMass + st.fuel; }
  toast(st.infFuel ? '∞ Combustível infinito ATIVADO (teste)' : 'Combustível infinito desativado', 'warn');
});

// cheat de teste: reabastece o tanque inteiro
$('refuel-btn').addEventListener('click', () => {
  st.fuel = st.fuelMax;
  st.mass = st.dryMass + st.fuel;
  toast('CHEAT — tanque reabastecido (somente para testes)', 'warn');
});

// ENTRAR EM ÓRBITA: captura no alvo se estiver não-ligado na SOI dele; senão circulariza o atual
$('cap-btn').addEventListener('click', () => {
  const tgt = BODIES[st.targetId];
  const dT = st.pos.distanceTo(BP[st.targetId]);
  const vrT = _tmp.copy(st.vel).sub(BV[st.targetId]).length();
  const enT = vrT * vrT / 2 - tgt.mu / Math.max(dT, 1);
  if (dT < tgt.soi && enT > 0) {
    st.capId = st.targetId;
    setPhase('capture');
    toast(`Inserção orbital em ${BODIES[st.capId].nome}`, 'warn');
    $('cap-btn').disabled = true;
    return;
  }
  const { r, v } = relTo(st.primaryId);
  const enL = v.lengthSq() / 2 - BODIES[st.primaryId].mu / r.length();
  if (enL < 0) {
    setPhase('coastApo');
    toast(`Circularizando a órbita em ${BODIES[st.primaryId].nome}`, 'warn');
    $('cap-btn').disabled = true;
    return;
  }
  toast('Sem captura possível aqui — aproxime-se de um corpo', 'warn');
});

$('land-btn').addEventListener('click', () => {
  if (!BODIES[st.primaryId].solid) return;
  const { r, v } = relTo(st.primaryId);
  const en = v.lengthSq() / 2 - BODIES[st.primaryId].mu / r.length();
  if (en >= 0) { toast('Sem órbita ligada — faça a inserção orbital primeiro', 'warn'); return; }
  setPhase('deorbit');
  toast('Desorbitando — queima suicida automática na descida', 'warn');
});

$('eva-btn').addEventListener('click', () => {
  const prim = BODIES[st.primaryId];
  if (st.eva) { setEva(false); toast('Tripulação de volta à nave — EVA encerrada'); return; }
  if (prim.eva === 'no') { toast('EVA negada: ' + prim.evaWhy, 'bad'); return; }
  setEva(true);
  toast('EVA — caminhada espacial · B = visão do capacete', 'warn');
});

$('dep-btn').addEventListener('click', () => {
  const prim = BODIES[st.primaryId];
  st.homeId = st.primaryId;
  setPhase('ascent');
  toast(`Decolando de ${prim.nome}`, 'warn');
});

const restart = () => location.reload();
$('restart').addEventListener('click', restart);
$('ov-restart').addEventListener('click', restart);

$('throttle').addEventListener('input', () => {
  st.throttle = $('throttle').value / 100;
  $('thr-val').textContent = $('throttle').value + '%';
});
const BURN_BTNS = { pro: 'pro-btn', retro: 'retro-btn', radIn: 'radin-btn', radOut: 'radout-btn', free: 'free-btn' };
function setBurn(m) {
  st.burnMode = st.burnMode === m ? 'none' : m;
  for (const k in BURN_BTNS) $(BURN_BTNS[k]).classList.toggle('on', st.burnMode === k);
}
// ativa um modo de queima sem alternar (usado pelas teclas da cabine)
function forceBurn(m) {
  st.burnMode = m;
  for (const k in BURN_BTNS) $(BURN_BTNS[k]).classList.toggle('on', st.burnMode === k);
}
// piloto tocou nos comandos → desliga o AP e avisa
function takeControl() {
  if (!st.ap) return;
  st.ap = false;
  $('ap-btn').textContent = 'PILOTO AUTOMÁTICO: OFF';
  $('ap-btn').classList.remove('on');
  toast('CONTROLE MANUAL assumido — piloto automático desligado', 'warn');
}
$('pro-btn').addEventListener('click', () => setBurn('pro'));
$('retro-btn').addEventListener('click', () => setBurn('retro'));
$('radin-btn').addEventListener('click', () => setBurn('radIn'));
$('radout-btn').addEventListener('click', () => setBurn('radOut'));
$('free-btn').addEventListener('click', () => {
  if (st.burnMode !== 'free') {
    const { v } = relTo(st.primaryId);
    if (v.lengthSq() > 1) st.freeDir.copy(v).normalize(); else st.freeDir.set(0, 0, 1);
  }
  setBurn('free');
});

WARPS.forEach((w, i) => {
  const b = document.createElement('button');
  b.textContent = '×' + (w >= 1000 ? (w / 1000) + 'k' : w);
  b.addEventListener('click', () => setWarp(i));
  $('warps').appendChild(b);
  const b2 = document.createElement('button');
  b2.textContent = '×' + (w >= 1000 ? (w / 1000) + 'k' : w);
  b2.addEventListener('click', () => setWarp(i));
  $('cp-warps').appendChild(b2);
});
function setWarp(i) {
  st.warpIdx = i; st.warp = WARPS[i];
  [...$('warps').children].forEach((b, j) => b.classList.toggle('on', j === i));
  [...$('cp-warps').children].forEach((b, j) => b.classList.toggle('on', j === i));
}
setWarp(0);

const keysHeld = {};
let spaceHold = false;
addEventListener('keydown', e => {
  keysHeld[e.key] = true;
  if (e.key.startsWith('Arrow')) e.preventDefault();
  // na cabine: ↑ = nariz pró-grade, ↓ = retrógrado (assume o controle)
  if (st.cockpit && (e.key === 'ArrowUp' || e.key === 'ArrowDown')) {
    takeControl();
    forceBurn(e.key === 'ArrowUp' ? 'pro' : 'retro');
  }
  // ESPAÇO segurado = impulso de 30%; soltar encerra
  if (e.code === 'Space') {
    e.preventDefault();
    if (!e.repeat && !spaceHold && st.phase !== 'pre' && !st.over) {
      spaceHold = true;
      if (st.cockpit) { takeControl(); st.freeDir.copy(camDir); forceBurn('free'); }
      st.throttle = 0.3;
      $('throttle').value = 30; $('thr-val').textContent = '30%';
    }
  }
  if (e.key === 'z' || e.key === 'Z') { $('throttle').value = 100; $('throttle').dispatchEvent(new Event('input')); }
  if (e.key === 'x' || e.key === 'X') cutEngine();
  if (e.key === '0') setWarp(WARPS.length - 1);
  else if (e.key >= '1' && e.key <= '9') setWarp(+e.key - 1);
  if (e.key === 'c' || e.key === 'C') {
    const list = ['ship', ...ORDER];
    st.focusId = list[(list.indexOf(st.focusId) + 1) % list.length];
    toast('Foco: ' + (st.focusId === 'ship' ? 'Nave' : BODIES[st.focusId].nome));
  }
  if (e.key === 'p' || e.key === 'P') $('ap-btn').click();
  if (e.key === 'm' || e.key === 'M') {
    if (st.phase !== 'pre' && !st.over) setMap(!mapOpen);
  }
  if (e.key === 't' || e.key === 'T') $('sas-btn').click();
  if (e.key === 'v' || e.key === 'V') {
    if (st.phase !== 'pre' && !st.over) setCockpit(!st.cockpit);
  }
  if (e.key === 'b' || e.key === 'B') {
    if (st.eva) setHelmet(st.eva !== 'helmet');
  }
  if (e.key === 'Escape') {
    if (mapOpen) setMap(false);
    else if (st.eva === 'helmet') setHelmet(false);
    else if (st.cockpit) setCockpit(false);
  }
});

// painel INFO no vidro da cabine
$('cp-info-btn').addEventListener('click', () => {
  $('cp-info').classList.toggle('hidden');
});

// arte da cabine: recortada em janela; versão full em tela cheia (F11 incluso).
// a arte full é a mesma cena com 392px a mais de janela no topo — a classe
// cockpit-fs remapeia as posições/alturas (ver css)
const cpImgSwap = () => {
  // tela cheia real OU janela cobrindo a tela inteira — alguns ambientes
  // (previews, iframes) não disparam fullscreenchange mas a janela chega
  // ao tamanho do monitor mesmo assim
  const fs = !!(document.fullscreenElement || document.webkitFullscreenElement)
    || (typeof screen !== 'undefined'
        && Math.abs(innerWidth - screen.width) < 8 && Math.abs(innerHeight - screen.height) < 8);
  document.body.classList.toggle('cockpit-fs', fs);
  $('cp-img').src = fs ? 'cockpitfull.png' : 'cockpit_cut.png';
};
addEventListener('fullscreenchange', cpImgSwap);
addEventListener('webkitfullscreenchange', cpImgSwap);
addEventListener('resize', cpImgSwap);
cpImgSwap();
addEventListener('keyup', e => {
  keysHeld[e.key] = false;
  if (e.code === 'Space' && spaceHold) {
    spaceHold = false;
    st.throttle = 0;
    $('throttle').value = 0; $('thr-val').textContent = '0%';
  }
});

// ===== trilha sonora — intro.mp3 + faixas 01–05 =====
const MUS_TRACKS = ['intro', '01', '02', '03', '04', '05'];
let musIdx = 0;
const musAudio = new Audio('music/intro.mp3');
musAudio.volume = (localStorage.musVol !== undefined ? +localStorage.musVol : 60) / 100;
$('mus-vol').value = Math.round(musAudio.volume * 100);
$('mus-name').textContent = MUS_TRACKS[0];

function musSet(i, autoplay) {
  musIdx = (i + MUS_TRACKS.length) % MUS_TRACKS.length;
  const was = !musAudio.paused || autoplay;
  musAudio.src = 'music/' + MUS_TRACKS[musIdx] + '.mp3';
  $('mus-name').textContent = MUS_TRACKS[musIdx];
  if (was) musAudio.play().catch(() => {});
}
$('mus-play').addEventListener('click', () => {
  if (musAudio.paused) musAudio.play().catch(() => {});
  else musAudio.pause();
});
$('mus-prev').addEventListener('click', () => musSet(musIdx - 1));
$('mus-next').addEventListener('click', () => musSet(musIdx + 1));
$('mus-vol').addEventListener('input', e => {
  musAudio.volume = e.target.value / 100;
  localStorage.musVol = e.target.value;
});
musAudio.addEventListener('ended', () => musSet(musIdx + 1, true));
musAudio.addEventListener('play', () => { $('mus-play').textContent = '⏸'; });
musAudio.addEventListener('pause', () => { $('mus-play').textContent = '▶'; });
// navegadores exigem um gesto do usuário: tenta já e, se bloquear, liga no primeiro clique
musAudio.play().catch(() => {
  addEventListener('pointerdown', () => musAudio.play().catch(() => {}), { once: true });
});

// depuração: expõe o estado para o console (SIM.st, SIM.BODIES, SIM.BP)
globalThis.SIM = { st, BODIES, BP, BV, ORDER, orbElems, relTo, updateTraj, predictCoast, predictFrom, probeTLI, getTrajHit: () => trajHit, getTrajMinRef: () => _trajMinRef };

// posição inicial na plataforma
ephem(0);
st.pos.copy(BP.earth).add(new THREE.Vector3(BODIES.earth.r + 10, 0, 0));
st.vel.copy(BV.earth);
cfgStats();
requestAnimationFrame(frame);
})();
