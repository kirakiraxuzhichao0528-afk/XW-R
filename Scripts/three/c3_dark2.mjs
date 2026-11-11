// C3-9 黑暗奇幻 · 其余的楼（规矩见 c3_dark.mjs 文件头；名字照游戏里落地后的重命名，提交 b94662a1）。
// 叶线、商线、船线、斗技线、舞台线各级，6 栋单级楼，王座之间。原点在格子顶面中心，+Z 朝镜头，米为单位。只给预览页用。
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight } from './style/kit.mjs';
import { shade, local, eyeSigil, cultBanner, skull } from './style/build.mjs';
import { IRON, IRON_LT, DARKWOOD, lamp, puffs, flat } from './c3_parts.mjs';
import { NIGHT, NIGHT_DK, BLOOD, BLOOD_DK, PINE, VIOLET, COPPER, COPPER_DK, GLOW_O, GLOW_Y, emi, Y0, slabFloor, candle, crystal, mushroom, skullPile, horn, ramSkull, pumpkin, sack } from './c3_dark.mjs';

const PI = Math.PI, STONE_V = 0x4a3c5c, STONE_V2 = 0x5a4a6e, FLOOR = [0x4a3a5c, 0x5a4a6a, 0x3a3048];
const Cyl = (a, b, h, n = 10) => new THREE.CylinderGeometry(a, b, h, n), Box = (w, h, d) => new THREE.BoxGeometry(w, h, d);
const Sph = (r, a = 10, b = 7) => new THREE.SphereGeometry(r, a, b), Cone = (r, h, n = 6) => new THREE.ConeGeometry(r, h, n), Tor = (r, t, n = 16, arc = 6.2832) => new THREE.TorusGeometry(r, t, 5, n, arc);
const Dome = (r) => new THREE.SphereGeometry(r, 14, 8, 0, 6.2832, 0, PI / 2);
const cloth = col => ({ col, ds: true, snow: false });

// ---------- 共用 ----------
const drum = (B, x, y, z, rt, rb, h, col, seed, n = 12) => B.add(col, jitter(Cyl(rt, rb, h, n), 0.012, seed), T(x, y + h / 2, z));
// 拱门：黑框 + 亮芯（门是嘴）
function mouthDoor(B, g, x, y, z, w, h, col = GLOW_O, light = true) {
	const hh = h - w / 2;
	B.add(C.ink, Box(w + 0.07, hh, 0.05), T(x, y + hh / 2, z - 0.02)); B.add(C.ink, Cyl((w + 0.07) / 2, (w + 0.07) / 2, 0.05, 12), T(x, y + hh, z - 0.02, PI / 2, 0, 0));
	B.add(emi(col), Box(w, hh, 0.01), T(x, y + hh / 2, z + 0.008)); B.add(emi(col), new THREE.CircleGeometry(w / 2, 12), T(x, y + hh, z + 0.014));
	if (light) { const pl = plight(col, 0.9, 2.3); pl.position.set(x, y + h * 0.6, z + 0.3); g.add(pl); const hl = halo(col, w * 3, 'lamp'); hl.position.set(x, y + h * 0.5, z + 0.05); g.add(hl); }
}
// 歪尖帽：帽檐 + 弯帽身 + 帽箍；返回帽尖
function crookedHat(B, x, y, z, r, h, col, band = BLOOD, lean = 1) {
	B.add(col, jitter(Cone(r, r * 0.5, 12), r * 0.04, 7), T(x, y + r * 0.2, z, 0, 0, 0.05 * lean));
	const tip = [x + lean * h * 0.5, y + h * 0.92, z + 0.03];
	horn(B, col, [[x, y + r * 0.1, z], [x + lean * 0.02, y + h * 0.4, z], [x + lean * h * 0.14, y + h * 0.75, z], [x + lean * h * 0.34, y + h, z + 0.02], tip], r * 0.58, 0.015, 22);
	if (band) B.add(band, Tor(r * 0.53, r * 0.07), T(x + lean * 0.01, y + r * 0.36, z, PI / 2, 0, 0));
	return tip;
}
function hangLamp(B, g, p, col = GLOW_O, k = 1.4, drop = 0.12) {
	B.add(C.ink2, Cyl(0.004, 0.004, drop, 4), T(p[0], p[1] - drop / 2, p[2])); lamp(B, g, p[0], p[1] - drop - 0.03 * k, p[2], col, k, false);
}
function fire(B, g, x, y, z, k = 1) {
	B.add(IRON, Cyl(0.012 * k, 0.03 * k, 0.2 * k, 5), T(x, y + 0.1 * k, z)); B.add(IRON, Cyl(0.07 * k, 0.035 * k, 0.06 * k, 8), T(x, y + 0.23 * k, z));
	B.add(emi(C.ember), Sph(0.05 * k, 7, 5), T(x, y + 0.27 * k, z)); B.add(emi(GLOW_Y), Cone(0.03 * k, 0.09 * k, 5), T(x, y + 0.33 * k, z));
	const hb = halo(C.ember, 0.4 * k, 'candle'); hb.position.set(x, y + 0.3 * k, z); g.add(hb);
}
function flag(B, x, y, z, h, col, k = 1) {
	B.add(DARKWOOD, Cyl(0.008, 0.01, h, 5), T(x, y + h / 2, z)); B.add(C.bone, Sph(0.014, 6, 5), T(x, y + h + 0.01, z));
	B.add(cloth(col), new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(0.14 * k, 0), v2(0.14 * k, -0.3 * k), v2(0.07 * k, -0.24 * k), v2(0, -0.3 * k)])), T(x - 0.07 * k, y + h, z + 0.012));
}
function barrel(B, x, y, z, k = 1) { B.add(0x6a3a2c, Cyl(0.055 * k, 0.055 * k, 0.13 * k, 9), T(x, y + 0.065 * k, z)); for (const dy of [0.03, 0.1]) B.add(C.ink2, Tor(0.057 * k, 0.007 * k, 12), T(x, y + dy * k, z, PI / 2, 0, 0)); }

