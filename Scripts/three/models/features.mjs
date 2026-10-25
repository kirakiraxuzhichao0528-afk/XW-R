// 地貌装饰（地图美术重做 R-6）：森林、针叶林、雪林、雨林、湿地、绿洲、泛滥平原、火山土上的树与组；名字照 MapDecor.csv。规矩见 flora.mjs。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, taperGeo } from './relics.mjs';
import { broadleaf, conifer, palm, bush, grass, flower, rocks, deadTree, buttressTree, cypress, fern, basaltCluster } from './flora.mjs';
import { reedClump } from './nw_common.mjs';

const F = (name, build, react = 'tree') => ({ name, build, react });

// 温带阔叶林：橡（圆冠、粗干）、山毛榉（高椭圆、浅灰干）、白蜡（细高、浅绿）；暗绿为底，点几簇祭红
const oak = () => broadleaf(3001, 48, { cols: ['jungle', 'pine', 'karst_green'], accent: 'cult_red', accentChance: 0.22 });
const beech = () => broadleaf(3002, 50, { cols: ['beech_leaf', 'karst_green', 'jungle'], accent: 'cult_red_dark', shape: 'oval', trunk: 'bark_grey' });
const ash = () => broadleaf(3003, 46, { cols: ['ash_leaf', 'beech_leaf'], accent: 'flesh_dark', accentChance: 0.12, shape: 'oval', trunk: 'bark_grey' });
// 林下灌木：一团矮灌，几朵祭红小花
const forestBush = () => merge([bush(3004, 9, { cols: ['bush', 'jungle', 'karst_green'], flowers: 'cult_red' }), grass(3005, 8, 6, 6)]);
// 针叶林：云杉两种（一高一矮）、落叶松（细高、带一点金黄）
const spruceA = () => conifer(3011, 46, { cols: ['pine', 'pine_dark'], layers: 7 });
const spruceB = () => conifer(3012, 36, { cols: ['pine_dark', 'pine'], layers: 6, width: 0.32 });
const larch = () => conifer(3013, 42, { cols: ['larch', 'pine'], layers: 6, width: 0.22 });
// 雪地云杉：层层积雪
const snowSpruceA = () => merge([conifer(3021, 44, { cols: ['pine_dark', 'pine'], snow: true, layers: 6 }), part(place(new THREE.CylinderGeometry(9, 11, 1, 10), { y: 0 }), 'snow')]);
const snowSpruceB = () => merge([conifer(3022, 34, { cols: ['pine', 'pine_dark'], snow: true, layers: 5 }), part(place(new THREE.CylinderGeometry(8, 9, 1, 10), { y: 0 }), 'snow')]);
// 雨林：板根大树两种、林下层（蕨、大叶、藤）
const buttressA = () => buttressTree(3031, 52);
const buttressB = () => buttressTree(3032, 44);
function understory() {
	const parts = [fern(3033, -8, -4, 12), fern(3034, 10, 4, 10), bush(3035, 8, { cols: ['jungle', 'jungle_dark', 'fern'], x: 2, z: -10 })];
	for (let k = 0; k < 4; k++) { const a = k * 1.6; parts.push(anim(part(place(new THREE.CircleGeometry(4, 6), { x: Math.cos(a) * 12, y: 4 + k, z: Math.sin(a) * 12, rx: -0.9, ry: a }), k % 2 ? 'jungle_light' : 'fern'), 'foliage', 1)); }
	parts.push(anim(part(place(ico(1, 0), { x: 4, y: 6, z: 2 }), 'glow_pink'), 'glow', 1));
	return merge(parts);
}
// 棕榈两种（绿洲、沙漠河岸）
const palmA = () => palm(3041, 38, { lean: 10 });
const palmB = () => palm(3042, 32, { lean: -8 });
// 柏树
const cypressTree = () => cypress(3051, 48);
// 湿地水塘：一汪不规则的水（流光）、芦苇、睡莲、一朵发光的花
function marshPool() {
	const r = rng(3061);
	const pond = new THREE.CircleGeometry(20, 14);
	const p = pond.attributes.position;
	for (let i = 1; i < p.count; i++) { const k = 1 + r.range(-0.2, 0.2); p.setXY(i, p.getX(i) * k * 1.2, p.getY(i) * k); }
	pond.rotateX(-Math.PI / 2); pond.translate(0, 0.4, 0);
	const parts = [part(wobble(place(new THREE.CylinderGeometry(24, 26, 0.6, 14), { y: 0, sx: 1.2 }), 1, 0.1, 3061, 0), 'mud'), anim(part(pond, (c) => (Math.hypot(c.x / 1.2, c.z) < 10 ? 'pond_deep' : 'pond')), 'water', 1)];
	for (let k = 0; k < 4; k++) { const a = r() * Math.PI * 2, d = r.range(4, 14); parts.push(anim(part(place(new THREE.CircleGeometry(2, 7, 0.4, Math.PI * 1.8), { x: Math.cos(a) * d * 1.1, y: 0.6, z: Math.sin(a) * d, rx: -Math.PI / 2 }), 'lily'), 'water', 0.3)); }
	parts.push(reedClump(-22, 4, 18, 3062), reedClump(18, -12, 16, 3063), anim(part(place(new THREE.ConeGeometry(1.2, 1.4, 6), { x: 6, y: 1.2, z: 4 }), 'glow_pink'), 'glow', 1), marker('bubbles', 0, 0.5, 0));
	return merge(parts);
}
// 绿洲：一汪清水、一圈棕榈、芦苇、两顶小帐、一口井
function oasis(seed) {
	const r = rng(seed);
	const pond = new THREE.CircleGeometry(22, 16);
	const p = pond.attributes.position;
	for (let i = 1; i < p.count; i++) { const k = 1 + r.range(-0.15, 0.15); p.setXY(i, p.getX(i) * k, p.getY(i) * k); }
	pond.rotateX(-Math.PI / 2); pond.translate(0, 0.5, 0);
	const parts = [part(wobble(place(new THREE.CylinderGeometry(30, 32, 0.8, 16), { y: 0 }), 1, 0.1, seed, 0), (c, f) => (f % 3 ? 'sand_dark' : 'grass_dark')), anim(part(pond, (c) => (Math.hypot(c.x, c.z) < 10 ? 'pond_deep' : 'pool')), 'water', 1)];
	for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2 + r.range(-0.3, 0.3), d = r.range(26, 36); parts.push(palm(seed + k, r.range(30, 46), { x: Math.cos(a) * d, z: Math.sin(a) * d, lean: r.range(-10, 10) })); }
	parts.push(reedClump(-18, 14, 14, seed + 10), reedClump(20, -10, 12, seed + 11));
	for (const [x, z] of [[34, 30], [-36, -26]]) { parts.push(part(place(new THREE.ConeGeometry(7, 9, 4), { x, y: 4.5, z, ry: 0.4 }), (c, f) => (f % 2 ? 'cult_red_dark' : 'bone_warm'))); }
	parts.push(part(lathe([[4, 0], [4, 3], [3, 3.4], [3, 1], [0.01, 1]], 10), 'sandstone').translate(-30, 0, 20));
	return merge(parts);
}
// 泛滥平原：湿草地（一丛丛青草、几洼积水）、芦苇丛
function wetGrass() {
	const r = rng(3071);
	const parts = [];
	for (let k = 0; k < 12; k++) { parts.push(grass(3072 + k, r.range(-26, 26), r.range(-26, 26), r.range(6, 12), { n: 7, cols: ['grass', 'reed', 'grass_light'] })); }
	for (let k = 0; k < 3; k++) { parts.push(anim(part(place(new THREE.CircleGeometry(r.range(4, 7), 8), { x: r.range(-20, 20), y: 0.3, z: r.range(-20, 20), rx: -Math.PI / 2 }), 'pond'), 'water', 1)); }
	return merge(parts);
}
const floodReeds = () => merge([reedClump(-6, 0, 20, 3081), reedClump(8, 8, 18, 3082), reedClump(4, -10, 16, 3083), grass(3084, -12, 10, 8, { cols: ['reed', 'grass'] })]);
// 火山土：蕨丛、长苔的火山石、一截烧焦的枯树桩（缝里还透红）、玄武岩柱
const volcanicFerns = () => merge([fern(3091, -10, 0, 12), fern(3092, 10, 6, 10), fern(3093, 2, -10, 9), rocks(3094, 2, 4, { cols: ['basalt', 'ink_light'], top: 'moss', x: 16, z: -8 })]);
const volcanicMossRocks = () => rocks(3101, 4, 9, { cols: ['basalt', 'ink_light'], top: 'moss', topChance: 0.8 });
function volcanicSnag() {
	return merge([deadTree(3111, 28, { col: 'charred' }), anim(part(beam([0, 2, 0.8], [0.6, 14, 1.4], 0.8, 0.4), 'ember'), 'lava', 1), rocks(3112, 2, 4, { cols: ['basalt', 'ink'], top: 'moss', x: 10, z: 6 }), marker('smoke', 1, 26, 0)]);
}
const basaltColumns = () => basaltCluster(3121, 8, 16);

