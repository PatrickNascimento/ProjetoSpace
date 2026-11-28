/* Teste de missão: roda js/main.js em Node com stubs de THREE/DOM e simula
   a missão padrão (lançar → órbita → janela → Lua) em warp alto.
   Uso: node test/sim_test.js [warpIdx]  — warp padrão 10 (×500k). */
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');

// ---------- Vector3 real ----------
class V3 {
  constructor(x = 0, y = 0, z = 0) { this.x = x; this.y = y; this.z = z; }
  set(x, y, z) { this.x = x; this.y = y; this.z = z; return this; }
  setX(v) { this.x = v; return this; } setY(v) { this.y = v; return this; } setZ(v) { this.z = v; return this; }
  setScalar(s) { this.x = this.y = this.z = s; return this; }
  copy(v) { this.x = v.x; this.y = v.y; this.z = v.z; return this; }
  clone() { return new V3(this.x, this.y, this.z); }
  add(v) { this.x += v.x; this.y += v.y; this.z += v.z; return this; }
  sub(v) { this.x -= v.x; this.y -= v.y; this.z -= v.z; return this; }
  addScaledVector(v, s) { this.x += v.x * s; this.y += v.y * s; this.z += v.z * s; return this; }
  multiplyScalar(s) { this.x *= s; this.y *= s; this.z *= s; return this; }
  divideScalar(s) { return this.multiplyScalar(1 / s); }
  negate() { this.x *= -1; this.y *= -1; this.z *= -1; return this; }
  dot(v) { return this.x * v.x + this.y * v.y + this.z * v.z; }
  length() { return Math.hypot(this.x, this.y, this.z); }
  lengthSq() { return this.x * this.x + this.y * this.y + this.z * this.z; }
  normalize() { const l = this.length() || 1; return this.divideScalar(l); }
  distanceTo(v) { return Math.hypot(this.x - v.x, this.y - v.y, this.z - v.z); }
  distanceToSquared(v) { return (this.x - v.x) ** 2 + (this.y - v.y) ** 2 + (this.z - v.z) ** 2; }
  angleTo(v) { const d = Math.sqrt(this.lengthSq() * v.lengthSq()); if (d === 0) return Math.PI / 2; return Math.acos(Math.min(1, Math.max(-1, this.dot(v) / d))); }
  cross(v) { const x = this.x, y = this.y, z = this.z; this.x = y * v.z - z * v.y; this.y = z * v.x - x * v.z; this.z = x * v.y - y * v.x; return this; }
  crossVectors(a, b) { this.x = a.y * b.z - a.z * b.y; this.y = a.z * b.x - a.x * b.z; this.z = a.x * b.y - a.y * b.x; return this; }
  lerp(v, a) { this.x += (v.x - this.x) * a; this.y += (v.y - this.y) * a; this.z += (v.z - this.z) * a; return this; }
  lerpVectors(a, b, t) { this.x = a.x + (b.x - a.x) * t; this.y = a.y + (b.y - a.y) * t; this.z = a.z + (b.z - a.z) * t; return this; }
  applyAxisAngle(k, ang) {
    const c = Math.cos(ang), s = Math.sin(ang), d = this.dot(k);
    const cx = k.y * this.z - k.z * this.y, cy = k.z * this.x - k.x * this.z, cz = k.x * this.y - k.y * this.x;
    this.x = this.x * c + cx * s + k.x * d * (1 - c);
    this.y = this.y * c + cy * s + k.y * d * (1 - c);
    this.z = this.z * c + cz * s + k.z * d * (1 - c);
    return this;
  }
  fromArray(a, o = 0) { this.x = a[o]; this.y = a[o + 1]; this.z = a[o + 2]; return this; }
  setLength(l) { return this.normalize().multiplyScalar(l); }
}