// ====================================================================
// 叶线：寻叶者之屋 → 召叶祭坛 → 森之修道院。母题：一棵发光的白树，叶子是亮的。
// 1 级：白树下一间歪帽小屋，门口挂一串亮叶子，门前一筐叶。 2 级：屋前长出祭坛——三根白枝像手一样托着一片大叶。
// 3 级：屋子长高成修道院，旁边多一座歪帽钟塔，白树更大、树干上开了亮窗、枝上吊一口钟。
// ====================================================================
const LEAF_G = 0xbff4ff, BARK_W = 0xe4ecf8;
const leaf = (B, x, y, z, k, s) => B.add(emi(s % 2 ? LEAF_G : 0x8fe8ff), flat(new THREE.OctahedronGeometry(1, 0)), T(x, y, z, s * 1.3, s * 2.1, s * 0.7, 0.03 * k, 0.012 * k, 0.06 * k));
function whiteTree(B, g, x, z, k, seed, nb = 5) {
	const top = [x + 0.06 * k, Y0 + 0.95 * k, z];
	horn(B, BARK_W, [[x, Y0, z], [x - 0.04 * k, Y0 + 0.35 * k, z], [x + 0.03 * k, Y0 + 0.7 * k, z], top], 0.1 * k, 0.035 * k, 20);
	for (let i = 0; i < 4; i++) { const a = i * 1.6 + seed; horn(B, BARK_W, [[x, Y0 + 0.12 * k, z], [x + Math.cos(a) * 0.14 * k, Y0 + 0.05 * k, z + Math.sin(a) * 0.14 * k], [x + Math.cos(a) * 0.3 * k, Y0, z + Math.sin(a) * 0.3 * k]], 0.045 * k, 0.012 * k, 10); }
	for (let i = 0; i < nb; i++) {
		const a = i / nb * 6.2832 + seed, by = Y0 + (0.5 + (i % 3) * 0.15) * k, e = [x + Math.cos(a) * 0.42 * k, by + 0.3 * k, z + Math.sin(a) * 0.42 * k];
		horn(B, BARK_W, [[x, by, z], [x + Math.cos(a) * 0.2 * k, by + 0.08 * k, z + Math.sin(a) * 0.2 * k], e], 0.035 * k, 0.008 * k, 12);
		for (let j = 0; j < 4; j++) leaf(B, e[0] + Math.sin(j * 2.1 + i) * 0.07 * k, e[1] + Math.cos(j * 1.3) * 0.05 * k, e[2] + Math.cos(j * 2.7 + i) * 0.07 * k, 1.5 * k, i * 4 + j);
	}
	for (let j = 0; j < 6; j++) leaf(B, top[0] + Math.sin(j * 1.9) * 0.1 * k, top[1] + 0.03 * k + (j % 3) * 0.04 * k, top[2] + Math.cos(j * 2.3) * 0.1 * k, 1.6 * k, j + 40);
	const hl = halo(LEAF_G, 1.1 * k, 'lamp'); hl.position.set(x, Y0 + 0.9 * k, z); g.add(hl);
}
export function darkLeaf({ tier = 1, civ = 0x3a6fc8, seed = 371 } = {}) {
	const g = new THREE.Group(), B = new Batch(), t2 = tier >= 2, t3 = tier >= 3, tk = t3 ? 1.5 : t2 ? 1.25 : 1.05, tx = -0.36, tz = -0.34;
	slabFloor(B, 0.2, 0.52, 0.34, seed, FLOOR, C.ink2);
	whiteTree(B, g, tx, tz, tk, seed, t3 ? 7 : 5);
	const hx = 0.22, hz = -0.06, r = t3 ? 0.36 : 0.3, h = t3 ? 0.52 : 0.34;
	drum(B, hx, Y0, hz, r * 0.88, r, h, STONE_V, seed + 1);
	mouthDoor(B, g, hx, Y0, hz + r - 0.01, 0.16, 0.26, LEAF_G);
	const tip = crookedHat(B, hx, Y0 + h - 0.03, hz, r * 1.25, t3 ? 0.75 : 0.6, PINE, BLOOD, 1);
	hangLamp(B, g, tip, LEAF_G, 1.3);
	for (let i = 0; i < 6; i++) { const f = i / 5 - 0.5; leaf(B, hx + f * 0.46, Y0 + 0.36 + f * f * 0.2, hz + r + 0.04, 1.3, i); }
	B.add(C.thatch_dk, Cyl(0.08, 0.06, 0.08, 9), T(hx + 0.38, Y0 + 0.04, hz + r + 0.2)); for (let i = 0; i < 5; i++) leaf(B, hx + 0.38 + Math.sin(i * 2) * 0.04, Y0 + 0.09 + (i % 2) * 0.015, hz + r + 0.2 + Math.cos(i * 2) * 0.04, 1.4, i + 9);
	mushroom(B, 0.72, Y0, -0.2, 1.3, VIOLET, -0.2); mushroom(B, -0.7, Y0, 0.1, 1.0, BLOOD, 0.2); candle(B, g, hx - 0.2, Y0, hz + r + 0.12, 0.09, 0.026, C.cream, false);
	B.add(cloth(civ), new THREE.PlaneGeometry(0.08, 0.2), T(hx + r * 0.75, Y0 + 0.26, hz + r * 0.68, 0, 0.8, 0));
	if (t3) for (const s of [-1, 1]) { const a = s * 0.9; B.add(emi(LEAF_G), Box(0.06, 0.16, 0.012), T(hx + Math.sin(a) * r * 0.95, Y0 + 0.32, hz + Math.cos(a) * r * 0.95, 0, a, 0)); }
	if (t2) {
		// 祭坛：石盘、青白光圈、三根白枝托着一片大叶
		const ax = -0.34, az = 0.46;
		B.add({ col: NIGHT_DK, detail: true }, jitter(Cyl(0.27, 0.3, 0.05, 14), 0.01, seed + 2), T(ax, 0.027, az));
		B.add({ ...emi(LEAF_G), ds: true }, new THREE.RingGeometry(0.19, 0.205, 28), T(ax, 0.054, az, -PI / 2, 0, 0)); B.add({ ...emi(LEAF_G), ds: true }, new THREE.RingGeometry(0.1, 0.11, 20), T(ax, 0.054, az, -PI / 2, 0, 0));
		for (let i = 0; i < 3; i++) { const a = i * 2.094 + 0.5; horn(B, BARK_W, [[ax + Math.cos(a) * 0.22, 0.05, az + Math.sin(a) * 0.22], [ax + Math.cos(a) * 0.24, 0.26, az + Math.sin(a) * 0.24], [ax + Math.cos(a) * 0.1, 0.4, az + Math.sin(a) * 0.1]], 0.03, 0.01, 12); }
		B.add(emi(LEAF_G), flat(new THREE.OctahedronGeometry(1, 0)), T(ax, 0.5, az, 0.3, 0.6, 0.2, 0.08, 0.03, 0.16));
		const ha = halo(LEAF_G, 0.7, 'eye'); ha.position.set(ax, 0.5, az); g.add(ha);
	}
	if (t3) {
		// 钟塔、树干上的窗、枝上的钟
		const bx = 0.66, bz = -0.42;
		drum(B, bx, Y0, bz, 0.15, 0.19, 0.95, STONE_V2, seed + 3, 9);
		const t2p = crookedHat(B, bx, Y0 + 0.92, bz, 0.26, 0.5, PINE, BLOOD, -1); void t2p;
		for (const yy of [0.4, 0.68]) B.add(emi(LEAF_G), Box(0.05, 0.12, 0.012), T(bx, Y0 + yy, bz + 0.175));
		for (const yy of [0.32, 0.56]) B.add(emi(LEAF_G), Box(0.045, 0.1, 0.012), T(tx - 0.03, Y0 + yy, tz + 0.12));
		const by = Y0 + 0.86, bxx = tx + 0.3, bzz = tz + 0.22;
		B.add(C.ink2, Cyl(0.004, 0.004, 0.16, 4), T(bxx, by + 0.08, bzz)); B.add(C.gold_dk, Cyl(0.025, 0.075, 0.1, 9), T(bxx, by - 0.05, bzz)); B.add(C.gold, Tor(0.076, 0.01, 12), T(bxx, by - 0.1, bzz, PI / 2, 0, 0)); B.add(C.bone, Sph(0.018, 6, 5), T(bxx, by - 0.12, bzz));
	}
	B.into(g); return g;
}

