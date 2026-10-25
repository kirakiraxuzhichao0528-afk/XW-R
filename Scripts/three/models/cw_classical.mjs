// 构筑神迹 · 古典九座（地图美术重做 R-4；规矩见 cw_ancient.mjs 开头）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye, tentacle, crystals, glyphSlab, runeRing, floaters, figure } from './relics.mjs';
import { cbox, masonry, roundMasonry, roof, conicalRoof, windowAt, plankDoor, stoneSteps, fineColumn, cornice } from './detail.mjs';
import { candle, sigil, skulls, flag } from './arch.mjs';
import { AT, ROT, archedWall, archedBlock, pinnacle, spire, crenellation, turret, bunting, tree, dome } from './gothic.mjs';
import { bx, liteRoof, liteWindow, streetBase, inHex, HEX_R } from './city.mjs';
import { CW, cwBase, goldOrbs } from './cw_ancient.mjs';

// ================================================================ 亚历山大图书馆（犹格 · 古典）：柱廊方庭围着一座金穹顶的阅览大殿（穹顶上一圈金球、顶窗是一只金眼），
// 四面柱廊后是一排排透着暖光的书架窗；正门是一道拱门，拱顶一把金钥匙
function greatLibrary() {
	const parts = [cwBase(6001, ['marble_shade', 'bone_warm'], ['marble', 'marble_shade'], 50)];
	parts.push(cbox(150, 3, 130, 'marble', { y: 3, b: 0.4 }));
	for (const [x, z, len, ry] of [[0, -54, 120, 0], [0, 54, 120, 0], [-62, 0, 96, Math.PI / 2], [62, 0, 96, Math.PI / 2]]) {
		const wing = merge([bx(len, 22, 12, 'bone_warm', { z: -4 }), ...Array.from({ length: Math.round(len / 9) }, (_, i) => fineColumn(-len / 2 + 4 + i * 9, 4, 20, 1.3, { col: 'marble', cap: 'gold' })), liteRoof(16, len, 6, 22, ['terracotta', 'cult_red_dark'], { gable: 'marble', seed: 6002 + x + z }).rotateY(Math.PI / 2), ...Array.from({ length: Math.round(len / 9) }, (_, i) => liteWindow(-len / 2 + 4 + i * 9, 8, 2.1, 4, 9))]);
		parts.push(ROT(wing, ry + (z > 0 ? Math.PI : 0) + (x > 0 ? Math.PI : 0), x, z, 6));
	}
	parts.push(roundMasonry(24, 32, { y: 6, cols: ['marble', 'bone_warm'], course: 4, block: 7, seed: 6003 }));
	for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2; parts.push(liteWindow(0, 0, 0, 3, 10).rotateY(-a + Math.PI / 2).translate(Math.cos(a) * 24.2, 16, Math.sin(a) * 24.2)); }
	parts.push(dome(24, 38, { col: 'gold', ribs: 'brass_dark', drum: 'marble', drumH: 6, win: 'glow_gold' }));
	for (let k = 0; k < 10; k++) { const a = (k / 10) * Math.PI * 2; parts.push(part(place(ico(2.2, 2), { x: Math.cos(a) * 26, y: 44, z: Math.sin(a) * 26 }), k % 2 ? 'gold' : 'glow_gold')); }
	parts.push(goldOrbs(0, 70, 0, 9, 6004, 6));
	parts.push(archedWall(30, 30, 6, 1, 16, 24, { type: 'round', col: 'marble', back: 'glow_gold', trim: 'gold', y: 6, z: 60 }));
	parts.push(part(taperGeo([[-4, 32, 64], [4, 32, 64]], 1, 1, 2, 5), 'gold'), part(place(new THREE.TorusGeometry(2.4, 0.8, 4, 10), { x: -5.6, y: 32, z: 64 }), 'gold'));
	return merge(parts);
}
const LIB_FX = () => [{ type: 'light', pos: [0, 60, 0], color: '#ffcc55', intensity: 3.6, radius: 380, pulse: 0.6 }, { type: 'particles', kind: 'motes', pos: [0, 10, 0], count: 60, radius: 50, height: 40, color: '#ffe0a0', size: 2.6 }];

