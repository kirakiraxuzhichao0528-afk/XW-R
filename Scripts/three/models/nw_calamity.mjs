// 天然神迹 · 灾厄类：灼喉、雪冠、烬眼、吞舟渊（地图美术重做 R-2；做法见 nw_sanctuary.mjs 开头）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker, lathe, ico, v3, taperGeo, tentacle, eye, inHex, rockMass, scatter, tuft, deadTree, segmentedBody } from './nw_common.mjs';
import { ribCage, floaters, runeRing } from './relics.mjs';
import { wonderScene } from './nw_bounty.mjs';

const W = (name, build, fx = null, extra = {}) => ({ name, build, fx, react: 'wonder', ...extra });

// ================================================================ 灼喉：维苏威 × 图尔兹查（绿焰）
// 高大的灰黑火山锥（一圈圈岩层、岩檐），破口里翻着绿岩浆，三道绿岩浆顺坡流下，口沿一圈像下颚的牙状玄武岩，口上悬着一团绿焰与发光碎石；坡脚一截巨肋、烧焦的枯树
function burningThroat() {
	const r = rng(2601);
	const parts = [];
	const prof = [[0.5, 148], [30, 148], [36, 158], [42, 164], [47, 163], [54, 146], [62, 128], [70, 108], [80, 84], [90, 58], [99, 34], [106, 14], [114, -6]].reverse();
	const cone = wobble(lathe(prof, 48), 6, 0.03, 2601, 0.45);
	const bandCols = ['moss_dark', 'basalt', 'basalt', 'ink', 'basalt', 'rock_ash', 'basalt', 'ink_light', 'rock_ash', 'rock_ash', 'granite', 'basalt'];
	parts.push(part(cone, (c, f) => { const j = Math.floor(f / 2) % (prof.length - 1); return f % 9 === 0 && j < 9 ? 'ink' : bandCols[j] ?? 'basalt'; }));
	for (const [y, rad] of [[30, 101], [62, 87], [96, 72], [126, 58]]) {
		for (let k = 0; k < 18; k++) {
			const a = (k / 18) * Math.PI * 2 + r.range(-0.1, 0.1);
			if (r() < 0.3) { continue; }
			parts.push(part(wobble(place(new THREE.BoxGeometry(r.range(10, 18), r.range(3, 6), r.range(6, 10), 2, 1, 2), { x: Math.cos(a) * rad, y: y + r.range(-3, 3), z: Math.sin(a) * rad, ry: -a }), 1.2, 0.2, k + y, 0.3), (c, f) => (f % 3 ? 'basalt' : 'ink_light')));
		}
	}
	for (const a of [0.5, 2.6, 4.4]) {
		const pts = [[44, 163], [52, 146], [61, 126], [70, 106], [81, 82], [92, 54], [102, 28], [112, 6]].map(([d, y], i) => v3(Math.cos(a + Math.sin(i) * 0.08) * d, y + 1.6, Math.sin(a + Math.sin(i) * 0.08) * d));
		parts.push(anim(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 40, 3.6, 6, false), 'glow_green'), 'lava', 1));
		parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts.map((p) => p.clone().add(v3(0, -1.4, 0)))), 40, 6.2, 6, false), (c, f) => (f % 3 ? 'ink' : 'basalt')));
	}
	for (let k = 0; k < 22; k++) {
		const a = (k / 22) * Math.PI * 2, h = r.range(10, 24) * (k % 2 ? 0.6 : 1);
		const g = new THREE.ConeGeometry(r.range(2.8, 4.4), h, 5, 2);
		g.translate(0, h / 2, 0); g.rotateX(Math.sin(a) * 0.35); g.rotateZ(-Math.cos(a) * 0.35); g.translate(Math.cos(a) * 44, 158, Math.sin(a) * 44);
		parts.push(part(wobble(g, 0.6, 0.2, k, 0.2), (c, f) => (c.y > 158 + h * 0.7 ? 'bone_warm' : f % 2 ? 'basalt' : 'ink')));
	}
	parts.push(runeRing(36, 150.4, 18, 'glow_green', 3));
	for (let k = 0; k < 5; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(13 - k * 2.4, 0), { y: 160 + k * 9, sy: 1.9, ry: k * 0.7 }), k % 2 ? 'glow_green' : 'glow_pale'), 'flame', 'height')); }
	parts.push(floaters(38, 178, 206, 11, 2603, 'basalt', 'glow_green'));
	parts.push(ribCage(-72, 42, 3, 42, 28, { ry: 2.2, rad: 3, col: 'bone_warm', y: 16 }));
	for (let k = 0; k < 14; k++) { const a = r() * Math.PI * 2, d = r.range(96, 112); parts.push(part(wobble(place(ico(r.range(4, 8), 1), { x: Math.cos(a) * d * 0.9, y: 4, z: Math.sin(a) * d * 0.9, sy: 0.6 }), 1, 0.2, k, 0.3), (c, f) => (f % 3 ? 'basalt' : 'ink_light'))); }
	parts.push(marker('spark', 0, 150, 0));
	return merge(parts);
}
const THROAT_FX = () => [
	{ type: 'surface', shader: 'lava', pos: [0, 149, 0], radius: 31, hot: '#9dff6a', cool: '#0a1a0a' },
	{ type: 'light', pos: [0, 180, 0], color: '#7aff6a', intensity: 4, radius: 420, pulse: 1.4 },
	{ type: 'particles', kind: 'embers', pos: [0, 150, 0], count: 90, radius: 26, height: 120, color: '#d8ff9a', color2: '#2aff6a', size: 4 },
	{ type: 'particles', kind: 'ash', pos: [0, 40, 0], count: 90, radius: 140, height: 200, color: '#5a5258', color2: '#2a2428', size: 3.5, speed: 0.5 },
];

