// 四类样例（2026-10-25 用户：神迹、构筑神迹、建筑、装饰各先出一套例子看）。不进导出清单（build_models 只导 MODELS），只在 gallery.html 里看；
// 定稿后各自拆成正式模型（名字照 MapModels.csv / WonderLook.csv / MapDecor.csv）。建筑哥特为主、西洋风辅助（gothic.mjs）。
import { THREE, part, place, merge, wobble, beam, rng, anim } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye, tentacle, glyphSlab, ribCage, crystals, runeRing, floaters } from './relics.mjs';
import { hexBase, candle, sigil, skulls, flag } from './arch.mjs';
import { cbox, masonry, roundMasonry, stoneWall, timberWall, roof, conicalRoof, windowAt, plankDoor, chimney, lanternPost, stoneSteps, fineColumn, barrel, crate, sack, pot, clutter } from './detail.mjs';
import { AT, ROT, archedWall, archedBlock, pinnacle, spire, buttress, flyingButtress, roseWindow, crenellation, turret, townhouse, dome, bunting, tree, gargoyle } from './gothic.mjs';

const R = 88;
// 尖顶六边形（角朝 ±Z）里：到 6 条边的距离都小于内切半径 ri
const inHex = (x, z, ri) => { for (let i = 0; i < 6; i++) { const a = (i * 60 + 30) * Math.PI / 180; if (x * Math.sin(a) + z * Math.cos(a) > ri) { return false; } } return true; };
const cobbles = (seed, cols = ['granite', 'granite_dark', 'ink_light'], rad = 84, size = 6) => {
	const r = rng(seed); const parts = []; const step = size * 1.08;
	for (let j = -16; j <= 16; j++) { for (let i = -16; i <= 16; i++) { const x = i * step + (j % 2 ? step / 2 : 0), z = j * step; if (!inHex(x, z, rad * 0.9)) { continue; } parts.push(cbox(size * r.range(0.8, 0.95), 0.6, size * r.range(0.8, 0.95), cols[Math.floor(r() * cols.length)], { x, y: 3, z, ry: r.range(-0.08, 0.08), b: 0.22 })); } }
	return merge(parts);
};

// ================================================================ 建筑：三块街区（挨着摆、勾高低差看天际线）

// 内城：后排中间是王座大厅（哥特城堡宫：石砌大厅、尖拱窗、陡红顶，两座圆塔楼、正中一座尖塔钟楼），
// 前左旧日方尖碑（哥特式集市十字碑：石柱 + 小尖塔 + 红眼），前右与外圈一圈 2 ~ 4 层的木骨街屋，街上灯与彩旗
function exampleCityBlock() {
	const parts = [hexBase(R, 3, 'granite_dark', 'ink'), cobbles(2001)];
	// 王座大厅
	const hall = merge([
		masonry(40, 6, 24, { cols: ['granite', 'granite_dark'], mortar: 'ink', course: 3, block: 6, seed: 2002, top: 'granite_dark' }),
		AT(archedBlock(40, 20, 24, 6, 3, { type: 'pointed', col: 'bone_warm', back: 'glow_gold', trim: 'granite_dark', mullion: true, ah: 13, ay: 3 }), 0, 6, 0),
		AT(roof(40, 24, 18, 26, { kind: 'tile', cols: ['cult_red', 'cult_red_dark'], over: 1.6, gableCol: 'bone_warm', ridge: 'gold', seed: 2003 }).rotateY(Math.PI / 2), 0, 0, 0),
		roseWindow(0, 18, 12.4, 4.6, { glow: 'glow_red' }),
		plankDoor(0, 12, 6, 9, { y: 6 }),
		stoneSteps(14, 3, 2, 2.4, 12.8, { cols: ['granite', 'granite_dark'] }),
		turret(-22, -6, 46, 6, { seed: 2004 }), turret(22, -6, 40, 5.4, { seed: 2005 }),
	]);
	for (const x of [-14, -5, 5, 14]) { hall.merge?.(); }
	const belfry = merge([masonry(10, 50, 10, { cols: ['bone_warm', 'marble_shade', 'granite'], course: 4, block: 5, seed: 2006 }), AT(archedBlock(10, 10, 10, 1, 1, { type: 'pointed', col: 'bone_warm', back: 'glow_gold', trim: 'gold' }), 0, 50, 0), cbox(12, 1.4, 12, 'granite_dark', { y: 60, b: 0.3 }), spire(0, 61, 0, 30, 6, { col: 'cult_red_dark', band: 'gold', glowTip: 'glow_red' })]);
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { belfry.merge?.(); parts.push(pinnacle(sx * 5.6, 3 + 60 + 6 + 1.4, -40 + sz * 5.6, 9)); }
	parts.push(AT(hall, 0, 3, -36), AT(belfry, 0, 3 + 6 + 20, -46));
	for (const [x, z] of [[-14, -22], [14, -22]]) { parts.push(gargoyle(x, 3 + 26, z + 1.6, 1.2)); }
	for (const x of [-30, 30]) { parts.push(flag(x, -18, 30, { y: 3, w: 8 })); }
	// 方尖碑（集市十字碑）
	const cross = merge([stoneSteps(14, 3, 1.4, 2, -7, { cols: ['granite', 'granite_dark'] }), cbox(5, 22, 5, 'granite', { y: 4.2, b: 0.4 }), archedBlock(7, 8, 7, 1, 1, { type: 'pointed', col: 'bone_warm', back: 'glow_red', trim: 'gold', aw: 3 }).translate(0, 26, 0), pinnacle(0, 34, 0, 18, { col: 'bone_warm', cap: 'cult_red_dark' }), eye(0, 30, 3.8, 1.6, 'glow_red'), ...[0, 1, 2, 3].map((k) => candle(Math.cos(k * 1.57) * 6, 4.2, Math.sin(k * 1.57) * 6, 2))]);
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { cross.merge?.(); }
	parts.push(AT(cross, -36, 3, 26));
	// 街屋
	const houses = [[30, 24, 3, 0, 0.0], [44, 8, 2, 1, -0.5], [46, 36, 4, 2, -0.3], [18, 50, 2, 3, 0.1], [-6, 58, 3, 4, 0.0], [-58, 6, 2, 5, 0.6], [-56, 30, 4, 6, 0.4], [-48, -18, 3, 7, 0.8], [54, -20, 3, 8, -0.8], [-24, 50, 2, 9, 0.2]];
	for (const [x, z, fl, i, ry] of houses) { parts.push(townhouse(i % 3 === 0 ? 11 : 9, 11, fl, { seed: 2100 + i, shop: i % 2 === 0, ry, x, z, y: 3 })); }
	for (const [x, z] of [[8, 14], [-10, 34], [30, -4]]) { parts.push(lanternPost(x, 3, z, 13)); }
	parts.push(bunting([-26, 22, 40], [12, 24, 52], 12), bunting([22, 26, 24], [44, 22, 6], 9));
	parts.push(clutter(4, 30, 5, 2201, { y: 3 }), tree(-16, 8, 26, { seed: 2202, y: 3 }));
	return merge(parts);
}