// ====================================================================
// 商线：市场 → 商业公会 → 交易所。母题：一架金天平（一头金币、一头头骨）。
// 1 级 市场：红白条纹的歪顶大棚摊，骨头当柱，柜台上摆货，吊着灯和笼子。
// 2 级 商业公会：矮圆石厅、深红圆顶，顶上一架比人还宽的金天平；棚摊缩小留在门前。
// 3 级 交易所：石厅加高、多一座歪帽塔，屋檐下垂一圈盖了红印的长契约，门前金币堆，门楣一只眼。
// ====================================================================
function tent(B, g, x, z, k, seed) {
	for (const sx of [-1, 1]) for (const sz of [-1, 1]) B.add(C.bone, Cyl(0.02 * k, 0.028 * k, 0.4 * k, 6), T(x + sx * 0.4 * k, Y0 + 0.2 * k, z + sz * 0.34 * k));
	B.add(BLOOD, Cone(0.62 * k, 0.44 * k, 8), T(x, Y0 + 0.6 * k, z, 0, PI / 8, 0.04));
	for (let i = 0; i < 4; i++) B.add(C.cream, new THREE.ConeGeometry(0.625 * k, 0.445 * k, 2, 1, true, i * PI / 2, PI / 4), T(x, Y0 + 0.603 * k, z, 0, PI / 8, 0.04));
	const tip = [x + 0.2 * k, Y0 + 1.02 * k, z];
	horn(B, BLOOD_DK, [[x, Y0 + 0.74 * k, z], [x + 0.02 * k, Y0 + 0.9 * k, z], [x + 0.1 * k, Y0 + 1.02 * k, z], tip], 0.1 * k, 0.012 * k, 12);
	hangLamp(B, g, tip, GLOW_O, 1.2 * k, 0.08 * k);
	B.add(DARKWOOD, Box(0.74 * k, 0.2 * k, 0.16 * k), T(x, Y0 + 0.1 * k, z + 0.3 * k)); B.add(C.wood_lt, Box(0.78 * k, 0.025 * k, 0.2 * k), T(x, Y0 + 0.21 * k, z + 0.3 * k));
	pumpkin(B, x - 0.26 * k, Y0 + 0.22 * k, z + 0.3 * k, 0.06 * k, 0.08 * k, 7);
	B.add(emi(VIOLET), flat(new THREE.OctahedronGeometry(1, 0)), T(x - 0.08 * k, Y0 + 0.28 * k, z + 0.3 * k, 0, 0.5, 0.2, 0.03 * k, 0.06 * k, 0.03 * k));
	sack(B, x + 0.1 * k, Y0 + 0.22 * k, z + 0.3 * k, 1.0 * k, seed);
	B.add(IRON, Box(0.09 * k, 0.1 * k, 0.09 * k), T(x + 0.28 * k, Y0 + 0.27 * k, z + 0.3 * k)); B.add(emi(C.red_glow), Sph(0.022 * k, 6, 5), T(x + 0.28 * k, Y0 + 0.27 * k, z + 0.35 * k));
	for (const s of [-1, 1]) hangLamp(B, g, [x + s * 0.3 * k, Y0 + 0.42 * k, z + 0.36 * k], s > 0 ? GLOW_O : 0x6affc0, 0.9 * k, 0.04 * k);
}
export function darkTrade({ tier = 1, civ = 0x3a6fc8, seed = 381 } = {}) {
	const g = new THREE.Group(), B = new Batch(), t2 = tier >= 2, t3 = tier >= 3;
	slabFloor(B, 0, 0.5, 0.46, seed, FLOOR, C.ink2);
	if (!t2) {
		tent(B, g, 0, -0.08, 1.15, seed);
		for (const [x, z, k] of [[-0.66, 0.36, 1], [-0.58, 0.5, 0.8], [0.66, 0.42, 0.9]]) { B.add(0x6a3a2c, Box(0.14 * k, 0.12 * k, 0.14 * k), T(x, Y0 + 0.06 * k, z, 0, k, 0)); B.add(DARKWOOD, Box(0.15 * k, 0.02 * k, 0.15 * k), T(x, Y0 + 0.12 * k, z, 0, k, 0)); }
		barrel(B, 0.6, Y0, 0.56, 1.1); flag(B, 0.68, Y0, -0.4, 0.8, civ); mushroom(B, -0.74, Y0, -0.2, 1.2, BLOOD, 0.2); skull(B, 0.5, Y0 + 0.03, 0.62, -0.3, 1.2);
		B.into(g); return g;
	}
	const cx = 0.08, cz = -0.14, rb = 0.5, rt = 0.44, h = t3 ? 0.64 : 0.46, fz = cz + rb;
	tent(B, g, -0.56, 0.42, 0.55, seed);
	drum(B, cx, Y0, cz, rt, rb, h, STONE_V, seed + 1, 14);
	B.add(C.gold_dk, Tor(rt + 0.01, 0.025, 20), T(cx, Y0 + h, cz, PI / 2, 0, 0)); B.add(STONE_V2, Tor(rb + 0.01, 0.03, 20), T(cx, Y0 + 0.04, cz, PI / 2, 0, 0));
	mouthDoor(B, g, cx, Y0, fz - 0.015, 0.2, 0.32, GLOW_Y);
	for (const s of [-1, 1]) { const a = s * 0.8, rr = (rb + rt) / 2 + 0.004; B.add(emi(GLOW_O), Box(0.07, 0.16, 0.012), T(cx + Math.sin(a) * rr, Y0 + h * 0.6, cz + Math.cos(a) * rr, 0, a, 0)); }
	B.add(BLOOD_DK, Dome(1), T(cx, Y0 + h, cz, 0, 0, 0, rt * 0.98, 0.3, rt * 0.98));
	// 金天平
	const py = Y0 + h + 0.28, L = t3 ? 1.0 : 0.86, tilt = 0.16;
	B.add(C.gold_dk, Cyl(0.028, 0.04, 0.42, 7), T(cx, py + 0.2, cz)); B.add(C.gold, Sph(0.045, 8, 6), T(cx, py + 0.42, cz));
	B.add(C.gold, Box(L, 0.035, 0.035), T(cx, py + 0.38, cz + 0.03, 0, 0, tilt));
	eyeSigil(B, g, cx, py + 0.38, cz + 0.055, 0, 0.7, false);
	for (const s of [-1, 1]) {
		const ex = cx + s * L / 2 * Math.cos(tilt), ey = py + 0.38 + s * L / 2 * Math.sin(tilt), pz = cz + 0.03;
		for (const d of [-1, 1]) B.add(C.gold_dk, Cyl(0.004, 0.004, 0.24, 3), T(ex + d * 0.05, ey - 0.12, pz, 0, 0, d * 0.4));
		B.add(C.gold, Cyl(0.13, 0.08, 0.035, 12), T(ex, ey - 0.24, pz));
		if (s < 0) { for (let i = 0; i < 6; i++) B.add(emi(GLOW_Y), Cyl(0.028, 0.028, 0.012, 8), T(ex + Math.sin(i * 2.2) * 0.05, ey - 0.215 + (i % 3) * 0.012, pz + Math.cos(i * 2.2) * 0.05)); const hc = halo(GLOW_Y, 0.4, 'candle'); hc.position.set(ex, ey - 0.2, pz); g.add(hc); } else skull(B, ex, ey - 0.19, pz, 0, 2.0);
	}
	flag(B, cx + rb + 0.1, Y0, cz - 0.3, 0.9, civ); barrel(B, cx + 0.5, Y0, fz + 0.1, 1.1); candle(B, g, cx - 0.2, Y0, fz + 0.1, 0.1, 0.028); candle(B, g, cx + 0.2, Y0, fz + 0.1, 0.13, 0.028, C.cream, false);
	if (t3) {
		// 契约卷轴、金币堆、门楣的眼、歪帽塔
		for (let i = 0; i < 6; i++) { const a = (i - 2.5) * 0.4 + (i > 2 ? 0.25 : -0.25), rr = rt + 0.035, x = cx + Math.sin(a) * rr, z = cz + Math.cos(a) * rr, len = 0.3 + (i % 3) * 0.06; B.add(cloth(C.cream), new THREE.PlaneGeometry(0.1, len), T(x, Y0 + h - 0.03 - len / 2, z, 0, a, 0)); B.add({ ...emi(C.red_glow), ds: true }, new THREE.CircleGeometry(0.022, 8), T(x + Math.sin(a) * 0.004, Y0 + h - len + 0.03, z + Math.cos(a) * 0.004, 0, a, 0)); for (let k = 0; k < 3; k++) B.add(cloth(C.ink2), new THREE.PlaneGeometry(0.07, 0.006), T(x + Math.sin(a) * 0.003, Y0 + h - 0.09 - k * 0.04, z + Math.cos(a) * 0.003, 0, a, 0)); }
		for (const [x, z, n] of [[cx + 0.32, fz + 0.22, 5], [cx + 0.42, fz + 0.14, 3], [cx - 0.34, fz + 0.16, 4]]) for (let i = 0; i < n; i++) B.add(i % 2 ? C.gold : C.gold_dk, Cyl(0.04, 0.04, 0.016, 9), T(x + Math.sin(i) * 0.008, Y0 + 0.008 + i * 0.016, z));
		eyeSigil(B, g, cx, Y0 + 0.44, fz + 0.01, 0, 1.0);
		const bx = cx + 0.5, bz = cz - 0.4; drum(B, bx, Y0, bz, 0.15, 0.19, 0.95, STONE_V2, seed + 3, 9); crookedHat(B, bx, Y0 + 0.92, bz, 0.27, 0.55, BLOOD_DK, C.gold_dk, -1);
		for (const yy of [0.45, 0.7]) B.add(emi(GLOW_Y), Box(0.05, 0.11, 0.012), T(bx, Y0 + yy, bz + 0.175));
	}
	B.into(g); return g;
}

