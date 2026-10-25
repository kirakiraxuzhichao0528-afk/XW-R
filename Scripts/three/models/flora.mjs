// 地块装饰的生成零件（地图美术重做 R-6）：树、灌木、草、花、石、沙丘、草墩、蕨、枯木、玄武岩柱、浮冰。
// 咩咩配色：林子以暗绿为底、点几簇祭红与暗紫；树冠、草叶打枝叶标记（会随风摆，点格子时一阵沙沙），树下埋一个落叶发射点。
// 尺寸照旧的地貌装饰（树 35 ~ 55 厘米、组最高 60，A1-07）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo } from './relics.mjs';

const pick = (r, a) => a[Math.floor(r() * a.length) % a.length];
const leafFlex = (y0, h) => (x, y) => THREE.MathUtils.clamp((y - y0) / h, 0, 1);

/** 阔叶树：带根的干、几根枝、一团团树冠（ico 细分 1，抖动）；shape：round 圆冠 / oval 高椭圆 / wide 伞形 */
export function broadleaf(seed, h, { cols = ['jungle', 'karst_green', 'pine'], accent = 'cult_red', accentChance = 0.18, trunk = 'wood_dark', shape = 'round', x = 0, z = 0, roots = true } = {}) {
	const r = rng(seed);
	const parts = [];
	const top = [x + r.range(-2, 2), h * 0.62, z + r.range(-2, 2)];
	parts.push(part(taperGeo([[x, -1, z], [x + r.range(-1.5, 1.5), h * 0.3, z + r.range(-1.5, 1.5)], top], h * 0.065, h * 0.03, 10, 6), (c, f) => (f % 5 ? trunk : 'ink')));
	if (roots) { for (let k = 0; k < 4; k++) { const a = k * 1.57 + r(); parts.push(part(taperGeo([[x + Math.cos(a) * h * 0.04, h * 0.06, z + Math.sin(a) * h * 0.04], [x + Math.cos(a) * h * 0.12, 0.2, z + Math.sin(a) * h * 0.12]], h * 0.03, h * 0.008, 4, 4), trunk)); } }
	const n = shape === 'wide' ? 9 : 7;
	const crownY = shape === 'oval' ? h * 0.7 : shape === 'wide' ? h * 0.82 : h * 0.72;
	const spread = shape === 'wide' ? h * 0.34 : shape === 'oval' ? h * 0.14 : h * 0.2;
	for (let k = 0; k < 3; k++) { const a = k * 2.1 + r(); parts.push(part(taperGeo([top, [top[0] + Math.cos(a) * spread * 0.7, crownY - h * 0.04, top[2] + Math.sin(a) * spread * 0.7]], h * 0.025, h * 0.01, 4, 4), trunk)); }
	for (let k = 0; k < n; k++) {
		const a = r() * Math.PI * 2, d = r.range(0, spread);
		const s = h * (shape === 'oval' ? r.range(0.14, 0.2) : r.range(0.15, 0.22));
		const col = r() < accentChance ? accent : pick(r, cols);
		const yy = crownY + r.range(-h * 0.08, h * 0.12) * (shape === 'oval' ? 2 : 1);
		parts.push(anim(part(wobble(place(ico(s, 1), { x: x + Math.cos(a) * d, y: yy, z: z + Math.sin(a) * d, sy: shape === 'wide' ? 0.55 : 0.8 }), s * 0.12, 0.25, seed + k, 0.3), (c, f) => (f % 9 === 0 ? 'ink_light' : col)), 'foliage', leafFlex(h * 0.45, h * 0.6)));
	}
	parts.push(marker('leaves', x, crownY, z));
	return merge(parts);
}