// 圣所：深色石地上一圈发光祭阵，后排一座哥特大教堂（双塔西立面、尖塔、玫瑰窗、侧廊飞扶壁、暗紫石板陡顶、滴水兽），
// 前面一片墓园（墓碑、十字、烛）和一棵枯红树
function exampleHolyBlock() {
	const parts = [hexBase(R, 3, 'ink_light', 'ink'), cobbles(2301, ['ink_light', 'ink', 'granite_dark'])];
	parts.push(part(place(new THREE.TorusGeometry(30, 0.7, 3, 40), { y: 3.7, z: 28, rx: Math.PI / 2 }), 'glow_red'));
	for (let k = 0; k < 5; k++) { const a0 = (k / 5) * Math.PI * 2, a1 = ((k + 2) / 5) * Math.PI * 2; parts.push(part(beam([Math.sin(a0) * 30, 3.7, 28 + Math.cos(a0) * 30], [Math.sin(a1) * 30, 3.7, 28 + Math.cos(a1) * 30], 1, 0.3), 'glow_red')); }
	const c = [];
	c.push(AT(archedBlock(22, 34, 56, 1, 6, { type: 'lancet', col: 'granite', back: 'glow_teal', trim: 'granite_dark', mullion: true, aw: 4, ah: 22, ay: 6 }), 0, 0, -10));
	c.push(AT(roof(22, 56, 24, 34, { kind: 'tile', cols: ['violet_dark', 'ink_light'], over: 1.4, gableCol: 'granite', ridge: 'gold', seed: 2302 }), 0, 0, -10));
	for (const s of [-1, 1]) {
		c.push(AT(archedBlock(10, 16, 52, 1, 6, { type: 'pointed', col: 'granite_dark', back: 'glow_teal', mullion: true, aw: 4, ah: 10, ay: 3 }), s * 16, 0, -12));
		for (let k = 0; k < 6; k++) {
			const z = -34 + k * 9;
			c.push(buttress(s * 24, z, 22, 6, { ry: s > 0 ? Math.PI / 2 : -Math.PI / 2, col: 'granite', cap: 'granite_dark' }));
			c.push(flyingButtress([s * 25, 26, z], [s * 11.6, 32, z], { col: 'granite' }));
		}
		c.push(cbox(10, 0.8, 52, 'violet_dark', { x: s * 16, y: 16, z: -12, b: 0.2 }));
	}
	const west = merge([
		archedWall(30, 46, 4, 3, 6, 20, { type: 'pointed', col: 'granite', back: 'ink', trim: 'granite_dark', ay: 0 }),
		roseWindow(0, 30, 2.2, 7, { glow: 'glow_teal' }),
		...[-10, 0, 10].map((x) => plankDoor(x, 1.6, 4.6, 12, { wood: 'ink' })),
	]);
	c.push(AT(west, 0, 0, 19));
	for (const s of [-1, 1]) {
		c.push(masonry(13, 64, 13, { x: s * 19, z: 15, cols: ['granite', 'granite_dark', 'ink_light'], mortar: 'ink', course: 4, block: 5, seed: 2303 + s }));
		for (const y of [22, 38]) { c.push(archedWall(9, 12, 0.8, 2, 2.6, 10, { type: 'lancet', col: 'granite', back: 'glow_teal', y, x: s * 19, z: 21.7, mullion: false })); }
		c.push(AT(archedBlock(13, 12, 13, 2, 2, { type: 'pointed', col: 'granite', back: 'glow_gold', trim: 'gold' }), s * 19, 64, 15));
		c.push(spire(s * 19, 76, 15, 42, 7.2, { col: 'violet_dark', band: 'ink_light', glowTip: 'glow_teal' }));
		for (const [dx, dz] of [[-6, -6], [6, -6], [-6, 6], [6, 6]]) { c.push(pinnacle(s * 19 + dx, 76, 15 + dz, 12)); }
		c.push(gargoyle(s * 25, 62, 21.6, 1.3, s * 0.4));
	}
	c.push(eye(0, 52, 21.4, 3.4, 'glow_teal'), spire(0, 58, -40, 30, 4, { col: 'violet_dark', band: 'gold' }));
	const cath = merge(c);
	parts.push(AT(cath, 0, 3, -26));
	const r = rng(2304);
	for (let k = 0; k < 14; k++) {
		const x = -56 + (k % 7) * 9 + r.range(-2, 2), z = 40 + Math.floor(k / 7) * 12 + r.range(-2, 2);
		if (k % 3 === 0) { parts.push(cbox(1, 7, 1, 'granite', { x, y: 3, z, rz: r.range(-0.2, 0.2), b: 0.2 }), cbox(4.6, 1, 1, 'granite', { x, y: 7.6, z, b: 0.2 })); }
		else { parts.push(cbox(3.4, 5, 1, 'granite', { x, y: 3, z, rz: r.range(-0.15, 0.15), b: 0.3 }), part(place(new THREE.CylinderGeometry(1.7, 1.7, 1, 8, 1, false, 0, Math.PI), { x, y: 8, z, rx: Math.PI / 2, rz: Math.PI / 2 }), 'granite')); }
		if (k % 4 === 1) { parts.push(candle(x + 2, 3, z + 1.4, 1.6)); }
	}
	parts.push(tree(46, 46, 34, { crown: ['cult_red', 'cult_red_dark', 'flesh_dark'], trunk: 'ink', seed: 2305, y: 3 }), skulls(44, 30, 3, 3, 1.6, 2306), lanternPost(30, 3, 52, 14), lanternPost(-30, 3, 26, 14));
	return merge(parts);
}

