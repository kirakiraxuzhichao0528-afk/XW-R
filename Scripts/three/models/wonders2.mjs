// 天然神迹第二批 22 个（低模地图美术 M-5a；美术总纲 A1-07 例外、A1-08、A1-09）。规矩同 wonders.mjs：
// 原型为主，遗骸母题（骨、肋、眼）只做少量点缀；逐格的以格心为原点；沿边的以格边中点为原点、朝 +X、高 100 顶在 y = 0；
// 水上的以水面为 y = 0（只放在水面以上，水下看不见）；整组中心一件（Whole）超出神迹范围会被渲染器整体缩小。
import { THREE, part, place, merge, wobble, bend, beam, rng } from '../lib.mjs';
import { reeds } from './decor.mjs';
import { tufts, boulder, bushAt } from './groups.mjs';

const V2 = (pts) => pts.map(([x, y]) => new THREE.Vector2(x, y));
const lathe = (pts, seg) => new THREE.LatheGeometry(V2(pts), seg);
const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);
const seedOf = (r) => Math.floor(r() * 9999);

// 不规则的平圆片（水面、盐壳、地面色块）
function disc(r, rad, y, col, seg = 14, jag = 0.12) {
	const g = new THREE.CircleGeometry(rad, seg);
	const p = g.attributes.position;
	for (let i = 1; i < p.count; i++) {
		const k = 1 + r.range(-jag, jag);
		p.setXY(i, p.getX(i) * k, p.getY(i) * k);
	}
	g.rotateX(-Math.PI / 2);
	g.translate(0, y, 0);
	return typeof col === 'function' ? part(g, col) : part(g, col);
}

// 山峰：多棱锥，峰尖歪向一边（同 wonders.mjs 的 peak，颜色可换）
function peak(seed, baseR, height, sides, skew, colorOf, x = 0, z = 0) {
	const g = new THREE.ConeGeometry(baseR, height, sides, 5, false, rng(seed)() * Math.PI);
	g.translate(0, height / 2 - 6, 0);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = THREE.MathUtils.clamp((p.getY(i) + 6) / height, 0, 1);
		const k = t < 1 ? (1 - t) ** 0.85 / (1 - t) : 0;
		p.setXYZ(i, p.getX(i) * k + skew[0] * t + x, p.getY(i), p.getZ(i) * k + skew[1] * t + z);
	}
	wobble(g, baseR * 0.07, 0.03, seed, 0.3);
	return part(g, (c, f) => colorOf(c.y / height, f));
}

// 一串骨节（脊椎）：沿点列摆几块圆骨，块越往后越小
function vertebrae(points, size) {
	const parts = [];
	points.forEach(([x, y, z], i) => {
		const s = size * (1 - 0.06 * i);
		parts.push(part(wobble(place(ico(s, 1), { x, y, z, sy: 0.8 }), s * 0.12, 0.2, 70 + i, 0.3), (c) => (c.y > y + s * 0.2 ? 'bone' : 'bone_shade')));
		parts.push(part(place(new THREE.BoxGeometry(s * 2.6, s * 0.45, s * 0.6), { x, y: y + s * 0.2, z, ry: 0.3 * Math.sin(i) }), 'bone_shade'));
	});
	return parts;
}

function ribArc(x, z, span, h, yaw, rad = 2.6) {
	const pts = [];
	for (let t = 0; t <= 6; t++) {
		const f = t / 6;
		pts.push(new THREE.Vector3(-span / 2 + span * f, -2 + h * Math.sin(Math.PI * f), 0));
	}
	const g = new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 10, rad, 5, false);
	g.rotateY(yaw);
	g.translate(x, 0, z);
	return part(g, 'bone');
}

// 高台的地面薄片与侧壁（同 wonders.mjs 的 cap / skirt）
const cap = (col) => part(place(new THREE.CylinderGeometry(117, 117, 1.2, 6), { y: 0.6 }), col);
function skirt(bands) {
	return merge(bands.map((col, i) => part(place(new THREE.BoxGeometry(1.5, 100 / bands.length, 115.8), { x: 0.75, y: -100 * (i + 0.5) / bands.length }), col)));
}

// ================================================================ 丰饶

// 腐沃泽（潘塔纳尔湿地 + 火山口湖）：中间一圈苔藓火山口湖；四周撒深色积水、芦苇、烂木、半埋的肋骨
function craterLake() {
	const r = rng(501);
	const rim = wobble(lathe([[78, -2], [70, 6], [58, 12], [50, 9], [44, 1], [0.01, 1]], 18), 3, 0.06, 501, 0.3);
	// 整体抬 3 厘米：整组中心件下沉 2 厘米、高台薄片厚 1.2，水面不抬会被盖住
	return merge([part(rim, (c) => (c.y > 8 ? 'moss' : c.y > 3 ? 'moss_dark' : 'mud')), disc(r, 46, 1.6, 'pond_deep', 18), disc(r, 26, 1.8, 'sea_dark', 12)]).translate(0, 3, 0);
}

