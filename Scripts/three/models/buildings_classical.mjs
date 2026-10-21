// 古典的楼（低模地图美术 M-8 B-3；美术总纲第四节乙「古典：石砌柱廊神庙、夯土城墙、木构斗拱、引水渠、圆形剧场；规整对称、石材为主」）。
// 只做通用的 8 栋（含古典城墙两件）；政体、宗教体制的 10 栋专属格楼等第 5 步 5e 定名后再做。
// 约定同 buildings_ancient.mjs：原点在楼的占地中心、底部贴地、Y 朝上，门朝 +Z（导进 UE 是 +Y，表里 Yaw 180 转过来朝镜头）；单位厘米。
// 古典规整：柱、檐、瓦顶都不加噪声变形，只有土、石、草这些天然的东西才 wobble。
// 文明色：`civ` / `civ_dark`（顶点色 A = 0.5，母材质乘上文明色）。
import { THREE, part, place, merge, wobble, beam, rng } from '../lib.mjs';
import { tufts } from './groups.mjs';

const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);

function box(w, h, d, t, col) {
	return part(place(new THREE.BoxGeometry(w, h, d), t), col);
}

function post(x, z, h, rr, col, y0 = 0) {
	return part(place(new THREE.CylinderGeometry(rr * 0.85, rr, h, 6), { x, y: y0 + h / 2, z }), col);
}

// 石柱：柱础、柱身（八棱）、柱头
function column(x, z, h, rr, y0, col = 'chalk') {
	return [
		box(rr * 2.6, 0.8, rr * 2.6, { x, y: y0 + 0.4, z }, 'chalk_shade'),
		part(place(new THREE.CylinderGeometry(rr * 0.85, rr, h - 1.6, 8), { x, y: y0 + 0.8 + (h - 1.6) / 2, z }), col),
		box(rr * 2.8, 0.8, rr * 2.8, { x, y: y0 + h - 0.4, z }, 'chalk_shade'),
	];
}

// 两坡瓦顶：屋脊沿 Z，宽 w、长 len、高 rise，檐口在 y；两头的山花用 endCol，坡面红瓦一垄深一垄浅
function tiled(w, len, rise, y, endCol = 'chalk') {
	const shape = new THREE.Shape([new THREE.Vector2(-w / 2, 0), new THREE.Vector2(w / 2, 0), new THREE.Vector2(0, rise)]);
	const g = new THREE.ExtrudeGeometry(shape, { depth: len, bevelEnabled: false, steps: Math.max(1, Math.round(len / 3)) });
	g.translate(0, y, -len / 2);
	return part(g, (c) => (Math.abs(c.z) > len / 2 - 0.3 ? endCol : Math.floor((c.z + 200) / 3) % 2 ? 'ochre' : 'ochre_dark'));
}

// 一面幡（同远古）
function banner(x, z, h, w) {
	return [
		post(x, z, h, 1.1, 'wood_dark'),
		box(0.6, h * 0.3, w, { x: x + 0.8, y: h * 0.8, z: z + w / 2 + 0.6 }, 'civ'),
		box(0.6, h * 0.07, w, { x: x + 0.8, y: h * 0.62, z: z + w / 2 + 0.6, rx: 0.15 }, 'civ_dark'),
	];
}

// ---------------------------------------------------------------- 古典城墙（格边段，摆法同远古城墙：原点在格边中点、朝 +X、沿 Z 铺一条边）

const INSET = 6;                                   // 往格内收
const CORNER = (100 - INSET) * Math.tan(Math.PI / 6);   // 收进去之后的格角离边中点 54.3：两段在这里共用一座圆塔
const WALL_H = 18, WALL_T = 7;

