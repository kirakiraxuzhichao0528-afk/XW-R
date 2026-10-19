// 地貌（低模地图美术 M-3f；美术总纲第三节惠特克群系、A1-07、A1-11）：森林、雨林、沼泽、绿洲、泛滥平原、火山土、地热裂缝用的树与组。
// MapDecor.csv 的 Feature 行按格撒（树一格 6 ~ 9 棵、组一格 1 ~ 3 个），丘陵上数量与大小打折（渲染器 HillFeatureCountScale / HillFeatureSizeScale）。
// 原点在底部中心、贴地；单位厘米。
import { THREE, part, place, merge, wobble, bend, beam, rng } from '../lib.mjs';
import { reeds } from './decor.mjs';
import { tufts, boulder, bushAt } from './groups.mjs';

const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);
const seedOf = (r) => Math.floor(r() * 999);

// 一团叶冠：上半亮、下半暗
function crown(r, x, y, z, s, lo, hi, sy = 0.85) {
	const g = wobble(place(ico(s), { x, y, z, sy }), s * 0.13, 0.14, seedOf(r), 0.4);
	return part(g, (c) => (c.y > y + s * 0.15 ? hi : lo));
}

function trunk(h, r0, r1, col, x = 0, z = 0, lean = 0) {
	return part(place(new THREE.CylinderGeometry(r1, r0, h, 6), { x, y: h / 2, z, rz: lean }), col);
}

/**
 * 一片叶（蕨叶、棕榈叶）：沿 +Z 伸出 len，先拱起 rise 再垂下 droop，叶尖收窄；然后绕 Y 转 yaw、整体抬 tilt
 */
function frond(len, width, rise, droop, yaw, x = 0, y = 0, z = 0) {
	const g = new THREE.BoxGeometry(width, 0.5, len, 2, 1, 6);
	g.translate(0, 0, len / 2);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = p.getZ(i) / len;
		p.setX(i, p.getX(i) * (1 - 0.75 * t));
		p.setY(i, p.getY(i) + rise * Math.sin(t * Math.PI * 0.7) - droop * t * t);
	}
	g.rotateY(yaw);
	g.translate(x, y, z);
	return g;
}

function puddle(r, x, z, rad, col = 'pond', y = 0.5) {
	const g = new THREE.CircleGeometry(rad, 10);
	const p = g.attributes.position;
	for (let i = 1; i < p.count; i++) {
		const k = r.range(0.75, 1.1);
		p.setXY(i, p.getX(i) * k, p.getY(i) * k);
	}
	g.rotateX(-Math.PI / 2);
	g.translate(x, y, z);
	return part(g, col);
}

// ---------- 温带落叶林（草原、平原上的森林） ----------
function oak(seed) {
	const r = rng(seed);
	const parts = [trunk(20, 3.2, 2.2, 'wood')];
	parts.push(part(beam([0, 16, 0], [7, 26, 2], 1.6, 1.6), 'wood'), part(beam([0, 18, 0], [-6, 27, -3], 1.5, 1.5), 'wood'));
	parts.push(crown(r, 0, 32, 0, 13, 'leaf_dark', 'bush'));
	parts.push(crown(r, 9, 30, 4, 9, 'leaf_dark', 'bush'), crown(r, -8, 31, -4, 9, 'leaf_dark', 'bush'), crown(r, 2, 40, -2, 8, 'bush', 'bush_light'));
	return merge(parts);
}

function beech(seed) {
	const r = rng(seed);
	const parts = [trunk(22, 2.6, 1.8, 'bark_grey')];
	parts.push(crown(r, 0, 34, 0, 12, 'leaf_dark', 'beech_leaf', 1.4));
	parts.push(crown(r, 6, 28, 3, 8, 'leaf_dark', 'beech_leaf'), crown(r, -5, 42, -2, 7, 'beech_leaf', 'bush_light'));
	return merge(parts);
}

function ash(seed) {
	const r = rng(seed);
	const parts = [trunk(28, 1.9, 1.2, 'wood', 0, 0, 0.05)];
	parts.push(part(beam([0.5, 20, 0], [5, 30, 1], 1.0, 1.0), 'wood'));
	parts.push(crown(r, 1, 32, 0, 8, 'bush', 'ash_leaf', 1.1), crown(r, 5, 40, 1, 6.5, 'bush', 'ash_leaf'), crown(r, -3, 41, -1, 5.5, 'ash_leaf', 'grass_light'));
	return merge(parts);
}

