// 古典的楼与城墙（地图美术重做 R-3：古典 = 罗曼到哥特的石作；哥特为主、西洋风辅助、西幻；城区地标要高，天际线高低错落）。门朝 +Z。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye } from './relics.mjs';
import { cbox, masonry, roundMasonry, roof, conicalRoof, windowAt, plankDoor, chimney, stoneSteps, fineColumn, cornice, clutter, woodpile, barrel, crate } from './detail.mjs';
import { candle, sigil, skulls, flag } from './arch.mjs';
import { AT, ROT, archedWall, archedBlock, pinnacle, spire, buttress, flyingButtress, roseWindow, crenellation, turret, gargoyle, bunting } from './gothic.mjs';
import { bx, liteRoof, liteWindow, liteTower } from './city.mjs';

// 古典城墙：方石城墙带城垛与墙道，一端（-Z）一座圆塔、中间一座方塔（尖顶、文明色旗）；城门是两座门楼夹一道尖拱门洞、吊闸、门上眼纹
function classicalWall(gate) {
	const L = 124, parts = [];
	const seg = (len, z) => merge([masonry(9, 22, len, { x: -6, z, cols: ['granite', 'bone_warm', 'granite_dark'], mortar: 'ink', course: 6, block: 12, seed: 1100 + Math.round(z) }), crenellation(9, len, 22, { col: 'granite', h: 3, gap: 3.4 }).translate(-6, 0, z)]);
	if (gate) { parts.push(seg(L / 2 - 16, -(L / 4 + 8)), seg(L / 2 - 16, L / 4 + 8)); } else { parts.push(seg(L, 0)); }
	parts.push(turret(-6, -L / 2, 34, 9, { seed: 1101, roofCols: ['cult_red', 'cult_red_dark'] }));
	if (!gate) { parts.push(masonry(14, 32, 14, { x: -6, cols: ['bone_warm', 'granite'], course: 4, block: 5, seed: 1102 }), crenellation(14, 14, 32, { col: 'bone_warm' }).translate(-6, 0, 0), liteRoof(14, 14, 14, 34, ['cult_red', 'cult_red_dark'], { gable: 'bone_warm', seed: 1103 }).translate(-6, 0, 0)); }
	if (gate) {
		for (const z of [-13, 13]) { parts.push(masonry(16, 40, 12, { x: -6, z, cols: ['bone_warm', 'granite'], course: 4, block: 5, seed: 1104 + z }), crenellation(16, 12, 40, { col: 'bone_warm' }).translate(-6, 0, z), flag(-6, z, 14, { y: 42, w: 6 })); }
		parts.push(archedWall(15, 30, 10, 1, 12, 24, { type: 'pointed', col: 'bone_warm', back: null, trim: 'granite_dark' }).rotateY(Math.PI / 2).translate(-6, 0, 0));
		for (let k = 0; k < 5; k++) { parts.push(bx(0.8, 20, 0.8, 'iron', { x: -1.4, y: 2, z: -5 + k * 2.5 })); }
		parts.push(bx(0.8, 0.8, 12, 'iron', { x: -1.4, y: 10 }), sigil(0, 33, 0, 3, 'glow_red', 'gold').rotateY(Math.PI / 2));
	}
	return merge(parts);
}

