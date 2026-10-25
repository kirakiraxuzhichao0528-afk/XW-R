// 天然神迹 · 丰饶类（地图美术重做 R-2；做法见 nw_sanctuary.mjs 开头）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker, lathe, ico, v3, taperGeo, tentacle, eye, inHex, forestRing, rockMass, scatter, tuft, reedClump, deadTree, coral, segmentedBody, petrified, capPiece, skirtPiece } from './nw_common.mjs';
import { glyphSlab, ribCage, crystals, floaters } from './relics.mjs';
import { cbox } from './detail.mjs';

const W = (name, build, fx = null, extra = {}) => ({ name, build, fx, react: 'wonder', ...extra });

// ================================================================ 白骸礁：大堡礁 × 母神海德拉（达贡的伴侣，死在海里，白骨成了礁）
// 主格：一副巨大的胸廓从海面拱起（肋骨高过 80），骨上长满珊瑚；半沉的头骨，头发是一束束触须，独眼泛青光；浅礁一圈。侧格：珊瑚台地、零星肋骨、气泡
function boneReefMain() {
	const r = rng(3301);
	const parts = [];
	const shelf = new THREE.CircleGeometry(96, 40); shelf.rotateX(-Math.PI / 2); shelf.translate(0, 0.4, 0);
	parts.push(anim(part(shelf, (c) => (Math.hypot(c.x, c.z) > 70 ? 'cetina' : 'teal')), 'water', 1));
	// 巨大的胸廓：脊柱沿 X 拱在 100 高处，七对肋骨从水里弯上来接到脊上
	const spineAt = (x) => [x, 96 - (x / 70) ** 2 * 24, 0];
	for (let i = 0; i < 12; i++) { const x = -66 + i * 12; const [sx, sy] = spineAt(x); parts.push(part(wobble(place(ico(6 - Math.abs(i - 5.5) * 0.25, 1), { x: sx, y: sy, sy: 0.8 }), 0.5, 0.3, i, 0.3), (c, f) => (f % 3 ? 'bone_warm' : 'bone_shade')), part(place(new THREE.BoxGeometry(3, 10, 3), { x: sx, y: sy + 7 }), 'bone_shade')); }
	for (let i = 0; i < 7; i++) {
		const x = -54 + i * 18, [sx, sy] = spineAt(x);
		for (const s of [-1, 1]) {
			const pts = [[x + 4, -8, s * 70], [x + 2, 30, s * 74], [x, 70, s * 56], [sx, sy - 4, s * 12], [sx, sy, 0]];
			parts.push(part(taperGeo(pts, 3.6, 2.2, 22, 7), (c, f) => (f % 9 === 0 ? 'bone_shade' : 'bone_warm')));
			for (let k = 0; k < 3; k++) { parts.push(coral(x + r.range(-6, 6), s * r.range(60, 76), r.range(8, 14), ['branch', 'table', 'brain'][(i + k) % 3], 3310 + i * 3 + k)); }
		}
	}
	// 头骨：伏在脊柱一端（+X）半沉，独眼泛青光，一束束触须头发漂在水上
	const skull = merge([part(wobble(place(new THREE.SphereGeometry(28, 16, 12), { sy: 0.82 }), 1.6, 0.06, 3302, 0.3), (c, f) => (f % 6 ? 'bone_warm' : 'bone_shade')), part(place(new THREE.BoxGeometry(30, 10, 22), { y: -18, z: 12 }), 'bone_shade')]);
	skull.rotateY(-0.6); skull.translate(84, 22, 20);
	parts.push(skull, eye(96, 30, 40, 9, 'glow_teal', { ry: 0.7, lid: 'bone_shade', white: 'ink' }));
	for (let k = 0; k < 9; k++) { const a = -2 + k * 0.45; const pts = [[84 + Math.cos(a) * 20, 34, 20 + Math.sin(a) * 20], [84 + Math.cos(a) * 40, 14, 18 + Math.sin(a) * 38], [84 + Math.cos(a) * 54, 2, 14 + Math.sin(a) * 52]]; for (const g of tentacle(pts, 3, 0.6, 'teal_dark', 'flesh', 'glow_teal')) { parts.push(anim(g, 'tentacle', (x, y) => THREE.MathUtils.clamp(1 - y / 30, 0, 1))); } }
	for (let k = 0; k < 10; k++) { const a = r() * Math.PI * 2, d = r.range(10, 50); parts.push(coral(Math.cos(a) * d, Math.sin(a) * d, r.range(10, 18), ['branch', 'table', 'brain'][k % 3], 3360 + k)); }
	parts.push(marker('bubbles', 0, 0, 0), marker('bubbles', 60, 0, -30));
	return merge(parts);
}
function boneReefSide() {
	const r = rng(3320);
	const parts = [];
	const shelf = new THREE.CircleGeometry(90, 32); shelf.rotateX(-Math.PI / 2); shelf.translate(0, 0.4, 0);
	parts.push(anim(part(shelf, (c) => (Math.hypot(c.x, c.z) > 60 ? 'cetina' : 'teal')), 'water', 1));
	for (let k = 0; k < 14; k++) { const a = r() * Math.PI * 2, d = r.range(10, 76); parts.push(coral(Math.cos(a) * d, Math.sin(a) * d, r.range(9, 16), ['branch', 'table', 'brain'][k % 3], 3330 + k)); }
	parts.push(ribCage(10, 10, 2, 60, 40, { ry: 1.8, rad: 3, col: 'bone_warm', spine: false, y: -4 }));
	parts.push(marker('bubbles', -20, 0, 20));
	return merge(parts);
}
const BONE_REEF_FX = () => [
	{ type: 'light', pos: [46, 30, 50], color: '#4fd8bd', intensity: 2.6, radius: 320, pulse: 1.1 },
	{ type: 'particles', kind: 'motes', pos: [0, 2, 0], count: 60, radius: 90, height: 30, color: '#ff9ec4', size: 3 },
	{ type: 'particles', kind: 'bubbles', pos: [10, -2, 0], count: 40, radius: 60, height: 18, color: '#d8fff6', size: 3 },
];

