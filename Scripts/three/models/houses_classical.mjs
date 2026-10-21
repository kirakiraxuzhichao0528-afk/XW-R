// 古典民居（低模地图美术 M-8 B-3；美术总纲第四节甲「气候带」× 第四节乙「古典：规整对称、石材为主」）。
// 约定同 houses.mjs：宽约 30 厘米、门朝 +Z、原点在占地中心底部；按气候在 MapModels.csv 的 House 行挑（Era = Classical）。
import { THREE, part, place, merge, wobble, beam, rng } from '../lib.mjs';
import { tufts } from './groups.mjs';

const box = (w, h, d, t, col) => part(place(new THREE.BoxGeometry(w, h, d), t), col);
const post = (x, z, h, rr, col, y0 = 0) => part(place(new THREE.CylinderGeometry(rr * 0.85, rr, h, 6), { x, y: y0 + h / 2, z }), col);

// 四坡瓦顶（棱台）：底边 w × d，顶上一块小平顶（topCol：罗马合院的天井口用 window）
function hipped(w, d, rise, y, top = 0.3, topCol = 'ochre_dark') {
	const g = new THREE.CylinderGeometry(top, 1, rise, 4, 1);
	g.rotateY(Math.PI / 4);
	place(g, { y: y + rise / 2, sx: w / Math.SQRT2, sz: d / Math.SQRT2 });
	return part(g, (c, f) => (c.y > y + rise - 0.05 ? topCol : f % 2 ? 'ochre' : 'ochre_dark'));
}

// 两坡瓦顶：屋脊沿 Z，两头山墙 endCol
function tiled(w, len, rise, y, endCol) {
	const shape = new THREE.Shape([new THREE.Vector2(-w / 2, 0), new THREE.Vector2(w / 2, 0), new THREE.Vector2(0, rise)]);
	const g = new THREE.ExtrudeGeometry(shape, { depth: len, bevelEnabled: false, steps: Math.max(1, Math.round(len / 3)) });
	g.translate(0, y, -len / 2);
	return part(g, (c) => (Math.abs(c.z) > len / 2 - 0.3 ? endCol : Math.floor((c.z + 200) / 3) % 2 ? 'ochre' : 'ochre_dark'));
}

// ---------- 温带 A：罗马合院（domus）—— 抹灰墙、红色墙裙，四坡红瓦顶中间留天井口，门口两根壁柱 ----------
function domus() {
	const r = rng(951);
	const W = 30, D = 24, H = 10;
	const parts = [box(W, H, D, { y: H / 2 }, 'adobe_light'), box(W + 0.6, 2.4, D + 0.6, { y: 1.2 }, 'ochre_dark')];
	parts.push(box(W + 1, 1, D + 1, { y: H - 0.5 }, 'chalk_shade'));
	parts.push(hipped(W + 4, D + 4, 6, H, 0.32, 'window'));
	parts.push(box(4.4, 7, 0.6, { y: 3.5, z: D / 2 + 0.3 }, 'door'));
	for (const x of [-3.4, 3.4]) { parts.push(box(1.4, 8.4, 1, { x, y: 4.2, z: D / 2 + 0.5 }, 'chalk')); }
	parts.push(box(8.4, 1.2, 1.4, { y: 8.8, z: D / 2 + 0.6 }, 'chalk'));
	for (const x of [-10, 10]) { parts.push(box(2, 1.6, 0.4, { x, y: 7.4, z: D / 2 + 0.2 }, 'window')); }   // 高窗
	parts.push(...tufts(r, 0, D / 2 + 3, 9, 4, 3, ['grass', 'grass_dark']));
	return merge(parts);
}

