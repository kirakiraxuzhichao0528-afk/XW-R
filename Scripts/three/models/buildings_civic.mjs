// 政体格、领地格、宗教格与几栋补缺的楼（地图美术重做 R-3；以前「没有模型」的 14 栋）：哥特为主、西洋风辅助、西幻。门朝 +Z。
// 名字照 Buildings.csv 的 Id：Prim_Bld_<Id>。时代：效忠大厅以下都是古典（罗曼—哥特石作）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye, crystals, glyphSlab, runeRing } from './relics.mjs';
import { cbox, masonry, roundMasonry, roof, conicalRoof, windowAt, plankDoor, chimney, stoneSteps, fineColumn, cornice, clutter, barrel, crate, pot } from './detail.mjs';
import { candle, sigil, skulls, flag } from './arch.mjs';
import { AT, ROT, archedWall, archedBlock, pinnacle, spire, buttress, roseWindow, crenellation, turret, gargoyle, bunting, dome } from './gothic.mjs';
import { bx, liteRoof, liteWindow, liteTower, rowHouse } from './city.mjs';

// ---------------------------------------------------------------- 政体格（王城后排中间）
// 效忠大厅（世袭封建）：长条石厅（高窗、陡红顶），尽头一座高座塔；两侧墙外一排诸侯的文明色长旗
function fealtyHall() {
	const parts = [masonry(50, 2, 30, { cols: ['granite', 'granite_dark'], course: 2, block: 8, seed: 2001, top: 'granite' })];
	parts.push(AT(archedBlock(22, 22, 40, 1, 5, { type: 'pointed', col: 'bone_warm', back: 'glow_gold', trim: 'granite_dark', mullion: true, aw: 3.4, ah: 14, ay: 4 }), 0, 2, -2));
	parts.push(AT(roof(22, 40, 18, 24, { kind: 'tile', cols: ['cult_red', 'cult_red_dark'], over: 1.6, gableCol: 'bone_warm', ridge: 'gold', seed: 2002 }), 0, 0, -2));
	parts.push(AT(merge([masonry(14, 50, 12, { cols: ['bone_warm', 'granite'], course: 4, block: 5, seed: 2003 }), crenellation(14, 12, 50, { col: 'bone_warm' }), flag(0, 0, 12, { y: 52, w: 7 })]), 0, 2, -24));
	parts.push(plankDoor(0, 18, 6, 10, { y: 2 }), roseWindow(0, 20, 18.4, 4, { glow: 'glow_gold' }));
	for (const s of [-1, 1]) { for (let k = 0; k < 4; k++) { const z = -16 + k * 10; parts.push(bx(0.8, 30, 0.8, 'ink', { x: s * 16, y: 2, z }), anim(bx(0.2, 12, 4, 'civ', { x: s * 16 + s * 0.3, y: 18, z: z + 2.2 }), 'cloth', (x, y, zz) => THREE.MathUtils.clamp((zz - z) / 4, 0, 1))); } }
	return merge(parts);
}
// 神授王座（神授君主）：高台阶（七级）上的露天石王座，背后一道半圆柱廊与山花，王座上方悬着一圈金光（神的母题：眼）
function divineThrone() {
	const parts = [];
	for (let k = 0; k < 7; k++) { parts.push(cbox(44 - k * 4, 2.4, 40 - k * 4, k % 2 ? 'marble_shade' : 'marble', { y: k * 2.4, z: -k * 1.6, b: 0.4 })); }
	const y0 = 16.8;
	parts.push(cbox(10, 4, 8, 'gold', { y: y0, z: -8, b: 0.5 }), cbox(10, 18, 2.4, 'gold', { y: y0, z: -12, b: 0.5 }), cbox(2, 6, 8, 'gold', { x: -5, y: y0 + 4, z: -8, b: 0.4 }), cbox(2, 6, 8, 'gold', { x: 5, y: y0 + 4, z: -8, b: 0.4 }), cbox(8, 1.4, 6, 'cult_red', { y: y0 + 4, z: -8, b: 0.3 }));
	for (let k = 0; k < 9; k++) { const a = Math.PI * (0.1 + 0.8 * k / 8), x = -Math.cos(a) * 20, z = -12 - Math.sin(a) * 10; parts.push(fineColumn(x, z, 22, 1.4, { y: y0 })); }
	parts.push(part(place(new THREE.TorusGeometry(20, 1.6, 4, 24, Math.PI), { y: y0 + 22, z: -18, rx: Math.PI / 2 - 0.1, sy: 0.5 }), 'marble'));
	parts.push(part(place(new THREE.TorusGeometry(8, 0.8, 4, 32), { y: y0 + 30, z: -12 }), 'glow_gold'), eye(0, y0 + 30, -12, 3.4, 'glow_gold', { lid: 'gold', white: 'bone_warm' }));
	for (const x of [-18, 18]) { parts.push(candle(x, 0, 20, 3), candle(x * 0.7, 2.4, 16, 2.4)); }
	return merge(parts);
}
// 元老院（选举议会）：罗马元老院式的高砖议事厅（三角山墙、铜门、门前台阶），屋顶一座铜绿穹顶，两侧一排石座元老像
function senate() {
	const parts = [masonry(46, 2, 34, { cols: ['bone_warm', 'marble_shade'], course: 2, block: 8, seed: 2101, top: 'marble' })];
	parts.push(masonry(30, 30, 24, { y: 2, z: -4, cols: ['brick', 'brick_dark', 'terracotta'], mortar: 'ink', course: 3, block: 5, seed: 2102 }), cornice(30, 24, 31.4, 'marble', 1.2).translate(0, 0, -4));
	parts.push(roof(30, 24, 9, 32, { kind: 'tile', cols: ['terracotta', 'cult_red_dark'], over: 1.4, gableCol: 'marble', ridge: 'ink', seed: 2103 }).translate(0, 0, -4));
	parts.push(dome(9, 38, { col: 'copper_green', ribs: 'copper_dark', drum: 'marble', drumH: 5, win: 'glow_gold' }).translate(0, 0, -4));
	parts.push(cbox(10, 16, 0.8, 'copper_dark', { y: 2, z: 8.4, b: 0.2 }), cbox(0.4, 16, 0.4, 'gold', { y: 2, z: 8.9 }));
	for (const x of [-10, 10]) { parts.push(windowAt(x, 14, 8, 3, 10, { arch: true })); }
	parts.push(stoneSteps(22, 4, 1.4, 2.4, 9, { cols: ['marble', 'marble_shade'] }));
	for (const s of [-1, 1]) { for (let k = 0; k < 3; k++) { const z = 14 - k * 8; parts.push(cbox(4, 5, 4, 'marble_shade', { x: s * 20, y: 2, z, b: 0.4 }), part(place(new THREE.SphereGeometry(1.8, 8, 6), { x: s * 20, y: 9, z }), 'marble'), part(lathe([[2.4, 0], [2, 4], [0.01, 4.4]], 7), 'marble').translate(s * 20, 7, z)); } }
	return merge(parts);
}
// 贵族院（世袭贵族）：两层柱廊会堂（底层尖拱廊、上层长窗），廊下挂一排各家族的纹章盾（文明色与几种家色），屋脊一排小尖塔
function houseOfNobles() {
	const parts = [masonry(50, 2, 30, { cols: ['bone_warm', 'granite'], course: 2, block: 8, seed: 2201, top: 'bone_warm' })];
	parts.push(bx(44, 26, 18, 'bone_warm', { y: 2, z: -4 }), archedWall(44, 12, 2, 7, 4, 10, { type: 'pointed', col: 'bone_warm', back: 'ink', y: 2, z: 5.6 }), archedWall(44, 12, 0.8, 9, 2.2, 9, { type: 'lancet', col: 'bone_warm', back: 'glow_gold', y: 14, z: 5.2, mullion: true }));
	parts.push(liteRoof(18, 44, 12, 28, ['violet_dark', 'ink_light'], { gable: 'bone_warm', seed: 2202 }).rotateY(Math.PI / 2).translate(0, 0, -4));
	for (let k = 0; k < 5; k++) { parts.push(pinnacle(-18 + k * 9, 38, -4, 9, { col: 'bone_warm', cap: 'violet_dark' })); }
	const cols = ['civ', 'cult_red', 'teal_dark', 'yellow_dark', 'violet', 'glaze_blue', 'civ'];
	for (let k = 0; k < 7; k++) { const x = -18 + k * 6; parts.push(cbox(3.6, 4.6, 0.6, cols[k], { x, y: 9, z: 7, b: 0.3 }), part(place(new THREE.ConeGeometry(1.8, 2, 4), { x, y: 8.4, z: 7, rx: Math.PI, sx: 1.1 }), cols[k]), part(place(ico(0.6, 0), { x, y: 11.6, z: 7.4 }), 'gold')); }
	return merge(parts);
}