// 方石墙身：一层层错缝，墙头外侧一排城垛
function ashlar(z0, z1) {
	const len = z1 - z0, parts = [];
	const g = new THREE.BoxGeometry(WALL_T, WALL_H, len, 1, 4, Math.max(1, Math.round(len / 7)));
	g.translate(-INSET, WALL_H / 2, (z0 + z1) / 2);
	parts.push(part(g, (c) => {
		const row = Math.floor(c.y / (WALL_H / 4));
		return (row + Math.floor((c.z + 200 + row * 3.5) / 7)) % 3 === 0 ? 'granite' : 'granite_light';
	}));
	for (let z = z0 + 3; z <= z1 - 2; z += 6.5) { parts.push(box(2.2, 3.4, 3.4, { x: -INSET + WALL_T / 2 - 1.1, y: WALL_H + 1.7, z }, 'granite_light')); }
	return parts;
}

// 格角的圆塔：十二边，两段转 60° 正好重合
function cornerTower(z) {
	const parts = [part(place(new THREE.CylinderGeometry(7.6, 8.2, 25, 12), { x: -INSET, y: 12.5, z }), (c) => (Math.floor(c.y / 6.25) % 2 ? 'stone' : 'granite_light'))];
	for (let k = 0; k < 12; k += 2) {
		const a = (k / 12) * Math.PI * 2;
		parts.push(box(2.4, 3.2, 2.4, { x: -INSET + Math.sin(a) * 6.6, y: 26.6, z: z + Math.cos(a) * 6.6, ry: a }, 'granite_light'));
	}
	return parts;
}

// 方塔：墙段中间一座，外面开两道箭窗
function squareTower(z, w, h) {
	const x = -INSET + 1;
	const parts = [box(w, h, w, { x, y: h / 2, z }, 'stone'), box(w + 1, 1.2, w + 1, { x, y: h + 0.6, z }, 'granite_light')];
	for (const dz of [-w / 2 + 1.4, w / 2 - 1.4]) {
		for (const dx of [-w / 2 + 1.4, w / 2 - 1.4]) { parts.push(box(2.2, 3, 2.2, { x: x + dx, y: h + 2.7, z: z + dz }, 'granite_light')); }
	}
	for (const dz of [-2, 2]) { parts.push(box(0.6, 4.5, 1, { x: x + w / 2 + 0.2, y: h * 0.62, z: z + dz }, 'window')); }
	return parts;
}

function wallStraight() {
	return merge([...ashlar(-CORNER, CORNER), ...cornerTower(-CORNER), ...cornerTower(CORNER), ...squareTower(0, 11, 25)]);
}

// 城门：两座方门楼夹一道拱门，拱里一扇木门，门楼外面挂文明色幡、拱顶一块文明色石
function wallGate() {
	const parts = [...ashlar(-CORNER, -24), ...ashlar(24, CORNER), ...cornerTower(-CORNER), ...cornerTower(CORNER)];
	parts.push(...squareTower(-18, 12, 28), ...squareTower(18, 12, 28));
	const shape = new THREE.Shape([new THREE.Vector2(-12, 0), new THREE.Vector2(12, 0), new THREE.Vector2(12, 22), new THREE.Vector2(-12, 22)]);
	const hole = new THREE.Path();
	hole.moveTo(-7, 0); hole.lineTo(7, 0); hole.lineTo(7, 10); hole.absarc(0, 10, 7, 0, Math.PI, false); hole.lineTo(-7, 0);
	shape.holes.push(hole);
	const arch = new THREE.ExtrudeGeometry(shape, { depth: 9, bevelEnabled: false, curveSegments: 6 });
	arch.rotateY(Math.PI / 2);
	arch.translate(-INSET - 3.5, 0, 0);
	parts.push(part(arch, (c) => (c.y > 15 && Math.abs(c.z) < 2.5 ? 'granite' : 'granite_light')));
	parts.push(box(1, 16.5, 13.6, { x: -INSET - 1, y: 8.25 }, 'door'));
	parts.push(box(0.6, 3.6, 3.6, { x: 2.9, y: 19.4 }, 'civ'));
	for (const z of [-18, 18]) {
		parts.push(box(0.6, 11, 6, { x: 1.4, y: 19, z }, 'civ'), box(0.6, 2, 6.4, { x: 1.5, y: 13, z }, 'civ_dark'));
	}
	for (let z = -10; z <= 10; z += 5) { parts.push(box(2.2, 3.2, 3, { x: -INSET + 2.6, y: 23.6, z }, 'granite_light')); }
	return merge(parts);
}

