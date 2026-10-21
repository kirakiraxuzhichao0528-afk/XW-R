// 改良与状态（低模地图美术 M-8 B-4；美术总纲第四节甲乙：远古、古典共用一件，蒸汽时代 3d-9 再出新样子；神的特色按第四节丙的母题，保留被替换那种的轮廓）。
// 原点在格心、底部贴地（渔村、祭潮渔场：y = 0 是水面），Y 朝上；单位厘米。渲染器摆在格心、按格子编号转 60° 的倍数，所以每件从哪个方向看都要成立。
// 体量（A1-07）：田、圈贴地铺开，半径 70 以内；房子、架子不超过约 20 厘米高，比楼矮一截。
// 树林里常建的（伐木营地、猎人小屋和它的两种特色）收在半径 30 以内，少和地貌装饰的树打架。
// 文明色：`civ` / `civ_dark`（顶点色 A = 0.5，母材质乘上文明色）；自发光：`ember` / `lava`（A = 0）。
import { THREE, part, place, merge, wobble, bend, beam, rng } from '../lib.mjs';
import { tufts, boulder } from './groups.mjs';

const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);
const seedOf = (r) => Math.floor(r() * 9999);
const V = (x, y, z) => new THREE.Vector3(x, y, z);

function box(w, h, d, t, col) {
	return part(place(new THREE.BoxGeometry(w, h, d), t), col);
}

function post(x, z, h, rr, col, y0 = 0) {
	return part(place(new THREE.CylinderGeometry(rr * 0.85, rr, h, 6), { x, y: y0 + h / 2, z }), col);
}

// 两点之间一根杆子（方木）
function stick(p0, p1, w, col) {
	return part(beam(p0, p1, w, w), col);
}

// 两坡顶：屋脊沿 Z
function gable(w, len, rise, y, col, seed = 1) {
	const shape = new THREE.Shape([new THREE.Vector2(-w / 2, 0), new THREE.Vector2(w / 2, 0), new THREE.Vector2(0, rise)]);
	const g = new THREE.ExtrudeGeometry(shape, { depth: len, bevelEnabled: false });
	g.translate(0, y, -len / 2);
	wobble(g, 0.3, 0.2, seed, 0.2);
	return part(g, col);
}

function coneRoof(rad, h, y, col, seg = 10, seed = 1) {
	const g = new THREE.ConeGeometry(rad, h, seg, 2);
	g.translate(0, y + h / 2, 0);
	wobble(g, 0.35, 0.2, seed, 0.2);
	return part(g, col);
}

// 一面小旗（文明色）
function flag(x, z, h, w) {
	return [
		post(x, z, h, 0.6, 'wood_dark'),
		box(w, h * 0.28, 0.4, { x: x + w / 2 + 0.4, y: h * 0.84, z }, 'civ'),
	];
}

// 一块田：顶面贴着 h，按 x 方向分垄（cols[0] 是侧面）
function plot(x, z, w, d, h, cols, stripe = 3) {
	const g = new THREE.BoxGeometry(w, h, d, Math.max(1, Math.round(w / stripe)), 1, 1);
	place(g, { x, y: h / 2, z });
	const tops = cols.slice(1);
	return part(g, (c) => (c.y > h - 0.01 ? tops[Math.floor((c.x - x + w / 2) / stripe) % tops.length] : cols[0]));
}

// 圆屋：泥墙 + 草顶
function roundHut(x, z, rad, wallH, roofH, wallCol, roofCol, seed) {
	const wall = wobble(new THREE.CylinderGeometry(rad, rad * 1.04, wallH, 10), 0.25, 0.3, seed, 0.1);
	const parts = [part(place(wall, { x, y: wallH / 2, z }), wallCol)];
	const roof = coneRoof(rad * 1.3, roofH, wallH - 0.4, roofCol, 10, seed);
	parts.push(part(place(roof, { x, z }), roofCol));
	parts.push(box(2.4, wallH * 0.75, 0.6, { x, y: wallH * 0.375, z: z + rad }, 'door'));
	return parts;
}

// 一根原木：沿 x，两头切面浅色
function log(x, y, z, len, rad, ry = 0) {
	const g = place(new THREE.CylinderGeometry(rad, rad, len, 7), { rz: Math.PI / 2 });
	const col = part(g, (c) => (Math.abs(c.x) > len / 2 - 0.01 ? 'log_end' : 'wood'));
	return place(col, { x, y, z, ry });
}

// 一堆原木：三层码成垛
function logPile(x, z, len, rad, ry = 0) {
	const parts = [];
	for (let row = 0; row < 3; row++) {
		for (let k = 0; k < 3 - row; k++) {
			const dz = (k - (2 - row) / 2) * rad * 2.05;
			const g = log(0, rad + row * rad * 1.75, dz, len, rad);
			parts.push(place(g, { x, z, ry }));
		}
	}
	return parts;
}

// 晒兽皮的木框：两根立杆、上下两道横杆，中间绷一张皮
function hideFrame(x, z, ry, w, h, hide = 'adobe') {
	const parts = [
		post(-w / 2, 0, h, 0.5, 'wood_dark'), post(w / 2, 0, h, 0.5, 'wood_dark'),
		stick([-w / 2 - 0.8, h - 0.6, 0], [w / 2 + 0.8, h - 0.6, 0], 0.6, 'wood_dark'),
		stick([-w / 2, 1.4, 0], [w / 2, 1.4, 0], 0.6, 'wood_dark'),
		part(wobble(place(new THREE.BoxGeometry(w - 1.6, h - 3.4, 0.35, 3, 3, 1), { y: (h - 0.6 + 1.4) / 2 }), 0.3, 0.3, Math.round(x * 13 + z), 0.3), hide),
	];
	return parts.map((g) => place(g, { x, z, ry }));
}

// 火塘：一圈石头、几根柴、一团余火，上面一缕烟
function fire(r, x, z, smoke = true) {
	const parts = [];
	for (let k = 0; k < 7; k++) {
		const a = (k / 7) * Math.PI * 2;
		parts.push(part(wobble(place(ico(1.1, 0), { x: x + Math.cos(a) * 3, y: 0.5, z: z + Math.sin(a) * 3, sy: 0.7 }), 0.2, 0.5, k + 7), 'pebble'));
	}
	for (let k = 0; k < 3; k++) {
		const a = (k / 3) * Math.PI;
		parts.push(stick([x - Math.cos(a) * 2.4, 0.5, z - Math.sin(a) * 2.4], [x + Math.cos(a) * 2.4, 0.9, z + Math.sin(a) * 2.4], 0.7, 'charred'));
	}
	parts.push(part(place(ico(1.2, 0), { x, y: 1, z }), 'ember'));
	if (smoke) {
		parts.push(part(wobble(place(ico(1.5, 1), { x: x + 0.4, y: 6, z }), 0.3, 0.4, seedOf(r)), 'steam_shade'));
		parts.push(part(wobble(place(ico(2, 1), { x: x + 1.4, y: 9.5, z: z + 0.4 }), 0.4, 0.4, seedOf(r)), 'steam_shade'));
	}
	return parts;
}

// 一块踩平的空地（贴地薄饼）：顶面 cols[0]，再撒几小块 cols[1]
function clearing(r, rad, cols, y = 0.35) {
	const g = wobble(new THREE.CylinderGeometry(rad, rad * 1.04, 0.7, 16, 1), rad * 0.08, 0.08, seedOf(r), 0);
	const parts = [part(place(g, { y }), cols[0])];
	for (let k = 0; k < 4; k++) {
		const a = r() * Math.PI * 2, d = rad * r.range(0.2, 0.7), pr = rad * r.range(0.12, 0.22);
		parts.push(part(wobble(place(new THREE.CylinderGeometry(pr, pr, 0.2, 8), { x: Math.cos(a) * d, y: y + 0.42, z: Math.sin(a) * d }), pr * 0.2, 0.3, seedOf(r), 0), cols[1 + (k % (cols.length - 1))]));
	}
	return merge(parts);
}

// ---------------------------------------------------------------- 牲口

function sheep(x, z, ry, wool = 'felt') {
	const body = wobble(place(ico(2.5, 1), { y: 4, sx: 1.35, sy: 0.9 }), 0.25, 0.4, Math.round(x * 7 + z * 13), 0.3);
	const parts = [part(body, wool), box(1.8, 1.8, 1.6, { x: 3.6, y: 4.8 }, 'charred')];
	for (const [dx, dz] of [[-1.8, -0.9], [-1.8, 0.9], [1.8, -0.9], [1.8, 0.9]]) { parts.push(box(0.7, 2.6, 0.7, { x: dx, y: 1.3, z: dz }, 'charred')); }
	return parts.map((g) => place(g, { x, z, ry }));
}

function cow(x, z, ry, col = 'mud') {
	const parts = [box(8, 4, 3.6, { y: 6.4 }, col), box(2.6, 2.4, 2.2, { x: 5, y: 7.6 }, col)];
	for (const [dx, dz] of [[-3, -1.2], [-3, 1.2], [3, -1.2], [3, 1.2]]) { parts.push(box(1, 4.4, 1, { x: dx, y: 2.2, z: dz }, col)); }
	parts.push(stick([5.4, 8.8, -1], [5.8, 10, -2.4], 0.5, 'bone'), stick([5.4, 8.8, 1], [5.8, 10, 2.4], 0.5, 'bone'));
	parts.push(stick([-4, 7.6, 0], [-4.6, 4, 0], 0.5, col));
	return parts.map((g) => place(g, { x, z, ry }));
}

