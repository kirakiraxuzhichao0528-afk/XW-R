// 天然神迹 · 庇护类（续）：静海、藏舟湾、白阶泉、回春泉、蛰盆（地图美术重做 R-2；做法见 nw_sanctuary.mjs 开头）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker, lathe, ico, v3, taperGeo, tentacle, eye, inHex, forestRing, rockMass, scatter, tuft, reedClump, deadTree, petrified } from './nw_common.mjs';
import { glyphSlab, crystals, floaters } from './relics.mjs';
import { wonderScene } from './nw_bounty.mjs';

const W = (name, build, fx = null, extra = {}) => ({ name, build, fx, react: 'wonder', ...extra });
const lakeDisc = (rad, y, colOf) => { const g = new THREE.CircleGeometry(rad, 48); g.rotateX(-Math.PI / 2); g.translate(0, y, 0); return anim(part(g, colOf), 'water', 1); };

// ================================================================ 静海：死海 × 姆诺姆夸（月下黑湖之主）
// 主格：淡青色的盐湖，湖心一片墨黑的水（会起涟漪），岸边一圈盐壳；一根根白盐柱都是跪着的人形，朝着湖心
function stillSeaMain() {
	const r = rng(6101);
	const parts = [lakeDisc(98, 0.4, (c) => (Math.hypot(c.x, c.z) < 36 ? 'ink' : Math.hypot(c.x, c.z) < 60 ? 'deadsea_deep' : 'deadsea'))];
	for (let k = 0; k < 14; k++) { const a = (k / 14) * Math.PI * 2, d = r.range(82, 94); parts.push(part(wobble(place(new THREE.CylinderGeometry(r.range(8, 13), r.range(10, 15), 1.4, 8), { x: Math.cos(a) * d, y: 1, z: Math.sin(a) * d }), 0.5, 0.2, k, 0.2), 'salt')); }
	for (let k = 0; k < 9; k++) {
		const a = (k / 9) * Math.PI * 2 + 0.2, d = r.range(46, 70), x = Math.cos(a) * d, z = Math.sin(a) * d, h = r.range(30, 46);
		const pillar = wobble(lathe([[h * 0.3, 0], [h * 0.22, h * 0.3], [h * 0.16, h * 0.6], [h * 0.2, h * 0.68], [h * 0.12, h * 0.78], [0.01, h * 0.8]], 9), 0.8, 0.2, k, 0.3);
		pillar.translate(x, 0, z);
		parts.push(part(pillar, (c, f) => (f % 3 ? 'salt' : 'salt_shade')), part(place(ico(h * 0.1, 1), { x: x - Math.cos(a) * 2, y: h * 0.86, z: z - Math.sin(a) * 2 }), 'salt'));
	}
	parts.push(marker('bubbles', 0, 0.5, 0));
	return merge(parts);
}
function stillSeaSide() {
	const r = rng(6110);
	const parts = [lakeDisc(98, 0.4, (c) => (Math.hypot(c.x - 20, c.z) < 40 ? 'deadsea_deep' : 'deadsea'))];
	for (let k = 0; k < 16; k++) { const a = r() * Math.PI * 2, d = r.range(60, 94); parts.push(part(wobble(place(new THREE.CylinderGeometry(r.range(6, 12), r.range(8, 14), 1.4, 8), { x: Math.cos(a) * d, y: 1, z: Math.sin(a) * d }), 0.5, 0.2, k, 0.2), 'salt')); }
	return merge(parts);
}
const STILL_FX = () => [
	{ type: 'surface', shader: 'water', pos: [0, 0.8, 0], radius: 36, deep: '#05030a', shallow: '#2a1a40' },
	{ type: 'light', pos: [0, 30, 0], color: '#9a6aff', intensity: 2.4, radius: 260, pulse: 0.5 },
	{ type: 'mist', pos: [0, 3, 0], inner: 30, outer: 120, color: '#e8f4f0', opacity: 0.4 },
];

