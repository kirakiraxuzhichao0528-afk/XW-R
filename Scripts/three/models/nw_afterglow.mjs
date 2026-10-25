// 天然神迹 · 余辉类（地图美术重做 R-2；做法见 nw_sanctuary.mjs 开头）。每个主格立一个够高的主体（宏伟或诡秘），侧格接着原型的地貌。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker, lathe, ico, v3, taperGeo, tentacle, eye, inHex, forestRing, rockMass, scatter, tuft, reedClump, deadTree, coral, segmentedBody, petrified } from './nw_common.mjs';
import { glyphSlab, ribCage, crystals, floaters } from './relics.mjs';
import { cbox } from './detail.mjs';
import { wonderScene } from './nw_bounty.mjs';

const W = (name, build, fx = null, extra = {}) => ({ name, build, fx, react: 'wonder', ...extra });

/** 一座峰：多棱锥，峰尖歪向一边、半山腰饱满；colorOf(t 相对高, f 面序号) */
export function peak(seed, baseR, height, sides, skew, colorOf, x = 0, z = 0, hs = 12) {
	const g = new THREE.ConeGeometry(baseR, height, Math.max(sides, 7), hs, false, rng(seed)() * Math.PI);
	g.translate(0, height / 2 - 6, 0);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = THREE.MathUtils.clamp((p.getY(i) + 6) / height, 0, 1);
		const k = t < 1 ? (1 - t) ** 0.8 / (1 - t) : 0;
		p.setXYZ(i, p.getX(i) * k + skew[0] * t + x, p.getY(i), p.getZ(i) * k + skew[1] * t + z);
	}
	wobble(g, baseR * 0.06, 0.03, seed, 0.3);
	return part(g, (c, f) => colorOf(c.y / height, f));
}
const snowy = (line, a = 'granite', b = 'granite_dark') => (t, f) => (t > line + (f % 5) * 0.012 ? (f % 6 ? 'snow' : 'snow_shadow') : f % 3 ? a : b);

/** 一道瀑布：从 (x, y0, z) 落到 y1，宽 w，朝 +X；水是会流光的，脚下一团水雾标记 */
function waterfall(x, y0, y1, z, w, ry = 0) {
	const g = new THREE.PlaneGeometry(w, y0 - y1, 1, 6);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) { p.setZ(i, (1 - (p.getY(i) + (y0 - y1) / 2) / (y0 - y1)) ** 2 * 6); }
	g.rotateY(Math.PI / 2 + ry); g.translate(x, (y0 + y1) / 2, z);
	return merge([anim(part(g, (c, f) => (f % 3 ? 'foam' : 'pool')), 'water', 1), marker('steam', x + 4, y1 + 2, z)]);
}

// ================================================================ 独眼岩：乌卢鲁 × 加塔诺托亚（看它一眼就会石化）
// 一整块压扁的长条红色巨岩（竖纹深浅相间），正面一个巨大的眼窝，金色独眼半睁；岩脚一圈被它看成石头的人，岩壁上的红色岩画
function loneEye() {
	const parts = [];
	const prof = [[0.001, -8], [1.0, -8], [0.99, 26], [0.9, 50], [0.7, 64], [0.4, 70], [0.001, 71]].map(([x, y]) => [x, y]);
	const g = lathe(prof, 32);
	g.scale(90, 1, 54);
	wobble(g, 3.4, 0.05, 4101, 0.4);
	parts.push(part(g, (c, f) => (Math.floor((Math.atan2(c.z / 54, c.x / 90) + Math.PI) / (Math.PI * 2) * 40) % 3 ? 'ochre' : 'ochre_dark')));
	parts.push(part(wobble(place(new THREE.SphereGeometry(1, 14, 8), { x: 0, y: 34, z: 50, sx: 20, sy: 13, sz: 8 }), 0.6, 0.2, 5, 0), 'ochre_dark'));
	parts.push(eye(0, 34, 53, 13, 'glow_gold', { lid: 'ochre_dark', white: 'bone_warm' }));
	for (let k = 0; k < 7; k++) { const x = -60 + k * 18; parts.push(part(beam([x, 12 + (k % 3) * 6, 46 - Math.abs(x) * 0.12], [x + 6, 18 + (k % 3) * 6, 46 - Math.abs(x) * 0.12], 1.4, 0.4), 'cult_red'), part(place(new THREE.TorusGeometry(2, 0.4, 3, 8), { x: x + 3, y: 24, z: 47 - Math.abs(x) * 0.12 }), 'cult_red')); }
	parts.push(petrified(16, 70, 96, 4102, { col: 'granite', cz: 20 }));
	parts.push(...scatter(10, 4103, (x, z, i) => tuft(x, z, 6, ['dry_grass', 'dry_grass_dark'], i), { ri: 96, avoid: (x, z) => (x / 96) ** 2 + (z / 60) ** 2 < 1 }));
	return merge(parts);
}
const LONE_EYE_FX = () => [
	{ type: 'light', pos: [0, 40, 70], color: '#ffcc55', intensity: 3, radius: 300, pulse: 0.6 },
	{ type: 'particles', kind: 'motes', pos: [0, 0, 40], count: 40, radius: 70, height: 50, color: '#ffe0a0', size: 2.6 },
];