function horse(x, z, ry, col = 'wood') {
	const parts = [box(9, 4, 3.2, { y: 7 }, col)];
	for (const [dx, dz] of [[-3.6, -1], [-3.6, 1], [3.4, -1], [3.4, 1]]) { parts.push(box(1, 5.2, 1, { x: dx, y: 2.6, z: dz }, col)); }
	parts.push(part(place(new THREE.BoxGeometry(2.2, 5, 2), { x: 5.2, y: 10, rz: -0.55 }), col));
	parts.push(part(place(new THREE.BoxGeometry(4, 1.8, 1.8), { x: 7.4, y: 12, rz: 0.45 }), col));
	parts.push(part(place(new THREE.BoxGeometry(2.8, 1, 0.8), { x: 4.6, y: 11.8, rz: -0.55 }), 'charred'));
	return parts.map((g) => place(g, { x, z, ry }));
}

// ---------------------------------------------------------------- 船、网（水面 y = 0）

function boat(x, z, ry, sail = true) {
	const g = new THREE.BoxGeometry(14, 3, 5, 6, 1, 1);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = Math.abs(p.getX(i)) / 7;
		p.setZ(i, p.getZ(i) * (1 - 0.75 * t * t));
		if (p.getY(i) < 0) { p.setY(i, p.getY(i) + 1.2 * t * t); }
	}
	place(g, { y: 0.2 });
	const parts = [part(g, (c) => (c.y > 1.6 ? 'wood_dark' : 'wood'))];
	parts.push(box(10, 0.4, 2.6, { y: 1.8 }, 'log_end'));
	if (sail) {
		parts.push(post(1, 0, 13, 0.45, 'wood_dark', 1.6));
		const tri = new THREE.ExtrudeGeometry(new THREE.Shape([new THREE.Vector2(0, 0), new THREE.Vector2(0, 9.5), new THREE.Vector2(-6.5, 0)]), { depth: 0.35, bevelEnabled: false });
		parts.push(part(place(tri, { x: 0.6, y: 3.4, z: -0.2 }), 'civ'));
	}
	return parts.map((q) => place(q, { x, z, ry }));
}

// 一张撒开的网：一圈浮子，中间两道网绳
function net(x, z, rad) {
	const parts = [];
	const n = 12;
	for (let k = 0; k < n; k++) {
		const a = (k / n) * Math.PI * 2;
		parts.push(part(place(ico(0.9, 0), { x: x + Math.cos(a) * rad, y: 0.3, z: z + Math.sin(a) * rad }), k % 2 ? 'felt_red' : 'chalk'));
	}
	parts.push(stick([x - rad, 0.15, z], [x + rad, 0.15, z], 0.25, 'twig'), stick([x, 0.15, z - rad], [x, 0.15, z + rad], 0.25, 'twig'));
	return parts;
}

// ---------------------------------------------------------------- 麦田（凯尔特田：矮土坎围出的小方田）

// kinds：四块田各种什么。wheat 金麦、young 青苗、fallow 休耕、ash 烧过的灰土、sprout 灰里冒的新苗
const FIELD = {
	wheat: { h: 2.6, cols: ['thatch_dark', 'dry_grass_light', 'thatch'] },
	young: { h: 1.4, cols: ['sod_dark', 'grass_light', 'grass'] },
	fallow: { h: 0.7, cols: ['mud', 'mud', 'sod_dark'] },
	ash: { h: 0.7, cols: ['charred', 'charred', 'rock_ash'] },
	sprout: { h: 0.9, cols: ['charred', 'charred', 'grass_light', 'rock_ash'] },
};
const PLOTS = [[-22, -17], [22, -17], [-22, 17], [22, 17]];

function fieldSet(r, kinds, bankCol = 'sod') {
	const parts = [];
	PLOTS.forEach(([x, z], i) => {
		const k = FIELD[kinds[i]];
		parts.push(plot(x, z, 40, 30, k.h, k.cols, 3));
	});
	// 土坎：中间一横一竖，外圈一圈
	const bank = (x, z, w, d) => parts.push(part(wobble(place(new THREE.BoxGeometry(w, 2.2, d, Math.max(1, Math.round(w / 6)), 1, Math.max(1, Math.round(d / 6))), { x, y: 0.9, z }), 0.6, 0.15, seedOf(r), 0.3), (c, f) => (f % 5 === 0 ? 'grass_dark' : bankCol)));
	bank(0, 0, 4, 66); bank(0, 0, 90, 4);
	bank(-44, 0, 3.4, 70); bank(44, 0, 3.4, 70); bank(0, -34, 90, 3.4); bank(0, 34, 90, 3.4);
	return parts;
}

function farm() {
	const r = rng(1201);
	const parts = fieldSet(r, ['wheat', 'young', 'wheat', 'fallow']);
	// 收了一半的那块麦地上立几束麦捆
	for (const [x, z] of [[-30, 22], [-22, 25], [-14, 22]]) {
		parts.push(part(place(new THREE.ConeGeometry(1.6, 4.6, 6), { x, y: 2.6 + 2.3, z }), 'thatch'));
	}
	parts.push(...roundHut(56, -8, 5, 5, 6, 'adobe', 'thatch', 1203));
	parts.push(part(wobble(place(new THREE.LatheGeometry([[4.6, 0], [4.8, 3], [3.4, 6], [0, 7.6]].map(([a, b]) => new THREE.Vector2(a, b)), 9), { x: -54, z: 10 }), 0.3, 0.3, 1204, 0.2), 'thatch'));
	parts.push(post(-54, 10, 10, 0.35, 'wood_dark'));
	parts.push(...tufts(r, 54, 18, 6, 4, 4, ['grass', 'dry_grass']));
	return merge(parts);
}

// 火耕田（余烬，换麦田）：一块块炭黑的灰土，烧剩的树桩还冒着余火，新苗从灰里长出来，灰里几道熔岩一样的裂纹
function burnField() {
	const r = rng(1211);
	const parts = fieldSet(r, ['ash', 'sprout', 'young', 'ash'], 'sod_dark');
	for (const [x, z, h] of [[-30, -22, 5], [-16, -12, 3.4], [-26, -8, 4.2], [18, 20, 3], [30, 12, 5.4], [26, 26, 3.6]]) {
		parts.push(post(x, z, h, 1.5, 'charred'));
		parts.push(part(place(ico(0.8, 0), { x, y: h + 0.4, z }), 'ember'));
	}
	// 灰里的裂纹
	for (const [x0, z0, x1, z1] of [[-38, -28, -8, -24], [-34, -6, -12, -14], [10, 28, 38, 20]]) {
		parts.push(part(beam([x0, 0.8, z0], [x1, 0.8, z1], 0.7, 0.2), 'lava'));
	}
	// 林子边上两棵烧枯的树
	for (const [x, z, h] of [[54, -14, 16], [-54, 14, 13]]) {
		parts.push(post(x, z, h, 1.3, 'charred'));
		parts.push(stick([x, h * 0.7, z], [x + 4, h * 0.95, z + 1], 0.7, 'charred'), stick([x, h * 0.55, z], [x - 3.4, h * 0.78, z - 1.5], 0.6, 'charred'));
	}
	parts.push(part(wobble(place(ico(2, 1), { x: 31, y: 9, z: 13 }), 0.4, 0.4, 1213), 'rock_ash'));
	parts.push(part(wobble(place(ico(2.6, 1), { x: 32.5, y: 13, z: 14 }), 0.5, 0.4, 1214), 'rock_ash'));
	return merge(parts);
}

// ---------------------------------------------------------------- 矿坑（Grime's Graves：竖井口一圈白弃土，主井上架木平台和绞盘）

// 一圈弃土：外沿 → 顶 → 井口（Lathe 剖面按这个顺序面朝外、朝上）
function shaftMouth(r, x, z, rin, rout, h, cols, hole = 'window') {
	const pts = [new THREE.Vector2(rout, 0), new THREE.Vector2((rin + rout) / 2 + 1, h), new THREE.Vector2(rin + 0.6, h * 0.8), new THREE.Vector2(rin, 0.3)];
	const g = wobble(new THREE.LatheGeometry(pts, 12), 0.9, 0.2, seedOf(r), 0.4);
	place(g, { x, z });
	return [part(g, (c, f) => cols[f % cols.length]), part(place(new THREE.CircleGeometry(rin + 0.4, 10), { x, y: 0.5, z, rx: -Math.PI / 2 }), hole)];
}