// ================================================================ 亚历山大灯塔（达贡 · 古典）：海岛上三段式高塔（方基、八角中段、圆顶灯亭，高 175），灯亭里燃着青色的海火，
// 塔顶一尊举叉的海神像；塔基被巨大的触须缠着，脚下海蚀拱与贝壳、浪花
function greatLighthouse() {
	const r = rng(6101);
	const parts = [part(wobble(lathe([[100, -6], [92, 4], [70, 8], [0.01, 9]], 32), 3, 0.05, 6101, 0.3), (c, f) => (c.y > 6 ? 'granite' : f % 3 ? 'granite_dark' : 'teal_dark'))];
	parts.push(masonry(46, 70, 46, { y: 8, cols: ['bone_warm', 'marble_shade', 'sandstone'], course: 5, block: 8, seed: 6102 }), crenellation(48, 48, 78, { col: 'bone_warm', h: 3 }));
	for (let k = 0; k < 4; k++) { parts.push(liteWindow(0, 0, 0, 3, 6).rotateY(k * Math.PI / 2).translate(Math.sin(k * Math.PI / 2) * 23.2, 30 + (k % 2) * 16, Math.cos(k * Math.PI / 2) * 23.2)); }
	parts.push(part(place(new THREE.CylinderGeometry(15, 18, 50, 8), { y: 78 + 25 }), (c, f) => (Math.floor(c.y / 6) % 3 === 2 ? 'marble_shade' : 'bone_warm')));
	parts.push(part(place(new THREE.CylinderGeometry(19, 19, 3, 8), { y: 129.5 }), 'ink'));
	parts.push(part(place(new THREE.CylinderGeometry(10, 12, 24, 16), { y: 143 }), 'marble'));
	parts.push(archedWall(18, 18, 0.6, 3, 4, 14, { type: 'round', col: 'marble', back: null, y: 134, z: 8 }));
	for (let k = 0; k < 3; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(6 - k * 1.4, 0), { y: 140 + k * 5, sy: 1.8, ry: k }), k % 2 ? 'glow_teal' : 'glow_pale'), 'flame', 'height')); }
	parts.push(dome(11, 155, { col: 'copper_green', ribs: null, drumH: 0, finial: null, seg: 16 }));
	parts.push(figure(0, 0, 18, 'gold', {}).translate(0, 167, 0), part(beam([4, 170, 0], [6, 190, 0], 0.6, 0.6), 'gold'), part(place(new THREE.ConeGeometry(1.4, 4, 3), { x: 6, y: 191, z: 0 }), 'gold'));
	const coil = [];
	for (let t = 0; t <= 40; t++) { const a = t * 0.4; coil.push([Math.cos(a) * 30, 6 + t * 1.6, Math.sin(a) * 30]); }
	parts.push(anim(part(taperGeo(coil, 6, 2, 100, 8), (c, f) => (f % 8 < 2 ? 'teal' : 'teal_dark')), 'tentacle', (x, y) => THREE.MathUtils.clamp((y - 6) / 70, 0, 1) * 0.4));
	const arch = new THREE.TorusGeometry(16, 5, 6, 12, Math.PI);
	parts.push(part(wobble(place(arch, { x: 60, y: -4, z: 30, ry: 0.6 }), 1, 0.2, 6103, 0.3), 'granite_dark'));
	for (let k = 0; k < 16; k++) { const a = r() * Math.PI * 2, d = r.range(70, 94); parts.push(part(place(new THREE.ConeGeometry(1.6, 2.6, 6), { x: Math.cos(a) * d, y: 6, z: Math.sin(a) * d, rz: Math.PI / 2, ry: a }), k % 2 ? 'flesh' : 'bone_warm')); }
	parts.push(marker('bell', 0, 140, 0));
	return merge(parts);
}
const PHAROS_FX = () => [{ type: 'light', pos: [0, 145, 0], color: '#5affd8', intensity: 6, radius: 700, pulse: 0.9 }, { type: 'particles', kind: 'embers', pos: [0, 140, 0], count: 60, radius: 8, height: 60, color: '#c8fff0', color2: '#2affc8', size: 4 }, { type: 'mist', pos: [0, 4, 0], inner: 60, outer: 130, color: '#d8ecf0', opacity: 0.4 }];

