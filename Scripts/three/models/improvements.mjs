// 改良与状态件（地图美术重做 R-5）：城外普通地块上的设施；西幻乡野（风车、谷仓、井架、水力锯坊……），咩咩配色。
// 体量介于建筑与地貌装饰之间（A1-07）：铺开约 80 ~ 120 厘米、高一般不过 40（风车、井架这类地标可以到 60）。原点在格心、贴地；渔村这类水上的以水面 y = 0。
// 点一格的反应（react）：田地 field（庄稼一阵风）· 水上 water（涟漪）· 其余 building（窗亮、烟、旗飘）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye, tentacle, crystals, glyphSlab, runeRing, figure } from './relics.mjs';
import { cbox, plankWall, roof, windowAt, plankDoor, barrel, crate, sack, pot, woodpile, clutter } from './detail.mjs';
import { candle, sigil, skulls, flag } from './arch.mjs';
import { pinnacle, tree, bunting } from './gothic.mjs';
import { bx, liteRoof, liteWindow, rowHouse, inHex } from './city.mjs';

const I = (id, build, react = 'building', fx = null) => ({ name: 'Prim_Imp_' + id, build, react, fx });
const S = (id, build, react = 'building') => ({ name: 'Prim_State_' + id, build, react });

// ---------------------------------------------------------------- 共用小件
/** 一块田：一垄垄庄稼（会摆），田埂一圈；w × d，cols 两色交替 */
function field(x, z, w, d, cols, { ry = 0, h = 4, rows = null, seed = 1 } = {}) {
	const r = rng(seed);
	const parts = [bx(w, 0.8, d, 'mud')];
	const n = rows ?? Math.max(3, Math.round(d / 3.2));
	for (let k = 0; k < n; k++) {
		const zz = -d / 2 + (d * (k + 0.5)) / n;
		const g = new THREE.BoxGeometry(w - 2, h, 1.8, Math.max(2, Math.round(w / 4)), 2, 1);
		const p = g.attributes.position;
		for (let i = 0; i < p.count; i++) { if (p.getY(i) > 0) { p.setY(i, p.getY(i) + Math.sin(p.getX(i) * 0.8 + k) * 0.6); } }
		g.translate(0, 0.8 + h / 2, zz);
		parts.push(anim(part(g, cols[k % cols.length]), 'foliage', 'height'));
	}
	for (const s of [-1, 1]) { parts.push(bx(w + 1, 1.6, 1.2, 'sod_dark', { z: s * (d / 2 + 0.6) }), bx(1.2, 1.6, d, 'sod_dark', { x: s * (w / 2 + 0.6) })); }
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, 0, z);
	return m;
}
/** 篱笆（编条或木栅），沿点列 */
function fence(pts, h = 4, col = 'wood') {
	const parts = [];
	for (let i = 0; i < pts.length - 1; i++) {
		const [x0, z0] = pts[i], [x1, z1] = pts[i + 1];
		const len = Math.hypot(x1 - x0, z1 - z0), n = Math.max(1, Math.round(len / 6));
		for (let k = 0; k <= n; k++) { const t = k / n; parts.push(bx(0.8, h, 0.8, 'wood_dark', { x: x0 + (x1 - x0) * t, z: z0 + (z1 - z0) * t })); }
		for (const y of [h * 0.45, h * 0.85]) { parts.push(part(beam([x0, y, z0], [x1, y, z1], 0.5, 0.5), col)); }
	}
	return merge(parts);
}
/** 一只羊（白毛团、黑脸） */
function sheep(x, z, ry = 0, s = 1) {
	const g = merge([part(wobble(place(new THREE.SphereGeometry(3 * s, 8, 6), { y: 3.4 * s, sx: 1.3 }), 0.3 * s, 0.4, x + z, 0.3), 'bone_warm'), part(place(ico(1.3 * s, 0), { x: 3.8 * s, y: 4 * s, sz: 0.9 }), 'ink'), ...[[-1.8, -1], [-1.8, 1], [1.8, -1], [1.8, 1]].map(([a, b]) => bx(0.6 * s, 2 * s, 0.6 * s, 'ink', { x: a * s, z: b * s }))]);
	g.rotateY(ry); g.translate(x, 0, z);
	return g;
}
/** 风车（西幻乡野地标）：石砌圆塔、木瓦尖顶、四片布帆叶 */
function windmill(x, z, h = 34, ry = 0) {
	const sails = [];
	for (let k = 0; k < 4; k++) { const a = (k / 4) * Math.PI * 2 + 0.4; sails.push(part(beam([0, 0, 0], [Math.cos(a) * 22, Math.sin(a) * 22, 0], 0.8, 0.8), 'wood_dark'), anim(part(place(new THREE.BoxGeometry(18, 4, 0.3), { x: Math.cos(a) * 12, y: Math.sin(a) * 12, rz: a }), 'bone_warm'), 'cloth', 0.4)); }
	const sail = merge(sails); sail.translate(0, h - 2, 8);
	const g = merge([part(lathe([[8, 0], [6.6, h * 0.5], [5.6, h], [0.01, h]], 12), (c, f) => (f % 4 ? 'bone_warm' : 'marble_shade')), part(place(new THREE.ConeGeometry(7.4, 10, 12), { y: h + 5 }), (c, f) => (f % 2 ? 'cult_red' : 'cult_red_dark')), sail, bx(3, 5, 0.6, 'wood_dark', { z: 7.6 }), liteWindow(0, h * 0.5, 6.2, 2, 3)]);
	g.rotateY(ry); g.translate(x, 0, z);
	return g;
}
/** 稻草人（田间，咩咩味：骷髅头、祭红布条） */
function scarecrow(x, z, { mask = false, col = 'cult_red' } = {}) {
	return merge([bx(0.8, 14, 0.8, 'wood_dark', { x, z }), part(beam([x - 6, 10, z], [x + 6, 10, z], 0.6, 0.6), 'wood_dark'), part(wobble(place(ico(2.6, 1), { x, y: 15, z }), 0.2, 0.3, x, 0.3), mask ? 'bone_warm' : 'thatch'), anim(part(place(new THREE.BoxGeometry(8, 6, 1.4), { x, y: 8, z }), col), 'cloth', 'height'), anim(part(place(new THREE.BoxGeometry(1, 4, 0.3), { x: x + 5.4, y: 7.6, z }), 'thatch'), 'cloth', 1)]);
}