// 主井：四根柱子、一个绞盘、一根往下的绳子、一架伸出井口的梯子
function headframe(x, z, h, cap = null) {
	const parts = [];
	for (const [dx, dz] of [[-4.5, -4.5], [4.5, -4.5], [-4.5, 4.5], [4.5, 4.5]]) {
		parts.push(stick([x + dx, 0, z + dz], [x + dx * 0.55, h, z + dz * 0.55], 0.9, 'wood_dark'));
		if (cap) { parts.push(box(1.6, 0.7, 1.6, { x: x + dx * 0.55, y: h + 0.35, z: z + dz * 0.55 }, cap)); }
	}
	parts.push(stick([x - 3.2, h - 0.5, z - 2.5], [x + 3.2, h - 0.5, z - 2.5], 0.8, 'wood'), stick([x - 3.2, h - 0.5, z + 2.5], [x + 3.2, h - 0.5, z + 2.5], 0.8, 'wood'));
	parts.push(part(place(new THREE.CylinderGeometry(1, 1, 7.4, 8), { x, y: h - 0.2, z, rx: Math.PI / 2 }), 'log_end'));
	parts.push(stick([x, h - 0.2, z + 3.7], [x + 1.6, h - 1.6, z + 4.4], 0.4, 'wood_dark'));
	parts.push(stick([x, h - 1, z], [x, 0.5, z], 0.25, 'thatch'));
	parts.push(stick([x - 1.2, -1, z + 1.2], [x - 0.6, h * 0.7, z + 3.4], 0.4, 'wood'), stick([x + 1.2, -1, z + 1.2], [x + 1.8, h * 0.7, z + 3.4], 0.4, 'wood'));
	for (let k = 1; k < 5; k++) {
		const t = k / 5;
		parts.push(stick([x - 1.2 + 0.6 * t, -1 + (h * 0.7 + 1) * t, z + 1.2 + 2.2 * t], [x + 1.2 + 0.6 * t, -1 + (h * 0.7 + 1) * t, z + 1.2 + 2.2 * t], 0.3, 'wood'));
	}
	return parts;
}

// 一筐矿石
function basket(x, z, ore = 'granite') {
	return [
		part(place(new THREE.CylinderGeometry(2.1, 1.7, 2.6, 8), { x, y: 1.3, z }), 'twig'),
		part(wobble(place(ico(1.6, 0), { x, y: 2.8, z, sy: 0.6 }), 0.3, 0.6, Math.round(x * 3 + z)), ore),
	];
}

function mine() {
	const r = rng(1301);
	const parts = [];
	parts.push(...shaftMouth(r, 0, -4, 3.6, 15, 4.2, ['chalk', 'chalk_shade', 'chalk']));
	parts.push(...headframe(0, -4, 11));
	parts.push(...shaftMouth(r, 30, 18, 2.8, 11, 3.2, ['chalk', 'chalk_shade', 'sod']));
	parts.push(...shaftMouth(r, -28, 22, 2.6, 10, 3, ['chalk_shade', 'chalk', 'sod']));
	parts.push(...shaftMouth(r, -30, -26, 0.1, 9, 2.4, ['chalk_shade', 'sod', 'chalk'], 'sod'));   // 填回去的旧井
	parts.push(...basket(16, -8), ...basket(19, -3), ...basket(14, 2, 'charred'));
	for (let k = 0; k < 6; k++) { parts.push(boulder(r, r.range(-12, 22), r.range(14, 34), r.range(1.4, 2.6), ['chalk', 'chalk_shade'])); }
	parts.push(...flag(-12, -16, 14, 6));
	parts.push(...tufts(r, 20, -26, 10, 5, 4, ['grass', 'dry_grass']));
	return merge(parts);
}

// 冻土矿（久蛰，换矿坑）：冰坡上的矿井口，四周一格格蜂巢状的冰穴室，有几个穴里冻着茧
function iceCells(r, cx, cz, n, rad) {
	const parts = [];
	const ap = rad * Math.sqrt(3) / 2 * 2 + 0.3;   // 两格中心距
	const spots = [[0, 0]];
	for (let k = 0; k < 6; k++) { const a = Math.PI / 6 + (k * Math.PI) / 3; spots.push([Math.sin(a) * ap, Math.cos(a) * ap]); }
	for (let k = 0; k < 6; k++) { const a = (k * Math.PI) / 3; spots.push([Math.sin(a) * ap * Math.sqrt(3), Math.cos(a) * ap * Math.sqrt(3)]); }
	spots.slice(0, n).forEach(([dx, dz], i) => {
		const h = r.range(2.4, 7.5);
		const open = i % 3 !== 1;
		const g = place(new THREE.CylinderGeometry(rad, rad * 1.05, h, 6), { x: cx + dx, y: h / 2, z: cz + dz });
		parts.push(part(g, (c) => (c.y > h - 0.01 ? (open ? 'ice_deep' : 'ice_top') : 'ice_side')));
		if (open && i % 2 === 0) {
			parts.push(part(wobble(place(ico(rad * 0.55, 1), { x: cx + dx, y: h + 0.6, z: cz + dz, sy: 1.5 }), 0.2, 0.5, i + 1), i % 4 === 0 ? 'bone_shade' : 'felt_shade'));
		}
	});
	return parts;
}

function frostMine() {
	const r = rng(1311);
	const parts = [];
	parts.push(...shaftMouth(r, 0, -4, 3.6, 15, 4.2, ['ice_side', 'snow', 'ice_top']));
	parts.push(...headframe(0, -4, 11, 'snow'));
	parts.push(...iceCells(r, 26, 16, 13, 3.2));
	parts.push(...iceCells(r, -26, 18, 7, 2.8));
	parts.push(...shaftMouth(r, -26, -24, 2.6, 10, 3, ['ice_side', 'snow', 'ice_top']));
	parts.push(...basket(16, -12, 'ice_deep'), ...basket(18, -6));
	for (let k = 0; k < 5; k++) { parts.push(boulder(r, r.range(-14, 10), r.range(16, 34), r.range(1.4, 2.4), ['ice_top', 'ice_side'])); }
	parts.push(...flag(-12, -16, 14, 6));
	return merge(parts);
}

// ---------------------------------------------------------------- 采石场（罗马采石场：台阶状的采石面、楔孔、方石、拉石头的木橇）

// 一级采石台：切出来的面不加噪声，顶面浅、立面深
function step(x, z, w, h, d) {
	const g = place(new THREE.BoxGeometry(w, h, d), { x, y: h / 2, z });
	return part(g, (c) => (c.y > h - 0.01 ? 'chalk_shade' : 'granite_light'));
}

function quarry(gaze = false) {
	const r = rng(gaze ? 1411 : 1401);
	const parts = [];
	parts.push(step(0, -20, 58, 6, 30), step(0, -25, 52, 12, 22), step(0, -30, 46, 18, 14));
	// 楔孔：第二级的立面上一排
	for (let x = -20; x <= 20; x += 4) { parts.push(box(0.9, 1.4, 0.4, { x, y: 9.6, z: -13.85 }, 'window')); }
	for (let x = -16; x <= 16; x += 4) { parts.push(box(0.9, 1.4, 0.4, { x, y: 15.4, z: -22.85 }, 'window')); }
	// 后面和两边没采的山体：采石台是从这里切进去的
	const hill = new THREE.BoxGeometry(76, 22, 16, 8, 2, 2);
	wobble(place(hill, { y: 9, z: -44 }), 2.4, 0.12, gaze ? 1412 : 1402, 0.5);
	parts.push(part(hill, (c, f) => (f % 5 === 0 ? (gaze ? 'granite_dark' : 'granite') : 'rock')));
	for (const [x, z, s] of [[-36, -18, 13], [36, -22, 14], [-34, -34, 12], [34, -36, 12]]) {
		parts.push(boulder(r, x, z, s, gaze ? ['granite_dark', 'granite'] : ['rock', 'granite']));
	}
	// 滑道：从顶级侧面往前下来的碎石坡
	const ramp = new THREE.ExtrudeGeometry(new THREE.Shape([new THREE.Vector2(0, 0), new THREE.Vector2(30, 0), new THREE.Vector2(0, 12)]), { depth: 7, bevelEnabled: false });
	parts.push(part(place(ramp, { x: 33, z: -30, ry: -Math.PI / 2 }), 'pebble'));
	// 切好的方石，一块装在木橇上
	for (const [x, z, ry] of [[-18, 8, 0.2], [-8, 14, -0.1], [-22, 18, 0.5], [6, 10, 0]]) {
		parts.push(box(8, 4.6, 5.6, { x, y: 2.3, z, ry }, 'granite_light'));
	}
	parts.push(box(8, 4.6, 5.6, { x: -12, y: 6.9, z: 10, ry: 0.15 }, 'granite_light'));
	parts.push(stick([18, 0.6, 12], [32, 0.6, 12], 1, 'wood_dark'), stick([18, 0.6, 18], [32, 0.6, 18], 1, 'wood_dark'));
	parts.push(box(9, 5, 6, { x: 25, y: 3.6, z: 15 }, 'granite_light'));
	parts.push(stick([32, 0.8, 15], [42, 0.4, 20], 0.35, 'thatch'));
	for (let k = 0; k < 6; k++) { parts.push(boulder(r, r.range(-30, 30), r.range(-4, 6), r.range(0.8, 1.6), ['chalk_shade', 'granite_light'])); }
	if (!gaze) {
		// 三脚吊架
		for (const a of [0, 2.1, 4.2]) { parts.push(stick([-14 + Math.cos(a) * 6, 0, 0 + Math.sin(a) * 6], [-14, 18, 0], 0.8, 'wood_dark')); }
		parts.push(stick([-14, 18, 0], [-14, 9.6, 0], 0.25, 'thatch'));
		parts.push(...flag(30, -4, 13, 6));
	} else {
		parts.push(...eyeObelisk(-32, 10, 28));
	}
	return merge(parts);
}

