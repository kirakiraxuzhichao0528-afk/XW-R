// 闪卡（第一版落地 L9a-5；样张 RawAssets/UIProto/holo.html，定法见 DevDocs/5-Flow/Plans/方案草稿/L9a-闪卡样张.md）。
// 只在放大看一张牌时用（神谕三选一，以后点开一个人的大卡）：一个 WebGL 画布盖在页面上、不吃鼠标，牌贴着网页里的占位格（el）画；
// 每张牌的几层（背景、线稿、主体、文字、心声、假神谕的底层）先在 2D 画布画好当贴图，视差、镭射、星光、描边、扫光在着色器里算。
// 动的时候每秒 60 帧，停稳后只让星光慢闪每秒 8 帧，关掉一帧不画、释放贴图。开不了 WebGL 返回 null，页面照旧用网页画的牌。
import * as THREE from './vendor/three.module.js';
import { ARCANA } from './arcana.mjs';
import { ICONS2 } from './icons2.mjs';
import { t } from './xw.mjs';

const W = 520, H = 832, IDLE_FPS = 8;
const C = { bone: '#efe4cc', dim: 'rgba(239,228,204,.64)', faint: 'rgba(239,228,204,.16)', gold: '#e9b949', tin: '#bff3e7' };
const F = { disp: '"XW Serif", serif', body: '"XW Sans", sans-serif', tech: '"XW Tech", monospace', hand: '"XW Hand", serif' };
const SUIT_PATH = {
  Pentacles: 'M16 3a13 13 0 1 0 .01 0 M16 5 L19.2 25 L4.6 12.6 H27.4 L12.8 25 Z', Swords: 'M16 2 L18 6 V22 H14 V6 Z M9 22 H23 M16 22 V30',
  Wands: 'M10 29 L22 3 M19 9 l4 1 M15 17 l-4 -1', Cups: 'M8 5 H24 C24 14 20 18 16 18 C12 18 8 14 8 5 Z M16 18 V26 M10 28 H22'
};
const ROMAN = n => n === 0 ? '0' : ['', 'I', 'II', 'III', 'IV', 'V', 'VI', 'VII', 'VIII', 'IX', 'X', 'XI', 'XII', 'XIII', 'XIV', 'XV', 'XVI', 'XVII', 'XVIII', 'XIX', 'XX', 'XXI'][n] || String(n);
const reduce = () => matchMedia('(prefers-reduced-motion: reduce)').matches;
const canvas = (w = W, h = H) => { const c = document.createElement('canvas'); c.width = w; c.height = h; return c; };

/* ---------- 画牌面 ---------- */
function wrap(x, text, maxW) {
  const out = []; let line = '';
  for (const ch of text) { if (x.measureText(line + ch).width > maxW && line) { if ('，。、」』！？：；'.includes(ch)) { line += ch; out.push(line); line = ''; continue; } out.push(line); line = ch; } else line += ch; }
  if (line) out.push(line); return out;
}
function txt(x, s, px, py, font, col, align = 'left', ls = 0) { x.font = font; x.fillStyle = col; x.textAlign = align; x.letterSpacing = ls + 'px'; x.fillText(s, px, py); x.letterSpacing = '0px'; }
function glow(x, cx, cy, r, col, a) { const g = x.createRadialGradient(cx, cy, 0, cx, cy, r); g.addColorStop(0, col.replace('A', a)); g.addColorStop(1, col.replace('A', 0)); x.save(); x.globalCompositeOperation = 'lighter'; x.fillStyle = g; x.fillRect(0, 0, W, H); x.restore(); }
function ring(x, cx, cy, r, w = 2, dash) { x.beginPath(); x.lineWidth = w; dash && x.setLineDash(dash); x.arc(cx, cy, r, 0, Math.PI * 2); x.stroke(); x.setLineDash([]); }
function rays(x, cx, cy, r0, r1, n, w = 1.5, off = 0) { x.lineWidth = w; x.beginPath(); for (let i = 0; i < n; i++) { const a = off + i / n * Math.PI * 2; x.moveTo(cx + Math.cos(a) * r0, cy + Math.sin(a) * r0); x.lineTo(cx + Math.cos(a) * r1, cy + Math.sin(a) * r1); } x.stroke(); }
function velvet(x, img, tone = '#2b1b24') {
  x.fillStyle = tone; x.fillRect(0, 0, W, H);
  if (img) { x.save(); x.globalCompositeOperation = 'multiply'; const p = x.createPattern(img, 'repeat'); p.setTransform(new DOMMatrix().scale(.62)); x.fillStyle = p; x.fillRect(0, 0, W, H); x.restore(); }
  x.save(); x.globalAlpha = .16; for (let i = 0; i < 900; i++) { x.fillStyle = Math.random() < .5 ? '#fff' : '#000'; x.fillRect(Math.random() * W, Math.random() * H, 1, 1); } x.restore();
}
function frame(x, col, inner) {
  x.strokeStyle = col; x.lineWidth = 3; x.strokeRect(9, 9, W - 18, H - 18);
  x.strokeStyle = inner; x.lineWidth = 1.5; x.strokeRect(22, 22, W - 44, H - 44);
  x.fillStyle = col; x.font = `20px ${F.body}`; x.textAlign = 'center'; x.fillText('✦', 34, 44); x.fillText('✦', W - 34, H - 26);
}
function plate(x, y0, y1) { const g = x.createLinearGradient(0, y0, 0, y1); g.addColorStop(0, 'rgba(11,7,9,0)'); g.addColorStop(1, 'rgba(11,7,9,.8)'); x.fillStyle = g; x.fillRect(22, y0, W - 44, y1 - y0); x.fillStyle = 'rgba(11,7,9,.8)'; x.fillRect(22, y1, W - 44, H - 22 - y1); }
function arcanaArt(x, id, cx, cy, s, col) { const d = ARCANA[id]; if (!d) return; x.save(); x.translate(cx - s / 2, cy - s / 2); x.scale(s / 512, s / 512); x.fillStyle = col; x.fill(new Path2D(d)); x.restore(); }
function suitIcon(x, suit, cx, cy, s, col) { x.save(); x.translate(cx - s / 2, cy - s / 2); x.scale(s / 32, s / 32); x.strokeStyle = col; x.lineWidth = 2; x.stroke(new Path2D(SUIT_PATH[suit] || '')); x.restore(); }