// ================================================================ 脊台：罗赖马山（桌山）× 罗伊格尔（无形的双生，另一个是札尔）
// 主格：四面陡崖的平顶山（高 130），崖上两道瀑布落进雾里，山顶一整条巨大的脊椎岩脊；侧格：矮一些的台地、雨林
function spineMesaMain() {
	const r = rng(4201);
	const parts = [];
	const shape = new THREE.Shape();
	for (let i = 0; i <= 26; i++) { const a = (i / 26) * Math.PI * 2, d = 82 * (1 + 0.1 * Math.sin(a * 3 + 1) + r.range(-0.05, 0.05)); const x = Math.cos(a) * d, y = Math.sin(a) * d * 0.9; i ? shape.lineTo(x, y) : shape.moveTo(x, y); }
	const body = new THREE.ExtrudeGeometry(shape, { depth: 130, bevelEnabled: true, bevelThickness: 6, bevelSize: 6, bevelSegments: 2, steps: 8 });
	body.rotateX(-Math.PI / 2); body.translate(0, -6, 0);
	wobble(body, 4, 0.03, 4202, 0);
	parts.push(part(body, (c, f) => (c.y > 126 ? (f % 3 ? 'karst_green' : 'jungle') : Math.floor(c.y / 12) % 2 ? 'tepui' : 'granite_dark')));
	for (let i = 0; i < 9; i++) { const x = -60 + i * 15, y = 130 + Math.sin(i * 0.7) * 2, z = 8 * Math.sin(i * 0.9); parts.push(part(wobble(place(ico(9 - Math.abs(i - 4) * 0.6, 1), { x, y: y + 4, z, sy: 0.85 }), 0.8, 0.3, i, 0.3), (c, f) => (f % 3 ? 'bone_warm' : 'bone_shade')), part(place(new THREE.ConeGeometry(3, 14, 4), { x, y: y + 16, z }), 'bone_shade'), part(place(new THREE.BoxGeometry(22, 3, 4), { x, y: y + 4, z, ry: 0.3 * Math.sin(i) }), 'bone_shade')); }
	parts.push(waterfall(84, 128, 4, 20, 10), waterfall(78, 128, 4, -34, 7, 0.4));
	for (let k = 0; k < 14; k++) { const a = r() * Math.PI * 2, d = r.range(10, 66); parts.push(anim(part(wobble(place(ico(r.range(6, 10), 1), { x: Math.cos(a) * d, y: 132, z: Math.sin(a) * d * 0.8, sy: 0.6 }), 1, 0.2, k, 0.3), k % 2 ? 'jungle' : 'karst_green'), 'foliage', 0.3)); }
	return merge(parts);
}
function spineMesaSide() {
	const r = rng(4210);
	const parts = [];
	parts.push(rockMass([[70, -4], [66, 30], [62, 70], [58, 82], [0.01, 84]], { seed: 4211, seg: 12, amp: 5, colorOf: (t, f) => (t > 0.96 ? 'karst_green' : Math.floor(t * 8) % 2 ? 'tepui' : 'granite_dark') }));
	parts.push(...scatter(10, 4212, (x, z, i) => anim(part(wobble(place(ico(r.range(7, 11), 1), { x, y: 88, z, sy: 0.6 }), 1, 0.2, i, 0.3), i % 2 ? 'jungle' : 'karst_green'), 'foliage', 0.3), { ri: 52 }));
	parts.push(forestRing(26, 74, 98, 4213, { cols: ['jungle', 'karst_green', 'jungle_light'] }));
	return merge(parts);
}
const SPINE_FX = () => [
	{ type: 'mist', pos: [0, 10, 0], inner: 70, outer: 140, color: '#d8eef0', opacity: 0.5 },
	{ type: 'light', pos: [0, 150, 0], color: '#bff3e7', intensity: 2, radius: 300, pulse: 0.5 },
	{ type: 'particles', kind: 'steam', pos: [84, 0, 0], count: 30, radius: 20, height: 40, color: '#f0f8fa', color2: '#a8c0c8', size: 10, speed: 0.4 },
];

