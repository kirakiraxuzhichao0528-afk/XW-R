// 远古的楼（低模地图美术 M-8 B-2；美术总纲第四节乙「远古：新石器到青铜早期，低矮、圆形或长屋，木骨泥墙、巨石、图腾柱」，丙「神的母题」）。
// 每栋楼一件，站在区域底座上：原点在楼的占地中心、底部贴地、Y 朝上，门朝 +Z（导进 UE 是 +Y，朝镜头）；单位厘米。
// 在格里摆哪写在 MapModels.csv 的 OffsetX / OffsetY（= 这里的 x / z，格心 0）：后排中间 (0, -36) 一带放主楼，前左 / 前右留给别的楼。
// 文明色：`civ` / `civ_dark`（顶点色 A = 0.5，母材质乘上文明色）。
import { THREE, part, place, merge, wobble, bend, beam, rng } from '../lib.mjs';
import { tufts, boulder } from './groups.mjs';

const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);
const seedOf = (r) => Math.floor(r() * 9999);
const EDGE = 115.47;

function post(x, z, h, rr, col, y0 = 0) {
	return part(place(new THREE.CylinderGeometry(rr * 0.85, rr, h, 6), { x, y: y0 + h / 2, z }), col);
}

function box(w, h, d, t, col) {
	return part(place(new THREE.BoxGeometry(w, h, d), t), col);
}

// 两坡顶：屋脊沿 Z，宽 w（含出檐）、长 len、高 rise，檐口在 y
function gable(w, len, rise, y, col, seed = 1) {
	const shape = new THREE.Shape([new THREE.Vector2(-w / 2, 0), new THREE.Vector2(w / 2, 0), new THREE.Vector2(0, rise)]);
	const g = new THREE.ExtrudeGeometry(shape, { depth: len, bevelEnabled: false });
	g.translate(0, y, -len / 2);
	wobble(g, 0.4, 0.2, seed, 0.2);
	return part(g, col);
}

// 圆锥顶（圆屋、帐篷）
function coneRoof(rad, h, y, col, seg = 10, seed = 1) {
	const g = new THREE.ConeGeometry(rad, h, seg, 2);
	g.translate(0, y + h / 2, 0);
	wobble(g, 0.5, 0.2, seed, 0.2);
	return part(g, col);
}

// 一面幡：竖杆 + 文明色的布
function banner(x, z, h, w) {
	return [
		post(x, z, h, 1.1, 'wood_dark'),
		box(0.6, h * 0.3, w, { x: x + 0.8, y: h * 0.8, z: z + w / 2 + 0.6 }, 'civ'),
		box(0.6, h * 0.07, w, { x: x + 0.8, y: h * 0.62, z: z + w / 2 + 0.6, rx: 0.15 }, 'civ_dark'),
	];
}

// 一块不太规整的石头（立石、石板）
function slab(w, h, d, t, col, seed) {
	const g = new THREE.BoxGeometry(w, h, d, 1, 2, 1);
	wobble(g, Math.min(w, d) * 0.12, 0.25, seed, 0.15);
	return part(place(g, t), col);
}

// 一团叶冠：上半亮、下半暗
function crown(r, x, y, z, s, lo, hi) {
	const g = wobble(place(ico(s), { x, y, z, sy: 0.82 }), s * 0.13, 0.14, seedOf(r), 0.4);
	return part(g, (c) => (c.y > y + s * 0.15 ? hi : lo));
}

// ---------------------------------------------------------------- 内城

// 王座大厅：迈锡尼的 megaron —— 石台基上一座长方形大厅，山墙朝前，前面四柱门廊，两坡茅草顶，屋脊一道文明色；门前两面幡
function palace() {
	const r = rng(801);
	const parts = [box(58, 3, 46, { y: 1.5 }, 'stone')];
	parts.push(box(16, 1.5, 6, { y: 0.75, z: 25 }, 'stone'), box(12, 1.5, 4, { y: 0.75, z: 29 }, 'granite_light'));   // 门前台阶
	const hall = new THREE.BoxGeometry(40, 15, 30, 4, 2, 3);
	wobble(hall, 0.5, 0.15, 801, 0.1);
	parts.push(part(place(hall, { y: 3 + 7.5, z: -5 }), 'adobe_light'));
	for (const x of [-20, -7, 7, 20]) { parts.push(box(1.4, 15, 1.4, { x, y: 10.5, z: 10.4 }, 'wood_dark')); }   // 正面木骨
	parts.push(box(41, 1.4, 31, { y: 17.5, z: -5 }, 'wood_dark'));
	for (const x of [-15, -5, 5, 15]) { parts.push(post(x, 17, 15, 1.6, 'wood', 3)); }   // 门廊四柱
	parts.push(box(42, 1.6, 2, { y: 18.2, z: 17 }, 'wood_dark'));
	parts.push(gable(48, 44, 16, 18.6, (c, f) => (f % 5 === 0 ? 'thatch_dark' : 'thatch'), 801));
	parts.push(part(place(new THREE.BoxGeometry(2, 1.6, 45), { y: 34.4 }), 'civ'));   // 屋脊压条
	parts.push(box(7, 10, 0.6, { y: 8, z: 10.4 }, 'door'));
	parts.push(box(3, 3, 3, { y: 36.2, z: -6 }, 'charred'));   // 屋顶烟口
	parts.push(...banner(-26, 22, 34, 9), ...banner(24, 22, 34, 9));
	parts.push(...tufts(r, 0, 0, 30, 6, 4, ['grass', 'grass_dark']));
	return merge(parts);
}

