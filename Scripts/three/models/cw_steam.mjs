// 构筑神迹 · 蒸汽九座（地图美术重做 R-4；规矩见 cw_ancient.mjs 开头）。蒸汽 = 维多利亚—工业：砖、铁、玻璃、钟楼，叠神秘学。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye, tentacle, crystals, glyphSlab, runeRing, floaters, figure } from './relics.mjs';
import { cbox, masonry, roundMasonry, roof, conicalRoof, windowAt, plankDoor, stoneSteps, fineColumn, cornice, chimney } from './detail.mjs';
import { candle, sigil, skulls, flag } from './arch.mjs';
import { AT, ROT, archedWall, archedBlock, pinnacle, spire, crenellation, turret, bunting, tree, dome } from './gothic.mjs';
import { bx, liteRoof, liteWindow, liteTower, rowHouse, streetBase, inHex, HEX_R } from './city.mjs';
import { CW, cwBase, goldOrbs } from './cw_ancient.mjs';

const water = (y = 0.6) => anim(part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 1, 6), { y: y - 0.5 }), (c) => (c.y > y - 0.1 ? 'sea_mid' : 'sea_dark')), 'water', 1);

// ================================================================ 大本钟（犹格 · 蒸汽）：维多利亚哥特复兴的方钟楼（高 180）——垂直线脚、尖拱窗格、四面发光的金钟面（钟心一只眼、指针是钥匙），
// 钟室一圈铸铁尖拱、铜绿四棱尖顶带小尖塔，顶上一簇金球；脚下一段议会大厦（一排小尖塔）、临河码头与灯
function bigBen() {
	const parts = [cwBase(7001, ['granite', 'bone_warm', 'granite_dark'], ['granite'], 0)];
	parts.push(anim(cbox(50, 0.6, 231, 'cetina', { x: 75, y: 2.6, b: 0.1 }), 'water', 1));
	const T = [];
	const h0 = 92;
	T.push(masonry(18, h0, 18, { cols: ['sandstone', 'bone_warm', 'sandstone_dark'], mortar: 'sandstone_dark', course: 5, block: 6, seed: 7002 }));
	for (const s of [-1, 1]) { for (const [ax, ry] of [[0, 0], [1, Math.PI / 2]]) {
		for (let k = 0; k < 6; k++) { T.push(ROT(archedWall(14, 12, 0.8, 3, 2.2, 9, { type: 'lancet', col: 'sandstone', back: 'glow_gold' }), ry, ax ? s * 9.1 : 0, ax ? 0 : s * 9.1, 8 + k * 13.4)); }
	} }
	T.push(cbox(21, 3, 21, 'sandstone_dark', { y: h0, b: 0.4 }));
	const clockY = h0 + 3;
	T.push(masonry(21, 22, 21, { y: clockY, cols: ['sandstone', 'bone_warm'], mortar: 'sandstone_dark', course: 5, block: 6, seed: 7003 }));
	for (let k = 0; k < 4; k++) {
		const face = merge([anim(part(place(new THREE.CircleGeometry(8, 32), { z: 0.2 }), 'glow_gold'), 'window', 1), part(place(new THREE.TorusGeometry(8.4, 0.9, 4, 32), { z: 0.5 }), 'gold'), ...Array.from({ length: 12 }, (_, i) => cbox(0.6, 1.6, 0.4, 'ink', { x: Math.sin(i * Math.PI / 6) * 7.3, y: Math.cos(i * Math.PI / 6) * 7.3 - 0.8, z: 0.7, rz: -i * Math.PI / 6, b: 0.05 })), eye(0, 0, 0.8, 2.2, 'glow_red'), part(beam([0, 0, 1.2], [3.6, 4.6, 1.2], 0.5, 0.3), 'ink'), part(beam([0, 0, 1.3], [-5.6, -1.6, 1.3], 0.4, 0.3), 'ink'), cbox(14, 14, 0.6, 'gold', { y: -7, z: -0.3, b: 0.2 })]);
		face.translate(0, clockY + 11, 10.6); face.rotateY((k * Math.PI) / 2); T.push(face);
	}
	const bY = clockY + 22;
	T.push(cbox(22, 2, 22, 'sandstone_dark', { y: bY, b: 0.4 }), AT(archedBlock(17, 13, 17, 3, 3, { type: 'pointed', col: 'iron', back: 'glow_gold', trim: 'gold', aw: 3, ah: 10 }), 0, bY + 2, 0), marker('bell', 0, bY + 6, 0));
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { T.push(pinnacle(sx * 10, bY + 2, sz * 10, 20, { col: 'sandstone', cap: 'copper_green' })); }
	const sY = bY + 15;
	T.push(part(place(new THREE.CylinderGeometry(0.6, 12, 36, 4, 5), { y: sY + 18, ry: Math.PI / 4 }), (c, f) => (Math.floor((c.y - sY) / 4) % 3 === 2 ? 'gold' : 'copper_green')));
	T.push(goldOrbs(0, sY + 38, 0, 11, 7004, 6));
	parts.push(AT(merge(T), -28, 3, -26));
	const wing = [AT(archedBlock(70, 22, 20, 12, 3, { type: 'lancet', col: 'sandstone', back: 'glow_gold', mullion: true, aw: 3, ah: 14, ay: 3 }), 0, 0, 0), liteRoof(20, 70, 10, 22, ['copper_green', 'copper_dark'], { gable: 'sandstone', seed: 7005 }).rotateY(Math.PI / 2)];
	for (let k = 0; k < 12; k++) { for (const s of [-1, 1]) { wing.push(pinnacle(-33 + k * 6, 22, s * 10, 10, { col: 'sandstone', cap: 'sandstone_dark', finial: k % 3 === 0 ? 'gold' : null })); } }
	parts.push(ROT(merge(wing), Math.PI / 2, 22, 4, 3));
	for (let k = 0; k < 6; k++) { parts.push(bx(0.8, 12, 0.8, 'ink', { x: 46, y: 3, z: -60 + k * 24 }), anim(bx(1.6, 2.2, 1.6, 'glow_gold', { x: 46, y: 12, z: -60 + k * 24 }), 'flame', 0.3)); }
	return merge(parts);
}
const BEN_FX = () => [{ type: 'light', pos: [-28, 130, -26], color: '#ffcc55', intensity: 4, radius: 420, pulse: 0.5 }, { type: 'particles', kind: 'fireflies', pos: [-28, 150, -26], count: 40, radius: 20, height: 30, color: '#ffd76a', size: 3.6 }];