// ---------------------------------------------------------------- 通用
// 麦田：一片片金黄与青绿的条田，田埂、一座风车、一个稻草人
function farm() {
	return merge([field(-26, -18, 44, 30, ['yellow_silk', 'dry_grass'], { seed: 1, ry: 0.1 }), field(24, -20, 40, 28, ['grass', 'grass_light'], { seed: 2, ry: -0.05 }), field(-20, 22, 40, 30, ['dry_grass_light', 'yellow_dark'], { seed: 3, ry: -0.1 }), field(28, 24, 34, 26, ['yellow_silk', 'grass_light'], { seed: 4 }), windmill(56, -50, 34, -0.4), scarecrow(4, 2)]);
}
// 矿坑：丘脚一道木框巷口（铁轨与矿车出来），旁边一座木井架（绞轮），一堆堆白色弃土，挂着灯
function mine() {
	const parts = [part(wobble(lathe([[60, -2], [50, 10], [30, 22], [0.01, 26]], 20), 2, 0.05, 101, 0.3).translate(-20, 0, -20), (c, f) => (f % 3 ? 'granite' : 'rock'))];
	parts.push(bx(12, 12, 4, 'ink', { x: -6, z: 8 }), bx(1.6, 13, 1.6, 'wood_dark', { x: -12, z: 10 }), bx(1.6, 13, 1.6, 'wood_dark', { x: 0, z: 10 }), bx(14, 1.6, 2, 'wood_dark', { x: -6, y: 12, z: 10 }));
	for (const s of [-1, 1]) { parts.push(bx(0.5, 0.5, 40, 'iron', { x: -6 + s * 2.4, y: 0.4, z: 28 })); }
	for (let k = 0; k < 12; k++) { parts.push(bx(7, 0.5, 1, 'wood_dark', { x: -6, y: 0, z: 10 + k * 3.4 })); }
	parts.push(bx(7, 4, 5, 'iron', { x: -6, y: 1, z: 30 }), bx(6, 1.6, 4, 'granite_dark', { x: -6, y: 5, z: 30 }));
	const head = merge([...[[-5, -5], [5, -5], [-5, 5], [5, 5]].map(([x, z]) => part(beam([x, 0, z], [x * 0.3, 40, z * 0.3], 1, 1), 'wood_dark')), part(place(new THREE.TorusGeometry(5, 0.8, 4, 14), { y: 40, ry: Math.PI / 2 }), 'iron'), bx(10, 1, 10, 'wood', { y: 20 }), bx(0.3, 30, 0.3, 'ink', { y: 10 })]);
	parts.push(head.translate(34, 0, 0));
	for (const [x, z, s] of [[30, 34, 1], [50, 20, 0.8], [-40, 40, 0.9]]) { parts.push(part(wobble(place(new THREE.ConeGeometry(14 * s, 12 * s, 9), { x, y: 6 * s, z }), 1, 0.1, x, 0.3), (c, f) => (f % 3 ? 'chalk' : 'chalk_shade'))); }
	parts.push(bx(0.6, 10, 0.6, 'ink', { x: 6, z: 14 }), anim(bx(1.6, 2, 1.6, 'glow_gold', { x: 6, y: 10, z: 14 }), 'flame', 0.3));
	return merge(parts);
}
// 采石场：一面一级级凿开的石崖，地上码着方石块，一架木踏轮起重机，工棚
function quarry() {
	const parts = [];
	for (let k = 0; k < 4; k++) { parts.push(bx(90 - k * 14, 8, 30 - k * 3, k % 2 ? 'granite' : 'granite_dark', { y: k * 8, z: -34 - k * 6 })); }
	for (let k = 0; k < 9; k++) { parts.push(cbox(8, 6, 6, k % 2 ? 'stone' : 'granite', { x: -40 + (k % 5) * 12, y: Math.floor(k / 5) * 6, z: 20 + Math.floor(k / 5) * 2, b: 0.5 })); }
	const crane = merge([part(place(new THREE.TorusGeometry(7, 1, 4, 14), { y: 8, ry: Math.PI / 2 }), 'wood_dark'), ...Array.from({ length: 8 }, (_, k) => part(beam([0, 8, 0], [0, 8 + Math.cos(k * 0.785) * 7, Math.sin(k * 0.785) * 7], 0.6, 0.6), 'wood')), part(beam([0, 0, 0], [0, 40, 16], 1.4, 1.4), 'wood_dark'), part(beam([0, 0, 6], [0, 40, 16], 1, 1), 'wood_dark'), bx(0.3, 18, 0.3, 'ink', { y: 22, z: 16 }), cbox(5, 4, 5, 'stone', { y: 18, z: 16, b: 0.4 })]);
	parts.push(crane.translate(30, 0, 0));
	parts.push(bx(16, 9, 10, 'wood', { x: -50, z: 0 }), liteRoof(16, 10, 6, 9, ['wood_dark', 'ink_light'], { gable: 'wood', seed: 201 }).rotateY(Math.PI / 2).translate(-50, 0, 0), marker('smoke', -46, 15, 0));
	return merge(parts);
}
// 牧场：编条篱笆围出的草场，羊群，石墙谷仓（祭红门），水槽
function pasture() {
	const r = rng(301);
	const parts = [fence([[-56, -46], [56, -46], [62, 40], [-60, 44], [-56, -46]], 5)];
	for (let k = 0; k < 9; k++) { parts.push(sheep(r.range(-40, 40), r.range(-30, 30), r() * 6)); }
	const barn = merge([bx(28, 14, 18, 'granite'), liteRoof(28, 18, 12, 14, ['ink_light', 'cult_red_dark'], { gable: 'wood', seed: 302 }).rotateY(Math.PI / 2), bx(8, 10, 0.6, 'cult_red', { z: 9.2 }), part(beam([-4, 0, 9.4], [4, 10, 9.4], 0.6, 0.6), 'bone_warm'), part(beam([4, 0, 9.4], [-4, 10, 9.4], 0.6, 0.6), 'bone_warm')]);
	parts.push(barn.translate(-30, 0, -60), plankWall(14, 3, 3, { x: 30, z: -30 }), anim(bx(13, 0.4, 2.4, 'pool', { x: 30, y: 2.6, z: -30 }), 'water', 1));
	return merge(parts);
}
// 猎人小屋：两座树皮锥顶小屋、晾皮的木框（皮子会飘）、鹿角架、篝火冒烟（收在半径 40 里，别被树挡住）
function camp() {
	const parts = [];
	for (const [x, z, s] of [[-14, -8, 1], [12, -14, 0.8]]) { parts.push(part(lathe([[10 * s, 0], [5 * s, 12 * s], [0.01, 22 * s]], 9), (c, f) => (f % 3 ? 'wood' : 'wood_dark')).translate(x, 0, z), bx(4 * s, 6 * s, 0.6, 'ink', { x, z: z + 7 * s })); }
	parts.push(bx(1, 14, 1, 'wood_dark', { x: 16, z: 14 }), bx(1, 14, 1, 'wood_dark', { x: 30, z: 14 }), bx(15, 1, 1, 'wood_dark', { x: 23, y: 13, z: 14 }), anim(bx(10, 10, 0.4, 'flesh_dark', { x: 23, y: 2, z: 14 }), 'cloth', 'height'));
	parts.push(bx(1, 10, 1, 'wood_dark', { x: -24, z: 20 }), part(taperGeo([[-24, 10, 20], [-28, 15, 20], [-30, 18, 22]], 0.6, 0.2, 5, 4), 'bone_warm'), part(taperGeo([[-24, 10, 20], [-20, 15, 20], [-18, 18, 22]], 0.6, 0.2, 5, 4), 'bone_warm'));
	parts.push(part(lathe([[0.01, 0], [4, 0.6], [4.4, 1.4], [0.01, 1.4]], 10), 'granite').translate(0, 0, 14), anim(part(place(new THREE.OctahedronGeometry(2.4, 0), { y: 3.6, z: 14, sy: 1.6 }), 'lava_hot'), 'flame', 'height'), marker('smoke', 0, 5, 14), marker('fire', 0, 3, 14));
	return merge(parts);
}
// 园圃：一行行葡萄藤架（紫果）、几棵果树（红果）、一座石砌压榨屋
function plantation() {
	const r = rng(501);
	const parts = [];
	for (let row = 0; row < 6; row++) {
		const z = -44 + row * 14;
		for (let k = 0; k < 6; k++) { parts.push(bx(0.8, 10, 0.8, 'wood_dark', { x: -50 + k * 16, z })); }
		parts.push(part(beam([-50, 9, z], [30, 9, z], 0.4, 0.4), 'wood_dark'), anim(part(place(new THREE.BoxGeometry(80, 6, 3, 16, 2, 1), { x: -10, y: 7, z }), (c, f) => (f % 5 === 0 ? 'violet_dark' : f % 2 ? 'jungle' : 'karst_green')), 'foliage', 0.5));
	}
	for (const [x, z] of [[46, -30], [50, 10], [40, 44]]) { parts.push(tree(x, z, 26, { crown: ['karst_green', 'jungle', 'cult_red'], seed: 502 + x })); }
	parts.push(bx(18, 10, 14, 'granite', { x: -44, z: 50 }), liteRoof(18, 14, 7, 10, ['cult_red', 'cult_red_dark'], { gable: 'granite', seed: 503 }).rotateY(Math.PI / 2).translate(-44, 0, 50), barrel(-32, 0, 52), barrel(-30, 0, 46));
	return merge(parts);
}
// 伐木营地：溪边一座水力锯坊（木屋、水车、锯台），一垛垛原木，伐过的树桩
function lumberMill() {
	const r = rng(601);
	const parts = [anim(bx(12, 0.6, 120, 'pool', { x: 40, y: 0.2 }), 'water', 1)];
	parts.push(bx(26, 14, 18, 'wood'), liteRoof(26, 18, 10, 14, ['wood_dark', 'ink_light'], { gable: 'wood', seed: 602 }).rotateY(Math.PI / 2), liteWindow(-6, 5, 9, 3, 3), marker('smoke', 6, 24, 0));
	const wheel = merge([part(place(new THREE.TorusGeometry(9, 1, 4, 16), { ry: Math.PI / 2 }), 'wood_dark'), ...Array.from({ length: 8 }, (_, k) => part(beam([0, Math.cos(k * 0.785) * 9, Math.sin(k * 0.785) * 9], [0, -Math.cos(k * 0.785) * 9, -Math.sin(k * 0.785) * 9], 0.8, 0.8), 'wood'))]);
	parts.push(wheel.translate(36, 9, 0));
	parts.push(woodpile(-30, 0, 20, 16), woodpile(-30, 0, -20, 16, { ry: 0.2 }), woodpile(0, 0, 34, 14, { ry: 1.4 }));
	for (let k = 0; k < 7; k++) { const a = r() * Math.PI * 2, d = r.range(30, 50); parts.push(part(lathe([[3, 0], [2.6, 3], [0.01, 3]], 8), (c) => (c.y > 2.5 ? 'log_end' : 'wood_dark')).translate(Math.cos(a) * d - 20, 0, Math.sin(a) * d)); }
	return merge(parts);
}
// 渔村（水上，以水面 y = 0）：两条渔船（帆会飘）、插在水里的网杆与渔网、高脚晾鱼台、灯
function fishingBoats() {
	const parts = [];
	for (const [x, z, ry] of [[-20, 10, 0.3], [24, -16, -0.6]]) {
		const hull = part(lathe([[0.01, -3], [6, -2], [8, 2], [8.4, 4], [0.01, 4]], 10), (c) => (c.y > 3 ? 'wood' : 'cult_red_dark'));
		hull.scale(1, 1, 2.6);
		const boat = merge([hull, bx(0.6, 24, 0.6, 'wood_dark', { y: 2 }), anim(part(place(new THREE.BoxGeometry(0.3, 14, 12), { x: 0.4, y: 14 }), 'bone_warm'), 'cloth', 'height')]);
		boat.rotateY(ry); boat.translate(x, 0, z); parts.push(boat);
	}
	for (let k = 0; k < 5; k++) { parts.push(bx(0.8, 16, 0.8, 'wood_dark', { x: 30 + k * 6, y: -6, z: 30 })); }
	parts.push(part(place(new THREE.PlaneGeometry(26, 8, 6, 3), { x: 42, y: 4, z: 30 }), 'ink_light'));
	const stilt = merge([...[[-6, -6], [6, -6], [-6, 6], [6, 6]].map(([x, z]) => bx(1, 18, 1, 'wood_dark', { x, y: -6, z })), bx(16, 1, 16, 'wood', { y: 12 }), ...[0, 1, 2].map((k) => bx(14, 0.4, 0.4, 'ink', { y: 18, z: -4 + k * 4 })), ...Array.from({ length: 9 }, (_, k) => anim(bx(0.8, 3, 0.4, 'iron_light', { x: -5 + (k % 3) * 5, y: 15, z: -4 + Math.floor(k / 3) * 4 }), 'cloth', 0.5)), bx(0.6, 8, 0.6, 'ink', { x: 7, y: 12, z: 7 }), anim(bx(1.6, 2, 1.6, 'glow_gold', { x: 7, y: 20, z: 7 }), 'flame', 0.3)]);
	parts.push(stilt.translate(-36, 0, -30));
	return merge(parts);
}
// 油井（蒸汽）：木钻塔、蒸汽机房（烟囱冒烟）、一圈油桶、一摊黑油
function oilWell() {
	const tower = merge([...[[-7, -7], [7, -7], [-7, 7], [7, 7]].map(([x, z]) => part(beam([x, 0, z], [x * 0.2, 46, z * 0.2], 1, 1), 'wood_dark')), ...[12, 24, 36].map((y) => bx(14 - y * 0.24, 0.8, 14 - y * 0.24, 'wood', { y })), bx(4, 3, 4, 'iron', { y: 46 })]);
	return merge([tower, bx(18, 12, 12, 'brick', { x: 26 }), bx(3, 22, 3, 'brick_dark', { x: 30, y: 12 }), marker('smoke', 30, 34, 0), ...Array.from({ length: 6 }, (_, k) => barrel(-20 + (k % 3) * 5, 0, 20 + Math.floor(k / 3) * 5, 1, k % 2 ? 'iron' : 'ink')), anim(part(place(new THREE.CircleGeometry(10, 12), { x: -6, y: 0.3, z: -24, rx: -Math.PI / 2 }), 'ink'), 'water', 0.5)]);
}