// ================================================================ 藏舟湾：下龙湾 × 伊德海拉（克苏鲁的伴侣，加塔诺托亚、伊索格塔、佐斯·奥莫格的母亲）
// 主格：水上一簇高矮不一的石灰岩柱（高 70 ~ 150，顶上长树），最高那根被一条巨大的触须缠着往上爬，柱脚一个岩洞透青光，一条沉了一半的船；侧格：岩柱
function karstCluster(seed, count, hmin, hmax, rmax = 70) {
	const r = rng(seed);
	const placed = [];
	while (placed.length < count) {
		const a = r() * Math.PI * 2, d = r.range(0, rmax), x = Math.cos(a) * d, z = Math.sin(a) * d;
		if (placed.some(([px, pz]) => (x - px) ** 2 + (z - pz) ** 2 < 36 * 36)) { continue; }
		placed.push([x, z]);
	}
	const parts = [];
	placed.forEach(([x, z], k) => {
		const h = k === 0 ? hmax : r.range(hmin, hmax * 0.8), r0 = r.range(16, 24);
		const g = wobble(lathe([[r0, -12], [r0 * 0.95, h * 0.2], [r0 * 0.86, h * 0.45], [r0 * 0.8, h * 0.72], [r0 * 0.7, h], [0.01, h + 2]], 10), r0 * 0.12, 0.06, seed + k, 0.15);
		g.translate(x, 0, z);
		parts.push(part(g, (c, f) => (Math.floor(c.y / 12) % 2 ? 'karst_dark' : f % 5 ? 'karst' : 'moss')));
		for (let j = 0; j < 3; j++) { parts.push(anim(part(wobble(place(ico(r0 * r.range(0.5, 0.8), 1), { x: x + r.range(-6, 6), y: h + 2, z: z + r.range(-6, 6), sy: 0.5 }), 2, 0.15, seed + k * 3 + j, 0.2), j % 2 ? 'karst_green' : 'jungle'), 'foliage', 0.3)); }
	});
	return { parts, placed };
}
function hiddenBayMain() {
	const { parts, placed } = karstCluster(6201, 5, 70, 150);
	const [tx, tz] = placed[0];
	const coil = [];
	for (let t = 0; t <= 40; t++) { const a = t * 0.42, y = -2 + t * 3.2; coil.push([tx + Math.cos(a) * 21, y, tz + Math.sin(a) * 21]); }
	parts.push(anim(part(taperGeo(coil, 6, 1.4, 120, 8), (c, f) => (f % 8 < 2 ? 'teal' : 'teal_dark')), 'tentacle', (x, y) => THREE.MathUtils.clamp(y / 130, 0, 1) * 0.6));
	for (let t = 2; t < 38; t += 3) { const a = t * 0.42; parts.push(part(place(ico(1.6, 0), { x: tx + Math.cos(a) * 26, y: -2 + t * 3.2, z: tz + Math.sin(a) * 26 }), 'glow_teal')); }
	const [cx, cz] = placed[1];
	parts.push(part(place(new THREE.CircleGeometry(10, 12, 0, Math.PI), { x: cx, y: 1, z: cz + 19 }), 'glow_teal'));
	const hull = part(lathe([[0.01, -8], [7, -6], [9, 0], [9.6, 3], [0.01, 3]], 10), (c) => (c.y > 2 ? 'wood' : 'wood_dark'));
	hull.scale(1, 1, 3.4); hull.rotateZ(0.4); hull.translate(46, 0, -40);
	parts.push(hull, part(beam([46, 0, -40], [56, 30, -38], 1.2, 1.2), 'wood_dark'));
	parts.push(marker('bubbles', tx, 0, tz));
	return merge(parts);
}
const BAY_FX = () => [
	{ type: 'light', pos: [0, 20, 30], color: '#4fd8bd', intensity: 3, radius: 300, pulse: 0.8 },
	{ type: 'mist', pos: [0, 6, 0], inner: 20, outer: 130, color: '#d8ece8', opacity: 0.45 },
	{ type: 'particles', kind: 'fireflies', pos: [0, 0, 0], count: 40, radius: 90, height: 60, color: '#9ff5e0', size: 4 },
];

