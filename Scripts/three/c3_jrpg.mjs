// C3-9 日式西幻样张（用户 2026-11-11：「再做两个日式西幻的我看看感觉」，和 c3_dark.mjs 的黑暗奇幻样张并排比）。
// 日式西幻 = 日本 RPG / 动画里的欧式小镇：奶白灰泥墙 + 深色木骨架、又陡又大的彩色屋顶（青蓝、橘红）、圆塔尖帽顶、
// 暖黄的窗、花箱与藤、吊着的木招牌、魔法水晶灯；比例矮胖可爱，干净明亮，不放骷髅和血。
// 两件对着黑暗奇幻的同一条线做：粮仓线 1 级、锻造线 3 级（蒸汽锻炉）。
// 原点在格子顶面中心，+Z 朝镜头，米为单位。只给预览页 c3_buildings.html 用。
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight } from './style/kit.mjs';
import { shade, local, masonryBox, masonryDrum, tiledGable, gableEnd, coneRoof, STONE } from './style/build.mjs';
import { DARKWOOD, puffs, taperTube, flat } from './c3_parts.mjs';

const PLASTER = 0xf2e6cc, PLASTER_SH = 0xd9c8a6, TIMBER = 0x4a2c22, ROOF_TEAL = 0x2f8296, ROOF_ORG = 0xd8602a, ROOF_RED = 0xb23a2e;
const BRASS = 0xd8a43a, BRASS_DK = 0x9a6e22, MANA = 0x6ad8ff, LEAF = 0x4f9a52, WHEAT = 0xe6b844;
const WIN = { col: 0xffd070, glass: true, snow: false };
const emi = col => ({ col, emi: true, snow: false });
const Y0 = 0.006;

