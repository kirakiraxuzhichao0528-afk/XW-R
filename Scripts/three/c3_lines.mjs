// C3-9 第一批：楼线各级的低模（清单 DevDocs/5-Flow/Plans/2.0落地方案/C3-模型清单.md）。
// 规矩同 style/build.mjs（画风重做，用户 2026-11-01 定）：
//   · 一格一座主体建筑、占格子大部分；格子里不放小房子凑数、不围栅栏、不铺满格地砖；
//   · 升级 = 同一座主体变高、更精细、更华丽，前一级的东西留在新楼身上或门前；
//   · 墙面整面平涂、只零星凸出几块点缀石；人类的东西规整不歪；每座带克系元素（眼纹、触须、符阵、红烛、骷髅、邪教红旗）；每座至少一处夜里会亮。
// 原点在格子顶面中心，+Z 朝镜头（门朝镜头），米为单位（格子内切 1 米，导出时乘 100 成厘米）。
// 1、2 级已有画风重做的样张件（style/batch1.mjs 的 forge、style/build.mjs 的 campus）就直接用；
// 3 级（蒸汽）照 2 级的平面重搭一遍：同一个位置的主厅加一层、塔与烟囱加高、水车换成蒸汽机——不是在 2 级旁边另摆小件。
// 粮仓线两级都是新做。只给预览页用，还没登记进 style/registry.mjs（用户看过第一批再定）。
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight } from './style/kit.mjs';
import {
	PH, GOLD, shade, local, masonryBox, masonryDrum, tiledGable, gableEnd, coneRoof, archWindow, statue, stair, banner, mossBlob, hexBase, STONE, ASHLAR,
	eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles, book, campus, FLOATERS,
} from './style/build.mjs';
import { forge, ROTORS } from './style/batch1.mjs';
import { IRON, IRON_LT, RIVET, BRICK, DARKWOOD, GLASS_UD, beam, lamp, puffs, tentacle, hoops, ironStack } from './c3_parts.mjs';

// ---------- 共用 ----------
// 两坡顶 + 两头山墙：w 沿 x、d 沿 z；山墙朝镜头（屋脊沿 z）
function gable(B, cx, cz, w, d, y, rise, roofCol, wallCol, o = {}) {
	tiledGable(B, cx, cz, 0, w, d, y, rise, roofCol, o);
	gableEnd(B, cx, cz, 0, w, y, rise, wallCol, d / 2 + 0.005);
}
// 屋脊上的一道玻璃天窗（铁框、玻璃小尖顶），沿 z
function ridgeLantern(B, cx, cz, y, len, w = 0.16, h = 0.07) {
	B.add(IRON, new THREE.BoxGeometry(w + 0.02, 0.014, len + 0.02), T(cx, y + 0.007, cz));
	B.add(GLASS_UD, new THREE.BoxGeometry(w, h, len), T(cx, y + 0.014 + h / 2, cz));
	const n = Math.max(2, Math.round(len / 0.12));
	for (let i = 0; i <= n; i++) B.add(IRON, new THREE.BoxGeometry(w + 0.012, h + 0.004, 0.01), T(cx, y + 0.014 + h / 2, cz - len / 2 + i * len / n));
	const tri = new THREE.Shape([v2(-w / 2 - 0.01, 0), v2(w / 2 + 0.01, 0), v2(0, w * 0.42)]);
	B.add(GLASS_UD, new THREE.ExtrudeGeometry(tri, { depth: len + 0.02, bevelEnabled: false }), T(cx, y + 0.014 + h, cz - len / 2 - 0.01));
	B.add(IRON, new THREE.BoxGeometry(0.014, 0.014, len + 0.05), T(cx, y + 0.014 + h + w * 0.42, cz));
}
// 铁圈里的眼（山墙、机器正面）
function ironEye(B, g, x, y, z, k = 1) {
	B.add(IRON, new THREE.TorusGeometry(0.074 * k, 0.014 * k, 6, 20), T(x, y, z));
	for (let i = 0; i < 10; i++) { const a = i / 10 * 6.2832; B.add(RIVET, new THREE.SphereGeometry(0.007 * k, 5, 4), T(x + Math.cos(a) * 0.074 * k, y + Math.sin(a) * 0.074 * k, z + 0.013 * k)); }
	eyeSigil(B, g, x, y, z + 0.002, 0, k);
}