// ================================================================ 白阶泉：棉花堡 × 伊波·兹特尔（耐心的那一位：身上淌着黑色的乳汁，夜魇在它身下吮吸）
// 主格：六层白色钙华梯台一层层往上（每层台面一池青绿的水），顶上坐着一尊披斗篷的钙华巨像（高 70），兜帽下一片细小的发光眼，黑色的乳痕顺着梯台往下淌；侧格：梯台
function terraces(seed, n, top) {
	const parts = [];
	for (let k = 0; k < n; k++) {
		const rx = 92 - 12 * k, rz = 78 - 10 * k, y0 = k * top;
		const prof = [[0.001, -2], [1, -2], [1.01, top - 2], [0.98, top], [0.82, top], [0.8, top - 1.6], [0.001, top - 1.6]];
		const g = lathe(prof, 22);
		g.scale(rx, 1, rz); wobble(g, 2, 0.06, seed + k, 0); g.translate(-k * 8, y0, 0);
		parts.push(part(g, (c, f) => (Math.hypot((c.x + k * 8) / rx, c.z / rz) < 0.8 && c.y < y0 + top - 1 ? 'pool' : f % 4 ? 'travertine' : 'chalk_shade')));
		const pool = new THREE.CircleGeometry(1, 22); pool.rotateX(-Math.PI / 2); pool.scale(rx * 0.8, 1, rz * 0.8); pool.translate(-k * 8, y0 + top - 1.2, 0);
		parts.push(anim(part(pool, k % 2 ? 'pool' : 'cetina'), 'water', 1));
	}
	return parts;
}
function whiteTerraceMain() {
	const parts = terraces(6301, 6, 11);
	const fig = [];
	fig.push(part(lathe([[22, 0], [20, 14], [15, 34], [10, 50], [12, 56], [0.01, 58]], 14), (c, f) => (f % 3 ? 'travertine' : 'chalk_shade')));
	fig.push(part(wobble(place(new THREE.SphereGeometry(12, 12, 10, 0, Math.PI * 2, 0, Math.PI * 0.62), { y: 56, sy: 1.3 }), 0.6, 0.2, 6302, 0.3), 'chalk_shade'));
	fig.push(part(place(new THREE.SphereGeometry(8, 10, 8), { y: 58, z: 5, sz: 0.4 }), 'ink'));
	const r = rng(6303);
	for (let k = 0; k < 12; k++) { fig.push(part(place(ico(0.8, 0), { x: r.range(-5, 5), y: 54 + r.range(-3, 6), z: 8.6 }), 'glow_violet')); }
	for (const s of [-1, 1]) { fig.push(part(taperGeo([[s * 14, 40, 4], [s * 20, 24, 12], [s * 18, 8, 18]], 4, 3, 8, 6), 'travertine')); }
	const statue = merge(fig);
	statue.translate(-40, 66, 0);
	parts.push(statue);
	for (let k = 0; k < 7; k++) { const z = -30 + k * 10; parts.push(anim(part(beam([-40 + (k % 2) * 4, 70, z * 0.5], [-10 + k * 6, 2, z], 1.4, 0.4), 'ink'), 'ichor', 0.5)); }
	return merge(parts);
}
const WHITE_FX = () => [
	{ type: 'light', pos: [-30, 130, 10], color: '#b078ff', intensity: 2.6, radius: 280, pulse: 0.6 },
	{ type: 'particles', kind: 'steam', pos: [0, 10, 0], count: 50, radius: 70, height: 60, color: '#ffffff', color2: '#c8d8dc', size: 9, speed: 0.35 },
];