// 眼纹方尖柱（石瞳的母题；同远古「石之瞳」的眼：白眼、黑瞳）：四面各刻一只眼
function eyeObelisk(x, z, h) {
	const RT = 2.6, RB = 3.8;
	const g = new THREE.CylinderGeometry(RT, RB, h, 4, 1);
	g.rotateY(Math.PI / 4);
	const parts = [part(place(g, { x, y: h / 2, z }), 'granite_dark')];
	parts.push(part(place(new THREE.ConeGeometry(2.6, 3, 4), { x, y: h + 1.5, z, ry: Math.PI / 4 }), 'granite'));
	parts.push(box(9, 1.4, 9, { x, y: 0.7, z }, 'granite'));
	const ey = h - 4.5, face = (RB - (RB - RT) * (ey / h)) * Math.SQRT1_2 + 0.06;
	for (let k = 0; k < 4; k++) {
		const ry = (k * Math.PI) / 2;
		const eye = place(new THREE.CircleGeometry(1, 10), { z: face, y: ey, sx: 1.3 });
		const pupil = place(new THREE.CircleGeometry(0.45, 8), { z: face + 0.05, y: ey });
		parts.push(part(place(eye, { x, z, ry }), 'chalk'), part(place(pupil, { x, z, ry }), 'window'));
	}
	return parts;
}

// ---------------------------------------------------------------- 牧场（编条篱笆圈）

// 一圈篱笆：椭圆 rx × rz，gap = 留口的那一段
function wattlePen(rx, rz, n, gap = 0) {
	const parts = [];
	const pt = (k) => { const a = (k / n) * Math.PI * 2; return [Math.cos(a) * rx, Math.sin(a) * rz]; };
	for (let k = 0; k < n; k++) {
		const [x, z] = pt(k);
		parts.push(post(x, z, 5.4, 0.6, 'wood_dark'));
		if (k === gap) { continue; }
		const [x1, z1] = pt(k + 1);
		parts.push(stick([x, 2, z], [x1, 2, z1], 0.9, 'twig'), stick([x, 3.8, z], [x1, 3.8, z1], 0.9, 'twig'));
	}
	return parts;
}

function pasture() {
	const r = rng(1501);
	const parts = wattlePen(44, 34, 22, 5);
	// 圈后面一个草棚：一排柱子，斜顶
	for (const x of [-8, 0, 8]) { parts.push(post(x, -24, 8, 0.6, 'wood_dark'), post(x, -16, 5, 0.6, 'wood_dark')); }
	parts.push(part(wobble(place(new THREE.BoxGeometry(22, 1, 12, 4, 1, 2), { y: 7, z: -20, rx: 0.32 }), 0.3, 0.3, 1502, 0.3), 'thatch'));
	parts.push(part(wobble(place(new THREE.CylinderGeometry(3, 3.4, 4, 8), { x: -3, y: 2, z: -22 }), 0.3, 0.3, 1503, 0.2), 'thatch_dark'));
	// 水槽
	parts.push(box(10, 2.2, 3, { x: 24, y: 1.1, z: -6, ry: 0.4 }, 'wood'), box(8.6, 0.4, 1.8, { x: 24, y: 2.1, z: -6, ry: 0.4 }, 'pond'));
	parts.push(clearing(r, 7, ['mud', 'sod_dark']));
	parts[parts.length - 1] = place(parts[parts.length - 1], { x: 22, z: -4 });
	parts.push(...sheep(-18, 4, 0.4), ...sheep(-10, 14, 2.1), ...sheep(-24, 16, 1.2), ...sheep(-4, -2, -0.6, 'felt_shade'));
	parts.push(...cow(12, 12, 2.6), ...cow(20, 20, -0.5, 'chalk'));
	parts.push(...tufts(r, 0, 4, 28, 8, 4, ['grass', 'grass_dark']));
	return merge(parts);
}

// 游牧帐（门之钥，换牧场；可以建在边界外）：两三顶毡帐、散放的畜群，前面立一座孤零零的石拱门，拱顶一颗金球
function yurt(x, z, rad, seed) {
	const wall = wobble(new THREE.CylinderGeometry(rad, rad * 1.03, rad * 0.75, 12), 0.2, 0.3, seed, 0.1);
	const h = rad * 0.75;
	return [
		part(place(wall, { x, y: h / 2, z }), (c, f) => (f % 4 === 0 ? 'felt_shade' : 'felt')),
		part(place(new THREE.CylinderGeometry(rad * 1.01, rad * 1.01, 0.7, 12), { x, y: h * 0.62, z }), 'civ'),
		part(place(coneRoof(rad * 1.12, rad * 0.75, h - 0.3, 'felt_shade', 12, seed), { x, z }), 'felt_shade'),
		box(2.4, h * 0.8, 0.5, { x, y: h * 0.4, z: z + rad }, 'door'),
	];
}

function nomadTents() {
	const r = rng(1511);
	const parts = [];
	parts.push(...yurt(-20, -14, 7, 1512), ...yurt(4, -26, 5.6, 1513), ...yurt(-32, 12, 5, 1514));
	parts.push(...sheep(14, 4, 0.6), ...sheep(22, -4, 2.2), ...sheep(10, 14, 1.4, 'felt_shade'), ...sheep(26, 10, -0.4));
	parts.push(...horse(-2, 18, 0.9));
	parts.push(post(4, 22, 5, 0.5, 'wood_dark'));
	// 孤立的石拱门
	const ax = 30, az = -24;
	parts.push(box(3.2, 13, 3.2, { x: ax - 6.4, y: 6.5, z: az }, 'granite'), box(3.2, 13, 3.2, { x: ax + 6.4, y: 6.5, z: az }, 'granite'));
	parts.push(part(place(new THREE.TorusGeometry(6.4, 1.6, 6, 12, Math.PI), { x: ax, y: 13, z: az }), (c, f) => (f % 6 === 0 ? 'granite_light' : 'granite')));
	parts.push(part(place(ico(2, 1), { x: ax, y: 22, z: az }), 'gold'));
	parts.push(box(14, 1, 5, { x: ax, y: 0.5, z: az }, 'stone'));
	parts.push(...fire(r, -8, 0, false));
	parts.push(...tufts(r, 0, 0, 40, 10, 4, ['grass', 'dry_grass']));
	return merge(parts);
}

// ---------------------------------------------------------------- 猎人小屋（Star Carr：锥形树皮小屋、晾兽皮的框、鹿角架、火塘）

// 锥形小屋：树皮盖的锥，几根椽子从顶上戳出来
function barkHut(x, z, rad, h, seed, cols = ['bark_grey', 'wood']) {
	const parts = [part(wobble(place(new THREE.ConeGeometry(rad, h, 9, 2), { x, y: h / 2, z }), 0.35, 0.25, seed, 0.2), (c, f) => cols[f % cols.length])];
	for (let k = 0; k < 5; k++) {
		const a = (k / 5) * Math.PI * 2 + 0.3;
		parts.push(stick([x + Math.cos(a) * rad * 0.9, 0, z + Math.sin(a) * rad * 0.9], [x - Math.cos(a) * 1.1, h + 2.2, z - Math.sin(a) * 1.1], 0.5, 'wood_dark'));
	}
	parts.push(box(2.6, h * 0.42, 0.6, { x, y: h * 0.21, z: z + rad * 0.8 + 0.3, rx: -Math.atan(rad / h) }, 'door'));
	return parts;
}

// 鹿角架：一根杆子上挂两副鹿角
function antlerRack(x, z) {
	const parts = [post(x, z, 9, 0.5, 'wood_dark'), stick([x - 3, 7.6, z], [x + 3, 7.6, z], 0.5, 'wood_dark')];
	for (const s of [-1, 1]) {
		const bx = x + s * 2.2;
		parts.push(stick([bx, 7.6, z], [bx + s * 1.8, 10, z], 0.4, 'bone'), stick([bx + s * 1, 8.8, z], [bx + s * 0.2, 10.4, z], 0.35, 'bone'), stick([bx + s * 1.6, 9.6, z], [bx + s * 3, 10.6, z], 0.35, 'bone'));
	}
	return parts;
}

function camp() {
	const r = rng(1601);
	const parts = [clearing(r, 24, ['mud', 'sod_dark', 'mud'])];
	parts.push(...barkHut(-12, -8, 7, 12, 1602), ...barkHut(11, -14, 5.4, 9.5, 1603));
	parts.push(...hideFrame(14, 10, 0.5, 10, 9), ...hideFrame(-4, 16, -0.3, 8, 7, 'felt_shade'));
	parts.push(...antlerRack(-17, 10));
	parts.push(...fire(r, 0, 2));
	parts.push(...logPile(-20, -22, 10, 1.3, 0.4));
	parts.push(...tufts(r, 0, 0, 26, 8, 4, ['grass', 'grass_dark']));
	return merge(parts);
}

// 蛇窟（褪鳞，换猎人小屋）：一座乱石堆，石上几个螺旋纹围着的洞口，顶上盘一条石蛇，晾架上挂着蛇蜕
function spiralHole(x, y, z, n, rad) {
	const pts = [];
	for (let k = 0; k <= 40; k++) {
		const t = k / 40, a = t * Math.PI * 5;
		const rr = rad * (0.35 + 0.65 * t);
		pts.push(V(Math.cos(a) * rr, Math.sin(a) * rr, 0));
	}
	const tube = new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 40, 0.42, 5, false);
	const hole = new THREE.CircleGeometry(rad * 0.38, 10);
	hole.translate(0, 0, 0.05);
	const q = new THREE.Quaternion().setFromUnitVectors(V(0, 0, 1), n);
	tube.applyQuaternion(q); hole.applyQuaternion(q);
	tube.translate(x, y, z); hole.translate(x, y, z);
	return [part(tube, (c, f) => (Math.floor(f / 30) % 2 ? 'sandstone' : 'sandstone_dark')), part(hole, 'window')];
}