// ---------------------------------------------------------------- 圣所

// 大神殿：希腊的围柱式神庙（帕特农）—— 三级台基，6 × 5 一圈石柱，额枋，红瓦两坡顶，前山花里一块文明色饰板；前面一座小祭坛
function grandTemple() {
	const parts = [];
	[[30, 26], [28, 24], [26, 22]].forEach(([w, d], i) => parts.push(box(w, 1.4, d, { y: i * 1.4 + 0.7 }, i % 2 ? 'granite_light' : 'chalk_shade')));
	const top = 4.2, H = 13;
	parts.push(box(14, H, 14, { y: top + H / 2, z: -1 }, 'chalk_shade'));
	parts.push(box(5, 8, 0.6, { y: top + 4, z: 6.1 }, 'door'));
	for (const x of [-11, -6.6, -2.2, 2.2, 6.6, 11]) { for (const z of [-9, 9]) { parts.push(...column(x, z, H, 1.15, top)); } }
	for (const z of [-4.5, 0, 4.5]) { for (const x of [-11, 11]) { parts.push(...column(x, z, H, 1.15, top)); } }
	parts.push(box(25, 2.2, 21, { y: top + H + 1.1 }, 'chalk'));
	parts.push(box(25.8, 0.8, 21.8, { y: top + H + 2.6 }, 'chalk_shade'));
	parts.push(tiled(27, 23, 6.2, top + H + 3));
	parts.push(box(6.4, 2, 0.4, { y: top + H + 4.9, z: 11.6 }, 'civ'));
	for (const z of [-11.4, 11.4]) {   // 屋脊两头、檐角的端饰
		parts.push(box(1.2, 2.4, 1.2, { y: top + H + 10.2, z }, 'chalk'));
		for (const x of [-13, 13]) { parts.push(box(1, 1.8, 1, { x, y: top + H + 3.9, z }, 'chalk')); }
	}
	parts.push(box(5, 3, 3.4, { y: 1.5, z: 15.6 }, 'granite_light'), box(5.6, 0.6, 4, { y: 3.3, z: 15.6 }, 'chalk_shade'));
	parts.push(part(wobble(place(ico(1.6, 0), { y: 4.3, z: 15.6, sy: 0.7 }), 0.2, 0.3, 902, 0.2), 'ember'));
	return merge(parts);
}

// ---------------------------------------------------------------- 秘学院