// ================================================================ 回春泉：青春之泉 × 沃尔图姆（沉睡的植物之神，让死者再长出来）
// 一圈石头围成的泉池（水微微发光），池中央开着一朵巨大的祭红花苞（高 70，花瓣半张，花心一团金光），粗藤从池里爬到岸上，两棵开满花的树
function springMain() {
	const r = rng(6401);
	const parts = [part(wobble(lathe([[52, -2], [50, 5], [44, 6], [44, 3.5], [0.01, 3.5]], 24), 1, 0.1, 6401, 0), 'stone')];
	parts.push(anim(part(place(new THREE.CircleGeometry(44, 32), { y: 4, rx: -Math.PI / 2 }), 'spring'), 'water', 1));
	for (let k = 0; k < 16; k++) { const a = (k / 16) * Math.PI * 2; parts.push(part(wobble(place(ico(r.range(4.5, 7), 1), { x: Math.cos(a) * 49, y: 4, z: Math.sin(a) * 49, sy: 0.7 }), 0.6, 0.3, k, 0.3), k % 3 ? 'stone' : 'moss')); }
	parts.push(part(taperGeo([[0, 0, 0], [2, 20, 1], [0, 40, 0]], 5, 3, 10, 8), 'jungle'));
	for (let k = 0; k < 7; k++) {
		const a = (k / 7) * Math.PI * 2;
		const g = new THREE.SphereGeometry(16, 10, 8, a - 0.42, 0.84, 0, Math.PI * 0.55);
		g.scale(1, 1.8, 1); g.translate(0, 36, 0);
		const p = g.attributes.position;
		for (let i = 0; i < p.count; i++) { const t = (p.getY(i) - 36) / 30; p.setX(i, p.getX(i) * (1 + t * 0.6)); p.setZ(i, p.getZ(i) * (1 + t * 0.6)); }
		parts.push(anim(part(g, (c, f) => (c.y > 58 ? 'flesh' : f % 3 ? 'cult_red' : 'cult_red_dark')), 'foliage', 0.3));
	}
	parts.push(part(wobble(place(ico(9, 2), { y: 48 }), 0.6, 0.3, 6402, 0.3), 'glow_gold'));
	for (let k = 0; k < 9; k++) { parts.push(part(beam([0, 46, 0], [Math.cos(k * 0.7) * 6, 58 + (k % 3) * 2, Math.sin(k * 0.7) * 6], 0.6, 0.6), 'gold'), part(place(ico(1, 0), { x: Math.cos(k * 0.7) * 6, y: 59 + (k % 3) * 2, z: Math.sin(k * 0.7) * 6 }), 'glow_gold')); }
	for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2 + 0.3; parts.push(anim(part(taperGeo([[Math.cos(a) * 6, 4, Math.sin(a) * 6], [Math.cos(a) * 30, 8, Math.sin(a) * 30], [Math.cos(a) * 52, 6, Math.sin(a) * 52], [Math.cos(a) * 72, 1, Math.sin(a) * 70]], 3, 1, 16, 6), 'vine'), 'tentacle', 0.25)); }
	for (const [x, z] of [[-66, -40], [64, 46]]) {
		parts.push(part(taperGeo([[x, 0, z], [x + 2, 20, z], [x, 34, z]], 3, 2, 8, 6), 'wood_dark'));
		for (let k = 0; k < 6; k++) { const a = r() * Math.PI * 2, d = r.range(0, 9); parts.push(anim(part(wobble(place(ico(r.range(8, 12), 1), { x: x + Math.cos(a) * d, y: r.range(34, 46), z: z + Math.sin(a) * d, sy: 0.8 }), 1, 0.2, k + x, 0.3), (c, f) => (f % 4 === 0 ? 'flower_white' : 'lily_pink')), 'foliage', 0.6)); }
	}
	parts.push(...scatter(18, 6403, (x, z, i) => tuft(x, z, 6, ['grass', 'grass_light', 'clover'], i), { ri: 96, avoid: (x, z) => Math.hypot(x, z) < 56 }));
	return merge(parts);
}
const SPRING_FX = () => [
	{ type: 'light', pos: [0, 56, 0], color: '#ffcc55', intensity: 3.2, radius: 300, pulse: 1.1 },
	{ type: 'particles', kind: 'spores', pos: [0, 40, 0], count: 90, radius: 60, height: 120, color: '#ffe08a', color2: '#ff8ab8', size: 4, speed: 0.6 },
	{ type: 'particles', kind: 'leaves', pos: [0, 0, 0], count: 40, radius: 90, height: 60, color: '#ffc0d8', color2: '#ff8ab8', size: 3.6 },
];

