// C3-9 黑暗奇幻样张（用户 2026-11-11：建筑要像咩咩启示录那样奇幻黑暗，不要还原历史；回「甲」= 人的建筑也可以矮胖、微歪、夸张）。
// 规矩（和 c3_lines.mjs 的差别）：
//   · 不找现实里的原型。每条线一个母题，母题本身就是建筑的身体：粮仓 = 一只刻了脸的大南瓜；祭祀 = 兽骨拱门；锻造 = 张着大嘴的炉子。
//   · 轮廓矮胖夸张：屋顶比墙身大、尖顶歪着、门是嘴、窗是眼。
//   · 骨头、角、头骨、大蜡烛、水晶、蘑菇直接当柱子、拱、栏杆，不是贴片。
//   · 颜色：深紫黑打底，大块的红、橙、墨绿；每座至少一处强发光。
//   · 脚下一小圈自己的地（裂纹石板、符文盘），不铺满整格。
//   · 升级 = 同一个母题越长越大、越邪（多长角、多长眼、多出肋骨）。
// 原点在格子顶面中心，+Z 朝镜头，米为单位。只给预览页 c3_buildings.html 用。
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight } from './style/kit.mjs';
import { shade, local, eyeSigil, cultBanner, skull, runeRing, tentacleCurl } from './style/build.mjs';
import { IRON, IRON_LT, RIVET, DARKWOOD, lamp, puffs, taperTube, flat, hoops } from './c3_parts.mjs';

const NIGHT = 0x33204a, NIGHT_DK = 0x1e1430, BLOOD = 0xb3202c, BLOOD_DK = 0x7a1422, PINE = 0x1f5a48, VIOLET = 0x6b3aa6;
const COPPER = 0xc8703a, COPPER_DK = 0x8e4a28, PUMP = 0xe2741e, PUMP_DK = 0xbc5712, GLOW_O = 0xffa030, GLOW_Y = 0xffd34a;
const emi = col => ({ col, emi: true, snow: false });
const flatUd = col => ({ col, ds: true, snow: false });
const Y0 = 0.006;