// ================================================================ 自由女神像（达贡 · 蒸汽）：海中小岛、星形炮台底座、方石台基上一尊铜绿巨像（高 175）——冠冕是一圈珊瑚尖刺，
// 高举的火炬燃着青色海火，另一只手抱着一块贝壳石板；长袍下摆变成一束束触须垂进海里
function liberty() {
	const parts = [water(), part(wobble(lathe([[80, -6], [72, 4], [0.01, 5]], 32), 2, 0.05, 7101, 0.3), (c, f) => (f % 3 ? 'granite' : 'grass_dark'))];
	const star = new THREE.Shape();
	for (let k = 0; k <= 22; k++) { const a = (k / 22) * Math.PI * 2, rr = k % 2 ? 40 : 58; const x = Math.cos(a) * rr, z = Math.sin(a) * rr; k ? star.lineTo(x, z) : star.moveTo(x, z); }
	const fort = new THREE.ExtrudeGeometry(star, { depth: 10, bevelEnabled: false }); fort.rotateX(-Math.PI / 2); fort.translate(0, 5, 0);
	parts.push(part(fort, 'granite'), masonry(30, 40, 30, { y: 15, cols: ['granite', 'granite_dark'], mortar: 'ink', course: 5, block: 7, seed: 7102 }), cbox(34, 3, 34, 'granite_dark', { y: 55, b: 0.4 }));
	const y0 = 58;
	parts.push(part(lathe([[13, 0], [12, 20], [10, 50], [8, 74], [7, 86], [0.01, 88]], 18), (c, f) => (f % 4 ? 'copper_green' : 'copper_dark')).translate(0, y0, 0));
	parts.push(part(wobble(place(new THREE.SphereGeometry(6.4, 12, 10), { y: y0 + 94 }), 0.3, 0.2, 7103, 0.3), 'copper_green'));
	for (let k = 0; k < 7; k++) { const a = Math.PI * (0.15 + 0.7 * k / 6); parts.push(part(place(new THREE.ConeGeometry(1.2, 9, 5), { x: Math.cos(a) * 6, y: y0 + 100 + Math.sin(a) * 1.4, z: -Math.sin(a) * 2 + 3, rz: -Math.cos(a) * 0.8, rx: -0.3 }), 'coral_pink')); }
	parts.push(part(taperGeo([[7, y0 + 80, 0], [14, y0 + 100, 2], [16, y0 + 118, 2]], 2.6, 2, 10, 6), 'copper_green'));
	parts.push(part(lathe([[0.01, 0], [2.4, 0.4], [3.4, 4], [2.6, 5], [0.01, 5]], 10), 'gold').translate(16, y0 + 118, 2));
	for (let k = 0; k < 3; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(4 - k, 0), { x: 16, y: y0 + 126 + k * 3, z: 2, sy: 1.8 }), k % 2 ? 'glow_pale' : 'glow_teal'), 'flame', 'height')); }
	parts.push(part(taperGeo([[-7, y0 + 76, 0], [-10, y0 + 66, 6], [-8, y0 + 60, 9]], 2.4, 2, 8, 6), 'copper_green'), part(place(new THREE.CylinderGeometry(6, 6, 2, 12, 1, false, 0, Math.PI), { x: -9, y: y0 + 64, z: 10, rx: Math.PI / 2, rz: 0.3 }), 'bone_warm'));
	for (let k = 0; k < 10; k++) { const a = (k / 10) * Math.PI * 2; for (const g of tentacle([[Math.cos(a) * 12, y0 + 4, Math.sin(a) * 12], [Math.cos(a) * 22, y0 - 10, Math.sin(a) * 22], [Math.cos(a) * 34, 20, Math.sin(a) * 34], [Math.cos(a) * 52, 2, Math.sin(a) * 52]], 3, 0.6, 'copper_dark', 'teal', k % 2 ? 'glow_teal' : null)) { parts.push(anim(g, 'tentacle', (x, y) => THREE.MathUtils.clamp(1 - y / (y0 + 4), 0, 1))); } }
	return merge(parts);
}
const LIBERTY_FX = () => [{ type: 'light', pos: [16, 190, 2], color: '#5affd8', intensity: 5, radius: 600, pulse: 1.2 }, { type: 'particles', kind: 'embers', pos: [16, 184, 2], count: 50, radius: 4, height: 40, color: '#c8fff0', color2: '#2affc8', size: 3.6 }, { type: 'mist', pos: [0, 4, 0], inner: 60, outer: 130, color: '#d8ecf0', opacity: 0.45 }];