// ================================================================ 腐沃泽：潘塔纳尔湿地 + 火山口湖 × 阿布霍斯（不洁之源：灰池里不停分裂出怪物的原生质）
// 主格：苔藓火山口，口里一池原生质（着色器：灰紫肉质、鼓动的发光脓点），池边一个个正在分裂的肉泡（会鼓动）、长着眼的小崽子、枯树、芦苇。侧格：积水、芦苇、烂木、发光菇
function rotMarshMain() {
	const parts = [];
	parts.push(rockMass([[96, -2], [88, 10], [74, 22], [60, 20], [50, 6], [48, 0.5]], { seed: 3401, seg: 40, amp: 3.5, colorOf: (t, f) => (t > 0.6 ? (f % 3 ? 'moss' : 'moss_dark') : t > 0.25 ? 'moss_dark' : 'mud') }));
	// 分裂中的原生质山：一层层肉泡往上堆到 80 高，泡上长眼、伸出触须
	const r = rng(3402);
	const blobs = [[0, 10, 0, 30], [-14, 30, 6, 20], [12, 34, -6, 18], [0, 52, 2, 15], [-6, 68, -2, 10], [4, 80, 0, 6], [20, 16, 18, 14], [-22, 14, -16, 13]];
	blobs.forEach(([x, y, z, s], i) => {
		parts.push(anim(part(wobble(place(new THREE.SphereGeometry(s, 16, 12), { x, y, z, sy: 0.88 }), s * 0.1, 0.25, 3420 + i, 0.3), (c, f) => (f % 7 === 0 ? 'violet' : f % 3 ? 'flesh_dark' : 'flesh')), 'ichor', 1));
		if (i % 2 === 0) { const a = r() * Math.PI * 2; parts.push(eye(x + Math.cos(a) * s * 0.85, y + s * 0.2, z + Math.sin(a) * s * 0.85, s * 0.28, 'glow_violet', { ry: Math.PI / 2 - a, lid: 'flesh_dark' })); }
	});
	for (let k = 0; k < 7; k++) { const a = (k / 7) * Math.PI * 2; const pts = [[Math.cos(a) * 24, 18, Math.sin(a) * 24], [Math.cos(a) * 40, 30 + r.range(0, 20), Math.sin(a) * 40], [Math.cos(a) * 52, 12, Math.sin(a) * 52]]; for (const g of tentacle(pts, 3.4, 0.6, 'flesh_dark', 'violet', 'glow_violet')) { parts.push(anim(g, 'tentacle', 'height')); } }
	parts.push(deadTree(-70, 30, 64, 3403, { y: 12 }), deadTree(62, -56, 52, 3404, { y: 10 }), deadTree(40, 66, 44, 3407, { y: 8 }), reedClump(72, 40, 20, 3405, 6), reedClump(-60, -50, 18, 3406, 6));
	parts.push(marker('bubbles', 0, 1, 30), marker('steam', 10, 2, -30));
	return merge(parts);
}
function rotMarshSide() {
	const r = rng(3410);
	const parts = [];
	parts.push(...scatter(5, 3411, (x, z, i) => { const p = new THREE.CircleGeometry(r.range(12, 20), 10); const pp = p.attributes.position; for (let k = 1; k < pp.count; k++) { const f = 1 + r.range(-0.2, 0.2); pp.setXY(k, pp.getX(k) * f, pp.getY(k) * f); } p.rotateX(-Math.PI / 2); p.translate(x, 0.6, z); return anim(part(p, i % 2 ? 'pond_deep' : 'pond'), 'water', 1); }, { minD: 40 }));
	parts.push(...scatter(8, 3412, (x, z, i) => reedClump(x, z, r.range(12, 20), 3413 + i), { minD: 18 }));
	parts.push(...scatter(4, 3414, (x, z, i) => [part(place(new THREE.CylinderGeometry(2.6, 3, 28, 7), { x, y: 2, z, rz: Math.PI / 2, ry: r() * 3 }), 'dead_wood'), part(place(new THREE.SphereGeometry(1.8, 7, 3, 0, Math.PI * 2, 0, Math.PI / 2), { x: x + 3, y: 4.6, z }), i % 2 ? 'glow_teal' : 'cult_red')], { minD: 30 }));
	parts.push(deadTree(r.range(-40, 40), r.range(-40, 40), 34, 3415));
	return merge(parts);
}
const ROT_MARSH_FX = () => [
	{ type: 'surface', shader: 'ichor', pos: [0, 1.4, 0], radius: 47 },
	{ type: 'light', pos: [0, 30, 0], color: '#a070ff', intensity: 2.6, radius: 340, pulse: 0.8 },
	{ type: 'mist', pos: [0, 8, 0], inner: 30, outer: 140, color: '#b8c8a8', opacity: 0.4 },
	{ type: 'particles', kind: 'fireflies', pos: [0, 0, 0], count: 40, radius: 110, height: 40, color: '#b6ff6a', size: 4 },
	{ type: 'particles', kind: 'spores', pos: [0, 0, 0], count: 60, radius: 40, height: 90, color: '#c8a0ff', color2: '#6a4a8a', size: 4, speed: 0.5 },
];

