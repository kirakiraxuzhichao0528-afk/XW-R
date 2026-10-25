// 远古的楼、远古政体格、九位神的特色建筑、万门城墙（2026-10-25 低模重做 · 精细版；零件见 arch.mjs / detail.mjs）。
// 尺寸按区域格的楼位来：一栋 30 ~ 60 厘米见方；门朝 +Z。远古 = 低矮、圆或长屋、材料就地取（美术总纲第四节乙），咩咩配色。
import { THREE, part, place, merge, wobble, beam, rng, ico, lathe, crook, candle, sigil, flag, skulls, taperGeo, v3 } from './arch.mjs';
import { eye, tentacle } from './relics.mjs';
import { anim, marker } from '../lib.mjs';
import { rowHouse } from './city.mjs';
import { crenellation } from './gothic.mjs';
import { cbox, masonry, roundMasonry, stoneWall, plankWall, timberWall, roof, conicalRoof, windowAt, plankDoor, chimney, barrel, crate, sack, pot, woodpile, lanternPost, stoneSteps, fineColumn, cornice, clutter } from './detail.mjs';

const ROT = (g, ry, x = 0, z = 0) => { g.rotateY(ry); g.translate(x, 0, z); return g; };

// 王座大厅：迈锡尼 megaron —— 两级石砌台基、石墙大厅（两侧暖光拱窗）、祭红筒瓦高尖两坡顶，前廊四根带槽石柱，
// 山墙上一枚金眼纹与两盏烛，门前石阶、两面文明色幡、灯笼与祭品罐
function palace() {
	// 王座大厅（远古 · 西幻）：北欧式王者大厅（石基、竖板墙、雕花门廊、高陡木瓦顶、山墙交叉的龙头椽）+ 一座石砌塔楼（高 76，尖顶、塔顶旗），
	// 门前石阶、两面文明色幡、火盆；山墙上一枚金眼纹
	const parts = [masonry(56, 3, 40, { cols: ['granite', 'granite_dark'], mortar: 'ink', course: 3, block: 9, seed: 11, top: 'granite_dark' })];
	parts.push(plankWall(44, 14, 1.4, { y: 3, z: 14 }), plankWall(44, 14, 1.4, { y: 3, z: -14 }), plankWall(28, 14, 1.4, { y: 3, x: 22, ry: Math.PI / 2 }), plankWall(28, 14, 1.4, { y: 3, x: -22, ry: Math.PI / 2 }));
	for (const x of [-22, -11, 0, 11, 22]) { parts.push(cbox(2.4, 16, 2.4, 'wood_dark', { x, y: 3, z: 14.4, b: 0.4 })); }
	parts.push(roof(30, 46, 26, 17, { kind: 'shingle', cols: ['cult_red_dark', 'cult_red', 'wood_dark'], over: 3, gableCol: 'wood_dark', ridge: 'gold', seed: 14 }).rotateY(Math.PI / 2));
	for (const s of [-1, 1]) { parts.push(part(taperGeo([[s * 25, 40, -4], [s * 27, 46, 0], [s * 25, 50, 4]], 1.4, 0.4, 8, 5), 'wood'), part(taperGeo([[s * 25, 40, 4], [s * 27, 46, 0], [s * 25, 50, -4]], 1.4, 0.4, 8, 5), 'wood')); }
	parts.push(plankDoor(0, 14.8, 8, 10, { y: 3 }), sigil(0, 22, 15.6, 3, 'glow_red', 'gold'));
	for (const s of [-1, 1]) { parts.push(windowAt(s * 13, 8, 14.8, 3.4, 4.4, { shutters: 'cult_red_dark' })); }
	const tower = merge([masonry(16, 60, 16, { cols: ['granite', 'bone_warm', 'granite_dark'], mortar: 'ink', course: 4, block: 5, seed: 15 }), crenellation(17, 17, 60, { col: 'granite' }), roof(14, 14, 20, 62, { kind: 'shingle', cols: ['cult_red', 'cult_red_dark'], over: 1.5, gableCol: 'bone_warm', seed: 16 }), windowAt(0, 30, 8, 2.6, 6, { arch: true }), windowAt(0, 46, 8, 2.6, 6, { arch: true }), flag(0, 0, 14, { y: 82, w: 6 }), marker('bell', 0, 50, 0)]);
	parts.push(tower.translate(-26, 3, -14));
	parts.push(stoneSteps(18, 3, 1, 2.6, 20, { cols: ['granite', 'granite_dark'] }));
	for (const x of [-30, 30]) { parts.push(flag(x, 26, 30, { w: 7 })); }
	parts.push(part(lathe([[0.01, 0], [3, 3], [3.4, 4], [0.01, 4]], 8), 'iron').translate(14, 0, 28), anim(part(place(new THREE.OctahedronGeometry(2.2, 0), { x: 14, y: 7, z: 28, sy: 1.7 }), 'lava_hot'), 'flame', 'height'), marker('fire', 14, 6, 28));
	return merge(parts);
}

// 旧日方尖碑：墨黑细高方尖碑（一节节石块）、顶上金帽，碑身嵌一只发光的红眼和几道发光刻文；
// 根部一圈石砌圆台，台上烛、头骨与祭花
function monument() {
	// 旧日方尖碑（远古 · 西幻）：一块高大的刻纹立石（凯尔特 / 北欧刻石，高 52），石面一圈圈螺旋与结纹发红光，顶上一只红眼；根部石圈、烛、头骨、祭花
	const parts = [roundMasonry(12, 3, { cols: ['ink_light', 'granite_dark'], mortar: 'ink', course: 3, block: 6, seed: 21, top: 'granite_dark' })];
	const stone = new THREE.CylinderGeometry(3.6, 6.4, 50, 6, 6);
	stone.scale(1.3, 1, 0.8); stone.translate(0, 28, 0);
	parts.push(part(wobble(stone, 0.5, 0.1, 22, 0.2), (c, f) => (f % 4 ? 'granite' : 'granite_dark')));
	for (let k = 0; k < 5; k++) { parts.push(part(place(new THREE.TorusGeometry(2.6 - k * 0.2, 0.3, 3, 14), { y: 12 + k * 7.4, z: 4.8 - k * 0.3 }), 'glow_red')); }
	for (let k = 0; k < 6; k++) { parts.push(part(beam([-3 + (k % 2) * 6, 10 + k * 6, 4.6 - k * 0.2], [3 - (k % 2) * 6, 14 + k * 6, 4.4 - k * 0.2], 0.4, 0.3), 'glow_red')); }
	parts.push(eye(0, 50, 2.6, 2.4, 'glow_red'));
	for (let k = 0; k < 7; k++) { const a = (k / 7) * Math.PI * 2 + 0.3; parts.push(candle(Math.cos(a) * 9.5, 3, Math.sin(a) * 9.5, 1.4 + (k % 3) * 0.7)); }
	for (let k = 0; k < 5; k++) { const a = (k / 5) * Math.PI * 2; parts.push(part(wobble(place(new THREE.BoxGeometry(4, 12 + (k % 2) * 4, 3), { x: Math.cos(a) * 16, y: 6, z: Math.sin(a) * 16, ry: -a }), 0.4, 0.2, k, 0.2), 'granite_dark')); }
	parts.push(skulls(5, 7, 2, 3, 1.3, 41));
	return merge(parts);
}