// ================================================================ 鲁尔工业区（克图格亚 · 蒸汽）：两座高炉（铆钉铁壳、热风炉、斜桥），一排焦炉透红光，一溜高砖烟囱冒黑烟，
// 出铁口流出的铁水（岩浆）沿槽流进铁罐车，铁轨与铁桁架桥穿过格子，一座圆储气柜
function ruhr() {
	const parts = [cwBase(7201, ['pebble', 'ink_light', 'mud'], ['ink_light'], 0)];
	for (const [x, z] of [[-30, -30], [20, -40]]) {
		parts.push(part(lathe([[12, 0], [16, 20], [14, 60], [10, 76], [8, 90], [0.01, 92]], 16), (c, f) => (f % 6 === 0 ? 'brass_dark' : f % 2 ? 'iron' : 'iron_light')).translate(x, 3, z));
		for (let k = 0; k < 3; k++) { parts.push(part(place(new THREE.CylinderGeometry(6, 6, 60, 12), { x: x + 22, y: 33, z: z - 10 + k * 13 }), 'brick_dark'), part(place(new THREE.SphereGeometry(6, 12, 6, 0, Math.PI * 2, 0, Math.PI / 2), { x: x + 22, y: 63, z: z - 10 + k * 13 }), 'iron')); }
		parts.push(part(beam([x, 92, z], [x - 30, 3, z + 40], 3, 3), 'iron_light'));
		parts.push(anim(part(beam([x + 10, 10, z + 10], [x + 24, 4, z + 30], 2.4, 1), 'lava'), 'lava', 1), marker('spark', x + 14, 9, z + 14), marker('smoke', x, 95, z));
	}
	for (let k = 0; k < 8; k++) { parts.push(bx(10, 14, 12, 'brick', { x: -60 + k * 11, y: 3, z: 40 }), bx(4, 4, 0.6, 'lava_hot', { x: -60 + k * 11, y: 6, z: 46.4 })); }
	for (let k = 0; k < 6; k++) { const x = -70 + k * 22, h = 80 + (k % 3) * 18; parts.push(part(place(new THREE.CylinderGeometry(3, 4.6, h, 10), { x, y: 3 + h / 2, z: 66 }), (c, f) => (Math.floor(c.y / 10) % 4 === 3 ? 'ink' : 'brick')), marker('smoke', x, 3 + h, 66)); }
	const gas = merge([part(place(new THREE.CylinderGeometry(22, 22, 40, 20), { y: 23 }), (c, f) => (f % 4 === 0 ? 'iron' : 'iron_light')), ...Array.from({ length: 12 }, (_, k) => { const a = (k / 12) * Math.PI * 2; return bx(1.4, 46, 1.4, 'ink', { x: Math.cos(a) * 23, y: 3, z: Math.sin(a) * 23 }); })]);
	parts.push(gas.translate(62, 0, 10));
	for (const z of [-4, 4]) { parts.push(bx(200, 1, 1, 'iron', { y: 3.6, z: 10 + z })); }
	for (let k = 0; k < 3; k++) { parts.push(bx(14, 7, 8, 'ink_light', { x: -30 + k * 18, y: 4, z: 10 }), anim(bx(10, 1, 6, 'lava_hot', { x: -30 + k * 18, y: 11, z: 10 }), 'lava', 1)); }
	return merge(parts);
}
const RUHR_FX = () => [{ type: 'light', pos: [-20, 20, 0], color: '#ff6a2a', intensity: 4, radius: 380, pulse: 1.8 }, { type: 'particles', kind: 'embers', pos: [-16, 8, -16], count: 80, radius: 20, height: 50, color: '#ffd08a', color2: '#ff3a1a', size: 3 }, { type: 'particles', kind: 'ash', pos: [0, 0, 0], count: 100, radius: 110, height: 140, color: '#4a4048', color2: '#2a2428', size: 4, speed: 0.4 }];