// ---------- THREE genérico ----------
class Obj3D {
  constructor() {
    this.position = new V3(); this.scale = new V3(1, 1, 1); this.up = new V3(0, 1, 0);
    this.rotation = { x: 0, y: 0, z: 0, set(x, y, z) { this.x = x; this.y = y; this.z = z; } };
    this.quaternion = { setFromUnitVectors() {}, setFromAxisAngle() {}, slerp() {}, copy() {}, set() {} };
    this.visible = true; this.children = []; this.renderOrder = 0; this.frustumCulled = true;
  }
  add(...o) { this.children.push(...o); return this; }
  remove() {}
  lookAt() {}
  updateProjectionMatrix() {}
}
class Geo {
  constructor() { this.attributes = {}; }
  setAttribute(n, a) { this.attributes[n] = a; return this; }
  getAttribute(n) { return this.attributes[n]; }
  setDrawRange() {} computeVertexNormals() {} dispose() {}
}
class PlaneGeo extends Geo {
  constructor(w, h, sx, sy) {
    super();
    const n = (sx + 1) * (sy + 1), arr = new Float32Array(n * 3); let i = 0;
    for (let y = 0; y <= sy; y++) for (let x = 0; x <= sx; x++) { arr[i * 3] = x / sx * w - w / 2; arr[i * 3 + 1] = y / sy * h - h / 2; i++; }
    this.attributes.position = {
      array: arr, count: n, needsUpdate: false,
      getX: j => arr[j * 3], getY: j => arr[j * 3 + 1], getZ: j => arr[j * 3 + 2],
      setX: (j, v) => { arr[j * 3] = v; }, setY: (j, v) => { arr[j * 3 + 1] = v; }, setZ: (j, v) => { arr[j * 3 + 2] = v; }
    };
  }
}
class BufAttr { constructor(array, itemSize) { this.array = array; this.itemSize = itemSize; this.count = array.length / itemSize; this.needsUpdate = false; } }
class ColorStub { constructor() {} set() {} setHex() {} copy() {} }
class Mat { constructor(o = {}) { Object.assign(this, o); if (!(this.color instanceof ColorStub)) this.color = new ColorStub(); this.needsUpdate = false; } }
const meshy = base => class extends Obj3D { constructor(g, m) { super(); this.geometry = g; this.material = m; } };

const THREE = {
  Vector3: V3, Color: ColorStub,
  Scene: class extends Obj3D {},
  Group: class extends Obj3D {},
  PerspectiveCamera: class extends Obj3D { constructor() { super(); this.aspect = 1; } },
  AmbientLight: class extends Obj3D {},
  PointLight: class extends Obj3D {},
  Mesh: meshy(), Sprite: class extends Obj3D { constructor(m) { super(); this.material = m; } },
  Points: meshy(), Line: meshy(),
  SphereGeometry: Geo, RingGeometry: Geo, BoxGeometry: Geo, ConeGeometry: Geo,
  CylinderGeometry: Geo, BufferGeometry: Geo, PlaneGeometry: PlaneGeo,
  BufferAttribute: BufAttr,
  MeshBasicMaterial: Mat, MeshPhongMaterial: Mat, MeshLambertMaterial: Mat,
  MeshStandardMaterial: Mat, PointsMaterial: Mat, LineDashedMaterial: Mat,
  LineBasicMaterial: Mat,
  ShaderMaterial: Mat, SpriteMaterial: Mat,
  CanvasTexture: class { constructor() { this.encoding = 0; this.repeat = { set() {} }; } },
  TextureLoader: class { load() {} },
  WebGLRenderer: class { constructor() { this.domElement = {}; this.outputEncoding = 0; } setPixelRatio() {} setSize() {} render() {} },
  sRGBEncoding: 1, BackSide: 2, DoubleSide: 3, AdditiveBlending: 4,
};

// ---------- DOM ----------
const ctxStub = new Proxy({}, {
  get: (t, k) => (k in t ? t[k] : () => ({ addColorStop() {}, width: 0, data: new Uint8ClampedArray(4) })),
  set: (t, k, v) => { t[k] = v; return true; }
});
function mkEl(id) {
  const el = {
    _id: id, textContent: '', innerHTML: '', value: '', checked: false, disabled: false,
    className: '', style: {}, dataset: {}, children: [], width: 300, height: 150,
    _listeners: {}, _cls: new Set(),
    classList: null,
    addEventListener(t, f) { (this._listeners[t] = this._listeners[t] || []).push(f); },
    removeEventListener() {},
    click() { (this._listeners.click || []).forEach(f => f({ target: el, preventDefault() {} })); },
    appendChild(c) { c._parent = el; el.children.push(c); return c; },
    remove() { const p = el._parent; if (p) { const i = p.children.indexOf(el); if (i >= 0) p.children.splice(i, 1); } },
    setAttribute() {}, getAttribute() { return null; },
    querySelector() { return mkEl('q'); }, querySelectorAll() { return []; },
    getContext() { return ctxStub; },
    getBoundingClientRect() { return { left: 0, top: 0, width: 100, height: 100 }; },
    focus() {}, blur() {}, select() {},
  };
  el.classList = {
    add: c => el._cls.add(c), remove: c => el._cls.delete(c), contains: c => el._cls.has(c),
    toggle: (c, f) => { if (f === undefined) f = !el._cls.has(c); f ? el._cls.add(c) : el._cls.delete(c); return f; }
  };
  Object.defineProperty(el, 'firstChild', { get() { return el.children[0]; } });
  return el;
}
const els = {};
const documentStub = {
  getElementById: id => (els[id] = els[id] || mkEl(id)),
  createElement: t => mkEl(t),
  querySelector: sel => { const e = mkEl(sel); e.value = 'al'; return e; },
  querySelectorAll: () => [],
  body: mkEl('body'),
};