// ====================================================================
// 粮仓线：粮仓 Granary（1 级）→ 储粮塔 GrainTower（2 级）
// 取材：加利西亚 / 阿斯图里亚斯的 hórreo、挪威 stabbur（石柱 + 蘑菇头垫石把仓身架离地面防鼠）；洛汗式陡草顶、山墙头交叉的卷须。
// 1 级：十二根蘑菇头垫石托着的木板仓（一道道通风横条）、陡草顶山墙朝镜头；门前圆木梯、麻袋堆、粮筐、骷髅头稻草人、红烛符阵；
//       左边一只编条矮粮囤（2 级从它长成塔）。
// 2 级（蒸汽时代的星解锁）：仓整座留着（加文明色幡）；粮囤长成石砌圆筒储粮塔——铆钉铁箍、紫黑石板锥顶、金顶饰、铸铁吊臂吊着麻袋、塔后蒸汽卷扬机的铁烟囱、塔身绕一道石触须、塔窗夜里亮。
// ====================================================================
const SACK = [0xc8b07a, 0xb0985e, 0xd8c08a];
function sack(B, x, y, z, k, seed) {
	const col = SACK[seed % 3];
	B.add(col, jitter(new THREE.SphereGeometry(0.05 * k, 8, 6), 0.007 * k, seed), T(x, y + 0.04 * k, z, 0, seed, 0, 1, 0.85, 0.8));
	B.add(shade(col, 0.8), new THREE.ConeGeometry(0.016 * k, 0.03 * k, 5), T(x, y + 0.085 * k, z));
}
function basket(B, x, y, z, k) {
	B.add(C.thatch_dk, new THREE.CylinderGeometry(0.06 * k, 0.045 * k, 0.07 * k, 10), T(x, y + 0.035 * k, z));
	B.add(C.wood_lt, new THREE.TorusGeometry(0.06 * k, 0.007 * k, 4, 14), T(x, y + 0.07 * k, z, Math.PI / 2, 0, 0));
	B.add(0xe6b844, new THREE.SphereGeometry(0.055 * k, 10, 6, 0, 6.2832, 0, Math.PI / 2), T(x, y + 0.066 * k, z, 0, 0, 0, 1, 0.55, 1));
}
// 稻草人：头是骷髅、戴草帽，破布是文明色
function scarecrow(B, x, y, z, civ) {
	B.add(DARKWOOD, new THREE.CylinderGeometry(0.009, 0.011, 0.5, 5), T(x, y + 0.25, z));
	B.add(DARKWOOD, new THREE.CylinderGeometry(0.007, 0.007, 0.3, 4), T(x, y + 0.36, z, 0, 0, Math.PI / 2));
	const cloth = new THREE.Shape([v2(-0.1, 0), v2(0.1, 0), v2(0.07, -0.08), v2(0.085, -0.2), v2(0.03, -0.17), v2(0, -0.22), v2(-0.04, -0.17), v2(-0.085, -0.2), v2(-0.07, -0.08)]);
	B.add({ col: civ, ds: true, snow: false }, new THREE.ShapeGeometry(cloth), T(x, y + 0.365, z + 0.008));
	for (const s of [-1, 1]) B.add(C.thatch, new THREE.ConeGeometry(0.022, 0.06, 5), T(x + s * 0.165, y + 0.36, z, 0, 0, s * Math.PI / 2));
	skull(B, x, y + 0.5, z, 0, 1.25);
	B.add(C.thatch, new THREE.ConeGeometry(0.08, 0.05, 8), T(x, y + 0.555, z));
}
// 一捆麦：扎紧的秆、散开的金穗
function sheaf(B, x, y, z, lean = 0) {
	B.add(C.thatch, new THREE.CylinderGeometry(0.022, 0.036, 0.17, 7), T(x, y + 0.085, z, lean, 0, 0));
	B.add(0xe6b844, new THREE.ConeGeometry(0.055, 0.09, 8), T(x, y + 0.2, z - lean * 0.2, lean + Math.PI, 0, 0));
	B.add(C.wood_dk, new THREE.TorusGeometry(0.026, 0.006, 4, 10), T(x, y + 0.11, z - lean * 0.1, Math.PI / 2 + lean, 0, 0));
}
function granaryBarn(B, g, bx, bz, civ, r, seed, tier) {
	const y = PH + 0.006, W = 1.0, D = 0.78, ph = 0.26, y1 = y + ph + 0.04, wh = 0.36, rise = 0.44, over = 0.07, fz = bz + D / 2, apex = y1 + wh + rise;
	// 垫石：浅色石柱 + 蘑菇头；前排贴着前沿，镜头里看得见
	for (const dx of [-0.42, -0.14, 0.14, 0.42]) for (const dz of [-0.33, 0, 0.345]) {
		B.add(C.stone, new THREE.CylinderGeometry(0.036, 0.054, ph - 0.03, 7), T(bx + dx, y + (ph - 0.03) / 2, bz + dz));
		B.add(C.stone3, jitter(new THREE.CylinderGeometry(0.105, 0.08, 0.042, 9), 0.004, seed + Math.round(dx * 10) + Math.round(dz * 7)), T(bx + dx, y + ph - 0.019, bz + dz));
	}
	B.add(DARKWOOD, new THREE.BoxGeometry(W + 0.04, 0.04, D + 0.04), T(bx, y + ph + 0.02, bz));
	// 仓身：浅色编条板 + 一道道通风横条 + 角柱
	B.add(0xb08458, new THREE.BoxGeometry(W, wh, D), T(bx, y1 + wh / 2, bz));
	for (let k = 0; k < 6; k++) B.add(C.wood, new THREE.BoxGeometry(W + 0.014, 0.016, D + 0.014), T(bx, y1 + 0.035 + k * 0.058, bz));
	for (const sx of [-1, 1]) for (const sz of [-1, 1]) B.add(DARKWOOD, new THREE.BoxGeometry(0.06, wh + 0.02, 0.06), T(bx + sx * W / 2, y1 + wh / 2, bz + sz * D / 2));
	// 陡草顶（山墙朝镜头）：屋脊一道文明色的压脊布，上面一排交叉的压脊木；草穗垂边，长苔
	gable(B, bx, bz, W, D, y1 + wh, rise, C.thatch, C.wood, { rows: 3, t: 0.045, over, drips: true, ridge: DARKWOOD });
	const sa = Math.atan2(rise, W / 2 + over);
	for (const s of [-1, 1]) B.add({ col: civ, snow: false }, new THREE.BoxGeometry(0.09, 0.014, D + over * 2 + 0.03), T(bx + s * 0.04 * Math.cos(sa), apex + 0.075 - 0.04 * Math.sin(sa), bz, 0, 0, -s * sa));
	for (let k = 0; k < 5; k++) { const z = bz - D / 2 + 0.03 + k * (D - 0.06) / 4; for (const s of [-1, 1]) beam(B, DARKWOOD, [bx - s * 0.13, apex - 0.075, z], [bx + s * 0.075, apex + 0.13, z], 0.022); }
	for (let k = 0; k < 5; k++) { const s = k % 2 ? 1 : -1, u = 0.2 + r() * 0.28; mossBlob(B, bx + s * u, y1 + wh + rise * (1 - u / (W / 2 + over)) + 0.035, bz + (r() - 0.5) * D * 0.7, 0.05, seed + 20 + k); }
	// 山墙：眼纹、山墙头交叉的卷须；右边伸出一根吊货横梁，吊着一只麻袋
	eyeSigil(B, g, bx - 0.04, y1 + wh + 0.17, fz + 0.03, 0, 0.85);
	for (const s of [-1, 1]) tentacleCurl(B, bx + s * 0.03, apex - 0.02, fz + over + 0.015, 1.2, DARKWOOD, s > 0 ? 0 : Math.PI);
	const hx = bx + 0.27, hy = y1 + wh + 0.13;
	B.add(DARKWOOD, new THREE.BoxGeometry(0.035, 0.035, 0.3), T(hx, hy, fz + 0.13));
	B.add(IRON_LT, new THREE.TorusGeometry(0.024, 0.007, 5, 12), T(hx, hy - 0.035, fz + 0.25, 0, Math.PI / 2, 0));
	B.add(C.ink2, new THREE.CylinderGeometry(0.003, 0.003, 0.2, 3), T(hx, hy - 0.15, fz + 0.25));
	sack(B, hx, hy - 0.35, fz + 0.25, 1.2, seed + 4);
	// 门、门框、铁环、门灯
	B.add(C.ink2, new THREE.BoxGeometry(0.22, 0.27, 0.02), T(bx, y1 + 0.135, fz + 0.006));
	for (let i = 0; i < 5; i++) B.add(DARKWOOD, new THREE.BoxGeometry(0.014, 0.25, 0.012), T(bx - 0.088 + i * 0.044, y1 + 0.135, fz + 0.018));
	for (const s of [-1, 1]) B.add(DARKWOOD, new THREE.BoxGeometry(0.03, 0.3, 0.03), T(bx + s * 0.125, y1 + 0.15, fz + 0.012));
	B.add(DARKWOOD, new THREE.BoxGeometry(0.3, 0.03, 0.03), T(bx, y1 + 0.3, fz + 0.012));
	B.add(IRON_LT, new THREE.TorusGeometry(0.014, 0.004, 4, 10), T(bx + 0.05, y1 + 0.12, fz + 0.026));
	lamp(B, g, bx - 0.2, y1 + 0.25, fz + 0.04, 0xffc070, 1.2, true);
	// 圆木梯
	for (let i = 0; i < 5; i++) B.add(i % 2 ? C.wood_lt : shade(C.wood_lt, 0.86), new THREE.BoxGeometry(0.24, 0.04, 0.075), T(bx, y + 0.035 + i * 0.058, fz + 0.36 - i * 0.07));
	for (const s of [-1, 1]) beam(B, DARKWOOD, [bx + s * 0.135, y + 0.012, fz + 0.42], [bx + s * 0.135, y + ph + 0.05, fz + 0.045], 0.024);
	// 门前：麻袋堆、麦捆、红烛与符阵、粮筐、稻草人
	const sx0 = bx - 0.36, sz0 = fz + 0.15;
	for (const [dx, dz, dy] of [[-0.07, 0, 0], [0.03, 0.02, 0], [0.12, -0.03, 0], [-0.02, 0.01, 0.07], [0.08, 0, 0.07], [0.03, 0.01, 0.135]]) sack(B, sx0 + dx, y + dy, sz0 + dz, 1.15, seed + Math.round(dx * 100) + Math.round(dy * 50) + 9);
	sheaf(B, bx - 0.5, y, fz + 0.05, -0.25); sheaf(B, bx - 0.58, y, fz + 0.1, -0.2);
	runeRing(B, sx0 + 0.03, y + 0.003, sz0 + 0.22, 0.1);
	redCandles(B, g, sx0 + 0.03, y, sz0 + 0.22, 4, r, 0.9);
	basket(B, bx + 0.3, y, fz + 0.3, 1.2); basket(B, bx + 0.43, y, fz + 0.2, 1.0);
	scarecrow(B, bx + 0.5, y, fz + 0.06, civ);
	// 2 级：门两边挂文明色幡
	if (tier >= 2) for (const s of [-1, 1]) banner(B, bx + s * 0.34, y1 + wh - 0.03, fz + 0.012, civ, 1.7);
}
export function granary({ tier = 1, civ = 0x3a6fc8, seed = 23 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), y = PH + 0.006;
	hexBase(B, 0, [0x7a6a58, C.stone2, 0x8a7a64], seed);
	granaryBarn(B, g, 0.17, 0.02, civ, r, seed, tier);
	const tx = -0.62, tz = -0.16;
	if (tier < 2) {
		// 编条矮粮囤：石圈垫脚、柳条圆筒、草帽顶
		masonryDrum(B, tx, y, tz, 0.215, 0.06, 12, STONE, seed + 40, 0.04);
		B.add(C.thatch_dk, new THREE.CylinderGeometry(0.2, 0.185, 0.36, 14), T(tx, y + 0.24, tz));
		for (let i = 0; i < 5; i++) B.add(i % 2 ? C.wood_lt : C.thatch, new THREE.TorusGeometry(0.2, 0.009, 4, 18), T(tx, y + 0.1 + i * 0.07, tz, Math.PI / 2, 0, 0));
		B.add(C.thatch, jitter(new THREE.ConeGeometry(0.27, 0.26, 12), 0.01, seed + 5), T(tx, y + 0.55, tz));
		B.add(C.thatch_dk, new THREE.ConeGeometry(0.04, 0.08, 6), T(tx, y + 0.7, tz));
		cultBanner(B, tx - 0.02, y, tz + 0.3, 0.5);
	} else {
		// 石砌圆筒储粮塔
		const tr = 0.26, th = 1.05;
		masonryDrum(B, tx, y, tz, tr + 0.02, 0.07, 16, STONE, seed + 40, 0.05);
		masonryDrum(B, tx, y, tz, tr, th, 16, ASHLAR, seed + 41, 0.06);
		B.add(C.stone3, new THREE.CylinderGeometry(tr + 0.05, tr + 0.01, 0.045, 16), T(tx, y + th + 0.0225, tz));
		// 塔门（朝右前）、两扇塔窗（朝左前，夜里亮）
		const da = 0.75, dr = new THREE.Shape(); dr.moveTo(-0.06, 0); dr.lineTo(-0.06, 0.13); dr.absarc(0, 0.13, 0.06, Math.PI, 0, true); dr.lineTo(0.06, 0);
		B.add(C.ink2, new THREE.ExtrudeGeometry(dr, { depth: 0.02, bevelEnabled: false, curveSegments: 6 }), T(tx + Math.sin(da) * (tr - 0.008), y + 0.07, tz + Math.cos(da) * (tr - 0.008), 0, da, 0));
		for (const [a, yy] of [[-0.55, 0.36], [-0.3, 0.66]]) archWindow(B, tx + Math.sin(a) * (tr + 0.003), y + yy, tz + Math.cos(a) * (tr + 0.003), a, 0.045, 0.11, C.stone_dk);
		coneRoof(B, tx, y + th + 0.045, tz, tr + 0.08, 0.46, C.slate, 14);
		// 蒸汽档（储粮塔挂在蒸汽时代的星上）：塔身四道铆钉铁箍，塔后一台小蒸汽卷扬机的铁烟囱，吊臂换成铸铁
		hoops(B, tx, y + 0.12, tz, tr, th - 0.2, 4, IRON, 0.012);
		for (let i = 0; i < 14; i++) { const a = i / 14 * 6.2832; B.add(RIVET, new THREE.SphereGeometry(0.008, 5, 4), T(tx + Math.cos(a) * (tr + 0.012), y + th - 0.19, tz + Math.sin(a) * (tr + 0.012))); }
		ironStack(B, g, tx - 0.2, y, tz - 0.28, 1.25, 0.04);
		puffs(B, tx - 0.2, y + 1.3, tz - 0.28, 3, seed + 8, 0xe8e2ec, 0.8);
		// 吊货横梁朝镜头伸出，滑轮、绳、吊着的麻袋
		const by = y + 0.84, bz0 = tz + tr - 0.04;
		B.add(IRON, new THREE.BoxGeometry(0.04, 0.045, 0.34), T(tx, by, bz0 + 0.15));
		beam(B, IRON, [tx, by - 0.14, bz0 + 0.02], [tx, by - 0.01, bz0 + 0.2], 0.022);
		B.add(IRON_LT, new THREE.TorusGeometry(0.026, 0.008, 5, 12), T(tx, by - 0.04, bz0 + 0.29, 0, Math.PI / 2, 0));
		B.add(C.ink2, new THREE.CylinderGeometry(0.003, 0.003, 0.22, 3), T(tx, by - 0.17, bz0 + 0.29));
		sack(B, tx, by - 0.38, bz0 + 0.29, 1.25, seed + 3);
		B.add(C.ink2, new THREE.BoxGeometry(0.1, 0.13, 0.02), T(tx, by - 0.02, bz0 + 0.035));
		eyeSigil(B, g, tx, y + th - 0.06, tz + tr + 0.004, 0, 0.75);
		tentacleSpiral(B, tx, y + 0.06, tz, tr + 0.02, th - 0.2, 1.35, C.stone_dk, 0.03);
		cultBanner(B, tx - 0.02, y, tz + 0.42, 0.56);
	}
	for (let k = 0; k < 3; k++) { const a = 3.4 + k * 0.9; mossBlob(B, Math.cos(a) * 0.7, y + 0.02, Math.sin(a) * 0.62, 0.04, seed + 60 + k); }
	B.into(g);
	return g;
}