// 旧日方尖碑：一根细高的立石（卡纳克的立石），上细下粗、几道刻纹，根部一圈小石
function monument() {
	const r = rng(802);
	const g = new THREE.BoxGeometry(8, 40, 6, 1, 6, 1);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = (p.getY(i) + 20) / 40, k = 1 - 0.45 * t;
		p.setX(i, p.getX(i) * k);
		p.setZ(i, p.getZ(i) * k);
		if (t > 0.99) { p.setX(i, p.getX(i) * 0.4); }
	}
	wobble(g, 0.5, 0.2, 802, 0.1);
	const parts = [part(place(g, { y: 21 }), (c) => (Math.floor(c.y / 6) % 3 === 1 ? 'granite_dark' : 'granite'))];
	parts.push(box(14, 2, 12, { y: 1 }, 'stone'));
	for (let k = 0; k < 7; k++) {
		const a = (k / 7) * Math.PI * 2;
		parts.push(boulder(r, Math.cos(a) * 10, Math.sin(a) * 10, 1.8, ['stone', 'rock']));
	}
	return merge(parts);
}

// 家宅：铁器时代的圆屋（泥墙、锥形茅草顶）+ 旁边一座四柱高脚粮仓
function granary() {
	const r = rng(803);
	const wall = new THREE.CylinderGeometry(14, 14.5, 10, 12, 1);
	wobble(wall, 0.4, 0.2, 803, 0.1);
	const parts = [part(place(wall, { x: -5, y: 5 }), 'adobe_light')];
	parts.push(coneRoof(18, 17, 9, (c, f) => (f % 4 === 0 ? 'thatch_dark' : 'thatch'), 12, 803));
	parts[parts.length - 1].translate(-5, 0, 0);
	parts.push(box(5, 7, 0.6, { x: -5, y: 3.5, z: 14.3 }, 'door'));
	for (const [x, z] of [[12, -8], [20, -8], [12, 0], [20, 0]]) { parts.push(post(x, z, 7, 0.9, 'wood_dark')); }
	parts.push(box(10, 7, 10, { x: 16, y: 10.5, z: -4 }, 'wood'));
	parts.push(gable(13, 12, 6, 14, 'thatch', 804));
	parts[parts.length - 1].translate(16, 0, -4);
	parts.push(...tufts(r, 0, 4, 22, 6, 4, ['grass', 'dry_grass']));
	return merge(parts);
}

// ---------------------------------------------------------------- 圣所

// 祭坛：石桌墓（三块立石顶一块大石板，爱尔兰普尔纳布龙），前面一个火盆
function shrine() {
	const parts = [];
	parts.push(slab(4, 11, 10, { x: -9, y: 5.5, z: -2, rz: 0.06 }, 'granite', 811));
	parts.push(slab(4, 10, 9, { x: 9, y: 5, z: -1, rz: -0.05 }, 'granite', 812));
	parts.push(slab(12, 9, 3.5, { y: 4.5, z: -7 }, 'granite_light', 813));
	parts.push(slab(26, 3.4, 18, { y: 12, z: -2, rz: 0.05 }, 'granite_light', 814));
	parts.push(part(place(new THREE.CylinderGeometry(4, 2.6, 3.4, 8), { y: 3.4, z: 14 }), 'stone'));
	parts.push(post(0, 14, 2, 1.2, 'stone'));
	parts.push(part(wobble(place(ico(2.6, 0), { y: 5.8, z: 14, sy: 0.7 }), 0.4, 0.3, 815, 0.2), 'ember'));
	parts.push(box(4, 1.2, 3, { x: -6, y: 0.6, z: 11 }, 'flower_red'), box(3, 1.2, 3, { x: 6, y: 0.6, z: 11 }, 'bone'));
	return merge(parts);
}

// 先祖石冢：带墓室的圆形石冢（纽格莱奇一类），正面墓道口，围一圈小立石
function ancestorCairn() {
	const r = rng(821);
	const mound = wobble(place(ico(17, 2), { y: 0, sy: 0.6 }), 1.2, 0.18, 821, 0.3);
	const parts = [part(mound, (c, f) => (f % 3 === 0 ? 'granite' : f % 3 === 1 ? 'stone' : 'sod'))];
	parts.push(slab(3, 9, 3, { x: -4.5, y: 4.5, z: 15 }, 'granite_light', 822), slab(3, 9, 3, { x: 4.5, y: 4.5, z: 15 }, 'granite_light', 823));
	parts.push(slab(13, 3, 4, { y: 10, z: 15 }, 'granite_light', 824));
	parts.push(box(6, 7.5, 1, { y: 3.8, z: 15.6 }, 'window'));
	for (let k = 0; k < 9; k++) {
		const a = (k / 9) * Math.PI * 2 + 0.35;
		if (Math.abs(Math.sin(a) - 1) < 0.2) { continue; }   // 墓道口前不放
		const h = r.range(5, 8);
		parts.push(slab(2.6, h, 2, { x: Math.cos(a) * 23, y: h / 2, z: Math.sin(a) * 23, ry: -a }, 'granite', 825 + k));
	}
	return merge(parts);
}

