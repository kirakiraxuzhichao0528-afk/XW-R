// 画风重做 G-0：植被与地面小件。每个函数往批里加几何，坐标是米（格子内切 1 米、外接 1.155 米），y 是地面高度。
// 按群系分（美术总纲第三节的惠特克群系）；季节色走 fol 键（kit.mjs 的 FOL），常绿、石头、骨头不跟季节。
import { THREE, C, T, jitter, v2 } from './kit.mjs';

// 草叶：弯曲的尖片，顶点色从根（暗）到梢（亮）的亮度，乘材质的季节色；sway 0 → 1 给草摆
function bladeGeo(h, w, bend) {
	const segs = 3, pos = [], col = [], sw = [], idx = [];
	for (let i = 0; i <= segs; i++) {
		const t = i / segs, y = h * t, off = bend * t * t, half = w * 0.5 * Math.pow(1 - t, 0.85), z = bend * 0.25 * t * t, k = 0.62 + 0.38 * Math.pow(t, 0.8);
		if (i < segs) { pos.push(off - half, y, z, off + half, y, z); col.push(k, k, k, k, k, k); sw.push(t, t); }
		else { pos.push(off, y, z); col.push(k, k, k); sw.push(t); }
	}
	for (let i = 0; i < segs - 1; i++) { const k = i * 2; idx.push(k, k + 1, k + 3, k, k + 3, k + 2); }
	const k = (segs - 1) * 2; idx.push(k, k + 1, k + 2);
	const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3)); g.setAttribute('sway', new THREE.Float32BufferAttribute(sw, 1)); g.setIndex(idx); g.computeVertexNormals();
	return g;
}
export function grass(B, x, y, z, r, cat, s = 1, n = 0) {
	n = n || 7 + ((r() * 6) | 0);
	for (let i = 0; i < n; i++) {
		const h = (0.18 + r() * 0.24) * s, a = r() * 6.28, rr = r() * 0.12 * s;
		B.add({ fol: cat, ds: true, sway: true, snow: false }, bladeGeo(h, (0.045 + r() * 0.03) * s, (r() - .3) * 0.12 * s), T(x + Math.cos(a) * rr, y, z + Math.sin(a) * rr, (r() - .5) * 0.3, a, (r() - .5) * 0.5));
	}
}
export function flowers(B, x, y, z, r, col, n = 5, s = 1) {
	for (let i = 0; i < n; i++) {
		const a = r() * 6.28, d = Math.sqrt(r()) * 0.16 * s, fx = x + Math.cos(a) * d, fz = z + Math.sin(a) * d, h = (0.1 + r() * 0.12) * s;
		B.add({ fol: 'flower', flowerCol: C.moss_dk, snow: false }, new THREE.CylinderGeometry(0.006, 0.008, h, 3), T(fx, y + h / 2, fz));
		for (let k = 0; k < 5; k++) { const pa = k / 5 * 6.28; B.add({ fol: 'flower', flowerCol: col, snow: false }, new THREE.SphereGeometry(0.022 * s, 5, 3), T(fx + Math.cos(pa) * 0.02 * s, y + h, fz + Math.sin(pa) * 0.02 * s, 0, -pa, 0.3, 1.2, 0.35, 0.8)); }
		B.add({ fol: 'flower', flowerCol: C.petal_c, snow: false }, new THREE.SphereGeometry(0.012 * s, 5, 3), T(fx, y + h + 0.006, fz));
	}
}
export function bush(B, x, y, z, r, s = 1, berries = true) {
	const lumps = [], n = 3 + ((r() * 3) | 0);
	for (let i = 0; i < n; i++) { const rr = (0.1 + r() * 0.07) * s, a = r() * 6.28, d = (i ? 0.1 : 0) * s; lumps.push([x + Math.cos(a) * d, y + rr * 0.85, z + Math.sin(a) * d, rr]); }
	for (const [lx, ly, lz, rr] of lumps) B.add({ fol: 'shrub' }, jitter(new THREE.IcosahedronGeometry(rr, 1), 0.02 * s, lx * 13 + lz), T(lx, ly, lz, 0, 0, 0, 1, 0.85, 1));
	if (berries) for (let i = 0; i < 8; i++) {
		const [lx, ly, lz, rr] = lumps[(r() * lumps.length) | 0], th = r() * 6.28, ph = r() * 1.2;
		B.add({ fol: 'flower', flowerCol: C.berry, snow: false }, new THREE.SphereGeometry(0.018 * s, 5, 3), T(lx + Math.cos(th) * Math.sin(ph) * rr, ly + Math.cos(ph) * rr * 0.83, lz + Math.sin(th) * Math.sin(ph) * rr));
	}
}
// 阔叶树：树干 + 几团圆鼓的树冠（季节色；冬天藏冠、露出枝）
export function decidTree(B, x, y, z, r, s = 1, cat = 'decid') {
	const h = (0.42 + r() * 0.2) * s;
	B.add(C.bark, new THREE.CylinderGeometry(0.035 * s, 0.055 * s, h, 6), T(x, y + h / 2, z));
	for (let k = 0; k < 3; k++) { const a = k * 2.1 + r(); B.add(C.bark, new THREE.CylinderGeometry(0.012 * s, 0.022 * s, 0.22 * s, 4), T(x + Math.cos(a) * 0.06 * s, y + h + 0.06 * s, z + Math.sin(a) * 0.06 * s, Math.sin(a) * 0.6, 0, -Math.cos(a) * 0.6)); }
	const n = 4 + ((r() * 3) | 0);
	for (let i = 0; i < n; i++) {
		const a = r() * 6.28, d = (i ? 0.12 + r() * 0.06 : 0) * s, rr = (0.15 + r() * 0.08) * s;
		B.add({ fol: cat }, jitter(new THREE.IcosahedronGeometry(rr, 1), 0.03 * s, x * 7 + i), T(x + Math.cos(a) * d, y + h + 0.1 * s + r() * 0.12 * s, z + Math.sin(a) * d, 0, 0, 0, 1, 0.82, 1));
	}
}
export function pine(B, x, y, z, r, s = 1) {
	B.add(C.bark, new THREE.CylinderGeometry(0.03 * s, 0.045 * s, 0.25 * s, 5), T(x, y + 0.12 * s, z));
	for (let i = 0; i < 4; i++) {
		const t = i / 4, rad = (0.26 - t * 0.18) * s, h = (0.3 - t * 0.05) * s, yy = y + (0.18 + i * 0.17) * s + h / 2;
		B.add({ fol: 'pine' }, jitter(new THREE.ConeGeometry(rad, h, 7, 1), 0.02 * s, x * 3 + i), T(x, yy, z, 0, r() * 3, 0));
	}
}
// 雪原的枯枝树（白色细枝，参考图雪地群系）
export function deadTree(B, x, y, z, r, s = 1, col = C.birch) {
	const h = (0.4 + r() * 0.2) * s;
	B.add(col, new THREE.CylinderGeometry(0.018 * s, 0.03 * s, h, 5), T(x, y + h / 2, z, 0, 0, (r() - .5) * 0.1));
	for (let k = 0; k < 5; k++) {
		const a = r() * 6.28, yy = y + h * (0.45 + r() * 0.5), l = (0.12 + r() * 0.12) * s;
		B.add(col, new THREE.CylinderGeometry(0.005 * s, 0.012 * s, l, 4).translate(0, l / 2, 0), T(x, yy, z, Math.sin(a) * 0.9, 0, -Math.cos(a) * 0.9));
	}
}
export function rocks(B, x, y, z, r, s = 1, cols = [C.stone, C.stone2, C.stone_dk], moss = true) {
	const n = 2 + ((r() * 2) | 0);
	for (let i = 0; i < n; i++) { const rr = (0.05 + r() * 0.07) * s; B.add(cols[i % cols.length], jitter(new THREE.DodecahedronGeometry(rr, 0), 0.02 * s, x * 5 + i), T(x + (r() - .5) * 0.2 * s, y + rr * 0.4, z + (r() - .5) * 0.2 * s, r(), r() * 3, r(), 1, 0.7, 1)); }
	if (moss && r() < 0.5) B.add({ fol: 'shrub' }, new THREE.IcosahedronGeometry(0.05 * s, 1), T(x, y + 0.06 * s, z, 0, 0, 0, 1, 0.35, 1));
}
export function bones(B, x, y, z, r, s = 1) {
	for (let i = 0; i < 2; i++) {
		const m = T(x + (r() - .5) * 0.15, y + 0.012, z + (r() - .5) * 0.15, 0, r() * 6.28, Math.PI / 2);
		B.add(C.bone, new THREE.CylinderGeometry(0.009 * s, 0.009 * s, 0.14 * s, 4), m);
		for (const a of [-1, 1]) for (const b of [-1, 1]) B.add(C.bone, new THREE.SphereGeometry(0.014 * s, 5, 3), new THREE.Matrix4().multiplyMatrices(m, T(b * 0.01 * s, a * 0.07 * s, 0)));
	}
}
// 平原：金色针茅丛（就是草，用平原的季节色）+ 蒿类小灌木
export function sage(B, x, y, z, r, s = 1) {
	for (let i = 0; i < 5; i++) { const a = r() * 6.28; B.add({ fol: 'g_plains' }, new THREE.IcosahedronGeometry(0.05 * s, 0), T(x + Math.cos(a) * 0.06 * s, y + 0.04 * s, z + Math.sin(a) * 0.06 * s, 0, 0, 0, 1, 0.7, 1)); }
}
// 沙漠：柽柳（细枝 + 粉色羽状花团）、梭梭（扭干 + 灰绿小团）、骆驼刺（橙色尖刺）、红岩
export function tamarisk(B, x, y, z, r, s = 1) {
	for (let k = 0; k < 4; k++) {
		const a = k * 1.6 + r(), l = (0.22 + r() * 0.1) * s, m = T(x, y, z, Math.sin(a) * 0.35, 0, -Math.cos(a) * 0.35), tip = new THREE.Vector3(0, l, 0).applyMatrix4(m);
		B.add(C.wood, new THREE.CylinderGeometry(0.006 * s, 0.012 * s, l, 4).translate(0, l / 2, 0), m);
		B.add({ fol: 'flower', flowerCol: C.tamarisk, snow: false }, jitter(new THREE.IcosahedronGeometry(0.07 * s, 1), 0.02, k + x), T(tip.x, tip.y, tip.z, 0, 0, 0, 0.8, 1.2, 0.8));
	}
}
export function saxaul(B, x, y, z, r, s = 1) {
	const h = 0.3 * s;
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.015 * s, 0.03 * s, h, 5).translate(0, h / 2, 0), T(x, y, z, 0, 0, 0.3));
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.01 * s, 0.018 * s, h * 0.7, 4).translate(0, h * 0.35, 0), T(x - 0.05 * s, y + h * 0.4, z, 0, 0, -0.7));
	for (let k = 0; k < 4; k++) B.add(0x9aa07a, jitter(new THREE.IcosahedronGeometry(0.06 * s, 0), 0.02, k), T(x + 0.08 * s + (r() - .5) * 0.15 * s, y + h * (0.8 + r() * 0.3), z + (r() - .5) * 0.12 * s, 0, 0, 0, 1, 0.6, 1));
}
export function thorn(B, x, y, z, r, s = 1) { for (let i = 0; i < 9; i++) { const a = r() * 6.28, l = (0.08 + r() * 0.1) * s; B.add({ fol: 'g_desert' }, new THREE.ConeGeometry(0.012 * s, l, 3), T(x + Math.cos(a) * 0.03, y + l / 2, z + Math.sin(a) * 0.03, Math.sin(a) * 0.5, 0, -Math.cos(a) * 0.5)); } }
export function redRocks(B, x, y, z, r, s = 1) {
	const h = (0.18 + r() * 0.14) * s;
	B.add(C.sand_rock, jitter(new THREE.CylinderGeometry(0.07 * s, 0.11 * s, h, 6, 2), 0.02, x), T(x, y + h / 2, z, 0, r(), 0));
	B.add(C.sand_rock_dk, jitter(new THREE.CylinderGeometry(0.1 * s, 0.08 * s, 0.04 * s, 6), 0.01, z), T(x, y + h + 0.01, z, 0, r(), 0));
	B.add(C.sand_rock, jitter(new THREE.DodecahedronGeometry(0.05 * s, 0), 0.01, x + 1), T(x + 0.12 * s, y + 0.03, z + 0.05, r(), r(), 0, 1, 0.7, 1));
}
// 苔原：青色苔团、秋天变红的矮灌、地衣石
export function mossTuft(B, x, y, z, r, s = 1) { for (let i = 0; i < 4; i++) { const a = r() * 6.28; B.add({ fol: 'g_tundra' }, jitter(new THREE.IcosahedronGeometry((0.04 + r() * 0.03) * s, 1), 0.01, i + x), T(x + Math.cos(a) * 0.07 * s, y + 0.02, z + Math.sin(a) * 0.07 * s, 0, 0, 0, 1, 0.5, 1)); } }
export function dwarfShrub(B, x, y, z, r, s = 1) { for (let i = 0; i < 6; i++) { const a = r() * 6.28, d = r() * 0.1 * s; B.add({ fol: 'tundra_shrub' }, jitter(new THREE.IcosahedronGeometry((0.04 + r() * 0.025) * s, 0), 0.01, i + z), T(x + Math.cos(a) * d, y + 0.05 * s, z + Math.sin(a) * d)); } }
// 森林地上：蕨、红伞小蘑菇
export function fern(B, x, y, z, r, s = 1, cat = 'shrub') {
	for (let i = 0; i < 6; i++) { const a = i / 6 * 6.28 + r() * 0.3, l = (0.14 + r() * 0.06) * s; B.add({ fol: cat, ds: true }, new THREE.PlaneGeometry(0.05 * s, l).translate(0, l / 2, 0), T(x, y, z, 0, a, 0.9)); }
}
export function mushrooms(B, x, y, z, r, s = 1, cap = C.mush_cap, emi = false) {
	for (let i = 0; i < 3; i++) {
		const a = r() * 6.28, d = r() * 0.08 * s, h = (0.04 + r() * 0.05) * s, mx = x + Math.cos(a) * d, mz = z + Math.sin(a) * d;
		B.add(C.mush_stem, new THREE.CylinderGeometry(0.008 * s, 0.012 * s, h, 5), T(mx, y + h / 2, mz));
		B.add(emi ? { col: cap, emi: true } : cap, new THREE.SphereGeometry(0.03 * s, 7, 3, 0, 6.28, 0, Math.PI / 2), T(mx, y + h, mz, 0, 0, 0, 1, 0.65, 1));
	}
}
// 雨林：大叶丛、棕榈、板根大树、发光青蘑菇
export function bigLeaf(B, x, y, z, r, s = 1) {
	for (let i = 0; i < 5; i++) {
		const a = i / 5 * 6.28 + r() * 0.4, l = (0.22 + r() * 0.08) * s, leaf = new THREE.SphereGeometry(0.5, 6, 4).scale(0.08 * s, 0.01 * s, l / 2).translate(0, 0, l / 2);
		B.add({ fol: 'g_rain' }, leaf, T(x, y + 0.08 * s, z, -0.5, a, 0));
		B.add(C.moss_dk, new THREE.CylinderGeometry(0.004, 0.006, 0.1 * s, 3), T(x + Math.sin(a) * 0.02, y + 0.05 * s, z + Math.cos(a) * 0.02));
	}
}
export function palm(B, x, y, z, r, s = 1) {
	const h = (0.6 + r() * 0.2) * s, lean = (r() - .5) * 0.3, tx = x + Math.sin(lean) * h, ty = y + h;
	for (let k = 0; k < 4; k++) B.add(k % 2 ? C.bark : C.bark_lt, new THREE.CylinderGeometry(0.03 * s, 0.035 * s, h / 4, 6), T(x + Math.sin(lean) * h * (k + 0.5) / 4, y + h * (k + 0.5) / 4, z, 0, 0, -lean));
	for (let i = 0; i < 7; i++) { const a = i / 7 * 6.28 + r() * 0.3, l = 0.32 * s; B.add({ col: C.palm, ds: true }, new THREE.PlaneGeometry(0.07 * s, l).translate(0, l / 2, 0), T(tx, ty, z, 0, a, 1.15 + r() * 0.3)); }
}
export function buttressTree(B, x, y, z, r, s = 1) {
	const h = (0.8 + r() * 0.25) * s;
	B.add(C.bark, jitter(new THREE.CylinderGeometry(0.05 * s, 0.08 * s, h, 7, 3), 0.01, x), T(x, y + h / 2, z));
	for (let k = 0; k < 4; k++) { const a = k * 1.57 + r() * 0.4; B.add(C.bark, new THREE.BoxGeometry(0.02 * s, 0.16 * s, 0.14 * s).translate(0, 0.08 * s, 0.07 * s), T(x, y, z, 0, a, 0)); }
	for (let i = 0; i < 5; i++) { const a = r() * 6.28, d = (i ? 0.18 : 0) * s; B.add({ fol: 'g_rain' }, jitter(new THREE.IcosahedronGeometry((0.2 + r() * 0.06) * s, 1), 0.03, x + i), T(x + Math.cos(a) * d, y + h + 0.05 * s, z + Math.sin(a) * d, 0, 0, 0, 1, 0.55, 1)); }
	for (let k = 0; k < 3; k++) { const a = r() * 6.28; B.add(C.moss_dk, new THREE.CylinderGeometry(0.004, 0.004, h * 0.6, 3), T(x + Math.cos(a) * 0.2 * s, y + h * 0.65, z + Math.sin(a) * 0.2 * s)); }
}
// 沼泽：芦苇蒲棒、浮萍睡莲、枯木
export function reeds(B, x, y, z, r, s = 1) {
	grass(B, x, y, z, r, 'g_marsh', 1.4 * s, 8);
	for (let i = 0; i < 4; i++) { const a = r() * 6.28, d = r() * 0.1 * s, h = (0.32 + r() * 0.12) * s; B.add(C.reed, new THREE.CylinderGeometry(0.004, 0.005, h, 3), T(x + Math.cos(a) * d, y + h / 2, z + Math.sin(a) * d)); B.add(C.cattail, new THREE.CapsuleGeometry(0.012 * s, 0.05 * s, 2, 5), T(x + Math.cos(a) * d, y + h, z + Math.sin(a) * d)); }
}
export function lilies(B, x, y, z, r, s = 1) {
	for (let i = 0; i < 4; i++) { const a = r() * 6.28, d = r() * 0.18 * s; B.add({ col: C.lily, snow: false }, new THREE.CylinderGeometry(0.05 * s, 0.05 * s, 0.006, 8, 1, false, 0.4, 5.6), T(x + Math.cos(a) * d, y + 0.004, z + Math.sin(a) * d, 0, r() * 6, 0)); if (r() < 0.5) B.add({ fol: 'flower', flowerCol: 0xf0b8d0, snow: false }, new THREE.ConeGeometry(0.018 * s, 0.025 * s, 5), T(x + Math.cos(a) * d, y + 0.02, z + Math.sin(a) * d)); }
}
// 火山土：烧焦的树、发光的红晶
export function charTree(B, x, y, z, r, s = 1) { deadTree(B, x, y, z, r, s * 0.9, C.char); }
export function crystals(B, x, y, z, r, s = 1) {
	for (let i = 0; i < 4; i++) { const a = r() * 6.28, h = (0.08 + r() * 0.1) * s; B.add({ col: C.crystal, emi: true }, new THREE.ConeGeometry(0.02 * s, h, 4), T(x + Math.cos(a) * 0.04 * s, y + h / 2, z + Math.sin(a) * 0.04 * s, Math.sin(a) * 0.3, r(), -Math.cos(a) * 0.3)); }
	B.add(C.ash, jitter(new THREE.DodecahedronGeometry(0.05 * s, 0), 0.01, x), T(x, y + 0.02, z, 0, 0, 0, 1, 0.6, 1));
}
// 异化（外神遗骸附近）：眼花、触须、骨拱
export function eyeFlower(B, x, y, z, r, s = 1) {
	for (let i = 0; i < 3; i++) {
		const a = r() * 6.28, d = r() * 0.1 * s, h = (0.12 + r() * 0.12) * s, fx = x + Math.cos(a) * d, fz = z + Math.sin(a) * d;
		B.add(C.corrupt, new THREE.CylinderGeometry(0.006, 0.01, h, 4), T(fx, y + h / 2, fz));
		B.add({ col: C.eye_white, emi: true }, new THREE.SphereGeometry(0.025 * s, 8, 6), T(fx, y + h + 0.02 * s, fz));
		B.add({ col: C.eye_iris, emi: true }, new THREE.SphereGeometry(0.014 * s, 6, 4), T(fx + Math.cos(a) * 0.015 * s, y + h + 0.022 * s, fz + Math.sin(a) * 0.015 * s));
	}
}
export function tentacle(B, x, y, z, r, s = 1) {
	const a = r() * 6.28, pts = [];
	for (let i = 0; i <= 6; i++) { const t = i / 6; pts.push(new THREE.Vector3(x + Math.cos(a) * t * 0.12 * s + Math.sin(t * 5) * 0.03 * s, y + t * 0.32 * s, z + Math.sin(a) * t * 0.12 * s)); }
	const curve = new THREE.CatmullRomCurve3(pts), g = new THREE.TubeGeometry(curve, 10, 0.02 * s, 5);
	const p = g.attributes.position; for (let i = 0; i < p.count; i++) { const t = Math.floor(i / 6) / 10, cx = curve.getPoint(Math.min(t, 1)); p.setXYZ(i, cx.x + (p.getX(i) - cx.x) * (1 - t * 0.85), p.getY(i), cx.z + (p.getZ(i) - cx.z) * (1 - t * 0.85)); }
	g.computeVertexNormals();
	B.add(C.corrupt, g);
}
// 海：珊瑚、海草（水面以下）
export function coral(B, x, y, z, r, s = 1) {
	for (let i = 0; i < 5; i++) { const a = r() * 6.28, d = r() * 0.15 * s, h = (0.06 + r() * 0.08) * s; B.add({ col: r() < 0.5 ? C.coral_pink : C.coral_org, snow: false }, new THREE.CylinderGeometry(0.008 * s, 0.015 * s, h, 4), T(x + Math.cos(a) * d, y + h / 2, z + Math.sin(a) * d, (r() - .5) * 0.6, 0, (r() - .5) * 0.6)); }
}
// 麦田（改良）：一行行麦丛，冬天藏起来只剩土垄
export function wheatRow(B, x, y, z, r, len = 1.2) {
	for (let t = -len / 2; t <= len / 2; t += 0.08) grass(B, x + t, y, z + (r() - .5) * 0.02, r, 'wheat', 0.9, 4);
}
