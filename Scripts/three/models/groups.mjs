// 成组单体（地图美术重做 R-6）：每种地形几种有辨识度的组（A1-07：每格 1 ~ 3 组、组最高 60、石头不做尖峰）；名字照 MapDecor.csv。规矩见 flora.mjs。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { ico, taperGeo } from './relics.mjs';
import { broadleaf, conifer, bush, grass, flower, rocks, deadTree, dune, pick } from './flora.mjs';

const G = (name, build, react = 'tree') => ({ name, build, react });

// ---------------- 草原
const grassBushes = () => merge([bush(4001, 10, { cols: ['bush', 'bush_light'] }), bush(4002, 7, { cols: ['bush_light', 'grass'], x: 14, z: 8 }), bush(4003, 6, { cols: ['bush', 'karst_green'], flowers: 'flower_white', x: -12, z: 10 }), grass(4004, 4, -12, 8)]);
const grassTree = () => merge([broadleaf(4011, 52, { cols: ['karst_green', 'beech_leaf', 'jungle'], accent: 'cult_red', accentChance: 0.25 }), bush(4012, 7, { cols: ['bush', 'bush_light'], x: 16, z: 6 }), grass(4013, -12, 8, 8)]);
function grassFlowers() {
	const r = rng(4021);
	const parts = [];
	for (let k = 0; k < 10; k++) { parts.push(grass(4022 + k, r.range(-16, 16), r.range(-12, 12), r.range(5, 9), { n: 5 })); }
	for (let k = 0; k < 16; k++) { parts.push(flower(r.range(-16, 16), r.range(-12, 12), r.range(4, 8), pick(r, ['flower_white', 'cult_red', 'flower_purple', 'flower_yellow']))); }
	return merge(parts);
}
// ---------------- 平原
function tallGrass() {
	const r = rng(4031);
	const parts = [];
	for (let k = 0; k < 16; k++) { parts.push(grass(4032 + k, r.range(-26, 26), r.range(-24, 24), r.range(10, 15), { n: 6, cols: ['dry_grass', 'dry_grass_light', 'dry_grass_dark'] })); }
	return merge(parts);
}
function acacia() {
	const r = rng(4041);
	const parts = [part(taperGeo([[0, -1, 0], [2, 18, 1], [6, 30, 2], [10, 38, 0]], 2.2, 1, 10, 6), 'wood_dark'), part(taperGeo([[2, 18, 1], [-6, 30, -2], [-10, 36, 0]], 1.6, 0.8, 8, 5), 'wood_dark')];
	for (const [x, z, s] of [[8, 0, 16], [-8, 0, 12], [0, 6, 10]]) { parts.push(anim(part(wobble(place(new THREE.CylinderGeometry(s, s * 0.8, 4, 12), { x, y: 40 + (s < 14 ? -2 : 0), z }), 1.2, 0.2, x, 0.2), (c, f) => (f % 4 ? 'acacia' : 'karst_green')), 'foliage', 0.6)); }
	parts.push(grass(4042, 10, 10, 8, { cols: ['dry_grass', 'dry_grass_dark'] }));
	return merge(parts);
}
const plainsStones = () => merge([rocks(4051, 4, 8, { cols: ['stone', 'pebble'], top: 'lichen', topChance: 0.5 }), grass(4052, 12, 8, 8, { cols: ['dry_grass', 'grass'] })]);
function needlegrass() {
	const r = rng(4061);
	const parts = [];
	for (let k = 0; k < 22; k++) { parts.push(grass(4062 + k, r.range(-26, 26), r.range(-22, 22), r.range(12, 20), { n: 5, cols: ['dry_grass_light', 'dry_grass'], spread: 2 })); }
	for (let k = 0; k < 8; k++) { parts.push(anim(part(place(new THREE.ConeGeometry(0.4, 4, 3), { x: r.range(-24, 24), y: 20, z: r.range(-20, 20) }), 'bone_warm'), 'foliage', 1)); }
	return merge(parts);
}
const sagebrush = () => merge([bush(4071, 9, { cols: ['tamarisk', 'stone', 'thorn'] }), bush(4072, 7, { cols: ['tamarisk', 'thorn'], x: 16, z: -10 }), bush(4073, 6, { cols: ['tamarisk', 'stone'], x: -14, z: 12 }), grass(4074, 0, 14, 7, { cols: ['dry_grass', 'dry_grass_dark'] })]);
// ---------------- 沙漠
const desertRocks = () => rocks(4081, 5, 10, { cols: ['sandstone', 'sandstone_dark'], top: 'sand_light', topChance: 0.4, spread: 1.3 });
function tamarisk() {
	const parts = [];
	for (const [x, z, h] of [[0, 0, 36], [16, 6, 26]]) { parts.push(part(taperGeo([[x, -1, z], [x + 2, h * 0.4, z]], 1.4, 0.8, 4, 5), 'wood_dark')); for (let k = 0; k < 8; k++) { const a = k * 0.8; parts.push(anim(part(taperGeo([[x + 2, h * 0.4, z], [x + 2 + Math.cos(a) * 6, h * 0.8, z + Math.sin(a) * 6], [x + 2 + Math.cos(a) * 9, h, z + Math.sin(a) * 9]], 1.6, 0.4, 6, 4), k % 2 ? 'tamarisk_pink' : 'tamarisk'), 'foliage', 'height')); } }
	return merge(parts);
}
function camelThorn() {
	const r = rng(4091);
	const parts = [];
	for (let k = 0; k < 8; k++) { const x = r.range(-18, 18), z = r.range(-14, 14); parts.push(anim(part(wobble(place(ico(r.range(3, 5), 1), { x, y: 2, z, sy: 0.6 }), 0.6, 0.4, k, 0.3), pick(r, ['thorn', 'dry_grass_dark', 'saxaul'])), 'foliage', 0.5)); for (let j = 0; j < 4; j++) { parts.push(part(place(new THREE.ConeGeometry(0.2, 2, 3), { x: x + r.range(-3, 3), y: 4, z: z + r.range(-3, 3), rz: r.range(-1, 1) }), 'bone_warm')); } }
	return merge(parts);
}
function saxaul() {
	const parts = [deadTree(4101, 34, { col: 'dead_wood' })];
	const r = rng(4102);
	for (let k = 0; k < 6; k++) { parts.push(anim(part(wobble(place(ico(4, 1), { x: r.range(-10, 10), y: r.range(18, 32), z: r.range(-8, 8), sy: 0.6 }), 0.6, 0.3, k, 0.3), 'saxaul'), 'foliage', 0.6)); }
	return merge(parts);
}
const desertDune = () => merge([dune(4111, 66, 12, { ry: 0.2 }), dune(4112, 30, 6, { x: 22, z: 14, ry: -0.4 })]);
// ---------------- 苔原
const tundraShrubs = () => merge([bush(4121, 7, { cols: ['shrub', 'moss_dark'] }), bush(4122, 6, { cols: ['shrub', 'lichen'], x: 14, z: -6 }), bush(4123, 5, { cols: ['moss', 'shrub'], x: -14, z: 8, flowers: 'cult_red' }), grass(4124, 4, 12, 6, { cols: ['moss', 'dry_grass_dark'] })]);
const lichenRocks = () => rocks(4131, 4, 9, { cols: ['granite', 'granite_dark'], top: 'lichen', topChance: 0.8 });
const tundraDeadTree = () => merge([deadTree(4141, 36, { col: 'dead_wood' }), rocks(4142, 2, 4, { cols: ['granite'], top: 'lichen', x: 10, z: 6 })]);
function dwarfWillow() {
	const r = rng(4151);
	const parts = [];
	for (let k = 0; k < 10; k++) { parts.push(anim(part(wobble(place(ico(r.range(3, 5), 1), { x: r.range(-24, 24), y: 1.6, z: r.range(-18, 14), sy: 0.4 }), 0.5, 0.4, k, 0.3), pick(r, ['shrub', 'moss', 'larch'])), 'foliage', 0.5)); }
	return merge(parts);
}
function hummocks() {
	const r = rng(4161);
	const parts = [];
	for (let k = 0; k < 7; k++) { const x = r.range(-20, 20), z = r.range(-22, 26), s = r.range(5, 9); parts.push(part(wobble(place(new THREE.SphereGeometry(s, 10, 6, 0, Math.PI * 2, 0, Math.PI / 2), { x, y: -2, z, sy: 0.8 }), s * 0.1, 0.3, k, 0.3), (c, f) => (c.y > s * 0.5 ? (f % 3 ? 'moss' : 'lichen') : 'mud')), grass(4162 + k, x, z, 5, { n: 4, cols: ['dry_grass_dark', 'moss'] }).translate(0, s * 0.5, 0)); }
	parts.push(anim(part(place(new THREE.CircleGeometry(5, 8), { x: 4, y: 0.3, z: 4, rx: -Math.PI / 2 }), 'pond'), 'water', 1));
	return merge(parts);
}
// ---------------- 雪地
const snowRocks = () => rocks(4171, 4, 9, { cols: ['granite', 'granite_dark'], top: 'snow', topChance: 0.95 });
const snowPines = () => merge([conifer(4181, 50, { cols: ['pine_dark', 'pine'], snow: true }), conifer(4182, 34, { cols: ['pine', 'pine_dark'], snow: true, x: 16, z: 8 }), conifer(4183, 26, { cols: ['pine_dark'], snow: true, x: -10, z: 12 })]);