// ================================================================ 盐骨原：白沙漠 + 撒哈拉之眼 × 夸切尔·乌陶斯（踏尘者：被它碰到的都化成尘）
// 主格：一圈圈同心环脊（理查特结构），环心伏着一具枯槁的巨大骸骨（蜷着，手伸向外），骸骨周围一圈化成盐尘的人形。侧格：白色蘑菇状盐岩、浅沙丘
function saltBoneMain() {
	const parts = [];
	for (let k = 0; k < 5; k++) {
		const r0 = 30 + 15 * k, w = 5 + k;
		const g = wobble(lathe([[r0 + w, -2], [r0 + w * 0.3, 4 + k * 0.8], [r0 - w * 0.3, 4 + k * 0.8], [r0 - w, -2]], 56), 1.6, 0.05, 3501 + k, 0.2);
		parts.push(part(g, (c, f) => (c.y > 2.5 ? (k % 2 ? 'sandstone' : 'sand_light') : 'sandstone_dark')));
	}
	// 一具枯槁的巨大骸骨跪坐在环心，弓着背，两只手撑在地上往外抓（盐与骨的白）
	const bone = (f) => (f % 5 ? 'salt' : 'salt_shade');
	parts.push(part(wobble(place(new THREE.SphereGeometry(13, 14, 11), { x: 0, y: 104, z: 18, sy: 1.05 }), 0.8, 0.1, 3503, 0.3), (c, f) => bone(f)));
	parts.push(part(place(new THREE.BoxGeometry(14, 6, 10), { y: 92, z: 26, rx: 0.4 }), 'salt_shade'));
	for (const s of [-1, 1]) { parts.push(part(place(new THREE.SphereGeometry(3, 8, 6), { x: s * 4.6, y: 106, z: 29.6, sz: 0.6 }), 'ink'), part(place(ico(1.1, 0), { x: s * 4.6, y: 106, z: 31.2 }), 'glow_red')); }
	const spine = [];
	for (let i = 0; i < 12; i++) { const t = i / 11; spine.push([0, 34 + t * 58, -8 + Math.sin(t * Math.PI) * -14 + t * 22]); }
	spine.forEach(([x, y, z], i) => parts.push(part(wobble(place(ico(3.4 - i * 0.08, 1), { x, y, z, sy: 0.7 }), 0.3, 0.3, i, 0.3), (c, f) => bone(f))));
	for (let i = 0; i < 6; i++) {
		const y = 56 + i * 6.4, z = spine[3 + i][2];
		for (const s of [-1, 1]) { parts.push(part(taperGeo([[0, y, z], [s * 14, y - 2, z + 6], [s * 18, y - 8, z + 18], [s * 8, y - 12, z + 26]], 1.6, 1, 12, 5), (c, f) => bone(f))); }
	}
	parts.push(part(wobble(place(new THREE.SphereGeometry(14, 12, 8), { y: 30, z: -10, sx: 1.4, sy: 0.6 }), 0.8, 0.1, 3505, 0.3), (c, f) => bone(f)));
	for (const s of [-1, 1]) {
		parts.push(part(taperGeo([[s * 16, 28, -8], [s * 22, 14, 18], [s * 20, 2, 30]], 3.4, 2.4, 12, 6), (c, f) => bone(f)));
		parts.push(part(taperGeo([[s * 20, 2, 30], [s * 24, 4, 2], [s * 22, 2, -20]], 2.6, 2, 10, 6), (c, f) => bone(f)));
		const arm = [[s * 14, 88, 8], [s * 30, 70, 22], [s * 42, 40, 40], [s * 48, 6, 56]];
		parts.push(part(taperGeo(arm, 2.8, 1.8, 16, 6), (c, f) => bone(f)));
		for (let f = 0; f < 5; f++) { const a = -0.6 + f * 0.3; parts.push(part(taperGeo([[s * 48, 6, 56], [s * 48 + Math.sin(a) * 10, 2, 66 + Math.cos(a) * 4], [s * 48 + Math.sin(a) * 18, 0.5, 72 + Math.cos(a) * 6]], 1.1, 0.4, 6, 4), (c, ff) => bone(ff))); }
	}
	parts.push(petrified(12, 50, 88, 3504, { col: 'salt_shade' }));
	parts.push(marker('motes', 0, 4, 40));
	return merge(parts);
}
function saltBoneSide() {
	const r = rng(3510);
	const parts = [];
	parts.push(...scatter(6, 3511, (x, z, i) => {
		const h = r.range(18, 36), s = h * 0.45;
		const stem = wobble(lathe([[s * 0.55, 0], [s * 0.35, h * 0.35], [s * 0.3, h * 0.7], [s * 0.5, h * 0.82], [0.01, h * 0.84]], 10), s * 0.06, 0.1, i, 0.3);
		stem.translate(x, 0, z);
		return [part(stem, (c) => (c.y < 3 ? 'sand_dark' : 'salt_shade')), part(wobble(place(ico(s, 1), { x, y: h * 0.86, z, sy: 0.45 }), s * 0.1, 0.15, i * 3, 0.3), (c) => (c.y > h * 0.88 ? 'salt' : 'salt_shade'))];
	}, { minD: 34 }));
	parts.push(...scatter(4, 3512, (x, z) => part(wobble(place(new THREE.SphereGeometry(r.range(16, 24), 12, 6, 0, Math.PI * 2, 0, Math.PI / 2), { x, z, sy: 0.25 }), 1, 0.1, x, 0.2), 'sand_light'), { minD: 40 }));
	return merge(parts);
}
const SALT_BONE_FX = () => [
	{ type: 'light', pos: [0, 40, -10], color: '#ffe6c8', intensity: 1.8, radius: 260, pulse: 0.6 },
	{ type: 'particles', kind: 'ash', pos: [0, 0, 0], count: 120, radius: 110, height: 60, color: '#f2e6d2', color2: '#c8b896', size: 3, speed: 0.6 },
	{ type: 'particles', kind: 'motes', pos: [0, 0, 0], count: 30, radius: 30, height: 20, color: '#ffffff', size: 2.5 },
];

