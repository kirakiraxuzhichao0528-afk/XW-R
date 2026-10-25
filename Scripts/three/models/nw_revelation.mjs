// 天然神迹 · 启示类（地图美术重做 R-2；做法见 nw_sanctuary.mjs 开头）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker, lathe, ico, v3, taperGeo, tentacle, eye, inHex, forestRing, rockMass, scatter, tuft, segmentedBody } from './nw_common.mjs';
import { glyphSlab, crystals, floaters } from './relics.mjs';
import { wonderScene } from './nw_bounty.mjs';
import { peak } from './nw_afterglow.mjs';

const W = (name, build, fx = null, extra = {}) => ({ name, build, fx, react: 'wonder', ...extra });
const snowy = (line, a = 'granite', b = 'granite_dark') => (t, f) => (t > line + (f % 5) * 0.012 ? (f % 6 ? 'snow' : 'snow_shadow') : f % 3 ? a : b);

// ================================================================ 独角峰：马特洪峰 × 羌格纳·方恩（藏在山里的象神）
// 一座歪着的四棱尖峰（高 230，上半截雪），下半截崖面雕出一张象面：长鼻垂成一道石拱、两根獠牙、一对红眼
function hornPeak() {
	const parts = [peak(5101, 92, 230, 4, [22, 8], snowy(0.5)), peak(5102, 52, 120, 5, [6, 4], snowy(0.66), -44, 30)];
	const face = [];
	face.push(part(wobble(place(new THREE.SphereGeometry(30, 14, 10), { y: 60, z: 40, sx: 1.1, sz: 0.5 }), 1.4, 0.08, 5103, 0.3), (c, f) => (f % 3 ? 'granite' : 'granite_dark')));
	for (const s of [-1, 1]) { face.push(part(wobble(place(new THREE.SphereGeometry(16, 10, 8), { x: s * 30, y: 66, z: 34, sx: 0.5, sz: 0.9 }), 1, 0.1, 5104 + s, 0.3), 'granite_dark'), eye(s * 12, 70, 54, 4, 'glow_red', { ry: s * 0.3, lid: 'granite_dark', white: 'ink' })); }
	face.push(part(taperGeo([[0, 54, 54], [0, 34, 66], [0, 14, 70], [6, 4, 80], [14, 6, 86]], 7, 3, 20, 8), (c, f) => (f % 4 ? 'granite' : 'granite_dark')));
	for (const s of [-1, 1]) { face.push(part(taperGeo([[s * 10, 46, 56], [s * 18, 34, 72], [s * 16, 26, 86]], 3.2, 0.5, 10, 6), 'bone_warm')); }
	parts.push(merge(face));
	parts.push(...scatter(14, 5105, (x, z, i) => tuft(x, z, 6, ['moss', 'dry_grass_dark'], i), { ri: 96, avoid: (x, z) => Math.hypot(x, z) < 86 }));
	return merge(parts);
}
const HORN_FX = () => [
	{ type: 'particles', kind: 'snow', pos: [0, 0, 0], count: 150, radius: 110, height: 240, color: '#ffffff', size: 3, speed: 0.5 },
	{ type: 'light', pos: [0, 70, 80], color: '#ff4a4a', intensity: 2.6, radius: 240, pulse: 0.7 },
	{ type: 'mist', pos: [0, 120, 0], inner: 20, outer: 110, color: '#e8eef6', opacity: 0.35 },
];