// 神谕石台：三级石台，顶上一块蛋形圣石（德尔斐的 omphalos），两边两个火盆
function oracleStone() {
	const parts = [];
	[[19, 0], [14, 3], [9.5, 6]].forEach(([rad, y], i) => {
		parts.push(part(place(new THREE.CylinderGeometry(rad, rad + 0.6, 3, 8), { y: y + 1.5, ry: i * 0.2 }), i % 2 ? 'granite_light' : 'stone'));
	});
	const egg = wobble(place(ico(5.5, 2), { y: 14.5, sy: 1.35 }), 0.3, 0.3, 831, 0.2);
	parts.push(part(egg, (c) => (Math.abs(Math.sin(c.x * 0.9) + Math.cos(c.z * 0.9)) < 0.35 ? 'ochre_dark' : 'chalk')));   // 网纹
	for (const x of [-15, 15]) {
		parts.push(post(x, 12, 9, 1, 'granite_dark', 3), part(place(new THREE.CylinderGeometry(2.6, 1.6, 2, 8), { x, y: 13, z: 12 }), 'granite_dark'));
		parts.push(part(wobble(place(ico(1.8, 0), { x, y: 14.6, z: 12, sy: 0.8 }), 0.3, 0.3, 832, 0.2), 'ember'));
	}
	return merge(parts);
}

// 梦殿（沉梦，换祭坛）：一座半沉进地里、往一边歪的殿，门也是斜的，身上挂海藻，脚下积水
function dreamHall() {
	const r = rng(841);
	const parts = [];
	const hall = new THREE.BoxGeometry(26, 14, 20, 3, 2, 2);
	wobble(hall, 0.6, 0.15, 841, 0.1);
	const tilt = { rz: 0.2, rx: -0.06 };
	parts.push(part(place(hall, { y: 4, ...tilt }), (c, f) => (f % 4 === 0 ? 'moss_dark' : 'karst_dark')));
	const roof = new THREE.ExtrudeGeometry(new THREE.Shape([new THREE.Vector2(-16, 0), new THREE.Vector2(16, 0), new THREE.Vector2(-2, 12)]), { depth: 24, bevelEnabled: false });
	roof.translate(0, 0, -12);
	parts.push(part(place(roof, { y: 10.6, x: -2, ...tilt }), 'granite_dark'));
	// 斜门：平行四边形
	const door = new THREE.BoxGeometry(6, 9, 0.8);
	const dp = door.attributes.position;
	for (let i = 0; i < dp.count; i++) { dp.setX(i, dp.getX(i) + dp.getY(i) * 0.45); }
	parts.push(part(place(door, { x: 1, y: 4.5, z: 10.2, rz: 0.2 }), 'window'));
	for (let k = 0; k < 9; k++) {   // 海藻：从屋檐往下垂、从地里往上长
		const x = r.range(-14, 14), up = k % 2 === 0, h = r.range(6, 11);
		const g = new THREE.ConeGeometry(0.9, h, 3, 3);
		g.translate(0, h / 2, 0);
		bend(g, r.range(-2, 2), r.range(1, 3), h);
		if (!up) { g.rotateX(Math.PI); g.translate(0, 0, 0); }
		parts.push(part(place(g, { x, y: up ? 0 : 12 + x * 0.2, z: r.range(9, 13) }), k % 3 ? 'vine' : 'reed_dark'));
	}
	for (const [x, z, rad] of [[-14, 14, 6], [12, 15, 4.5], [18, -6, 5]]) {
		parts.push(part(place(new THREE.CircleGeometry(rad, 9), { x, y: 0.3, z, rx: -Math.PI / 2 }), 'pond'));
	}
	return merge(parts);
}

// ---------------------------------------------------------------- 秘学院

// 卷轴库：低矮的石屋（埃布拉的泥板档案室），草皮平顶；前廊下一排装卷轴的陶罐（库姆兰的卷轴罐）；yellow = 黄印书阁的帷幔与面具
function library(yellow) {
	const r = rng(yellow ? 852 : 851);
	const parts = [];
	const house = new THREE.BoxGeometry(40, 11, 20, 4, 1, 2);
	wobble(house, 0.6, 0.18, 851, 0.1);
	parts.push(part(place(house, { y: 5.5, z: -4 }), (c, f) => (f % 3 === 0 ? 'granite' : 'stone')));
	parts.push(box(43, 2, 23, { y: 12, z: -4 }, 'sod'));
	parts.push(box(42, 1.2, 9, { y: 12.4, z: 10, rx: 0.08 }, yellow ? 'sulfur_dark' : 'wood'));   // 前廊顶
	for (const x of [-19, -6.5, 6.5, 19]) { parts.push(post(x, 13.5, 12, 1.1, 'wood_dark')); }
	parts.push(box(6, 8, 0.6, { y: 4, z: 6.2 }, 'door'));
	for (let k = 0; k < 7; k++) {   // 陶罐
		const x = -17 + k * 5.6;
		if (Math.abs(x) < 4) { continue; }
		const jar = new THREE.LatheGeometry([[0, 0], [1.6, 0.2], [2.2, 2.4], [2.0, 5], [1.1, 6], [1.3, 6.8], [0, 7]].map(([a, b]) => new THREE.Vector2(a, b)), 7);
		parts.push(part(place(jar, { x, z: 9.5 }), k % 2 ? 'ochre' : 'adobe_dark'));
	}
	if (yellow) {
		for (const x of [-12.75, 12.75]) {   // 柱间黄色帷幔，下摆歪一点
			const g = new THREE.BoxGeometry(11, 8, 0.5, 2, 3, 1);
			bend(g, 0, 1.2, 8);
			parts.push(part(place(g, { x, y: 7.5, z: 14.2, rx: Math.PI, ry: 0 }), 'flower_yellow'));
		}
		parts.push(part(place(new THREE.CircleGeometry(3.6, 10), { y: 16, z: 14.7, sy: 1.25 }), 'chalk'));   // 门楣上的面具
		parts.push(part(place(new THREE.CircleGeometry(0.7, 6), { x: -1.3, y: 16.6, z: 14.8 }), 'window'), part(place(new THREE.CircleGeometry(0.7, 6), { x: 1.3, y: 16.6, z: 14.8 }), 'window'));
		parts.push(box(42, 1.5, 0.5, { y: 13.6, z: 14.5 }, 'flower_yellow'));
	} else {
		for (const x of [-22, 22]) { parts.push(box(2, 9, 8, { x, y: 4.5, z: -4 }, 'wood')); }   // 侧边木架
	}
	parts.push(...tufts(r, 0, 2, 26, 5, 4, ['grass', 'grass_dark']));
	return merge(parts);
}

