// 画风重做 · 第 1 批（DevDocs/5-Flow/Plans/方案草稿/画风重做-第1批.md，用户 2026-11-01 定）：
// 军营、铁匠街、商业区、港口、神木林、议政厅、诗人广场。市中心、圣堂、学院在 build.mjs。
// 规矩同 build.mjs：一格一座主体建筑、占格子大部分；升级是同一座变高、更细、更华丽；楼与挂件长在主体上；人类的东西规整不歪。
// 原点在格子顶面中心，+Z 朝镜头，米为单位（格子内切 1 米）。
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight, piece, FLAMES } from './kit.mjs';
import {
	PH, GOLD, shade, local, blockFace, masonryBox, masonryDrum, tiledGable, gableEnd, coneRoof, finial, archWindow, column, statue,
	obelisk, stair, brazier, banner, mossBlob, candles, hexBase, STONE, MARBLE, ASHLAR,
	eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles,
} from './build.mjs';

export const ROTORS = [];   // 会转的（水车）
const BRICK = [0x8e2a2e, 0x6e1f26, 0xa63838];
const DARKWOOD = 0x2e1a24;
const ABYSS = 0x4a2a4a;   // 水里伸出来的触须

// ---------- 共用小件 ----------
// 一段弧形路径上的竖木板墙（长屋的弓形长墙）：pts 是平面上的点，每段一排竖板
function plankWall(B, pts, y, h, col, seed) {
	const r = rng(seed);
	for (let i = 0; i < pts.length - 1; i++) {
		const [x0, z0] = pts[i], [x1, z1] = pts[i + 1], len = Math.hypot(x1 - x0, z1 - z0), ry = -Math.atan2(z1 - z0, x1 - x0), n = Math.max(1, Math.round(len / 0.055));
		for (let k = 0; k < n; k++) { const t = (k + 0.5) / n; B.add(r() < 0.5 ? col : shade(col, 0.88), new THREE.BoxGeometry(len / n - 0.004, h, 0.022), T(x0 + (x1 - x0) * t, y + h / 2, z0 + (z1 - z0) * t, 0, ry, 0)); }
	}
}
// 弧形路径上的砌石墙（一段一段 blockFace）；pts 要按外侧在左手边的方向走
function stoneWallPath(B, pts, y, h, cols, seed, course) {
	for (let i = 0; i < pts.length - 1; i++) { const [x0, z0] = pts[i], [x1, z1] = pts[i + 1], len = Math.hypot(x1 - x0, z1 - z0); blockFace(B, x0, y, z0, (x1 - x0) / len, (z1 - z0) / len, len, h, cols, seed + i, course); }
}
function crenels(B, x0, z0, x1, z1, y, n, col = C.stone3, s = 0.05) {
	for (let i = 0; i < n; i++) { const t = (i + 0.5) / n; B.add(col, new THREE.BoxGeometry(s, s, s), T(x0 + (x1 - x0) * t, y + s / 2, z0 + (z1 - z0) * t)); }
}
function shield(B, x, y, z, ry, civ, k = 1) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add({ col: civ, snow: false }, new THREE.CylinderGeometry(0.045 * k, 0.045 * k, 0.012, 12), T(0, 0, 0, Math.PI / 2, 0, 0));
	L.add(0x5a5a62, new THREE.TorusGeometry(0.045 * k, 0.005 * k, 4, 14), T(0, 0, 0.004));
	L.add({ col: C.cream, snow: false }, new THREE.SphereGeometry(1, 10, 6), T(0, 0, 0.007, 0, 0, 0, 0.03 * k, 0.016 * k, 0.003));
	L.add(C.ink, new THREE.SphereGeometry(0.008 * k, 6, 4), T(0, 0, 0.009, 0, 0, 0, 1, 1, 0.4));
}
function barrel(B, x, y, z, k = 1) {
	B.add(C.wood_lt, new THREE.CylinderGeometry(0.035 * k, 0.035 * k, 0.08 * k, 10), T(x, y + 0.04 * k, z));
	B.add(C.wood_lt, new THREE.SphereGeometry(0.04 * k, 10, 6), T(x, y + 0.04 * k, z, 0, 0, 0, 1, 0.55, 1));
	for (const dy of [0.015, 0.065]) B.add(0x4a4a50, new THREE.TorusGeometry(0.037 * k, 0.003 * k, 4, 14), T(x, y + dy * k, z, Math.PI / 2, 0, 0));
}
function crate(B, x, y, z, s, ry = 0) { B.add(C.wood_lt, new THREE.BoxGeometry(s, s, s), T(x, y + s / 2, z, 0, ry, 0)); B.add(C.wood_dk, new THREE.BoxGeometry(s * 1.02, 0.008, s * 1.02), T(x, y + s * 0.5, z, 0, ry, 0)); }
function lantern(B, g, x, y, z, col = 0xffc070) {
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.012, 0.016, 0.012, 6), T(x, y + 0.03, z));
	B.add({ col, emi: true }, new THREE.CylinderGeometry(0.018, 0.018, 0.04, 6), T(x, y, z));
	B.add(C.wood_dk, new THREE.ConeGeometry(0.022, 0.02, 6), T(x, y + 0.03, z));
	const h = halo(col, 0.3, 'lamp'); h.position.set(x, y, z); g.add(h);
}
// 草地格（神木林）：苔地、一圈矮界石
function grassBase(B, seed) {
	const r = rng(seed);
	B.add(C.stone2, new THREE.CylinderGeometry(0.98, 1.0, PH, 6).translate(0, PH / 2, 0));
	B.add({ col: 0x5f7a46 }, new THREE.CylinderGeometry(0.965, 0.965, 0.008, 6).translate(0, PH + 0.004, 0));
	for (let k = 0; k < 22; k++) { const a = k / 22 * 6.28, rr = 0.86; B.add(k % 3 ? C.stone : C.stone2, jitter(new THREE.DodecahedronGeometry(0.035 + r() * 0.015, 0), 0.01, k), T(Math.cos(a) * rr, PH + 0.02, Math.sin(a) * rr, r(), r() * 3, 0, 1, 0.8, 1)); }
	for (let k = 0; k < 9; k++) { const a = r() * 6.28, rr = 0.3 + r() * 0.5; B.add({ fol: 'shrub' }, jitter(new THREE.IcosahedronGeometry(0.04 + r() * 0.03, 1), 0.01, k), T(Math.cos(a) * rr, PH + 0.01, Math.sin(a) * rr, 0, 0, 0, 1, 0.45, 1)); }
}
// 水格（港口）：水面在格子顶面，水下石基
function waterBase(B, seed) {
	const r = rng(seed);
	B.add(0x173f4a, new THREE.CylinderGeometry(0.98, 1.0, PH - 0.02, 6).translate(0, (PH - 0.02) / 2, 0));
	B.add({ col: 0x2f8f9c, snow: false }, new THREE.CylinderGeometry(0.975, 0.975, 0.006, 6).translate(0, PH - 0.017, 0));
	for (let k = 0; k < 7; k++) { const a = r() * 6.28, rr = 0.3 + r() * 0.55; B.add({ col: 0xbfeee8, snow: false }, new THREE.TorusGeometry(0.04 + r() * 0.04, 0.004, 3, 16, 3.5), T(Math.cos(a) * rr, PH - 0.012, Math.sin(a) * rr, -Math.PI / 2, 0, r() * 6)); }
}