const E = { cx: 260, cy: 228 };
/** o：{ arcana, number, arcanaName, name, words, tierText, dueText, goalText, suits: [Id], inner, tell } */
function tarotLayers(o, img) {
  const L = {};
  { const c = canvas(), x = c.getContext('2d'); velvet(x, img);
    glow(x, E.cx, E.cy, 280, 'rgba(143,115,230,A)', .42); glow(x, E.cx, E.cy + 30, 140, 'rgba(233,185,73,A)', .12);
    x.save(); x.globalAlpha = .07; x.strokeStyle = C.bone; for (let i = -H; i < W; i += 14) { x.beginPath(); x.moveTo(i, 0); x.lineTo(i + H, H); x.stroke(); } x.restore();
    L.bg = c; }
  { const c = canvas(W / 2, H / 2), x = c.getContext('2d'); x.scale(.5, .5); x.strokeStyle = '#fff';
    ring(x, E.cx, E.cy, 116, 2.4); ring(x, E.cx, E.cy, 136, 1.4, [3, 6]); ring(x, E.cx, E.cy, 160, 2);
    rays(x, E.cx, E.cy, 136, 144, 72, 1.2); rays(x, E.cx, E.cy, 168, 214, 24, 1.6, Math.PI / 24); rays(x, E.cx, E.cy, 168, 188, 24, 1.2);
    x.beginPath(); x.lineWidth = 1.6; x.moveTo(E.cx, E.cy - 196); x.lineTo(E.cx + 128, E.cy); x.lineTo(E.cx, E.cy + 196); x.lineTo(E.cx - 128, E.cy); x.closePath(); x.stroke();
    L.line = c; }
  { const c = canvas(), x = c.getContext('2d');
    x.shadowColor = 'rgba(233,185,73,.85)'; x.shadowBlur = 26; arcanaArt(x, o.arcana, E.cx, E.cy, 200, C.gold);
    x.shadowBlur = 0; arcanaArt(x, o.arcana, E.cx, E.cy, 200, '#f6d98b');
    L.sub = c; }
  const tc = canvas(), x = tc.getContext('2d');
  plate(x, 340, 420);
  frame(x, 'rgba(233,185,73,.8)', 'rgba(233,185,73,.38)');
  txt(x, ROMAN(o.number), W / 2, 62, `600 28px ${F.disp}`, C.gold, 'center', 8);
  { const g = x.createLinearGradient(30, 0, W - 30, 0); g.addColorStop(0, 'rgba(233,185,73,0)'); g.addColorStop(.5, 'rgba(233,185,73,.7)'); g.addColorStop(1, 'rgba(233,185,73,0)'); x.fillStyle = g; x.fillRect(30, 82, W - 60, 1.5); }
  txt(x, o.arcanaName || '', W / 2, 398, `900 30px ${F.disp}`, C.bone, 'center', 6);
  txt(x, (o.arcana || '').replace(/([a-z])([A-Z])/g, '$1 $2').toUpperCase(), W / 2, 430, `400 18px ${F.body}`, C.dim, 'center', 3);
  txt(x, o.name, W / 2 + 6, 490, `900 50px ${F.disp}`, C.bone, 'center', 12);
  x.font = `600 22px ${F.disp}`; let y = 534;
  wrap(x, `「${o.words}」`, 440).slice(0, 3).forEach(l => { txt(x, l, W / 2, y, `600 22px ${F.disp}`, C.bone, 'center'); y += 32; });
  x.fillStyle = C.faint; x.fillRect(44, 666, W - 88, 1);
  const rows = [[t('Web.Oracle.Tier'), o.tierText], [t('Web.Oracle.Due'), o.dueText], [t('Web.Oracle.Goal'), o.goalText], [t('Web.Oracle.Suits'), (o.suits || []).map(s => t('Web.Tarot.' + s)).join(' · ') || '—']];
  rows.forEach(([a, b], i) => {
    const ry = 694 + i * 27; txt(x, a, 46, ry, `400 17px ${F.body}`, C.dim); txt(x, b, W - 46, ry, `500 17px ${F.body}`, C.bone, 'right');
    if (i === 3) { x.font = `500 17px ${F.body}`; const bw = x.measureText(b).width; (o.suits || []).forEach((s, k) => suitIcon(x, s, W - 46 - bw - 16 - k * 24, ry - 6, 20, C.gold)); }
  });
  L.txt = tc;
  { const c = canvas(W, 84), v = c.getContext('2d'); v.font = `26px ${F.hand}`;
    wrap(v, o.inner || '', 440).slice(0, 2).forEach((l, i) => { v.shadowColor = 'rgba(11,7,9,.95)'; v.shadowBlur = 10; txt(v, l, W / 2, 32 + i * 32, `26px ${F.hand}`, o.tell ? '#7ff5dc' : C.tin, 'center'); });
    L.voice = c; L.vrect = [0, 1 - (600 + 84) / H, 1, 84 / H]; }
  // 保留：现在没人推 tell，假神谕再设计时用
  if (o.tell) {   // 心声下露馅的底层：只有游戏推了 tell（心声开着、这张是冒充的）才画
    const c = canvas(), h = c.getContext('2d');
    h.fillStyle = '#031210'; h.fillRect(0, 0, W, H);
    glow(h, E.cx, E.cy, 300, 'rgba(79,216,189,A)', .5);
    h.save(); h.translate(E.cx - 95, E.cy - 95); h.scale(190 / 512, 190 / 512); h.fillStyle = '#7ff5dc'; h.fill(new Path2D(EYE)); h.restore();
    for (let i = 0; i < 9; i++) txt(h, t('Web.Oracle.Chaos'), W / 2, 440 + i * 44, `600 30px ${F.tech}`, 'rgba(127,245,220,.55)', 'center', 6);
    txt(h, t('Web.Oracle.Laugh'), W / 2, 150, `46px ${F.hand}`, '#bff3e7', 'center', 4);
    L.hid = c;
  }
  return L;
}
function tarotBack(img) {
  const c = canvas(), x = c.getContext('2d'); velvet(x, img, '#24151d');
  glow(x, W / 2, H / 2, 300, 'rgba(143,115,230,A)', .35);
  x.strokeStyle = 'rgba(233,185,73,.75)'; ring(x, W / 2, H / 2, 150, 2); ring(x, W / 2, H / 2, 176, 1.2, [2, 6]); ring(x, W / 2, H / 2, 210, 2);
  rays(x, W / 2, H / 2, 210, 218, 96, 1.2); rays(x, W / 2, H / 2, 222, 330, 16, 1.4);
  x.beginPath(); for (let i = 0; i < 8; i++) { const a = i / 8 * Math.PI * 2 - Math.PI / 2, r = i % 2 ? 90 : 150; x[i ? 'lineTo' : 'moveTo'](W / 2 + Math.cos(a) * r, H / 2 + Math.sin(a) * r); } x.closePath(); x.lineWidth = 2; x.stroke();
  frame(x, 'rgba(233,185,73,.8)', 'rgba(233,185,73,.38)');
  return c;
}
// 假神谕底下那只眼（game-icons.net，CC BY 3.0）
const EYE = ICONS2.eye;

