// 画风重做 · 第 8 批：天然神迹（32 处，NaturalWonders.csv）。摆法照 WonderLook.csv 现状：主格 Main（原型地貌 + 死去外神的残骸）、
// 侧格 Side（原型地貌）、高台 Cap（外接 1.17 米的薄片）与侧壁 Skirt（一条格边宽、高 1 米、顶在 y = 0、朝 +X）。
// 坐标：格心原点、顶面 y = 0；临水的以水面 y = 0、+X 是水的一侧（Yaw = Out）。米为单位，导出 × 100。
// 配色走咩咩调色板（骨白、祭红、暗紫、墨黑、金）叠原型的地色；残骸母题：骸骨、眼、触须、凝固的血肉（美术总纲第六节）。
import { THREE, C, T, Batch, jitter, rng, halo, plight } from './kit.mjs';
import * as F from './flora.mjs';
import { GOLD, eyeSigil, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles, statue } from './build.mjs';

const RI = 0.94;   // 主格、侧格的东西收在内切 0.94 米里
const inHex = (x, z, ri = RI) => { for (let i = 0; i < 6; i++) { const a = (i * 60 + 30) * Math.PI / 180; if (x * Math.sin(a) + z * Math.cos(a) > ri) return false; } return true; };
const P = {
	granite: [0x8a8290, 0x6e6678, 0x9c94a2], red: [0xc0683a, 0x8e4228, 0xd88a58], chalk: [0xf2eee4, 0xd8d2c4, 0xe8e2d4], danxia: [0xc84e3e, 0xe28c48, 0xe8c46e, 0xeedcb4],
	karst: [0x8a9a8a, 0x6a7a6a, 0x5a8a4a], basalt: [0x3a3440, 0x2a242e, 0x4a4450], salt: [0xf4f2ec, 0xd4d2ca], sand: [0xe6d2a0, 0xbca070], ice: [0xcfe8f4, 0x8ab8d8, 0xeef4fa],
	flesh: [0xdea096, 0xaa646c], bone: [0xefe2c4, 0xc8b894], violet: [0x744e9e, 0x442e62], earth: [0x8a6a4a, 0x6a4a34], travertine: [0xeef0ec, 0xd8dcd8],
};
// ---------- 地貌件 ----------
// 车削岩体：prof = [[半径, 高], …] 由下往上；cols 按高度分色带（色带是平的）；amp 抖动
function rock(B, x, z, prof, cols, seed, { sx = 1, sz = 1, ry = 0, amp = 0.02, seg = 14, y = 0 } = {}) {
	const pts = prof.map(([r, h]) => new THREE.Vector2(Math.max(0.001, r), h));
	const g = jitter(new THREE.LatheGeometry(pts, seg), amp, seed);
	g.scale(sx, 1, sz); g.rotateY(ry);
	const top = prof[prof.length - 1][1], bot = prof[0][1], n = cols.length;
	// 按高度切成几个色带：每个色带一份几何（裁三角形的中心高度）
	const pos = g.toNonIndexed(), p = pos.attributes.position, groups = cols.map(() => []);
	for (let t = 0; t < p.count; t += 3) { const yc = (p.getY(t) + p.getY(t + 1) + p.getY(t + 2)) / 3, k = Math.min(n - 1, Math.max(0, Math.floor((yc - bot) / Math.max(0.001, top - bot) * n))); groups[k].push(t); }
	groups.forEach((ts, k) => { if (!ts.length) return; const a = new Float32Array(ts.length * 9); ts.forEach((t, i) => { for (let v = 0; v < 3; v++) { a[i * 9 + v * 3] = p.getX(t + v); a[i * 9 + v * 3 + 1] = p.getY(t + v); a[i * 9 + v * 3 + 2] = p.getZ(t + v); } }); const gg = new THREE.BufferGeometry(); gg.setAttribute('position', new THREE.BufferAttribute(a, 3)); gg.computeVertexNormals(); B.add(cols[k], gg, T(x, y, z)); });
}
const mesa = (B, x, z, r, h, cols, seed, o) => rock(B, x, z, [[r * 1.15, 0], [r, h * 0.15], [r * 0.95, h * 0.85], [r * 0.85, h], [0, h]], cols, seed, o);
const peak = (B, x, z, r, h, cols, seed, o) => rock(B, x, z, [[r, 0], [r * 0.7, h * 0.35], [r * 0.35, h * 0.75], [0.01, h]], cols, seed, { amp: 0.035, seg: 9, ...o });
const dome = (B, x, z, r, h, cols, seed, o) => rock(B, x, z, [[r, 0], [r * 0.95, h * 0.4], [r * 0.7, h * 0.8], [r * 0.3, h * 0.97], [0, h]], cols, seed, o);
const hill = (B, x, z, r, h, cols, seed, o) => rock(B, x, z, [[r, 0], [r * 0.8, h * 0.5], [r * 0.4, h * 0.9], [0, h]], cols, seed, { amp: 0.01, ...o });
function pool(B, x, z, r, col, o = {}) { B.add({ col, snow: false, emi: !!o.emi }, new THREE.CylinderGeometry(r, r, 0.008, 18), T(x, (o.y || 0) + 0.006, z, 0, o.ry || 0, 0, o.sx || 1, 1, o.sz || 1)); }
function columns(B, x, z, n, r, hMin, hMax, cols, seed) { const rr = rng(seed); for (let k = 0; k < n; k++) { const a = rr() * 6.28, d = Math.sqrt(rr()) * r, h = hMin + rr() * (hMax - hMin); if (!inHex(x + Math.cos(a) * d, z + Math.sin(a) * d)) continue; B.add(cols[k % cols.length], new THREE.CylinderGeometry(0.045, 0.045, h, 6), T(x + Math.cos(a) * d, h / 2, z + Math.sin(a) * d)); } }
function trees(B, n, r0, r1, seed, kind = 'pine', y = 0, skip = null) { const rr = rng(seed); let placed = 0; for (let k = 0; k < n * 6 && placed < n; k++) { const a = rr() * 6.28, d = r0 + rr() * (r1 - r0), x = Math.cos(a) * d, z = Math.sin(a) * d; if (!inHex(x, z) || (skip && skip(x, z))) continue; if (kind === 'pine') F.pine(B, x, y, z, rr, 1.1); else if (kind === 'palm') F.palm(B, x, y, z, rr, 1); else if (kind === 'jungle') F.buttressTree(B, x, y, z, rr, 0.9); else F.decidTree(B, x, y, z, rr, 1, 'decid'); placed++; } }
function waterfall(B, x, y0, z, h, ry = 0) { B.add({ col: 0xbfeef0, snow: false, emi: true }, new THREE.PlaneGeometry(0.08, h), T(x, y0 - h / 2, z, 0, ry, 0)); B.add({ col: 0xeef8fa, snow: false }, new THREE.SphereGeometry(0.06, 8, 4, 0, 6.28, 0, Math.PI / 2), T(x + Math.sin(ry) * 0.05, y0 - h, z + Math.cos(ry) * 0.05, 0, 0, 0, 1.4, 0.5, 1)); }
// ---------- 残骸件 ----------
function bigEye(B, g, x, y, z, s, ry = 0, iris = C.red_glow, half = 1) {
	B.add(C.flesh || 0xdea096, new THREE.SphereGeometry(s * 1.15, 14, 10), T(x, y, z, 0, ry, 0, 1.2, 0.75, 0.6));
	B.add(C.eye_white, new THREE.SphereGeometry(s, 14, 10), T(x, y, z, 0, ry, 0, 1.15, 0.7 * half, 0.6));
	B.add({ col: iris, emi: true }, new THREE.SphereGeometry(s * 0.45, 12, 8), T(x + Math.sin(ry) * s * 0.5, y, z + Math.cos(ry) * s * 0.5, 0, ry, 0, 1, 1, 0.5));
	B.add(C.ink, new THREE.SphereGeometry(s * 0.18, 8, 6), T(x + Math.sin(ry) * s * 0.62, y, z + Math.cos(ry) * s * 0.62, 0, ry, 0, 0.6, 1.2, 0.4));
	const h = halo(iris, s * 5, 'eye'); h.position.set(x + Math.sin(ry) * s * 0.7, y, z + Math.cos(ry) * s * 0.7); g.add(h);
}
function ribcage(B, x, z, s, ry = 0, col = C.bone) {
	const L = new THREE.Matrix4().compose(new THREE.Vector3(x, 0, z), new THREE.Quaternion().setFromEuler(new THREE.Euler(0, ry, 0)), new THREE.Vector3(s, s, s));
	B.add(col, new THREE.CylinderGeometry(0.04, 0.05, 1.0, 8), L.clone().multiply(T(0, 0.08, 0, Math.PI / 2, 0, 0)));
	for (let k = 0; k < 7; k++) for (const sd of [-1, 1]) B.add(col, new THREE.TorusGeometry(0.28 - Math.abs(k - 3) * 0.03, 0.025, 5, 12, Math.PI * 0.85), L.clone().multiply(T(0, 0.08, -0.42 + k * 0.14, 0, sd > 0 ? 0 : Math.PI, Math.PI * 0.08)).multiply(T(0, 0, 0, 0, Math.PI / 2, 0)));
}
function giantSkull(B, g, x, y, z, s, ry = 0, eyeCol = C.red_glow) {
	B.add(C.bone, new THREE.SphereGeometry(0.3 * s, 16, 12), T(x, y + 0.28 * s, z, 0, ry, 0, 1.1, 0.95, 1.2));
	B.add(C.bone, new THREE.BoxGeometry(0.4 * s, 0.16 * s, 0.32 * s), T(x, y + 0.08 * s, z, 0, ry, 0));
	for (const sd of [-1, 1]) { const ex = x + Math.cos(ry) * sd * 0.12 * s + Math.sin(ry) * 0.3 * s, ez = z - Math.sin(ry) * sd * 0.12 * s + Math.cos(ry) * 0.3 * s; B.add(C.ink, new THREE.SphereGeometry(0.08 * s, 10, 8), T(ex, y + 0.3 * s, ez)); B.add({ col: eyeCol, emi: true }, new THREE.SphereGeometry(0.03 * s, 8, 6), T(ex, y + 0.3 * s, ez)); }
	const h = halo(eyeCol, 0.6 * s, 'eye'); h.position.set(x + Math.sin(ry) * 0.36 * s, y + 0.3 * s, z + Math.cos(ry) * 0.36 * s); g.add(h);
}
function spine(B, x0, z0, x1, z1, y, n, s, col = C.bone) { for (let k = 0; k < n; k++) { const t = k / (n - 1), x = x0 + (x1 - x0) * t, z = z0 + (z1 - z0) * t, yy = y + Math.sin(t * Math.PI) * 0.12 * s; B.add(col, new THREE.CylinderGeometry(0.05 * s, 0.06 * s, 0.07 * s, 8), T(x, yy, z, Math.PI / 2, -Math.atan2(z1 - z0, x1 - x0) + Math.PI / 2, 0)); B.add(col, new THREE.ConeGeometry(0.025 * s, 0.14 * s, 5), T(x, yy + 0.09 * s, z)); } }
function tentacles(B, n, r, h, col, seed, y = 0, thick = 0.035) { const rr = rng(seed); for (let k = 0; k < n; k++) { const a = rr() * 6.28, d = r * (0.4 + rr() * 0.6); tentacleSpiral(B, Math.cos(a) * d, y, Math.sin(a) * d, 0.04 + rr() * 0.03, h * (0.7 + rr() * 0.5), 1.4 + rr(), col, thick); } }
function fleshMound(B, x, z, r, h, seed, cracks = C.red_glow) { hill(B, x, z, r, h, P.flesh, seed, { amp: 0.03 }); const rr = rng(seed); for (let k = 0; k < 5; k++) { const a = rr() * 6.28; B.add({ col: cracks, emi: true }, new THREE.BoxGeometry(0.12, 0.006, 0.012), T(x + Math.cos(a) * r * 0.5, h * 0.55, z + Math.sin(a) * r * 0.5, 0.4, a, 0)); } }
function crystalShell(B, g, x, z, n, col, seed) { const rr = rng(seed); for (let k = 0; k < n; k++) { const a = rr() * 6.28, d = rr() * 0.15; B.add({ col, emi: true }, new THREE.OctahedronGeometry(0.06 + rr() * 0.05, 0), T(x + Math.cos(a) * d, 0.08 + rr() * 0.12, z + Math.sin(a) * d, rr(), rr(), 0, 0.7, 1.6, 0.7)); } const h = halo(col, 0.9, 'eye'); h.position.set(x, 0.15, z); g.add(h); }
function stoneMen(B, n, r, seed) { const rr = rng(seed); for (let k = 0; k < n; k++) { const a = k / n * 6.28 + rr() * 0.3; statue(B, Math.cos(a) * r, 0, Math.sin(a) * r, -a + Math.PI / 2, C.stone2); } }
function web(B, x, y, z, r) { for (let k = 0; k < 8; k++) { const a = k / 8 * 6.28; B.add(0xe8e4f0, new THREE.BoxGeometry(r, 0.004, 0.004), T(x + Math.cos(a) * r / 2, y + Math.sin(a) * r / 2, z, 0, 0, a)); } for (let k = 1; k <= 3; k++) B.add(0xe8e4f0, new THREE.TorusGeometry(r * k / 3.2, 0.003, 3, 8), T(x, y, z)); }
function spiderLegs(B, x, y, z, s) { for (const sd of [-1, 1]) for (let k = 0; k < 4; k++) { const a = sd * (0.4 + k * 0.25); B.add(C.ink, new THREE.CylinderGeometry(0.012 * s, 0.018 * s, 0.4 * s, 5), T(x + sd * 0.16 * s, y + 0.1 * s, z + (k - 1.5) * 0.06 * s, 0, 0, a)); } B.add(C.ink, new THREE.SphereGeometry(0.1 * s, 10, 8), T(x, y + 0.05 * s, z)); for (let k = 0; k < 4; k++) B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.012 * s, 6, 4), T(x - 0.03 * s + k * 0.02 * s, y + 0.1 * s, z + 0.09 * s)); }
function hands(B, x, y, z, s) { for (const sd of [-1, 1]) { B.add(C.stone2, new THREE.CylinderGeometry(0.05 * s, 0.07 * s, 0.4 * s, 8), T(x + sd * 0.14 * s, y + 0.2 * s, z, 0, 0, -sd * 0.25)); B.add(C.stone2, new THREE.BoxGeometry(0.16 * s, 0.05 * s, 0.14 * s), T(x + sd * 0.2 * s, y + 0.42 * s, z)); B.add(0x7a1420, new THREE.BoxGeometry(0.08 * s, 0.012, 0.03 * s), T(x + sd * 0.2 * s, y + 0.447 * s, z)); for (let k = 0; k < 4; k++) B.add(C.stone2, new THREE.CylinderGeometry(0.012 * s, 0.014 * s, 0.1 * s, 5), T(x + sd * 0.2 * s + (k - 1.5) * 0.035 * s, y + 0.49 * s, z - 0.04 * s)); } }
function worm(B, x, y, z, r, col = 0xeee8f0) { for (let k = 0; k < 18; k++) { const a = k / 18 * 6.28 * 1.3; B.add(col, new THREE.SphereGeometry(0.07 - k * 0.002, 10, 8), T(x + Math.cos(a) * r, y + 0.03 + k * 0.008, z + Math.sin(a) * r)); } B.add(C.ink, new THREE.SphereGeometry(0.03, 8, 6), T(x + Math.cos(6.28 * 1.3) * r, y + 0.2, z + Math.sin(6.28 * 1.3) * r)); }
function ghostFire(B, g, n, r, col, seed) { const rr = rng(seed); for (let k = 0; k < n; k++) { const a = rr() * 6.28, d = rr() * r, x = Math.cos(a) * d, z = Math.sin(a) * d; B.add({ col, emi: true }, new THREE.ConeGeometry(0.02, 0.07, 5), T(x, 0.06, z)); } const h = halo(col, 1.2, 'eye'); h.position.set(0, 0.1, 0); g.add(h); }