// ---------- 共用小件 ----------
// 朝 +Z 的一面木骨架：四边框 + 中间横档 + 两道斜撑
function timberFace(B, cx, y, z, w, h, cross = true) {
	const t = 0.035;
	for (const s of [-1, 1]) B.add(TIMBER, new THREE.BoxGeometry(t, h, t), T(cx + s * (w / 2 - t / 2), y + h / 2, z));
	for (const dy of [0, h / 2, h]) B.add(TIMBER, new THREE.BoxGeometry(w, t, t), T(cx, y + dy, z));
	if (cross) for (const s of [-1, 1]) { const dx = w / 4, a = Math.atan2(h / 2, w / 2 - t); B.add(TIMBER, new THREE.BoxGeometry(Math.hypot(w / 2 - t, h / 2), t * 0.8, t * 0.8), T(cx + s * dx, y + h * 0.25, z, 0, 0, s * a)); }
}
// 两坡陡顶，山墙朝镜头；山墙面带木骨架和一扇小圆窗
function steepRoof(B, cx, cz, w, d, y, rise, col, wall = PLASTER) {
	tiledGable(B, cx, cz, 0, w, d, y, rise, col, { rows: 4, t: 0.05, over: 0.09, ridge: shade(col, 0.7) });
	gableEnd(B, cx, cz, 0, w, y, rise, wall, d / 2 + 0.005);
	const fz = cz + d / 2 + 0.012;
	B.add(TIMBER, new THREE.BoxGeometry(0.03, rise * 0.86, 0.03), T(cx, y + rise * 0.43, fz));
	B.add(TIMBER, new THREE.BoxGeometry(w * 0.5, 0.03, 0.03), T(cx, y + rise * 0.42, fz));
	B.add(TIMBER, new THREE.TorusGeometry(0.06, 0.014, 5, 14), T(cx, y + rise * 0.2, fz + 0.006));
	B.add(WIN, new THREE.CircleGeometry(0.055, 14), T(cx, y + rise * 0.2, fz + 0.004));
}
function roundDoor(B, x, y, z, w, h, col = 0x6a3a26) {
	B.add(col, new THREE.BoxGeometry(w, h - w / 2, 0.03), T(x, y + (h - w / 2) / 2, z));
	B.add(col, new THREE.CylinderGeometry(w / 2, w / 2, 0.03, 14, 1, false, 0, Math.PI), T(x, y + h - w / 2, z, Math.PI / 2, Math.PI / 2, 0));
	B.add(TIMBER, new THREE.TorusGeometry(w / 2 + 0.012, 0.016, 5, 14, Math.PI), T(x, y + h - w / 2, z + 0.012));
	for (const s of [-1, 1]) B.add(TIMBER, new THREE.BoxGeometry(0.03, h - w / 2, 0.04), T(x + s * (w / 2 + 0.012), y + (h - w / 2) / 2, z + 0.004));
	B.add(BRASS, new THREE.SphereGeometry(0.014, 6, 5), T(x + w * 0.28, y + h * 0.38, z + 0.022));
}
function windowBox(B, x, y, z, w = 0.14, h = 0.16, flowers = true) {
	B.add(TIMBER, new THREE.BoxGeometry(w + 0.04, h + 0.04, 0.02), T(x, y, z));
	B.add(WIN, new THREE.BoxGeometry(w, h, 0.024), T(x, y, z + 0.002));
	B.add(TIMBER, new THREE.BoxGeometry(0.014, h, 0.03), T(x, y, z + 0.002)); B.add(TIMBER, new THREE.BoxGeometry(w, 0.014, 0.03), T(x, y, z + 0.002));
	if (!flowers) return;
	B.add(0x7a4a30, new THREE.BoxGeometry(w + 0.06, 0.04, 0.06), T(x, y - h / 2 - 0.03, z + 0.035));
	for (let i = 0; i < 4; i++) { const fx = x - w / 2 + (i + 0.5) * w / 4 * 1.1 - 0.008; B.add(LEAF, new THREE.SphereGeometry(0.03, 6, 5), T(fx, y - h / 2 - 0.005, z + 0.04)); B.add([0xf06a8a, 0xffe07a, 0xf2f2f2, 0xf08a4a][i], new THREE.SphereGeometry(0.018, 6, 5), T(fx + 0.006, y - h / 2 + 0.02, z + 0.05)); }
}
// 吊着的木招牌：横杆 + 两根链 + 木牌 + 牌上一个图形（icon 是 Shape 的点）
function signboard(B, x, y, z, icon, col = WHEAT) {
	B.add(TIMBER, new THREE.BoxGeometry(0.03, 0.03, 0.26), T(x, y, z + 0.13));
	B.add(BRASS_DK, new THREE.SphereGeometry(0.02, 6, 5), T(x, y, z + 0.27));
	for (const s of [-1, 1]) B.add(C.ink2, new THREE.CylinderGeometry(0.004, 0.004, 0.05, 3), T(x, y - 0.04, z + 0.16 + s * 0.06));
	B.add(0x8a5a3a, new THREE.BoxGeometry(0.024, 0.15, 0.2), T(x, y - 0.14, z + 0.16));
	B.add(TIMBER, new THREE.BoxGeometry(0.03, 0.02, 0.22), T(x, y - 0.065, z + 0.16));
	for (const s of [-1, 1]) B.add({ col, ds: true, snow: false }, new THREE.ShapeGeometry(new THREE.Shape(icon.map(p => v2(p[0], p[1])))), T(x + s * 0.014, y - 0.14, z + 0.16, 0, s * Math.PI / 2, 0));
}
function barrel(B, x, y, z, k = 1) {
	B.add(0x8a5a3a, new THREE.CylinderGeometry(0.055 * k, 0.055 * k, 0.13 * k, 10), T(x, y + 0.065 * k, z));
	B.add(0x9a6a44, new THREE.CylinderGeometry(0.063 * k, 0.063 * k, 0.06 * k, 10), T(x, y + 0.065 * k, z));
	for (const dy of [0.025, 0.105]) B.add(C.ink2, new THREE.TorusGeometry(0.057 * k, 0.006 * k, 4, 12), T(x, y + dy * k, z, Math.PI / 2, 0, 0));
}
function sack(B, x, y, z, k, seed) {
	const col = [0xe0cc98, 0xcbb47c, 0xead8a8][seed % 3];
	B.add(col, jitter(new THREE.SphereGeometry(0.05 * k, 8, 6), 0.007 * k, seed), T(x, y + 0.04 * k, z, 0, seed, 0, 1, 0.85, 0.8));
	B.add(shade(col, 0.8), new THREE.ConeGeometry(0.016 * k, 0.03 * k, 5), T(x, y + 0.085 * k, z));
}
function sheaf(B, x, y, z, k = 1) {
	B.add(0xcfa850, new THREE.CylinderGeometry(0.022 * k, 0.04 * k, 0.18 * k, 7), T(x, y + 0.09 * k, z));
	B.add(WHEAT, new THREE.ConeGeometry(0.06 * k, 0.1 * k, 8), T(x, y + 0.21 * k, z, Math.PI, 0, 0));
}
function bush(B, x, y, z, k, seed, flower = 0xf06a8a) {
	B.add(LEAF, jitter(new THREE.IcosahedronGeometry(0.07 * k, 1), 0.02 * k, seed), T(x, y + 0.05 * k, z, 0, 0, 0, 1, 0.75, 1));
	for (let i = 0; i < 4; i++) { const a = i * 1.7 + seed; B.add(flower, new THREE.SphereGeometry(0.016 * k, 5, 4), T(x + Math.cos(a) * 0.045 * k, y + 0.085 * k, z + Math.sin(a) * 0.045 * k)); }
}
// 魔法水晶灯：木杆、铜托、浮着的蓝水晶
function manaLamp(B, g, x, y, z, h, light = false) {
	B.add(TIMBER, new THREE.CylinderGeometry(0.012, 0.016, h, 6), T(x, y + h / 2, z));
	B.add(BRASS, new THREE.TorusGeometry(0.035, 0.008, 5, 12), T(x, y + h + 0.02, z, Math.PI / 2, 0, 0));
	B.add(emi(MANA), flat(new THREE.OctahedronGeometry(1, 0)), T(x, y + h + 0.075, z, 0, 0.5, 0, 0.028, 0.06, 0.028));
	const hl = halo(MANA, 0.4, 'lamp'); hl.position.set(x, y + h + 0.075, z); g.add(hl);
	if (light) { const l = plight(MANA, 0.6, 2); l.position.set(x, y + h + 0.1, z + 0.05); g.add(l); }
}
function pennant(B, x, y, z, civ, k = 1) {
	B.add(TIMBER, new THREE.CylinderGeometry(0.006, 0.006, 0.2 * k, 4), T(x, y + 0.1 * k, z));
	B.add({ col: civ, ds: true, snow: false }, new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(0.16 * k, -0.035 * k), v2(0, -0.07 * k)])), T(x, y + 0.2 * k, z));
	B.add(BRASS, new THREE.SphereGeometry(0.012 * k, 6, 5), T(x, y + 0.205 * k, z));
}
// 脚下一小段石板路
function cobble(B, x, z, n, seed) {
	const r = rng(seed);
	for (let i = 0; i < n; i++) { const s = 0.05 + r() * 0.035; B.add({ col: [0xc8bfae, 0xb4aa9a, 0xd6cdbc][i % 3], detail: true }, jitter(new THREE.CylinderGeometry(s, s, 0.014, 6), 0.01, seed + i), T(x + (r() - 0.5) * 0.36, 0.006, z + (r() - 0.5) * 0.3, 0, r() * 3, 0)); }
}

