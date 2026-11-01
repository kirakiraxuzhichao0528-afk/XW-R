// 构筑神迹 · 远古九座（地图美术重做 R-4）：现实原型 + 所属神（途径）的母题；铺满一格、够高够显眼；带灯与粒子（效果描述）。
// 名字 Prim_CW_<Wonders.csv 的 Id>；门朝 +Z；格心原点、格子顶面 y = 0。九神母题（美术总纲第四节丙）：犹格 门·拱·钥·金球 · 达贡 海蚀拱·贝·珊瑚 ·
// 克图格亚 炉·火·玄武岩·熔岩纹 · 格赫罗斯 石像列·眼纹·方尖碑 · 伊格 鳞·螺旋·蛇 · 克苏鲁 沉没的斜角建筑·海藻·歪门 · 撒托古亚 冰封·蜂巢穴室·茧 ·
// 伊塔库亚 帐·风幡·高台·鸟羽 · 哈斯塔 剧场·面具·黄幔·颓靡宫殿。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye, tentacle, crystals, glyphSlab, runeRing, floaters, figure } from './relics.mjs';
import { cbox, masonry, roundMasonry, roof, conicalRoof, windowAt, plankDoor, stoneSteps, fineColumn, cornice } from './detail.mjs';
import { candle, sigil, skulls, flag } from './arch.mjs';
import { AT, ROT, archedWall, archedBlock, pinnacle, spire, crenellation, turret, bunting, tree, dome } from './gothic.mjs';
import { bx, liteRoof, liteWindow, inHex, HEX_R } from './city.mjs';

// 画风重做（用户 2026-11-01）：神迹保留这一版模型与全部特效、交互，只换渲染；但不要地砖、不要格边一圈台沿——
// 地基改成空的，整座往下挪 3 厘米（原地基的厚度），落在格子顶面上（发射点标记跟着挪；效果数据里的位置差 3 厘米，不改）
export const CW = (id, build, fx = null, extra = {}) => ({ name: 'Prim_CW_' + id, build: () => build().translate(0, -3, 0), fx, react: 'building', ...extra });
/** 构筑神迹的地基：原来是铺满整格的石板 + 一圈矮台沿，现在是空几何（各神迹的调用不用改） */
export const cwBase = () => {
	const g = new THREE.BufferGeometry();
	g.setAttribute('position', new THREE.Float32BufferAttribute([], 3));
	g.setAttribute('normal', new THREE.Float32BufferAttribute([], 3));
	g.setAttribute('color', new THREE.Float32BufferAttribute([], 4));
	g.setAttribute('uv1', new THREE.Float32BufferAttribute([], 2));
	return g;
};
/** 金球簇（犹格的母题） */
export function goldOrbs(x, y, z, n, seed, spread = 5) { const r = rng(seed); const parts = []; for (let k = 0; k < n; k++) { parts.push(part(place(ico(r.range(1.4, 3.4), 2), { x: x + r.range(-spread, spread) * 0.5, y: y + r.range(0, spread), z: z + r.range(-spread, spread) * 0.5 }), k % 3 ? 'gold' : 'glow_gold')); } return merge(parts); }

