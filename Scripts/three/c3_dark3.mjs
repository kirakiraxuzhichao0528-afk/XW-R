// C3-9 黑暗奇幻 · 楼以外的东西（规矩见 c3_dark.mjs 文件头）：改良 11 件、六位神的地形底座、火山（平时 / 活跃）、亚当的囚笼、外神残骸 6 处、外神落地的征兆。
// 怪物不在这里（用户 2026-11-12：除了怪物其他的都做）。原点在格子顶面中心（水上件以水面为 0），+Z 朝镜头，米为单位。只给预览页用。
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight } from './style/kit.mjs';
import { shade, local, eyeSigil, cultBanner, skull, runeRing } from './style/build.mjs';
import { IRON, IRON_LT, DARKWOOD, lamp, puffs, tentacle, flat } from './c3_parts.mjs';
import { seat } from './c3_homelook.mjs';
import { fitBuilding } from './c3_dark_scale.mjs';
import { NIGHT, NIGHT_DK, BLOOD, BLOOD_DK, PINE, VIOLET, GLOW_O, GLOW_Y, emi, Y0, candle, crystal, mushroom, skullPile, horn, ramSkull, pumpkin, sack, sheaf, darkGranary, darkLibrary } from './c3_dark.mjs';

const PI = Math.PI, STONE_V = 0x4a3c5c, STONE_V2 = 0x5a4a6e, SOIL = 0x3a2630, SEA_G = 0x6affc0, HIDE = 0x9a6a4a;
const Cyl = (a, b, h, n = 10) => new THREE.CylinderGeometry(a, b, h, n), Box = (w, h, d) => new THREE.BoxGeometry(w, h, d);
const Sph = (r, a = 10, b = 7) => new THREE.SphereGeometry(r, a, b), Cone = (r, h, n = 6) => new THREE.ConeGeometry(r, h, n), Tor = (r, t, n = 16, arc = 6.2832) => new THREE.TorusGeometry(r, t, 5, n, arc);
const Ico = (r, d = 0) => new THREE.IcosahedronGeometry(r, d), Octa = r => flat(new THREE.OctahedronGeometry(r, 0));
const cloth = col => ({ col, ds: true, snow: false }), det = col => ({ col, detail: true });
const rock = (B, x, y, z, s, col, seed, sy = 0.7) => B.add(col, jitter(Ico(s, 0), s * 0.3, seed), T(x, y + s * sy * 0.5, z, 0, seed, 0, 1, sy, 1));
function hat(B, x, y, z, r, h, col, band = BLOOD, lean = 1) {
	B.add(col, jitter(Cone(r, r * 0.5, 12), r * 0.04, 7), T(x, y + r * 0.2, z, 0, 0, 0.05 * lean));
	const tip = [x + lean * h * 0.5, y + h * 0.92, z + 0.03];
	horn(B, col, [[x, y + r * 0.1, z], [x + lean * 0.02, y + h * 0.4, z], [x + lean * h * 0.14, y + h * 0.75, z], [x + lean * h * 0.34, y + h, z + 0.02], tip], r * 0.58, 0.015, 22);
	if (band) B.add(band, Tor(r * 0.53, r * 0.07), T(x + lean * 0.01, y + r * 0.36, z, PI / 2, 0, 0));
	return tip;
}
function fire(B, g, x, y, z, k = 1, col = C.ember) {
	B.add(IRON, Cyl(0.012 * k, 0.03 * k, 0.2 * k, 5), T(x, y + 0.1 * k, z)); B.add(IRON, Cyl(0.07 * k, 0.035 * k, 0.06 * k, 8), T(x, y + 0.23 * k, z));
	B.add(emi(col), Sph(0.05 * k, 7, 5), T(x, y + 0.27 * k, z)); B.add(emi(GLOW_Y), Cone(0.03 * k, 0.09 * k, 5), T(x, y + 0.33 * k, z));
	const hb = halo(col, 0.4 * k, 'candle'); hb.position.set(x, y + 0.3 * k, z); g.add(hb);
}
function flag(B, x, y, z, h, col, k = 1) {
	B.add(DARKWOOD, Cyl(0.008, 0.01, h, 5), T(x, y + h / 2, z)); B.add(C.bone, Sph(0.014, 6, 5), T(x, y + h + 0.01, z));
	B.add(cloth(col), new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(0.14 * k, 0), v2(0.14 * k, -0.3 * k), v2(0.07 * k, -0.24 * k), v2(0, -0.3 * k)])), T(x - 0.07 * k, y + h, z + 0.012));
}
const glow = (g, col, s, x, y, z, kind = 'eye') => { const h = halo(col, s, kind); h.position.set(x, y, z); g.add(h); };
const light = (g, col, x, y, z, k = 0.8) => { const l = plight(col, k, 2.4); l.position.set(x, y, z); g.add(l); };
const start = () => ({ g: new THREE.Group(), B: new Batch() });