// ================================================================ 雪冠：乞力马扎罗 × 瑞姆·沙克罗斯（冰山上的白蠕虫，嘴边和眼窝里不断滴下冷血）
// 宽缓的火山锥（高 150），平顶一圈积雪；一条巨大的白蠕虫盘着火山口一圈，抬起的头上一张无牙的嘴、两只空眼窝透着冷光
function snowCrown() {
	const parts = [];
	const prof = [[0.01, 116], [26, 116], [32, 124], [42, 126], [56, 112], [72, 82], [90, 48], [104, 16], [112, -6]].reverse();
	const cone = wobble(lathe(prof, 44), 4, 0.04, 6601, 0.35);
	parts.push(part(cone, (c, f) => { const j = Math.floor(f / 2) % (prof.length - 1); return j >= 4 ? (f % 5 === 0 ? 'snow_shadow' : 'snow') : j >= 2 ? (f % 3 ? 'rock_ash' : 'granite') : f % 3 ? 'basalt' : 'moss_dark'; }));
	const coil = [];
	for (let t = 0; t <= 48; t++) { const a = (t / 48) * Math.PI * 2.1; coil.push([Math.cos(a) * 46, 128 + Math.sin(t * 0.5) * 3 + (t > 40 ? (t - 40) * 6 : 0), Math.sin(a) * 46]); }
	parts.push(segmentedBody(coil, 9, ['bone_warm', 'snow', 'flesh'], { ring: 'snow_shadow', segs: 100 }));
	const head = coil[coil.length - 1];
	parts.push(part(wobble(place(new THREE.SphereGeometry(12, 12, 10), { x: head[0], y: head[1] + 6, z: head[2], sz: 1.3 }), 0.8, 0.1, 6602, 0.3), 'bone_warm'));
	parts.push(part(place(new THREE.TorusGeometry(5, 1.6, 6, 12), { x: head[0] + 8, y: head[1] + 2, z: head[2] + 6, ry: 0.6 }), 'flesh_dark'));
	for (const s of [-1, 1]) { parts.push(part(place(ico(2.6, 1), { x: head[0] + 4, y: head[1] + 12, z: head[2] + s * 6 }), 'glow_pale')); }
	for (let k = 0; k < 10; k++) { const a = (k / 10) * Math.PI * 2; parts.push(part(place(new THREE.ConeGeometry(1.2, 7, 4), { x: Math.cos(a) * 54, y: 118, z: Math.sin(a) * 54, rx: Math.PI }), 'ice_side')); }
	parts.push(anim(part(place(new THREE.CircleGeometry(26, 20), { y: 116.4, rx: -Math.PI / 2 }), 'ice_top'), 'water', 0.3));
	return merge(parts);
}
const SNOW_FX = () => [
	{ type: 'light', pos: [0, 150, 0], color: '#c8e8ff', intensity: 3, radius: 380, pulse: 0.5 },
	{ type: 'particles', kind: 'snow', pos: [0, 0, 0], count: 220, radius: 130, height: 220, color: '#ffffff', size: 3.2, speed: 0.6 },
	{ type: 'mist', pos: [0, 118, 0], inner: 30, outer: 110, color: '#f2f6ff', opacity: 0.45 },
];

