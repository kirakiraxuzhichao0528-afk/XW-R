// 内城民居（地图美术重做 R-3）：远古三种（按气候带：沙漠土坯 · 雨林沼泽高脚 · 苔原雪地原木草皮）与古典七种；西幻，咩咩配色。
// 渲染器按城所在地形与时代挑（MapModels.csv 的 House 行），按人口撒在内城格里；一栋 25 ~ 40 厘米见方，门朝 +Z，窗是暖光（窗光标记），烟囱冒烟。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo } from './relics.mjs';
import { cbox } from './detail.mjs';
import { dome, archedWall, pinnacle } from './gothic.mjs';
import { bx, liteRoof, liteWindow, liteTower, rowHouse } from './city.mjs';

// ---------------------------------------------------------------- 远古
// 沙漠 · 土坯屋（摩尔式）：两层白灰土坯方屋、平顶女儿墙、屋顶一座小白穹顶，马蹄拱门、木格窗、墙上伸出的木椽，门口陶罐
function adobe() {
	const parts = [bx(26, 12, 20, 'bone_warm'), bx(16, 8, 14, 'adobe_light', { y: 12, x: -4, z: -2 }), bx(27, 1.4, 21, 'adobe', { y: 12 }), bx(17, 1.2, 15, 'adobe', { y: 20, x: -4, z: -2 })];
	for (let k = 0; k < 6; k++) { parts.push(bx(1, 1, 3, 'wood_dark', { x: -11 + k * 4.4, y: 10, z: 11 })); }
	parts.push(archedWall(8, 9, 0.8, 1, 4.4, 7.4, { type: 'pointed', col: 'bone_warm', back: 'ink', x: 4, z: 10.2 }), liteWindow(-6, 4, 10, 3, 3.4), liteWindow(-4, 14, 5.2, 2.6, 3));
	parts.push(dome(3.6, 21.2, { col: 'bone_warm', ribs: null, drumH: 0, finial: 'gold', seg: 12 }).translate(-4, 0, -2));
	parts.push(part(lathe([[0.01, 0], [2, 0.5], [2.4, 3], [1.2, 4.6], [0.01, 4.8]], 8), 'terracotta').translate(10, 0, 13), marker('smoke', 6, 21, -6));
	return merge(parts);
}
// 雨林 / 沼泽 · 高脚屋：木桩上的竹木屋、陡长的茅草顶、前廊与梯子，桩下浅水
function stilt() {
	const parts = [];
	for (const x of [-12, 0, 12]) { for (const z of [-9, 9]) { parts.push(bx(1.6, 12, 1.6, 'wood_dark', { x, z })); } }
	parts.push(bx(30, 1.4, 24, 'wood', { y: 12 }), bx(24, 9, 16, 'wood', { y: 13.4, z: -2 }));
	for (let k = 0; k < 8; k++) { parts.push(bx(0.6, 9, 0.6, 'wood_dark', { x: -11 + k * 3.2, y: 13.4, z: 6.2 })); }
	parts.push(liteRoof(28, 22, 16, 22.4, ['thatch', 'thatch_dark'], { over: 2.6, gable: 'wood', seed: 4101 }).translate(0, 0, -2));
	parts.push(bx(4, 6, 0.6, 'ink', { y: 13.4, z: 6.2 }), liteWindow(-7, 16, 6, 2.6, 2.6), liteWindow(7, 16, 6, 2.6, 2.6));
	for (let k = 0; k < 5; k++) { parts.push(bx(4, 0.5, 0.5, 'wood', { y: k * 2.6, z: 13 + k * 0.6 })); }
	parts.push(part(beam([-2, 0, 15.6], [-2, 13, 12], 0.6, 0.6), 'wood_dark'), part(beam([2, 0, 15.6], [2, 13, 12], 0.6, 0.6), 'wood_dark'), marker('smoke', 0, 38, -2));
	return merge(parts);
}
// 苔原 / 雪地 · 原木草皮屋：一层半原木屋（原木交叉出头）、草皮顶上积雪、石砌烟囱冒烟、门口柴堆
function logSod() {
	const parts = [];
	for (let k = 0; k < 6; k++) { for (const [w, ox, oz, ry] of [[26, 0, 9, 0], [26, 0, -9, 0], [22, 12, 0, Math.PI / 2], [22, -12, 0, Math.PI / 2]]) { parts.push(part(place(new THREE.CylinderGeometry(1.2, 1.2, w + 3, 7), { x: ox, y: 1.2 + k * 2.2, z: oz, rz: Math.PI / 2, ry }), k % 2 ? 'wood' : 'wood_dark')); } }
	parts.push(liteRoof(22, 30, 11, 13.2, ['sod', 'sod_dark'], { over: 2.4, gable: 'wood', seed: 4201 }).rotateY(Math.PI / 2));
	parts.push(bx(32, 1.2, 4, 'snow', { y: 22, z: 4 }), bx(32, 1.2, 4, 'snow', { y: 22, z: -4 }));
	parts.push(bx(4, 7, 0.6, 'wood_dark', { z: 9.8 }), liteWindow(7, 5, 9.6, 2.6, 2.6));
	parts.push(bx(4, 14, 4, 'granite', { x: -9, y: 12, z: -4 }), marker('smoke', -9, 27, -4));
	for (let row = 0; row < 3; row++) { for (let k = 0; k < 4 - row; k++) { parts.push(part(place(new THREE.CylinderGeometry(1, 1, 8, 6), { x: 10 + (k - 1.5 + row / 2) * 2, y: 1 + row * 1.8, z: 13, rz: Math.PI / 2, ry: Math.PI / 2 }), 'log_end')); } }
	return merge(parts);
}

