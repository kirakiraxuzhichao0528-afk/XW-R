// 成组单体（低模地图美术 M-3e；美术总纲 A1-07：地表干净、装饰成组，组最高 60 厘米、石头组圆钝不做尖峰；A1-11 主色）。
// 参照《文明6》（去掉地面噪点、树做成有辨识度的单体）与 KayKit 六边形包（成组的树丛、单块石头）。
// 每种地形几种组，MapDecor.csv 的 Ground 行每格摆 1 ~ 3 组（丘陵最多 1 组、山脉不放）。原点在组中心、底部贴地。
import { THREE, part, place, merge, wobble, bend, beam, rng } from '../lib.mjs';

const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);
// 上半边亮、下半边暗的一团（树冠、灌木）
const blob = (g, cy, lo, hi) => part(g, (c) => (c.y > cy ? hi : lo));

export function bushAt(r, x, z, s, lo = 'bush', hi = 'bush_light') {
	const g = wobble(place(ico(s), { x, y: s * 0.75, z, sy: 0.85 }), s * 0.12, 0.2, Math.floor(r() * 999), 0.4);
	return blob(g, s * 0.9, lo, hi);
}

export function boulder(r, x, z, s, cols) {
	const g = wobble(place(ico(s, 1), { x, y: s * 0.45, z, sy: 0.7, ry: r() * Math.PI }), s * 0.15, 0.15, Math.floor(r() * 999), 0.3);
	return part(g, (c, f) => cols[f % cols.length]);
}

export function tufts(r, cx, cz, radius, n, h, cols) {
	const parts = [];
	for (let i = 0; i < n; i++) {
		const a = r() * Math.PI * 2, d = radius * Math.sqrt(r());
		const bh = h * r.range(0.6, 1.0);
		const g = new THREE.ConeGeometry(r.range(1.2, 1.7), bh, 3, 2);
		place(g, { y: bh / 2 - 1, ry: r() * Math.PI });
		bend(g, Math.cos(a) * bh * 0.3, Math.sin(a) * bh * 0.3, bh);
		parts.push(part(place(g, { x: cx + Math.cos(a) * d, z: cz + Math.sin(a) * d }), cols[Math.floor(r() * cols.length)]));
	}
	return parts;
}

// ---------- 草原 ----------
function grassBushes(seed) {
	const r = rng(seed);
	const parts = [];
	const n = 4;
	for (let i = 0; i < n; i++) {
		const a = (i / n) * Math.PI * 2 + r.range(-0.4, 0.4), d = i ? r.range(10, 16) : 0;
		parts.push(bushAt(r, Math.cos(a) * d, Math.sin(a) * d, r.range(9, 13)));
	}
	parts.push(...tufts(r, 0, 0, 22, 10, 9, ['grass', 'grass_dark']));
	return merge(parts);
}

function grassTree(seed) {
	const r = rng(seed);
	const parts = [part(place(new THREE.CylinderGeometry(1.8, 2.6, 26, 6), { y: 13 }), 'wood')];
	parts.push(blob(wobble(place(ico(15), { y: 38, sy: 0.85 }), 2, 0.12, seed, 0.4), 40, 'leaf_dark', 'bush'));
	parts.push(blob(wobble(place(ico(10), { x: 8, y: 46, z: -4 }), 1.5, 0.15, seed + 1, 0.4), 46, 'bush', 'bush_light'));
	parts.push(blob(wobble(place(ico(9), { x: -8, y: 44, z: 5 }), 1.5, 0.15, seed + 2, 0.4), 44, 'bush', 'bush_light'));
	parts.push(bushAt(r, 18, 6, 8), bushAt(r, -15, 12, 7));
	parts.push(...tufts(r, 0, 0, 24, 8, 8, ['grass', 'grass_dark']));
	return merge(parts);
}

function grassFlowers(seed) {
	const r = rng(seed);
	const parts = [];
	for (let i = 0; i < 6; i++) {        // 一片矮绿叶垫
		parts.push(part(place(ico(r.range(5, 7), 1), { x: r.range(-14, 14), y: 0.8, z: r.range(-12, 12), sy: 0.3 }), i % 2 ? 'clover' : 'grass'));
	}
	const cols = ['flower_white', 'flower_yellow', 'flower_red', 'flower_white', 'flower_yellow'];
	for (let i = 0; i < 16; i++) {
		const x = r.range(-17, 17), z = r.range(-14, 14), h = r.range(5, 10);
		parts.push(part(place(new THREE.ConeGeometry(0.6, h, 3), { x, y: h / 2 - 1, z }), 'grass_dark'));
		parts.push(part(place(ico(r.range(1.6, 2.3), 0), { x, y: h, z }), cols[i % cols.length]));
	}
	return merge(parts);
}