// ---------- 三十二处：[主格, 侧格]（侧格可空 = 只有 Whole 一件） ----------
export const NATURAL = {
	BoneReef: [(B, g, r) => { pool(B, 0, 0, 0.9, 0x2f8f9c); ribcage(B, -0.1, 0.05, 0.9, 0.5); giantSkull(B, g, 0.45, -0.1, -0.25, 0.9, 0.9); tentacles(B, 5, 0.3, 0.3, 0x4a2a4a, 3, 0.05); for (let k = 0; k < 8; k++) F.coral(B, (r() - .5) * 1.4, 0, (r() - .5) * 1.2, r, 1.3); },
		(B, g, r) => { pool(B, 0, 0, 0.9, 0x2f8f9c); for (let k = 0; k < 12; k++) { const x = (r() - .5) * 1.5, z = (r() - .5) * 1.4; if (inHex(x, z)) F.coral(B, x, 0, z, r, 1.5); } mesa(B, 0.2, 0.1, 0.25, 0.08, [0xe8708a, 0xf0964a], 4); }],
	RotMarsh: [(B, g, r) => { pool(B, 0, 0, 0.75, 0x6a8a3a, { emi: false }); pool(B, 0, 0, 0.4, 0x9ae05a, { emi: true }); fleshMound(B, 0.2, -0.2, 0.32, 0.4, 5, 0x9ae05a); fleshMound(B, -0.3, 0.1, 0.22, 0.28, 6, 0x9ae05a); for (let k = 0; k < 6; k++) F.reeds(B, (r() - .5) * 1.4, 0, (r() - .5) * 1.4, r, 1.2); },
		(B, g, r) => { pool(B, 0, 0, 0.6, 0x4f6a5a); for (let k = 0; k < 10; k++) { const x = (r() - .5) * 1.5, z = (r() - .5) * 1.4; if (inHex(x, z)) F.reeds(B, x, 0, z, r, 1.2); } for (let k = 0; k < 4; k++) F.lilies(B, (r() - .5) * 0.8, 0, (r() - .5) * 0.8, r); }],
	SaltBone: [(B, g, r) => { for (let k = 0; k < 3; k++) B.add(P.salt[k % 2], new THREE.TorusGeometry(0.35 + k * 0.18, 0.04, 5, 30), T(0, 0.02, 0, Math.PI / 2, 0, 0)); hill(B, 0, -0.05, 0.22, 0.42, P.salt, 7); giantSkull(B, g, 0, 0.38, -0.05, 0.6, 0, 0xffe080); ribcage(B, 0, 0.12, 0.45, 0, P.salt[1]); },
		(B, g, r) => { for (let k = 0; k < 7; k++) { const x = (r() - .5) * 1.4, z = (r() - .5) * 1.3; if (!inHex(x, z)) continue; rock(B, x, z, [[0.05, 0], [0.04, 0.12], [0.14, 0.2], [0.1, 0.26], [0, 0.27]], P.salt, k + 8); } }],
	WombHills: [(B, g, r) => { fleshMound(B, -0.22, 0, 0.42, 0.55, 9); fleshMound(B, 0.25, -0.05, 0.38, 0.5, 10); B.add({ col: C.red_glow, emi: true }, new THREE.BoxGeometry(0.03, 0.2, 0.25), T(0.02, 0.12, 0)); tentacles(B, 4, 0.7, 0.25, 0x6a3a4a, 11); },
		(B, g, r) => { for (let k = 0; k < 6; k++) { const x = (r() - .5) * 1.3, z = (r() - .5) * 1.2; if (inHex(x, z, 0.8)) hill(B, x, z, 0.22, 0.3, [0x8a6234, 0x6a4a28], k + 12); } }],
	ScaleSands: [(B, g, r) => { for (let k = 0; k < 9; k++) { const a = k * 0.7, d = 0.15 + k * 0.06; B.add(k % 2 ? 0x4f8a3a : 0x3a6a2e, new THREE.SphereGeometry(0.1 - k * 0.004, 10, 8), T(Math.cos(a) * d, 0.04, Math.sin(a) * d, 0, 0, 0, 1.3, 0.7, 1)); } B.add(0x4f8a3a, new THREE.SphereGeometry(0.12, 12, 10), T(0.6, 0.3, 0.2, 0, 0, 0, 1.4, 0.9, 1)); B.add(0x4f8a3a, new THREE.CylinderGeometry(0.07, 0.09, 0.3, 10), T(0.55, 0.15, 0.2, 0, 0, 0.3)); for (const sd of [-1, 1]) B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.02, 6, 4), T(0.7, 0.34, 0.2 + sd * 0.06)); for (let k = 0; k < 4; k++) B.add(P.sand[k % 2], new THREE.TorusGeometry(0.3 + k * 0.15, 0.02, 4, 30, 2.5), T(-0.1, 0.01, 0, Math.PI / 2, 0, k)); },
		(B, g, r) => { for (let k = 0; k < 5; k++) mesa(B, -0.6 + k * 0.3, (k % 2 ? 0.2 : -0.25), 0.18, 0.06 + k * 0.02, [0xe6d2a0, 0x4f8a3a], k + 14); }],
	ScoredVale: [(B, g, r) => { for (let k = 0; k < 4; k++) B.add({ col: 0xff6a3a, emi: true }, new THREE.TorusGeometry(0.15 + k * 0.15, 0.008, 3, 6), T(0, 0.01, 0, Math.PI / 2, 0, k * 0.5)); fleshMound(B, 0, 0, 0.22, 0.3, 15); for (let k = 0; k < 6; k++) { const a = k / 6 * 6.28; bigEye(B, g, Math.cos(a) * 0.15, 0.2, Math.sin(a) * 0.15, 0.03, a + Math.PI / 2); } for (let k = 0; k < 3; k++) { const a = k * 2.1 + 0.4; mesa(B, Math.cos(a) * 0.65, Math.sin(a) * 0.6, 0.12, 0.35, P.red, k + 16); eyeSigil(B, g, Math.cos(a) * 0.65, 0.2, Math.sin(a) * 0.6 + 0.12, 0, 0.35, false); } },
		(B, g, r) => { for (let k = 0; k < 6; k++) { const x = (r() - .5) * 1.4, z = (r() - .5) * 1.2; if (inHex(x, z, 0.8)) { mesa(B, x, z, 0.12, 0.2 + r() * 0.15, P.red, k + 18); runeRing(B, x, 0.005, z + 0.16, 0.06); } } }],
	TearLake: [(B, g, r) => { pool(B, 0, 0, 0.85, 0xea9cb0); hill(B, 0, 0, 0.2, 0.12, P.salt, 19); statue(B, 0, 0.1, 0, 0, 0x4f8a8a); for (let k = 0; k < 5; k++) { const a = k * 1.25; rock(B, Math.cos(a) * 0.5, Math.sin(a) * 0.45, [[0.06, 0], [0.04, 0.2], [0.01, 0.42]], P.salt, k + 20, { seg: 6 }); } },
		(B, g, r) => { pool(B, 0, 0, 0.85, 0xea9cb0); for (let k = 0; k < 8; k++) hill(B, (r() - .5) * 1.2, (r() - .5) * 1.1, 0.1, 0.08, P.salt, k + 22); }],
	RiftCliff: [(B, g, r) => { mesa(B, -0.3, 0, 0.62, 0.55, P.chalk, 23, { sz: 1.2 }); B.add(C.ink, new THREE.SphereGeometry(0.18, 12, 10), T(0.22, 0.28, 0, 0, 0, 0, 0.8, 1, 1)); worm(B, 0.35, 0.1, 0, 0.18, 0x9a6a7a); },
		(B, g, r) => { mesa(B, -0.25, 0, 0.66, 0.5, P.chalk, 24, { sz: 1.25 }); trees(B, 4, 0.1, 0.5, 25, 'decid', 0.5, (x) => x > -0.05); }],
	LoneEye: [(B, g, r) => { mesa(B, 0, 0, 0.62, 0.45, P.red, 26, { sx: 1.3, sz: 0.85 }); bigEye(B, g, 0, 0.32, 0.5, 0.12, 0, 0xffc040, 0.55); stoneMen(B, 8, 0.85, 27); }, null],
	SpineMesa: [(B, g, r) => { mesa(B, 0, 0, 0.7, 0.55, P.granite, 28, { sz: 0.9 }); spine(B, -0.55, 0, 0.55, 0, 0.6, 9, 1.4); waterfall(B, 0.4, 0.55, 0.62, 0.5); trees(B, 6, 0.75, 0.92, 29, 'jungle'); },
		(B, g, r) => { mesa(B, 0, 0, 0.7, 0.55, P.granite, 30, { sz: 0.9 }); trees(B, 7, 0.1, 0.55, 31, 'jungle', 0.55); }],
	CrownVale: [(B, g, r) => { dome(B, 0, -0.1, 0.55, 0.7, P.granite, 32, { sx: 1.2 }); B.add({ col: 0xb070ff, emi: true }, new THREE.BoxGeometry(0.4, 0.04, 0.02), T(0, 0.45, 0.4)); for (let k = 0; k < 7; k++) { const a = k / 7 * Math.PI; B.add(P.granite[2], new THREE.ConeGeometry(0.04, 0.25, 5), T(Math.cos(a) * 0.3, 0.75, -0.1 + Math.sin(a) * 0.15 - 0.1)); } trees(B, 5, 0.6, 0.9, 33); },
		(B, g, r) => { dome(B, 0.15, -0.1, 0.45, 0.55, P.granite, 34); trees(B, 7, 0.5, 0.9, 35); }],
	ThroatFjord: [(B, g, r) => { peak(B, -0.35, 0, 0.5, 0.95, P.granite, 36); B.add(C.ink, new THREE.SphereGeometry(0.16, 12, 10), T(-0.05, 0.12, 0, 0, 0, 0, 0.7, 1, 1)); B.add({ col: 0x1a1020, snow: false }, new THREE.PlaneGeometry(0.3, 0.6), T(0.25, 0.005, 0, -Math.PI / 2, 0, 0)); tentacles(B, 3, 0.2, 0.25, 0x2a1a24, 37); },
		(B, g, r) => { peak(B, -0.3, 0.1, 0.45, 0.85, P.granite, 38); waterfall(B, 0.0, 0.5, 0.3, 0.5, Math.PI / 2); trees(B, 3, 0.4, 0.8, 39, 'pine', 0, (x) => x > 0.2); }],
	FingerArch: [(B, g, r) => { for (const sd of [-1, 1]) rock(B, sd * 0.32, 0, [[0.14, 0], [0.11, 0.4], [0.13, 0.55]], P.red, 40 + sd, { seg: 8 }); B.add(P.red[0], new THREE.TorusGeometry(0.32, 0.08, 8, 16, Math.PI), T(0, 0.52, 0)); web(B, 0, 0.42, 0, 0.5); spiderLegs(B, 0.1, 0.78, 0.02, 1); }, null],
	RibTower: [(B, g, r) => { columns(B, 0, 0, 30, 0.28, 0.6, 0.85, P.basalt, 41); B.add(C.ink, new THREE.BoxGeometry(0.1, 0.32, 0.05), T(0, 1.0, 0)); for (let k = 0; k < 6; k++) B.add(C.stone_dk, new THREE.DodecahedronGeometry(0.04, 0), T((r() - .5) * 0.5, 1.15 + r() * 0.3, (r() - .5) * 0.5)); for (let k = 0; k < 6; k++) { const a = k / 6 * 6.28; B.add(C.bone, new THREE.TorusGeometry(0.4, 0.02, 4, 10, 1.2), T(Math.cos(a) * 0.1, 0.3, Math.sin(a) * 0.1, 0, -a, Math.PI / 2)); } }, null],
	BoneField: [(B, g, r) => { for (let k = 0; k < 3; k++) peak(B, -0.35 + k * 0.32, -0.35, 0.18, 0.7 + (k % 2) * 0.15, P.granite, k + 42, { seg: 6 }); for (let k = 0; k < 14; k++) skull(B, (r() - .5) * 1.3, 0, 0.1 + (r() - .3) * 0.6, r() * 3, 1.4); ghostFire(B, g, 10, 0.7, 0x5ae0c0, 44); },
		(B, g, r) => { peak(B, 0, -0.1, 0.4, 0.75, P.granite, 45, { seg: 7 }); for (let k = 0; k < 6; k++) skull(B, (r() - .5) * 1.2, 0, 0.3 + r() * 0.3, r() * 3, 1.2); }],
	GoldHusk: [(B, g, r) => { for (let k = 0; k < 4; k++) B.add(k % 2 ? GOLD : 0xc8a050, new THREE.BoxGeometry(0.9 - k * 0.2, 0.12, 0.9 - k * 0.2), T(0, 0.06 + k * 0.12, 0)); hands(B, 0, 0.48, 0, 1.1); trees(B, 6, 0.7, 0.92, 46, 'jungle'); },
		(B, g, r) => { for (let k = 0; k < 4; k++) { const x = (r() - .5) * 1.2, z = (r() - .5) * 1.1; B.add(GOLD, new THREE.BoxGeometry(0.16, 0.1, 0.14), T(x, 0.05, z, 0, r(), 0.1)); } trees(B, 8, 0.1, 0.9, 47, 'jungle'); }],
	HornPeak: [(B, g, r) => { peak(B, 0, -0.05, 0.6, 1.3, [...P.granite, 0xeef0fa], 48); B.add(0x8a7a8a, new THREE.SphereGeometry(0.16, 12, 10), T(0, 0.55, 0.32, 0, 0, 0, 1.2, 1, 0.6)); B.add(0x8a7a8a, new THREE.CylinderGeometry(0.04, 0.07, 0.4, 8), T(0, 0.38, 0.45, 0.3, 0, 0)); for (const sd of [-1, 1]) { B.add(C.bone, new THREE.ConeGeometry(0.03, 0.22, 6), T(sd * 0.1, 0.42, 0.45, 0.4, 0, sd * 0.4)); B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.02, 6, 4), T(sd * 0.07, 0.6, 0.42)); } }, null],
	SkySpine: [(B, g, r) => { peak(B, 0, 0, 0.7, 1.5, [...P.granite, 0xeef0fa, 0xeef0fa], 49); bigEye(B, g, 0, 0.95, 0.32, 0.09, 0, C.red_glow); for (let k = 0; k < 6; k++) B.add(C.stone_dk, new THREE.DodecahedronGeometry(0.05, 0), T((r() - .5) * 0.7, 1.4 + r() * 0.4, (r() - .5) * 0.7)); },
		(B, g, r) => { peak(B, 0, 0, 0.62, 1.1, [...P.granite, 0xeef0fa], 50); }],
	BrokenSteps: [(B, g, r) => { columns(B, -0.2, 0, 50, 0.7, 0.05, 0.35, P.basalt, 51); pool(B, 0.15, 0, 0.25, 0x1a1020); tentacles(B, 4, 0.2, 0.4, 0x4a2a4a, 52); },
		(B, g, r) => { columns(B, -0.2, 0, 50, 0.72, 0.05, 0.3, P.basalt, 53); }],
	NeedleWood: [(B, g, r) => { for (let k = 0; k < 26; k++) { const a = r() * 6.28, d = 0.25 + r() * 0.65, x = Math.cos(a) * d, z = Math.sin(a) * d; if (inHex(x, z)) rock(B, x, z, [[0.06, 0], [0.04, 0.25], [0.005, 0.45 + r() * 0.2]], P.karst, k + 54, { seg: 5 }); } fleshMound(B, 0, 0, 0.25, 0.2, 55, 0x5ae0d0); for (let k = 0; k < 7; k++) B.add({ col: 0x8af0e0, emi: true }, new THREE.ConeGeometry(0.02, 0.25, 4), T((r() - .5) * 0.3, 0.2, (r() - .5) * 0.3, (r() - .5) * 0.8, 0, (r() - .5) * 0.8)); }, null],
	PaintedRidge: [(B, g, r) => { for (let k = 0; k < 3; k++) rock(B, -0.4 + k * 0.4, (k % 2 ? 0.2 : -0.2), [[0.32, 0], [0.25, 0.15], [0.12, 0.32], [0, 0.36]], P.danxia, k + 56, { sx: 1.4 }); crystalShell(B, g, 0.05, 0, 8, 0xb070ff, 57); },
		(B, g, r) => { for (let k = 0; k < 4; k++) rock(B, -0.5 + k * 0.33, (k % 2 ? 0.25 : -0.2), [[0.28, 0], [0.2, 0.14], [0.08, 0.26], [0, 0.28]], P.danxia, k + 58, { sx: 1.5 }); }],
	TideScar: [(B, g, r) => { mesa(B, -0.25, 0, 0.6, 0.8, [0x8a8a92, 0x6a6a72, 0x9a9aa2], 59); B.add(0x5a4a5a, new THREE.SphereGeometry(0.16, 12, 10), T(0.32, 0.35, 0, 0, 0, 0, 1.3, 0.8, 0.9)); for (const sd of [-1, 1]) B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.025, 6, 4), T(0.48, 0.4, sd * 0.06)); tentacles(B, 4, 0.2, 0.3, 0x4a2a4a, 60); },
		(B, g, r) => { mesa(B, -0.25, 0, 0.62, 0.75, [0x8a8a92, 0x6a6a72, 0x9a9aa2], 61); }],
	StillSea: [(B, g, r) => { pool(B, 0, 0, 0.85, 0x9cd8d0); pool(B, 0, 0, 0.35, 0x1a1020, { y: 0.002 }); for (let k = 0; k < 6; k++) { const a = k / 6 * 6.28; rock(B, Math.cos(a) * 0.62, Math.sin(a) * 0.55, [[0.05, 0], [0.04, 0.2], [0.03, 0.26], [0, 0.28]], P.salt, k + 62, { seg: 6 }); } },
		(B, g, r) => { pool(B, 0, 0, 0.85, 0x9cd8d0); for (let k = 0; k < 12; k++) B.add(P.salt[k % 2], new THREE.CylinderGeometry(0.05 + r() * 0.05, 0.06 + r() * 0.05, 0.02, 6), T((r() - .5) * 1.3, 0.01, (r() - .5) * 1.2)); }],
	HiddenBay: [(B, g, r) => { pool(B, 0, 0, 0.9, 0x2f8f9c); rock(B, 0, 0, [[0.16, 0], [0.12, 0.5], [0.15, 0.8], [0.08, 0.95], [0, 0.97]], P.karst, 63, { seg: 8 }); tentacleSpiral(B, 0, 0, 0, 0.18, 0.9, 2.2, 0x4a2a4a, 0.04); B.add(C.wood_dk, new THREE.BoxGeometry(0.3, 0.06, 0.1), T(0.5, 0.02, 0.3, 0, 0.6, 0.4)); },
		(B, g, r) => { pool(B, 0, 0, 0.9, 0x2f8f9c); for (let k = 0; k < 5; k++) { const a = r() * 6.28, d = r() * 0.6; rock(B, Math.cos(a) * d, Math.sin(a) * d, [[0.1, 0], [0.08, 0.4], [0.1, 0.55], [0, 0.6]], P.karst, k + 64, { seg: 7 }); } }],
	SleepEyeLake: [(B, g, r) => { pool(B, 0, 0, 0.55, 0x2cbeb0); bigEye(B, g, 0, 0.02, 0, 0.18, 0, 0x2cbeb0); tentacles(B, 5, 0.55, 0.3, 0x2a5a5a, 65); B.add(C.stone2, new THREE.BoxGeometry(0.18, 0.28, 0.04), T(-0.6, 0.14, -0.3, 0, 0.5, 0.1)); trees(B, 6, 0.7, 0.92, 66); }, null],
	WhiteTerrace: [(B, g, r) => { for (let k = 0; k < 6; k++) { mesa(B, 0, -0.05 * k, 0.8 - k * 0.12, 0.05, P.travertine, k + 67); pool(B, 0, -0.05 * k, 0.75 - k * 0.12, 0x6ad8e8, { y: 0.05 * (k + 1) - 0.004 }); } statue(B, 0, 0.3, -0.25, 0, 0x2a2228); B.add({ col: 0x2a2228, snow: false }, new THREE.PlaneGeometry(0.04, 0.3), T(0.05, 0.15, 0.3)); },
		(B, g, r) => { for (let k = 0; k < 4; k++) { mesa(B, 0.1, 0, 0.7 - k * 0.15, 0.05, P.travertine, k + 73); pool(B, 0.1, 0, 0.65 - k * 0.15, 0x6ad8e8, { y: 0.05 * (k + 1) - 0.004 }); } }],
	SpringOfReturn: [(B, g, r) => { pool(B, 0, 0, 0.5, 0x96ecde, { emi: true }); B.add(0x4f8a3a, new THREE.CylinderGeometry(0.03, 0.05, 0.4, 8), T(0, 0.2, 0)); for (let k = 0; k < 8; k++) { const a = k / 8 * 6.28; B.add(k % 2 ? 0xf0b8c8 : 0xe8708a, new THREE.SphereGeometry(0.12, 10, 6, 0, Math.PI), T(Math.cos(a) * 0.08, 0.45, Math.sin(a) * 0.08, Math.PI / 2 + 0.6, -a, 0, 1, 1.4, 0.3)); } B.add({ col: GOLD, emi: true }, new THREE.SphereGeometry(0.05, 10, 8), T(0, 0.48, 0)); const h = halo(0xffd890, 1.2, 'lamp'); h.position.set(0, 0.5, 0); g.add(h); trees(B, 6, 0.65, 0.92, 76, 'decid'); }, null],
	DormantBasin: [(B, g, r) => { hill(B, 0, 0, 0.6, 0.4, [0x3a2a24, 0x5a3a30], 77, { sx: 1.3 }); for (let k = 0; k < 6; k++) { const sd = k % 2 ? 1 : -1, z = -0.3 + Math.floor(k / 2) * 0.3; B.add(0x2a1e1a, new THREE.CylinderGeometry(0.03, 0.04, 0.4, 6), T(sd * 0.6, 0.12, z, 0, 0, sd * 1.1)); } for (let k = 0; k < 4; k++) B.add({ col: C.red_glow, emi: true }, new THREE.BoxGeometry(0.6, 0.006, 0.01), T(0, 0.3 + k * 0.02, -0.2 + k * 0.13)); },
		(B, g, r) => { for (let k = 0; k < 6; k++) { const x = (r() - .5) * 1.3, z = (r() - .5) * 1.2; if (inHex(x, z, 0.8)) rock(B, x, z, [[0.12, 0], [0.1, 0.25], [0.06, 0.35], [0, 0.37]], P.karst, k + 78, { seg: 7 }); } }],
	BurningThroat: [(B, g, r) => { rock(B, 0, 0, [[0.85, 0], [0.6, 0.35], [0.32, 0.6], [0.26, 0.62], [0.2, 0.5]], P.basalt, 79); pool(B, 0, 0, 0.22, 0x6aff5a, { emi: true, y: 0.5 }); for (let k = 0; k < 12; k++) { const a = k / 12 * 6.28; B.add(C.bone, new THREE.ConeGeometry(0.03, 0.12, 5), T(Math.cos(a) * 0.27, 0.66, Math.sin(a) * 0.27, Math.sin(a) * 0.4, 0, -Math.cos(a) * 0.4)); } B.add({ col: 0x6aff5a, emi: true }, new THREE.ConeGeometry(0.1, 0.35, 8), T(0, 0.75, 0)); const l = plight(0x6aff5a, 1.4, 4); l.position.set(0, 0.9, 0); g.add(l); }, null],
	SnowCrown: [(B, g, r) => { rock(B, 0, 0, [[0.9, 0], [0.6, 0.3], [0.32, 0.55], [0.26, 0.56], [0.2, 0.48]], [0x6a6070, 0x8a8290, 0xeef0fa, 0xeef0fa], 80); worm(B, 0, 0.5, 0, 0.22); }, null],
	EmberEye: [(B, g, r) => { hill(B, 0, 0, 0.8, 0.25, P.ice, 81, { sx: 1.1 }); B.add({ col: 0x6ad8ff, emi: true }, new THREE.SphereGeometry(0.2, 14, 8), T(0, 0.22, 0.2, 0, 0, 0, 1.6, 0.25, 0.6)); B.add({ col: 0xeefaff, emi: true }, new THREE.SphereGeometry(0.06, 10, 8), T(0, 0.24, 0.24)); const h = halo(0x6ad8ff, 1.4, 'eye'); h.position.set(0, 0.3, 0.25); g.add(h); },
		(B, g, r) => { for (let k = 0; k < 4; k++) { let x = -0.6, z = (r() - .5) * 1; for (let s = 0; s < 6; s++) { const nx = x + 0.2, nz = z + (r() - .5) * 0.2; B.add({ col: 0xff5a1a, emi: true }, new THREE.BoxGeometry(0.22, 0.02, 0.06), T((x + nx) / 2, 0.01, (z + nz) / 2, 0, -Math.atan2(nz - z, nx - x), 0)); x = nx; z = nz; } } for (let k = 0; k < 5; k++) B.add(P.ice[k % 3], new THREE.BoxGeometry(0.15, 0.1, 0.12), T((r() - .5) * 1.2, 0.05, (r() - .5) * 1.1, 0, r() * 3, 0)); }],
	MawAbyss: [(B, g, r) => { pool(B, 0, 0, 0.9, 0x1c4a6a); for (let k = 0; k < 3; k++) B.add({ col: 0xbfeef0, snow: false }, new THREE.TorusGeometry(0.15 + k * 0.15, 0.012, 3, 24, 4.5), T(0, 0.01, 0, Math.PI / 2, 0, k)); pool(B, 0, 0, 0.12, 0x0a0a14, { y: 0.004 }); for (let k = 0; k < 10; k++) { const a = k / 10 * 6.28; B.add(C.bone, new THREE.ConeGeometry(0.05, 0.3, 5), T(Math.cos(a) * 0.65, 0.12, Math.sin(a) * 0.6, Math.sin(a) * 0.35, 0, -Math.cos(a) * 0.35)); } for (let k = 0; k < 6; k++) { const a = r() * 6.28; bigEye(B, g, Math.cos(a) * 0.4, 0.05, Math.sin(a) * 0.35, 0.03, a); } },
		(B, g, r) => { pool(B, 0, 0, 0.9, 0x1c4a6a); for (let k = 0; k < 7; k++) { const a = r() * 6.28, d = 0.3 + r() * 0.5; B.add(C.bone, new THREE.ConeGeometry(0.05, 0.25, 5), T(Math.cos(a) * d, 0.1, Math.sin(a) * d, (r() - .5) * 0.5, 0, (r() - .5) * 0.5)); } }],
};