// 贤者学院：雅典式的长柱廊（stoa），廊后书室开几道门；廊前一座半圆的石座（exedra，学园里围坐讲学），中间一尊胸像
function sageAcademy() {
	const r = rng(911);
	const parts = [box(54, 1.6, 18, { y: 0.8 }, 'granite_light')];
	const y0 = 1.6, H = 12;
	parts.push(box(50, H, 1.6, { y: y0 + H / 2, z: -6.4 }, 'adobe_light'));
	for (const x of [-24.2, 24.2]) { parts.push(box(1.6, H, 13, { x, y: y0 + H / 2, z: -0.5 }, 'adobe_light')); }
	for (const x of [-15, 0, 15]) { parts.push(box(4.4, 7.5, 0.4, { x, y: y0 + 3.75, z: -5.5 }, 'door')); }
	for (let k = 0; k < 11; k++) { parts.push(...column(-22 + k * 4.4, 5.6, H, 0.95, y0)); }
	parts.push(box(51, 1.8, 2, { y: y0 + H + 0.9, z: 5.6 }, 'chalk'));
	const roof = tiled(17, 53, 4.4, y0 + H + 1.8, 'chalk_shade');
	roof.rotateY(Math.PI / 2);
	parts.push(roof);
	// 半圆石座：开口朝前
	const cx = -13, cz = 19;
	for (let k = 0; k <= 8; k++) {
		const a = Math.PI + (k / 8) * Math.PI, x = cx + Math.cos(a) * 8.5, z = cz + Math.sin(a) * 8.5;
		parts.push(box(3.6, 2.6, 2.8, { x, y: 1.3, z, ry: -a + Math.PI / 2 }, 'chalk_shade'));
		parts.push(box(3.6, 5, 1, { x: cx + Math.cos(a) * 10.2, y: 2.5, z: cz + Math.sin(a) * 10.2, ry: -a + Math.PI / 2 }, 'chalk'));
	}
	parts.push(box(2.4, 6, 2.4, { x: cx, y: 3, z: cz }, 'granite_light'), part(place(ico(1.6, 1), { x: cx, y: 7.4, z: cz, sy: 1.15 }), 'chalk'));
	parts.push(...tufts(r, 14, 15, 10, 4, 3, ['grass', 'grass_dark']));
	return merge(parts);
}

// ---------------------------------------------------------------- 英灵殿

// 一匹马（站着）：身子、脖子、头、四条腿、鬃毛
function horse(x, z, ry, col = 'wood') {
	const g = [];
	g.push(place(new THREE.BoxGeometry(9, 4, 3.2), { y: 7 }));
	for (const [dx, dz] of [[-3.6, -1], [-3.6, 1], [3.4, -1], [3.4, 1]]) { g.push(place(new THREE.BoxGeometry(1, 5.2, 1), { x: dx, y: 2.6, z: dz })); }
	g.push(place(new THREE.BoxGeometry(2.2, 5, 2), { x: 5.2, y: 10, rz: -0.55 }));
	g.push(place(new THREE.BoxGeometry(4, 1.8, 1.8), { x: 7.4, y: 12, rz: 0.45 }));
	g.push(place(new THREE.BoxGeometry(1, 2.2, 1), { x: -5, y: 6.2, rz: 0.3 }));
	const body = g.map((p) => part(place(p, { x, z, ry }), col));
	const mane = place(new THREE.BoxGeometry(2.8, 1, 0.8), { x: 4.6, y: 11.8, rz: -0.55 });
	body.push(part(place(mane, { x, z, ry }), 'charred'));
	return body;
}