function marshBits(seed, bones) {
	const r = rng(seed);
	const parts = [disc(r, 20, 2, 'pond_deep', 10, 0.25), disc(r, 13, 2, 'mud', 9, 0.3)];   // 高于高台薄片（1.2）
	place(parts[1], { x: 22, z: 14 });
	for (const [x, z] of [[-16, 10], [14, -16]]) {
		const g = reeds(seed + x);
		place(g, { x, z, s: 0.8 });
		parts.push(g);
	}
	const log = part(place(new THREE.CylinderGeometry(3.2, 3.6, 34, 7), { x: 4, y: 2.4, z: 18, rz: Math.PI / 2, ry: 0.4 }), 'dead_wood');
	parts.push(log, part(wobble(place(ico(5, 1), { x: 0, y: 5, z: 18, sy: 0.4 }), 1, 0.3, seed, 0.2), 'moss'));
	if (bones) {
		for (let k = 0; k < 3; k++) { parts.push(ribArc(-6 + k * 8, -4, 26 - k * 4, 18 - k * 3, 1.2)); }
	}
	parts.push(...tufts(r, 0, 0, 30, 14, 12, ['reed', 'reed_dark', 'grass_dark']));
	return merge(parts);
}

// 盐骨原（白沙漠 + 撒哈拉之眼）：一圈圈同心环脊，一截半埋的巨大脊椎；格上撒白色蘑菇岩
function eyeRings() {
	const parts = [];
	for (let k = 0; k < 5; k++) {
		const r0 = 24 + 30 * k, w = 9 + k;
		const g = wobble(lathe([[r0 + w, -2], [r0 + w * 0.3, 5 + k * 0.6], [r0 - w * 0.3, 5 + k * 0.6], [r0 - w, -2]], 30)   /* 外圈到内圈，面朝上 */, 2.2, 0.05, 510 + k, 0.2);
		parts.push(part(g, (c) => (c.y > 3.5 ? (k % 2 ? 'sandstone' : 'sand_light') : 'sandstone_dark')));
	}
	parts.push(part(wobble(lathe([[16, -2], [10, 6], [0.01, 8]], 12), 1.5, 0.08, 515, 0.3), 'sandstone_dark'));
	const spine = [];
	for (let i = 0; i < 7; i++) { spine.push([-70 + i * 21, 2, 40 + 18 * Math.sin(i * 0.6)]); }
	parts.push(...vertebrae(spine, 9));
	return merge(parts);
}

function chalkMushrooms(seed) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < 3; k++) {
		const x = k ? r.range(-26, 26) : 0, z = k ? r.range(-22, 22) : 0, h = k ? r.range(16, 26) : r.range(32, 42), s = h * 0.5;
		const stem = wobble(lathe([[s * 0.55, 0], [s * 0.35, h * 0.35], [s * 0.3, h * 0.7], [s * 0.5, h * 0.82], [0.01, h * 0.84]], 9), s * 0.06, 0.1, seed + k, 0.3);
		place(stem, { x, z });
		parts.push(part(stem, (c) => (c.y < 3 ? 'sand_dark' : 'salt_shade')));
		parts.push(part(wobble(place(ico(s, 1), { x, y: h * 0.86, z, sy: 0.45 }), s * 0.1, 0.15, seed + k * 3, 0.3), (c) => (c.y > h * 0.88 ? 'salt' : 'salt_shade')));
	}
	return merge(parts);
}

// 胎丘（巧克力山）：圆锥形、顶部圆钝的褐色小山包；有一个裂开露出白骨
function chocoHill(seed, cracked) {
	const r = rng(seed);
	const h = r.range(30, 40), r0 = r.range(28, 34);
	const g = wobble(lathe([[r0, -3], [r0 * 0.86, h * 0.25], [r0 * 0.62, h * 0.6], [r0 * 0.36, h * 0.88], [0.01, h]], 12), 2, 0.08, seed, 0.3);
	const parts = [part(g, (c, f) => (c.y < h * 0.22 ? 'grass_dark' : f % 3 ? 'choco' : 'choco_light'))];
	if (cracked) {
		parts.push(part(place(new THREE.BoxGeometry(3, h * 0.55, r0 * 0.8), { x: r0 * 0.45, y: h * 0.45, rz: 0.5 }), 'mud'));
		parts.push(ribArc(r0 * 0.35, 0, h * 0.7, h * 0.5, Math.PI / 2, 2.4));
	}
	parts.push(...tufts(r, 0, 0, r0 * 1.1, 10, 8, ['grass', 'grass_dark']));
	return merge(parts);
}

// 鳞砂（撒哈拉之眼 + 棉花堡）：一层层像鱼鳞一样交叠的月牙沙台
function scaleDune(seed) {
	const r = rng(seed);
	const parts = [];
	let k = 0;
	for (let row = 0; row < 3; row++) {
		for (let i = -1; i <= 1; i++) {
			const x = i * 26 + (row % 2) * 13, z = -24 + row * 18, s = r.range(15, 19);
			const g = new THREE.SphereGeometry(s, 10, 4, Math.PI * 0.1, Math.PI * 0.8, 0, Math.PI * 0.5);
			place(g, { sx: 1.25, sy: 0.55, x, y: -1 + row * 3, z, ry: Math.PI * 0.5 });
			const col = ['sandstone', 'sandstone_dark', 'sand_dark'][k++ % 3];   // 比高台的浅沙深一档，鳞片才看得出
			parts.push(part(g, (c) => (c.y > -1 + row * 3 + s * 0.45 ? 'sandstone' : col)));
		}
	}
	return merge(parts);
}

