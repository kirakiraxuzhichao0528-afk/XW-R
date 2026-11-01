// 画风重做 · 第 7 批：植被装饰组（用户 2026-11-01 放行了 style_ground.html 的样子）。
// 一件 = 一簇一种东西（同审核页的 scatter：簇内 1 ~ 5 件挤在半径 0.2 米里，树 0.32 米），进 UE 由 MapDecor.csv 每格撒 1 ~ 3 簇。
// 大件（树、灌木、大石、发光的东西）与细节件（草、花、小石）分开成不同的件，UE 里细节件按距离淡出。
import { THREE, C, T, Batch, rng } from './kit.mjs';
import * as F from './flora.mjs';

// 一件植物按自己的根缩放（同 style_map.html 的 scaled）；detail 打细节件标记
function scaled(B, x, y, z, k, detail) { const M = T(x, y, z, 0, 0, 0, k).multiply(T(-x, -y, -z)); return { add: (ud, g, m) => B.add(detail ? { ...(typeof ud === 'number' ? { col: ud } : ud), detail: true } : ud, g, m ? M.clone().multiply(m) : M) }; }
const FLOWER_COLS = [C.petal_red, C.petal_white, C.petal_yellow, C.petal_blue];

// [生成函数, 大件, 一簇几件 [少, 多], 簇半径]
export const FLORA = {
	// 草原（温带）
	Grass_Clump: [(B, x, y, z, r) => F.grass(B, x, y, z, r, 'g_temperate', 1.1), false, [3, 5]],
	Grass_FlowersRW: [(B, x, y, z, r) => F.flowers(B, x, y, z, r, r() < 0.5 ? C.petal_red : C.petal_white, 6), false, [3, 5]],
	Grass_FlowersYB: [(B, x, y, z, r) => F.flowers(B, x, y, z, r, r() < 0.5 ? C.petal_yellow : C.petal_blue, 6), false, [3, 5]],
	Grass_Bush: [F.bush, true, [1, 2]],
	Grass_Tree: [(B, x, y, z, r) => F.decidTree(B, x, y, z, r, 1, r() < 0.5 ? 'decid' : 'decid3'), true, [1, 2]],
	Grass_Rocks: [F.rocks, false, [2, 4]],
	Grass_Mushrooms: [F.mushrooms, false, [3, 5]],
	// 平原
	Plains_Grass: [(B, x, y, z, r) => F.grass(B, x, y, z, r, 'g_plains', 1.2), false, [3, 5]],
	Plains_Sage: [F.sage, false, [3, 5]],
	Plains_Flowers: [(B, x, y, z, r) => F.flowers(B, x, y, z, r, C.petal_yellow, 5), false, [3, 5]],
	Plains_Tree: [(B, x, y, z, r) => F.decidTree(B, x, y, z, r, 0.9, 'decid2'), true, [1, 2]],
	// 沙漠
	Desert_Thorn: [F.thorn, false, [3, 5]],
	Desert_RedRocks: [F.redRocks, true, [1, 2]],
	Desert_Tamarisk: [F.tamarisk, true, [1, 2]],
	Desert_Saxaul: [F.saxaul, true, [1, 2]],
	Desert_Grass: [(B, x, y, z, r) => F.grass(B, x, y, z, r, 'g_desert', 1.0), false, [3, 5]],
	Desert_Bones: [F.bones, false, [2, 3]],
	// 苔原
	Tundra_Moss: [F.mossTuft, false, [3, 5]],
	Tundra_Shrub: [F.dwarfShrub, false, [3, 5]],
	Tundra_Grass: [(B, x, y, z, r) => F.grass(B, x, y, z, r, 'g_tundra', 0.9), false, [3, 5]],
	Tundra_Rocks: [(B, x, y, z, r) => F.rocks(B, x, y, z, r, 1, [0x9aa09a, 0x7a8480]), false, [2, 4]],
	Tundra_Pine: [F.pine, true, [1, 2]],
	// 雪原
	Snow_DeadTree: [F.deadTree, true, [1, 2]],
	Snow_Pine: [F.pine, true, [1, 2]],
	Snow_Rocks: [(B, x, y, z, r) => F.rocks(B, x, y, z, r, 1, [0xc8d0e0, 0xa8b0c8], false), true, [1, 3]],
	// 森林（地貌）：树 3 ~ 4 棵挤一簇；林下一簇
	Forest_Decid: [(B, x, y, z, r) => F.decidTree(B, x, y, z, r, 1.1 + r() * 0.3, ['decid', 'decid2', 'decid3'][(r() * 3) | 0]), true, [3, 4], 0.32],
	Forest_Pine: [(B, x, y, z, r) => F.pine(B, x, y, z, r, 1.2 + r() * 0.4), true, [3, 4], 0.32],
	Forest_Under: [(B, x, y, z, r) => (r() < 0.5 ? F.fern(B, x, y, z, r) : F.mushrooms(B, x, y, z, r)), false, [3, 5]],
	// 雨林（地貌）
	Rain_BigLeaf: [F.bigLeaf, true, [1, 2]],
	Rain_Palm: [F.palm, true, [1, 2]],
	Rain_Buttress: [F.buttressTree, true, [1, 2], 0.25],
	Rain_Fern: [(B, x, y, z, r) => F.fern(B, x, y, z, r, 1.3, 'g_rain'), false, [3, 5]],
	Rain_GlowMush: [(B, x, y, z, r) => F.mushrooms(B, x, y, z, r, 1.4, C.mush_cyan, true), true, [2, 3]],
	// 沼泽（地貌）
	Marsh_Reeds: [F.reeds, true, [2, 4]],
	Marsh_Lilies: [F.lilies, false, [3, 5]],
	Marsh_DeadTree: [(B, x, y, z, r) => F.deadTree(B, x, y, z, r, 0.9, C.wood_dk), true, [1, 2]],
	// 火山土（地貌）
	Volc_CharTree: [F.charTree, true, [1, 2]],
	Volc_Crystals: [F.crystals, true, [1, 2]],
	Volc_Fern: [(B, x, y, z, r) => F.fern(B, x, y, z, r, 1, 'g_volc'), false, [3, 5]],
	Volc_Rocks: [(B, x, y, z, r) => F.rocks(B, x, y, z, r, 1, [C.ash, C.char], false), false, [2, 4]],
	// 泛滥平原（地貌）
	Flood_WetGrass: [(B, x, y, z, r) => F.grass(B, x, y, z, r, 'g_marsh', 1.2), false, [4, 6]],
	Flood_Reeds: [F.reeds, true, [2, 3]],
	// 礁（水）
	Reef_Coral: [F.coral, true, [2, 4]],
};

