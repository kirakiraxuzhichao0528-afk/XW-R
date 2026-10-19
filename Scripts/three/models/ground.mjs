// 地被（低模地图美术 M-3d；美术总纲 A1-07：地被成团撒、不高过 15 厘米）。
// 每种地形一套很矮的小件（草丛、小花、三叶草、碎石、枯草、仙人掌、苔藓、雪包……），拼成直径 30 ~ 50 厘米的「小景」；
// MapDecor.csv 的 Ground 行按地形挑小景、每格撒几处。借的思路：风格化的草用小模型 + 实例、颜色成团变化（three.js 程序化植被）、成团撒（Alexa Kins 六边形地块）。
import { THREE, part, place, merge, wobble, bend, rng } from '../lib.mjs';

// ---------- 小件 ----------
function tuft(r, x, z, h, cols, blades = 11) {
	const parts = [];
	for (let i = 0; i < blades; i++) {
		const a = (i / blades) * Math.PI * 2 + r.range(-0.4, 0.4);
		const d = r.range(0, 3.6);
		const bh = h * r.range(0.6, 1.0);
		const g = new THREE.ConeGeometry(r.range(1.1, 1.6), bh, 3, 2);
		place(g, { y: bh / 2 - 1, ry: r() * Math.PI });
		bend(g, Math.cos(a) * bh * 0.35, Math.sin(a) * bh * 0.35, bh);
		parts.push(part(place(g, { x: x + Math.cos(a) * d, z: z + Math.sin(a) * d }), cols[Math.floor(r() * cols.length)]));
	}
	return parts;
}

function flowers(r, x, z, col, n = 3) {
	const parts = [];
	for (let i = 0; i < n; i++) {
		const fx = x + r.range(-3, 3), fz = z + r.range(-3, 3), h = r.range(5, 8);
		parts.push(part(place(new THREE.ConeGeometry(0.5, h, 3), { x: fx, y: h / 2 - 1, z: fz }), 'grass_dark'));
		parts.push(part(place(new THREE.IcosahedronGeometry(r.range(1.3, 1.8), 0), { x: fx, y: h, z: fz }), col));
	}
	return parts;
}

function clover(r, x, z) {
	const parts = [];
	for (let i = 0; i < 4; i++) {
		parts.push(part(place(new THREE.IcosahedronGeometry(r.range(2.2, 3), 0), { x: x + r.range(-3.5, 3.5), y: 0.3, z: z + r.range(-3.5, 3.5), sy: 0.35 }), 'clover'));
	}
	return parts;
}

function stone(r, x, z, s, cols = ['pebble', 'pebble_light']) {
	const g = wobble(new THREE.IcosahedronGeometry(s, 0), s * 0.25, 0.3, Math.floor(r() * 1000), 0.3);
	return [part(place(g, { x, y: s * 0.25, z, sy: 0.6, ry: r() * Math.PI }), cols[Math.floor(r() * cols.length)])];
}

function cactus(r, x, z) {
	const h = r.range(9, 13);
	const parts = [part(place(new THREE.CylinderGeometry(1.5, 1.8, h, 6), { x, y: h / 2 - 0.5, z }), 'cactus')];
	parts.push(part(place(new THREE.SphereGeometry(1.5, 6, 3, 0, Math.PI * 2, 0, Math.PI / 2), { x, y: h - 0.5, z }), 'cactus'));
	const side = r() < 0.5 ? -1 : 1;
	parts.push(part(place(new THREE.CylinderGeometry(1.0, 1.0, 4, 6), { x: x + side * 2.2, y: h * 0.55, z, rz: side * 0.3 }), 'cactus_dark'));
	return parts;
}

function dryBush(r, x, z) {
	const parts = [];
	for (let i = 0; i < 6; i++) {
		const a = r() * Math.PI * 2, h = r.range(5, 9);
		const g = new THREE.ConeGeometry(0.6, h, 3, 2);
		place(g, { y: h / 2 - 0.5 });
		bend(g, Math.cos(a) * 4, Math.sin(a) * 4, h);
		parts.push(part(place(g, { x, z }), 'twig'));
	}
	return parts;
}

function ripple(r, x, z) {
	const parts = [];
	const a = r() * Math.PI;
	for (let i = -1; i <= 1; i++) {
		const g = new THREE.CapsuleGeometry(0.9, r.range(12, 18), 2, 4);
		g.rotateZ(Math.PI / 2);
		place(g, { x: x + Math.sin(a) * i * 4, y: 0.2, z: z + Math.cos(a) * i * 4, ry: a, sy: 0.5 });
		parts.push(part(g, i === 0 ? 'sand_light' : 'sand_dark'));
	}
	return parts;
}

function mossPad(r, x, z, s) {
	return [part(wobble(place(new THREE.IcosahedronGeometry(s, 1), { x, y: 0.4, z, sy: 0.25 }), s * 0.18, 0.3, Math.floor(r() * 1000), 0.2), (c, f) => (f % 3 ? 'moss' : 'moss_dark'))];
}

function lichenStone(r, x, z) {
	const parts = stone(r, x, z, 4.5, ['pebble']);
	for (let i = 0; i < 4; i++) {
		parts.push(part(place(new THREE.IcosahedronGeometry(0.9, 0), { x: x + r.range(-2.5, 2.5), y: 2.5, z: z + r.range(-2.5, 2.5), sy: 0.4 }), 'lichen'));
	}
	return parts;
}

function dwarfShrub(r, x, z) {
	const parts = [];
	for (let i = 0; i < 4; i++) {
		parts.push(part(wobble(place(new THREE.IcosahedronGeometry(r.range(2.2, 3.2), 0), { x: x + r.range(-3, 3), y: r.range(2, 3.5), z: z + r.range(-3, 3) }), 0.6, 0.3, i + 7, 0.4), i % 2 ? 'shrub' : 'moss_dark'));
	}
	return parts;
}

