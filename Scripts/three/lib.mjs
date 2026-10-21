// three.js 搭低模的共用工具（计划 DevDocs/5-Flow/Plans/低模地图美术.md M-1；规矩见美术总纲 A0-03、A1-02、A2-05）。
//
// | 约定 | 说明 |
// | --- | --- |
// | 单位 | 厘米、Y 朝上（three.js 的习惯）；原点在底部、贴在格子顶面。导出时缩成米（glTF），导进 UE 是厘米、Z 朝上 |
// | 颜色 | 一律走顶点色（COLOR_0，RGBA）：RGB 取 PAL 里的名字；A = 0 表示自发光（熔岩），UE 母材质 M_XWPrimVC 乘亮度 |
// | 着色 | 平面着色：每个零件 toNonIndexed() 后重算法线，一个面一种颜色 |
// | 形体 | 用 three.js 自带几何体（圆柱、圆锥、车削、挤出、圆角方块、凸包……）拼，噪声变形用 ImprovedNoise |
// | 一个模型 | models/*.mjs 导出 { name, build(rng) }，build 返回一个合并好的 BufferGeometry |
import * as THREE from 'three';
import { mergeGeometries } from './vendor/jsm/utils/BufferGeometryUtils.js';
import { ImprovedNoise } from './vendor/jsm/math/ImprovedNoise.js';

export { THREE };