// ================================================================ 兵马俑（克图格亚 · 古典）：几道长坑里一排排陶俑与陶马（赭红陶色），坑上架着木棚；坑后一座封土陵丘，
// 丘顶一座祭火的铜鼎，陶俑胸口一点点透出炉火的红光，坑沿熔岩裂纹
function terracotta() {
	const r = rng(6201);
	const parts = [cwBase(6201, ['mud', 'sand_dark', 'pebble'], ['mud'], 0)];
	for (let p = 0; p < 3; p++) {
		const z = 34 - p * 30;
		parts.push(bx(150, 1, 22, 'ink', { y: 2.6, z }), bx(152, 3, 2, 'brick_dark', { y: 3, z: z - 12 }), bx(152, 3, 2, 'brick_dark', { y: 3, z: z + 12 }), bx(150, 0.6, 1, 'lava', { y: 5.2, z: z - 11 }));
		for (let i = 0; i < 16; i++) { for (let j = 0; j < 3; j++) {
			const x = -68 + i * 9 + r.range(-0.6, 0.6), zz = z - 6 + j * 6;
			if (!inHex(x, zz, 96)) { continue; }
			const g = figure(0, 0, 11, 'terracotta', {});
			g.translate(x, 3.6, zz);
			parts.push(g, part(place(ico(0.6, 0), { x, y: 10.4, z: zz + 1.2 }), 'glow_red'));
		} }
		for (let k = 0; k < 6; k++) { const x = -60 + k * 24; parts.push(bx(1.2, 14, 1.2, 'wood_dark', { x, y: 3, z: z - 12 }), bx(1.2, 14, 1.2, 'wood_dark', { x, y: 3, z: z + 12 })); }
		parts.push(part(place(new THREE.BoxGeometry(150, 1, 28), { y: 17.6, z, rx: 0.08 }), 'wood_dark'));
	}
	parts.push(part(wobble(lathe([[46, -2], [40, 16], [26, 32], [0.01, 36]], 20), 2, 0.05, 6202, 0.3).translate(0, 0, -70), (c, f) => (f % 3 ? 'grass_dark' : 'mud')));
	parts.push(part(lathe([[0.01, 0], [6, 0.5], [7, 6], [5, 7], [0.01, 7]], 10), 'brass_dark').translate(0, 36, -70));
	for (let k = 0; k < 3; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(5 - k, 0), { x: 0, y: 46 + k * 4, z: -70, sy: 1.8 }), k % 2 ? 'glow_gold' : 'lava_hot'), 'flame', 'height')); }
	parts.push(marker('fire', 0, 44, -70));
	return merge(parts);
}
const TERRA_FX = () => [{ type: 'light', pos: [0, 50, -70], color: '#ff6a2a', intensity: 3.4, radius: 300, pulse: 1.4 }, { type: 'particles', kind: 'embers', pos: [0, 44, -70], count: 60, radius: 8, height: 60, color: '#ffc06a', color2: '#ff3a1a', size: 3.6 }];

// ================================================================ 兀鲁伯天文台（格赫罗斯 · 古典）：一座三层圆形的釉蓝天文台楼（拱廊、金饰带），楼中劈开一道巨大的子午弧槽（一路往下的弧形石轨发红光），
// 楼顶一尊独眼观星者石像望着天，四周一圈刻着眼纹的方尖碑
function ulughBeg() {
	const parts = [cwBase(6301, ['sandstone', 'bone_warm'], ['glaze_light', 'bone_warm'], 40)];
	for (let k = 0; k < 3; k++) { parts.push(roundMasonry(48 - k * 6, 16, { y: 3 + k * 16, cols: ['glaze_blue', 'glaze_light', 'bone_warm'], mortar: 'ink', course: 4, block: 7, seed: 6302 + k }), part(place(new THREE.CylinderGeometry(49 - k * 6, 49 - k * 6, 1.6, 32), { y: 3 + (k + 1) * 16 }), 'gold')); }
	for (let k = 0; k < 16; k++) { const a = (k / 16) * Math.PI * 2; parts.push(archedWall(9, 12, 0.8, 1, 5, 9, { type: 'pointed', col: 'glaze_blue', back: 'glow_gold' }).rotateY(-a + Math.PI / 2).translate(Math.cos(a) * 48.6, 3, Math.sin(a) * 48.6)); }
	const arc = [];
	for (let t = 0; t <= 20; t++) { const a = -0.2 + t / 20 * 1.6; arc.push([0, 51 - Math.sin(a) * 46, -Math.cos(a) * 46 + 10]); }
	parts.push(part(taperGeo(arc, 3, 3, 40, 6), 'glow_red'), part(taperGeo(arc.map(([x, y, z]) => [x + 6, y, z]), 2, 2, 40, 6), 'granite_dark'), part(taperGeo(arc.map(([x, y, z]) => [x - 6, y, z]), 2, 2, 40, 6), 'granite_dark'));
	const seer = merge([part(lathe([[6, 0], [5, 10], [3.6, 16], [0.01, 17]], 10), 'granite'), part(place(ico(3.2, 1), { y: 19, sy: 1.1 }), 'granite'), eye(0, 20, 2.6, 1.8, 'glow_red', { rx: -0.6 })]);
	parts.push(seer.translate(0, 51, 0));
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2 + 0.2; const x = Math.cos(a) * 82, z = Math.sin(a) * 82; parts.push(part(place(new THREE.CylinderGeometry(1.4, 3, 34, 4), { x, y: 20, z, ry: Math.PI / 4 }), 'granite'), part(place(new THREE.ConeGeometry(2, 4, 4), { x, y: 39, z, ry: Math.PI / 4 }), 'gold'), eye(x - Math.cos(a) * 2.2, 26, z - Math.sin(a) * 2.2, 1.2, 'glow_red', { ry: -a - Math.PI / 2 })); }
	return merge(parts);
}
const ULUGH_FX = () => [{ type: 'light', pos: [0, 70, 0], color: '#ff3a4a', intensity: 3, radius: 320, pulse: 0.5 }, { type: 'particles', kind: 'fireflies', pos: [0, 60, 0], count: 60, radius: 60, height: 80, color: '#c8d8ff', size: 3 }];