/* ---------- 人物牌（L9a-6，照闪卡样张的人物立绘）：流光按序列六档递增，凡人哑光 → 准神全彩、猩红描边 ---------- */
const RANKS = [
  { rk: 'MORTAL', foil: 0, edge: 0, star: 0, rain: 0, tint: [.94, .89, .8], sheen: .45, line: '#efe4cc' },
  { rk: 'BELIEVER', foil: .3, edge: .12, star: 0, rain: .12, tint: [.82, .85, .9], sheen: .7, line: '#d8dde6' },
  { rk: 'PRIEST', foil: .45, edge: .25, star: .3, rain: .32, tint: [.7, .9, .88], sheen: .8, line: '#bff3e7' },
  { rk: 'BISHOP', foil: .62, edge: .45, star: .55, rain: .5, tint: [.91, .73, .29], sheen: .9, line: '#e9b949' },
  { rk: 'ANGEL', foil: .82, edge: .72, star: .85, rain: .78, tint: [.95, .8, .4], sheen: 1, line: '#f3d27c' },
  { rk: 'QUASIGOD', foil: 1, edge: 1, star: 1, rain: 1, tint: [.92, .3, .36], sheen: 1, line: '#ff8a96' }
];
export const rankLook = r => RANKS[Math.max(0, Math.min(5, r | 0))];
function ruler(x, x0, y, w, col) { x.fillStyle = col; x.fillRect(x0, y, 46, 2); x.fillStyle = 'rgba(239,228,204,.3)'; for (let i = 0; i < w; i += 9) x.fillRect(x0 + i, y + 4, 1, 3); }
const P = { cx: 260, cy: 250 };
/** o：{ kind: 'person', rank, rankName, glyph, name, role, foreign（别国的文明名，本国空）, div, cap, hideDiv, age, god, inner, model } */
function personLayers(o, img, portrait) {
  const R = rankLook(o.rank), L = {}, r = o.rank | 0;
  const tintCss = a => `rgba(${R.tint.map(v => Math.round(v * 255)).join(',')},${a})`;
  { const c = canvas(), x = c.getContext('2d'); velvet(x, img, r >= 5 ? '#2c141b' : o.foreign ? '#1d1824' : '#241820');
    glow(x, P.cx, P.cy + 80, 330, tintCss('A'), .1 + r * .05);
    if (r >= 3) { x.save(); x.globalCompositeOperation = 'lighter'; x.globalAlpha = .05 + r * .015; x.fillStyle = tintCss(1); for (let i = 0; i < 9; i++) { const a = -Math.PI / 2 + (i - 4) * .19; x.beginPath(); x.moveTo(P.cx, -40); x.lineTo(P.cx + Math.cos(a - .04) * 1100, -40 + Math.sin(a - .04) * -1100); x.lineTo(P.cx + Math.cos(a + .04) * 1100, -40 + Math.sin(a + .04) * -1100); x.fill(); } x.restore(); }
    if (r === 0) { x.save(); x.globalAlpha = .1; x.strokeStyle = C.bone; for (let yy = 60; yy < H; yy += 7) { x.beginPath(); x.moveTo(30, yy); x.lineTo(W - 30, yy); x.stroke(); } x.restore(); }
    L.bg = c; }
  { const c = canvas(W / 2, H / 2), x = c.getContext('2d'); x.scale(.5, .5); x.strokeStyle = '#fff'; const hy = 214;
    if (r >= 1) ring(x, P.cx, hy, 120, 2);
    if (r >= 2) { rays(x, P.cx, hy, 128, 160, 8, 2); ring(x, P.cx, hy, 140, 1.2, [3, 6]); }
    if (r >= 3) { ring(x, P.cx, hy, 176, 2); rays(x, P.cx, hy, 176, 185, 60, 1.2); rays(x, P.cx, hy, 196, 250, 12, 1.6, Math.PI / 12); }
    if (r >= 4) { x.lineWidth = 2; for (const sd of [-1, 1]) for (let k = 0; k < 6; k++) { x.beginPath(); const bx = P.cx + sd * (90 + k * 26), by = 300 + k * 18; x.moveTo(P.cx + sd * 70, 330); x.quadraticCurveTo(bx, by - 150 + k * 14, bx + sd * 60, by - 40); x.stroke(); } }
    if (r >= 5) { ring(x, P.cx, hy, 232, 2.6); ring(x, P.cx, hy, 244, 1.2); rays(x, P.cx, hy, 244, 250, 120, 1.2); rays(x, P.cx, hy, 260, 380, 24, 1.2); }
    if (r === 0) { x.globalAlpha = .4; ring(x, P.cx, hy, 120, 1, [2, 8]); }
    L.line = c; }
  L.sub = portrait || canvas();
  const tc = canvas(), x = tc.getContext('2d'); plate(x, 560, 650);
  const fc = r >= 5 ? 'rgba(255,138,150,.85)' : r >= 3 ? 'rgba(233,185,73,.8)' : r >= 1 ? 'rgba(216,221,230,.7)' : 'rgba(239,228,204,.45)';
  frame(x, fc, fc.replace(/[\d.]+\)$/, '.32)'));
  x.save(); x.translate(66, 70); x.rotate(Math.PI / 4); x.fillStyle = 'rgba(11,7,9,.75)'; x.fillRect(-22, -22, 44, 44); x.strokeStyle = fc; x.lineWidth = 2; x.strokeRect(-22, -22, 44, 44); x.restore();
  txt(x, o.glyph || '', 66, 79, `900 24px ${F.disp}`, R.line, 'center');
  txt(x, `SEQ · ${R.rk}`, 108, 62, `600 13px ${F.tech}`, C.dim, 'left', 3);
  txt(x, o.rankName || '', 108, 90, `900 22px ${F.disp}`, C.bone, 'left', 4);
  for (let i = 0; i < 6; i++) { x.save(); x.translate(W - 50 - (5 - i) * 18, 66); x.rotate(Math.PI / 4); x.strokeStyle = 'rgba(239,228,204,.5)'; x.lineWidth = 1.2; x.strokeRect(-5, -5, 10, 10); if (i <= r) { x.fillStyle = R.line; x.fillRect(-5, -5, 10, 10); } x.restore(); }
  if (o.foreign) { x.font = `500 15px ${F.body}`; const w = x.measureText(o.foreign).width + 24; x.fillStyle = 'rgba(215,38,58,.85)'; x.fillRect(W - 40 - w, 92, w, 26); txt(x, o.foreign, W - 40 - w / 2, 111, `500 15px ${F.body}`, '#fff', 'center'); }
  txt(x, R.rk, W - 36, 724, `600 62px ${F.tech}`, 'rgba(239,228,204,.06)', 'right', 4);
  txt(x, o.name, 42, 690, `900 ${o.name.length > 5 ? 32 : 40}px ${F.disp}`, C.bone, 'left', 3);
  x.font = `400 17px ${F.body}`; txt(x, wrap(x, o.role || '', W - 88)[0] || '', 44, 722, `400 17px ${F.body}`, C.dim);
  ruler(x, 44, 738, W - 88, R.line === '#efe4cc' ? C.gold : R.line);
  const cap = o.hideDiv || !o.cap ? 0 : Math.min(1, o.div / o.cap);
  txt(x, t('Web.Person.Divinity'), 44, 774, `400 16px ${F.body}`, C.dim);
  x.fillStyle = 'rgba(239,228,204,.12)'; x.fillRect(92, 764, 230, 7);
  const gg = x.createLinearGradient(92, 0, 322, 0); gg.addColorStop(0, C.gold); gg.addColorStop(1, R.line); x.fillStyle = gg; x.fillRect(92, 764, 230 * cap, 7);
  x.fillStyle = 'rgba(11,7,9,.9)'; for (let i = 103; i < 322; i += 12) x.fillRect(i, 764, 2, 7);
  txt(x, o.hideDiv ? '?' : o.cap ? `${o.div} / ${o.cap}` : String(o.div || 0), W - 44, 775, `500 17px ${F.tech}`, C.bone, 'right');
  txt(x, t('Web.Person.Age'), 44, 802, `400 16px ${F.body}`, C.dim); txt(x, String(o.age ?? ''), 92, 802, `500 17px ${F.tech}`, C.bone);
  txt(x, t('Web.Person.MainGod'), 210, 802, `400 16px ${F.body}`, C.dim); txt(x, o.god || '—', 258, 802, `500 17px ${F.body}`, C.bone);
  L.txt = tc;
  { const c = canvas(W, 84), v = c.getContext('2d'); v.font = `26px ${F.hand}`; const ls = wrap(v, o.inner || '', 430).slice(0, 2);
    if (ls.length) { v.fillStyle = 'rgba(11,7,9,.6)'; v.fillRect(30, 6, W - 60, ls.length * 32 + 12); v.fillStyle = '#4fd8bd'; v.fillRect(30, 6, 3, ls.length * 32 + 12); }
    ls.forEach((l, i) => txt(v, l, 46, 34 + i * 32, `26px ${F.hand}`, C.tin));
    L.voice = c; L.vrect = [0, 1 - (564 + 84) / H, 1, 84 / H]; }
  L.look = R;
  return L;
}
function personBack(img) {
  const c = canvas(), x = c.getContext('2d'); velvet(x, img, '#201419'); glow(x, W / 2, H / 2, 300, 'rgba(233,185,73,A)', .16);
  x.strokeStyle = 'rgba(233,185,73,.6)';
  for (let i = 0; i < 6; i++) { x.save(); x.translate(W / 2, H / 2); x.rotate(Math.PI / 4); x.lineWidth = 1.2 + (i === 2 ? 1 : 0); const s = 70 + i * 34; x.strokeRect(-s / 2, -s / 2, s, s); x.restore(); }
  frame(x, 'rgba(233,185,73,.7)', 'rgba(233,185,73,.3)');
  txt(x, 'DOSSIER · SEQUENCE', W / 2, 126, `600 15px ${F.tech}`, C.gold, 'center', 5);
  return c;
}