// ================================================================ 伊什塔尔城门（犹格 · 远古）：釉蓝砖的双塔大门（高 90），塔身一排排金色的狮与龙浮雕、城垛；正中大拱门，拱顶一只金眼钥石、门洞透金光；
// 塔顶一簇聚合的金球；门前一条两侧釉蓝砖墙的游行大道
function ishtarGate() {
	const parts = [cwBase(5001, ['glaze_blue', 'glaze_light', 'ink_light'], ['sandstone', 'bone_warm'], 40)];
	const brick = (c, f) => (Math.floor(c.y / 3) % 7 === 3 ? 'gold' : f % 4 ? 'glaze_blue' : 'glaze_light');
	for (const s of [-1, 1]) {
		const tw = masonry(26, 72, 26, { x: s * 26, y: 3, z: -20, cols: ['glaze_blue', 'glaze_blue', 'glaze_light'], mortar: 'ink', course: 4.5, block: 7, seed: 5002 + s });
		parts.push(tw, crenellation(27, 27, 75, { col: 'glaze_blue', h: 4, gap: 3.2 }).translate(s * 26, 0, -20));
		for (let row = 0; row < 4; row++) { for (let k = 0; k < 3; k++) { const y = 14 + row * 14, x = s * 26 - 8 + k * 8; parts.push(part(wobble(place(new THREE.BoxGeometry(6, 5, 1.2), { x, y, z: -6.6 }), 0.3, 0.3, row * 3 + k, 0.2), row % 2 ? 'gold' : 'bone_warm'), part(place(new THREE.ConeGeometry(0.8, 2.4, 4), { x: x + 2.6, y: y + 3, z: -6.4, rz: -0.6 }), 'gold')); } }
		parts.push(goldOrbs(s * 26, 80, -20, 9, 5003 + s, 8));
	}
	parts.push(masonry(26, 52, 20, { y: 3, z: -20, cols: ['glaze_blue', 'glaze_light'], mortar: 'ink', course: 4.5, block: 7, seed: 5005 }));
	parts.push(archedWall(26, 40, 21, 1, 14, 34, { type: 'round', col: 'glaze_blue', back: 'glow_gold', trim: 'gold', y: 3, z: -20 }));
	parts.push(cbox(6, 6, 2, 'gold', { y: 3 + 36, z: -9, b: 0.5 }), eye(0, 3 + 39, -7.6, 2.4, 'glow_gold', { lid: 'gold', white: 'bone_warm' }), crenellation(27, 21, 55, { col: 'glaze_blue', h: 3.4 }).translate(0, 0, -20));
	for (const s of [-1, 1]) { parts.push(masonry(6, 22, 60, { x: s * 22, y: 3, z: 40, cols: ['glaze_blue', 'glaze_light'], mortar: 'ink', course: 3, block: 5, seed: 5006 + s })); for (let k = 0; k < 5; k++) { parts.push(part(place(new THREE.BoxGeometry(1.2, 5, 7), { x: s * 18.8, y: 12, z: 18 + k * 11 }), k % 2 ? 'gold' : 'bone_warm')); } }
	parts.push(marker('motes', 0, 30, -20));
	return merge(parts);
}
const ISHTAR_FX = () => [{ type: 'light', pos: [0, 30, -6], color: '#ffcc55', intensity: 3.4, radius: 320, pulse: 0.6 }, { type: 'particles', kind: 'fireflies', pos: [0, 70, -20], count: 50, radius: 40, height: 30, color: '#ffd76a', size: 4 }];

// ================================================================ 大浴场（达贡 · 远古）：摩亨佐-达罗的大浴池——砖砌高台、台阶下到一方深池（水流光），四周一圈砖柱回廊；
// 池的一端立着一座海蚀拱（藤壶、贝壳），拱下一根触须从水里伸出来；回廊顶上一圈贝壳形的小穹
function greatBath() {
	const parts = [cwBase(5101, ['brick', 'brick_dark', 'terracotta'], ['sandstone', 'brick'], 0)];
	parts.push(masonry(130, 10, 110, { y: 3, cols: ['brick', 'brick_dark', 'terracotta'], mortar: 'ink', course: 2.5, block: 6, seed: 5102, top: 'sandstone' }));
	parts.push(cbox(70, 0.6, 46, 'teal_dark', { y: 8, b: 0.1 }), anim(cbox(68, 0.6, 44, 'cetina', { y: 12.6, b: 0.1 }), 'water', 1));
	for (let k = 0; k < 4; k++) { parts.push(cbox(16, 1.4, 4, 'sandstone', { y: 13 - k * 1.4, z: 24 + k * 3, b: 0.2 })); }
	for (let i = 0; i < 12; i++) { for (const s of [-1, 1]) { const x = -55 + i * 10; parts.push(cbox(4, 20, 4, 'brick', { x, y: 13, z: s * 44, b: 0.3 }), part(place(new THREE.SphereGeometry(3, 8, 4, 0, Math.PI * 2, 0, Math.PI / 2), { x, y: 33, z: s * 44 }), (c, f) => (f % 2 ? 'flesh' : 'bone_warm'))); } }
	for (const s of [-1, 1]) { parts.push(cbox(124, 2, 10, 'brick_dark', { y: 33, z: s * 44, b: 0.3 })); }
	const arch = new THREE.TorusGeometry(20, 7, 8, 18, Math.PI);
	parts.push(part(wobble(place(arch, { x: -30, y: 13, z: 0, ry: Math.PI / 2 }), 1.4, 0.15, 5103, 0.3), (c, f) => (f % 5 === 0 ? 'teal' : f % 3 ? 'granite' : 'teal_dark')));
	for (let k = 0; k < 14; k++) { const a = (k / 14) * Math.PI; parts.push(part(place(new THREE.ConeGeometry(1.2, 2.4, 5), { x: -30, y: 13 + Math.sin(a) * 27, z: Math.cos(a) * 27 }), 'bone_warm')); }
	for (const g of tentacle([[-24, 12, 4], [-18, 30, 8], [-22, 44, 2], [-28, 50, -2]], 4, 0.8, 'teal_dark', 'teal', 'glow_teal')) { parts.push(anim(g, 'tentacle', (x, y) => THREE.MathUtils.clamp((y - 12) / 40, 0, 1))); }
	parts.push(marker('bubbles', 10, 13, 0), marker('steam', -10, 13, 10));
	return merge(parts);
}
const BATH_FX = () => [{ type: 'light', pos: [-20, 30, 0], color: '#4fd8bd', intensity: 3, radius: 300, pulse: 0.8 }, { type: 'particles', kind: 'steam', pos: [0, 13, 0], count: 40, radius: 30, height: 40, color: '#e8f4f2', color2: '#9ac0c0', size: 10, speed: 0.3 }];

