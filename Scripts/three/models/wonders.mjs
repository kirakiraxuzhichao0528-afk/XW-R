// 天然神迹的地标零件（WonderLook.csv；美术总纲 A1-07 例外：神迹可以大个；A1-08：横跨全部格子画成一个整体）。
// 原型为主，遗骸母题（骨、肋、眼）只做少量点缀（用户 2026-10-18 定）。
// 坐标：Y 朝上；逐格的以格心为原点；沿边 / 高台侧壁以格边中点为原点、朝 +X、高 100 顶在 y = 0；水上的以水面为 y = 0。
import { THREE, part, place, merge, wobble, rng } from '../lib.mjs';
import { coralBranch, coralTable } from './decor.mjs';

// ---------- 山峰：多棱锥，峰尖歪向一边，过了雪线是雪 ----------
function peak(seed, baseR, height, sides, skew, snowFrom, x = 0, z = 0) {
	const g = new THREE.ConeGeometry(baseR, height, sides, 5, false, rng(seed)() * Math.PI);
	g.translate(0, height / 2 - 6, 0);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = THREE.MathUtils.clamp((p.getY(i) + 6) / height, 0, 1);
		const k = t < 1 ? (1 - t) ** 0.85 / (1 - t) : 0;   // 半山腰更饱满
		p.setXYZ(i, p.getX(i) * k + skew[0] * t + x, p.getY(i), p.getZ(i) * k + skew[1] * t + z);
	}
	wobble(g, baseR * 0.07, 0.03, seed, 0.3);
	return part(g, (c, f) => (c.y > height * snowFrom ? 'snow' : f % 2 ? 'granite' : 'granite_dark'));
}

const horn = () => merge([peak(101, 82, 196, 4, [20, 8], 0.52), peak(102, 48, 101, 5, [6, 4], 0.7, -38, 26)]);
const skyMain = () => merge([peak(103, 96, 246, 6, [12, -8], 0.42), peak(104, 55, 136, 5, [8, 4], 0.5, 45, 30), peak(105, 50, 116, 5, [-6, 4], 0.55, -48, 18)]);
const skySide = () => merge([peak(106, 86, 156, 5, [-8, 10], 0.48), peak(107, 46, 91, 5, [4, -4], 0.62, 40, -25)]);

// ---------- 孤眼（乌卢鲁）：压扁的长条红色巨岩，竖纹深浅相间；侧面一个像眼睛的岩洞 ----------
function uluru() {
	const prof = [[0.001, -8], [1.0, -8], [0.99, 20], [0.9, 38], [0.7, 47], [0.38, 51], [0.001, 52]].map(([x, y]) => new THREE.Vector2(x, y));
	const g = new THREE.LatheGeometry(prof, 18);
	place(g, { sx: 96, sz: 52 });
	wobble(g, 3, 0.05, 104, 0.4);
	const rock = part(g, (c) => (Math.floor((Math.atan2(c.z, c.x) + Math.PI) / (Math.PI * 2) * 18) % 3 ? 'ochre' : 'ochre_dark'));
	const socket = part(wobble(place(new THREE.SphereGeometry(1, 10, 6), { x: 12, y: 22, z: 47, sx: 12, sy: 8, sz: 5 }), 0.6, 0.2, 5), 'ochre_dark');
	const eye = part(place(new THREE.SphereGeometry(1, 10, 6), { x: 12, y: 22, z: 50.5, sx: 7, sy: 5, sz: 2.5 }), 'window');
	return merge([rock, socket, eye]);
}

// ---------- 彩脊的地面薄片与两种高台侧壁 ----------
// 薄片：尖顶六边形（角朝 ±Z，导进 UE 是 ±Y），外接 117，比格子大一圈盖住格边的河
const cap = (col) => part(place(new THREE.CylinderGeometry(117, 117, 1.2, 6), { y: 0.6 }), col);
// 侧壁：一条格边宽、高 100、顶在 y = 0、朝 +X，按高度分色带（竖向会按崖高拉伸）
function skirt(bands) {
	return merge(bands.map((col, i) => part(place(new THREE.BoxGeometry(1.5, 100 / bands.length, 115.8), { x: 0.75, y: -100 * (i + 0.5) / bands.length }), col)));
}