// ---------------------------------------------------------------- 神的特色改良
// 游牧帐（犹格）：几顶毡帐、羊群，空地上一座孤立的石拱门，拱顶托着一簇金球
function nomadTents() {
	const r = rng(701);
	const parts = [];
	for (const [x, z, s] of [[-30, -10, 1], [10, -30, 0.8], [30, 20, 0.9]]) { parts.push(merge([part(place(new THREE.CylinderGeometry(10 * s, 10.6 * s, 7 * s, 14), { y: 3.5 * s }), (c, f) => (f % 3 ? 'bone_warm' : 'felt_shade')), part(place(new THREE.ConeGeometry(11.4 * s, 7 * s, 14), { y: 10.5 * s }), (c, f) => (f % 2 ? 'bone_warm' : 'felt_shade')), bx(3.4 * s, 5 * s, 0.6, 'cult_red_dark', { z: 10.4 * s }), marker('smoke', 0, 14 * s, 0)]).translate(x, 0, z)); }
	for (let k = 0; k < 7; k++) { parts.push(sheep(r.range(-50, 50), r.range(20, 50), r() * 6)); }
	const arch = merge([cbox(5, 26, 5, 'bone_warm', { x: -9, b: 0.6 }), cbox(5, 26, 5, 'bone_warm', { x: 9, b: 0.6 }), part(place(new THREE.TorusGeometry(9, 2.6, 6, 12, Math.PI), { y: 26 }), 'bone_warm')]);
	const r2 = rng(702);
	for (let k = 0; k < 7; k++) { arch.translate(0, 0, 0); parts.push(part(place(ico(r2.range(1.4, 3), 2), { x: -46 + r2.range(-3, 3), y: 37 + r2.range(0, 5), z: -40 + r2.range(-2, 2) }), k % 3 ? 'gold' : 'glow_gold')); }
	parts.push(arch.translate(-46, 0, -40));
	return merge(parts);
}
// 祭潮渔场（达贡）：渔船、一座挂满贝壳串的海蚀拱、一片发光的珊瑚、水里伸出一根触须
function tideFishery() {
	const parts = [fishingBoats()];
	const arch = new THREE.TorusGeometry(16, 5, 8, 14, Math.PI);
	parts.push(part(wobble(place(arch, { x: 40, y: -4, z: 20, ry: 0.8 }), 1, 0.2, 801, 0.3), (c, f) => (f % 5 === 0 ? 'teal' : f % 3 ? 'granite' : 'teal_dark')));
	for (let k = 0; k < 10; k++) { const a = (k / 10) * Math.PI; parts.push(part(place(new THREE.ConeGeometry(1, 2, 5), { x: 40 + Math.cos(a) * 12 * 0.7, y: -2 + Math.sin(a) * 15, z: 20 + Math.cos(a) * 12 * 0.7 }), k % 2 ? 'flesh' : 'bone_warm')); }
	for (const t of tentacle([[-40, -2, 40], [-38, 10, 36], [-42, 18, 30], [-46, 20, 26]], 2.4, 0.4, 'teal_dark', 'teal', 'glow_teal')) { parts.push(anim(t, 'tentacle', 'height')); }
	return merge(parts);
}
// 火耕田（克图格亚）：烧黑的田，一垄垄焦土缝里透着余火（熔岩纹），冒着余烟的树桩，周围烧焦的枯树
function burnField() {
	const r = rng(901);
	const parts = [field(-24, -10, 50, 40, ['charred', 'ink'], { seed: 902, h: 1.4 }), field(30, 16, 40, 34, ['charred', 'mud'], { seed: 903, h: 1.4 })];
	for (let k = 0; k < 10; k++) { parts.push(anim(part(beam([r.range(-50, 50), 1.2, r.range(-30, 40)], [r.range(-50, 50), 1.2, r.range(-30, 40)], 0.8, 0.4), 'lava'), 'lava', 1)); }
	for (let k = 0; k < 5; k++) { const x = r.range(-50, 50), z = r.range(-40, 40); parts.push(part(lathe([[3, 0], [2.4, 4], [0.01, 4]], 8), (c) => (c.y > 3.6 ? 'ember' : 'charred')).translate(x, 0, z), marker('smoke', x, 4, z), marker('spark', x, 4, z)); }
	parts.push(tree(-56, 40, 30, { crown: ['charred', 'ink'], trunk: 'ink', seed: 904 }), tree(56, -40, 26, { crown: ['charred'], trunk: 'ink', seed: 905 }));
	return merge(parts);
}
// 哨石场（格赫罗斯）：采石场 + 四根四面刻眼的方尖柱（眼发红光）
function watchQuarry() {
	const parts = [quarry()];
	for (const [x, z] of [[-56, 40], [56, 40], [-60, -10], [60, -14]]) { parts.push(part(place(new THREE.CylinderGeometry(2, 4, 34, 4), { x, y: 17, z, ry: Math.PI / 4 }), 'granite'), part(place(new THREE.ConeGeometry(2.6, 5, 4), { x, y: 36.5, z, ry: Math.PI / 4 }), 'granite_dark')); for (let k = 0; k < 4; k++) { const a = k * Math.PI / 2; parts.push(eye(x + Math.sin(a) * 2.8, 26, z + Math.cos(a) * 2.8, 1.2, 'glow_red', { ry: a })); } }
	return merge(parts);
}
// 蛇窟（伊格）：一堆乱石里一个螺旋洞口（往下旋、深处透金光），盘在石上的石蛇，木架上晾着一张张蛇蜕
function serpentDen() {
	const r = rng(1101);
	const parts = [];
	for (let k = 0; k < 14; k++) { const a = r() * Math.PI * 2, d = r.range(14, 40); parts.push(part(wobble(place(ico(r.range(5, 10), 1), { x: Math.cos(a) * d, y: 3, z: Math.sin(a) * d, sy: 0.7 }), 0.8, 0.2, k, 0.3), (c, f) => (f % 3 ? 'granite' : 'moss_dark'))); }
	for (let k = 0; k < 5; k++) { parts.push(part(place(new THREE.TorusGeometry(12 - k * 2, 1.6, 4, 16), { y: 0.6 - k * 1.2, rx: Math.PI / 2 }), k % 2 ? 'granite_dark' : 'ink')); }
	parts.push(part(place(new THREE.CircleGeometry(3, 10), { y: -5, rx: -Math.PI / 2 }), 'glow_gold'));
	const coil = []; for (let t = 0; t <= 24; t++) { const a = t * 0.5; coil.push([30 + Math.cos(a) * (8 - t * 0.2), 8 + t * 0.4, 20 + Math.sin(a) * (8 - t * 0.2)]); }
	parts.push(part(taperGeo(coil, 2.6, 0.8, 50, 7), (c, f) => (Math.floor(f / 14) % 3 === 0 ? 'gold' : 'copper_green')));
	parts.push(bx(1, 12, 1, 'wood_dark', { x: -30, z: 30 }), bx(1, 12, 1, 'wood_dark', { x: -14, z: 30 }), bx(17, 0.8, 0.8, 'wood_dark', { x: -22, y: 12, z: 30 }));
	for (let k = 0; k < 3; k++) { parts.push(anim(part(taperGeo([[-28 + k * 6, 12, 30], [-27 + k * 6, 6, 30.4], [-28 + k * 6, 1, 30]], 1.2, 0.3, 6, 5), 'bone_warm'), 'cloth', 'height')); }
	return merge(parts);
}
// 梦花园（克苏鲁）：一排往一边歪的藤架、垂下的紫花藤、一座歪斜的门框（门里透青光）
function dreamGarden() {
	const parts = [];
	for (let row = 0; row < 4; row++) {
		const z = -36 + row * 22;
		const g = merge([...Array.from({ length: 5 }, (_, k) => bx(0.8, 14, 0.8, 'wood_dark', { x: -40 + k * 18, z: 0 })), part(beam([-40, 13, 0], [32, 13, 0], 0.5, 0.5), 'wood_dark'), ...Array.from({ length: 14 }, (_, k) => anim(part(place(new THREE.BoxGeometry(1.4, 6 + (k % 3) * 3, 0.6), { x: -38 + k * 5.2, y: 13 - (3 + (k % 3) * 1.5), z: 0 }), k % 3 ? 'violet' : 'flower_purple'), 'foliage', (x, y) => THREE.MathUtils.clamp((13 - y) / 10, 0, 1)))]);
		g.rotateZ(0.18); g.translate(0, 0, z); parts.push(g);
	}
	const door = merge([bx(2, 26, 2, 'ink_light', { x: -7 }), bx(2, 26, 2, 'ink_light', { x: 7 }), bx(16, 2, 2, 'ink_light', { y: 26 }), bx(12, 24, 0.4, 'glow_teal', { y: 1 })]);
	door.rotateZ(-0.22); door.translate(46, 0, 30);
	parts.push(door);
	return merge(parts);
}
// 冻土矿（撒托古亚）：冰封的井口与井架，一面蜂巢状的冰穴室（六角孔，有的透暖光），几个冻着的蛹茧
function frostMine() {
	const parts = [part(wobble(lathe([[56, -2], [46, 10], [26, 20], [0.01, 22]], 18), 2, 0.05, 1301, 0.3).translate(-20, 0, -24), (c, f) => (c.y > 14 ? 'snow' : f % 3 ? 'granite' : 'ice_side'))];
	parts.push(part(lathe([[7, 0], [7, 4], [5.6, 4.6], [5.6, 1], [0.01, 1]], 12), 'ice_top').translate(20, 0, 10), part(place(new THREE.CircleGeometry(5.4, 12), { x: 20, y: 0.6, z: 10, rx: -Math.PI / 2 }), 'ink'));
	for (let i = 0; i < 4; i++) { for (let j = 0; j < 3; j++) { const x = -40 + i * 10 + (j % 2) * 5, y = 6 + j * 8.6; parts.push(part(place(new THREE.CylinderGeometry(5, 5, 4, 6), { x, y, z: 10, rx: Math.PI / 2 }), 'ice_top'), part(place(new THREE.CircleGeometry(3.6, 6), { x, y, z: 12.1 }), (i + j) % 3 ? 'ink' : 'glow_gold')); } }
	for (const [x, z] of [[30, 40], [44, 24]]) { parts.push(part(wobble(place(new THREE.SphereGeometry(4, 10, 8), { x, y: 5, z, sy: 1.6 }), 0.4, 0.3, x, 0.2), 'bone_warm'), part(place(new THREE.CylinderGeometry(6, 6, 14, 6), { x, y: 7, z }), 'ice_side')); }
	return merge(parts);
}
// 猎营（伊塔库亚）：木桩高台上两顶尖帐、带鸟羽的长风幡、晾着的兽皮
function hunterCamp() {
	const parts = [];
	for (const x of [-12, 12]) { for (const z of [-10, 10]) { parts.push(bx(1.4, 14, 1.4, 'wood_dark', { x, z })); } }
	parts.push(bx(30, 1.4, 26, 'wood', { y: 14 }));
	for (const [x, z, s] of [[-6, -2, 1], [8, 4, 0.8]]) { parts.push(merge([part(lathe([[8 * s, 0], [4 * s, 9 * s], [0.01, 18 * s]], 8), (c, f) => (f % 3 ? 'bone_warm' : 'felt_shade')), bx(3 * s, 5 * s, 0.5, 'cult_red_dark', { z: 7 * s })]).translate(x, 15.4, z)); }
	for (const [x, z, h] of [[18, 14, 40], [-20, -14, 34]]) { parts.push(bx(0.8, h, 0.8, 'ink', { x, z })); const c = new THREE.BoxGeometry(16, 2.6, 0.3, 8, 1, 1); const p = c.attributes.position; for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 0.4) * 1.6); p.setY(i, p.getY(i) - (p.getX(i) + 8) * 0.1); } c.translate(x - 8.4, h - 3, z); parts.push(anim(part(c, (cc, f) => (f % 6 < 3 ? 'civ' : 'bone_warm')), 'cloth', (xx) => THREE.MathUtils.clamp((x - xx) / 16, 0, 1))); for (let k = 0; k < 3; k++) { parts.push(anim(part(place(new THREE.ConeGeometry(0.7, 5, 4), { x: x + (k - 1), y: h + 2, z, rz: (k - 1) * 0.3, sz: 0.3 }), 'bone_warm'), 'cloth', 0.5)); } }
	parts.push(part(beam([-16, 0, 16], [-12, 14, 10], 0.8, 0.8), 'wood'), anim(bx(8, 8, 0.4, 'flesh_dark', { x: 26, y: 2, z: -16 }), 'cloth', 'height'));
	return merge(parts);
}
// 黄花田（哈斯塔）：一垄垄明黄的花，几个戴白面具、披黄布的稻草人
function yellowFlowerField() {
	return merge([field(-24, -18, 48, 34, ['yellow_silk', 'yellow_dark'], { seed: 1501, h: 5 }), field(28, -14, 38, 30, ['yellow_silk', 'karst_green'], { seed: 1502, h: 5 }), field(0, 30, 70, 30, ['yellow_dark', 'yellow_silk'], { seed: 1503, h: 5 }), scarecrow(-6, -2, { mask: true, col: 'yellow_silk' }), scarecrow(40, 20, { mask: true, col: 'yellow_dark' }), scarecrow(-40, 14, { mask: true, col: 'yellow_silk' })]);
}