// ================================================================ 胎丘：巧克力山 × 纳格与耶布（莎布的双生子，死在一处，两颗心还连着）
// 主格：两座肉褐色的大丘连在一起，中间一道裂开的祭红缝（会鼓动、透红光），丘身爬着一条条血管（原生质，鼓动）；侧格：一片圆锥形褐色小丘、草
function wombHillsMain() {
	const parts = [];
	for (const s of [-1, 1]) {
		parts.push(rockMass([[52, -3], [48, 20], [38, 50], [22, 76], [8, 88], [0.01, 92]], { seed: 3601 + s, seg: 28, amp: 2.8, x: s * 34, colorOf: (t, f) => (t < 0.15 ? 'grass_dark' : t > 0.85 ? 'flesh_dark' : f % 4 ? 'choco' : 'choco_light') }));
	}
	parts.push(anim(part(place(new THREE.SphereGeometry(1, 14, 10), { y: 34, z: 8, sx: 12, sy: 40, sz: 18 }), (c, f) => (f % 3 ? 'flesh_dark' : 'cult_red_dark')), 'ichor', 0.5));
	parts.push(anim(part(place(new THREE.SphereGeometry(1, 16, 12), { y: 34, z: 16, sx: 5, sy: 34, sz: 12 }), 'glow_red'), 'ichor', 1));
	const r = rng(3602);
	for (let k = 0; k < 16; k++) {
		const s = k % 2 ? -1 : 1, a = r() * Math.PI - Math.PI / 2;
		const pts = [[s * 8, 50 - k * 1.5, 14], [s * (16 + r() * 12), 34 + r() * 30, 18 + Math.sin(a) * 12], [s * (34 + r() * 16), 10 + r() * 20, 22 + Math.sin(a) * 26]];
		parts.push(anim(part(taperGeo(pts, 1.8, 0.5, 12, 5), k % 3 ? 'cult_red_dark' : 'cult_red'), 'ichor', 0.8));
	}
	parts.push(...scatter(12, 3603, (x, z, i) => tuft(x, z, 7, ['grass', 'grass_dark'], i), { ri: 95, avoid: (x, z) => Math.hypot(x, z) < 80 }));
	parts.push(marker('motes', 0, 40, 18));
	return merge(parts);
}
function wombHillsSide() {
	const r = rng(3610);
	const parts = [];
	parts.push(...scatter(6, 3611, (x, z, i) => { const h = r.range(28, 40), r0 = r.range(22, 28); return rockMass([[r0, -3], [r0 * 0.86, h * 0.25], [r0 * 0.62, h * 0.6], [r0 * 0.36, h * 0.88], [0.01, h]], { seed: 3612 + i, seg: 14, amp: 2, x, z, colorOf: (t, f) => (t < 0.22 ? 'grass_dark' : f % 3 ? 'choco' : 'choco_light') }); }, { minD: 46, ri: 80 }));
	parts.push(...scatter(14, 3613, (x, z, i) => tuft(x, z, 5, ['grass', 'grass_light'], i), { ri: 95 }));
	return merge(parts);
}
const WOMB_FX = () => [
	{ type: 'light', pos: [0, 24, 20], color: '#ff3a4a', intensity: 3, radius: 300, pulse: 1.6 },
	{ type: 'particles', kind: 'motes', pos: [0, 4, 10], count: 40, radius: 50, height: 60, color: '#ff6a7a', size: 3 },
];