// 骑士团驻所：罗马军营的指挥部（principia）——石院子，后面正厅（红瓦两坡顶），左翼敞开的马厩（马槽、两匹马），右翼营房；前墙带门楼，门楼上插文明色旗
function knightsHall() {
	const parts = [box(34, 1, 28, { y: 0.5 }, 'pebble_light')];
	parts.push(box(34, 12, 9, { y: 7, z: -9.5 }, 'stone'));
	const hallRoof = tiled(11, 36, 5, 13, 'granite_light');
	hallRoof.rotateY(Math.PI / 2);
	parts.push(place(hallRoof, { z: -9.5 }));
	parts.push(box(6, 8, 0.6, { y: 5, z: -4.7 }, 'door'));
	// 左翼马厩：后墙 + 一排木柱 + 单坡顶，槽里有草
	parts.push(box(1.4, 9, 17, { x: -16.3, y: 5.5, z: 3.5 }, 'stone'));
	for (const z of [-4, 1.5, 7, 12]) { parts.push(post(-10.5, z, 9, 0.8, 'wood_dark', 1)); }
	parts.push(box(8.4, 0.9, 18, { x: -13.2, y: 10.4, z: 3.5, rz: 0.22 }, 'ochre'));
	parts.push(box(2.4, 2, 15, { x: -14.6, y: 2, z: 3.5 }, 'wood'), box(2, 0.6, 14.6, { x: -14.6, y: 3.1, z: 3.5 }, 'dry_grass'));
	parts.push(...horse(-8, 0, Math.PI * 0.08), ...horse(-2, 8.5, -Math.PI * 0.85, 'wood_dark'));
	// 右翼营房
	parts.push(box(8, 10, 17, { x: 13, y: 6, z: 3.5 }, 'granite_light'));
	parts.push(place(tiled(10, 18, 4, 11, 'granite_light'), { x: 13, z: 3.5 }));
	for (const z of [-1, 4, 9]) { parts.push(box(0.5, 3, 2, { x: 8.8, y: 6, z }, 'window')); }
	// 前墙与门楼
	for (const x of [-11.5, 11.5]) { parts.push(box(11, 7, 1.4, { x, y: 4.5, z: 13.3 }, 'stone')); }
	for (const x of [-5.2, 5.2]) {
		parts.push(box(4, 13, 4, { x, y: 7.5, z: 13.3 }, 'granite_light'), box(4.8, 1, 4.8, { x, y: 14.5, z: 13.3 }, 'stone'));
		parts.push(post(x, 13.3, 10, 0.5, 'wood_dark', 15), box(0.4, 4, 5, { x: x + 0.5, y: 22.5, z: 15.9 }, 'civ'));
	}
	parts.push(box(14.4, 2.4, 4.4, { y: 11.6, z: 13.3 }, 'stone'));
	return merge(parts);
}

// 比武场：椭圆的沙场，一圈矮木栅（两头留口），后面三层木看台搭文明色篷；场中一道对冲隔栏，场边一根练枪靶，两头立幡
function tourneyGround() {
	const r = rng(931);
	const parts = [part(place(new THREE.CylinderGeometry(1, 1, 0.8, 20), { y: 0.4, sx: 14.4, sz: 9.8 }), 'sand_light')];
	const N = 26, RX = 15, RZ = 10.4;
	const P = (k, d = 0) => { const a = (k / N) * Math.PI * 2; return [Math.cos(a) * (RX + d), Math.sin(a) * (RZ + d)]; };
	for (let k = 0; k < N; k++) {
		if (Math.abs(Math.cos((k / N) * Math.PI * 2)) > 0.97) { continue; }   // 两头留口
		const [x, z] = P(k), [x1, z1] = P(k + 1);
		parts.push(post(x, z, 4.2, 0.45, 'wood_dark'));
		if (Math.abs(Math.cos(((k + 1) / N) * Math.PI * 2)) <= 0.97) { parts.push(part(beam([x, 3.4, z], [x1, 3.4, z1], 0.6, 0.6), 'wood')); }
	}
	// 看台：后半圈三层
	for (let t = 0; t < 3; t++) {
		for (let k = 15; k <= 24; k++) {
			const [x, z] = P(k, 2 + t * 2), [x1, z1] = P(k + 1, 2 + t * 2), ht = 1.6 + t * 1.8;
			parts.push(part(beam([x, ht / 2, z], [x1, ht / 2, z1], 2.6, ht), t % 2 ? 'wood_dark' : 'wood'));
		}
	}
	for (const k of [15, 18, 21, 24, 25]) { const [x, z] = P(k, 7.6); parts.push(post(x, z, 13, 0.5, 'wood_dark')); }
	for (let k = 15; k <= 24; k++) {
		const [x, z] = P(k, 6.8), [x1, z1] = P(k + 1, 6.8);
		parts.push(part(beam([x, 12.4, z], [x1, 12.4, z1], 5, 0.5), k % 2 ? 'civ' : 'civ_dark'));
	}
	// 对冲隔栏
	for (let x = -9; x <= 9; x += 3.6) { parts.push(post(x, 0, 3, 0.4, 'wood_dark')); }
	parts.push(box(19, 1.8, 0.4, { y: 1.9 }, 'civ'), box(19, 0.5, 0.6, { y: 3.1 }, 'wood'));
	// 练枪靶（quintain）
	parts.push(post(-6, 6.5, 8, 0.6, 'wood_dark'), box(6, 0.7, 0.7, { x: -6, y: 7.2, z: 6.5 }, 'wood'));
	parts.push(part(place(new THREE.CylinderGeometry(1.6, 1.6, 0.4, 8), { x: -8.6, y: 6, z: 6.9, rx: Math.PI / 2 }), 'civ'));
	parts.push(...banner(-17.4, 0, 20, 5), ...banner(17.4, 0, 20, 5));
	parts.push(...tufts(r, 0, 12, 14, 4, 3, ['dry_grass', 'grass_dark']));
	return merge(parts);
}