// ---------- 共用小件 ----------
// 脚下一小圈不规则石板；under = 板缝里透出来的颜色（发光就是熔岩缝）
function slabFloor(B, x, z, R, seed, cols, under, glow = false) {
	const r = rng(seed);
	B.add(glow ? emi(under) : { col: under, snow: false, detail: true }, new THREE.CircleGeometry(R * 0.93, 20), T(x, 0.004, z, -Math.PI / 2, 0, 0));
	const put = (px, pz, s) => B.add({ col: cols[(r() * cols.length) | 0], detail: true }, jitter(new THREE.CylinderGeometry(s, s * 1.05, 0.02, 5 + ((r() * 3) | 0)), s * 0.16, seed + Math.round(px * 90 + pz * 70)), T(px, 0.012, pz, 0, r() * 3, 0, 1, 1, 0.8 + r() * 0.35));
	put(x, z, R * 0.27);
	for (let i = 0; i < 6; i++) { const a = i / 6 * 6.2832 + r() * 0.3; put(x + Math.cos(a) * R * 0.5, z + Math.sin(a) * R * 0.5, R * (0.2 + r() * 0.05)); }
	for (let i = 0; i < 11; i++) { const a = i / 11 * 6.2832 + r() * 0.2; put(x + Math.cos(a) * R * 0.86, z + Math.sin(a) * R * 0.86, R * (0.17 + r() * 0.06)); }
}
// 大蜡烛：粗、矮、流蜡
function candle(B, g, x, y, z, h, rad, col = BLOOD, glow = true) {
	B.add(col, new THREE.CylinderGeometry(rad, rad * 1.12, h, 8), T(x, y + h / 2, z));
	B.add(shade(col, 1.25), new THREE.TorusGeometry(rad * 0.92, rad * 0.22, 4, 10), T(x, y + h, z, Math.PI / 2, 0, 0));
	for (let i = 0; i < 3; i++) { const a = i * 2.3 + x * 9 + z * 5, d = 0.3 + (i % 2) * 0.25; B.add(shade(col, 1.25), new THREE.SphereGeometry(rad * 0.3, 5, 4), T(x + Math.cos(a) * rad, y + h * (1 - d * 0.5), z + Math.sin(a) * rad, 0, 0, 0, 1, 1 + d * 5, 1)); }
	B.add(C.ink, new THREE.CylinderGeometry(rad * 0.08, rad * 0.08, rad * 0.5, 4), T(x, y + h + rad * 0.25, z));
	B.add(emi(GLOW_O), new THREE.ConeGeometry(rad * 0.42, rad * 1.5, 6), T(x, y + h + rad * 1.1, z));
	B.add(emi(GLOW_Y), new THREE.SphereGeometry(rad * 0.26, 6, 4), T(x, y + h + rad * 0.7, z));
	if (glow) { const hl = halo(GLOW_O, rad * 9, 'candle'); hl.position.set(x, y + h + rad, z); g.add(hl); }
}
function crystal(B, g, x, y, z, h, col, rx = 0, rz = 0) {
	B.add(emi(col), flat(new THREE.OctahedronGeometry(1, 0)), T(x, y + h * 0.42, z, rx, 0.6, rz, h * 0.24, h * 0.62, h * 0.24));
	const hl = halo(col, h * 1.6, 'eye'); hl.position.set(x, y + h * 0.5, z); g.add(hl);
}
function mushroom(B, x, y, z, k, cap = BLOOD, lean = 0) {
	B.add(C.mush_stem, new THREE.CylinderGeometry(0.016 * k, 0.026 * k, 0.085 * k, 7), T(x, y + 0.042 * k, z, 0, 0, lean));
	const tx = x - Math.sin(lean) * 0.085 * k, ty = y + 0.08 * k;
	B.add(cap, new THREE.SphereGeometry(0.062 * k, 10, 6, 0, 6.2832, 0, Math.PI / 2), T(tx, ty, z, 0, 0, lean, 1, 0.78, 1));
	for (let i = 0; i < 4; i++) { const a = i * 1.7 + x * 11; B.add(C.cream, new THREE.SphereGeometry(0.011 * k, 5, 4), T(tx + Math.cos(a) * 0.036 * k, ty + 0.034 * k, z + Math.sin(a) * 0.036 * k)); }
}
function skullPile(B, x, y, z, k, seed) {
	const r = rng(seed);
	for (const [dx, dz, dy] of [[-0.05, 0, 0], [0.05, 0.01, 0], [0, 0.05, 0], [0, -0.04, 0], [0, 0.01, 0.05]]) skull(B, x + dx * k, y + (0.028 + dy) * k, z + dz * k, (r() - 0.5) * 1.6, k);
}
// 弯角 / 长牙 / 肋骨：一根由粗到细的弯管
const horn = (B, col, pts, r0, r1 = r0 * 0.12, seg = 22) => taperTube(B, col, pts, r0, r1, seg, 8);
// 大兽头骨（羊）：颅、长吻、黑眼窝里一点红光、卷角、门牙。L 可以是 local()
function ramSkull(B, g, x, y, z, k, glow = true) {
	const L = local(B, T(x, y, z));
	L.add(C.bone, new THREE.SphereGeometry(0.16 * k, 12, 9), T(0, 0.05 * k, 0, 0, 0, 0, 1, 0.9, 1.05));
	L.add(C.bone, new THREE.CylinderGeometry(0.05 * k, 0.11 * k, 0.24 * k, 8), T(0, -0.07 * k, 0.11 * k, 2.42, 0, 0));
	L.add(shade(C.bone, 0.86), new THREE.BoxGeometry(0.1 * k, 0.03 * k, 0.07 * k), T(0, -0.17 * k, 0.15 * k, 0.5, 0, 0));
	for (const s of [-1, 1]) {
		L.add(C.ink, new THREE.SphereGeometry(0.046 * k, 8, 6), T(s * 0.068 * k, 0.045 * k, 0.125 * k));
		L.add(emi(C.red_glow), new THREE.SphereGeometry(0.017 * k, 6, 5), T(s * 0.068 * k, 0.045 * k, 0.16 * k));
		L.add(C.ink, new THREE.SphereGeometry(0.012 * k, 5, 4), T(s * 0.022 * k, -0.11 * k, 0.185 * k));
		const pts = [];
		for (let i = 0; i <= 14; i++) { const t = i / 14, a = 0.25 + t * 5.0, rad = 0.125 * k * (1 - 0.5 * t); pts.push([s * (0.1 + 0.11 * t) * k, 0.07 * k + Math.cos(a) * rad, -0.03 * k - Math.sin(a) * rad]); }
		horn(L, shade(C.bone, 0.8), pts, 0.052 * k, 0.008 * k, 30);
	}
	for (let i = -1; i <= 1; i++) L.add(C.cream, new THREE.ConeGeometry(0.011 * k, 0.035 * k, 4), T(i * 0.024 * k, -0.2 * k, 0.185 * k, Math.PI, 0, 0));
	if (glow) { const hl = halo(C.red_glow, 0.5 * k, 'eye'); hl.position.set(x, y + 0.045 * k, z + 0.17 * k); g.add(hl); }
}
// 南瓜：一圈鼓出来的瓣，正前一瓣最宽（刻脸用）
function pumpkin(B, x, y, z, R, H, n = 10) {
	B.add(PUMP_DK, new THREE.SphereGeometry(1, 12, 8), T(x, y + H / 2, z, 0, 0, 0, R * 0.8, H * 0.49, R * 0.8));
	for (let i = 0; i < n; i++) {
		const a = i / n * 6.2832 + Math.PI / 2, front = i === 0;
		B.add(i % 2 ? PUMP_DK : PUMP, new THREE.SphereGeometry(1, 10, 8), T(x + Math.cos(a) * R * 0.55, y + H / 2, z + Math.sin(a) * R * 0.55, 0, -a, 0, R * (front ? 0.5 : 0.47), H / 2, R * (front ? 0.5 : 0.34)));
	}
}
function sack(B, x, y, z, k, seed) {
	const col = [0xc8b07a, 0xb0985e, 0xd8c08a][seed % 3];
	B.add(col, jitter(new THREE.SphereGeometry(0.05 * k, 8, 6), 0.007 * k, seed), T(x, y + 0.04 * k, z, 0, seed, 0, 1, 0.85, 0.8));
	B.add(shade(col, 0.8), new THREE.ConeGeometry(0.016 * k, 0.03 * k, 5), T(x, y + 0.085 * k, z));
}
function sheaf(B, x, y, z, k = 1) {
	B.add(C.thatch, new THREE.CylinderGeometry(0.022 * k, 0.04 * k, 0.18 * k, 7), T(x, y + 0.09 * k, z));
	B.add(0xe6b844, new THREE.ConeGeometry(0.06 * k, 0.1 * k, 8), T(x, y + 0.21 * k, z, Math.PI, 0, 0));
	B.add(BLOOD, new THREE.TorusGeometry(0.028 * k, 0.007 * k, 4, 10), T(x, y + 0.12 * k, z, Math.PI / 2, 0, 0));
}