// ================================================================ 埃菲尔铁塔（格赫罗斯 · 蒸汽）：铁格构的高塔（高 230）——四条弧腿、底层大拱、两层观景台，塔身一道道斜撑；
// 塔顶的灯室是一只巨大的发红光的眼（像灯塔一样慢慢转着看），塔下一圈眼纹路灯与方尖碑
function eiffel() {
	const parts = [cwBase(7301, ['bone_warm', 'sandstone'], ['grass', 'grass_dark'], 70)];
	const legAt = (t, sx, sz) => { const w = 54 * (1 - t) ** 1.7 + 3; return [sx * w, 3 + t * 214, sz * w]; };
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) {
		const pts = []; for (let i = 0; i <= 18; i++) { pts.push(legAt(i / 18, sx, sz)); }
		parts.push(part(taperGeo(pts, 4.4, 1.2, 36, 4), 'iron'));
		for (let i = 0; i < 16; i++) { const a = legAt(i / 18, sx, sz), b = legAt((i + 1) / 18, sx, sz), c2 = legAt((i + 1) / 18, sx, -sz), d = legAt(i / 18, -sx, sz); parts.push(part(beam(a, c2, 0.5, 0.5), 'iron_light'), part(beam(b, d, 0.5, 0.5), 'iron_light')); }
	}
	for (const [t, w] of [[0.27, 0], [0.5, 0]]) { const p = legAt(t, 1, 1); parts.push(bx(p[0] * 2 + 10, 4, p[2] * 2 + 10, 'iron', { y: p[1] }), crenellation(p[0] * 2 + 10, p[2] * 2 + 10, p[1] + 4, { col: 'iron_light', h: 2, gap: 2.4 })); for (let k = 0; k < 8; k++) { parts.push(anim(bx(2, 1.6, 0.6, 'glow_gold', { x: -p[0] + k * p[0] / 3.5, y: p[1] + 1, z: p[2] + 5.4 }), 'window', 1)); } }
	for (const [sx] of [[-1], [1]]) { const arch = new THREE.TorusGeometry(34, 1.6, 4, 16, Math.PI); arch.translate(0, 3, 0); for (const r2 of [0, Math.PI / 2]) { const g = arch.clone(); g.rotateY(r2); g.translate(r2 ? 0 : 0, 0, r2 ? 0 : sx * 44); parts.push(part(g, 'iron_light')); } }
	parts.push(part(lathe([[6, 0], [8, 6], [8, 14], [0.01, 16]], 16), 'iron').translate(0, 217, 0), eye(0, 225, 7, 5, 'glow_red', { lid: 'iron', white: 'glow_pink' }), eye(0, 225, -7, 5, 'glow_red', { ry: Math.PI, lid: 'iron', white: 'glow_pink' }), bx(0.6, 14, 0.6, 'iron', { y: 233 }));
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2 + 0.4, x = Math.cos(a) * 84, z = Math.sin(a) * 84; parts.push(bx(0.8, 14, 0.8, 'ink', { x, y: 3, z }), eye(x, 18, z, 1.4, 'glow_red', { ry: -a + Math.PI / 2 })); }
	return merge(parts);
}
const EIFFEL_FX = () => [{ type: 'light', pos: [0, 226, 0], color: '#ff3a4a', intensity: 5, radius: 700, pulse: 0.4 }, { type: 'particles', kind: 'fireflies', pos: [0, 120, 0], count: 60, radius: 40, height: 100, color: '#ffc0a0', size: 3 }];