// ================================================================ 烬眼：艾雅法拉冰盖火山 × 阿弗姆·扎（冰下的冷焰）
// 主格：冰盖火山（高 130），冰面裂开一道眼睛形状的裂缝，缝里烧着青白的冷焰（不是岩浆）；侧格：熔岩流穿过冰块
function emberEyeMain() {
	const parts = [];
	const prof = [[0.01, 124], [30, 124], [50, 112], [70, 84], [90, 44], [108, -6]].reverse();
	const cone = wobble(lathe(prof, 40), 3.6, 0.04, 6701, 0.35);
	parts.push(part(cone, (c, f) => { const j = Math.floor(f / 2) % (prof.length - 1); return j >= 2 ? (f % 4 === 0 ? 'ice_side' : 'ice_top') : f % 3 ? 'basalt' : 'rock_ash'; }));
	const eyeShape = new THREE.SphereGeometry(1, 20, 8);
	eyeShape.scale(34, 4, 12); eyeShape.rotateY(0.4); eyeShape.translate(0, 124, 0);
	parts.push(part(eyeShape, 'glow_pale'));
	parts.push(part(place(new THREE.SphereGeometry(8, 12, 8), { y: 126, sy: 0.5 }), 'glow_teal'));
	for (const s of [-1, 1]) { const pts = []; for (let t = 0; t <= 8; t++) { const f = t / 8; pts.push(v3(-36 + 72 * f, 126, s * 13 * Math.sin(Math.PI * f))); } const lid = new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 14, 3, 6, false); lid.rotateY(0.4); parts.push(part(lid, 'basalt')); }
	for (let k = 0; k < 4; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(7 - k * 1.4, 0), { x: (k - 1.5) * 9, y: 132 + k * 3, z: (k - 1.5) * 4, sy: 2.2 }), k % 2 ? 'glow_pale' : 'glow_teal'), 'flame', 'height')); }
	const r = rng(6702);
	for (let k = 0; k < 10; k++) { const a = r() * Math.PI * 2, d = r.range(30, 60); parts.push(part(wobble(place(new THREE.BoxGeometry(r.range(10, 18), r.range(10, 22), r.range(8, 14)), { x: Math.cos(a) * d, y: 120 - d * 0.4, z: Math.sin(a) * d, ry: r() * 3, rz: r.range(-0.3, 0.3) }), 1, 0.2, k, 0.2), (c) => (c.y > 120 - d * 0.4 + 4 ? 'ice_top' : 'ice_side'))); }
	return merge(parts);
}
function emberEyeSide() {
	const r = rng(6710);
	const parts = [rockMass([[90, -4], [70, 14], [40, 24], [0.01, 26]], { seed: 6711, seg: 20, amp: 3, colorOf: (t, f) => (f % 3 ? 'basalt' : 'rock_ash') })];
	for (const a of [0.4, 2.2, 3.9]) { const pts = [[6, 26], [30, 20], [56, 9], [86, -1]].map(([d, y], i) => v3(Math.cos(a + i * 0.12) * d, y + 1.2, Math.sin(a + i * 0.12) * d)); parts.push(anim(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 16, 4, 6, false), 'lava'), 'lava', 1)); }
	for (let k = 0; k < 8; k++) { const a = r() * Math.PI * 2, d = r.range(30, 80); parts.push(part(wobble(place(new THREE.BoxGeometry(r.range(14, 22), r.range(6, 12), r.range(12, 18)), { x: Math.cos(a) * d, y: 18 - d * 0.22, z: Math.sin(a) * d, ry: r() * 3 }), 1, 0.2, k, 0.2), (c) => (c.y > 18 - d * 0.22 + 3 ? 'ice_top' : 'ice_side'))); }
	parts.push(marker('steam', 30, 20, 10), marker('steam', -40, 10, 30));
	return merge(parts);
}
const EMBER_FX = () => [
	{ type: 'light', pos: [0, 140, 0], color: '#bff3ff', intensity: 4, radius: 380, pulse: 1.2 },
	{ type: 'particles', kind: 'embers', pos: [0, 126, 0], count: 70, radius: 30, height: 90, color: '#e8fbff', color2: '#4fd8e0', size: 4 },
	{ type: 'particles', kind: 'snow', pos: [0, 0, 0], count: 120, radius: 120, height: 180, color: '#e8f0f4', size: 3, speed: 0.5 },
];