// ---------- 军营 Encampment ----------
// 1 档 长厅（远古）：罗弗敦 Borg 酋长长屋——弓形长墙、船形弧脊（两头翘）、草皮顶长苔挂草穗、山墙交叉龙首、墙上一排文明色圆盾、门口兵器架
// 2 档 骑士团要塞（古典）：同一座长厅下半截换成砌石、屋顶换红陶瓦，正面长出萨尔堡正门式的双塔门楼（垛口、锥顶、金鹰），右侧加马厩
export function barracks({ tier = 1, civ = 0x3a6fc8, seed = 31 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, tier >= 2 ? STONE : [0x8a7a68, C.stone2, 0x7a6a58], seed);
	const y = PH + 0.006, L = 1.36, Wd = 0.5, cz = tier >= 2 ? -0.28 : -0.12, H = tier >= 2 ? 0.34 : 0.28, base = tier >= 2 ? 0.16 : 0;
	const half = x => Wd / 2 * (1 - 0.16 * Math.pow(2 * x / L, 2));
	const N = 14, xs = Array.from({ length: N + 1 }, (_, i) => -L / 2 + i * L / N);
	const front = xs.map(x => [x, cz + half(x)]), back = xs.slice().reverse().map(x => [x, cz - half(x)]);
	if (base) { stoneWallPath(B, front, y, base, ASHLAR, seed, 0.05); stoneWallPath(B, back, y, base, ASHLAR, seed + 50, 0.05); masonryBox(B, -L / 2, y, cz, 0.04, base, half(-L / 2) * 2, ASHLAR, seed + 7, 0.05); masonryBox(B, L / 2, y, cz, 0.04, base, half(L / 2) * 2, ASHLAR, seed + 8, 0.05); B.add(ASHLAR[0], new THREE.BoxGeometry(L - 0.04, base, Wd * 0.82), T(0, y + base / 2, cz)); }
	plankWall(B, front, y + base, H - base, DARKWOOD, seed); plankWall(B, back, y + base, H - base, DARKWOOD, seed + 1);
	for (const s of [-1, 1]) plankWall(B, [[s * L / 2, cz - half(s * L / 2)], [s * L / 2, cz + half(s * L / 2)]], y + base, H - base, DARKWOOD, seed + 2);
	// 船形弧脊：每段的屋脊高度按两头翘
	const roofCol = tier >= 2 ? C.terracotta : 0x6f7f3e, rows = 12, t = 0.03, over = 0.07;
	for (let i = 0; i < rows; i++) {
		const xm = -L / 2 - 0.04 + (i + 0.5) * (L + 0.08) / rows, wv = half(Math.max(-L / 2, Math.min(L / 2, xm))) + over, rv = 0.24 + 0.1 * Math.pow(2 * xm / L, 2), a = Math.atan2(rv, wv), len = Math.hypot(rv, wv);
		for (const s of [1, -1]) {
			B.add(roofCol, new THREE.BoxGeometry((L + 0.08) / rows + 0.006, t, len), T(xm, y + H + rv / 2 + t / 2, cz + s * wv / 2, s * a, 0, 0));
			if (tier < 2) { const hh = 0.03 + r() * 0.03; B.add(shade(C.moss, 0.75), new THREE.ConeGeometry(0.014, hh, 4), T(xm, y + H - hh / 2, cz + s * wv, 0, r(), Math.PI)); }
			else B.add(shade(roofCol, 0.85), new THREE.SphereGeometry(1, 6, 3), T(xm, y + H + 0.004, cz + s * (wv - 0.005), s * a, 0, 0, (L + 0.08) / rows * 0.5, 0.012, 0.02));
		}
		B.add(shade(roofCol, 0.65), new THREE.CylinderGeometry(0.016, 0.016, (L + 0.08) / rows + 0.01, 6), T(xm, y + H + rv + t * 0.8, cz, 0, 0, Math.PI / 2));
	}
	for (const s of [-1, 1]) {   // 山墙交叉龙首
		const ex = s * (L / 2 + 0.05), ey = y + H + 0.34 + t;
		for (const k of [-1, 1]) B.add(DARKWOOD, new THREE.BoxGeometry(0.02, 0.22, 0.02), T(ex, ey, cz + k * 0.04, k * 0.5, 0, 0));
		for (const k of [-1, 1]) { B.add(DARKWOOD, new THREE.TorusGeometry(0.03, 0.009, 4, 10, Math.PI * 1.3), T(ex, ey + 0.11, cz + k * 0.09, 0, Math.PI / 2, k > 0 ? 0 : Math.PI)); B.add(tier >= 2 ? GOLD : C.occult, new THREE.SphereGeometry(0.006, 5, 4), T(ex, ey + 0.12, cz + k * 0.12)); }
	}
	if (tier < 2) for (let k = 0; k < 9; k++) { const xm = (r() - .5) * 1.1, s3 = r() < 0.5 ? 1 : -1, wv = half(xm) + 0.07, rv = 0.24 + 0.1 * Math.pow(2 * xm / L, 2), u = 0.2 + r() * 0.6; B.add(r() < 0.5 ? C.moss : C.moss_lt, jitter(new THREE.IcosahedronGeometry(0.05 + r() * 0.03, 1), 0.015, k), T(xm, y + H + rv * (1 - u) + 0.03, cz + s3 * wv * u, 0, 0, 0, 1, 0.35, 1)); }
	// 正门、圆盾、兵器架、火盆
	const fz = cz + half(0) + 0.012;
	B.add(C.ink2, new THREE.BoxGeometry(0.12, 0.2, 0.02), T(0, y + base * 0.3 + 0.1, fz));
	tiledGable(B, 0, fz + 0.05, Math.PI / 2, 0.12, 0.2, y + 0.24 + base * 0.4, 0.07, roofCol, { rows: 2, t: 0.02, over: 0.02, drips: tier < 2 });
	for (const s of [-1, 1]) B.add(DARKWOOD, new THREE.CylinderGeometry(0.012, 0.012, 0.24 + base * 0.4, 5), T(s * 0.08, y + (0.24 + base * 0.4) / 2, fz + 0.1));
	for (let k = 0; k < 10; k++) { const x = -L / 2 + 0.12 + k * (L - 0.24) / 9; if (Math.abs(x) < 0.14) continue; shield(B, x, y + base + (H - base) * 0.55, cz + half(x) + 0.018, -Math.atan2(-0.32 * x / (L * L / 4) * Wd / 2, 1) * 0, civ); }
	if (tier < 2) {
		B.add(DARKWOOD, new THREE.BoxGeometry(0.2, 0.012, 0.02), T(0.36, y + 0.16, 0.42));
		for (let k = 0; k < 5; k++) { B.add(C.wood_lt, new THREE.CylinderGeometry(0.004, 0.004, 0.28, 4), T(0.28 + k * 0.04, y + 0.14, 0.43, 0, 0, 0.12)); B.add(0x7a7a82, new THREE.ConeGeometry(0.008, 0.035, 4), T(0.28 + k * 0.04 - 0.017, y + 0.29, 0.43)); }
		brazier(B, g, -0.2, y, fz + 0.18, 1.4); brazier(B, g, 0.16, y, fz + 0.18, 1.4);
		for (let k = 0; k < 3; k++) B.add(C.wood_lt, new THREE.CylinderGeometry(0.02, 0.02, 0.12, 6), T(-0.5 + k * 0.05, y + 0.02, 0.36, Math.PI / 2, 0.3, 0));
	} else {
		// 双塔门楼（萨尔堡正门）：两座方塔夹拱门，连墙带垛口，塔顶锥顶，门楣上金鹰
		const gz = 0.42;
		for (const s of [-1, 1]) { masonryBox(B, s * 0.24, y, gz, 0.22, 0.7, 0.22, ASHLAR, seed + s * 5, 0.05); for (const yy of [0.32, 0.52]) archWindow(B, s * 0.24, y + yy, gz + 0.112, 0, 0.045, 0.1, C.stone_dk); coneRoof(B, s * 0.24, y + 0.7, gz, 0.15, 0.24, C.slate, 4); banner(B, s * 0.24, y + 0.66, gz + 0.115, civ, 2.2); }
		masonryBox(B, 0, y + 0.3, gz, 0.26, 0.2, 0.18, ASHLAR, seed + 9, 0.05);
		crenels(B, -0.13, gz + 0.07, 0.13, gz + 0.07, y + 0.5, 4);
		const arch = new THREE.Shape(); arch.moveTo(-0.09, 0); arch.lineTo(-0.09, 0.2); arch.absarc(0, 0.2, 0.09, Math.PI, 0, true); arch.lineTo(0.09, 0);
		B.add(C.ink2, new THREE.ExtrudeGeometry(arch, { depth: 0.18, bevelEnabled: false, curveSegments: 8 }), T(0, y, gz - 0.09));
		B.add(C.marble, new THREE.TorusGeometry(0.095, 0.012, 4, 12, Math.PI), T(0, y + 0.2, gz + 0.092));
		// 金鹰旗标
		B.add(DARKWOOD, new THREE.CylinderGeometry(0.006, 0.006, 0.2, 5), T(0, y + 0.6, gz));
		B.add(GOLD, new THREE.SphereGeometry(0.02, 8, 6), T(0, y + 0.72, gz));
		for (const s of [-1, 1]) B.add(GOLD, new THREE.BoxGeometry(0.07, 0.03, 0.006), T(s * 0.04, y + 0.74, gz, 0, 0, s * 0.5));
		B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.08, 0.06), T(0, y + 0.66, gz + 0.004));
		// 马厩
		const sx = 0.62, sz = 0.06;
		masonryBox(B, sx, y, sz, 0.26, 0.2, 0.36, STONE, seed + 20, 0.05);
		tiledGable(B, sx, sz, 0, 0.26, 0.36, y + 0.2, 0.12, C.terracotta, { rows: 3, t: 0.02, over: 0.03 });
		for (let k = 0; k < 2; k++) B.add(C.ink2, new THREE.BoxGeometry(0.02, 0.12, 0.1), T(sx - 0.131, y + 0.07, sz - 0.08 + k * 0.16));
		for (let k = 0; k < 2; k++) B.add(C.thatch, new THREE.CylinderGeometry(0.035, 0.035, 0.07, 10), T(sx - 0.2, y + 0.035, sz + 0.12 - k * 0.08, Math.PI / 2, 0, 0));
		brazier(B, g, -0.48, y, 0.46, 1.4); brazier(B, g, 0.46, y, 0.46, 1.4);
	}
	// 克系：船头卷成触须、门楣眼纹、红战旗、长矛顶的骷髅；古典门楼上的大眼与塔顶触须
	for (const s2 of [-1, 1]) tentacleCurl(B, s2 * (L / 2 + 0.06), y + H + 0.36, cz, 1.3, DARKWOOD, s2 > 0 ? 0 : Math.PI);
	if (tier < 2) {
		eyeSigil(B, g, 0, y + 0.3, fz + 0.012, 0, 0.6);
		cultBanner(B, -0.45, y, 0.38, 0.5); cultBanner(B, 0.62, y, 0.3, 0.5);
		for (const k of [1, 3]) skull(B, 0.28 + k * 0.04 - 0.017, y + 0.32, 0.43, 0, 0.7);
	} else {
		eyeSigil(B, g, 0, y + 0.42, 0.42 + 0.1, 0, 0.9);
		for (const s2 of [-1, 1]) tentacleCurl(B, s2 * 0.24, y + 0.94, 0.42, 0.9, C.stone_dk, s2 > 0 ? Math.PI : 0);
		cultBanner(B, -0.66, y, 0.44, 0.55);
	}
	B.into(g);
	return g;
}