// ================================================================ 埃特曼安吉（克图格亚 · 远古）：巴比伦大塔庙——七层阶梯台（高 130），正面一道直上的大坡道、两侧斜坡道，
// 每层台沿一道熔岩裂纹透红光，顶上一座釉蓝小神庙，庙顶燃着一团常火
function etemenanki() {
	const parts = [cwBase(5201, ['sandstone', 'adobe', 'sandstone_dark'], ['adobe', 'sandstone'], 0)];
	const tiers = 7;
	for (let k = 0; k < tiers; k++) {
		const w = 150 - k * 18, h = 15, y = 3 + k * h;
		parts.push(masonry(w, h, w * 0.9, { y, cols: k % 2 ? ['adobe', 'adobe_dark'] : ['sandstone', 'sandstone_dark'], mortar: 'brick_dark', course: 3, block: 8, seed: 5202 + k }));
		parts.push(bx(w + 0.4, 0.8, w * 0.9 + 0.4, 'lava', { y: y + h - 2 }));
	}
	parts.push(part(beam([0, 3, 76], [0, 3 + 4 * 15, 20], 18, 2), 'adobe_light'));
	for (let k = 0; k < 20; k++) { parts.push(bx(17, 0.8, 1.2, k % 2 ? 'adobe' : 'adobe_light', { y: 3 + k * 3, z: 74 - k * 2.8 })); }
	for (const s of [-1, 1]) { parts.push(part(beam([s * 70, 3, 64], [s * 20, 3 + 2 * 15, 60], 10, 1.6), 'adobe_light')); }
	const top = 3 + tiers * 15;
	parts.push(masonry(26, 20, 22, { y: top, cols: ['glaze_blue', 'glaze_light'], mortar: 'ink', course: 3, block: 4, seed: 5210 }), archedWall(26, 16, 0.8, 1, 8, 13, { type: 'round', col: 'glaze_blue', back: 'glow_red', trim: 'gold', y: top, z: 11.4 }));
	parts.push(part(lathe([[0.01, 0], [7, 1], [8, 5], [6, 6], [0.01, 6]], 12), 'brass_dark').translate(0, top + 20, 0));
	for (let k = 0; k < 4; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(8 - k * 1.6, 0), { y: top + 30 + k * 6, sy: 2, ry: k }), k % 2 ? 'glow_gold' : 'lava_hot'), 'flame', 'height')); }
	parts.push(marker('fire', 0, top + 26, 0));
	return merge(parts);
}
const ETEMEN_FX = () => [{ type: 'light', pos: [0, 150, 0], color: '#ff7a2a', intensity: 4, radius: 420, pulse: 1.6 }, { type: 'particles', kind: 'embers', pos: [0, 135, 0], count: 90, radius: 14, height: 120, color: '#ffd08a', color2: '#ff3a1a', size: 4 }];