// ====================================================================
// 改良
// ====================================================================
// 农田：五道黑土垄，垄上金麦与南瓜，戴歪帽的头骨稻草人，骨头篱桩
export function dFarm({ civ = 0x3a6fc8, seed = 501 } = {}) {
	const { g, B } = start();
	for (let i = 0; i < 5; i++) {
		const x = (i - 2) * 0.3, len = 1.5 - Math.abs(i - 2) * 0.3;
		B.add(det(i % 2 ? SOIL : shade(SOIL, 1.2)), jitter(Box(0.2, 0.05, len), 0.015, seed + i), T(x, Y0 + 0.02, 0));
		for (let k = 0; k < 6; k++) { const z = -len / 2 + 0.12 + k * (len - 0.24) / 5; if ((i + k) % 4 === 0) pumpkin(B, x, Y0 + 0.03, z, 0.06, 0.08, 7); else { B.add(C.thatch, Cyl(0.008, 0.012, 0.1, 4), T(x, Y0 + 0.09, z)); B.add(0xe6b844, Cone(0.028, 0.07, 5), T(x, Y0 + 0.16, z, PI, 0, 0)); } }
	}
	const sx = 0.16, sz = 0.1;
	B.add(DARKWOOD, Cyl(0.012, 0.014, 0.6, 5), T(sx, Y0 + 0.3, sz)); B.add(DARKWOOD, Cyl(0.009, 0.009, 0.36, 4), T(sx, Y0 + 0.42, sz, 0, 0, PI / 2));
	B.add(cloth(civ), new THREE.ShapeGeometry(new THREE.Shape([v2(-0.12, 0), v2(0.12, 0), v2(0.09, -0.24), v2(0.03, -0.18), v2(-0.04, -0.25), v2(-0.09, -0.2)])), T(sx, Y0 + 0.43, sz + 0.01));
	skull(B, sx, Y0 + 0.6, sz, 0, 1.6); hat(B, sx, Y0 + 0.63, sz, 0.11, 0.24, NIGHT, BLOOD, 1);
	for (const [x, z] of [[-0.72, 0.3], [0.72, 0.3], [-0.72, -0.3], [0.72, -0.3]]) B.add(C.bone, Cyl(0.014, 0.02, 0.2, 5), T(x, Y0 + 0.1, z, 0, 0, x * 0.2));
	sheaf(B, -0.5, Y0, 0.62, 1.2); sheaf(B, -0.4, Y0, 0.7, 1.0); candle(B, g, 0.46, Y0, 0.66, 0.08, 0.024);
	B.into(g); return g;
}
// 渔场（水上）：头骨船头的小黑船、青绿鱼灯、骨浮标、一圈浮子的网、鱼骨
export function dFishing({ civ = 0x3a6fc8, seed = 511 } = {}) {
	const { g, B } = start();
	const L = local(B, T(-0.1, 0, 0.05, 0, 0.5, 0));
	L.add(DARKWOOD, new THREE.SphereGeometry(1, 10, 7, 0, 6.2832, PI / 2, PI / 2), T(0, 0.09, 0, 0, 0, 0, 0.16, 0.14, 0.42)); L.add(C.wood_lt, Cyl(1, 1, 0.015, 12), T(0, 0.09, 0, 0, 0, 0, 0.15, 1, 0.4));
	skull(L, 0, 0.17, 0.4, 0, 2.0); L.add(DARKWOOD, Cyl(0.01, 0.012, 0.34, 5), T(0, 0.26, -0.1)); L.add(cloth(civ), new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(0.16, -0.04), v2(0, -0.08)])), T(0, 0.43, -0.1));
	lamp(B, g, -0.1, 0.36, 0.2, SEA_G, 1.4, true);
	for (let i = 0; i < 9; i++) { const a = i / 9 * 6.2832; B.add(i % 3 ? C.cream : BLOOD, Sph(0.03, 6, 5), T(0.45 + Math.cos(a) * 0.26, 0.012, -0.3 + Math.sin(a) * 0.26)); }
	B.add({ col: 0x9ac8c0, ds: true, snow: false }, new THREE.RingGeometry(0.05, 0.25, 9, 3), T(0.45, 0.006, -0.3, -PI / 2, 0, 0));
	for (const [x, z, k] of [[-0.6, -0.4, 1], [0.55, 0.45, 0.8], [-0.5, 0.55, 0.7]]) { B.add(C.bone, Cyl(0.02 * k, 0.035 * k, 0.26 * k, 6), T(x, 0.1 * k, z, 0.1, 0, 0.12)); B.add(emi(SEA_G), Sph(0.03 * k, 6, 5), T(x - 0.03 * k, 0.25 * k, z + 0.02)); glow(g, SEA_G, 0.3 * k, x, 0.25 * k, z); }
	const F = local(B, T(0.3, 0.02, 0.3, 0, 0.8, 0)); F.add(C.bone, Cyl(0.006, 0.006, 0.3, 4), T(0, 0, 0, PI / 2, 0, 0)); for (let i = 0; i < 6; i++) F.add(C.bone, Box(0.1 - i * 0.012, 0.006, 0.008), T(0, 0, -0.1 + i * 0.04)); F.add(C.bone, Sph(0.03, 6, 5), T(0, 0.005, 0.17));
	B.into(g); return g;
}
// 矿场：一座石丘张着嘴当矿口（石牙、长牙门框、洞里紫红光），矿车里发光的矿、短轨、水晶簇
export function dMine({ civ = 0x3a6fc8, seed = 521, quarry = false } = {}) {
	const { g, B } = start();
	if (quarry) {
		// 石场：三层切出来的石台，骨吊杆吊着一块方石，大石上刻一只眼
		for (let i = 0; i < 3; i++) B.add(det(i % 2 ? STONE_V2 : 0x7a7088), jitter(Cyl(0.8 - i * 0.2, 0.84 - i * 0.2, 0.16, 6), 0.02, seed + i), T(-0.05, Y0 + 0.08 + i * 0.16, -0.1, 0, i * 0.3, 0));
		for (const [x, y, z, s] of [[0.5, 0, 0.5, 0.13], [0.66, 0, 0.3, 0.1], [-0.6, 0, 0.5, 0.11], [0.2, 0.32, 0.3, 0.09]]) B.add(0x8a8098, Box(s * 2, s * 1.4, s * 1.6), T(x, Y0 + y + s * 0.7, z, 0, x * 2, 0));
		eyeSigil(B, g, 0.5, Y0 + 0.1, 0.61, 0, 0.9);
		const e = [0.2, 1.0, 0.1]; horn(B, C.bone, [[-0.3, Y0 + 0.48, -0.2], [-0.2, 0.85, -0.1], e], 0.04, 0.016, 14);
		B.add(C.ink2, Cyl(0.004, 0.004, 0.3, 4), T(e[0], e[1] - 0.15, e[2])); B.add(0x8a8098, Box(0.16, 0.12, 0.14), T(e[0], e[1] - 0.36, e[2], 0, 0.4, 0));
		skull(B, -0.4, Y0 + 0.03, 0.62, 0.3, 1.3); flag(B, -0.66, Y0, -0.3, 0.7, civ);
		B.into(g); return g;
	}
	B.add(STONE_V, jitter(new THREE.SphereGeometry(1, 12, 8, 0, 6.2832, 0, PI / 2), 0.07, seed), T(0, Y0 - 0.02, -0.2, 0, 0, 0, 0.7, 0.62, 0.6));
	for (let i = 0; i < 5; i++) rock(B, Math.sin(i * 1.9) * 0.55, Y0, -0.3 + Math.cos(i * 2.3) * 0.4, 0.14, i % 2 ? STONE_V2 : STONE_V, seed + i);
	const fz = 0.34;
	B.add(C.ink, Cyl(0.2, 0.2, 0.2, 14), T(0, Y0 + 0.14, fz - 0.06, PI / 2, 0, 0, 1, 1, 1.15)); B.add(emi(0xc040a0), new THREE.CircleGeometry(0.17, 14), T(0, Y0 + 0.13, fz + 0.045, 0, 0, 0, 1, 1.1, 1)); B.add(emi(0xff80d0), new THREE.CircleGeometry(0.08, 10), T(0, Y0 + 0.09, fz + 0.047));
	for (let i = -2; i <= 2; i++) { const x = i * 0.07; B.add(0x8a8098, Cone(0.03, i % 2 ? 0.08 : 0.12, 5), T(x, Y0 + 0.13 + Math.sqrt(0.03 - x * x) * 1.1 - (i % 2 ? 0.03 : 0.05), fz + 0.06, PI, 0, 0)); }
	for (const s of [-1, 1]) horn(B, C.bone, [[s * 0.3, Y0, fz + 0.04], [s * 0.36, 0.3, fz + 0.04], [s * 0.2, 0.5, fz + 0.02], [s * 0.04, 0.55, fz]], 0.045, 0.012, 16);
	for (const s of [-1, 1]) { B.add(emi(0xff80d0), Sph(0.035, 7, 5), T(s * 0.2, Y0 + 0.44, 0.2)); B.add(C.ink, Sph(0.016, 5, 4), T(s * 0.2, Y0 + 0.45, 0.232)); }
	light(g, 0xc040a0, 0, 0.2, fz + 0.3); glow(g, 0xc040a0, 0.7, 0, 0.14, fz + 0.08, 'lamp');
	for (const s of [-1, 1]) B.add(IRON, Box(0.015, 0.012, 0.5), T(s * 0.06, Y0 + 0.01, fz + 0.3)); for (let i = 0; i < 5; i++) B.add(DARKWOOD, Box(0.2, 0.012, 0.03), T(0, Y0 + 0.006, fz + 0.1 + i * 0.1));
	B.add(DARKWOOD, Box(0.18, 0.1, 0.22), T(0, Y0 + 0.09, fz + 0.4)); for (let i = 0; i < 4; i++) B.add(emi(i % 2 ? 0xff80d0 : VIOLET), Octa(0.04), T(Math.sin(i * 2) * 0.04, Y0 + 0.16, fz + 0.4 + Math.cos(i * 2) * 0.05, i, i, 0));
	crystal(B, g, -0.56, Y0, 0.4, 0.26, 0xc040a0, 0, 0.2); crystal(B, g, 0.6, Y0, 0.3, 0.2, 0xc040a0, 0.1, -0.3);
	B.add(DARKWOOD, Cyl(0.009, 0.009, 0.24, 5), T(0.4, Y0 + 0.1, 0.56, 0, 0, 1.1)); B.add(IRON_LT, Box(0.05, 0.14, 0.02), T(0.5, Y0 + 0.16, 0.56, 0, 0, -0.4)); flag(B, -0.66, Y0, -0.3, 0.7, civ);
	B.into(g); return g;
}
// 牧猎场：一圈骨栏，三只黑毛卷角的羊（脸是头骨），食槽，歪帽草棚
function sheep(B, x, z, ry, k = 1) {
	const L = local(B, T(x, Y0, z, 0, ry, 0));
	L.add(0x2a2030, jitter(Sph(0.1 * k, 8, 6), 0.02 * k, 3), T(0, 0.13 * k, 0, 0, 0, 0, 1, 0.85, 1.25));
	for (const sx of [-1, 1]) for (const sz of [-1, 1]) L.add(C.ink, Cyl(0.012 * k, 0.012 * k, 0.08 * k, 4), T(sx * 0.05 * k, 0.04 * k, sz * 0.07 * k));
	L.add(C.bone, Sph(0.05 * k, 8, 6), T(0, 0.17 * k, 0.13 * k, 0, 0, 0, 1, 0.9, 1.2));
	for (const s of [-1, 1]) { L.add(emi(C.red_glow), Sph(0.01 * k, 5, 4), T(s * 0.022 * k, 0.18 * k, 0.175 * k)); L.add(shade(C.bone, 0.75), Tor(0.03 * k, 0.012 * k, 8, 4.5), T(s * 0.05 * k, 0.19 * k, 0.1 * k, 0, PI / 2, 0)); }
}
export function dPasture({ civ = 0x3a6fc8, seed = 531, camp = false } = {}) {
	const { g, B } = start();
	if (camp) {
		// 猎营：兽皮尖帐（血画的眼）、晾皮架、鹿角头骨图腾、篝火
		B.add(HIDE, jitter(Cone(0.42, 0.7, 7), 0.02, seed), T(-0.15, Y0 + 0.35, -0.15)); for (let i = 0; i < 4; i++) B.add(DARKWOOD, Cyl(0.008, 0.008, 0.24, 4), T(-0.15 + Math.sin(i * 1.6) * 0.03, Y0 + 0.76, -0.15 + Math.cos(i * 1.6) * 0.03, Math.cos(i * 1.6) * 0.3, 0, Math.sin(i * 1.6) * 0.3));
		B.add(cloth(C.ink), new THREE.ShapeGeometry(new THREE.Shape([v2(-0.09, 0), v2(0.09, 0), v2(0, 0.3)])), T(-0.15, Y0, 0.235, -0.5, 0, 0)); eyeSigil(B, g, -0.15, Y0 + 0.4, 0.07, 0, 1.0, false);
		for (const s of [-1, 1]) B.add(DARKWOOD, Cyl(0.012, 0.014, 0.4, 5), T(0.5 + s * 0.18, Y0 + 0.2, 0.2)); B.add(DARKWOOD, Cyl(0.009, 0.009, 0.44, 4), T(0.5, Y0 + 0.38, 0.2, 0, 0, PI / 2));
		for (let i = 0; i < 3; i++) B.add(cloth(i % 2 ? 0x6a4a3a : HIDE), new THREE.ShapeGeometry(new THREE.Shape([v2(-0.05, 0), v2(0.05, 0), v2(0.06, -0.14), v2(0.02, -0.2), v2(-0.03, -0.17), v2(-0.06, -0.12)])), T(0.36 + i * 0.14, Y0 + 0.37, 0.205));
		B.add(DARKWOOD, Cyl(0.016, 0.02, 0.5, 5), T(-0.62, Y0 + 0.25, 0.3)); ramSkull(B, g, -0.62, Y0 + 0.56, 0.3, 0.6);
		for (let i = 0; i < 6; i++) rock(B, Math.cos(i) * 0.1 + 0.1, Y0, 0.5 + Math.sin(i) * 0.1, 0.035, STONE_V2, seed + i); B.add(emi(C.ember), Cone(0.05, 0.14, 5), T(0.1, Y0 + 0.08, 0.5)); B.add(emi(GLOW_Y), Cone(0.025, 0.08, 5), T(0.1, Y0 + 0.06, 0.5)); glow(g, C.ember, 0.6, 0.1, Y0 + 0.1, 0.5, 'candle'); light(g, C.ember, 0.1, 0.3, 0.6);
		flag(B, 0.66, Y0, -0.3, 0.7, civ); skullPile(B, -0.3, Y0, 0.56, 1.0, seed + 2);
		B.into(g); return g;
	}
	for (let i = 0; i < 14; i++) { const a = i / 14 * 6.2832, x = Math.cos(a) * 0.72, z = Math.sin(a) * 0.66; if (Math.abs(a - PI / 2) < 0.25) continue; B.add(C.bone, Cyl(0.016, 0.022, 0.24, 5), T(x, Y0 + 0.12, z, 0, 0, Math.cos(a) * 0.12)); const a2 = (i + 1) / 14 * 6.2832; if (Math.abs(a2 - PI / 2) >= 0.25) B.add(shade(C.bone, 0.85), Cyl(0.008, 0.008, 0.32, 4), T((x + Math.cos(a2) * 0.72) / 2, Y0 + 0.16, (z + Math.sin(a2) * 0.66) / 2, PI / 2, -a - PI / 14, 0)); }
	sheep(B, 0.2, 0.2, 0.6, 1.3); sheep(B, -0.3, 0.1, -0.9, 1.1); sheep(B, 0.05, -0.2, 2.4, 1.0);
	B.add(DARKWOOD, Box(0.3, 0.06, 0.1), T(-0.3, Y0 + 0.05, 0.42)); B.add(C.thatch, Box(0.26, 0.03, 0.07), T(-0.3, Y0 + 0.085, 0.42));
	B.add(STONE_V, jitter(Cyl(0.16, 0.19, 0.2, 8), 0.012, seed), T(0.36, Y0 + 0.1, -0.36)); hat(B, 0.36, Y0 + 0.18, -0.36, 0.26, 0.42, C.thatch_dk, BLOOD, -1);
	flag(B, -0.5, Y0, -0.42, 0.7, civ); mushroom(B, 0.5, Y0, 0.36, 1.1, BLOOD, -0.2);
	B.into(g); return g;
}
// 果园：两排歪树，结着发红光的果，有的树干上长眼；果篮、梯子
export function dPlantation({ civ = 0x3a6fc8, seed = 541 } = {}) {
	const { g, B } = start(), r = rng(seed);
	for (let i = 0; i < 6; i++) {
		const x = (i % 3 - 1) * 0.48 + (i > 2 ? 0.12 : -0.12), z = i > 2 ? 0.28 : -0.3, k = 0.85 + r() * 0.3, lean = (r() - 0.5) * 0.3;
		horn(B, 0x3a2630, [[x, Y0, z], [x + lean * 0.3, Y0 + 0.2 * k, z], [x + lean, Y0 + 0.42 * k, z]], 0.045 * k, 0.025 * k, 10);
		B.add(i % 2 ? PINE : shade(PINE, 0.8), jitter(Ico(0.2 * k, 1), 0.05 * k, seed + i), T(x + lean, Y0 + 0.52 * k, z, 0, 0, 0, 1, 0.75, 1));
		for (let j = 0; j < 4; j++) { const a = j * 1.7 + i; B.add(emi(C.red_glow), Sph(0.028 * k, 6, 5), T(x + lean + Math.cos(a) * 0.15 * k, Y0 + (0.46 + (j % 2) * 0.1) * k, z + Math.sin(a) * 0.15 * k)); }
		if (i % 3 === 1) { B.add(emi(GLOW_Y), Sph(0.018, 6, 5), T(x + lean * 0.4, Y0 + 0.24 * k, z + 0.04)); B.add(C.ink, Sph(0.008, 4, 3), T(x + lean * 0.4, Y0 + 0.243 * k, z + 0.056)); }
		if (i === 4) glow(g, C.red_glow, 0.5, x, Y0 + 0.5, z, 'lamp');
	}
	for (const [x, z] of [[0.3, 0.6], [-0.42, 0.56]]) { B.add(C.thatch_dk, Cyl(0.07, 0.055, 0.07, 9), T(x, Y0 + 0.035, z)); for (let j = 0; j < 4; j++) B.add(emi(C.red_glow), Sph(0.024, 6, 5), T(x + Math.sin(j * 2) * 0.03, Y0 + 0.08, z + Math.cos(j * 2) * 0.03)); }
	for (const s of [-1, 1]) B.add(DARKWOOD, Cyl(0.008, 0.008, 0.5, 4), T(0.66 + s * 0.05, Y0 + 0.24, 0.1, 0.2, 0, 0)); for (let i = 0; i < 4; i++) B.add(DARKWOOD, Box(0.1, 0.01, 0.01), T(0.66, Y0 + 0.1 + i * 0.1, 0.07 + i * 0.02));
	flag(B, -0.7, Y0, -0.1, 0.7, civ);
	B.into(g); return g;
}
// 林场：一面比人高的带齿大圆锯立在架上（齿是骨牙、锯心一只眼），树桩、原木堆、歪帽小棚、劈在桩上的斧
export function dLumber({ civ = 0x3a6fc8, seed = 551 } = {}) {
	const { g, B } = start();
	const S = local(B, T(-0.05, Y0 + 0.48, -0.1, 0, 0.35, 0));
	S.add(IRON_LT, Cyl(0.36, 0.36, 0.02, 20), T(0, 0, 0, PI / 2, 0, 0)); for (let i = 0; i < 16; i++) { const a = i / 16 * 6.2832; S.add(C.bone, Cone(0.035, 0.1, 4), T(Math.cos(a) * 0.39, Math.sin(a) * 0.39, 0, 0, 0, a - PI / 2 + 0.5)); }
	S.add(BLOOD_DK, Cyl(0.1, 0.1, 0.03, 12), T(0, 0, 0, PI / 2, 0, 0)); eyeSigil(S, g, 0, 0, 0.02, 0, 1.2);
	for (const s of [-1, 1]) { S.add(DARKWOOD, Box(0.05, 0.56, 0.05), T(s * 0.02, -0.24, s * 0.06 - 0.0)); }
	B.add(DARKWOOD, Box(0.7, 0.06, 0.3), T(-0.05, Y0 + 0.2, -0.1, 0, 0.35, 0)); for (const sx of [-1, 1]) B.add(DARKWOOD, Box(0.06, 0.2, 0.26), T(-0.05 + sx * 0.28, Y0 + 0.1, -0.1 - sx * 0.1, 0, 0.35, 0));
	B.add(C.wood_lt, Cyl(0.06, 0.06, 0.6, 8), T(0.1, Y0 + 0.27, 0.0, PI / 2, 0.35 + PI / 2, 0));
	for (const [x, z, k] of [[0.56, 0.36, 1], [-0.62, 0.3, 0.8], [0.6, -0.36, 0.9]]) { B.add(0x5a3e34, Cyl(0.08 * k, 0.1 * k, 0.1 * k, 8), T(x, Y0 + 0.05 * k, z)); B.add(C.wood_lt, Cyl(0.075 * k, 0.075 * k, 0.01, 8), T(x, Y0 + 0.1 * k, z)); }
	B.add(DARKWOOD, Cyl(0.009, 0.009, 0.26, 5), T(0.6, Y0 + 0.2, 0.36, 0, 0, 0.5)); B.add(IRON_LT, Box(0.09, 0.07, 0.015), T(0.56, Y0 + 0.14, 0.36, 0, 0, 0.5));
	for (let i = 0; i < 6; i++) { const row = i < 3 ? 0 : i < 5 ? 1 : 2, c = i < 3 ? i - 1 : i < 5 ? i - 3.5 : 0; B.add(i % 2 ? 0x5a3e34 : C.wood, Cyl(0.055, 0.055, 0.5, 7), T(-0.5 + c * 0.11, Y0 + 0.055 + row * 0.095, 0.56, 0, 0, PI / 2)); B.add(C.wood_lt, Cyl(0.045, 0.045, 0.005, 7), T(-0.5 + c * 0.11 + 0.251, Y0 + 0.055 + row * 0.095, 0.56, 0, 0, PI / 2)); }
	B.add(STONE_V, jitter(Cyl(0.14, 0.17, 0.2, 8), 0.012, seed), T(-0.56, Y0 + 0.1, -0.4)); hat(B, -0.56, Y0 + 0.18, -0.4, 0.24, 0.4, PINE, BLOOD, 1);
	flag(B, 0.3, Y0, -0.6, 0.7, civ); skull(B, 0.3, Y0 + 0.03, 0.6, -0.3, 1.2);
	B.into(g); return g;
}
// 哨塔：四根歪木撑起的望台，歪帽、火盆、文明色旗；塔脚一圈骨刺栅、两根插头骨的桩
export function dOutpost({ civ = 0x3a6fc8, seed = 561 } = {}) {
	const { g, B } = start();
	for (let i = 0; i < 14; i++) { const a = i / 14 * 6.2832; if (Math.abs(a - PI / 2) < 0.3) continue; B.add(i % 2 ? C.bone : shade(C.bone, 0.85), Cone(0.04, i % 2 ? 0.22 : 0.3, 5), T(Math.cos(a) * 0.6, Y0 + (i % 2 ? 0.11 : 0.15), Math.sin(a) * 0.56, Math.sin(a) * 0.25, 0, -Math.cos(a) * 0.25)); }
	for (const sx of [-1, 1]) for (const sz of [-1, 1]) horn(B, DARKWOOD, [[sx * 0.26, Y0, sz * 0.24 - 0.05], [sx * 0.2, 0.45, sz * 0.18 - 0.05], [sx * 0.17, 0.9, sz * 0.15 - 0.05]], 0.03, 0.022, 8);
	for (const yy of [0.35, 0.65]) for (const s of [-1, 1]) B.add(DARKWOOD, Box(0.44, 0.02, 0.02), T(0, Y0 + yy, s * 0.19 - 0.05, 0, 0, s * 0.3 * (yy > 0.5 ? -1 : 1)));
	B.add(DARKWOOD, Box(0.52, 0.04, 0.48), T(0, Y0 + 0.9, -0.05)); for (const sx of [-1, 1]) for (const sz of [-1, 1]) B.add(C.bone, Cyl(0.012, 0.014, 0.18, 4), T(sx * 0.24, Y0 + 1.0, sz * 0.22 - 0.05));
	for (const s of [-1, 1]) B.add(DARKWOOD, Box(0.5, 0.02, 0.02), T(0, Y0 + 1.08, s * 0.22 - 0.05));
	const tip = hat(B, 0, Y0 + 1.16, -0.05, 0.36, 0.55, NIGHT, BLOOD, 1); B.add(C.ink2, Cyl(0.004, 0.004, 0.1, 4), T(tip[0], tip[1] - 0.05, tip[2])); lamp(B, g, tip[0], tip[1] - 0.13, tip[2], GLOW_O, 1.3, false);
	fire(B, g, 0.12, Y0 + 0.92, 0.08, 0.7); light(g, C.ember, 0.1, 1.2, 0.3);
	flag(B, -0.2, Y0 + 0.92, -0.2, 0.7, civ);
	for (const s of [-1, 1]) { B.add(DARKWOOD, Cyl(0.012, 0.016, 0.44, 5), T(s * 0.26, Y0 + 0.22, 0.62, 0, 0, s * 0.1)); skull(B, s * 0.28, Y0 + 0.47, 0.62, 0, 1.5); }
	for (let i = 0; i < 6; i++) B.add(DARKWOOD, Box(0.16, 0.012, 0.02), T(0.3, Y0 + 0.1 + i * 0.14, 0.2 - i * 0.02, 0.15, 0, 0));
	B.into(g); return g;
}
// 堤坝：一道弯的黑石长堤横过格子，石缝里插骨桩，堤上头骨风灯、沙袋
export function dLevee({ civ = 0x3a6fc8, seed = 571 } = {}) {
	const { g, B } = start(), r = rng(seed);
	for (let i = 0; i < 11; i++) { const f = i / 10 - 0.5, x = f * 1.6, z = -0.1 + Math.cos(f * 3) * 0.16 - 0.1, s = 0.16 + r() * 0.05; rock(B, x, Y0, z, s, i % 2 ? STONE_V : STONE_V2, seed + i, 1.0); rock(B, x + 0.04, Y0, z + 0.16, s * 0.75, i % 2 ? 0x3a3048 : STONE_V, seed + 20 + i, 0.8); if (i % 2) B.add(C.bone, Cone(0.025, 0.24, 5), T(x, Y0 + 0.3, z - 0.02, 0, 0, (r() - 0.5) * 0.4)); }
	for (const [dx, dy] of [[-0.06, 0], [0.04, 0], [-0.01, 0.07]]) sack(B, 0.3 + dx, Y0 + 0.24 + dy, -0.02, 1.2, seed + Math.round(dx * 50));
	B.add(DARKWOOD, Cyl(0.012, 0.016, 0.4, 5), T(-0.2, Y0 + 0.4, -0.06)); skull(B, -0.2, Y0 + 0.64, -0.06, 0, 1.8); B.add(emi(SEA_G), Sph(0.02, 5, 4), T(-0.2, Y0 + 0.645, -0.01)); glow(g, SEA_G, 0.4, -0.2, Y0 + 0.64, 0);
	flag(B, 0.6, Y0 + 0.2, -0.16, 0.5, civ);
	B.into(g); return g;
}
// 水渠：石槽穿过格心，中间一座水闸是一张嘴（上下两排骨牙、铁框、闸顶一只眼），水是青的
export function dCanal({ civ = 0x3a6fc8, seed = 581 } = {}) {
	const { g, B } = start();
	B.add({ col: 0x2f8088, snow: false, detail: true }, Box(0.22, 0.01, 1.7), T(0, Y0 + 0.03, 0));
	for (const s of [-1, 1]) for (let i = 0; i < 9; i++) B.add(det(i % 2 ? STONE_V : STONE_V2), jitter(Box(0.12, 0.09, 0.19), 0.012, seed + i + (s > 0 ? 30 : 0)), T(s * 0.17, Y0 + 0.045, -0.76 + i * 0.19));
	for (const s of [-1, 1]) B.add(IRON, Box(0.05, 0.5, 0.06), T(s * 0.2, Y0 + 0.25, 0.1)); B.add(IRON, Box(0.5, 0.06, 0.07), T(0, Y0 + 0.5, 0.1));
	B.add(IRON_LT, Box(0.34, 0.14, 0.03), T(0, Y0 + 0.36, 0.1)); for (let i = -2; i <= 2; i++) { B.add(C.bone, Cone(0.022, 0.08, 4), T(i * 0.06, Y0 + 0.25, 0.1, PI, 0, 0)); B.add(C.bone, Cone(0.02, 0.06, 4), T(i * 0.06 + 0.03, Y0 + 0.1, 0.1)); }
	eyeSigil(B, g, 0, Y0 + 0.5, 0.14, 0, 0.9); B.add(IRON_LT, Tor(0.06, 0.012, 10), T(0.27, Y0 + 0.5, 0.1, 0, PI / 2, 0));
	flag(B, -0.4, Y0, 0.3, 0.6, civ); mushroom(B, 0.4, Y0, -0.3, 1.1, BLOOD, -0.2); candle(B, g, 0.36, Y0, 0.3, 0.08, 0.024);
	B.into(g); return g;
}