// ---------- 铁匠街 Workshop ----------
// 1 档 铁匠铺（远古）：开敞的单坡锻棚（茅草顶挂草穗），棚下石砧、淬火槽、工具架；棚前两座黏土竖炉（炉口夜里红亮）、皮风箱、柴堆、矿石堆
// 2 档 大锻造坊（古典）：棚换成砖砌锻造厅、红陶瓦，正面三个拱形炉口通红，两根高砖烟囱；右前一架上射式水车（木槽引水）带动风箱（东汉杜诗水排）；竖炉留在门前、垫上砖座
function clayFurnace(B, g, x, y, z, k = 1, brickBase = false) {
	let yy = y;
	if (brickBase) { masonryDrum(B, x, y, z, 0.12 * k, 0.08, 10, BRICK, 3 + x * 10, 0.04); yy += 0.08; }
	B.add(0x9a6a48, jitter(new THREE.CylinderGeometry(0.065 * k, 0.1 * k, 0.38 * k, 10, 3), 0.008, x * 7), T(x, yy + 0.19 * k, z));
	B.add(0x5a3a2a, new THREE.TorusGeometry(0.063 * k, 0.012 * k, 4, 12), T(x, yy + 0.38 * k, z, Math.PI / 2, 0, 0));
	B.add({ col: C.ember, emi: true }, new THREE.BoxGeometry(0.045 * k, 0.05 * k, 0.02), T(x, yy + 0.04 * k, z + 0.09 * k));
	for (let i = 0; i < 3; i++) { B.add(C.bone, new THREE.ConeGeometry(0.007 * k, 0.02 * k, 4), T(x + (i - 1) * 0.015 * k, yy + 0.058 * k, z + 0.1 * k, 0, 0, Math.PI)); B.add(C.bone, new THREE.ConeGeometry(0.006 * k, 0.016 * k, 4), T(x + (i - 1) * 0.015 * k + 0.007 * k, yy + 0.022 * k, z + 0.1 * k)); }
	const h = halo(C.ember, 0.45 * k); h.position.set(x, yy + 0.06 * k, z + 0.1 * k); g.add(h);
	const l = plight(C.ember, 0.5 * k, 1.8); l.position.set(x, yy + 0.12 * k, z + 0.16 * k); g.add(l);
}
export function forge({ tier = 1, civ = 0x3a6fc8, seed = 41 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, tier >= 2 ? BRICK.concat([C.stone2]) : [0x7a6a58, C.stone2, 0x6a5a4a], seed);
	const y = PH + 0.006;
	if (tier < 2) {
		// 单坡锻棚：后高前低，盖住大半格；后面一道木板墙
		const zb = -0.62, zf = 0.22, hb = 0.58, hf = 0.38, W = 1.44;
		for (const x of [-0.7, -0.24, 0.24, 0.7]) { B.add(DARKWOOD, new THREE.CylinderGeometry(0.02, 0.024, hb, 6), T(x, y + hb / 2, zb)); B.add(DARKWOOD, new THREE.CylinderGeometry(0.02, 0.024, hf, 6), T(x, y + hf / 2, zf)); }
		const run = zf - zb + 0.16, len = Math.hypot(run, hb - hf), a = Math.atan2(hb - hf, run);
		for (let i = 0; i < 3; i++) { const t0 = i / 3, t1 = (i + 1) / 3 + 0.05, tm = (t0 + t1) / 2; B.add(i % 2 ? C.thatch : shade(C.thatch, 0.92), new THREE.BoxGeometry(W + 0.12, 0.035, len * (t1 - t0)), T(0, y + hb + 0.03 - (hb - hf) * tm, zb - 0.08 + run * tm, a, 0, 0)); }
		for (let x = -W / 2 - 0.04; x <= W / 2 + 0.04; x += 0.032) { const hh = 0.03 + r() * 0.035; B.add(C.thatch_dk, new THREE.ConeGeometry(0.013, hh, 4), T(x, y + hf - hh / 2 + 0.03, zf + 0.08, 0, r(), Math.PI)); }
		for (let k = 0; k < 5; k++) mossBlob(B, (r() - .5) * 1.2, y + hb - 0.02 - r() * 0.1, zb + 0.15 + r() * 0.5, 0.05 + r() * 0.02, seed + k);
		B.add(C.wood_dk, new THREE.BoxGeometry(W, hb - 0.05, 0.03), T(0, y + (hb - 0.05) / 2, zb - 0.01));
		for (let k = 0; k < 9; k++) B.add(DARKWOOD, new THREE.BoxGeometry(0.012, hb - 0.05, 0.034), T(-W / 2 + 0.08 + k * (W - 0.16) / 8, y + (hb - 0.05) / 2, zb - 0.008));
		// 棚下：石砧、淬火槽、工具架
		B.add(C.stone_dk, new THREE.CylinderGeometry(0.05, 0.06, 0.12, 8), T(0.05, y + 0.06, -0.3));
		B.add(0x4a4a52, new THREE.BoxGeometry(0.1, 0.04, 0.05), T(0.05, y + 0.14, -0.3)); B.add(0x4a4a52, new THREE.ConeGeometry(0.02, 0.05, 4), T(0.12, y + 0.14, -0.3, 0, 0, -Math.PI / 2));
		B.add(C.wood, new THREE.BoxGeometry(0.22, 0.08, 0.1), T(0.32, y + 0.04, -0.28)); B.add({ col: 0x2f6f7a, snow: false }, new THREE.BoxGeometry(0.2, 0.004, 0.08), T(0.32, y + 0.078, -0.28));
		B.add(C.wood, new THREE.BoxGeometry(0.3, 0.012, 0.02), T(-0.3, y + 0.3, -0.53));
		for (let k = 0; k < 5; k++) B.add(0x5a5a62, new THREE.BoxGeometry(0.01, 0.1, 0.01), T(-0.42 + k * 0.06, y + 0.24, -0.52));
		// 棚前两座黏土竖炉、风箱、柴堆、矿石堆
		clayFurnace(B, g, -0.42, y, 0.42); clayFurnace(B, g, -0.14, y, 0.48, 0.9);
		B.add(0x6a4a32, new THREE.SphereGeometry(0.06, 8, 6), T(-0.6, y + 0.04, 0.48, 0, 0, 0, 1.3, 0.55, 1)); B.add(DARKWOOD, new THREE.CylinderGeometry(0.008, 0.008, 0.14, 4), T(-0.52, y + 0.04, 0.45, 0, 0, Math.PI / 2 - 0.2));
		for (let k = 0; k < 6; k++) B.add(C.wood, new THREE.CylinderGeometry(0.02, 0.02, 0.2, 6), T(0.42 + (k % 3) * 0.045, y + 0.02 + Math.floor(k / 3) * 0.04, 0.0, Math.PI / 2, 0.1, 0));
		for (let k = 0; k < 7; k++) B.add(k % 2 ? 0x7a4030 : 0x5a3428, jitter(new THREE.DodecahedronGeometry(0.03, 0), 0.008, k), T(0.2 + (r() - .5) * 0.12, y + 0.02, 0.5 + (r() - .5) * 0.08));
	} else {
		// 砖砌锻造厅
		const hz = -0.3, hw = 1.0, hd = 0.5, hh = 0.42;
		masonryBox(B, -0.05, y, hz, hw, hh, hd, BRICK, seed, 0.04);
		for (let k = 0; k < 3; k++) {
			const x = -0.38 + k * 0.33, arch = new THREE.Shape(); arch.moveTo(-0.06, 0); arch.lineTo(-0.06, 0.12); arch.absarc(0, 0.12, 0.06, Math.PI, 0, true); arch.lineTo(0.06, 0);
			B.add({ col: C.ember, emi: true }, new THREE.ExtrudeGeometry(arch, { depth: 0.02, bevelEnabled: false, curveSegments: 6 }), T(x, y + 0.02, hz + hd / 2 - 0.006));
			B.add(C.stone3, new THREE.TorusGeometry(0.068, 0.012, 4, 10, Math.PI), T(x, y + 0.14, hz + hd / 2 + 0.008));
			const h = halo(C.ember, 0.5); h.position.set(x, y + 0.1, hz + hd / 2 + 0.05); g.add(h);
		}
		const l = plight(C.ember, 1.4, 3); l.position.set(-0.05, y + 0.2, hz + hd / 2 + 0.2); g.add(l);
		for (const s of [-1, 1]) archWindow(B, -0.05 + s * 0.3, y + 0.26, hz + hd / 2 + 0.006, 0, 0.05, 0.1, C.stone3);
		tiledGable(B, -0.05, hz, 0, hw, hd, y + hh, 0.22, C.terracotta, { rows: 4, t: 0.022, over: 0.05 });
		gableEnd(B, -0.05, hz, Math.PI / 2, hd + 0.01, y + hh, 0.22, BRICK[0], hw / 2);
		for (const x of [-0.34, 0.22]) { masonryBox(B, x, y + hh, hz - 0.08, 0.13, 1.05, 0.13, BRICK, seed + x * 10, 0.04); B.add(C.stone2, new THREE.BoxGeometry(0.17, 0.03, 0.17), T(x, y + hh + 1.065, hz - 0.08)); B.add(0x2a2224, new THREE.BoxGeometry(0.09, 0.01, 0.09), T(x, y + hh + 1.085, hz - 0.08)); finial(B, x + 0.06, y + hh + 1.08, hz - 0.02, 0.5); }
		// 水车房与上射式水车（水排）
		const wx = 0.66, wz = 0.12, wy = y + 0.33, R = 0.27;
		masonryBox(B, wx, y, wz - 0.18, 0.24, 0.3, 0.2, STONE, seed + 30, 0.05);
		tiledGable(B, wx, wz - 0.18, Math.PI / 2, 0.2, 0.24, y + 0.3, 0.1, C.terracotta, { rows: 2, t: 0.02, over: 0.03 });
		B.add(C.wood_dk, new THREE.CylinderGeometry(0.014, 0.014, 0.24, 6), T(wx, wy, wz - 0.06, Math.PI / 2, 0, 0));
		const W = new Batch();
		for (const dz of [-0.03, 0.03]) W.add(C.wood, new THREE.TorusGeometry(R, 0.012, 5, 28), T(0, 0, dz));
		for (let k = 0; k < 8; k++) for (const dz of [-0.03, 0.03]) W.add(C.wood_dk, new THREE.BoxGeometry(0.014, R * 2, 0.012), T(0, 0, dz, 0, 0, k * Math.PI / 8));
		for (let k = 0; k < 16; k++) { const a = k / 16 * 6.28; W.add(C.wood_lt, new THREE.BoxGeometry(0.06, 0.015, 0.07), T(Math.cos(a) * R, Math.sin(a) * R, 0, 0, 0, a)); }
		W.add(0x4a4a52, new THREE.CylinderGeometry(0.03, 0.03, 0.08, 10), T(0, 0, 0, Math.PI / 2, 0, 0));
		const wheel = new THREE.Group(); W.into(wheel); wheel.position.set(wx, wy, wz + 0.05); g.add(wheel); ROTORS.push(wheel);
		for (const x of [0.8, 0.94]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.01, 0.012, wy + R - y + 0.06, 5), T(x, y + (wy + R - y + 0.06) / 2, wz + 0.05));
		B.add(C.wood, new THREE.BoxGeometry(0.42, 0.04, 0.08), T(0.84, wy + R + 0.07, wz + 0.05));
		B.add({ col: 0x3fa0b0, snow: false }, new THREE.BoxGeometry(0.42, 0.006, 0.06), T(0.84, wy + R + 0.09, wz + 0.05));
		B.add({ col: 0x7fd0dc, snow: false }, new THREE.BoxGeometry(0.03, 0.12, 0.05), T(wx + 0.03, wy + R + 0.02, wz + 0.05, 0, 0, 0.3));
		// 门前：留下来的竖炉（垫砖座）、成品架挂文明色盾
		clayFurnace(B, g, -0.42, y, 0.3, 0.85, true);
		B.add(C.wood_dk, new THREE.BoxGeometry(0.3, 0.016, 0.02), T(0.05, y + 0.22, 0.38));
		for (const x of [-0.08, 0.18]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.008, 0.22, 4), T(x, y + 0.11, 0.38));
		for (let k = 0; k < 3; k++) shield(B, -0.04 + k * 0.1, y + 0.17, 0.395, 0, civ, 0.8);
		for (let k = 0; k < 5; k++) B.add(k % 2 ? 0x7a4030 : 0x5a3428, jitter(new THREE.DodecahedronGeometry(0.03, 0), 0.008, k), T(0.4 + (r() - .5) * 0.1, y + 0.02, 0.5 + (r() - .5) * 0.06));
	}
	// 克系：后墙 / 正面的眼纹、砧边红符阵、红旗；古典炉口一圈利齿、烟囱缠触须
	if (tier < 2) {
		eyeSigil(B, g, 0, y + 0.42, -0.6, 0, 0.7);
		runeRing(B, 0.05, y + 0.003, -0.3, 0.15);
		cultBanner(B, 0.74, y, 0.3, 0.5);
	} else {
		for (const x of [-0.38, -0.05, 0.28]) for (let i = 0; i < 4; i++) { B.add(C.bone, new THREE.ConeGeometry(0.009, 0.03, 4), T(x - 0.045 + i * 0.03, y + 0.19, -0.04, 0, 0, Math.PI)); B.add(C.bone, new THREE.ConeGeometry(0.008, 0.024, 4), T(x - 0.03 + i * 0.03, y + 0.03, -0.04)); }
		eyeSigil(B, g, -0.05, y + 0.34, -0.04, 0, 0.8);
		for (const x of [-0.34, 0.22]) tentacleSpiral(B, x, y + 0.42, -0.38, 0.09, 0.95, 2.2, C.stone_dk, 0.022);
		cultBanner(B, -0.66, y, 0.3, 0.55);
	}
	B.into(g);
	return g;
}

