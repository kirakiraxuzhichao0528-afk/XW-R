// 天然神迹 · 庇护类（地图美术重做 R-2）：每个神迹 = 现实原型 + 一位死去的外神 / 旧日（神陨落之地，神死而不僵、还在散发特质）。
// 做法照眠眼湖网页样张（RawAssets/UIProto/wonder.html）：几何（顶点色 + 动画标记）+ 效果描述（灯、粒子、雾、特殊着色面、低语）。
// 坐标：格心为原点、格子顶面 y = 0；尖顶六边形外接 115.47、内切 100。多格的神迹每格一件（第一件给离中心最近那格）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, tentacle, glyphSlab, ribCage, crystals, floaters, figure } from './relics.mjs';
import { cbox } from './detail.mjs';
import { inHex, forestRing, rockMass, scatter, tuft, reedClump, deadTree, coral, segmentedBody, petrified, capPiece, skirtPiece } from './nw_common.mjs';

// ================================================================ 眠眼湖
// 原型：采蒂纳河源头（克罗地亚「地球之眼」，喀斯特深泉）。死去的神：乌波·萨斯拉（无生之源：地底的原生质，地上一切生命的原型从它分出，守着旧神石板）。
// 泉眼是它没闭上的眼睛：着色器画的眼（跟着人看、点击时收缩并推出一圈光），浅滩下原生质触须在扭，岸边三块旧神石板刻文发红光，两根半埋肋骨，眼周一圈林子；
// 瞳孔里升起孢子、林间萤火、贴水的雾、泉眼一盏青光
const EYE_R = 78;
function sleepEye() {
	const parts = [];
	// 岸：骨白沙唇（压扁的环）+ 往外一圈苔地
	const lip = new THREE.TorusGeometry(EYE_R + 3, 5, 8, 96);
	lip.rotateX(-Math.PI / 2); lip.scale(1, 0.35, 1); lip.translate(0, 1.2, 0);
	parts.push(part(lip, 'bone_warm'));
	const bank = new THREE.RingGeometry(EYE_R + 6, 112, 64, 2);
	bank.rotateX(-Math.PI / 2); bank.translate(0, 0.3, 0);
	parts.push(part(bank, (c, f) => (f % 5 ? 'moss_dark' : 'moss')));
	// 原生质触须：从眼底伸到浅滩下，慢慢扭（盖在半透明水面下）
	for (let i = 0; i < 7; i++) {
		const a0 = i / 7 * Math.PI * 2 + 0.3, pts = [];
		for (let k = 0; k <= 8; k++) { const t = k / 8, rr = 44 + t * 30, a = a0 + Math.sin(t * 3 + i) * 0.35; pts.push([Math.cos(a) * rr, 0.8 + Math.sin(t * Math.PI) * 1.2, Math.sin(a) * rr]); }
		for (const g of tentacle(pts, 2.6 - i * 0.12, 0.5, 'violet', 'flesh', null)) { parts.push(anim(g, 'tentacle', (x, y, z) => THREE.MathUtils.clamp((Math.hypot(x, z) - 44) / 30, 0, 1))); }
	}
	// 旧神石板：半埋在岸边，刻文发祭红的光
	[[-1.0, 0.2], [2.1, -0.16], [3.6, 0.12]].forEach(([a, lean], i) => { parts.push(glyphSlab(Math.cos(a) * 92, Math.sin(a) * 92, 22, 34, { ry: -a - Math.PI / 2, lean, y: -2, stone: 'ink_light', glow: 'glow_red', seed: 7 + i * 31 })); });
	// 遗骸点缀：两根半埋的肋骨
	for (const [a, s] of [[0.9, 1], [1.35, 0.8]]) {
		const rib = new THREE.TorusGeometry(26 * s, 2.4, 6, 20, Math.PI * 0.85);
		rib.rotateY(-a + Math.PI / 2); rib.rotateZ(0.15); rib.translate(Math.cos(a) * 98, 0, Math.sin(a) * 98);
		parts.push(part(rib, 'bone_warm'));
	}
	// 眼周一圈林子（让开石板）
	const slabs = [-1.0 + Math.PI * 2, 2.1, 3.6];
	parts.push(forestRing(70, 90, 120, 5, { skip: (a) => slabs.some((s) => Math.abs(((a - s + Math.PI * 3) % (Math.PI * 2)) - Math.PI) < 0.25) }));
	parts.push(marker('motes', 0, 4, 0));
	return merge(parts);
}

const SLEEP_EYE_FX = () => [
	{ type: 'surface', shader: 'eye', pos: [0, 0.4, 0], radius: EYE_R },
	{ type: 'surface', shader: 'veil', pos: [0, 3.2, 0], radius: EYE_R, shallow: '#2fb7a4' },
	{ type: 'light', pos: [0, 46, 0], color: '#4fd8bd', intensity: 3, radius: 420, pulse: 1.3 },
	{ type: 'particles', kind: 'spores', pos: [0, 0, 0], count: 260, radius: 70, height: 220, color: '#4dffd9', color2: '#9e6bff', size: 5, speed: 1 },
	{ type: 'particles', kind: 'fireflies', pos: [0, 0, 0], count: 50, radius: 125, height: 90, color: '#ffbf4d', size: 5 },
	{ type: 'mist', pos: [0, 6, 0], inner: 20, outer: 110, color: '#c0f2ea', opacity: 0.35 },
];

export const NW_SANCTUARY = [
	{ name: 'Prim_NW_SleepEyeLake_Main', build: sleepEye, fx: SLEEP_EYE_FX, react: 'wonder', whisper: '「……谁在看着源头？」' },
];

// 展示页的场景（一个神迹一组格子；ground 是格子地表）
export const NW_SANCTUARY_SCENES = [
	{ id: 'NW.SleepEyeLake', label: '眠眼湖', sub: '庇护 · 乌波·萨斯拉陨落之地', text: '原型：采蒂纳河源头（克罗地亚「地球之眼」）。乌波·萨斯拉是「无生之源」，地上一切生命的原型都从它那团原生质里分出来；犹格把它消灭在地底，泉眼就是它没闭上的眼睛，眼底还沉着它守了亿万年的旧神石板。点它会醒。', height: 120,
		tiles: [{ q: 0, r: 0, ground: 'forest', models: [{ name: 'Prim_NW_SleepEyeLake_Main' }] }], ring: ['grass', 'forest', 'forest', 'grass'] },
];