// ---------------------------------------------------------------- 领地格（内城）
// 领主城堡（世袭封建）：土丘上的方石塔楼（高 90，比古典城墙的塔高一截）、一圈带城垛的矮院墙、塔顶文明色大旗
function lordsCastle() {
	const parts = [part(wobble(lathe([[34, -2], [28, 8], [18, 16], [0.01, 17]], 20), 1.4, 0.1, 2301, 0.3), (c, f) => (c.y > 14 ? 'granite' : f % 3 ? 'grass_dark' : 'mud'))];
	const keep = merge([masonry(18, 62, 18, { cols: ['granite', 'bone_warm', 'granite_dark'], mortar: 'ink', course: 4, block: 5, seed: 2302 }), crenellation(19, 19, 62, { col: 'granite' }), windowAt(0, 30, 9, 2.4, 6, { arch: true }), windowAt(0, 46, 9, 2.4, 6, { arch: true }), flag(0, 0, 20, { y: 64, w: 10 })]);
	parts.push(keep.translate(0, 15, -2));
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { parts.push(turret(sx * 9, sz * 9 - 2, 70, 3, { y: 15, seed: 2303 + sx + sz * 3, flagOn: false, roofH: 12 })); }
	for (let k = 0; k < 20; k++) { const a = (k / 20) * Math.PI * 2; parts.push(bx(10, 8, 3, 'granite', { x: Math.cos(a) * 30, y: 5, z: Math.sin(a) * 30, ry: -a + Math.PI / 2 }), bx(3, 2.6, 3.2, 'granite', { x: Math.cos(a) * 30, y: 13, z: Math.sin(a) * 30, ry: -a + Math.PI / 2 })); }
	return merge(parts);
}
// 贵族宅邸（世袭贵族）：围墙里的城中豪宅——三层石砌主楼（凸窗、陡紫顶、塔楼）、门楼挂家族纹章、院里一株红叶树与井
function nobleManor() {
	const parts = [masonry(50, 2, 44, { cols: ['bone_warm', 'marble_shade'], course: 2, block: 8, seed: 2401, top: 'marble_shade' })];
	parts.push(rowHouse(30, 16, 2, { seed: 2402, style: 'stone', roofCols: ['violet_dark', 'ink_light'], fh: 9 }).translate(0, 2, -12), liteTower(44, 6, { seed: 2403, roof: ['violet_dark', 'ink_light'] }).translate(18, 2, -12));
	for (const [x, z, len, ry] of [[-23, 4, 30, Math.PI / 2], [23, 6, 26, Math.PI / 2], [-12, 20, 20, 0], [12, 20, 20, 0]]) { parts.push(ROT(merge([bx(len, 9, 2.4, 'bone_warm'), crenellation(len, 2.4, 9, { col: 'bone_warm', h: 1.6 })]), ry, x, z, 2)); }
	parts.push(cbox(6, 6, 1, 'civ', { y: 12, z: 21, b: 0.3 }), part(place(new THREE.ConeGeometry(3, 3, 4), { y: 11.4, z: 21, rx: Math.PI }), 'civ'), part(place(ico(1, 0), { y: 15, z: 21.6 }), 'gold'));
	parts.push(part(taperGeo([[-12, 2, 8], [-11, 14, 8], [-12, 20, 8]], 1.6, 0.8, 6, 5), 'wood_dark'));
	for (let k = 0; k < 5; k++) { parts.push(anim(part(wobble(place(ico(5, 1), { x: -12 + Math.cos(k) * 3, y: 22 + (k % 2) * 3, z: 8 + Math.sin(k) * 3, sy: 0.8 }), 0.6, 0.2, k, 0.3), k % 2 ? 'cult_red' : 'cult_red_dark'), 'foliage', 0.6)); }
	return merge(parts);
}