// ====================================================================
// 粮仓线（样张）：南瓜仓 → 大南瓜仓
// 1 级：一只刻了脸的大南瓜当仓身——嘴是门（里面亮着）、两只斜眼是窗；头上一顶比身子还大的歪尖草帽，帽尖吊一盏灯；
//       帽箍上一只头骨；门前两级骨板台阶、麻袋、麦捆、小南瓜灯、红蘑菇、蜡烛、一小圈石板地。
// 2 级：南瓜更大、帽子更高更歪，帽檐里穿出一对弯角，帽子上长出第三只眼；两侧各两根大肋骨拢着仓身，肋骨尖吊着麻袋；头骨成堆。
// ====================================================================
export function darkGranary({ tier = 1, civ = 0x3a6fc8, seed = 301 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), t2 = tier >= 2;
	const R = t2 ? 0.58 : 0.5, H = t2 ? 0.9 : 0.74, cx = 0, cz = -0.08, y = Y0 - 0.03, yT = y + H, fz = cz + R * 1.05;
	slabFloor(B, cx, fz + 0.3, 0.4, seed, [0x4a3a5c, 0x5a4a6a, 0x3c5a48], C.ink2);
	pumpkin(B, cx, y, cz, R, H);
	// 脸：嘴（锯齿）、两只斜眼、鼻
	const my = y + H * 0.3, mw = R * 0.5, mh = H * 0.19;
	const mouth = [v2(-mw, mh * 0.6)]; for (let i = 0; i < 6; i++) mouth.push(v2(-mw + (i + 0.5) * mw / 3, mh * (i % 2 ? 0.75 : 0.15)), v2(-mw + (i + 1) * mw / 3, mh * (i === 5 ? 0.6 : 0.5)));
	for (let i = 0; i < 6; i++) mouth.push(v2(mw - (i + 0.5) * mw / 3, -mh * (i % 2 ? 0.25 : 0.95)), v2(mw - (i + 1) * mw / 3, -mh * (i === 5 ? -0.6 : 0.6)));
	B.add({ ...emi(GLOW_O), ds: true }, new THREE.ShapeGeometry(new THREE.Shape(mouth)), T(cx, my, fz + 0.006));
	B.add({ ...emi(GLOW_Y), ds: true }, new THREE.CircleGeometry(mh * 0.45, 10), T(cx, my - mh * 0.1, fz + 0.008, 0, 0, 0, 2.2, 1, 1));
	for (const s of [-1, 1]) {
		const eye = new THREE.Shape([v2(-0.085, -0.03), v2(0.07, 0.065), v2(0.08, -0.045)].map(p => v2(p.x * s * R * 2, p.y * R * 2)));
		B.add({ ...emi(GLOW_O), ds: true }, new THREE.ShapeGeometry(eye), T(cx + s * R * 0.25, y + H * 0.63, fz - 0.006));
		B.add({ ...flatUd(C.ink), }, new THREE.CircleGeometry(R * 0.035, 8), T(cx + s * R * 0.24, y + H * 0.635, fz - 0.003));
	}
	B.add({ ...emi(GLOW_O), ds: true }, new THREE.ShapeGeometry(new THREE.Shape([v2(-0.03, 0), v2(0.03, 0), v2(0, 0.055)])), T(cx, y + H * 0.47, fz + 0.012));
	const pl = plight(GLOW_O, 0.9, 2.4); pl.position.set(cx, my, fz + 0.2); g.add(pl);
	const hm = halo(GLOW_O, 0.7, 'lamp'); hm.position.set(cx, my, fz + 0.05); g.add(hm);
	// 骨板台阶
	for (let i = 0; i < 2; i++) B.add(i ? C.bone : shade(C.bone, 0.86), jitter(new THREE.BoxGeometry(0.34 - i * 0.06, 0.035, 0.1), 0.008, seed + i), T(cx, Y0 + 0.018 + i * 0.035, fz + 0.12 - i * 0.08));
	// 歪尖草帽：帽檐（大圆锥）、弯的帽身、红帽箍、帽尖吊灯
	// 镜头是俯视的：帽子比身子小、往后戴、往后仰，脸才露得出来
	const hr = R * (t2 ? 0.92 : 0.86), hy = yT - 0.1, hz = cz - R * 0.3;
	const HL = local(B, T(cx, hy, hz, -0.3, 0, 0.06));
	HL.add(NIGHT, jitter(new THREE.ConeGeometry(hr, 0.24, 14), 0.025, seed + 3), T(0, 0.1, 0));
	HL.add(NIGHT_DK, new THREE.CylinderGeometry(hr * 1.01, hr * 1.01, 0.02, 14), T(0, -0.02, 0));
	const hh = t2 ? 0.9 : 0.7, tip = [0.44, hh * 0.84, 0.1];
	horn(HL, NIGHT, [[0, 0.05, 0], [0.02, hh * 0.36, 0], [0.12, hh * 0.72, 0.02], [0.3, hh, 0.06], tip], hr * 0.56, 0.02, 26);
	HL.add(BLOOD, new THREE.TorusGeometry(hr * 0.52, 0.035, 5, 18), T(0.012, 0.17, 0, Math.PI / 2, 0, 0));
	skull(HL, 0.01, 0.175, hr * 0.54, 0, 1.9);
	for (const [a, yy, s] of [[1.2, 0.3, 0.07], [-0.7, 0.42, 0.06], [2.6, 0.25, 0.06]]) HL.add(flatUd(BLOOD_DK), new THREE.BoxGeometry(s, s, 0.012), T(Math.sin(a) * hr * 0.4, yy, Math.cos(a) * hr * 0.4, -0.35, a, 0.3));
	HL.add(C.ink2, new THREE.CylinderGeometry(0.004, 0.004, 0.14, 4), T(tip[0], tip[1] - 0.07, tip[2]));
	const tw = new THREE.Vector3(tip[0], tip[1] - 0.17, tip[2]).applyMatrix4(T(cx, hy, hz, -0.3, 0, 0.06));
	lamp(B, g, tw.x, tw.y, tw.z, GLOW_O, 1.6, false);
	// 藤（卷须）、小南瓜灯、麻袋、麦捆、蘑菇、蜡烛、头骨
	for (const [a, k] of [[2.5, 1.8], [0.5, 1.5], [-2.2, 1.6]]) tentacleCurl(B, cx + Math.cos(a) * R * 1.02, Y0, cz + Math.sin(a) * R * 1.02, k, PINE, -a);
	for (const [px, pz, k] of [[-0.42, fz + 0.2, 1], [0.5, fz + 0.12, 0.8]]) {
		pumpkin(B, px, Y0 - 0.005, pz, 0.085 * k, 0.11 * k, 7);
		for (const s of [-1, 1]) B.add(emi(GLOW_Y), new THREE.SphereGeometry(0.012 * k, 5, 4), T(px + s * 0.026 * k, Y0 + 0.07 * k, pz + 0.082 * k));
		B.add(emi(GLOW_Y), new THREE.BoxGeometry(0.06 * k, 0.012 * k, 0.01), T(px, Y0 + 0.035 * k, pz + 0.086 * k));
		B.add(PINE, new THREE.CylinderGeometry(0.008 * k, 0.014 * k, 0.04 * k, 5), T(px, Y0 + 0.12 * k, pz, 0, 0, 0.3));
	}
	for (const [dx, dz, dy] of [[-0.07, 0, 0], [0.03, 0.02, 0], [0.0, 0.01, 0.07]]) sack(B, cx + 0.33 + dx, Y0 + dy, fz + 0.3 + dz, 1.3, seed + Math.round(dx * 100) + Math.round(dy * 50) + 9);
	sheaf(B, cx - 0.62, Y0, cz + 0.36, 1.3); sheaf(B, cx - 0.72, Y0, cz + 0.22, 1.15); sheaf(B, cx - 0.56, Y0, cz + 0.47, 1.0);
	mushroom(B, cx + 0.66, Y0, cz + 0.3, 1.5, BLOOD, -0.2); mushroom(B, cx + 0.74, Y0, cz + 0.2, 1.0, BLOOD, 0.15); mushroom(B, cx - 0.3, Y0, fz + 0.42, 0.9, VIOLET, 0.1);
	candle(B, g, cx - 0.2, Y0, fz + 0.1, 0.1, 0.028); candle(B, g, cx + 0.21, Y0, fz + 0.08, 0.15, 0.03, BLOOD, false); candle(B, g, cx - 0.27, Y0, fz + 0.16, 0.06, 0.024, C.cream, false);
	if (!t2) skull(B, cx + 0.56, Y0 + 0.03, fz + 0.3, -0.4, 1.3);
	else {
		// 弯角穿出帽檐、帽上第三只眼、两侧肋骨吊麻袋、头骨堆、文明色布条
		for (const s of [-1, 1]) horn(HL, C.bone, [[s * hr * 0.6, 0.04, 0], [s * hr * 1.2, 0.2, 0], [s * hr * 1.4, 0.5, 0.02], [s * hr * 1.1, 0.76, 0.04]], 0.075, 0.012, 22);
		eyeSigil(HL, g, 0.03, 0.4, hr * 0.42, 0, 1.6, false);
		for (const s of [-1, 1]) for (const j of [0, 1]) {
			const z0 = cz - 0.28 + j * 0.42, top = [cx + s * 0.6, 0.96 - j * 0.14, z0 + 0.03];
			horn(B, C.bone, [[cx + s * 0.86, Y0, z0], [cx + s * 1.0, 0.45, z0], [cx + s * 0.9, 0.82 - j * 0.1, z0 + 0.02], top], 0.05, 0.012, 20);
			if (j) { B.add(C.ink2, new THREE.CylinderGeometry(0.003, 0.003, 0.16, 3), T(top[0], top[1] - 0.08, top[2])); sack(B, top[0], top[1] - 0.26, top[2], 1.3, seed + j + (s > 0 ? 3 : 5)); }
		}
		skullPile(B, cx + 0.6, Y0, fz + 0.3, 1.25, seed + 7);
		B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.1, 0.24), T(cx + R * 0.62, y + H * 0.5, cz + R * 0.8, 0, 0.7, 0));
	}
	void r; B.into(g); return g;
}