/** 一簇：kind 是 FLORA 的键 */
export function floraCluster(kind, seed = 1) {
	const [fn, big, [lo, hi], rad = 0.2] = FLORA[kind], r = rng(seed * 7 + kind.length * 31), B = new Batch(), g = new THREE.Group();
	const n = lo + Math.floor(r() * (hi - lo + 1)), pts = [];
	for (let k = 0; k < 40 && pts.length < n; k++) { const a = r() * 6.28, d = Math.sqrt(r()) * rad, x = Math.cos(a) * d, z = Math.sin(a) * d; if (pts.every(([px, pz]) => Math.hypot(px - x, pz - z) > (big ? 0.2 : 0.09))) pts.push([x, z]); }
	if (!pts.length) pts.push([0, 0]);
	for (const [x, z] of pts) fn(scaled(B, x, 0, z, 0.85 + r() * 0.3, !big), x, 0, z, r);
	B.into(g);
	return g;
}

// ---------- 地貌整景（一格一件） ----------
// 绿洲：一汪水、湿沙、芦苇、几棵棕榈
export function oasis(seed = 1) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	B.add({ col: 0xc8a070 }, new THREE.CylinderGeometry(0.46, 0.5, 0.01, 18), T(0, 0.005, 0, 0, 0, 0, 1.1, 1, 0.9));
	B.add({ col: 0x3fa8b0, snow: false }, new THREE.CylinderGeometry(0.32, 0.32, 0.012, 18), T(0, 0.008, 0, 0, 0, 0, 1.1, 1, 0.85));
	for (const [x, z] of [[-0.42, -0.2], [0.4, -0.3], [0.2, 0.4]]) F.palm(B, x, 0, z, r, 1.1);
	for (let k = 0; k < 5; k++) { const a = r() * 6.28; F.reeds(B, Math.cos(a) * 0.36, 0, Math.sin(a) * 0.3, r, 0.8); }
	B.into(g); return g;
}
// 浮冰：两三块扁冰
export function iceFloe(seed = 1) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	for (let k = 0; k < 3; k++) { const a = r() * 6.28, d = k ? 0.25 : 0; B.add({ col: k % 2 ? C.ice : 0xeef4fa, snow: false }, new THREE.CylinderGeometry(0.16 - k * 0.03, 0.18 - k * 0.03, 0.05, 7), T(Math.cos(a) * d, 0.0, Math.sin(a) * d, 0, r() * 3, 0, 1, 1, 0.8)); }
	B.into(g); return g;
}
// 地热裂缝：玄武岩柱簇 + 冒汽的裂口（发光）
export function geoVent(seed = 1) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	for (let k = 0; k < 9; k++) { const a = r() * 6.28, d = 0.08 + r() * 0.18; B.add(k % 2 ? 0x2e2630 : 0x3e3440, new THREE.CylinderGeometry(0.035, 0.035, 0.08 + r() * 0.2, 6), T(Math.cos(a) * d, 0.06, Math.sin(a) * d)); }
	B.add({ col: 0xff5a1a, emi: true }, new THREE.BoxGeometry(0.2, 0.006, 0.02), T(0, 0.005, 0.05, 0, 0.4, 0));
	B.into(g); return g;
}
// 火山：火山口（锥 + 口里熔岩发光）
export function volcano(seed = 1) {
	const g = new THREE.Group(), B = new Batch();
	B.add(0x3e3440, new THREE.CylinderGeometry(0.22, 0.62, 0.42, 14, 2, true), T(0, 0.21, 0));
	B.add(0x2e2630, new THREE.CylinderGeometry(0.22, 0.22, 0.02, 14), T(0, 0.38, 0));
	B.add({ col: 0xff5a1a, emi: true }, new THREE.CylinderGeometry(0.17, 0.17, 0.01, 14), T(0, 0.395, 0));
	for (let k = 0; k < 7; k++) { const a = k / 7 * 6.28; B.add({ col: 0xff5a1a, emi: true }, new THREE.BoxGeometry(0.012, 0.18, 0.004), T(Math.cos(a) * 0.38, 0.2, Math.sin(a) * 0.38, Math.sin(a) * 0.9, -a, -Math.cos(a) * 0.9)); }
	B.into(g); void seed; return g;
}