// ================================================================ 鳞砂：撒哈拉之眼 + 棉花堡 × 拜提斯（蛇须之神：须是一束束触手，眼会让人走过去）
// 主格：一条有鳞的巨蛇身子三处拱出沙面（铜绿与金的鳞环），一头蛇首伏在沙上，金色独眼、下巴一把触手须；侧格：一层层像鱼鳞交叠的月牙沙台
function scaleSandsMain() {
	const parts = [];
	const body = [];
	for (let i = 0; i <= 30; i++) { const t = i / 30; body.push([-84 + t * 140, Math.max(-10, 34 * Math.sin(t * Math.PI * 3.2) - 6), 34 * Math.sin(t * 4.2)]); }
	body.push([62, 30, 20], [66, 60, 24], [64, 80, 26]);
	parts.push(segmentedBody(body, 12, ['copper_green', 'gold', 'copper_dark'], { ring: 'brass_dark', segs: 80 }));
	// 抬起的蛇首：张开的颈褶、金色独眼、下巴一把触手须
	const head = merge([part(wobble(place(new THREE.SphereGeometry(16, 16, 12), { sx: 1.6, sy: 0.75 }), 1, 0.1, 3701, 0.3), (c, f) => (f % 3 ? 'copper_dark' : 'gold')), part(place(new THREE.ConeGeometry(3.4, 16, 5), { x: -8, y: 12, z: 6, rz: 0.9 }), 'brass'), part(place(new THREE.ConeGeometry(3.4, 16, 5), { x: -8, y: 12, z: -6, rz: 0.9 }), 'brass')]);
	head.rotateZ(-0.3); head.translate(70, 88, 26);
	parts.push(head);
	const frill = new THREE.CircleGeometry(30, 16, Math.PI * 0.15, Math.PI * 0.7);
	frill.rotateY(Math.PI / 2); frill.translate(58, 64, 26);
	parts.push(part(frill, (c, f) => (f % 2 ? 'copper_green' : 'gold')));
	parts.push(eye(86, 92, 34, 6, 'glow_gold', { ry: 0.5, lid: 'copper_dark', white: 'ink' }), eye(86, 92, 18, 6, 'glow_gold', { ry: 2.6, lid: 'copper_dark', white: 'ink' }));
	for (let k = 0; k < 9; k++) { const a = -0.8 + k * 0.2; const pts = [[90, 80, 22 + k], [96 + Math.cos(a) * 6, 64, 24 + k * 1.6], [100 + Math.cos(a) * 10, 44, 26 + k * 2 + Math.sin(a) * 8], [102, 26, 26 + k * 2]]; for (const g of tentacle(pts, 1.4, 0.3, 'copper_dark', 'flesh_dark', k % 2 ? 'glow_gold' : null)) { parts.push(anim(g, 'tentacle', (x, y) => THREE.MathUtils.clamp((80 - y) / 50, 0, 1))); } }
	const r = rng(3702);
	parts.push(...scatter(6, 3703, (x, z) => part(wobble(place(new THREE.SphereGeometry(r.range(14, 22), 12, 6, 0, Math.PI * 2, 0, Math.PI / 2), { x, z, sy: 0.3 }), 1, 0.1, x, 0.2), 'sand_light'), { minD: 30 }));
	parts.push(marker('motes', 76, 80, 26));
	return merge(parts);
}
function scaleSandsSide() {
	const r = rng(3710);
	const parts = [];
	let k = 0;
	for (let row = 0; row < 5; row++) {
		for (let i = -3; i <= 3; i++) {
			const x = i * 24 + (row % 2) * 12, z = -60 + row * 28, s = r.range(15, 19);
			if (!inHex(x, z, 90)) { continue; }
			const g = new THREE.SphereGeometry(s, 12, 4, Math.PI * 0.1, Math.PI * 0.8, 0, Math.PI * 0.5);
			place(g, { sx: 1.25, sy: 0.55, x, y: -1 + row * 2, z, ry: Math.PI * 0.5 });
			const col = ['sand_dark', 'sand_light', 'sandstone_dark'][k++ % 3];
			parts.push(part(g, (c) => (c.y > -1 + row * 2 + s * 0.42 ? 'sand_light' : col)));
		}
	}
	return merge(parts);
}
const SCALE_FX = () => [
	{ type: 'light', pos: [88, 22, 30], color: '#ffcc55', intensity: 2.4, radius: 260, pulse: 0.9 },
	{ type: 'particles', kind: 'ash', pos: [0, 0, 0], count: 90, radius: 110, height: 30, color: '#e8cf9a', color2: '#c8a870', size: 2.5, speed: 1.2 },
];

// ================================================================ 刻痕谷：戈布斯坦岩画 + 棉花堡 × 艾霍特（白色迷宫之神：在迷宫深处，和它做交易）
// 主格：一片陷下去的石板地，刻满发红光的迷宫沟纹；迷宫中心一团苍白臃肿的肉丘半埋着，身上一圈圈眼睛；四周刻着岩画的扁平大石。侧格：岩画石、枯草、一小片白色钙华池
function scoredValeMain() {
	const parts = [];
	parts.push(rockMass([[92, -4], [90, 2], [70, 3], [66, -1], [0.01, -1]], { seed: 3801, seg: 40, amp: 1.5, colorOf: (t, f) => (f % 4 ? 'granite' : 'granite_dark') }));
	const maze = (x0, z0, x1, z1) => parts.push(part(beam([x0, -0.6, z0], [x1, -0.6, z1], 2.2, 0.4), 'glow_red'));
	for (let k = 1; k <= 4; k++) {
		const r0 = k * 15, n = 6 * k;
		for (let i = 0; i < n; i++) { if ((i + k) % 5 === 0) { continue; } const a0 = (i / n) * Math.PI * 2, a1 = ((i + 1) / n) * Math.PI * 2; maze(Math.cos(a0) * r0, Math.sin(a0) * r0, Math.cos(a1) * r0, Math.sin(a1) * r0); }
		for (let i = 0; i < 3; i++) { const a = (i / 3) * Math.PI * 2 + k; maze(Math.cos(a) * r0, Math.sin(a) * r0, Math.cos(a) * (r0 + 15), Math.sin(a) * (r0 + 15)); }
	}
	// 迷宫中心：苍白臃肿的艾霍特半埋着，身上一圈圈眼睛，几条苍白的腿撑在石地上
	parts.push(anim(part(wobble(place(new THREE.SphereGeometry(28, 18, 12), { y: 6, sy: 0.85 }), 2.4, 0.08, 3802, 0.3), (c, f) => (f % 6 ? 'bone_warm' : 'flesh')), 'ichor', 0.5));
	for (let ring = 0; ring < 3; ring++) { for (let k = 0; k < 8 + ring * 2; k++) { const a = (k / (8 + ring * 2)) * Math.PI * 2 + ring, rr = 22 - ring * 6, yy = 10 + ring * 9; parts.push(eye(Math.cos(a) * rr, yy, Math.sin(a) * rr, 2.6 - ring * 0.4, 'glow_red', { ry: Math.PI / 2 - a, lid: 'flesh' })); } }
	for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2 + 0.4; parts.push(part(taperGeo([[Math.cos(a) * 20, 14, Math.sin(a) * 20], [Math.cos(a) * 36, 22, Math.sin(a) * 36], [Math.cos(a) * 48, 0, Math.sin(a) * 48]], 3, 1.2, 12, 6), 'bone_warm')); }
	// 外圈一圈刻文巨石（高 40 上下，刻文发红）
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2 + 0.2; parts.push(glyphSlab(Math.cos(a) * 80, Math.sin(a) * 80, 16, 40 + (k % 3) * 8, { ry: -a - Math.PI / 2, lean: (k % 2 ? 0.08 : -0.06), y: -2, stone: 'granite_dark', glow: 'glow_red', seed: 3804 + k })); }
	parts.push(marker('motes', 0, 30, 0));
	return merge(parts);
}
function scoredValeSide() {
	const r = rng(3810);
	const parts = [];
	parts.push(...scatter(5, 3811, (x, z, i) => [part(wobble(place(ico(r.range(14, 22), 1), { x, y: 3, z, sy: 0.45, ry: r() * 3 }), 1.4, 0.1, i, 0.2), (c, f) => (f % 3 ? 'rock' : 'granite')), part(beam([x - 8, 9, z - 3], [x + 8, 9, z + 3], 1.2, 0.5), 'ochre_dark'), part(beam([x - 6, 9.2, z + 4], [x + 6, 9.2, z + 6], 1.2, 0.5), 'ochre_dark')], { minD: 40 }));
	parts.push(...scatter(16, 3812, (x, z, i) => tuft(x, z, 6, ['dry_grass', 'dry_grass_dark', 'dry_grass_light'], i), { ri: 95 }));
	const pool = merge([part(lathe([[22, -1], [22, 2.4], [18, 3], [0.01, 2]], 16), 'travertine'), anim(part(place(new THREE.CircleGeometry(17.6, 16), { y: 2.6, rx: -Math.PI / 2 }), 'pool'), 'water', 1)]);
	pool.translate(30, 0, -30); parts.push(pool);
	return merge(parts);
}
const SCORED_FX = () => [
	{ type: 'surface', shader: 'runes', pos: [0, 0.2, 0], radius: 70, hot: '#ff3a4a' },
	{ type: 'light', pos: [0, 30, 0], color: '#ff4a5a', intensity: 2.2, radius: 260, pulse: 0.7 },
	{ type: 'particles', kind: 'motes', pos: [0, 0, 0], count: 40, radius: 70, height: 30, color: '#ffd0c0', size: 2.5 },
];