// 刻痕谷（戈布斯坦岩画）：扁平大石，表面刻着深色纹路（几道像肋骨）
function glyphStone(seed) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < 2; k++) {
		const x = k ? r.range(18, 26) : 0, z = k ? r.range(-14, 14) : 0, s = k ? r.range(11, 14) : r.range(20, 24);
		const top = s * 0.55;
		parts.push(part(wobble(place(ico(s, 1), { x, y: s * 0.18, z, sy: 0.5, ry: r() * 3 }), s * 0.1, 0.12, seed + k, 0.2), (c, f) => (f % 3 ? 'rock' : 'granite')));
		const lines = k ? 2 : 4;
		for (let i = 0; i < lines; i++) {
			const off = (i - (lines - 1) / 2) * s * 0.32;
			parts.push(part(beam([x - s * 0.55, top, z + off - s * 0.15], [x + s * 0.55, top, z + off + s * 0.15], 1.2, 0.6), 'ochre_dark'));
		}
		if (!k) {
			parts.push(part(beam([x, top, z - s * 0.6], [x, top, z + s * 0.6], 1.4, 0.6), 'ochre_dark'));   // 脊
		}
	}
	parts.push(...tufts(r, 0, 0, 30, 10, 10, ['dry_grass', 'dry_grass_dark']));
	return merge(parts);
}

// 泪湖（玫瑰湖）：贴在水面上的粉色湖水、岸边白色盐堆；中心那格加一座泪滴形小岛
function pinkLake(seed, isle) {
	const r = rng(seed);
	const parts = [disc(r, 92, 0.35, 'pink_lake', 18, 0.06), disc(r, 58, 0.45, 'pink_deep', 14, 0.15)];
	for (let k = 0; k < 6; k++) {
		const a = (k / 6) * Math.PI * 2 + r.range(-0.3, 0.3), d = r.range(70, 84);
		parts.push(part(wobble(place(new THREE.ConeGeometry(r.range(5, 8), r.range(5, 9), 7), { x: Math.cos(a) * d, y: 2.5, z: Math.sin(a) * d }), 0.8, 0.3, seed + k, 0.2), (c) => (c.y > 3 ? 'salt' : 'salt_shade')));
	}
	if (isle) {
		const shape = new THREE.Shape();
		shape.moveTo(0, -22);
		shape.bezierCurveTo(16, -10, 14, 12, 0, 14);
		shape.bezierCurveTo(-14, 12, -16, -10, 0, -22);
		const g = new THREE.ExtrudeGeometry(shape, { depth: 3.5, bevelEnabled: true, bevelThickness: 1.2, bevelSize: 2, bevelSegments: 1 });
		g.rotateX(-Math.PI / 2);
		parts.push(part(g, (c) => (c.y > 3.2 ? 'grass' : 'sand_light')));
		parts.push(bushAt(r, 0, 2, 4, 'bush', 'bush_light'));
		// 泪滴形盐晶尖塔，约 60 厘米（M-7c 加高）
		const spire = wobble(lathe([[9, 2], [12, 10], [10, 22], [6, 38], [2.5, 52], [0.01, 60]], 10), 0.8, 0.15, seed, 0.2);
		spire.translate(0, 0, -6);
		parts.push(part(spire, (c, f) => (c.y < 12 ? 'pink_deep' : f % 3 ? 'salt' : 'pink_lake')));
	}
	return merge(parts).translate(0, 2, 0);   // 整体抬 2 厘米，免得被湖面盖住
}

// ================================================================ 余辉

// 脊台（罗赖马山）：四面陡崖的大平顶山，顶面绿、一串脊椎状的岩脊，崖上挂两道瀑布
function tepui() {
	const r = rng(520);
	const shape = new THREE.Shape();
	const n = 22;
	for (let i = 0; i <= n; i++) {
		const a = (i / n) * Math.PI * 2, d = 150 * (1 + 0.12 * Math.sin(a * 3 + 1) + r.range(-0.05, 0.05));
		const x = Math.cos(a) * d * 1.1, y = Math.sin(a) * d * 0.85;
		i ? shape.lineTo(x, y) : shape.moveTo(x, y);
	}
	const body = new THREE.ExtrudeGeometry(shape, { depth: 140, bevelEnabled: true, bevelThickness: 6, bevelSize: 8, bevelSegments: 1, steps: 4 });
	body.rotateX(-Math.PI / 2);
	body.translate(0, -6, 0);
	wobble(body, 4, 0.03, 520, 0);
	const parts = [part(body, (c) => (c.y > 136 ? 'karst_green' : Math.floor(Math.atan2(c.z, c.x) * 5) % 2 ? 'tepui' : 'granite_dark'))];
	const spine = [];
	for (let i = 0; i < 8; i++) { spine.push([-110 + i * 31, 140, 10 * Math.sin(i * 0.9)]); }
	parts.push(...vertebrae(spine, 12));
	for (const [x, z] of [[40, 128], [-90, 110]]) {
		parts.push(part(place(new THREE.BoxGeometry(10, 136, 3), { x, y: 70, z: z + 2 }), 'foam'));
	}
	for (let k = 0; k < 6; k++) { parts.push(bushAt(r, r.range(-120, 120), r.range(-80, 80), r.range(7, 11), 'karst_green', 'grass')); }
	return merge(parts);
}