// ---------- 商业区 Commercial ----------
// 1 档 集市（远古）：一座占满格子的大布篷市棚（文明色 / 奶白条纹布顶、半圆垂边，棚下沿边货摊），前角一座市集十字碑
// 2 档 商会大厅（古典）：市棚缩到前面，后面长出图拉真市场式的两层砖砌半圆拱廊——一拱一间铺子（夜里亮灯），挂商号招牌；
// 正中一座铜绿小穹顶，门前地面换成奥斯蒂亚式马赛克
function marketCross(B, x, y, z) {
	for (let i = 0; i < 3; i++) B.add(i % 2 ? C.stone3 : C.stone2, new THREE.CylinderGeometry(0.15 - i * 0.04, 0.16 - i * 0.04, 0.03, 8), T(x, y + 0.015 + i * 0.03, z));
	B.add(C.stone3, new THREE.CylinderGeometry(0.018, 0.024, 0.34, 8), T(x, y + 0.26, z));
	B.add(C.stone3, new THREE.BoxGeometry(0.1, 0.022, 0.022), T(x, y + 0.38, z));
	B.add(C.stone3, new THREE.BoxGeometry(0.022, 0.07, 0.022), T(x, y + 0.42, z));
}
// 大布篷市棚：一排排立柱撑起一整片文明色 / 奶白相间的条纹布顶（两坡），檐口一圈半圆垂边，棚下沿边是货摊，正中留通道
function marketHall(B, g, cx, cz, W, D, civ, r, k = 1) {
	const y = PH + 0.006, ph = 0.32 * k, rise = 0.24 * k, half = D / 2 + 0.04, len = Math.hypot(half, rise), a = Math.atan2(rise, half), n = 8;
	for (const x of [-W / 2, -W / 6, W / 6, W / 2]) for (const z of [-D / 2, D / 2]) B.add(DARKWOOD, new THREE.CylinderGeometry(0.014, 0.017, ph, 6), T(cx + x, y + ph / 2, cz + z));
	for (const z of [-D / 2, D / 2]) B.add(DARKWOOD, new THREE.BoxGeometry(W + 0.06, 0.025, 0.025), T(cx, y + ph, cz + z));
	for (let i = 0; i < n; i++) {
		const xm = cx - W / 2 - 0.04 + (i + 0.5) * (W + 0.08) / n, col = i % 2 ? civ : C.cream;
		for (const s2 of [1, -1]) {
			B.add({ col, snow: true }, new THREE.BoxGeometry((W + 0.08) / n + 0.002, 0.014, len), T(xm, y + ph + rise / 2, cz + s2 * half / 2, s2 * a, 0, 0));
			B.add({ col, ds: true, snow: false }, new THREE.CircleGeometry(0.06, 10, 0, Math.PI), T(xm, y + ph - 0.002, cz + s2 * (half + 0.002), 0, s2 > 0 ? 0 : Math.PI, Math.PI));
		}
	}
	B.add(DARKWOOD, new THREE.CylinderGeometry(0.014, 0.014, W + 0.12, 6), T(cx, y + ph + rise + 0.01, cz, 0, 0, Math.PI / 2));
	for (const s2 of [-1, 1]) { B.add(DARKWOOD, new THREE.CylinderGeometry(0.006, 0.006, 0.12, 4), T(cx + s2 * (W / 2 + 0.06), y + ph + rise + 0.06, cz)); B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.08, 0.05), T(cx + s2 * (W / 2 + 0.06) + 0.04, y + ph + rise + 0.1, cz)); }
	// 棚下沿边的货摊：长台、货箱、木桶、陶罐、成匹的布
	const goods = [0xc8a050, 0x8a3a3a, 0x3a6a8a, 0x6a8a3a, 0xe0d8c0, C.terracotta];
	for (const s2 of [-1, 1]) {
		B.add(C.wood, new THREE.BoxGeometry(W * 0.36, 0.08, 0.1), T(cx + s2 * W * 0.28, y + 0.04, cz - D / 2 + 0.09));
		for (let m = 0; m < 6; m++) B.add(goods[(r() * goods.length) | 0], m % 2 ? new THREE.SphereGeometry(0.02, 6, 4) : new THREE.CylinderGeometry(0.016, 0.02, 0.04, 6), T(cx + s2 * W * 0.28 + (m - 2.5) * 0.045, y + 0.1, cz - D / 2 + 0.09));
		B.add(C.wood, new THREE.BoxGeometry(0.1, 0.08, D * 0.5), T(cx + s2 * (W / 2 - 0.08), y + 0.04, cz + 0.02));
		for (let m = 0; m < 4; m++) B.add(goods[(r() * goods.length) | 0], new THREE.CylinderGeometry(0.015, 0.015, 0.07, 6), T(cx + s2 * (W / 2 - 0.08), y + 0.095, cz - 0.08 + m * 0.07, 0, 0, Math.PI / 2));
	}
	barrel(B, cx - W / 2 + 0.06, y, cz + D / 2 - 0.05); barrel(B, cx + W / 2 - 0.08, y, cz + D / 2 - 0.08); crate(B, cx - 0.12, y, cz - 0.05, 0.07, 0.3); crate(B, cx + 0.15, y, cz + 0.05, 0.06, -0.2);
	for (const x of [-W / 4, W / 4]) lantern(B, g, cx + x, y + ph - 0.05, cz);
}
export function market({ tier = 1, civ = 0x3a6fc8, seed = 51 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, STONE, seed);
	const y = PH + 0.006, mz = 0.66;
	if (tier >= 2) {   // 马赛克地：三色同心环与菱格
		const cols = [C.terracotta, C.cream, C.ink2, 0x3f7f7a];
		for (let ring = 0; ring < 4; ring++) for (let k = 0; k < 12 + ring * 6; k++) { const a = k / (12 + ring * 6) * 6.28, rr = 0.06 + ring * 0.055; B.add(cols[(k + ring) % 4], new THREE.BoxGeometry(0.035, 0.008, 0.035), T(Math.cos(a) * rr, y + 0.008, mz + Math.sin(a) * rr, 0, -a + 0.78, 0)); }
	}
	if (tier < 2) { marketHall(B, g, 0, -0.08, 1.4, 0.9, civ, r); marketCross(B, 0.5, y, 0.58); }
	else { marketHall(B, g, 0, 0.17, 0.9, 0.46, civ, r, 0.85); marketCross(B, -0.55, y, 0.5); }
	if (tier >= 2) {
		// 铁金库式石厅（冰与火的布拉佛斯铁金库：厚重方正、几乎不加装饰——「不加装饰就是力量」）：深色石墙、阶梯平顶，
		// 正面四根巨大的方柱、窄高的金框大门，门楣上一枚刻着眼的金币
		const bz = -0.5, bw = 1.3, bd = 0.42, bh = 0.78, fzB = bz + bd / 2;
		masonryBox(B, 0, y, bz, bw, bh, bd, [C.stone_dk, 0x4a4258, 0x62586e], seed, 0.08, 0.12, 0.1);
		for (let k = 0; k < 4; k++) B.add(k ? shade(C.stone_dk, 0.92) : C.stone_dk, new THREE.BoxGeometry(bw + 0.08 - k * 0.24, 0.05, bd + 0.08 - k * 0.06), T(0, y + bh + 0.025 + k * 0.05, bz));
		for (const x of [-0.46, -0.16, 0.16, 0.46]) { B.add(0x62586e, new THREE.BoxGeometry(0.11, bh, 0.11), T(x, y + bh / 2, fzB + 0.07)); B.add(C.stone_dk, new THREE.BoxGeometry(0.14, 0.035, 0.14), T(x, y + bh - 0.017, fzB + 0.07)); B.add(GOLD, new THREE.BoxGeometry(0.115, 0.008, 0.115), T(x, y + 0.14, fzB + 0.07)); }
		B.add(C.stone_dk, new THREE.BoxGeometry(bw + 0.04, 0.07, 0.17), T(0, y + bh - 0.035, fzB + 0.07));
		B.add(C.ink2, new THREE.BoxGeometry(0.15, 0.44, 0.02), T(0, y + 0.22, fzB + 0.004));
		for (const sx of [-1, 1]) B.add(GOLD, new THREE.BoxGeometry(0.012, 0.46, 0.012), T(sx * 0.081, y + 0.23, fzB + 0.012));
		B.add(GOLD, new THREE.BoxGeometry(0.174, 0.012, 0.012), T(0, y + 0.455, fzB + 0.012));
		B.add(GOLD, new THREE.CylinderGeometry(0.1, 0.1, 0.02, 24), T(0, y + 0.6, fzB + 0.02, Math.PI / 2, 0, 0));
		eyeSigil(B, g, 0, y + 0.6, fzB + 0.034, 0, 1.1);
		for (const sx of [-1, 1]) { archWindow(B, sx * 0.31, y + 0.44, fzB + 0.004, 0, 0.04, 0.16, GOLD); cultBanner(B, sx * 0.66, y, fzB + 0.1, 0.7); }
	}
	for (const x of [-0.45, -0.15, 0.15, 0.45]) lantern(B, g, x * (tier >= 2 ? 0.6 : 1), y + (tier >= 2 ? 0.24 : 0.28), (tier >= 2 ? 0.17 + 0.23 : -0.08 + 0.45) + 0.02, C.red_glow);
	eyeSigil(B, g, tier >= 2 ? -0.55 : 0.5, y + 0.47, (tier >= 2 ? 0.5 : 0.58) + 0.015, 0, 0.5);
	B.into(g);
	return g;
}