// ================================================================ 泪湖：玫瑰湖 + 帕依提提 × 波克鲁格（伊布城的水蜥神，为萨尔纳斯的覆灭复了仇）
// 主格：粉色湖水（会流光），岸边一圈白盐堆；湖心泪滴形小岛，岛上一尊水蜥神像（伏着的蜥身、抬起的头、绿光的眼），身后一根泪滴盐晶尖塔；侧格：粉湖与盐堆
function tearLakeMain() {
	const parts = [];
	const lake = new THREE.CircleGeometry(98, 40); lake.rotateX(-Math.PI / 2); lake.translate(0, 0.4, 0);
	parts.push(anim(part(lake, (c) => (Math.hypot(c.x, c.z) < 50 ? 'pink_deep' : 'pink_lake')), 'water', 1));
	const r = rng(3901);
	for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2 + r.range(-0.2, 0.2), d = r.range(80, 92); parts.push(part(wobble(place(new THREE.ConeGeometry(r.range(6, 10), r.range(7, 12), 7), { x: Math.cos(a) * d, y: 3, z: Math.sin(a) * d }), 0.8, 0.3, k, 0.2), (c) => (c.y > 4 ? 'salt' : 'salt_shade'))); }
	const shape = new THREE.Shape();
	shape.moveTo(0, -44); shape.bezierCurveTo(32, -20, 30, 24, 0, 30); shape.bezierCurveTo(-30, 24, -32, -20, 0, -44);
	const isle = new THREE.ExtrudeGeometry(shape, { depth: 5, bevelEnabled: true, bevelThickness: 1.6, bevelSize: 3, bevelSegments: 1 });
	isle.rotateX(-Math.PI / 2);
	parts.push(part(isle, (c) => (c.y > 4.8 ? 'grass' : 'sand_light')));
	// 水蜥神像（两倍大）：伏着的蜥身、抬头、绿光的眼、背上一排鳍
	const idol = [];
	idol.push(part(taperGeo([[0, 10, 24], [0, 14, 6], [0, 15, -10], [0, 11, -26], [4, 6, -40]], 9, 2.4, 18, 8), (c, f) => (f % 4 ? 'teal_dark' : 'granite')));
	idol.push(part(wobble(place(new THREE.SphereGeometry(8, 12, 10), { y: 26, z: 28, sx: 1.1, sz: 1.6 }), 0.5, 0.2, 3902, 0.3), 'teal_dark'));
	for (const s of [-1, 1]) { for (const zz of [12, -14]) { idol.push(part(taperGeo([[s * 7, 10, zz], [s * 16, 6, zz + 4], [s * 18, 5, zz + 10]], 2.6, 1.4, 6, 5), 'teal_dark')); } }
	for (let k = 0; k < 8; k++) { idol.push(part(place(new THREE.ConeGeometry(2.4, 8 - Math.abs(k - 3.5), 4), { y: 22, z: 16 - k * 5, sx: 0.4 }), 'teal')); }
	idol.push(eye(4.6, 28.6, 36, 2.2, 'glow_green', { ry: 0.5, lid: 'teal_dark' }), eye(-4.6, 28.6, 36, 2.2, 'glow_green', { ry: -0.5, lid: 'teal_dark' }));
	parts.push(merge(idol));
	const spire = wobble(lathe([[12, 4], [16, 16], [13, 36], [8, 64], [3.4, 92], [0.01, 112]], 14), 1, 0.15, 3903, 0.2);
	spire.translate(0, 0, -20);
	parts.push(part(spire, (c, f) => (c.y < 18 ? 'pink_deep' : f % 3 ? 'salt' : 'pink_lake')));
	parts.push(marker('motes', 0, 10, 0));
	return merge(parts);
}
function tearLakeSide() {
	const r = rng(3910);
	const parts = [];
	const lake = new THREE.CircleGeometry(98, 40); lake.rotateX(-Math.PI / 2); lake.translate(0, 0.4, 0);
	parts.push(anim(part(lake, (c) => (Math.hypot(c.x + 20, c.z) < 40 ? 'pink_deep' : 'pink_lake')), 'water', 1));
	for (let k = 0; k < 12; k++) { const a = r() * Math.PI * 2, d = r.range(60, 90); parts.push(part(wobble(place(new THREE.ConeGeometry(r.range(5, 8), r.range(5, 9), 7), { x: Math.cos(a) * d, y: 2.6, z: Math.sin(a) * d }), 0.8, 0.3, k, 0.2), (c) => (c.y > 3.6 ? 'salt' : 'salt_shade'))); }
	return merge(parts);
}
const TEAR_FX = () => [
	{ type: 'light', pos: [0, 30, 10], color: '#7aff9a', intensity: 2, radius: 260, pulse: 0.9 },
	{ type: 'particles', kind: 'motes', pos: [0, 2, 0], count: 60, radius: 90, height: 40, color: '#ffc0d8', size: 3 },
	{ type: 'mist', pos: [0, 4, 0], inner: 30, outer: 110, color: '#ffd8e6', opacity: 0.25 },
];