// ====================================================================
// 六位神的地形底座：顶替那一格的地面，楼原样摆在上面（不缩放）。top = 台面高度
// ====================================================================
const hexDeck = (B, y, r, h, col, seed = 1, jit = 0) => B.add(col, jit ? jitter(Cyl(r, r, h, 6), jit, seed) : Cyl(r, r, h, 6), T(0, y + h / 2, 0));
// 达贡 · 浅水高脚台：鱼骨和浮木搭的台子，骨桩打在水里，台角鱼头骨灯，一条触须从水里卷上台沿，背后一道大鱼脊骨
export const D_STILT_TOP = 0.3;
export function dStilt({ seed = 601 } = {}) {
	const { g, B } = start();
	hexDeck(B, D_STILT_TOP - 0.05, 0.9, 0.05, 0x3a2a34); for (let i = -4; i <= 4; i++) B.add(i % 2 ? 0x4a3640 : 0x33242e, Box(0.17, 0.012, 1.75 - Math.abs(i) * 0.2), T(i * 0.18, D_STILT_TOP - 0.004, 0));
	for (let i = 0; i < 12; i++) { const a = i / 12 * 6.2832, rr = i % 2 ? 0.8 : 0.5; B.add(i % 3 ? C.bone : shade(C.bone, 0.8), Cyl(0.035, 0.05, 0.6, 6), T(Math.cos(a) * rr, -0.02, Math.sin(a) * rr, 0, 0, Math.cos(a) * 0.08)); B.add(0x2a3a3a, Tor(0.05, 0.016, 8), T(Math.cos(a) * rr, 0.02, Math.sin(a) * rr, PI / 2, 0, 0)); }
	for (let i = 0; i < 6; i++) { const a = i / 6 * 6.2832 + PI / 6, x = Math.cos(a) * 0.84, z = Math.sin(a) * 0.84; if (i % 3 === 1) continue; B.add(C.bone, Cyl(0.02, 0.028, 0.34, 5), T(x, D_STILT_TOP + 0.17, z)); skull(B, x, D_STILT_TOP + 0.38, z, PI / 2 - a + PI, 1.6); B.add(emi(SEA_G), Sph(0.022, 5, 4), T(x * 0.97, D_STILT_TOP + 0.385, z * 0.97)); glow(g, SEA_G, 0.35, x, D_STILT_TOP + 0.38, z); }
	for (let i = 0; i < 8; i++) { const a = i * 0.8 + 0.3; B.add(cloth(i % 2 ? PINE : 0x2f6a5a), new THREE.PlaneGeometry(0.07, 0.22 + (i % 3) * 0.06), T(Math.cos(a) * 0.9, D_STILT_TOP - 0.16, Math.sin(a) * 0.9, 0, PI / 2 - a, 0)); }
	tentacle(B, 0x2f6a5a, [[0.95, -0.1, 0.5], [1.0, 0.2, 0.46], [0.9, 0.5, 0.4], [0.74, 0.56, 0.36], [0.68, 0.44, 0.34]], 0.07, 0.012, 26);
	for (let j = 0; j < 5; j++) { const x = -0.6 + j * 0.3, hg = 0.7 - Math.abs(j - 2) * 0.1; horn(B, C.bone, [[x, D_STILT_TOP, -0.8], [x, D_STILT_TOP + hg * 0.6, -0.9], [x, D_STILT_TOP + hg, -0.72]], 0.03, 0.01, 10); }
	horn(B, C.bone, [[-0.7, D_STILT_TOP + 0.02, -0.8], [0, D_STILT_TOP + 0.06, -0.84], [0.7, D_STILT_TOP + 0.02, -0.8]], 0.04, 0.035, 10);
	light(g, SEA_G, 0, 0.6, 0.7, 0.6);
	B.into(g); g.scale.set(1.14, 1, 1.14); return g;
}
// 克苏鲁 · 海中巨石：三层歪着的墨绿黑石，石缝里透绿光，正面石壁上一只大眼，四条触须从海里卷上来，背后两根倒着的刻纹石碑
export const D_MONO_TOP = 0.36;
export function dMonolith({ seed = 611 } = {}) {
	const { g, B } = start(), SLAB = 0x1c3434;
	B.add(SLAB, jitter(Cyl(0.98, 1.05, 0.3, 7), 0.05, seed), T(0.03, -0.1, 0, 0.04, 0.2, -0.03)); B.add(shade(SLAB, 1.25), jitter(Cyl(0.92, 0.97, 0.16, 6), 0.04, seed + 1), T(-0.02, 0.1, 0.02, -0.03, 0.5, 0.03));
	hexDeck(B, D_MONO_TOP - 0.14, 0.88, 0.14, shade(SLAB, 1.5), seed + 2, 0.015);
	for (let i = 0; i < 3; i++) { const a = i * 2.094 + 0.5; B.add(emi(SEA_G), Box(0.86, 0.006, 0.02), T(Math.cos(a) * 0.43, D_MONO_TOP + 0.002, Math.sin(a) * 0.43, 0, -a, 0)); }
	for (let i = 0; i < 7; i++) { const a = i * 0.9; B.add(emi(SEA_G), Box(0.012, 0.2, 0.012), T(Math.cos(a) * 0.95, 0.06, Math.sin(a) * 0.95, 0, 0, 0.3)); }
	B.add(C.ink, Sph(0.17, 12, 8), T(0, 0.08, 0.86, 0, 0, 0, 1.3, 0.8, 0.5)); B.add(emi(C.eye_white), Sph(0.14, 12, 8), T(0, 0.08, 0.9, 0, 0, 0, 1.3, 0.7, 0.4)); B.add(emi(SEA_G), Sph(0.07, 10, 7), T(0, 0.08, 0.95, 0, 0, 0, 1, 1, 0.5)); B.add(C.ink, Sph(0.03, 6, 5), T(0, 0.08, 0.98, 0, 0, 0, 0.5, 1.5, 0.5));
	glow(g, SEA_G, 0.8, 0, 0.1, 1.0);
	for (const [a, hg, lean] of [[0.4, 0.9, 1], [2.3, 1.1, -1], [3.6, 0.8, 1], [5.2, 1.0, -1]]) { const x = Math.cos(a) * 1.0, z = Math.sin(a) * 1.0; tentacle(B, 0x2a5a4c, [[x * 1.05, -0.2, z * 1.05], [x * 1.1, hg * 0.4, z * 1.1], [x * 0.98, hg * 0.8, z * 0.98], [x * 0.84, hg, z * 0.84 + lean * 0.06], [x * 0.78, hg * 0.86, z * 0.78 + lean * 0.1]], 0.08, 0.012, 28); }
	for (const s of [-1, 1]) { const L = local(B, T(s * 0.5, D_MONO_TOP, -0.82, -0.25, 0, s * 0.3)); L.add(SLAB, flat(Cyl(0.06, 0.12, 0.9, 4)), T(0, 0.45, 0, 0, PI / 4, 0)); for (let k = 0; k < 3; k++) L.add(emi(SEA_G), Box(0.06, 0.012, 0.006), T(0, 0.3 + k * 0.14, 0.075 - k * 0.012, 0, 0, k * 0.5)); }
	light(g, SEA_G, 0, 0.6, 0.8, 0.6);
	B.into(g); g.scale.set(1.14, 1, 1.14); return g;
}
// 伊塔库亚 · 冰上殿基：一整块透蓝光的冰台，台角冰刺往外歪，冰里冻着肋骨，骨杆上破风幡，背后一根鹿角头骨图腾
export const D_ICE_TOP = 0.24;
export function dIce({ seed = 621 } = {}) {
	const { g, B } = start(), ICE = 0xa8d8f0, ICE_DK = 0x6aa8d0, GL = 0x80d8ff;
	B.add(ICE_DK, jitter(Cyl(0.95, 1.02, D_ICE_TOP - 0.04, 6), 0.03, seed), T(0, (D_ICE_TOP - 0.04) / 2, 0)); hexDeck(B, D_ICE_TOP - 0.04, 0.9, 0.04, ICE);
	for (let i = 0; i < 5; i++) { const a = i * 1.3 + 0.4; B.add(emi(GL), Box(0.5 + (i % 2) * 0.3, 0.004, 0.014), T(Math.cos(a) * 0.3, D_ICE_TOP + 0.002, Math.sin(a) * 0.3, 0, a * 1.7, 0)); }
	for (let i = 0; i < 6; i++) { const a = i / 6 * 6.2832 + PI / 6, x = Math.cos(a) * 0.9, z = Math.sin(a) * 0.9, hh = 0.5 + (i % 3) * 0.2; if (i === 1) continue; B.add(i % 2 ? ICE : 0xd8f0ff, flat(Cone(0.1, hh, 5)), T(x, D_ICE_TOP * 0.5 + hh / 2, z, Math.sin(a) * 0.3, 0, -Math.cos(a) * 0.3)); B.add(ICE_DK, flat(Cone(0.06, hh * 0.5, 4)), T(x * 0.92 + 0.08, D_ICE_TOP * 0.5 + hh / 4, z * 0.92, Math.sin(a) * 0.5, 0, -Math.cos(a) * 0.5)); }
	for (let j = 0; j < 4; j++) horn(B, C.bone, [[-0.5 + j * 0.1, D_ICE_TOP, 0.62], [-0.5 + j * 0.1, D_ICE_TOP + 0.2, 0.7], [-0.5 + j * 0.1, D_ICE_TOP + 0.28, 0.6]], 0.016, 0.006, 8);
	for (const [x, z, hh] of [[0.72, -0.4, 0.9], [-0.76, -0.3, 0.8], [0.6, 0.5, 0.6]]) { B.add(C.bone, Cyl(0.012, 0.016, hh, 5), T(x, D_ICE_TOP + hh / 2, z)); B.add(cloth(0xd8e8f0), new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(0.3, -0.03), v2(0.2, -0.07), v2(0.32, -0.12), v2(0.14, -0.13), v2(0, -0.16)])), T(x, D_ICE_TOP + hh, z)); B.add(cloth(0x5a7ab0), new THREE.PlaneGeometry(0.03, 0.2), T(x - 0.02, D_ICE_TOP + hh - 0.14, z + 0.01, 0, 0, 0.3)); }
	B.add(DARKWOOD, Cyl(0.02, 0.03, 0.9, 6), T(0, D_ICE_TOP + 0.45, -0.82)); ramSkull(B, g, 0, D_ICE_TOP + 0.98, -0.8, 0.8, false);
	for (const s of [-1, 1]) horn(B, C.bone, [[s * 0.06, D_ICE_TOP + 1.06, -0.82], [s * 0.26, D_ICE_TOP + 1.2, -0.82], [s * 0.3, D_ICE_TOP + 1.42, -0.8], [s * 0.2, D_ICE_TOP + 1.5, -0.8]], 0.022, 0.006, 12);
	glow(g, GL, 1.2, 0, D_ICE_TOP, 0.4, 'lamp'); light(g, GL, 0, 0.5, 0.8, 0.5);
	B.into(g); g.scale.set(1.14, 1, 1.14); return g;
}
// 克图格亚 · 熔岩锻炉台：一根根玄武岩六棱柱拼的台子，柱缝里是亮着的熔岩，正面往下淌两道，后排高柱像牙，台角一口常燃的火口
export const D_LAVA_TOP = 0.3;
export function dLava({ seed = 631 } = {}) {
	const { g, B } = start(), r = rng(seed), BAS = [0x2a2030, 0x35283c, 0x241a2a];
	B.add(emi(0xd8501a), Cyl(0.9, 0.9, 0.02, 6), T(0, D_LAVA_TOP - 0.035, 0)); B.add(0x1e1622, Cyl(0.96, 1.0, D_LAVA_TOP - 0.08, 6), T(0, (D_LAVA_TOP - 0.08) / 2, 0));
	const s = 0.2;
	for (let q = -4; q <= 4; q++) for (let rr = -4; rr <= 4; rr++) {
		const x = s * 1.5 * q, z = s * 0.866 * 2 * (rr + q / 2), d = Math.hypot(x, z); if (d > 0.84) continue;
		const edge = d > 0.6, back = z < -0.45, hh = edge ? (back ? 0.5 + r() * 0.5 : D_LAVA_TOP - r() * 0.02) : D_LAVA_TOP;
		B.add(BAS[(q + rr * 2 + 20) % 3], Cyl(s * 0.9, s * 0.9, hh, 6), T(x, hh / 2, z, 0, PI / 6, 0));
	}
	for (const x of [-0.3, 0.34]) { B.add(emi(GLOW_O), Box(0.07, 0.3, 0.02), T(x, 0.14, 0.86, 0.1, 0, 0)); B.add(emi(0xd8501a), Cyl(0.12, 0.12, 0.01, 8), T(x, 0.006, 0.95)); }
	B.add(0x1e1622, jitter(Cyl(0.13, 0.17, 0.26, 7), 0.02, seed), T(0.66, D_LAVA_TOP + 0.1, 0.2)); B.add(emi(C.ember), Sph(0.1, 8, 6), T(0.66, D_LAVA_TOP + 0.24, 0.2)); B.add(emi(GLOW_Y), Cone(0.06, 0.2, 6), T(0.66, D_LAVA_TOP + 0.36, 0.2));
	glow(g, C.ember, 0.8, 0.66, D_LAVA_TOP + 0.34, 0.2, 'candle'); light(g, C.ember, 0, 0.5, 0.8, 0.8);
	for (const [x, z] of [[-0.66, 0.3], [-0.5, 0.52]]) { skull(B, x, D_LAVA_TOP + 0.03, z, 0.4, 1.3); }
	B.into(g); g.scale.set(1.14, 1, 1.14); return g;
}
// 伊格 · 林中树台：三棵鳞纹大树穿过木台，一条大蛇缠在树上探头，蜕下的蛇皮搭在枝上，树冠里几双黄眼，藤梯
export const D_CANOPY_TOP = 0.34;
export function dCanopy({ seed = 641 } = {}) {
	const { g, B } = start(), BARK = 0x2e2a26, SNAKE = 0x3f7a3a;
	for (let i = 0; i < 6; i++) { const a = i / 6 * 6.2832; B.add(DARKWOOD, Cyl(0.03, 0.04, D_CANOPY_TOP, 5), T(Math.cos(a) * 0.74, D_CANOPY_TOP / 2, Math.sin(a) * 0.74)); }
	hexDeck(B, D_CANOPY_TOP - 0.05, 0.88, 0.05, 0x4a3226); for (let i = -4; i <= 4; i++) B.add(i % 2 ? 0x5a3e2e : 0x40291f, Box(0.17, 0.012, 1.7 - Math.abs(i) * 0.2), T(i * 0.18, D_CANOPY_TOP - 0.004, 0));
	const trees = [[-0.72, -0.5, 1.5], [0.76, -0.42, 1.3], [-0.2, -0.84, 1.7]];
	for (const [x, z, hh] of trees) {
		horn(B, BARK, [[x, 0, z], [x * 1.02, hh * 0.4, z * 1.02], [x * 0.96, hh * 0.8, z * 0.96], [x, hh, z]], 0.13, 0.07, 14);
		for (let k = 0; k < 6; k++) B.add(shade(BARK, 1.5), Tor(0.125 - k * 0.008, 0.012, 10), T(x * (1 + 0.01 * k), 0.12 + k * hh * 0.13, z * (1 + 0.01 * k), PI / 2, 0, 0));
		for (let k = 0; k < 3; k++) { const a = k * 2.1 + x; horn(B, BARK, [[x, 0.14, z], [x + Math.cos(a) * 0.14, 0.05, z + Math.sin(a) * 0.14], [x + Math.cos(a) * 0.3, 0, z + Math.sin(a) * 0.3]], 0.05, 0.015, 8); }
		for (let k = 0; k < 4; k++) { const a = k * 1.6 + z; B.add(k % 2 ? PINE : shade(PINE, 0.75), jitter(Ico(0.26, 1), 0.07, seed + k), T(x + Math.cos(a) * 0.2, hh + 0.05 + (k % 2) * 0.1, z + Math.sin(a) * 0.2 - 0.1, 0, 0, 0, 1, 0.7, 1)); }
		for (const s of [-1, 1]) B.add(emi(GLOW_Y), Sph(0.016, 5, 4), T(x + s * 0.04, hh - 0.02, z + 0.2));
	}
	// 大蛇缠在左边的树上
	const pts = []; for (let i = 0; i <= 16; i++) { const t = i / 16, a = t * 9 + 1; pts.push([-0.72 + Math.cos(a) * (0.17 - t * 0.03), 0.36 + t * 0.7, -0.5 + Math.sin(a) * (0.17 - t * 0.03)]); }
	pts.push([-0.5, 1.1, -0.26], [-0.4, 1.02, -0.14]);
	horn(B, SNAKE, pts, 0.05, 0.045, 40);
	B.add(SNAKE, Sph(0.07, 8, 6), T(-0.38, 1.0, -0.1, 0.3, 0, 0, 1, 0.7, 1.3)); for (const s of [-1, 1]) { B.add(emi(GLOW_Y), Sph(0.018, 6, 5), T(-0.38 + s * 0.04, 1.025, -0.05)); B.add(C.ink, Sph(0.008, 4, 3), T(-0.38 + s * 0.042, 1.027, -0.034)); }
	B.add(BLOOD, Box(0.008, 0.008, 0.1), T(-0.38, 0.98, 0.02, 0.3, 0, 0)); glow(g, GLOW_Y, 0.3, -0.38, 1.02, -0.04);
	horn(B, { col: 0xd8d0b8, snow: false }, [[0.76, 1.0, -0.36], [0.6, 0.9, -0.2], [0.56, 0.6, -0.16], [0.6, 0.42, -0.1]], 0.04, 0.02, 14);
	for (const s of [-1, 1]) B.add(PINE, Cyl(0.008, 0.008, D_CANOPY_TOP + 0.1, 4), T(0.2 + s * 0.07, D_CANOPY_TOP / 2, 0.82, 0.2, 0, 0)); for (let i = 0; i < 4; i++) B.add(DARKWOOD, Box(0.14, 0.012, 0.02), T(0.2, 0.05 + i * 0.09, 0.85 - i * 0.02));
	light(g, GLOW_Y, 0, 0.8, 0.6, 0.4);
	B.into(g); g.scale.set(1.14, 1, 1.14); return g;
}
// 哈斯塔 · 山顶高台：削平的山头，台沿垂着破黄幔，四根白面具柱，台心一圈黄印，背后一根歪细石塔挂黄幡
export const D_SPIRE_TOP = 0.5;
export function dSpire({ seed = 651 } = {}) {
	const { g, B } = start(), YEL = 0xd8b020, ROCK = 0x6a6078;
	B.add(ROCK, jitter(Cyl(0.9, 1.04, D_SPIRE_TOP - 0.05, 9), 0.07, seed), T(0, (D_SPIRE_TOP - 0.05) / 2, 0)); B.add(det(shade(ROCK, 1.2)), jitter(Cyl(0.9, 0.92, 0.05, 12), 0.012, seed + 1), T(0, D_SPIRE_TOP - 0.025, 0));
	for (let i = 0; i < 6; i++) rock(B, Math.cos(i * 1.1) * 1.0, 0, Math.sin(i * 1.1) * 1.0, 0.18, shade(ROCK, 0.85), seed + i, 1.2);
	for (let i = 0; i < 12; i++) { const a = i / 12 * 6.2832 + 0.1, len = 0.2 + (i % 3) * 0.1; if (Math.abs(a - PI / 2) < 0.3) continue; B.add(cloth(i % 2 ? YEL : shade(YEL, 0.8)), new THREE.ShapeGeometry(new THREE.Shape([v2(-0.11, 0), v2(0.11, 0), v2(0.09, -len), v2(0.03, -len + 0.06), v2(-0.04, -len - 0.03), v2(-0.1, -len + 0.05)])), T(Math.cos(a) * 0.93, D_SPIRE_TOP - 0.02, Math.sin(a) * 0.93, 0.1, PI / 2 - a, 0)); }
	B.add({ ...emi(GLOW_Y), ds: true }, new THREE.RingGeometry(0.3, 0.32, 30), T(0, D_SPIRE_TOP + 0.003, 0.3, -PI / 2, 0, 0)); for (let k = 0; k < 3; k++) { const a = k * 2.094 - PI / 2; B.add(emi(GLOW_Y), Box(0.2, 0.004, 0.02), T(Math.cos(a) * 0.1, D_SPIRE_TOP + 0.003, 0.3 + Math.sin(a) * 0.1, 0, -a + 0.6, 0)); }
	for (const [x, z] of [[-0.74, 0.2], [0.74, 0.2], [-0.56, -0.56], [0.56, -0.56]]) {
		B.add(C.bone, Cyl(0.03, 0.04, 0.5, 6), T(x, D_SPIRE_TOP + 0.25, z)); const L = local(B, T(x, D_SPIRE_TOP + 0.56, z, -0.1, Math.atan2(-x, 1) * 0.5, 0));
		L.add(0xf2ece0, Cyl(1, 1, 0.03, 14), T(0, 0, 0, PI / 2, 0, 0, 0.09, 1, 0.12)); for (const s of [-1, 1]) L.add(cloth(C.ink), new THREE.CircleGeometry(0.02, 8), T(s * 0.035, 0.02, 0.017, 0, 0, 0, 1.4, 0.6, 1)); L.add(cloth(C.ink), new THREE.PlaneGeometry(0.03, 0.006), T(0, -0.05, 0.017));
		B.add(cloth(YEL), new THREE.PlaneGeometry(0.05, 0.22), T(x, D_SPIRE_TOP + 0.36, z + 0.045));
	}
	const sx = 0.05, sz = -0.84;
	horn(B, shade(ROCK, 0.8), [[sx, D_SPIRE_TOP - 0.1, sz], [sx - 0.03, D_SPIRE_TOP + 0.6, sz], [sx + 0.05, D_SPIRE_TOP + 1.1, sz], [sx + 0.16, D_SPIRE_TOP + 1.5, sz]], 0.12, 0.02, 14);
	B.add(cloth(YEL), new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(0.16, 0), v2(0.15, -0.5), v2(0.08, -0.42), v2(0.01, -0.52)])), T(sx - 0.02, D_SPIRE_TOP + 1.2, sz + 0.1)); B.add(emi(GLOW_Y), Octa(0.04), T(sx + 0.16, D_SPIRE_TOP + 1.52, sz));
	glow(g, GLOW_Y, 0.5, sx + 0.16, D_SPIRE_TOP + 1.52, sz); light(g, GLOW_Y, 0, D_SPIRE_TOP + 0.4, 0.6, 0.5);
	B.into(g); g.scale.set(1.14, 1, 1.14); return g;
}

