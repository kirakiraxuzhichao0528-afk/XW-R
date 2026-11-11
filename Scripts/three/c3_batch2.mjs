// C3-9 第二批（清单第十二节，用户 2026-11-11 定）：现在能建、地图上没东西或画错位置的 10 件。
// 堤坝、水渠（改良）；寻叶所 → 招叶坛（理性之叶线 1、2 级）；测震塔、火山瞭望塔、观星塔（单级的楼）；
// 先祖石碑（祭祀线 1 级，做成一整格）；城门堡（城墙线 1 级，做成一整格）；树根浮空地块（横跨 7 格）。
// 规矩同 c3_lines.mjs。原点在格子顶面中心，+Z 朝镜头，米为单位。
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight } from './style/kit.mjs';
import {
	PH, GOLD, shade, masonryBox, masonryDrum, tiledGable, gableEnd, coneRoof, archWindow, stair, brazier, banner, mossBlob, hexBase, STONE, ASHLAR,
	eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles, FLOATERS,
} from './style/build.mjs';
import { IRON, IRON_LT, DARKWOOD, beam, lamp, taperTube, prism, flat } from './c3_parts.mjs';

const SQ3 = Math.sqrt(3), Y0 = PH + 0.006;
const BRONZE = C.bronze, LEAF = C.tree_glow, LEAF_UD = { col: LEAF, emi: true, snow: false };
const hexHalf = z => Math.min(1, (1.1547 - Math.abs(z)) * SQ3);   // 格子在 z 处的半宽
function gable(B, cx, cz, w, d, y, rise, roofCol, wallCol, o = {}) { tiledGable(B, cx, cz, 0, w, d, y, rise, roofCol, o); gableEnd(B, cx, cz, 0, w, y, rise, wallCol, d / 2 + 0.005); }
// 一片发光的叶子（菱形薄片）
function leaf(B, x, y, z, k = 1, ry = 0, rz = 0.5) { B.add(LEAF_UD, new THREE.OctahedronGeometry(1, 0), T(x, y, z, 0.3, ry, rz, 0.05 * k, 0.022 * k, 0.008 * k)); }

// ---------- 堤坝 Levee：一道横过格子的夯土长堤，朝镜头那面砌石护坡，堤顶木桩、沙袋、风灯；不要人工作 ----------
export function levee({ civ = 0x3a6fc8, seed = 201 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), y = Y0, L = 1.84, zc = 0.02;
	const sec = new THREE.Shape([v2(-0.36, 0), v2(-0.12, 0.26), v2(0.12, 0.26), v2(0.4, 0)]);   // 截面：x = 朝后的距离
	B.add(C.dirt, jitter(new THREE.ExtrudeGeometry(sec, { depth: L, bevelEnabled: false, steps: 6 }), 0.012, seed), T(-L / 2, y, zc, 0, Math.PI / 2, 0));
	B.add({ fol: 'g_temperate' }, new THREE.BoxGeometry(L - 0.04, 0.02, 0.22), T(0, y + 0.262, zc));
	// 护坡石：朝镜头的坡面上三排大小不一的石块
	for (let row = 0; row < 3; row++) for (let x = -L / 2 + 0.08; x < L / 2 - 0.05; x += 0.13 + r() * 0.05) {
		const t = (row + 0.5) / 3, s = 0.05 + r() * 0.025;
		B.add([C.stone, C.stone2, C.stone3][(r() * 3) | 0], jitter(new THREE.DodecahedronGeometry(s, 0), 0.01, seed + row * 31 + Math.round(x * 50)), T(x, y + 0.24 * (1 - t) + 0.01, zc + 0.14 + 0.24 * t, 0, r() * 3, 0, 1.2, 0.7, 1));
	}
	// 堤顶：一排木桩拉绳、沙袋、风灯；堤脚芦苇
	for (let i = 0; i < 9; i++) { const x = -0.8 + i * 0.2; B.add(DARKWOOD, new THREE.CylinderGeometry(0.014, 0.017, 0.2, 5), T(x, y + 0.36, zc + 0.08)); if (i < 8) beam(B, C.cream_sh, [x, y + 0.42, zc + 0.08], [x + 0.2, y + 0.42, zc + 0.08], 0.008); }
	for (const [x, dy] of [[-0.42, 0], [-0.33, 0], [-0.375, 0.05], [0.5, 0], [0.59, 0]]) B.add(0xc8b07a, jitter(new THREE.SphereGeometry(0.05, 8, 6), 0.006, seed + Math.round(x * 100)), T(x, y + 0.3 + dy, zc - 0.03, 0, 0, 0, 1.3, 0.6, 0.9));
	B.add(DARKWOOD, new THREE.CylinderGeometry(0.012, 0.014, 0.46, 5), T(0.08, y + 0.49, zc - 0.02));
	beam(B, DARKWOOD, [0.08, y + 0.7, zc - 0.02], [0.2, y + 0.7, zc - 0.02], 0.014);
	lamp(B, g, 0.2, y + 0.64, zc - 0.02, 0xffc070, 1.4, true);
	eyeSigil(B, g, 0.08, y + 0.52, zc - 0.005, 0, 0.45);
	for (let k = 0; k < 7; k++) { const x = -0.8 + r() * 1.6; B.add({ col: C.reed, sway: true }, new THREE.ConeGeometry(0.012, 0.16 + r() * 0.08, 4), T(x, y + 0.09, zc + 0.46 + r() * 0.08)); }
	cultBanner(B, -0.78, y + 0.26, zc, 0.4);
	void civ; B.into(g); return g;
}