// 家宅：铁器时代圆屋（木骨泥墙 + 一层层茅草高锥顶、门廊）+ 四柱高脚粮仓（木板仓、小木瓦顶、梯子）+ 屋前柴堆与陶罐
function granary() {
	// 家宅（远古 · 西幻）：两层的木骨农舍（石砌底层、抹灰木骨上层外挑、陡茅草顶、烟囱冒烟）+ 架在石墩上的木板粮仓 + 柴堆、水井
	const parts = [rowHouse(18, 16, 1, { seed: 31, style: 'timber', roofCols: ['thatch', 'thatch_dark'], plaster: 'bone_warm' }).translate(-8, 0, 2)];
	for (const [x, z] of [[10, -14], [22, -14], [10, -2], [22, -2]]) { parts.push(part(lathe([[2.4, 0], [1.6, 4], [3, 5], [0.01, 5.2]], 8), 'granite').translate(x, 0, z)); }
	parts.push(cbox(16, 1, 16, 'wood_dark', { x: 16, y: 5, z: -8, b: 0.2 }), plankWall(14, 9, 1, { x: 16, y: 6, z: -1.2 }), plankWall(14, 9, 1, { x: 16, y: 6, z: -14.8 }), plankWall(12, 9, 1, { x: 9.4, y: 6, z: -8, ry: Math.PI / 2 }), plankWall(12, 9, 1, { x: 22.6, y: 6, z: -8, ry: Math.PI / 2 }));
	parts.push(roof(14, 14, 9, 15, { kind: 'shingle', cols: ['cult_red_dark', 'cult_red', 'wood_dark'], over: 2, gableCol: 'wood', seed: 32 }).translate(16, 0, -8));
	parts.push(woodpile(12, 0, 14, 9), pot(20, 0, 10, 0.8), sack(16, 0, 13, 0.8));
	parts.push(part(lathe([[5, 0], [5, 4], [3.8, 4.4], [3.8, 1], [0.01, 1]], 12), 'granite').translate(-20, 0, 20), anim(part(place(new THREE.CircleGeometry(3.8, 12), { x: -20, y: 3, z: 20, rx: -Math.PI / 2 }), 'pool'), 'water', 1), part(beam([-24, 0, 20], [-24, 12, 20], 0.8, 0.8), 'wood_dark'), part(beam([-16, 0, 20], [-16, 12, 20], 0.8, 0.8), 'wood_dark'), part(beam([-24, 12, 20], [-16, 12, 20], 0.8, 0.8), 'wood_dark'));
	return merge(parts);
}

// 祭坛：石桌墓（三块歪立石顶一块盖石，表面刻纹），盖石上一盆祭火（铁盆、火焰两层），四周烛、骨与祭品
function shrine() {
	const parts = [masonry(26, 1.6, 26, { cols: ['ink_light', 'granite_dark'], mortar: 'ink', course: 1.6, block: 8, seed: 51, top: 'ink_light' })];
	for (const [x, z, h, s] of [[-8, -5, 10, 1], [8, -5, 9.5, 2], [0, 7, 9, 3]]) {
		parts.push(part(crook(wobble(place(new THREE.BoxGeometry(5, h, 4, 2, 3, 2), { y: h / 2 + 1.6 }), 0.5, 0.25, h, 0.2), 1, s), (c, f) => (f % 6 ? 'granite_dark' : 'granite')).translate(x, 0, z));
	}
	parts.push(part(wobble(place(new THREE.BoxGeometry(24, 2.6, 18, 4, 1, 3), { y: 12.4, rz: 0.06 }), 0.6, 0.2, 31, 0.2), (c, f) => (f % 5 ? 'granite' : 'ink_light')));
	for (let k = 0; k < 4; k++) { parts.push(cbox(4, 0.3, 0.5, 'glow_red', { x: -6 + k * 4, y: 13.9, z: 8.6, b: 0.05 })); }
	parts.push(part(lathe([[0.01, 0], [3.4, 0.4], [3.8, 2.4], [3.2, 2.6], [0.01, 2.6]], 10), 'iron').translate(0, 13.7, 0));
	parts.push(part(place(new THREE.OctahedronGeometry(2.6, 0), { y: 18, sy: 1.7 }), 'glow_red'), part(place(new THREE.OctahedronGeometry(1.5, 0), { y: 19.4, sy: 1.8, ry: 0.6 }), 'glow_gold'));
	parts.push(candle(-10, 1.6, 11, 2.6), candle(-8, 1.6, 12, 1.6), candle(10, 1.6, 10, 2), candle(11, 1.6, -9, 3), skulls(-9, -10, 2, 1.6, 1.6, 33));
	parts.push(pot(9, 1.6, -11, 0.6, 'cult_red_dark'), pot(6.5, 1.6, -11.5, 0.5));
	return merge(parts);
}

// 卷轴库：低矮石屋（石砌墙、草皮平顶长着苔），一座小经塔（紫色锥顶、塔尖紫光），前廊木柱下一排卷轴陶罐，门楣眼纹
function library() {
	// 卷轴库（远古 · 西幻）：爱尔兰式高圆塔书院（石砌细高圆塔 72、尖石顶、一层层小窗透暖光）+ 旁边一间石砌缮写室（草皮顶、长窗），廊下一排卷轴陶罐，门楣眼纹
	const parts = [masonry(44, 2, 34, { cols: ['ink_light', 'granite_dark'], mortar: 'ink', course: 2, block: 9, seed: 61, top: 'granite' })];
	parts.push(roundMasonry(8, 62, { x: -12, y: 2, z: -8, cols: ['granite', 'bone_warm', 'granite_dark'], course: 4, block: 5, seed: 62 }));
	parts.push(part(place(new THREE.ConeGeometry(9.4, 18, 12), { x: -12, y: 73, z: -8 }), (c, f) => (f % 2 ? 'violet' : 'violet_dark')), part(place(ico(1.4, 0), { x: -12, y: 83, z: -8 }), 'glow_violet'));
	for (let k = 0; k < 5; k++) { const a = k * 1.3 + 0.6; parts.push(ROTW(windowAt(0, 0, 0, 2, 4, { glow: 'glow_violet', arch: true }), -a + Math.PI / 2, -12 + Math.cos(a) * 8.2, -8 + Math.sin(a) * 8.2, 10 + k * 11)); }
	parts.push(masonry(26, 12, 18, { x: 10, y: 2, z: 0, cols: ['granite', 'bone_warm'], course: 3.5, block: 6, seed: 63 }), roof(18, 26, 9, 14, { kind: 'thatch', cols: ['sod', 'sod_dark', 'moss'], over: 2, gableCol: 'granite', seed: 64 }).rotateY(Math.PI / 2).translate(10, 0, 0));
	for (const x of [3, 10, 17]) { parts.push(windowAt(x, 6, 9.2, 2.4, 4, { glow: 'glow_gold', arch: true })); }
	parts.push(plankDoor(-12, -0, 4, 6, { y: 2 }).translate(0, 0, 0), sigil(10, 12.4, 9.4, 1.6, 'glow_violet', 'gold'));
	for (let k = 0; k < 7; k++) { parts.push(pot(-16 + k * 5.4, 2, 14, 0.62, k % 2 ? 'terracotta' : 'cult_red_dark', k % 3 === 0)); }
	return merge(parts);
}