// ================================================================ 冠谷：约塞米蒂（半穹顶）× 札尔（双生里留下的那一个）
// 主格：一面削成陡壁的花岗岩半穹顶（高 140），陡壁上一道竖着的眼缝透紫光，穹顶顶上一圈石刺像王冠；侧格：圆穹顶、云杉林
function crownValeMain() {
	const parts = [];
	const g = lathe([[84, -4], [80, 30], [70, 70], [52, 108], [28, 132], [0.01, 140]], 28);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) { if (p.getX(i) > 22) { p.setX(i, 22 + (p.getX(i) - 22) * 0.05); } }
	wobble(g, 3, 0.04, 4301, 0.3);
	parts.push(part(g, (c, f) => (c.x > 20 ? (Math.floor(c.y / 10) % 2 ? 'granite_light' : 'granite') : f % 4 ? 'granite_light' : 'granite')));
	parts.push(part(place(new THREE.SphereGeometry(1, 10, 8), { x: 24, y: 72, z: 0, sx: 2, sy: 36, sz: 9 }), 'ink'), part(place(new THREE.SphereGeometry(1, 10, 8), { x: 25, y: 72, z: 0, sx: 1.6, sy: 30, sz: 4 }), 'glow_violet'));
	for (let k = 0; k < 11; k++) { const a = (k / 11) * Math.PI - Math.PI / 2 + Math.PI, rr = 26, h = 12 + (k % 3) * 6; parts.push(part(place(new THREE.ConeGeometry(3, h, 5), { x: Math.cos(a) * rr * 0.9 + 2, y: 128 + h / 2 - Math.abs(Math.sin(a)) * 6, z: Math.sin(a) * rr }), 'granite_dark')); }
	parts.push(forestRing(30, 70, 98, 4302, { cols: ['pine', 'pine_dark', 'karst_green'] }));
	return merge(parts);
}
function crownValeSide() {
	const parts = [rockMass([[72, -4], [68, 26], [56, 60], [34, 84], [0.01, 92]], { seed: 4310, seg: 22, amp: 3, colorOf: (t, f) => (f % 4 ? 'granite_light' : 'granite') })];
	parts.push(forestRing(34, 64, 100, 4311, { cols: ['pine', 'pine_dark', 'karst_green'] }));
	return merge(parts);
}
const CROWN_FX = () => [
	{ type: 'light', pos: [40, 72, 0], color: '#b078ff', intensity: 3, radius: 280, pulse: 0.7 },
	{ type: 'mist', pos: [0, 12, 0], inner: 80, outer: 150, color: '#d8d0f0', opacity: 0.35 },
	{ type: 'particles', kind: 'motes', pos: [30, 20, 0], count: 40, radius: 40, height: 100, color: '#c8a0ff', size: 3 },
];