/* ---------- 着色器（照样张） ---------- */
const VERT = `varying vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position,1.); }`;
const FRAG = `
varying vec2 vUv;
uniform sampler2D tBg, tLine, tSub, tTxt, tVoice, tHid, tBack;
uniform vec3 uView, uTint; uniform vec4 uVoiceRect;
uniform float uBack, uTime, uFoilG, uDepth, uGloss, uStarG, uVoice;
uniform float uRank, uRainbow, uEdge, uStarR, uSheen, uFake, uSel, uSweep, uDim;
float hash(vec2 p){ p = fract(p*vec2(123.34,456.21)); p += dot(p,p+45.32); return fract(p.x*p.y); }
float noise(vec2 p){ vec2 i=floor(p), f=fract(p); f=f*f*(3.-2.*f); return mix(mix(hash(i),hash(i+vec2(1,0)),f.x), mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),f.x), f.y); }
vec3 spectrum(float t){ return .55 + .45*cos(6.28318*(t + vec3(0.,.33,.67))); }
float rbox(vec2 p, vec2 b, float r){ vec2 q = abs(p)-b+r; return length(max(q,0.)) + min(max(q.x,q.y),0.) - r; }
float inside(vec2 p){ return step(0.,p.x)*step(p.x,1.)*step(0.,p.y)*step(p.y,1.); }
vec2 vor(vec2 p){ vec2 i=floor(p), f=fract(p); float d1=8., d2=8.;
  for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++){ vec2 g=vec2(float(x),float(y)); vec2 o=vec2(hash(i+g),hash(i+g+17.3)); float d=length(g+o-f); if(d<d1){ d2=d1; d1=d; } else if(d<d2) d2=d; }
  return vec2(d1, d2-d1); }
vec3 screen(vec3 a, vec3 b){ return 1. - (1.-a)*(1.-b); }
void main(){
  vec2 uv = vUv;
  vec2 pc = (uv-.5)*vec2(1.,1.6);
  float sd = rbox(pc, vec2(.5,.8), .045);
  float aa = fwidth(sd);
  float alpha = 1. - smoothstep(-aa, aa, sd);
  if(alpha <= 0.) discard;
  vec2 vv = uView.xy / max(uView.z, .35);
  float fA = uFoilG * uRank;
  float n = noise(uv*vec2(5.,8.));
  float t = (uv.x*.8 + uv.y*.45)*1.4 + vv.x*1.1 + vv.y*.6 + n*.18;
  vec3 foilC = mix(uTint, spectrum(t), uRainbow);
  if(uFake > 0.){ vec3 sick = mix(vec3(.18,.85,.72), vec3(.72,1.,.35), .5+.5*sin(t*9.)); sick *= .55 + .45*step(.5, fract(t*6.)); foilC = mix(foilC, sick, uFake); }
  float fine = .6 + .4*sin((uv.x*.83 - uv.y*.5)*230. + vv.x*30.);
  float band = uv.x*.83 + uv.y*.35 + vv.x*1.6 + vv.y*.8;
  float sweep = pow(max(0., sin(band*3.14159)), mix(26., 3., uGloss));
  vec2 gd = (uv - (vec2(.5) - vv*.8)) * vec2(1.,1.6);
  float glare = exp(-dot(gd,gd) / (.015 + uGloss*.16));
  vec3 col; float mask = 1.; vec4 tx = vec4(0.);
  if(uBack > .5){
    col = texture2D(tBack, uv).rgb; mask = .7;
  } else {
    vec2 bu = (uv-.5)*.94 + .5 - vv*.077*uDepth;
    col = texture2D(tBg, bu).rgb;
    float ln = texture2D(tLine, bu).a;
    col += uTint * ln * (.22 + .25*fA + 1.1*sweep*fA);
    vec2 su = uv + vv*.063*uDepth;
    vec4 sb = texture2D(tSub, su) * inside(su);
    float e = .0055;
    float nb = max(max(texture2D(tSub, su+vec2(e,0.)).a, texture2D(tSub, su-vec2(e,0.)).a), max(texture2D(tSub, su+vec2(0.,e*.625)).a, texture2D(tSub, su-vec2(0.,e*.625)).a));
    float rim = clamp(nb - sb.a, 0., 1.);
    col = mix(col, sb.rgb * (1. + uFake*vec3(-.45,.15,.05)), sb.a);
    col += foilC * rim * uEdge * uFoilG * (.6 + 1.2*sweep);
    vec2 tu = uv;
    if(uFake > 0.){ float row = floor(uv.y*70.); float g = step(.86, hash(vec2(row, floor(uTime*7.)))); tu.x += (hash(vec2(row, 3.))-.5)*.035*g*uFake; }
    tx = texture2D(tTxt, tu);
    mask = (1. - sb.a*.7) * (1. - tx.a*.85);
  }
  vec3 foil = foilC * (fine*.42 + sweep*1.15);
  col = screen(col, foil * fA * .42 * mask);
  vec2 g = uv*vec2(46.,73.6); vec2 id = floor(g); vec2 f = fract(g)-.5;
  float h = hash(id+3.1);
  float on = step(1. - .16*uStarR*uStarG, h);
  f -= (vec2(hash(id+7.), hash(id+9.)) - .5)*.5;
  float tw = pow(.5 + .5*sin(uTime*1.6 + h*60. + vv.x*18. + vv.y*11.), 6.);
  float shp = max(0., 1.-length(f)*5.) + (max(0.,1.-abs(f.x)*30.)*max(0.,1.-abs(f.y)*3.) + max(0.,1.-abs(f.y)*30.)*max(0.,1.-abs(f.x)*3.))*.8;
  col += mix(vec3(.85,.9,1.), foilC, .4) * on * tw * shp * mask * 1.6 * min(1., uFoilG);
  if(uFake > 0. && uBack < .5){
    vec2 vr = vor(uv*vec2(6.,9.6) + 1.7);
    float r = length((uv - vec2(.5,.726))*vec2(1.,1.6));
    float m = smoothstep(uFake*.66, uFake*.66 - .3, r);
    float crack = (1. - smoothstep(0., .022, vr.y)) * m;
    float hr = r + vr.x*.07 - .2*uFake;
    float hole = 1. - smoothstep(-.015, .015, hr);
    float wide = max(hole, (1. - smoothstep(0., .07, vr.y)) * m * .75);
    vec4 hd = texture2D(tHid, uv);
    col = mix(col, hd.rgb, hd.a * wide);
    col += vec3(.31,.85,.74) * (crack * 1.4 * (1. - hole) + exp(-abs(hr)*70.) * uFake);
  }
  if(uBack < .5){
    col = mix(col, tx.rgb, tx.a);
    col += foilC * tx.a * sweep * fA * .14;
    vec2 vu = (uv - uVoiceRect.xy) / uVoiceRect.zw;
    vec4 vo = texture2D(tVoice, vu) * inside(vu);
    col = mix(col, vo.rgb, vo.a * uVoice);
  }
  col += vec3(1.,.96,.9) * glare * (uSheen*.09 + fA*.3);
  float ed = exp(-abs(sd + .014)*160.), ed2 = exp(-abs(sd)*70.)*.25;
  col += mix(foilC, spectrum(t*1.6 + .3), .5) * (ed + ed2) * uEdge * uFoilG * (.3 + .8*sweep);
  col += vec3(1.,.78,.36) * (ed*1.5 + ed2*2.) * uSel;
  if(uSweep > 0. && uSweep < 1.){ float p = (uv.x*.7 + uv.y*.5) - (uSweep*1.8 - .3); col += vec3(1.,.85,.5) * exp(-p*p*260.) * 1.3; }
  float lum = dot(col, vec3(.299,.587,.114));
  col = mix(col, vec3(lum)*.42, uDim*.85);
  gl_FragColor = vec4(col, alpha);
}`;