// ================================================================ 奇琴伊察（伊格 · 古典）：库库尔坎金字塔——九层斜坡竖板台、四面大阶梯，阶梯两侧的羽蛇栏杆从顶上一路蜿蜒到底，
// 底下两颗巨大的蛇首；顶上神庙；阶梯上一道金色的蛇影（发光），四周雨林
function chichenItza() {
	const parts = [cwBase(6401, ['karst', 'bone_warm'], ['bone_warm'], 0)];
	for (let k = 0; k < 9; k++) {
		const w = 130 - k * 12, h = 11, y = 3 + k * h;
		parts.push(part(place(new THREE.CylinderGeometry(w * 0.68, w * 0.72, h * 0.5, 4, 1), { y: y + h * 0.25, ry: Math.PI / 4 }), 'bone_warm'), bx(w * 0.96, h * 0.5, w * 0.96, k % 2 ? 'karst' : 'bone_warm', { y: y + h * 0.5 }), bx(w * 0.9, h * 0.18, w * 0.98, 'cult_red_dark', { y: y + h * 0.7 }));
	}
	const top = 3 + 9 * 11;
	for (let side = 0; side < 4; side++) {
		const g = [];
		for (let k = 0; k < 30; k++) { g.push(bx(18, 1.6, 2.4, k % 2 ? 'bone_warm' : 'karst', { y: 3 + k * 3.3, z: 66 - k * 2.0 })); }
		for (const s of [-1, 1]) { const pts = [[s * 10, top, 10], [s * 10.6, 60, 34], [s * 11, 20, 58], [s * 12, 6, 70]]; g.push(part(taperGeo(pts, 2.2, 2.6, 30, 6), (c, f) => (Math.floor(f / 12) % 3 === 0 ? 'gold' : 'copper_green'))); }
		if (side === 0) { for (const s of [-1, 1]) { g.push(part(wobble(place(new THREE.SphereGeometry(6, 10, 8), { x: s * 12, y: 8, z: 76, sz: 1.4 }), 0.5, 0.2, 6402 + s, 0.3), 'copper_green'), part(place(new THREE.ConeGeometry(3, 6, 4), { x: s * 12, y: 5, z: 84, rx: Math.PI / 2 }), 'cult_red'), part(place(ico(1, 0), { x: s * 12 + s * 2.6, y: 11, z: 80 }), 'glow_gold')); } g.push(part(taperGeo([[8, top - 4, 12], [8.6, 70, 28], [9, 36, 48], [9.6, 10, 66]], 1.2, 1.2, 30, 5), 'glow_gold')); }
		const m = merge(g); m.rotateY(side * Math.PI / 2); parts.push(m);
	}
	parts.push(masonry(26, 18, 26, { y: top, cols: ['bone_warm', 'cult_red'], mortar: 'ink', course: 3.5, block: 5, seed: 6403 }), archedWall(26, 14, 0.8, 3, 4, 10, { type: 'rect', col: 'cult_red', back: 'ink', y: top, z: 13.4 }), bx(28, 3, 28, 'bone_warm', { y: top + 18 }));
	return merge(parts);
}
const ITZA_FX = () => [{ type: 'light', pos: [0, 120, 40], color: '#ffd76a', intensity: 3, radius: 360, pulse: 0.8 }, { type: 'particles', kind: 'fireflies', pos: [0, 0, 0], count: 60, radius: 90, height: 60, color: '#e8ff9a', size: 3.6 }];