// ---------- 高台与侧壁 ----------
export const CAPS = { Grass: [0x6f8350, 0x86a062, 0x5f7346], Sand: [0xe6d2a0, 0xd8b878, 0xbca070], Marsh: [0x4f6a4a, 0x56695e, 0x6a5a40], Dry: [0xa89070, 0x8a7a5a, 0x9a8a6a], Jungle: [0x34604a, 0x2f8a6e, 0x2a4a3a], Danxia: [0xc84e3e, 0xe28c48, 0xd86a4a], White: [0xeef0ec, 0xd8dcd8, 0xe4e8e4] };
export const SKIRTS = { Marsh: [0x4a4a3a, 0x3a3a2e, 0x2e2a24], Sand: [0xd8b878, 0xbca070, 0xa8885a], Earth: [0x6a4a34, 0x5a3c2a, 0x4a3024], Rock: [0x8a8290, 0x6e6678, 0x5a5262], Granite: [0x9c94a2, 0x8a8290, 0x6e6678], Jungle: [0x4a3a2a, 0x3a2e22, 0x2a2018], Danxia: [0xeedcb4, 0xe28c48, 0xc84e3e, 0x9a3a30], White: [0xeef0ec, 0xd8dcd8, 0xc8ccc8] };
export function cap(kind) {
	const g = new THREE.Group(), B = new Batch(), r = rng(kind.length * 7), cols = CAPS[kind];
	B.add(cols[2], new THREE.CylinderGeometry(1.17, 1.17, 0.012, 6), T(0, 0.006, 0));
	for (let k = 0; k < 40; k++) { const a = r() * 6.28, d = Math.sqrt(r()) * 1.0; B.add(cols[k % 2], new THREE.CylinderGeometry(0.06 + r() * 0.1, 0.06 + r() * 0.1, 0.004, 7), T(Math.cos(a) * d, 0.013, Math.sin(a) * d, 0, r() * 3, 0, 1, 1, 0.7)); }
	B.into(g); return g;
}
export function skirt(kind) {
	const g = new THREE.Group(), B = new Batch(), bands = SKIRTS[kind], r = rng(kind.length * 11);
	bands.forEach((col, i) => { const h = 1 / bands.length; B.add(col, jitter(new THREE.BoxGeometry(0.015, h, 1.158, 1, 2, 8), 0.004, i + 3), T(0.0075, -h * (i + 0.5), 0)); });
	for (let k = 0; k < 10; k++) B.add(C.ink2, new THREE.BoxGeometry(0.004, 0.02 + r() * 0.06, 0.004), T(0.016, -0.05 - r() * 0.9, (r() - .5) * 1.1));
	B.into(g); return g;
}

/** 一处神迹的一件：part = 'Main' / 'Side' */
export function naturalWonder(id, part = 'Main', seed = 1) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed * 13 + id.length);
	const fn = NATURAL[id][part === 'Main' ? 0 : 1];
	fn(B, g, r);
	B.into(g); return g;
}