// 调色板（sRGB 0 ~ 255）：所有模型共用这一套颜色名
export const PAL = {
	reed: [112, 140, 62], reed_dark: [78, 104, 46], reed_dry: [168, 150, 88], cattail: [104, 66, 38],
	coral_pink: [228, 112, 122], coral_orange: [238, 150, 72], coral_purple: [150, 92, 168], coral_cream: [232, 214, 170],
	ice_top: [236, 246, 250], ice_side: [168, 210, 230], snow: [248, 250, 252],
	basalt: [56, 50, 56], rock_ash: [112, 102, 96], rock: [138, 130, 120], mud: [118, 94, 74],
	sulfur: [226, 206, 72], steam: [236, 236, 236],
	adobe: [204, 162, 112], adobe_dark: [166, 126, 86], wood: [132, 92, 56], wood_dark: [88, 60, 40],
	thatch: [192, 166, 96], sod: [96, 126, 60], felt: [226, 216, 196], felt_shade: [196, 184, 162], felt_red: [168, 60, 50],
	stone: [142, 140, 134], door: [70, 50, 34], window: [44, 40, 40],
	chalk: [242, 240, 232], ochre: [198, 98, 54], ochre_dark: [150, 70, 40],
	danxia_red: [198, 78, 62], danxia_orange: [226, 140, 72], danxia_yellow: [232, 196, 110], danxia_cream: [238, 220, 180],
	karst: [150, 152, 142], karst_green: [86, 128, 66], travertine: [238, 240, 236], pool: [110, 200, 210],
	bone: [226, 220, 198], granite: [122, 116, 114], granite_dark: [88, 84, 86],
	chalk_shade: [212, 210, 200], karst_dark: [104, 108, 100], bone_shade: [190, 184, 164], danxia_cap: [150, 82, 62],
	thatch_dark: [150, 126, 70], sod_dark: [72, 98, 46], log_end: [176, 136, 90], adobe_light: [226, 194, 150],
	steam_shade: [204, 208, 212], sulfur_dark: [176, 150, 48], ice_deep: [120, 172, 205],
	// 地被（M-3d）：比各自地表（T_XWTerrainPalette）稍亮或稍暗一点，贴着地面不抢眼
	grass: [96, 146, 60], grass_dark: [70, 112, 48], grass_light: [132, 172, 80], clover: [84, 136, 58],
	flower_white: [240, 236, 222], flower_yellow: [236, 204, 72], flower_purple: [160, 112, 196], flower_red: [212, 84, 72],
	dry_grass: [186, 172, 96], dry_grass_light: [212, 196, 120], dry_grass_dark: [150, 138, 74],
	sand_light: [230, 210, 160], sand_dark: [188, 160, 112], pebble: [150, 136, 118], pebble_light: [182, 170, 152],
	twig: [128, 100, 70],
	moss: [104, 122, 70], moss_dark: [80, 96, 56], lichen: [180, 186, 104], shrub: [74, 92, 58],
	snow_shadow: [206, 216, 234],
	// 成组单体（M-3e）。美术总纲 A1-11：8 个主色（草绿 · 深绿 · 土黄 · 沙色 · 岩灰 · 雪白 · 木棕 · 水蓝）+ 点缀红，新颜色只在主色里取深浅
	bush: [82, 134, 56], bush_light: [108, 158, 66],                       // 草绿
	pine: [52, 92, 58], pine_dark: [40, 72, 46], leaf_dark: [62, 104, 52],  // 深绿
	acacia: [128, 140, 66],                                                 // 土黄偏绿
	sandstone: [196, 150, 104], sandstone_dark: [164, 120, 82],             // 沙色
	dead_wood: [120, 112, 100],                                             // 木棕偏灰
	// 地貌（M-3f）：同样只在主色里取深浅
	beech_leaf: [92, 140, 58], ash_leaf: [128, 164, 76], bark_grey: [128, 122, 112], larch: [124, 146, 72],   // 草绿 / 深绿 / 木棕
	jungle_dark: [28, 70, 40], jungle: [40, 92, 50], jungle_light: [64, 122, 56],   // jungle_dark：雨林树冠压深（M-7c，远看和温带林分开）
	 vine: [56, 104, 46], bark_pale: [156, 138, 112],      // 深绿 / 木棕
	palm: [96, 144, 62], palm_dark: [70, 116, 50], palm_trunk: [146, 116, 80], date: [140, 76, 38],          // 草绿 / 木棕
	cypress: [100, 120, 62], fern: [76, 130, 56], fern_dark: [56, 104, 46], charred: [56, 50, 48],           // 深绿 / 岩灰
	pond: [78, 152, 180], pond_deep: [58, 126, 162], lily: [84, 142, 62], lily_pink: [230, 146, 166],        // 水蓝 / 点缀红
	tamarisk: [122, 142, 100], tamarisk_pink: [216, 144, 156], thorn: [140, 148, 80], saxaul: [112, 138, 74], // 土黄偏绿 / 点缀红
	// 天然神迹第二批（M-5a）：盐、粉湖、死海、花岗岩、黄金、巧克力山、漩涡；仍在主色的深浅里，粉与金是点缀
	salt: [244, 242, 236], salt_shade: [212, 210, 202], pink_lake: [234, 156, 176], pink_deep: [214, 122, 150],
	deadsea: [156, 216, 208], deadsea_deep: [112, 186, 188], granite_light: [178, 174, 168], tepui: [98, 86, 80],
	gold: [224, 180, 66], gold_dark: [176, 132, 42], choco: [130, 98, 62], choco_light: [158, 124, 82],
	sea_dark: [28, 66, 104], sea_mid: [48, 98, 140], foam: [230, 240, 244],
	// 文明色（M-8，0 A.D. 的乘法染色）：浅灰，顶点色 A 记 0.5，母材质 M_XWPrimVC 乘上每个实例的文明色；旗、幡、屋脊、门楣用它
	civ: [222, 222, 216], civ_dark: [176, 176, 170],
	// 自发光（A = 0）
	lava: [255, 112, 30], lava_hot: [255, 196, 70], ember: [214, 60, 22],
	spring: [150, 236, 222],
};
const EMISSIVE = new Set(['lava', 'lava_hot', 'ember', 'spring']);
const CIV = new Set(['civ', 'civ_dark']);

const _c = new THREE.Color();
function rgba(name) {
	const v = PAL[name];
	if (!v) { throw new Error('unknown palette colour: ' + name); }
	_c.setRGB(v[0] / 255, v[1] / 255, v[2] / 255, THREE.SRGBColorSpace);   // 转成线性（glTF 顶点色是线性）
	return [_c.r, _c.g, _c.b, EMISSIVE.has(name) ? 0 : CIV.has(name) ? 0.5 : 1];
}

/** 种子随机数（mulberry32）：同一个种子每次出同一个模型 */
export function rng(seed) {
	let a = seed >>> 0;
	const f = () => {
		a = (a + 0x6D2B79F5) >>> 0;
		let t = a;
		t = Math.imul(t ^ (t >>> 15), t | 1);
		t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
		return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
	};
	f.range = (lo, hi) => lo + (hi - lo) * f();
	return f;
}