// ================================================================ 蛰盆：乌布苏盆地 + 下龙湾 × 兰-提格斯（沉眠的那一位，要喂血才会醒）
// 主格：一具蜷着的巨大躯体（圆鼓的身子、六条折起的腿、一根长吻，高 70）伏在盆地里，身上长满苔，甲壳裂缝透着暗红；侧格：低矮的喀斯特小丘、浅水洼
function dormantMain() {
	const r = rng(6501);
	const parts = [];
	parts.push(part(wobble(place(new THREE.SphereGeometry(42, 20, 14), { y: 26, sx: 1.2, sy: 0.8 }), 3, 0.06, 6502, 0.3), (c, f) => (c.y > 50 ? (f % 3 ? 'moss' : 'moss_dark') : f % 4 ? 'ink_light' : 'granite_dark')));
	for (let k = 0; k < 6; k++) {
		const s = k < 3 ? -1 : 1, i = k % 3, z = -24 + i * 24;
		parts.push(part(taperGeo([[s * 40, 20, z], [s * 62, 44, z + 4], [s * 74, 18, z + 8], [s * 70, 0, z + 12]], 6, 3, 14, 7), (c, f) => (f % 3 ? 'ink_light' : 'moss_dark')));
	}
	parts.push(part(taperGeo([[0, 30, 46], [0, 22, 66], [4, 6, 80], [10, 1, 90]], 6, 1.4, 16, 8), 'ink_light'));
	for (let k = 0; k < 8; k++) { const a = r() * Math.PI, b = r() * 2 - 1; parts.push(anim(part(beam([Math.cos(a) * 30, 26 + b * 16, Math.sin(a) * 30 + 6], [Math.cos(a) * 44, 30 + b * 20, Math.sin(a) * 40 + 4], 1.2, 0.4), 'glow_red'), 'glow', 0.6)); }
	for (const s of [-1, 1]) { parts.push(eye(s * 14, 36, 44, 4, 'glow_red', { ry: s * 0.4, lid: 'ink', white: 'ink_light' })); }
	parts.push(...scatter(10, 6503, (x, z, i) => tuft(x, z, 6, ['grass', 'moss'], i), { ri: 96, avoid: (x, z) => Math.hypot(x / 1.3, z) < 60 }));
	return merge(parts);
}
function dormantSide() {
	const r = rng(6510);
	const parts = [];
	parts.push(...scatter(4, 6511, (x, z, i) => { const p = new THREE.CircleGeometry(r.range(12, 18), 10); p.rotateX(-Math.PI / 2); p.translate(x, 0.6, z); return anim(part(p, 'pond'), 'water', 1); }, { minD: 40 }));
	parts.push(...scatter(6, 6512, (x, z, i) => { const h = r.range(20, 40), r0 = r.range(12, 18); return [rockMass([[r0, -3], [r0 * 0.9, h * 0.4], [r0 * 0.7, h * 0.85], [0.01, h]], { seed: 6513 + i, seg: 10, amp: 1.6, x, z, colorOf: (t, f) => (Math.floor(t * 5) % 2 ? 'karst_dark' : 'karst') }), anim(part(wobble(place(ico(r0 * 0.75, 1), { x, y: h, z, sy: 0.4 }), 1, 0.2, i, 0.2), 'karst_green'), 'foliage', 0.3)]; }, { minD: 34 }));
	parts.push(...scatter(14, 6514, (x, z, i) => tuft(x, z, 6, ['grass', 'grass_dark'], i), { ri: 96 }));
	return merge(parts);
}
const DORMANT_FX = () => [
	{ type: 'light', pos: [0, 50, 30], color: '#ff3a3a', intensity: 2.2, radius: 260, pulse: 0.35 },
	{ type: 'mist', pos: [0, 6, 0], inner: 50, outer: 130, color: '#d0d8c8', opacity: 0.4 },
	{ type: 'particles', kind: 'motes', pos: [0, 10, 0], count: 40, radius: 80, height: 50, color: '#ff8a8a', size: 2.5 },
];

