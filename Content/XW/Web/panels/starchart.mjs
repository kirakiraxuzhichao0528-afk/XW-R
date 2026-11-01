// 三维星位图（L9c 界面统一更新 U7）：照样张 RawAssets/UIProto/starchart.html（草稿 L9a-星位图三维.md，用户 10-29 定：放射为默认、近似平面只能微转、左列文字星表、星云跟时代、停稳后慢闪 8 帧、星河分色 + 八芒大星）。
// 这一版只接了默认的放射排法（甲天球、丙自由没接）；镜头自己写（拖动平移、微转），辉光用 UnrealBloomPass（阈值 0.82，只有星芯过线）、连线用 LineSegments2（同星座实线、跨星座虚线、第一颗星放射线）；
// 星云在场景里画一张全屏底（FBM 噪声，远古淡、古典浓）。没有 WebGL2 时不开辉光（附加库在 vendor/addons，r180，2026-11-01 用户同意下载）。
// 数据：本局话题 stars（XWWebTopicsStars.cpp），页开着才给。准一颗 action('stars.pick', 星 Id)，定志向 action('stars.dir', '星河下标 星座 Id')。
// 游戏打开它：__xw.open('stars')（顶栏研究、「研究空了」、主界面小格星位图都走这里）。
import * as THREE from '../vendor/three.module.js';
import { EffectComposer } from '../vendor/addons/postprocessing/EffectComposer.js';
import { RenderPass } from '../vendor/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from '../vendor/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from '../vendor/addons/postprocessing/OutputPass.js';
import { LineSegments2 } from '../vendor/addons/lines/LineSegments2.js';
import { LineSegmentsGeometry } from '../vendor/addons/lines/LineSegmentsGeometry.js';
import { LineMaterial } from '../vendor/addons/lines/LineMaterial.js';
import { t, needText, subscribe, action, ico, onOpen, reportRects } from '../xw.mjs';

const GALS = ['T', 'C', 'E'];
const GHEX = { T: '#7cc8ff', C: '#f3c35c', E: '#ff5470', F: '#fff1d6' };
const FILTERS = ['all', 'offer', 'avail', 'lit', 'lock'];
const KEYS = ['Web.Memo.Close', 'Common.ListSep', ...['Title', 'En', 'Overview', 'Researching', 'NoRes', 'Offers', 'Dir', 'DirNone', 'Out', 'Unlocks', 'Effects', 'Cost', 'CostLine', 'Progress', 'Turns',
  'Boost', 'BoostDone', 'Spread', 'Pre', 'Post', 'Research', 'Reset', 'Layer', 'First', 'LitCount', 'Ancient', 'Classical', 'Missing',
  ...FILTERS.map(f => 'Filter.' + f), ...GALS.map(g => 'Gal.' + g), ...GALS.map(g => 'GalEn.' + g)].map(k => 'Web.Stars.' + k)];
const esc = s => String(s ?? '').replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
const hash = str => { let h = 2166136261; for (const ch of str) { h ^= ch.charCodeAt(0); h = Math.imul(h, 16777619); } return (h >>> 0) / 4294967296; };
const jit = (id, k) => hash(id + k) * 2 - 1;
const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
// look（话题）：0 已点亮 · 1 在研 · 2 这一手 · 3 能研 · 4 锁着 → 着色器的 state：4 已点亮 · 3 在研 · 2 这一手 · 1 能研 · 0 锁着
const stateOf = s => 4 - s.look;
const FKEY = { lit: 0, res: 1, offer: 2, avail: 3, lock: 4 };