function serpentDen() {
	const r = rng(1611);
	const parts = [clearing(r, 24, ['sod_dark', 'mud'])];
	const RX = 15, RY = 9, RZ = 13;
	parts.push(part(wobble(place(ico(1, 2), { x: -2, y: 0, z: -6, sx: RX, sy: RY, sz: RZ }), 1, 0.15, 1612, 0.3), (c, f) => (f % 7 === 0 ? 'granite' : f % 3 === 0 ? 'rock_ash' : 'rock')));
	parts.push(boulder(r, 12, -16, 6, ['rock', 'granite']), boulder(r, -16, 6, 5, ['rock', 'rock_ash']));
	for (const [a, e] of [[1.2, 0.35], [2.4, 0.3], [0.1, 0.4], [-0.9, 0.55]]) {
		const d = V(Math.cos(e) * Math.cos(a), Math.sin(e), Math.cos(e) * Math.sin(a));
		const n = V(d.x / RX, d.y / RY, d.z / RZ).normalize();
		parts.push(...spiralHole(-2 + d.x * RX + n.x * 1.2, d.y * RY + n.y * 1.2, -6 + d.z * RZ + n.z * 1.2, n, 3.2));
	}
	// 顶上的石蛇：一圈圈往上盘，最上面抬起头
	const coil = [];
	for (let k = 0; k <= 50; k++) { const t = k / 50, a = t * Math.PI * 4.2; coil.push(V(-2 + Math.cos(a) * (3.4 - t * 1.6), 8.6 + t * 3.6, -6 + Math.sin(a) * (3.4 - t * 1.6))); }
	coil.push(V(-2, 14.4, -5));
	parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(coil), 60, 0.9, 6, false), (c, f) => (Math.floor(f / 12) % 2 ? 'sandstone' : 'sandstone_dark')));
	parts.push(part(place(ico(1.3, 0), { x: -2, y: 14.6, z: -4.6, sz: 1.5 }), 'sandstone_dark'));
	// 晾蛇蜕的架子
	const rx = 15, rz = 14;
	parts.push(post(rx - 6, rz, 10, 0.5, 'wood_dark'), post(rx + 6, rz, 10, 0.5, 'wood_dark'), stick([rx - 7, 9.4, rz], [rx + 7, 9.4, rz], 0.6, 'wood_dark'));
	for (let k = 0; k < 4; k++) {
		const skin = new THREE.BoxGeometry(1.5, 7.5, 0.3, 1, 6, 1);
		skin.translate(0, -3.75, 0);
		const p = skin.attributes.position;
		for (let i = 0; i < p.count; i++) { const t = -p.getY(i) / 7.5; p.setX(i, p.getX(i) * (1 - 0.6 * t) + Math.sin(t * 6 + k) * 0.8); }
		parts.push(part(place(skin, { x: rx - 4.5 + k * 3, y: 9.2, z: rz }), (c, f) => (Math.floor(f / 2) % 2 ? 'bone_shade' : 'lichen')));
	}
	parts.push(...tufts(r, 0, 0, 26, 8, 4, ['grass_dark', 'dry_grass']));
	return merge(parts);
}

// 猎营（步风，换猎人小屋）：木桩高台上搭一顶小帐，长杆上挂带鸟羽的风幡，台下晾兽皮
function windBanner(x, z, h, len, seed) {
	const parts = [post(x, z, h, 0.55, 'wood_dark')];
	const g = new THREE.BoxGeometry(len, 2.2, 0.3, 8, 1, 1);
	g.translate(len / 2, 0, 0);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = p.getX(i) / len;
		p.setZ(i, p.getZ(i) + Math.sin(t * 7 + seed) * 1.2 * t);
		p.setY(i, p.getY(i) * (1 - 0.55 * t) - t * 1.4);
	}
	parts.push(part(place(g, { x, y: h - 1.6, z }), 'civ'));
	for (let k = 0; k < 3; k++) {
		const fx = x + len * (0.3 + k * 0.28);
		const feather = place(new THREE.ConeGeometry(0.8, 3.4, 4), { x: fx, y: h - 4.6 - k * 0.5, z: z + Math.sin(0.3 + k * 2 + seed) * 0.8, rx: Math.PI, sz: 0.3 });
		parts.push(stick([fx, h - 2.4 - k * 0.6, z], [fx, h - 3, z], 0.15, 'twig'), part(feather, k % 2 ? 'charred' : 'chalk'));
	}
	return parts;
}

function hunterCamp() {
	const r = rng(1621);
	const parts = [clearing(r, 24, ['mud', 'sod_dark', 'mud'])];
	const D = 8.5;
	for (const [dx, dz] of [[-6, -5], [6, -5], [-6, 5], [6, 5]]) { parts.push(post(-4 + dx, -4 + dz, D, 0.8, 'wood_dark')); }
	parts.push(part(place(new THREE.BoxGeometry(15, 1, 12, 5, 1, 1), { x: -4, y: D + 0.5, z: -4 }), (c, f) => (Math.floor(f / 2) % 2 ? 'wood' : 'log_end')));
	parts.push(part(place(coneRoof(5, 7.5, 0, 'felt', 9, 1622), { x: -5, y: D + 1, z: -5 }), (c) => (c.y > D + 6.5 ? 'civ' : 'felt')));
	parts.push(box(1.8, 3.4, 0.4, { x: -5, y: D + 2.7, z: -1.2 }, 'door'));
	parts.push(stick([3, 0, 4], [1.6, D + 1, 0.4], 0.5, 'wood'), stick([4.6, 0, 3], [3.2, D + 1, -0.6], 0.5, 'wood'));
	parts.push(...hideFrame(-4, -4, 0, 9, 6.5));
	parts.push(...windBanner(-12, -12, 20, 10, 0.5), ...windBanner(12, -16, 17, 9, 2.4));
	parts.push(...antlerRack(14, 8));
	parts.push(...fire(r, 4, 12));
	parts.push(...tufts(r, 0, 0, 26, 8, 4, ['grass', 'dry_grass']));
	return merge(parts);
}

// ---------------------------------------------------------------- 园圃（罗马「嫁给树的葡萄」：成排的树上牵藤，行间种粮，旁边一架压榨机）

function treeRow(r, z, xs) {
	const parts = [];
	xs.forEach((x) => {
		parts.push(post(x, z, 9, 0.9, 'bark_pale'));
		parts.push(part(wobble(place(ico(4.6, 1), { x, y: 12, z, sy: 0.8 }), 0.6, 0.3, seedOf(r), 0.4), (c) => (c.y > 12.6 ? 'beech_leaf' : 'leaf_dark')));
		parts.push(part(wobble(place(ico(1.6, 0), { x, y: 2, z: z + 0.6 }), 0.3, 0.5, seedOf(r)), 'vine'));
	});
	for (let k = 0; k + 1 < xs.length; k++) {
		const x0 = xs[k], x1 = xs[k + 1], xm = (x0 + x1) / 2;
		parts.push(stick([x0, 9.6, z], [xm, 7, z], 0.6, 'vine'), stick([xm, 7, z], [x1, 9.6, z], 0.6, 'vine'));
		for (let j = 1; j < 6; j++) {
			const t = j / 6, x = x0 + (x1 - x0) * t, y = 9.6 - 2.6 * (1 - Math.abs(2 * t - 1));
			parts.push(part(place(ico(1.3, 0), { x, y: y + 0.4, z }), j % 2 ? 'vine' : 'leaf_dark'));
			if (j % 2 === 0) { parts.push(part(place(ico(0.8, 0), { x, y: y - 1.2, z: z + 0.4, sy: 1.4 }), 'coral_purple')); }
		}
	}
	return parts;
}

function plantation() {
	const r = rng(1701);
	const parts = [];
	for (const z of [-28, 0, 28]) { parts.push(...treeRow(r, z, z ? [-36, -12, 12, 36] : [-42, -14, 14, 42])); }
	for (const z of [-14, 14]) { parts.push(plot(0, z, 86, 9, 1.8, ['thatch_dark', 'dry_grass_light', 'thatch'], 3)); }
	// 压榨机：一口木槽，一根长杠杆压下去，杠杆那头吊石头；旁边几只陶罐
	const px = 0, pz = -46;
	parts.push(part(place(new THREE.CylinderGeometry(4, 4.2, 3, 10), { x: px, y: 1.5, z: pz }), 'wood'), part(place(new THREE.CircleGeometry(3.6, 10), { x: px, y: 3.05, z: pz, rx: -Math.PI / 2 }), 'coral_purple'));
	parts.push(post(px - 9, pz - 1, 8, 0.7, 'wood_dark'), post(px - 9, pz + 1.6, 8, 0.7, 'wood_dark'));
	parts.push(stick([px - 10, 7, pz + 0.3], [px + 10, 4.2, pz + 0.3], 1, 'wood'));
	parts.push(stick([px + 9.5, 4.2, pz + 0.3], [px + 9.5, 2.2, pz + 0.3], 0.25, 'thatch'), box(3, 2.4, 3, { x: px + 9.5, y: 1.2, z: pz + 0.3 }, 'granite'));
	for (const [x, z] of [[px + 6, pz + 5], [px + 8.6, pz + 6.4], [px - 5, pz + 6]]) {
		parts.push(part(place(new THREE.LatheGeometry([[0, 0], [1.2, 0.2], [1.8, 2], [1.4, 3.6], [0.8, 4.2], [0, 4.2]].map(([a, b]) => new THREE.Vector2(a, b)), 7), { x, z }), 'ochre'));
	}
	return merge(parts);
}