// ====================================================================
// 火山（地形）：一座张着嘴的山，口沿一圈石牙，口里是熔岩，山腰两道眯着的火缝是眼。active = 活跃 / 喷发：眼睁开、口更亮、一柱烟、迸出的火块
// ====================================================================
export function dVolcano({ active = false, seed = 701 } = {}) {
	const { g, B } = start(), ROCK = 0x3a2c38;
	const pts = [[0.98, 0], [0.8, 0.25], [0.56, 0.62], [0.36, 0.9], [0.3, 0.96], [0.22, 0.84], [0, 0.8]].map(p => v2(p[0], p[1]));
	B.add(ROCK, jitter(flat(new THREE.LatheGeometry(pts, 11)), 0.05, seed), T(0, 0, 0));
	B.add(emi(active ? GLOW_Y : 0xd8501a), Cyl(0.24, 0.24, 0.02, 12), T(0, 0.86, 0));
	for (let i = 0; i < 9; i++) { const a = i / 9 * 6.2832; B.add(shade(ROCK, 1.4), flat(Cone(0.07, i % 2 ? 0.16 : 0.26, 4)), T(Math.cos(a) * 0.31, 0.98 + (i % 2 ? 0.02 : 0.07), Math.sin(a) * 0.31, Math.sin(a) * 0.3, a, -Math.cos(a) * 0.3)); }
	for (const [a, y0, len] of [[0.9, 0.5, 0.5], [2.0, 0.4, 0.36], [1.5, 0.3, 0.3], [4.0, 0.5, 0.4]]) { const rr = 0.98 - y0 * 0.72; B.add(emi(0xd8501a), Box(0.04, len, 0.02), T(Math.cos(a) * rr, y0, Math.sin(a) * rr, 0, PI / 2 - a, 0, 1, 1, 1)); }
	for (const s of [-1, 1]) { const L = local(B, T(s * 0.2, 0.56, 0.53, -0.6, s * 0.3, -s * 0.35)); L.add(emi(active ? GLOW_Y : C.ember), new THREE.CircleGeometry(0.08, 10), T(0, 0, 0.01, 0, 0, 0, 1.4, active ? 0.8 : 0.3, 1)); if (active) L.add(cloth(C.ink), new THREE.CircleGeometry(0.025, 8), T(0, 0, 0.014, 0, 0, 0, 0.6, 1.6, 1)); }
	glow(g, C.ember, active ? 1.6 : 0.8, 0, 0.95, 0.1, 'beacon'); light(g, C.ember, 0, 1.2, 0.5, active ? 1.4 : 0.6);
	if (active) {
		puffs(B, 0, 0.95, 0, 6, seed, 0x4a4250, 2.4);
		for (let i = 0; i < 7; i++) { const a = i * 0.9, d = 0.2 + (i % 3) * 0.18; B.add(emi(i % 2 ? GLOW_O : GLOW_Y), Octa(0.035 + (i % 2) * 0.02), T(Math.cos(a) * d, 1.2 + (i % 4) * 0.2, Math.sin(a) * d, i, i, 0)); }
		for (const a of [1.2, 1.9]) B.add(emi(GLOW_O), Box(0.07, 0.7, 0.02), T(Math.cos(a) * 0.6, 0.45, Math.sin(a) * 0.6, -0.9, PI / 2 - a, 0));
	}
	for (let i = 0; i < 5; i++) rock(B, Math.cos(i * 1.3 + 0.4) * 0.9, 0, Math.sin(i * 1.3 + 0.4) * 0.9, 0.12, shade(ROCK, 0.8), seed + i);
	B.into(g); return g;
}