// 大神殿 → 哥特大教堂：双塔西立面（三道尖拱门、玫瑰窗、塔顶尖塔与小尖塔），中殿高窗透光、侧廊飞扶壁、暗紫石板陡顶、十字交叉处一座细尖塔，滴水兽
function grandTemple() {
	const c = [];
	c.push(AT(archedBlock(18, 30, 44, 1, 5, { type: 'lancet', col: 'granite', back: 'glow_teal', trim: 'granite_dark', mullion: true, aw: 3.4, ah: 18, ay: 6 }), 0, 0, -8));
	c.push(AT(roof(18, 44, 18, 30, { kind: 'tile', cols: ['violet_dark', 'ink_light'], over: 1.2, gableCol: 'granite', ridge: 'gold', seed: 1201 }), 0, 0, -8));
	for (const s of [-1, 1]) {
		c.push(AT(archedBlock(8, 14, 40, 1, 5, { type: 'pointed', col: 'granite_dark', back: 'glow_teal', aw: 3, ah: 9, ay: 3 }), s * 13, 0, -10));
		c.push(bx(8, 0.8, 40, 'violet_dark', { x: s * 13, y: 14, z: -10 }));
		for (let k = 0; k < 5; k++) { const z = -28 + k * 9; c.push(buttress(s * 18.5, z, 18, 5, { ry: s > 0 ? Math.PI / 2 : -Math.PI / 2 }), flyingButtress([s * 19.5, 21, z], [s * 9, 27, z])); }
	}
	c.push(AT(merge([archedWall(26, 40, 3, 3, 5, 16, { type: 'pointed', col: 'granite', back: 'ink', trim: 'granite_dark' }), roseWindow(0, 27, 1.8, 6, { glow: 'glow_teal' }), ...[-8.6, 0, 8.6].map((x) => plankDoor(x, 1.4, 4, 10, { wood: 'ink' }))]), 0, 0, 15));
	for (const s of [-1, 1]) {
		c.push(masonry(11, 56, 11, { x: s * 16, z: 12, cols: ['granite', 'granite_dark', 'ink_light'], mortar: 'ink', course: 4, block: 5, seed: 1202 + s }));
		for (const y of [18, 32]) { c.push(archedWall(8, 11, 0.8, 2, 2.2, 9, { type: 'lancet', col: 'granite', back: 'glow_teal', y, x: s * 16, z: 17.6 })); }
		c.push(AT(archedBlock(11, 10, 11, 2, 2, { type: 'pointed', col: 'granite', back: 'glow_gold', trim: 'gold' }), s * 16, 56, 12), spire(s * 16, 66, 12, 38, 6.4, { col: 'violet_dark', band: 'ink_light', glowTip: 'glow_teal' }));
		for (const [dx, dz] of [[-5, -5], [5, -5], [-5, 5], [5, 5]]) { c.push(pinnacle(s * 16 + dx, 66, 12 + dz, 11)); }
		c.push(gargoyle(s * 21.6, 54, 18, 1.2, s * 0.4), marker('bell', s * 16, 61, 12));
	}
	c.push(spire(0, 46, -12, 30, 3.6, { col: 'violet_dark', band: 'gold' }), eye(0, 44, 17.4, 2.6, 'glow_teal'));
	c.push(candle(-4, 0, 21, 2), candle(4, 0, 21, 2.6));
	return merge(c);
}

// 贤者学院：哥特学院方庭——三面两层学院楼（细高尖拱窗、紫顶、山墙尖塔）围着一圈回廊，角上一座塔（顶上铜绿观星穹顶），中庭一株紫晶树
function sageAcademy() {
	const parts = [masonry(56, 2, 40, { cols: ['bone_warm', 'marble_shade'], course: 2, block: 8, seed: 1301, top: 'marble' })];
	for (const [x, z, len, ry] of [[0, -15, 52, 0], [-22, 4, 30, Math.PI / 2], [22, 4, 30, -Math.PI / 2]]) {
		const wing = merge([bx(len, 22, 10, 'bone_warm'), archedWall(len, 11, 0.8, Math.round(len / 6), 2.2, 8, { type: 'lancet', col: 'bone_warm', back: 'glow_violet', y: 11, z: 5.2, mullion: true }), archedWall(len, 10, 1.6, Math.round(len / 6), 3.6, 8, { type: 'pointed', col: 'bone_warm', back: 'ink', z: 6 }), liteRoof(10, len, 9, 22, ['violet_dark', 'ink_light'], { gable: 'bone_warm', seed: x + z }).rotateY(Math.PI / 2), pinnacle(len / 2 - 2, 22, 0, 10, { col: 'bone_warm', cap: 'violet_dark' }), pinnacle(-len / 2 + 2, 22, 0, 10, { col: 'bone_warm', cap: 'violet_dark' })]);
		parts.push(ROT(wing, ry, x, z, 2));
	}
	parts.push(liteTower(56, 6.4, { seed: 1302, roof: ['violet', 'violet_dark'], flag: false }).translate(22, 2, -15));
	const domeG = new THREE.SphereGeometry(7.4, 14, 8, 0, Math.PI * 2, 0, Math.PI / 2); domeG.translate(22, 2 + 56 + 2, -15);
	parts.push(part(domeG, (c, f) => (f % 3 ? 'copper_green' : 'copper_dark')), part(place(new THREE.TorusGeometry(11, 0.3, 3, 24), { x: 22, y: 68, z: -15, rx: 1.2 }), 'glow_violet'));
	parts.push(part(taperGeo([[0, 2, 6], [1, 10, 6], [0, 18, 6]], 1.4, 0.6, 6, 5), 'violet_dark'));
	for (let k = 0; k < 7; k++) { const a = k * 0.9; parts.push(part(place(new THREE.OctahedronGeometry(2.4, 0), { x: Math.cos(a) * 5, y: 16 + (k % 3) * 3, z: 6 + Math.sin(a) * 5, sy: 1.6 }), 'glow_violet')); }
	parts.push(plankDoor(0, -9.6, 5, 7, { y: 2 }));
	return merge(parts);
}