// ================================================================ 巴拿马运河（伊格 · 蒸汽）：一道三级船闸穿过格子（每级水面高一截，水会流），闸门两扇铁门，闸边的控制塔顶着鳞片铜顶，
// 一艘蒸汽船正在闸里升起，牵引机车在岸上；闸墙上一条金鳞石蛇盘成螺旋
function panama() {
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'jungle' : 'ink_light'))];
	for (let k = 0; k < 3; k++) {
		const z = -60 + k * 50, y = 3 + k * 8;
		parts.push(bx(120, 14 + k * 8, 6, 'granite', { y: 0, z: z, x: 0 }).translate(0, 0, 0));
		parts.push(bx(14, 14 + k * 8, 50, 'granite', { x: -32, z: z + 25 }), bx(14, 14 + k * 8, 50, 'granite', { x: 32, z: z + 25 }));
		parts.push(anim(bx(50, 0.6, 48, 'sea_mid', { y: y + 4, z: z + 25 }), 'water', 1));
		for (const s of [-1, 1]) { parts.push(bx(24, 14 + k * 8, 2, 'iron', { x: s * 12.5, y: 0, z: z + 2, ry: s * 0.2 })); }
		const tw = merge([bx(10, 24, 10, 'bone_warm', { y: 14 + k * 8 }), part(place(new THREE.ConeGeometry(8, 12, 4), { y: 38 + k * 8 + 6, ry: Math.PI / 4 }), (c, f) => (f % 2 ? 'copper_green' : 'gold'))]);
		parts.push(tw.translate(46, 0, z + 10));
	}
	const ship = merge([part(lathe([[0.01, -4], [8, -3], [10, 2], [10.4, 5], [0.01, 5]], 12), (c) => (c.y > 4 ? 'wood' : 'cult_red_dark')).scale(1, 1, 3.4), bx(10, 8, 22, 'bone_warm', { y: 5 }), part(place(new THREE.CylinderGeometry(2.6, 2.6, 16, 10), { y: 21, z: -4 }), 'cult_red'), marker('smoke', 0, 30, -4)]);
	parts.push(ship.translate(0, 23, 15));
	const coil = []; for (let t = 0; t <= 40; t++) { const a = t * 0.5; coil.push([-46 + Math.cos(a) * 10, 6 + t * 1.2, -30 + Math.sin(a) * 10]); }
	parts.push(part(taperGeo(coil, 3.4, 1.4, 90, 8), (c, f) => (Math.floor(f / 16) % 3 === 0 ? 'gold' : 'copper_green')));
	parts.push(bx(10, 6, 14, 'iron', { x: 54, y: 30, z: 50 }), bx(1, 1, 200, 'iron', { x: 50, y: 30, z: 0 }));
	return merge(parts);
}
const PANAMA_FX = () => [{ type: 'light', pos: [46, 60, 0], color: '#ffd76a', intensity: 2.6, radius: 320, pulse: 0.6 }, { type: 'mist', pos: [0, 30, 0], inner: 40, outer: 130, color: '#e0ece8', opacity: 0.35 }];