// ====================================================================
// 树根下亚当的囚笼：白根编成的笼子，笼里一团蜷着的人形在发光；笼门两侧两座石座，各站一尊无脸的看护天使（石身、两片翼、头上一圈金环）；地上一圈青白符
// ====================================================================
export function dAdamCage({ seed = 711 } = {}) {
	const { g, B } = start(), ROOT = 0xe4ecf8, GL = 0xcfefff;
	B.add(det(NIGHT_DK), jitter(Cyl(0.7, 0.74, 0.04, 20), 0.012, seed), T(0, 0.02, 0)); B.add({ ...emi(GL), ds: true }, new THREE.RingGeometry(0.6, 0.62, 36), T(0, 0.043, 0, -PI / 2, 0, 0));
	for (let i = 0; i < 11; i++) { const a = i / 11 * 6.2832 + 0.2, x = Math.cos(a) * 0.46, z = Math.sin(a) * 0.46; if (Math.abs(a - PI / 2) < 0.22) continue; horn(B, ROOT, [[x * 1.15, 0.04, z * 1.15], [x * 1.1, 0.5, z * 1.1], [x * 0.7, 0.95, z * 0.7], [x * 0.1, 1.15, z * 0.1]], 0.04, 0.02, 16); }
	for (const yy of [0.35, 0.7]) B.add(ROOT, Tor(yy > 0.5 ? 0.42 : 0.5, 0.018, 22), T(0, yy, 0, PI / 2, 0, 0));
	horn(B, ROOT, [[0, 1.15, 0], [0.05, 1.5, 0], [-0.04, 1.9, 0.03]], 0.07, 0.03, 10);
	B.add(emi(GL), Sph(0.12, 10, 8), T(0, 0.22, -0.02, 0, 0, 0, 1, 1.2, 1)); B.add(emi(0xffffff), Sph(0.07, 8, 6), T(0, 0.4, 0.04)); glow(g, GL, 1.4, 0, 0.3, 0.1, 'lamp'); light(g, GL, 0, 0.5, 0.5, 1.0);
	for (const s of [-1, 1]) {
		const x = s * 0.5, z = 0.62;
		B.add(STONE_V2, flat(Cyl(0.13, 0.16, 0.2, 6)), T(x, 0.1, z)); B.add(0x8a8098, Cone(0.1, 0.5, 8), T(x, 0.45, z)); B.add(0x8a8098, Sph(0.055, 8, 6), T(x, 0.74, z));
		for (const w of [-1, 1]) B.add(cloth(0xa8a0b4), new THREE.ShapeGeometry(new THREE.Shape([v2(0, 0), v2(w * 0.26, 0.2), v2(w * 0.22, -0.02), v2(w * 0.16, -0.16), v2(w * 0.06, -0.26)])), T(x, 0.6, z - 0.04));
		B.add(emi(GLOW_Y), Tor(0.06, 0.008, 14), T(x, 0.84, z, PI / 2, 0, 0)); glow(g, GLOW_Y, 0.25, x, 0.84, z);
		B.add(0xb8b4c8, Box(0.02, 0.5, 0.012), T(x - s * 0.13, 0.44, z + 0.06));
	}
	B.into(g); return g;
}