// ================================================================ 天脊：珠穆朗玛峰 × 格罗斯（报信者：一颗会唱歌的红色星体，歌声让群星散开）
// 主格：最高的雪峰（高 290），峰下半埋着一颗巨大的红色星眼，四周一圈悬浮的碎岩；侧格：侧峰
function skySpineMain() {
	const parts = [peak(5201, 104, 290, 7, [14, -8], snowy(0.4)), peak(5202, 60, 160, 6, [8, 4], snowy(0.5), 52, 34), peak(5203, 56, 140, 6, [-6, 4], snowy(0.55), -58, 20)];
	const orb = part(wobble(place(new THREE.SphereGeometry(30, 20, 14), { x: 0, y: 150, z: 56 }), 1.2, 0.1, 5204, 0.3), (c, f) => (f % 7 === 0 ? 'cult_red' : 'cult_red_dark'));
	parts.push(orb, eye(0, 150, 84, 15, 'glow_red', { lid: 'ink', white: 'glow_pink', slit: false }));
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2; parts.push(part(taperGeo([[Math.cos(a) * 28, 150 + Math.sin(a) * 28, 56], [Math.cos(a) * 44, 150 + Math.sin(a) * 44, 50], [Math.cos(a) * 54, 150 + Math.sin(a) * 52, 42]], 3, 0.5, 8, 5), 'glow_red')); }
	parts.push(floaters(80, 120, 230, 14, 5205, 'granite_dark', 'glow_red'));
	return merge(parts);
}
function skySpineSide() {
	const r = rng(5210);
	return merge([peak(5211, 90, 180, 7, [r.range(-10, 10), r.range(-10, 10)], snowy(0.45)), peak(5212, 50, 110, 6, [4, 4], snowy(0.55), 50, -30)]);
}
const SKY_FX = () => [
	{ type: 'light', pos: [0, 150, 110], color: '#ff3a4a', intensity: 4, radius: 400, pulse: 0.5 },
	{ type: 'particles', kind: 'snow', pos: [0, 0, 0], count: 200, radius: 130, height: 300, color: '#ffffff', size: 3, speed: 0.6 },
	{ type: 'particles', kind: 'fireflies', pos: [0, 100, 56], count: 40, radius: 70, height: 100, color: '#ff6a7a', size: 4 },
	{ type: 'mist', pos: [0, 90, 0], inner: 60, outer: 160, color: '#f0f2f8', opacity: 0.3 },
];

// ================================================================ 断阶：巨人堤 × 伊索格塔（深渊里的那个东西，被关在深坑底下）
// 主格：一片六棱玄武石柱，朝海（+X）一级级降进水里；石柱中间塌出一个深坑，坑底透紫光，几条触须从坑里伸出来；侧格：石柱
function stepsField(seed, pit) {
	const r = rng(seed);
	const parts = [];
	const sp = 15, rr = 8.4;
	for (let j = -7; j <= 7; j++) {
		for (let i = -8; i <= 8; i++) {
			const x = i * sp + (j % 2 ? sp / 2 : 0), z = j * sp * 0.866;
			if (!inHex(x, z, 96)) { continue; }
			const d = Math.hypot(x, z);
			if (pit && d < 22) { continue; }
			const u = (x + 96) / 192;
			let h = 46 * (1 - u) ** 1.2 - 22 * Math.max(0, u - 0.6) / 0.4 + r.range(-3, 3);
			if (pit) { h += Math.max(0, 30 - d) * 0.4; }
			const bottom = -60;
			const col = new THREE.CylinderGeometry(rr, rr, h - bottom, 6, 1, false, Math.PI / 6);
			place(col, { x, y: (h + bottom) / 2, z });
			parts.push(part(col, (c) => (c.y > h - 0.5 ? (r() < 0.3 ? 'rock_ash' : 'basalt') : r() < 0.5 ? 'basalt' : 'ink_light')));
		}
	}
	return parts;
}
function brokenStepsMain() {
	const parts = stepsField(5301, true);
	parts.push(anim(part(place(new THREE.CircleGeometry(22, 20), { y: -20, rx: -Math.PI / 2 }), 'ink'), 'ichor', 0.4));
	for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2; for (const g of tentacle([[Math.cos(a) * 10, -20, Math.sin(a) * 10], [Math.cos(a) * 20, 20, Math.sin(a) * 20], [Math.cos(a) * 34, 46, Math.sin(a) * 34], [Math.cos(a) * 44, 40, Math.sin(a) * 44]], 4, 0.6, 'violet_dark', 'flesh', 'glow_violet')) { parts.push(anim(g, 'tentacle', (x, y) => THREE.MathUtils.clamp((y + 20) / 60, 0, 1))); } }
	parts.push(eye(0, -10, 0, 10, 'glow_violet', { rx: -Math.PI / 2, lid: 'ink', white: 'violet_dark' }));
	return merge(parts);
}
const STEPS_FX = () => [
	{ type: 'light', pos: [0, 10, 0], color: '#9a5aff', intensity: 3.4, radius: 260, pulse: 0.6 },
	{ type: 'particles', kind: 'spores', pos: [0, -10, 0], count: 60, radius: 30, height: 120, color: '#c8a0ff', color2: '#5a2a9a', size: 3.5, speed: 0.6 },
	{ type: 'mist', pos: [40, 4, 0], inner: 30, outer: 120, color: '#c8d0e0', opacity: 0.3 },
];