// ---------------------------------------------------------------- 教义改良
// 镇眠石圈（守眠）：一圈扁平压地的大石，石与石之间拉着粗绳，绳上挂着符纸（会飘）；比圣所的立石圈矮、扁
function slumberStones() {
	const r = rng(1601);
	const parts = [];
	const n = 9;
	for (let k = 0; k < n; k++) { const a = (k / n) * Math.PI * 2; parts.push(part(wobble(place(new THREE.BoxGeometry(14, 4, 10, 2, 1, 2), { x: Math.cos(a) * 40, y: 2, z: Math.sin(a) * 40, ry: -a }), 0.8, 0.2, k, 0.2), (c, f) => (f % 3 ? 'granite' : 'moss_dark'))); }
	for (let k = 0; k < n; k++) { const a0 = (k / n) * Math.PI * 2, a1 = ((k + 1) / n) * Math.PI * 2; const p0 = [Math.cos(a0) * 40, 4, Math.sin(a0) * 40], p1 = [Math.cos(a1) * 40, 4, Math.sin(a1) * 40]; parts.push(part(beam(p0, p1, 0.6, 0.6), 'thatch_dark')); for (let i = 1; i < 3; i++) { const t = i / 3; parts.push(anim(bx(1.6, 3, 0.2, 'bone_warm', { x: p0[0] + (p1[0] - p0[0]) * t, y: 1, z: p0[2] + (p1[2] - p0[2]) * t, ry: -a0 }), 'cloth', 'height')); } }
	parts.push(glyphSlab(0, 0, 16, 3, { y: 0, stone: 'granite_dark', glow: 'glow_pale', seed: 1602, lean: -Math.PI / 2 + 0.04 }));
	return merge(parts);
}
// 观星石台（窥星）：一块平整的高石台（刻着发光的星图），中间立一根指向天空的石柱，柱顶一颗星
function starPlatform() {
	const parts = [cbox(56, 6, 56, 'granite', { b: 0.8 }), cbox(50, 2, 50, 'bone_warm', { y: 6, b: 0.4 }), part(place(new THREE.TorusGeometry(20, 0.6, 3, 40), { y: 8.2, rx: Math.PI / 2 }), 'glow_violet')];
	for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2; parts.push(part(place(ico(0.8, 0), { x: Math.cos(a) * 14, y: 8.3, z: Math.sin(a) * 14 }), 'glow_violet'), part(beam([Math.cos(a) * 14, 8.2, Math.sin(a) * 14], [Math.cos(a + 0.52) * 14, 8.2, Math.sin(a + 0.52) * 14], 0.3, 0.2), 'glow_violet')); }
	parts.push(part(place(new THREE.CylinderGeometry(1.4, 3, 40, 6), { y: 28, rz: 0.25 }), 'granite'), part(place(new THREE.OctahedronGeometry(2.4, 0), { x: -5, y: 48, sy: 1.6 }), 'glow_gold'));
	parts.push(stoneStepsLite(16, 3, 2, 3, 28));
	return merge(parts);
}
function stoneStepsLite(w, n, h, d, z0) { const parts = []; for (let i = 0; i < n; i++) { parts.push(cbox(w, h * (n - i), d, i % 2 ? 'granite' : 'granite_dark', { z: z0 + d * (i + 0.5), b: 0.3 })); } return merge(parts); }
// 献祭石台（迎归）：一块伸向水面（+X）的平石，台面一道导向水里的沟槽（红），旁边一圈祭品（罐、头骨、烛）
function sacrificeStone() {
	const parts = [anim(part(place(new THREE.CircleGeometry(40, 24), { x: 50, y: 0.2, rx: -Math.PI / 2 }), 'sea_mid'), 'water', 1)];
	parts.push(part(wobble(place(new THREE.BoxGeometry(70, 8, 30, 4, 1, 2), { x: 10, y: 3, rz: -0.06 }), 1, 0.15, 1701, 0.2), (c, f) => (f % 3 ? 'granite_dark' : 'ink_light')));
	parts.push(anim(part(beam([-10, 7.3, 0], [44, 5, 0], 2.4, 0.4), 'cult_red'), 'ichor', 0.3));
	parts.push(skulls(-14, 10, 3, 7, 1.6, 1702), pot(-20, 7, -8, 0.7, 'cult_red_dark'), pot(-16, 7, -10, 0.6), candle(-6, 7, 10, 2), candle(2, 7, -10, 2.4), marker('fire', -24, 9, 0));
	return merge(parts);
}
// 蜕壳巢（蜕变）：湿地里一个草与泥筑的大窝，窝里窝边堆着人形的空壳（苍白、透一点粉）
function moltingNest() {
	const r = rng(1801);
	const parts = [anim(part(place(new THREE.CircleGeometry(50, 20), { y: 0.3, rx: -Math.PI / 2 }), 'pond_deep'), 'water', 1)];
	parts.push(part(wobble(lathe([[36, 0], [34, 8], [26, 12], [22, 6], [0.01, 4]], 24), 2, 0.1, 1802, 0.3), (c, f) => (f % 3 ? 'thatch_dark' : 'mud')));
	for (let k = 0; k < 9; k++) { const a = r() * Math.PI * 2, d = r.range(4, 30); const g = merge([part(wobble(place(new THREE.CapsuleGeometry(2.4, 9, 4, 6), { sz: 0.6 }), 0.4, 0.3, k, 0.3), (c, f) => (f % 4 ? 'flesh' : 'bone_warm')), part(place(ico(1.8, 1), { y: 7.6 }), 'flesh')]); g.rotateX(Math.PI / 2 - 0.2); g.rotateY(r() * 6); g.translate(Math.cos(a) * d, 6 + (d < 20 ? 0 : 3), Math.sin(a) * d); parts.push(g); }
	parts.push(...Array.from({ length: 8 }, (_, k) => { const a = (k / 8) * Math.PI * 2; return anim(part(taperGeo([[Math.cos(a) * 44, 0, Math.sin(a) * 44], [Math.cos(a) * 44 + 1, 10, Math.sin(a) * 44], [Math.cos(a) * 44, 16, Math.sin(a) * 44 + 1]], 0.5, 0.2, 4, 3), 'reed'), 'foliage', 'height'); }));
	return merge(parts);
}