// ---------- 水渠 Canal：石砌明渠横穿格子，中间一座提板水闸、一块过渠的石板 ----------
export function canal({ civ = 0x3a6fc8, seed = 211 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), y = Y0, L = 1.9, w = 0.3;
	B.add(C.soil, new THREE.BoxGeometry(L, 0.02, w + 0.2), T(0, y + 0.003, 0));
	for (const s of [-1, 1]) for (let x = -L / 2 + 0.07; x < L / 2; x += 0.15) B.add([C.stone, C.stone2, C.stone3][(r() * 3) | 0], jitter(new THREE.BoxGeometry(0.14, 0.11, 0.09), 0.008, seed + Math.round(x * 40) + s), T(x, y + 0.055, s * (w / 2 + 0.045)));
	B.add({ col: 0x3fa0b0, snow: false }, new THREE.BoxGeometry(L, 0.012, w), T(0, y + 0.06, 0));
	for (let k = 0; k < 6; k++) B.add({ col: 0xbfeee8, snow: false }, new THREE.BoxGeometry(0.1 + r() * 0.08, 0.004, 0.012), T(-0.8 + k * 0.32 + r() * 0.1, y + 0.068, (r() - 0.5) * 0.18));
	// 水闸：两根石柱、横梁、提起一半的闸板、绞盘
	for (const s of [-1, 1]) masonryBox(B, 0.1, y, s * (w / 2 + 0.06), 0.13, 0.5, 0.13, STONE, seed + s, 0.05);
	B.add(DARKWOOD, new THREE.BoxGeometry(0.1, 0.06, w + 0.34), T(0.1, y + 0.53, 0));
	B.add(C.wood, new THREE.BoxGeometry(0.035, 0.24, w - 0.02), T(0.1, y + 0.24, 0));
	for (const s of [-1, 1]) B.add(C.ink2, new THREE.CylinderGeometry(0.004, 0.004, 0.2, 3), T(0.1, y + 0.43, s * 0.08));
	B.add(IRON_LT, new THREE.TorusGeometry(0.07, 0.012, 5, 14), T(0.16, y + 0.56, 0, 0, Math.PI / 2, 0));
	for (let k = 0; k < 3; k++) B.add(IRON_LT, new THREE.BoxGeometry(0.01, 0.14, 0.012), T(0.16, y + 0.56, 0, k * Math.PI / 3, 0, 0));
	eyeSigil(B, g, 0.04, y + 0.53, 0.0, -Math.PI / 2, 0.5);
	B.add(C.stone3, jitter(new THREE.BoxGeometry(0.22, 0.035, w + 0.3), 0.006, seed + 9), T(-0.5, y + 0.125, 0));
	lamp(B, g, -0.38, y + 0.22, w / 2 + 0.1, 0xffc070, 1.2, true); B.add(DARKWOOD, new THREE.CylinderGeometry(0.01, 0.012, 0.22, 5), T(-0.38, y + 0.1, w / 2 + 0.1));
	for (let k = 0; k < 6; k++) { const s = k % 2 ? 1 : -1; B.add({ col: C.reed, sway: true }, new THREE.ConeGeometry(0.012, 0.15 + r() * 0.07, 4), T(-0.85 + r() * 1.7, y + 0.08, s * (w / 2 + 0.14 + r() * 0.06))); }
	void civ; B.into(g); return g;
}