function forestBush(seed) {
	const r = rng(seed);
	const parts = [bushAt(r, 0, 0, 8, 'leaf_dark', 'bush'), bushAt(r, 10, 4, 6, 'leaf_dark', 'bush'), bushAt(r, -7, 7, 5.5, 'bush', 'bush_light')];
	parts.push(...tufts(r, 0, 0, 14, 6, 7, ['grass_dark', 'clover']));
	return merge(parts);
}

// ---------- 北方针叶林（苔原上的森林） ----------
function spruce(seed, h, tiers) {
	const r = rng(seed);
	const parts = [trunk(h * 0.22, 1.8, 1.3, 'wood_dark')];
	for (let k = 0; k < tiers; k++) {
		const t = k / tiers;
		const rad = h * 0.24 * (1 - t * 0.6), th = h * 0.34;
		const y0 = h * 0.14 + k * h * (0.66 / tiers);
		const g = new THREE.ConeGeometry(rad, th, 7, 1);
		place(g, { y: y0 + th / 2, ry: r() * Math.PI });
		parts.push(part(g, (c) => (c.y > y0 + th * 0.3 ? (k % 2 ? 'pine' : 'pine_dark') : 'pine_dark')));
	}
	return merge(parts);
}

function larch(seed) {
	const r = rng(seed);
	const h = 44;
	const parts = [trunk(h * 0.5, 1.5, 0.8, 'wood')];
	for (let k = 0; k < 4; k++) {
		const y0 = h * 0.2 + k * h * 0.17, rad = h * 0.2 * (1 - k * 0.2);
		const g = wobble(new THREE.ConeGeometry(rad, h * 0.24, 6, 1), 1.2, 0.2, seedOf(r), 0.3);
		place(g, { y: y0 + h * 0.12, ry: r() * Math.PI });
		parts.push(part(g, (c, f) => (f % 3 ? 'larch' : 'moss')));
	}
	return merge(parts);
}

// 覆雪云杉：每层下沿外圈一半的面是雪（层层叠着，只有下沿露在外面）
function snowSpruce(seed, h) {
	const r = rng(seed);
	const parts = [trunk(h * 0.2, 1.8, 1.3, 'wood_dark')];
	const tiers = 4;
	for (let k = 0; k < tiers; k++) {
		const rad = h * 0.25 * (1 - (k / tiers) * 0.6), th = h * 0.32;
		const y0 = h * 0.14 + k * h * (0.66 / tiers);
		const g = new THREE.ConeGeometry(rad, th, 8, 2);
		place(g, { y: y0 + th / 2, ry: r() * Math.PI });
		parts.push(part(g, (c, f) => (c.y > y0 + th * 0.7 || f % 3 === 0 ? 'snow' : k % 2 ? 'pine' : 'pine_dark')));
	}
	parts.push(part(wobble(place(ico(7, 1), { x: 5, y: 0, z: 4, sy: 0.3 }), 1, 0.2, seed, 0.2), 'snow'));
	return merge(parts);
}

// ---------- 热带雨林 ----------
function buttressTree(seed, h) {
	const r = rng(seed);
	const parts = [trunk(h * 0.78, 3.0, 2.0, 'bark_pale')];
	for (let i = 0; i < 5; i++) {              // 板根：贴着树干向外的三角翼
		const a = (i / 5) * Math.PI * 2 + r.range(-0.3, 0.3);
		const shape = new THREE.Shape([new THREE.Vector2(0, 0), new THREE.Vector2(r.range(8, 11), 0), new THREE.Vector2(0, r.range(10, 14))]);
		const g = new THREE.ExtrudeGeometry(shape, { depth: 1.2, bevelEnabled: false });
		g.translate(1.5, 0, -0.6);
		g.rotateY(a);
		parts.push(part(g, 'bark_pale'));
	}
	const cy = h * 0.82;
	for (const [x, z, s, dy] of [[0, 0, 15, 0], [10, 6, 9, -3], [-9, -5, 10, -2], [-3, 9, 8, 3]]) {
		parts.push(crown(r, x, cy + dy, z, s, 'jungle', 'jungle_light', 0.45));
	}
	for (let i = 0; i < 4; i++) {              // 垂下来的藤
		const a = r() * Math.PI * 2, d = r.range(9, 14), len = r.range(12, 20);
		const x = Math.cos(a) * d, z = Math.sin(a) * d;
		parts.push(part(beam([x, cy - 2, z], [x + r.range(-1, 1), cy - 2 - len, z + r.range(-1, 1)], 0.7, 0.7), 'vine'));
		parts.push(part(place(ico(1.6, 0), { x, y: cy - 2 - len, z }), 'jungle_light'));
	}
	return merge(parts);
}