// 冠谷（约塞米蒂）：半圆顶（一面削成陡壁）与圆顶花岗岩
function graniteDome(seed, half) {
	const r = rng(seed);
	const h = half ? 95 : 70, r0 = half ? 70 : 62;
	const g = wobble(lathe([[r0, -4], [r0 * 0.92, h * 0.3], [r0 * 0.75, h * 0.62], [r0 * 0.45, h * 0.9], [0.01, h]], 16), 3, 0.05, seed, 0.3);
	if (half) {
		const p = g.attributes.position;
		for (let i = 0; i < p.count; i++) { if (p.getX(i) > 18) { p.setX(i, 18 + (p.getX(i) - 18) * 0.06); } }
	}
	const parts = [part(g, (c, f) => (half && c.x > 16 ? (Math.floor(c.y / 9) % 2 ? 'granite_light' : 'granite') : f % 4 ? 'granite_light' : 'granite'))];
	if (half) {   // 陡壁上一道像眼睛的岩缝
		parts.push(part(place(new THREE.SphereGeometry(1, 8, 5), { x: 19.5, y: h * 0.55, z: 6, sx: 1.5, sy: 6, sz: 13 }), 'granite_dark'));
	}
	parts.push(...tufts(r, 0, 0, r0, 10, 10, ['grass', 'grass_dark']));
	return merge(parts);
}

// 喉湾（米尔福德峡湾）：朝海的暗色绿顶陡崖，每格一座尖峰（主教冠峰）
function fjordWall(grey) {
	const g = new THREE.BoxGeometry(6, 100, 115.8, 2, 10, 10);
	g.translate(3, -50, 0);
	const p = g.attributes.position;
	const r = rng(grey ? 531 : 530);
	for (let i = 0; i < p.count; i++) { if (p.getX(i) > 1) { p.setX(i, p.getX(i) + r.range(-1.5, 3.5)); } }
	const wall = part(g, (c, f) => (grey ? (Math.floor(-c.y / 8) % 2 ? 'granite' : 'granite_dark') : (f % 5 === 0 && c.y > -45 ? 'karst_green' : f % 2 ? 'granite_dark' : 'basalt')));
	const sod = part(wobble(place(new THREE.BoxGeometry(7, grey ? 2.5 : 5, 115.8, 2, 1, 8), { x: 1.2, y: -1 }), 0.6, 0.2, 9, 0.5), grey ? 'sod' : 'karst_green');
	return merge([wall, sod]);
}

const mitrePeak = (seed, h) => merge([peak(seed, 62, h, 5, [10, -6], (t, f) => (t > 0.8 ? 'granite_light' : t > 0.35 ? (f % 2 ? 'granite' : 'granite_dark') : 'karst_green'))]);

// 指拱（精致拱门）：一座红砂岩拱，像一根弯着的手指，带两处指节凸起
function fingerArch() {
	const pts = [];
	for (let t = 0; t <= 10; t++) {
		const a = Math.PI * t / 10;
		pts.push(new THREE.Vector3(-46 * Math.cos(a), 74 * Math.sin(a) ** 0.8, 0));
	}
	const parts = [part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 24, 11, 7, false), (c) => (Math.floor(c.y / 9) % 2 ? 'ochre' : 'danxia_orange'))];
	for (const t of [0.35, 0.62]) {
		const a = Math.PI * t;
		parts.push(part(wobble(place(ico(12, 1), { x: -46 * Math.cos(a), y: 74 * Math.sin(a) ** 0.8, sz: 0.85 }), 1.5, 0.2, 540 + t * 10, 0.3), 'ochre'));
	}
	for (const x of [-46, 46]) {
		parts.push(part(wobble(lathe([[20, -4], [15, 8], [11, 18], [9.5, 26]], 9), 1.5, 0.1, 541 + x, 0.3), 'ochre_dark'));
		parts[parts.length - 1].translate(x, 0, 0);
	}
	const base = wobble(lathe([[56, -4], [50, 3], [0.01, 4]], 14), 2, 0.06, 542, 0.2);
	parts.push(part(base, 'sandstone'));
	return merge(parts);
}

// 肋塔（魔鬼塔）：六棱石柱聚成的孤塔，底部外张的碎石坡；石柱深浅相间像一排肋骨
function devilsTower() {
	const r = rng(550);
	const parts = [part(wobble(lathe([[78, -4], [64, 10], [48, 26], [40, 30], [0.01, 30]], 16), 3, 0.06, 550, 0.3), (c, f) => (f % 3 ? 'pebble' : 'rock'))];
	const sp = 12;
	for (let j = -4; j <= 4; j++) {
		for (let i = -4; i <= 4; i++) {
			const x = i * sp + (j % 2 ? sp / 2 : 0), z = j * sp * 0.866;
			if (x * x + z * z > 42 * 42) { continue; }
			const h = 128 - (x * x + z * z) / 60 + r.range(-4, 4);
			const col = new THREE.CylinderGeometry(6.6, 7.6, h, 6, 3, false, Math.PI / 6);
			const p = col.attributes.position;
			for (let k = 0; k < p.count; k++) { const t = (p.getY(k) + h / 2) / h; p.setX(k, p.getX(k) + x * (1 - 0.12 * t)); p.setZ(k, p.getZ(k) + z * (1 - 0.12 * t)); }
			col.translate(0, h / 2 + 10, 0);
			parts.push(part(col, (c) => (c.y > h + 9 ? 'rock' : (i + j) % 2 ? 'granite' : 'granite_dark')));
		}
	}
	return merge(parts);
}