// ---------------------------------------------------------------- 英灵殿

// 战士长屋：日耳曼长屋（木板墙、茅草两坡顶、长边开门），墙上挂一排文明色圆盾，门口兵器架
function barracks() {
	const r = rng(861);
	const parts = [];
	const L = 48, W = 18;
	const wall = new THREE.BoxGeometry(L, 10, W, 8, 1, 2);
	wobble(wall, 0.4, 0.2, 861, 0.1);
	parts.push(part(place(wall, { y: 5 }), (c, f) => (Math.floor((c.x + 30) / 6) % 2 ? 'wood' : 'wood_dark')));
	const roof = gable(W + 6, L + 4, 13, 9.5, (c, f) => (f % 4 === 0 ? 'thatch_dark' : 'thatch'), 861);
	roof.rotateY(Math.PI / 2);
	parts.push(roof);
	parts.push(box(6, 8, 0.6, { y: 4, z: W / 2 + 0.3 }, 'door'));
	for (let k = 0; k < 6; k++) {
		const x = -20 + k * 8;
		if (Math.abs(x) < 5) { continue; }
		parts.push(part(place(new THREE.CylinderGeometry(2.6, 2.6, 0.6, 10), { x, y: 6, z: W / 2 + 0.6, rx: Math.PI / 2 }), k % 2 ? 'civ' : 'civ_dark'));
		parts.push(part(place(new THREE.CylinderGeometry(0.7, 0.7, 0.8, 6), { x, y: 6, z: W / 2 + 0.9, rx: Math.PI / 2 }), 'granite'));
	}
	parts.push(post(18, 15, 9, 0.7, 'wood_dark'), post(26, 15, 9, 0.7, 'wood_dark'), box(10, 1, 1, { x: 22, y: 8, z: 15 }, 'wood'));
	for (let k = 0; k < 4; k++) {   // 立着的长矛
		parts.push(post(19 + k * 2.2, 15.6, 15, 0.35, 'wood'), part(place(new THREE.ConeGeometry(0.8, 3, 4), { x: 19 + k * 2.2, y: 16.5, z: 15.6 }), 'granite_light'));
	}
	parts.push(...tufts(r, 0, 8, 26, 5, 4, ['dry_grass', 'grass_dark']));
	return merge(parts);
}

// 猎风营（步风，换战士长屋）：木桩上一座高台，台上几顶帐篷，插风幡，杆顶挂鸟羽
function windLodge() {
	const r = rng(871);
	const parts = [];
	for (const x of [-18, 0, 18]) { for (const z of [-11, 11]) { parts.push(post(x, z, 9, 1.2, 'wood_dark')); } }
	parts.push(box(42, 2, 28, { y: 10 }, 'wood'));
	for (let k = 0; k < 4; k++) { parts.push(box(1, 0.6, 2.4, { x: 21.5 + 1.2, y: 1.5 + k * 2.4, z: 14 - k * 0.1, rz: 0.4 }, 'wood_dark')); }   // 梯子横档
	parts.push(beam([24, 0, 13], [21, 11, 13], 0.8, 0.8), beam([24, 0, 15.4], [21, 11, 15.4], 0.8, 0.8));
	parts[parts.length - 1] = part(parts[parts.length - 1], 'wood');
	parts[parts.length - 2] = part(parts[parts.length - 2], 'wood');
	for (const [x, z, s] of [[-10, -3, 1], [9, -4, 0.85], [0, 7, 0.75]]) {
		parts.push(coneRoof(9 * s, 15 * s, 11, (c, f) => (c.y > 11 + 11 * s ? 'wood_dark' : f % 3 ? 'felt' : 'felt_shade'), 8, 872));
		parts[parts.length - 1].translate(x, 0, z);
	}
	for (const [x, z, h] of [[-19, 12, 40], [19, -12, 36]]) {
		parts.push(post(x, z, h, 0.8, 'wood_dark', 11));
		const g = new THREE.BoxGeometry(0.5, 3, 20, 1, 1, 6);
		g.translate(0, 0, 10);
		bend(g, 0, 0, 1);
		const p = g.attributes.position;
		for (let i = 0; i < p.count; i++) { p.setY(i, p.getY(i) - 0.012 * p.getZ(i) * p.getZ(i) + Math.sin(p.getZ(i) * 0.4) * 1.2); }
		parts.push(part(place(g, { x, y: 11 + h - 4, z, ry: Math.PI * 0.6 }), 'civ'));
		for (let k = 0; k < 3; k++) {   // 鸟羽
			parts.push(part(place(new THREE.ConeGeometry(0.9, 6, 4), { x: x + (k - 1) * 1.4, y: 11 + h + 1.5, z, rz: (k - 1) * 0.5, sz: 0.3 }), k === 1 ? 'charred' : 'chalk'));
		}
	}
	parts.push(...tufts(r, 0, 0, 24, 5, 4, ['dry_grass', 'grass_dark']));
	return merge(parts);
}