// ================================================================ 针林：贝马拉哈石林 × 格拉基（背上长满刺的湖中神，刺扎进人就成了它的仆从）
// 一整格密密的灰色石灰岩尖针（高 60 ~ 130），其中一些是骨白的长刺、尖上发青光；针林中央半埋着一个椭圆的肉身，背上的刺最长
function needleWood() {
	const r = rng(5401);
	const parts = [];
	const pts = [];
	while (pts.length < 52) {
		const a = r() * Math.PI * 2, d = 94 * Math.sqrt(r()), x = Math.cos(a) * d, z = Math.sin(a) * d;
		if (!inHex(x, z, 94) || Math.hypot(x, z) < 26 || pts.some(([px, pz]) => (x - px) ** 2 + (z - pz) ** 2 < 13 * 13)) { continue; }
		pts.push([x, z]);
	}
	pts.forEach(([x, z], k) => {
		const h = (1 - Math.hypot(x, z) / 140) * r.range(60, 120) + 14, rr = r.range(6, 10);
		const spine = k % 6 === 0;
		const g = new THREE.ConeGeometry(spine ? rr * 0.5 : rr, h, spine ? 6 : 4 + (k % 2), 4);
		g.translate(x, h / 2 - 3, z);
		parts.push(part(wobble(g, spine ? 0.3 : 1.2, 0.2, 5401 + k, 0.1), (c, f) => (spine ? (c.y > h * 0.85 ? 'glow_teal' : 'bone_warm') : f % 3 ? 'karst' : 'karst_dark')));
	});
	parts.push(anim(part(wobble(place(new THREE.SphereGeometry(24, 16, 12), { y: 4, sx: 1.3, sy: 0.6 }), 1.6, 0.1, 5402, 0.3), (c, f) => (f % 5 ? 'flesh_dark' : 'violet')), 'ichor', 0.4));
	for (let k = 0; k < 14; k++) { const a = r() * Math.PI * 2, d = r.range(4, 20), h = r.range(50, 110); parts.push(part(beam([Math.cos(a) * d, 10, Math.sin(a) * d * 0.7], [Math.cos(a) * d * 1.6, 10 + h, Math.sin(a) * d * 1.2], 1.6, 1.6), 'bone_warm'), part(place(ico(1.6, 0), { x: Math.cos(a) * d * 1.6, y: 10 + h, z: Math.sin(a) * d * 1.2 }), 'glow_teal')); }
	parts.push(eye(0, 12, 22, 5, 'glow_teal', { lid: 'flesh_dark' }));
	parts.push(...scatter(12, 5403, (x, z, i) => anim(part(wobble(place(ico(r.range(5, 8), 1), { x, y: 2, z, sy: 0.6 }), 0.8, 0.2, i, 0.3), i % 2 ? 'jungle' : 'karst_green'), 'foliage', 0.3), { ri: 92, avoid: (x, z) => Math.hypot(x, z) < 30 }));
	return merge(parts);
}
const NEEDLE_FX = () => [
	{ type: 'light', pos: [0, 40, 20], color: '#4fd8bd', intensity: 3, radius: 280, pulse: 0.9 },
	{ type: 'particles', kind: 'motes', pos: [0, 10, 0], count: 60, radius: 80, height: 100, color: '#9ff5e0', size: 3 },
	{ type: 'mist', pos: [0, 6, 0], inner: 20, outer: 110, color: '#c8e8e0', opacity: 0.35 },
];