// ---------- 理性之叶线：寻叶所 LeafSeeker（1 级）→ 招叶坛 LeafAltar（2 级） ----------
// 1 级：林边一间小石屋，屋旁四根高木杆撑起一张兜落叶的大网，网里兜着发微光的理性之叶，杆脚一筐叶子；
// 2 级：屋与网留着，网下立起一座露天圆坛，坛上悬着一团凝住的光叶（慢慢浮动），坛沿金饰、红烛
export function leafLine({ tier = 1, civ = 0x3a6fc8, seed = 221 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), y = Y0;
	hexBase(B, 0, STONE, seed);
	// 石屋（左后）
	const hx = -0.5, hz = -0.36, W = 0.5, D = 0.44, H = 0.3;
	masonryBox(B, hx, y, hz, W, H, D, STONE, seed, 0.06);
	gable(B, hx, hz, W, D, y + H, 0.26, C.slate, STONE[0], { rows: 3, t: 0.03, over: 0.05, drips: true });
	B.add(C.ink2, new THREE.BoxGeometry(0.12, 0.2, 0.02), T(hx, y + 0.1, hz + D / 2 + 0.006));
	archWindow(B, hx + W / 2 + 0.004, y + 0.1, hz, Math.PI / 2, 0.05, 0.11);
	eyeSigil(B, g, hx, y + H + 0.1, hz + D / 2 + 0.03, 0, 0.55);
	for (const s of [-1, 1]) tentacleCurl(B, hx + s * 0.02, y + H + 0.24, hz + D / 2 + 0.07, 0.7, DARKWOOD, s > 0 ? 0 : Math.PI);
	// 兜叶的网：四根高杆、杆顶横绳、下垂的网（一格格的线）
	const nx = 0.2, nz = 0.05, hw = 0.5, ph = tier >= 2 ? 1.3 : 1.0, P = [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([a, b]) => [nx + a * hw, nz + b * hw * 0.8]);
	for (const [x, z] of P) { B.add(DARKWOOD, new THREE.CylinderGeometry(0.016, 0.024, ph, 6), T(x, y + ph / 2, z)); B.add(tier >= 2 ? GOLD : C.bone, new THREE.SphereGeometry(0.028, 6, 5), T(x, y + ph + 0.02, z)); }
	for (let i = 0; i < 4; i++) beam(B, C.cream_sh, [P[i][0], y + ph - 0.03, P[i][1]], [P[(i + 1) % 4][0], y + ph - 0.03, P[(i + 1) % 4][1]], 0.01);
	const sag = (u, v) => y + ph - 0.05 - 0.2 * (1 - u * u) * (1 - v * v);
	for (let i = -3; i <= 3; i++) for (let k = -3; k < 3; k++) {
		const u = i / 3, v0 = k / 3, v1 = (k + 1) / 3;
		beam(B, C.cream_sh, [nx + u * hw, sag(u, v0), nz + v0 * hw * 0.8], [nx + u * hw, sag(u, v1), nz + v1 * hw * 0.8], 0.005);
		beam(B, C.cream_sh, [nx + v0 * hw, sag(v0, u), nz + u * hw * 0.8], [nx + v1 * hw, sag(v1, u), nz + u * hw * 0.8], 0.006);
	}
	for (let k = 0; k < 9; k++) { const u = (r() - 0.5) * 1.4, v = (r() - 0.5) * 1.4; leaf(B, nx + u * hw, sag(u, v) + 0.02, nz + v * hw * 0.8, 1 + r() * 0.5, r() * 3, r()); }
	{ const h = halo(LEAF, 0.7, 'beacon'); h.position.set(nx, y + ph - 0.2, nz); g.add(h); }
	// 杆脚：一筐叶子、红烛、邪教旗
	B.add(C.thatch_dk, new THREE.CylinderGeometry(0.08, 0.06, 0.09, 10), T(-0.42, y + 0.045, 0.38));
	for (let k = 0; k < 5; k++) leaf(B, -0.42 + (r() - 0.5) * 0.09, y + 0.1 + r() * 0.03, 0.38 + (r() - 0.5) * 0.09, 0.9, r() * 3, r());
	redCandles(B, g, -0.26, y, 0.5, 4, r, 0.9);
	cultBanner(B, 0.78, y, 0.5, 0.5);
	if (tier >= 2) {
		// 圆坛：两级石阶、坛面符阵、坛沿四盏金灯，坛上一团凝住的光叶
		masonryDrum(B, nx, y, nz, 0.34, 0.07, 16, STONE, seed + 30, 0.05);
		masonryDrum(B, nx, y + 0.07, nz, 0.26, 0.1, 16, ASHLAR, seed + 31, 0.05);
		B.add(GOLD, new THREE.TorusGeometry(0.262, 0.012, 5, 28), T(nx, y + 0.17, nz, Math.PI / 2, 0, 0));
		runeRing(B, nx, y + 0.174, nz, 0.2);
		for (let k = 0; k < 4; k++) { const a = k * Math.PI / 2 + Math.PI / 4; lamp(B, g, nx + Math.cos(a) * 0.3, y + 0.14, nz + Math.sin(a) * 0.3, LEAF, 1.2, k === 0, 'beacon'); }
		const fb = new Batch();
		for (let k = 0; k < 9; k++) { const a = k / 9 * 6.2832, rr = 0.05 + (k % 3) * 0.03; leaf(fb, Math.cos(a) * rr, (k % 3 - 1) * 0.05, Math.sin(a) * rr, 1.6, a, 0.6); }
		fb.add(LEAF_UD, new THREE.OctahedronGeometry(0.05, 0));
		const fg = new THREE.Group(); fb.into(fg, { cast: false }); fg.position.set(nx, y + 0.5, nz); fg.userData.y0 = y + 0.5; fg.userData.ph = 0.7; g.add(fg); FLOATERS.push(fg);
		const h = halo(LEAF, 0.9, 'beacon'); h.position.set(nx, y + 0.5, nz); fg.userData.halo = h; g.add(h);
		for (const s of [-1, 1]) banner(B, hx + s * 0.16, y + H - 0.02, hz + D / 2 + 0.01, civ, 1.2);
	}
	B.into(g); return g;
}