// ---------------------------------------------------------------- 工匠区

// 铁匠铺：后半是一座三面敞开的单坡棚（压在底座的工棚地基上），棚前露天一座泥炉（炉口发光，青铜时代的碗式炉 + 皮囊鼓风），旁边石砧、水槽
function smithy() {
	const r = rng(881);
	const parts = [];
	for (const x of [-26, 0, 26]) {
		parts.push(post(x, -15, 17, 1.3, 'wood_dark'), post(x, -1, 13, 1.3, 'wood_dark'));
	}
	parts.push(box(60, 1.4, 19, { y: 15.2, z: -8, rx: 0.24 }, 'thatch'));
	parts.push(box(58, 9, 1.4, { y: 4.5, z: -15.6 }, 'adobe_dark'));   // 后墙（编条抹泥）
	for (let k = 0; k < 3; k++) { parts.push(part(place(new THREE.CylinderGeometry(2.4, 2.4, 22, 7), { x: 14, y: 2.4 + k * 4.6, z: -9, rz: Math.PI / 2 }), 'log_end')); }   // 棚里的木炭垛
	const furnace = new THREE.CylinderGeometry(3.8, 6.5, 14, 8, 2);
	wobble(furnace, 0.5, 0.2, 881, 0.2);
	parts.push(part(place(furnace, { x: -12, y: 7, z: 9 }), 'adobe_dark'));
	parts.push(box(3.4, 3, 0.8, { x: -12, y: 2.4, z: 14.6 }, 'lava'));
	parts.push(part(place(new THREE.CylinderGeometry(3.2, 3.2, 1, 8), { x: -12, y: 14.2, z: 9 }), 'charred'));
	parts.push(box(6, 3, 4, { x: -21, y: 1.5, z: 10 }, 'felt_shade'));   // 皮囊
	parts.push(box(4, 7, 4, { x: 4, y: 3.5, z: 11 }, 'wood'), box(8, 2.4, 3.4, { x: 4, y: 8.2, z: 11 }, 'granite_dark'));   // 砧
	parts.push(box(10, 3, 5, { x: 17, y: 1.5, z: 12 }, 'wood_dark'), box(8.6, 0.4, 3.6, { x: 17, y: 3, z: 12 }, 'pond'));   // 水槽
	parts.push(...tufts(r, 0, 14, 24, 4, 3, ['dry_grass', 'grass_dark']));
	return merge(parts);
}

// 焚炉（余烬，换铁匠铺）：玄武岩砌的炉塔，身上一道道熔岩裂纹发光，四周一圈炭黑地、矮玄武岩墙
function emberForge() {
	const r = rng(891);
	const parts = [];
	parts.push(part(place(new THREE.CylinderGeometry(26, 27, 0.8, 12), { y: 0.4 }), 'charred'));
	const tower = new THREE.CylinderGeometry(6, 10, 26, 7, 4);
	wobble(tower, 0.8, 0.2, 891, 0.2);
	parts.push(part(place(tower, { x: -4, y: 13, z: -4 }), (c, f) => (f % 3 === 0 ? 'charred' : 'basalt')));
	for (let k = 0; k < 6; k++) {   // 熔岩裂纹
		const a = (k / 6) * Math.PI * 2 + 0.3, y0 = r.range(3, 10), h = r.range(6, 12);
		const rad = 9.6 - (y0 + h / 2) * 0.15;
		parts.push(part(place(new THREE.BoxGeometry(0.8, h, 0.6), { x: -4 + Math.cos(a) * rad, y: y0 + h / 2, z: -4 + Math.sin(a) * rad, ry: -a, rz: r.range(-0.3, 0.3) }), k % 2 ? 'lava' : 'ember'));
	}
	parts.push(box(4.4, 4.4, 1, { x: -4, y: 3.4, z: 5.3 }, 'lava_hot'));
	parts.push(part(wobble(place(ico(4.4, 0), { x: -4, y: 26.5, z: -4, sy: 0.5 }), 0.6, 0.3, 892, 0.2), 'ember'));
	for (let k = 0; k < 10; k++) {   // 矮墙
		const a = (k / 10) * Math.PI * 2;
		if (Math.sin(a) > 0.7) { continue; }
		parts.push(slab(7, 4, 3, { x: Math.cos(a) * 22, y: 2, z: Math.sin(a) * 15, ry: -a }, 'basalt', 893 + k));
	}
	parts.push(box(4, 6, 4, { x: 12, y: 3, z: 4 }, 'basalt'), box(8, 2.4, 3.4, { x: 12, y: 7.2, z: 4 }, 'granite_dark'));
	return merge(parts);
}