// 骑士团驻所：罗曼式城堡——方形主楼（高 70，城垛、四角小塔、塔顶旗），一道带城垛的矮院墙与门楼（吊闸），院里马厩与兵器架
function knightsHall() {
	const parts = [masonry(40, 2, 38, { cols: ['granite', 'granite_dark'], mortar: 'ink', course: 2, block: 8, seed: 1401, top: 'sandstone' })];
	const keep = merge([masonry(20, 56, 20, { cols: ['granite', 'bone_warm', 'granite_dark'], mortar: 'ink', course: 4, block: 5, seed: 1402 }), crenellation(21, 21, 56, { col: 'granite' }), windowAt(0, 30, 10, 2.6, 6, { arch: true }), windowAt(0, 44, 10, 2.6, 6, { arch: true }), flag(0, 0, 16, { y: 58, w: 8 })]);
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { keep.merge?.(); parts.push(turret(sx * 10, sz * 10 - 8, 62, 3.2, { seed: 1403 + sx + sz * 2, flagOn: false, roofH: 12 }).translate(0, 2, 0)); }
	parts.push(keep.translate(0, 2, -8));
	for (const [x, z, len, ry] of [[0, 18, 36, 0], [-18, 4, 26, Math.PI / 2], [18, 4, 26, Math.PI / 2]]) {
		if (x === 0) { parts.push(ROT(merge([bx(13, 10, 3, 'granite', { x: -11.5 }), bx(13, 10, 3, 'granite', { x: 11.5 }), crenellation(36, 3, 10, { col: 'granite' }), masonry(10, 20, 6, { cols: ['bone_warm', 'granite'], course: 4, block: 4, seed: 1410 }), crenellation(10, 6, 20, { col: 'bone_warm' }), archedWall(10, 14, 6.4, 1, 6, 11, { type: 'round', col: 'bone_warm', back: null }), flag(-3, 0, 10, { y: 22, w: 5 }), flag(3, 0, 10, { y: 22, w: 5 })]), ry, x, z, 2)); continue; }
		parts.push(ROT(merge([bx(len, 10, 3, 'granite'), crenellation(len, 3, 10, { col: 'granite' })]), ry, x, z, 2));
	}
	parts.push(bx(10, 6, 8, 'wood_dark', { x: -12, y: 2, z: 8 }), liteRoof(10, 8, 4, 8, ['wood', 'wood_dark'], { gable: 'wood', seed: 1411 }).translate(-12, 0, 8));
	return merge(parts);
}

// 比武场：长条沙场、中间一道对冲隔栏；两侧带条纹帐篷顶的木看台（文明色与骨白相间），两头高杆挂幡、骑士的条纹帐篷
function tourneyGround() {
	const parts = [bx(56, 1, 36, 'sand_light'), bx(44, 3, 1, 'cult_red', { y: 1 }), bx(44, 0.6, 1.4, 'bone_warm', { y: 4 })];
	for (const s of [-1, 1]) {
		for (let k = 0; k < 3; k++) { parts.push(bx(40, 2.4 + k * 2.4, 4, k % 2 ? 'wood' : 'wood_dark', { y: 1, z: s * (13 + k * 4) })); }
		for (const x of [-18, -6, 6, 18]) { parts.push(bx(0.6, 16, 0.6, 'ink', { x, y: 1, z: s * 24 })); }
		const canopy = new THREE.BoxGeometry(42, 0.4, 14, 14, 1, 1);
		parts.push(anim(part(place(canopy, { y: 17, z: s * 19, rx: s * 0.18 }), (c, f) => (Math.floor((c.x + 50) / 3) % 2 ? 'civ' : 'bone_warm')), 'cloth', 0.4));
	}
	for (const x of [-26, 26]) {
		parts.push(flag(x, 0, 24, { y: 1, w: 6 }));
		const tent = merge([part(place(new THREE.CylinderGeometry(5, 5.4, 6, 10), { y: 4 }), (c, f) => (f % 2 ? 'cult_red' : 'bone_warm')), part(place(new THREE.ConeGeometry(6, 7, 10), { y: 10.5 }), (c, f) => (f % 2 ? 'cult_red' : 'bone_warm')), bx(0.3, 3, 0.3, 'gold', { y: 14 })]);
		parts.push(anim(tent, 'cloth', 0.15).translate(x, 0, -8));
	}
	return merge(parts);
}