// ---------- 港口 Harbor（建在挨着陆地的水格上）----------
// 0 档（区域刚建）：伸进水里的木栈桥、一座木架火塔、系着的小船
// 1 档 船坞（古典）：比雷埃夫斯 Zea 港式的船棚——三条斜滑道、石柱撑红陶长顶，一条上架着造了一半的桨船；后面石砌码头；
// 左后方立赫拉克勒斯塔式的方塔灯塔（三层收分、外墙绕一道坡道），顶上火盆是全图夜里最亮的点
export function harbor({ tier = 0, civ = 0x3a6fc8, seed = 61 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	waterBase(B, seed);
	const y = PH - 0.014;
	if (tier < 1) {
		for (let k = 0; k < 7; k++) { const z = -0.7 + k * 0.17; for (const s of [-1, 1]) B.add(DARKWOOD, new THREE.CylinderGeometry(0.015, 0.018, 0.16, 5), T(s * 0.1, y + 0.02, z)); }
		for (let k = 0; k < 26; k++) B.add(k % 2 ? C.wood : C.wood_lt, new THREE.BoxGeometry(0.24, 0.016, 0.042), T(0, y + 0.1, -0.74 + k * 0.045));
		for (const [x, z] of [[0, 0.42]]) {
			for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(DARKWOOD, new THREE.CylinderGeometry(0.01, 0.014, 0.42, 5), T(x + dx * 0.06, y + 0.31, z + dz * 0.06, dz * 0.08, 0, -dx * 0.08));
			B.add(C.wood, new THREE.BoxGeometry(0.16, 0.02, 0.16), T(x, y + 0.5, z));
			const b2 = new Batch(); b2.add({ col: C.ember, emi: true }, new THREE.ConeGeometry(0.04, 0.1, 6), T(x, y + 0.56, z)); const fm = new THREE.Group(); b2.into(fm, { cast: false }); g.add(fm); FLAMES.push(fm);
			B.add(0x34292e, new THREE.CylinderGeometry(0.05, 0.035, 0.03, 8), T(x, y + 0.52, z));
			const h = halo(C.ember, 0.8); h.position.set(x, y + 0.58, z); g.add(h); const l = plight(C.ember, 1.0, 3.5); l.position.set(x, y + 0.65, z); g.add(l);
		}
		boat(B, 0.32, y, 0.1, 0.3, civ);
		tentacleSpiral(B, 0.1, y - 0.02, -0.36, 0.028, 0.2, 1.3, ABYSS, 0.014); tentacleSpiral(B, -0.1, y - 0.02, 0.01, 0.028, 0.18, 1.1, ABYSS, 0.012);
		tentacleCurl(B, -0.38, y - 0.02, 0.18, 2.2, ABYSS, 0.4); tentacleCurl(B, 0.46, y - 0.02, -0.42, 1.6, ABYSS, 2.6);
		eyeSigil(B, g, 0, y + 0.44, 0.42 + 0.072, 0, 0.55);
		for (let k = 0; k < 3; k++) crate(B, -0.04 + k * 0.05, y + 0.108, -0.5 + k * 0.06, 0.045, r());
		barrel(B, 0.06, y + 0.108, -0.3, 0.9);
	} else {
		// 后面石码头
		masonryBox(B, 0, y - 0.02, -0.66, 1.3, 0.14, 0.28, STONE, seed, 0.045);
		// 三条斜滑道 + 柱廊长顶
		const xs = [-0.32, 0, 0.32], z0 = -0.52, z1 = 0.4;
		for (const x of xs) { const len = z1 - z0, a = Math.atan2(0.1, len); B.add(C.stone3, new THREE.BoxGeometry(0.22, 0.02, len), T(x, y + 0.04, (z0 + z1) / 2, a, 0, 0)); for (let k = 0; k < 7; k++) B.add(C.wood_dk, new THREE.BoxGeometry(0.2, 0.012, 0.012), T(x, y + 0.06 - k * 0.014, z0 + 0.06 + k * 0.13, a, 0, 0)); }
		for (const x of [-0.48, -0.16, 0.16, 0.48]) for (const z of [-0.5, -0.18, 0.14]) column(B, x, y, z, 0.42, 0.022, C.stone3);
		for (const x of xs) tiledGable(B, x, -0.18, Math.PI / 2, 0.82, 0.3, y + 0.42, 0.13, C.terracotta, { rows: 4, t: 0.02, over: 0.03 });
		for (const x of [-0.48, -0.16, 0.16, 0.48]) B.add(C.stone3, new THREE.BoxGeometry(0.04, 0.03, 0.82), T(x, y + 0.425, -0.18));
		trireme(B, 0, y + 0.08, -0.08, r);
		boat(B, 0.32, y, 0.55, 0.3, civ);
		// 灯塔：Dredge 式红白条纹圆塔，外廊栏杆，灯室里一只发光的红眼；塔脚水里伸出几条触须
		const lx = -0.58, lz = 0.36, H = 1.5, r0 = 0.17, r1 = 0.115, bands = 7;
		masonryDrum(B, lx, y - 0.02, lz, 0.22, 0.08, 14, STONE, seed + 9, 0.04);
		for (let i = 0; i < bands; i++) { const t0 = i / bands, t1 = (i + 1) / bands; B.add(i % 2 ? C.cream : C.terracotta, new THREE.CylinderGeometry(r0 + (r1 - r0) * t1, r0 + (r1 - r0) * t0, H / bands, 16), T(lx, y + 0.06 + H * (t0 + t1) / 2, lz)); }
		for (const yy of [0.3, 0.7, 1.1]) archWindow(B, lx, y + 0.06 + yy, lz + r0 + (r1 - r0) * yy / H + 0.004, 0, 0.032, 0.08, C.wood_dk);
		const ly = y + 0.06 + H;
		B.add(C.wood_dk, new THREE.CylinderGeometry(0.17, 0.14, 0.035, 16), T(lx, ly + 0.017, lz));
		for (let k = 0; k < 16; k++) { const a = k / 16 * 6.28; B.add(C.wood_dk, new THREE.CylinderGeometry(0.004, 0.004, 0.06, 4), T(lx + Math.cos(a) * 0.16, ly + 0.065, lz + Math.sin(a) * 0.16)); }
		B.add(C.wood_dk, new THREE.TorusGeometry(0.16, 0.005, 4, 24), T(lx, ly + 0.095, lz, Math.PI / 2, 0, 0));
		for (let k = 0; k < 8; k++) { const a = k / 8 * 6.28; B.add(C.ink2, new THREE.BoxGeometry(0.008, 0.15, 0.008), T(lx + Math.cos(a) * 0.09, ly + 0.11, lz + Math.sin(a) * 0.09)); }
		B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.06, 12, 8), T(lx, ly + 0.11, lz));
		eyeSigil(B, g, lx, ly + 0.11, lz + 0.092, 0, 0.75, false);
		B.add(C.ink2, new THREE.ConeGeometry(0.13, 0.14, 16), T(lx, ly + 0.25, lz));
		tentacleCurl(B, lx, ly + 0.31, lz, 0.6, C.ink2);
		const h = halo(C.red_glow, 2.4, 'beacon'); h.position.set(lx, ly + 0.11, lz); g.add(h); const l = plight(C.red_glow, 2.4, 7); l.position.set(lx, ly + 0.2, lz); g.add(l);
		for (const [a, k] of [[0.3, 1.8], [2.2, 2.4], [4.0, 1.6]]) tentacleCurl(B, lx + Math.cos(a) * 0.27, y - 0.02, lz + Math.sin(a) * 0.27, k, ABYSS, a + 1.2);
		tentacleSpiral(B, 0.16, y - 0.02, 0.14, 0.03, 0.4, 1.4, ABYSS, 0.014);
		cultBanner(B, -0.2, y + 0.11, -0.62, 0.45);
	}
	B.into(g);
	return g;
}
function boat(B, x, y, z, len, civ) {
	B.add(C.wood, new THREE.CapsuleGeometry(0.05, len, 2, 8).rotateX(Math.PI / 2), T(x, y + 0.02, z, 0, 0, 0, 1, 0.55, 1));
	B.add(C.wood_dk, new THREE.BoxGeometry(0.08, 0.01, len * 0.9), T(x, y + 0.045, z));
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.005, 0.005, 0.24, 4), T(x, y + 0.16, z));
	B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.12, 0.14), T(x, y + 0.18, z + 0.004, 0, Math.PI / 2, 0));
}
function trireme(B, x, y, z, r) {
	B.add(C.wood_dk, new THREE.BoxGeometry(0.03, 0.03, 0.7), T(x, y, z));
	for (let k = 0; k < 11; k++) { const zz = z - 0.3 + k * 0.06, w = 0.09 * Math.sin((k + 1) / 12 * Math.PI) + 0.02; B.add(C.wood, new THREE.TorusGeometry(w, 0.006, 4, 10, Math.PI), T(x, y + w * 0.9, zz, 0, 0, Math.PI)); }
	for (let k = 0; k < 6; k++) { const zz = z - 0.22 + k * 0.07; for (const s of [-1, 1]) B.add(C.wood_lt, new THREE.BoxGeometry(0.008, 0.035, 0.07), T(x + s * 0.075, y + 0.03, zz, 0, 0, s * 0.35)); }
	B.add(0x6a3a6a, new THREE.SphereGeometry(0.035, 10, 8), T(x, y + 0.05, z + 0.38, 0, 0, 0, 1, 1.2, 1));   // 船首像：章鱼头
	for (const s2 of [-1, 1]) tentacleCurl(B, x + s2 * 0.02, y + 0.02, z + 0.39, 0.35, 0x6a3a6a, s2 > 0 ? 0 : Math.PI);
	void r;
}