// ====================================================================
// 外神残骸 6 处（被打死的外神坠落成的天然神迹）与落地的征兆
// ====================================================================
// 格赫罗斯：半埋的碎裂星壳，裂缝里余烬，一只已经暗了的巨眼，四周散着碎壳
export function dGhroth({ seed = 801 } = {}) {
	const { g, B } = start(), SH = 0x5a3434;
	B.add(SH, jitter(Sph(0.62, 12, 9), 0.06, seed), T(0, 0.2, -0.05)); B.add(shade(SH, 0.6), jitter(Sph(0.5, 10, 8), 0.04, seed + 1), T(0.1, 0.36, 0.05));
	for (let i = 0; i < 9; i++) { const a = i * 0.7, b = 0.3 + (i % 3) * 0.3; B.add(emi(0xd8501a), Box(0.018, 0.34, 0.018), T(Math.cos(a) * Math.cos(b) * 0.62, 0.2 + Math.sin(b) * 0.62, -0.05 + Math.sin(a) * Math.cos(b) * 0.62, a, i, b)); }
	B.add(C.ink, Sph(0.2, 12, 8), T(-0.1, 0.5, 0.46, 0, 0, 0, 1, 0.9, 0.4)); B.add(0x8a7a70, Sph(0.16, 12, 8), T(-0.1, 0.5, 0.5, 0, 0, 0, 1, 0.85, 0.35)); B.add(0x4a2a2a, Sph(0.08, 8, 6), T(-0.1, 0.5, 0.55, 0, 0, 0, 1, 1, 0.4));
	for (let i = 0; i < 7; i++) { const a = i * 0.9 + 0.3, d = 0.75 + (i % 2) * 0.12; B.add(i % 2 ? SH : shade(SH, 0.7), jitter(Octa(0.1 + (i % 3) * 0.03), 0.02, seed + i), T(Math.cos(a) * d, 0.06, Math.sin(a) * d, i, i, i)); }
	glow(g, 0xd8501a, 0.8, 0, 0.5, 0.3, 'lamp');
	B.into(g); return g;
}
// 图尔兹查：熄了的绿焰凝成的结晶——一簇火舌形的暗绿晶柱，只剩芯里一点光，脚下一圈灰
export function dTulzscha({ seed = 811 } = {}) {
	const { g, B } = start();
	B.add(det(0x5a5458), jitter(Cyl(0.74, 0.8, 0.03, 16), 0.02, seed), T(0, 0.015, 0));
	for (let i = 0; i < 9; i++) { const a = i * 0.7, d = i ? 0.16 + (i % 3) * 0.14 : 0, hh = i ? 0.6 + (i % 4) * 0.22 : 1.5; horn(B, { col: i % 2 ? 0x2f6a4a : 0x245a40, snow: false }, [[Math.cos(a) * d, 0, Math.sin(a) * d], [Math.cos(a) * d * 1.2 + 0.05, hh * 0.4, Math.sin(a) * d * 1.2], [Math.cos(a) * d * 0.9 - 0.06, hh * 0.75, Math.sin(a) * d * 0.9], [Math.cos(a) * d + 0.04, hh, Math.sin(a) * d]], 0.1 + (i ? 0 : 0.06), 0.008, 12); }
	B.add(emi(SEA_G), Octa(0.07), T(0, 0.5, 0.12, 0, 0, 0, 1, 2, 1)); glow(g, SEA_G, 0.9, 0, 0.5, 0.15, 'lamp'); light(g, SEA_G, 0, 0.6, 0.5, 0.5);
	for (let i = 0; i < 6; i++) rock(B, Math.cos(i * 1.1) * 0.6, 0.02, Math.sin(i * 1.1) * 0.6, 0.06, 0x4a4448, seed + i);
	B.into(g); return g;
}
// 撒托古亚：石化的蟾形躯体——趴着的大石蟾，闭着的鼓眼、一道宽嘴、短腿、两只蝠耳，背上长苔
export function dTsathoggua({ seed = 821 } = {}) {
	const { g, B } = start(), ST = 0x6a6470;
	B.add(ST, jitter(Sph(0.6, 12, 9), 0.04, seed), T(0, 0.3, -0.1, 0, 0, 0, 1.1, 0.7, 1)); B.add(ST, jitter(Sph(0.4, 12, 8), 0.03, seed + 1), T(0, 0.42, 0.34, 0, 0, 0, 1.15, 0.75, 0.9));
	B.add(C.ink, Tor(0.36, 0.014, 16, PI), T(0, 0.34, 0.5, PI / 2 - 0.2, 0, PI));
	for (const s of [-1, 1]) { B.add(shade(ST, 1.2), Sph(0.11, 9, 7), T(s * 0.24, 0.66, 0.42)); B.add(C.ink, Box(0.14, 0.008, 0.02), T(s * 0.24, 0.66, 0.53)); B.add(shade(ST, 0.85), flat(Cone(0.08, 0.26, 4)), T(s * 0.42, 0.74, 0.2, 0, 0, -s * 0.6)); B.add(shade(ST, 0.9), jitter(Sph(0.16, 8, 6), 0.02, seed + 3), T(s * 0.6, 0.12, 0.3, 0, 0, 0, 1, 0.7, 1.4)); B.add(shade(ST, 0.9), jitter(Sph(0.2, 8, 6), 0.02, seed + 4), T(s * 0.62, 0.14, -0.3, 0, 0, 0, 1, 0.7, 1.2)); }
	for (let i = 0; i < 7; i++) { const a = i * 0.9; B.add(i % 2 ? C.moss_dk : PINE, jitter(Sph(0.1, 6, 5), 0.02, seed + i), T(Math.cos(a) * 0.35, 0.68 - Math.abs(Math.cos(a)) * 0.1, -0.15 + Math.sin(a) * 0.3, 0, 0, 0, 1, 0.3, 1)); }
	mushroom(B, 0.7, 0, 0.6, 1.2, VIOLET, -0.2); mushroom(B, -0.72, 0, 0.5, 1.0, BLOOD, 0.2);
	B.into(g); return g;
}
// 道罗斯：悬在半空的几何碎片——一圈大小不一的暗紫棱块绕着一只断环浮着，芯里一点紫光
export function dDaoloth({ seed = 831 } = {}) {
	const { g, B } = start(), MET = 0x5a4a8a, MV = 0xb070ff;
	B.add(det(NIGHT_DK), jitter(Cyl(0.5, 0.54, 0.03, 14), 0.015, seed), T(0, 0.015, 0)); B.add({ ...emi(MV), ds: true }, new THREE.RingGeometry(0.4, 0.415, 30), T(0, 0.033, 0, -PI / 2, 0, 0));
	B.add(MET, Tor(0.4, 0.03, 20, 4.4), T(0, 0.9, 0, 1.1, 0.3, 0)); B.add(shade(MET, 0.7), Tor(0.28, 0.022, 16, 3.6), T(0, 0.9, 0, 0.4, 1.2, 0.5));
	for (let i = 0; i < 14; i++) { const a = i * 0.8, d = 0.2 + (i % 4) * 0.16, y = 0.3 + (i % 5) * 0.28, s = 0.06 + (i % 3) * 0.035, geo = i % 3 === 0 ? flat(new THREE.TetrahedronGeometry(s * 1.4, 0)) : i % 3 === 1 ? Octa(s) : Box(s * 1.4, s * 1.4, s * 1.4); B.add(i % 4 === 0 ? emi(MV) : (i % 2 ? MET : shade(MET, 0.7)), geo, T(Math.cos(a) * d, y, Math.sin(a) * d, i, i * 2, i * 0.5)); }
	B.add(emi(MV), Octa(0.09), T(0, 0.9, 0)); glow(g, MV, 1.0, 0, 0.9, 0, 'lamp'); light(g, MV, 0, 0.9, 0.5, 0.6);
	B.into(g); return g;
}
// 乌波-萨斯拉：干涸的原生质池——龟裂的灰绿池底，几根石化的伪足伸出来，池边立着几块刻字的石板
export function dUbbo({ seed = 841 } = {}) {
	const { g, B } = start(), r = rng(seed), MUD = 0x6a7060;
	B.add(STONE_V, Tor(0.72, 0.09, 18), T(0, 0.04, 0, PI / 2, 0, 0)); B.add(det(shade(MUD, 0.6)), Cyl(0.7, 0.7, 0.02, 18), T(0, 0.012, 0));
	for (let i = 0; i < 16; i++) { const a = r() * 6.2832, d = Math.sqrt(r()) * 0.58, s = 0.09 + r() * 0.06; B.add(det(i % 2 ? MUD : shade(MUD, 0.85)), jitter(Cyl(s, s * 1.05, 0.03, 5 + (i % 3)), s * 0.15, seed + i), T(Math.cos(a) * d, 0.035, Math.sin(a) * d, 0, r() * 3, 0)); }
	for (const [x, z, hh, lean] of [[0.1, -0.1, 0.9, 0.2], [-0.3, 0.1, 0.6, -0.25], [0.3, 0.26, 0.45, 0.3], [-0.1, -0.36, 0.5, -0.1]]) { horn(B, shade(MUD, 1.15), [[x, 0.02, z], [x + lean * 0.3, hh * 0.5, z], [x + lean, hh * 0.85, z + 0.05], [x + lean * 0.7, hh, z + 0.12]], 0.08, 0.02, 14); }
	for (const [a, hh] of [[0.5, 0.5], [2.4, 0.42], [3.9, 0.56], [5.4, 0.4]]) { const x = Math.cos(a) * 0.82, z = Math.sin(a) * 0.82, L = local(B, T(x, 0, z, 0, PI / 2 - a + PI, (a % 1) * 0.3 - 0.15)); L.add(0x8a8098, Box(0.2, hh, 0.05), T(0, hh / 2, 0)); for (let k = 0; k < 3; k++) L.add(emi(SEA_G), Box(0.12 - k * 0.02, 0.012, 0.006), T(0, hh * 0.75 - k * 0.08, 0.028)); }
	glow(g, SEA_G, 0.5, 0, 0.3, 0.3, 'lamp');
	B.into(g); return g;
}
// 阿布霍斯：爬满子嗣的灰池——一摊凝住的灰肉，上面鼓着一只只闭不上的眼，池边石化了一圈爬到一半的小东西（一条腿、一只眼的肉团）
export function dAbhoth({ seed = 851 } = {}) {
	const { g, B } = start(), GR = 0x8a8490;
	B.add(det(shade(GR, 0.6)), jitter(Cyl(0.78, 0.82, 0.03, 16), 0.03, seed), T(0, 0.015, 0));
	B.add(GR, jitter(Sph(0.5, 12, 9), 0.06, seed + 1), T(0, 0.1, -0.05, 0, 0, 0, 1.2, 0.55, 1.1)); B.add(shade(GR, 1.15), jitter(Sph(0.3, 10, 8), 0.04, seed + 2), T(-0.1, 0.3, 0, 0, 0, 0, 1.1, 0.7, 1));
	for (let i = 0; i < 7; i++) { const a = i * 0.9, d = 0.1 + (i % 3) * 0.14, y = 0.42 - d * 0.5; B.add(C.eye_white, Sph(0.06 - (i % 2) * 0.015, 8, 6), T(Math.cos(a) * d - 0.05, y, Math.sin(a) * d + 0.05)); B.add(emi(i % 2 ? VIOLET : 0xb070ff), Sph(0.025, 6, 5), T(Math.cos(a) * d - 0.05, y + 0.03, Math.sin(a) * d + 0.09)); }
	for (let i = 0; i < 10; i++) { const a = i / 10 * 6.2832 + 0.2, d = 0.62 + (i % 3) * 0.08, x = Math.cos(a) * d, z = Math.sin(a) * d, k = 0.7 + (i % 3) * 0.25; B.add(i % 2 ? GR : shade(GR, 0.8), jitter(Sph(0.07 * k, 7, 5), 0.015, seed + i), T(x, 0.06 * k, z, 0, 0, 0, 1, 0.8, 1.2)); B.add(C.eye_white, Sph(0.022 * k, 6, 5), T(x * 1.04, 0.09 * k, z * 1.04)); horn(B, shade(GR, 0.85), [[x, 0.04, z], [x * 1.1, 0.08 * k, z * 1.1], [x * 1.22, 0.01, z * 1.22]], 0.018 * k, 0.006, 6); }
	glow(g, VIOLET, 0.6, 0, 0.4, 0.2, 'lamp');
	B.into(g); return g;
}
// 外神落地的征兆（落地前 10 年）：一圈焦痕、红符阵，天上落下一道细细的紫光，周围石头被吸得浮起来
export function dOmen({ seed = 861 } = {}) {
	const { g, B } = start(), MV = 0xb070ff;
	B.add({ col: 0x1e1622, ds: true, snow: false, detail: true }, new THREE.CircleGeometry(0.8, 20), T(0, 0.006, 0, -PI / 2, 0, 0)); runeRing(B, 0, 0.012, 0, 0.6);
	B.add(emi(MV), Cyl(0.012, 0.03, 4, 6), T(0.2, 2, -0.1, 0, 0, -0.1)); B.add(emi(0xffffff), Sph(0.05, 8, 6), T(0, 0.05, 0)); glow(g, MV, 1.4, 0, 0.2, 0, 'beacon'); light(g, MV, 0, 0.5, 0.4, 1.0);
	for (let i = 0; i < 8; i++) { const a = i * 0.8, d = 0.3 + (i % 3) * 0.15; B.add(i % 2 ? STONE_V : 0x2a2030, jitter(Ico(0.05 + (i % 3) * 0.02, 0), 0.015, seed + i), T(Math.cos(a) * d, 0.15 + (i % 4) * 0.16, Math.sin(a) * d, i, i, 0)); }
	for (let i = 0; i < 6; i++) { const a = i / 6 * 6.2832; B.add(emi(C.ember), Box(0.2, 0.004, 0.014), T(Math.cos(a) * 0.72, 0.01, Math.sin(a) * 0.72, 0, -a, 0)); }
	B.into(g); return g;
}