// ---------- 测震塔 QuakeTower：细高石塔，塔腰一圈铜触须口含着金珠，塔脚八只张口的铜蟾（地动仪放大成塔） ----------
export function quakeTower({ civ = 0x3a6fc8, seed = 231 } = {}) {
	const g = new THREE.Group(), B = new Batch(), y = Y0, R = 0.2, H = 1.25;
	hexBase(B, 0, STONE, seed);
	masonryDrum(B, 0, y, 0, R + 0.06, 0.1, 16, STONE, seed, 0.05);
	masonryDrum(B, 0, y, 0, R, H, 14, ASHLAR, seed + 1, 0.06);
	B.add(BRONZE, new THREE.CylinderGeometry(R + 0.03, R + 0.03, 0.09, 16), T(0, y + 0.86, 0));
	for (let k = 0; k < 8; k++) {
		const a = k / 8 * 6.2832 + 0.39, cx = Math.cos(a), cz = Math.sin(a);
		// 触须口：从铜箍伸出、向下弯，口里含一颗金珠
		taperTube(B, BRONZE, [[cx * (R + 0.02), y + 0.88, cz * (R + 0.02)], [cx * (R + 0.14), y + 0.9, cz * (R + 0.14)], [cx * (R + 0.2), y + 0.8, cz * (R + 0.2)]], 0.03, 0.022, 10, 6);
		B.add(GOLD, new THREE.SphereGeometry(0.026, 8, 6), T(cx * (R + 0.2), y + 0.765, cz * (R + 0.2)));
		// 铜蟾：扁身子、张着的嘴、两只鼓眼
		const tx = cx * 0.56, tz = cz * 0.56;
		B.add(BRONZE, new THREE.SphereGeometry(1, 8, 6), T(tx, y + 0.045, tz, 0, -a, 0, 0.075, 0.05, 0.06));
		B.add(C.ink, new THREE.SphereGeometry(1, 6, 4), T(tx - cx * 0.045, y + 0.065, tz - cz * 0.045, 0, -a, 0, 0.03, 0.02, 0.04));
		for (const s of [-1, 1]) B.add(GOLD, new THREE.SphereGeometry(0.014, 6, 4), T(tx - cx * 0.02 - cz * s * 0.035, y + 0.09, tz - cz * 0.02 + cx * s * 0.035));
	}
	for (const yy of [0.25, 0.55, 1.02]) archWindow(B, 0, y + yy, R + 0.003, 0, 0.045, 0.12, C.stone_dk);
	B.add(C.stone3, new THREE.CylinderGeometry(R + 0.06, R + 0.01, 0.04, 14), T(0, y + H + 0.02, 0));
	coneRoof(B, 0, y + H + 0.04, 0, R + 0.08, 0.42, C.slate, 12);
	eyeSigil(B, g, 0, y + 0.42, R + 0.006, 0, 0.6);
	tentacleSpiral(B, 0, y + 0.1, 0, R + 0.02, 0.7, 1.5, C.stone_dk, 0.024);
	cultBanner(B, 0.62, y, 0.42, 0.5);
	void civ; B.into(g); return g;
}

// ---------- 火山瞭望塔 VolcanoWatch：玄武岩矮方塔，垛口、塔顶烽火盆、塔侧挂警钟、朝火山的长窗 ----------
const BASALT = [0x3a3238, 0x2a2228, 0x4a4048];
export function volcanoWatch({ civ = 0x3a6fc8, seed = 241 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), y = Y0, W = 0.52, H = 0.72;
	hexBase(B, 0, BASALT, seed);
	masonryBox(B, 0, y, -0.05, W + 0.12, 0.14, W + 0.12, BASALT, seed, 0.06, 0.12, 0.08);
	masonryBox(B, 0, y, -0.05, W, H, W, BASALT, seed + 1, 0.06, 0.12, 0.08);
	B.add(BASALT[2], new THREE.BoxGeometry(W + 0.1, 0.05, W + 0.1), T(0, y + H + 0.025, -0.05));
	for (let i = 0; i < 4; i++) for (const s of [-1, 1]) { const t = -W / 2 + i * W / 3; B.add(BASALT[2], new THREE.BoxGeometry(0.08, 0.08, 0.08), T(t, y + H + 0.09, -0.05 + s * (W / 2 + 0.01))); B.add(BASALT[2], new THREE.BoxGeometry(0.08, 0.08, 0.08), T(s * (W / 2 + 0.01), y + H + 0.09, -0.05 + t)); }
	// 熔岩裂纹（发光）、长窗、门
	for (const [x, yy, len, a] of [[-0.12, 0.2, 0.2, 1.1], [-0.05, 0.36, 0.14, 0.4], [0.14, 0.5, 0.18, 1.3], [0.16, 0.16, 0.12, -0.5]]) B.add({ col: C.crystal, emi: true }, new THREE.BoxGeometry(len, 0.012, 0.006), T(x, y + yy, -0.05 + W / 2 + 0.006, 0, 0, a));
	for (const s of [-1, 1]) B.add({ col: C.win, emi: true, win: true, snow: false }, new THREE.BoxGeometry(0.03, 0.22, 0.01), T(s * 0.13, y + 0.5, -0.05 + W / 2 + 0.007));
	B.add(C.ink2, new THREE.BoxGeometry(0.13, 0.2, 0.02), T(0, y + 0.1, -0.05 + W / 2 + 0.006));
	stair(B, 0, y, -0.05 + W / 2 + 0.1, 0.18, 2, 0.03, 0.05, BASALT[2]);
	brazier(B, g, 0, y + H + 0.05, -0.05, 2.2);
	// 警钟：塔右伸出的木架下挂一口铜钟
	beam(B, DARKWOOD, [W / 2, y + H - 0.06, 0.02], [W / 2 + 0.26, y + H - 0.02, 0.02], 0.03);
	beam(B, DARKWOOD, [W / 2, y + H - 0.3, 0.02], [W / 2 + 0.2, y + H - 0.05, 0.02], 0.022);
	B.add(BRONZE, new THREE.CylinderGeometry(0.035, 0.075, 0.11, 10), T(W / 2 + 0.22, y + H - 0.12, 0.02));
	B.add(GOLD, new THREE.SphereGeometry(0.018, 6, 4), T(W / 2 + 0.22, y + H - 0.19, 0.02));
	eyeSigil(B, g, 0, y + 0.34, -0.05 + W / 2 + 0.012, 0, 0.55);
	for (let k = 0; k < 5; k++) B.add(BASALT[k % 3], jitter(new THREE.DodecahedronGeometry(0.05 + r() * 0.03, 0), 0.012, seed + k), T(-0.55 + r() * 0.2, y + 0.03, 0.3 + r() * 0.25));
	cultBanner(B, -0.5, y, -0.1, 0.52);
	void civ; B.into(g); return g;
}