// 战士长屋：日耳曼长屋 —— 石砌矮墙基 + 木板墙、茅草高脊顶，墙上一排文明色圆盾（中间金钉），山墙头一对弯角，
// 门口兵器架（矛、斧）、火盆、骷髅桩
function barracks() {
	// 战士长屋（远古 · 西幻）：维京长屋（石基、竖板墙、草皮高脊顶、山墙龙头），墙上一排文明色圆盾，旁边一座木箭楼（高 50），门口兵器架与火盆
	const parts = [longhouseCore(46, 20, 73)];
	for (let k = 0; k < 6; k++) { const x = -18 + k * 7.2; parts.push(part(place(new THREE.CylinderGeometry(3, 3, 0.8, 12), { x, y: 8.6, z: 10.8, rx: Math.PI / 2 }), 'civ'), part(place(new THREE.TorusGeometry(3, 0.35, 3, 12), { x, y: 8.6, z: 11.2 }), 'iron'), part(place(ico(0.9, 0), { x, y: 8.6, z: 11.5 }), 'gold')); }
	const tw = merge([...[[-4, -4], [4, -4], [-4, 4], [4, 4]].map(([x, z]) => cbox(1.6, 40, 1.6, 'wood_dark', { x, z, b: 0.3 })), part(beam([-4, 0, -4], [4, 20, 4], 0.8, 0.8), 'wood'), part(beam([4, 0, -4], [-4, 20, 4], 0.8, 0.8), 'wood'), cbox(12, 1, 12, 'wood', { y: 40, b: 0.2 }), plankWall(12, 4, 0.8, { y: 41, z: 6 }), plankWall(12, 4, 0.8, { y: 41, z: -6 }), roof(12, 12, 8, 45, { kind: 'shingle', cols: ['cult_red_dark', 'wood_dark'], over: 1.4, gableCol: 'wood', seed: 74 }), flag(0, 0, 8, { y: 53, w: 5 })]);
	parts.push(tw.translate(30, 0, -6));
	for (let k = 0; k < 3; k++) { parts.push(part(beam([-20 + k * 3, 0, 15.4], [-19 + k * 3, 13, 16.4], 0.5, 0.5), 'wood'), part(place(new THREE.ConeGeometry(0.9, 2.6, 4), { x: -18.9 + k * 3, y: 14.2, z: 16.5 }), 'iron_light')); }
	parts.push(part(lathe([[0.01, 0], [2.8, 3], [3.2, 4], [0.01, 4]], 8), 'iron').translate(12, 0, 17), anim(part(place(new THREE.OctahedronGeometry(2, 0), { x: 12, y: 6, z: 17, sy: 1.6 }), 'lava_hot'), 'flame', 'height'), marker('fire', 12, 5, 17));
	return merge(parts);
}

// 铁匠铺：后半单坡木瓦棚（木柱、横梁），棚前露天砖砌泥炉（炉口熔光、烟囱冒火），石砧与铁砧、水槽、风箱，墙上挂铁器，柴与炭堆
function smithy() {
	// 铁匠铺（远古 · 西幻）：石砌锻工房（陡木瓦顶、粗石烟囱冒烟），前面敞开的锻棚（木柱、单坡顶）下一座砖炉（炉口熔光、火星），铁砧、水槽、挂着的铁器
	const parts = [masonry(58, 1.6, 40, { cols: ['mud', 'sand_dark', 'pebble'], mortar: 'ink_light', course: 1.6, block: 10, seed: 81, top: 'mud' })];
	parts.push(masonry(28, 12, 16, { x: -12, y: 1.6, z: -10, cols: ['granite', 'granite_dark'], mortar: 'ink', course: 3, block: 5, seed: 82 }), roof(16, 28, 12, 13.6, { kind: 'shingle', cols: ['ink_light', 'cult_red_dark'], over: 2, gableCol: 'granite', seed: 83 }).rotateY(Math.PI / 2).translate(-12, 0, -10));
	parts.push(chimney(-22, 13, -10, 22, { cols: ['granite', 'granite_dark'], seed: 84 }));
	for (const [x, z] of [[4, 2], [24, 2], [4, 18], [24, 18]]) { parts.push(cbox(1.8, z > 10 ? 12 : 16, 1.8, 'wood_dark', { x, y: 1.6, z, b: 0.35 })); }
	parts.push(part(place(new THREE.BoxGeometry(24, 1.2, 20), { x: 14, y: 16, z: 10, rx: 0.2 }), 'wood_dark'));
	parts.push(roundMasonry(5, 8, { x: 10, y: 1.6, z: 8, cols: ['brick', 'brick_dark'], mortar: 'ink', course: 2, block: 3, seed: 85 }), part(place(new THREE.SphereGeometry(3, 10, 5), { x: 10, y: 5, z: 12.6, sz: 0.4 }), 'lava_hot'), marker('spark', 10, 10, 8), marker('smoke', 10, 12, 8));
	parts.push(cbox(5, 5, 4, 'granite_dark', { x: 18, y: 1.6, z: 12, b: 0.5 }), cbox(8, 1.6, 3.4, 'iron', { x: 18, y: 6.6, z: 12, b: 0.3 }));
	parts.push(plankWall(10, 4, 0.6, { x: 22, y: 1.6, z: 20 }), anim(cbox(9, 0.4, 3.4, 'pool', { x: 22, y: 5, z: 21.8, b: 0.1 }), 'water', 1));
	for (let k = 0; k < 5; k++) { parts.push(cbox(1, 5 + (k % 2) * 2, 0.6, 'iron_light', { x: -20 + k * 3.6, y: 6, z: -1.6, b: 0.15 })); }
	parts.push(woodpile(-30, 1.6, 14, 10));
	return merge(parts);
}
const pick = (r) => ['wood', 'wood_dark', 'cult_red_dark'][Math.floor(r() * 3)];