/** 针叶树：干 + 一层层下垂的针叶伞（边缘锯齿），可积雪 */
export function conifer(seed, h, { cols = ['pine', 'pine_dark'], snow = false, layers = 6, width = 0.3, x = 0, z = 0, lean = 0 } = {}) {
	const r = rng(seed);
	const parts = [part(taperGeo([[x, -1, z], [x + lean * 0.5, h * 0.5, z], [x + lean, h * 0.98, z]], h * 0.045, h * 0.012, 6, 5), 'wood_dark')];
	for (let k = 0; k < layers; k++) {
		const t = k / layers, y = h * (0.2 + t * 0.72), rad = h * width * (1 - t * 0.8);
		const g = new THREE.ConeGeometry(rad, h * 0.26, 9, 1, true);
		const p = g.attributes.position;
		for (let i = 0; i < p.count; i++) { if (p.getY(i) < 0) { p.setY(i, p.getY(i) - Math.abs(Math.sin(Math.atan2(p.getZ(i), p.getX(i)) * 4.5)) * h * 0.03); } }
		g.rotateY(k * 0.5 + r()); g.translate(x + lean * (0.2 + t * 0.8), y + h * 0.1, z);
		parts.push(anim(part(g, (c, f) => (f % 7 === 0 ? 'violet_dark' : cols[(k + f) % cols.length])), 'foliage', leafFlex(h * 0.1, h)));
		if (snow) { const s = new THREE.ConeGeometry(rad * 0.7, h * 0.1, 9, 1, true); s.rotateY(k * 0.5); s.translate(x + lean * (0.2 + t * 0.8), y + h * 0.2, z); parts.push(anim(part(s, 'snow'), 'foliage', leafFlex(h * 0.1, h))); }
	}
	return merge(parts);
}

/** 棕榈：弯干（一节节）+ 一圈垂下的羽叶 + 一串果 */
export function palm(seed, h, { lean = 8, x = 0, z = 0 } = {}) {
	const r = rng(seed);
	const a0 = r() * Math.PI * 2, lx = Math.cos(a0) * lean, lz = Math.sin(a0) * lean;
	const pts = [[x, -1, z], [x + lx * 0.3, h * 0.5, z + lz * 0.3], [x + lx, h, z + lz]];
	const parts = [part(taperGeo(pts, h * 0.04, h * 0.028, 10, 6), (c, f) => (Math.floor(f / 12) % 2 ? 'palm_trunk' : 'wood'))];
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2 + r(); parts.push(anim(part(taperGeo([[x + lx, h, z + lz], [x + lx + Math.cos(a) * h * 0.2, h * 1.06, z + lz + Math.sin(a) * h * 0.2], [x + lx + Math.cos(a) * h * 0.36, h * 0.84, z + lz + Math.sin(a) * h * 0.36]], h * 0.05, h * 0.006, 6, 3), k % 2 ? 'palm' : 'palm_dark'), 'foliage', 1)); }
	for (let k = 0; k < 4; k++) { parts.push(part(place(ico(h * 0.025, 0), { x: x + lx + r.range(-1, 1), y: h * 0.96, z: z + lz + r.range(-1, 1) }), 'date')); }
	return merge(parts);
}

/** 灌木：几团圆鼓的叶团（会摆），点几朵花 */
export function bush(seed, rad, { cols = ['bush', 'bush_light', 'karst_green'], flowers = null, x = 0, z = 0 } = {}) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < 5; k++) { const a = r() * Math.PI * 2, d = r.range(0, rad * 0.5), s = rad * r.range(0.45, 0.7); parts.push(anim(part(wobble(place(ico(s, 1), { x: x + Math.cos(a) * d, y: s * 0.6, z: z + Math.sin(a) * d, sy: 0.75 }), s * 0.12, 0.3, seed + k, 0.3), pick(r, cols)), 'foliage', leafFlex(0, rad * 1.2))); }
	if (flowers) { for (let k = 0; k < 6; k++) { const a = r() * Math.PI * 2; parts.push(anim(part(place(ico(rad * 0.08, 0), { x: x + Math.cos(a) * rad * 0.7, y: rad * r.range(0.6, 1), z: z + Math.sin(a) * rad * 0.7 }), flowers), 'foliage', 1)); } }
	return merge(parts);
}

/** 草丛：一簇细长的草叶（会摆） */
export function grass(seed, x, z, h, { n = 7, cols = ['grass', 'grass_dark', 'grass_light'], spread = 3 } = {}) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) { const hh = h * r.range(0.6, 1.1); const g = new THREE.ConeGeometry(0.45 + h * 0.025, hh, 3); g.translate(0, hh / 2, 0); place(g, { x: x + r.range(-spread, spread), z: z + r.range(-spread, spread), rx: r.range(-0.35, 0.35), rz: r.range(-0.35, 0.35) }); parts.push(anim(part(g, pick(r, cols)), 'foliage', 'height')); }
	return merge(parts);
}