// ---------- 神木林 Preserve ----------
// 1 档 心树（远古）：一棵占满格子的多股古紫杉（福廷格尔紫杉那样裂成几股、外围一圈矮界石），枝下挂文明色祈愿布条，根间几盏小灯
// 2 档 林间隐修院（古典）：树根间长出三间斯凯利格式的蜂巢石室（干砌叠涩），树干上搭两层木平台与梯子、挂灯，一条石阶通上去
export function grove({ tier = 1, civ = 0x3a6fc8, seed = 71 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	grassBase(B, seed);
	const y = PH + 0.006, tz = -0.1;
	// 多股树干：几根拧着往上长的管子
	const trunks = 5;
	for (let s = 0; s < trunks; s++) {
		const a0 = s / trunks * 6.28, pts = [];
		for (let i = 0; i <= 8; i++) { const t = i / 8, a = a0 + t * 1.6, rr = 0.2 - t * 0.12 + (t > 0.7 ? (t - 0.7) * 0.9 : 0); pts.push(new THREE.Vector3(Math.cos(a) * rr, y + t * 1.05, tz + Math.sin(a) * rr)); }
		const curve = new THREE.CatmullRomCurve3(pts), geo = new THREE.TubeGeometry(curve, 16, 1, 7), p = geo.attributes.position;
		for (let i = 0; i < p.count; i++) { const t = Math.floor(i / 8) / 16, c = curve.getPoint(Math.min(t, 1)), k = 0.09 - t * 0.055; p.setXYZ(i, c.x + (p.getX(i) - c.x) * k, c.y + (p.getY(i) - c.y) * k, c.z + (p.getZ(i) - c.z) * k); }
		geo.computeVertexNormals(); B.add(s % 2 ? 0xe8e0d4 : 0xd6cdc0, geo);
	}
	for (let k = 0; k < 7; k++) {   // 树根像触须：从树脚贴地伸出去、末端卷起
		const a = k / 7 * 6.28 + 0.3, len = 0.42 + (k % 3) * 0.08, pts = [];
		for (let i = 0; i <= 10; i++) { const t = i / 10, d = 0.16 + t * len, curl = t > 0.75 ? (t - 0.75) * 4 : 0; pts.push(new THREE.Vector3(Math.cos(a) * d - Math.sin(a) * Math.sin(curl * 3) * 0.04, y + 0.04 - t * 0.03 + curl * 0.07, tz + Math.sin(a) * d + Math.cos(a) * Math.sin(curl * 3) * 0.04)); }
		const curve = new THREE.CatmullRomCurve3(pts), geo = new THREE.TubeGeometry(curve, 14, 1, 6), p = geo.attributes.position;
		for (let i = 0; i < p.count; i++) { const t = Math.floor(i / 7) / 14, c = curve.getPoint(Math.min(t, 1)), rr = 0.05 * (1 - t * 0.85); p.setXYZ(i, c.x + (p.getX(i) - c.x) * rr, c.y + (p.getY(i) - c.y) * rr, c.z + (p.getZ(i) - c.z) * rr); }
		geo.computeVertexNormals(); B.add(k % 2 ? 0xe8e0d4 : 0xd6cdc0, geo);
	}
	// 树冠：深绿的紫杉团
	for (let k = 0; k < 16; k++) { const a = r() * 6.28, d = Math.sqrt(r()) * 0.48, rr = 0.17 + r() * 0.1; B.add([0xb3262e, 0x8e1c28, 0xc8423a][k % 3], jitter(new THREE.IcosahedronGeometry(rr, 1), 0.04, k), T(Math.cos(a) * d, y + 0.95 + r() * 0.42 - d * 0.3, tz + Math.sin(a) * d * 0.85, 0, 0, 0, 1, 0.7, 1)); }
	// 祈愿布条、根间灯
	for (let k = 0; k < 9; k++) { const a = r() * 6.28, d = 0.35 + r() * 0.25; B.add({ col: k % 3 ? civ : C.cream, ds: true, snow: false }, new THREE.PlaneGeometry(0.025, 0.12), T(Math.cos(a) * d, y + 0.78 - r() * 0.1, tz + Math.sin(a) * d * 0.85, 0, -a, 0)); }
	for (const a of [0.6, 2.2, 3.9]) lantern(B, g, Math.cos(a) * 0.32, y + 0.05, tz + Math.sin(a) * 0.32, 0xbfffd0);
	if (tier >= 2) {
		// 蜂巢石室 ×3：一圈圈收进的干砌石环，顶上一块盖石，前面一个矮门洞
		for (const [a, k] of [[0.5, 1], [2.5, 0.9], [4.1, 0.95]]) {
			const cx = Math.cos(a) * 0.6, cz = tz + Math.sin(a) * 0.55;
			for (let i = 0; i < 6; i++) { const rr = 0.17 * k * Math.pow(1 - i / 6, 0.7) + 0.02; masonryDrum(B, cx, y + i * 0.045 * k, cz, rr, 0.045 * k, 10, [0x8a867c, 0x77736a, 0x9a958a], 90 + i + a * 10, 0.045); }
			B.add(0x77736a, new THREE.CylinderGeometry(0.03, 0.04, 0.02, 6), T(cx, y + 0.28 * k, cz));
			const da = Math.atan2(0.4 - cz, -cx);
			B.add(C.ink2, new THREE.BoxGeometry(0.06, 0.09, 0.03), T(cx + Math.cos(da) * 0.16 * k, y + 0.045, cz + Math.sin(da) * 0.16 * k, 0, -da + Math.PI / 2, 0));
			mossBlob(B, cx, y + 0.24 * k, cz, 0.05, a * 7);
		}
		// 木平台两层 + 栏杆 + 梯子 + 挂灯
		for (const [py, pr] of [[0.42, 0.34], [0.76, 0.26]]) {
			for (let k = 0; k < 14; k++) { const a = k / 14 * 6.28; B.add(k % 2 ? C.wood : C.wood_lt, new THREE.BoxGeometry(0.1, 0.014, pr * 0.46), T(Math.cos(a) * pr * 0.75, y + py, tz + Math.sin(a) * pr * 0.75, 0, -a + Math.PI / 2, 0)); }
			for (let k = 0; k < 16; k++) { const a = k / 16 * 6.28; B.add(DARKWOOD, new THREE.CylinderGeometry(0.004, 0.004, 0.06, 4), T(Math.cos(a) * pr, y + py + 0.035, tz + Math.sin(a) * pr)); }
			B.add(DARKWOOD, new THREE.TorusGeometry(pr, 0.005, 4, 24), T(0, y + py + 0.065, tz, Math.PI / 2, 0, 0));
			for (const a of [0.3, 1.9, 3.5, 5.0]) lantern(B, g, Math.cos(a) * pr, y + py - 0.04, tz + Math.sin(a) * pr, 0xffd38a);
		}
		for (const [y0, y1, a] of [[0, 0.42, 1.2], [0.42, 0.76, 1.9]]) {
			const rr = y0 ? 0.26 : 0.34, x = Math.cos(a) * rr, z = tz + Math.sin(a) * rr, h = y1 - y0;
			for (const s of [-1, 1]) B.add(C.wood_lt, new THREE.CylinderGeometry(0.005, 0.005, h + 0.06, 4), T(x + s * 0.03 * Math.sin(a), y + y0 + h / 2, z - s * 0.03 * Math.cos(a), 0.15, 0, 0));
			for (let k = 1; k < 6; k++) B.add(C.wood_lt, new THREE.BoxGeometry(0.06, 0.006, 0.006), T(x, y + y0 + k * h / 6, z, 0, -a + Math.PI / 2, 0));
		}
		// 石阶小路
		for (let k = 0; k < 5; k++) B.add(k % 2 ? C.stone : C.stone2, new THREE.BoxGeometry(0.14, 0.02 + k * 0.004, 0.08), T(0.05 + Math.sin(k) * 0.04, y + 0.01, 0.8 - k * 0.1));
		// 小钟
		B.add(DARKWOOD, new THREE.BoxGeometry(0.12, 0.012, 0.012), T(0, y + 1.0, tz + 0.27));
		B.add(0x9a7a3a, new THREE.CylinderGeometry(0.015, 0.03, 0.04, 8), T(0, y + 0.97, tz + 0.27));
	}
	// 心树的脸：两道眼缝流着红泪、张开的嘴；树下一潭黑水；枝下骨头风铃
	const fz = tz + 0.215, fy = y + 0.5;
	B.add(0xd6cdc0, new THREE.SphereGeometry(0.11, 12, 8), T(0, fy, fz - 0.06, 0, 0, 0, 1, 1.3, 0.55));
	for (const s2 of [-1, 1]) {
		B.add(C.ink, new THREE.SphereGeometry(1, 8, 6), T(s2 * 0.04, fy + 0.04, fz, 0, 0, s2 * 0.25, 0.028, 0.011, 0.012));
		B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.008, 6, 4), T(s2 * 0.04, fy + 0.04, fz + 0.006));
		B.add({ col: C.occult, emi: true }, new THREE.BoxGeometry(0.008, 0.11, 0.006), T(s2 * 0.045, fy - 0.02, fz + 0.004, 0, 0, s2 * 0.05));
	}
	B.add(C.ink, new THREE.SphereGeometry(1, 8, 6), T(0, fy - 0.06, fz, 0, 0, 0, 0.035, 0.025, 0.012));
	const hf = halo(C.red_glow, 0.3, 'eye'); hf.position.set(0, fy + 0.04, fz + 0.02); g.add(hf);
	B.add({ col: 0x120c18, snow: false }, new THREE.CylinderGeometry(0.2, 0.2, 0.008, 18), T(0.06, y + 0.006, tz + 0.48, 0, 0, 0, 1, 1, 0.7));
	B.add({ col: 0x2a2440, snow: false }, new THREE.TorusGeometry(0.12, 0.004, 3, 16, 2.2), T(0.06, y + 0.012, tz + 0.48, -Math.PI / 2, 0, 0.4));
	for (const a of [1.2, 2.9, 4.6]) { const x = Math.cos(a) * 0.42, z = tz + Math.sin(a) * 0.36; B.add(C.ink2, new THREE.CylinderGeometry(0.002, 0.002, 0.16, 3), T(x, y + 0.82, z)); for (let k = 0; k < 3; k++) B.add(C.bone, new THREE.CylinderGeometry(0.005, 0.005, 0.05, 4), T(x + (k - 1) * 0.015, y + 0.72 - k * 0.012, z)); }
	B.into(g);
	return g;
}