export const FEATURES = [
	F('Prim_Tree_Oak', oak), F('Prim_Tree_Beech', beech), F('Prim_Tree_Ash', ash), F('Prim_Bush_Forest', forestBush),
	F('Prim_Tree_Spruce_A', spruceA), F('Prim_Tree_Spruce_B', spruceB), F('Prim_Tree_Larch', larch),
	F('Prim_Tree_SnowSpruce_A', snowSpruceA), F('Prim_Tree_SnowSpruce_B', snowSpruceB),
	F('Prim_Tree_Buttress_A', buttressA), F('Prim_Tree_Buttress_B', buttressB),
	F('Prim_Tree_Palm_A', palmA), F('Prim_Tree_Palm_B', palmB), F('Prim_Rain_Understory', understory), F('Prim_Tree_Cypress', cypressTree),
	F('Prim_Marsh_Pool', marshPool, 'water'), F('Prim_Oasis_A', () => oasis(3131), 'water'), F('Prim_Oasis_B', () => oasis(3141), 'water'),
	F('Prim_Group_Flood_WetGrass', wetGrass), F('Prim_Group_Flood_Reeds', floodReeds),
	F('Prim_Group_Volcanic_Ferns', volcanicFerns), F('Prim_Group_Volcanic_MossRocks', volcanicMossRocks, 'rock'), F('Prim_Group_Volcanic_Snag', volcanicSnag), F('Prim_Basalt_Columns', basaltColumns, 'rock'),
];