// 古树林：三棵扭着长的古树（深色树干带根，祭红与玫红的一团团树冠——咩咩的秋林），枝下挂文明色布条与发光的小灯笼，
// 树下石砌小祭台和蘑菇
function grove() {
	const r = rng(91);
	const parts = [part(wobble(place(new THREE.CylinderGeometry(34, 35, 1.4, 20), { y: 0.7 }), 1.2, 0.08, 91, 0), (c, f) => (f % 3 ? 'moss_dark' : 'moss'))];
	for (const [x, z, h, s] of [[-18, -8, 66, 1.1], [16, -14, 56, 0.95], [6, 14, 46, 0.8]]) {
		const pts = [v3(x, 0, z), v3(x + r.range(-4, 4), h * 0.3, z + r.range(-3, 3)), v3(x + r.range(-6, 6), h * 0.6, z + r.range(-4, 4))];
		parts.push(part(taperGeo(pts, 5 * s, 2.6 * s, 14, 8), (c, f) => (f % 4 ? 'wood_dark' : 'ink')));
		for (let k = 0; k < 5; k++) { const a = k * 1.26 + r(); parts.push(part(taperGeo([[x + Math.cos(a) * 3 * s, 3, z + Math.sin(a) * 3 * s], [x + Math.cos(a) * 8 * s, 0.6, z + Math.sin(a) * 8 * s], [x + Math.cos(a) * 12 * s, -0.4, z + Math.sin(a) * 12 * s]], 1.8 * s, 0.4, 6, 5), 'wood_dark')); }
		for (let k = 0; k < 4; k++) {
			const a = k * 1.57 + r();
			const end = [pts[2].x + Math.cos(a) * 14 * s, h * r.range(0.66, 0.78), pts[2].z + Math.sin(a) * 14 * s];
			parts.push(part(taperGeo([[pts[2].x, h * 0.58, pts[2].z], [pts[2].x + Math.cos(a) * 7 * s, h * 0.66, pts[2].z + Math.sin(a) * 7 * s], end], 1.6 * s, 0.6 * s, 6, 5), 'wood_dark'));
			parts.push(cbox(0.25, 7, 2.2, k % 2 ? 'civ' : 'bone_warm', { x: end[0] * 0.7 + pts[2].x * 0.3, y: end[1] - 9, z: end[2] * 0.7 + pts[2].z * 0.3, b: 0.05 }));
			parts.push(cbox(1.6, 2, 1.6, 'glow_gold', { x: end[0], y: end[1] - 5, z: end[2], b: 0.3 }), cbox(0.2, 3, 0.2, 'ink', { x: end[0], y: end[1] - 3, z: end[2], b: 0.05 }));
		}
		for (let k = 0; k < 11; k++) {
			const a = r() * Math.PI * 2, d = r.range(3, 16) * s;
			const col = ['cult_red', 'flesh_dark', 'cult_red_dark', 'flesh', 'cult_red'][k % 5];
			parts.push(part(wobble(place(ico(r.range(6, 10) * s, 1), { x: pts[2].x + Math.cos(a) * d, y: h * r.range(0.74, 0.98), z: pts[2].z + Math.sin(a) * d, sy: 0.72 }), 1.4, 0.2, k + h, 0.3), (c, f) => (f % 7 === 0 ? 'cult_red_dark' : col)));
		}
	}
	parts.push(masonry(10, 3, 7, { x: -2, z: 2, cols: ['granite', 'granite_dark'], mortar: 'ink', course: 1.5, block: 3, seed: 92, top: 'granite' }), candle(-4, 3, 3, 1.6), candle(0, 3, 3, 2.2), pot(-2, 3, 1, 0.4, 'cult_red_dark'));
	for (let k = 0; k < 8; k++) { const a = r() * Math.PI * 2, d = r.range(18, 30); parts.push(cbox(0.6, 1.6, 0.6, 'bone_warm', { x: Math.cos(a) * d, y: 1.4, z: Math.sin(a) * d, b: 0.1 }), part(place(new THREE.SphereGeometry(1.5, 7, 3, 0, Math.PI * 2, 0, Math.PI / 2), { x: Math.cos(a) * d, y: 3, z: Math.sin(a) * d }), k % 3 ? 'cult_red' : 'glow_teal')); }
	return merge(parts);
}

// 长老会堂：普韦布洛 kiva —— 半地穴圆形会堂（土坯圆墙、木椽平顶、顶口），顶上斜出梯子，顶口冒火光，墙脚一圈骨与红石
function elderHall() {
	// 长老会堂（远古 · 西幻）：凯尔特大圆屋（石砌矮圆墙、一圈木柱、巨大的一层层茅草圆锥顶、顶口冒烟），门廊两根雕柱挂头骨，门前长老石座一圈
	const parts = [roundMasonry(24, 7, { cols: ['granite', 'granite_dark', 'bone_warm'], mortar: 'ink', course: 3.5, block: 6, seed: 101 })];
	for (let k = 0; k < 16; k++) { const a = (k / 16) * Math.PI * 2; parts.push(cbox(1.4, 9, 1.4, 'wood_dark', { x: Math.cos(a) * 24.6, z: Math.sin(a) * 24.6, b: 0.3 })); }
	parts.push(conicalRoof(30, 34, 8, { kind: 'thatch', cols: ['thatch', 'thatch_dark'], seed: 102, tip: null }));
	parts.push(cyl3(3, 3, 1, 'ink', 8, 42), marker('smoke', 0, 43, 0));
	parts.push(cbox(10, 12, 8, 'wood_dark', { z: 26, b: 0.3 }), roof(10, 8, 6, 12, { kind: 'thatch', cols: ['thatch', 'thatch_dark'], over: 1.4, gableCol: 'wood_dark', seed: 103 }).translate(0, 0, 26), cbox(5, 8, 0.6, 'ink', { z: 30.2, b: 0.1 }));
	for (const s of [-1, 1]) { parts.push(cbox(1.8, 16, 1.8, 'wood', { x: s * 6, z: 31, b: 0.3 }), skulls(s * 6, 31, 1, 16, 1.4, 104 + s)); }
	for (let k = 0; k < 7; k++) { const a = Math.PI * 0.2 + (k / 6) * Math.PI * 0.6; parts.push(cbox(5, 3, 3, 'granite', { x: Math.cos(a) * 40, z: Math.sin(a) * 40, ry: -a, b: 0.5 })); }
	return merge(parts);
}