// ====================================================================
// 祭祀线 1 级（样张）：先祖石碑 → 骨门碑
// 一块符文盘当地；正中一根歪着的黑方尖碑，碑上一只红眼、三道红符，碑尖一块红水晶；
// 两根大长牙从盘两边拱上来，在碑顶上方托着一只卷角的羊头骨（眼窝里红光）；盘边一圈粗蜡烛；碑前血碗；背后两面邪教旗、红水晶；牙根头骨堆。
// ====================================================================
export function darkMonument({ civ = 0x3a6fc8, seed = 311 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	B.add({ col: NIGHT_DK, detail: true }, jitter(new THREE.CylinderGeometry(0.7, 0.74, 0.03, 22), 0.012, seed), T(0, 0.012, 0));
	B.add(shade(NIGHT, 1.15), new THREE.TorusGeometry(0.7, 0.022, 4, 22), T(0, 0.028, 0, Math.PI / 2, 0, 0));
	runeRing(B, 0, 0.031, 0, 0.6);
	// 碑（整体歪一点）
	const L = local(B, T(-0.02, Y0 + 0.02, -0.06, 0.03, 0, 0.07));
	L.add(C.ink2, flat(new THREE.CylinderGeometry(0.075, 0.17, 0.95, 4)), T(0, 0.475, 0, 0, Math.PI / 4, 0));
	L.add(NIGHT, flat(new THREE.CylinderGeometry(0.2, 0.23, 0.07, 4)), T(0, 0.035, 0, 0, Math.PI / 4, 0));
	eyeSigil(L, g, 0, 0.62, 0.082, 0, 1.25, false);
	for (let i = 0; i < 3; i++) L.add(emi(C.red_glow), new THREE.BoxGeometry(0.07 - i * 0.012, 0.012, 0.006), T((i - 1) * 0.012, 0.42 - i * 0.07, 0.092 + i * 0.006, 0, 0, (i - 1) * 0.5));
	L.add(emi(C.red_glow), flat(new THREE.OctahedronGeometry(1, 0)), T(0, 1.03, 0, 0, 0.5, 0, 0.06, 0.12, 0.06));
	const he = halo(C.red_glow, 0.5, 'eye'); he.position.set(-0.05, 0.66, 0.04); g.add(he);
	const pl = plight(C.red_glow, 0.9, 2.2); pl.position.set(0, 0.5, 0.35); g.add(pl);
	// 长牙拱 + 羊头骨
	for (const s of [-1, 1]) horn(B, C.bone, [[s * 0.56, Y0, -0.08], [s * 0.7, 0.5, -0.08], [s * 0.5, 1.02, -0.08], [s * 0.14, 1.27, -0.08]], 0.09, 0.035, 26);
	ramSkull(B, g, 0, 1.36, -0.06, 1.25);
	// 一圈蜡烛
	for (let i = 0; i < 8; i++) { const a = i / 8 * 6.2832 + Math.PI / 8, h = 0.1 + r() * 0.2; candle(B, g, Math.cos(a) * 0.54, 0.027, Math.sin(a) * 0.54, h, 0.034 + r() * 0.012, i % 3 ? BLOOD : C.cream, i % 2 === 0); }
	// 血碗
	B.add(C.stone_dk, new THREE.CylinderGeometry(0.085, 0.05, 0.06, 10), T(0, 0.057, 0.3));
	B.add(emi(C.red_glow), new THREE.CircleGeometry(0.07, 12), T(0, 0.089, 0.3, -Math.PI / 2, 0, 0));
	// 头骨堆、旗、水晶、蘑菇
	skullPile(B, -0.74, Y0, 0.12, 1.3, seed + 2); skullPile(B, 0.76, Y0, 0.1, 1.15, seed + 3);
	cultBanner(B, -0.42, Y0, -0.5, 0.95, 1.8, 0.25); cultBanner(B, 0.44, Y0, -0.5, 0.82, 1.7, -0.25);
	crystal(B, g, -0.15, Y0, -0.62, 0.3, C.red_glow, 0.1, 0.25); crystal(B, g, 0.08, Y0, -0.66, 0.42, C.red_glow, -0.05, -0.12); crystal(B, g, 0.24, Y0, -0.6, 0.22, C.red_glow, 0.1, -0.4);
	mushroom(B, 0.82, Y0, -0.2, 1.3, BLOOD, -0.2); mushroom(B, -0.84, Y0, -0.18, 1.0, VIOLET, 0.2);
	void civ; B.into(g); return g;
}

// ====================================================================
// 锻造线 3 级（样张）：蒸汽锻炉 → 吞铁炉
// 一座矮胖的黑铁炉子就是一张脸：大嘴里烧着火、上下两排骨牙、两只斜着的火眼、铁眉；红舌头伸出来当出料槽，上面躺着烧红的铁锭；
// 头上一对歪烟囱像角，角口冒火冒烟；铜管像肠子一样从炉身绕到旁边的小锅炉（锅炉也有脸）；脚下熔岩缝石板；半埋的大齿轮，轴心一只眼。
// ====================================================================
export function darkForge({ tier = 3, civ = 0x3a6fc8, seed = 321 } = {}) {
	const g = new THREE.Group(), B = new Batch(), t2 = tier >= 2, t3 = tier >= 3, cx = t3 ? -0.08 : 0, cz = -0.12, rb = t3 ? 0.6 : t2 ? 0.53 : 0.45, rt = rb * 0.78, bh = t3 ? 0.66 : t2 ? 0.6 : 0.52;
	const BODY = t3 ? NIGHT_DK : t2 ? 0x3a2c4a : 0x574a66, CAP = t2 ? BLOOD_DK : NIGHT, CAP2 = t2 ? BLOOD : shade(NIGHT, 1.25);
	const rAt = yy => rb - (rb - rt) * (yy - Y0) / bh, zAt = (x, yy) => cz + Math.sqrt(Math.max(0.01, rAt(yy) ** 2 - x * x));
	slabFloor(B, cx + 0.05, cz + 0.2, rb * 1.4, seed, [0x2a2030, 0x35283c, 0x241a2a], 0xc23a12, true);
	// 炉身：下大上小的铁桶 + 圆顶（深红鳞片帽）
	B.add(BODY, jitter(new THREE.CylinderGeometry(rt, rb, bh, 14), t3 ? 0.012 : 0.03, seed), T(cx, Y0 + bh / 2, cz));
	hoops(B, cx, Y0 + 0.02, cz, rb - 0.02, 0.12, 1, IRON_LT, 0.018);
	B.add(IRON_LT, new THREE.TorusGeometry(rt + 0.012, 0.022, 5, 20), T(cx, Y0 + bh, cz, Math.PI / 2, 0, 0));
	if (t3) for (let i = 0; i < 14; i++) { const a = i / 14 * 6.2832; B.add(RIVET, new THREE.SphereGeometry(0.016, 5, 4), T(cx + Math.cos(a) * (rt + 0.03), Y0 + bh, cz + Math.sin(a) * (rt + 0.03))); }
	B.add(CAP, new THREE.SphereGeometry(rt * 0.98, 14, 8, 0, 6.2832, 0, Math.PI / 2), T(cx, Y0 + bh, cz, 0, 0, 0, 1, 0.62, 1));
	for (let k = 0; k < 3; k++) { const n = 12 - k * 3, rr = rt * (0.92 - k * 0.27), yy = Y0 + bh + 0.05 + k * 0.085; for (let i = 0; i < n; i++) { const a = (i + k * 0.5) / n * 6.2832; B.add(i % 2 ? CAP2 : shade(CAP2, 0.82), new THREE.SphereGeometry(0.075, 6, 4), T(cx + Math.cos(a) * rr, yy, cz + Math.sin(a) * rr, 0, -a, 0, 0.5, 0.35, 1)); } }
	// 嘴：黑洞、火、铁唇、上下骨牙
	const my = Y0 + 0.27, mr = rb * 0.42, ms = 0.74, fz = zAt(0, my) - 0.02;
	B.add(C.ink, new THREE.CylinderGeometry(mr, mr, 0.12, 18), T(cx, my, fz, Math.PI / 2, 0, 0, 1, 1, ms));
	B.add(emi(C.ember), new THREE.CircleGeometry(mr * 0.9, 18), T(cx, my, fz + 0.062, 0, 0, 0, 1, ms, 1));
	B.add(emi(GLOW_Y), new THREE.CircleGeometry(mr * 0.55, 14), T(cx, my - 0.03, fz + 0.064, 0, 0, 0, 1, ms * 0.8, 1));
	B.add(IRON_LT, new THREE.TorusGeometry(mr, 0.028, 6, 22), T(cx, my, fz + 0.06, 0, 0, 0, 1, ms, 1));
	for (let i = -3; i <= 3; i++) {
		const x = i * mr * 0.264, e = ms * Math.sqrt(mr * mr - x * x), big = i % 2 === 0 ? 1.25 : 0.9;
		B.add(C.bone, new THREE.ConeGeometry(0.03, 0.09 * big, 5), T(cx + x, my + e - 0.045 * big, fz + 0.085, Math.PI, 0, 0));
		if (Math.abs(i) > 0) B.add(C.bone, new THREE.ConeGeometry(0.026, 0.07 * big, 5), T(cx + x, my - e + 0.035 * big, fz + 0.085));
	}
	const pl = plight(C.ember, 1.1, 2.6); pl.position.set(cx, my, fz + 0.3); g.add(pl);
	const hm = halo(C.ember, 0.9, 'lamp'); hm.position.set(cx, my, fz + 0.1); g.add(hm);
	// 舌头（出料槽）+ 烧红的铁锭
	const tl = 0.46, ta = Math.atan2(my - 0.16 - Y0, 0.4);
	B.add(BLOOD, new THREE.BoxGeometry(0.2, 0.03, tl), T(cx, (my - 0.14 + Y0 + 0.03) / 2, fz + 0.24, ta, 0, 0));
	B.add(BLOOD, new THREE.CylinderGeometry(0.1, 0.1, 0.03, 12), T(cx, Y0 + 0.02, fz + 0.45));
	B.add(BLOOD_DK, new THREE.BoxGeometry(0.012, 0.034, tl), T(cx, (my - 0.14 + Y0 + 0.03) / 2 + 0.003, fz + 0.24, ta, 0, 0));
	for (const d of [0.12, 0.3]) B.add(emi(GLOW_O), new THREE.BoxGeometry(0.1, 0.035, 0.06), T(cx + (d > 0.2 ? 0.02 : -0.02), my - 0.1 - d * Math.tan(ta) + 0.02, fz + 0.03 + d, ta, 0.3, 0));
	// 眼：斜的火眼 + 铁眉
	const ey = Y0 + bh * 0.85;
	for (const s of [-1, 1]) {
		const x = s * rb * 0.33, z = zAt(x, ey), ry = Math.asin(x / rAt(ey));
		B.add({ ...emi(GLOW_Y), ds: true }, new THREE.CircleGeometry(0.075, 12), T(cx + x, ey, z + 0.012, 0, ry, -s * 0.4, 1, 0.5, 1));
		B.add(flatUd(C.ink), new THREE.CircleGeometry(0.022, 8), T(cx + x - s * 0.01, ey - 0.004, z + 0.02, 0, ry, 0, 0.6, 1.3, 1));
		B.add(IRON_LT, new THREE.BoxGeometry(0.2, 0.04, 0.05), T(cx + x, ey + 0.058, z + 0.012, 0, ry, -s * 0.4));
		const hl = halo(GLOW_Y, 0.3, 'eye'); hl.position.set(cx + x, ey, z + 0.04); g.add(hl);
	}
	// 角烟囱：歪着往外弯，口上一圈铁、冒火冒烟
	const top = Y0 + bh + 0.12;
	for (const s of t3 ? [-1, 1] : t2 ? [1] : []) {
		const k = (s > 0 ? 1 : 0.8) * (t3 ? 1 : 0.8), e = [cx + s * 0.58 * k, top + 0.82 * k, cz - 0.05];
		horn(B, IRON, [[cx + s * 0.26, top - 0.05, cz - 0.05], [cx + s * 0.5 * k, top + 0.18 * k, cz - 0.05], [cx + s * 0.64 * k, top + 0.5 * k, cz - 0.05], e], 0.12 * k, 0.07 * k, 20);
		B.add(IRON_LT, new THREE.TorusGeometry(0.085 * k, 0.02 * k, 5, 14), T(e[0], e[1], e[2], Math.PI / 2, 0, s * 0.2));
		B.add(emi(C.ember), new THREE.SphereGeometry(0.06 * k, 8, 6), T(e[0], e[1], e[2]));
		const hl = halo(C.ember, 0.4 * k, 'beacon'); hl.position.set(e[0], e[1] + 0.04, e[2]); g.add(hl);
		puffs(B, e[0] - s * 0.03, e[1] + 0.04, e[2], s > 0 ? 4 : 3, seed + (s > 0 ? 1 : 5), 0x6a5a78, 1.2 * k);
	}
	if (t3) {
	// 小锅炉（也有脸）+ 铜肠子
	const bx = 0.74, bz = 0.2, br = 0.2;
	B.add(COPPER, new THREE.SphereGeometry(br, 12, 9), T(bx, Y0 + 0.27, bz, 0, 0, 0, 1, 1.25, 1));
	for (const dy of [0.13, 0.41]) B.add(COPPER_DK, new THREE.TorusGeometry(br * 0.93, 0.016, 4, 16), T(bx, Y0 + dy, bz, Math.PI / 2, 0, 0));
	for (const s of [-1, 1]) { B.add(IRON, new THREE.CylinderGeometry(0.02, 0.03, 0.08, 5), T(bx + s * 0.1, Y0 + 0.03, bz + 0.06)); B.add(emi(GLOW_Y), new THREE.SphereGeometry(0.024, 6, 5), T(bx + s * 0.07 - 0.03, Y0 + 0.34, bz + br * 0.93)); }
	B.add(emi(GLOW_O), new THREE.BoxGeometry(0.13, 0.022, 0.01), T(bx - 0.03, Y0 + 0.23, bz + br * 0.99, 0, -0.15, 0.08));
	for (let i = -2; i <= 2; i++) B.add(COPPER_DK, new THREE.BoxGeometry(0.008, 0.034, 0.012), T(bx - 0.03 + i * 0.026, Y0 + 0.23, bz + br * 1.0, 0, -0.15, 0));
	B.add(COPPER_DK, new THREE.CylinderGeometry(0.03, 0.03, 0.1, 8), T(bx, Y0 + 0.56, bz));
	B.add(emi(0xd8f0ff), new THREE.SphereGeometry(0.03, 6, 5), T(bx, Y0 + 0.63, bz));
	puffs(B, bx, Y0 + 0.64, bz, 2, seed + 9, 0xe8e0f0, 0.8);
	horn(B, COPPER, [[bx - 0.1, Y0 + 0.44, bz - 0.06], [0.52, Y0 + 0.6, 0.1], [0.4, Y0 + 0.36, 0.3], [0.3, Y0 + 0.5, 0.36], [0.26, Y0 + 0.3, 0.32], [cx + 0.42, Y0 + 0.2, cz + 0.36]], 0.035, 0.035, 34);
	horn(B, COPPER_DK, [[bx - 0.05, Y0 + 0.14, bz - 0.14], [0.62, Y0 + 0.1, -0.1], [0.5, Y0 + 0.22, -0.3], [cx + 0.5, Y0 + 0.3, cz - 0.2]], 0.045, 0.045, 24);
	// 半埋的大齿轮，轴心一只眼
	const gx = -0.78, gz = 0.34, gr = 0.2;
	const GL = local(B, T(gx, Y0 + 0.07, gz, 0, 0.5, 0.2));
	GL.add(IRON_LT, new THREE.TorusGeometry(gr, 0.04, 5, 18), T(0, 0, 0));
	for (let i = 0; i < 10; i++) { const a = i / 10 * 6.2832; GL.add(IRON_LT, new THREE.BoxGeometry(0.06, 0.07, 0.05), T(Math.cos(a) * (gr + 0.05), Math.sin(a) * (gr + 0.05), 0, 0, 0, a + Math.PI / 2)); }
	for (let i = 0; i < 4; i++) GL.add(IRON, new THREE.BoxGeometry(gr * 2, 0.03, 0.025), T(0, 0, 0, 0, 0, i * Math.PI / 4));
	eyeSigil(GL, g, 0, 0, 0.02, 0, 1.3, false);
	}
	if (!t3) {
		// 1 级：头顶一截石烟囱；2 级：一只角烟囱 + 一只皮风箱
		const qx = cx - rt * 0.45;
		B.add(shade(BODY, 0.8), jitter(new THREE.CylinderGeometry(0.07, 0.1, 0.3, 7), 0.015, seed + 2), T(qx, top + 0.1, cz - 0.05, 0, 0, 0.12));
		B.add(emi(C.ember), new THREE.SphereGeometry(0.05, 6, 5), T(qx - 0.02, top + 0.25, cz - 0.05));
		puffs(B, qx - 0.02, top + 0.27, cz - 0.05, 2, seed + 3, 0x6a5a78, 0.9);
		if (t2) {
			const wx = cx + rb + 0.12, wz = cz + 0.3;
			B.add(DARKWOOD, new THREE.BoxGeometry(0.2, 0.03, 0.3), T(wx, Y0 + 0.05, wz, 0, 0.5, 0)); B.add(DARKWOOD, new THREE.BoxGeometry(0.2, 0.03, 0.3), T(wx, Y0 + 0.21, wz, 0.35, 0.5, 0));
			B.add(0x8a4b3c, new THREE.BoxGeometry(0.17, 0.13, 0.24), T(wx, Y0 + 0.12, wz, 0.17, 0.5, 0));
			B.add(C.bone, new THREE.ConeGeometry(0.03, 0.14, 6), T(wx - 0.14, Y0 + 0.1, wz - 0.07, 0, 0, Math.PI / 2 + 0.5));
		}
	}
	// 铁砧（骨头墩子上）、锤、蜡烛、头骨、文明色布
	const ax = 0.3, az = fz + 0.42;
	B.add(C.bone, new THREE.CylinderGeometry(0.07, 0.085, 0.1, 8), T(ax, Y0 + 0.05, az));
	B.add(IRON, new THREE.BoxGeometry(0.2, 0.05, 0.09), T(ax, Y0 + 0.125, az)); B.add(IRON, new THREE.ConeGeometry(0.035, 0.1, 6), T(ax + 0.14, Y0 + 0.125, az, 0, 0, -Math.PI / 2));
	B.add(DARKWOOD, new THREE.CylinderGeometry(0.009, 0.009, 0.2, 5), T(ax - 0.03, Y0 + 0.2, az + 0.01, 0, 0, 0.9)); B.add(IRON_LT, new THREE.BoxGeometry(0.05, 0.05, 0.08), T(ax + 0.045, Y0 + 0.26, az + 0.01, 0, 0, 0.9));
	candle(B, g, -0.48, Y0, fz + 0.3, 0.12, 0.03); candle(B, g, -0.56, Y0, fz + 0.22, 0.07, 0.025, BLOOD, false);
	if (t2) skullPile(B, -0.38, Y0, fz + 0.42, 1.1, seed + 4); else skull(B, -0.38, Y0 + 0.03, fz + 0.4, 0.4, 1.3);
	B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.11, 0.26), T(cx + rb * 0.6, Y0 + 0.42, zAt(rb * 0.6, Y0 + 0.42) + 0.012, 0, 0.75, 0));
	B.into(g); return g;
}