// 梦花园（沉梦，换园圃）：成排的藤架都往一边歪，开紫色的花，架上垂着海藻一样的藤；入口一扇歪斜的门框；地上积着几洼水
function trellisRow(r, z, len, lean) {
	const parts = [];
	const n = Math.round(len / 14);
	for (let k = 0; k <= n; k++) {
		const x = -len / 2 + (k * len) / n;
		parts.push(post(x, 0, 11, 0.6, 'wood_dark'));
		parts.push(stick([x, 3, -2.4], [x, 11, 0], 0.4, 'wood_dark'));
	}
	parts.push(stick([-len / 2, 10.4, 0], [len / 2, 10.4, 0], 0.6, 'wood_dark'), stick([-len / 2, 6.4, 0], [len / 2, 6.4, 0], 0.5, 'wood_dark'));
	for (let x = -len / 2 + 2; x < len / 2; x += 3.2) {
		parts.push(part(place(ico(1.3, 0), { x, y: 10.6 + r.range(-0.4, 0.6), z: r.range(-0.6, 0.6) }), r() < 0.4 ? 'flower_purple' : 'vine'));
		if (r() < 0.5) {
			const g = new THREE.ConeGeometry(0.5, r.range(3, 6), 4, 3);
			g.rotateX(Math.PI);
			const h = g.parameters.height;
			g.translate(0, -h / 2, 0);
			const p = g.attributes.position;
			for (let i = 0; i < p.count; i++) { const t = -p.getY(i) / h; p.setX(i, p.getX(i) + Math.sin(t * 5 + x) * 0.6 * t); }
			parts.push(part(place(g, { x, y: 10.2, z: 0.5 }), r() < 0.5 ? 'reed_dark' : 'moss'));
		}
		if (r() < 0.4) { parts.push(part(place(ico(0.9, 0), { x: x + 1.2, y: 6.8, z: 0.6 }), 'flower_purple')); }
	}
	return parts.map((g) => place(g, { z, rx: lean }));
}

function dreamGarden() {
	const r = rng(1711);
	const parts = [];
	parts.push(...trellisRow(r, -30, 70, 0.26), ...trellisRow(r, -10, 86, 0.3), ...trellisRow(r, 10, 86, 0.24), ...trellisRow(r, 30, 70, 0.32));
	for (const z of [-20, 0, 20]) { parts.push(plot(0, z, z ? 78 : 88, 6, 0.8, ['moss_dark', 'moss', 'moss_dark'], 6)); }
	for (const [x, z, rad] of [[-30, 20, 4.5], [24, -20, 3.6], [6, 40, 3]]) {
		parts.push(part(wobble(place(new THREE.CylinderGeometry(rad, rad, 0.5, 10), { x, y: 0.75, z }), 0.6, 0.3, seedOf(r), 0), 'pond_deep'));
	}
	// 歪斜的门框：两根立柱一左一右歪，横楣斜搭
	const gx = 50, gz = 4;
	parts.push(stick([gx, 0, gz - 5], [gx + 1.8, 15, gz - 4.4], 1.2, 'wood_dark'), stick([gx, 0, gz + 5], [gx - 1.2, 13.4, gz + 5.6], 1.2, 'wood_dark'));
	parts.push(stick([gx + 2.6, 16, gz - 6.8], [gx - 1.8, 13.2, gz + 7.4], 1.3, 'wood'));
	parts.push(part(place(new THREE.BoxGeometry(0.5, 9, 4.2), { x: gx + 0.6, y: 5.6, z: gz - 2.6, ry: 0.5, rz: 0.08 }), 'door'));
	return merge(parts);
}

// 黄花田（黄印，换园圃）：一片黄花田，田中立一个戴白面具、披黄布的稻草人；田角两面黄幡
function yellowFlowerField() {
	const r = rng(1721);
	const parts = [];
	for (const z of [-30, -18, -6, 6, 18, 30]) {
		const w = 2 * Math.sqrt(64 * 64 - z * z) - 8;
		parts.push(plot(0, z, w, 7, 1.4, ['sod_dark', 'grass', 'flower_yellow', 'flower_yellow'], 3));
		for (let x = -w / 2 + 2; x < w / 2 - 1; x += r.range(3, 5)) {
			if (Math.abs(x) < 6 && Math.abs(z) < 7) { continue; }
			parts.push(part(place(ico(r.range(0.9, 1.3), 0), { x, y: 2.2, z: z + r.range(-2.4, 2.4) }), r() < 0.85 ? 'flower_yellow' : 'sulfur'));
		}
	}
	parts.push(part(wobble(place(new THREE.CylinderGeometry(6, 7, 1.6, 10), { y: 0.8 }), 0.4, 0.3, 1722, 0.2), 'grass_dark'));
	// 稻草人：一根杆、一道横杆、披一块破黄布，顶上草扎的头戴白面具
	parts.push(post(0, 0, 17, 0.6, 'wood_dark'), stick([-5.5, 12.4, 0], [5.5, 12.4, 0], 0.6, 'wood_dark'));
	const cloth = new THREE.BoxGeometry(10, 9, 0.4, 5, 4, 1);
	const p = cloth.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = (4.5 - p.getY(i)) / 9;
		p.setZ(i, p.getZ(i) + Math.sin(p.getX(i) * 0.9) * 0.8 * t);
		if (p.getY(i) < -4) { p.setY(i, p.getY(i) - Math.abs(Math.sin(p.getX(i) * 1.7)) * 2.2); }
	}
	parts.push(part(place(cloth, { y: 8.2, z: 0.4 }), (c, f) => (f % 7 === 0 ? 'sulfur' : 'flower_yellow')));
	parts.push(part(wobble(place(ico(2, 1), { y: 18.4, sy: 1.1 }), 0.3, 0.5, 1723), 'thatch'));
	parts.push(part(place(ico(1.9, 1), { y: 18.6, z: 1.1, sz: 0.45, sy: 1.15 }), 'chalk'));
	parts.push(box(0.7, 0.4, 0.4, { x: -0.7, y: 19.2, z: 1.95 }, 'window'), box(0.7, 0.4, 0.4, { x: 0.7, y: 19.2, z: 1.95 }, 'window'), box(1, 0.3, 0.4, { y: 17.6, z: 1.9 }, 'window'));
	for (const [x, z] of [[-46, -40], [46, 40]]) {
		parts.push(post(x, z, 14, 0.6, 'wood_dark'));
		parts.push(box(0.4, 7, 4, { x, y: 9.4, z: z + 2.4 }, 'flower_yellow'));
	}
	return merge(parts);
}

// ---------------------------------------------------------------- 渔村（水上：小渔船、带浮子的网、鱼梁木桩、高脚平台上的晾鱼架 hjell）

// 鱼梁：一弧插进水里的木桩，中间编一道篱
function weir(cx, cz, rad, a0, a1, n) {
	const parts = [];
	const pt = (k) => { const a = a0 + ((a1 - a0) * k) / (n - 1); return [cx + Math.cos(a) * rad, cz + Math.sin(a) * rad]; };
	for (let k = 0; k < n; k++) {
		const [x, z] = pt(k);
		parts.push(post(x, z, 9.5, 0.5, 'wood_dark', -6.5));
		if (k + 1 < n) { const [x1, z1] = pt(k + 1); parts.push(stick([x, 1.2, z], [x1, 1.2, z1], 0.5, 'twig')); }
	}
	return parts;
}

// 高脚平台 + 晾鱼架
function stiltDeck(x, z) {
	const parts = [];
	for (const [dx, dz] of [[-10, -7], [0, -7], [10, -7], [-10, 7], [0, 7], [10, 7]]) { parts.push(post(x + dx, z + dz, 15, 0.8, 'wood_dark', -10.5)); }
	parts.push(part(place(new THREE.BoxGeometry(23, 1, 17, 8, 1, 1), { x, y: 5, z }), (c, f) => (Math.floor(f / 2) % 3 ? 'wood' : 'log_end')));
	// 晾鱼架：两头 A 字架，三道横杆上挂鱼
	for (const dx of [-8, 4]) {
		parts.push(stick([x + dx, 5.5, z - 3.6], [x + dx, 14, z], 0.6, 'wood_dark'), stick([x + dx, 5.5, z + 3.6], [x + dx, 14, z], 0.6, 'wood_dark'));
	}
	for (const [y, dz] of [[14, 0], [10.6, -1.7], [10.6, 1.7]]) {
		parts.push(stick([x - 8.5, y, z + dz], [x + 4.5, y, z + dz], 0.4, 'wood'));
		for (let fx = -7.4; fx <= 3.6; fx += 1.6) { parts.push(box(0.8, 2.8, 0.35, { x: x + fx, y: y - 1.5, z: z + dz }, (fx * 10) % 3 ? 'bone_shade' : 'chalk_shade')); }
	}
	// 平台后头一间小棚
	parts.push(box(6, 5, 5, { x: x + 8, y: 8, z: z - 4 }, 'wood'), gable(7, 6, 2.6, 10.5, 'thatch', 1802));
	parts[parts.length - 1] = place(parts[parts.length - 1], { x: x + 8, z: z - 4 });
	parts.push(...flag(x + 10.6, z + 7.6, 12, 4).map((g) => place(g, { y: 5.5 })));
	// 下水的梯子
	parts.push(stick([x - 4, -1, z + 10], [x - 4, 5.2, z + 8.4], 0.4, 'wood'), stick([x - 1.6, -1, z + 10], [x - 1.6, 5.2, z + 8.4], 0.4, 'wood'));
	for (let k = 0; k < 3; k++) { parts.push(stick([x - 4, 0.6 + k * 1.6, z + 9.6 - k * 0.4], [x - 1.6, 0.6 + k * 1.6, z + 9.6 - k * 0.4], 0.3, 'wood')); }
	return parts;
}