// ---------------------------------------------------------------- 宗教格（圣所，按国教教义）
// 静默礼拜堂（守眠）：低矮无窗的厚石堂、门口压着一块封石（刻文微光）、檐下一排熄灭的铁灯、屋顶一个被铁链锁着的钟
function quietChapel() {
	const parts = [masonry(34, 2, 30, { cols: ['ink_light', 'granite_dark'], mortar: 'ink', course: 2, block: 8, seed: 2501, top: 'granite_dark' })];
	parts.push(masonry(26, 14, 20, { y: 2, z: -3, cols: ['granite_dark', 'ink_light'], mortar: 'ink', course: 3.5, block: 7, seed: 2502 }), roof(26, 20, 10, 16, { kind: 'tile', cols: ['ink', 'ink_light'], over: 1.4, gableCol: 'granite_dark', ridge: 'ink', seed: 2503 }).rotateY(Math.PI / 2).translate(0, 0, -3));
	parts.push(glyphSlab(0, 8.6, 9, 11, { y: 2, stone: 'granite', glow: 'glow_pale', seed: 2504, lean: -0.05 }));
	for (let k = 0; k < 6; k++) { const x = -11 + k * 4.4; parts.push(bx(0.4, 2, 0.4, 'ink', { x, y: 13, z: 7.6 }), bx(1.4, 2, 1.4, 'iron', { x, y: 11, z: 7.6 })); }
	parts.push(bx(4, 6, 4, 'granite_dark', { y: 26, z: -3 }), part(lathe([[0.01, 0], [2, 0.4], [2.2, 3], [1, 4], [0.01, 4]], 10), 'iron').translate(0, 27, -3));
	for (let k = 0; k < 6; k++) { parts.push(part(place(new THREE.TorusGeometry(0.8, 0.25, 3, 6), { x: -2.4 + k * 1, y: 29 - k * 0.6, z: -1, ry: k % 2 ? 0 : Math.PI / 2 }), 'iron_light')); }
	return merge(parts);
}
// 观星塔（窥星）：石砌圆塔（高 80）、顶上敞开的观星平台（城垛）、平台中央一架金色星象环（发光），塔身刻着星图
function starTower() {
	const parts = [roundMasonry(12, 64, { cols: ['bone_warm', 'granite', 'marble_shade'], course: 4, block: 6, seed: 2601 })];
	for (let k = 0; k < 5; k++) { const a = k * 1.4; parts.push(ROT(windowAt(0, 0, 0, 2, 5, { glow: 'glow_violet', arch: true }), -a + Math.PI / 2, Math.cos(a) * 12.2, Math.sin(a) * 12.2, 10 + k * 11)); }
	parts.push(part(place(new THREE.CylinderGeometry(15, 12.4, 4, 16), { y: 66 }), 'granite_dark'));
	for (let k = 0; k < 12; k += 2) { const a = (k / 12) * Math.PI * 2; parts.push(bx(4, 3, 2, 'bone_warm', { x: Math.cos(a) * 14, y: 68, z: Math.sin(a) * 14, ry: -a })); }
	for (let k = 0; k < 3; k++) { parts.push(part(place(new THREE.TorusGeometry(7 - k * 1.6, 0.4, 4, 32), { y: 77, rx: 0.4 + k * 0.7, ry: k * 0.9 }), k === 1 ? 'glow_violet' : 'gold')); }
	parts.push(part(place(ico(1.8, 1), { y: 77 }), 'glow_gold'), plankDoor(0, 12, 4, 7));
	for (let k = 0; k < 9; k++) { const a = (k / 9) * Math.PI * 2; parts.push(part(place(ico(0.6, 0), { x: Math.cos(a) * 12.4, y: 40 + Math.sin(k * 2) * 6, z: Math.sin(a) * 12.4 }), 'glow_violet')); }
	return merge(parts);
}
// 迎神祭坛（迎归）：朝天的大阶梯祭坛（四面台阶），顶上立着一道敞开的石门框，门里透红光、门前空着的王座；台阶上血槽往下流
function welcomingAltar() {
	const parts = [];
	for (let k = 0; k < 8; k++) { parts.push(cbox(48 - k * 5.4, 3, 48 - k * 5.4, k % 2 ? 'granite_dark' : 'ink_light', { y: k * 3, b: 0.4 })); }
	const y0 = 24;
	parts.push(cbox(4, 26, 4, 'granite', { x: -7, y: y0, b: 0.4 }), cbox(4, 26, 4, 'granite', { x: 7, y: y0, b: 0.4 }), cbox(20, 4, 5, 'granite', { y: y0 + 26, b: 0.4 }), cbox(10, 22, 0.6, 'glow_red', { y: y0, z: -0.6, b: 0.1 }));
	parts.push(cbox(6, 3, 5, 'ink', { y: y0, z: 6, b: 0.3 }), cbox(6, 9, 1.4, 'ink', { y: y0, z: 3.6, b: 0.3 }));
	for (const s of [-1, 1]) { parts.push(anim(part(beam([s * 2, y0, 8], [s * 8, 0, 26], 1, 0.4), 'cult_red'), 'ichor', 0.4)); }
	parts.push(skulls(-8, 20, 3, 0, 1.8, 2701), candle(-12, 6, 14, 2.4), candle(12, 6, 14, 2.4), marker('fire', 0, y0 + 8, 0));
	return merge(parts);
}
// 蜕皮之池（蜕变）：一方浅池（青绿水面流光），一道螺旋石阶盘下水；池边木架上挂着一整张张蜕下的人皮与空壳（苍白、透一点粉）
function moltingPool() {
	const parts = [masonry(44, 3, 40, { cols: ['bone_warm', 'marble_shade', 'teal_dark'], course: 3, block: 7, seed: 2801, top: 'marble_shade' })];
	parts.push(anim(cbox(32, 0.6, 28, 'cetina', { y: 2.6, b: 0.1 }), 'water', 1));
	for (let k = 0; k < 10; k++) { const a = k * 0.6, rr = 12 - k * 0.9; parts.push(cbox(5, 0.8, 3, 'marble', { x: Math.cos(a) * rr, y: 3.4 - k * 0.3, z: Math.sin(a) * rr, ry: -a, b: 0.2 })); }
	for (const z of [-17, 17]) {
		parts.push(bx(30, 1, 1, 'wood_dark', { y: 16, z }), bx(1, 16, 1, 'wood_dark', { x: -15, z }), bx(1, 16, 1, 'wood_dark', { x: 15, z }));
		for (let k = 0; k < 4; k++) { const x = -10 + k * 6.6; parts.push(anim(part(wobble(place(new THREE.CapsuleGeometry(2, 8, 4, 6), { x, y: 9, z, sz: 0.3 }), 0.4, 0.3, k + z, 0.3), (c, f) => (f % 4 ? 'flesh' : 'bone_warm')), 'cloth', 0.4), part(place(ico(1.6, 1), { x, y: 15, z }), 'flesh')); }
	}
	parts.push(marker('bubbles', 0, 3, 0));
	return merge(parts);
}