// 古典的四种政体建筑（第 4 批），放在议事台顶上（台顶半径约 0.44）
const CLASSICAL_POLITY = {
	// 效忠大厅（封建）：长屋大厅，正面一排效忠盾、门口一块跪石
	fealty(B, g, x, y, z, civ, seed) {
		masonryBox(B, x, y, z, 0.5, 0.2, 0.3, ASHLAR, seed + 50, 0.05);
		tiledGable(B, x, z, 0, 0.54, 0.34, y + 0.2, 0.16, C.slate, { rows: 3, t: 0.02, over: 0.03, ridge: C.stone_dk });
		for (const s of [-1, 1]) B.add(ASHLAR[0], new THREE.ExtrudeGeometry(new THREE.Shape([v2(-0.27, 0), v2(0.27, 0), v2(0, 0.16)]), { depth: 0.01, bevelEnabled: false }), T(x, y + 0.2, z + s * 0.15 - (s > 0 ? 0 : 0.01)));
		for (let k = 0; k < 5; k++) shield(B, x - 0.2 + k * 0.1, y + 0.12, z + 0.156, 0, k % 2 ? civ : C.occult, 0.8);
		B.add(C.ink2, new THREE.BoxGeometry(0.08, 0.12, 0.01), T(x, y + 0.06, z + 0.151));
		B.add(C.stone2, new THREE.BoxGeometry(0.1, 0.03, 0.06), T(x, y + 0.015, z + 0.22));
		eyeSigil(B, g, x, y + 0.27, z + 0.16, 0, 0.35);
	},
	// 神授王座（君权神授）：露天高台座，椅背一圈光环 + 触须，后面一块祭幕
	divine(B, g, x, y, z, civ, seed) {
		B.add(C.marble, new THREE.CylinderGeometry(0.22, 0.25, 0.06, 16), T(x, y + 0.03, z));
		for (let k = 0; k < 3; k++) B.add(C.marble, new THREE.BoxGeometry(0.16, 0.02, 0.04), T(x, y + 0.01 + k * 0.02, z + 0.24 - k * 0.03));
		B.add(GOLD, new THREE.BoxGeometry(0.12, 0.05, 0.1), T(x, y + 0.085, z));
		B.add(GOLD, new THREE.BoxGeometry(0.12, 0.2, 0.02), T(x, y + 0.16, z - 0.05));
		B.add(GOLD, new THREE.TorusGeometry(0.11, 0.008, 4, 24), T(x, y + 0.28, z - 0.06));
		for (let k = 0; k < 9; k++) { const a = k / 9 * Math.PI * 2; B.add(GOLD, new THREE.ConeGeometry(0.008, 0.04, 4), T(x + Math.cos(a) * 0.13, y + 0.28 + Math.sin(a) * 0.13, z - 0.06, 0, 0, a - Math.PI / 2)); }
		for (const s of [-1, 1]) tentacleCurl(B, x + s * 0.07, y + 0.1, z + 0.02, 0.5, C.stone_dk, s > 0 ? Math.PI : 0);
		B.add({ col: C.occult, ds: true, snow: false }, new THREE.PlaneGeometry(0.34, 0.36), T(x, y + 0.24, z - 0.16));
		for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.44, 5), T(x + s * 0.17, y + 0.22, z - 0.16));
		eyeSigil(B, g, x, y + 0.34, z - 0.155, 0, 0.5);
	},
	// 元老院（议会）：圆形柱廊会堂、低穹顶，柱头缠触须
	senate(B, g, x, y, z, civ, seed) {
		masonryDrum(B, x, y, z, 0.2, 0.2, 16, MARBLE, seed + 60, 0.05);
		for (let k = 0; k < 12; k++) { const a = k / 12 * 6.28; column(B, x + Math.cos(a) * 0.26, y, z + Math.sin(a) * 0.26, 0.22, 0.014); if (k % 3 === 0) tentacleSpiral(B, x + Math.cos(a) * 0.26, y, z + Math.sin(a) * 0.26, 0.02, 0.22, 1.4, C.stone_dk, 0.008); }
		B.add(C.marble, new THREE.CylinderGeometry(0.29, 0.29, 0.03, 20), T(x, y + 0.235, z));
		B.add(0x3f7f9a, new THREE.SphereGeometry(0.22, 18, 8, 0, 6.28, 0, Math.PI / 2), T(x, y + 0.25, z, 0, 0, 0, 1, 0.55, 1));
		finial(B, x, y + 0.37, z, 1);
		B.add(C.ink2, new THREE.BoxGeometry(0.07, 0.12, 0.01), T(x, y + 0.06, z + 0.2));
		for (const s of [-1, 1]) banner(B, x + s * 0.12, y + 0.2, z + 0.205, civ, 1.5);
	},
	// 贵族院（贵族）：两翼宅邸式议院，屋顶一排家徽旗
	nobles(B, g, x, y, z, civ, seed) {
		masonryBox(B, x, y, z, 0.24, 0.26, 0.24, ASHLAR, seed + 70, 0.05);
		for (const s of [-1, 1]) masonryBox(B, x + s * 0.2, y, z + 0.03, 0.16, 0.18, 0.18, ASHLAR, seed + 71 + s, 0.05);
		tiledGable(B, x, z, 0, 0.28, 0.28, y + 0.26, 0.14, C.terracotta, { rows: 3, t: 0.02, over: 0.03 });
		for (const s of [-1, 1]) tiledGable(B, x + s * 0.2, z + 0.03, Math.PI / 2, 0.2, 0.18, y + 0.18, 0.1, C.terracotta, { rows: 2, t: 0.018, over: 0.02, scallop: false });
		for (const dx of [-0.07, 0.07]) archWindow(B, x + dx, y + 0.12, z + 0.122, 0, 0.04, 0.09, C.wood_dk);
		for (let k = 0; k < 5; k++) { const fx = x - 0.28 + k * 0.14; B.add(C.wood_dk, new THREE.CylinderGeometry(0.004, 0.004, 0.16, 4), T(fx, y + 0.34, z - 0.06)); B.add({ col: [civ, C.occult, 0xd8a23a, 0x3f9a52, 0x8a4ab0][k], ds: true, snow: false }, new THREE.PlaneGeometry(0.06, 0.045), T(fx + 0.03, y + 0.39, z - 0.06)); }
		B.add(C.ink2, new THREE.BoxGeometry(0.07, 0.12, 0.01), T(x, y + 0.06, z + 0.121));
		eyeSigil(B, g, x, y + 0.22, z + 0.125, 0, 0.3);
	},
};

// ---------- 议政厅 GovernmentPlaza ----------
// 远古：冰岛议会式的议事台——三层石砌土台（顶上长草）、前面一块法律岩（讲话的大平石），台顶放本国政体的那栋
//   polity 'elder' 长老议事厅：半地穴圆厅、平木顶伸出圆木头、顶上斜出梯子；'king' 王帐：毡墙大圆帐、圆顶、文明色顶环与门篷
// 古典：台阶换方石、前面凿出普尼克斯式讲台（两侧台阶）、背后一道弧形柱廊；台顶的政体建筑第 4 批出四种，这里先放远古那栋加金饰
export function council({ tier = 1, polity = 'elder', civ = 0x3a6fc8, seed = 81 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, tier >= 2 ? MARBLE : STONE, seed);
	const y = PH + 0.006, cz = -0.08, cols = tier >= 2 ? ASHLAR : [0x8a8292, 0x6e6678, 0x9c94a2];
	const steps = [[0.82, 0.11], [0.62, 0.11], [0.44, 0.11]];
	let ty = y;
	steps.forEach(([rr, h], i) => { masonryDrum(B, 0, ty, cz, rr, h, 16, cols, seed + i, tier >= 2 ? 0.055 : 0.11); B.add(tier >= 2 ? C.marble : { col: 0x6a8a4a }, new THREE.CylinderGeometry(rr - 0.01, rr - 0.01, 0.006, 16), T(0, ty + h + 0.003, cz)); ty += h; });
	stair(B, 0, y, cz + 0.84, 0.2, 9, 0.037, 0.045, tier >= 2 ? C.marble : C.stone2);
	if (tier < 2) {
		B.add(0x8a8478, jitter(new THREE.DodecahedronGeometry(0.16, 0), 0.03, seed), T(0.42, y + 0.05, 0.56, 0, 0.4, 0, 1.3, 0.4, 0.9));
		eyeSigil(B, g, 0.42, y + 0.12, 0.66, 0, 0.5);
		for (let k = 0; k < 9; k++) { const a = Math.PI / 2 + 0.45 + k / 8 * (6.28 - 0.9), rr = 0.73, h = 0.26 + (k % 3) * 0.06; B.add(k % 2 ? 0x8a8292 : 0x9c94a2, jitter(new THREE.CylinderGeometry(0.035, 0.055, h, 4, 2), 0.01, k), T(Math.cos(a) * rr, y + 0.11 + h / 2, cz + Math.sin(a) * rr, 0, a, 0)); }
		for (const a of [2.4, 0.7]) { const x = Math.cos(a) * 0.86, z = cz + Math.sin(a) * 0.86; B.add(C.wood_dk, new THREE.CylinderGeometry(0.01, 0.012, 0.42, 5), T(x, y + 0.21, z)); lantern(B, g, x, y + 0.42, z, C.ember); }
	} else {
		// 讲台：方石台、两侧台阶、台前一对雕像
		masonryBox(B, 0.4, y, 0.55, 0.28, 0.16, 0.18, ASHLAR, seed + 30, 0.04);
		for (const s of [-1, 1]) stair(B, 0.4 + s * 0.17, y, 0.55, 0.06, 4, 0.04, 0.0001, C.marble);
		B.add(C.marble, new THREE.BoxGeometry(0.3, 0.02, 0.2), T(0.4, y + 0.17, 0.55));
		statue(B, -0.45, y, 0.55, 0.3, C.bronze);
		// 背后弧形柱廊
		const R = 0.78, a0 = Math.PI * 1.15, a1 = Math.PI * 1.85, nC = 9;
		for (let k = 0; k < nC; k++) { const a = a0 + (a1 - a0) * k / (nC - 1); column(B, Math.cos(a) * R, y, cz + Math.sin(a) * R * 0.95, 0.46, 0.022); }
		for (let k = 0; k < 16; k++) {
			const a = a0 + (a1 - a0) * (k + 0.5) / 16, seg = (a1 - a0) / 16 * R + 0.012, px = Math.cos(a) * R, pz = cz + Math.sin(a) * R * 0.95, ry = -a - Math.PI / 2;
			B.add(C.marble, new THREE.BoxGeometry(seg, 0.04, 0.08), T(px, y + 0.48, pz, 0, ry, 0));
			B.add(k % 2 ? C.terracotta : shade(C.terracotta, 0.85), new THREE.BoxGeometry(seg, 0.02, 0.14), T(px + Math.cos(a) * 0.02, y + 0.52, pz + Math.sin(a) * 0.02, 0, ry, 0).multiply(T(0, 0, 0, -0.35, 0, 0)));
		}
		B.add(GOLD, new THREE.TorusGeometry(R, 0.004, 3, 32, a1 - a0), T(0, y + 0.505, cz, Math.PI / 2, 0, 0).multiply(T(0, 0, 0, 0, 0, a0)));
		for (const a of [a0, a1]) banner(B, Math.cos(a) * R, y + 0.44, cz + Math.sin(a) * R * 0.95 + 0.03, civ, 2);
		brazier(B, g, 0.18, y, 0.62, 1.2); brazier(B, g, 0.62, y, 0.62, 1.2);
	}
	// 台顶的政体建筑（挂件 polity：进 UE 时按本国政体换）
	const PB = new Batch(), gp = piece(g, 'polity');
	if (CLASSICAL_POLITY[polity]) CLASSICAL_POLITY[polity](PB, gp, 0, ty, cz, civ, seed);
	else if (polity === 'king') {
		const x = 0, z = cz, R = 0.3, h = 0.22;
		PB.add(C.cream, new THREE.CylinderGeometry(R, R, h, 16), T(x, ty + h / 2, z));
		for (let k = 0; k < 16; k++) { const a = k / 16 * 6.28; for (const s of [-1, 1]) PB.add(C.cream_sh, new THREE.BoxGeometry(0.004, h * 1.1, 0.004), T(x + Math.cos(a) * (R + 0.002), ty + h / 2, z + Math.sin(a) * (R + 0.002), 0, -a, s * 0.45)); }
		PB.add(C.cream, new THREE.SphereGeometry(R + 0.02, 16, 6, 0, 6.28, 0, Math.PI / 2), T(x, ty + h, z, 0, 0, 0, 1, 0.55, 1));
		PB.add({ col: civ, snow: false }, new THREE.CylinderGeometry(0.09, 0.12, 0.05, 16), T(x, ty + h + 0.15, z));
		PB.add({ col: civ, snow: true }, new THREE.TorusGeometry(R + 0.012, 0.012, 4, 24), T(x, ty + h, z, Math.PI / 2, 0, 0));
		PB.add(C.ink2, new THREE.BoxGeometry(0.1, 0.15, 0.02), T(x, ty + 0.075, z + R));
		for (const s of [-1, 1]) PB.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.2, 4), T(x + s * 0.07, ty + 0.1, z + R + 0.12));
		PB.add({ col: civ, ds: true, snow: true }, new THREE.PlaneGeometry(0.17, 0.14), T(x, ty + 0.19, z + R + 0.06, -1.1, 0, 0));
		PB.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.32, 4), T(x, ty + h + 0.34, z));
		PB.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.1, 0.06), T(x + 0.05, ty + h + 0.46, z));
		if (tier >= 2) finial(PB, x, ty + h + 0.5, z, 1);
	} else {
		const x = 0, z = cz, R = 0.32, h = 0.12;
		masonryDrum(PB, x, ty, z, R, h, 14, cols, seed + 50, 0.04);
		for (let k = 0; k < 9; k++) PB.add(C.wood, new THREE.CylinderGeometry(0.014, 0.014, R * 2.1, 6), T(x, ty + h + 0.015, z - R + k * R * 2 / 8, 0, 0, Math.PI / 2));
		for (let k = 0; k < 9; k++) { const a = k / 9 * 6.28; PB.add(C.wood_dk, new THREE.CylinderGeometry(0.012, 0.012, 0.06, 6), T(x + Math.cos(a) * (R + 0.02), ty + h - 0.01, z + Math.sin(a) * (R + 0.02), 0, -a, Math.PI / 2)); }
		PB.add({ col: 0x6a8a4a }, new THREE.CylinderGeometry(R * 0.9, R * 0.95, 0.03, 14), T(x, ty + h + 0.04, z));
		PB.add(C.ink2, new THREE.BoxGeometry(0.09, 0.01, 0.09), T(x, ty + h + 0.056, z));
		for (const s of [-1, 1]) PB.add(C.wood_lt, new THREE.CylinderGeometry(0.006, 0.006, 0.34, 4), T(x + s * 0.03, ty + h + 0.16, z + 0.02, -0.25, 0, 0));
		for (let k = 1; k < 6; k++) PB.add(C.wood_lt, new THREE.BoxGeometry(0.06, 0.005, 0.005), T(x, ty + h + 0.04 + k * 0.05, z + 0.02 - k * 0.012));
		PB.add(C.ink2, new THREE.BoxGeometry(0.08, 0.08, 0.02), T(x, ty + 0.04, z + R));
		if (tier >= 2) { finial(PB, x - 0.03, ty + h + 0.34, z - 0.02, 0.8); finial(PB, x + 0.03, ty + h + 0.34, z - 0.02, 0.8); for (const s of [-1, 1]) banner(PB, s * 0.2, ty + h + 0.14, z + R - 0.02, civ, 1.8); }
		const l = plight(C.ember, 0.5, 2); l.position.set(x, ty + h + 0.1, z); gp.add(l);
	}
	for (const s2 of [-1, 1]) cultBanner(B, s2 * 0.17, y, 0.92, 0.5);
	if (tier >= 2) {
		eyeSigil(B, g, 0.4, y + 0.09, 0.645, 0, 0.6);
		B.add(C.stone_dk, new THREE.BoxGeometry(0.1, 0.06, 0.08), T(0.4, y + 0.21, 0.52));
		B.add(C.stone_dk, new THREE.BoxGeometry(0.1, 0.12, 0.02), T(0.4, y + 0.27, 0.485));
		for (const s2 of [-1, 1]) tentacleCurl(B, 0.4 + s2 * 0.055, y + 0.18, 0.53, 0.5, C.stone_dk, s2 > 0 ? Math.PI : 0);
		for (const a of [Math.PI * 1.15, Math.PI * 1.85]) tentacleSpiral(B, Math.cos(a) * 0.78, y, cz + Math.sin(a) * 0.78 * 0.95, 0.03, 0.46, 1.6, C.stone_dk, 0.012);
	}
	B.into(g); PB.into(gp);
	return g;
}