let rafCb = null;
const winListeners = {};
Object.assign(globalThis, {
  THREE, document: documentStub,
  innerWidth: 1920, innerHeight: 1080, devicePixelRatio: 1,
  addEventListener: (t, f) => { (winListeners[t] = winListeners[t] || []).push(f); },
  requestAnimationFrame: f => { rafCb = f; },
  localStorage: {},
  location: { reload() {} },
  TEX_EARTH: 'x', TEX_MOON: 'x',
  Audio: class {
    constructor() { this.paused = true; this.volume = 1; }
    play() { this.paused = false; return { catch() {} }; }
    pause() { this.paused = true; }
    addEventListener() {}
  },
});

// ---------- carrega o sim ----------
if (process.env.DBGPROBE) globalThis.SIMDBG = true;
if (process.env.PROBEMUL) globalThis.PROBE_MUL = +process.env.PROBEMUL;
globalThis.SIMTRACE = (m) => {
  const s = globalThis.SIM;
  if (s && /→/.test(m)) {
    const { r, v } = s.relTo(s.st.primaryId);
    const el = s.orbElems(r, v, s.BODIES[s.st.primaryId].mu);
    const rp = el.bound ? ((el.rp - s.BODIES[s.st.primaryId].r) / 1e3).toFixed(1) + 'km' : '—';
    const ra = el.bound ? ((el.ra - s.BODIES[s.st.primaryId].r) / 1e3).toFixed(1) + 'km' : 'esc';
    console.log(`    [trace] ${m} | prim=${s.st.primaryId} e=${el.e.toFixed(4)} rp=${rp} ra=${ra} alt=${((r.length() - s.BODIES[s.st.primaryId].r) / 1e3).toFixed(1)}km v=${(v.length() / 1e3).toFixed(2)}km/s`);
    return;
  }
  console.log('    [trace]', m);
};
const code = fs.readFileSync(path.join(__dirname, '..', 'js', 'main.js'), 'utf8');
vm.runInThisContext(code, { filename: 'main.js' });
if (!rafCb) { console.error('frame callback não registrado'); process.exit(1); }

// ---------- driver ----------
const toasts = [];
const toastWrap = documentStub.getElementById('toast-wrap');
const origAppend = toastWrap.appendChild.bind(toastWrap);
toastWrap.appendChild = c => { toasts.push(c.textContent); return origAppend(c); };

const DEST = process.env.DEST || 'moon';
els['dest'].value = DEST;
els['crew'].value = '3';
els['fuel'].value = '500';
els['o2days'].value = process.env.O2DAYS || '15';
els['throttle'].value = '0';
if (process.env.CAPDBG) {
  // depuração da captura: teleporta para órbita de Marte em fase 'capture'
  els['launch'].click();
  const s = globalThis.SIM;
  s.st.clock = 1e7; s.st.primaryId = 'mars'; s.st.phase = 'capture';
  s.st.capId = 'mars'; s.st.targetId = 'mars'; s.st.infFuel = true;
  s.st.plan = { type: 'direct' }; s.st.lastSOI = 'mars';
  s.st.ap = true; s.st.wantAlign = true; s.st.warp = 10;
  // efeitos do frame de pós-etapa — o launch deixou estado de 'count'
  s.st.fuel = s.st.fuelMax; s.st.mass = s.st.dryMass + s.st.fuel;
  // órbita 222×650 km ao redor de Marte (como a captura produziu)
  const mb = s.BODIES.mars;
  const rp = mb.r + 222e3, ra = mb.r + 650e3, a = (rp + ra) / 2;
  const vApo = Math.sqrt(mb.mu * (2 / ra - 1 / a));
  // posiciona no apoastro, tangencial
  s.st.pos.set(Math.cos(mb.ang0 + mb.omega * s.st.clock) * mb.a + ra, 0,
    Math.sin(mb.ang0 + mb.omega * s.st.clock) * mb.a);
  const mv = mb.a * mb.omega;
  s.st.vel.set(-Math.sin(mb.ang0 + mb.omega * s.st.clock) * mv,
    0, Math.cos(mb.ang0 + mb.omega * s.st.clock) * mv + vApo);
  console.log('estado injetado: prim=mars phase=capture capId=mars');
} else {
  els['launch'].click();
  // destino ≠ Lua: mesmo gesto do jogador — troca o <select> logo após lançar
  if (DEST !== 'moon') (els['dest']._listeners.change || []).forEach(f => f({ target: els['dest'] }));
}

