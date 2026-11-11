// C3-9 第一批共用的小件（清单 DevDocs/5-Flow/Plans/2.0落地方案/C3-模型清单.md）。只给 c3_lines.mjs、c3_homelook.mjs 用。
// 颜色照 style/kit.mjs 的调色板；这里只补蒸汽档要的铁、铆钉、玻璃。
import { THREE, C, T, jitter, halo, plight } from './style/kit.mjs';

export const IRON = 0x34303c, IRON_LT = 0x565062, RIVET = 0x7a7284, DARKWOOD = 0x2e1a24;
export const BRICK = [0x8e2a2e, 0x6e1f26, 0xa63838];
// 玻璃：白天淡青，夜里透出灯光（预览页按 userData.glass 调自发光；进 UE 时写窗光的动画标记）
export const GLASS_UD = { col: 0x9ed4d8, glass: true, snow: false };

// 两点之间一根方木 / 铁杆
export function beam(B, ud, a, b, t = 0.02, t2 = t) {
	const va = new THREE.Vector3(a[0], a[1], a[2]), vb = new THREE.Vector3(b[0], b[1], b[2]), d = vb.clone().sub(va), len = d.length();
	const q = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(1, 0, 0), d.clone().normalize());
	B.add(ud, new THREE.BoxGeometry(len, t, t2), new THREE.Matrix4().compose(va.add(vb).multiplyScalar(0.5), q, new THREE.Vector3(1, 1, 1)));
}
// 挂灯：灯罩发光 + 光晕；light = true 再加一盏点光源（一座楼最多一两盏，点光源多了拖慢着色器）
export function lamp(B, g, x, y, z, col = 0xffc070, k = 1, light = false, kind = 'lamp') {
	B.add(DARKWOOD, new THREE.CylinderGeometry(0.012 * k, 0.016 * k, 0.012 * k, 6), T(x, y - 0.026 * k, z));
	B.add({ col, emi: true }, new THREE.CylinderGeometry(0.018 * k, 0.018 * k, 0.04 * k, 6), T(x, y, z));
	B.add(DARKWOOD, new THREE.ConeGeometry(0.024 * k, 0.022 * k, 6), T(x, y + 0.031 * k, z));
	const h = halo(col, 0.3 * k, kind); h.position.set(x, y, z); g.add(h);
	if (light) { const l = plight(col, 0.6 * k, 2.2 * k); l.position.set(x, y + 0.02, z + 0.06); g.add(l); }
}
// 静止的几团烟 / 汽（不飘；进 UE 再换成粒子）。userData.smoke：预览页量高度时不算它
export function puffs(B, x, y, z, n, seed, col = 0xd2cbd8, k = 1) {
	for (let i = 0; i < n; i++) {
		const s = (0.045 + i * 0.02) * k, ox = Math.sin(seed * 3.1 + i * 1.7) * 0.03 * i * k, oz = Math.cos(seed * 2.3 + i * 2.1) * 0.02 * i * k;
		B.add({ col: i % 2 ? col : new THREE.Color(col).multiplyScalar(0.9).getHex(), snow: false, smoke: true }, jitter(new THREE.IcosahedronGeometry(s, 1), s * 0.22, seed + i), T(x + ox, y + s * 0.8 + i * 0.07 * k, z + oz));
	}
}
// 沿点列的管子，半径从 r0 渐变到 r1（触须、弯管）；返回曲线，好在上面摆吸盘、法兰
export function taperTube(B, ud, pts, r0, r1 = r0, seg = 28, rad = 6) {
	const curve = new THREE.CatmullRomCurve3(pts.map(p => new THREE.Vector3(p[0], p[1], p[2])));
	const geo = new THREE.TubeGeometry(curve, seg, 1, rad), p = geo.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = Math.min(1, Math.floor(i / (rad + 1)) / seg), c = curve.getPointAt(t), k = r0 + (r1 - r0) * t;
		p.setXYZ(i, c.x + (p.getX(i) - c.x) * k, c.y + (p.getY(i) - c.y) * k, c.z + (p.getZ(i) - c.z) * k);
	}
	geo.computeVertexNormals(); B.add(ud, geo);
	return curve;
}
// 触须：管子 + 一排吸盘
export function tentacle(B, col, pts, r0, r1 = r0 * 0.15, seg = 30) {
	const curve = taperTube(B, col, pts, r0, r1, seg, 7), lt = new THREE.Color(col).multiplyScalar(1.5).getHex();
	for (let i = 1; i < 9; i++) { const t = i / 10, c = curve.getPointAt(t), k = r0 + (r1 - r0) * t; B.add(lt, new THREE.SphereGeometry(k * 0.42, 5, 4), T(c.x, c.y, c.z + k * 0.8)); }
}
// 多边形棱柱：pts 是世界 (x, z) 的一圈点，从 y0 到 y1；o.jit 抖顶点（巨石），o.m 外加的变换（倾斜、转）
export function prism(B, ud, pts, y0, y1, o = {}) {
	const sh = new THREE.Shape(pts.map(([x, z]) => new THREE.Vector2(x, -z)));
	let geo = new THREE.ExtrudeGeometry(sh, { depth: y1 - y0, bevelEnabled: false });
	geo.rotateX(-Math.PI / 2).translate(0, y0, 0);
	if (o.jit) geo = jitter(geo, o.jit, o.seed ?? 1);
	B.add(ud, geo, o.m);
}
// 铆钉铁箍：圆筒外面 n 道
export function hoops(B, x, y0, z, r, h, n, col = IRON, t = 0.009) {
	for (let i = 0; i < n; i++) B.add(col, new THREE.TorusGeometry(r + 0.003, t, 4, 18), T(x, y0 + h * (i + 0.5) / n, z, Math.PI / 2, 0, 0));
}
// 铁烟囱：细高铁管、铁箍、外翻的口，口里红光
export function ironStack(B, g, x, y, z, h, r = 0.045) {
	B.add(IRON, new THREE.CylinderGeometry(r, r * 1.15, h, 10), T(x, y + h / 2, z));
	hoops(B, x, y, z, r * 1.06, h, 4, IRON_LT, 0.007);
	B.add(IRON_LT, new THREE.CylinderGeometry(r * 1.5, r * 1.05, 0.05, 10), T(x, y + h + 0.025, z));
	B.add({ col: C.ember, emi: true }, new THREE.CylinderGeometry(r, r, 0.008, 10), T(x, y + h + 0.05, z));
	const hl = halo(C.ember, 0.3, 'beacon'); hl.position.set(x, y + h + 0.07, z); g.add(hl);
}
// 平面着色：棱柱、方锥这类要棱角分明的件，先抖顶点、再拆成不共用顶点的面
export function flat(geo) { const g = geo.index ? geo.toNonIndexed() : geo; g.computeVertexNormals(); return g; }