// ================================================================ 摩索拉斯王陵墓（克苏鲁 · 古典）：高台基 + 一圈爱奥尼柱廊 + 二十四级阶梯形屋顶 + 顶上驷马车像（高 120）；
// 整座陵墓往一边歪、半截沉进了湿地里，柱缝挂着海藻，墓门歪斜透青光
function mausoleum() {
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'moss_dark' : 'ink_light'))];
	parts.push(anim(part(place(new THREE.CircleGeometry(90, 32), { y: 3.2, rx: -Math.PI / 2 }), 'teal_dark'), 'water', 1));
	const m = [];
	m.push(masonry(70, 36, 56, { cols: ['marble_shade', 'bone_warm', 'teal_dark'], mortar: 'ink', course: 5, block: 9, seed: 6501 }));
	for (let i = 0; i < 9; i++) { for (let j = 0; j < 7; j++) { if (i > 0 && i < 8 && j > 0 && j < 6) { continue; } m.push(fineColumn(-30 + i * 7.5, -24 + j * 8, 24, 1.4, { y: 36, col: 'marble', cap: 'teal_dark' })); } }
	m.push(bx(66, 4, 54, 'marble_shade', { y: 60 }));
	for (let k = 0; k < 12; k++) { m.push(bx(62 - k * 4.4, 2.4, 50 - k * 3.6, k % 2 ? 'marble_shade' : 'marble', { y: 64 + k * 2.4 })); }
	m.push(figure(0, 0, 10, 'gold', {}).translate(0, 93, 0), bx(14, 4, 8, 'gold', { y: 93, z: 4 }));
	for (let k = 0; k < 4; k++) { m.push(part(wobble(place(new THREE.SphereGeometry(2.4, 6, 5), { x: -6 + k * 4, y: 95, z: 12, sx: 0.6, sz: 1.6 }), 0.3, 0.3, k, 0.3), 'gold')); }
	m.push(cbox(10, 16, 1, 'glow_teal', { y: 2, z: 28.6, rz: 0.12, b: 0.2 }));
	for (let k = 0; k < 18; k++) { const x = -32 + k * 3.8; m.push(anim(part(place(new THREE.BoxGeometry(1, 8 + (k % 4) * 3, 0.5), { x, y: 54 - (k % 4) * 1.5, z: 28.4 }), k % 2 ? 'karst_green' : 'moss'), 'foliage', 0.8)); }
	const g = merge(m);
	g.rotateZ(0.12); g.rotateX(-0.06); g.translate(0, -8, -6);
	parts.push(g);
	for (let k = 0; k < 4; k++) { for (const t of tentacle([[-60 + k * 40, -2, 70], [-62 + k * 40, 16, 60], [-56 + k * 40, 26, 52]], 2.6, 0.5, 'teal_dark', 'teal', 'glow_teal')) { parts.push(anim(t, 'tentacle', 'height')); } }
	return merge(parts);
}
const MAUSO_FX = () => [{ type: 'light', pos: [0, 20, 40], color: '#4fd8bd', intensity: 3, radius: 300, pulse: 0.6 }, { type: 'mist', pos: [0, 6, 0], inner: 40, outer: 130, color: '#c8e0dc', opacity: 0.5 }, { type: 'particles', kind: 'bubbles', pos: [0, 2, 40], count: 40, radius: 60, height: 14, color: '#bff3e7', size: 3 }];