// ---------- 观星塔 SkyTower（只在首都）：细高圆塔，顶上敞开的观星台，铜望远镜指天，两道金色星环，台边浮着几颗星 ----------
export function skyTower({ civ = 0x3a6fc8, seed = 251 } = {}) {
	const g = new THREE.Group(), B = new Batch(), y = Y0, R = 0.19, H = 1.5;
	hexBase(B, 0, STONE, seed);
	masonryDrum(B, 0, y, 0, R + 0.08, 0.12, 16, STONE, seed, 0.05);
	masonryDrum(B, 0, y, 0, R, H, 14, ASHLAR, seed + 1, 0.06);
	for (const yy of [0.25, 0.6, 0.95, 1.25]) archWindow(B, 0, y + yy, R + 0.003, 0, 0.045, 0.12, GOLD);
	const dr = new THREE.Shape(); dr.moveTo(-0.055, 0); dr.lineTo(-0.055, 0.12); dr.absarc(0, 0.12, 0.055, Math.PI, 0, true); dr.lineTo(0.055, 0);
	B.add(C.ink2, new THREE.ExtrudeGeometry(dr, { depth: 0.02, bevelEnabled: false, curveSegments: 6 }), T(0.12, y + 0.02, R * 0.78, 0, 0.6, 0));
	// 观星台：外挑的石盘、一圈矮栏
	B.add(C.stone3, new THREE.CylinderGeometry(R + 0.16, R + 0.02, 0.06, 16), T(0, y + H + 0.03, 0));
	for (let k = 0; k < 16; k++) { const a = k / 16 * 6.2832; B.add(GOLD, new THREE.CylinderGeometry(0.005, 0.005, 0.07, 4), T(Math.cos(a) * (R + 0.14), y + H + 0.095, Math.sin(a) * (R + 0.14))); }
	B.add(GOLD, new THREE.TorusGeometry(R + 0.14, 0.006, 4, 28), T(0, y + H + 0.13, 0, Math.PI / 2, 0, 0));
	// 望远镜（三脚架上，指向左上）与两道星环
	const ty = y + H + 0.06;
	for (let k = 0; k < 3; k++) { const a = k * 2.094; beam(B, DARKWOOD, [Math.cos(a) * 0.09, ty, Math.sin(a) * 0.09], [0, ty + 0.16, 0], 0.012); }
	B.add(BRONZE, new THREE.CylinderGeometry(0.03, 0.022, 0.34, 10), T(-0.04, ty + 0.24, 0.02, 0.2, 0, 0.75));
	B.add(GOLD, new THREE.TorusGeometry(0.031, 0.006, 4, 12), T(-0.155, ty + 0.365, 0.045, 0.2 + Math.PI / 2, 0, 0.75));
	B.add(GOLD, new THREE.TorusGeometry(0.34, 0.008, 5, 36), T(0, ty + 0.3, 0, 1.1, 0, 0.35));
	B.add(GOLD, new THREE.TorusGeometry(0.27, 0.007, 5, 32), T(0, ty + 0.3, 0, 0.5, 0.8, -0.4));
	for (let k = 0; k < 6; k++) {
		const a = k / 6 * 6.2832, fb = new Batch(); fb.add({ col: 0xfff0c0, emi: true }, new THREE.OctahedronGeometry(0.022, 0));
		const fg = new THREE.Group(); fb.into(fg, { cast: false }); const fy = ty + 0.25 + (k % 3) * 0.12; fg.position.set(Math.cos(a) * 0.36, fy, Math.sin(a) * 0.36); fg.userData.y0 = fy; fg.userData.ph = k * 1.1; g.add(fg); FLOATERS.push(fg);
		const h = halo(0xfff0c0, 0.22, 'beacon'); h.position.copy(fg.position); fg.userData.halo = h; g.add(h);
	}
	eyeSigil(B, g, 0, y + 0.44, R + 0.006, 0, 0.6);
	tentacleSpiral(B, 0, y + 0.12, 0, R + 0.03, H - 0.2, 2.4, C.stone_dk, 0.028);
	banner(B, -0.0, y + 1.2, R + 0.01, civ, 1.6);
	cultBanner(B, 0.6, y, 0.4, 0.5);
	B.into(g); return g;
}