// ====================================================================
// 粮仓线 1 级（日式西幻样张）：风车磨坊仓
// 一座矮胖的奶白圆塔当仓身：石头塔脚、两道木箍、青蓝尖帽顶、帽尖文明色三角旗；正面四片帆布风车叶；
// 右边靠着一间橘红陡顶的木骨架小屋（圆拱门、带花箱的窗、吊着的麦穗招牌）；门前石板路、麻袋、木桶、麦捆、花丛、一盏水晶灯。
// ====================================================================
export function jrpgGranary({ civ = 0x3a6fc8, seed = 401 } = {}) {
	const g = new THREE.Group(), B = new Batch(), tx = -0.22, tz = -0.12, rb = 0.42, rt = 0.31, th = 0.88;
	cobble(B, 0.1, 0.62, 12, seed);
	// 圆塔
	masonryDrum(B, tx, Y0, tz, rb + 0.03, 0.16, 14, STONE, seed, 0.055);
	B.add(PLASTER, new THREE.CylinderGeometry(rt, rb, th, 14), T(tx, Y0 + 0.14 + th / 2, tz));
	for (const f of [0.3, 0.72]) { const rr = rb - (rb - rt) * f; B.add(TIMBER, new THREE.TorusGeometry(rr + 0.004, 0.02, 5, 20), T(tx, Y0 + 0.14 + th * f, tz, Math.PI / 2, 0, 0)); }
	for (let i = 0; i < 7; i++) { const a = i / 7 * 6.2832 + 0.2, f0 = 0.3, f1 = 0.72, r0 = rb - (rb - rt) * f0 + 0.004, r1 = rb - (rb - rt) * f1 + 0.004; if (Math.sin(a) < -0.2) continue; B.add(TIMBER, new THREE.BoxGeometry(0.03, th * 0.42, 0.03), T(tx + Math.cos(a) * (r0 + r1) / 2, Y0 + 0.14 + th * 0.51, tz + Math.sin(a) * (r0 + r1) / 2, 0, -a, 0)); }
	const ry0 = Y0 + 0.14 + th;
	B.add(shade(ROOF_TEAL, 0.75), new THREE.CylinderGeometry(rt + 0.03, rt + 0.12, 0.06, 14), T(tx, ry0 + 0.01, tz));
	coneRoof(B, tx, ry0 + 0.03, tz, rt + 0.11, 0.56, ROOF_TEAL, 14);
	B.add(BRASS, new THREE.SphereGeometry(0.028, 8, 6), T(tx, ry0 + 0.6, tz));
	pennant(B, tx, ry0 + 0.61, tz, civ, 1.3);
	// 塔门、塔窗
	const fzT = tz + rb - 0.02;
	roundDoor(B, tx, Y0, fzT + 0.02, 0.2, 0.3);
	windowBox(B, tx, Y0 + 0.14 + th * 0.5, tz + rb - (rb - rt) * 0.5 + 0.004, 0.11, 0.13, false);
	// 风车叶：轴略朝上仰，俯视也看得到
	const hub = [tx, Y0 + 0.14 + th * 0.86, tz + rt + 0.1];
	B.add(TIMBER, new THREE.CylinderGeometry(0.03, 0.03, 0.2, 8), T(hub[0], hub[1], hub[2] - 0.06, Math.PI / 2 - 0.3, 0, 0));
	const W = local(B, T(hub[0], hub[1], hub[2] + 0.04, -0.3, 0, 0.35));
	W.add(BRASS, new THREE.SphereGeometry(0.04, 8, 6), T(0, 0, 0.01));
	for (let i = 0; i < 4; i++) {
		const a = i * Math.PI / 2, A = local(W, T(0, 0, 0, 0, 0, a));
		A.add(TIMBER, new THREE.BoxGeometry(0.024, 0.62, 0.02), T(0, 0.31, 0));
		A.add({ col: 0xf6eedc, ds: true, snow: false }, new THREE.PlaneGeometry(0.15, 0.44), T(0.085, 0.38, 0.004));
		for (let k = 0; k < 4; k++) A.add(TIMBER, new THREE.BoxGeometry(0.16, 0.012, 0.014), T(0.085, 0.17 + k * 0.14, 0.006));
		A.add(TIMBER, new THREE.BoxGeometry(0.012, 0.44, 0.014), T(0.163, 0.38, 0.006));
	}
	// 小屋
	const hx = 0.42, hz = -0.02, hw = 0.62, hd = 0.62, wh = 0.34, fz = hz + hd / 2;
	masonryBox(B, hx, Y0, hz, hw + 0.04, 0.08, hd + 0.04, STONE, seed + 3, 0.04);
	B.add(PLASTER, new THREE.BoxGeometry(hw, wh, hd), T(hx, Y0 + 0.08 + wh / 2, hz));
	timberFace(B, hx, Y0 + 0.08, fz + 0.012, hw, wh, false);
	B.add(TIMBER, new THREE.BoxGeometry(0.035, wh, hd), T(hx + hw / 2, Y0 + 0.08 + wh / 2, hz));
	steepRoof(B, hx, hz, hw, hd, Y0 + 0.08 + wh, 0.46, ROOF_ORG);
	roundDoor(B, hx - 0.13, Y0 + 0.08, fz + 0.02, 0.17, 0.27);
	windowBox(B, hx + 0.14, Y0 + 0.08 + wh * 0.55, fz + 0.014, 0.12, 0.13);
	signboard(B, hx + hw / 2 - 0.02, Y0 + 0.08 + wh + 0.06, fz, [[0, -0.05], [0.02, -0.01], [0.035, 0.03], [0, 0.055], [-0.035, 0.03], [-0.02, -0.01]]);
	// 烟囱
	B.add(0xc0b6a6, new THREE.BoxGeometry(0.1, 0.34, 0.1), T(hx + 0.16, Y0 + 0.08 + wh + 0.36, hz - 0.14));
	B.add(shade(ROOF_ORG, 0.8), new THREE.BoxGeometry(0.13, 0.03, 0.13), T(hx + 0.16, Y0 + 0.08 + wh + 0.54, hz - 0.14));
	puffs(B, hx + 0.16, Y0 + 0.08 + wh + 0.56, hz - 0.14, 3, seed + 2, 0xf4f0ea, 0.8);
	// 门前
	for (const [dx, dz, dy] of [[-0.07, 0, 0], [0.03, 0.02, 0], [-0.02, 0.01, 0.07]]) sack(B, -0.5 + dx, Y0 + dy, 0.5 + dz, 1.3, seed + Math.round(dx * 100) + Math.round(dy * 50) + 9);
	barrel(B, 0.62, Y0, 0.5, 1.2); barrel(B, 0.74, Y0, 0.4, 1.0);
	sheaf(B, -0.72, Y0, 0.22, 1.3); sheaf(B, -0.8, Y0, 0.1, 1.1);
	bush(B, 0.82, Y0, 0.12, 1.3, seed + 1); bush(B, -0.62, Y0, -0.4, 1.4, seed + 2, 0xffe07a); bush(B, 0.2, Y0, 0.78, 1.0, seed + 3, 0xf2f2f2);
	manaLamp(B, g, 0.12, Y0, 0.46, 0.3, true);
	B.into(g); return g;
}