// ================================================================ 佩特拉（撒托古亚 · 古典）：玫瑰红的砂岩崖（占满后半格，高 110），崖面整块凿出卡兹尼神殿——两层柱廊、上层中间圆亭、山花，
// 门洞透着暖光；崖上的凹龛里塞着蛹茧、门两侧挂着冰柱，崖缝蜂巢状的冰室
function petra() {
	const r = rng(6601);
	const parts = [cwBase(6601, ['sandstone', 'sandstone_dark'], ['sand_light'], 0)];
	const shape = new THREE.Shape();
	for (let i = 0; i <= 24; i++) { const a = Math.PI * (i / 24); const x = Math.cos(a) * 100, z = -Math.sin(a) * 96 + 20; i ? shape.lineTo(x, z) : shape.moveTo(x, z); }
	shape.lineTo(-100, 20);
	const cliff = new THREE.ExtrudeGeometry(shape, { depth: 110, bevelEnabled: false, steps: 8 });
	cliff.rotateX(-Math.PI / 2); cliff.translate(0, 3, 0);
	wobble(cliff, 4, 0.04, 6602, 0.3);
	parts.push(part(cliff, (c, f) => (Math.floor(c.y / 7) % 3 === 2 ? 'danxia_red' : f % 3 ? 'danxia_orange' : 'sandstone_dark')));
	const fz = 18;
	const fac = [];
	fac.push(bx(56, 40, 4, 'danxia_orange', { y: 3, z: fz }), bx(60, 3, 6, 'danxia_red', { y: 43, z: fz + 1 }));
	for (let i = 0; i < 6; i++) { fac.push(fineColumn(-25 + i * 10, fz + 4, 36, 1.8, { y: 4, col: 'danxia_orange', cap: 'danxia_red' })); }
	fac.push(part(place(new THREE.ConeGeometry(30, 10, 4, 1), { y: 51, z: fz + 2, ry: Math.PI / 4, sz: 0.2 }), 'danxia_red'));
	fac.push(bx(56, 34, 3, 'danxia_orange', { y: 46, z: fz - 2 }));
	fac.push(part(place(new THREE.CylinderGeometry(9, 9, 28, 12), { y: 60, z: fz + 2 }), 'danxia_orange'), part(place(new THREE.ConeGeometry(10, 8, 12), { y: 78, z: fz + 2 }), 'danxia_red'), part(place(new THREE.SphereGeometry(2.4, 8, 6), { y: 84, z: fz + 2 }), 'danxia_cream'));
	for (const s of [-1, 1]) { fac.push(fineColumn(s * 22, fz + 2, 26, 1.6, { y: 48, col: 'danxia_orange', cap: 'danxia_red' }), fineColumn(s * 15, fz + 2, 26, 1.6, { y: 48, col: 'danxia_orange', cap: 'danxia_red' })); }
	fac.push(bx(10, 20, 1, 'glow_gold', { y: 4, z: fz + 2.2 }));
	parts.push(merge(fac));
	for (let k = 0; k < 8; k++) { const x = r.range(-80, 80), y = r.range(20, 90); if (Math.abs(x) < 34 && y < 90) { continue; } parts.push(bx(10, 14, 1, 'ink', { x, y, z: 10 - Math.abs(x) * 0.18 }), part(wobble(place(new THREE.SphereGeometry(3.4, 8, 6), { x, y: y + 5, z: 11 - Math.abs(x) * 0.18, sy: 1.6 }), 0.3, 0.3, k, 0.2), 'bone_warm'), anim(cbox(0.5, 3, 0.3, 'glow_gold', { x, y: y + 3.4, z: 14 - Math.abs(x) * 0.18, b: 0.05 }), 'glow', 1)); }
	for (let k = 0; k < 16; k++) { parts.push(part(place(new THREE.ConeGeometry(1, r.range(4, 10), 5), { x: -30 + k * 4, y: 40, z: fz + 6, rx: Math.PI }), 'ice_side')); }
	return merge(parts);
}
const PETRA_FX = () => [{ type: 'light', pos: [0, 16, 40], color: '#ffaa55', intensity: 3, radius: 260, pulse: 0.4 }, { type: 'particles', kind: 'snow', pos: [0, 0, 30], count: 100, radius: 80, height: 110, color: '#ffffff', size: 3, speed: 0.4 }];