// ---------- 平原 ----------
function plainsTallGrass(seed) {
	const r = rng(seed);
	return merge(tufts(r, 0, 0, 30, 46, 15, ['dry_grass', 'dry_grass', 'dry_grass_light', 'dry_grass_dark']));
}

function plainsAcacia(seed) {
	const r = rng(seed);
	const parts = [];
	parts.push(part(place(new THREE.CylinderGeometry(1.6, 2.4, 30, 6), { y: 15, rz: 0.12 }), 'wood'));
	parts.push(part(place(new THREE.CylinderGeometry(1.0, 1.4, 14, 5), { x: 4, y: 33, rz: -0.6 }), 'wood'));
	parts.push(part(place(new THREE.CylinderGeometry(1.0, 1.4, 14, 5), { x: -2, y: 33, z: 3, rz: 0.5, rx: 0.3 }), 'wood'));
	const crown = wobble(place(new THREE.CylinderGeometry(22, 18, 7, 9, 1), { y: 44 }), 2.2, 0.12, seed, 0.3);
	parts.push(part(crown, (c) => (c.y > 46 ? 'acacia' : 'leaf_dark')));
	parts.push(...tufts(r, 0, 0, 18, 10, 12, ['dry_grass', 'dry_grass_light']));
	return merge(parts);
}

function plainsStones(seed) {
	const r = rng(seed);
	const parts = [boulder(r, 0, 0, 11, ['pebble', 'pebble_light']), boulder(r, 15, 6, 8, ['pebble_light', 'pebble']), boulder(r, -8, 12, 6, ['pebble'])];
	parts.push(...tufts(r, 2, 4, 20, 12, 11, ['dry_grass', 'dry_grass_light', 'grass']));
	return merge(parts);
}

// ---------- 沙漠 ----------
function desertRocks(seed) {
	const r = rng(seed);
	return merge([boulder(r, 0, 0, 16, ['sandstone', 'sandstone_dark']), boulder(r, 20, 8, 11, ['sandstone_dark', 'sandstone']), boulder(r, -14, 14, 8, ['sandstone'])]);
}

// 柽柳：一丛向外张开的细枝，枝上灰绿的羽状叶团，顶上淡红花穗
function tamariskShrub(r, x, z, h) {
	const parts = [];
	const n = 6;
	for (let i = 0; i < n; i++) {
		const a = (i / n) * Math.PI * 2 + r.range(-0.3, 0.3), lean = r.range(0.25, 0.45);
		const top = [x + Math.cos(a) * h * lean, h * r.range(0.6, 0.8), z + Math.sin(a) * h * lean];
		parts.push(part(beam([x, 0, z], top, 1.0, 1.0), 'twig'));
		const fol = wobble(place(ico(h * 0.16, 1), { x: top[0], y: top[1] + h * 0.05, z: top[2], sy: 1.5 }), h * 0.03, 0.2, Math.floor(r() * 999), 0.4);
		parts.push(part(fol, (c, f) => (c.y > top[1] + h * 0.22 && f % 2 ? 'tamarisk_pink' : 'tamarisk')));
	}
	const core = wobble(place(ico(h * 0.2, 1), { x, y: h * 0.75, z, sy: 1.6 }), h * 0.03, 0.2, Math.floor(r() * 999), 0.4);
	parts.push(part(core, (c, f) => (c.y > h * 0.98 && f % 2 ? 'tamarisk_pink' : 'tamarisk')));
	return parts;
}

function desertTamarisk(seed) {
	const r = rng(seed);
	return merge([...tamariskShrub(r, 0, 0, 34), ...tamariskShrub(r, 20, 8, 24), boulder(r, -14, 10, 5, ['sandstone_dark', 'sandstone'])]);
}

// 骆驼刺：贴地的垫状矮丛，四周支出细刺
function camelThorn(r, x, z, s) {
	const parts = [part(wobble(place(ico(s, 1), { x, y: s * 0.35, z, sy: 0.55 }), s * 0.15, 0.25, Math.floor(r() * 999), 0.3), (c, f) => (f % 3 ? 'thorn' : 'dry_grass_dark'))];
	for (let k = 0; k < 7; k++) {
		const a = r() * Math.PI * 2, len = s * 0.5;
		const b = [x + Math.cos(a) * s * 0.7, s * r.range(0.3, 0.6), z + Math.sin(a) * s * 0.7];
		parts.push(part(beam(b, [b[0] + Math.cos(a) * len, b[1] + r.range(0, 3), b[2] + Math.sin(a) * len], 0.5, 0.5), 'twig'));
	}
	return parts;
}