// ---------- 温带 B：两层的街屋（小型 insula）—— 一楼临街铺面（敞口 + 文明色布篷），二楼木阳台，低坡瓦顶 ----------
function insula() {
	const W = 24, D = 18;
	const parts = [box(W, 9, D, { y: 4.5 }, 'adobe_light'), box(W, 8, D, { y: 13 }, 'chalk_shade'), box(W + 0.8, 0.8, D + 0.8, { y: 9 }, 'ochre_dark')];
	parts.push(hipped(W + 3, D + 3, 4.5, 17, 0.25));
	parts.push(box(11, 6.4, 0.6, { x: -4, y: 3.2, z: D / 2 + 0.3 }, 'window'));   // 铺面敞口
	parts.push(box(3.8, 6.4, 0.6, { x: 7.5, y: 3.2, z: D / 2 + 0.3 }, 'door'));
	parts.push(box(13, 0.5, 4, { x: -4, y: 7, z: D / 2 + 2, rx: 0.25 }, 'civ'));
	parts.push(box(1, 2, 2, { x: -8, y: 1, z: D / 2 + 1.5 }, 'ochre'), box(2.2, 1.6, 2, { x: -5, y: 0.8, z: D / 2 + 1.5 }, 'wood'));   // 铺前的罐与箱
	parts.push(box(W - 2, 0.8, 3, { y: 10, z: D / 2 + 1.5 }, 'wood'));             // 阳台
	parts.push(box(W - 2, 1.8, 0.4, { y: 11.3, z: D / 2 + 2.8 }, 'wood_dark'));
	for (const x of [-8, 0, 8]) { parts.push(box(2.4, 3, 0.4, { x, y: 13.4, z: D / 2 + 0.2 }, 'window')); }
	return merge(parts);
}

// ---------- 平原：乡村庄园农舍（villa rustica）—— L 形瓦顶房、正面木柱廊，一圈矮院墙，院里草垛 ----------
function villa() {
	const r = rng(953);
	const parts = [box(28, 9, 12, { y: 4.5, z: -5 }, 'adobe_light'), box(11, 8, 12, { x: 8.5, y: 4, z: 7 }, 'adobe')];
	const main = tiled(15, 31, 5, 9, 'adobe_light');
	main.rotateY(Math.PI / 2);
	parts.push(place(main, { z: -5 }));
	parts.push(place(tiled(14, 13, 4.4, 8, 'adobe'), { x: 8.5, z: 7 }));
	for (const x of [-12, -7, -2]) { parts.push(post(x, 2.6, 8, 0.7, 'wood_dark')); }   // 柱廊
	parts.push(box(14, 0.8, 4, { x: -7, y: 8.4, z: 2.2, rx: -0.15 }, 'ochre'));
	parts.push(box(4, 6.5, 0.6, { x: -7, y: 3.25, z: 1.2 }, 'door'));
	for (const [w, d, x, z] of [[1.2, 12, -15, 7], [12, 1.2, -9, 13]]) { parts.push(box(w, 3.4, d, { x, y: 1.7, z }, 'stone')); }   // 矮院墙
	parts.push(part(wobble(place(new THREE.ConeGeometry(3.6, 6, 7), { x: -8, y: 3, z: 8 }), 0.4, 0.3, 953, 0.2), 'thatch'));
	parts.push(...tufts(r, 0, 10, 18, 4, 3, ['dry_grass', 'grass']));
	return merge(parts);
}