// ---------------------------------------------------------------- 哨堡
function outpost() {
	const pts = [[-30, -30], [30, -30], [30, 30], [-30, 30], [-30, -30]];
	const parts = [];
	for (let i = 0; i < 4; i++) { const [x0, z0] = pts[i], [x1, z1] = pts[i + 1]; const n = 12; for (let k = 0; k < n; k++) { const t = k / n; if (i === 2 && Math.abs(k - 6) < 2) { continue; } const x = x0 + (x1 - x0) * t, z = z0 + (z1 - z0) * t; parts.push(bx(2, 12, 2, 'wood_dark', { x, z }), part(place(new THREE.ConeGeometry(1.2, 3, 5), { x, y: 13.5, z }), 'wood')); } }
	const tw = merge([...[[-5, -5], [5, -5], [-5, 5], [5, 5]].map(([x, z]) => bx(1.6, 34, 1.6, 'wood_dark', { x, z })), bx(14, 1, 14, 'wood', { y: 34 }), plankWall(14, 4, 0.8, { y: 35, z: 7 }), plankWall(14, 4, 0.8, { y: 35, z: -7 }), liteRoof(14, 14, 8, 40, ['cult_red_dark', 'wood_dark'], { gable: 'wood', seed: 1901 }), flag(0, 0, 10, { y: 48, w: 6 })]);
	parts.push(tw.translate(-14, 0, -14), anim(part(place(new THREE.OctahedronGeometry(2, 0), { x: 10, y: 3, z: 10, sy: 1.6 }), 'lava_hot'), 'flame', 'height'), marker('smoke', 10, 5, 10));
	return merge(parts);
}