function fishingBoats() {
	const parts = [];
	parts.push(...stiltDeck(4, -28));
	parts.push(...boat(-18, 28, 0.5), ...boat(26, 30, -0.9));
	parts.push(...net(28, 4, 9));
	parts.push(...weir(-26, -6, 18, 2.2, 3.9, 11));
	return merge(parts);
}

// 祭潮渔场（潮汐，换渔村）：渔船和网，旁边一座小海蚀拱，拱下挂几串贝壳，水里露出几丛珊瑚
function coralClump(r, x, z) {
	const parts = [];
	const cols = ['coral_pink', 'coral_orange', 'coral_purple'];
	for (let k = 0; k < 4; k++) {
		const h = r.range(3, 6), a = r() * Math.PI * 2;
		const g = new THREE.CylinderGeometry(0.35, 0.8, h, 5);
		g.translate(0, h / 2, 0);
		bend(g, Math.cos(a) * 1.4, Math.sin(a) * 1.4, h);
		parts.push(part(place(g, { x: x + Math.cos(a) * 1.4, y: -2.4, z: z + Math.sin(a) * 1.4 }), cols[(((k + Math.floor(x)) % 3) + 3) % 3]));
	}
	return parts;
}

function tideFishery() {
	const r = rng(1811);
	const parts = [];
	parts.push(...boat(-30, 20, 0.6), ...boat(8, 34, -1.1));
	parts.push(...net(28, 20, 9));
	// 海蚀拱
	const ax = -4, az = -26;
	const rock = (g) => part(wobble(g, 1.1, 0.16, seedOf(r), 0.4), (c, f) => (c.y < 1.5 ? 'moss_dark' : f % 5 === 0 ? 'granite' : 'rock'));
	parts.push(rock(place(new THREE.BoxGeometry(7, 22, 7, 2, 4, 2), { x: ax - 10, y: 4, z: az })));
	parts.push(rock(place(new THREE.BoxGeometry(6, 20, 6.5, 2, 4, 2), { x: ax + 10, y: 3, z: az + 1 })));
	parts.push(rock(place(new THREE.BoxGeometry(28, 5.4, 7, 6, 1, 2), { x: ax, y: 15.6, z: az + 0.4, rz: 0.04 })));
	parts.push(...shellString(ax - 4, 13, az, 6), ...shellString(ax, 13, az + 0.6, 8), ...shellString(ax + 4, 13, az, 5));
	parts.push(...coralClump(r, 24, -22), ...coralClump(r, -30, -8), ...coralClump(r, 34, -4), ...coralClump(r, -14, 6));
	return merge(parts);
}

// 一串贝壳：一根绳，等距穿几片贝壳
function shellString(x, y, z, len) {
	const parts = [stick([x, y, z], [x, y - len, z], 0.2, 'twig')];
	for (let k = 1; k <= Math.floor(len / 1.6); k++) {
		parts.push(part(place(ico(0.75, 0), { x, y: y - k * 1.6, z, sz: 0.45 }), k % 2 ? 'coral_cream' : 'bone'));
	}
	return parts;
}

// ---------------------------------------------------------------- 伐木营地（林间空地：锯木台架着原木、两人拉的框锯，木料堆、树桩、小工棚）

function stump(x, z, rad, h) {
	const g = place(new THREE.CylinderGeometry(rad, rad * 1.15, h, 7), { x, y: h / 2, z });
	return part(g, (c) => (c.y > h - 0.01 ? 'log_end' : 'wood_dark'));
}

function lumberMill() {
	const r = rng(1901);
	const parts = [clearing(r, 26, ['sand_dark', 'log_end', 'mud'])];
	// 锯木台：两副 X 腿架起一根原木，中间竖一副框锯
	for (const dx of [-6, 6]) {
		parts.push(stick([dx, 0, -3], [dx, 6.6, 3], 0.7, 'wood_dark'), stick([dx, 0, 3], [dx, 6.6, -3], 0.7, 'wood_dark'));
	}
	parts.push(log(0, 7.4, 0, 20, 1.9));
	parts.push(stick([1.5, 1, -2.8], [1.5, 15, -2.8], 0.6, 'wood'), stick([1.5, 1, 2.8], [1.5, 15, 2.8], 0.6, 'wood'));
	parts.push(stick([1.5, 15, -3.4], [1.5, 15, 3.4], 0.6, 'wood'), stick([1.5, 1.4, -3.4], [1.5, 1.4, 3.4], 0.6, 'wood'));
	parts.push(box(0.2, 13.4, 0.6, { x: 1.5, y: 8.2 }, 'stone'));
	parts.push(...logPile(-15, 12, 13, 1.7, 0.3));
	for (let k = 0; k < 4; k++) { parts.push(box(12, 0.8, 2.6, { x: 15, y: 0.4 + k * 0.85, z: 12 + (k % 2) * 0.6, ry: -0.2 }, k % 2 ? 'log_end' : 'wood')); }
	for (const [x, z, rad] of [[20, -6, 2.2], [-22, -4, 2.6], [8, 22, 2], [-6, -22, 2.4]]) { parts.push(stump(x, z, rad, r.range(1.6, 2.8))); }
	// 树桩上插一把斧子
	parts.push(stick([20, 2.4, -6], [21.2, 6.4, -6.6], 0.45, 'wood'), box(1.8, 1.2, 0.4, { x: 20.4, y: 2.8, z: -6.2 }, 'stone'));
	// 小工棚
	parts.push(box(10, 5, 7, { x: 2, y: 2.5, z: -16, ry: 0.1 }, 'wood'), box(2.2, 3.6, 0.5, { x: 2.3, y: 1.8, z: -12.4, ry: 0.1 }, 'door'));
	parts.push(place(gable(8.6, 11.5, 3.4, 5, 'wood_dark', 1902), { x: 2, z: -16, ry: Math.PI / 2 + 0.1 }));
	parts.push(...tufts(r, 0, 0, 28, 8, 4, ['grass', 'grass_dark']));
	return merge(parts);
}

// ---------------------------------------------------------------- 状态：被破坏（不分种类）、在建三档

function pillaged() {
	const r = rng(2001);
	const parts = [];
	for (const [x, z, rad] of [[-12, -8, 12], [14, 10, 9], [-4, 20, 7]]) {
		parts.push(part(wobble(place(new THREE.CylinderGeometry(rad, rad, 0.6, 12), { x, y: 0.3, z }), rad * 0.15, 0.2, seedOf(r), 0), 'charred'));
		parts.push(part(wobble(place(new THREE.CylinderGeometry(rad * 0.4, rad * 0.4, 0.2, 8), { x: x + rad * 0.3, y: 0.68, z: z - rad * 0.2 }), rad * 0.08, 0.3, seedOf(r), 0), 'rock_ash'));
	}
	// 踩倒的篱笆：几根歪的桩，一截横杆掉在地上
	[[-30, -18, 0.3], [-24, -22, -0.5], [-18, -26, 1.2], [-12, -30, 0.2]].forEach(([x, z, lean], i) => {
		parts.push(part(place(new THREE.CylinderGeometry(0.5, 0.6, 5.4, 6), { x, y: 2.4, z, rz: lean, rx: i % 2 ? 0.4 : -0.2 }), 'wood_dark'));
	});
	parts.push(stick([-30, 0.5, -16], [-20, 0.5, -26], 0.8, 'twig'));
	// 翻倒的推车：车厢侧着，一只轮子掉在一边
	parts.push(part(place(new THREE.BoxGeometry(10, 4, 6), { x: 16, y: 3, z: -12, rx: 1.4, ry: 0.4 }), (c, f) => (f % 3 === 0 ? 'wood_dark' : 'wood')));
	parts.push(part(place(new THREE.CylinderGeometry(3, 3, 0.8, 10), { x: 20, y: 6.2, z: -7.6, rx: 0.2, ry: 0.4 }), 'wood_dark'));
	parts.push(part(place(new THREE.CylinderGeometry(3, 3, 0.8, 10), { x: 26, y: 0.4, z: -18 }), 'wood_dark'));
	// 散落的木板、碎石、一处还在冒烟
	for (let k = 0; k < 7; k++) {
		parts.push(box(r.range(5, 9), 0.6, 1.6, { x: r.range(-26, 26), y: 0.6, z: r.range(-10, 28), ry: r() * Math.PI, rz: r.range(-0.1, 0.1) }, k % 3 ? 'wood' : 'charred'));
	}
	for (let k = 0; k < 8; k++) { parts.push(boulder(r, r.range(-28, 28), r.range(-28, 28), r.range(0.8, 1.8), ['stone', 'rock_ash'])); }
	parts.push(part(place(ico(1, 0), { x: -12, y: 1, z: -8 }), 'ember'), part(place(ico(0.7, 0), { x: -8, y: 0.9, z: -4 }), 'ember'));
	parts.push(part(wobble(place(ico(2, 1), { x: -11, y: 6, z: -8 }), 0.4, 0.4, 2002), 'rock_ash'), part(wobble(place(ico(2.6, 1), { x: -9.6, y: 10, z: -7 }), 0.5, 0.4, 2003), 'steam_shade'));
	parts.push(...tufts(r, 0, 0, 34, 10, 4, ['dry_grass_dark', 'dry_grass']));
	return merge(parts);
}