// 骨田（百内国家公园）：三根顶上深色的花岗岩塔峰，脚下一汪碧绿湖；另一格是两根矮一些的角峰
const paineColor = (t, f) => (t > 0.68 ? 'basalt' : f % 2 ? 'granite_light' : 'granite');
function paineTowers() {
	const r = rng(560);
	const parts = [];
	for (const [x, z, h, rr] of [[-26, -8, 150, 20], [0, 4, 172, 23], [26, -6, 140, 19]]) { parts.push(peak(560 + h, rr, h, 4, [r.range(-4, 4), r.range(-4, 4)], paineColor, x, z)); }
	parts.push(part(wobble(lathe([[82, -4], [62, 14], [36, 24], [0.01, 26]], 14), 3, 0.06, 561, 0.3), (c, f) => (f % 3 ? 'rock' : 'granite')));
	parts.push(disc(r, 26, 3, 'pool', 12));
	parts[parts.length - 1].translate(18, 0, 56);
	return merge(parts);
}
function paineHorns() {
	const parts = [peak(565, 28, 96, 4, [6, 2], paineColor, -18, 0), peak(566, 24, 80, 4, [-4, 4], paineColor, 22, 10)];
	parts.push(part(wobble(lathe([[80, -4], [58, 12], [0.01, 18]], 14), 3, 0.06, 567, 0.3), (c, f) => (f % 3 ? 'rock' : 'granite')));
	return merge(parts);
}

// 金骸城（帕依提提）：爬满藤的金色阶梯金字塔，顶上神庙正面一个骷髅浮雕
function goldPyramid() {
	const r = rng(570);
	const parts = [];
	for (let k = 0; k < 5; k++) {
		const w = 116 - k * 20, h = 14;
		parts.push(part(place(new THREE.BoxGeometry(w, h, w), { y: h * (k + 0.5) - 2 }), k % 2 ? 'gold_dark' : 'gold'));
	}
	parts.push(part(place(new THREE.BoxGeometry(18, 66, 20), { x: 0, y: 30, z: 52, rx: -0.78 }), 'gold_dark'));   // 正面台阶
	parts.push(part(place(new THREE.BoxGeometry(26, 16, 26), { y: 76 }), 'gold'));
	parts.push(part(wobble(place(ico(8, 1), { y: 78, z: 13, sz: 0.5 }), 0.6, 0.3, 571, 0.2), 'bone'));
	for (const x of [-3, 3]) { parts.push(part(place(new THREE.BoxGeometry(2.6, 2.6, 2), { x, y: 79.5, z: 17 }), 'window')); }
	for (let k = 0; k < 9; k++) {   // 藤与苔
		const a = r() * Math.PI * 2, lvl = Math.floor(r() * 4), w = (116 - lvl * 20) / 2;
		const x = Math.cos(a) > 0 ? w : -w, z = r.range(-w, w);
		const flip = r() < 0.5;
		parts.push(part(beam([flip ? z : x, 14 * (lvl + 1) - 2, flip ? x : z], [flip ? z : x * 1.04, 14 * lvl - 2, flip ? x * 1.04 : z], 1.4, 1.4), 'vine'));
		parts.push(part(wobble(place(ico(6, 1), { x: flip ? z : x * 0.9, y: 14 * (lvl + 1) - 1, z: flip ? x * 0.9 : z, sy: 0.45 }), 1, 0.2, 572 + k, 0.2), k % 2 ? 'jungle' : 'karst_green'));
	}
	return merge(parts);
}

// ================================================================ 启示

// 针林（贝马拉哈石林）：一簇灰色尖锐的石灰岩针，脚下几丛绿
function tsingy() {
	const r = rng(580);
	const parts = [];
	const placed = [];
	while (placed.length < 24) {
		const a = r() * Math.PI * 2, d = 58 * Math.sqrt(r());
		const x = Math.cos(a) * d, z = Math.sin(a) * d;
		if (placed.some(([px, pz]) => (x - px) ** 2 + (z - pz) ** 2 < 15 * 15)) { continue; }
		placed.push([x, z]);
	}
	placed.forEach(([x, z], k) => {
		const h = (1 - Math.hypot(x, z) / 90) * r.range(55, 85) + 12, rr = r.range(7, 11);
		const g = new THREE.ConeGeometry(rr, h, 4 + (k % 2), 3);
		g.translate(x, h / 2 - 3, z);
		parts.push(part(wobble(g, 1.2, 0.2, 580 + k, 0.1), (c, f) => (f % 3 ? 'karst' : 'karst_dark')));
	});
	for (let k = 0; k < 7; k++) { parts.push(bushAt(r, r.range(-58, 58), r.range(-58, 58), r.range(5, 8), 'jungle', 'karst_green')); }
	return merge(parts);
}

// 潮刻峡（吕瑟峡湾 · 布道石）：灰色花岗岩崖，横纹一道道；整组中心一块悬向海面（+X）的方形平台石
function pulpit() {
	const r = rng(590);
	const knoll = wobble(lathe([[80, -4], [68, 26], [52, 52], [30, 62], [0.01, 64]], 14), 4, 0.05, 590, 0.3);
	const parts = [part(knoll, (c) => (Math.floor(c.y / 8) % 2 ? 'granite' : 'granite_dark'))];
	const block = new THREE.BoxGeometry(46, 26, 40, 2, 2, 2);
	wobble(block, 1.2, 0.2, 591, 0.2);
	parts.push(part(place(block, { x: 44, y: 66 }), (c) => (c.y > 77 ? 'granite_light' : 'granite')));
	parts.push(part(place(new THREE.BoxGeometry(44, 1.2, 38), { x: 44, y: 79.6 }), 'sod'));
	parts.push(...tufts(r, -20, 0, 30, 10, 8, ['grass', 'grass_dark']).map((g) => g.translate(0, 62, 0)));
	return merge(parts);
}