// ---------- 荒漠：土坯合院（杜拉欧罗普斯）—— 后屋两层、两厢一层，前面矮墙开门，围着一方院子；平顶、女儿墙，屋顶晒台搭布篷 ----------
function courtyard() {
	const parts = [];
	const wall = (w, h, d, t, seed) => part(wobble(place(new THREE.BoxGeometry(w, h, d, 3, 2, 3), t), 0.4, 0.15, seed, 0.15), (c) => (c.y > t.y + h / 2 - 0.3 ? 'adobe_light' : 'adobe'));
	parts.push(wall(30, 18, 10, { y: 9, z: -8 }, 961));
	for (const x of [-11, 11]) { parts.push(wall(8, 10, 13, { x, y: 5, z: 3.5 }, 962 + x)); }
	parts.push(wall(14, 6, 1.6, { y: 3, z: 9.2 }, 965));
	parts.push(box(4, 5, 0.6, { y: 2.5, z: 10.1 }, 'door'));
	parts.push(box(13, 0.2, 13, { y: 0.15, z: 2.6 }, 'sand_dark'));   // 院子
	for (const [w, d, x, y, z] of [[30, 1.2, 0, 18.8, -3.4], [30, 1.2, 0, 18.8, -12.6], [1.2, 10, -14.4, 18.8, -8], [1.2, 10, 14.4, 18.8, -8]]) { parts.push(box(w, 1.6, d, { x, y, z }, 'adobe_dark')); }
	for (const x of [-11, 11]) { parts.push(box(8.6, 1.2, 13.6, { x, y: 10.6, z: 3.5 }, 'adobe_dark')); }
	for (const [x, z] of [[-6, -10], [2, -10], [-6, -5], [2, -5]]) { parts.push(post(x, z, 5, 0.4, 'wood_dark', 18)); }   // 晒台布篷
	parts.push(box(9, 0.4, 6, { x: -2, y: 23, z: -7.5 }, 'felt'));
	for (let i = 0; i < 4; i++) { parts.push(part(place(new THREE.CylinderGeometry(0.6, 0.6, 2.6, 5), { x: -9 + i * 6, y: 14, z: -2.6, rx: Math.PI / 2 }), 'wood_dark')); }   // 梁头
	for (const x of [-7, 7]) { parts.push(box(2.4, 3, 0.5, { x, y: 13.5, z: -2.8 }, 'window')); }
	const jar = new THREE.LatheGeometry([[0, 0], [1.2, 0.2], [1.8, 2], [1.4, 3.6], [0.8, 4.2], [0, 4.2]].map(([a, b]) => new THREE.Vector2(a, b)), 7);
	parts.push(part(place(jar, { x: 3, z: 4 }), 'ochre'));
	return merge(parts);
}

// ---------- 热带：东山干栏屋 —— 铜鼓上刻的那种：木桩架高、两头高高翘起的船形大屋顶，屋脊两端立鸟 ----------
function dongSon() {
	const parts = [];
	for (const x of [-9, -3, 3, 9]) { for (const z of [-6, 6]) { parts.push(post(x, z, 10, 1, 'wood_dark')); } }
	parts.push(box(26, 1.6, 16, { y: 10.8 }, 'wood'));
	parts.push(part(new THREE.BoxGeometry(20, 6, 12, 10, 1, 6).translate(0, 14.6, 0), (c) => (Math.floor((c.x + c.z + 40) / 2) % 2 ? 'thatch_dark' : 'wood')));
	// 船形顶：一块薄板沿 X 弯成马鞍，两头往上翘
	const roof = new THREE.BoxGeometry(40, 1, 24, 14, 1, 6);
	const p = roof.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const u = p.getX(i) / 20, v = p.getZ(i) / 12;
		p.setY(i, p.getY(i) + 17.6 + 8.5 * (1 - Math.abs(v)) + 9 * u * u * u * u);
		p.setZ(i, p.getZ(i) * (1 - 0.3 * u * u));
	}
	parts.push(part(roof, (c, f) => (f % 4 === 0 ? 'thatch_dark' : 'thatch')));
	for (const x of [-10, 10]) {   // 山墙三角
		const g = new THREE.ExtrudeGeometry(new THREE.Shape([new THREE.Vector2(-6, 0), new THREE.Vector2(6, 0), new THREE.Vector2(0, 8.4)]), { depth: 0.8, bevelEnabled: false });
		g.rotateY(Math.PI / 2);
		parts.push(part(place(g, { x: x - 0.4, y: 17.6 }), 'wood_dark'));
	}
	for (const s of [-1, 1]) {   // 屋脊两头的鸟
		parts.push(part(place(new THREE.ConeGeometry(0.9, 4, 4), { x: s * 20.6, y: 36.8, rz: s * 1.1 }), 'chalk'));
		parts.push(box(0.6, 2.4, 0.6, { x: s * 20.2, y: 35.6 }, 'wood_dark'));
	}
	parts.push(box(5, 6, 0.6, { y: 14.6, z: 6.3 }, 'door'));
	for (const dx of [-2.4, 2.4]) { parts.push(part(beam([dx, 0, 16], [dx, 11, 8.2], 0.8, 0.8), 'wood')); }
	for (let k = 1; k < 4; k++) { const t = k / 4; parts.push(part(beam([-2.4, 11 * t, 16 - 7.8 * t], [2.4, 11 * t, 16 - 7.8 * t], 0.6, 0.6), 'wood')); }
	return merge(parts);
}