// 王者大帐：斯基泰式大毡帐 —— 毡墙一圈木格、毡顶一层层（祭红 / 暗红），帐顶文明色、一对弯角，门篷与门帘，
// 门前两根挂马尾的长杆、地毯、火盆
function kingsTent() {
	const parts = [part(place(new THREE.CylinderGeometry(21, 22, 16, 18), { y: 8 }), (c, f) => (f % 3 ? 'bone_warm' : 'felt_shade'))];
	for (let k = 0; k < 18; k++) { const a = (k / 18) * Math.PI * 2; parts.push(cbox(0.6, 16, 0.6, 'wood_dark', { x: Math.cos(a) * 22.2, z: Math.sin(a) * 22.2, b: 0.1 })); }
	for (const y of [4, 12]) { parts.push(part(place(new THREE.TorusGeometry(22.3, 0.5, 3, 18), { y, rx: Math.PI / 2 }), 'cult_red')); }
	parts.push(conicalRoof(24, 30, 16, { kind: 'tile', cols: ['cult_red_dark', 'cult_red'], tip: null, seg: 18, layers: 6, seed: 111 }));
	parts.push(part(place(new THREE.ConeGeometry(6, 9, 12), { y: 46.5 }), 'civ'));
	for (const s of [-1, 1]) { parts.push(part(taperGeo([[0, 49, 0], [s * 5, 55, 0], [s * 8, 61, -2]], 1.6, 0.35, 10, 6), 'bone_warm')); }
	parts.push(cbox(11, 13, 7, 'civ', { z: 21, b: 0.4 }), roof(11, 7, 5, 13, { kind: 'shingle', cols: ['civ'], over: 1, gableCol: 'civ', ridge: 'gold', seed: 112 }).translate(0, 0, 21));
	parts.push(cbox(6, 10, 0.8, 'ink', { z: 24.6, b: 0.1 }), cbox(3, 9, 0.5, 'cult_red_dark', { x: -1.6, z: 25, b: 0.1, ry: 0.2 }));
	for (const x of [-15, 15]) {
		parts.push(cbox(0.9, 34, 0.9, 'ink', { x, z: 27, b: 0.2 }));
		for (let k = 0; k < 5; k++) { parts.push(part(place(new THREE.ConeGeometry(0.7, 8, 4), { x: x + (k - 2) * 0.5, y: 27.5, z: 27, rx: Math.PI, rz: (k - 2) * 0.08 }), k % 2 ? 'ink_light' : 'bone_warm')); }
		parts.push(part(place(ico(1.3, 0), { x, y: 35, z: 27 }), 'gold'));
	}
	parts.push(cbox(16, 0.3, 10, 'cult_red', { z: 31, b: 0.1 }), cbox(13, 0.35, 7, 'yellow_dark', { z: 31, b: 0.1 }));
	parts.push(part(lathe([[0.01, 0], [2.4, 2.4], [2.8, 3.4], [0.01, 3.4]], 8), 'iron').translate(0, 0, 38), part(place(new THREE.OctahedronGeometry(1.8, 0), { y: 5.4, z: 38, sy: 1.6 }), 'glow_red'));
	return merge(parts);
}

// ---------------- 九位神的特色建筑 ----------------

// 万门城墙（犹格·索托斯）：石砌墙嵌一排封死的拱门（门里刻着发光的金线），拱顶金钥石；城门是高拱，拱顶一簇聚合的金球
function gateWall(gate) {
	const L = 120, parts = [];
	const span = (len, z) => masonry(6, 14, len, { x: -6, z, cols: ['bone_warm', 'marble_shade', 'sandstone'], course: 3.5, block: 7, seed: 120 + z });
	if (gate) { parts.push(span(L / 2 - 12, -(L / 4 + 6)), span(L / 2 - 12, L / 4 + 6)); } else { parts.push(span(L, 0)); }
	for (let k = 0; k < 6; k++) {
		const z = -50 + k * 20;
		if (gate && Math.abs(z) < 14) { continue; }
		parts.push(cbox(0.8, 8, 7, 'ink_light', { x: -2.6, y: 1, z, b: 0.1 }), part(place(new THREE.CircleGeometry(3.5, 10, 0, Math.PI), { x: -2.55, y: 9, z, ry: Math.PI / 2 }), 'ink_light'));
		parts.push(part(place(new THREE.TorusGeometry(4.2, 0.7, 4, 10, Math.PI), { x: -2.4, y: 9, z, ry: Math.PI / 2 }), 'marble_shade'), cbox(1, 7.6, 0.8, 'marble_shade', { x: -2.4, y: 1, z: z - 4.2, b: 0.2 }), cbox(1, 7.6, 0.8, 'marble_shade', { x: -2.4, y: 1, z: z + 4.2, b: 0.2 }));
		parts.push(cbox(1.6, 2.6, 2.2, 'gold', { x: -2.2, y: 12.2, z, b: 0.3 }), cbox(0.2, 6, 0.4, 'glow_gold', { x: -2.1, y: 2, z, b: 0.05 }), cbox(0.2, 0.4, 4, 'glow_gold', { x: -2.1, y: 5, z, b: 0.05 }));
	}
	for (let k = 0; k < 15; k++) { const z = -L / 2 + 4 + k * 8; if (gate && Math.abs(z) < 16) { continue; } parts.push(cbox(7, 2.4, 5, 'bone_warm', { x: -6, y: 14, z, b: 0.4 })); }
	if (gate) {
		for (const z of [-13, 13]) { parts.push(masonry(9, 34, 8, { x: -6, z, seed: 125 + z, course: 4, block: 5 }), cbox(10.6, 2, 9.6, 'ink', { x: -6, y: 34, z, b: 0.4 })); }
		const arch = new THREE.TorusGeometry(13, 4, 6, 16, Math.PI);
		place(arch, { x: -6, y: 34, ry: Math.PI / 2 });
		parts.push(part(arch, (c, f) => (f % 4 ? 'bone_warm' : 'marble_shade')), cbox(4, 4.6, 4.6, 'gold', { x: -2.2, y: 44.4, b: 0.5 }));
		const r = rng(77);
		for (let k = 0; k < 13; k++) { parts.push(part(place(ico(r.range(1.4, 3.4), 2), { x: -6 + r.range(-2.4, 2.4), y: 49 + r.range(-2, 6), z: r.range(-6, 6) }), k % 3 ? 'gold' : 'glow_gold')); }
		parts.push(cbox(0.4, 14, 14, 'civ', { x: -1.4, y: 13, b: 0.05 }), plankDoor(0, 0, 10, 12, { archTop: true }).rotateY(Math.PI / 2).translate(-7, 0, 0));
	}
	return merge(parts);
}

// 达贡浴场：石砌浅水池（青绿水面、池底一圈深色），池沿一圈石栏，一端一座长着藤壶的海蚀拱，池边贝壳、珊瑚、
// 一根从水里伸出来的发光触须
function tideBaths() {
	const parts = [masonry(40, 4, 36, { cols: ['bone_warm', 'marble_shade', 'teal_dark'], course: 2, block: 6, seed: 131, top: 'marble_shade' })];
	parts.push(cbox(32, 0.6, 28, 'teal_dark', { y: 3.4 }), cbox(30, 0.4, 26, 'cetina', { y: 4 }), cbox(18, 0.42, 14, 'teal', { y: 4.02 }));
	for (let k = 0; k < 10; k++) { parts.push(cbox(1.2, 3, 1.2, 'marble', { x: -18 + k * 4, y: 4, z: 17.4, b: 0.2 })); }
	parts.push(cbox(40, 0.8, 1.6, 'marble_shade', { y: 7, z: 17.4, b: 0.2 }));
	const arch = new THREE.TorusGeometry(9, 3.6, 7, 14, Math.PI);
	parts.push(part(wobble(place(arch, { y: 4, z: -14 }), 0.9, 0.2, 5, 0.3), (c, f) => (f % 5 === 0 ? 'teal' : f % 3 ? 'granite' : 'teal_dark')));
	for (let k = 0; k < 9; k++) { const a = (k / 9) * Math.PI; parts.push(part(place(new THREE.ConeGeometry(0.8, 1.6, 5), { x: Math.cos(a) * 12.4, y: 4 + Math.sin(a) * 12.4, z: -12 }), 'bone_warm')); }
	for (let k = 0; k < 8; k++) {
		const a = (k / 8) * Math.PI * 2, x = Math.cos(a) * 18, z = Math.sin(a) * 16;
		parts.push(part(lathe([[0.01, 0], [1.6, 0.2], [1.2, 1.6], [0.01, 2.6]], 7), k % 2 ? 'flesh' : 'bone_warm').rotateZ(Math.PI / 2).translate(x, 5, z));
	}
	parts.push(...tentacle([[12, 3.8, 6], [14, 10, 4], [11, 15, 1], [8, 17, 3]], 1.6, 0.35, 'teal_dark', 'teal', 'glow_teal'));
	parts.push(candle(-16, 4, 14, 2.4, 'glow_teal'), candle(16, 4, -14, 2, 'glow_teal'));
	return merge(parts);
}