// 秘学院：法师塔（卷轴库）—— 高圆塔层层收、顶上铜绿观星穹顶与环绕的发光星环，旁边学院（贤者学院：哥特回廊方庭、尖拱拱廊、
// 中庭一株紫光晶树），悬浮的发光石
function exampleArcaneBlock() {
	const parts = [hexBase(R, 3, 'ink_light', 'ink'), cobbles(2401, ['bone_warm', 'marble_shade', 'granite'])];
	parts.push(turret(-30, -28, 74, 9, { seed: 2402, roofCols: ['violet', 'violet_dark'], roofH: 0.01, flagOn: false, win: 'glow_violet' }));
	parts.push(dome(10, 3 + 76, { col: 'copper_green', ribs: 'gold', drum: 'bone_warm', drumH: 5, win: 'glow_violet' }).translate(-30, 0, -28));
	parts.push(part(place(new THREE.TorusGeometry(16, 0.5, 3, 40), { x: -30, y: 96, z: -28, rx: 1.2, rz: 0.3 }), 'glow_violet'), part(place(new THREE.TorusGeometry(19, 0.35, 3, 40), { x: -30, y: 92, z: -28, rx: 1.9, rz: -0.4 }), 'gold'));
	for (let k = 0; k < 3; k++) { parts.push(turret(-30 + [12, -11, 2][k], -28 + [6, 8, -12][k], [40, 32, 50][k], [4, 3.6, 3.4][k], { seed: 2410 + k, roofCols: ['violet', 'violet_dark'], flagOn: k === 2, win: 'glow_violet' })); }
	const cl = [];
	for (const [x, z, w, d, ry] of [[24, -30, 44, 10, 0], [24, 6, 44, 10, 0], [7, -12, 26, 10, Math.PI / 2], [41, -12, 26, 10, Math.PI / 2]]) {
		const wing = merge([archedWall(w, 12, 1.6, Math.round(w / 6), 3.6, 9, { type: 'pointed', col: 'bone_warm', back: 'ink', trim: 'granite_dark', z: d / 2 - 0.8 }), cbox(w, 12, d - 2, 'bone_warm', { z: -1, b: 0.3 }), archedWall(w, 10, 1.6, Math.round(w / 6), 2.4, 7, { type: 'lancet', col: 'bone_warm', back: 'glow_violet', y: 12, z: d / 2 - 0.8, mullion: true }), cbox(w, 10, d - 2, 'bone_warm', { y: 12, z: -1, b: 0.3 }), AT(roof(d, w, 9, 22, { kind: 'shingle', cols: ['violet_dark', 'ink_light'], over: 1.4, gableCol: 'bone_warm', seed: x + z }).rotateY(Math.PI / 2), 0, 0, 0)]);
		cl.push(ROT(wing, ry, x, z));
	}
	parts.push(AT(merge(cl), 0, 3, 0));
	parts.push(crystals(24, 3, -12, 14, 'glow_violet', 2420, 7, 'violet_dark'), runeRing(8, 3.5, 12, 'glow_violet', 2));
	parts.push(floaters(26, 34, 52, 7, 2421, 'ink_light', 'glow_violet').translate(-8, 0, 30));
	parts.push(townhouse(10, 10, 3, { seed: 2430, x: -52, z: 30, y: 3, ry: 0.5 }), townhouse(9, 10, 2, { seed: 2431, x: -30, z: 50, y: 3, ry: 0.2 }), townhouse(11, 11, 3, { seed: 2432, x: 50, z: 40, y: 3, ry: -0.4 }));
	parts.push(lanternPost(0, 3, 34, 13), tree(18, 52, 24, { crown: ['violet', 'violet_dark', 'cult_red_dark'], seed: 2433, y: 3 }));
	return merge(parts);
}

// ================================================================ 天然神迹