// ================================================================ 埃尔米塔日博物馆（克苏鲁 · 蒸汽）：冬宫的长立面（巴洛克，薄荷绿与白、两层一排排长窗、屋顶一排雕像），
// 整座宫殿往一边歪、半截沉进水里，窗里透青光，屋檐挂着海藻，庭院里一根宫柱也斜了
function hermitage() {
	const parts = [water(1), part(place(new THREE.CylinderGeometry(HEX_R * 0.5, HEX_R * 0.6, 3, 6), { y: 1.5, x: -40 }), 'granite')];
	const P = [];
	for (const [x, z, len, ry] of [[0, -30, 150, 0], [-60, 20, 80, Math.PI / 2], [60, 20, 80, Math.PI / 2]]) {
		const wing = merge([bx(len, 34, 22, 'teal'), ...[0, 1].map((f) => archedWall(len, 15, 0.8, Math.round(len / 7), 3, 11, { type: 'round', col: 'bone_warm', back: 'glow_teal', y: 2 + f * 16, z: 11.4 })), bx(len + 1, 2, 23, 'bone_warm', { y: 16 }), bx(len + 2, 3, 24, 'bone_warm', { y: 34 }), ...Array.from({ length: Math.round(len / 10) }, (_, i) => figure(-len / 2 + 5 + i * 10, 0, 8, 'bone_warm', {}).translate(0, 37, 8)), ...Array.from({ length: Math.round(len / 6) }, (_, i) => anim(part(place(new THREE.BoxGeometry(1, 6 + (i % 3) * 3, 0.4), { x: -len / 2 + 3 + i * 6, y: 31 - (i % 3) * 1.6, z: 12.4 }), 'karst_green'), 'foliage', 0.8))]);
		P.push(ROT(wing, ry + (x > 0 ? Math.PI : 0) + (x < 0 ? 0 : 0), x, z, 0));
	}
	const g = merge(P); g.rotateZ(0.09); g.rotateX(0.05); g.translate(0, -6, 0);
	parts.push(g);
	parts.push(part(place(new THREE.CylinderGeometry(4, 5, 50, 12), { x: 0, y: 22, z: 30, rz: 0.2 }), 'bone_warm'), figure(5, 30, 10, 'gold', {}).translate(0, 46, 0));
	for (let k = 0; k < 3; k++) { for (const t of tentacle([[-40 + k * 40, -2, 60], [-38 + k * 40, 16, 50], [-44 + k * 40, 24, 40]], 3, 0.6, 'teal_dark', 'teal', 'glow_teal')) { parts.push(anim(t, 'tentacle', 'height')); } }
	return merge(parts);
}
const HERM_FX = () => [{ type: 'light', pos: [0, 20, 10], color: '#4fd8bd', intensity: 3.4, radius: 340, pulse: 0.6 }, { type: 'mist', pos: [0, 4, 0], inner: 50, outer: 140, color: '#c8e0dc', opacity: 0.5 }];

// ================================================================ 牛津大学（撒托古亚 · 蒸汽）：拉德克利夫圆楼（圆鼓座、铜穹顶）+ 一圈哥特学院方庭（尖塔、钟楼），
// 屋顶结着白霜与冰挂，墙龛里塞着冬眠的蛹茧（透暖光），庭院草坪上覆着薄雪
function oxford() {
	const parts = [cwBase(7601, ['bone_warm', 'sandstone'], ['snow_shadow', 'snow'], 46)];
	parts.push(roundMasonry(26, 30, { y: 3, cols: ['sandstone', 'bone_warm'], course: 5, block: 8, seed: 7602 }));
	for (let k = 0; k < 16; k++) { const a = (k / 16) * Math.PI * 2; parts.push(fineColumn(Math.cos(a) * 27, Math.sin(a) * 27, 26, 1.2, { y: 5, col: 'bone_warm', cap: 'sandstone' })); }
	parts.push(dome(24, 33, { col: 'copper_green', ribs: 'snow', drum: 'sandstone', drumH: 8, win: 'glow_gold' }));
	for (const [x, z, len, ry] of [[0, -74, 120, 0], [-76, 0, 110, Math.PI / 2], [76, 0, 110, Math.PI / 2]]) {
		const wing = merge([bx(len, 26, 14, 'sandstone'), archedWall(len, 13, 0.8, Math.round(len / 7), 2.2, 10, { type: 'lancet', col: 'sandstone', back: 'glow_gold', y: 12, z: 7.2, mullion: true }), liteRoof(14, len, 10, 26, ['snow', 'snow_shadow'], { gable: 'sandstone', seed: 7603 + x }).rotateY(Math.PI / 2), ...Array.from({ length: Math.round(len / 14) }, (_, i) => pinnacle(-len / 2 + 7 + i * 14, 26, 7, 10, { col: 'sandstone', cap: 'snow' })), ...Array.from({ length: Math.round(len / 9) }, (_, i) => part(place(new THREE.ConeGeometry(0.8, 4 + (i % 3) * 2, 5), { x: -len / 2 + 4 + i * 9, y: 24, z: 8, rx: Math.PI }), 'ice_side'))]);
		parts.push(ROT(wing, ry + (x > 0 ? Math.PI : 0), x, z, 3));
	}
	parts.push(AT(merge([masonry(14, 60, 14, { cols: ['sandstone', 'bone_warm'], course: 5, block: 6, seed: 7604 }), archedWall(14, 12, 1, 2, 3.4, 10, { type: 'pointed', col: 'sandstone', back: 'glow_gold', y: 46, z: 7.2 }), spire(0, 60, 0, 34, 6.4, { col: 'snow_shadow', band: 'sandstone', glowTip: 'glow_gold' }), marker('bell', 0, 52, 0)]), -60, 3, -60));
	for (let k = 0; k < 6; k++) { const x = -50 + k * 20; parts.push(cbox(6, 10, 2, 'ink', { x, y: 12, z: -66, b: 0.3 }), part(wobble(place(new THREE.SphereGeometry(2.6, 8, 6), { x, y: 17, z: -65, sy: 1.6 }), 0.3, 0.3, k, 0.2), 'bone_warm'), anim(cbox(0.4, 2.4, 0.3, 'glow_gold', { x, y: 15.6, z: -63, b: 0.05 }), 'glow', 1)); }
	return merge(parts);
}
const OXFORD_FX = () => [{ type: 'light', pos: [0, 60, 0], color: '#ffd8a0', intensity: 3, radius: 340, pulse: 0.4 }, { type: 'particles', kind: 'snow', pos: [0, 0, 0], count: 180, radius: 110, height: 120, color: '#ffffff', size: 3, speed: 0.5 }];