export function mountStarChart(root) {
  const page = document.createElement('section');
  page.className = 'stars-page';
  page.hidden = true;
  page.setAttribute('data-hit', '');
  page.innerHTML = `<header class="phead glass"><button class="back" aria-label="">${ico('hand')}</button><span class="hico">${ico('crystal')}</span><span><h1></h1><span class="en"></span></span><span class="ghost">ASTROLABE</span><span class="grow"></span><button class="btn reset"></button></header>
    <nav class="slist glass cut-br"><div class="filt"></div><div class="rows"></div></nav>
    <div class="view"><canvas></canvas><div class="labels"></div></div>
    <aside class="side"><div class="glass cut-br detail"></div><div class="glass cut-br offers"></div></aside>`;
  root.appendChild(page);
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  const $ = q => page.querySelector(q);
  const view = $('.view'), canvas = $('canvas'), LB = $('.labels');

  let data = { valid: false }, stars = [], idx = {}, posts = [], edges = [], sel = -1, hover = -1, filt = 'all', unsub = [], gl = null, sig = '';

  // ---------- 排法（乙 放射 · 微转摊平）：第一颗星在正中，星座绕一圈往外长，越外越晚 ----------
  function layout() {
    const cons = data.cons || [];
    const ring = [...cons.filter(c => c.g === 'T'), ...cons.filter(c => c.g === 'E').reverse(), ...cons.filter(c => c.g === 'C')].map(c => c.id);
    const n = Math.max(1, ring.length), step = Math.PI * 2 / n, R0 = 10;
    const P = new Float32Array(stars.length * 3), tips = {};
    stars.forEach((s, i) => { if (s.g === 'F') P.set([0, 0, 0], i * 3); });
    ring.forEach((cid, k) => {
      const a = Math.PI / 2 - (k - (n - 1) / 2) * step;
      const dx = Math.cos(a), dy = Math.sin(a), tx = -Math.sin(a), ty = Math.cos(a);
      const layers = {}; stars.forEach(s => { if (s.c === cid) (layers[s.l] ||= []).push(s); });
      let maxL = 0;
      for (const [L, arr] of Object.entries(layers)) arr.forEach((s, q) => {
        maxL = Math.max(maxL, +L);
        const r = R0 + L * 9.6, off = (q - (arr.length - 1) / 2) * 6 + jit(s.id, 'x') * 1.4;
        P.set([dx * r + tx * off, dy * r + ty * off, jit(s.id, 'y') * 3], idx[s.id] * 3);
      });
      const rt = R0 + maxL * 9.6 + 7;
      tips[cid] = [dx * rt, dy * rt - 1, 0];
    });
    return { P, tips };
  }

  // ---------- three ----------
  function initGL() {
    const renderer = new THREE.WebGLRenderer({ canvas, antialias: false, powerPreference: 'high-performance' });
    renderer.toneMapping = THREE.ACESFilmicToneMapping;
    const DPR = Math.min(devicePixelRatio || 1, 2);
    renderer.setPixelRatio(DPR);
    const scene = new THREE.Scene();
    const camera = new THREE.PerspectiveCamera(50, 1, .5, 4000);
    const U = { uScale: { value: 1 }, uDpr: { value: DPR }, uTime: { value: 0 }, uSelAny: { value: 0 } };
    const mat = new THREE.ShaderMaterial({
      uniforms: U, transparent: true, depthWrite: false, blending: THREE.AdditiveBlending,
      vertexShader: `
attribute vec3 aCol; attribute float aSize, aState, aMajor, aProg, aHi, aPhase;
uniform float uScale, uDpr, uTime;
varying vec3 vCol; varying float vState, vMajor, vProg, vHi, vTw;
void main(){
  vec4 mv = modelViewMatrix * vec4(position, 1.);
  gl_Position = projectionMatrix * mv;
  float s = aSize * uScale / -mv.z;
  float minPx = (aState > 3.5 ? 15. : aState > 1.5 ? 14. : 8.) * uDpr;
  s = max(s, minPx) * (aHi > 1.5 ? 1.3 : 1.);
  gl_PointSize = min(s, 150. * uDpr);
  vCol = aCol; vState = aState; vMajor = aMajor; vProg = aProg; vHi = aHi;
  vTw = .5 + .5 * sin(uTime * 2.4 + aPhase * 6.2832);
}`,
      fragmentShader: `
uniform float uSelAny;
varying vec3 vCol; varying float vState, vMajor, vProg, vHi, vTw;
float ring(float r, float r0, float w){ float d = (r - r0) / w; return exp(-d*d); }
void main(){
  vec2 p = gl_PointCoord * 2. - 1.; p.y = -p.y; float r = length(p); if (r > 1.) discard;
  float lit = step(3.5, vState), res = step(2.5, vState) * (1. - lit), off = step(1.5, vState) * step(vState, 2.5), avail = step(.5, vState) * step(vState, 1.5), lock = step(vState, .5);
  float core = exp(-r*r*55.), halo = exp(-r*r*7.);
  float sx = exp(-abs(p.x)*24.)*exp(-abs(p.y)*2.7), sy = exp(-abs(p.y)*24.)*exp(-abs(p.x)*2.7);
  vec2 q = vec2(p.x + p.y, p.y - p.x) * .7071;
  float sd = (exp(-abs(q.x)*26.)*exp(-abs(q.y)*4.6) + exp(-abs(q.y)*26.)*exp(-abs(q.x)*4.6)) * vMajor;
  vec3 white = vec3(1., .96, .9), gold = vec3(1., .7, .22);
  float I = lit*1. + res*.8 + off*.62 + avail*.38 + lock*.2;
  vec3 c = vCol * halo * (.65*I) + mix(vCol, white, .7) * core * (3.*I) + mix(vCol, white, .45) * (sx + sy + .7*sd) * (lit*1.15 + res*.7 + off*.4 + avail*.1);
  c += gold * ring(r, .6, .055) * off * (.35 + 1.1*vTw);
  float ang = fract(atan(p.x, p.y) / 6.2831853 + 1.);
  c += gold * ring(r, .64, .045) * res * (step(ang, vProg) * 1.5 + .22);
  c += vCol * ring(r, .5, .04) * avail * .55;
  c += white * ring(r, .82, .03) * step(1.5, vHi) * 1.3;
  float dim = uSelAny > .5 ? (vHi > .5 ? 1.15 : .38) : 1.;
  c *= dim * smoothstep(1., .82, r);
  gl_FragColor = vec4(c, 1.);
}`
    });
    const geo = new THREE.BufferGeometry();
    const points = new THREE.Points(geo, mat); points.frustumCulled = false; scene.add(points);
    // 连线：同星座实线、跨星座虚线、第一颗星往外的放射线（线宽按像素）
    const lm = o => new LineMaterial({ vertexColors: true, transparent: true, depthWrite: false, blending: THREE.AdditiveBlending, ...o });
    const lines = {};
    for (const [k, o] of [['in', { linewidth: 1.5 }], ['cross', { linewidth: 1.1, dashed: true, dashSize: 1.2, gapSize: 1.1 }], ['root', { linewidth: 1.2 }]]) {
      const ln = new LineSegments2(new LineSegmentsGeometry(), lm(o)); ln.frustumCulled = false; ln.visible = false; scene.add(ln); lines[k] = ln;
    }
    // 星云底：一张全屏的面，FBM 噪声叠三片星河的颜色（秘仪在上、贤者在左、王冠在右），uEra 0 远古淡、1 古典浓；亮度压在辉光阈值以下
    const bgU = { uEra: { value: 0 }, uAspect: { value: 1 } };
    const bg = new THREE.Mesh(new THREE.PlaneGeometry(2, 2), new THREE.ShaderMaterial({
      uniforms: bgU, depthTest: false, depthWrite: false,
      vertexShader: `varying vec2 vUv; void main(){ vUv = position.xy; gl_Position = vec4(position.xy, .999, 1.); }`,
      fragmentShader: `
uniform float uEra, uAspect; varying vec2 vUv;
float h(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float n(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.-2.*f); return mix(mix(h(i), h(i+vec2(1,0)), f.x), mix(h(i+vec2(0,1)), h(i+vec2(1,1)), f.x), f.y); }
float fbm(vec2 p){ float v = 0., a = .5; for (int i = 0; i < 5; i++){ v += a * n(p); p = p * 2.03 + 17.1; a *= .5; } return v; }
void main(){
  vec2 p = vec2(vUv.x * uAspect, vUv.y);
  float f = fbm(p * 1.6 + fbm(p * 2.2) * 1.3);
  float k = mix(.55, 1., uEra);
  vec3 c = vec3(.012, .008, .02);
  c += vec3(.16, .3, .55) * smoothstep(1.4, 0., length(p - vec2(-.75 * uAspect, -.05))) * f * k;
  c += vec3(.55, .38, .12) * smoothstep(1.4, 0., length(p - vec2(.75 * uAspect, -.05))) * f * k;
  c += vec3(.55, .1, .2) * smoothstep(1.3, 0., length(p - vec2(0., .7))) * f * k;
  c += vec3(.12, .2, .14) * smoothstep(.9, 0., length(p - vec2(.3 * uAspect, -.8))) * pow(f, 2.) * uEra;
  gl_FragColor = vec4(min(c * .2, vec3(.1)), 1.);
}`
    }));
    bg.frustumCulled = false; bg.renderOrder = -1; scene.add(bg);
    // 辉光：WebGL2 才开（多重采样、半精度渲染目标）
    let composer = null, bloom = null;
    if (renderer.capabilities.isWebGL2) {
      composer = new EffectComposer(renderer, new THREE.WebGLRenderTarget(4, 4, { type: THREE.HalfFloatType, samples: 4 }));
      composer.addPass(new RenderPass(scene, camera));
      bloom = new UnrealBloomPass(new THREE.Vector2(256, 256), .85, .45, .82);
      composer.addPass(bloom);
      composer.addPass(new OutputPass());
    }
    return { renderer, scene, camera, U, geo, lines, bgU, composer, bloom, cam: { tx: 0, ty: 0, dist: 150, yaw: 0, pitch: 0 }, fly: null, P: null, tips: {} };
  }

  // ---------- 数据 → 星与线 ----------
  function rebuild() {
    stars = data.stars || [];
    idx = {}; stars.forEach((s, i) => idx[s.id] = i);
    posts = stars.map(() => []); edges = [];
    stars.forEach((s, i) => (s.pre || []).forEach(p => { const a = idx[p]; if (a == null) return; posts[a].push(i); edges.push({ a, b: i, kind: stars[a].g === 'F' ? 'root' : stars[a].c === s.c ? 'in' : 'cross' }); }));
    if (!gl) gl = initGL();
    const L = layout(); gl.P = L.P; gl.tips = L.tips;
    const N = stars.length;
    const set = (name, k, fill) => { const arr = new Float32Array(N * k); stars.forEach((s, i) => fill(arr, s, i)); gl.geo.setAttribute(name, new THREE.BufferAttribute(arr, k)); };
    gl.geo.setAttribute('position', new THREE.BufferAttribute(L.P, 3));
    const col = new THREE.Color(), grey = new THREE.Color('#8a8490');
    set('aCol', 3, (a, s, i) => { col.set(GHEX[s.g] || GHEX.F); if (s.look === 4) col.lerp(grey, .55); a.set([col.r, col.g, col.b], i * 3); });
    set('aSize', 1, (a, s, i) => { a[i] = s.g === 'F' ? 9 : s.major ? 6.5 : 4.6; });
    set('aState', 1, (a, s, i) => { a[i] = stateOf(s); });
    set('aMajor', 1, (a, s, i) => { a[i] = s.g === 'F' || s.major ? 1 : 0; });
    set('aProg', 1, (a, s, i) => { a[i] = s.cost > 0 ? Math.min(1, s.inv / s.cost) : 0; });
    set('aPhase', 1, (a, s, i) => { a[i] = hash(s.id + 'p'); });
    set('aHi', 1, () => {});
    for (const [k, ln] of Object.entries(gl.lines)) {
      const list = edges.filter(e => e.kind === k), pos = new Float32Array(list.length * 6);
      list.forEach((e, j) => { pos.set(L.P.subarray(e.a * 3, e.a * 3 + 3), j * 6); pos.set(L.P.subarray(e.b * 3, e.b * 3 + 3), j * 6 + 3); });
      ln.geometry.dispose(); ln.geometry = new LineSegmentsGeometry();
      ln.visible = list.length > 0;
      if (list.length) { ln.geometry.setPositions(pos); ln.geometry.setColors(new Float32Array(list.length * 6)); ln.computeLineDistances(); }
    }
    buildLabels();
    highlight();
  }

  // 选中：前置一路追到已点亮的为止（金），点亮后通往的（白）；别的压暗
  function related() {
    const anc = new Set(), post = new Set();
    if (sel < 0) return { anc, post };
    const walk = i => (stars[i].pre || []).forEach(p => { const a = idx[p]; if (a == null || anc.has(a)) return; anc.add(a); if (stars[a].look !== 0) walk(a); });
    walk(sel); posts[sel].forEach(b => post.add(b));
    return { anc, post };
  }
  function highlight() {
    if (!gl) return;
    const { anc, post } = related();
    const hi = gl.geo.attributes.aHi.array;
    stars.forEach((s, i) => { hi[i] = i === sel || i === hover ? 2 : sel >= 0 && (anc.has(i) || post.has(i)) ? 1 : 0; });
    gl.geo.attributes.aHi.needsUpdate = true;
    gl.U.uSelAny.value = sel >= 0 ? 1 : 0;
    const tc = new THREE.Color(), gold = new THREE.Color('#ffb53a'), white = new THREE.Color('#fff6e6');
    const cols = Object.fromEntries(Object.keys(gl.lines).map(k => [k, []]));
    edges.forEach(e => {
      const c = cols[e.kind];
      const A = stars[e.a], B = stars[e.b];
      const ca = new THREE.Color(GHEX[A.g]), cb = new THREE.Color(GHEX[B.g]);
      let k = A.look === 0 && B.look === 0 ? .55 : A.look === 0 ? .3 : .1;
      let a1 = ca, b1 = cb;
      if (sel >= 0) {
        if (anc.has(e.a) && (e.b === sel || anc.has(e.b))) { a1 = b1 = gold; k = .95; }   // 通往选中这颗的前置链
        else if (e.a === sel && post.has(e.b)) { a1 = b1 = white; k = .6; }               // 点亮后通往的
        else k *= .3;
      }
      tc.copy(a1).multiplyScalar(k); c.push(tc.r, tc.g, tc.b);
      tc.copy(b1).multiplyScalar(k); c.push(tc.r, tc.g, tc.b);
    });
    for (const [k, ln] of Object.entries(gl.lines)) if (cols[k].length) ln.geometry.setColors(new Float32Array(cols[k]));
    kick();
  }

  // ---------- 镜头：拖动平移、滚轮缩放、右键 / Shift 拖动微转（±12°）；选中时飞过去 ----------
  function applyCam() {
    const c = gl.cam, cp = Math.cos(c.pitch);
    gl.camera.position.set(c.tx + Math.sin(c.yaw) * cp * c.dist, c.ty + Math.sin(c.pitch) * c.dist, Math.cos(c.yaw) * cp * c.dist);
    gl.camera.lookAt(c.tx, c.ty, 0);
  }
  function home() { const c = gl.cam; flyTo({ tx: 0, ty: 0, dist: reachDist(), yaw: 0, pitch: 0 }); void c; }
  function reachDist() { let m = 40; for (let i = 0; i < stars.length; i++) m = Math.max(m, Math.hypot(gl.P[i * 3], gl.P[i * 3 + 1])); return m * 2.3; }
  function flyTo(to) { gl.fly = { t: 0, from: { ...gl.cam }, to: { ...gl.cam, ...to } }; kick(); }
  function flyToStar(i) { flyTo({ tx: gl.P[i * 3], ty: gl.P[i * 3 + 1], dist: Math.min(gl.cam.dist, 90) }); }

  // ---------- 文字（叠在画布上，按优先级贪心避让） ----------
  let labels = [], consLabels = [];
  function buildLabels() {
    LB.innerHTML = '';
    labels = stars.map(s => { const el = document.createElement('span'); el.className = 'lb'; el.textContent = s.n; LB.appendChild(el); return { el, w: 0, h: 0 }; });
    consLabels = (data.cons || []).map(c => { const el = document.createElement('span'); el.className = 'lb lc'; el.style.color = GHEX[c.g]; el.textContent = c.n; LB.appendChild(el); return { el, id: c.id, w: 0, h: 0 }; });
  }
  const prio = i => i === sel ? 9 : i === hover ? 8 : [5, 6, 7, 3, 1][stars[i].look];
  function placeLabels() {
    const W = view.clientWidth, H = view.clientHeight, v = new THREE.Vector3(), boxes = [];
    const fits = (x, y, w, h) => !boxes.some(b => x < b[2] && x + w > b[0] && y < b[3] && y + h > b[1]);
    const order = stars.map((_, i) => i).sort((a, b) => prio(b) - prio(a));
    for (const i of order) {
      const L = labels[i];
      v.set(gl.P[i * 3], gl.P[i * 3 + 1], gl.P[i * 3 + 2]).project(gl.camera);
      const x = (v.x * .5 + .5) * W, y = (-v.y * .5 + .5) * H;
      if (!L.w) { const r = L.el.getBoundingClientRect(); L.w = r.width || 40; L.h = r.height || 14; }
      const show = stars[i].look !== 4 || i === sel || i === hover || gl.cam.dist < 110;
      let px = x + 10, py = y - L.h / 2;
      if (show && !fits(px, py, L.w, L.h)) px = x - 10 - L.w;
      if (show && fits(px, py, L.w, L.h) && x > -50 && x < W + 50 && y > -20 && y < H + 20) { boxes.push([px, py, px + L.w, py + L.h]); L.el.style.transform = `translate3d(${px | 0}px,${py | 0}px,0)`; L.el.classList.add('on'); L.el.classList.toggle('dim', sel >= 0 && prio(i) < 8 && !related().anc.has(i) && !posts[sel]?.includes(i)); }
      else L.el.classList.remove('on');
    }
    for (const L of consLabels) {
      const tp = gl.tips[L.id]; if (!tp) continue;
      v.set(tp[0], tp[1], tp[2]).project(gl.camera);
      if (!L.w) { const r = L.el.getBoundingClientRect(); L.w = r.width || 50; }
      L.el.style.transform = `translate3d(${((v.x * .5 + .5) * W - L.w / 2) | 0}px,${((-v.y * .5 + .5) * H) | 0}px,0)`; L.el.classList.add('on');
    }
  }

  // ---------- 只在有东西动的时候画；停稳后这一手慢闪每秒 8 帧 ----------
  let running = false, last = 0, idleTimer = 0;
  function resize() {
    if (!gl) return;
    const W = view.clientWidth, H = view.clientHeight;
    gl.renderer.setSize(W, H, false); gl.camera.aspect = W / Math.max(1, H); gl.camera.updateProjectionMatrix();
    gl.U.uScale.value = H * 1.1;
    gl.bgU.uAspect.value = W / Math.max(1, H);
    const dpr = gl.renderer.getPixelRatio();
    for (const ln of Object.values(gl.lines)) ln.material.resolution.set(W * dpr, H * dpr);
    if (gl.composer) { gl.composer.setPixelRatio(dpr); gl.composer.setSize(W, H); gl.bloom.resolution.set(W / 2, H / 2); }
  }
  function draw() { applyCam(); if (gl.composer) gl.composer.render(); else gl.renderer.render(gl.scene, gl.camera); placeLabels(); }
  function kick() { if (!gl || page.hidden) return; clearTimeout(idleTimer); if (running) return; running = true; last = performance.now(); requestAnimationFrame(tick); }
  function tick(now) {
    if (page.hidden) { running = false; return; }
    const dt = Math.min(.05, (now - last) / 1000); last = now;
    gl.U.uTime.value += dt;
    let moving = false;
    if (gl.fly) { const f = gl.fly; f.t = Math.min(1, f.t + dt / (reduce ? .01 : .9)); const e = f.t < .5 ? 4 * f.t ** 3 : 1 - Math.pow(-2 * f.t + 2, 3) / 2; for (const k of ['tx', 'ty', 'dist', 'yaw', 'pitch']) gl.cam[k] = f.from[k] + (f.to[k] - f.from[k]) * e; if (f.t >= 1) gl.fly = null; moving = true; }
    draw();
    if (moving || dragging) { requestAnimationFrame(tick); return; }
    running = false; idle();
  }
  function idle() {
    clearTimeout(idleTimer);
    if (reduce || page.hidden || !stars.some(s => s.look === 2)) return;
    idleTimer = setTimeout(() => { if (running || page.hidden) return; gl.U.uTime.value += 1 / 8; draw(); idle(); }, 125);
  }

  let dragging = false, drag = null;
  function pickAt(x, y) {
    const v = new THREE.Vector3(), W = view.clientWidth, H = view.clientHeight; let best = -1, bd = 18 * 18;
    for (let i = 0; i < stars.length; i++) { v.set(gl.P[i * 3], gl.P[i * 3 + 1], gl.P[i * 3 + 2]).project(gl.camera); const dx = (v.x * .5 + .5) * W - x, dy = (-v.y * .5 + .5) * H - y, d = dx * dx + dy * dy; if (d < bd) { bd = d; best = i; } }
    return best;
  }
  canvas.addEventListener('contextmenu', e => e.preventDefault());
  canvas.addEventListener('pointerdown', e => { canvas.setPointerCapture(e.pointerId); drag = { x: e.clientX, y: e.clientY, x0: e.clientX, y0: e.clientY, tilt: e.button === 2 || e.shiftKey }; dragging = true; gl.fly = null; kick(); });
  canvas.addEventListener('pointermove', e => {
    const r = canvas.getBoundingClientRect();
    if (drag) {
      const dx = e.clientX - drag.x, dy = e.clientY - drag.y; drag.x = e.clientX; drag.y = e.clientY;
      const c = gl.cam, lim = 12 * Math.PI / 180;
      if (drag.tilt) { c.yaw = Math.max(-lim, Math.min(lim, c.yaw - dx * .004)); c.pitch = Math.max(-lim, Math.min(lim, c.pitch + dy * .004)); }
      else { const k = c.dist / view.clientHeight * .9; c.tx -= dx * k; c.ty += dy * k; }
      return;
    }
    const h = pickAt(e.clientX - r.left, e.clientY - r.top);
    if (h !== hover) { hover = h; canvas.style.cursor = h >= 0 ? 'pointer' : 'grab'; highlight(); }
  });
  canvas.addEventListener('pointerup', e => {
    const moved = drag && Math.hypot(e.clientX - drag.x0, e.clientY - drag.y0) > 4;
    drag = null; dragging = false;
    if (!moved) { const r = canvas.getBoundingClientRect(); select(pickAt(e.clientX - r.left, e.clientY - r.top), true); }
    kick();
  });
  canvas.addEventListener('wheel', e => { e.preventDefault(); gl.fly = null; gl.cam.dist = Math.max(30, Math.min(600, gl.cam.dist * Math.exp(e.deltaY * .0012))); kick(); }, { passive: false });

  // ---------- 左列星表、右侧详情与献策 ----------
  const passFilter = s => filt === 'all' || FKEY[filt] === s.look || (filt === 'offer' && s.look === 1);
  function listHtml() {
    const cons = data.cons || [];
    let h = '';
    const first = stars.find(s => s.g === 'F');
    if (first && passFilter(first)) h += row(first);
    for (const g of GALS) {
      const inG = cons.filter(c => c.g === g);
      let body = '';
      for (const c of inG) {
        const list = stars.filter(s => s.c === c.id).sort((a, b) => a.l - b.l);
        const shown = list.filter(passFilter);
        if (!shown.length) continue;
        body += `<div class="cn"><b>${esc(c.n)}</b><small>${esc(t('Web.Stars.LitCount', { Lit: list.filter(s => s.look === 0).length, All: list.length }))}</small></div>${shown.map(row).join('')}`;
      }
      if (body) h += `<div class="gn" style="--c:${GHEX[g]}">${esc(t('Web.Stars.Gal.' + g))}<small>${esc(t('Web.Stars.GalEn.' + g))}</small></div>${body}`;
    }
    return h;
  }
  function row(s) {
    const i = idx[s.id];
    const right = s.look === 0 ? s.state : s.look === 1 ? `${s.state} · ${s.turns}` : s.look === 2 || s.look === 3 ? `${s.state} · ${s.cost}` : t('Web.Stars.Layer', { Layer: s.l });
    return `<button class="sr ${i === sel ? 'cur' : ''} l${s.look}" data-i="${i}" style="--c:${GHEX[s.g]}"><i class="dm"></i><span>${esc(s.n)}</span><small>${esc(right)}</small></button>`;
  }
  function detailHtml() {
    if (sel < 0) {
      const lit = stars.filter(s => s.look === 0).length;
      return `<div class="sec"><b>${esc(t('Web.Stars.Overview', { Lit: lit, All: stars.length }))}</b></div>` + GALS.map(g => { const G = (data.gal || {})[g] || {}; const r = idx[G.res]; return `<p class="ln" style="--c:${GHEX[g]}"><b class="gc">${esc(t('Web.Stars.Gal.' + g))}</b> ${esc(r != null ? t('Web.Stars.Researching', { Name: stars[r].n }) : t('Web.Stars.NoRes'))} · ${esc(t('Web.Stars.Out', { Out: G.out ?? 0 }))}</p>`; }).join('');
    }
    const s = stars[sel], con = (data.cons || []).find(c => c.id === s.c);
    const link = i => `<button class="lk" data-i="${i}" style="--c:${GHEX[stars[i].g]}">${esc(stars[i].n)}</button>`;
    const pre = (s.pre || []).map(p => idx[p]).filter(i => i != null), post = posts[sel];
    const era = s.g === 'F' ? t('Web.Stars.First') : `${s.l <= 3 ? t('Web.Stars.Ancient') : t('Web.Stars.Classical')} · ${t('Web.Stars.Layer', { Layer: s.l })}`;
    return `<div class="dh" style="--c:${GHEX[s.g]}"><h2>${esc(s.n)}</h2><span class="pill">${esc(s.state)}</span></div>
      <p class="dim">${esc(s.g !== 'F' ? t('Web.Stars.Gal.' + s.g) + ' · ' + (con ? con.n : '') + ' · ' : '')}${esc(era)}</p>
      ${(s.unlocks || []).length ? `<div class="sec"><b>${esc(t('Web.Stars.Unlocks'))}</b></div><ul class="ul">${s.unlocks.map(u => `<li><b>${esc(u.n)}</b>${u.t ? `<small>${esc(u.t)}</small>` : ''}</li>`).join('')}</ul>` : ''}
      ${s.effects ? `<div class="sec"><b>${esc(t('Web.Stars.Effects'))}</b></div><p class="ln">${esc(s.effects)}</p>` : ''}
      ${s.look !== 0 && s.cost > 0 ? `<div class="sec"><b>${esc(t('Web.Stars.Cost'))}</b></div><p class="ln">${esc(t('Web.Stars.CostLine', { Cost: s.cost, Base: s.base }))}${s.turns ? ' · ' + esc(s.turns) : ''}</p>${s.inv > 0 ? `<p class="ln">${esc(t('Web.Stars.Progress', { Inv: s.inv, Cost: s.cost }))}</p>` : ''}` : ''}
      ${s.boost ? `<p class="ln ${s.boostDone ? 'ok' : ''}">${esc(t(s.boostDone ? 'Web.Stars.BoostDone' : 'Web.Stars.Boost', { Text: s.boost }))}</p>` : ''}
      ${s.spread ? `<p class="ln">${esc(t('Web.Stars.Spread', { Count: s.spread }))}</p>` : ''}
      ${(s.missing || []).length ? `<p class="ln why">${esc(t('Web.Stars.Missing', { What: s.missing.join(t('Common.ListSep')) }))}</p>` : ''}
      ${pre.length ? `<div class="sec"><b>${esc(t('Web.Stars.Pre'))}</b></div><div class="lks">${pre.map(link).join('')}</div>` : ''}
      ${post.length ? `<div class="sec"><b>${esc(t('Web.Stars.Post'))}</b></div><div class="lks">${post.map(link).join('')}</div>` : ''}
      ${s.button ? `<button class="btn go" data-pick="${esc(s.id)}" ${s.enabled ? '' : 'disabled'}>${esc(s.button)}</button>` : ''}`;
  }
  function offersHtml() {
    const cons = data.cons || [];
    return `<div class="sec"><b>${esc(t('Web.Stars.Offers'))}</b><span class="en">OFFERS</span></div>` + GALS.map(g => {
      const G = (data.gal || {})[g] || { offer: [] };
      const cards = (G.offer || []).map(id => idx[id]).filter(i => i != null).map(i => { const s = stars[i]; const c = cons.find(x => x.id === s.c);
        return `<button class="oc ${G.res === s.id ? 'cur' : ''}" data-pick="${esc(s.id)}" data-i="${i}" style="--c:${GHEX[g]}"><b>${esc(s.n)}</b><small>${esc(c ? c.n : '')} · ${esc(s.cost)}${s.turns ? ' · ' + esc(s.turns) : ''}</small>${s.boostDone ? `<small class="ok">${esc(t('Web.Stars.BoostDone', { Text: '' }))}</small>` : ''}</button>`; }).join('');
      const dir = `<select data-dir="${G.slot ?? GALS.indexOf(g)}"><option value="">${esc(t('Web.Stars.DirNone'))}</option>${cons.filter(c => c.g === g).map(c => `<option value="${esc(c.id)}" ${G.dir === c.id ? 'selected' : ''}>${esc(c.n)}</option>`).join('')}</select>`;
      return `<div class="og" style="--c:${GHEX[g]}"><div class="oh"><b>${esc(t('Web.Stars.Gal.' + g))}</b><small>${esc(t('Web.Stars.Out', { Out: G.out ?? 0 }))}</small><span class="grow"></span><small>${esc(t('Web.Stars.Dir'))}</small>${dir}</div><div class="ocs">${cards}</div></div>`;
    }).join('');
  }
  function renderSide() {
    $('.filt').innerHTML = FILTERS.map(f => `<button class="${f === filt ? 'cur' : ''}" data-f="${f}">${esc(t('Web.Stars.Filter.' + f))}</button>`).join('');
    $('.rows').innerHTML = listHtml();
    $('.detail').innerHTML = detailHtml();
    $('.offers').innerHTML = offersHtml();
    page.querySelectorAll('[data-f]').forEach(b => b.onclick = () => { filt = b.dataset.f; renderSide(); });
    page.querySelectorAll('.sr[data-i], .lk[data-i]').forEach(b => { b.onclick = () => select(+b.dataset.i, true); b.onmouseenter = () => { hover = +b.dataset.i; highlight(); }; b.onmouseleave = () => { hover = -1; highlight(); }; });
    page.querySelectorAll('[data-pick]').forEach(b => b.onclick = () => action('stars.pick', b.dataset.pick));   // 准这一颗（只能是这一手里的）
    page.querySelectorAll('[data-dir]').forEach(s => s.onchange = () => action('stars.dir', `${s.dataset.dir} ${s.value}`));
    const cur = $('.rows .sr.cur'); if (cur) cur.scrollIntoView({ block: 'nearest' });
    reportRects();
  }
  function select(i, fly) {
    sel = i;
    if (i >= 0 && fly && gl) flyToStar(i);
    highlight(); renderSide();
  }

  function onData(d) {
    data = d || { valid: false };
    if (!data.valid || page.hidden) return;
    const s2 = (data.stars || []).map(s => s.id + s.look + s.inv).join('|') + JSON.stringify(data.gal);
    if (s2 === sig) return;
    const fresh = !stars.length;
    const selId = sel >= 0 ? stars[sel]?.id : null;
    sig = s2; rebuild();
    sel = selId && idx[selId] != null ? idx[selId] : -1;
    view.className = 'view era-' + String(data.era || '').toLowerCase();
    gl.bgU.uEra.value = /ancient/i.test(data.era || '') ? 0 : 1;
    if (fresh) { resize(); gl.cam.dist = reachDist(); }
    highlight(); renderSide();
  }

  function onKey(e) {
    if (page.hidden || (e.target.closest && e.target.closest('input,textarea,select'))) return;
    if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); if (sel >= 0) select(-1); else show(false); }
    else if (e.key === 'r' || e.key === 'R') { home(); }
  }

  async function show(on) {
    if (on === !page.hidden) return;
    unsub.splice(0).forEach(f => f());
    if (on) {
      await needText(KEYS);
      $('h1').textContent = t('Web.Stars.Title'); $('.phead .en').textContent = t('Web.Stars.En'); $('.reset').textContent = t('Web.Stars.Reset'); $('.back').setAttribute('aria-label', t('Web.Memo.Close'));
      $('.back').onclick = () => show(false); $('.reset').onclick = () => home();
      addEventListener('keydown', onKey, true); addEventListener('resize', onResize);
      page.hidden = false; sig = '';
      document.body.dataset.page = 'stars';
      action('page', 'stars');
      unsub.push(subscribe('stars', onData));
      resize(); kick();
    } else {
      removeEventListener('keydown', onKey, true); removeEventListener('resize', onResize);
      page.hidden = true; clearTimeout(idleTimer);
      if (document.body.dataset.page === 'stars') delete document.body.dataset.page;
      action('page', '');
      reportRects();
    }
  }
  function onResize() { resize(); kick(); }

  onOpen('stars', show);
  return { show };
}