// ================================================================ 吞舟渊：百慕大 × 巴格-沙斯（漆黑者：把人溺死在它自己的黑里）
// 主格：海面上一个巨大的螺旋漩涡（着色器），漩涡中心翻起一团墨黑的肉、一圈圈红眼，外面一圈牙状礁石像张开的嘴，一根斜插的沉船桅杆；侧格：起浪的海面、礁石
function mawMain() {
	const r = rng(6801);
	const parts = [];
	for (let k = 0; k < 16; k++) {
		const a = (k / 16) * Math.PI * 2 + r.range(-0.1, 0.1), d = r.range(88, 98), h = r.range(24, 48);
		const t = new THREE.ConeGeometry(r.range(6, 10), h, 6, 3);
		t.translate(0, h / 2 - 6, 0);
		const p = t.attributes.position;
		for (let i = 0; i < p.count; i++) { const f = Math.max(0, p.getY(i)) / h; p.setX(i, p.getX(i) - Math.cos(a) * 8 * f * f); p.setZ(i, p.getZ(i) - Math.sin(a) * 8 * f * f); }
		t.translate(Math.cos(a) * d, 0, Math.sin(a) * d);
		parts.push(part(wobble(t, 1, 0.2, 6801 + k, 0.2), (c, f) => (c.y > h * 0.62 ? 'bone_warm' : f % 2 ? 'basalt' : 'ink')));
	}
	parts.push(anim(part(wobble(place(new THREE.SphereGeometry(20, 18, 12), { y: 2, sy: 0.6 }), 2, 0.1, 6802, 0.3), 'ink'), 'ichor', 1));
	for (let ring = 0; ring < 2; ring++) { for (let k = 0; k < 9 + ring * 4; k++) { const a = (k / (9 + ring * 4)) * Math.PI * 2, rr = 12 + ring * 8; parts.push(eye(Math.cos(a) * rr, 8 - ring * 4, Math.sin(a) * rr, 2.4 - ring * 0.4, 'glow_red', { ry: Math.PI / 2 - a, lid: 'ink', white: 'ink_light' })); } }
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2; for (const g of tentacle([[Math.cos(a) * 16, 2, Math.sin(a) * 16], [Math.cos(a + 0.4) * 34, 14, Math.sin(a + 0.4) * 34], [Math.cos(a + 0.8) * 52, 4, Math.sin(a + 0.8) * 52]], 3.4, 0.6, 'ink', 'ink_light', null)) { parts.push(anim(g, 'tentacle', 0.9)); } }
	parts.push(part(beam([58, -6, 34], [74, 58, 24], 2.6, 2.6), 'wood_dark'), part(beam([62, 38, 20], [86, 44, 36], 1.6, 1.6), 'wood_dark'), anim(part(place(new THREE.BoxGeometry(16, 12, 0.5), { x: 74, y: 36, z: 28, ry: 0.6, rz: 0.2 }), 'bone_warm'), 'cloth', 0.6));
	return merge(parts);
}
function mawSide() {
	const r = rng(6810);
	const parts = [];
	for (let k = 0; k < 9; k++) { const a = r() * Math.PI * 2, d = r.range(20, 86), h = r.range(10, 26); const t = new THREE.ConeGeometry(r.range(5, 9), h, 6, 2); t.translate(Math.cos(a) * d, h / 2 - 4, Math.sin(a) * d); parts.push(part(wobble(t, 1, 0.2, k, 0.2), (c, f) => (c.y > h * 0.5 ? 'bone_warm' : 'basalt'))); }
	parts.push(...parts.slice().map((g, i) => { g.computeBoundingBox(); const c = g.boundingBox.getCenter(new THREE.Vector3()); const ring = new THREE.RingGeometry(6, 12, 16, 1); ring.rotateX(-Math.PI / 2); ring.translate(c.x, 0.6, c.z); return anim(part(ring, 'foam'), 'water', 1); }));
	return merge(parts);
}
const MAW_FX = () => [
	{ type: 'surface', shader: 'vortex', pos: [0, 0.8, 0], radius: 100 },
	{ type: 'light', pos: [0, 30, 0], color: '#ff2a3a', intensity: 3, radius: 320, pulse: 0.8 },
	{ type: 'mist', pos: [0, 6, 0], inner: 60, outer: 160, color: '#b8c8d8', opacity: 0.45 },
];