// ================================================================ 喉湾：米尔福德峡湾 × 尼约格塔（黑暗里的那个东西，「不该存在之物」）
// 主格：一座下半截长着绿的尖峰（主教冠峰，高 170）；峰脚朝海一侧张着一张喉咙般的岩洞（一圈石牙），洞里淌出黑色黏液流进海；侧格：矮尖峰、崖上瀑布
function throatMain() {
	const parts = [peak(4401, 70, 170, 6, [10, -6], (t, f) => (t > 0.82 ? 'granite_light' : t > 0.36 ? (f % 2 ? 'granite' : 'granite_dark') : f % 3 ? 'karst_green' : 'jungle'), -10, 0)];
	const mouth = merge([part(place(new THREE.TorusGeometry(20, 7, 8, 18), { x: 50, y: 18, z: 0, ry: Math.PI / 2, sy: 1.3 }), 'granite_dark'), part(place(new THREE.CircleGeometry(19, 18), { x: 49, y: 18, ry: Math.PI / 2, sy: 1.3 }), 'ink')]);
	parts.push(mouth);
	for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2; parts.push(part(place(new THREE.ConeGeometry(2.4, 9, 4), { x: 51, y: 18 + Math.sin(a) * 20, z: Math.cos(a) * 15, rx: -Math.cos(a) * 1.3, rz: Math.sin(a) * 0.3 }), 'bone_warm')); }
	const ooze = [[50, 4, 0], [62, 1, 4], [76, 0, 8], [96, -1, 6]];
	parts.push(anim(part(taperGeo(ooze, 8, 4, 16, 8), 'ink'), 'ichor', 0.8));
	parts.push(...tentacle([[48, 18, 6], [60, 26, 10], [70, 22, 18]], 2.6, 0.5, 'ink', 'violet_dark', 'glow_violet').map((g) => anim(g, 'tentacle', 0.9)));
	return merge(parts);
}
function throatSide() {
	const parts = [peak(4410, 60, 120, 5, [6, 8], (t, f) => (t > 0.8 ? 'granite_light' : t > 0.36 ? (f % 2 ? 'granite' : 'granite_dark') : 'karst_green'), -14, 0)];
	parts.push(waterfall(30, 90, 2, 10, 6));
	return merge(parts);
}
const THROAT_FX = () => [
	{ type: 'light', pos: [56, 20, 0], color: '#8a4aff', intensity: 2.4, radius: 220, pulse: 0.4 },
	{ type: 'mist', pos: [30, 8, 0], inner: 40, outer: 130, color: '#a8b8c8', opacity: 0.45 },
	{ type: 'particles', kind: 'drips', pos: [52, 0, 0], count: 30, radius: 14, height: 36, color: '#2a1a30', size: 3 },
];