// ---------- 先祖石碑 Monument（祭祀线 1 级，一整格）：一圈缠触须、嵌红眼的立石围着中间一块高石碑，碑前符阵、红烛、骷髅 ----------
export function monument({ civ = 0x3a6fc8, seed = 261 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), y = Y0;
	hexBase(B, 0, STONE, seed);
	for (let k = 0; k < 7; k++) {
		const a = Math.PI / 2 + (k + 0.5) / 7 * 6.2832, x = Math.cos(a) * 0.66, z = Math.sin(a) * 0.6, h = 0.42 + r() * 0.22;
		B.add([C.stone, C.stone2, C.stone3][k % 3], flat(jitter(new THREE.BoxGeometry(0.17, h, 0.11, 1, 2, 1), 0.02, seed + k)), T(x, y + h / 2, z, 0, -a + Math.PI / 2, (r() - 0.5) * 0.1));
		if (k % 2 === 0) tentacleSpiral(B, x, y + 0.03, z, 0.1, h * 0.8, 1.4, C.stone_dk, 0.018);
		if (k % 3 === 1) skull(B, x, y + h + 0.025, z, -a + Math.PI / 2, 1.1);
		mossBlob(B, x + 0.05, y + h, z, 0.04, seed + 40 + k);
	}
	// 中间的高石碑：三级石座、碑身上窄下宽、碑面刻痕与一只眼、碑顶一圈文明色布
	for (let i = 0; i < 3; i++) B.add(i % 2 ? C.stone3 : C.stone2, new THREE.CylinderGeometry(0.3 - i * 0.07, 0.32 - i * 0.07, 0.05, 8), T(0, y + 0.025 + i * 0.05, -0.08));
	B.add(C.stone3, flat(jitter(new THREE.CylinderGeometry(0.075, 0.13, 1.05, 4, 3).rotateY(Math.PI / 4), 0.012, seed + 20)), T(0, y + 0.15 + 0.525, -0.08));
	B.add(C.stone, flat(new THREE.ConeGeometry(0.075, 0.12, 4).rotateY(Math.PI / 4)), T(0, y + 1.26, -0.08));
	for (let k = 0; k < 5; k++) B.add({ col: C.red_glow, emi: true }, new THREE.BoxGeometry(0.07 - k * 0.006, 0.01, 0.005), T(0, y + 0.36 + k * 0.07, -0.08 + 0.085 - k * 0.006, 0, 0, k % 2 ? 0.5 : -0.4));
	eyeSigil(B, g, 0, y + 0.86, -0.08 + 0.066, 0, 0.7);
	B.add({ col: civ, snow: false }, new THREE.CylinderGeometry(0.085, 0.09, 0.05, 4).rotateY(Math.PI / 4), T(0, y + 1.1, -0.08));
	tentacleSpiral(B, 0, y + 0.16, -0.08, 0.13, 0.5, 1.3, C.stone_dk, 0.022);
	runeRing(B, 0, y + 0.004, 0.36, 0.2);
	redCandles(B, g, -0.2, y, 0.34, 5, r, 1); redCandles(B, g, 0.2, y, 0.34, 5, r, 1);
	B.add(C.stone2, jitter(new THREE.BoxGeometry(0.24, 0.07, 0.14), 0.008, seed + 30), T(0, y + 0.035, 0.36));
	skull(B, 0, y + 0.1, 0.36, 0, 1.2);
	{ const l = plight(C.red_glow, 0.8, 2.2); l.position.set(0, y + 0.3, 0.4); g.add(l); }
	for (const s of [-1, 1]) cultBanner(B, s * 0.42, y, 0.62, 0.55);
	B.into(g); return g;
}