// ---------------------------------------------------------------- 圣林

// 一棵大古树：粗干、几根外露的根、三四团树冠
function bigTree(r, x, z, h, lo, hi) {
	const parts = [part(place(new THREE.CylinderGeometry(h * 0.055, h * 0.085, h * 0.55, 7), { x, y: h * 0.275, z }), 'wood')];
	for (let k = 0; k < 4; k++) {
		const a = (k / 4) * Math.PI * 2 + r() * 0.6;
		parts.push(part(beam([x, h * 0.08, z], [x + Math.cos(a) * h * 0.13, 0, z + Math.sin(a) * h * 0.13], h * 0.035, h * 0.03), 'wood_dark'));
	}
	parts.push(crown(r, x, h * 0.68, z, h * 0.24, lo, hi));
	parts.push(crown(r, x + h * 0.16, h * 0.62, z + h * 0.05, h * 0.16, lo, hi), crown(r, x - h * 0.15, h * 0.64, z - h * 0.05, h * 0.16, lo, hi));
	parts.push(crown(r, x + h * 0.02, h * 0.86, z, h * 0.14, hi, 'bush_light'));
	return parts;
}

// 古树林：凯尔特圣林（nemeton）里的三棵大古树，枝下挂祈愿布条
function grove() {
	const r = rng(901);
	const parts = [];
	for (const [x, z, h] of [[-12, -12, 70], [16, -6, 62], [-2, 16, 56]]) {
		parts.push(...bigTree(r, x, z, h, 'leaf_dark', 'bush'));
		for (let k = 0; k < 4; k++) {   // 布条
			const a = r() * Math.PI * 2, d = h * 0.2;
			parts.push(box(1.2, 4, 0.3, { x: x + Math.cos(a) * d, y: h * 0.45, z: z + Math.sin(a) * d, ry: a }, ['flower_red', 'flower_white', 'civ', 'flower_yellow'][k]));
		}
	}
	parts.push(...tufts(r, 0, 0, 34, 10, 5, ['grass', 'moss']));
	return merge(parts);
}

// 静眠林（久蛰，换古树林）：三棵冻在冰柱里的树（冰封），树根旁几个冬眠的茧
function slumberGrove() {
	const r = rng(911);
	const parts = [];
	for (const [x, z, h] of [[-12, -12, 64], [16, -6, 56], [-2, 16, 50]]) {
		parts.push(part(place(new THREE.CylinderGeometry(h * 0.05, h * 0.08, h * 0.6, 7), { x, y: h * 0.3, z }), 'dead_wood'));
		parts.push(crown(r, x, h * 0.7, z, h * 0.2, 'pine_dark', 'snow_shadow'), crown(r, x + h * 0.12, h * 0.62, z, h * 0.13, 'pine_dark', 'snow'));
		const ice = new THREE.CylinderGeometry(h * 0.16, h * 0.2, h * 0.5, 6, 2);
		wobble(ice, 1, 0.15, seedOf(r), 0.2);
		parts.push(part(place(ice, { x, y: h * 0.25, z }), (c) => (c.y > h * 0.45 ? 'ice_top' : 'ice_side')));
		for (let k = 0; k < 2; k++) {   // 茧
			const a = r() * Math.PI * 2, d = h * 0.26;
			parts.push(part(wobble(place(ico(2.6, 1), { x: x + Math.cos(a) * d, y: 2.4, z: z + Math.sin(a) * d, sy: 1.6, rz: 0.5 }), 0.3, 0.3, seedOf(r), 0.2), k ? 'bone_shade' : 'felt_shade'));
		}
	}
	parts.push(part(place(new THREE.CylinderGeometry(34, 36, 0.6, 12), { y: 0.3 }), 'snow_shadow'));
	return merge(parts);
}

// ---------------------------------------------------------------- 王城

// 长老会堂：普韦布洛人的 kiva —— 半地穴的圆形会堂，矮石墙、木梁草皮平顶，顶上开口斜出一架梯子
function elderHall() {
	const r = rng(921);
	const parts = [];
	const wall = new THREE.CylinderGeometry(19, 20, 7, 14, 1);
	wobble(wall, 0.5, 0.2, 921, 0.1);
	parts.push(part(place(wall, { y: 3.5 }), (c, f) => (f % 3 === 0 ? 'adobe_dark' : 'adobe')));
	parts.push(part(place(new THREE.CylinderGeometry(20, 20, 1.6, 14), { y: 7.6 }), 'sod'));
	for (let k = 0; k < 8; k++) {   // 伸出墙外的梁头
		const a = (k / 8) * Math.PI * 2;
		parts.push(box(1.6, 1.4, 4, { x: Math.cos(a) * 20.5, y: 6.8, z: Math.sin(a) * 20.5, ry: -a + Math.PI / 2 }, 'log_end'));
	}
	parts.push(box(6, 1, 6, { y: 8.6 }, 'window'));
	parts.push(part(beam([-1.6, 4, -1], [-1.6, 24, 4], 0.9, 0.9), 'wood'), part(beam([1.6, 4, -1], [1.6, 24, 4], 0.9, 0.9), 'wood'));
	for (let k = 0; k < 4; k++) { parts.push(box(4, 0.6, 0.6, { y: 11 + k * 3.6, z: 0.6 + k * 0.9 }, 'wood_dark')); }
	parts.push(...banner(-16, 14, 26, 7));
	for (let k = 0; k < 5; k++) {   // 门前一圈石凳
		const a = Math.PI / 2 + (k - 2) * 0.35;
		parts.push(slab(5, 2.4, 2.4, { x: Math.cos(a) * 26, y: 1.2, z: Math.sin(a) * 26, ry: -a }, 'stone', 922 + k));
	}
	parts.push(...tufts(r, 0, 0, 28, 5, 4, ['grass', 'dry_grass']));
	return merge(parts);
}