// ---------- 裂崖（多佛白崖）：一面白色石灰崖，表面凹凸、横向一道道层理；顶上一道草皮 ----------
function chalkWall() {
	const g = new THREE.BoxGeometry(6, 100, 115.8, 2, 8, 10);
	g.translate(3, -50, 0);
	const p = g.attributes.position;
	const r = rng(108);
	for (let i = 0; i < p.count; i++) {
		if (p.getX(i) > 1) { p.setX(i, p.getX(i) + r.range(-1.5, 3)); }    // 只推外侧面，背面贴着崖
	}
	const wall = part(g, (c) => (Math.floor(-c.y / 12.5) % 2 ? 'chalk_shade' : 'chalk'));
	const sod = part(wobble(place(new THREE.BoxGeometry(6.5, 3.2, 115.8, 2, 1, 8), { x: 1.2, y: -0.8 }), 0.6, 0.2, 9, 0.5), 'sod');
	return merge([wall, sod]);
}

// ---------- 断阶（巨人堤）：六棱石柱一片，+X（朝海）一侧一级级降下去，伸出格边的那几根一直插到水下 ----------
function basaltSteps() {
	const r = rng(109);
	const parts = [];
	const sp = 17, rr = 9.6;
	for (let j = -6; j <= 6; j++) {
		for (let i = -7; i <= 9; i++) {
			const x = i * sp + (j % 2 ? sp / 2 : 0);
			const z = j * sp * 0.866;
			if ((x > 0 ? x / 135 : x / 75) ** 2 + (z / 80) ** 2 > 1) { continue; }
			const u = (x + 75) / 210;
			const h = 48 * (1 - u) ** 1.3 - 18 * Math.max(0, u - 0.6) / 0.4 + r.range(-3, 3);
			const bottom = x > 85 ? -160 : -30;
			const col = new THREE.CylinderGeometry(rr, rr, h - bottom, 6, 1, false, Math.PI / 6);
			place(col, { x, y: (h + bottom) / 2, z });
			parts.push(part(col, (c) => (c.y > h - 0.5 ? 'rock_ash' : r() < 0.5 ? 'basalt' : 'granite_dark')));
		}
	}
	return merge(parts);
}

// ---------- 藏湾（下龙湾）：水上一簇石灰岩柱，顶上一团绿 ----------
function karst(seed, count, hmin, hmax) {
	const r = rng(seed);
	const placed = [];
	while (placed.length < count) {
		const a = r() * Math.PI * 2, d = r.range(0, 72);
		const x = Math.cos(a) * d, z = Math.sin(a) * d;
		if (placed.some(([px, pz]) => (x - px) ** 2 + (z - pz) ** 2 < 34 * 34)) { continue; }
		placed.push([x, z]);
	}
	const parts = [];
	placed.forEach(([x, z], k) => {
		const h = r.range(hmin, hmax), r0 = r.range(15, 22);
		const prof = [[0.001, -12], [1, -12], [0.92, h * 0.2], [0.86, h * 0.45], [0.8, h * 0.72], [0.72, h], [0.001, h]].map(([a, b]) => new THREE.Vector2(a * r0, b));
		const g = wobble(new THREE.LatheGeometry(prof, 8), r0 * 0.12, 0.06, seed + k, 0.15);
		place(g, { x, z });
		parts.push(part(g, (c) => (Math.floor(c.y / 14) % 2 ? 'karst_dark' : 'karst')));
		parts.push(part(wobble(place(new THREE.IcosahedronGeometry(r0 * 0.8, 1), { x, y: h + 3, z, sy: 0.45 }), 2, 0.15, seed + k), 'karst_green'));
	});
	return merge(parts);
}

// ---------- 骨礁（大堡礁）：一大片贴着水面的珊瑚，两根弯出水面的白肋骨、一串脊椎 ----------
function boneReef() {
	const r = rng(112);
	const parts = [];
	for (let k = 0; k < 8; k++) {
		const a = (k / 8) * Math.PI * 2 + r.range(-0.3, 0.3);
		const d = k ? r.range(34, 82) : 0;
		const g = (k % 3 === 1 ? coralTable : coralBranch)(1120 + k);   // 桌状珊瑚只占三分之一，免得一片紫
		place(g, { s: k % 3 === 1 ? r.range(1.4, 1.7) : r.range(1.8, 2.3), ry: r() * Math.PI * 2 });
		place(g, { x: Math.cos(a) * d, z: Math.sin(a) * d });
		parts.push(g);
	}
	for (const side of [-1, 1]) {
		const pts = [];
		for (let t = 0; t <= 6; t++) {
			const f = t / 6;
			pts.push(new THREE.Vector3(-42 + 84 * f, -8 + 56 * Math.sin(Math.PI * f), side * (16 + 26 * Math.sin(Math.PI * f))));
		}
		parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 12, 3.6, 6, false), 'bone'));
	}
	for (let t = 0; t < 4; t++) {
		parts.push(part(wobble(place(new THREE.IcosahedronGeometry(6.5, 1), { x: -45 + 30 * t, y: 3, sy: 0.85 }), 1, 0.2, 40 + t), (c) => (c.y > 6 ? 'bone' : 'bone_shade')));
	}
	return merge(parts);
}