// ====================================================================
// 船线：造船所 → 蒸汽造船所。母题：鲸的肋骨当船台的棚架，下面一条正在造的黑船，船头一只头骨。
// 2 级：肋骨一根骨一根铁，船加大、立起烟囱；旁边一只铜锅炉带铁吊臂，吊着一块铁板。
// ====================================================================
export function darkDock({ tier = 1, civ = 0x3a6fc8, seed = 391 } = {}) {
	const g = new THREE.Group(), B = new Batch(), t2 = tier >= 2, hk = t2 ? 1.15 : 1;
	for (let i = 0; i < 8; i++) B.add(i % 2 ? C.wood : C.wood_lt, jitter(Box(0.78, 0.025, 0.15), 0.006, seed + i), T(0, Y0 + 0.012, -0.6 + i * 0.17));
	B.add(DARKWOOD, new THREE.SphereGeometry(1, 12, 8, 0, 6.2832, PI / 2, PI / 2), T(0, Y0 + 0.27 * hk, -0.04, 0, 0, 0, 0.24 * hk, 0.23 * hk, 0.6 * hk));
	B.add(C.wood_lt, Cyl(1, 1, 0.02, 16), T(0, Y0 + 0.27 * hk, -0.04, 0, 0, 0, 0.235 * hk, 1, 0.59 * hk));
	B.add(t2 ? IRON_LT : C.wood, Tor(1, 0.06, 22), T(0, Y0 + 0.275 * hk, -0.04, PI / 2, 0, 0, 0.24 * hk, 0.6 * hk, 0.3));
	horn(B, C.bone, [[0, Y0 + 0.2 * hk, 0.5 * hk], [0, Y0 + 0.42 * hk, 0.64 * hk], [0, Y0 + 0.66 * hk, 0.6 * hk]], 0.04, 0.012, 12);
	skull(B, 0, Y0 + 0.4 * hk, 0.6 * hk, 0, 2.4);
	for (const s of [-1, 1]) for (let i = 0; i < 3; i++) B.add(i === 1 ? emi(GLOW_O) : C.ink, new THREE.CircleGeometry(0.022, 8), T(s * 0.21 * hk, Y0 + 0.2 * hk, -0.25 + i * 0.22, 0, s * PI / 2, 0));
	B.add(DARKWOOD, Cyl(0.014, 0.018, 0.5 * hk, 6), T(0, Y0 + 0.5 * hk, -0.1)); B.add(cloth(civ), new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(0.2, -0.05), v2(0, -0.1)])), T(0, Y0 + 0.75 * hk, -0.1));
	for (let j = 0; j < 5; j++) {
		const z = -0.52 + j * 0.25, hg = 0.82 + (2 - Math.abs(j - 2)) * 0.07, col = t2 && j % 2 ? IRON : C.bone;
		for (const s of [-1, 1]) horn(B, col, [[s * 0.62, Y0, z], [s * 0.72, 0.45, z], [s * 0.5, hg, z], [s * 0.1, hg + 0.12, z]], 0.05, 0.022, 18);
		B.add(C.bone, jitter(Sph(0.06, 7, 5), 0.01, seed + j), T(0, hg + 0.13, z));
	}
	horn(B, C.bone, [[0, 0.9, -0.62], [0, 1.03, -0.02], [0, 0.9, 0.56]], 0.035, 0.03, 14);
	hangLamp(B, g, [0, 0.98, 0.3], GLOW_O, 1.5, 0.1);
	const pl = plight(GLOW_O, 0.8, 2.4); pl.position.set(0, 0.7, 0.4); g.add(pl);
	const ax = 0.56, az = 0.66;
	B.add(IRON, Cyl(0.014, 0.014, 0.26, 5), T(ax, Y0 + 0.15, az, 0, 0, 0.3)); B.add(IRON, Tor(0.035, 0.01, 10), T(ax - 0.04, Y0 + 0.29, az)); B.add(IRON, Tor(0.1, 0.016, 10, PI), T(ax + 0.04, Y0 + 0.06, az, 0, 0, PI + 0.3));
	barrel(B, -0.62, Y0, 0.62, 1.1); barrel(B, -0.72, Y0, 0.5, 0.9); skullPile(B, -0.5, Y0, 0.74, 1.0, seed + 4); candle(B, g, 0.36, Y0, 0.74, 0.1, 0.028);
	if (t2) {
		B.add(IRON, Cyl(0.06, 0.07, 0.3, 9), T(0, Y0 + 0.44, -0.3)); B.add(IRON_LT, Tor(0.065, 0.014, 12), T(0, Y0 + 0.59, -0.3, PI / 2, 0, 0)); puffs(B, 0, Y0 + 0.6, -0.3, 3, seed + 6, 0x8a8494, 0.9);
		const bx = -0.7, bz = -0.62;
		B.add(COPPER, Sph(0.15, 12, 9), T(bx, Y0 + 0.2, bz, 0, 0, 0, 1, 1.25, 1)); for (const dy of [0.1, 0.3]) B.add(COPPER_DK, Tor(0.14, 0.014, 14), T(bx, Y0 + dy, bz, PI / 2, 0, 0));
		for (const s of [-1, 1]) B.add(emi(GLOW_Y), Sph(0.02, 6, 5), T(bx + s * 0.05 + 0.03, Y0 + 0.26, bz + 0.14)); B.add(emi(GLOW_O), Box(0.1, 0.018, 0.01), T(bx + 0.03, Y0 + 0.17, bz + 0.15));
		const e = [-0.2, 1.42, -0.2];
		horn(B, IRON, [[bx, Y0 + 0.38, bz], [bx + 0.02, 0.9, bz], [bx + 0.2, 1.3, bz + 0.15], e], 0.045, 0.03, 18);
		B.add(C.ink2, Cyl(0.005, 0.005, 0.3, 4), T(e[0], e[1] - 0.15, e[2])); B.add(IRON_LT, Tor(0.03, 0.008, 8, 4.4), T(e[0], e[1] - 0.32, e[2])); B.add(IRON_LT, Box(0.2, 0.012, 0.14), T(e[0], e[1] - 0.37, e[2], 0.1, 0.4, 0.1));
		B.add(IRON, Cyl(0.03, 0.04, 0.2, 7), T(bx - 0.02, Y0 + 0.46, bz - 0.05)); puffs(B, bx - 0.02, Y0 + 0.56, bz - 0.05, 2, seed + 7, 0xe8e0f0, 0.7);
	}
	B.into(g); return g;
}

// ====================================================================
// 斗技线：斗技场 → 大斗技场。母题：一圈獠牙围着红沙（像巨兽张着的嘴）。
// 1 级：红沙圆场、一圈大小獠牙当栅栏、长牙拱门上挂羊头骨、场心一根拴人的桩和插着的剑。
// 2 级：外面垒起三层台阶看台，台沿一圈头骨，獠牙立到台顶，四只火盆，文明色旗。
// ====================================================================
export function darkArena({ tier = 1, civ = 0x3a6fc8, seed = 401 } = {}) {
	const g = new THREE.Group(), B = new Batch(), t2 = tier >= 2, R = 0.58, r = rng(seed);
	B.add({ col: 0xa8503c, detail: true }, Cyl(R, R, 0.02, 26), T(0, 0.012, 0));
	for (const [x, z, s] of [[0.15, 0.1, 0.12], [-0.2, -0.15, 0.08], [0.05, -0.3, 0.06]]) B.add({ col: BLOOD_DK, ds: true, snow: false }, new THREE.CircleGeometry(s, 10), T(x, 0.024, z, -PI / 2, 0, 0));
	const fr = t2 ? 0.82 : R + 0.05, fy = t2 ? 0.36 : Y0;
	if (t2) {
		const pts = [[R + 0.02, 0], [0.86, 0], [0.86, 0.36], [0.78, 0.36], [0.78, 0.24], [0.7, 0.24], [0.7, 0.12], [R + 0.02, 0.12], [R + 0.02, 0]].map(p => v2(p[0], p[1]));
		B.add(STONE_V, flat(new THREE.LatheGeometry(pts, 26)), T(0, Y0, 0));
		for (let i = 0; i < 20; i++) { const a = i / 20 * 6.2832 + 0.16; if (Math.abs(a - PI / 2) < 0.3) continue; skull(B, Math.cos(a) * 0.74, 0.27, Math.sin(a) * 0.74, PI / 2 - a + PI, 1.2); }
		for (const a of [0.6, 2.54, 3.9, 5.5]) fire(B, g, Math.cos(a) * 0.82, 0.36, Math.sin(a) * 0.82, 1.0);
		for (const a of [4.3, 5.1]) flag(B, Math.cos(a) * 0.82, 0.36, Math.sin(a) * 0.82, 0.7, civ);
	}
	for (let i = 0; i < 18; i++) {
		const a = i / 18 * 6.2832; if (Math.abs(a - PI / 2) < 0.4) continue;
		const hh = (i % 2 ? 0.2 : 0.32) * (t2 ? 1.1 : 1);
		B.add(i % 3 ? C.bone : shade(C.bone, 0.86), Cone(0.05, hh, 6), T(Math.cos(a) * fr, fy + hh / 2, Math.sin(a) * fr, 0, 0, 0));
	}
	// 拱门
	const gz = t2 ? 0.86 : R + 0.06, gk = t2 ? 1.25 : 1;
	for (const s of [-1, 1]) horn(B, C.bone, [[s * 0.26 * gk, Y0, gz], [s * 0.34 * gk, 0.4 * gk, gz], [s * 0.2 * gk, 0.68 * gk, gz], [s * 0.05, 0.76 * gk, gz]], 0.06 * gk, 0.02, 18);
	ramSkull(B, g, 0, 0.84 * gk, gz, 0.75 * gk);
	if (t2) { B.add(C.ink, Box(0.3, 0.34, 0.3), T(0, Y0 + 0.17, 0.74)); B.add(emi(C.red_glow), Box(0.2, 0.24, 0.01), T(0, Y0 + 0.13, 0.892)); }
	const pl = plight(C.red_glow, 0.8, 2.4); pl.position.set(0, 0.5, gz + 0.3); g.add(pl);
	// 场心
	B.add(DARKWOOD, Cyl(0.03, 0.04, 0.42, 6), T(0, Y0 + 0.21, -0.05)); B.add(IRON, Tor(0.045, 0.01, 10), T(0, Y0 + 0.36, -0.05, PI / 2, 0, 0)); skull(B, 0, Y0 + 0.46, -0.05, 0, 1.4);
	const S = local(B, T(0.24, Y0, 0.16, 0.1, 0.4, 0.25)); S.add(0xb8b4c8, Box(0.05, 0.34, 0.014), T(0, 0.17, 0)); S.add(C.gold_dk, Box(0.16, 0.03, 0.03), T(0, 0.35, 0)); S.add(DARKWOOD, Cyl(0.012, 0.012, 0.09, 5), T(0, 0.41, 0));
	for (let i = 0; i < 6; i++) B.add(C.bone, Cyl(0.01, 0.01, 0.09, 4), T((r() - 0.5) * 0.7, 0.03, (r() - 0.5) * 0.7, PI / 2, r() * 3, 0));
	skull(B, -0.3, 0.05, 0.2, 0.8, 1.1);
	if (!t2) { cultBanner(B, -0.5, Y0, gz + 0.1, 0.8, 1.6, 0.2); cultBanner(B, 0.5, Y0, gz + 0.1, 0.8, 1.6, -0.2); flag(B, 0, Y0, -R - 0.12, 0.8, civ); candle(B, g, -0.26, Y0, gz + 0.14, 0.1, 0.028); candle(B, g, 0.26, Y0, gz + 0.14, 0.13, 0.028, C.cream, false); }
	B.into(g); return g;
}

