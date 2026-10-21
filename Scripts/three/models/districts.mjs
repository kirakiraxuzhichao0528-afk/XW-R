// 区域底座、城墙、民居（低模地图美术 M-8 B-1；美术总纲第四节乙「远古：低矮、圆形或长屋、木骨泥墙、立石」）。
// 区域格学《文明6》：底座 + 每栋楼一件（楼在 B-2 起）；底座矮（10 厘米左右）、不超出格子（内切圆 100），楼站在上面。
// 坐标：原点在格心、底部贴地、Y 朝上；格是尖顶六边形，角朝 ±Z（导进 UE 是 ±Y），平边朝 ±X。
// 城墙段：原点在格边中点、朝 +X（格外），沿 Z 铺满一条边（115.5），往格内收 6 厘米；渲染器按边转（同神迹的 Edge 摆法）。
// 文明色：`civ` / `civ_dark`（顶点色 A = 0.5，母材质乘上文明色）。
import { THREE, part, place, merge, wobble, beam, rng } from '../lib.mjs';
import { tufts, boulder } from './groups.mjs';

const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);
const seedOf = (r) => Math.floor(r() * 9999);
const EDGE = 115.47;

// 不规则的平片（地面、铺装）
function slab(r, rad, h, col, seg = 16, jag = 0.06) {
	const g = new THREE.CylinderGeometry(rad, rad * 1.02, h, seg, 1);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const k = 1 + r.range(-jag, jag);
		p.setX(i, p.getX(i) * k);
		p.setZ(i, p.getZ(i) * k);
	}
	g.translate(0, h / 2 - 0.2, 0);
	return typeof col === 'function' ? part(g, col) : part(g, col);
}

// 地面上几块不规则的色斑（土、草、灰），给平片添点变化；不按扇面分色（扇面分色远看像饼图）
function patches(r, n, maxD, top, cols) {
	const out = [];
	for (let k = 0; k < n; k++) {
		const a = r() * Math.PI * 2, d = maxD * Math.sqrt(r()), rad = r.range(6, 14);
		const g = new THREE.CylinderGeometry(rad, rad, 0.4, 7, 1);
		const p = g.attributes.position;
		for (let i = 0; i < p.count; i++) {
			const q = 1 + r.range(-0.3, 0.3);
			p.setX(i, p.getX(i) * q);
			p.setZ(i, p.getZ(i) * q * 0.7);
		}
		out.push(part(place(g, { x: Math.cos(a) * d, y: top + 0.1, z: Math.sin(a) * d, ry: r() * 3 }), cols[k % cols.length]));
	}
	return out;
}

function post(x, z, h, rr, col) {
	return part(place(new THREE.CylinderGeometry(rr * 0.85, rr, h, 6), { x, y: h / 2, z }), col);
}

// 一面幡：竖杆 + 一块文明色的布（两段，下摆歪一点）
function banner(x, z, h, w) {
	const parts = [post(x, z, h, 1.2, 'wood_dark')];
	parts.push(part(place(new THREE.BoxGeometry(0.6, h * 0.32, w), { x: x + 0.8, y: h * 0.78, z: z + w / 2 + 0.8 }), 'civ'));
	parts.push(part(place(new THREE.BoxGeometry(0.6, h * 0.08, w), { x: x + 0.8, y: h * 0.58, z: z + w / 2 + 0.8, rx: 0.15 }), 'civ_dark'));
	return parts;
}

// ---------------------------------------------------------------- 底座

// 内城：一圈夯土地，中间一个石圈火塘（远古聚落的中心）
function cityCenterBase() {
	const r = rng(701);
	const parts = [slab(r, 84, 1.6, 'adobe_dark', 18, 0.05), ...patches(r, 7, 66, 1.4, ['mud', 'adobe'])];
	for (let k = 0; k < 9; k++) {
		const a = (k / 9) * Math.PI * 2;
		parts.push(boulder(r, Math.cos(a) * 7, Math.sin(a) * 7, 2.4, ['stone', 'rock']));
		parts[parts.length - 1].translate(0, 1.4, 0);
	}
	parts.push(part(place(new THREE.CylinderGeometry(5.5, 5.5, 0.6, 8), { y: 1.9 }), 'charred'));
	parts.push(part(wobble(place(ico(2.6, 0), { y: 3, sy: 0.6 }), 0.4, 0.3, 701, 0.2), 'ember'));
	return merge(parts);
}