function palm(seed, h, lean) {
	const r = rng(seed);
	const g = new THREE.CylinderGeometry(1.3, 2.0, h, 6, 6);
	g.translate(0, h / 2, 0);
	bend(g, lean, lean * 0.3, h);
	const parts = [part(g, (c) => (Math.floor(c.y / 4) % 2 ? 'palm_trunk' : 'wood'))];
	const top = [lean, h, lean * 0.3];
	for (let i = 0; i < 8; i++) {
		const yaw = (i / 8) * Math.PI * 2 + r.range(-0.2, 0.2);
		parts.push(part(frond(r.range(15, 19), 4.5, 3, r.range(9, 13), yaw, ...top), i % 2 ? 'palm' : 'palm_dark'));
	}
	parts.push(part(place(ico(2.2, 0), { x: top[0], y: h - 1, z: top[2] }), 'palm_trunk'));
	return merge(parts);
}

function fernClump(r, x, z, len, cols = ['fern', 'fern_dark']) {
	const parts = [];
	const n = 7;
	for (let i = 0; i < n; i++) {
		const yaw = (i / n) * Math.PI * 2 + r.range(-0.25, 0.25);
		parts.push(part(frond(len * r.range(0.8, 1.1), len * 0.28, len * 0.8, len * 0.5, yaw, x, 0.5, z), cols[i % cols.length]));
	}
	return parts;
}

function rainUnderstory(seed) {
	const r = rng(seed);
	const parts = [...fernClump(r, 0, 0, 13), ...fernClump(r, 14, 6, 10)];
	for (let i = 0; i < 4; i++) {              // 大阔叶：一根叶柄顶一片压扁的叶
		const a = r() * Math.PI * 2, x = -10 + Math.cos(a) * 4, z = 4 + Math.sin(a) * 4, h = r.range(9, 14);
		parts.push(part(beam([-10, 0, 4], [x, h, z], 0.6, 0.6), 'jungle'));
		parts.push(part(place(new THREE.SphereGeometry(5, 6, 2), { x, y: h, z, sy: 0.12, rx: r.range(-0.4, 0.4), rz: r.range(-0.4, 0.4) }), i % 2 ? 'jungle_light' : 'jungle'));
	}
	parts.push(bushAt(r, 4, -10, 5, 'jungle', 'jungle_light'));
	return merge(parts);
}

// ---------- 沼泽 ----------
function cypress(seed) {
	const r = rng(seed);
	const parts = [part(place(new THREE.CylinderGeometry(2.2, 6, 9, 7), { y: 4.5 }), 'wood'), trunk(30, 2.4, 1.4, 'wood')];
	for (let i = 0; i < 5; i++) {              // 膝根
		const a = r() * Math.PI * 2, d = r.range(8, 13);
		parts.push(part(place(new THREE.ConeGeometry(1.2, r.range(3, 6), 5), { x: Math.cos(a) * d, y: 2, z: Math.sin(a) * d }), 'wood_dark'));
	}
	const g = wobble(new THREE.ConeGeometry(12, 30, 9, 4), 1.2, 0.18, seed, 0.3);
	place(g, { y: 17 + 15 });
	parts.push(part(g, (c, f) => (f % 4 === 0 ? 'leaf_dark' : 'cypress')));
	parts.push(puddle(r, 0, 0, 14, 'pond', 0.4));
	return merge(parts);
}

function lilyPad(r, x, z, rad) {
	const g = new THREE.CylinderGeometry(rad, rad, 0.4, 9, 1, false, 0.4, Math.PI * 2 - 0.8);
	return part(place(g, { x, y: 1.0, z, ry: r() * Math.PI * 2 }), 'lily');
}