// ================================================================ 指拱：精致拱门 × 阿特拉克·纳克亚（在深渊上永远织桥的蜘蛛）
// 一座细长的红砂岩拱（高 100），拱下张着一张巨大的蛛网（骨白的丝），几条石化的巨大蛛腿扒在拱上，拱顶一簇发红光的眼
function fingerArch() {
	const parts = [];
	const pts = [];
	for (let t = 0; t <= 14; t++) { const a = Math.PI * t / 14; pts.push(new THREE.Vector3(-50 * Math.cos(a), 100 * Math.sin(a) ** 0.75, 0)); }
	parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 40, 9, 9, false), (c) => (Math.floor(c.y / 8) % 2 ? 'ochre' : 'danxia_orange')));
	for (const x of [-50, 50]) { parts.push(rockMass([[22, -4], [17, 10], [12, 20], [10, 28]], { seed: 4501 + x, seg: 10, amp: 1.5, x, colorOf: () => 'ochre_dark' })); }
	parts.push(rockMass([[70, -4], [62, 3], [0.01, 4]], { seed: 4502, seg: 20, amp: 2, colorOf: (t, f) => (f % 3 ? 'sandstone' : 'sandstone_dark') }));
	// 蛛网：从拱下往外辐射的丝 + 一圈圈横丝
	const C = [0, 50, 0];
	const spokes = [];
	for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2; let end = [Math.cos(a) * 46, 50 + Math.sin(a) * 46, 0]; if (end[1] < 4) { end[1] = 4; } spokes.push(end); parts.push(part(beam(C, end, 0.5, 0.5), 'bone_warm')); }
	for (let ring = 1; ring <= 5; ring++) { for (let k = 0; k < 12; k++) { const a0 = (k / 12) * Math.PI * 2, a1 = ((k + 1) / 12) * Math.PI * 2, rr = ring * 8.6; const p0 = [Math.cos(a0) * rr, Math.max(4, 50 + Math.sin(a0) * rr), 0], p1 = [Math.cos(a1) * rr, Math.max(4, 50 + Math.sin(a1) * rr), 0]; parts.push(part(beam(p0, p1, 0.3, 0.3), ring === 5 ? 'glow_pale' : 'bone_warm')); } }
	// 蛛腿：从拱顶后方伸下来扒住拱
	for (let k = 0; k < 6; k++) { const s = k < 3 ? -1 : 1, i = k % 3; const legs = [[s * 6, 104, -14], [s * (24 + i * 10), 120 - i * 8, -18], [s * (40 + i * 8), 80 - i * 16, -8]]; parts.push(part(taperGeo(legs, 3, 1, 12, 6), (c, f) => (f % 4 ? 'ink_light' : 'ink'))); }
	parts.push(part(wobble(place(new THREE.SphereGeometry(14, 14, 10), { y: 108, z: -14, sz: 1.3 }), 1, 0.1, 4503, 0.3), 'ink_light'));
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI - Math.PI; parts.push(part(place(ico(k < 2 ? 2.4 : 1.4, 1), { x: Math.cos(a) * 7, y: 112 + Math.sin(-a) * 3, z: 2 }), 'glow_red')); }
	return merge(parts);
}
const ARCH_FX = () => [
	{ type: 'light', pos: [0, 112, 10], color: '#ff4a5a', intensity: 2.6, radius: 260, pulse: 0.8 },
	{ type: 'particles', kind: 'motes', pos: [0, 10, 0], count: 50, radius: 50, height: 90, color: '#ffe8d0', size: 2.4 },
];

// ================================================================ 肋塔：魔鬼塔 × 戈尔-戈罗斯（黑石之神）
// 六棱石柱聚成的孤塔（高 150），石柱深浅相间像一排肋骨；塔顶立着一块墨黑的方尖巨石，刻文发红光，四周悬着碎石
function ribTower() {
	const r = rng(4601);
	const parts = [rockMass([[90, -4], [74, 14], [56, 32], [46, 38], [0.01, 38]], { seed: 4602, seg: 24, amp: 4, colorOf: (t, f) => (f % 3 ? 'pebble' : 'rock') })];
	const sp = 12;
	for (let j = -5; j <= 5; j++) {
		for (let i = -5; i <= 5; i++) {
			const x = i * sp + (j % 2 ? sp / 2 : 0), z = j * sp * 0.866;
			if (x * x + z * z > 46 * 46) { continue; }
			const h = 150 - (x * x + z * z) / 50 + r.range(-5, 5);
			const col = new THREE.CylinderGeometry(6.4, 7.6, h, 6, 4, false, Math.PI / 6);
			const p = col.attributes.position;
			for (let k = 0; k < p.count; k++) { const t = (p.getY(k) + h / 2) / h; p.setX(k, p.getX(k) + x * (1 - 0.14 * t)); p.setZ(k, p.getZ(k) + z * (1 - 0.14 * t)); }
			col.translate(0, h / 2 + 12, 0);
			parts.push(part(col, (c) => (c.y > h + 10 ? 'rock' : (i + j) % 2 ? 'granite' : 'granite_dark')));
		}
	}
	parts.push(glyphSlab(0, 0, 18, 46, { stone: 'ink', glow: 'glow_red', seed: 4603, y: 158 }));
	parts.push(floaters(34, 150, 200, 9, 4604, 'granite_dark', 'glow_red'));
	return merge(parts);
}
const RIB_FX = () => [
	{ type: 'light', pos: [0, 200, 6], color: '#ff3a4a', intensity: 3, radius: 320, pulse: 0.9 },
	{ type: 'surface', shader: 'runes', pos: [0, 162, 0], radius: 34, hot: '#ff3a4a' },
	{ type: 'particles', kind: 'embers', pos: [0, 160, 0], count: 40, radius: 20, height: 60, color: '#ff8a6a', color2: '#ff2a3a', size: 3 },
];