export const NW_SANCTUARY2 = [
	W('Prim_NW_StillSea_Main', stillSeaMain, STILL_FX, { whisper: '「月亮下面，黑湖还在等。」' }),
	W('Prim_NW_StillSea_Side', stillSeaSide),
	W('Prim_NW_HiddenBay_Main', hiddenBayMain, BAY_FX, { whisper: '「母亲把孩子藏在柱子里。」' }),
	W('Prim_NW_HiddenBay_Side', () => merge(karstCluster(6210, 4, 50, 110).parts)),
	W('Prim_NW_WhiteTerrace_Main', whiteTerraceMain, WHITE_FX, { whisper: '「它很耐心。它等得起。」' }),
	W('Prim_NW_WhiteTerrace_Side', () => merge(terraces(6310, 4, 10))),
	W('Prim_NW_SpringOfReturn_Main', springMain, SPRING_FX, { whisper: '「死去的，会再长出来。」' }),
	W('Prim_NW_DormantBasin_Main', dormantMain, DORMANT_FX, { whisper: '「别喂它血。」' }),
	W('Prim_NW_DormantBasin_Side', dormantSide),
];

export const NW_SANCTUARY2_SCENES = [
	wonderScene('NW.StillSea', '静海', '庇护 · 姆诺姆夸陨落之地', '原型：死海。月下黑湖之主死在湖心，那一片水黑得照不出东西；岸边的盐柱都是跪着的人。', 2, 'Prim_NW_StillSea', 'lake', { ring: ['sand', 'lake', 'sand'], height: 60 }),
	wonderScene('NW.HiddenBay', '藏舟湾', '庇护 · 伊德海拉陨落之地', '原型：下龙湾。克苏鲁的伴侣、三位旧日的母亲死在这片海湾；最高那根石柱上还缠着她的触须。', 2, 'Prim_NW_HiddenBay', 'sea', { ring: ['sea', 'sea', 'forest'], height: 150 }),
	wonderScene('NW.WhiteTerrace', '白阶泉', '庇护 · 伊波·兹特尔陨落之地', '原型：棉花堡。耐心的那一位坐在梯台顶上化成了钙华，黑色的乳痕还顺着台阶往下淌。', 2, 'Prim_NW_WhiteTerrace', 'plains', { ring: ['plains', 'grass'], height: 140 }),
	wonderScene('NW.SpringOfReturn', '回春泉', '庇护 · 沃尔图姆陨落之地', '原型：青春之泉。沉睡的植物之神让死者再长出来；它死在泉心，开成了一朵不谢的花。', 1, 'Prim_NW_SpringOfReturn', 'grass', { ring: ['grass', 'forest', 'grass'], height: 80 }),
	wonderScene('NW.DormantBasin', '蛰盆', '庇护 · 兰-提格斯陨落之地', '原型：乌布苏盆地 + 下龙湾。沉眠的那一位要喂血才会醒；它蜷在盆地里，甲壳缝里一直透着暗红。', 4, 'Prim_NW_DormantBasin', 'grass', { ring: ['grass', 'tundra', 'grass'], height: 80 }),
];