// ====================================================================
// 舞台线：吟游诗人之馆 → 大歌剧院。母题：面具（哭脸、笑脸）。
// 1 级：歪红帽的小圆馆，门楣上一张哭脸面具，门前半圆木台、两根骨柱挂红幕，台边脚灯，靠着一把大琴。
// 2 级：横宽的剧院、深红圆顶金顶饰，正面一哭一笑两张大面具，红幕更大，四根骨柱、台阶、火盆。
// ====================================================================
function mask(B, g, x, y, z, k, sad) {
	const L = local(B, T(x, y, z, -0.12, 0, sad ? 0.08 : -0.08));
	L.add(sad ? C.bone : 0xf2e2b0, Cyl(1, 1, 0.04, 18), T(0, 0, 0, PI / 2, 0, 0, 0.2 * k, 1, 0.26 * k));
	for (const s of [-1, 1]) { L.add(cloth(C.ink), new THREE.CircleGeometry(0.05 * k, 10), T(s * 0.085 * k, 0.06 * k, 0.022, 0, 0, (sad ? -1 : 1) * s * 0.5, 1.3, 0.7, 1)); L.add({ ...emi(sad ? 0x8fe8ff : GLOW_Y), ds: true }, new THREE.CircleGeometry(0.02 * k, 8), T(s * 0.085 * k, 0.06 * k, 0.025)); }
	L.add(C.ink, Tor(0.09 * k, 0.02 * k, 12, PI), T(0, sad ? -0.17 * k : -0.06 * k, 0.024, 0, 0, sad ? 0 : PI));
	if (sad) L.add(emi(0x8fe8ff), Sph(0.016 * k, 6, 5), T(0.085 * k, -0.03 * k, 0.03, 0, 0, 0, 1, 2, 1));
	const hl = halo(sad ? 0x8fe8ff : GLOW_Y, 0.3 * k, 'eye'); hl.position.set(x, y + 0.06 * k, z + 0.04); g.add(hl);
}
export function darkStage({ tier = 1, civ = 0x3a6fc8, seed = 411 } = {}) {
	const g = new THREE.Group(), B = new Batch(), t2 = tier >= 2, cz = -0.24;
	// 木台
	B.add(DARKWOOD, Cyl(1, 1, 0.07, 18), T(0, Y0 + 0.035, 0.36, 0, 0, 0, t2 ? 0.74 : 0.6, 1, 0.4)); B.add(C.wood_lt, Cyl(1, 1, 0.02, 18), T(0, Y0 + 0.08, 0.36, 0, 0, 0, t2 ? 0.71 : 0.57, 1, 0.37));
	const fzB = t2 ? cz + 0.3 : cz + 0.4;
	if (!t2) {
		drum(B, 0, Y0, cz, 0.36, 0.42, 0.5, STONE_V, seed + 1);
		const tip = crookedHat(B, 0, Y0 + 0.47, cz, 0.5, 0.75, BLOOD_DK, C.gold_dk, 1); hangLamp(B, g, tip, GLOW_Y, 1.3);
		mouthDoor(B, g, 0, Y0 + 0.08, fzB - 0.01, 0.18, 0.26, GLOW_O);
		mask(B, g, 0, Y0 + 0.62, fzB - 0.02, 1.25, true);
	} else {
		B.add(STONE_V, jitter(Box(1.24, 0.6, 0.6), 0.012, seed + 1), T(0, Y0 + 0.3, cz));
		B.add(C.gold_dk, Box(1.28, 0.04, 0.64), T(0, Y0 + 0.6, cz));
		B.add(BLOOD_DK, Dome(1), T(0, Y0 + 0.62, cz, 0, 0, 0, 0.56, 0.42, 0.3));
		B.add(C.gold, Cyl(0.02, 0.03, 0.14, 6), T(0, Y0 + 1.1, cz)); B.add(emi(GLOW_Y), flat(new THREE.OctahedronGeometry(0.05, 0)), T(0, Y0 + 1.22, cz));
		const hf = halo(GLOW_Y, 0.4, 'eye'); hf.position.set(0, Y0 + 1.22, cz); g.add(hf);
		mouthDoor(B, g, 0, Y0 + 0.08, fzB - 0.01, 0.22, 0.36, GLOW_O);
		mask(B, g, -0.38, Y0 + 0.42, fzB + 0.02, 1.35, false); mask(B, g, 0.38, Y0 + 0.42, fzB + 0.02, 1.35, true);
		for (const s of [-1, 1]) for (const d of [0.16, 0.6]) B.add(C.bone, Cyl(0.028, 0.034, 0.6, 7), T(s * d, Y0 + 0.3, fzB + 0.05));
		for (const s of [-1, 1]) fire(B, g, s * 0.78, Y0, 0.36, 1.0);
	}
	// 红幕
	const cw = t2 ? 0.74 : 0.54, ch = t2 ? 0.86 : 0.68, czz = 0.2;
	for (const s of [-1, 1]) { B.add(C.bone, Cyl(0.02, 0.026, ch, 6), T(s * cw, Y0 + ch / 2, czz)); skull(B, s * cw, Y0 + ch + 0.02, czz, 0, 1.3); B.add(BLOOD, Box(0.14, ch * 0.8, 0.03), T(s * (cw - 0.08), Y0 + ch * 0.56, czz)); B.add(C.gold_dk, Tor(0.05, 0.012, 8), T(s * (cw - 0.08), Y0 + ch * 0.4, czz, PI / 2, 0, 0)); }
	B.add(BLOOD_DK, Box(cw * 2, 0.1, 0.035), T(0, Y0 + ch - 0.03, czz)); for (let i = 0; i < 7; i++) B.add(C.gold_dk, Cone(0.02, 0.05, 4), T(-cw + 0.1 + i * (cw * 2 - 0.2) / 6, Y0 + ch - 0.1, czz, PI, 0, 0));
	for (let i = 0; i < 5; i++) { const a = (i - 2) * 0.42; candle(B, g, Math.sin(a) * (t2 ? 0.68 : 0.55), Y0 + 0.08, 0.36 + Math.cos(a) * 0.36, 0.05, 0.022, i % 2 ? BLOOD : C.cream, i === 2); }
	// 大琴
	const U = local(B, T(t2 ? 0.86 : 0.7, Y0, -0.1, -0.15, -0.4, -0.25));
	U.add(C.wood_lt, Sph(1, 10, 8), T(0, 0.2, 0, 0, 0, 0, 0.12, 0.17, 0.05)); U.add(C.ink, new THREE.CircleGeometry(0.035, 10), T(0, 0.22, 0.051)); U.add(DARKWOOD, Box(0.035, 0.34, 0.025), T(0, 0.5, 0)); U.add(DARKWOOD, Box(0.07, 0.07, 0.03), T(0, 0.69, -0.01, 0.3, 0, 0));
	for (const d of [-0.012, 0, 0.012]) U.add(C.cream, Box(0.003, 0.5, 0.003), T(d, 0.42, 0.052));
	flag(B, t2 ? -0.86 : -0.7, Y0, -0.3, 0.8, civ); mushroom(B, -0.74, Y0, 0.1, 1.1, VIOLET, 0.2);
	B.into(g); return g;
}