// 精工坊：一座大石炉坊（高墙、尖拱大门里透着炉火），屋顶三根粗砖烟囱冒烟，侧面水车（坊边水渠），门口成品架挂文明色盾、铁锭堆
function forgeworks() {
	const parts = [masonry(50, 2, 34, { cols: ['mud', 'pebble'], course: 2, block: 9, seed: 1501, top: 'mud' })];
	parts.push(masonry(40, 22, 22, { y: 2, z: -4, cols: ['brick', 'brick_dark', 'granite'], mortar: 'ink', course: 3, block: 5, seed: 1502 }), liteRoof(22, 40, 12, 24, ['ink_light', 'granite_dark'], { gable: 'brick', seed: 1503 }).rotateY(Math.PI / 2).translate(0, 0, -4));
	parts.push(archedWall(14, 16, 1.6, 1, 9, 13, { type: 'pointed', col: 'brick', back: 'lava_hot', y: 2, z: 7.4 }), marker('spark', 0, 6, 9));
	for (const x of [-14, 0, 14]) { parts.push(chimney(x, 30, -10, 26, { cols: ['brick', 'brick_dark'], seed: 1504 + x })); }
	const wheel = merge([part(place(new THREE.TorusGeometry(10, 1.2, 4, 16), { ry: Math.PI / 2 }), 'wood_dark'), ...Array.from({ length: 8 }, (_, k) => part(beam([0, Math.cos(k * 0.785) * 10, Math.sin(k * 0.785) * 10], [0, -Math.cos(k * 0.785) * 10, -Math.sin(k * 0.785) * 10], 0.8, 0.8), 'wood'))]);
	parts.push(wheel.translate(21.5, 12, -2), anim(bx(4, 1, 30, 'pool', { x: 24, y: 1.6, z: -2 }), 'water', 1));
	parts.push(bx(10, 7, 1, 'wood_dark', { x: -16, y: 2, z: 12 }));
	for (let k = 0; k < 3; k++) { parts.push(part(place(new THREE.CylinderGeometry(1.8, 1.8, 0.6, 10), { x: -19 + k * 3, y: 6.2, z: 12.6, rx: Math.PI / 2 }), 'civ')); }
	for (let k = 0; k < 6; k++) { parts.push(bx(4, 1, 1.6, 'iron_light', { x: 12 + (k % 3) * 4.2, y: 2 + Math.floor(k / 3) * 1, z: 13 })); }
	return merge(parts);
}