// ---------- 城门堡 GateFort（城墙线 1 级，一整格）：巨石垒的门堡，正中三角减压石的大门，两座矮角楼顶着木围，墙头削尖的木桩 ----------
const CYC = [0x8a8292, 0x6e6678, 0x9c94a2];
export function gateFort({ civ = 0x3a6fc8, seed = 271 } = {}) {
	const g = new THREE.Group(), B = new Batch(), y = Y0, W = 1.5, D = 0.62, H = 0.5, zc = -0.12, fz = zc + D / 2;
	hexBase(B, 0, CYC, seed);
	masonryBox(B, 0, y, zc, W, H, D, CYC, seed, 0.09, 0.2, 0.16);
	// 大门：两根门柱、过梁、三角减压石、石上对兽、黑门洞
	for (const s of [-1, 1]) B.add(CYC[2], jitter(new THREE.BoxGeometry(0.15, 0.5, 0.18), 0.01, s), T(s * 0.21, y + 0.25, fz + 0.02));
	B.add(CYC[0], new THREE.BoxGeometry(0.62, 0.11, 0.2), T(0, y + 0.555, fz + 0.02));
	B.add(0xa8a294, new THREE.ExtrudeGeometry(new THREE.Shape([v2(-0.28, 0), v2(0.28, 0), v2(0, 0.24)]), { depth: 0.05, bevelEnabled: false }), T(0, y + 0.61, fz + 0.04));
	B.add(C.ink2, new THREE.BoxGeometry(0.27, 0.46, 0.02), T(0, y + 0.23, fz + 0.1));
	for (const s of [-1, 1]) B.add(0x7a7468, new THREE.BoxGeometry(0.045, 0.13, 0.02), T(s * 0.07, y + 0.69, fz + 0.095, 0, 0, s * 0.15));
	skull(B, 0, y + 0.58, fz + 0.13, 0, 1.5);
	eyeSigil(B, g, 0, y + 0.72, fz + 0.096, 0, 0.5);
	// 两座角楼：巨石矮塔、木围、锥顶
	for (const s of [-1, 1]) {
		const tx = s * (W / 2 - 0.1), tz = zc + 0.02;
		masonryBox(B, tx, y, tz, 0.4, 0.78, 0.5, CYC, seed + 5 + s, 0.09, 0.18, 0.14);
		B.add(DARKWOOD, new THREE.BoxGeometry(0.48, 0.14, 0.58), T(tx, y + 0.85, tz));
		for (let i = 0; i < 6; i++) B.add(C.wood, new THREE.BoxGeometry(0.012, 0.14, 0.012), T(tx - 0.2 + i * 0.08, y + 0.85, tz + 0.292));
		tiledGable(B, tx, tz, Math.PI / 2, 0.6, 0.5, y + 0.92, 0.2, C.thatch, { rows: 2, t: 0.035, over: 0.04, drips: true });
		gableEnd(B, tx, tz, Math.PI / 2, 0.6, y + 0.92, 0.2, C.wood, 0.255);
		B.add(C.ink2, new THREE.BoxGeometry(0.05, 0.14, 0.01), T(tx, y + 0.5, tz + 0.256));
		banner(B, tx, y + 0.42, tz + 0.262, civ, 2.0);
		brazier(B, g, s * 0.5, y, fz + 0.3, 1.3);
	}
	// 墙头：削尖的木桩一排
	for (let x = -0.44; x <= 0.44; x += 0.08) if (Math.abs(x) > 0.3) B.add(C.wood, new THREE.ConeGeometry(0.022, 0.2, 5), T(x, y + H + 0.1, fz - 0.05));
	for (const s of [-1, 1]) tentacleCurl(B, s * 0.33, y + 0.6, fz + 0.03, 0.9, C.stone_dk, s > 0 ? 0 : Math.PI);
	for (const s of [-1, 1]) cultBanner(B, s * 0.3, y, fz + 0.36, 0.5);
	B.into(g); return g;
}