// ---------------------------------------------------------------- 古典
// 草原 / 泛滥平原 · 木骨街屋（三层、上层外挑、山墙朝街、店招）与窄高石楼（四层、尖窗、小尖顶）
const domus = () => rowHouse(14, 16, 2, { seed: 4301, shop: true, style: 'timber', fh: 8 });
const insula = () => rowHouse(11, 14, 3, { seed: 4302, style: 'timber', fh: 8, tower: true });
// 平原 · 石砌庄园：两层石屋、一座塔楼、矮院墙、院门、红叶树
function villa() {
	const parts = [rowHouse(22, 14, 1, { seed: 4401, style: 'stone', roofCols: ['cult_red', 'cult_red_dark'], fh: 9 }).translate(-4, 0, -4), liteTower(30, 4.4, { seed: 4402 }).translate(10, 0, -8)];
	for (const [x, z, len, ry] of [[0, 12, 34, 0], [-17, 2, 20, Math.PI / 2], [17, 2, 20, Math.PI / 2]]) { parts.push(bx(len, 4, 1.6, 'granite', { x, z, ry })); }
	parts.push(part(taperGeo([[12, 0, 8], [12, 10, 8], [11, 15, 8]], 1.2, 0.6, 6, 5), 'wood_dark'));
	for (let k = 0; k < 4; k++) { parts.push(anim(part(wobble(place(ico(4, 1), { x: 12 + Math.cos(k * 1.6) * 2, y: 16 + (k % 2) * 2, z: 8 + Math.sin(k * 1.6) * 2, sy: 0.8 }), 0.4, 0.2, k, 0.3), k % 2 ? 'cult_red' : 'cult_red_dark'), 'foliage', 0.6)); }
	return merge(parts);
}
// 沙漠 · 摩尔式院落：一圈两层白墙围着内院（院中水池、棕榈），一角一座方塔（马蹄拱窗、小穹顶）
function courtyard() {
	const parts = [];
	for (const [x, z, w, d] of [[0, -11, 30, 8], [0, 11, 30, 6], [-12, 0, 6, 16], [12, 0, 6, 16]]) { parts.push(bx(w, 16, d, 'bone_warm', { x, z }), bx(w + 0.6, 1.2, d + 0.6, 'adobe', { x, y: 16, z })); }
	parts.push(archedWall(30, 9, 0.8, 4, 3, 7, { type: 'pointed', col: 'bone_warm', back: 'glow_gold', z: 14.2, y: 6 }), archedWall(8, 10, 0.8, 1, 4, 8, { type: 'pointed', col: 'bone_warm', back: 'ink', z: 14.2 }));
	parts.push(anim(bx(10, 0.6, 8, 'pool', { y: 0.6 }), 'water', 1));
	parts.push(bx(9, 30, 9, 'bone_warm', { x: 12, z: -11 }), archedWall(9, 6, 0.8, 2, 2, 5, { type: 'pointed', col: 'bone_warm', back: 'glow_gold', x: 12, y: 22, z: -6.4 }), dome(3.6, 30, { col: 'glaze_blue', ribs: null, drumH: 0, finial: 'gold', seg: 12 }).translate(12, 0, -11), marker('smoke', -10, 18, -10));
	parts.push(part(taperGeo([[-4, 0, 2], [-3, 12, 2], [-2, 22, 3]], 0.9, 0.6, 6, 5), 'palm_trunk'));
	for (let k = 0; k < 7; k++) { const a = (k / 7) * Math.PI * 2; parts.push(anim(part(taperGeo([[-2, 23, 3], [-2 + Math.cos(a) * 4, 24, 3 + Math.sin(a) * 4], [-2 + Math.cos(a) * 8, 20, 3 + Math.sin(a) * 8]], 1, 0.2, 5, 3), 'palm'), 'foliage', 1)); }
	return merge(parts);
}
// 雨林 / 沼泽 · 高脚长屋（两层高脚、马鞍形高翘的长屋顶、雕花山墙）
function dongSon() {
	const parts = [];
	for (const x of [-16, -6, 6, 16]) { for (const z of [-8, 8]) { parts.push(bx(1.8, 14, 1.8, 'wood_dark', { x, z })); } }
	parts.push(bx(40, 1.4, 22, 'wood', { y: 14 }), bx(34, 10, 16, 'wood', { y: 15.4 }));
	for (let k = 0; k < 10; k++) { parts.push(bx(0.6, 10, 0.6, 'wood_dark', { x: -15 + k * 3.4, y: 15.4, z: 8.2 })); }
	const saddle = new THREE.CylinderGeometry(16, 16, 46, 20, 1, true, Math.PI * 0.62, Math.PI * 0.76);
	saddle.rotateZ(Math.PI / 2); saddle.scale(1, 1, 1);
	const p = saddle.attributes.position;
	for (let i = 0; i < p.count; i++) { const x = p.getX(i); p.setY(i, p.getY(i) + (x / 23) ** 2 * 10); }
	saddle.translate(0, 14, 0);
	parts.push(part(saddle, (c, f) => (f % 2 ? 'thatch' : 'thatch_dark')));
	for (const s of [-1, 1]) { parts.push(part(taperGeo([[s * 22, 34, 0], [s * 26, 40, 0], [s * 27, 44, 0]], 1, 0.3, 6, 4), 'wood_dark')); }
	parts.push(liteWindow(-8, 18, 8, 3, 3), liteWindow(8, 18, 8, 3, 3), marker('smoke', 0, 34, 0));
	return merge(parts);
}
// 苔原 / 雪地 · 石圆屋（石墙、茅草圆锥顶）与石塔屋（干砌石圆塔、往上收）
function roundhouse() {
	const parts = [part(place(new THREE.CylinderGeometry(14, 15, 10, 16), { y: 5 }), (c, f) => (f % 3 ? 'granite' : 'granite_dark')), part(place(new THREE.ConeGeometry(18, 18, 16), { y: 19 }), (c, f) => (f % 2 ? 'thatch' : 'thatch_dark')), part(place(new THREE.TorusGeometry(17, 0.8, 3, 16), { y: 10.4, rx: Math.PI / 2 }), 'snow')];
	parts.push(bx(4, 7, 1, 'wood_dark', { z: 14.6 }), marker('smoke', 0, 29, 0));
	return merge(parts);
}
function broch() {
	const parts = [part(lathe([[13, 0], [12, 12], [10, 26], [10.4, 30], [0.01, 30]], 16), (c, f) => (Math.floor(c.y / 3.4) % 2 ? 'granite' : 'granite_dark'))];
	parts.push(bx(3.4, 6, 1, 'ink', { z: 12.6 }), liteWindow(0, 16, 11, 2, 3), part(place(new THREE.TorusGeometry(11, 0.8, 3, 16), { y: 30.2, rx: Math.PI / 2 }), 'snow'), marker('smoke', 0, 31, 0));
	return merge(parts);
}

export const HOUSES = [
	{ name: 'Prim_House_Adobe', build: adobe },
	{ name: 'Prim_House_Stilt', build: stilt },
	{ name: 'Prim_House_LogSod', build: logSod },
];
export const HOUSES_CLASSICAL_NEW = [
	{ name: 'Prim_House_Domus', build: domus },
	{ name: 'Prim_House_Insula', build: insula },
	{ name: 'Prim_House_Villa', build: villa },
	{ name: 'Prim_House_Courtyard', build: courtyard },
	{ name: 'Prim_House_DongSon', build: dongSon },
	{ name: 'Prim_House_Roundhouse', build: roundhouse },
	{ name: 'Prim_House_Broch', build: broch },
];