// 圣所：一圈立石围着圆形石铺地（巨石阵、石圈）
function holySiteBase() {
	const r = rng(702);
	const parts = [slab(r, 78, 1.4, 'sod', 18), slab(r, 52, 2.2, 'stone', 14), ...patches(r, 4, 36, 2.0, ['granite'])];
	for (let k = 0; k < 11; k++) {
		const a = (k / 11) * Math.PI * 2 + 0.2, d = 64, h = r.range(8, 12);
		const g = wobble(new THREE.BoxGeometry(5, h, 3.2, 1, 2, 1), 0.5, 0.2, seedOf(r), 0.2);
		place(g, { x: Math.cos(a) * d, y: h / 2 + 1, z: Math.sin(a) * d, ry: -a });
		parts.push(part(g, (c, f) => (f % 2 ? 'granite' : 'granite_light')));
	}
	return merge(parts);
}

// 秘学院：方形石铺院子，四角各一根矮石柱
function campusBase() {
	const r = rng(703);
	const parts = [slab(r, 82, 1.2, 'sod', 18)];
	const court = new THREE.BoxGeometry(108, 2.4, 108, 6, 1, 6);
	court.translate(0, 1.2, 0);
	parts.push(part(court, (c) => (((Math.floor((c.x + 60) / 18) * 7 + Math.floor((c.z + 60) / 18) * 13) % 5) < 2 ? 'pebble_light' : 'granite_light')));   // 石板两种相近的灰，乱序不成棋盘
	for (const [x, z] of [[-48, -48], [48, -48], [-48, 48], [48, 48]]) {
		parts.push(part(place(new THREE.CylinderGeometry(3.2, 3.8, 10, 6), { x, y: 7, z }), 'chalk'));
		parts.push(part(place(new THREE.BoxGeometry(8, 1.6, 8), { x, y: 12.8, z }), 'chalk_shade'));
	}
	return merge(parts);
}

// 英灵殿：踩实的练武场，一圈木栅栏（前面留口），场边一根练靶桩
function encampmentBase() {
	const r = rng(704);
	const parts = [slab(r, 80, 1.6, 'mud', 18), ...patches(r, 6, 60, 1.4, ['dry_grass_dark'])];
	for (let k = 0; k < 30; k++) {
		const a = (k / 30) * Math.PI * 2;
		if (Math.abs(Math.sin(a) - 1) < 0.08) { continue; }   // +Z（南，朝镜头）留门
		const h = r.range(9, 12);
		parts.push(part(place(new THREE.ConeGeometry(1.8, h, 5), { x: Math.cos(a) * 74, y: h / 2 + 1, z: Math.sin(a) * 74 }), k % 3 ? 'wood' : 'wood_dark'));
	}
	parts.push(post(-30, -20, 14, 1.6, 'wood_dark'), part(place(new THREE.BoxGeometry(10, 1.4, 1.4), { x: -30, y: 11, z: -20 }), 'wood'));
	parts.push(part(place(new THREE.CylinderGeometry(4, 4, 1.2, 10), { x: -30, y: 8, z: -18.5, rx: Math.PI / 2 }), 'civ'));
	return merge(parts);
}

// 圣林：一圈界石，地上一层落叶
function preserveBase() {
	const r = rng(705);
	const parts = [slab(r, 80, 1.4, 'dry_grass_dark', 20, 0.08), ...patches(r, 8, 62, 1.2, ['moss_dark', 'ochre'])];
	for (let k = 0; k < 14; k++) {
		const a = (k / 14) * Math.PI * 2;
		parts.push(boulder(r, Math.cos(a) * 72, Math.sin(a) * 72, r.range(3.2, 4.4), ['moss', 'rock']));
	}
	for (let k = 0; k < 26; k++) {   // 落叶片
		const a = r() * Math.PI * 2, d = 66 * Math.sqrt(r());
		parts.push(part(place(new THREE.CircleGeometry(r.range(1.5, 2.6), 5), { x: Math.cos(a) * d, y: 1.6, z: Math.sin(a) * d, rx: -Math.PI / 2, rz: r() * 3 }), ['ochre', 'acacia', 'danxia_orange'][k % 3]));
	}
	return merge(parts);
}

// 王城：石铺广场，两根挂文明色幡的旗杆
function governmentBase() {
	const r = rng(706);
	const parts = [slab(r, 82, 1.2, 'sod', 18), slab(r, 70, 2.6, 'granite_light', 6, 0)];
	parts.push(...banner(-46, 30, 42, 12), ...banner(46, 30, 42, 12));
	return merge(parts);
}