// 眠眼湖（采蒂纳河源头「地球之眼」× 乌波·萨斯拉）：一格的泉眼画成一只睁着的眼 —— 外圈青绿浅滩（水，会流光）、角膜缘深蓝、
// 虹膜一条条放射纤维、瞳孔墨黑里撒紫色星点；浅滩下原生质触须在扭，岸边三块旧神石板刻文发红光、两根半埋肋骨，眼周一圈林子
function exampleSleepEye() {
	const r = rng(2501);
	const parts = [];
	const rim = lathe([[94, -2], [90, 6], [84, 9], [78, 6], [74, 1.6], [0.01, 1.6]], 40);
	parts.push(part(wobble(rim, 1.6, 0.06, 2501, 0.3), (c, f) => (c.y > 7 ? 'moss_dark' : c.y > 3 ? 'bone_warm' : 'sand_light')));
	const disc = (rad, y, col, seg = 48) => part(place(new THREE.CircleGeometry(rad, seg), { y, rx: -Math.PI / 2 }), col);
	const water = new THREE.RingGeometry(46, 75, 48, 3);
	water.rotateX(-Math.PI / 2); water.translate(0, 2, 0);
	parts.push(anim(part(water, (c) => (Math.hypot(c.x, c.z) > 66 ? 'cetina' : 'teal')), 'water', 1));
	const limb = new THREE.RingGeometry(42, 46.5, 48, 1); limb.rotateX(-Math.PI / 2); limb.translate(0, 2.05, 0);
	parts.push(anim(part(limb, 'glaze_blue'), 'water', 1));
	const iris = new THREE.RingGeometry(12, 42, 96, 4); iris.rotateX(-Math.PI / 2); iris.translate(0, 2.1, 0);
	parts.push(anim(part(iris, (c) => { const a = Math.atan2(c.z, c.x), d = Math.hypot(c.x, c.z); const s = Math.floor((a + Math.PI) / (Math.PI * 2) * 96); return d < 17 ? 'iris_light' : s % 5 === 0 ? 'iris_light' : s % 3 === 0 ? 'cetina' : 'iris'; }), 'water', 0.6));
	parts.push(disc(12.2, 2.15, 'ink', 24));
	for (let k = 0; k < 16; k++) { const a = r() * Math.PI * 2, d = r.range(1, 10); parts.push(part(place(new THREE.OctahedronGeometry(r.range(0.4, 0.9), 0), { x: Math.cos(a) * d, y: 2.3, z: Math.sin(a) * d }), k % 4 ? 'glow_violet' : 'glow_pale')); }
	parts.push(part(place(new THREE.CircleGeometry(4, 10), { x: -9, y: 2.4, z: -12, rx: -Math.PI / 2, sx: 1, sy: 0.6 }), 'glow_pale'));
	for (let k = 0; k < 7; k++) {
		const a0 = (k / 7) * Math.PI * 2 + 0.3, pts = [];
		for (let t = 0; t <= 6; t++) { const f = t / 6, rr = 44 + f * 26, a = a0 + Math.sin(f * 3 + k) * 0.35; pts.push([Math.cos(a) * rr, 1.6 + Math.sin(f * Math.PI) * 1, Math.sin(a) * rr]); }
		parts.push(...tentacle(pts, 2.6 - k * 0.12, 0.6, 'violet_dark', 'flesh', null).map((g) => anim(g, 'tentacle', (x, y, z) => THREE.MathUtils.clamp((Math.hypot(x, z) - 44) / 26, 0, 1))));
	}
	[[-1.0, 0.25], [2.1, -0.2], [3.6, 0.15]].forEach(([a, lean], i) => { parts.push(glyphSlab(Math.cos(a) * 84, Math.sin(a) * 84, 14, 22, { ry: -a - Math.PI / 2, lean, y: 4, stone: 'ink_light', glow: 'glow_red', seed: 2510 + i })); });
	parts.push(ribCage(70, 50, 2, 34, 20, { ry: 0.9, rad: 2.2, col: 'bone_warm', spine: false, y: 4 }));
	for (let k = 0; k < 22; k++) {
		const a = r() * Math.PI * 2, d = r.range(80, 92);
		if ([-1.0, 2.1, 3.6].some((t) => Math.abs(((a - ((t + Math.PI * 2) % (Math.PI * 2)) + Math.PI * 3) % (Math.PI * 2)) - Math.PI) < 0.25)) { continue; }
		parts.push(tree(Math.cos(a) * d, Math.sin(a) * d, r.range(20, 30), { crown: ['pine_dark', 'jungle_dark', 'cult_red_dark'], seed: 2520 + k, y: 7 }));
	}
	parts.push(crystals(-30, 7, -78, 10, 'glow_violet', 2530, 5, 'violet_dark'), crystals(60, 7, -52, 8, 'glow_teal', 2531, 4, 'teal_dark'));
	return merge(parts);
}