// ====================================================================
// 锻造线 3 级：蒸汽锻炉 SteamForge
// 取材：美术总纲第四节乙的蒸汽档（红砖、铸铁、玻璃顶、烟囱、管线外露）；《耻辱》顿沃的铸铁与铆钉、血源亚楠的工坊、《冰汽时代》的蒸汽机。
// 平面照 2 级大锻造坊：同一座砖厅加一层（一层三个利齿炉口照旧，二层一排铁框高窗），屋脊加一道玻璃天窗，
// 两根砖烟囱加高、箍铁箍（最高点约 1.9，2 级约 1.5）；右边的水车房换成蒸汽机房（大飞轮在转），左墙贴一台立式锅炉，管子像触须一样弯进墙里。
// 门前留着 1 级的黏土竖炉、2 级的盾架。克系：炉口利齿、山墙铁圈里的眼、烟囱与管道上的触须、邪教红旗。
// ====================================================================
function clayFurnace(B, g, x, y, z, k = 1) {
	masonryDrum(B, x, y, z, 0.12 * k, 0.08, 10, BRICK, 3, 0.04);
	const yy = y + 0.08;
	B.add(0x9a6a48, jitter(new THREE.CylinderGeometry(0.065 * k, 0.1 * k, 0.38 * k, 10, 3), 0.008, 7), T(x, yy + 0.19 * k, z));
	B.add(0x5a3a2a, new THREE.TorusGeometry(0.063 * k, 0.012 * k, 4, 12), T(x, yy + 0.38 * k, z, Math.PI / 2, 0, 0));
	B.add({ col: C.ember, emi: true }, new THREE.BoxGeometry(0.045 * k, 0.05 * k, 0.02), T(x, yy + 0.04 * k, z + 0.09 * k));
	const h = halo(C.ember, 0.4 * k); h.position.set(x, yy + 0.06 * k, z + 0.1 * k); g.add(h);
}
function shield(B, x, y, z, civ, k = 1) {
	B.add({ col: civ, snow: false }, new THREE.CylinderGeometry(0.045 * k, 0.045 * k, 0.012, 12), T(x, y, z, Math.PI / 2, 0, 0));
	B.add(0x5a5a62, new THREE.TorusGeometry(0.045 * k, 0.005 * k, 4, 14), T(x, y, z + 0.004));
	B.add({ col: C.cream, snow: false }, new THREE.SphereGeometry(1, 10, 6), T(x, y, z + 0.007, 0, 0, 0, 0.03 * k, 0.016 * k, 0.003));
	B.add(C.ink, new THREE.SphereGeometry(0.008 * k, 6, 4), T(x, y, z + 0.009, 0, 0, 0, 1, 1, 0.4));
}
// 炉口：拱形红光、石拱圈、上下两排利齿
function furnaceMouth(B, g, x, y, z, k = 1) {
	const w = 0.06 * k, hh = 0.12 * k, arch = new THREE.Shape(); arch.moveTo(-w, 0); arch.lineTo(-w, hh); arch.absarc(0, hh, w, Math.PI, 0, true); arch.lineTo(w, 0);
	B.add({ col: C.ember, emi: true }, new THREE.ExtrudeGeometry(arch, { depth: 0.02, bevelEnabled: false, curveSegments: 6 }), T(x, y, z - 0.006));
	B.add(C.stone3, new THREE.TorusGeometry(w * 1.13, 0.012 * k, 4, 10, Math.PI), T(x, y + hh, z + 0.008));
	for (let i = 0; i < 4; i++) {
		B.add(C.bone, new THREE.ConeGeometry(0.009 * k, 0.03 * k, 4), T(x - 0.045 * k + i * 0.03 * k, y + hh + w - 0.012, z + 0.016, 0, 0, Math.PI));
		B.add(C.bone, new THREE.ConeGeometry(0.008 * k, 0.024 * k, 4), T(x - 0.03 * k + i * 0.03 * k, y + 0.014, z + 0.016));
	}
	const h = halo(C.ember, 0.5 * k); h.position.set(x, y + 0.09 * k, z + 0.05); g.add(h);
}
// 砖烟囱：铁箍、石帽、铁口红光、几团烟、缠一条触须
function brickChimney(B, g, x, y0, z, top, seed) {
	const h = top - y0 - 0.14;
	masonryBox(B, x, y0, z, 0.15, h, 0.15, BRICK, seed, 0.04);
	for (const t of [0.34, 0.58, 0.82]) B.add(IRON, new THREE.BoxGeometry(0.168, 0.028, 0.168), T(x, y0 + h * t, z));
	B.add(C.stone2, new THREE.BoxGeometry(0.19, 0.035, 0.19), T(x, y0 + h + 0.0175, z));
	B.add(IRON_LT, new THREE.CylinderGeometry(0.075, 0.06, 0.1, 10), T(x, y0 + h + 0.085, z));
	B.add({ col: C.ember, emi: true }, new THREE.CylinderGeometry(0.058, 0.058, 0.008, 10), T(x, y0 + h + 0.137, z));
	const hl = halo(C.ember, 0.4, 'beacon'); hl.position.set(x, y0 + h + 0.16, z); g.add(hl);
	puffs(B, x, y0 + h + 0.14, z, 3, seed);
	tentacleSpiral(B, x, y0 + 0.16, z, 0.105, h * 0.78, 2.2, C.stone_dk, 0.022);
}
// 飞轮：铁轮圈、三根通辐、铜轴、配重；会转（预览页的 ROTORS）
function flywheel(g, x, y, z, R) {
	const W = new Batch();
	W.add(IRON, new THREE.TorusGeometry(R, R * 0.08, 6, 28));
	W.add(IRON_LT, new THREE.TorusGeometry(R * 0.85, R * 0.03, 4, 28));
	for (let k = 0; k < 3; k++) W.add(IRON_LT, new THREE.BoxGeometry(R * 0.09, R * 1.9, R * 0.07), T(0, 0, 0, 0, 0, k * Math.PI / 3));
	W.add(GOLD, new THREE.CylinderGeometry(R * 0.17, R * 0.17, R * 0.24, 12), T(0, 0, 0, Math.PI / 2, 0, 0));
	W.add(IRON, new THREE.TorusGeometry(R * 0.7, R * 0.12, 4, 8, 1.1), T(0, 0, 0, 0, 0, 3.6));
	W.add(GOLD, new THREE.CylinderGeometry(R * 0.06, R * 0.06, R * 0.3, 8), T(R * 0.52, 0, R * 0.12, Math.PI / 2, 0, 0));
	const wheel = new THREE.Group(); W.into(wheel); wheel.position.set(x, y, z); g.add(wheel); ROTORS.push(wheel);
}
// 立式锅炉：铆钉铁筒、圆顶、炉门红光、压力表
function boiler(B, g, x, y, z, r, h, seed) {
	masonryDrum(B, x, y, z, r + 0.03, 0.06, 12, BRICK, seed, 0.04);
	B.add(IRON_LT, new THREE.CylinderGeometry(r, r, h, 14), T(x, y + 0.06 + h / 2, z));
	hoops(B, x, y + 0.06, z, r, h, 4);
	B.add(IRON, new THREE.SphereGeometry(r, 14, 8, 0, 6.2832, 0, Math.PI / 2), T(x, y + 0.06 + h, z, 0, 0, 0, 1, 0.7, 1));
	for (let i = 0; i < 12; i++) { const a = i / 12 * 6.2832; B.add(RIVET, new THREE.SphereGeometry(0.008, 5, 4), T(x + Math.cos(a) * (r + 0.004), y + 0.06 + h - 0.03, z + Math.sin(a) * (r + 0.004))); }
	B.add({ col: C.ember, emi: true }, new THREE.BoxGeometry(0.07, 0.06, 0.02), T(x, y + 0.14, z + r));
	B.add(IRON, new THREE.TorusGeometry(0.05, 0.01, 4, 10, Math.PI), T(x, y + 0.17, z + r + 0.008));
	const hl = halo(C.ember, 0.35); hl.position.set(x, y + 0.15, z + r + 0.04); g.add(hl);
	B.add(GOLD, new THREE.CylinderGeometry(0.03, 0.03, 0.012, 12), T(x + r * 0.5, y + 0.06 + h * 0.62, z + r * 0.87, Math.PI / 2, 0.52, 0));
	B.add(C.cream, new THREE.CylinderGeometry(0.022, 0.022, 0.016, 12), T(x + r * 0.5, y + 0.06 + h * 0.62, z + r * 0.87, Math.PI / 2, 0.52, 0));
}
export function steamForge({ civ = 0x3a6fc8, seed = 43 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, BRICK.concat([C.stone2]), seed);
	const y = PH + 0.006, hx = -0.07, hz = -0.3, hw = 1.0, hd = 0.56, h1 = 0.42, h2 = 0.28, H = h1 + h2, fz = hz + hd / 2, rise = 0.26;
	// 主厅：两层砖厅、石基、腰线铁梁（一排铆钉）、铸铁壁柱
	masonryBox(B, hx, y, hz, hw, H, hd, BRICK, seed, 0.04);
	B.add(C.stone2, new THREE.BoxGeometry(hw + 0.04, 0.05, hd + 0.04), T(hx, y + 0.025, hz));
	B.add(IRON, new THREE.BoxGeometry(hw + 0.03, 0.036, hd + 0.03), T(hx, y + h1, hz));
	for (let i = 0; i < 15; i++) B.add(RIVET, new THREE.SphereGeometry(0.008, 5, 4), T(hx - hw / 2 + 0.03 + i * (hw - 0.06) / 14, y + h1, fz + 0.019));
	for (const px of [-hw / 2 + 0.02, -0.165, 0.165, hw / 2 - 0.02]) B.add(IRON, new THREE.BoxGeometry(0.04, H, 0.03), T(hx + px, y + H / 2, fz + 0.008));
	// 一层三个利齿炉口；二层三扇铁框高窗（夜里亮）
	for (const dx of [-0.33, 0, 0.33]) { furnaceMouth(B, g, hx + dx, y + 0.05, fz, 1.05); archWindow(B, hx + dx, y + h1 + 0.045, fz + 0.006, 0, 0.1, 0.2, IRON); }
	{ const l = plight(C.ember, 1.4, 3); l.position.set(hx, y + 0.2, fz + 0.25); g.add(l); }
	// 屋顶：红瓦两坡（山墙朝镜头），山墙铁圈里一只眼，屋脊一道玻璃天窗
	gable(B, hx, hz, hw, hd, y + H, rise, C.terracotta, BRICK[0], { rows: 4, t: 0.024, over: 0.05 });
	ironEye(B, g, hx, y + H + 0.105, fz + 0.03, 1.15);
	ridgeLantern(B, hx, hz, y + H + rise - 0.04, hd * 0.8);
	// 两根加高的砖烟囱
	for (const [dx, sd] of [[-0.3, 1], [0.27, 2]]) brickChimney(B, g, hx + dx, y + H, hz - 0.12, y + 1.92, seed + sd * 11);
	// 右边：蒸汽机房（原来水车房的位置），正面一只大飞轮，房顶一根排汽铁管
	const ew = 0.3, ed = 0.44, eh = 0.5, ex = hx + hw / 2 + ew / 2, ez = fz + 0.07 - ed / 2;
	masonryBox(B, ex, y, ez, ew, eh, ed, BRICK, seed + 30, 0.04);
	B.add(C.stone2, new THREE.BoxGeometry(ew + 0.03, 0.05, ed + 0.03), T(ex, y + 0.025, ez));
	gable(B, ex, ez, ew, ed, y + eh, 0.13, C.terracotta, BRICK[0], { rows: 2, t: 0.022, over: 0.035 });
	archWindow(B, ex + ew / 2 + 0.004, y + 0.2, ez, Math.PI / 2, 0.08, 0.17, IRON);
	const wy = y + 0.3, wz = ez + ed / 2 + 0.07;
	B.add(IRON, new THREE.CylinderGeometry(0.022, 0.022, 0.14, 8), T(ex, wy, wz - 0.05, Math.PI / 2, 0, 0));
	flywheel(g, ex, wy, wz, 0.235);
	ironStack(B, g, ex + 0.06, y + eh + 0.04, ez - 0.1, 0.46, 0.036);
	puffs(B, ex + 0.06, y + eh + 0.55, ez - 0.1, 3, seed + 5, 0xe8e2ec, 0.8);
	// 左墙：立式锅炉，一根触须一样的管子弯进二层的墙
	const bx = hx - hw / 2 - 0.125, bz = hz + 0.08, br = 0.125, bh = 0.48;
	boiler(B, g, bx, y, bz, br, bh, seed + 7);
	tentacle(B, 0x4a3f58, [[bx, y + 0.06 + bh + 0.07, bz], [bx - 0.01, y + 0.8, bz + 0.01], [bx + 0.07, y + 0.86, bz + 0.02], [hx - hw / 2 + 0.03, y + 0.62, bz + 0.03]], 0.03, 0.022, 24);
	// 门前：1 级留下的黏土竖炉、2 级留下的盾架、矿石与煤堆、邪教红旗
	clayFurnace(B, g, -0.46, y, 0.3, 0.85);
	B.add(C.wood_dk, new THREE.BoxGeometry(0.3, 0.016, 0.02), T(0.0, y + 0.22, 0.4));
	for (const x of [-0.13, 0.13]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.008, 0.22, 4), T(x, y + 0.11, 0.4));
	for (let k = 0; k < 3; k++) shield(B, -0.09 + k * 0.09, y + 0.17, 0.415, civ, 0.8);
	for (let k = 0; k < 7; k++) B.add(k % 2 ? 0x7a4030 : 0x5a3428, jitter(new THREE.DodecahedronGeometry(0.032, 0), 0.008, k), T(0.3 + (r() - .5) * 0.14, y + 0.02 + (k > 4 ? 0.035 : 0), 0.56 + (r() - .5) * 0.08));
	for (let k = 0; k < 8; k++) B.add(k % 2 ? 0x2a2224 : 0x3a3034, jitter(new THREE.DodecahedronGeometry(0.035, 0), 0.008, k + 20), T(0.66 + (r() - .5) * 0.16, y + 0.022 + (k > 5 ? 0.04 : 0), 0.44 + (r() - .5) * 0.1));
	cultBanner(B, -0.74, y, 0.22, 0.56);
	B.into(g);
	return g;
}