export const GROUPS = [
	G('Prim_Group_Grass_Bushes', grassBushes), G('Prim_Group_Grass_Tree', grassTree), G('Prim_Group_Grass_Flowers', grassFlowers),
	G('Prim_Group_Plains_TallGrass', tallGrass), G('Prim_Group_Plains_Acacia', acacia), G('Prim_Group_Plains_Stones', plainsStones, 'rock'),
	G('Prim_Group_Desert_Rocks', desertRocks, 'rock'), G('Prim_Group_Desert_Tamarisk', tamarisk), G('Prim_Group_Desert_CamelThorn', camelThorn), G('Prim_Group_Desert_Saxaul', saxaul), G('Prim_Group_Desert_Dune', desertDune, 'rock'),
	G('Prim_Group_Tundra_Shrubs', tundraShrubs), G('Prim_Group_Tundra_LichenRocks', lichenRocks, 'rock'), G('Prim_Group_Tundra_DeadTree', tundraDeadTree),
	G('Prim_Group_Plains_Needlegrass', needlegrass), G('Prim_Group_Plains_Sagebrush', sagebrush), G('Prim_Group_Tundra_DwarfWillow', dwarfWillow), G('Prim_Group_Tundra_Hummocks', hummocks),
	G('Prim_Group_Snow_Rocks', snowRocks, 'rock'), G('Prim_Group_Snow_Pines', snowPines),
];
// 旧的天然神迹文件还引用这几个零件；新神迹不用它们（R-2 起天然神迹在 nw_*.mjs）
export const tufts = (r, x, z, rad, n, h, cols) => { const out = []; for (let k = 0; k < n; k++) { out.push(grass(Math.floor(r() * 1e6), x + r.range(-rad, rad), z + r.range(-rad, rad), h * 0.5, { n: 3, cols })); } return out; };
export const boulder = (r, x, z, s, cols) => rocks(Math.floor(r() * 1e6), 1, s, { cols, top: 'moss', topChance: 0.3, x, z });
export const bushAt = (r, x, z, s, a, b) => bush(Math.floor(r() * 1e6), s, { cols: [a, b], x, z });