// 灼喉（维苏威 × 图尔兹查「绿焰」）：高大的灰黑火山锥（层层熔岩痕、灰白肩部），破口里翻着绿色熔岩（流体），
// 三道绿岩浆顺坡流下，口沿一圈像王冠的玄武岩尖刺，口上悬着一团绿焰与发光碎石
function exampleBurningThroat() {
	const r = rng(2601);
	const parts = [];
	const prof = [[0.5, 148], [30, 148], [36, 158], [42, 164], [47, 163], [54, 146], [62, 128], [70, 108], [80, 84], [90, 58], [99, 34], [106, 14], [114, -6]].reverse();
	const cone = wobble(lathe(prof, 48), 6, 0.03, 2601, 0.45);
	// 按剖面的第几段上色（LatheGeometry 每段两三角、逐段排列），岩层就是一圈圈整齐的带子，不会因为顶点抖动出锯齿
	const bandCols = ['moss_dark', 'basalt', 'basalt', 'ink', 'basalt', 'rock_ash', 'basalt', 'ink_light', 'rock_ash', 'rock_ash', 'granite', 'basalt'];
	parts.push(part(cone, (c, f) => { const j = Math.floor(f / 2) % (prof.length - 1); return f % 9 === 0 && j < 9 ? 'ink' : bandCols[j] ?? 'basalt'; }));
	// 岩层台阶：一圈圈参差的岩檐
	for (const [y, rad] of [[30, 101], [62, 87], [96, 72], [126, 58]]) {
		for (let k = 0; k < 18; k++) {
			const a = (k / 18) * Math.PI * 2 + r.range(-0.1, 0.1);
			if (r() < 0.3) { continue; }
			parts.push(part(wobble(place(new THREE.BoxGeometry(r.range(10, 18), r.range(3, 6), r.range(6, 10), 2, 1, 2), { x: Math.cos(a) * rad, y: y + r.range(-3, 3), z: Math.sin(a) * rad, ry: -a }), 1.2, 0.2, k + y, 0.3), (c, f) => (f % 3 ? 'basalt' : 'ink_light')));
		}
	}
	// 口里的绿岩浆（流体）与中心的白热
	const lavaTop = wobble(place(new THREE.CircleGeometry(31, 32, 0, Math.PI * 2), { y: 149, rx: -Math.PI / 2 }), 0.6, 0.2, 2602, 0);
	parts.push(anim(part(lavaTop, (c) => (Math.hypot(c.x, c.z) < 12 ? 'glow_pale' : 'glow_green')), 'lava', 1));
	// 三道绿岩浆顺坡流下（底下压一道黑色冷却壳），流到坡脚积成一小摊
	for (const a of [0.5, 2.6, 4.4]) {
		const pts = [[44, 163], [52, 146], [61, 126], [70, 106], [81, 82], [92, 54], [102, 28], [112, 6]].map(([d, y], i) => v3(Math.cos(a + Math.sin(i) * 0.08) * d, y + 1.6, Math.sin(a + Math.sin(i) * 0.08) * d));
		parts.push(anim(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 40, 3.6, 6, false), 'glow_green'), 'lava', 1));
		parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts.map((p) => p.clone().add(v3(0, -1.4, 0)))), 40, 6.2, 6, false), (c, f) => (f % 3 ? 'ink' : 'basalt')));
		parts.push(anim(part(place(new THREE.CircleGeometry(12, 12), { x: Math.cos(a) * 118, y: 0.6, z: Math.sin(a) * 118, rx: -Math.PI / 2 }), 'glow_green'), 'lava', 1));
	}
	// 口沿一圈像牙的玄武岩（死去之神的下颚），内侧一圈发光的符文
	for (let k = 0; k < 22; k++) {
		const a = (k / 22) * Math.PI * 2, h = r.range(10, 24) * (k % 2 ? 0.6 : 1);
		const g = new THREE.ConeGeometry(r.range(2.8, 4.4), h, 5, 2);
		g.translate(0, h / 2, 0);
		g.rotateX(Math.sin(a) * 0.35); g.rotateZ(-Math.cos(a) * 0.35);
		g.translate(Math.cos(a) * 44, 158, Math.sin(a) * 44);
		parts.push(part(wobble(g, 0.6, 0.2, k, 0.2), (c, f) => (c.y > 158 + h * 0.7 ? 'bone_warm' : f % 2 ? 'basalt' : 'ink')));
	}
	parts.push(runeRing(36, 150.4, 18, 'glow_green', 3));
	// 口上悬着的绿焰（火苗会抖）与发光碎石
	for (let k = 0; k < 5; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(13 - k * 2.4, 0), { y: 160 + k * 9, sy: 1.9, ry: k * 0.7 }), k % 2 ? 'glow_green' : 'glow_pale'), 'flame', 'height')); }
	parts.push(floaters(38, 178, 206, 11, 2603, 'basalt', 'glow_green'));
	// 坡脚：一截半埋的巨大肋骨、碎石、几棵烧焦的枯树
	parts.push(ribCage(-72, 42, 3, 42, 28, { ry: 2.2, rad: 3, col: 'bone_warm', y: 16 }));
	for (let k = 0; k < 14; k++) { const a = r() * Math.PI * 2, d = r.range(96, 118); parts.push(part(wobble(place(ico(r.range(4, 9), 1), { x: Math.cos(a) * d, y: 4, z: Math.sin(a) * d, sy: 0.6 }), 1, 0.2, k, 0.3), (c, f) => (f % 3 ? 'basalt' : 'ink_light'))); }
	for (let k = 0; k < 6; k++) { const a = r() * Math.PI * 2, d = r.range(100, 112); parts.push(part(taperGeo([[Math.cos(a) * d, 0, Math.sin(a) * d], [Math.cos(a) * d + 1, 10, Math.sin(a) * d], [Math.cos(a) * d - 2, 18, Math.sin(a) * d + 1]], 1.2, 0.3, 6, 4), 'charred')); }
	return merge(parts);
}

// ================================================================ 构筑神迹