// ---------------------------------------------------------------- 工匠区

// 精工坊：罗马的兵器作坊（fabrica）——抹灰长作坊、红瓦顶、高砖烟囱，屋前一排三座圆顶炉（炉口发光），成品架上挂文明色盾和剑
function forgeworks() {
	const r = rng(941);
	const parts = [box(46, 0.8, 26, { y: 0.4 }, 'mud')];
	parts.push(box(40, 10, 12, { y: 5.8, z: -6.5 }, 'adobe_light'), box(40.6, 1.6, 12.6, { y: 1.6, z: -6.5 }, 'ochre_dark'));
	for (const x of [-12, 0, 12]) {   // 正面三道拱门
		parts.push(box(6, 6, 0.4, { x, y: 4.2, z: -0.4 }, 'window'));
		parts.push(part(place(new THREE.CircleGeometry(3, 8, 0, Math.PI), { x, y: 7.2, z: -0.28 }), 'window'));
	}
	const roof = tiled(14, 42, 4.6, 10.8, 'adobe_light');
	roof.rotateY(Math.PI / 2);
	parts.push(place(roof, { z: -6.5 }));
	parts.push(part(place(new THREE.BoxGeometry(4.4, 30, 4.4, 1, 8, 1), { x: 15, y: 15, z: -9 }), (c) => (Math.floor(c.y / 3.75) % 2 ? 'ochre_dark' : 'danxia_red')));
	parts.push(box(5.4, 1.6, 5.4, { x: 15, y: 30.4, z: -9 }, 'charred'));
	for (const x of [-15, -6, 3]) {   // 圆顶炉
		parts.push(part(place(new THREE.CylinderGeometry(4.6, 4.8, 3, 10), { x, y: 2.3, z: 6.5 }), 'ochre_dark'));
		parts.push(part(place(new THREE.SphereGeometry(4.6, 10, 5, 0, Math.PI * 2, 0, Math.PI / 2), { x, y: 3.8, z: 6.5 }), (c, f) => (f % 3 ? 'danxia_red' : 'ochre_dark')));
		parts.push(box(2.6, 2.4, 0.6, { x, y: 2.6, z: 11.2 }, 'lava'));
		parts.push(post(x + 1.6, 5.4, 4, 0.8, 'charred', 6.8));
	}
	parts.push(box(6, 2.4, 3, { x: -10.5, y: 1.2, z: 12 }, 'granite_dark'));   // 砧
	// 成品架
	for (const x of [11, 21]) { parts.push(post(x, 9, 11, 0.6, 'wood_dark')); }
	parts.push(box(11, 0.8, 0.8, { x: 16, y: 10.4, z: 9 }, 'wood'));
	for (const x of [12.8, 16, 19.2]) {
		parts.push(part(place(new THREE.CylinderGeometry(1.4, 1.4, 0.5, 10), { x, y: 7.8, z: 9.6, rx: Math.PI / 2 }), 'civ'));
		parts.push(part(place(new THREE.CylinderGeometry(0.4, 0.4, 0.6, 6), { x, y: 7.8, z: 9.9, rx: Math.PI / 2 }), 'gold_dark'));
	}
	for (const x of [11.6, 14.4, 17.6, 20.4]) { parts.push(box(0.4, 5.4, 0.3, { x, y: 3.6, z: 9.8 }, 'granite_light'), box(1.6, 0.4, 0.4, { x, y: 1.4, z: 9.8 }, 'gold_dark')); }
	parts.push(box(8, 2.6, 4, { x: -21, y: 1.3, z: 10 }, 'wood_dark'), box(7, 0.3, 3, { x: -21, y: 2.6, z: 10 }, 'pond'));   // 淬火水槽
	parts.push(...tufts(r, 0, 10, 22, 4, 3, ['dry_grass', 'grass_dark']));
	return merge(parts);
}