function desertCamelThorn(seed) {
	const r = rng(seed);
	const parts = [];
	for (const [x, z, s] of [[0, 0, 8], [14, 6, 6.5], [-10, 10, 6], [6, -12, 5], [-16, -6, 4.5], [20, -8, 4]]) { parts.push(...camelThorn(r, x, z, s)); }
	parts.push(boulder(r, 4, 14, 4, ['pebble', 'sandstone']));
	return merge(parts);
}

// 梭梭：长在小沙包上的虬曲小树，枝条弯折，叶是一簇簇下垂的绿细枝
function saxaulTree(r, x, z, h) {
	const parts = [];
	const mound = wobble(place(ico(h * 0.35, 1), { x, y: 0, z, sy: 0.4 }), h * 0.04, 0.15, Math.floor(r() * 999), 0.2);
	parts.push(part(mound, (c) => (c.y > h * 0.08 ? 'sand_light' : 'sand_dark')));
	const p0 = [x, 0, z], p1 = [x + r.range(-3, 3), h * 0.35, z + r.range(-3, 3)];
	parts.push(part(beam(p0, p1, 2.6, 2.6), 'dead_wood'));
	for (let i = 0; i < 4; i++) {
		const a = (i / 4) * Math.PI * 2 + r.range(-0.4, 0.4);
		const mid = [p1[0] + Math.cos(a) * h * 0.18, h * r.range(0.5, 0.6), p1[2] + Math.sin(a) * h * 0.18];
		const tip = [mid[0] + Math.cos(a + 0.6) * h * 0.14, h * r.range(0.72, 0.82), mid[2] + Math.sin(a + 0.6) * h * 0.14];
		parts.push(part(beam(p1, mid, 1.5, 1.5), 'dead_wood'), part(beam(mid, tip, 1.0, 1.0), 'twig'));
		const fol = wobble(place(ico(h * 0.15, 1), { x: tip[0], y: tip[1], z: tip[2], sy: 0.75 }), h * 0.04, 0.25, Math.floor(r() * 999), 0.4);
		parts.push(part(fol, (c) => (c.y > tip[1] ? 'saxaul' : 'leaf_dark')));
	}
	return parts;
}

function desertSaxaul(seed) {
	const r = rng(seed);
	return merge([...saxaulTree(r, 0, 0, 40), ...saxaulTree(r, 18, 10, 24)]);
}

function desertDune(seed) {
	const prof = [[0.001, 0], [1, 0], [0.75, 0.45], [0.4, 0.85], [0.001, 1]].map(([a, b]) => new THREE.Vector2(a, b));
	const g = new THREE.LatheGeometry(prof, 12);
	place(g, { sx: 34, sy: 12, sz: 22 });
	wobble(g, 3, 0.06, seed, 0.2);
	return merge([part(g, (c) => (c.y > 7 ? 'sand_light' : 'sand_dark'))]);
}

// ---------- 苔原 ----------
function tundraShrubs(seed) {
	const r = rng(seed);
	const parts = [];
	for (let i = 0; i < 8; i++) {
		parts.push(bushAt(r, r.range(-24, 24), r.range(-18, 18), r.range(5, 7.5), 'shrub', 'moss'));
	}
	return merge(parts);
}

function tundraLichenRocks(seed) {
	const r = rng(seed);
	const parts = [boulder(r, 0, 0, 12, ['granite', 'rock']), boulder(r, 16, -6, 8, ['rock', 'granite'])];
	for (let i = 0; i < 8; i++) {
		parts.push(part(place(ico(1.6, 0), { x: r.range(-8, 18), y: r.range(5, 9), z: r.range(-9, 6), sy: 0.4 }), 'lichen'));
	}
	for (let i = 0; i < 3; i++) { parts.push(bushAt(r, r.range(-18, 22), r.range(8, 16), 5, 'moss_dark', 'moss')); }
	return merge(parts);
}