// ================================================================ 巨石阵（格赫罗斯 · 远古）：一圈砂岩巨石（立石顶着横石）和内圈五组三石塔，每块立石上刻着一只发红光的眼；
// 中心祭坛石；外圈一圈背对着阵、低头站着的石像（被看着的东西会慢下来）
function stonehenge() {
	const r = rng(5301);
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'grass_dark' : 'ink_light'))];
	parts.push(part(place(new THREE.TorusGeometry(78, 3, 3, 48), { y: 3, rx: Math.PI / 2 }), 'mud'));
	const n = 22, R0 = 48;
	for (let k = 0; k < n; k++) {
		const a = (k / n) * Math.PI * 2;
		if (k % 11 === 7) { continue; }
		parts.push(part(wobble(place(new THREE.BoxGeometry(7, 26, 4.4, 1, 3, 1), { x: Math.cos(a) * R0, y: 16, z: Math.sin(a) * R0, ry: -a + Math.PI / 2 }), 0.6, 0.2, k, 0.2), (c, f) => (f % 3 ? 'granite' : 'granite_dark')));
		parts.push(eye(Math.cos(a) * (R0 - 2.4), 20, Math.sin(a) * (R0 - 2.4), 1.6, 'glow_red', { ry: -a - Math.PI / 2, lid: 'granite_dark', white: 'ink' }));
		if (k % 2 === 0) { const a1 = ((k + 1) / n) * Math.PI * 2; parts.push(part(beam([Math.cos(a) * R0, 30.6, Math.sin(a) * R0], [Math.cos(a1) * R0, 30.6, Math.sin(a1) * R0], 6, 4), 'granite')); }
	}
	for (let k = 0; k < 5; k++) {
		const a = Math.PI * (0.25 + k * 0.375), d = 26, h = 30 + k * 4;
		for (const s of [-1, 1]) { const o = a + s * 0.16; parts.push(part(wobble(place(new THREE.BoxGeometry(8, h, 5), { x: Math.cos(o) * d, y: 3 + h / 2, z: Math.sin(o) * d, ry: -a + Math.PI / 2 }), 0.6, 0.2, k * 2 + s, 0.2), 'granite_dark')); }
		parts.push(part(place(new THREE.BoxGeometry(14, 5, 6), { x: Math.cos(a) * d, y: 3 + h + 2.5, z: Math.sin(a) * d, ry: -a + Math.PI / 2 }), 'granite'));
	}
	parts.push(glyphSlab(0, 0, 18, 4, { y: 3, stone: 'granite_dark', glow: 'glow_red', seed: 5302, lean: -Math.PI / 2 + 0.05 }));
	for (let k = 0; k < 14; k++) { const a = (k / 14) * Math.PI * 2 + 0.1, d = 84; const g = figure(0, 0, 14, 'granite', { hood: true }); g.rotateX(0.25); g.rotateY(-a + Math.PI / 2); g.translate(Math.cos(a) * d, 3, Math.sin(a) * d); parts.push(g); }
	return merge(parts);
}
const HENGE_FX = () => [{ type: 'light', pos: [0, 40, 0], color: '#ff3a4a', intensity: 3, radius: 320, pulse: 0.5 }, { type: 'mist', pos: [0, 6, 0], inner: 30, outer: 110, color: '#d8d0e0', opacity: 0.4 }, { type: 'particles', kind: 'motes', pos: [0, 4, 0], count: 50, radius: 60, height: 40, color: '#ff9a9a', size: 2.6 }];