// ================================================================ 金门大桥（伊塔库亚 · 蒸汽）：跨过整格海面的悬索桥——两座朱红桥塔（高 165，两道横梁），主缆垂成弧线、一根根吊索，
// 桥面上的车道与灯；塔顶插着长风幡与鸟羽；海面上缠着一层浓雾
function goldenGate() {
	const parts = [water()];
	const deckY = 40;
	parts.push(bx(14, 3, 231, 'cult_red_dark', { y: deckY }), bx(14, 0.6, 231, 'ink', { y: deckY + 3 }));
	for (let k = 0; k < 20; k++) { parts.push(bx(0.6, 6, 0.6, 'iron', { x: 7, y: deckY + 3, z: -110 + k * 11.6 }), anim(bx(1, 1.4, 1, 'glow_gold', { x: 7, y: deckY + 9, z: -110 + k * 11.6 }), 'flame', 0.2)); }
	for (const z of [-56, 56]) {
		for (const x of [-7, 7]) { parts.push(part(place(new THREE.BoxGeometry(5, 165, 6, 1, 8, 1), { x, y: 82.5 - 5, z }), (c, f) => (Math.floor(c.y / 20) % 3 === 2 ? 'cult_red_dark' : 'cult_red'))); }
		for (const y of [60, 110, 150]) { parts.push(bx(19, 6, 6, 'cult_red', { y, z })); }
		parts.push(bx(1, 30, 1, 'ink', { y: 160, z: z }));
		const cloth = new THREE.BoxGeometry(26, 3, 0.3, 12, 1, 1); const p = cloth.attributes.position; for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 0.4) * 2); p.setY(i, p.getY(i) - (p.getX(i) + 13) * 0.1); }
		cloth.rotateY(Math.PI / 2); cloth.translate(0, 186, z + 13.4); parts.push(anim(part(cloth, (c, f) => (f % 6 < 3 ? 'civ' : 'ice_side')), 'cloth', (x, y, zz) => THREE.MathUtils.clamp((zz - z) / 26, 0, 1)));
		for (let k = 0; k < 5; k++) { parts.push(anim(part(place(new THREE.ConeGeometry(0.8, 7, 4), { x: (k - 2) * 1.4, y: 192, z, rz: (k - 2) * 0.3, sz: 0.3 }), 'bone_warm'), 'cloth', 0.5)); }
	}
	for (const x of [-7, 7]) {
		const cable = []; for (let t = 0; t <= 30; t++) { const z = -115 + t * (230 / 30); const zz = Math.abs(z); const y = zz > 56 ? 155 - (zz - 56) * 1.8 : deckY + 6 + (zz / 56) ** 2 * 109; cable.push([x, y, z]); }
		parts.push(part(taperGeo(cable, 1, 1, 60, 5), 'cult_red_dark'));
		for (let t = 2; t < 29; t++) { const [cx, cy, cz] = cable[t]; parts.push(bx(0.3, cy - deckY - 3, 0.3, 'cult_red_dark', { x: cx, y: deckY + 3, z: cz })); }
	}
	return merge(parts);
}
const GATE_FX = () => [{ type: 'mist', pos: [0, 20, 0], inner: 10, outer: 140, color: '#eef2f6', opacity: 0.6 }, { type: 'particles', kind: 'leaves', pos: [0, 100, 0], count: 40, radius: 60, height: 100, color: '#ffffff', color2: '#c8e0f0', size: 3.4, speed: 1.6 }, { type: 'light', pos: [0, 120, 0], color: '#c8e8ff', intensity: 2.4, radius: 380 }];