// ====================================================================
// 单级楼
// ====================================================================
// 地动观测塔：一摞歪石头垒的细塔，塔顶骨架里吊一口钟；塔腰伸出骨臂吊着铁摆；脚下四只张嘴的头骨接铜珠，地上的裂缝透着红光。
export function darkQuake({ civ = 0x3a6fc8, seed = 421 } = {}) {
	const g = new THREE.Group(), B = new Batch();
	slabFloor(B, 0, 0.05, 0.62, seed, [0x2a2030, 0x35283c, 0x241a2a], 0xc23a12, true);
	let y = Y0; const off = [];
	for (let i = 0; i < 6; i++) { const rr = 0.27 - i * 0.022, hh = 0.2 - i * 0.008, ox = Math.sin(i * 1.4) * 0.035, oz = Math.cos(i * 2.1) * 0.03; B.add(i % 2 ? STONE_V : STONE_V2, jitter(Cyl(rr * 0.92, rr, hh, 8), 0.02, seed + i), T(ox, y + hh / 2, oz, 0, i * 0.4, 0)); y += hh; off.push([ox, oz]); }
	for (const sx of [-1, 1]) for (const sz of [-1, 1]) B.add(C.bone, Cyl(0.014, 0.018, 0.3, 5), T(sx * 0.1, y + 0.15, sz * 0.1));
	crookedHat(B, 0, y + 0.28, 0, 0.24, 0.45, NIGHT, BLOOD, 1);
	B.add(C.ink2, Cyl(0.004, 0.004, 0.08, 4), T(0, y + 0.26, 0)); B.add(C.gold_dk, Cyl(0.03, 0.085, 0.13, 9), T(0, y + 0.15, 0)); B.add(C.gold, Tor(0.086, 0.01, 12), T(0, y + 0.085, 0, PI / 2, 0, 0)); B.add(C.bone, Sph(0.02, 6, 5), T(0, y + 0.06, 0));
	eyeSigil(B, g, 0.02, 0.62, 0.21, 0, 1.2);
	const e = [0.52, 0.9, 0.2];
	horn(B, C.bone, [[0.12, 0.66, 0.05], [0.34, 0.86, 0.14], e], 0.035, 0.014, 12);
	B.add(C.ink2, Cyl(0.004, 0.004, 0.42, 4), T(e[0], e[1] - 0.21, e[2])); B.add(IRON, Sph(0.055, 8, 6), T(e[0], e[1] - 0.45, e[2])); B.add(IRON, Cone(0.03, 0.08, 6), T(e[0], e[1] - 0.52, e[2], PI, 0, 0));
	for (let i = 0; i < 4; i++) { const a = i * PI / 2 + PI / 4; skull(B, Math.cos(a) * 0.42, Y0 + 0.06, Math.sin(a) * 0.42, PI / 2 - a, 1.8); B.add(emi(GLOW_O), Sph(0.022, 6, 5), T(Math.cos(a) * 0.46, Y0 + 0.04, Math.sin(a) * 0.46)); }
	flag(B, -0.5, Y0, -0.4, 0.7, civ); candle(B, g, -0.3, Y0, 0.5, 0.1, 0.028);
	B.into(g); return g;
}
// 火山监视塔：落满灰的塔，塔顶一只烧红的大眼盯着火山，戴灰歪帽；平台上一支骨号；脚下灰堆里透着余烬。
export function darkVolcano({ civ = 0x3a6fc8, seed = 431 } = {}) {
	const g = new THREE.Group(), B = new Batch(), ASH = 0x6a6468, ASH_DK = 0x4a4448;
	for (let i = 0; i < 7; i++) { const a = i * 0.9, d = 0.42 + (i % 3) * 0.1, q = 0.14 + (i % 2) * 0.05; B.add(i % 2 ? ASH : ASH_DK, jitter(Sph(q, 7, 5), 0.03, seed + i), T(Math.cos(a) * d, Y0 + q * 0.2, Math.sin(a) * d, 0, 0, 0, 1, 0.45, 1)); if (i % 2) B.add(emi(0xd8501a), Sph(0.03, 5, 4), T(Math.cos(a) * d * 0.9, Y0 + q * 0.36, Math.sin(a) * d * 0.9 + 0.05)); }
	drum(B, 0, Y0, 0, 0.21, 0.32, 1.0, ASH, seed + 1, 10);
	for (const [yy, a] of [[0.3, 0.3], [0.55, -0.5], [0.75, 0.9]]) B.add(emi(0xd8501a), Box(0.012, 0.16, 0.01), T(Math.sin(a) * 0.27, Y0 + yy, Math.cos(a) * 0.27, 0, a, 0.4));
	mouthDoor(B, g, 0, Y0, 0.3, 0.16, 0.26, C.ember);
	B.add(DARKWOOD, Cyl(0.36, 0.3, 0.05, 12), T(0, Y0 + 1.0, 0)); for (let i = 0; i < 10; i++) { const a = i / 10 * 6.2832; B.add(C.bone, Cyl(0.01, 0.012, 0.12, 4), T(Math.cos(a) * 0.34, Y0 + 1.08, Math.sin(a) * 0.34)); }
	B.add(C.bone, Tor(0.34, 0.01, 20), T(0, Y0 + 1.14, 0, PI / 2, 0, 0));
	const ey = Y0 + 1.26;
	B.add(emi(C.eye_white), Sph(0.2, 14, 10), T(0, ey, 0)); B.add(emi(C.ember), Sph(0.11, 10, 8), T(0, ey + 0.03, 0.125)); B.add(C.ink, Sph(0.05, 8, 6), T(0, ey + 0.045, 0.2));
	B.add(ASH_DK, new THREE.SphereGeometry(0.215, 14, 8, 0, 6.2832, 0, PI / 2.4), T(0, ey, 0, -0.5, 0, 0));
	const he = halo(C.ember, 0.9, 'eye'); he.position.set(0, ey + 0.03, 0.15); g.add(he);
	const tip = crookedHat(B, 0, ey + 0.13, -0.03, 0.26, 0.5, ASH_DK, BLOOD_DK, -1); B.add(emi(C.ember), Sph(0.03, 6, 5), T(tip[0], tip[1], tip[2]));
	horn(B, C.bone, [[0.2, Y0 + 1.08, 0.12], [0.42, Y0 + 1.1, 0.24], [0.6, Y0 + 1.24, 0.32]], 0.018, 0.075, 12);
	flag(B, -0.5, Y0, -0.36, 0.7, civ); skull(B, 0.34, Y0 + 0.03, 0.46, -0.3, 1.2);
	B.into(g); return g;
}
// 大使馆：两层圆塔楼戴深红歪帽，檐上落着一圈渡鸦（信使）；门楣一枚大封蜡印；门外插着几国颜色的旗；一张摆信的小桌。
function raven(B, x, y, z, ry, k = 1) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add(C.ink, Sph(1, 8, 6), T(0, 0.045 * k, 0, 0, 0, 0, 0.035 * k, 0.04 * k, 0.06 * k)); L.add(C.ink, Sph(0.026 * k, 7, 5), T(0, 0.09 * k, 0.035 * k));
	L.add(C.gold_dk, Cone(0.01 * k, 0.04 * k, 4), T(0, 0.088 * k, 0.07 * k, PI / 2, 0, 0)); L.add(C.ink, Box(0.03 * k, 0.008 * k, 0.07 * k), T(0, 0.035 * k, -0.07 * k, 0.3, 0, 0));
	for (const s of [-1, 1]) L.add(emi(C.red_glow), Sph(0.006 * k, 4, 3), T(s * 0.016 * k, 0.096 * k, 0.052 * k));
}
export function darkEmbassy({ civ = 0x3a6fc8, seed = 441 } = {}) {
	const g = new THREE.Group(), B = new Batch(), cz = -0.1;
	slabFloor(B, 0, 0.56, 0.36, seed, FLOOR, C.ink2);
	drum(B, 0, Y0, cz, 0.4, 0.46, 0.56, STONE_V, seed + 1, 14); B.add(STONE_V2, Cyl(0.46, 0.42, 0.05, 14), T(0, Y0 + 0.58, cz));
	drum(B, 0, Y0 + 0.6, cz, 0.27, 0.3, 0.32, STONE_V2, seed + 2);
	const tip = crookedHat(B, 0, Y0 + 0.9, cz, 0.42, 0.7, BLOOD_DK, C.gold_dk, 1); hangLamp(B, g, tip, GLOW_O, 1.3);
	mouthDoor(B, g, 0, Y0, cz + 0.455, 0.19, 0.3, GLOW_O);
	B.add(BLOOD, Cyl(0.085, 0.085, 0.03, 12), T(0, Y0 + 0.44, cz + 0.44, PI / 2, 0, 0)); B.add(emi(GLOW_Y), Tor(0.045, 0.008, 12), T(0, Y0 + 0.44, cz + 0.458)); B.add(emi(GLOW_Y), Sph(0.014, 6, 5), T(0, Y0 + 0.44, cz + 0.46));
	for (const s of [-1, 1]) B.add(cloth(BLOOD_DK), new THREE.PlaneGeometry(0.035, 0.14), T(s * 0.03, Y0 + 0.34, cz + 0.462, 0, 0, s * 0.25));
	for (const s of [-1, 1]) { const a = s * 0.85; B.add(emi(GLOW_O), Box(0.07, 0.15, 0.012), T(Math.sin(a) * 0.435, Y0 + 0.32, cz + Math.cos(a) * 0.435, 0, a, 0)); B.add(emi(GLOW_O), Box(0.05, 0.1, 0.012), T(Math.sin(a) * 0.29, Y0 + 0.76, cz + Math.cos(a) * 0.29, 0, a, 0)); }
	for (let i = 0; i < 8; i++) { const a = i / 8 * 6.2832 + 0.3; raven(B, Math.cos(a) * 0.4, Y0 + 0.605, cz + Math.sin(a) * 0.4, PI / 2 - a + (i % 2 ? 0.5 : -0.4), 1.5); }
	raven(B, 0.25, Y0 + 1.02, cz + 0.2, 0.4, 1.4); raven(B, -0.28, Y0 + 1.0, cz + 0.12, -0.6, 1.3); raven(B, 0.5, Y0, 0.52, -0.5, 1.5);
	const cols = [civ, 0xd8a43a, 0x3f9a86, 0x9e1c2a];
	for (let i = 0; i < 4; i++) { const s = i < 2 ? -1 : 1, d = i % 2; flag(B, s * (0.58 + d * 0.14), Y0, 0.16 + d * 0.22, 0.86 - d * 0.14, cols[i]); }
	B.add(DARKWOOD, Box(0.26, 0.02, 0.16), T(-0.36, Y0 + 0.14, 0.62)); for (const sx of [-1, 1]) B.add(DARKWOOD, Cyl(0.01, 0.01, 0.14, 4), T(-0.36 + sx * 0.11, Y0 + 0.07, 0.62));
	for (let i = 0; i < 3; i++) B.add(C.cream, Box(0.1, 0.006, 0.07), T(-0.38 + i * 0.03, Y0 + 0.155 + i * 0.006, 0.62, 0, i * 0.4, 0)); B.add(emi(C.red_glow), Sph(0.012, 5, 4), T(-0.34, Y0 + 0.176, 0.63));
	candle(B, g, -0.26, Y0 + 0.15, 0.6, 0.06, 0.016, C.cream, true);
	B.into(g); return g;
}
// 观星之塔：缀着星点的深紫高塔，塔顶圆穹上架一支铜筒——筒口是一只望着天的紫色巨眼；两道金环绕着塔顶转，周围浮着几颗星。
export function darkSky({ civ = 0x3a6fc8, seed = 451 } = {}) {
	const g = new THREE.Group(), B = new Batch(), cz = -0.1, r = rng(seed), MV = 0xb070ff;
	slabFloor(B, 0, 0.5, 0.36, seed, FLOOR, C.ink2);
	B.add(STONE_V2, jitter(Cyl(0.36, 0.4, 0.12, 12), 0.015, seed), T(0, Y0 + 0.06, cz));
	drum(B, 0, Y0 + 0.1, cz, 0.2, 0.3, 1.15, NIGHT, seed + 1, 12);
	for (let i = 0; i < 16; i++) { const a = r() * 3.4 - 1.7 + PI / 2, yy = 0.25 + r() * 0.9, rr = 0.3 - 0.1 * (yy - 0.1) / 1.15 + 0.006; B.add(emi(i % 3 ? GLOW_Y : 0xffffff), flat(new THREE.OctahedronGeometry(0.014 + r() * 0.01, 0)), T(Math.cos(a) * rr, Y0 + yy, cz + Math.sin(a) * rr)); }
	B.add(C.gold_dk, Tor(0.25, 0.02, 18), T(0, Y0 + 0.8, cz, PI / 2, 0, 0));
	mouthDoor(B, g, 0, Y0 + 0.1, cz + 0.3, 0.16, 0.26, MV);
	const ty = Y0 + 1.25;
	B.add(C.gold_dk, Cyl(0.27, 0.22, 0.05, 12), T(0, ty, cz)); B.add(NIGHT_DK, Dome(0.25), T(0, ty + 0.02, cz));
	const TL = local(B, T(0, ty + 0.2, cz + 0.02, 0.75, 0.35, 0));
	TL.add(COPPER, Cyl(0.12, 0.08, 0.5, 10), T(0, 0.1, 0)); for (const d of [-0.1, 0.12, 0.33]) TL.add(C.gold, Tor(0.105 + d * 0.06, 0.012, 14), T(0, d, 0, PI / 2, 0, 0));
	TL.add(emi(C.eye_white), Sph(0.13, 12, 9), T(0, 0.36, 0)); TL.add(emi(MV), Sph(0.075, 10, 7), T(0, 0.44, 0)); TL.add(C.ink, Sph(0.036, 8, 6), T(0, 0.495, 0));
	const he = halo(MV, 0.8, 'eye'); he.position.set(0.12, ty + 0.52, cz + 0.3); g.add(he);
	const pl = plight(MV, 0.7, 2.4); pl.position.set(0.1, ty + 0.5, cz + 0.4); g.add(pl);
	for (const [rx, rz] of [[1.2, 0.3], [1.9, -0.4]]) B.add(C.gold, Tor(0.46, 0.01, 30), T(0, ty + 0.1, cz, rx, 0, rz));
	for (const [x, yy, z, q] of [[0.5, 1.5, 0.1, 0.045], [-0.52, 1.3, 0.05, 0.035], [-0.3, 1.75, -0.2, 0.03], [0.36, 1.05, 0.3, 0.03]]) { B.add(emi(GLOW_Y), flat(new THREE.OctahedronGeometry(q, 0)), T(x, yy, z, 0, 0.5, 0, 1, 1.6, 1)); const hs = halo(GLOW_Y, q * 7, 'eye'); hs.position.set(x, yy, z); g.add(hs); }
	crystal(B, g, -0.5, Y0, 0.2, 0.28, MV, 0, 0.2); candle(B, g, 0.3, Y0, 0.4, 0.1, 0.028); flag(B, 0.5, Y0, -0.4, 0.8, civ);
	B.add(DARKWOOD, Cyl(0.012, 0.02, 0.24, 5), T(0.5, Y0 + 0.12, 0.4)); B.add(C.gold_dk, Tor(0.06, 0.008, 14), T(0.5, Y0 + 0.3, 0.4, 0.4, 0.3, 0)); B.add(C.gold_dk, Tor(0.06, 0.008, 14), T(0.5, Y0 + 0.3, 0.4, 1.4, 0.3, 0.5)); B.add(emi(MV), Sph(0.02, 6, 5), T(0.5, Y0 + 0.3, 0.4));
	B.into(g); return g;
}
// 领主之馆：一顶王冠形的黑馆——圆身、金箍、一圈高低相间的冠尖（高尖下各嵌一颗红宝石）；冠心升起歪帽主塔；两侧小歪帽塔；正门一排骨牙、两面大旗。
export function darkLord({ civ = 0x3a6fc8, seed = 461 } = {}) {
	const g = new THREE.Group(), B = new Batch(), cz = -0.1, rt = 0.5, rb = 0.56, h = 0.5;
	slabFloor(B, 0, 0.62, 0.34, seed, FLOOR, C.ink2);
	drum(B, 0, Y0, cz, rt, rb, h, NIGHT_DK, seed + 1, 16);
	for (const yy of [0.06, h]) B.add(C.gold_dk, Tor(yy > 0.1 ? rt + 0.012 : rb + 0.005, 0.028, 22), T(0, Y0 + yy, cz, PI / 2, 0, 0));
	for (let i = 0; i < 8; i++) {
		const a = i / 8 * 6.2832 + PI / 2, tall = i % 2 === 0, hh = tall ? 0.46 : 0.26, x = Math.cos(a) * (rt - 0.04), z = cz + Math.sin(a) * (rt - 0.04);
		B.add(NIGHT, flat(Cone(0.13, hh, 4)), T(x, Y0 + h + hh / 2, z, 0, -a + PI / 4, 0));
		if (tall) { B.add(emi(C.red_glow), flat(new THREE.OctahedronGeometry(0.045, 0)), T(Math.cos(a) * (rt + 0.03), Y0 + h + 0.06, cz + Math.sin(a) * (rt + 0.03))); B.add(C.gold, Sph(0.025, 6, 5), T(x, Y0 + h + hh + 0.01, z)); }
	}
	const hg = halo(C.red_glow, 0.4, 'eye'); hg.position.set(0, Y0 + h + 0.06, cz + rt + 0.05); g.add(hg);
	B.add(BLOOD_DK, Cone(rt - 0.06, 0.26, 12), T(0, Y0 + h + 0.13, cz));
	drum(B, 0, Y0 + h + 0.1, cz, 0.15, 0.18, 0.5, NIGHT, seed + 2, 9);
	for (const a of [0, 0.9, -0.9]) B.add(emi(GLOW_O), Box(0.045, 0.1, 0.012), T(Math.sin(a) * 0.165, Y0 + h + 0.4, cz + Math.cos(a) * 0.165, 0, a, 0));
	const tip = crookedHat(B, 0, Y0 + h + 0.57, cz, 0.27, 0.6, BLOOD, C.gold_dk, 1); hangLamp(B, g, tip, GLOW_O, 1.3);
	mouthDoor(B, g, 0, Y0, cz + rb - 0.01, 0.22, 0.36, GLOW_O);
	for (let i = -2; i <= 2; i++) B.add(C.bone, Cone(0.02, i % 2 ? 0.06 : 0.09, 4), T(i * 0.045, Y0 + 0.36 - Math.abs(i) * 0.02 - (i % 2 ? 0.03 : 0.045), cz + rb + 0.015, PI, 0, 0));
	eyeSigil(B, g, 0, Y0 + 0.45, cz + rt + 0.045, 0, 0.9, false);
	for (const s of [-1, 1]) {
		const x = s * 0.66, z = 0.14; drum(B, x, Y0, z, 0.12, 0.15, 0.6, NIGHT_DK, seed + 3 + s, 8); B.add(C.gold_dk, Tor(0.125, 0.016, 12), T(x, Y0 + 0.58, z, PI / 2, 0, 0)); crookedHat(B, x, Y0 + 0.57, z, 0.2, 0.4, NIGHT, BLOOD, s);
		B.add(emi(GLOW_O), Box(0.04, 0.09, 0.012), T(x, Y0 + 0.38, z + 0.135));
		B.add(cloth(civ), new THREE.ShapeGeometry(new THREE.Shape([v2(-0.07, 0), v2(0.07, 0), v2(0.07, -0.3), v2(0, -0.24), v2(-0.07, -0.3)])), T(s * 0.3, Y0 + 0.44, cz + Math.sqrt(rb * rb - 0.09) + 0.012, 0, s * 0.55, 0));
		fire(B, g, s * 0.28, Y0, 0.66, 0.9);
	}
	for (let i = 0; i < 2; i++) B.add(i ? STONE_V2 : STONE_V, Box(0.36 - i * 0.06, 0.03, 0.1), T(0, Y0 + 0.015 + i * 0.03, cz + rb + 0.14 - i * 0.08));
	B.into(g); return g;
}
// 王座之间：整座殿就是一把巨大的黑王座——座身下面是门，高椅背顶上一排尖刺、正中一只大眼；扶手头是头骨；座上方浮着一顶金冠；门前红毯、台阶、巨烛。
export function darkThrone({ civ = 0x3a6fc8, seed = 471 } = {}) {
	const g = new THREE.Group(), B = new Batch(), cz = -0.12;
	B.add({ col: STONE_V2, detail: true }, jitter(Cyl(0.82, 0.86, 0.08, 8), 0.012, seed), T(0, Y0 + 0.04, 0, 0, PI / 8, 0));
	for (let i = 0; i < 3; i++) B.add(i % 2 ? STONE_V2 : STONE_V, Box(0.5 - i * 0.06, 0.03, 0.1), T(0, Y0 + 0.015 + i * 0.027, 0.78 - i * 0.09));
	B.add(BLOOD, Box(0.26, 0.012, 0.62), T(0, Y0 + 0.087, 0.5));
	const y = Y0 + 0.08, sw = 0.86, sh = 0.38, sd = 0.62, fz = cz + sd / 2;
	B.add(NIGHT_DK, jitter(Box(sw, sh, sd), 0.008, seed + 1), T(0, y + sh / 2, cz));
	B.add(BLOOD, Box(sw - 0.3, 0.06, sd - 0.2), T(0, y + sh + 0.03, cz + 0.04)); B.add(C.gold_dk, Box(sw + 0.02, 0.03, 0.03), T(0, y + sh, fz));
	mouthDoor(B, g, 0, y, fz, 0.2, 0.3, GLOW_O);
	// 椅背
	const bh = 1.2, bz = cz - sd / 2 + 0.02;
	B.add(NIGHT, Box(sw, bh, 0.16), T(0, y + bh / 2, bz)); for (const s of [-1, 1]) B.add(C.gold_dk, Box(0.035, bh, 0.18), T(s * (sw / 2 - 0.018), y + bh / 2, bz));
	B.add(BLOOD_DK, Box(sw - 0.2, bh - sh - 0.2, 0.02), T(0, y + sh + (bh - sh) / 2 - 0.02, bz + 0.085));
	for (let i = -2; i <= 2; i++) { const hh = 0.42 - Math.abs(i) * 0.09; B.add(NIGHT_DK, flat(Cone(0.085, hh, 4)), T(i * 0.19, y + bh + hh / 2, bz, 0, PI / 4, 0)); if (i % 2 === 0) B.add(emi(C.red_glow), flat(new THREE.OctahedronGeometry(0.03, 0)), T(i * 0.19, y + bh + 0.02, bz + 0.09)); }
	eyeSigil(B, g, 0, y + 0.92, bz + 0.1, 0, 2.8);
	// 扶手
	for (const s of [-1, 1]) { B.add(NIGHT, Box(0.15, 0.26, sd - 0.04), T(s * (sw / 2 - 0.075), y + sh + 0.13, cz)); B.add(C.gold_dk, Box(0.16, 0.025, sd - 0.02), T(s * (sw / 2 - 0.075), y + sh + 0.265, cz)); skull(B, s * (sw / 2 - 0.075), y + sh + 0.2, fz + 0.02, 0, 2.6); }
	// 浮着的金冠
	const cy = y + sh + 0.42, cc = cz + 0.06;
	B.add(C.gold, Tor(0.15, 0.022, 18), T(0, cy, cc, PI / 2 - 0.2, 0, 0)); for (let i = 0; i < 6; i++) { const a = i / 6 * 6.2832; B.add(C.gold, Cone(0.03, 0.1, 4), T(Math.cos(a) * 0.15, cy + 0.06 + Math.sin(a) * 0.03, cc + Math.sin(a) * 0.15)); }
	B.add(emi(C.red_glow), flat(new THREE.OctahedronGeometry(0.035, 0)), T(0, cy - 0.01, cc + 0.16));
	const hc = halo(GLOW_Y, 0.8, 'eye'); hc.position.set(0, cy, cc); g.add(hc);
	// 巨烛、旗
	for (const [x, z, hh, col] of [[-0.62, 0.34, 0.5, BLOOD], [0.62, 0.34, 0.42, C.cream], [-0.66, -0.1, 0.8, C.cream], [0.66, -0.1, 0.7, BLOOD]]) candle(B, g, x, y, z, hh, 0.07, col, true);
	cultBanner(B, -0.6, Y0, -0.56, 1.5, 2.4, 0.2); cultBanner(B, 0.6, Y0, -0.56, 1.5, 2.4, -0.2);
	B.add(cloth(civ), new THREE.PlaneGeometry(0.1, 0.24), T(0.3, y + 0.2, fz + 0.012)); B.add(cloth(civ), new THREE.PlaneGeometry(0.1, 0.24), T(-0.3, y + 0.2, fz + 0.012));
	skullPile(B, 0.42, Y0, 0.72, 1.1, seed + 5);
	B.into(g); return g;
}