function snowLump(r, x, z, s) {
	return [part(wobble(place(new THREE.IcosahedronGeometry(s, 1), { x, y: 0, z, sy: 0.38 }), s * 0.15, 0.3, Math.floor(r() * 1000), 0.2), (c) => (c.y > s * 0.12 ? 'snow' : 'snow_shadow'))];
}

function snowRock(r, x, z) {
	const parts = stone(r, x, z, 5.5, ['granite', 'granite_dark']);
	parts.push(part(place(new THREE.IcosahedronGeometry(4, 1), { x, y: 3.6, z, sy: 0.3 }), 'snow'));
	return parts;
}

// ---------- 小景：在半径约 18 ~ 24 厘米里拼几件 ----------
function spots(r, n, radius) {
	const out = [];
	let tries = 0;
	while (out.length < n && tries++ < 200) {
		const a = r() * Math.PI * 2, d = radius * Math.sqrt(r());
		const p = [Math.cos(a) * d, Math.sin(a) * d];
		if (out.every(([x, z]) => (x - p[0]) ** 2 + (z - p[1]) ** 2 > 64)) { out.push(p); }
	}
	return out;
}

const GREEN = ['grass', 'grass', 'grass_dark', 'grass_light'];
const DRY = ['dry_grass', 'dry_grass', 'dry_grass_light', 'dry_grass_dark'];
const FLOWERS = ['flower_white', 'flower_yellow', 'flower_purple', 'flower_red'];

function vignette(seed, recipe) {
	const r = rng(seed);
	const parts = [];
	const s = spots(r, recipe.length, 20);
	recipe.forEach((kind, i) => {
		const [x, z] = s[i] ?? [0, 0];
		switch (kind) {
		case 'tuft': parts.push(...tuft(r, x, z, r.range(7, 11), GREEN)); break;
		case 'tuft_small': parts.push(...tuft(r, x, z, r.range(5, 7), GREEN, 5)); break;
		case 'dry': parts.push(...tuft(r, x, z, r.range(10, 14), DRY, 8)); break;
		case 'flower': parts.push(...flowers(r, x, z, FLOWERS[Math.floor(r() * FLOWERS.length)])); break;
		case 'flower_yellow': parts.push(...flowers(r, x, z, 'flower_yellow')); break;
		case 'clover': parts.push(...clover(r, x, z)); break;
		case 'stone': parts.push(...stone(r, x, z, r.range(2.5, 4))); break;
		case 'pebbles': for (let k = 0; k < 3; k++) { parts.push(...stone(r, x + r.range(-4, 4), z + r.range(-4, 4), r.range(1.2, 2.2))); } break;
		case 'cactus': parts.push(...cactus(r, x, z)); break;
		case 'drybush': parts.push(...dryBush(r, x, z)); break;
		case 'ripple': parts.push(...ripple(r, x, z)); break;
		case 'moss': parts.push(...mossPad(r, x, z, r.range(5, 7))); break;
		case 'lichen': parts.push(...lichenStone(r, x, z)); break;
		case 'shrub': parts.push(...dwarfShrub(r, x, z)); break;
		case 'snow': parts.push(...snowLump(r, x, z, r.range(6, 9))); break;
		case 'snow_small': parts.push(...snowLump(r, x, z, r.range(3.5, 5))); break;
		case 'snowrock': parts.push(...snowRock(r, x, z)); break;
		default: throw new Error('unknown ground piece ' + kind);
		}
	});
	return merge(parts);
}

const V = (name, seed, recipe) => ({ name, build: () => vignette(seed, recipe) });

export const GROUND = [
	V('Prim_Ground_Grass_A', 201, ['tuft', 'tuft', 'tuft', 'tuft', 'tuft', 'flower', 'stone']),
	V('Prim_Ground_Grass_B', 202, ['tuft', 'tuft', 'tuft', 'tuft', 'clover', 'flower', 'flower']),
	V('Prim_Ground_Grass_C', 203, ['tuft', 'tuft', 'tuft', 'tuft', 'tuft', 'tuft_small', 'tuft_small', 'tuft_small']),
	V('Prim_Ground_Grass_D', 204, ['clover', 'clover', 'stone', 'tuft', 'tuft', 'tuft', 'flower', 'tuft_small']),
	V('Prim_Ground_Plains_A', 211, ['dry', 'dry', 'dry', 'dry', 'dry', 'flower_yellow']),
	V('Prim_Ground_Plains_B', 212, ['dry', 'dry', 'dry', 'dry', 'stone', 'tuft_small', 'tuft_small']),
	V('Prim_Ground_Plains_C', 213, ['dry', 'dry', 'dry', 'dry', 'dry', 'dry']),
	V('Prim_Ground_Desert_A', 221, ['pebbles', 'ripple', 'stone']),
	V('Prim_Ground_Desert_B', 222, ['cactus', 'pebbles']),
	V('Prim_Ground_Desert_C', 223, ['drybush', 'stone', 'ripple']),
	V('Prim_Ground_Tundra_A', 231, ['moss', 'lichen', 'moss', 'moss', 'shrub']),
	V('Prim_Ground_Tundra_B', 232, ['shrub', 'moss', 'stone']),
	V('Prim_Ground_Tundra_C', 233, ['moss', 'moss', 'shrub', 'shrub', 'lichen', 'moss']),
	V('Prim_Ground_Snow_A', 241, ['snow', 'snow_small']),
	V('Prim_Ground_Snow_B', 242, ['snowrock', 'snow_small']),
	V('Prim_Ground_Snow_C', 243, ['snow_small', 'snow_small', 'snow']),
];