// 大本钟（伊丽莎白塔 · 犹格·索托斯途径、蒸汽时代）：维多利亚哥特复兴的方塔（垂直线脚、尖拱窗格）、四面发光金钟面（钟心一只眼、指针是钥匙），
// 钟室上一圈铸铁尖拱、铜绿四棱尖顶带小尖塔，塔顶一簇聚合的金球（犹格的母题）；脚下一段议会大厦（一排小尖塔）、河边码头
function exampleBigBen() {
	const parts = [hexBase(R, 3, 'granite', 'ink'), cobbles(2701, ['granite', 'bone_warm', 'granite_dark'])];
	parts.push(anim(cbox(60, 0.6, 180, 'cetina', { x: 70, y: 2.6, b: 0.1 }), 'water', 1));
	const T = [];
	const h0 = 92;
	T.push(masonry(18, h0, 18, { cols: ['sandstone', 'bone_warm', 'sandstone_dark'], mortar: 'sandstone_dark', course: 4, block: 4.5, seed: 2702 }));
	for (const s of [-1, 1]) { for (const [ax, ry] of [[0, 0], [1, Math.PI / 2]]) {
		for (let k = 0; k < 6; k++) { T.push(ROT(archedWall(14, 12, 0.8, 3, 2.2, 9, { type: 'lancet', col: 'sandstone', back: 'glow_gold', mullion: false }), ry, ax ? s * 9.1 : 0, ax ? 0 : s * 9.1, 8 + k * 13.4)); }
		for (const x of [-7, 0, 7]) { T.push(ROT(cbox(0.9, h0, 0.8, 'sandstone_dark', { x, b: 0.1 }), ry + (s < 0 ? Math.PI : 0), ax ? s * 9.4 : 0, ax ? 0 : s * 9.4)); }
	} }
	T.push(cbox(21, 3, 21, 'sandstone_dark', { y: h0, b: 0.4 }));
	const clockY = h0 + 3;
	T.push(masonry(21, 22, 21, { y: clockY, cols: ['sandstone', 'bone_warm'], mortar: 'sandstone_dark', course: 4, block: 5, seed: 2703 }));
	for (let k = 0; k < 4; k++) {
		const face = merge([part(place(new THREE.CircleGeometry(8, 32), { z: 0.2 }), 'glow_gold'), part(place(new THREE.TorusGeometry(8.4, 0.9, 4, 32), { z: 0.5 }), 'gold'), part(place(new THREE.TorusGeometry(6.6, 0.25, 3, 32), { z: 0.6 }), 'ink'), ...Array.from({ length: 12 }, (_, i) => cbox(0.6, 1.6, 0.4, 'ink', { x: Math.sin(i * Math.PI / 6) * 7.3, y: Math.cos(i * Math.PI / 6) * 7.3 - 0.8, z: 0.7, rz: -i * Math.PI / 6, b: 0.05 })), eye(0, 0, 0.8, 2.2, 'glow_red'), part(beam([0, 0, 1.2], [3.6, 4.6, 1.2], 0.5, 0.3), 'ink'), part(beam([0, 0, 1.3], [-5.6, -1.6, 1.3], 0.4, 0.3), 'ink'), cbox(14, 14, 0.6, 'gold', { y: -7, z: -0.3, b: 0.2 })]);
		face.translate(0, clockY + 11, 10.6);
		face.rotateY((k * Math.PI) / 2);
		T.push(face);
	}
	const bY = clockY + 22;
	T.push(cbox(22, 2, 22, 'sandstone_dark', { y: bY, b: 0.4 }), AT(archedBlock(17, 13, 17, 3, 3, { type: 'pointed', col: 'iron', back: 'glow_gold', trim: 'gold', aw: 3, ah: 10 }), 0, bY + 2, 0));
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { T.push(pinnacle(sx * 10, bY + 2, sz * 10, 20, { col: 'sandstone', cap: 'copper_green' })); }
	const sY = bY + 15;
	T.push(part(place(new THREE.CylinderGeometry(0.6, 12, 36, 4, 5), { y: sY + 18, ry: Math.PI / 4 }), (c, f) => (Math.floor((c.y - sY) / 4) % 3 === 2 ? 'gold' : 'copper_green')));
	for (let i = 1; i < 4; i++) { for (const [sx, sz] of [[-1, 0], [1, 0], [0, -1], [0, 1]]) { const d = 8 * (1 - i / 4.5); T.push(ROT(archedWall(3, 5, 0.6, 1, 1.6, 3.6, { type: 'pointed', col: 'copper_green', back: 'glow_gold' }), Math.atan2(sx, sz), sx * d, sz * d, sY + i * 7)); } }
	const rr = rng(2704);
	for (let k = 0; k < 11; k++) { T.push(part(place(ico(rr.range(1.4, 3), 2), { x: rr.range(-2.4, 2.4), y: sY + 38 + rr.range(0, 6), z: rr.range(-2.4, 2.4) }), k % 3 ? 'gold' : 'glow_gold')); }
	parts.push(AT(merge(T), -28, 3, -26));
	const wing = [];
	wing.push(AT(archedBlock(70, 22, 20, 12, 3, { type: 'lancet', col: 'sandstone', back: 'glow_gold', mullion: true, aw: 3, ah: 14, ay: 3 }), 0, 0, 0), roof(20, 70, 10, 22, { kind: 'tile', cols: ['copper_green', 'copper_dark'], over: 1, gableCol: 'sandstone', ridge: 'gold', seed: 2705 }).rotateY(Math.PI / 2));
	for (let k = 0; k < 12; k++) { for (const s of [-1, 1]) { wing.push(pinnacle(-33 + k * 6, 22, s * 10, 10, { col: 'sandstone', cap: 'sandstone_dark', finial: k % 3 === 0 ? 'gold' : null })); } }
	parts.push(ROT(merge(wing), Math.PI / 2, 22, 4, 3));
	parts.push(cbox(6, 6, 120, 'granite', { x: 38, y: -1, b: 0.4 }));
	for (let k = 0; k < 8; k++) { parts.push(lanternPost(36, 3, -56 + k * 16, 12)); }
	parts.push(flag(-46, 20, 34, { y: 3, w: 9 }), tree(-56, 30, 22, { seed: 2706, y: 3 }), tree(-46, 50, 26, { seed: 2707, y: 3 }));
	return merge(parts);
}

// ================================================================ 地块装饰