// ---------- 寒带 A：石砌圆屋（设得兰 Old Scatness）—— 干砌石墙，锥形茅草顶，顶上压一圈系绳的石头；石砌门道 ----------
function roundhouse() {
	const r = rng(971);
	const wall = wobble(new THREE.CylinderGeometry(12, 12.8, 7, 14, 2), 0.5, 0.2, 971, 0.1);
	const parts = [part(place(wall, { y: 3.5 }), (c, f) => (f % 3 === 0 ? 'granite' : 'stone'))];
	parts.push(part(wobble(place(new THREE.ConeGeometry(15, 13, 14, 2), { y: 13.5 }), 0.5, 0.2, 972, 0.2), (c, f) => (f % 4 === 0 ? 'thatch_dark' : 'thatch')));
	for (let k = 0; k < 8; k++) {   // 系绳的压顶石
		const a = (k / 8) * Math.PI * 2 + 0.2, x = Math.sin(a) * 13.6, z = Math.cos(a) * 13.6;
		parts.push(part(beam([0, 19.6, 0], [x * 0.98, 8.6, z * 0.98], 0.4, 0.4), 'wood_dark'));
		parts.push(part(wobble(place(new THREE.IcosahedronGeometry(1.4, 0), { x, y: 7.6, z }), 0.3, 0.3, 973 + k, 0.2), 'granite'));
	}
	parts.push(box(6, 6, 5, { y: 3, z: 13.4 }, 'stone'), box(3, 4.6, 0.6, { y: 2.3, z: 16 }, 'door'), box(7, 1.2, 6, { y: 6.6, z: 13.4 }, 'granite'));
	parts.push(...tufts(r, 0, 0, 20, 5, 4, ['moss', 'moss_dark']));
	return merge(parts);
}

// ---------- 寒带 B：布罗赫石塔（Mousa）—— 下宽上窄的双层干砌石圆塔，一道低门、门上一列小窗洞；旁边靠一间草顶小屋 ----------
function broch() {
	const prof = [[0, 0], [13.6, 0], [13.1, 5], [11.8, 13], [10.8, 21], [11.2, 26], [8.8, 26], [8.8, 23.6], [0, 23.6]].map(([a, b]) => new THREE.Vector2(a, b));
	const tower = wobble(new THREE.LatheGeometry(prof, 14), 0.4, 0.25, 981, 0.1);
	const parts = [part(tower, (c, f) => (c.y > 25.9 ? 'granite_dark' : f % 3 === 0 ? 'granite' : 'stone'))];
	parts.push(box(3, 5, 0.8, { y: 2.5, z: 13.3 }, 'door'));
	for (const y of [9, 14, 19]) { parts.push(box(1.6, 2.4, 0.8, { y, z: 12.6 - (y - 9) * 0.14 }, 'window')); }
	parts.push(box(10, 6, 8, { x: 17, y: 3, z: 4 }, 'stone'));
	const lean = place(new THREE.BoxGeometry(11, 1.2, 9.6), { x: 16.6, y: 7, z: 4, rz: 0.35 });
	parts.push(part(wobble(lean, 0.3, 0.3, 982, 0.2), 'thatch'));
	parts.push(box(2.6, 4, 0.6, { x: 18, y: 2, z: 8.3 }, 'door'));
	return merge(parts);
}

export const HOUSES_CLASSICAL = [
	{ name: 'Prim_House_Domus', build: domus },
	{ name: 'Prim_House_Insula', build: insula },
	{ name: 'Prim_House_Villa', build: villa },
	{ name: 'Prim_House_Courtyard', build: courtyard },
	{ name: 'Prim_House_DongSon', build: dongSon },
	{ name: 'Prim_House_Roundhouse', build: roundhouse },
	{ name: 'Prim_House_Broch', build: broch },
];