// ====================================================================
// 学问线 3 级：印刷馆 PrintingHouse
// 取材：安特卫普普朗坦—莫雷图斯印刷工坊（印刷机、铸字、晾纸）；维多利亚钟楼与锯齿形天窗厂房；血源的拜尔金沃。
// 平面照 2 级图书馆：同一座长厅加到三层（眼纹玫瑰窗照旧），屋脊加玻璃天窗；读书塔加高、塔上多一段四面钟楼（指针是触须），浑仪留在塔尖（最高点约 2.4，2 级约 2.0）；
// 右墙贴出一座红砖印刷车间（三道锯齿天窗、铁烟囱）。门前留着 1 级的讲经台大书、2 级的铜像，多一台铸铁印刷机和一排晾着的印张。
// 克系：玫瑰窗的眼、钟面的触须指针、塔身的触须石阶、绕塔飘的发光书、印刷机上的眼。
// ====================================================================
function clockFace(B, x, y, z, ry, R) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add(GOLD, new THREE.TorusGeometry(R, R * 0.11, 5, 24), T(0, 0, 0.004));
	L.add({ col: C.cream, emi: true }, new THREE.CylinderGeometry(R * 0.95, R * 0.95, 0.008, 24), T(0, 0, 0, Math.PI / 2, 0, 0));
	for (let i = 0; i < 12; i++) { const a = i / 12 * 6.2832; L.add(C.ink, new THREE.BoxGeometry(R * 0.07, R * 0.2, 0.004), T(Math.cos(a) * R * 0.74, Math.sin(a) * R * 0.74, 0.007, 0, 0, a - Math.PI / 2)); }
	const hand = (ang, len, w) => L.add(C.occult, new THREE.ConeGeometry(w, len, 5), T(Math.sin(ang) * len / 2, Math.cos(ang) * len / 2, 0.012, 0, 0, -ang));
	hand(1.05, R * 0.78, R * 0.075); hand(-1.6, R * 0.52, R * 0.09);
	L.add(C.ink, new THREE.SphereGeometry(R * 0.1, 8, 6), T(0, 0, 0.012, 0, 0, 0, 1, 1, 0.5));
}
// 铸铁螺旋印刷机：木座、两根铁立柱、横梁、螺杆与压盘、压杆、正面一只小眼
function press(B, g, x, y, z) {
	B.add(C.wood, new THREE.BoxGeometry(0.2, 0.05, 0.14), T(x, y + 0.025, z));
	for (const s of [-1, 1]) B.add(IRON, new THREE.BoxGeometry(0.024, 0.26, 0.06), T(x + s * 0.08, y + 0.18, z));
	B.add(IRON, new THREE.BoxGeometry(0.2, 0.036, 0.07), T(x, y + 0.312, z));
	B.add(IRON_LT, new THREE.CylinderGeometry(0.014, 0.014, 0.14, 6), T(x, y + 0.235, z));
	B.add(IRON_LT, new THREE.BoxGeometry(0.13, 0.022, 0.11), T(x, y + 0.155, z));
	B.add(C.cream, new THREE.BoxGeometry(0.11, 0.008, 0.09), T(x, y + 0.056, z));
	beam(B, IRON, [x - 0.13, y + 0.345, z], [x + 0.13, y + 0.365, z], 0.012);
	for (const s of [-1, 1]) B.add(GOLD, new THREE.SphereGeometry(0.016, 6, 4), T(x + s * 0.13, y + 0.355 + s * 0.01, z));
	eyeSigil(B, g, x, y + 0.312, z + 0.04, 0, 0.42, false);
}
export function printingHouse({ civ = 0x3a6fc8, seed = 19 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, STONE, seed);
	const y = PH + 0.006, hx = 0.1, hz = -0.16, W = 0.6, D = 0.82, H = 0.86, rise = 0.4, fz = hz + D / 2 + 0.012;
	// 长厅：三层，两道腰线
	masonryBox(B, hx, y, hz, W, H, D, ASHLAR, seed, 0.06);
	for (const yy of [0.3, 0.58]) B.add(C.stone3, new THREE.BoxGeometry(W + 0.03, 0.026, D + 0.03), T(hx, y + yy, hz));
	gable(B, hx, hz, W, D, y + H, rise, C.slate, ASHLAR[0], { rows: 3, t: 0.028, over: 0.06, ridge: C.stone_dk });
	ridgeLantern(B, hx, hz - 0.03, y + H + rise - 0.04, D * 0.66, 0.14, 0.06);
	// 正门、门前石阶
	const arch = new THREE.Shape(); arch.moveTo(-0.07, 0); arch.lineTo(-0.07, 0.15); arch.absarc(0, 0.15, 0.07, Math.PI, 0, true); arch.lineTo(0.07, 0);
	B.add(C.ink2, new THREE.ExtrudeGeometry(arch, { depth: 0.02, bevelEnabled: false, curveSegments: 8 }), T(hx, y, fz - 0.01));
	B.add(C.stone3, new THREE.TorusGeometry(0.078, 0.014, 4, 12, Math.PI), T(hx, y + 0.15, fz + 0.006));
	stair(B, hx, y, fz + 0.06, 0.2, 2, 0.03, 0.05);
	// 正面三层窗（金框）、二层两窗之间挂文明色幡
	for (const s of [-1, 1]) for (const [yy, hh] of [[0.08, 0.16], [0.355, 0.16], [0.63, 0.15]]) archWindow(B, hx + s * 0.19, y + yy, fz + 0.002, 0, 0.05, hh, GOLD);
	archWindow(B, hx, y + 0.63, fz + 0.002, 0, 0.05, 0.15, GOLD);
	for (const s of [-1, 1]) banner(B, hx + s * 0.085, y + 0.56, fz + 0.006, civ, 1.25);
	// 右墙露在车间上面的窗
	for (let k = 0; k < 3; k++) archWindow(B, hx + W / 2 + 0.004, y + 0.62, hz - 0.24 + k * 0.24, Math.PI / 2, 0.05, 0.15, GOLD);
	// 山墙：金框玫瑰窗，中间一只眼；檐角卷须
	const ry0 = y + H + 0.135;
	B.add(GOLD, new THREE.TorusGeometry(0.115, 0.013, 5, 24), T(hx, ry0, fz + 0.01));
	for (let k = 0; k < 8; k++) { const a = k / 8 * 6.2832; B.add(GOLD, new THREE.BoxGeometry(0.006, 0.105, 0.006), T(hx + Math.cos(a) * 0.058, ry0 + Math.sin(a) * 0.058, fz + 0.012, 0, 0, a + Math.PI / 2)); }
	B.add({ col: C.win, emi: true, win: true, snow: false }, new THREE.CylinderGeometry(0.11, 0.11, 0.01, 24), T(hx, ry0, fz + 0.004, Math.PI / 2, 0, 0));
	eyeSigil(B, g, hx, ry0, fz + 0.016, 0, 0.95);
	for (const s of [-1, 1]) tentacleCurl(B, hx + s * (W / 2 + 0.03), y + H - 0.02, fz, 0.9, C.stone_dk, s > 0 ? Math.PI : 0);
	// 印刷车间：贴着右墙的红砖长房，三道锯齿天窗（竖面玻璃朝镜头），后角一根铁烟囱
	const ww = 0.38, wd = 0.62, wh = 0.36, wx = hx + W / 2 + ww / 2, wz = hz - D / 2 + wd / 2 + 0.02, wf = wz + wd / 2, tl = wd / 3;
	masonryBox(B, wx, y, wz, ww, wh, wd, BRICK, seed + 50, 0.04);
	B.add(C.stone2, new THREE.BoxGeometry(ww + 0.03, 0.045, wd + 0.03), T(wx, y + 0.0225, wz));
	B.add(IRON, new THREE.BoxGeometry(ww + 0.02, 0.022, wd + 0.02), T(wx, y + wh + 0.011, wz));
	for (let i = 0; i < 3; i++) {
		const zf = wf - i * tl, ty = y + wh + 0.022, tri = new THREE.Shape([v2(0, 0), v2(tl, 0), v2(0, 0.14)]);
		B.add(C.slate, new THREE.ExtrudeGeometry(tri, { depth: ww + 0.04, bevelEnabled: false }), T(wx - ww / 2 - 0.02, ty, zf, 0, Math.PI / 2, 0));
		B.add(GLASS_UD, new THREE.BoxGeometry(ww - 0.02, 0.105, 0.008), T(wx, ty + 0.066, zf + 0.004));
		for (let k = 0; k <= 4; k++) B.add(IRON, new THREE.BoxGeometry(0.008, 0.118, 0.012), T(wx - (ww - 0.02) / 2 + k * (ww - 0.02) / 4, ty + 0.066, zf + 0.006));
		B.add(IRON, new THREE.BoxGeometry(ww + 0.04, 0.012, 0.014), T(wx, ty + 0.137, zf + 0.002));
	}
	archWindow(B, wx - 0.07, y + 0.09, wf + 0.006, 0, 0.1, 0.2, IRON);
	B.add(C.ink2, new THREE.BoxGeometry(0.09, 0.2, 0.02), T(wx + 0.11, y + 0.1, wf + 0.004));
	for (const dz of [-0.17, 0.05]) archWindow(B, wx + ww / 2 + 0.004, y + 0.11, wz + dz, Math.PI / 2, 0.07, 0.16, IRON);
	ironStack(B, g, wx + 0.1, y + wh, wz - 0.2, 0.74, 0.04);
	puffs(B, wx + 0.1, y + wh + 0.8, wz - 0.2, 3, seed + 2);
	// 钟楼：读书塔加高，塔上一段四面钟，锥顶上还是那只金色浑仪；触须石阶绕塔而上
	const tx = -0.44, tz = -0.32, th = 1.3;
	masonryDrum(B, tx, y, tz, 0.17, th, 12, ASHLAR, seed + 30, 0.06);
	for (const yy of [0.2, 0.48, 0.76, 1.04]) archWindow(B, tx, y + yy, tz + 0.172, 0, 0.045, 0.12, GOLD);
	B.add(C.stone3, new THREE.CylinderGeometry(0.235, 0.2, 0.035, 14), T(tx, y + th + 0.0175, tz));
	for (let k = 0; k < 16; k++) { const a = k / 16 * 6.2832; B.add(C.wood_dk, new THREE.CylinderGeometry(0.004, 0.004, 0.06, 4), T(tx + Math.cos(a) * 0.22, y + th + 0.065, tz + Math.sin(a) * 0.22)); }
	const cy0 = y + th + 0.035, cs = 0.27, chh = 0.32;
	masonryBox(B, tx, cy0, tz, cs, chh, cs, ASHLAR, seed + 31, 0.05);
	for (const [ax, az, ry] of [[0, 1, 0], [1, 0, Math.PI / 2], [-1, 0, -Math.PI / 2], [0, -1, Math.PI]]) clockFace(B, tx + ax * (cs / 2 + 0.006), cy0 + chh / 2, tz + az * (cs / 2 + 0.006), ry, 0.105);
	for (const sx of [-1, 1]) for (const sz of [-1, 1]) B.add(GOLD, new THREE.BoxGeometry(0.03, chh, 0.03), T(tx + sx * cs / 2, cy0 + chh / 2, tz + sz * cs / 2));
	B.add(C.stone3, new THREE.BoxGeometry(cs + 0.08, 0.035, cs + 0.08), T(tx, cy0 + chh + 0.0175, tz));
	coneRoof(B, tx, cy0 + chh + 0.035, tz, 0.2, 0.5, C.slate, 12);
	const ay = cy0 + chh + 0.035 + 0.5 + 0.15;
	for (const [rx, rz] of [[0, 0], [Math.PI / 2, 0], [0.4, 0.9]]) B.add(GOLD, new THREE.TorusGeometry(0.065, 0.006, 5, 20), T(tx, ay, tz, rx, rz, 0));
	B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.02, 8, 6), T(tx, ay, tz));
	tentacleSpiral(B, tx, y, tz, 0.215, th, 2.0, C.stone_dk, 0.03);
	// 绕塔飘的发光书
	for (let k = 0; k < 6; k++) {
		const a = k / 6 * 6.2832 + 0.3, bx = tx + Math.cos(a) * 0.38, bz = tz + Math.sin(a) * 0.32, by = y + 0.75 + k * 0.2, fb = new Batch();
		book(fb, 0, 0, 0, a, 1.2, [C.occult, C.slate, 0x2f6a5a][k % 3]);
		const fg = new THREE.Group(); fb.into(fg, { cast: false }); fg.position.set(bx, by, bz); fg.rotation.set(0.5, 0, 0.3); fg.userData.y0 = by; fg.userData.ph = k * 1.3; g.add(fg); FLOATERS.push(fg);
		const h = halo(0xffd890, 0.3, 'lamp'); h.position.set(bx, by, bz); fg.userData.halo = h; g.add(h);
	}
	// 门前左：1 级留下的讲经台 + 摊开的大书 + 红烛
	const lx = -0.3, lz = 0.4;
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.018, 0.026, 0.18, 6), T(lx, y + 0.09, lz));
	B.add(C.wood, new THREE.BoxGeometry(0.2, 0.025, 0.15), T(lx, y + 0.19, lz, -0.45, 0, 0));
	for (const s of [-1, 1]) B.add(C.cream, new THREE.BoxGeometry(0.085, 0.012, 0.13), T(lx + s * 0.045, y + 0.207, lz, -0.45, 0, s * -0.12));
	B.add(C.occult, new THREE.BoxGeometry(0.004, 0.016, 0.13), T(lx, y + 0.2, lz, -0.45, 0, 0));
	redCandles(B, g, lx + 0.15, y, lz + 0.05, 4, r, 1.1);
	for (let k = 0; k < 4; k++) book(B, lx - 0.2 + (k % 2) * 0.03, y + 0.012 + k * 0.024, lz + 0.1, k * 0.4, 1, [C.occult, C.slate, 0x2f6a5a, C.wood][k]);
	// 门前右：印刷机、晾纸绳上一排印张、成捆的报纸、2 级留下的铜像
	press(B, g, 0.6, y, 0.36);
	const pz = wf + 0.12;
	for (const x of [0.42, 0.8]) B.add(DARKWOOD, new THREE.CylinderGeometry(0.008, 0.01, 0.34, 5), T(x, y + 0.17, pz));
	for (const hy of [0.31, 0.22]) {
		B.add(C.ink2, new THREE.CylinderGeometry(0.002, 0.002, 0.38, 3), T(0.61, y + hy, pz, 0, 0, Math.PI / 2));
		for (let k = 0; k < 6; k++) {
			const x = 0.46 + k * 0.06;
			B.add({ col: C.cream, ds: true, snow: false }, new THREE.PlaneGeometry(0.042, 0.058), T(x, y + hy - 0.031, pz + 0.002));
			for (let l = 0; l < 3; l++) B.add({ col: C.ink2, ds: true, snow: false }, new THREE.PlaneGeometry(0.03, 0.004), T(x, y + hy - 0.016 - l * 0.013, pz + 0.003));
		}
	}
	for (let k = 0; k < 5; k++) B.add(k % 2 ? C.cream : C.cream_sh, new THREE.BoxGeometry(0.08, 0.014, 0.1), T(0.79, y + 0.007 + k * 0.014, 0.42, 0, k * 0.12, 0));
	statue(B, 0.36, y, 0.62, -0.3, C.bronze);
	book(B, 0.33, y + 0.27, 0.645, -0.3, 0.5, C.occult);
	for (let k = 0; k < 3; k++) { const a = 2.6 + k * 0.5; mossBlob(B, Math.cos(a) * 0.62, y + 0.02, Math.sin(a) * 0.6, 0.04, seed + k); }
	B.into(g);
	return g;
}