// ---------------------------------------------------------------- 补缺
// 吟游诗台：木台（三面帷幕、台口挂文明色幔、台前一排脚灯），台上一把竖琴，旁边酒桶
function bardStage() {
	const parts = [cbox(30, 4, 20, 'wood_dark', { b: 0.3 }), bx(30, 18, 1, 'cult_red_dark', { y: 4, z: -9.6 })];
	for (const s of [-1, 1]) { parts.push(bx(1, 20, 1, 'wood', { x: s * 15, y: 4, z: 9 }), bx(1, 20, 1, 'wood', { x: s * 15, y: 4, z: -9 })); }
	parts.push(liteRoof(32, 20, 8, 24, ['cult_red', 'bone_warm'], { gable: 'wood', seed: 2901 }).rotateY(Math.PI / 2));
	for (const s of [-1, 1]) { const c = new THREE.BoxGeometry(8, 16, 0.3, 4, 4, 1); const p = c.attributes.position; for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 1.4) * 0.6); } parts.push(anim(part(place(c, { x: s * 11, y: 14, z: 9.4 }), 'civ'), 'cloth', 'height')); }
	for (let k = 0; k < 6; k++) { parts.push(anim(bx(1.4, 1.6, 1.4, 'glow_gold', { x: -12 + k * 4.8, y: 4, z: 9.4 }), 'flame', 0.3)); }
	parts.push(part(place(new THREE.TorusGeometry(3, 0.4, 4, 12, Math.PI * 1.3), { y: 9, z: -2 }), 'gold'), barrel(18, 0, 8), barrel(20, 0, 3));
	return merge(parts);
}
// 使馆：三层石砌使馆楼（正面一排各国旗杆、门前台阶、门楣纹章）
function embassy() {
	const parts = [rowHouse(32, 18, 2, { seed: 3001, style: 'stone', roofCols: ['ink_light', 'granite_dark'], fh: 9 })];
	const cols = ['civ', 'cult_red', 'teal', 'yellow_silk', 'violet'];
	for (let k = 0; k < 5; k++) { const x = -12 + k * 6; parts.push(bx(0.5, 14, 0.5, 'ink', { x, y: 18, z: 9 }), anim(bx(0.2, 3, 5, cols[k], { x, y: 28, z: 11.6 }), 'cloth', (xx, y, z) => THREE.MathUtils.clamp((z - 9) / 5, 0, 1))); }
	parts.push(stoneSteps(12, 3, 1, 2, 9.6, { cols: ['marble', 'marble_shade'] }));
	return merge(parts);
}
// 市集：一圈带布篷的摊位围着一座市集十字碑，摊上陶罐、布匹、箱子
function market() {
	const parts = [cbox(46, 1, 40, 'sandstone', { b: 0.3 })];
	for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2, x = Math.cos(a) * 15, z = Math.sin(a) * 13; const st = merge([bx(10, 6, 6, 'wood'), anim(liteRoof(10, 7, 3, 9, [k % 2 ? 'civ' : 'cult_red', 'bone_warm'], { gable: 'civ', seed: k }), 'cloth', 0.3), clutter(0, 4, 3, 3001 + k, { y: 0, spread: 3 })]); parts.push(ROT(st, -a + Math.PI / 2, x, z, 1)); }
	parts.push(cbox(4, 18, 4, 'granite', { y: 1, b: 0.4 }), pinnacle(0, 19, 0, 10, { col: 'bone_warm', cap: 'cult_red_dark' }));
	return merge(parts);
}
// 沙地斗场：圆形沙坑、一圈石砌看台（三层台阶）、入口拱门、立着的兵器与盾
function sandArena() {
	const parts = [part(place(new THREE.CylinderGeometry(20, 20, 1, 24), { y: 0.5 }), 'sand_light')];
	for (let k = 0; k < 3; k++) { const g = new THREE.CylinderGeometry(24 + k * 4, 24 + k * 4, 3 + k * 3, 24, 1, true); g.translate(0, (3 + k * 3) / 2, 0); parts.push(part(g, k % 2 ? 'sandstone' : 'bone_warm'), part(place(new THREE.RingGeometry(21 + k * 4, 24 + k * 4, 24), { y: 3 + k * 3, rx: -Math.PI / 2 }), k % 2 ? 'sandstone_dark' : 'sandstone')); }
	parts.push(archedWall(10, 12, 4, 1, 6, 9, { type: 'round', col: 'bone_warm', back: 'ink', z: 31 }));
	for (let k = 0; k < 5; k++) { const a = (k / 5) * Math.PI * 2; parts.push(part(beam([Math.cos(a) * 18, 0, Math.sin(a) * 18], [Math.cos(a) * 18.6, 9, Math.sin(a) * 18.6], 0.5, 0.5), 'iron'), part(place(new THREE.CylinderGeometry(2, 2, 0.5, 10), { x: Math.cos(a) * 19, y: 4, z: Math.sin(a) * 19, rz: Math.PI / 2, ry: -a }), 'civ')); }
	return merge(parts);
}

export const BUILDINGS_CIVIC = [
	{ name: 'Prim_Bld_FealtyHall', build: fealtyHall },
	{ name: 'Prim_Bld_DivineThrone', build: divineThrone },
	{ name: 'Prim_Bld_Senate', build: senate },
	{ name: 'Prim_Bld_HouseOfNobles', build: houseOfNobles },
	{ name: 'Prim_Bld_LordsCastle', build: lordsCastle },
	{ name: 'Prim_Bld_NobleManor', build: nobleManor },
	{ name: 'Prim_Bld_QuietChapel', build: quietChapel },
	{ name: 'Prim_Bld_StarTower', build: starTower },
	{ name: 'Prim_Bld_WelcomingAltar', build: welcomingAltar },
	{ name: 'Prim_Bld_MoltingPool', build: moltingPool },
	{ name: 'Prim_Bld_BardStage', build: bardStage },
	{ name: 'Prim_Bld_Embassy', build: embassy },
	{ name: 'Prim_Bld_Market', build: market },
	{ name: 'Prim_Bld_SandArena', build: sandArena },
];