const CSS = `
.stars-page { position: absolute; inset: 0; display: grid; grid-template-columns: 280px minmax(0,1fr) 380px; gap: 14px; padding: 88px 20px 18px; box-sizing: border-box; background: #07050a; }
.stars-page .phead { position: absolute; left: 0; top: 0; right: 0; height: 70px; padding: 0 28px; display: flex; align-items: center; gap: 12px; z-index: 2; }
.stars-page .phead .grow { flex: 1; }
.stars-page .phead .ghost { left: 300px; right: auto; bottom: 6px; font-size: 60px; }
.stars-page .back { width: 46px; height: 46px; display: flex; align-items: center; justify-content: center; background: transparent; border: 1px solid var(--bone-line); clip-path: polygon(30% 0,100% 0,100% 100%,30% 100%,0 50%); cursor: pointer; font-size: 18px; color: var(--bone); }
.stars-page .btn { height: 30px; padding: 0 12px; background: transparent; border: 1px solid rgba(239,228,204,.35); color: var(--bone); font-size: 12px; cursor: pointer; }
.stars-page .btn:hover { border-color: var(--gold); color: var(--gold); }
.stars-page .btn.go { margin-top: 12px; height: 36px; border-color: var(--gold); color: var(--gold); }
.stars-page .btn[disabled] { opacity: .45; cursor: not-allowed; }
.stars-page .slist { display: flex; flex-direction: column; min-height: 0; padding: 8px 0; z-index: 1; }
.stars-page .filt { display: flex; flex-wrap: wrap; gap: 4px; padding: 0 10px 8px; }
.stars-page .filt button { height: 24px; padding: 0 8px; background: transparent; border: 1px solid rgba(239,228,204,.25); color: var(--bone-dim); font-size: 11px; cursor: pointer; }
.stars-page .filt button.cur { border-color: var(--gold); color: var(--gold); }
.stars-page .rows { overflow: auto; flex: 1; }
.stars-page .gn { padding: 8px 12px 2px; font-family: var(--f-display); font-size: 15px; color: var(--c); } .stars-page .gn small { margin-left: 8px; font-size: 10px; letter-spacing: 2px; opacity: .7; }
.stars-page .cn { display: flex; justify-content: space-between; padding: 4px 12px 2px 18px; font-size: 12px; color: var(--bone-dim); }
.stars-page .sr { display: grid; grid-template-columns: 14px minmax(0,1fr) auto; gap: 6px; align-items: center; width: 100%; padding: 3px 12px 3px 22px; background: transparent; border: 0; color: var(--bone); font-size: 13px; text-align: left; cursor: pointer; }
.stars-page .sr small { font-size: 11px; color: var(--bone-dim); white-space: nowrap; }
.stars-page .sr:hover, .stars-page .sr.cur { background: rgba(233,185,73,.1); }
.stars-page .sr .dm { width: 8px; height: 8px; transform: rotate(45deg); border: 1px solid var(--c); }
.stars-page .sr.l0 .dm { background: var(--c); } .stars-page .sr.l1 .dm { background: var(--gold); border-color: var(--gold); } .stars-page .sr.l2 .dm { box-shadow: 0 0 0 2px rgba(255,181,58,.6); }
.stars-page .sr.l4 { opacity: .55; }
.stars-page .view { position: relative; min-width: 0; min-height: 0; overflow: hidden; background: radial-gradient(ellipse at 30% 40%, rgba(70,110,170,.22), transparent 55%), radial-gradient(ellipse at 70% 35%, rgba(190,140,60,.18), transparent 55%), radial-gradient(ellipse at 50% 75%, rgba(170,50,80,.2), transparent 55%), #050308; }
.stars-page .view.era-classical { background: radial-gradient(ellipse at 30% 40%, rgba(70,120,190,.34), transparent 58%), radial-gradient(ellipse at 70% 35%, rgba(210,150,60,.28), transparent 58%), radial-gradient(ellipse at 50% 75%, rgba(190,50,90,.32), transparent 58%), radial-gradient(ellipse at 80% 85%, rgba(60,90,70,.25), transparent 40%), #050308; }
.stars-page canvas { position: absolute; inset: 0; width: 100%; height: 100%; cursor: grab; }
.stars-page .labels { position: absolute; inset: 0; pointer-events: none; overflow: hidden; }
.stars-page .lb { position: absolute; left: 0; top: 0; font-size: 12px; color: var(--bone); text-shadow: 0 0 4px #000, 0 0 2px #000; white-space: nowrap; opacity: 0; transition: opacity .2s; }
.stars-page .lb.on { opacity: .9; } .stars-page .lb.on.dim { opacity: .3; }
.stars-page .lb.lc { font-family: var(--f-display); font-size: 14px; letter-spacing: 2px; opacity: 0; } .stars-page .lb.lc.on { opacity: .55; }
.stars-page .side { display: flex; flex-direction: column; gap: 12px; min-height: 0; overflow: auto; z-index: 1; }
.stars-page .detail, .stars-page .offers { padding: 12px 16px; }
.stars-page .dh { display: flex; align-items: center; gap: 10px; } .stars-page .dh h2 { margin: 0; font-family: var(--f-display); font-size: 22px; color: var(--c); }
.stars-page .pill { font-size: 11px; padding: 2px 8px; border: 1px solid rgba(239,228,204,.3); }
.stars-page .sec { display: flex; align-items: baseline; gap: 8px; margin: 10px 0 4px; font-family: var(--f-display); font-size: 14px; } .stars-page .sec .en { font-size: 10px; color: var(--bone-dim); letter-spacing: 2px; }
.stars-page .dim { color: var(--bone-dim); font-size: 12px; margin: 2px 0; }
.stars-page .ln { margin: 3px 0; font-size: 13px; line-height: 1.5; } .stars-page .ln.ok, .stars-page .ok { color: var(--mint, #8fd3a7); } .stars-page .ln.why { color: var(--rose); }
.stars-page .gc { color: var(--c); }
.stars-page .ul { margin: 0; padding-left: 16px; font-size: 13px; } .stars-page .ul small { display: block; color: var(--bone-dim); font-size: 11px; }
.stars-page .lks { display: flex; flex-wrap: wrap; gap: 4px; }
.stars-page .lk { height: 24px; padding: 0 8px; background: transparent; border: 1px solid var(--c); color: var(--c); font-size: 12px; cursor: pointer; }
.stars-page .og { margin: 8px 0; } .stars-page .oh { display: flex; align-items: center; gap: 8px; font-size: 13px; } .stars-page .oh b { color: var(--c); font-family: var(--f-display); } .stars-page .oh small { color: var(--bone-dim); font-size: 11px; } .stars-page .oh .grow { flex: 1; }
.stars-page .oh select { height: 24px; background: rgba(11,7,9,.7); color: var(--bone); border: 1px solid rgba(239,228,204,.25); font-size: 12px; }
.stars-page .ocs { display: grid; grid-template-columns: repeat(3, minmax(0,1fr)); gap: 6px; margin-top: 4px; }
.stars-page .oc { display: flex; flex-direction: column; gap: 2px; padding: 6px 8px; background: rgba(11,7,9,.5); border: 1px solid rgba(239,228,204,.2); color: var(--bone); text-align: left; cursor: pointer; font-size: 12px; }
.stars-page .oc b { font-size: 13px; } .stars-page .oc small { color: var(--bone-dim); font-size: 11px; }
.stars-page .oc:hover { border-color: var(--c); } .stars-page .oc.cur { border-color: var(--gold); box-shadow: inset 0 0 0 1px var(--gold); }
@media (max-width: 760px) {
  .stars-page { grid-template-columns: 1fr; grid-template-rows: 60vh auto auto; overflow: auto; padding: 80px 16px 16px; }
  .stars-page .view { order: 1; } .stars-page .slist { order: 2; max-height: 50vh; } .stars-page .side { order: 3; }
}
`;