// ================================================================ 骨田：百内国家公园 × 莫尔迪基安（尸骸之神：死者都归它）
// 主格：三根顶上深色的花岗岩塔峰（高 170），脚下一汪碧绿湖，湖边一片白骨田，骨堆上燃着紫色的冥火；侧格：两根角峰、骨田
function boneFieldMain() {
	const r = rng(4701);
	const paine = (t, f) => (t > 0.66 ? (f % 3 ? 'basalt' : 'ink') : f % 2 ? 'granite_light' : 'granite');
	const parts = [];
	for (const [x, z, h, rr] of [[-26, -14, 160, 20], [2, -4, 182, 24], [28, -16, 150, 19]]) { parts.push(peak(4700 + h, rr, h, 5, [r.range(-4, 4), r.range(-4, 4)], paine, x, z)); }
	parts.push(rockMass([[92, -4], [70, 18], [42, 30], [0.01, 32]], { seed: 4702, seg: 18, amp: 4, colorOf: (t, f) => (f % 3 ? 'rock' : 'granite') }));
	const lake = new THREE.CircleGeometry(24, 18); lake.rotateX(-Math.PI / 2); lake.translate(30, 2, 56);
	parts.push(anim(part(lake, 'cetina'), 'water', 1));
	for (let k = 0; k < 6; k++) { const a = -1 + k * 0.5, x = -40 + Math.cos(a) * 30, z = 50 + Math.sin(a) * 20; parts.push(ribCage(x, z, 2, 18, 10, { ry: a, rad: 1.4, col: 'bone_warm', spine: false, y: 0 })); }
	parts.push(...scatter(18, 4703, (x, z, i) => part(place(ico(2.2, 1), { x, y: 1.6, z }), i % 3 ? 'bone_warm' : 'bone_shade'), { ri: 92, avoid: (x, z) => z < 20 }));
	parts.push(marker('fire', -40, 6, 50), marker('fire', -10, 4, 70), marker('fire', -60, 4, 30));
	return merge(parts);
}
function boneFieldSide() {
	const paine = (t, f) => (t > 0.7 ? 'basalt' : f % 2 ? 'granite_light' : 'granite');
	const parts = [peak(4710, 28, 120, 4, [6, 2], paine, -20, 0), peak(4711, 24, 100, 4, [-4, 4], paine, 24, 12), rockMass([[90, -4], [62, 14], [0.01, 22]], { seed: 4712, seg: 16, amp: 3, colorOf: (t, f) => (f % 3 ? 'rock' : 'granite') })];
	parts.push(...scatter(14, 4713, (x, z, i) => part(place(ico(2, 1), { x, y: 1.6, z }), i % 3 ? 'bone_warm' : 'bone_shade'), { ri: 90 }));
	return merge(parts);
}
const BONE_FIELD_FX = () => [
	{ type: 'particles', kind: 'embers', pos: [-40, 0, 50], count: 70, radius: 30, height: 40, color: '#c890ff', color2: '#5a2a9a', size: 4, speed: 0.8 },
	{ type: 'light', pos: [-40, 20, 50], color: '#9a5aff', intensity: 2.6, radius: 240, pulse: 1.4 },
	{ type: 'mist', pos: [0, 8, 30], inner: 30, outer: 120, color: '#c8c0e0', opacity: 0.3 },
];