// ================================================================ 庇护

// 静海（死海）：淡青色的湖面、白色盐柱，岸边一圈盐壳
function deadSea(seed) {
	const r = rng(seed);
	const parts = [disc(r, 92, 0.35, 'deadsea', 18, 0.06), disc(r, 54, 0.45, 'deadsea_deep', 14, 0.15)];
	for (let k = 0; k < 10; k++) {
		const a = (k / 10) * Math.PI * 2, d = r.range(78, 90);
		parts.push(part(place(new THREE.CylinderGeometry(r.range(8, 13), r.range(10, 15), 1.2, 7), { x: Math.cos(a) * d, y: 0.8, z: Math.sin(a) * d }), 'salt'));
	}
	for (let k = 0; k < 5; k++) {
		const a = r() * Math.PI * 2, d = r.range(18, 60), h = r.range(35, 60), s = r.range(6, 9);   // 加高（M-7c）：深坑里的湖从固定俯角也能露出顶
		const g = wobble(lathe([[s * 1.4, 0], [s, h * 0.4], [s * 0.8, h * 0.8], [s * 1.1, h], [0.01, h * 1.05]], 8), 0.8, 0.2, seed + k, 0.3);
		g.translate(Math.cos(a) * d, 0, Math.sin(a) * d);
		parts.push(part(g, (c, f) => (f % 3 ? 'salt' : 'salt_shade')));
	}
	return merge(parts).translate(0, 2, 0);
}

// 眠眼湖（火山口湖）：湖周一圈环形山，湖心一圈浅色「虹膜」和一座小锥（瞳孔）——一只闭着的眼
function craterEye() {
	const r = rng(600);
	const rim = wobble(lathe([[92, -2], [86, 14], [78, 38], [72, 45], [66, 28], [62, 4], [61, 0.5]], 22), 2.5, 0.06, 600, 0.3);   // 加高（M-7c）
	const parts = [part(rim, (c, f) => (c.y > 34 ? 'rock_ash' : f % 3 ? 'basalt' : 'granite_dark'))];
	parts.push(disc(r, 62, 0.4, 'sea_dark', 22, 0.03), disc(r, 32, 0.5, 'pool', 18, 0.05));
	parts.push(part(wobble(lathe([[16, 0], [11, 22], [6, 40], [0.01, 48]], 10), 1, 0.2, 601, 0.3), (c) => (c.y > 30 ? 'moss' : 'basalt')));
	for (let k = 0; k < 8; k++) {   // 环形山上几棵树
		const a = (k / 8) * Math.PI * 2 + r.range(-0.2, 0.2);
		parts.push(bushAt(r, Math.cos(a) * 80, Math.sin(a) * 80, 5, 'pine_dark', 'pine'));
		parts[parts.length - 1].translate(0, 30, 0);
	}
	return merge(parts).translate(0, 2, 0);
}

// 回春泉（青春之泉）：石头围成的泉池，水面微微发光，背后一道小跌水，旁边两棵开花的树
function spring() {
	const r = rng(610);
	const parts = [part(wobble(lathe([[40, -2], [38, 5], [33, 6], [33, 3.5], [0.01, 3.5]], 16), 1, 0.1, 610, 0), 'stone')];
	parts.push(disc(r, 33, 4, 'spring', 16, 0.02));
	for (let k = 0; k < 11; k++) {
		const a = (k / 11) * Math.PI * 2;
		parts.push(boulder(r, Math.cos(a) * 37, Math.sin(a) * 37, r.range(4.5, 6.5), ['stone', 'rock']));
		parts[parts.length - 1].translate(0, 3, 0);
	}
	for (let k = 0; k < 3; k++) { parts.push(boulder(r, -46 + k * 3, -6 + k * 6, 13 - k * 3, ['rock', 'stone'])); parts[parts.length - 1].translate(0, k * 9, 0); }
	parts.push(part(place(new THREE.BoxGeometry(3, 22, 9), { x: -36, y: 12, z: 2 }), 'spring'));
	for (const [x, z] of [[30, -48], [44, 32]]) {
		parts.push(part(place(new THREE.CylinderGeometry(1.8, 2.6, 26, 6), { x, y: 13, z }), 'wood'));
		parts.push(part(wobble(place(ico(14, 1), { x, y: 32, z, sy: 0.8 }), 1.6, 0.15, x, 0.4), (c, f) => (f % 4 === 0 ? 'flower_white' : 'lily_pink')));
	}
	parts.push(...tufts(r, 0, 0, 80, 26, 10, ['grass', 'grass_light', 'clover']));
	return merge(parts);
}