class Sp { constructor(x, k = 90, d = 14) { this.x = this.t = x; this.v = 0; this.k = k; this.d = d; }
  step(dt) { const a = (this.t - this.x) * this.k - this.v * this.d; this.v += a * dt; this.x += this.v * dt; if (Math.abs(this.t - this.x) < 1e-4 && Math.abs(this.v) < 1e-4) { this.x = this.t; this.v = 0; return false; } return true; }
  set(v) { this.x = this.t = v; this.v = 0; } }

const loadImg = src => new Promise(r => { const i = new Image(); i.onload = () => r(i); i.onerror = () => r(null); i.src = src; });
const toCanvas = img => { const c = canvas(); c.getContext('2d').drawImage(img, 0, 0, W, H); return c; };
async function fontsReady(sample) {
  const specs = [`600 20px ${F.disp}`, `900 20px ${F.disp}`, `400 20px ${F.body}`, `500 20px ${F.body}`, `600 20px ${F.tech}`, `20px ${F.hand}`];
  await Promise.race([Promise.all(specs.map(s => document.fonts.load(s, sample).catch(() => {}))), new Promise(r => setTimeout(r, 4000))]);
}

/**
 * 在 host（全屏页）上开一个闪卡画布。返回 { setCards(list), state(i, {dim, sel, tell}), voice(on), pick(i, teal), dispose() } 或 null（开不了 WebGL）。
 * list：[{ el（占位格）, card（tarotLayers 的数据）}]
 */