// ---------- 第一批的线表（预览页读） ----------
// lv 第几级；status 沿用（画风重做已做、已导进 UE 的件）/ 新做
export const LINES = [
	{ id: 'Granary', zh: '粮仓线', levels: [
		{ id: 'Granary', zh: '粮仓', lv: 1, status: '新做', make: civ => granary({ tier: 1, civ }) },
		{ id: 'GrainTower', zh: '储粮塔', lv: 2, status: '新做', make: civ => granary({ tier: 2, civ }) },
	] },
	{ id: 'Smithing', zh: '锻造线', levels: [
		{ id: 'Smithy', zh: '铁匠铺', lv: 1, status: '沿用', make: civ => forge({ tier: 1, civ }) },
		{ id: 'Forgeworks', zh: '大锻造坊', lv: 2, status: '沿用', make: civ => forge({ tier: 2, civ }) },
		{ id: 'SteamForge', zh: '蒸汽锻炉', lv: 3, status: '新做', make: civ => steamForge({ civ }) },
	] },
	{ id: 'Learning', zh: '学问线', levels: [
		{ id: 'Library', zh: '藏书室', lv: 1, status: '沿用', make: civ => campus({ tier: 1, civ }) },
		{ id: 'SageAcademy', zh: '图书馆', lv: 2, status: '沿用', make: civ => campus({ tier: 2, civ }) },
		{ id: 'PrintingHouse', zh: '印刷馆', lv: 3, status: '新做', make: civ => printingHouse({ civ }) },
	] },
];