// 王者大帐：斯基泰的王帐 —— 毡墙大圆帐，帐顶文明色，正面支起门篷，旁边一根旗杆
function kingsTent() {
	const r = rng(931);
	const parts = [];
	const wall = new THREE.CylinderGeometry(20, 20.5, 9, 14, 1);
	wobble(wall, 0.4, 0.2, 931, 0.1);
	parts.push(part(place(wall, { y: 4.5 }), (c, f) => (f % 4 === 0 ? 'felt_shade' : 'felt')));
	parts.push(coneRoof(22, 17, 8.6, (c) => (c.y > 20 ? 'civ_dark' : 'civ'), 14, 931));
	parts.push(part(place(new THREE.CylinderGeometry(20.6, 20.6, 1.2, 14), { y: 7 }), 'felt_red'));
	parts.push(box(8, 7, 0.6, { y: 3.5, z: 20.4 }, 'door'));
	parts.push(post(-6, 30, 12, 0.7, 'wood_dark'), post(6, 30, 12, 0.7, 'wood_dark'));
	parts.push(box(15, 0.6, 12, { y: 11.2, z: 25, rx: 0.32 }, 'civ'));
	parts.push(post(0, 0, 34, 0.6, 'wood_dark', 25), part(place(ico(1.4, 0), { y: 59.5 }), 'gold'));
	parts.push(...banner(24, 18, 40, 10));
	parts.push(...tufts(r, 0, 0, 30, 6, 4, ['grass', 'dry_grass']));
	return merge(parts);
}

// ---------------------------------------------------------------- 内城的神的特色

// 潮汐浴场（潮汐，换家宅）：石砌的浅水池，池后立一道海蚀拱，拱上几道潮痕，池边散着贝壳
function tideBaths() {
	const r = rng(941);
	const parts = [];
	const rim = new THREE.CylinderGeometry(17, 18, 3, 14, 1);
	wobble(rim, 0.5, 0.2, 941, 0.1);
	parts.push(part(place(rim, { y: 1.5 }), 'stone'));
	parts.push(part(place(new THREE.CylinderGeometry(14.5, 14.5, 0.4, 14), { y: 3.0 }), 'pool'));
	const arch = new THREE.TorusGeometry(10, 2.6, 6, 12, Math.PI);
	wobble(arch, 0.8, 0.2, 942, 0.3);
	parts.push(part(place(arch, { y: 1, z: -14 }), (c) => (Math.floor(c.y / 3) % 3 === 0 ? 'karst_dark' : c.y < 5 ? 'karst_green' : 'karst')));
	for (let k = 0; k < 8; k++) {   // 贝壳
		const a = r() * Math.PI * 2, d = r.range(18.5, 22);
		parts.push(part(place(new THREE.ConeGeometry(1.4, 2.2, 6), { x: Math.cos(a) * d, y: 0.8, z: Math.sin(a) * d, rx: Math.PI / 2, ry: a }), k % 3 ? 'coral_cream' : 'coral_pink'));
	}
	return merge(parts);
}

// 蛇巢粮仓（褪鳞，换家宅）：石脚上一座圆仓，屋顶是一圈圈螺旋盘起的鳞片，外壳一层层剥落
function serpentGranary() {
	const parts = [];
	for (let k = 0; k < 6; k++) {
		const a = (k / 6) * Math.PI * 2;
		parts.push(slab(4, 3, 4, { x: Math.cos(a) * 9, y: 1.5, z: Math.sin(a) * 9 }, 'stone', 951 + k));
	}
	const body = new THREE.CylinderGeometry(11, 10, 12, 12, 3);
	wobble(body, 0.5, 0.2, 951, 0.1);
	parts.push(part(place(body, { y: 9 }), (c) => {
		const a = Math.atan2(c.z, c.x);
		return Math.floor((a * 2 + c.y * 0.5) / 1.2) % 2 ? 'sandstone' : 'sandstone_dark';
	}));
	for (let k = 0; k < 5; k++) {   // 一层层叠起的鳞片顶
		const y = 15 + k * 3.4, rad = 14 - k * 2.6;
		const g = new THREE.ConeGeometry(rad, 4.6, 12, 1, true);
		parts.push(part(place(g, { y: y + 2.3, ry: k * 0.4 }), (c, f) => (f % 2 ? 'sandstone_dark' : 'ochre_dark')));
	}
	parts.push(box(5, 7, 0.6, { y: 6.5, z: 10.6 }, 'door'));
	return merge(parts);
}