// 橡树（温带林）：粗干带根、扭的枝、一团团祭红 / 暗红的秋叶树冠（会随风摆），树下几颗蘑菇
function exampleOak() {
	const r = rng(2801);
	const parts = [part(taperGeo([[0, 0, 0], [2, 18, 1], [-1, 30, -1]], 5, 3, 10, 7), (c, f) => (f % 5 ? 'wood_dark' : 'ink'))];
	for (let k = 0; k < 5; k++) { const a = k * 1.26; parts.push(part(taperGeo([[Math.cos(a) * 3, 2, Math.sin(a) * 3], [Math.cos(a) * 7, 0.4, Math.sin(a) * 7], [Math.cos(a) * 10, -0.6, Math.sin(a) * 10]], 1.8, 0.4, 6, 5), 'wood_dark')); }
	for (let k = 0; k < 4; k++) { const a = k * 1.6 + 0.4; parts.push(part(taperGeo([[0, 24, 0], [Math.cos(a) * 8, 32, Math.sin(a) * 8], [Math.cos(a) * 13, 38, Math.sin(a) * 13]], 1.8, 0.7, 6, 5), 'wood_dark')); }
	for (let k = 0; k < 13; k++) {
		const a = r() * Math.PI * 2, d = r.range(0, 14);
		parts.push(anim(part(wobble(place(ico(r.range(7, 11), 1), { x: Math.cos(a) * d, y: r.range(34, 50), z: Math.sin(a) * d, sy: 0.75 }), 1.2, 0.2, k, 0.3), (c, f) => (f % 7 === 0 ? 'cult_red_dark' : ['cult_red', 'flesh_dark', 'cult_red_dark'][k % 3])), 'foliage', (x, y) => THREE.MathUtils.clamp((y - 30) / 24, 0, 1)));
	}
	for (let k = 0; k < 4; k++) { const a = r() * Math.PI * 2, d = r.range(9, 14); parts.push(cbox(0.5, 1.6, 0.5, 'bone_warm', { x: Math.cos(a) * d, z: Math.sin(a) * d, b: 0.1 }), part(place(new THREE.SphereGeometry(1.4, 7, 3, 0, Math.PI * 2, 0, Math.PI / 2), { x: Math.cos(a) * d, y: 1.6, z: Math.sin(a) * d }), k % 2 ? 'cult_red' : 'glow_teal')); }
	return merge(parts);
}

// 松（针叶林 / 雪地）：一层层下垂的针叶伞（暗绿带一点紫影），会摆；干上一道苔
function examplePine() {
	const parts = [part(taperGeo([[0, 0, 0], [0.6, 30, 0], [0, 56, 0]], 2.4, 0.6, 8, 6), 'wood_dark')];
	for (let k = 0; k < 7; k++) {
		const y = 12 + k * 6.4, rad = 15 - k * 1.9;
		const g = new THREE.ConeGeometry(rad, 10, 9, 1, true);
		const p = g.attributes.position;
		for (let i = 0; i < p.count; i++) { if (p.getY(i) < 0) { p.setY(i, p.getY(i) - Math.abs(Math.sin(Math.atan2(p.getZ(i), p.getX(i)) * 4.5)) * 1.6); } }
		place(g, { y: y + 5, ry: k * 0.4 });
		parts.push(anim(part(g, (c, f) => (f % 7 === 0 ? 'violet_dark' : f % 2 ? 'pine' : 'pine_dark')), 'foliage', (x, yy) => THREE.MathUtils.clamp((yy - 10) / 50, 0, 1) * 0.8 + 0.2));
	}
	return merge(parts);
}

// 花丛（草原地表组）：一片矮草叶（会摆）+ 白 / 红 / 紫小花（带花心），几颗圆石
function exampleFlowers() {
	const r = rng(2901);
	const parts = [];
	for (let k = 0; k < 70; k++) {
		const a = r() * Math.PI * 2, d = 26 * Math.sqrt(r()), x = Math.cos(a) * d, z = Math.sin(a) * d, h = r.range(3, 7);
		const blade = new THREE.ConeGeometry(0.5, h, 3);
		blade.translate(0, h / 2, 0);
		place(blade, { x, z, rx: r.range(-0.3, 0.3), rz: r.range(-0.3, 0.3) });
		parts.push(anim(part(blade, ['grass', 'grass_dark', 'grass_light'][k % 3]), 'foliage', 'height'));
		if (k % 3 === 0) {
			const col = ['flower_white', 'cult_red', 'flower_purple', 'yellow_silk'][k % 4];
			for (let i = 0; i < 5; i++) { const b = (i / 5) * Math.PI * 2; parts.push(anim(part(place(new THREE.CircleGeometry(0.9, 5), { x: x + Math.cos(b) * 0.8, y: h + 0.4, z: z + Math.sin(b) * 0.8, rx: -Math.PI / 2 + 0.3 }), col), 'foliage', 1)); }
			parts.push(anim(part(place(ico(0.45, 0), { x, y: h + 0.6, z }), 'gold'), 'foliage', 1));
		}
	}
	for (let k = 0; k < 3; k++) { const a = r() * Math.PI * 2, d = r.range(10, 22); parts.push(part(wobble(place(ico(r.range(2.6, 4), 1), { x: Math.cos(a) * d, y: 1, z: Math.sin(a) * d, sy: 0.6 }), 0.5, 0.3, k, 0.3), (c, f) => (f % 4 ? 'granite' : 'moss'))); }
	return merge(parts);
}

// 石头组：几块圆钝的大石（不做尖峰，A1-07），石缝里苔与小草，一块上面刻着一只闭眼
function exampleRocks() {
	const r = rng(3001);
	const parts = [];
	for (const [x, z, s] of [[0, 0, 12], [14, 6, 8], [-10, 10, 6.4], [6, -12, 5], [-14, -8, 4]]) {
		parts.push(part(wobble(place(new THREE.IcosahedronGeometry(s, 2), { x, y: s * 0.35, z, sy: 0.7, ry: r() * 3 }), s * 0.12, 0.12, x + z, 0.3), (c, f) => (c.y > s * 0.8 ? (f % 3 ? 'moss' : 'moss_dark') : f % 4 ? 'granite' : 'granite_dark')));
	}
	parts.push(part(place(new THREE.TorusGeometry(2.4, 0.3, 3, 10, Math.PI), { x: 0, y: 8, z: 9.6, rz: Math.PI }), 'ink'));
	for (let k = 0; k < 18; k++) { const a = r() * Math.PI * 2, d = r.range(6, 20), h = r.range(2, 5); const g = new THREE.ConeGeometry(0.5, h, 3); g.translate(Math.cos(a) * d, h / 2, Math.sin(a) * d); parts.push(anim(part(g, k % 2 ? 'grass_dark' : 'moss'), 'foliage', 'height')); }
	return merge(parts);
}