// 蛇巢粮仓（伊格）：石砌圆仓，一圈圈螺旋鳞片顶（金与铜绿相间、一片片），仓脚盘着一条石蛇（鳞纹、发光眼）
function serpentGranary() {
	const parts = [roundMasonry(11.5, 14, { cols: ['bone_warm', 'sandstone', 'marble_shade'], course: 3.5, block: 5, seed: 141 })];
	const r = rng(142);
	for (let k = 0; k < 7; k++) {
		const rr = 13.4 - k * 1.8, y = 14 + k * 2.9, n = Math.max(6, Math.round(rr * 1.4));
		for (let i = 0; i < n; i++) {
			const a = (i / n) * Math.PI * 2 + k * 0.4;
			parts.push(part(place(new THREE.SphereGeometry(2.4, 6, 3, 0, Math.PI * 2, 0, Math.PI / 2), { x: Math.cos(a) * rr, y, z: Math.sin(a) * rr, rx: Math.PI / 2 - 0.5, ry: -a + Math.PI / 2, sz: 0.5 }), (k + i) % 3 ? 'copper_green' : 'gold'));
		}
		parts.push(part(place(new THREE.CylinderGeometry(rr * 0.85, rr, 3, 16), { y: y + 0.6 }), k % 2 ? 'copper_dark' : 'brass_dark'));
	}
	parts.push(part(place(ico(1.8, 1), { y: 35.5 }), 'glow_gold'), plankDoor(0, 11.2, 4.4, 6.4));
	const coil = [];
	for (let t = 0; t <= 20; t++) { const a = t / 20 * Math.PI * 1.8 + 0.6; coil.push([Math.cos(a) * 14.4, 1.4 + t * 0.12 + Math.sin(t * 1.3) * 0.5, Math.sin(a) * 14.4]); }
	parts.push(part(taperGeo(coil, 2.2, 0.6, 32, 8), (c, f) => (f % 4 === 0 ? 'gold' : f % 2 ? 'copper_dark' : 'copper_green')));
	const head = coil[0];
	parts.push(part(place(ico(2.8, 1), { x: head[0], y: 2.8, z: head[2], sz: 1.6 }), 'copper_dark'));
	for (const s of [-1, 1]) { parts.push(part(place(ico(0.6, 0), { x: head[0] + s * 1.4, y: 4, z: head[2] + 2.4 }), 'glow_gold')); }
	parts.push(part(place(new THREE.ConeGeometry(0.4, 3, 4), { x: head[0], y: 2.4, z: head[2] + 5, rx: Math.PI / 2 }), 'cult_red'));
	return merge(parts);
}

// 格赫罗斯像：一排三尊独眼石像（披斗篷的高个人形，衣褶一道道），独眼发红光，脚下一条刻文石座与烛
function stoneEye() {
	const parts = [masonry(36, 3, 11, { cols: ['ink_light', 'granite_dark'], mortar: 'ink', course: 1.5, block: 5, seed: 151, top: 'granite_dark' })];
	for (const [x, h] of [[-11.5, 24], [0, 28], [11.5, 24]]) {
		const robe = lathe([[4.8, 0], [4.4, h * 0.3], [3.6, h * 0.6], [3, h * 0.78], [0.01, h * 0.82]], 12);
		crook(robe, 0.4, x + 5);
		parts.push(part(robe, (c, f) => (f % 2 ? 'granite' : 'granite_dark')).translate(x, 3, 0));
		parts.push(part(place(new THREE.SphereGeometry(3.4, 10, 8, 0, Math.PI * 2, 0, Math.PI * 0.6), { x, y: 3 + h * 0.78, sy: 1.25 }), 'granite_dark'));
		parts.push(part(place(ico(2.6, 1), { x, y: 3 + h * 0.85, z: 0.6, sy: 1.1 }), 'granite'));
		parts.push(eye(x, 3 + h * 0.87, 2.8, 1.4, 'glow_red', { slit: false }));
		for (const s of [-1, 1]) { parts.push(part(beam([x + s * 3.6, 3 + h * 0.6, 1], [x + s * 1, 3 + h * 0.45, 3.6], 1.4, 1.4), 'granite')); }
	}
	for (let k = 0; k < 6; k++) { parts.push(cbox(3, 0.4, 0.3, 'glow_red', { x: -14 + k * 5.6, y: 1.4, z: 5.6, b: 0.05 })); }
	parts.push(candle(-16, 3, 4, 1.6), candle(16, 3, 4, 2.2));
	return merge(parts);
}

// 焚炉（克图格亚）：玄武岩炉塔（一层层石块、缝里透熔光），塔口吐两层火，正面炉门熔光，四周炭黑地、碎火与熔渣
function emberForge() {
	const parts = [part(wobble(place(new THREE.CylinderGeometry(26, 27, 2, 18), { y: 1 }), 0.8, 0.1, 50, 0), (c, f) => (f % 4 ? 'charred' : 'ink'))];
	for (let k = 0; k < 7; k++) {
		const rr = 15 - k * 1.1;
		parts.push(roundMasonry(rr, 3.4, { y: 2 + k * 3.6, cols: ['basalt', 'ink', 'basalt'], mortar: 'lava', course: 3.4, block: 6, seed: 160 + k }));
	}
	parts.push(part(lathe([[8.6, 0], [10.6, 3], [7, 4], [0.01, 4]], 12), 'basalt').translate(0, 27.2, 0));
	for (let k = 0; k < 3; k++) { parts.push(part(place(new THREE.OctahedronGeometry(4.4 - k, 0), { y: 33 + k * 3.6, sy: 1.8, ry: k }), k % 2 ? 'glow_gold' : 'lava_hot')); }
	parts.push(part(place(new THREE.SphereGeometry(4, 10, 5, 0, Math.PI * 2, 0, Math.PI / 2), { y: 2, z: 13.4, rx: Math.PI / 2, sy: 0.4 }), 'lava_hot'), part(place(new THREE.TorusGeometry(4.6, 1, 4, 10, Math.PI), { y: 2, z: 14 }), 'ink'));
	const r = rng(52);
	for (let k = 0; k < 12; k++) { const a = r() * Math.PI * 2, d = r.range(17, 25); parts.push(part(wobble(place(ico(r.range(1.2, 2.6), 0), { x: Math.cos(a) * d, y: 2.4, z: Math.sin(a) * d, sy: 0.6 }), 0.3, 0.3, k, 0.3), k % 3 ? 'basalt' : 'ember')); }
	for (let k = 0; k < 3; k++) { const a = 0.6 + k * 2.1; parts.push(part(beam([Math.cos(a) * 15, 2.2, Math.sin(a) * 15], [Math.cos(a) * 24, 2.1, Math.sin(a) * 24], 1.4, 0.4), 'lava')); }
	return merge(parts);
}