// ================================================================ 空中花园（伊格 · 远古）：一座阶梯形的花园塔（五层台，高 110），每层台沿垂下一排排绿藤、开花，
// 台与台之间几道瀑布；一条金鳞石蛇顺着台子盘旋而上，蛇首在顶上张口吐出泉水
function hangingGardens() {
	const r = rng(5401);
	const parts = [cwBase(5401, ['sandstone', 'adobe'], ['bone_warm', 'sandstone'], 0)];
	for (let k = 0; k < 5; k++) {
		const w = 120 - k * 20, h = 20, y = 3 + k * h;
		parts.push(masonry(w, h, w * 0.85, { y, cols: ['adobe_light', 'sandstone'], mortar: 'adobe_dark', course: 4, block: 7, seed: 5402 + k }));
		parts.push(anim(cbox(w - 2, 2.4, w * 0.85 - 2, 'jungle', { y: y + h, b: 0.6 }), 'foliage', 0.2));
		for (let i = 0; i < Math.floor(w / 7); i++) { for (const s of [-1, 1]) { const x = -w / 2 + 4 + i * 7, len = r.range(6, 14); parts.push(anim(part(place(new THREE.BoxGeometry(2.4, len, 0.8), { x, y: y + h - len / 2, z: s * (w * 0.425 + 0.6) }), r() < 0.25 ? 'flower_purple' : r() < 0.5 ? 'karst_green' : 'jungle'), 'foliage', 0.6)); } }
		for (let i = 0; i < 6; i++) { const a = r() * Math.PI * 2, d = r.range(0, w * 0.35); parts.push(anim(part(wobble(place(ico(r.range(4, 7), 1), { x: Math.cos(a) * d, y: y + h + 3, z: Math.sin(a) * d * 0.8, sy: 0.8 }), 0.6, 0.2, k * 9 + i, 0.3), i % 3 ? 'karst_green' : 'lily_pink'), 'foliage', 0.5)); }
	}
	for (let k = 0; k < 4; k++) { const z = (120 - k * 20) * 0.425 + 1; const g = new THREE.PlaneGeometry(6, 20); g.translate(-30 + k * 14, 3 + k * 20 + 10, z); parts.push(anim(part(g, (c, f) => (f % 2 ? 'foam' : 'pool')), 'water', 1)); }
	const coil = [];
	for (let t = 0; t <= 60; t++) { const a = t * 0.26, y = 6 + t * 1.75, rad = 64 - t * 0.6; coil.push([Math.cos(a) * rad, y, Math.sin(a) * rad * 0.85]); }
	parts.push(part(taperGeo(coil, 4, 3, 140, 8), (c, f) => (Math.floor(f / 16) % 3 === 0 ? 'gold' : 'copper_green')));
	const head = coil[coil.length - 1];
	parts.push(part(wobble(place(new THREE.SphereGeometry(6, 10, 8), { x: head[0], y: head[1] + 3, z: head[2], sx: 1.6 }), 0.4, 0.2, 5403, 0.3), 'copper_green'), part(place(ico(1, 0), { x: head[0] + 6, y: head[1] + 6, z: head[2] + 2 }), 'glow_gold'), marker('bubbles', 0, 103, 0));
	return merge(parts);
}
const GARDEN_FX = () => [{ type: 'light', pos: [0, 120, 0], color: '#ffd76a', intensity: 2.6, radius: 320, pulse: 0.7 }, { type: 'particles', kind: 'leaves', pos: [0, 0, 0], count: 60, radius: 70, height: 110, color: '#ff9ad8', color2: '#8ad06a', size: 3.4 }, { type: 'particles', kind: 'fireflies', pos: [0, 40, 0], count: 40, radius: 70, height: 60, color: '#e8ff9a', size: 3.5 }];