/** 花：五瓣小圆片 + 花心（会摆） */
export function flower(x, z, h, col, center = 'gold') {
	const parts = [anim(part(place(new THREE.CylinderGeometry(0.2, 0.25, h, 4), { x, y: h / 2, z }), 'grass_dark'), 'foliage', 'height')];
	for (let i = 0; i < 5; i++) { const b = (i / 5) * Math.PI * 2; parts.push(anim(part(place(new THREE.CircleGeometry(0.9, 5), { x: x + Math.cos(b) * 0.8, y: h + 0.3, z: z + Math.sin(b) * 0.8, rx: -Math.PI / 2 + 0.3 }), col), 'foliage', 1)); }
	parts.push(anim(part(place(ico(0.45, 0), { x, y: h + 0.5, z }), center), 'foliage', 1));
	return merge(parts);
}

/** 石组：几块圆钝的石头（不做尖峰，A1-07），顶面长苔 / 地衣 / 积雪 */
export function rocks(seed, n, size, { cols = ['granite', 'granite_dark'], top = 'moss', topChance = 0.6, x = 0, z = 0, spread = 1 } = {}) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) {
		const s = size * (k === 0 ? 1 : r.range(0.35, 0.7)), a = r() * Math.PI * 2, d = k === 0 ? 0 : r.range(size * 0.7, size * 1.4) * spread;
		const xx = x + Math.cos(a) * d, zz = z + Math.sin(a) * d;
		const hasTop = r() < topChance;
		parts.push(part(wobble(place(new THREE.IcosahedronGeometry(s, 2), { x: xx, y: s * 0.3, z: zz, sy: 0.68, ry: r() * 3 }), s * 0.13, 0.12 / Math.max(0.5, size / 10), seed + k, 0.3), (c, f) => (hasTop && c.y > s * 0.62 ? (f % 3 ? top : pick(r, cols)) : f % 4 ? cols[0] : cols[1 % cols.length])));
	}
	return merge(parts);
}

/** 枯树：扭的干、几根秃枝 */
export function deadTree(seed, h, { col = 'dead_wood', x = 0, z = 0 } = {}) {
	const r = rng(seed);
	const parts = [part(taperGeo([[x, -1, z], [x + r.range(-2, 2), h * 0.5, z + r.range(-2, 2)], [x + r.range(-3, 3), h, z + r.range(-3, 3)]], h * 0.06, h * 0.015, 8, 5), col)];
	for (let k = 0; k < 5; k++) { const a = r() * Math.PI * 2, yy = h * r.range(0.4, 0.85); parts.push(part(taperGeo([[x, yy, z], [x + Math.cos(a) * h * 0.18, yy + h * 0.12, z + Math.sin(a) * h * 0.18], [x + Math.cos(a) * h * 0.3, yy + h * 0.08, z + Math.sin(a) * h * 0.3]], h * 0.025, h * 0.006, 4, 4), col)); }
	return merge(parts);
}

/** 板根大树（雨林）：粗干、一圈板状的根、伞形大冠、垂下的藤 */
export function buttressTree(seed, h, { x = 0, z = 0 } = {}) {
	const r = rng(seed);
	const parts = [part(taperGeo([[x, -1, z], [x, h * 0.5, z], [x + r.range(-2, 2), h * 0.78, z]], h * 0.06, h * 0.04, 8, 7), 'bark_pale')];
	for (let k = 0; k < 5; k++) { const a = (k / 5) * Math.PI * 2 + r(); const fin = new THREE.BufferGeometry(); const p = [x, 0, z, x + Math.cos(a) * h * 0.18, 0, z + Math.sin(a) * h * 0.18, x + Math.cos(a) * h * 0.03, h * 0.22, z + Math.sin(a) * h * 0.03]; fin.setAttribute('position', new THREE.Float32BufferAttribute([...p, p[0], p[1], p[2], p[6], p[7], p[8], p[3], p[4], p[5]], 3)); parts.push(part(fin, 'bark_pale')); }
	for (let k = 0; k < 8; k++) { const a = r() * Math.PI * 2, d = r.range(0, h * 0.3), s = h * r.range(0.14, 0.2); parts.push(anim(part(wobble(place(ico(s, 1), { x: x + Math.cos(a) * d, y: h * r.range(0.8, 0.92), z: z + Math.sin(a) * d, sy: 0.5 }), s * 0.12, 0.25, k, 0.3), pick(r, ['jungle', 'jungle_dark', 'jungle_light'])), 'foliage', leafFlex(h * 0.6, h * 0.4))); }
	for (let k = 0; k < 5; k++) { const a = r() * Math.PI * 2, d = r.range(h * 0.1, h * 0.3); parts.push(anim(part(taperGeo([[x + Math.cos(a) * d, h * 0.8, z + Math.sin(a) * d], [x + Math.cos(a) * d, h * 0.5, z + Math.sin(a) * d + 1], [x + Math.cos(a) * d + 1, h * 0.3, z + Math.sin(a) * d]], 0.5, 0.2, 5, 3), 'vine'), 'foliage', (xx, y) => THREE.MathUtils.clamp((h * 0.8 - y) / (h * 0.5), 0, 1))); }
	parts.push(marker('leaves', x, h * 0.8, z));
	return merge(parts);
}