// 芦苇水塘（泛滥平原、沼泽）：一汪不规则的水（流光），一丛丛芦苇（会摆、顶上香蒲），浮着几片睡莲、一朵发光的花
function exampleReedPond() {
	const r = rng(3101);
	const parts = [];
	const pond = new THREE.CircleGeometry(22, 18);
	const p = pond.attributes.position;
	for (let i = 1; i < p.count; i++) { const k = 1 + r.range(-0.15, 0.15); p.setXY(i, p.getX(i) * k * 1.2, p.getY(i) * k); }
	pond.rotateX(-Math.PI / 2); pond.translate(0, 0.75, 0);
	parts.push(part(wobble(place(new THREE.CylinderGeometry(28, 30, 1, 18), { y: 0.1, sx: 1.2 }), 1.4, 0.1, 3101, 0), 'mud'), anim(part(pond, (c) => (Math.hypot(c.x / 1.2, c.z) < 12 ? 'pond_deep' : 'pond')), 'water', 1));
	for (let k = 0; k < 6; k++) { const a = r() * Math.PI * 2, d = r.range(4, 16); parts.push(anim(part(place(new THREE.CircleGeometry(2.2, 7, 0.4, Math.PI * 1.8), { x: Math.cos(a) * d * 1.2, y: 0.9, z: Math.sin(a) * d, rx: -Math.PI / 2 }), 'lily'), 'water', 0.3)); }
	parts.push(anim(part(place(new THREE.ConeGeometry(1.4, 1.6, 6), { x: 6, y: 1.4, z: -4 }), 'glow_pink'), 'glow', 1));
	for (let c = 0; c < 5; c++) {
		const a = (c / 5) * Math.PI * 2 + r.range(-0.3, 0.3), cx = Math.cos(a) * 26, cz = Math.sin(a) * 20;
		for (let k = 0; k < 9; k++) {
			const x = cx + r.range(-4, 4), z = cz + r.range(-4, 4), h = r.range(12, 22);
			const g = taperGeo([[x, 0, z], [x + r.range(-1, 1), h * 0.6, z + r.range(-1, 1)], [x + r.range(-2, 2), h, z + r.range(-2, 2)]], 0.4, 0.15, 4, 3);
			parts.push(anim(part(g, k % 3 ? 'reed' : 'reed_dark'), 'foliage', 'height'));
			if (k % 3 === 0) { parts.push(anim(part(place(new THREE.CylinderGeometry(0.7, 0.7, 3, 5), { x, y: h * 0.82, z }), 'cattail'), 'foliage', 0.8)); }
		}
	}
	return merge(parts);
}

// 地热喷口 / 熔岩缝（火山土）：一圈黑色熔岩壳，裂缝里流着岩浆（流体），口上一团火苗，旁边硫磺黄块与蒸汽般的白石
function exampleLavaVent() {
	const r = rng(3201);
	const parts = [part(wobble(lathe([[30, -2], [26, 3], [14, 7], [8, 5], [0.01, 4]], 16), 1.6, 0.1, 3201, 0.3), (c, f) => (f % 4 ? 'basalt' : 'ink'))];
	for (let k = 0; k < 5; k++) {
		const a = (k / 5) * Math.PI * 2 + r.range(-0.3, 0.3);
		const pts = [[Math.cos(a) * 6, 5, Math.sin(a) * 6], [Math.cos(a + 0.2) * 16, 5.4, Math.sin(a + 0.2) * 16], [Math.cos(a + 0.1) * 27, 1.6, Math.sin(a + 0.1) * 27]].map((p) => v3(...p));
		parts.push(anim(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 12, 1.4, 4, false), k % 2 ? 'lava' : 'lava_hot'), 'lava', 1));
	}
	parts.push(anim(part(place(new THREE.CircleGeometry(7, 12), { y: 4.4, rx: -Math.PI / 2 }), 'lava_hot'), 'lava', 1));
	for (let k = 0; k < 3; k++) { parts.push(anim(part(place(new THREE.OctahedronGeometry(4 - k, 0), { y: 8 + k * 4, sy: 1.8, ry: k }), k % 2 ? 'glow_gold' : 'lava_hot'), 'flame', 'height')); }
	for (let k = 0; k < 6; k++) { const a = r() * Math.PI * 2, d = r.range(18, 28); parts.push(part(wobble(place(ico(r.range(1.6, 3), 0), { x: Math.cos(a) * d, y: 1.4, z: Math.sin(a) * d }), 0.3, 0.3, k, 0.3), k % 2 ? 'sulfur' : 'sulfur_dark')); }
	return merge(parts);
}

export const EXAMPLES = [
	{ name: 'Example_Bld_1_CityBlock', build: exampleCityBlock },
	{ name: 'Example_Bld_2_HolyBlock', build: exampleHolyBlock },
	{ name: 'Example_Bld_3_ArcaneBlock', build: exampleArcaneBlock },
	{ name: 'Example_NW_SleepEyeLake', build: exampleSleepEye },
	{ name: 'Example_NW_BurningThroat', build: exampleBurningThroat },
	{ name: 'Example_CW_BigBen', build: exampleBigBen },
	{ name: 'Example_Decor_Oak', build: exampleOak },
	{ name: 'Example_Decor_Pine', build: examplePine },
	{ name: 'Example_Decor_Flowers', build: exampleFlowers },
	{ name: 'Example_Decor_Rocks', build: exampleRocks },
	{ name: 'Example_Decor_ReedPond', build: exampleReedPond },
	{ name: 'Example_Decor_LavaVent', build: exampleLavaVent },
];