// 梦殿（克苏鲁）：半沉进地里、整栋往一边歪的石殿（斜窗、斜门，门缝透青光），檐下挂海藻，墙上长藤壶，旁边一根触须破土
function dreamHall() {
	const hall = merge([masonry(30, 18, 22, { y: -8, cols: ['teal_dark', 'granite_dark', 'ink_light'], mortar: 'ink', course: 4, block: 7, seed: 171 }), roof(30, 22, 12, 10, { kind: 'tile', cols: ['violet_dark', 'violet'], over: 2.5, gableCol: 'teal_dark', ridge: 'ink', seed: 172 }), plankDoor(0, 11, 6.6, 9, { y: -5, wood: 'teal_dark' }), cbox(5, 7, 0.5, 'glow_teal', { y: -4, z: 11.2, b: 0.1 }), windowAt(-9, 2, 11, 3, 4, { glow: 'glow_teal', arch: true }), windowAt(9, 2, 11, 3, 4, { glow: 'glow_teal', arch: true })]);
	hall.rotateZ(0.22); hall.rotateX(-0.08); hall.translate(-2, 0, 0);
	const parts = [hall, part(wobble(place(new THREE.CylinderGeometry(22, 23, 1.2, 16), { y: -0.4, sx: 1.1 }), 0.8, 0.1, 173, 0), (c, f) => (f % 3 ? 'moss_dark' : 'teal_dark'))];
	const r = rng(174);
	for (let k = 0; k < 12; k++) { parts.push(part(taperGeo([[-12 + k * 2.4, 9 + k * 0.6, 12.6], [-12 + k * 2.4 + 0.4, 5 + k * 0.6 - r.range(0, 3), 12.8], [-12 + k * 2.4, 1 + k * 0.6 - r.range(0, 5), 13]], 0.5, 0.2, 5, 4), k % 2 ? 'karst_green' : 'moss')); }
	for (let k = 0; k < 10; k++) { parts.push(part(place(new THREE.ConeGeometry(0.8, 1.4, 5), { x: r.range(-14, 10), y: r.range(-1, 8), z: 11.6 }), 'bone_warm')); }
	parts.push(...tentacle([[17, -1, -6], [21, 8, -4], [19, 16, 0], [15, 20, 1]], 2.2, 0.4, 'teal_dark', 'teal', 'glow_teal'));
	return merge(parts);
}

// 静眠林（撒托古亚）：三棵冻在冰柱里的树（冰柱多棱、半透明浅蓝，冰里看得见暗紫树冠），树根旁几个蛹茧（裂缝透暖光），地上一层霜
function slumberGrove() {
	const r = rng(181);
	const parts = [part(wobble(place(new THREE.CylinderGeometry(34, 35, 1.2, 20), { y: 0.6 }), 1.2, 0.08, 181, 0), (c, f) => (f % 3 ? 'snow_shadow' : 'ice_top'))];
	for (const [x, z, h] of [[-18, -10, 52], [16, -14, 44], [2, 16, 38]]) {
		parts.push(part(taperGeo([[x, 0, z], [x + 1, h * 0.5, z], [x - 1, h * 0.75, z]], 2.4, 1.2, 8, 6), 'wood_dark'));
		for (let k = 0; k < 5; k++) { parts.push(part(wobble(place(ico(5.4, 1), { x: x + r.range(-4, 4), y: h * r.range(0.62, 0.82), z: z + r.range(-4, 4), sy: 0.8 }), 0.8, 0.3, k + h, 0.3), k % 2 ? 'violet_dark' : 'violet')); }
		for (let k = 0; k < 7; k++) {
			const a = (k / 7) * Math.PI * 2, hh = h * r.range(0.7, 1.05);
			const g = new THREE.CylinderGeometry(0.5, 3.6, hh, 5, 1);
			place(g, { x: x + Math.cos(a) * 7.6, y: hh / 2 + 1, z: z + Math.sin(a) * 7.6, rx: Math.sin(a) * 0.12, rz: -Math.cos(a) * 0.12 });
			parts.push(part(g, (c, f) => (f % 3 ? 'ice_side' : 'ice_top')));
		}
	}
	for (const [x, z] of [[-30, 14], [26, 10], [-6, -26], [24, -30], [-28, -24]]) {
		parts.push(part(wobble(place(new THREE.SphereGeometry(4, 10, 8), { x, y: 4.6, z, sy: 1.6 }), 0.5, 0.3, x, 0.2), (c, f) => (f % 4 ? 'bone_warm' : 'felt_shade')), cbox(0.6, 4, 0.4, 'glow_gold', { x, y: 3, z: z + 3.8, b: 0.05 }));
		for (let k = 0; k < 3; k++) { parts.push(part(beam([x, 8.6, z], [x + r.range(-4, 4), 0.5, z + r.range(-4, 4)], 0.3, 0.3), 'bone_warm')); }
	}
	return merge(parts);
}

// 猎风营（伊塔库亚）：木桩高台（交叉斜撑）上几顶尖帐（毡面一层层、门帘），台沿一圈矮栏，高杆上挂长风幡，杆头插白鸟羽，梯子上台
function windLodge() {
	const parts = [];
	for (const x of [-18, 0, 18]) { for (const z of [-12, 10]) { parts.push(cbox(2, 18, 2, 'wood_dark', { x, z, b: 0.4 })); } }
	for (const z of [-12, 10]) { parts.push(part(beam([-18, 2, z], [0, 16, z], 1, 1), 'wood'), part(beam([18, 2, z], [0, 16, z], 1, 1), 'wood')); }
	parts.push(plankWall(48, 30, 2, { y: 18, ry: 0 }).rotateX(Math.PI / 2).translate(0, 19, 15));
	parts.push(cbox(50, 1, 32, 'wood_dark', { y: 17.4, b: 0.3 }));
	for (let k = 0; k < 13; k++) { parts.push(cbox(0.8, 4, 0.8, 'wood_dark', { x: -24 + k * 4, y: 19, z: -15.5, b: 0.15 })); }
	parts.push(cbox(50, 0.8, 0.8, 'wood', { y: 22.4, z: -15.5, b: 0.15 }));
	for (const [x, z, s] of [[-12, -3, 1], [8, -5, 0.85], [-1, 8, 0.7]]) {
		parts.push(conicalRoof(9 * s, 22 * s, 20, { kind: 'tile', cols: ['bone_warm', 'felt_shade'], tip: 'ink', seg: 10, layers: 4, seed: 190 + x }).translate(x, 0, z));
		parts.push(cbox(3 * s, 6 * s, 0.5, 'cult_red_dark', { x, y: 20, z: z + 7.6 * s, b: 0.1 }));
	}
	for (const [x, z, h] of [[24, 12, 56], [34, 0, 44], [-26, 10, 48]]) {
		parts.push(cbox(1, h, 1, 'ink', { x, z, b: 0.2 }));
		const cloth = new THREE.BoxGeometry(20, 3, 0.3, 10, 1, 1);
		const p = cloth.attributes.position;
		for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 0.4) * 2.2); p.setY(i, p.getY(i) - (p.getX(i) + 10) * 0.12 + 1.2); }
		cloth.translate(x - 10.5, h - 4, z);
		parts.push(part(cloth, (c, f) => (f % 6 < 3 ? 'civ' : 'bone_warm')));
		for (let k = 0; k < 5; k++) { parts.push(part(place(new THREE.ConeGeometry(0.8, 6, 4), { x: x + (k - 2) * 0.9, y: h + 2, z, rz: (k - 2) * 0.3, sz: 0.3 }), 'bone_warm')); }
	}
	for (const x of [-22, -18]) { parts.push(part(beam([x, 0, 22], [x + 2, 18, 15], 0.8, 0.8), 'wood')); }
	for (let k = 1; k < 7; k++) { parts.push(cbox(4.4, 0.5, 0.5, 'wood', { x: -19.4 + k * 0.33, y: k * 2.6, z: 22 - k * 1.0, b: 0.1 })); }
	return merge(parts);
}