function tundraDeadTree(seed) {
	const r = rng(seed);
	const parts = [part(place(new THREE.CylinderGeometry(1.2, 2.2, 34, 6), { y: 17, rz: 0.08 }), 'dead_wood')];
	for (const [y, a, len] of [[22, 0.8, 12], [27, -2.2, 10], [31, 2.5, 9], [18, -0.6, 8]]) {
		const g = new THREE.CylinderGeometry(0.5, 0.9, len, 5);
		g.translate(0, len / 2, 0);
		g.rotateZ(-0.9);
		g.rotateY(a);
		place(g, { y });
		parts.push(part(g, 'dead_wood'));
	}
	for (let i = 0; i < 4; i++) { parts.push(bushAt(r, r.range(-16, 16), r.range(-14, 14), 5, 'shrub', 'moss')); }
	return merge(parts);
}

// ---------- 雪原 ----------
function snowRocks(seed) {
	const r = rng(seed);
	const parts = [];
	for (const [x, z, s] of [[0, 0, 13], [17, 7, 9], [-12, 12, 7]]) {
		parts.push(boulder(r, x, z, s, ['granite', 'granite_dark']));
		parts.push(part(wobble(place(ico(s * 0.82, 1), { x, y: s * 0.8, z, sy: 0.35 }), s * 0.08, 0.2, Math.floor(r() * 999), 0.2), 'snow'));
	}
	return merge(parts);
}

function snowPine(r, x, z, h) {
	const parts = [part(place(new THREE.CylinderGeometry(1.2, 1.6, h * 0.25, 6), { x, y: h * 0.125, z }), 'wood_dark')];
	const tiers = 3;
	for (let k = 0; k < tiers; k++) {
		const t = k / tiers;
		const rad = h * 0.3 * (1 - t * 0.55), th = h * 0.42;
		const y0 = h * 0.18 + k * h * 0.24;
		const g = new THREE.ConeGeometry(rad, th, 8, 2);
		place(g, { x, y: y0 + th / 2, z, ry: r() * Math.PI });
		parts.push(part(g, (c) => (c.y > y0 + th * 0.55 ? 'snow' : k % 2 ? 'pine' : 'pine_dark')));
	}
	return parts;
}

function snowPines(seed) {
	const r = rng(seed);
	return merge([...snowPine(r, 0, 0, 50), ...snowPine(r, 18, 9, 38), part(wobble(place(ico(8, 1), { x: -10, y: 0, z: 10, sy: 0.35 }), 1, 0.2, seed, 0.2), 'snow')]);
}

// ---------- 补充（M-7c，美术总纲第三节：平原「针茅类丛生草、蒿类小灌木」，苔原「矮柳、矮桦、冻胀土丘」） ----------

// 针茅丛生草：一簇簇细长叶从根部散开，叶尖拖着淡色羽毛状的芒
function needleTussock(r, x, z, h) {
	const parts = [];
	const n = 11;
	for (let i = 0; i < n; i++) {
		const a = (i / n) * Math.PI * 2 + r.range(-0.3, 0.3), bh = h * r.range(0.75, 1.0);
		const g = new THREE.ConeGeometry(r.range(0.7, 1.0), bh, 3, 3);
		place(g, { y: bh / 2 - 0.5, ry: r() * Math.PI });
		bend(g, Math.cos(a) * bh * 0.45, Math.sin(a) * bh * 0.45, bh);
		parts.push(part(place(g, { x, z }), i % 3 ? 'dry_grass' : 'dry_grass_dark'));
		const tip = [x + Math.cos(a) * bh * 0.45, bh - 0.5, z + Math.sin(a) * bh * 0.45];
		parts.push(part(beam(tip, [tip[0] + Math.cos(a) * 4, tip[1] - 2.5, tip[2] + Math.sin(a) * 4], 0.9, 0.4), 'dry_grass_light'));
	}
	parts.push(part(place(ico(h * 0.18, 0), { x, y: 0.5, z, sy: 0.5 }), 'dry_grass_dark'));
	return parts;
}

function plainsNeedlegrass(seed) {
	const r = rng(seed);
	const parts = [];
	for (const [x, z, h] of [[0, 0, 22], [17, 6, 18], [-14, 10, 17], [6, -16, 16], [-18, -9, 14], [22, -12, 13]]) { parts.push(...needleTussock(r, x, z, h)); }
	return merge(parts);
}