/** 柏树（地中海、温带）：细高火焰形树冠 */
export function cypress(seed, h, { x = 0, z = 0 } = {}) {
	return merge([part(taperGeo([[x, -1, z], [x, h * 0.3, z]], h * 0.04, h * 0.03, 3, 5), 'wood_dark'), anim(part(wobble(place(new THREE.SphereGeometry(h * 0.16, 10, 8), { x, y: h * 0.55, z, sy: 2.8 }), h * 0.02, 0.3, seed, 0.3), (c, f) => (f % 5 ? 'cypress' : 'pine_dark')), 'foliage', leafFlex(h * 0.2, h * 0.8))]);
}

/** 蕨：一丛扇形羽叶 */
export function fern(seed, x, z, s) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < 7; k++) { const a = (k / 7) * Math.PI * 2 + r(); parts.push(anim(part(taperGeo([[x, 0, z], [x + Math.cos(a) * s * 0.5, s * 0.6, z + Math.sin(a) * s * 0.5], [x + Math.cos(a) * s, s * 0.3, z + Math.sin(a) * s]], s * 0.14, s * 0.02, 6, 3), k % 2 ? 'fern' : 'fern_dark'), 'foliage', 1)); }
	return merge(parts);
}

/** 沙丘：圆鼓的沙包，表面一道道风纹 */
export function dune(seed, len, h, { x = 0, z = 0, ry = 0 } = {}) {
	const g = new THREE.SphereGeometry(1, 20, 8, 0, Math.PI * 2, 0, Math.PI / 2);
	g.scale(len / 2, h, len / 3.2);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) { p.setY(i, p.getY(i) * (1 - 0.35 * Math.max(0, p.getX(i) / (len / 2)))); }
	g.rotateY(ry); g.translate(x, -0.5, z);
	return part(g, (c, f) => (Math.floor((c.x * 0.8 + c.z * 0.3 + 400) / 3) % 3 === 0 ? 'sand_dark' : 'sand_light'));
}

/** 玄武岩柱：一簇六棱柱，高低不一 */
export function basaltCluster(seed, rad, hmax, { x = 0, z = 0 } = {}) {
	const r = rng(seed);
	const parts = [];
	for (let j = -3; j <= 3; j++) { for (let i = -3; i <= 3; i++) { const xx = i * 4.4 + (j % 2 ? 2.2 : 0), zz = j * 3.8; if (Math.hypot(xx, zz) > rad) { continue; } const h = hmax * (1 - Math.hypot(xx, zz) / (rad * 1.4)) * r.range(0.7, 1); parts.push(part(place(new THREE.CylinderGeometry(2.4, 2.4, h, 6), { x: x + xx, y: h / 2 - 1, z: z + zz }), (c) => (c.y > h - 1.4 ? 'rock_ash' : r() < 0.5 ? 'basalt' : 'ink_light'))); } }
	return merge(parts);
}

/** 浮冰：几块平冰（顶面白、侧面浅蓝、有裂缝），以水面 y = 0 */
export function iceFloe(seed, size, { x = 0, z = 0 } = {}) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < 4; k++) {
		const s = size * (k ? r.range(0.3, 0.55) : 1), a = r() * Math.PI * 2, d = k ? size * r.range(0.8, 1.4) : 0;
		const sh = new THREE.Shape(); const n = 7;
		for (let i = 0; i <= n; i++) { const b = (i / n) * Math.PI * 2, rr = s * r.range(0.7, 1); i ? sh.lineTo(Math.cos(b) * rr, Math.sin(b) * rr) : sh.moveTo(Math.cos(b) * rr, Math.sin(b) * rr); }
		const g = new THREE.ExtrudeGeometry(sh, { depth: 4, bevelEnabled: true, bevelThickness: 0.8, bevelSize: 0.8, bevelSegments: 1 });
		g.rotateX(-Math.PI / 2); g.translate(x + Math.cos(a) * d, -2, z + Math.sin(a) * d);
		parts.push(part(g, (c) => (c.y > 1.5 ? 'ice_top' : 'ice_side')));
	}
	return merge(parts);
}

export { pick, leafFlex };