// 哈斯塔书阁：卷轴库的形（石砌墙、黄瓦顶），屋前挂两幅黄色帷幔（褶子），门楣一张白面具（眼洞），屋顶一盏黄灯，阶前一排黄烛
function yellowLibrary() {
	const parts = [masonry(42, 2, 36, { cols: ['ink_light', 'granite_dark'], mortar: 'ink', course: 2, block: 9, seed: 201, top: 'granite' })];
	parts.push(masonry(34, 13, 24, { y: 2, z: -4, cols: ['bone_warm', 'sandstone', 'marble_shade'], seed: 202, course: 4.3, block: 7 }));
	parts.push(roof(34, 24, 9, 15, { kind: 'tile', cols: ['yellow_dark', 'yellow_silk'], over: 2.5, gableCol: 'bone_warm', ridge: 'gold', seed: 203 }).translate(0, 0, -4));
	for (const x of [-11, 11]) {
		const cloth = new THREE.BoxGeometry(7, 14, 0.4, 7, 6, 1);
		const p = cloth.attributes.position;
		for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 1.6) * 0.7 + Math.sin(p.getY(i) * 0.4) * 0.3); }
		cloth.translate(x, 9.2, 8.8);
		parts.push(part(cloth, (c, f) => (f % 7 < 2 ? 'yellow_dark' : 'yellow_silk')), cbox(8.6, 1, 1, 'gold', { x, y: 15.8, z: 8.8, b: 0.2 }));
	}
	parts.push(plankDoor(0, 8.2, 6, 8, { y: 2 }));
	parts.push(part(place(new THREE.SphereGeometry(3.2, 12, 8, 0, Math.PI * 2, 0, Math.PI / 2), { y: 13.4, z: 8.4, rx: Math.PI / 2, sy: 0.5 }), 'bone_warm'));
	for (const x of [-1.2, 1.2]) { parts.push(cbox(0.9, 0.6, 0.6, 'ink', { x, y: 14, z: 10, b: 0.1 })); }
	parts.push(cbox(1.6, 0.3, 0.4, 'ink', { y: 12, z: 10, b: 0.05 }));
	parts.push(cbox(0.7, 7, 0.7, 'ink', { y: 24, z: -4, b: 0.15 }), cbox(2.6, 3, 2.6, 'glow_yellow', { y: 30.6, z: -4, b: 0.4 }), part(place(new THREE.ConeGeometry(2.2, 1.6, 4), { y: 34.4, z: -4, ry: Math.PI / 4 }), 'ink'));
	for (let k = 0; k < 6; k++) { parts.push(candle(-12 + k * 4.8, 2, 15, 1.4 + (k % 3) * 0.6, 'glow_yellow')); }
	return merge(parts);
}

function longhouseCore(L, W, seed) {
	const parts = [cbox(L + 2, 2.4, W + 2, 'granite_dark', { b: 0.4 })];
	parts.push(plankWall(L, 9, 1.2, { y: 2.4, z: W / 2 }), plankWall(L, 9, 1.2, { y: 2.4, z: -W / 2 }), plankWall(W, 9, 1.2, { y: 2.4, x: L / 2, ry: Math.PI / 2 }), plankWall(W, 9, 1.2, { y: 2.4, x: -L / 2, ry: Math.PI / 2 }));
	parts.push(roof(W, L, 16, 11.4, { kind: 'thatch', cols: ['sod', 'sod_dark', 'moss'], over: 2.6, gableCol: 'wood_dark', seed }).rotateY(Math.PI / 2));
	for (const s of [-1, 1]) { parts.push(part(taperGeo([[s * (L / 2 + 2), 24, -3], [s * (L / 2 + 3.4), 30, 0], [s * (L / 2 + 2), 34, 3]], 1, 0.4, 6, 4), 'wood'), part(taperGeo([[s * (L / 2 + 2), 24, 3], [s * (L / 2 + 3.4), 30, 0], [s * (L / 2 + 2), 34, -3]], 1, 0.4, 6, 4), 'wood')); }
	parts.push(plankDoor(0, W / 2 + 0.4, 5, 7, { y: 2.4, archTop: false }), marker('smoke', 0, 26, 0));
	return merge(parts);
}

function ROTW(g, ry, x, z, y) {
	g.rotateY(ry); g.translate(x, y, z);
	return g;
}

function cyl3(r0, r1, h, col, seg, y) {
	return part(place(new THREE.CylinderGeometry(r1, r0, h, seg), { y: y + h / 2 }), col);
}

export const BUILDINGS_ANCIENT = [
	{ name: 'Prim_Bld_Palace', build: palace },
	{ name: 'Prim_Bld_Monument', build: monument },
	{ name: 'Prim_Bld_Granary', build: granary },
	{ name: 'Prim_Bld_Shrine', build: shrine },
	{ name: 'Prim_Bld_Library', build: library },
	{ name: 'Prim_Bld_Barracks', build: barracks },
	{ name: 'Prim_Bld_Smithy', build: smithy },
	{ name: 'Prim_Bld_Grove', build: grove },
	{ name: 'Prim_Bld_ElderHall', build: elderHall },
	{ name: 'Prim_Bld_KingsTent', build: kingsTent },
	{ name: 'Prim_Wall_Gate_Straight', build: () => gateWall(false) },
	{ name: 'Prim_Wall_Gate_Gate', build: () => gateWall(true) },
	{ name: 'Prim_Bld_TideBaths', build: tideBaths },
	{ name: 'Prim_Bld_SerpentGranary', build: serpentGranary },
	{ name: 'Prim_Bld_StoneEye', build: stoneEye },
	{ name: 'Prim_Bld_EmberForge', build: emberForge },
	{ name: 'Prim_Bld_DreamHall', build: dreamHall },
	{ name: 'Prim_Bld_SlumberGrove', build: slumberGrove },
	{ name: 'Prim_Bld_WindLodge', build: windLodge },
	{ name: 'Prim_Bld_YellowLibrary', build: yellowLibrary },
];