// 工匠区：泥地工场，木料堆、石砧、一个工棚的石地基
function workshopBase() {
	const r = rng(707);
	const parts = [slab(r, 80, 1.6, 'mud', 18), ...patches(r, 6, 60, 1.4, ['charred', 'dry_grass_dark'])];
	for (let i = 0; i < 3; i++) {
		for (let j = 0; j < 3 - i; j++) {
			parts.push(part(place(new THREE.CylinderGeometry(2.8, 2.8, 28, 7), { x: 40, y: 3.4 + i * 5, z: 30 + (j - (2 - i) / 2) * 5.8, rx: Math.PI / 2 }), (i + j) % 2 ? 'wood' : 'log_end'));
		}
	}
	parts.push(part(wobble(place(new THREE.BoxGeometry(9, 7, 6), { x: -36, y: 4.6, z: 34 }), 0.6, 0.2, 707, 0.2), 'granite_dark'));
	const outline = [[-30, -40], [30, -40], [30, -6], [-30, -6]];
	for (let i = 0; i < 4; i++) {
		const a = outline[i], b = outline[(i + 1) % 4];
		parts.push(part(beam([a[0], 2.4, a[1]], [b[0], 2.4, b[1]], 4, 3), 'stone'));
	}
	return merge(parts);
}

// 行会区：石铺地上几张摆摊的木台，台上撑文明色的布篷
function commercialBase() {
	const r = rng(708);
	const parts = [slab(r, 80, 1.6, 'sandstone', 18), ...patches(r, 6, 60, 1.4, ['sandstone_dark'])];
	for (const [x, z, a] of [[-40, 36, 0.2], [0, 46, 0], [40, 36, -0.2]]) {
		const top = new THREE.BoxGeometry(18, 1.4, 9);
		place(top, { x, y: 7, z, ry: a });
		parts.push(part(top, 'wood'));
		for (const [dx, dz] of [[-8, -4], [8, -4], [-8, 4], [8, 4]]) {
			const p0 = new THREE.Vector3(dx, 0, dz).applyAxisAngle(new THREE.Vector3(0, 1, 0), a);
			parts.push(post(x + p0.x, z + p0.z, 14, 0.8, 'wood_dark'));
		}
		parts.push(part(place(new THREE.BoxGeometry(20, 0.6, 11), { x, y: 14.4, z, ry: a, rx: 0.12 }), 'civ'));
		parts.push(part(place(new THREE.BoxGeometry(4, 3, 4), { x: x - 4, y: 9.2, z }), 'pebble'), part(place(ico(2, 0), { x: x + 4, y: 9.4, z }), 'flower_red'));
	}
	return merge(parts);
}

// 港湾：伸进水里的木栈桥（水面 y = 0，桩子插进水下）
function harborBase() {
	const r = rng(709);
	const parts = [];
	const deck = (x0, z0, x1, z1, w) => {
		const len = Math.hypot(x1 - x0, z1 - z0), a = Math.atan2(x1 - x0, z1 - z0);
		for (let s = 0; s < len; s += 5.5) {
			const t = s / len;
			parts.push(part(place(new THREE.BoxGeometry(w, 1.2, 4.8), { x: x0 + (x1 - x0) * t, y: 4.6, z: z0 + (z1 - z0) * t, ry: a }), Math.floor(s / 5.5) % 3 ? 'wood' : 'wood_dark'));
		}
		for (let s = 0; s <= len; s += 16) {
			const t = s / len, nx = Math.cos(a) * w * 0.45, nz = -Math.sin(a) * w * 0.45;
			for (const side of [-1, 1]) {
				parts.push(part(place(new THREE.CylinderGeometry(1.3, 1.5, 30, 6), { x: x0 + (x1 - x0) * t + side * nx, y: -10, z: z0 + (z1 - z0) * t + side * nz }), 'wood_dark'));
			}
		}
	};
	deck(0, -70, 0, 50, 14);
	deck(-40, 10, 40, 10, 10);
	parts.push(...banner(0, 52, 30, 9));
	for (let k = 0; k < 4; k++) { parts.push(part(place(new THREE.CylinderGeometry(3, 3, 5, 8), { x: 36 - k * 7, y: 7.6, z: 6 }), k % 2 ? 'wood' : 'log_end')); }
	return merge(parts);
}

// ---------------------------------------------------------------- 远古城墙（格边段）