// ================================================================ 金字塔（克苏鲁 · 远古）：三座金字塔（最大高 130）在沙里沉了一半、整体往一边歪（沉没的斜角建筑），
// 塔身缝里长着海藻，入口歪斜、透青光；前面一尊半埋的狮身像只露出头
function pyramids() {
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'sand_light' : 'sandstone_dark'))];
	const r = rng(5501);
	// 一层层石阶垒成的金字塔，整体往一边歪、沉了一截；缝里长海藻，入口歪斜透青光
	const pyr = (x, z, s, tilt, seed) => {
		const parts2 = [];
		const n = Math.round(s / 5);
		for (let k = 0; k < n; k++) { const w = s * 2 * (1 - k / n), h = s * 1.6 / n; parts2.push(bx(w, h, w, k % 2 ? 'sandstone' : 'sand_light', { y: k * h })); }
		parts2.push(bx(s * 0.18, s * 0.22, 2, 'glow_teal', { y: s * 0.1, z: s * 0.86, rz: 0.2 }), bx(s * 0.26, s * 0.06, 3, 'sandstone_dark', { y: s * 0.32, z: s * 0.84 }));
		for (let k = 0; k < 10; k++) { const lvl = Math.floor(r() * n * 0.7), w = s * (1 - lvl / n); parts2.push(anim(part(place(new THREE.BoxGeometry(1.2, r.range(5, 10), 0.6), { x: r.range(-w * 0.8, w * 0.8), y: lvl * s * 1.6 / n - 2, z: w + 0.4 }), 'karst_green'), 'foliage', 0.8)); }
		const m = merge(parts2);
		m.rotateZ(tilt); m.rotateX(-tilt * 0.6); m.translate(x, -s * 0.18, z);
		return m;
	};
	parts.push(pyr(-14, -22, 56, 0.1, 5502), pyr(54, 28, 30, -0.14, 5503), pyr(-58, 50, 24, 0.18, 5504));
	const sph = merge([part(wobble(place(new THREE.SphereGeometry(9, 10, 8), { y: 8, sz: 1.2 }), 0.6, 0.2, 5505, 0.3), 'sandstone'), part(place(new THREE.BoxGeometry(22, 4, 10), { y: 13, x: 0 }), 'glaze_blue'), eye(0, 9, 10, 1.6, 'glow_teal')]);
	parts.push(sph.translate(10, 0, 72));
	return merge(parts);
}
const PYR_FX = () => [{ type: 'light', pos: [-18, 20, 30], color: '#4fd8bd', intensity: 3, radius: 300, pulse: 0.6 }, { type: 'particles', kind: 'ash', pos: [0, 0, 0], count: 90, radius: 110, height: 40, color: '#e8cf9a', color2: '#c8a870', size: 2.6, speed: 1 }];

// ================================================================ 拉斯科洞窟（撒托古亚 · 远古）：一座覆着雪和冰柱的石丘（高 50），丘脚张着洞口，洞里岩壁上的赭红壁画在发光，
// 洞口两侧蜂巢状的冰穴室、几个冬眠的蛹茧透着暖光
function lascaux() {
	const r = rng(5601);
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'snow_shadow' : 'ink_light'))];
	const hill = lathe([[96, -2], [86, 14], [66, 34], [40, 48], [0.01, 52]], 32);
	wobble(hill, 5, 0.03, 5602, 0.4);
	parts.push(part(hill, (c, f) => (c.y > 36 ? (f % 4 ? 'snow' : 'snow_shadow') : f % 3 ? 'granite' : 'granite_dark')));
	parts.push(part(place(new THREE.SphereGeometry(1, 16, 10, 0, Math.PI * 2, 0, Math.PI / 2), { y: 0, z: 70, sx: 26, sy: 24, sz: 18 }), 'ink'));
	for (let k = 0; k < 7; k++) { const a = Math.PI * (0.15 + 0.7 * k / 6); parts.push(part(beam([Math.cos(a) * 18, 4 + Math.sin(a) * 12, 74 + Math.sin(a) * 4], [Math.cos(a) * 18 + 4, 6 + Math.sin(a) * 12, 74 + Math.sin(a) * 4], 2, 0.4), k % 2 ? 'glow_red' : 'glow_gold'), part(place(new THREE.SphereGeometry(1.6, 6, 4), { x: Math.cos(a) * 16, y: 10 + Math.sin(a) * 8, z: 75 }), 'ochre')); }
	for (let k = 0; k < 14; k++) { parts.push(part(place(new THREE.ConeGeometry(1, r.range(4, 9), 5), { x: -22 + k * 3.4, y: 22, z: 84 - Math.abs(k - 7) * 0.8, rx: Math.PI }), 'ice_side')); }
	for (const s of [-1, 1]) { for (let k = 0; k < 6; k++) { const x = s * (40 + (k % 3) * 9), y = 5 + Math.floor(k / 3) * 9; parts.push(part(place(new THREE.CylinderGeometry(4.4, 4.4, 2, 6), { x, y, z: 60 - Math.abs(x) * 0.3, rx: Math.PI / 2 }), 'ice_top'), part(place(new THREE.CircleGeometry(3.2, 6), { x, y, z: 61.1 - Math.abs(x) * 0.3 }), k % 2 ? 'ink' : 'glow_gold')); } }
	for (const [x, z] of [[-30, 82], [32, 80], [0, 92]]) { parts.push(part(wobble(place(new THREE.SphereGeometry(4, 10, 8), { x, y: 5, z, sy: 1.6 }), 0.4, 0.3, x, 0.2), 'bone_warm'), anim(cbox(0.6, 4, 0.3, 'glow_gold', { x, y: 3, z: z + 3.8, b: 0.05 }), 'glow', 1)); }
	return merge(parts);
}
const LASCAUX_FX = () => [{ type: 'light', pos: [0, 12, 80], color: '#ffaa55', intensity: 3, radius: 220, pulse: 0.4 }, { type: 'particles', kind: 'snow', pos: [0, 0, 0], count: 140, radius: 110, height: 120, color: '#ffffff', size: 3, speed: 0.4 }];