// ================================================================ 马丘比丘（伊塔库亚 · 古典）：云中的山脊——一层层石砌梯田沿山而上，脊上一片灰石屋（草顶），后面一座尖峭的华纳比丘峰（高 160）；
// 峰顶与屋顶插着长风幡，一只巨大的石雕兀鹰展翅伏在梯田上，云带绕山
function machuPicchu() {
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'grass_dark' : 'ink_light'))];
	for (let k = 0; k < 7; k++) { const rr = 96 - k * 9; parts.push(part(place(new THREE.CylinderGeometry(rr - 2, rr, 7, 32, 1, false, Math.PI * 0.1, Math.PI * 1.1), { y: 3 + k * 7 + 3.5, z: 20 }), (c, f) => (c.y > 3 + k * 7 + 6 ? 'grass' : 'granite')), part(place(new THREE.RingGeometry(rr - 11, rr - 2, 32, 1, Math.PI * 0.1, Math.PI * 1.1), { y: 3 + (k + 1) * 7, z: 20, rx: -Math.PI / 2 }), k % 2 ? 'grass' : 'grass_light')); }
	const ridge = 52;
	for (let k = 0; k < 9; k++) { const x = -40 + (k % 5) * 18, z = 2 + Math.floor(k / 5) * 18; parts.push(bx(14, 8, 10, 'granite', { x, y: ridge, z }), liteRoof(14, 10, 8, ridge + 8, ['thatch', 'thatch_dark'], { gable: 'granite', seed: 6701 + k }).translate(x, 0, z)); }
	const peak = new THREE.ConeGeometry(40, 160, 9, 8);
	peak.translate(0, 80, 0);
	const p = peak.attributes.position;
	for (let i = 0; i < p.count; i++) { const t = p.getY(i) / 160; p.setX(i, p.getX(i) * (1 - t * 0.2) + t * 10); }
	wobble(peak, 4, 0.04, 6702, 0.3);
	peak.translate(-20, 0, -60);
	parts.push(part(peak, (c, f) => (c.y > 120 ? (f % 3 ? 'granite' : 'grass_dark') : f % 3 ? 'jungle' : 'granite_dark')));
	for (const [x, y, z] of [[-10, 160, -60], [-40, ridge + 18, 2], [30, ridge + 18, 20]]) { parts.push(bx(0.6, 18, 0.6, 'ink', { x, y, z })); const cloth = new THREE.BoxGeometry(20, 3, 0.3, 10, 1, 1); const pp = cloth.attributes.position; for (let i = 0; i < pp.count; i++) { pp.setZ(i, Math.sin(pp.getX(i) * 0.4) * 2); pp.setY(i, pp.getY(i) - (pp.getX(i) + 10) * 0.1); } cloth.translate(x - 10.3, y + 15, z); parts.push(anim(part(cloth, (c, f) => (f % 6 < 3 ? 'civ' : 'ice_side')), 'cloth', (xx) => THREE.MathUtils.clamp((x - xx) / 20, 0, 1))); }
	const condor = merge([part(wobble(place(new THREE.SphereGeometry(6, 10, 8), { sx: 1, sz: 2 }), 0.4, 0.2, 6703, 0.3), 'granite_dark'), part(place(new THREE.SphereGeometry(3, 8, 6), { z: 12 }), 'bone_warm'), ...[-1, 1].map((s) => part(place(new THREE.BoxGeometry(34, 1.4, 12), { x: s * 20, y: 2, rz: s * 0.25 }), 'granite_dark')), ...[-1, 1].map((s) => part(place(new THREE.ConeGeometry(1, 8, 4), { x: s * 36, y: 6, z: 0, rz: s * -1.2 }), 'bone_warm'))]);
	parts.push(condor.translate(20, 26, 66));
	return merge(parts);
}
const MACHU_FX = () => [{ type: 'mist', pos: [0, 40, 0], inner: 60, outer: 150, color: '#f0f4f8', opacity: 0.55 }, { type: 'light', pos: [0, 90, 20], color: '#c8e8ff', intensity: 2.4, radius: 360 }, { type: 'particles', kind: 'leaves', pos: [0, 60, 0], count: 40, radius: 90, height: 100, color: '#ffffff', color2: '#c8e0f0', size: 3.4, speed: 1.6 }];