// ================================================================ 金骸城：帕依提提（失落的黄金城）× 伊格罗纳克（掌心长着嘴的神）
// 主格：爬满藤的金色阶梯金字塔（高 100），顶上神庙举着一双巨大的石手，掌心各一张发红光的嘴；侧格：塌了一半的金色石屋、板根大树
function goldHuskMain() {
	const r = rng(4801);
	const parts = [];
	for (let k = 0; k < 6; k++) { const w = 140 - k * 20, h = 13; parts.push(cbox(w, h, w, k % 2 ? 'gold_dark' : 'gold', { y: k * h - 2, b: 1 })); }
	parts.push(part(beam([0, 0, 74], [0, 76, 16], 20, 3), 'gold_dark'));
	parts.push(cbox(30, 18, 30, 'gold', { y: 76, b: 1 }), cbox(12, 12, 1, 'ink', { y: 76, z: 15.4, b: 0.2 }));
	for (const s of [-1, 1]) {
		const arm = [[s * 10, 92, 0], [s * 18, 110, 4], [s * 22, 128, 6]];
		parts.push(part(taperGeo(arm, 5, 4, 10, 8), 'gold_dark'));
		parts.push(part(wobble(place(new THREE.BoxGeometry(14, 16, 5), { x: s * 22, y: 136, z: 6, rz: s * -0.2 }), 0.6, 0.2, 4802 + s, 0.2), 'gold'));
		for (let f = 0; f < 4; f++) { parts.push(part(place(new THREE.CylinderGeometry(1.4, 1.6, 9, 6), { x: s * 22 + (f - 1.5) * 3.4, y: 148, z: 6 }), 'gold')); }
		parts.push(part(place(new THREE.SphereGeometry(3, 10, 6), { x: s * 22, y: 136, z: 8.8, sy: 0.5, sz: 0.4 }), 'glow_red'), part(place(new THREE.BoxGeometry(5, 0.6, 0.6), { x: s * 22, y: 136, z: 9.4 }), 'bone_warm'));
	}
	for (let k = 0; k < 16; k++) { const lvl = Math.floor(r() * 5), w = (140 - lvl * 20) / 2, a = r() < 0.5, side = r() < 0.5 ? 1 : -1; const x = a ? side * w : r.range(-w, w), z = a ? r.range(-w, w) : side * w; parts.push(anim(part(beam([x, 13 * (lvl + 1) - 2, z], [x * 1.03, 13 * lvl - 4, z * 1.03], 1.4, 1.4), 'vine'), 'foliage', 0.3), anim(part(wobble(place(ico(6, 1), { x: x * 0.92, y: 13 * (lvl + 1), z: z * 0.92, sy: 0.45 }), 1, 0.2, k, 0.2), k % 2 ? 'jungle' : 'karst_green'), 'foliage', 0.3)); }
	return merge(parts);
}
function goldHuskSide() {
	const r = rng(4810);
	const parts = [];
	for (const [x, z, w, h] of [[-30, -20, 30, 22], [30, 10, 26, 16], [-10, 40, 22, 12]]) { parts.push(cbox(w, h, w * 0.8, 'gold_dark', { x, z, b: 0.8 }), cbox(w * 0.6, h * 0.5, w * 0.5, 'gold', { x, y: h, z, b: 0.6, rz: 0.2 })); }
	parts.push(forestRing(22, 50, 98, 4811, { cols: ['jungle', 'jungle_dark', 'karst_green'], scale: 1.3 }));
	return merge(parts);
}
const GOLD_FX = () => [
	{ type: 'light', pos: [0, 140, 14], color: '#ff4a3a', intensity: 3, radius: 300, pulse: 1 },
	{ type: 'light', pos: [0, 60, 80], color: '#ffcc55', intensity: 1.6, radius: 220 },
	{ type: 'particles', kind: 'fireflies', pos: [0, 0, 0], count: 60, radius: 100, height: 60, color: '#ffd76a', size: 4 },
];