// 蛰盆（乌布苏盆地 + 下龙湾）：低洼盆地里撒低矮的喀斯特小丘和浅水洼；有的一串小丘排成盘着的脊背
function basinKnoll(seed, spine) {
	const r = rng(seed);
	const parts = [disc(r, r.range(12, 18), 2, 'pond', 10, 0.2)];
	parts[0].translate(r.range(-10, 10), 0, r.range(-10, 10));
	const knoll = (x, z, h, r0, k) => {
		const g = wobble(lathe([[r0, -3], [r0 * 0.9, h * 0.4], [r0 * 0.7, h * 0.85], [0.01, h]], 9), r0 * 0.1, 0.1, seed + k, 0.2);
		g.translate(x, 0, z);
		parts.push(part(g, (c) => (Math.floor(c.y / 7) % 2 ? 'karst_dark' : 'karst')));
		parts.push(part(wobble(place(ico(r0 * 0.75, 1), { x, y: h, z, sy: 0.4 }), 1, 0.2, seed + k, 0.2), 'karst_green'));
	};
	if (spine) {
		for (let i = 0; i < 6; i++) {
			const a = i * 0.75;
			knoll(Math.cos(a) * (12 + i * 5), Math.sin(a) * (12 + i * 5), 26 - i * 3, 11 - i, i);
		}
	} else {
		for (let k = 0; k < 3; k++) { knoll(r.range(-26, 26), r.range(-26, 26), r.range(14, 30), r.range(10, 16), k); }
	}
	parts.push(...tufts(r, 0, 0, 34, 12, 9, ['grass', 'grass_dark']));
	return merge(parts);
}

// ================================================================ 灾厄

// 雪冠（乞力马扎罗）：宽缓的火山锥，平顶一圈积雪，口里暗暗发红
function kilimanjaro() {
	const cone = wobble(lathe([[92, -6], [80, 14], [62, 44], [44, 70], [36, 80], [30, 82], [26, 77], [0.01, 76]], 16), 3.5, 0.04, 620, 0.35);
	const parts = [part(cone, (c, f) => (c.y > 64 ? (f % 5 === 0 ? 'snow_shadow' : 'snow') : c.y > 28 ? 'rock_ash' : f % 3 ? 'basalt' : 'moss_dark'))];
	parts.push(part(place(new THREE.CylinderGeometry(10, 10, 0.6, 10), { y: 76.6 }), 'ember'));
	return merge(parts);
}

// 烬眼（艾雅法拉）：冰盖火山，冰面裂开一道眼睛形状的熔岩缝；另一格是熔岩流与冰块
function emberEyeMain() {
	const cone = wobble(lathe([[90, -6], [76, 24], [54, 60], [34, 84], [0.01, 92]], 16), 3, 0.04, 630, 0.35);
	const parts = [part(cone, (c, f) => (c.y > 48 ? (f % 4 === 0 ? 'ice_side' : 'ice_top') : f % 3 ? 'basalt' : 'rock_ash'))];
	const eye = place(new THREE.SphereGeometry(1, 14, 6), { y: 88, sx: 26, sy: 3, sz: 9, ry: 0.4 });
	parts.push(part(eye, 'lava'), part(place(new THREE.SphereGeometry(1, 10, 5), { y: 89.5, sx: 6, sy: 2.5, sz: 6 }), 'lava_hot'));
	for (const s of [-1, 1]) {   // 上下眼睑
		const pts = [];
		for (let t = 0; t <= 6; t++) { const f = t / 6; pts.push(new THREE.Vector3(-28 + 56 * f, 89, s * 10 * Math.sin(Math.PI * f))); }
		const lid = new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 10, 2.4, 5, false);
		lid.rotateY(0.4);
		parts.push(part(lid, 'basalt'));
	}
	return merge(parts);
}

function emberFlow() {
	const r = rng(635);
	const parts = [part(wobble(lathe([[84, -4], [64, 14], [34, 24], [0.01, 26]], 14), 3, 0.06, 635, 0.3), (c, f) => (f % 3 ? 'basalt' : 'rock_ash'))];
	for (const a of [0.4, 2.2, 3.9]) {
		const pts = [[6, 26], [30, 20], [56, 9], [80, -1]].map(([d, y], i) => new THREE.Vector3(Math.cos(a + i * 0.12) * d, y + 1.2, Math.sin(a + i * 0.12) * d));
		parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 10, 3.2, 4, false), 'ember'));
	}
	for (let k = 0; k < 5; k++) {
		const a = r() * Math.PI * 2, d = r.range(30, 70);
		parts.push(part(wobble(place(new THREE.BoxGeometry(r.range(14, 22), r.range(5, 9), r.range(12, 18)), { x: Math.cos(a) * d, y: 18 - d * 0.22, z: Math.sin(a) * d, ry: r() * 3 }), 1, 0.2, 636 + k, 0.2), (c) => (c.y > 18 - d * 0.22 + 2 ? 'ice_top' : 'ice_side')));
	}
	return merge(parts);
}