// ================================================================ 罗马斗兽场（哈斯塔 · 古典）：椭圆形四层拱廊大剧场（一侧塌了一截），顶上半张黄色的遮阳篷，
// 每道拱下挂一张白面具，场心一座戏台、黄幔低垂；颓靡的宫殿感
function colosseum() {
	const parts = [cwBase(6801, ['sandstone', 'bone_warm'], ['sand_light'], 50)];
	const RX = 92, RZ = 76, n = 40;
	for (let lvl = 0; lvl < 4; lvl++) {
		for (let k = 0; k < n; k++) {
			const a0 = (k / n) * Math.PI * 2, a1 = ((k + 1) / n) * Math.PI * 2;
			const collapsed = lvl >= 2 && k > 4 && k < 14 - lvl * 2;
			if (collapsed) { continue; }
			const x0 = Math.cos(a0) * RX, z0 = Math.sin(a0) * RZ, x1 = Math.cos(a1) * RX, z1 = Math.sin(a1) * RZ;
			const len = Math.hypot(x1 - x0, z1 - z0), mx = (x0 + x1) / 2, mz = (z0 + z1) / 2, ang = Math.atan2(z1 - z0, x1 - x0);
			const seg = archedWall(len + 0.2, 16, 5, 1, len * 0.55, 12, { type: 'round', col: lvl === 3 ? 'bone_warm' : 'sandstone', back: lvl === 3 ? null : 'ink', ay: 0 });
			seg.rotateY(-ang); seg.translate(mx, 3 + lvl * 16, mz);
			parts.push(seg);
			if (lvl === 1 && k % 2 === 0) { parts.push(part(place(new THREE.SphereGeometry(2, 8, 6, 0, Math.PI * 2, 0, Math.PI / 2), { x: mx * 1.03, y: 3 + lvl * 16 + 10, z: mz * 1.03, rx: Math.PI / 2, ry: -ang + Math.PI / 2, sy: 0.5 }), 'bone_warm')); }
		}
	}
	for (let k = 0; k < 5; k++) { const g = new THREE.CylinderGeometry(1, 1, 8 + k * 6, 40, 1, true); g.scale(RX - 8 - k * 7, 1, RZ - 8 - k * 7); g.translate(0, 3 + (8 + k * 6) / 2, 0); parts.push(part(g, k % 2 ? 'sandstone' : 'bone_warm')); }
	const vel = new THREE.CylinderGeometry(1, 1, 0.5, 40, 1, true, Math.PI * 0.8, Math.PI * 1.2);
	vel.scale(RX - 2, 1, RZ - 2); vel.translate(0, 70, 0);
	const vp = vel.attributes.position;
	for (let i = 0; i < vp.count; i++) { vp.setY(i, vp.getY(i) - (1 - Math.hypot(vp.getX(i) / RX, vp.getZ(i) / RZ)) * 20); }
	parts.push(anim(part(vel, (c, f) => (f % 4 < 2 ? 'yellow_silk' : 'yellow_dark')), 'cloth', 0.6));
	parts.push(bx(30, 6, 18, 'marble_shade', { y: 3 }), bx(30, 16, 1, 'yellow_dark', { y: 9, z: -9 }));
	for (const s of [-1, 1]) { const c = new THREE.BoxGeometry(8, 14, 0.3, 4, 4, 1); const p = c.attributes.position; for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 1.2) * 0.8); } parts.push(anim(part(place(c, { x: s * 11, y: 16, z: 9 }), 'yellow_silk'), 'cloth', 'height')); }
	parts.push(part(place(new THREE.SphereGeometry(4, 10, 8, 0, Math.PI * 2, 0, Math.PI / 2), { y: 18, z: -8, rx: Math.PI / 2, sy: 0.5 }), 'bone_warm'));
	return merge(parts);
}
const COLO_FX = () => [{ type: 'light', pos: [0, 30, 0], color: '#ffe066', intensity: 3.4, radius: 340, pulse: 0.8 }, { type: 'particles', kind: 'motes', pos: [0, 10, 0], count: 60, radius: 60, height: 50, color: '#ffe8a0', size: 2.6 }];

export const CW_CLASSICAL = [
	CW('GreatLibrary', greatLibrary, LIB_FX),
	CW('GreatLighthouse', greatLighthouse, PHAROS_FX),
	CW('TerracottaArmy', terracotta, TERRA_FX),
	CW('UlughBegObservatory', ulughBeg, ULUGH_FX),
	CW('ChichenItza', chichenItza, ITZA_FX),
	CW('MausoleumHalicarnassus', mausoleum, MAUSO_FX),
	CW('Petra', petra, PETRA_FX),
	CW('MachuPicchu', machuPicchu, MACHU_FX),
	CW('Colosseum', colosseum, COLO_FX),
];