let lastSample = -1e9;
globalThis.SIMHOOK = () => {
  if (!process.env.HOOK) return;
  const s = globalThis.SIM; if (!s) return;
  if (s.st.clock - lastSample < 30 || s.st.clock < 550) return;
  lastSample = s.st.clock;
  const { r, v } = s.relTo('earth');
  if (process.env.FORCETRAJ && s.updateTraj) s.updateTraj();
  // componentes da aceleração: radial e tangencial no referencial terrestre
  const nx = r.x / r.length(), nz = r.z / r.length();
  const tx = -nz, tz = nx;
  const aR = (s.st._ax || 0) * nx + (s.st._az || 0) * nz;
  const aT = (s.st._ax || 0) * tx + (s.st._az || 0) * tz;
  let gx = 0, gz = 0;
  for (const id of s.ORDER) {
    const dx = s.st.pos.x - s.BP[id].x, dz = s.st.pos.z - s.BP[id].z;
    const d2 = dx * dx + dz * dz, d = Math.sqrt(d2);
    const a = -s.BODIES[id].mu / (d2 * d);
    gx += a * dx; gz += a * dz;
  }
  const el = s.orbElems(r, v, s.BODIES[s.st.primaryId].mu);
  const rp = el.bound ? ((el.rp - s.BODIES[s.st.primaryId].r) / 1e3).toFixed(0) : '—';
  const ra = el.bound ? ((el.ra - s.BODIES[s.st.primaryId].r) / 1e3).toFixed(0) : 'esc';
  const hit = s.getTrajHit && s.getTrajHit();
  const minR = s.getTrajMinRef ? s.getTrajMinRef() : NaN;
  let pmStr = '—';
  if (process.env.PMISS && s.predictCoast && s.st.targetId) {
    const pm = s.predictCoast(s.st.targetId, 0, 0);
    pmStr = `d=${(pm.d / 1e3).toFixed(0)}km@${pm.t.toFixed(0)} hit=${pm.hit || '—'} pb=${isFinite(s.st._probeBest) ? (s.st._probeBest / 1e3).toFixed(0) + 'km' : '—'} pn=${s.st._probeN || 0}`;
    if (process.env.DBGPROBE && s.st._probeDbg) {
      const P = s.st._probeDbg;
      const mb = s.BODIES.moon;
      const man = mb.ang0 + mb.omega * (P.t + P.pm.t);
      const mx2 = Math.cos(man) * mb.a, mz2 = Math.sin(man) * mb.a;
      pmStr += ` | dbg ra=${(P.ra / 1e3).toFixed(0)} miss=${(P.pm.d / 1e3).toFixed(0)}@+${(P.pm.t / 3600).toFixed(0)}h missVec=(${(P.pm.mx / 1e3).toFixed(0)},${(P.pm.mz / 1e3).toFixed(0)})`;
    }
    if (process.env.PSCAN && s.st.phase === 'tWait' && !globalThis._scanned) {
      globalThis._scanned = true;
      const eb = s.BODIES.earth, mb2 = s.BODIES.moon;
      const el0 = s.orbElems(r, v, eb.mu);
      const nn = el0.n;
      let rows = [];
      for (let dt = 0; dt < 5700; dt += 200) {
        const c = Math.cos(nn * dt), sn = Math.sin(nn * dt);
        const rxx = r.x * c - r.z * sn, rzz = r.x * sn + r.z * c;
        const vxx = v.x * c - v.z * sn, vzz = v.x * sn + v.z * c;
        const ean = eb.ang0 + eb.omega * (s.st.clock + dt);
        const ex = Math.cos(ean) * eb.a, ez = Math.sin(ean) * eb.a;
        const evx = -Math.sin(ean) * eb.a * eb.omega, evz = Math.cos(ean) * eb.a * eb.omega;
        const vm2 = Math.hypot(vxx, vzz) || 1;
        for (const dv of [2700, 3000, 3200, 3500]) {
          const pk = s.predictFrom(ex + rxx, ez + rzz,
            evx + vxx + dv * vxx / vm2, evz + vzz + dv * vzz / vm2,
            s.st.clock + dt, 'moon');
          rows.push(`dt=${dt} dv=${dv}→${(pk.d / 1e3).toFixed(0)}km@${(pk.t / 86400).toFixed(1)}d${pk.hit ? '*' + pk.hit : ''}`);
        }
      }
      console.log('   [scan]\n      ' + rows.join('\n      '));
    }
    if (process.env.PKICK) {
      const vm = v.length() || 1;
      const scan = [2000, 3000, 3400, 3800, 4500].map(dv => {
        const pk = s.predictFrom(s.st.pos.x, s.st.pos.z,
          s.st.vel.x + dv * v.x / vm, s.st.vel.z + dv * v.z / vm,
          s.st.clock, s.st.targetId);
        return `${dv}:d${(pk.d / 1e3).toFixed(0)}@t${(pk.t / 86400).toFixed(1)}d r${(pk.rMax / 1e3).toFixed(0)}${pk.hit ? '*' + pk.hit : ''}`;
      });
      pmStr += ` | ${scan.join(' ')}`;
      if (process.env.PTRAIL && !globalThis._trailed) {
        globalThis._trailed = true;
        // apoastro analítico do mesmo estado chutado (referência exata)
        const elK = s.orbElems(new V3(r.x, 0, r.z),
          new V3(v.x + 3200 * v.x / vm, 0, v.z + 3200 * v.z / vm), s.BODIES.earth.mu);
        console.log(`   [oscul] kick+3200 → el.ra=${elK.bound ? (elK.ra / 1e3).toFixed(0) + 'km' : 'esc'} e=${elK.e.toFixed(3)}`);
        const trail = [];
        const pk = s.predictFrom(s.st.pos.x, s.st.pos.z,
          s.st.vel.x + 3200 * v.x / vm, s.st.vel.z + 3200 * v.z / vm,
          s.st.clock, 'moon', trail);
        console.log(`   [trail] kick+3200 miss=${(pk.d / 1e3).toFixed(0)}km t=${pk.t.toFixed(0)}s rMax=${(pk.rMax / 1e3).toFixed(0)}km`);
        for (const [tt, rP, d, ang] of trail) {
          const mb = s.BODIES.moon;
          const man = mb.ang0 + mb.omega * (s.st.clock + tt);
          const mx = Math.cos(man) * mb.a, mz = Math.sin(man) * mb.a;
          const mang = Math.atan2(mz - s.BP.earth.z, mx - s.BP.earth.x);
          console.log(`      t+${(tt / 3600).toFixed(1)}h rP=${(rP / 1e3).toFixed(0)}km sep=${(d / 1e3).toFixed(0)}km angShip=${(ang * 57.3).toFixed(0)}° angMoon=${(mang * 57.3).toFixed(0)}°`);
        }
      }
    }
  }
  if (process.env.CAPHOOK && s.st.phase === 'capture' && s.st.capId) {
    const cb = s.BODIES[s.st.capId];
    const { r: cr2, v: cv2 } = s.relTo(s.st.capId);
    const vrm2 = cv2.length(), rrm2 = cr2.length();
    const en2 = vrm2 * vrm2 / 2 - cb.mu / rrm2;
    const el2 = s.orbElems(cr2, cv2, cb.mu);
    const vc = Math.sqrt(cb.mu / rrm2);
    console.log(`   [cap] capId=${s.st.capId} prim=${s.st.primaryId} en=${en2.toExponential(2)} bound=${el2.bound} el.ra=${el2.bound ? (el2.ra / 1e3).toFixed(0) : '—'} soi75=${(cb.soi * 0.75 / 1e3).toFixed(0)} vrm=${vrm2.toFixed(0)} vc=${vc.toFixed(0)} rrm=${(rrm2 / 1e3).toFixed(0)} rp=${el2.bound ? (el2.rp / 1e3).toFixed(0) : '—'} rdotv=${el2.rDotV.toFixed(1)} thr=${s.st.thrCmd} fuel=${s.st.fuel.toFixed(0)} ap=${s.st.ap} plan=${s.st.plan ? s.st.plan.type : '—'} warp=${s.st.warp}`);
  }
  let cd = '';
  if (s.st._cruiseDv) {
    const c = s.st._cruiseDv;
    // componentes do dv no referencial terrestre: pro-radial e pró-grade
    const dvxR = c.dvx, dvzR = c.dvz;
    cd = ` | cdv=(${(dvxR).toFixed(0)},${(dvzR).toFixed(0)}) sc=${c.sc.toFixed(2)} det=${c.det.toExponential(1)}`;
  }
  console.log(`   [hook] t=${s.st.clock.toFixed(0)} ph=${s.st.phase} alt=${((r.length() - s.BODIES[s.st.primaryId].r) / 1e3).toFixed(0)}km e=${el.e.toFixed(4)} rp=${rp} ra=${ra} vRel=${v.length().toFixed(0)} thr=${s.st.thrCmd} drag=${(s.st._drag || 0).toExponential(1)} hit=${hit ? hit.id + '@' + hit.t.toFixed(0) : 'null'} minRef=${isFinite(minR) ? ((minR - s.BODIES[s.st.primaryId].r) / 1e3).toFixed(0) + 'km' : '—'} pm=${pmStr}${cd}`);
};