function marshPool(seed) {
	const r = rng(seed);
	const parts = [puddle(r, 0, 0, 26, 'mud', 0.25), puddle(r, 0, 0, 22, 'pond', 0.6), puddle(r, 2, -1, 12, 'pond_deep', 0.7)];
	for (let i = 0; i < 7; i++) {
		const a = r() * Math.PI * 2, d = r.range(4, 17), x = Math.cos(a) * d, z = Math.sin(a) * d;
		parts.push(lilyPad(r, x, z, r.range(2.4, 3.6)));
		if (i % 3 === 0) {
			parts.push(part(place(new THREE.ConeGeometry(1.4, 2.4, 5), { x, y: 2.2, z }), i % 2 ? 'flower_white' : 'lily_pink'));
		}
	}
	parts.push(...tufts(r, 20, 10, 6, 6, 10, ['reed', 'reed_dark']));
	return merge(parts);
}

// ---------- 绿洲 ----------
function datePalm(r, x, z, h) {
	const g = new THREE.CylinderGeometry(1.6, 2.1, h, 6, 8);
	g.translate(x, h / 2, z);
	const parts = [part(g, (c) => (Math.floor(c.y / 3) % 2 ? 'palm_trunk' : 'wood'))];
	for (let i = 0; i < 10; i++) {
		const yaw = (i / 10) * Math.PI * 2 + r.range(-0.15, 0.15);
		parts.push(part(frond(r.range(15, 18), 4, 6, r.range(10, 13), yaw, x, h, z), i % 2 ? 'palm' : 'palm_dark'));
	}
	for (let i = 0; i < 3; i++) {              // 枣串
		const a = r() * Math.PI * 2;
		parts.push(part(place(ico(1.8, 0), { x: x + Math.cos(a) * 2.5, y: h - 3, z: z + Math.sin(a) * 2.5, sy: 1.5 }), 'date'));
	}
	return parts;
}

function oasis(seed) {
	const r = rng(seed);
	const parts = [puddle(r, 0, 0, 38, 'sand_dark', 0.2), puddle(r, 0, 0, 33, 'grass', 0.35), puddle(r, 0, 0, 25, 'pond', 0.6), puddle(r, -2, 2, 13, 'pond_deep', 0.7)];
	const palms = [];
	for (let i = 0; i < 3; i++) {
		const a = (i / 3) * Math.PI * 2 + r.range(-0.4, 0.4) + seed;
		palms.push([Math.cos(a) * r.range(28, 33), Math.sin(a) * r.range(28, 33), r.range(38, 46)]);
	}
	for (const [x, z, h] of palms) { parts.push(...datePalm(r, x, z, h)); }
	for (const a of [seed * 0.7 + 1.0, seed * 0.7 + 3.4]) {
		const reed = reeds(seed + Math.round(a * 10));
		place(reed, { x: Math.cos(a) * 24, z: Math.sin(a) * 24, s: 0.65 });
		parts.push(reed);
	}
	for (let i = 0; i < 3; i++) { parts.push(lilyPad(r, r.range(-12, 12), r.range(-12, 12), 2.6)); }
	return merge(parts);
}

// ---------- 泛滥平原 ----------
function floodWetGrass(seed) {
	const r = rng(seed);
	const parts = [puddle(r, 6, 4, 8), puddle(r, -12, -6, 6)];
	parts.push(...tufts(r, 0, 0, 28, 64, 16, ['grass', 'grass_dark', 'clover', 'grass_light']));
	return merge(parts);
}

function floodReeds(seed) {
	const r = rng(seed);
	const parts = [puddle(r, 0, 0, 12, 'pond', 0.5)];
	for (const [x, z] of [[-6, -3], [8, 5]]) {
		const reed = reeds(seed + x);
		place(reed, { x, z, s: 0.75 });
		parts.push(reed);
	}
	parts.push(...tufts(r, 0, 0, 22, 14, 10, ['grass', 'grass_dark']));
	return merge(parts);
}