// ---------------------------------------------------------------- 行会区

// 行会会馆：奥斯蒂亚的行会广场（Piazzale delle Corporazioni）——方庭三面柱廊，廊后一间间商号、门上挂文明色招牌，庭中马赛克地，正中一座小神龛
function guildHall() {
	const parts = [box(44, 1.2, 34, { y: 0.6 }, 'granite_light')];
	const y0 = 1.2, H = 10;
	const mosaic = new THREE.BoxGeometry(24, 0.3, 16, 12, 1, 8);
	mosaic.translate(0, y0 + 0.15, 3);
	parts.push(part(mosaic, (c) => {
		const i = Math.floor((c.x + 12) / 2), j = Math.floor((c.z - 3 + 8) / 2);
		if (i === 0 || i === 11 || j === 0 || j === 7) { return 'sea_mid'; }
		return (i + j) % 2 ? 'chalk' : 'chalk_shade';
	}));
	// 商号：后排一长条、左右各一条
	parts.push(box(44, H, 6, { y: y0 + H / 2, z: -14 }, 'adobe_light'));
	for (const x of [-19, 19]) { parts.push(box(6, H, 22, { x, y: y0 + H / 2, z: 0 }, 'adobe_light')); }
	for (let k = 0; k < 6; k++) {
		const x = -15 + k * 6;
		parts.push(box(3.2, 5.6, 0.4, { x, y: y0 + 2.8, z: -10.9 }, 'door'), box(4, 1.4, 0.4, { x, y: y0 + 6.8, z: -10.8 }, k % 2 ? 'civ' : 'civ_dark'));
	}
	for (const side of [-1, 1]) {
		for (let k = 0; k < 3; k++) {
			const z = -6 + k * 6;
			parts.push(box(0.4, 5.6, 3.2, { x: side * 15.9, y: y0 + 2.8, z }, 'door'), box(0.4, 1.4, 4, { x: side * 15.8, y: y0 + 6.8, z }, k % 2 ? 'civ_dark' : 'civ'));
		}
	}
	// 柱廊
	for (let k = 0; k < 9; k++) { parts.push(...column(-16 + k * 4, -8.4, H - 1, 0.75, y0)); }
	for (const side of [-1, 1]) { for (let k = 0; k < 5; k++) { parts.push(...column(side * 13.4, -4 + k * 4, H - 1, 0.75, y0)); } }
	parts.push(box(46, 1, 10, { y: y0 + H + 0.5, z: -12.6, rx: -0.12 }, 'ochre'));
	for (const side of [-1, 1]) { parts.push(box(10, 1, 25, { x: side * 17.6, y: y0 + H + 0.5, z: 0.6, rz: side * 0.12 }, 'ochre_dark')); }
	// 小神龛
	parts.push(box(6, 2, 8, { y: y0 + 1, z: 3 }, 'chalk_shade'));
	for (const x of [-2, 2]) { for (const z of [0.5, 5.5]) { parts.push(...column(x, z, 5.4, 0.45, y0 + 2)); } }
	parts.push(box(6, 1, 8, { y: y0 + 7.9, z: 3 }, 'chalk'), tiled(6.6, 8.4, 2.4, y0 + 8.4));
	parts[parts.length - 1].translate(0, 0, 3);
	return merge(parts);
}