// ================================================================ 莫斯科大剧院（哈斯塔 · 蒸汽）：新古典大剧院——八根巨柱的门廊、三角山花、山花上一辆金色驷马车，奶黄色立面一排排长窗，
// 柱间垂着黄色帷幔，门楣上一张白面具，门前台阶与灯柱；侧面是戏迷的街屋
function bolshoi() {
	const parts = [cwBase(7901, ['bone_warm', 'granite'], ['marble_shade', 'bone_warm'], 0)];
	parts.push(bx(80, 46, 64, 'yellow_silk', { y: 3, z: -16 }), bx(82, 4, 66, 'bone_warm', { y: 49, z: -16 }), liteRoof(64, 80, 14, 53, ['copper_green', 'copper_dark'], { gable: 'yellow_silk', seed: 7902 }).rotateY(Math.PI / 2).translate(0, 0, -16));
	for (let f = 0; f < 2; f++) { for (const s of [-1, 1]) { parts.push(archedWall(64, 18, 0.8, 7, 3, 12, { type: 'round', col: 'yellow_silk', back: 'glow_gold', y: 6 + f * 22, x: s * 40.4, z: -16, ry: s * Math.PI / 2 })); } }
	for (let i = 0; i < 8; i++) { parts.push(fineColumn(-30 + i * 8.6, 22, 40, 2.4, { y: 6, col: 'bone_warm', cap: 'yellow_dark' })); }
	parts.push(cbox(74, 4, 20, 'bone_warm', { y: 3, z: 22, b: 0.4 }), cbox(76, 4, 22, 'bone_warm', { y: 46, z: 22, b: 0.4 }));
	const ped = new THREE.Shape(); ped.moveTo(-38, 0); ped.lineTo(38, 0); ped.lineTo(0, 16); ped.lineTo(-38, 0);
	const pg = new THREE.ExtrudeGeometry(ped, { depth: 20, bevelEnabled: false }); pg.translate(0, 50, 12);
	parts.push(part(pg, 'bone_warm'));
	const q = merge([bx(10, 3, 6, 'gold', { y: 0 }), ...[-3, -1, 1, 3].map((x) => part(wobble(place(new THREE.SphereGeometry(1.8, 6, 5), { x, y: 4.4, z: 3, sz: 1.8 }), 0.2, 0.3, x, 0.3), 'gold')), figure(0, -2, 8, 'gold', {}).translate(0, 3, 0)]);
	parts.push(q.translate(0, 66, 22));
	for (let i = 0; i < 7; i++) { const c = new THREE.BoxGeometry(6, 26, 0.3, 3, 6, 1); const p = c.attributes.position; for (let k = 0; k < p.count; k++) { p.setZ(k, Math.sin(p.getX(k) * 1.2) * 0.6); } parts.push(anim(part(place(c, { x: -25.7 + i * 8.6, y: 30, z: 18 }), (cc, f) => (f % 6 < 2 ? 'yellow_dark' : 'yellow_silk')), 'cloth', 'height')); }
	parts.push(part(place(new THREE.SphereGeometry(5, 12, 8, 0, Math.PI * 2, 0, Math.PI / 2), { y: 44, z: 31, rx: Math.PI / 2, sy: 0.5 }), 'bone_warm'));
	parts.push(stoneSteps(60, 4, 1.2, 2.4, 33, { y: 0, cols: ['marble', 'marble_shade'] }));
	for (const x of [-40, 40]) { parts.push(bx(1, 18, 1, 'ink', { x, y: 3, z: 44 }), anim(bx(2.4, 3, 2.4, 'glow_yellow', { x, y: 21, z: 44 }), 'flame', 0.3)); }
	parts.push(rowHouse(26, 16, 3, { seed: 7903, shop: true }).rotateY(Math.PI / 2).translate(-74, 0, 30), rowHouse(26, 16, 3, { seed: 7904, shop: true }).rotateY(-Math.PI / 2).translate(74, 0, 30));
	return merge(parts);
}
const BOLSHOI_FX = () => [{ type: 'light', pos: [0, 30, 40], color: '#ffe066', intensity: 3.4, radius: 340, pulse: 0.8 }, { type: 'particles', kind: 'motes', pos: [0, 10, 40], count: 50, radius: 50, height: 40, color: '#ffe8a0', size: 2.6 }];

export const CW_STEAM = [
	CW('BigBen', bigBen, BEN_FX),
	CW('StatueOfLiberty', liberty, LIBERTY_FX),
	CW('RuhrValley', ruhr, RUHR_FX),
	CW('EiffelTower', eiffel, EIFFEL_FX),
	CW('PanamaCanal', panama, PANAMA_FX),
	CW('Hermitage', hermitage, HERM_FX),
	CW('OxfordUniversity', oxford, OXFORD_FX),
	CW('GoldenGateBridge', goldenGate, GATE_FX),
	CW('BolshoiTheatre', bolshoi, BOLSHOI_FX),
];