// ================================================================ 彩脊：张掖丹霞 × 伊欧德（闪耀的猎手：一团会发光的形体）
// 主格：一道道彩色条纹的山脊（高 80，红、橙、黄、乳白相间），脊间立着一具发光的晶壳——猎手蜕下的光；侧格：宽矮的条纹丘包
function stripedRidge(seed, len, h, w, x, z, ry) {
	const g = new THREE.CylinderGeometry(w * 0.2, w, h, 10, 8);
	g.scale(len / w, 1, 1);
	g.rotateY(ry);
	wobble(g, 3, 0.04, seed, 0.2);
	g.translate(x, h / 2 - 4, z);
	const bands = ['danxia_red', 'danxia_orange', 'danxia_yellow', 'danxia_red', 'danxia_cream', 'danxia_orange'];
	return part(g, (c) => bands[((Math.floor((c.y + 4) / 9) % bands.length) + bands.length) % bands.length]);
}
function paintedMain() {
	const parts = [stripedRidge(5501, 150, 80, 34, -10, -30, 0.3), stripedRidge(5502, 120, 60, 30, 20, 30, -0.2), stripedRidge(5503, 90, 44, 26, -50, 50, 0.6)];
	parts.push(crystals(10, 6, 0, 46, 'glow_pink', 5504, 7, 'violet'));
	parts.push(part(wobble(place(new THREE.SphereGeometry(12, 12, 10), { x: 10, y: 34, z: 0, sy: 1.6 }), 1, 0.2, 5505, 0.3), 'glow_violet'));
	return merge(parts);
}
function paintedSide() {
	const r = rng(5510);
	return merge([stripedRidge(5511, 120, 50, 28, 0, -20, r() * 3), stripedRidge(5512, 90, 36, 24, -30, 40, r() * 3), stripedRidge(5513, 80, 30, 22, 40, 30, r() * 3)]);
}
const PAINTED_FX = () => [
	{ type: 'light', pos: [10, 50, 0], color: '#ff7ab8', intensity: 3.2, radius: 300, pulse: 1.1 },
	{ type: 'particles', kind: 'fireflies', pos: [10, 0, 0], count: 70, radius: 70, height: 80, color: '#ff9ad8', size: 4 },
];

// ================================================================ 潮刻峡：吕瑟峡湾 · 布道石 × 佐斯·奥莫格（克苏鲁之子，被封在海底）
// 主格：灰色花岗岩崖（高 140，横纹一道道），崖顶一块悬向海面（+X）的方形平台石；平台下的崖面里雕着一颗爬行兽的头，脸边一圈触须、青光的眼；侧格：灰崖
function tideScarMain() {
	const parts = [rockMass([[90, -6], [82, 40], [70, 90], [52, 126], [30, 138], [0.01, 140]], { seed: 5601, seg: 24, amp: 5, x: -24, colorOf: (t, f) => (Math.floor(t * 14) % 2 ? 'granite' : 'granite_dark') })];
	parts.push(part(wobble(place(new THREE.BoxGeometry(56, 24, 48, 2, 2, 2), { x: 34, y: 128 }), 1.2, 0.2, 5602, 0.2), (c) => (c.y > 138 ? 'granite_light' : 'granite')), part(place(new THREE.BoxGeometry(54, 1.2, 46), { x: 34, y: 140.6 }), 'sod'));
	const head = merge([part(wobble(place(new THREE.SphereGeometry(22, 14, 10), { sx: 0.7, sz: 1.2 }), 1.2, 0.1, 5603, 0.3), (c, f) => (f % 3 ? 'teal_dark' : 'granite_dark')), part(place(new THREE.BoxGeometry(30, 10, 30), { y: -16, x: 6 }), 'teal_dark')]);
	head.translate(40, 70, 0);
	parts.push(head, eye(54, 76, 10, 4, 'glow_teal', { ry: Math.PI / 2, lid: 'ink' }), eye(54, 76, -10, 4, 'glow_teal', { ry: Math.PI / 2, lid: 'ink' }));
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI - Math.PI / 2; for (const g of tentacle([[52, 60 + Math.sin(a) * 10, Math.cos(a) * 14], [62, 40 + Math.sin(a) * 12, Math.cos(a) * 22], [70, 12, Math.cos(a) * 28], [80, -2, Math.cos(a) * 30]], 3, 0.6, 'teal_dark', 'teal', 'glow_teal')) { parts.push(anim(g, 'tentacle', (x, y) => THREE.MathUtils.clamp((60 - y) / 60, 0, 1))); } }
	return merge(parts);
}
function tideScarSide() {
	return merge([rockMass([[86, -6], [76, 40], [60, 84], [34, 104], [0.01, 108]], { seed: 5610, seg: 20, amp: 5, x: -20, colorOf: (t, f) => (Math.floor(t * 12) % 2 ? 'granite' : 'granite_dark') })]);
}
const TIDE_FX = () => [
	{ type: 'light', pos: [70, 76, 0], color: '#4fd8bd', intensity: 3, radius: 260, pulse: 0.7 },
	{ type: 'mist', pos: [40, 6, 0], inner: 30, outer: 140, color: '#c8dce0', opacity: 0.45 },
];