// ---------------------------------------------------------------- 港湾

// 船坞：比雷埃夫斯港齐亚湾的船棚（neosoikoi）——三条从水里斜着往上的滑道，两排石柱撑着长条红瓦顶；中间一条滑道上架着造了一半的三列桨战船（龙骨、肋骨、几道侧板，船头画眼睛）；后面一道石码头
function dockyard() {
	const parts = [box(36, 13, 8, { y: -1.5, z: -17 }, 'granite')];
	parts.push(box(36.6, 0.8, 8.6, { y: 5.4, z: -17 }, 'granite_light'));
	const slope = Math.atan2(8, 30);
	for (const x of [-11.5, 0, 11.5]) {
		parts.push(part(place(new THREE.BoxGeometry(8.6, 1, 31), { x, y: 0.6, z: 1.5, rx: slope }), 'stone'));
		parts.push(place(tiled(11.4, 32, 3.6, 13.6, 'chalk_shade'), { x, z: 0 }));
	}
	for (const x of [-17.3, -5.75, 5.75, 17.3]) {
		for (let z = -12; z <= 14; z += 6.5) { parts.push(box(1.6, 22, 1.6, { x, y: 2.8, z }, 'granite_light')); }
		parts.push(box(1.8, 1.4, 31, { x, y: 13.2 }, 'chalk_shade'));
	}
	// 造了一半的战船：顺着滑道斜放
	const hull = [];
	hull.push(place(new THREE.BoxGeometry(1, 1.4, 26), { y: 1.6 }));
	for (let k = 0; k < 7; k++) {
		const z = -10 + k * 3.4, w = 3.4 * Math.sin(((k + 0.6) / 7.2) * Math.PI) + 0.6;
		for (const side of [-1, 1]) { hull.push(beam([0, 1.6, z], [side * w, 5.2, z], 0.5, 0.5)); }
	}
	const planks = hull.map((g) => part(g, 'wood'));
	for (const side of [-1, 1]) {
		planks.push(part(beam([side * 1.4, 2.4, -11], [side * 3.6, 3.2, 3], 0.4, 1.2), 'wood_dark'), part(beam([side * 3.6, 3.2, 3], [side * 1.2, 3, 13], 0.4, 1.2), 'wood_dark'));
	}
	planks.push(part(beam([0, 2, 13], [0, 4.2, 16.4], 1, 1.2), 'wood_dark'));      // 撞角
	planks.push(box(0.4, 1.2, 1.6, { x: 1.4, y: 3.6, z: 13 }, 'civ'), box(0.4, 1.2, 1.6, { x: -1.4, y: 3.6, z: 13 }, 'civ'));
	for (const g of planks) { place(g, { rx: slope, y: 0.6, z: 1.5 }); parts.push(g); }
	parts.push(...banner(14, -17, 24, 6));
	for (let k = 0; k < 3; k++) { parts.push(part(place(new THREE.CylinderGeometry(1.4, 1.4, 9, 7), { x: -9 + k * 3, y: 6.8, z: -18, rz: Math.PI / 2 }), k % 2 ? 'wood' : 'log_end')); }
	return merge(parts);
}

const M = (name, build) => ({ name, build });

export const BUILDINGS_CLASSICAL = [
	M('Prim_Wall_Classical_Straight', wallStraight),
	M('Prim_Wall_Classical_Gate', wallGate),
	M('Prim_Bld_GrandTemple', grandTemple),
	M('Prim_Bld_SageAcademy', sageAcademy),
	M('Prim_Bld_KnightsHall', knightsHall),
	M('Prim_Bld_TourneyGround', tourneyGround),
	M('Prim_Bld_Forgeworks', forgeworks),
	M('Prim_Bld_GuildHall', guildHall),
	M('Prim_Bld_Dockyard', dockyard),
];