// ---------- 诗人广场 BardPlaza ----------
// 0 档（区域刚建）：铺好的小广场，中间一块刻着螺旋纹的讲述石，几张长凳、几盏灯
// 1 档 歌者舞台（古典）：希罗德·阿提库斯音乐厅式——前半格挖出半圆阶梯座（座位面朝舞台、越往前越高），中间半圆乐池，
// 后面一道两层拱门的舞台墙（下层柱子、上层拱窗），墙头文明色彩旗，台前两只火盆；整座低矮，只有舞台墙冒出来
export function bardPlaza({ tier = 0, civ = 0x3a6fc8, seed = 91 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, tier >= 1 ? MARBLE : STONE, seed);
	const y = PH + 0.006;
	if (tier < 1) {
		B.add(C.stone3, jitter(new THREE.CylinderGeometry(0.05, 0.08, 0.38, 6, 3), 0.01, seed), T(0, y + 0.19, 0));
		for (let k = 0; k < 3; k++) B.add({ col: C.red_glow, emi: true }, new THREE.TorusGeometry(0.03 + k * 0.012, 0.004, 3, 14), T(0, y + 0.2 + k * 0.05, 0.07, 0, 0, k));
		redCandles(B, g, -0.1, y, 0.1, 6, r, 1.2); runeRing(B, 0, y + 0.004, 0, 0.2);
		for (let k = 0; k < 4; k++) { const a = Math.PI / 2 + (k - 1.5) * 0.7, rr = 0.42; B.add(C.wood, new THREE.BoxGeometry(0.2, 0.025, 0.06), T(Math.cos(a) * rr, y + 0.06, Math.sin(a) * rr, 0, Math.PI / 2 - a, 0)); for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.BoxGeometry(0.02, 0.05, 0.05), T(Math.cos(a) * rr + Math.cos(Math.PI / 2 - a) * s * 0.08, y + 0.025, Math.sin(a) * rr - Math.sin(Math.PI / 2 - a) * s * 0.08, 0, Math.PI / 2 - a, 0)); }
		for (const a of [0.3, 2.8, 4.4]) { const x = Math.cos(a) * 0.62, z = Math.sin(a) * 0.62; B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, 0.3, 5), T(x, y + 0.15, z)); lantern(B, g, x, y + 0.3, z); }
		candles(B, g, 0.08, y, 0.12, 5, r, 1.2);
	} else {
		const oz = -0.12;
		// 乐池（半圆大理石地）
		B.add(C.marble, new THREE.CylinderGeometry(0.28, 0.28, 0.012, 20, 1, false, 0, Math.PI).rotateY(Math.PI / 2), T(0, y + 0.006, oz));
		// 阶梯座：前半圈，往外一级级升高
		for (let tierI = 0; tierI < 6; tierI++) {
			const r0 = 0.32 + tierI * 0.09, hh = 0.035 * (tierI + 1);
			for (let k = 0; k < 14; k++) {
				const a0 = k / 14 * Math.PI, a1 = (k + 1) / 14 * Math.PI, am = (a0 + a1) / 2, len = (a1 - a0) * (r0 + 0.045);
				const px = Math.cos(am) * (r0 + 0.045), pz = oz + Math.sin(am) * (r0 + 0.045);
				if (!(Math.abs(px) < 0.97 && Math.abs(pz) + Math.abs(px) / Math.sqrt(3) < 1.12)) continue;
				B.add(k % 2 ? C.marble : C.stone3, new THREE.BoxGeometry(len - 0.004, hh, 0.088), T(px, y + hh / 2, pz, 0, -am + Math.PI / 2, 0));
			}
		}
		for (const a of [Math.PI / 3, Math.PI * 2 / 3]) for (let tierI = 0; tierI < 6; tierI++) { const rr = 0.36 + tierI * 0.09; B.add(C.stone2, new THREE.BoxGeometry(0.04, 0.036 * (tierI + 1) + 0.004, 0.09), T(Math.cos(a) * rr, y + 0.018 * (tierI + 1), oz + Math.sin(a) * rr, 0, -a + Math.PI / 2, 0)); }
		// 舞台与两层拱门舞台墙
		B.add(C.wood, new THREE.BoxGeometry(1.0, 0.06, 0.16), T(0, y + 0.03, oz - 0.1));
		const wz = oz - 0.3, W = 1.2;
		masonryBox(B, 0, y, wz, W, 0.88, 0.14, ASHLAR, seed, 0.05);
		for (const [yy, n, w, h] of [[0.06, 5, 0.1, 0.24], [0.48, 5, 0.08, 0.2]]) for (let k = 0; k < n; k++) {
			const x = -0.44 + k * 0.22, arch = new THREE.Shape(); arch.moveTo(-w / 2, 0); arch.lineTo(-w / 2, h - w / 2); arch.absarc(0, h - w / 2, w / 2, Math.PI, 0, true); arch.lineTo(w / 2, 0);
			B.add(k === 2 && yy < 0.1 ? C.ink2 : { col: C.win, emi: true, win: true, snow: false }, new THREE.ExtrudeGeometry(arch, { depth: 0.01, bevelEnabled: false, curveSegments: 6 }), T(x, y + yy, wz + 0.071));
			B.add(C.marble, new THREE.TorusGeometry(w / 2 + 0.01, 0.008, 4, 10, Math.PI), T(x, y + yy + h - w / 2, wz + 0.08));
		}
		for (let k = 0; k < 6; k++) column(B, -0.55 + k * 0.22, y + 0.06, wz + 0.11, 0.36, 0.018);
		B.add(C.marble, new THREE.BoxGeometry(W + 0.04, 0.03, 0.1), T(0, y + 0.43, wz + 0.1));
		B.add(C.stone3, new THREE.BoxGeometry(W + 0.06, 0.03, 0.18), T(0, y + 0.895, wz));
		B.add(GOLD, new THREE.BoxGeometry(W + 0.07, 0.006, 0.01), T(0, y + 0.88, wz + 0.09));
		for (let k = 0; k < 6; k++) { const x = -0.55 + k * 0.22; B.add(C.wood_dk, new THREE.CylinderGeometry(0.004, 0.004, 0.18, 4), T(x, y + 1.0, wz)); B.add({ col: k % 2 ? civ : 0xe0b040, ds: true, snow: false }, new THREE.PlaneGeometry(0.08, 0.06), T(x + 0.04, y + 1.06, wz)); }
		brazier(B, g, -0.42, y + 0.06, oz - 0.04, 1.3); brazier(B, g, 0.42, y + 0.06, oz - 0.04, 1.3);
		for (const a of [0.15, Math.PI - 0.15]) lantern(B, g, Math.cos(a) * 0.86, y + 0.3, oz + Math.sin(a) * 0.86);
	}
	if (tier >= 1) {
		const wz = -0.12 - 0.3;
		for (let k = 0; k < 5; k++) { if (k === 2) continue; const x = -0.44 + k * 0.22; B.add({ col: C.occult, ds: true, snow: false }, new THREE.PlaneGeometry(0.1, 0.2), T(x, y + 0.16, wz + 0.083)); B.add(GOLD, new THREE.BoxGeometry(0.11, 0.01, 0.01), T(x, y + 0.27, wz + 0.085)); }
		eyeSigil(B, g, 0, y + 0.72, wz + 0.08, 0, 1.3);
		for (const x of [-0.11, 0.11]) tentacleSpiral(B, x, y + 0.06, wz + 0.11, 0.024, 0.36, 1.8, C.stone_dk, 0.011);
		for (const s2 of [-1, 1]) cultBanner(B, s2 * 0.72, y, -0.2, 0.6);
	}
	B.into(g);
	return g;
}