// ====================================================================
// 祭祀线 2、3 级：头骨殿 → 三眼大圣堂
// 2 级：整座殿就是一只巨大的卷角羊头骨——颅是大厅、长吻是门廊，吻下的门里透红光，眼窝是亮着的圆窗；
//       符文盘当地，两排粗蜡烛引到门口，1 级的小方尖碑留在门前；邪教旗、头骨堆、红水晶。
// 3 级：头骨更大，额头长出第三只眼，头顶一圈骨刺冠；两侧各两根肋骨当飞扶壁；背后升起一座歪尖塔，塔尖青绿水晶；角下吊灯。
// ====================================================================
export function darkShrine({ tier = 2, civ = 0x3a6fc8, seed = 331 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), t3 = tier >= 3, k = t3 ? 3.1 : 2.6, sy = 0.2 * k, sz = -0.24;
	B.add({ col: NIGHT_DK, detail: true }, jitter(new THREE.CylinderGeometry(0.86, 0.9, 0.03, 24), 0.012, seed), T(0, 0.012, 0.06));
	B.add(shade(NIGHT, 1.15), new THREE.TorusGeometry(0.86, 0.022, 4, 24), T(0, 0.028, 0.06, Math.PI / 2, 0, 0));
	const dz = sz + 0.19 * k + 0.03;
	runeRing(B, 0, 0.031, dz + 0.28, 0.24);
	if (t3) {
		// 背后的歪尖塔
		const bx = 0.06, bz = sz - 0.15 * k;
		B.add(NIGHT, new THREE.CylinderGeometry(0.17, 0.22, 1.25, 8), T(bx, 0.63, bz, 0, 0, -0.03));
		B.add(BLOOD_DK, new THREE.TorusGeometry(0.19, 0.03, 5, 14), T(bx + 0.03, 1.22, bz, Math.PI / 2, 0, 0));
		horn(B, NIGHT_DK, [[bx + 0.03, 1.2, bz], [bx + 0.05, 1.5, bz], [bx + 0.14, 1.78, bz + 0.02], [bx + 0.28, 1.9, bz + 0.04]], 0.24, 0.02, 20);
		crystal(B, g, bx + 0.3, 1.86, bz + 0.04, 0.2, 0x40e8c8, 0, -0.5);
		for (const yy of [0.75, 1.0]) B.add(emi(0x40e8c8), new THREE.BoxGeometry(0.05, 0.14, 0.01), T(bx, yy, bz + 0.2));
		// 肋骨飞扶壁
		for (const s of [-1, 1]) for (const j of [0, 1]) { const z0 = sz - 0.2 + j * 0.3; horn(B, C.bone, [[s * 0.82, Y0, z0], [s * 0.9, 0.5, z0], [s * 0.72, 0.9, z0], [s * 0.42, 1.02, z0]], 0.05, 0.02, 20); }
	}
	ramSkull(B, g, 0, sy, sz, k);
	for (const s of [-1, 1]) { const hl = halo(C.red_glow, 0.5, 'eye'); hl.position.set(s * 0.068 * k, sy + 0.045 * k, sz + 0.17 * k); g.add(hl); }
	// 吻下的门
	B.add(C.ink, new THREE.BoxGeometry(0.3, 0.3, 0.05), T(0, 0.15, dz - 0.04));
	B.add(emi(C.red_glow), new THREE.BoxGeometry(0.17, 0.2, 0.01), T(0, 0.11, dz - 0.012));
	B.add(emi(C.red_glow), new THREE.CircleGeometry(0.085, 12, 0, Math.PI), T(0, 0.21, dz - 0.007));
	for (const s of [-1, 1]) B.add(C.bone, new THREE.ConeGeometry(0.03, 0.34, 6), T(s * 0.13, 0.17, dz, 0, 0, s * 0.08));
	const pl = plight(C.red_glow, 1.0, 2.4); pl.position.set(0, 0.3, dz + 0.25); g.add(pl);
	if (t3) {
		const L = local(B, T(0, sy + 0.155 * k, sz + 0.115 * k, -0.75, 0, 0));
		eyeSigil(L, g, 0, 0, 0.012, 0, 2.6, false);
		const he = halo(C.red_glow, 0.7, 'eye'); he.position.set(0, sy + 0.16 * k, sz + 0.13 * k); g.add(he);
		for (let i = -2; i <= 2; i++) { const a = i * 0.42; B.add(C.bone, new THREE.ConeGeometry(0.035, 0.2 - Math.abs(i) * 0.03, 6), T(Math.sin(a) * 0.15 * k, sy + 0.05 * k + Math.cos(a) * 0.15 * k * 0.9 + 0.06, sz - 0.03 * k, -0.2, 0, -a)); }
		for (const s of [-1, 1]) { const lx = s * 0.26 * k, ly = sy - 0.02 * k, lz = sz + 0.03 * k; B.add(C.ink2, new THREE.CylinderGeometry(0.004, 0.004, 0.12, 3), T(lx, ly + 0.08, lz)); lamp(B, g, lx, ly, lz, C.red_glow, 1.5, false); }
	}
	// 两排蜡烛引到门口
	for (let i = 0; i < 3; i++) for (const s of [-1, 1]) candle(B, g, s * (0.24 + i * 0.05), 0.027, dz + 0.08 + i * 0.16, 0.2 - i * 0.05 + r() * 0.04, 0.034, (i + (s > 0 ? 1 : 0)) % 2 ? BLOOD : C.cream, i === 1);
	// 1 级的小方尖碑留在门前
	const O = local(B, T(-0.56, Y0 + 0.02, 0.5, 0, 0.3, 0.07));
	O.add(C.ink2, flat(new THREE.CylinderGeometry(0.035, 0.08, 0.44, 4)), T(0, 0.22, 0, 0, Math.PI / 4, 0));
	eyeSigil(O, g, 0, 0.28, 0.04, 0, 0.7, false);
	O.add(emi(C.red_glow), flat(new THREE.OctahedronGeometry(1, 0)), T(0, 0.48, 0, 0, 0.5, 0, 0.03, 0.06, 0.03));
	skullPile(B, 0.6, Y0, 0.5, 1.25, seed + 2); if (t3) skullPile(B, -0.74, Y0, 0.24, 1.1, seed + 3);
	cultBanner(B, -0.66, Y0, -0.3, 0.9, 1.8, 0.3); cultBanner(B, 0.68, Y0, -0.3, 0.9, 1.8, -0.3);
	crystal(B, g, 0.78, Y0, 0.16, 0.26, C.red_glow, 0.1, -0.3); crystal(B, g, 0.86, Y0, 0.04, 0.18, C.red_glow, 0, 0.3);
	mushroom(B, -0.84, Y0, 0.02, 1.3, VIOLET, 0.2);
	void civ; B.into(g); return g;
}