const warpIdx = +(process.argv[2] ?? 10);
els['warps'].children[warpIdx].click();

const WARPLBL = [1, 10, 50, 100, 200, 500, 1000, 10000, 50000, 100000, 500000];
let now = 0, lastPhase = '', lastBody = '', frames = 0;
const MAX_FRAMES = 300000;
let result = 'TIMEOUT';

console.log(`warp: ×${WARPLBL[warpIdx]}\nfase | corpo | MET(d) | evento`);
const $t = id => documentStub.getElementById(id).textContent;
const DBG = process.env.DBG === '1';
while (frames++ < MAX_FRAMES) {
  rafCb(now); now += 100;   // 100 ms reais por frame
  if (DBG && frames < 3000) {
    const s = globalThis.SIM;
    console.log(`f${frames} ${$t('phase')} alt=${$t('t-alt')} apo=${$t('t-apo')} peri=${$t('t-peri')} spd=${$t('t-spd')} eng=${$t('t-eng')} met=${$t('met')}` +
      (s ? ` | v=${s.st.vel.length().toFixed(0)} thr=${s.st.thrCmd} warp=${s.st.warp} clock=${s.st.clock.toFixed(0)} hit=${JSON.stringify(s.getTrajHit && s.getTrajHit())}` : ''));
  }
  const ph = $t('phase'), bd = $t('t-body');
  if (frames % 50 === 0) console.log(`   ... f${frames} ${ph} | ${bd} | ${$t('met')} | apo=${$t('t-apo')} peri=${$t('t-peri')}`);
  if (ph !== lastPhase || bd !== lastBody) {
    console.log(`${ph} | ${bd} | ${$t('met')}`);
    lastPhase = ph; lastBody = bd;
  }
  if ($t('ov-title')) {
    result = 'FALHOU: ' + $t('ov-msg');
    const s = globalThis.SIM;
    if (s) {
      console.log(`    [fail] prim=${s.st.primaryId} pos=(${s.st.pos.x.toExponential(3)},${s.st.pos.z.toExponential(3)}) vel=(${s.st.vel.x.toFixed(0)},${s.st.vel.z.toFixed(0)})`);
      for (const id of ['earth', 'moon', 'sun']) {
        const d = s.st.pos.distanceTo(s.BP[id]) - s.BODIES[id].r;
        console.log(`    [fail] alt vs ${id}: ${(d / 1e3).toFixed(1)} km`);
      }
    }
    break;
  }
  const sOk = globalThis.SIM;
  if (sOk && sOk.st.primaryId === DEST && sOk.st.phase === 'orbit') { result = `OK — em órbita de ${DEST}`; break; }
}
console.log('\ntoasts:');
for (const t of toasts) console.log('  •', t);
console.log(`\n${result} — ${frames} frames, MET ${$t('met')}, alt ${$t('t-alt')}, dist. alvo ${$t('t-dtgt')}`);