// ---------- 树根浮空地块（地图正中 7 格，理性之树投影下）：把四周的崖壁换成倒锥形的岩土与根团，垂下发光的根须 ----------
// 原点 = 7 格那一片的中心、顶面高度。预览里 lift 是它比周围地面高多少；top = true 时连 7 格的顶面一起画（进 UE 时顶面是地块自己）
export function rootIsland({ lift = 2, top = true, seed = 281 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), R = 1.1547;
	const cells = [[0, 0]]; for (let k = 0; k < 6; k++) { const a = k * Math.PI / 3; cells.push([Math.cos(a) * 2, Math.sin(a) * 2]); }
	if (top) for (const [x, z] of cells) { B.add({ col: [0x86a062, 0x8a9a64, 0x7e9a5c][(Math.round(x + z) + 9) % 3] }, new THREE.CylinderGeometry(R * 0.999, R * 0.999, 0.04, 6), T(x, -0.02, z)); B.add(C.soil, new THREE.CylinderGeometry(R, R, 0.35, 6), T(x, -0.215, z)); }
	// 底下的岩土：每格下面一个倒锥，中间最长，合成一团
	cells.forEach(([x, z], i) => {
		const h = i ? 0.9 + r() * 0.5 : 1.75;
		B.add(i % 2 ? C.dirt : C.soil, jitter(new THREE.ConeGeometry(R * (i ? 1.0 : 1.25), h, 7, 3), 0.09, seed + i), T(x * 0.82, -0.38 - h / 2, z * 0.82, Math.PI, r() * 3, 0));
		for (let k = 0; k < 2; k++) B.add([C.stone, C.stone2, C.stone_dk][(i + k) % 3], jitter(new THREE.DodecahedronGeometry(0.22 + r() * 0.16, 0), 0.05, seed + 20 + i * 3 + k), T(x * 0.9 + (r() - 0.5) * 0.9, -0.5 - r() * 0.4, z * 0.9 + (r() - 0.5) * 0.9));
	});
	// 垂下的根须：从锥体边缘垂下，末梢发光
	for (let k = 0; k < 16; k++) {
		const a = k / 16 * 6.2832 + r() * 0.3, rr = 0.6 + r() * 2.0, len = 0.8 + r() * 1.1, x = Math.cos(a) * rr, z = Math.sin(a) * rr, y0 = -0.5 - (2.9 - rr) * 0.25;
		taperTube(B, C.tree_bark, [[x, y0, z], [x + (r() - 0.5) * 0.3, y0 - len * 0.5, z + (r() - 0.5) * 0.3], [x + (r() - 0.5) * 0.4, y0 - len, z + (r() - 0.5) * 0.4]], 0.07, 0.012, 10, 5);
		B.add({ col: LEAF, emi: true }, new THREE.SphereGeometry(0.03, 6, 5), T(x + (r() - 0.5) * 0.3, y0 - len - 0.02, z + (r() - 0.5) * 0.3));
	}
	// 边沿一圈倒挂的石笋与粗根：镜头里看得见的就是这一圈
	for (let k = 0; k < 18; k++) {
		const a = k / 18 * 6.2832, rr = 2.75 + (k % 3) * 0.12, x = Math.cos(a) * rr, z = Math.sin(a) * rr, h = 0.7 + r() * 0.9;
		B.add(k % 2 ? C.dirt : C.stone_dk, jitter(new THREE.ConeGeometry(0.42 + r() * 0.2, h, 6, 2), 0.07, seed + 80 + k), T(x, -0.36 - h / 2, z, Math.PI, r() * 3, 0));
		if (k % 2) { const len = 1.0 + r() * 0.9, ox = Math.cos(a) * 0.35, oz = Math.sin(a) * 0.35; taperTube(B, C.tree_bark, [[x + ox, -0.3, z + oz], [x + ox * 1.6, -0.3 - len * 0.5, z + oz * 1.6], [x + ox * 1.2, -0.3 - len, z + oz * 1.2]], 0.1, 0.015, 10, 5); B.add({ col: LEAF, emi: true }, new THREE.SphereGeometry(0.05, 6, 5), T(x + ox * 1.2, -0.34 - len, z + oz * 1.2)); const hh = halo(LEAF, 0.5, 'beacon'); hh.position.set(x + ox * 1.2, -0.34 - len, z + oz * 1.2); g.add(hh); }
	}
	// 四周飘着的碎石
	for (let k = 0; k < 9; k++) { const a = r() * 6.2832, rr = 3.2 + r() * 0.7; B.add(k % 2 ? C.stone2 : C.dirt, jitter(new THREE.DodecahedronGeometry(0.1 + r() * 0.14, 0), 0.04, seed + 60 + k), T(Math.cos(a) * rr, -0.3 - r() * 1.0, Math.sin(a) * rr)); }
	{ const h = halo(LEAF, 3.2, 'beacon'); h.position.set(0, -1.6, 0); g.add(h); }
	B.into(g); g.position.y = lift; const w = new THREE.Group(); w.add(g); return w;
}

// ---------- 第二批的排表（预览页读）：man = 小人站的位置，skip = 这一排前面多空几行 ----------
export const ROWS2 = [
	{ zh: '改良', sub: '第二批 · 新做', items: [
		{ id: 'Levee', zh: '堤坝', sub: '改良 · 新做', make: civ => levee({ civ }) },
		{ id: 'Canal', zh: '水渠', sub: '改良 · 新做', make: civ => canal({ civ }) },
	] },
	{ zh: '理性之叶线', sub: '第二批 · 新做', items: [
		{ id: 'LeafSeeker', zh: '寻叶所', sub: '理性之叶线 1 级 · 新做', make: civ => leafLine({ tier: 1, civ }) },
		{ id: 'LeafAltar', zh: '招叶坛', sub: '理性之叶线 2 级 · 新做', make: civ => leafLine({ tier: 2, civ }) },
	] },
	{ zh: '单级的楼', sub: '第二批 · 新做', items: [
		{ id: 'QuakeTower', zh: '测震塔', sub: '减灾 · 新做', make: civ => quakeTower({ civ }) },
		{ id: 'VolcanoWatch', zh: '火山瞭望塔', sub: '减灾 · 新做', make: civ => volcanoWatch({ civ }) },
		{ id: 'SkyTower', zh: '观星塔', sub: '只在首都 · 新做', make: civ => skyTower({ civ }) },
	] },
	{ zh: '原来画在城心上的', sub: '第二批 · 改成一整格', items: [
		{ id: 'Monument', zh: '先祖石碑', sub: '祭祀线 1 级 · 新做', make: civ => monument({ civ }) },
		{ id: 'GateFort', zh: '城墙（城门堡）', sub: '城墙线 1 级 · 新做', make: civ => gateFort({ civ }) },
	] },
	{ zh: '树根浮空地块', sub: '地图正中 7 格 · 新做', skip: 3, items: [
		{ id: 'RootIsland', zh: '树根浮空地块', sub: '横跨 7 格的一组', make: () => rootIsland({ lift: 2.4 }), col: 2, man: [3.9, 0, 1.2], wide: true },
	] },
];