// ---------- 火山土 · 地热裂缝 ----------
function volcanicFerns(seed) {
	const r = rng(seed);
	const parts = [...fernClump(r, 0, 0, 13), ...fernClump(r, 16, 6, 10), ...fernClump(r, -12, 10, 9)];
	parts.push(boulder(r, 6, -10, 6, ['basalt', 'rock_ash']));
	return merge(parts);
}

function volcanicMossRocks(seed) {
	const r = rng(seed);
	const parts = [];
	for (const [x, z, s] of [[0, 0, 12], [16, 6, 8], [-11, 11, 6.5]]) {
		parts.push(boulder(r, x, z, s, ['basalt', 'rock_ash']));
		parts.push(part(wobble(place(ico(s * 0.75, 1), { x: x - s * 0.1, y: s * 1.0, z, sy: 0.3 }), s * 0.1, 0.2, seedOf(r), 0.2), (c, f) => (f % 3 ? 'moss' : 'moss_dark')));
	}
	parts.push(...fernClump(r, 6, -12, 7));
	return merge(parts);
}

function volcanicSnag(seed) {
	const r = rng(seed);
	const parts = [trunk(30, 2.4, 1.4, 'charred', 0, 0, 0.06)];
	for (const [y, a, len] of [[18, 0.7, 10], [24, -2.4, 8], [14, 2.6, 7]]) {
		const g = new THREE.CylinderGeometry(0.5, 0.9, len, 5);
		g.translate(0, len / 2, 0);
		g.rotateZ(-0.9);
		g.rotateY(a);
		place(g, { y });
		parts.push(part(g, 'charred'));
	}
	parts.push(...fernClump(r, 8, 6, 9), ...fernClump(r, -9, -4, 8));
	parts.push(boulder(r, -6, 10, 5, ['basalt']));
	return merge(parts);
}

function basaltColumns(seed) {
	const r = rng(seed);
	const parts = [];
	const spots = [[0, 0], [5.4, 0], [-5.4, 0], [2.7, 4.7], [-2.7, 4.7], [2.7, -4.7], [-2.7, -4.7]];
	for (const [x, z] of spots) {
		if (r() < 0.2 && x !== 0) { continue; }
		const h = r.range(5, 15) + (x === 0 && z === 0 ? 4 : 0);
		const g = new THREE.CylinderGeometry(3, 3, h, 6);
		place(g, { x, y: h / 2, z, ry: Math.PI / 6 });
		parts.push(part(g, (c) => (c.y > h - 0.1 ? 'rock_ash' : 'basalt')));
	}
	return merge(parts);
}

const M = (name, build, seed, ...args) => ({ name, build: () => build(seed, ...args) });

export const FEATURES = [
	M('Prim_Tree_Oak', oak, 401),
	M('Prim_Tree_Beech', beech, 402),
	M('Prim_Tree_Ash', ash, 403),
	M('Prim_Bush_Forest', forestBush, 404),
	M('Prim_Tree_Spruce_A', spruce, 411, 46, 4),
	M('Prim_Tree_Spruce_B', spruce, 412, 38, 3),
	M('Prim_Tree_Larch', larch, 413),
	M('Prim_Tree_SnowSpruce_A', snowSpruce, 421, 44),
	M('Prim_Tree_SnowSpruce_B', snowSpruce, 422, 34),
	M('Prim_Tree_Buttress_A', buttressTree, 431, 54),
	M('Prim_Tree_Buttress_B', buttressTree, 432, 46),
	M('Prim_Tree_Palm_A', palm, 433, 38, 7),
	M('Prim_Tree_Palm_B', palm, 434, 32, -5),
	M('Prim_Rain_Understory', rainUnderstory, 435),
	M('Prim_Tree_Cypress', cypress, 441),
	M('Prim_Marsh_Pool', marshPool, 442),
	M('Prim_Oasis_A', oasis, 451),
	M('Prim_Oasis_B', oasis, 452),
	M('Prim_Group_Flood_WetGrass', floodWetGrass, 461),
	M('Prim_Group_Flood_Reeds', floodReeds, 462),
	M('Prim_Group_Volcanic_Ferns', volcanicFerns, 471),
	M('Prim_Group_Volcanic_MossRocks', volcanicMossRocks, 472),
	M('Prim_Group_Volcanic_Snag', volcanicSnag, 473),
	M('Prim_Basalt_Columns', basaltColumns, 481),
];