/** 用三维噪声推拉顶点（在 toNonIndexed 之前做，共用的顶点一起动、不裂缝）；yAmp = 0 时不动高度（按高度分的色带保持平整） */
export function wobble(geometry, amp, scale = 0.08, seed = 1, yAmp = 0.5) {
	const noise = new ImprovedNoise();
	const p = geometry.attributes.position;
	const off = seed * 17.31;
	for (let i = 0; i < p.count; i++) {
		const x = p.getX(i), y = p.getY(i), z = p.getZ(i);
		p.setXYZ(i,
			x + amp * noise.noise(x * scale + off, y * scale, z * scale),
			y + amp * yAmp * noise.noise(x * scale, y * scale + off, z * scale),
			z + amp * noise.noise(x * scale, y * scale, z * scale + off));
	}
	p.needsUpdate = true;
	return geometry;
}

/** 往一边弯：越往上偏得越多（y = height 处偏 dx / dz），芦苇、草叶、触手之类 */
export function bend(geometry, dx, dz, height) {
	const p = geometry.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = Math.max(0, p.getY(i)) / height;
		p.setX(i, p.getX(i) + dx * t * t);
		p.setZ(i, p.getZ(i) + dz * t * t);
	}
	p.needsUpdate = true;
	return geometry;
}

/** 摆位：t = { x, y, z, rx, ry, rz（弧度）, s 或 sx / sy / sz } */
export function place(geometry, t = {}) {
	const m = new THREE.Matrix4().compose(
		new THREE.Vector3(t.x ?? 0, t.y ?? 0, t.z ?? 0),
		new THREE.Quaternion().setFromEuler(new THREE.Euler(t.rx ?? 0, t.ry ?? 0, t.rz ?? 0)),
		new THREE.Vector3(t.sx ?? t.s ?? 1, t.sy ?? t.s ?? 1, t.sz ?? t.s ?? 1));
	geometry.applyMatrix4(m);
	return geometry;
}

/** 两点之间一根方木（宽 w、厚 h）：屋椽、梁、骨头之类，免得自己算旋转 */
export function beam(p0, p1, w, h) {
	const a = new THREE.Vector3(...p0), b = new THREE.Vector3(...p1);
	const len = a.distanceTo(b);
	const g = new THREE.BoxGeometry(w, h, len);
	const m = new THREE.Matrix4().lookAt(b, a, Math.abs(b.y - a.y) > 0.99 * len ? new THREE.Vector3(1, 0, 0) : new THREE.Vector3(0, 1, 0));
	m.setPosition(a.clone().add(b).multiplyScalar(0.5));
	g.applyMatrix4(m);
	return g;
}

/**
 * 上色并转成平面着色的零件。color 是调色板名，或函数 (面中心 Vector3, 面序号) => 调色板名（按高度分色带之类）
 */
export function part(geometry, color) {
	const g = geometry.index ? geometry.toNonIndexed() : geometry;
	g.deleteAttribute('uv');
	g.computeVertexNormals();
	const p = g.attributes.position;
	const cols = new Float32Array(p.count * 4);
	const centre = new THREE.Vector3();
	for (let f = 0; f < p.count / 3; f++) {
		let name = color;
		if (typeof color === 'function') {
			centre.set(0, 0, 0);
			for (let k = 0; k < 3; k++) { centre.x += p.getX(f * 3 + k) / 3; centre.y += p.getY(f * 3 + k) / 3; centre.z += p.getZ(f * 3 + k) / 3; }
			name = color(centre, f);
		}
		const c = rgba(name);
		for (let k = 0; k < 3; k++) { cols.set(c, (f * 3 + k) * 4); }
	}
	g.setAttribute('color', new THREE.BufferAttribute(cols, 4));
	return g;
}

/** 合并零件成一个模型（只留 position / normal / color） */
export function merge(parts) {
	for (const g of parts) {
		for (const key of Object.keys(g.attributes)) {
			if (!['position', 'normal', 'color'].includes(key)) { g.deleteAttribute(key); }
		}
	}
	return mergeGeometries(parts, false);
}