// ================================================================ 裂崖：多佛白崖 × 修德·梅尔（地底掘进者：它翻身就是地震）
// 主格：朝海（+X）一面白垩陡崖，崖顶草皮；一截巨大的分节虫身从崖面破出来又钻回地里，口器一圈触手，崖面一个个黑洞；侧格：白崖与草顶
function riftCliffMain() {
	const parts = [];
	const r = rng(4001);
	// 有机的白垩崖：朝 +X 陡、朝 -X 缓的岩体，一层层白与灰白的岩层，崖顶草皮
	const shape = new THREE.Shape();
	shape.moveTo(-100, -40); shape.lineTo(40, -40); shape.lineTo(46, 20); shape.quadraticCurveTo(50, 70, 36, 86); shape.lineTo(-20, 92); shape.quadraticCurveTo(-70, 70, -100, 20); shape.lineTo(-100, -40);
	const g = new THREE.ExtrudeGeometry(shape, { depth: 190, bevelEnabled: true, bevelThickness: 4, bevelSize: 4, bevelSegments: 2, steps: 8, curveSegments: 8 });
	g.translate(0, 0, -95);
	wobble(g, 4, 0.04, 4001, 0.4);
	parts.push(part(g, (c, f) => (c.y > 84 ? 'sod' : Math.floor((c.y + 40) / 10) % 3 === 2 ? 'chalk_shade' : 'chalk')));
	for (let k = 0; k < 10; k++) { parts.push(part(place(new THREE.CircleGeometry(r.range(5, 10), 10), { x: 47.5, y: r.range(-20, 60), z: r.range(-80, 80), ry: Math.PI / 2 }), 'ink')); }
	// 巨虫：从崖面破出来，拱过崖顶 120 高，再钻回地里
	const worm = [[54, -40, -60], [70, 10, -50], [72, 70, -30], [50, 118, -6], [10, 124, 14], [-30, 100, 30], [-56, 70, 40], [-64, 92, 52]];
	parts.push(segmentedBody(worm, 18, ['ink_light', 'violet_dark', 'granite_dark'], { ring: 'ink', segs: 70 }));
	const mouth = worm[worm.length - 1];
	parts.push(part(place(new THREE.TorusGeometry(14, 4, 6, 14), { x: mouth[0], y: mouth[1], z: mouth[2], rx: 0.6 }), 'flesh_dark'));
	for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2; const pts = [[mouth[0] + Math.cos(a) * 12, mouth[1] + Math.sin(a) * 8, mouth[2] + 4], [mouth[0] + Math.cos(a) * 22, mouth[1] + Math.sin(a) * 14 + 6, mouth[2] + 14], [mouth[0] + Math.cos(a) * 30, mouth[1] + Math.sin(a) * 20, mouth[2] + 26]]; for (const gg of tentacle(pts, 2.2, 0.4, 'violet_dark', 'flesh', k % 3 ? null : 'glow_violet')) { parts.push(anim(gg, 'tentacle', 0.9)); } }
	parts.push(...scatter(14, 4002, (x, z, i) => tuft(x, z, 7, ['grass', 'grass_dark'], i, 6, 88), { ri: 90, avoid: (x) => x > 30 || x < -60 }));
	parts.push(marker('motes', 50, 40, 0));
	return merge(parts);
}
function riftCliffSide() {
	const r = rng(4010);
	const parts = [];
	const cliff = new THREE.BoxGeometry(70, 60, 190, 4, 8, 12);
	const p = cliff.attributes.position;
	for (let i = 0; i < p.count; i++) { if (p.getX(i) > 25) { p.setX(i, p.getX(i) + r.range(-3, 5)); } }
	cliff.translate(-6, -30 + 26, 0);
	parts.push(part(cliff, (c) => (c.y > 24 ? 'sod' : Math.floor(c.y / 8) % 2 ? 'chalk' : 'chalk_shade')));
	parts.push(...scatter(12, 4011, (x, z, i) => tuft(x, z, 6, ['grass', 'grass_light'], i, 6, 26), { ri: 90, avoid: (x) => x > 26 }));
	return merge(parts);
}
const RIFT_FX = () => [
	{ type: 'light', pos: [70, 0, -30], color: '#a070ff', intensity: 2.4, radius: 260, pulse: 0.7 },
	{ type: 'particles', kind: 'ash', pos: [40, 0, 0], count: 60, radius: 60, height: 80, color: '#efe8dc', color2: '#bbb2a6', size: 3, speed: 0.4 },
];