// 直墙：夯土墙身 + 墙头一排削尖的木桩
function wallStraight() {
	const r = rng(711);
	const parts = [];
	const g = new THREE.BoxGeometry(6, 13, EDGE + 4, 1, 2, 8);
	g.translate(-6, 6.5, 0);
	wobble(g, 0.8, 0.12, 711, 0.1);
	parts.push(part(g, (c, f) => (f % 3 ? 'adobe_dark' : 'adobe')));
	for (let z = -EDGE / 2; z <= EDGE / 2; z += 4.6) {
		const h = r.range(7, 9);
		parts.push(part(place(new THREE.ConeGeometry(1.6, h, 5), { x: -6, y: 13 + h / 2, z }), 'wood'));
	}
	return merge(parts);
}

// 城门：中间留 26 厘米的门洞，两根门柱、一根门楣，门楣上一面文明色幡
function wallGate() {
	const r = rng(712);
	const parts = [];
	const half = (EDGE + 4 - 26) / 2;
	for (const side of [-1, 1]) {
		const g = new THREE.BoxGeometry(6, 13, half, 1, 2, 4);
		g.translate(-6, 6.5, side * (13 + half / 2));
		wobble(g, 0.8, 0.12, 712 + side, 0.1);
		parts.push(part(g, (c, f) => (f % 3 ? 'adobe_dark' : 'adobe')));
		for (let z = 13; z <= 13 + half; z += 4.6) {
			const h = r.range(7, 9);
			parts.push(part(place(new THREE.ConeGeometry(1.6, h, 5), { x: -6, y: 13 + h / 2, z: side * z }), 'wood'));
		}
		parts.push(post(-6, side * 13, 26, 2.4, 'wood_dark'));
	}
	parts.push(part(place(new THREE.BoxGeometry(4, 3, 30), { x: -6, y: 24 }), 'wood_dark'));
	parts.push(part(place(new THREE.BoxGeometry(0.6, 8, 10), { x: -3.4, y: 19 }), 'civ'));
	return merge(parts);
}

// ---------------------------------------------------------------- 民居（温带，远古）

// 木骨泥墙长屋：浅色泥墙、深色木骨架，茅草两坡顶，山墙一头开门
function longhouse(seed) {
	const r = rng(seed);
	const L = 30, W = 14, H = 9;
	const parts = [part(place(new THREE.BoxGeometry(W, H, L), { y: H / 2 }), 'adobe_light')];
	for (const z of [-L / 2, -L / 6, L / 6, L / 2]) {   // 木骨
		for (const x of [-W / 2, W / 2]) { parts.push(part(place(new THREE.BoxGeometry(1.2, H, 1.2), { x: x + (x > 0 ? 0.2 : -0.2), y: H / 2, z }), 'wood_dark')); }
	}
	parts.push(part(place(new THREE.BoxGeometry(W + 0.6, 1, L + 0.6), { y: H - 0.5 }), 'wood_dark'));
	const shape = new THREE.Shape([new THREE.Vector2(-W / 2 - 2.5, 0), new THREE.Vector2(W / 2 + 2.5, 0), new THREE.Vector2(0, 10)]);
	const roof = new THREE.ExtrudeGeometry(shape, { depth: L + 4, bevelEnabled: false });
	roof.translate(0, H, -(L + 4) / 2);
	wobble(roof, 0.5, 0.2, seed, 0.2);
	parts.push(part(roof, (c, f) => (f % 4 === 0 ? 'thatch_dark' : 'thatch')));
	parts.push(part(place(new THREE.BoxGeometry(4, 6, 0.6), { y: 3, z: L / 2 + 0.3 }), 'door'));
	parts.push(part(beam([0, H + 10, -L / 2 - 2], [0, H + 10, L / 2 + 2], 1.2, 1.2), 'civ_dark'));   // 屋脊压条：文明色
	parts.push(...tufts(r, 0, 0, 20, 6, 6, ['grass', 'grass_dark']));
	return merge(parts);
}

const M = (name, build) => ({ name, build });

export const DISTRICTS = [
	M('Prim_District_CityCenter', cityCenterBase),
	M('Prim_District_HolySite', holySiteBase),
	M('Prim_District_Campus', campusBase),
	M('Prim_District_Encampment', encampmentBase),
	M('Prim_District_Preserve', preserveBase),
	M('Prim_District_GovernmentPlaza', governmentBase),
	M('Prim_District_Workshop', workshopBase),
	M('Prim_District_Commercial', commercialBase),
	M('Prim_District_Harbor', harborBase),
	M('Prim_Wall_Ancient_Straight', wallStraight),
	M('Prim_Wall_Ancient_Gate', wallGate),
	M('Prim_House_Longhouse_A', () => longhouse(721)),
	M('Prim_House_Longhouse_B', () => longhouse(722)),
];