// 工地共用：一片翻开的泥地、一堆石料、一垛木料
const SITE_W = 40, SITE_D = 30;

function siteGround(r) {
	const parts = [clearing(r, 40, ['mud', 'sand_dark', 'mud'])];
	for (const [x, z] of [[-34, 18], [-30, 24]]) { parts.push(box(6, 3.6, 4.6, { x, y: 1.8, z, ry: 0.2 }, 'granite_light')); }
	parts.push(box(6, 3.6, 4.6, { x: -32, y: 5.4, z: 21, ry: -0.1 }, 'granite_light'));
	parts.push(...logPile(30, 22, 12, 1.6, -0.3));
	return parts;
}

// 在建 1：钉了标桩、拉了绳
function building1() {
	const r = rng(2101);
	const parts = siteGround(r);
	const corners = [[-SITE_W / 2, -SITE_D / 2], [SITE_W / 2, -SITE_D / 2], [SITE_W / 2, SITE_D / 2], [-SITE_W / 2, SITE_D / 2]];
	for (let k = 0; k < 4; k++) {
		const [x0, z0] = corners[k], [x1, z1] = corners[(k + 1) % 4];
		parts.push(post(x0, z0, 4, 0.5, 'wood'), post((x0 + x1) / 2, (z0 + z1) / 2, 3, 0.4, 'wood'));
		parts.push(stick([x0, 3.4, z0], [x1, 3.4, z1], 0.25, 'felt_shade'));
	}
	parts.push(stick([-SITE_W / 2, 2.4, 0], [SITE_W / 2, 2.4, 0], 0.25, 'felt_shade'));
	// 挖开的基槽
	parts.push(box(SITE_W - 4, 0.4, 3, { y: 0.55, z: -SITE_D / 2 + 3 }, 'sod_dark'), box(3, 0.4, SITE_D - 6, { x: -SITE_W / 2 + 3, y: 0.55 }, 'sod_dark'));
	parts.push(...flag(SITE_W / 2 + 4, -SITE_D / 2, 12, 5));
	return merge(parts);
}

// 一圈墙：w × d，高 h（每面墙一个高度），厚 t
function walls(w, d, hs, t) {
	const parts = [];
	const seg = [[0, -d / 2, w, t], [0, d / 2, w, t], [-w / 2, 0, t, d], [w / 2, 0, t, d]];
	seg.forEach(([x, z, sx, sz], i) => {
		const h = hs[i];
		const g = new THREE.BoxGeometry(sx, h, sz, Math.max(1, Math.round(sx / 5)), Math.max(1, Math.round(h / 2.5)), Math.max(1, Math.round(sz / 5)));
		place(g, { x, y: h / 2, z });
		parts.push(part(g, (c) => ((Math.floor(c.y / 2.5) + Math.floor((c.x + c.z + 100) / 5)) % 3 === 0 ? 'stone' : 'granite_light')));
	});
	return parts;
}

// 一排脚手架：沿 x 从 x0 到 x1，离墙 z，层高 levels
function scaffold(x0, x1, z, top, levels) {
	const parts = [];
	for (let x = x0; x <= x1 + 0.01; x += (x1 - x0) / Math.round((x1 - x0) / 9)) {
		parts.push(post(x, z, top, 0.45, 'wood'), post(x, z + 4, top, 0.45, 'wood'));
	}
	for (const y of levels) {
		parts.push(box(x1 - x0 + 2, 0.5, 4.4, { x: (x0 + x1) / 2, y, z: z + 2 }, 'wood_dark'));
		parts.push(stick([x0, y + 2.4, z + 4], [x1, y + 2.4, z + 4], 0.3, 'wood'));
	}
	return parts;
}

// 在建 2：打好的石地基，围一圈矮脚手架
function building2() {
	const r = rng(2201);
	const parts = siteGround(r);
	parts.push(...walls(SITE_W, SITE_D, [4, 4, 4, 4], 3));
	parts.push(...walls(SITE_W * 0.4, SITE_D * 0.5, [2.6, 2.6, 2.6, 2.6], 2).map((g) => place(g, { x: 8, z: -3 })));
	parts.push(...scaffold(-SITE_W / 2, SITE_W / 2, SITE_D / 2 + 1.5, 8, [4.5]));
	parts.push(...flag(SITE_W / 2 + 4, -SITE_D / 2, 12, 5));
	return merge(parts);
}

// 在建 3：墙起了大半，高脚手架，一架罗马踏轮起重机正在吊石块
function treadwheel(x, z, ry) {
	const parts = [];
	const R = 6.4, Y = 7.4;
	for (const dz of [-2.4, 2.4]) {
		parts.push(part(place(new THREE.TorusGeometry(R, 0.45, 4, 16), { y: Y, z: dz }), 'wood'));
		for (let k = 0; k < 4; k++) { const a = (k * Math.PI) / 4; parts.push(stick([Math.cos(a) * R, Y + Math.sin(a) * R, dz], [-Math.cos(a) * R, Y - Math.sin(a) * R, dz], 0.35, 'wood_dark')); }
	}
	for (let k = 0; k < 12; k++) { const a = (k * Math.PI * 2) / 12; parts.push(stick([Math.cos(a) * R, Y + Math.sin(a) * R, -2.4], [Math.cos(a) * R, Y + Math.sin(a) * R, 2.4], 0.35, 'wood')); }
	parts.push(stick([0, Y, -4], [0, Y, 4], 0.7, 'wood_dark'));
	for (const dz of [-3.8, 3.8]) { parts.push(stick([-3.6, 0, dz], [0, Y + 0.5, dz], 0.7, 'wood_dark'), stick([3.6, 0, dz], [0, Y + 0.5, dz], 0.7, 'wood_dark')); }
	// 吊臂：从轮子后面斜着伸到墙上面，绳子吊一块方石
	parts.push(stick([-2, 0, 0], [-12, 25, 0], 0.9, 'wood_dark'), stick([3, 0, 0], [-12, 25, 0], 0.7, 'wood_dark'));
	parts.push(stick([-12, 25, 0], [-12, 17, 0], 0.25, 'thatch'), stick([-12, 25, 0], [0, Y, 0], 0.2, 'thatch'));
	parts.push(box(4.6, 3, 3.4, { x: -12, y: 15.5 }, 'granite_light'));
	return parts.map((g) => place(g, { x, z, ry }));
}

function building3() {
	const r = rng(2301);
	const parts = siteGround(r);
	parts.push(...walls(SITE_W, SITE_D, [14, 10, 12, 8], 3));
	parts.push(...scaffold(-SITE_W / 2, SITE_W / 2, SITE_D / 2 + 1.5, 18, [6, 12]));
	parts.push(...scaffold(-SITE_D / 2, SITE_D / 2, SITE_W / 2 + 1.5, 14, [6]).map((g) => place(g, { ry: Math.PI / 2 })));
	parts.push(...treadwheel(4, -SITE_D / 2 - 9, 0));
	parts.push(...flag(-SITE_W / 2 - 4, -SITE_D / 2, 14, 5));
	return merge(parts);
}

const M = (name, build) => ({ name, build });

export const IMPROVEMENTS = [
	M('Prim_Imp_Farm', farm),
	M('Prim_Imp_Mine', mine),
	M('Prim_Imp_Quarry', () => quarry(false)),
	M('Prim_Imp_Pasture', pasture),
	M('Prim_Imp_Camp', camp),
	M('Prim_Imp_Plantation', plantation),
	M('Prim_Imp_FishingBoats', fishingBoats),
	M('Prim_Imp_LumberMill', lumberMill),
	M('Prim_Imp_NomadTents', nomadTents),
	M('Prim_Imp_TideFishery', tideFishery),
	M('Prim_Imp_BurnField', burnField),
	M('Prim_Imp_WatchQuarry', () => quarry(true)),
	M('Prim_Imp_SerpentDen', serpentDen),
	M('Prim_Imp_DreamGarden', dreamGarden),
	M('Prim_Imp_FrostMine', frostMine),
	M('Prim_Imp_HunterCamp', hunterCamp),
	M('Prim_Imp_YellowFlowerField', yellowFlowerField),
	M('Prim_State_Pillaged', pillaged),
	M('Prim_State_Building1', building1),
	M('Prim_State_Building2', building2),
	M('Prim_State_Building3', building3),
];