// ====================================================================
// 锻造线 3 级（日式西幻样张）：魔导工房
// 石头底层 + 出挑的木骨架二层 + 又陡又大的橘红屋顶（屋顶上一扇老虎窗）；正面一口圆拱炉门亮着火；
// 左后一根大石烟囱；右边一座黄铜魔导炉：圆肚铜罐、压力表、铜管接进屋里，罐顶铜环里浮着一块蓝水晶；
// 山墙上一只铜齿轮；吊着的锤子招牌；门前铁砧、木桶、成捆的铁锭、水晶灯。
// ====================================================================
export function jrpgForge({ civ = 0x3a6fc8, seed = 411 } = {}) {
	const g = new THREE.Group(), B = new Batch(), cx = -0.14, cz = -0.1, w = 0.96, d = 0.8, h1 = 0.36, h2 = 0.26, fz = cz + d / 2;
	cobble(B, 0, 0.62, 14, seed);
	// 底层石墙、二层出挑
	masonryBox(B, cx, Y0, cz, w, h1, d, STONE, seed, 0.06);
	B.add(TIMBER, new THREE.BoxGeometry(w + 0.12, 0.04, d + 0.12), T(cx, Y0 + h1 + 0.02, cz));
	const y2 = Y0 + h1 + 0.04, w2 = w + 0.08, d2 = d + 0.08, fz2 = cz + d2 / 2;
	B.add(PLASTER, new THREE.BoxGeometry(w2, h2, d2), T(cx, y2 + h2 / 2, cz));
	timberFace(B, cx, y2, fz2 + 0.012, w2, h2);
	for (const s of [-1, 1]) B.add(TIMBER, new THREE.BoxGeometry(0.035, h2, d2), T(cx + s * w2 / 2, y2 + h2 / 2, cz));
	for (const s of [-1, 1]) windowBox(B, cx + s * 0.25, y2 + h2 * 0.52, fz2 + 0.016, 0.11, 0.12, s > 0);
	const yr = y2 + h2, rise = 0.62;
	steepRoof(B, cx, cz, w2, d2, yr, rise, ROOF_ORG);
	// 山墙上的铜齿轮
	const GL = local(B, T(cx, yr + rise * 0.55, fz2 + 0.03));
	GL.add(BRASS, new THREE.TorusGeometry(0.06, 0.018, 5, 14), T(0, 0, 0));
	for (let i = 0; i < 8; i++) { const a = i / 8 * 6.2832; GL.add(BRASS, new THREE.BoxGeometry(0.03, 0.035, 0.03), T(Math.cos(a) * 0.085, Math.sin(a) * 0.085, 0, 0, 0, a + Math.PI / 2)); }
	GL.add(BRASS_DK, new THREE.SphereGeometry(0.022, 6, 5), T(0, 0, 0.01));
	// 炉门：圆拱里亮着火；旁边一扇木门
	const ox = cx - 0.18;
	B.add(C.ink2, new THREE.BoxGeometry(0.3, 0.16, 0.04), T(ox, Y0 + 0.08, fz + 0.004));
	B.add(C.ink2, new THREE.CylinderGeometry(0.15, 0.15, 0.04, 16, 1, false, 0, Math.PI), T(ox, Y0 + 0.16, fz + 0.004, Math.PI / 2, Math.PI / 2, 0));
	B.add(emi(C.ember), new THREE.CircleGeometry(0.12, 14), T(ox, Y0 + 0.12, fz + 0.028, 0, 0, 0, 1, 0.9, 1));
	B.add(emi(C.flame_in), new THREE.CircleGeometry(0.065, 12), T(ox, Y0 + 0.09, fz + 0.03));
	B.add(0xc8bfae, new THREE.TorusGeometry(0.16, 0.026, 5, 16, Math.PI), T(ox, Y0 + 0.16, fz + 0.02));
	const pl = plight(C.ember, 0.9, 2.2); pl.position.set(ox, Y0 + 0.15, fz + 0.25); g.add(pl);
	const hm = halo(C.ember, 0.6, 'lamp'); hm.position.set(ox, Y0 + 0.14, fz + 0.06); g.add(hm);
	roundDoor(B, cx + 0.26, Y0, fz + 0.02, 0.17, 0.28);
	signboard(B, cx + w2 / 2 - 0.03, y2 + h2 - 0.01, fz2, [[-0.045, 0.02], [0.045, 0.02], [0.045, 0.05], [-0.045, 0.05], [-0.045, 0.02], [-0.01, 0.02], [-0.01, -0.055], [0.01, -0.055], [0.01, 0.02]], 0xe8e0d0);
	// 大石烟囱
	const sx = cx - 0.3, sz = cz - 0.2, sh = 1.25;
	masonryBox(B, sx, Y0 + h1, sz, 0.2, sh, 0.2, STONE, seed + 5, 0.06);
	B.add(0xc8bfae, new THREE.BoxGeometry(0.26, 0.05, 0.26), T(sx, Y0 + h1 + sh + 0.025, sz));
	B.add(emi(C.ember), new THREE.BoxGeometry(0.14, 0.01, 0.14), T(sx, Y0 + h1 + sh + 0.052, sz));
	puffs(B, sx, Y0 + h1 + sh + 0.06, sz, 4, seed + 1, 0xe6e0da, 1.1);
	// 黄铜魔导炉
	const bx = 0.62, bz = 0.1, br = 0.19;
	masonryDrum(B, bx, Y0, bz, br + 0.03, 0.08, 12, STONE, seed + 7, 0.04);
	B.add(BRASS, new THREE.CylinderGeometry(br, br, 0.42, 14), T(bx, Y0 + 0.29, bz));
	B.add(BRASS, new THREE.SphereGeometry(br, 14, 8, 0, 6.2832, 0, Math.PI / 2), T(bx, Y0 + 0.5, bz, 0, 0, 0, 1, 0.7, 1));
	for (const dy of [0.1, 0.3, 0.49]) B.add(BRASS_DK, new THREE.TorusGeometry(br + 0.004, 0.014, 4, 18), T(bx, Y0 + dy, bz, Math.PI / 2, 0, 0));
	for (let i = 0; i < 10; i++) { const a = i / 10 * 6.2832; B.add(BRASS_DK, new THREE.SphereGeometry(0.011, 5, 4), T(bx + Math.cos(a) * (br + 0.006), Y0 + 0.2, bz + Math.sin(a) * (br + 0.006))); }
	B.add(PLASTER, new THREE.CylinderGeometry(0.045, 0.045, 0.012, 14), T(bx, Y0 + 0.36, bz + br + 0.006, Math.PI / 2, 0, 0));
	B.add(BRASS_DK, new THREE.TorusGeometry(0.047, 0.008, 4, 14), T(bx, Y0 + 0.36, bz + br + 0.01));
	B.add(ROOF_RED, new THREE.BoxGeometry(0.006, 0.04, 0.004), T(bx + 0.008, Y0 + 0.37, bz + br + 0.014, 0, 0, -0.6));
	B.add(emi(MANA), new THREE.BoxGeometry(0.1, 0.03, 0.01), T(bx, Y0 + 0.2, bz + br + 0.004));
	// 罐顶：铜环里浮着蓝水晶
	const cy = Y0 + 0.82;
	B.add(BRASS_DK, new THREE.CylinderGeometry(0.035, 0.05, 0.08, 8), T(bx, Y0 + 0.67, bz));
	for (const s of [-1, 1]) taperTube(B, BRASS, [[bx + s * 0.03, Y0 + 0.7, bz], [bx + s * 0.13, cy - 0.04, bz], [bx + s * 0.12, cy + 0.08, bz]], 0.012, 0.008, 10, 6);
	B.add(BRASS, new THREE.TorusGeometry(0.115, 0.012, 5, 20), T(bx, cy + 0.02, bz, 0, 0.5, 0));
	B.add(emi(MANA), flat(new THREE.OctahedronGeometry(1, 0)), T(bx, cy + 0.02, bz, 0, 0.4, 0, 0.055, 0.11, 0.055));
	const hc = halo(MANA, 0.7, 'eye'); hc.position.set(bx, cy + 0.02, bz); g.add(hc);
	const cl = plight(MANA, 0.7, 2.2); cl.position.set(bx, cy + 0.05, bz + 0.1); g.add(cl);
	// 铜管接进屋
	taperTube(B, BRASS, [[bx - br * 0.9, Y0 + 0.4, bz - 0.02], [bx - 0.3, Y0 + 0.47, bz - 0.04], [bx - 0.34, Y0 + 0.3, bz - 0.06], [cx + w / 2 - 0.02, Y0 + 0.26, bz - 0.08]], 0.028, 0.028, 18, 8);
	taperTube(B, BRASS_DK, [[bx - 0.05, Y0 + 0.5, bz - br * 0.9], [bx - 0.1, Y0 + 0.7, bz - 0.3], [cx + w2 / 2 + 0.01, y2 + h2 * 0.6, cz - 0.1]], 0.022, 0.022, 14, 8);
	// 门前：铁砧、铁锭、木桶、花、水晶灯、文明色旗
	const ax = -0.42, az = fz + 0.3;
	B.add(0x8a5a3a, new THREE.CylinderGeometry(0.07, 0.08, 0.09, 8), T(ax, Y0 + 0.045, az));
	B.add(0x4a4654, new THREE.BoxGeometry(0.2, 0.05, 0.09), T(ax, Y0 + 0.115, az)); B.add(0x4a4654, new THREE.ConeGeometry(0.035, 0.1, 6), T(ax + 0.14, Y0 + 0.115, az, 0, 0, -Math.PI / 2));
	B.add(emi(0xff9a40), new THREE.BoxGeometry(0.1, 0.02, 0.03), T(ax - 0.01, Y0 + 0.15, az, 0, 0.3, 0));
	for (let i = 0; i < 5; i++) B.add(i % 2 ? 0x8a8696 : 0x74707e, new THREE.BoxGeometry(0.11, 0.028, 0.045), T(-0.68 + (i % 2) * 0.01, Y0 + 0.016 + Math.floor(i / 2) * 0.03, 0.3 + (i % 2) * 0.055 - (i === 4 ? 0.03 : 0), 0, 0.2, 0));
	barrel(B, 0.36, Y0, fz + 0.2, 1.1);
	bush(B, 0.9, Y0, 0.36, 1.2, seed + 1, 0xffe07a); bush(B, -0.84, Y0, -0.1, 1.3, seed + 2);
	manaLamp(B, g, 0.16, Y0, fz + 0.36, 0.3);
	pennant(B, cx, yr + rise + 0.04, cz + 0.2, civ, 1.4);
	B.into(g); return g;
}

// ---------- 排表（预览页读） ----------
export const ROWS4 = [
	{ zh: '日式西幻样张', sub: '2026-11-11 用户要看的另一种感觉', items: [
		{ id: 'JrpgGranary', zh: '风车磨坊仓', sub: '粮仓线 1 级 · 日式西幻样张', make: civ => jrpgGranary({ civ }) },
		{ id: 'JrpgForge', zh: '魔导工房', sub: '锻造线 3 级（蒸汽锻炉）· 日式西幻样张', make: civ => jrpgForge({ civ }) },
	] },
];