export const NW_REVELATION = [
	W('Prim_NW_HornPeak_Main', hornPeak, HORN_FX, { whisper: '「山里那位，还在等供品。」' }),
	W('Prim_NW_SkySpine_Main', skySpineMain, SKY_FX, { whisper: '「它在唱。星星在散开。」' }),
	W('Prim_NW_SkySpine_Side', skySpineSide),
	W('Prim_NW_BrokenSteps_Main', brokenStepsMain, STEPS_FX, { whisper: '「坑底下的，还没死透。」' }),
	W('Prim_NW_BrokenSteps_Side', () => merge(stepsField(5310, false))),
	W('Prim_NW_NeedleWood_Main', needleWood, NEEDLE_FX, { whisper: '「被刺扎过的，都成了它的人。」' }),
	W('Prim_NW_PaintedRidge_Main', paintedMain, PAINTED_FX, { whisper: '「光还在找它的猎物。」' }),
	W('Prim_NW_PaintedRidge_Side', paintedSide),
	W('Prim_NW_TideScar_Main', tideScarMain, TIDE_FX, { whisper: '「父亲在梦里叫它。」' }),
	W('Prim_NW_TideScar_Side', tideScarSide),
];

export const NW_REVELATION_SCENES = [
	wonderScene('NW.HornPeak', '独角峰', '启示 · 羌格纳·方恩陨落之地', '原型：马特洪峰。藏在山里的象神死后，崖面上还留着它的脸、长鼻和獠牙。', 1, 'Prim_NW_HornPeak', 'snow', { ring: ['snow', 'tundra', 'rock'], height: 230 }),
	wonderScene('NW.SkySpine', '天脊', '启示 · 格罗斯陨落之地', '原型：珠穆朗玛峰。报信者是一颗会唱歌的红色星体，坠下来埋进了最高的山。', 3, 'Prim_NW_SkySpine', 'snow', { ring: ['snow', 'rock', 'tundra'], height: 290 }),
	wonderScene('NW.BrokenSteps', '断阶', '启示 · 伊索格塔陨落之地', '原型：巨人堤。石柱中间塌出一个深坑，被封在坑底的东西死了，触须还伸在外面。', 2, 'Prim_NW_BrokenSteps', 'rock', { ring: ['sea', 'grass', 'sea'], height: 80, rot: [0, 0] }),
	wonderScene('NW.NeedleWood', '针林', '启示 · 格拉基陨落之地', '原型：贝马拉哈石林。湖中神背上的刺，扎进人就把人变成它的仆从；它死在针林中央，刺还在发光。', 1, 'Prim_NW_NeedleWood', 'jungle', { ring: ['jungle', 'forest'], height: 120 }),
	wonderScene('NW.PaintedRidge', '彩脊', '启示 · 伊欧德陨落之地', '原型：张掖丹霞。闪耀的猎手死在彩色的山脊之间，蜕下的光凝成了晶壳。', 3, 'Prim_NW_PaintedRidge', 'plains', { ring: ['plains', 'sand', 'grass'], height: 90 }),
	wonderScene('NW.TideScar', '潮刻峡', '启示 · 佐斯·奥莫格陨落之地', '原型：吕瑟峡湾（布道石）。克苏鲁之子被封在海底，死后一颗头卡在崖里，眼睛还望着海。', 3, 'Prim_NW_TideScar', 'rock', { ring: ['sea', 'forest', 'sea'], height: 150, rot: [0, 0, 0] }),
];