// ---------- 排表（预览页读） ----------
export const ROWS3 = [
	{ zh: '粮仓线', sub: '黑暗奇幻 · 全线', items: [
		{ id: 'DarkGranary1', zh: '南瓜仓', sub: '粮仓线 1 级', make: civ => darkGranary({ tier: 1, civ }) },
		{ id: 'DarkGranary2', zh: '大南瓜仓', sub: '粮仓线 2 级', make: civ => darkGranary({ tier: 2, civ }) },
	] },
	{ zh: '祭祀线', sub: '黑暗奇幻 · 全线', items: [
		{ id: 'DarkMonument', zh: '骨门碑', sub: '祭祀线 1 级（先祖石碑）', make: civ => darkMonument({ civ }) },
		{ id: 'DarkShrine', zh: '头骨殿', sub: '祭祀线 2 级（祈祷殿）', make: civ => darkShrine({ tier: 2, civ }) },
		{ id: 'DarkTemple', zh: '三眼大圣堂', sub: '祭祀线 3 级（大圣堂）', make: civ => darkShrine({ tier: 3, civ }) },
	] },
	{ zh: '锻造线', sub: '黑暗奇幻 · 全线', items: [
		{ id: 'DarkSmithy', zh: '石嘴炉', sub: '锻造线 1 级（铁匠铺）', make: civ => darkForge({ tier: 1, civ }) },
		{ id: 'DarkForgeworks', zh: '独角炉', sub: '锻造线 2 级（大锻造坊）', make: civ => darkForge({ tier: 2, civ }) },
		{ id: 'DarkForge', zh: '吞铁炉', sub: '锻造线 3 级（蒸汽锻炉）', make: civ => darkForge({ tier: 3, civ }) },
	] },
];