// ---------- 燃喉（维苏威）：灰色大火山锥，顶上破口，口里熔岩发光，三道熔岩痕 ----------
function vesuvius() {
	const prof = [[0.5, 104], [27, 104], [36, 116], [40, 118], [52, 100], [74, 60], [95, 20], [112, -6]].reverse().map(([x, y]) => new THREE.Vector2(x, y));
	const cone = wobble(new THREE.LatheGeometry(prof, 13), 5, 0.025, 113, 0.4);
	const parts = [part(cone, (c) => (Math.hypot(c.x, c.z) < 38 && c.y > 100 ? 'basalt' : c.y > 62 ? 'rock_ash' : 'basalt'))];
	parts.push(part(place(new THREE.CylinderGeometry(27.5, 27.5, 1, 13), { y: 104.2 }), 'lava'));
	parts.push(part(wobble(place(new THREE.IcosahedronGeometry(16, 1), { y: 104.6, sy: 0.15 }), 3, 0.15, 3), 'lava_hot'));
	for (const a of [0.5, 2.6, 4.4]) {
		const pts = [[40, 118], [58, 86], [76, 56], [92, 26]].map(([d, y]) => new THREE.Vector3(Math.cos(a) * d, y + 1.5, Math.sin(a) * d));
		parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 10, 3, 4, false), 'ember'));
	}
	return merge(parts);
}

// ---------- 白阶（棉花堡）：四层白色梯台一层层往后收，每层台面一圈白边围着浅蓝水池 ----------
function travertine() {
	const r = rng(114);
	const parts = [];
	for (let k = 0; k < 4; k++) {
		const rx = 82 - 15 * k, rz = 66 - 12 * k, top = 9 + 10 * k;
		const prof = [[0.001, -2], [1, -2], [1.01, top - 2], [0.98, top], [0.8, top], [0.78, top - 1.6], [0.001, top - 1.6]].map(([a, b]) => new THREE.Vector2(a, b));
		const g = new THREE.LatheGeometry(prof, 14);
		place(g, { sx: rx, sz: rz });
		wobble(g, 2, 0.06, 114 + k, 0);
		place(g, { x: -k * 13 });
		parts.push(part(g, (c) => (Math.hypot((c.x + k * 13) / rx, c.z / rz) < 0.79 && c.y < top - 1 ? 'pool' : k % 2 ? 'travertine' : 'chalk_shade')));
	}
	return merge(parts);
}

export const WONDERS = [
	{ name: 'Prim_Wonder_Horn', build: horn },
	{ name: 'Prim_Wonder_SkyMain', build: skyMain },
	{ name: 'Prim_Wonder_SkySide', build: skySide },
	{ name: 'Prim_Wonder_Uluru', build: uluru },
	{ name: 'Prim_Wonder_CapDanxia', build: () => merge([cap('danxia_cap')]) },
	{ name: 'Prim_Wonder_CapWhite', build: () => merge([cap('travertine')]) },
	{ name: 'Prim_Wonder_SkirtDanxia', build: () => skirt(['danxia_cap', 'danxia_red', 'danxia_orange', 'danxia_red', 'danxia_yellow', 'danxia_cap']) },
	{ name: 'Prim_Wonder_SkirtWhite', build: () => skirt(['travertine', 'chalk_shade', 'travertine', 'chalk_shade']) },
	{ name: 'Prim_Wonder_ChalkWall', build: chalkWall },
	{ name: 'Prim_Wonder_BasaltSteps', build: basaltSteps },
	{ name: 'Prim_Wonder_Karst_A', build: () => karst(110, 5, 55, 125) },
	{ name: 'Prim_Wonder_Karst_B', build: () => karst(111, 4, 40, 90) },
	{ name: 'Prim_Wonder_BoneReef', build: boneReef },
	{ name: 'Prim_Wonder_Vesuvius', build: vesuvius },
	{ name: 'Prim_Wonder_Travertine', build: travertine },
];