export const NW_CALAMITY = [
	W('Prim_NW_BurningThroat_Main', burningThroat, THROAT_FX, { whisper: '「绿色的火，比你们的火更冷。」' }),
	W('Prim_NW_SnowCrown_Main', snowCrown, SNOW_FX, { whisper: '「冷血还在滴。」' }),
	W('Prim_NW_EmberEye_Main', emberEyeMain, EMBER_FX, { whisper: '「冰下有火，火下有眼。」' }),
	W('Prim_NW_EmberEye_Side', emberEyeSide),
	W('Prim_NW_MawAbyss_Main', mawMain, MAW_FX, { whisper: '「下来吧，这里很黑。」' }),
	W('Prim_NW_MawAbyss_Side', mawSide),
];

export const NW_CALAMITY_SCENES = [
	wonderScene('NW.BurningThroat', '灼喉', '灾厄 · 图尔兹查陨落之地', '原型：维苏威火山。绿焰之神死在火山喉咙里，岩浆从此是绿色的，烧起来比寻常的火更冷。', 1, 'Prim_NW_BurningThroat', 'ash', { ring: ['ash', 'rock', 'plains'], height: 210 }),
	wonderScene('NW.SnowCrown', '雪冠', '灾厄 · 瑞姆·沙克罗斯陨落之地', '原型：乞力马扎罗山。冰山上的白蠕虫盘死在火山口上，嘴边和眼窝里还在往下滴冷血。', 1, 'Prim_NW_SnowCrown', 'tundra', { ring: ['tundra', 'plains', 'snow'], height: 160 }),
	wonderScene('NW.EmberEye', '烬眼', '灾厄 · 阿弗姆·扎陨落之地', '原型：艾雅法拉冰盖火山。冰下的冷焰之神死在冰盖里，裂缝里烧的是青白的冷火。', 2, 'Prim_NW_EmberEye', ['snow', 'ash'], { ring: ['snow', 'tundra', 'rock'], height: 150 }),
	wonderScene('NW.MawAbyss', '吞舟渊', '灾厄 · 巴格-沙斯陨落之地', '原型：百慕大三角。漆黑者把人溺死在它自己的黑里；它死在漩涡中心，眼睛还一圈圈睁着。', 3, 'Prim_NW_MawAbyss', 'sea', { ring: ['sea', 'sea'], height: 60 }),
];