// ================================================================ 阿耳忒弥斯神庙（伊塔库亚 · 远古）：高台上的双排柱大神庙（高 70、柱子一圈两层），白石与浅蓝，
// 屋脊与四角插着长长的风幡（会飘），柱头挂鸟羽，台阶前一对高杆风铃；整座庙立在高出地面的台上（高台）
function artemis() {
	const parts = [cwBase(5701, ['marble_shade', 'bone_warm'], ['marble', 'marble_shade'], 60)];
	for (let k = 0; k < 4; k++) { parts.push(cbox(120 - k * 6, 3, 90 - k * 6, k % 2 ? 'marble_shade' : 'marble', { y: 3 + k * 3, b: 0.4 })); }
	const y0 = 15;
	const cols = [];
	for (const [w, d, nx, nz] of [[96, 66, 9, 6], [80, 50, 7, 4]]) { for (let i = 0; i < nx; i++) { for (let j = 0; j < nz; j++) { if (i > 0 && i < nx - 1 && j > 0 && j < nz - 1) { continue; } cols.push(fineColumn(-w / 2 + (w * i) / (nx - 1), -d / 2 + (d * j) / (nz - 1), 40, 2.2, { y: y0, col: 'marble', cap: 'ice_side' })); } } }
	parts.push(...cols, cbox(50, 34, 26, 'bone_warm', { y: y0, b: 0.4 }));
	parts.push(cbox(104, 4, 74, 'marble_shade', { y: y0 + 40, b: 0.5 }), roof(104, 74, 16, y0 + 44, { kind: 'tile', cols: ['ice_side', 'ice_deep'], over: 2, gableCol: 'marble', ridge: 'gold', seed: 5702 }).rotateY(Math.PI / 2));
	for (const [x, z, h] of [[0, 0, 40], [-52, -37, 26], [52, -37, 26], [-52, 37, 26], [52, 37, 26]]) {
		const top = (x === 0 ? y0 + 60 : y0 + 44) + h;
		parts.push(bx(0.8, h, 0.8, 'ink', { x, y: top - h, z }));
		const cloth = new THREE.BoxGeometry(24, 3, 0.3, 12, 1, 1);
		const p = cloth.attributes.position;
		for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 0.4) * 2); p.setY(i, p.getY(i) - (p.getX(i) + 12) * 0.12); }
		cloth.translate(x - 12.4, top - 4, z);
		parts.push(anim(part(cloth, (c, f) => (f % 6 < 3 ? 'civ' : 'ice_side')), 'cloth', (xx) => THREE.MathUtils.clamp((x - xx) / 24, 0, 1)));
		for (let k = 0; k < 4; k++) { parts.push(anim(part(place(new THREE.ConeGeometry(0.8, 6, 4), { x: x + (k - 1.5) * 1.2, y: top + 2, z, rz: (k - 1.5) * 0.3, sz: 0.3 }), 'bone_warm'), 'cloth', 0.5)); }
	}
	parts.push(stoneSteps(40, 4, 3, 3, 45, { cols: ['marble', 'marble_shade'] }));
	return merge(parts);
}
const ARTEMIS_FX = () => [{ type: 'light', pos: [0, 50, 40], color: '#c8e8ff', intensity: 2.4, radius: 300, pulse: 0.4 }, { type: 'particles', kind: 'leaves', pos: [0, 30, 0], count: 50, radius: 90, height: 90, color: '#ffffff', color2: '#c8e0f0', size: 3.4, speed: 1.4 }];