export const NW_BOUNTY = [
	W('Prim_NW_BoneReef_Main', boneReefMain, BONE_REEF_FX, { whisper: '「母亲在下面，数着她的孩子。」' }),
	W('Prim_NW_BoneReef_Side', boneReefSide),
	W('Prim_NW_RotMarsh_Main', rotMarshMain, ROT_MARSH_FX, { whisper: '「它还在生。生出来的，都不像样。」' }),
	W('Prim_NW_RotMarsh_Side', rotMarshSide),
	W('Prim_NW_SaltBone_Main', saltBoneMain, SALT_BONE_FX, { whisper: '「别碰它。碰过的都成了尘。」' }),
	W('Prim_NW_SaltBone_Side', saltBoneSide),
	W('Prim_NW_WombHills_Main', wombHillsMain, WOMB_FX, { whisper: '「两颗心，还在一起跳。」' }),
	W('Prim_NW_WombHills_Side', wombHillsSide),
	W('Prim_NW_ScaleSands_Main', scaleSandsMain, SCALE_FX, { whisper: '「它的须，还在沙里找吃的。」' }),
	W('Prim_NW_ScaleSands_Side', scaleSandsSide),
	W('Prim_NW_ScoredVale_Main', scoredValeMain, SCORED_FX, { whisper: '「走进迷宫，它会和你谈条件。」' }),
	W('Prim_NW_ScoredVale_Side', scoredValeSide),
	W('Prim_NW_TearLake_Main', tearLakeMain, TEAR_FX, { whisper: '「伊布的仇，水还记得。」' }),
	W('Prim_NW_TearLake_Side', tearLakeSide),
	W('Prim_NW_RiftCliff_Main', riftCliffMain, RIFT_FX, { whisper: '「地底下，有东西在翻身。」' }),
	W('Prim_NW_RiftCliff_Side', riftCliffSide),
];

// 多格的摆法（展示页）：2 格横排、3 格品字、4 格菱形
export const LAYOUT = { 1: [[0, 0]], 2: [[0, 0], [1, 0]], 3: [[0, 0], [1, 0], [0, 1]], 4: [[0, 0], [1, 0], [0, 1], [-1, 1]] };
export function wonderScene(id, label, sub, text, n, base, ground, opts = {}) {
	const tiles = LAYOUT[n].map(([q, r], i) => ({ q, r, ground: Array.isArray(ground) ? ground[i] : ground, lift: opts.lift ?? 0, models: [{ name: `${base}_${i ? 'Side' : 'Main'}`, rot: opts.rot?.[i] ?? (i ? i * 2.1 : 0) }] }));
	return { id, label, sub, text, tiles, ring: opts.ring, height: opts.height ?? 110 };
}
export const NW_BOUNTY_SCENES = [
	wonderScene('NW.BoneReef', '白骸礁', '丰饶 · 母神海德拉陨落之地', '原型：大堡礁。达贡的伴侣海德拉死在这片海里，她的白骨成了礁，珊瑚在骨上长了几千年；半沉的头骨还睁着一只眼。', 2, 'Prim_NW_BoneReef', 'sea', { ring: ['sea', 'sea', 'lake'] }),
	wonderScene('NW.RotMarsh', '腐沃泽', '丰饶 · 阿布霍斯陨落之地', '原型：潘塔纳尔湿地 + 火山口湖。阿布霍斯是「不洁之源」，灰池里不停分裂出怪物；它死了，池子还在生。', 4, 'Prim_NW_RotMarsh', 'marsh', { ring: ['marsh', 'grass', 'forest'] }),
	wonderScene('NW.SaltBone', '盐骨原', '丰饶 · 夸切尔·乌陶斯陨落之地', '原型：白沙漠 + 撒哈拉之眼。踏尘者碰到的东西都会化成尘，它自己也伏在环心化成了盐。', 4, 'Prim_NW_SaltBone', 'sand', { ring: ['sand', 'sand', 'plains'] }),
	wonderScene('NW.WombHills', '胎丘', '丰饶 · 纳格与耶布陨落之地', '原型：巧克力山。莎布的一对双生子死在一处，两座丘连着，中间那道缝还在透红光。', 4, 'Prim_NW_WombHills', 'grass', { ring: ['grass', 'plains', 'forest'] }),
	wonderScene('NW.ScaleSands', '鳞砂', '丰饶 · 拜提斯陨落之地', '原型：撒哈拉之眼 + 棉花堡。蛇须之神的身子三处拱出沙面，金色的眼还会让人不自觉地走过去。', 3, 'Prim_NW_ScaleSands', 'sand', { ring: ['sand', 'plains'] }),
	wonderScene('NW.ScoredVale', '刻痕谷', '丰饶 · 艾霍特陨落之地', '原型：戈布斯坦岩画。白色迷宫之神的沟纹刻满整片石地，走进迷宫的人，会在中心和它谈条件。', 3, 'Prim_NW_ScoredVale', ['rock', 'plains', 'plains'], { ring: ['plains', 'rock', 'grass'] }),
	wonderScene('NW.TearLake', '泪湖', '丰饶 · 波克鲁格陨落之地', '原型：玫瑰湖。伊布城的水蜥神为萨尔纳斯的覆灭复了仇；湖心岛上它的神像还在望着岸。', 2, 'Prim_NW_TearLake', 'lake', { ring: ['sand', 'grass', 'lake'] }),
	wonderScene('NW.RiftCliff', '裂崖', '丰饶 · 修德·梅尔陨落之地', '原型：多佛白崖。地底掘进者翻身就是地震，它死前最后一次破崖而出，身子还卡在崖里。', 2, 'Prim_NW_RiftCliff', 'grass', { ring: ['sea', 'grass', 'sea'], rot: [0, 0] }),
];