export function createHolo(host) {
  const glc = document.createElement('canvas');
  glc.className = 'holo-gl';
  glc.style.cssText = 'position:absolute;inset:0;width:100%;height:100%;pointer-events:none;z-index:2';
  let renderer;
  try { renderer = new THREE.WebGLRenderer({ canvas: glc, antialias: true, alpha: true }); }
  catch (e) { return null; }
  host.appendChild(glc);
  renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
  const scene = new THREE.Scene();
  const camera = new THREE.PerspectiveCamera(30, 1, 10, 20000);
  const G = { uTime: { value: 0 }, uFoilG: { value: 1 }, uDepth: { value: 1 }, uGloss: { value: .5 }, uStarG: { value: 1 }, uVoice: { value: 0 } };
  const EMPTY = new THREE.DataTexture(new Uint8Array(4), 1, 1); EMPTY.needsUpdate = true;
  const GEO = new THREE.PlaneGeometry(1, 1.6);
  const owned = [GEO, EMPTY];
  const tex = c => { const x = new THREE.CanvasTexture(c); x.anisotropy = Math.min(4, renderer.capabilities.getMaxAnisotropy()); owned.push(x); return x; };
  let cards = [], velvetImg = null, backTex = null, personBackTex = null, running = false, last = 0, idleTimer = 0, dead = false;
  const voice = new Sp(0, 30, 11);
  const want = [];   // 每张牌要的状态（变暗、选中、露馅）：贴图还在画时先记着
  const fx = { t: -1, card: null };
  const ringMat = new THREE.ShaderMaterial({ uniforms: { uT: { value: 0 }, uC: { value: new THREE.Color(0xe9b949) } }, transparent: true, depthWrite: false, blending: THREE.AdditiveBlending,
    vertexShader: VERT, fragmentShader: 'varying vec2 vUv; uniform float uT; uniform vec3 uC; void main(){ float d = length(vUv-.5)*2.; float r = .25 + uT*.8; float a = exp(-abs(d-r)*40.)*(1.-uT) + exp(-d*3.)*.35*(1.-uT); gl_FragColor = vec4(uC*a, a); }' });
  const ringMesh = new THREE.Mesh(new THREE.PlaneGeometry(4, 4), ringMat); ringMesh.visible = false;
  owned.push(ringMat, ringMesh.geometry);
  const camLocal = new THREE.Vector3();

  function size() { const r = glc.getBoundingClientRect(); return { w: Math.max(1, r.width), h: Math.max(1, r.height), x: r.left, y: r.top }; }
  function resize() {
    const s = size();
    renderer.setSize(s.w, s.h, false);
    camera.aspect = s.w / s.h;
    camera.position.set(0, 0, (s.h / 2) / Math.tan(THREE.MathUtils.degToRad(15)));
    camera.far = camera.position.z * 3; camera.near = camera.position.z * .05;
    camera.lookAt(0, 0, 0); camera.updateProjectionMatrix();
    kick();
  }
  const ro = new ResizeObserver(resize); ro.observe(glc);

  function makeCard(L) {
    const K = L.look || { foil: 1, rain: .82, edge: .8, star: .9, sheen: 1, tint: [.91, .73, .29] };   // 人物牌按序列（L9a-6），塔罗照原来
    const U = { ...G, tBg: { value: tex(L.bg) }, tLine: { value: tex(L.line) }, tSub: { value: tex(L.sub) }, tTxt: { value: tex(L.txt) }, tVoice: { value: tex(L.voice) }, tHid: { value: L.hid ? tex(L.hid) : EMPTY }, tBack: { value: L.back || backTex },
      uView: { value: new THREE.Vector3(0, 0, 1) }, uTint: { value: new THREE.Vector3(...K.tint) }, uVoiceRect: { value: new THREE.Vector4(...L.vrect) }, uBack: { value: 0 },
      uRank: { value: K.foil }, uRainbow: { value: K.rain }, uEdge: { value: K.edge }, uStarR: { value: K.star }, uSheen: { value: K.sheen }, uFake: { value: 0 }, uSel: { value: 0 }, uSweep: { value: 0 }, uDim: { value: 0 } };
    const UB = { ...U, uView: { value: new THREE.Vector3(0, 0, 1) }, uBack: { value: 1 } };
    const fm = new THREE.ShaderMaterial({ uniforms: U, vertexShader: VERT, fragmentShader: FRAG, transparent: true });
    const bm = new THREE.ShaderMaterial({ uniforms: UB, vertexShader: VERT, fragmentShader: FRAG, transparent: true });
    owned.push(fm, bm);
    const front = new THREE.Mesh(GEO, fm), back = new THREE.Mesh(GEO, bm);
    front.position.z = .0085; back.position.z = -.0085; back.rotation.y = Math.PI;
    const tilt = new THREE.Group(); tilt.add(front, back); tilt.rotation.order = 'YXZ';
    const group = new THREE.Group(); group.add(tilt); scene.add(group);
    const sp = { py: new Sp(0), yaw: new Sp(0), hx: new Sp(0, 120, 16), hy: new Sp(0, 120, 16), lift: new Sp(0), dim: new Sp(0, 40, 12.6), sel: new Sp(0, 40, 12.6), fake: new Sp(0, 14, 7.5) };
    return { group, tilt, front, back, U, UB, sp, el: null };
  }

  function apply(i) {
    const c = cards[i], s = want[i]; if (!c || !s) return;
    if ('dim' in s) c.sp.dim.t = s.dim; if ('sel' in s) c.sp.sel.t = s.sel; if ('tell' in s) c.sp.fake.t = s.tell ? 1 : 0;
  }

  function clearCards() {
    for (const c of cards) scene.remove(c.group);
    cards = [];
  }

  const elOf = c => typeof c.el === 'function' ? c.el() : c.el;   // 人物页每次重画都换新占位格：传函数现取（L9a-6）
  function onMove(ev) {
    for (const c of cards) {
      const e = elOf(c); if (!e) continue;
      const r = e.getBoundingClientRect();
      const inside = ev.clientX >= r.left && ev.clientX <= r.right && ev.clientY >= r.top && ev.clientY <= r.bottom;
      c.sp.hy.t = inside ? ((ev.clientX - r.left) / r.width - .5) * .5 : 0;
      c.sp.hx.t = inside ? ((ev.clientY - r.top) / r.height - .5) * .36 : 0;
      c.sp.lift.t = inside ? 1 : 0;
    }
    kick();
  }
  host.addEventListener('pointermove', onMove);
  host.addEventListener('pointerleave', () => { for (const c of cards) { c.sp.hx.t = c.sp.hy.t = c.sp.lift.t = 0; } kick(); });

  function kick() { if (dead || running) return; running = true; clearTimeout(idleTimer); last = performance.now(); requestAnimationFrame(tick); }
  function idle() {
    clearTimeout(idleTimer);
    if (dead || running || !cards.length) return;
    if (!cards.some(c => c.U.uStarR.value > 0)) return;   // 没有会闪星光的牌（凡人、信徒）：停稳就一帧不画
    idleTimer = setTimeout(() => { if (running || dead) return; G.uTime.value += 1 / IDLE_FPS; draw(); idle(); }, 1000 / IDLE_FPS);
  }
  function place() {
    const s = size();
    for (const c of cards) {
      const e = elOf(c), r = e ? e.getBoundingClientRect() : { left: 0, top: 0, width: 0, height: 0 }, sp = c.sp;
      const cx = r.left + r.width / 2 - s.x, cy = r.top + r.height / 2 - s.y;
      c.group.position.set(cx - s.w / 2, s.h / 2 - cy + sp.py.x * s.h + sp.lift.x * 10, sp.lift.x * 20);
      c.group.scale.setScalar(r.width);
      c.group.visible = r.width > 0;
      c.tilt.rotation.set(sp.hx.x, sp.yaw.x + sp.hy.x, 0);
      c.U.uDim.value = sp.dim.x; c.U.uSel.value = sp.sel.x; c.U.uFake.value = sp.fake.x;
    }
  }
  function draw() {
    place();
    scene.updateMatrixWorld();
    for (const c of cards) {
      c.front.worldToLocal(camLocal.copy(camera.position)); c.U.uView.value.copy(camLocal).normalize();
      c.back.worldToLocal(camLocal.copy(camera.position)); c.UB.uView.value.copy(camLocal).normalize();
    }
    renderer.render(scene, camera);
  }
  function tick(now) {
    if (dead) return;
    const dt = Math.min(.05, (now - last) / 1000); last = now;
    let busy = voice.step(dt); G.uVoice.value = voice.x;
    for (const c of cards) for (const k in c.sp) if (c.sp[k].step(dt)) busy = true;
    if (fx.t >= 0) {
      fx.t += dt; busy = true;
      const sw = Math.min(1, fx.t / 1.1);
      if (fx.card) fx.card.U.uSweep.value = sw < 1 ? sw : 0;
      ringMat.uniforms.uT.value = Math.min(1, fx.t / 1.3);
      if (fx.t > 1.4) { fx.t = -1; ringMesh.visible = false; if (fx.card) fx.card.U.uSweep.value = 0; }
    }
    G.uTime.value += dt;
    draw();
    if (busy) requestAnimationFrame(tick); else { running = false; idle(); }
  }

  const api = {
    /** list：[{ el, card }]；牌数或内容变了就整组重画（发牌动画） */
    async setCards(list) {
      if (!velvetImg) { [velvetImg] = await Promise.all([loadImg('tex/velvet.jpg'), fontsReady(JSON.stringify(list.map(x => x.card)) + '0123456789·「」')]); backTex = tex(tarotBack(velvetImg)); }
      if (dead) return;
      const portraits = await Promise.all(list.map(x => x.card.kind === 'person' ? loadImg(`portraits/${x.card.model || 'Warrior'}.png`) : null));
      if (dead) return;
      if (list.some(x => x.card.kind === 'person') && !personBackTex) personBackTex = tex(personBack(velvetImg));
      clearCards();
      cards = list.map((x, i) => {
        const L = x.card.kind === 'person' ? personLayers(x.card, velvetImg, portraits[i] && toCanvas(portraits[i])) : tarotLayers(x.card, velvetImg);
        if (x.card.kind === 'person') L.back = personBackTex;
        const c = makeCard(L);
        c.el = x.el;
        if (!reduce()) { c.sp.py.set(-.9); c.sp.yaw.set(Math.PI); setTimeout(() => { c.sp.py.t = 0; c.sp.yaw.t = 0; kick(); }, 120 + i * 130); }
        return c;
      });
      cards.forEach((_, i) => apply(i));
      host.classList.toggle('holo-on', cards.length > 0);
      resize();
    },
    /** 网页重画后占位格换了新元素：只换引用，不重画贴图 */
    reattach(els) { cards.forEach((c, i) => { if (els[i]) c.el = els[i]; }); kick(); },
    state(i, s) { want[i] = { ...want[i], ...s }; apply(i); kick(); },
    voice(on) { voice.t = on ? 1 : 0; kick(); },
    pick(i, teal) {
      const c = cards[i]; if (!c || reduce()) return;
      c.group.add(ringMesh); ringMesh.position.set(0, 0, -.05); ringMesh.visible = true;
      ringMat.uniforms.uC.value.set(teal ? 0x4fd8bd : 0xe9b949);
      fx.t = 0; fx.card = c; kick();
    },
    dispose() {
      dead = true; clearTimeout(idleTimer); ro.disconnect(); host.removeEventListener('pointermove', onMove);
      clearCards(); owned.forEach(o => o.dispose && o.dispose()); renderer.dispose(); renderer.forceContextLoss(); glc.remove();
      host.classList.remove('holo-on');
    }
  };
  return api;
}