// ================================================================ 德尔斐神谕（哈斯塔 · 远古）：依山的台地——下层一座半圆露天剧场（石阶、台口挂黄幔、台中一张白面具），
// 上层阿波罗神庙（柱廊、黄瓦），庙前地裂里冒出黄色的蒸汽（神谕的雾），岩壁上一块块刻着黄印
function delphi() {
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'dry_grass_dark' : 'ink_light'))];
	parts.push(part(wobble(lathe([[70, -2], [64, 20], [50, 44], [28, 56], [0.01, 58]], 24), 3, 0.04, 5801, 0.3).translate(0, 0, -40), (c, f) => (f % 3 ? 'granite' : 'rock')));
	for (let k = 0; k < 8; k++) { const g = new THREE.CylinderGeometry(58 - k * 5.4, 58 - k * 5.4, 2.4 + k * 2.4, 32, 1, false, Math.PI * 0.62, Math.PI * 0.76); g.translate(0, 3 + (1.2 + k * 1.2), 30); parts.push(part(g, k % 2 ? 'marble_shade' : 'marble')); }
	parts.push(cbox(36, 3, 10, 'marble', { y: 3, z: 56, b: 0.3 }), cbox(34, 14, 2, 'marble_shade', { y: 6, z: 62, b: 0.3 }));
	for (const s of [-1, 1]) { const c = new THREE.BoxGeometry(10, 14, 0.3, 5, 5, 1); const p = c.attributes.position; for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 1.2) * 0.8); } parts.push(anim(part(place(c, { x: s * 12, y: 13, z: 61 }), (cc, f) => (f % 6 < 2 ? 'yellow_dark' : 'yellow_silk')), 'cloth', 'height')); }
	parts.push(part(place(new THREE.SphereGeometry(4, 12, 8, 0, Math.PI * 2, 0, Math.PI / 2), { y: 16, z: 60, rx: Math.PI / 2, sy: 0.5 }), 'bone_warm'));
	const ty = 44;
	parts.push(cbox(60, 4, 36, 'marble_shade', { y: ty, z: -46, b: 0.4 }));
	for (let i = 0; i < 6; i++) { for (const s of [-1, 1]) { parts.push(fineColumn(-25 + i * 10, -46 + s * 16, 24, 1.6, { y: ty + 4, col: 'marble', cap: 'yellow_dark' })); } }
	parts.push(cbox(58, 3, 36, 'marble', { y: ty + 28, z: -46, b: 0.4 }), roof(58, 36, 10, ty + 31, { kind: 'tile', cols: ['yellow_silk', 'yellow_dark'], over: 1.6, gableCol: 'marble', ridge: 'gold', seed: 5802 }).rotateY(Math.PI / 2).translate(0, 0, -46));
	parts.push(part(beam([-14, ty + 1, -20], [14, ty + 1, -22], 4, 2), 'ink'), marker('steam', 0, ty + 2, -21), marker('steam', -8, ty + 2, -20));
	for (let k = 0; k < 5; k++) { const a = -0.9 + k * 0.45; parts.push(glyphSlab(Math.sin(a) * 76, Math.cos(a) * 76 - 50, 10, 16, { ry: a + Math.PI, y: 20 + k * 3, stone: 'granite', glow: 'glow_yellow', seed: 5803 + k })); }
	return merge(parts);
}
const DELPHI_FX = () => [{ type: 'light', pos: [0, 60, -20], color: '#ffe066', intensity: 3, radius: 320, pulse: 0.9 }, { type: 'particles', kind: 'steam', pos: [0, 46, -21], count: 60, radius: 10, height: 70, color: '#ffe88a', color2: '#c8b04a', size: 12, speed: 0.4 }];

export const CW_ANCIENT = [
	CW('IshtarGate', ishtarGate, ISHTAR_FX),
	CW('GreatBath', greatBath, BATH_FX),
	CW('Etemenanki', etemenanki, ETEMEN_FX),
	CW('Stonehenge', stonehenge, HENGE_FX),
	CW('HangingGardens', hangingGardens, GARDEN_FX),
	CW('Pyramids', pyramids, PYR_FX),
	CW('LascauxCave', lascaux, LASCAUX_FX),
	CW('TempleOfArtemis', artemis, ARTEMIS_FX),
	CW('OracleOfDelphi', delphi, DELPHI_FX),
];