// ---------------------------------------------------------------- 状态件
// 被破坏：踩倒的篱笆、翻倒的推车、一片烧焦的地、还在冒的余烟
function pillaged() {
	const r = rng(2001);
	const parts = [part(wobble(place(new THREE.CylinderGeometry(30, 34, 1, 14), { y: 0.5 }), 1.2, 0.1, 2001, 0), (c, f) => (f % 3 ? 'charred' : 'mud'))];
	for (let k = 0; k < 8; k++) { const a = r() * Math.PI * 2, d = r.range(14, 30); parts.push(part(beam([Math.cos(a) * d, 0.6, Math.sin(a) * d], [Math.cos(a) * d + r.range(-8, 8), 1.6, Math.sin(a) * d + r.range(-8, 8)], 1, 1), 'wood_dark')); }
	const cart = merge([bx(14, 5, 9, 'wood', { y: 2 }), part(place(new THREE.TorusGeometry(4, 0.8, 4, 10), { x: -5, y: 4, z: 5 }), 'wood_dark'), part(place(new THREE.TorusGeometry(4, 0.8, 4, 10), { x: 5, y: 4, z: 5 }), 'wood_dark')]);
	cart.rotateZ(1.4); cart.translate(10, 6, -6); parts.push(cart);
	for (let k = 0; k < 3; k++) { const x = r.range(-20, 20), z = r.range(-20, 20); parts.push(anim(part(place(ico(1.6, 0), { x, y: 1, z }), 'ember'), 'flame', 0.5), marker('smoke', x, 2, z)); }
	return merge(parts);
}
// 工地一档：标桩拉绳
function building1() {
	const parts = [];
	const pts = [[-36, -36], [36, -36], [36, 36], [-36, 36]];
	for (const [x, z] of pts) { parts.push(bx(1.2, 8, 1.2, 'wood', { x, z })); }
	for (let i = 0; i < 4; i++) { const [x0, z0] = pts[i], [x1, z1] = pts[(i + 1) % 4]; parts.push(part(beam([x0, 6, z0], [x1, 6, z1], 0.3, 0.3), 'cult_red')); }
	parts.push(sack(0, 0, 0), crate(10, 0, 4, 4), woodpile(-14, 0, -10, 10));
	return merge(parts);
}
// 工地二档：石地基 + 矮脚手架
function building2() {
	const parts = [building1(), cbox(64, 4, 64, 'granite', { b: 0.5 })];
	for (let k = 0; k < 5; k++) { const x = -32 + k * 16; for (const z of [-32, 32]) { parts.push(bx(1, 16, 1, 'wood', { x, y: 4, z })); } }
	parts.push(bx(66, 0.8, 4, 'wood_dark', { y: 12, z: -32 }), bx(66, 0.8, 4, 'wood_dark', { y: 12, z: 32 }));
	return merge(parts);
}
// 工地三档：高脚手架 + 罗马踏轮起重机
function building3() {
	const parts = [building2()];
	for (let k = 0; k < 5; k++) { const x = -32 + k * 16; for (const z of [-32, 32]) { parts.push(bx(1, 18, 1, 'wood', { x, y: 20, z })); } }
	parts.push(bx(66, 0.8, 4, 'wood_dark', { y: 26, z: -32 }), bx(66, 0.8, 4, 'wood_dark', { y: 26, z: 32 }));
	const crane = merge([part(place(new THREE.TorusGeometry(7, 1, 4, 14), { y: 8, ry: Math.PI / 2 }), 'wood_dark'), ...Array.from({ length: 8 }, (_, k) => part(beam([0, 8, 0], [0, 8 + Math.cos(k * 0.785) * 7, Math.sin(k * 0.785) * 7], 0.6, 0.6), 'wood')), part(beam([0, 0, 0], [0, 46, 18], 1.4, 1.4), 'wood_dark'), bx(0.3, 20, 0.3, 'ink', { y: 26, z: 18 }), cbox(5, 4, 5, 'stone', { y: 22, z: 18, b: 0.4 })]);
	parts.push(crane.translate(46, 0, 0));
	return merge(parts);
}

export const IMPROVEMENTS = [
	I('Farm', farm, 'field'), I('Mine', mine), I('Quarry', quarry), I('Pasture', pasture, 'field'), I('Camp', camp), I('Plantation', plantation, 'field'), I('FishingBoats', fishingBoats, 'water'), I('LumberMill', lumberMill), I('OilWell', oilWell),
	I('NomadTents', nomadTents), I('TideFishery', tideFishery, 'water'), I('BurnField', burnField, 'field'), I('WatchQuarry', watchQuarry), I('SerpentDen', serpentDen), I('DreamGarden', dreamGarden, 'field'), I('FrostMine', frostMine), I('HunterCamp', hunterCamp), I('YellowFlowerField', yellowFlowerField, 'field'),
	I('SlumberStones', slumberStones), I('StarPlatform', starPlatform), I('SacrificeStone', sacrificeStone, 'water'), I('MoltingNest', moltingNest, 'water'), I('Outpost', outpost),
	S('Pillaged', pillaged), S('Building1', building1), S('Building2', building2), S('Building3', building3),
];