export const NW_AFTERGLOW = [
	W('Prim_NW_LoneEye_Main', loneEye, LONE_EYE_FX, { whisper: '「别看它的眼睛。」' }),
	W('Prim_NW_SpineMesa_Main', spineMesaMain, SPINE_FX, { whisper: '「另一个，一直没回来。」' }),
	W('Prim_NW_SpineMesa_Side', spineMesaSide),
	W('Prim_NW_CrownVale_Main', crownValeMain, CROWN_FX, { whisper: '「它还在等它的兄弟。」' }),
	W('Prim_NW_CrownVale_Side', crownValeSide),
	W('Prim_NW_ThroatFjord_Main', throatMain, THROAT_FX, { whisper: '「那东西，不该存在。」' }),
	W('Prim_NW_ThroatFjord_Side', throatSide),
	W('Prim_NW_FingerArch_Main', fingerArch, ARCH_FX, { whisper: '「桥还没织完。」' }),
	W('Prim_NW_RibTower_Main', ribTower, RIB_FX, { whisper: '「黑石下面，还有人在跪。」' }),
	W('Prim_NW_BoneField_Main', boneFieldMain, BONE_FIELD_FX, { whisper: '「死者都归它。」' }),
	W('Prim_NW_BoneField_Side', boneFieldSide),
	W('Prim_NW_GoldHusk_Main', goldHuskMain, GOLD_FX, { whisper: '「把手伸过去。它会说话。」' }),
	W('Prim_NW_GoldHusk_Side', goldHuskSide),
];

export const NW_AFTERGLOW_SCENES = [
	wonderScene('NW.LoneEye', '独眼岩', '余辉 · 加塔诺托亚陨落之地', '原型：乌卢鲁。看加塔诺托亚一眼就会石化；它死了，眼还半睁着，岩脚一圈都是来看它的人。', 1, 'Prim_NW_LoneEye', 'sand', { ring: ['sand', 'plains', 'sand'], height: 80 }),
	wonderScene('NW.SpineMesa', '脊台', '余辉 · 罗伊格尔陨落之地', '原型：罗赖马山。无形的双生之一死在台顶，脊骨化成了一整条岩脊；瀑布落进终年不散的雾。', 4, 'Prim_NW_SpineMesa', 'jungle', { ring: ['jungle', 'forest', 'jungle'], height: 140 }),
	wonderScene('NW.CrownVale', '冠谷', '余辉 · 札尔陨落之地', '原型：约塞米蒂。双生里留下的那一个，死在半穹顶里；陡壁上那道缝，是它最后睁开的眼。', 2, 'Prim_NW_CrownVale', 'forest', { ring: ['forest', 'grass', 'forest'], height: 140 }),
	wonderScene('NW.ThroatFjord', '喉湾', '余辉 · 尼约格塔陨落之地', '原型：米尔福德峡湾。黑暗里那个「不该存在之物」死在峰脚的洞里，黑色的黏液到今天还在往海里淌。', 3, 'Prim_NW_ThroatFjord', ['forest', 'grass', 'forest'], { ring: ['sea', 'forest', 'sea'], height: 160, rot: [0, 0, 0] }),
	wonderScene('NW.FingerArch', '指拱', '余辉 · 阿特拉克·纳克亚陨落之地', '原型：精致拱门。在深渊上永远织桥的蜘蛛，死前最后一张网还挂在拱下。', 1, 'Prim_NW_FingerArch', 'sand', { ring: ['sand', 'rock', 'plains'], height: 110 }),
	wonderScene('NW.RibTower', '肋塔', '余辉 · 戈尔-戈罗斯陨落之地', '原型：魔鬼塔。黑石之神的石碑立在塔顶，碎石悬着不落。', 1, 'Prim_NW_RibTower', 'plains', { ring: ['plains', 'grass', 'forest'], height: 200 }),
	wonderScene('NW.BoneField', '骨田', '余辉 · 莫尔迪基安陨落之地', '原型：百内国家公园。尸骸之神死在三塔下，骨田上的冥火一直没熄。', 2, 'Prim_NW_BoneField', 'tundra', { ring: ['tundra', 'grass', 'snow'], height: 180 }),
	wonderScene('NW.GoldHusk', '金骸城', '余辉 · 伊格罗纳克陨落之地', '原型：帕依提提（失落的黄金城）。掌心长着嘴的神死在金字塔顶，一双石手还举着。', 3, 'Prim_NW_GoldHusk', 'jungle', { ring: ['jungle', 'forest'], height: 150 }),
];