// 行会会馆 → 布商会馆（伊普尔式）：一长排三层石楼（一排尖拱窗、红瓦陡顶、山墙小尖塔），正中一座高钟楼（高 100、四角小塔、尖顶、钟声标记），底层拱廊下的摊位
function guildHall() {
	const parts = [masonry(56, 2, 32, { cols: ['bone_warm', 'sandstone'], course: 2, block: 8, seed: 1601, top: 'bone_warm' })];
	parts.push(bx(52, 30, 16, 'bone_warm', { y: 2, z: -6 }));
	parts.push(archedWall(52, 10, 1.6, 8, 3.6, 8, { type: 'pointed', col: 'bone_warm', back: 'ink', y: 2, z: 2.6 }));
	for (const y of [12, 21]) { parts.push(archedWall(52, 9, 0.8, 10, 2, 7, { type: 'lancet', col: 'bone_warm', back: 'glow_gold', y, z: 2.4, mullion: true })); }
	parts.push(liteRoof(16, 52, 16, 32, ['cult_red', 'cult_red_dark'], { gable: 'bone_warm', seed: 1602 }).rotateY(Math.PI / 2).translate(0, 0, -6));
	for (const x of [-25, 25]) { parts.push(pinnacle(x, 32, -6, 14, { col: 'bone_warm', cap: 'cult_red_dark' })); }
	const belfry = merge([masonry(14, 70, 14, { cols: ['bone_warm', 'sandstone', 'marble_shade'], course: 4, block: 5, seed: 1603 }), archedWall(14, 12, 1, 2, 3.4, 10, { type: 'pointed', col: 'bone_warm', back: 'glow_gold', y: 56, z: 7.2 }), crenellation(15, 15, 70, { col: 'bone_warm' }), ...[[-6, -6], [6, -6], [-6, 6], [6, 6]].map(([x, z]) => turret(x, z, 14, 2.2, { y: 70, seed: 1604 + x + z, flagOn: false, roofH: 10 })), roof(12, 12, 22, 72, { kind: 'tile', cols: ['cult_red', 'cult_red_dark'], over: 1, gableCol: 'bone_warm', ridge: 'gold', seed: 1605 }), flag(0, 0, 10, { y: 96, w: 5 }), marker('bell', 0, 62, 0), sigil(0, 46, 7.4, 3.2, 'glow_gold', 'gold')]);
	parts.push(belfry.translate(0, 2, -8));
	for (let k = 0; k < 4; k++) { parts.push(anim(bx(5, 0.3, 3, k % 2 ? 'civ' : 'cult_red', { x: -18 + k * 12, y: 8, z: 4.6, rx: 0.4 }), 'cloth', 0.6), crate(-18 + k * 12, 2, 6, 3)); }
	return merge(parts);
}

// 船坞：以水面为 y = 0；三道有顶船台（尖拱山墙、木瓦顶、石柱）斜入水，一条上架着造了一半的船（龙骨与肋），后面石码头、吊臂
function dockyard() {
	const parts = [masonry(40, 4, 12, { y: -2, z: -16, cols: ['granite', 'granite_dark'], mortar: 'ink', course: 2, block: 6, seed: 1701, top: 'granite' })];
	for (let k = 0; k < 3; k++) {
		const x = -13 + k * 13;
		parts.push(part(place(new THREE.BoxGeometry(10, 1.2, 36), { x, y: -2, z: 2, rx: 0.18 }), 'wood'));
		for (const s of [-1, 1]) { for (const z of [-12, 0, 12]) { parts.push(bx(1.6, 18, 1.6, 'bone_warm', { x: x + s * 5.4, y: -6, z })); } }
		parts.push(liteRoof(12, 32, 9, 12, ['ink_light', 'cult_red_dark'], { gable: 'bone_warm', seed: 1702 + k }).translate(x, 0, 0));
		parts.push(archedWall(11, 9, 0.8, 1, 6, 8, { type: 'pointed', col: 'bone_warm', back: null, y: 12, x, z: 16 }));
	}
	parts.push(part(beam([0, 0, -12], [0, -5, 16], 1.2, 1.2), 'wood_dark'));
	for (let k = 0; k < 7; k++) { const z = -10 + k * 4; parts.push(part(taperGeo([[-4, -1 - k * 0.2, z], [-2.6, 3.4 - k * 0.2, z], [0, 4.6 - k * 0.2, z], [2.6, 3.4 - k * 0.2, z], [4, -1 - k * 0.2, z]], 0.4, 0.4, 8, 4), 'bone_warm')); }
	parts.push(part(beam([18, 2, -18], [18, 30, -18], 1.2, 1.2), 'wood_dark'), part(beam([18, 30, -18], [8, 30, -2], 1, 1), 'wood_dark'), bx(0.3, 8, 0.3, 'ink', { x: 8, y: 22, z: -2 }));
	parts.push(...[-1, 1].map((s) => candle(s * 18, 2, -20, 2)));
	return merge(parts);
}

export const BUILDINGS_CLASSICAL = [
	{ name: 'Prim_Wall_Classical_Straight', build: () => classicalWall(false) },
	{ name: 'Prim_Wall_Classical_Gate', build: () => classicalWall(true) },
	{ name: 'Prim_Bld_GrandTemple', build: grandTemple },
	{ name: 'Prim_Bld_SageAcademy', build: sageAcademy },
	{ name: 'Prim_Bld_KnightsHall', build: knightsHall },
	{ name: 'Prim_Bld_TourneyGround', build: tourneyGround },
	{ name: 'Prim_Bld_Forgeworks', build: forgeworks },
	{ name: 'Prim_Bld_GuildHall', build: guildHall },
	{ name: 'Prim_Bld_Dockyard', build: dockyard },
];