// ====================================================================
// 底座上的改良变体 4 件（HomeBuildSites.csv：伊格的雨林 / 沼泽不砍树、克图格亚的火山、哈斯塔的山）
// ====================================================================
function scaleTree(B, x, z, hh, seed) {
	const BARK = 0x2e2a26;
	horn(B, BARK, [[x, 0, z], [x * 1.02, hh * 0.4, z * 1.02], [x * 0.96, hh * 0.8, z * 0.96], [x, hh, z]], 0.13, 0.07, 14);
	for (let k = 0; k < 6; k++) B.add(shade(BARK, 1.5), Tor(0.125 - k * 0.008, 0.012, 10), T(x * (1 + 0.01 * k), 0.12 + k * hh * 0.13, z * (1 + 0.01 * k), PI / 2, 0, 0));
	for (let k = 0; k < 4; k++) { const a = k * 1.6 + x * 3; horn(B, BARK, [[x, 0.16, z], [x + Math.cos(a) * 0.16, 0.06, z + Math.sin(a) * 0.16], [x + Math.cos(a) * 0.36, 0, z + Math.sin(a) * 0.36]], 0.055, 0.015, 8); }
	for (let k = 0; k < 4; k++) { const a = k * 1.6 + z; B.add(k % 2 ? PINE : shade(PINE, 0.75), jitter(Ico(0.26, 1), 0.07, seed + k), T(x + Math.cos(a) * 0.2, hh + 0.05 + (k % 2) * 0.1, z + Math.sin(a) * 0.2 - 0.1, 0, 0, 0, 1, 0.7, 1)); }
	for (const s of [-1, 1]) B.add(emi(GLOW_Y), Sph(0.016, 5, 4), T(x + s * 0.04, hh - 0.02, z + 0.2));
}
// 林下田（伊格）：三棵鳞纹大树留着，黑土垄绕着树根弯，垄上金麦与南瓜，一根挂着蛇皮的桩当稻草人
export function dCanopyFarm({ civ = 0x3a6fc8, seed = 901 } = {}) {
	const { g, B } = start();
	scaleTree(B, -0.6, -0.4, 1.4, seed); scaleTree(B, 0.66, -0.3, 1.2, seed + 1); scaleTree(B, 0.05, -0.8, 1.6, seed + 2);
	for (let j = 0; j < 4; j++) {
		const rr = 0.3 + j * 0.2;
		for (let i = 0; i < 9; i++) { const a = PI * 0.08 + i / 8 * PI * 0.84, x = Math.cos(a) * rr * 1.3, z = 0.05 + Math.sin(a) * rr * 0.9; B.add(det(j % 2 ? SOIL : shade(SOIL, 1.2)), jitter(Box(0.2, 0.05, 0.13), 0.015, seed + i + j * 9), T(x, Y0 + 0.02, z, 0, PI / 2 - a, 0)); if ((i + j) % 4 === 0) pumpkin(B, x, Y0 + 0.03, z, 0.055, 0.075, 7); else if ((i + j) % 2) { B.add(C.thatch, Cyl(0.008, 0.012, 0.1, 4), T(x, Y0 + 0.09, z)); B.add(0xe6b844, Cone(0.028, 0.07, 5), T(x, Y0 + 0.16, z, PI, 0, 0)); } }
	}
	B.add(DARKWOOD, Cyl(0.012, 0.014, 0.6, 5), T(0, Y0 + 0.3, 0.2)); B.add(DARKWOOD, Cyl(0.009, 0.009, 0.36, 4), T(0, Y0 + 0.44, 0.2, 0, 0, PI / 2));
	horn(B, { col: 0xd8d0b8, snow: false }, [[-0.17, Y0 + 0.44, 0.2], [-0.1, Y0 + 0.5, 0.22], [0.1, Y0 + 0.5, 0.22], [0.2, Y0 + 0.36, 0.22], [0.16, Y0 + 0.2, 0.22]], 0.03, 0.012, 14);
	skull(B, 0, Y0 + 0.62, 0.2, 0, 1.6); B.add(cloth(civ), new THREE.PlaneGeometry(0.08, 0.18), T(0, Y0 + 0.34, 0.215));
	candle(B, g, 0.6, Y0, 0.66, 0.08, 0.024);
	B.into(g); return g;
}
// 林下果园（伊格）：大树留着，藤顺着树干爬上去结发红光的果，树脚几丛矮果树、果篮、藤梯
export function dCanopyPlantation({ civ = 0x3a6fc8, seed = 911 } = {}) {
	const { g, B } = start(), trees = [[-0.6, -0.4, 1.4], [0.66, -0.3, 1.2], [0.05, -0.8, 1.6]];
	trees.forEach(([x, z, hh], i) => {
		scaleTree(B, x, z, hh, seed + i);
		const pts = []; for (let k = 0; k <= 12; k++) { const t = k / 12, a = t * 7 + i; pts.push([x + Math.cos(a) * 0.15, 0.1 + t * hh * 0.8, z + Math.sin(a) * 0.15]); }
		horn(B, 0x3f7a3a, pts, 0.018, 0.012, 30);
		for (let k = 2; k <= 12; k += 2) B.add(emi(C.red_glow), Sph(0.03, 6, 5), T(pts[k][0] * 1.0 + Math.cos(k) * 0.03, pts[k][1] - 0.03, pts[k][2] + Math.sin(k) * 0.03 + 0.02));
	});
	for (let i = 0; i < 5; i++) { const x = -0.6 + i * 0.3, z = 0.3 + (i % 2) * 0.26, k = 0.8 + (i % 3) * 0.15; horn(B, 0x3a2630, [[x, Y0, z], [x + 0.03, Y0 + 0.14 * k, z], [x - 0.02, Y0 + 0.26 * k, z]], 0.03 * k, 0.018 * k, 8); B.add(i % 2 ? PINE : shade(PINE, 0.8), jitter(Ico(0.14 * k, 1), 0.035 * k, seed + 10 + i), T(x - 0.02, Y0 + 0.33 * k, z, 0, 0, 0, 1, 0.75, 1)); for (let j = 0; j < 3; j++) B.add(emi(C.red_glow), Sph(0.024 * k, 6, 5), T(x - 0.02 + Math.cos(j * 2.1 + i) * 0.11 * k, Y0 + 0.3 * k, z + Math.sin(j * 2.1 + i) * 0.11 * k)); }
	glow(g, C.red_glow, 0.6, 0, 0.4, 0.4, 'lamp');
	B.add(C.thatch_dk, Cyl(0.07, 0.055, 0.07, 9), T(0.56, Y0 + 0.035, 0.6)); for (let j = 0; j < 4; j++) B.add(emi(C.red_glow), Sph(0.024, 6, 5), T(0.56 + Math.sin(j * 2) * 0.03, Y0 + 0.08, 0.6 + Math.cos(j * 2) * 0.03));
	flag(B, -0.76, Y0, 0.5, 0.6, civ);
	B.into(g); return g;
}
// 火山口矿（克图格亚）：火山照旧，山脚正面开一个矿口（长牙门框、洞里红光），短轨、矿车里烧红的矿、铁镐
export function dVolcanoMine({ civ = 0x3a6fc8, seed = 921 } = {}) {
	const g = dVolcano({ active: false, seed }), B = new Batch(), fz = 0.84, my = 0.16;
	B.add(0x3a2c38, jitter(Cyl(0.3, 0.34, 0.3, 9), 0.03, seed), T(0, my, fz - 0.14, PI / 2, 0, 0));
	B.add(C.ink, Cyl(0.2, 0.2, 0.06, 14), T(0, my, fz, PI / 2, 0, 0, 1, 1, 1.15)); B.add(emi(C.ember), new THREE.CircleGeometry(0.17, 14), T(0, my - 0.01, fz + 0.032, 0, 0, 0, 1, 1.1, 1)); B.add(emi(GLOW_Y), new THREE.CircleGeometry(0.08, 10), T(0, my - 0.05, fz + 0.034));
	for (const s of [-1, 1]) horn(B, C.bone, [[s * 0.3, 0, fz + 0.03], [s * 0.36, 0.3, fz + 0.03], [s * 0.2, 0.5, fz], [s * 0.04, 0.54, fz - 0.03]], 0.045, 0.012, 16);
	for (let i = -2; i <= 2; i++) { const x = i * 0.07; B.add(C.bone, Cone(0.026, i % 2 ? 0.07 : 0.11, 5), T(x, my + Math.sqrt(0.03 - x * x) * 1.1 - (i % 2 ? 0.03 : 0.05), fz + 0.045, PI, 0, 0)); }
	for (const s of [-1, 1]) B.add(IRON, Box(0.015, 0.012, 0.36), T(s * 0.06, 0.008, fz + 0.2)); for (let i = 0; i < 4; i++) B.add(DARKWOOD, Box(0.2, 0.012, 0.03), T(0, 0.005, fz + 0.06 + i * 0.09));
	B.add(DARKWOOD, Box(0.18, 0.1, 0.2), T(0, 0.085, fz + 0.26)); for (let i = 0; i < 4; i++) B.add(emi(i % 2 ? GLOW_O : C.ember), Octa(0.04), T(Math.sin(i * 2) * 0.04, 0.155, fz + 0.26 + Math.cos(i * 2) * 0.05, i, i, 0));
	B.add(DARKWOOD, Cyl(0.009, 0.009, 0.24, 5), T(0.4, 0.1, fz + 0.16, 0, 0, 1.1)); B.add(IRON_LT, Box(0.05, 0.14, 0.02), T(0.5, 0.16, fz + 0.16, 0, 0, -0.4));
	flag(B, -0.46, 0, fz + 0.1, 0.6, civ); skull(B, 0.3, 0.03, fz + 0.3, -0.3, 1.2);
	light(g, C.ember, 0, 0.3, fz + 0.3, 0.7);
	B.into(g); return g;
}
// 山壁矿（哈斯塔）：一面陡山壁，壁上凿一个矿洞（洞里黄光），骨桩撑着的之字栈道通上去，洞口垂黄幔、一根白面具柱，壁脚矿车
export function dCliffMine({ civ = 0x3a6fc8, seed = 931 } = {}) {
	const { g, B } = start(), ROCK = 0x6a6078, YEL = 0xd8b020;
	B.add(ROCK, jitter(Cyl(0.6, 0.98, 1.3, 9, ), 0.09, seed), T(0, 0.65, -0.25)); B.add(shade(ROCK, 0.85), jitter(Cone(0.5, 0.7, 7), 0.08, seed + 1), T(-0.1, 1.55, -0.3));
	for (let i = 0; i < 5; i++) rock(B, Math.cos(i * 1.2 + 0.3) * 0.95, 0, -0.2 + Math.sin(i * 1.2 + 0.3) * 0.9, 0.17, shade(ROCK, 0.85), seed + i, 1.1);
	const my = 0.72, mz = 0.46;
	B.add(C.ink, Cyl(0.19, 0.19, 0.2, 14), T(0.1, my, mz - 0.08, PI / 2 - 0.2, 0, 0, 1, 1, 1.2)); B.add(emi(GLOW_Y), new THREE.CircleGeometry(0.15, 14), T(0.1, my - 0.02, mz + 0.03, -0.2, 0, 0, 1, 1.15, 1));
	for (const s of [-1, 1]) B.add(DARKWOOD, Box(0.04, 0.44, 0.04), T(0.1 + s * 0.2, my, mz + 0.03, -0.2, 0, 0)); B.add(DARKWOOD, Box(0.5, 0.05, 0.05), T(0.1, my + 0.24, mz));
	B.add(cloth(YEL), new THREE.ShapeGeometry(new THREE.Shape([v2(-0.2, 0), v2(0.2, 0), v2(0.19, -0.14), v2(0.1, -0.08), v2(0, -0.16), v2(-0.1, -0.08), v2(-0.19, -0.14)])), T(0.1, my + 0.22, mz + 0.03));
	// 之字栈道：三段木板 + 骨桩
	const segs = [[[-0.7, 0.06, 0.86], [-0.1, 0.3, 0.84]], [[-0.1, 0.3, 0.84], [0.6, 0.5, 0.72]], [[0.6, 0.5, 0.72], [0.14, 0.56, 0.6]]];
	for (const [a, b] of segs) { const n = 5; for (let i = 0; i <= n; i++) { const t = i / n, x = a[0] + (b[0] - a[0]) * t, y = a[1] + (b[1] - a[1]) * t, z = a[2] + (b[2] - a[2]) * t; B.add(i % 2 ? C.wood : C.wood_lt, Box(0.15, 0.02, 0.16), T(x, y, z, 0, Math.atan2(b[2] - a[2], b[0] - a[0]) * -1, Math.atan2(b[1] - a[1], Math.abs(b[0] - a[0])) * Math.sign(b[0] - a[0]))); if (i % 2 === 0) B.add(C.bone, Cyl(0.012, 0.016, y, 4), T(x, y / 2, z + 0.07)); } }
	B.add(C.bone, Cyl(0.03, 0.04, 0.5, 6), T(0.72, 0.25, 0.5)); const L = local(B, T(0.72, 0.56, 0.5, -0.1, -0.3, 0));
	L.add(0xf2ece0, Cyl(1, 1, 0.03, 14), T(0, 0, 0, PI / 2, 0, 0, 0.09, 1, 0.12)); for (const s of [-1, 1]) L.add(cloth(C.ink), new THREE.CircleGeometry(0.02, 8), T(s * 0.035, 0.02, 0.017, 0, 0, 0, 1.4, 0.6, 1)); L.add(cloth(C.ink), new THREE.PlaneGeometry(0.03, 0.006), T(0, -0.05, 0.017));
	B.add(DARKWOOD, Box(0.18, 0.1, 0.2), T(-0.36, 0.085, 0.9)); for (let i = 0; i < 4; i++) B.add(emi(i % 2 ? GLOW_Y : YEL), Octa(0.04), T(-0.36 + Math.sin(i * 2) * 0.04, 0.155, 0.9 + Math.cos(i * 2) * 0.05, i, i, 0));
	lamp(B, g, 0.34, my + 0.14, mz + 0.06, GLOW_Y, 1.3, true); glow(g, GLOW_Y, 0.6, 0.1, my, mz + 0.06, 'lamp');
	flag(B, -0.8, 0, 0.6, 0.6, civ);
	B.into(g); return g;
}