// 石瞳像（石瞳，换方尖碑）：一排三尊石像，脸上只有一只眼
function stoneEye() {
	const parts = [box(34, 2, 10, { y: 1 }, 'stone')];
	[[-12, 16], [0, 22], [12, 16]].forEach(([x, h], i) => {
		parts.push(slab(7, h, 5, { x, y: 2 + h / 2 }, 'granite', 961 + i));
		parts.push(slab(5.4, 6, 4.6, { x, y: 2 + h + 3 }, 'granite_light', 965 + i));
		parts.push(part(place(new THREE.CircleGeometry(1.8, 10), { x, y: 2 + h + 3.2, z: 2.4, sx: 1.3 }), 'chalk'));
		parts.push(part(place(new THREE.CircleGeometry(0.8, 8), { x, y: 2 + h + 3.2, z: 2.45 }), 'window'));
	});
	return merge(parts);
}

// ---------------------------------------------------------------- 万门城墙（门之钥，换远古城墙；格边段，摆法同远古城墙）

// 直墙：石砌墙身，墙面一排封死的拱门（门之钥的母题），墙头石齿
function gateWallStraight() {
	const parts = [];
	const g = new THREE.BoxGeometry(6, 15, EDGE + 4, 1, 2, 8);
	g.translate(-6, 7.5, 0);
	wobble(g, 0.6, 0.12, 971, 0.1);
	parts.push(part(g, (c, f) => (f % 4 === 0 ? 'granite' : 'stone')));
	for (let z = -EDGE / 2 + 10; z <= EDGE / 2 - 9; z += 16) {
		parts.push(box(0.6, 7, 6, { x: -2.8, y: 5, z }, 'granite_dark'));
		parts.push(part(place(new THREE.CylinderGeometry(3, 3, 0.6, 8, 1, false, 0, Math.PI), { x: -2.8, y: 8.5, z, rz: Math.PI / 2, rx: Math.PI / 2 }), 'granite_dark'));
		parts.push(box(0.8, 1.6, 1.6, { x: -2.6, y: 12.2, z }, 'gold'));   // 拱顶钥石
	}
	for (let z = -EDGE / 2; z <= EDGE / 2; z += 5.8) { parts.push(box(6.4, 3, 3, { x: -6, y: 16.5, z }, 'granite')); }
	return merge(parts);
}

// 城门：高大的拱门，门洞 26 厘米，拱顶托着一簇聚合的金色球体，门框挂文明色幡
function gateWallGate() {
	const parts = [];
	const half = (EDGE + 4 - 26) / 2;
	for (const side of [-1, 1]) {
		const g = new THREE.BoxGeometry(6, 15, half, 1, 2, 4);
		g.translate(-6, 7.5, side * (13 + half / 2));
		wobble(g, 0.6, 0.12, 972 + side, 0.1);
		parts.push(part(g, (c, f) => (f % 4 === 0 ? 'granite' : 'stone')));
		for (let z = 13; z <= 13 + half; z += 5.8) { parts.push(box(6.4, 3, 3, { x: -6, y: 16.5, z: side * z }, 'granite')); }
		parts.push(box(8, 24, 6, { x: -6, y: 12, z: side * 16 }, 'granite_light'));
		parts.push(box(0.6, 10, 5, { x: -1.7, y: 12, z: side * 16 }, 'civ'));
	}
	const arch = new THREE.TorusGeometry(16, 3, 6, 12, Math.PI);
	parts.push(part(place(arch, { x: -6, y: 24, ry: Math.PI / 2 }), 'granite_light'));
	parts.push(box(2, 4, 4, { x: -3.6, y: 39, z: 0 }, 'gold'));
	for (const [x, y, z, rad] of [[-6, 45, 0, 4], [-6, 42.5, 4, 2.6], [-6, 42.5, -4, 2.6], [-4, 48.5, 2, 2.2]]) {
		parts.push(part(place(ico(rad, 1), { x, y, z }), y > 46 ? 'gold' : 'gold_dark'));
	}
	return merge(parts);
}

const M = (name, build) => ({ name, build });

export const BUILDINGS_ANCIENT = [
	M('Prim_Bld_Palace', palace),
	M('Prim_Bld_Monument', monument),
	M('Prim_Bld_Granary', granary),
	M('Prim_Bld_Shrine', shrine),
	M('Prim_Bld_AncestorCairn', ancestorCairn),
	M('Prim_Bld_OracleStone', oracleStone),
	M('Prim_Bld_Library', () => library(false)),
	M('Prim_Bld_Barracks', barracks),
	M('Prim_Bld_Smithy', smithy),
	M('Prim_Bld_Grove', grove),
	M('Prim_Bld_ElderHall', elderHall),
	M('Prim_Bld_KingsTent', kingsTent),
	M('Prim_Wall_Gate_Straight', gateWallStraight),
	M('Prim_Wall_Gate_Gate', gateWallGate),
	M('Prim_Bld_TideBaths', tideBaths),
	M('Prim_Bld_SerpentGranary', serpentGranary),
	M('Prim_Bld_StoneEye', stoneEye),
	M('Prim_Bld_EmberForge', emberForge),
	M('Prim_Bld_DreamHall', dreamHall),
	M('Prim_Bld_SlumberGrove', slumberGrove),
	M('Prim_Bld_WindLodge', windLodge),
	M('Prim_Bld_YellowLibrary', () => library(true)),
];