// ---------- 排表（预览页读） ----------
export const ROWS5 = [
	{ zh: '叶线', sub: '黑暗奇幻 · 全线', items: [
		{ id: 'D_LeafSeeker', zh: '寻叶者之屋', sub: '叶线 1 级（原名寻叶所）', make: civ => darkLeaf({ tier: 1, civ }) },
		{ id: 'D_LeafAltar', zh: '召叶祭坛', sub: '叶线 2 级（原名招叶坛）', make: civ => darkLeaf({ tier: 2, civ }) },
		{ id: 'D_ForestRetreat', zh: '森之修道院', sub: '叶线 3 级（原名隐修院）', make: civ => darkLeaf({ tier: 3, civ }) },
	] },
	{ zh: '商线', sub: '黑暗奇幻 · 全线', items: [
		{ id: 'D_Market', zh: '市场', sub: '商线 1 级（原名集市）', make: civ => darkTrade({ tier: 1, civ }) },
		{ id: 'D_GuildHall', zh: '商业公会', sub: '商线 2 级（原名商会大厅）', make: civ => darkTrade({ tier: 2, civ }) },
		{ id: 'D_Exchange', zh: '交易所', sub: '商线 3 级', make: civ => darkTrade({ tier: 3, civ }) },
	] },
	{ zh: '船线', sub: '黑暗奇幻 · 全线（要挨着水）', items: [
		{ id: 'D_Dockyard', zh: '造船所', sub: '船线 1 级（原名船坞）', make: civ => darkDock({ tier: 1, civ }) },
		{ id: 'D_SteamDock', zh: '蒸汽造船所', sub: '船线 2 级（原名蒸汽船坞）', make: civ => darkDock({ tier: 2, civ }) },
	] },
	{ zh: '斗技线', sub: '黑暗奇幻 · 全线', items: [
		{ id: 'D_SandArena', zh: '斗技场', sub: '斗技线 1 级（原名竞技场）', make: civ => darkArena({ tier: 1, civ }) },
		{ id: 'D_GrandArena', zh: '大斗技场', sub: '斗技线 2 级（原名大竞技场）', make: civ => darkArena({ tier: 2, civ }) },
	] },
	{ zh: '舞台线', sub: '黑暗奇幻 · 全线', items: [
		{ id: 'D_BardStage', zh: '吟游诗人之馆', sub: '舞台线 1 级（原名歌者舞台）', make: civ => darkStage({ tier: 1, civ }) },
		{ id: 'D_GrandTheater', zh: '大歌剧院', sub: '舞台线 2 级（原名大剧院）', make: civ => darkStage({ tier: 2, civ }) },
	] },
	{ zh: '单级楼（一）', sub: '黑暗奇幻', items: [
		{ id: 'D_QuakeTower', zh: '地动观测塔', sub: '减灾（原名测震塔）', make: civ => darkQuake({ civ }) },
		{ id: 'D_VolcanoWatch', zh: '火山监视塔', sub: '减灾（原名火山瞭望塔）', make: civ => darkVolcano({ civ }) },
		{ id: 'D_Embassy', zh: '大使馆', sub: '只在首都（原名使馆）', make: civ => darkEmbassy({ civ }) },
	] },
	{ zh: '单级楼（二）', sub: '黑暗奇幻', items: [
		{ id: 'D_SkyTower', zh: '观星之塔', sub: '只在首都（原名观星塔）', make: civ => darkSky({ civ }) },
		{ id: 'D_LordsCastle', zh: '领主之馆', sub: '只在封地主城（原名领主城堡）', make: civ => darkLord({ civ }) },
		{ id: 'D_Palace', zh: '王座之间', sub: '首都城心（原名王座）', make: civ => darkThrone({ civ }) },
	] },
];