// ====================================================================
// 树根浮空地块（地图正中 7 格，重做成黑暗奇幻）：一整片被白树根托在半空的地。
// 底下是倒垂的紫黑岩团；理性之树的白根从岩里钻出来往下垂、卷、缠，梢上发青白光；边沿一圈倒挂的骨白石牙像一张朝下的嘴；
// 岩团上睁着几只朝外看的大眼；六条比人粗的铁链从边沿斜拉到地面的骨锚上（有两条已经断了，断头垂着）；四周浮着碎石和断链环。
// 原点 = 7 格那一片的中心、顶面高度。lift = 比周围地面高多少；top = true 连 7 格顶面一起画（进 UE 时顶面是地块自己）。
// ====================================================================
export function dRootIsland({ lift = 2.4, top = true, seed = 941 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), R = 1.1547, ROOT = 0xe4ecf8, GL = 0xcfefff, RK = [0x2e2238, 0x3a2c48, 0x241a2c];
	const cells = [[0, 0]]; for (let k = 0; k < 6; k++) { const a = k * PI / 3; cells.push([Math.cos(a) * 2, Math.sin(a) * 2]); }
	if (top) for (const [x, z] of cells) { B.add({ col: [0x6a8a5a, 0x62805a, 0x728a52][(Math.round(x + z) + 9) % 3] }, Cyl(R * 0.999, R * 0.999, 0.04, 6), T(x, -0.02, z)); B.add(RK[1], Cyl(R, R, 0.35, 6), T(x, -0.215, z)); }
	// 倒垂的岩团
	cells.forEach(([x, z], i) => { const h = i ? 1.0 + r() * 0.5 : 1.9; B.add(RK[i % 3], jitter(Cone(R * (i ? 1.0 : 1.3), h, 7), 0.1, seed + i), T(x * 0.82, -0.38 - h / 2, z * 0.82, PI, r() * 3, 0)); });
	// 边沿一圈朝下的石牙
	for (let k = 0; k < 22; k++) { const a = k / 22 * 6.2832, rr = 2.78 + (k % 3) * 0.1, h = (k % 2 ? 0.5 : 0.95) + r() * 0.3; B.add(k % 4 === 0 ? RK[1] : (k % 2 ? shade(C.bone, 0.85) : C.bone), jitter(Cone(0.3 + r() * 0.12, h, 5), 0.04, seed + 30 + k), T(Math.cos(a) * rr, -0.36 - h / 2, Math.sin(a) * rr, PI, r() * 3, 0)); }
	// 白根：边沿垂下来的粗根（梢上发光），中间一股拧在一起的主根
	for (let k = 0; k < 14; k++) {
		const a = k / 14 * 6.2832 + 0.2, rr = 2.5 + (k % 3) * 0.2, x = Math.cos(a) * rr, z = Math.sin(a) * rr, len = 1.0 + r() * 1.0, ox = Math.cos(a), oz = Math.sin(a), curl = k % 2 ? 1 : -1;
		const end = [x + ox * 0.35 + oz * 0.3 * curl, -0.3 - len, z + oz * 0.35 - ox * 0.3 * curl];
		horn(B, ROOT, [[x * 0.92, -0.3, z * 0.92], [x + ox * 0.5, -0.3 - len * 0.35, z + oz * 0.5], [x + ox * 0.7, -0.3 - len * 0.75, z + oz * 0.7], end], 0.11, 0.016, 16);
		B.add(emi(GL), Sph(0.045, 6, 5), T(end[0], end[1] - 0.02, end[2])); if (k % 3 === 0) { const h = halo(GL, 0.5, 'beacon'); h.position.set(end[0], end[1], end[2]); g.add(h); }
	}
	for (let k = 0; k < 5; k++) { const a = k * 1.3, pts = []; for (let i = 0; i <= 8; i++) { const t = i / 8; pts.push([Math.cos(a + t * 3) * (0.5 - t * 0.3), -0.8 - t * (lift * 0.8), Math.sin(a + t * 3) * (0.5 - t * 0.3)]); } horn(B, ROOT, pts, 0.16, 0.03, 26); const e = pts[8]; B.add(emi(GL), Sph(0.06, 6, 5), T(e[0], e[1] - 0.03, e[2])); }
	// 岩团上的大眼
	for (const [a, yy, k] of [[PI / 2, -0.75, 1.3], [PI / 2 + 0.9, -0.7, 1.0], [PI / 2 - 0.95, -0.72, 1.0], [PI / 2 + 2.2, -0.7, 0.9], [PI / 2 - 2.3, -0.7, 0.9]]) {
		const x = Math.cos(a) * 3.05, z = Math.sin(a) * 3.05, L = local(B, T(x, yy + 0.1, z, -0.5, PI / 2 - a, 0));
		L.add(RK[2], jitter(Sph(0.36 * k, 9, 7), 0.04, seed + 70), T(0, 0, -0.1 * k)); L.add(emi(C.eye_white), Sph(0.24 * k, 12, 9), T(0, 0, 0.06 * k, 0, 0, 0, 1.2, 0.85, 0.7)); L.add(emi(0xb070ff), Sph(0.12 * k, 10, 7), T(0, -0.02 * k, 0.19 * k, 0, 0, 0, 1, 1, 0.5)); L.add(C.ink, Sph(0.05 * k, 7, 5), T(0, -0.03 * k, 0.24 * k, 0, 0, 0, 0.6, 1.5, 0.5));
		const h = halo(0xb070ff, 0.9 * k, 'eye'); h.position.set(x * 1.06, yy, z * 1.06); g.add(h);
	}
	// 铁链拉到地面的骨锚；两条断了
	for (let k = 0; k < 6; k++) {
		const a = k / 6 * 6.2832 + PI / 6, x0 = Math.cos(a) * 2.9, z0 = Math.sin(a) * 2.9, x1 = Math.cos(a) * 4.3, z1 = Math.sin(a) * 4.3, y0 = -0.35, y1 = -lift, broken = k === 1 || k === 4;
		const n = 14, cut = broken ? 6 : n;
		for (let i = 0; i <= cut; i++) { const t = i / n, sag = broken ? 0 : Math.sin(t * PI) * 0.12, x = x0 + (x1 - x0) * (broken ? t * 0.25 : t), z = z0 + (z1 - z0) * (broken ? t * 0.25 : t), y = y0 + (y1 - y0) * (broken ? t * 1.3 : t) - sag; B.add(i % 2 ? IRON : IRON_LT, Tor(0.085, 0.024, 8), T(x, y, z, i % 2 ? PI / 2 : 0.4, -a, i % 2 ? 0 : PI / 2)); }
		B.add(C.bone, jitter(Cone(0.2, 0.5, 6), 0.03, seed + 90 + k), T(x1, y1 + 0.2, z1, 0, 0, 0)); B.add(IRON, Tor(0.12, 0.03, 10), T(x1, y1 + 0.46, z1, 0, -a, 0));
		if (broken) for (let i = 0; i < 3; i++) B.add(IRON, Tor(0.085, 0.024, 8), T(x1 - Math.cos(a) * (0.1 + i * 0.16), y1 + 0.03, z1 - Math.sin(a) * (0.1 + i * 0.16), PI / 2, i, 0));
	}
	// 浮着的碎石与断环
	for (let k = 0; k < 12; k++) { const a = r() * 6.2832, rr = 3.2 + r() * 0.8, y = -0.3 - r() * 1.3; if (k % 4 === 3) B.add(IRON_LT, Tor(0.085, 0.024, 8), T(Math.cos(a) * rr, y, Math.sin(a) * rr, r() * 3, r() * 3, 0)); else B.add(RK[k % 3], jitter(new THREE.DodecahedronGeometry(0.1 + r() * 0.15, 0), 0.04, seed + 50 + k), T(Math.cos(a) * rr, y, Math.sin(a) * rr)); }
	{ const h = halo(GL, 3.4, 'beacon'); h.position.set(0, -1.7, 0); g.add(h); const l = plight(GL, 1.2, 6); l.position.set(0, -1.4, 2.6); g.add(l); }
	B.into(g); g.position.y = lift; const w = new THREE.Group(); w.add(g); return w;
}

// ---------- 排表（预览页读）：water = 这一排铺水（'shallow' / 'deep'） ----------
const on = (base, top, make) => civ => { const g = new THREE.Group(); g.add(base({ civ })); g.add(seat(fitBuilding(make(civ)), top)); return g; };
const lookRow = (id, zh, god, where, base, top, water) => ({ zh: `${god} · ${zh}`, sub: `${where} · 黑暗奇幻`, water, items: [
	{ id: `D_${id}_Base`, zh: `${zh}（空）`, sub: `${god}的地形底座`, make: civ => base({ civ }) },
	{ id: `D_${id}_Granary`, zh: `${zh} + 谷物仓库`, sub: '底座上原样摆 1 级粮线', make: on(base, top, civ => darkGranary({ tier: 1, civ })) },
	{ id: `D_${id}_Library`, zh: `${zh} + 大图书馆`, sub: '底座上原样摆 2 级书线', make: on(base, top, civ => darkLibrary({ tier: 2, civ })) },
] });
export const ROWS6 = [
	{ zh: '改良（一）', sub: '黑暗奇幻', items: [
		{ id: 'D_Farm', zh: '农田', sub: '改良', make: civ => dFarm({ civ }) },
		{ id: 'D_Mine', zh: '矿场', sub: '改良', make: civ => dMine({ civ }) },
		{ id: 'D_Quarry', zh: '矿场（石场）', sub: '改良 · 石材类资源上', make: civ => dMine({ civ, quarry: true }) },
	] },
	{ zh: '改良（二）', sub: '黑暗奇幻', items: [
		{ id: 'D_Pasture', zh: '牧猎场', sub: '改良', make: civ => dPasture({ civ }) },
		{ id: 'D_Camp', zh: '牧猎场（猎营）', sub: '改良 · 鹿、毛皮类资源上', make: civ => dPasture({ civ, camp: true }) },
		{ id: 'D_Plantation', zh: '果园', sub: '改良', make: civ => dPlantation({ civ }) },
	] },
	{ zh: '改良（三）', sub: '黑暗奇幻', items: [
		{ id: 'D_LumberMill', zh: '林场', sub: '改良', make: civ => dLumber({ civ }) },
		{ id: 'D_Outpost', zh: '哨塔', sub: '改良', make: civ => dOutpost({ civ }) },
		{ id: 'D_Levee', zh: '堤坝', sub: '改良', make: civ => dLevee({ civ }) },
	] },
	{ zh: '改良（四）', sub: '黑暗奇幻', items: [
		{ id: 'D_Canal', zh: '水渠', sub: '改良', make: civ => dCanal({ civ }) },
	] },
	{ zh: '改良（水上）', sub: '黑暗奇幻', water: 'shallow', items: [
		{ id: 'D_FishingBoats', zh: '渔场', sub: '改良 · 水上', make: civ => dFishing({ civ }) },
	] },
	lookRow('Stilt', '浅水高脚台', '达贡', '近海、湖', dStilt, D_STILT_TOP, 'shallow'),
	lookRow('Monolith', '海中巨石', '克苏鲁', '深海', dMonolith, D_MONO_TOP, 'deep'),
	lookRow('IceHall', '冰上殿基', '伊塔库亚', '冰、雪原', dIce, D_ICE_TOP),
	lookRow('Forge', '熔岩锻炉台', '克图格亚', '火山、火山土、沙漠', dLava, D_LAVA_TOP),
	lookRow('Canopy', '林中树台', '伊格', '雨林、沼泽', dCanopy, D_CANOPY_TOP),
	lookRow('Spire', '山顶高台', '哈斯塔', '山', dSpire, D_SPIRE_TOP),
	{ zh: '火山与囚笼', sub: '黑暗奇幻', items: [
		{ id: 'D_Volcano', zh: '火山', sub: '地形 · 平时', make: () => dVolcano({ active: false }) },
		{ id: 'D_VolcanoActive', zh: '火山（活跃）', sub: '地形 · 活跃与喷发的那几年', make: () => dVolcano({ active: true }) },
		{ id: 'D_AdamCage', zh: '亚当的囚笼', sub: '树根下的探索点', make: () => dAdamCage() },
	] },
	{ zh: '外神残骸（一）', sub: '黑暗奇幻 · 天然神迹', items: [
		{ id: 'D_Ghroth', zh: '格赫罗斯的残骸', sub: '碎裂的星壳', make: () => dGhroth() },
		{ id: 'D_Tulzscha', zh: '图尔兹查的残骸', sub: '熄了的绿焰结晶', make: () => dTulzscha() },
		{ id: 'D_Tsathoggua', zh: '撒托古亚的残骸', sub: '石化的蟾形躯体', make: () => dTsathoggua() },
	] },
	{ zh: '外神残骸（二）', sub: '黑暗奇幻 · 天然神迹', items: [
		{ id: 'D_Daoloth', zh: '道罗斯的残骸', sub: '悬着的几何碎片', make: () => dDaoloth() },
		{ id: 'D_UbboSathla', zh: '乌波-萨斯拉的残骸', sub: '干涸的原生质池', make: () => dUbbo() },
		{ id: 'D_Abhoth', zh: '阿布霍斯的残骸', sub: '爬满子嗣的灰池', make: () => dAbhoth() },
	] },
	{ zh: '征兆与底座上的改良', sub: '黑暗奇幻', items: [
		{ id: 'D_Omen', zh: '落地的征兆', sub: '落地前 10 年', make: () => dOmen() },
		{ id: 'D_CanopyFarm', zh: '林下田', sub: '伊格 · 雨林、沼泽上的农田', make: civ => dCanopyFarm({ civ }) },
		{ id: 'D_CanopyPlantation', zh: '林下果园', sub: '伊格 · 雨林、沼泽上的果园', make: civ => dCanopyPlantation({ civ }) },
	] },
	{ zh: '底座上的改良（二）', sub: '黑暗奇幻', items: [
		{ id: 'D_VolcanoMine', zh: '火山口矿', sub: '克图格亚 · 火山上的矿场', make: civ => dVolcanoMine({ civ }) },
		{ id: 'D_CliffMine', zh: '山壁矿', sub: '哈斯塔 · 山上的矿场', make: civ => dCliffMine({ civ }) },
	] },
	{ zh: '树根浮空地块', sub: '地图正中 7 格 · 黑暗奇幻重做', skip: 3, items: [
		{ id: 'D_RootIsland', zh: '树根浮空地块', sub: '横跨 7 格的一组', make: () => dRootIsland({ lift: 2.4 }), col: 2, man: [3.9, 0, 1.2], wide: true },
	] },
];