// 蒿类小灌木：一丛丛灰绿色、圆蓬蓬的矮灌木，枝细
function plainsSagebrush(seed) {
	const r = rng(seed);
	const parts = [];
	for (const [x, z, s] of [[0, 0, 8], [14, 7, 6.5], [-12, 9, 6], [9, -13, 5.5], [-16, -8, 5], [24, -4, 4.5]]) {
		parts.push(part(beam([x, 0, z], [x + r.range(-1, 1), s * 0.9, z + r.range(-1, 1)], 0.9, 0.9), 'twig'));
		parts.push(part(wobble(place(ico(s, 1), { x, y: s * 1.05, z, sy: 0.75 }), s * 0.14, 0.25, Math.floor(r() * 999), 0.4), (c, f) => (f % 4 === 0 ? 'dry_grass_light' : c.y > s * 1.2 ? 'tamarisk' : 'moss_dark')));
	}
	parts.push(...tufts(r, 0, 0, 26, 10, 9, ['dry_grass', 'dry_grass_light']));
	return merge(parts);
}

// 矮柳、矮桦：贴地的低灌木丛，叶小、秋天发黄发红（矮桦的点缀用土黄与点缀红）
function tundraDwarfWillow(seed) {
	const r = rng(seed);
	const parts = [];
	for (let i = 0; i < 9; i++) {
		const a = r() * Math.PI * 2, d = r.range(0, 24), x = Math.cos(a) * d, z = Math.sin(a) * d, s = r.range(4.5, 7);
		const cols = i % 4 === 0 ? ['ochre', 'acacia'] : i % 3 === 0 ? ['acacia', 'larch'] : ['shrub', 'moss'];
		parts.push(part(wobble(place(ico(s, 1), { x, y: s * 0.55, z, sx: 1.3, sy: 0.55, sz: 1.3 }), s * 0.18, 0.3, Math.floor(r() * 999), 0.3), (c, f) => cols[f % 2]));
	}
	for (let i = 0; i < 4; i++) {
		const a = r() * Math.PI * 2;
		parts.push(part(beam([Math.cos(a) * 6, 0, Math.sin(a) * 6], [Math.cos(a) * 16, 5, Math.sin(a) * 16], 0.8, 0.8), 'dead_wood'));
	}
	return merge(parts);
}

// 冻胀土丘：几个圆钝的小土包，顶上一层苔藓地衣，土包之间露着灰褐土
function tundraHummocks(seed) {
	const r = rng(seed);
	const parts = [];
	for (let i = 0; i < 7; i++) {
		const a = (i / 7) * Math.PI * 2 + r.range(-0.3, 0.3), d = i ? r.range(12, 24) : 0, s = r.range(6, 9.5);
		const x = Math.cos(a) * d, z = Math.sin(a) * d;
		const g = wobble(place(ico(s, 1), { x, y: s * 0.2, z, sy: 0.8 }), s * 0.1, 0.2, Math.floor(r() * 999), 0.2);
		parts.push(part(g, (c, f) => (c.y > s * 0.55 ? (f % 3 ? 'moss' : 'lichen') : 'mud')));
	}
	parts.push(...tufts(r, 0, 0, 26, 8, 7, ['dry_grass_dark', 'moss']));
	return merge(parts);
}

const G = (name, build, seed) => ({ name, build: () => build(seed) });

export const GROUPS = [
	G('Prim_Group_Grass_Bushes', grassBushes, 301),
	G('Prim_Group_Grass_Tree', grassTree, 302),
	G('Prim_Group_Grass_Flowers', grassFlowers, 303),
	G('Prim_Group_Plains_TallGrass', plainsTallGrass, 311),
	G('Prim_Group_Plains_Acacia', plainsAcacia, 312),
	G('Prim_Group_Plains_Stones', plainsStones, 313),
	G('Prim_Group_Desert_Rocks', desertRocks, 321),
	G('Prim_Group_Desert_Tamarisk', desertTamarisk, 322),
	G('Prim_Group_Desert_CamelThorn', desertCamelThorn, 324),
	G('Prim_Group_Desert_Saxaul', desertSaxaul, 325),
	G('Prim_Group_Desert_Dune', desertDune, 323),
	G('Prim_Group_Tundra_Shrubs', tundraShrubs, 331),
	G('Prim_Group_Tundra_LichenRocks', tundraLichenRocks, 332),
	G('Prim_Group_Tundra_DeadTree', tundraDeadTree, 333),
	G('Prim_Group_Plains_Needlegrass', plainsNeedlegrass, 314),
	G('Prim_Group_Plains_Sagebrush', plainsSagebrush, 315),
	G('Prim_Group_Tundra_DwarfWillow', tundraDwarfWillow, 334),
	G('Prim_Group_Tundra_Hummocks', tundraHummocks, 335),
	G('Prim_Group_Snow_Rocks', snowRocks, 341),
	G('Prim_Group_Snow_Pines', snowPines, 342),
];