// 吞舟渊（百慕大）：海面上一个深蓝色螺旋漩涡带白沫，一圈露出水面的牙状礁石，一根斜插的沉船桅杆
function maelstrom() {
	const r = rng(640);
	const g = new THREE.RingGeometry(4, 150, 48, 10);
	g.rotateX(-Math.PI / 2);
	g.translate(0, 0.5, 0);
	const parts = [part(g, (c) => {
		const d = Math.hypot(c.x, c.z), a = Math.atan2(c.z, c.x);
		const s = (((a + d * 0.045) / (Math.PI * 2)) * 3 % 1 + 1) % 1;
		if (d < 22) { return 'sea_dark'; }
		return s < 0.14 ? 'foam' : s < 0.5 ? 'sea_mid' : 'sea_dark';
	})];
	parts.push(disc(r, 8, 0.7, 'basalt', 10, 0.1));
	for (let k = 0; k < 11; k++) {
		const a = (k / 11) * Math.PI * 2 + r.range(-0.15, 0.15), d = r.range(128, 146), h = r.range(18, 34);
		const t = new THREE.ConeGeometry(r.range(6, 9), h, 5, 2);
		t.translate(0, h / 2 - 4, 0);
		bend(t, -Math.cos(a) * 6, -Math.sin(a) * 6, h);
		t.translate(Math.cos(a) * d, 0, Math.sin(a) * d);
		parts.push(part(wobble(t, 1, 0.2, 640 + k, 0.2), (c, f) => (c.y > h * 0.6 ? 'bone' : f % 2 ? 'basalt' : 'granite_dark')));
	}
	parts.push(part(beam([62, -2, 34], [78, 44, 26], 2.4, 2.4), 'wood_dark'), part(beam([64, 30, 24], [86, 34, 38], 1.6, 1.6), 'wood_dark'));
	parts.push(part(place(new THREE.BoxGeometry(14, 10, 0.5), { x: 76, y: 32, z: 31, ry: 0.6, rz: 0.2 }), 'felt_shade'));
	return merge(parts);
}

const W = (name, build) => ({ name, build });

export const WONDERS2 = [
	W('Prim_Wonder_CraterLake', craterLake),
	W('Prim_Wonder_MarshBits_A', () => marshBits(502, false)),
	W('Prim_Wonder_MarshBits_B', () => marshBits(503, true)),
	W('Prim_Wonder_CapMarsh', () => merge([cap('sod_dark')])),
	W('Prim_Wonder_SkirtMarsh', () => skirt(['sod_dark', 'mud', 'mud', 'rock'])),
	W('Prim_Wonder_EyeRings', eyeRings),
	W('Prim_Wonder_ChalkMushroom_A', () => chalkMushrooms(511)),
	W('Prim_Wonder_ChalkMushroom_B', () => chalkMushrooms(512)),
	W('Prim_Wonder_CapSand', () => merge([cap('sand_light')])),
	W('Prim_Wonder_SkirtSand', () => skirt(['sand_light', 'sandstone', 'sandstone_dark', 'sandstone', 'sandstone_dark'])),
	W('Prim_Wonder_ChocoHill_A', () => chocoHill(521, false)),
	W('Prim_Wonder_ChocoHill_B', () => chocoHill(522, false)),
	W('Prim_Wonder_ChocoHill_C', () => chocoHill(523, true)),
	W('Prim_Wonder_CapGrass', () => merge([cap('grass_dark')])),
	W('Prim_Wonder_SkirtEarth', () => skirt(['grass_dark', 'mud', 'mud', 'rock'])),
	W('Prim_Wonder_ScaleDune_A', () => scaleDune(525)),
	W('Prim_Wonder_ScaleDune_B', () => scaleDune(526)),
	W('Prim_Wonder_GlyphStone_A', () => glyphStone(527)),
	W('Prim_Wonder_GlyphStone_B', () => glyphStone(528)),
	W('Prim_Wonder_CapDry', () => merge([cap('dry_grass_dark')])),
	W('Prim_Wonder_SkirtRock', () => skirt(['dry_grass_dark', 'rock', 'granite', 'rock', 'granite_dark'])),
	W('Prim_Wonder_PinkLake', () => pinkLake(531, false)),
	W('Prim_Wonder_PinkLake_Isle', () => pinkLake(532, true)),
	W('Prim_Wonder_Tepui', tepui),
	W('Prim_Wonder_GraniteDome_A', () => graniteDome(535, true)),
	W('Prim_Wonder_GraniteDome_B', () => graniteDome(536, false)),
	W('Prim_Wonder_SkirtGranite', () => skirt(['grass_dark', 'granite_light', 'granite', 'granite_light', 'granite_dark'])),
	W('Prim_Wonder_FjordWall', () => fjordWall(false)),
	W('Prim_Wonder_FjordWallGrey', () => fjordWall(true)),
	W('Prim_Wonder_MitrePeak_A', () => mitrePeak(537, 150)),
	W('Prim_Wonder_MitrePeak_B', () => mitrePeak(538, 110)),
	W('Prim_Wonder_FingerArch', fingerArch),
	W('Prim_Wonder_DevilsTower', devilsTower),
	W('Prim_Wonder_PaineTowers', paineTowers),
	W('Prim_Wonder_PaineHorns', paineHorns),
	W('Prim_Wonder_GoldPyramid', goldPyramid),
	W('Prim_Wonder_CapJungle', () => merge([cap('jungle')])),
	W('Prim_Wonder_SkirtJungle', () => skirt(['jungle', 'mud', 'mud', 'rock'])),
	W('Prim_Wonder_Tsingy', tsingy),
	W('Prim_Wonder_Pulpit', pulpit),
	W('Prim_Wonder_DeadSea_A', () => deadSea(651)),
	W('Prim_Wonder_DeadSea_B', () => deadSea(652)),
	W('Prim_Wonder_CraterEye', craterEye),
	W('Prim_Wonder_Spring', spring),
	W('Prim_Wonder_BasinKnoll_A', () => basinKnoll(661, false)),
	W('Prim_Wonder_BasinKnoll_B', () => basinKnoll(662, true)),
	W('Prim_Wonder_Kilimanjaro', kilimanjaro),
	W('Prim_Wonder_EmberEye', emberEyeMain),
	W('Prim_Wonder_EmberFlow', emberFlow),
	W('Prim_Wonder_Maelstrom', maelstrom),
];
