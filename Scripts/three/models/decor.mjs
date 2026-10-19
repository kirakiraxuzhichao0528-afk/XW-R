// 地貌装饰（MapDecor.csv；美术总纲第三节、A1-07：矮而稀，不高过 40 厘米）。
// 水上的（珊瑚、浮冰）以水面为 y = 0，下半截沉在水下（A1-09）。
import { THREE, part, place, merge, wobble, bend, rng } from '../lib.mjs';

// ---------- 芦苇 / 香蒲 ----------
export function reeds(seed) {
	const r = rng(seed);
	const parts = [];
	const count = 8 + Math.floor(r() * 3);
	for (let i = 0; i < count; i++) {
		const a = r() * Math.PI * 2, d = r() * 10;
		const x = Math.cos(a) * d, z = Math.sin(a) * d;
		const h = r.range(20, 30);
		const lx = r.range(-4, 4), lz = r.range(-4, 4);
		const col = ['reed', 'reed', 'reed_dry', 'reed_dark'][Math.floor(r() * 4)];
		const stalk = new THREE.ConeGeometry(r.range(1.6, 2.2), h, 4, 3);
		place(stalk, { y: h / 2 - 2, ry: r() * Math.PI });
		bend(stalk, lx, lz, h);
		parts.push(part(place(stalk, { x, z }), col));
		if (i % 3 === 0) {       // 蒲棒
			const t = 0.72;
			const head = new THREE.CapsuleGeometry(2.1, 3.6, 2, 6);
			place(head, { x: x + lx * t * t, y: h * t - 2, z: z + lz * t * t });
			parts.push(part(head, 'cattail'));
		}
	}
	for (let i = 0; i < 4; i++) {   // 几片宽叶
		const a = r() * Math.PI * 2;
		const h = r.range(12, 18);
		const blade = new THREE.BoxGeometry(2.6, h, 0.5, 1, 3, 1);
		place(blade, { y: h / 2 - 2, ry: a });
		bend(blade, Math.cos(a) * 7, Math.sin(a) * 7, h);
		parts.push(part(place(blade, { x: Math.cos(a) * 3, z: Math.sin(a) * 3 }), 'reed_dark'));
	}
	return merge(parts);
}

// ---------- 珊瑚 ----------
export function coralBranch(seed) {
	const r = rng(seed);
	const main = r() < 0.5 ? 'coral_pink' : 'coral_orange';
	const parts = [part(wobble(place(new THREE.IcosahedronGeometry(7, 1), { y: -3, sy: 0.55 }), 1.5, 0.2, seed), 'coral_cream')];
	const n = 5 + Math.floor(r() * 3);
	for (let i = 0; i < n; i++) {
		const a = (i / n) * Math.PI * 2 + r.range(-0.4, 0.4);
		const out = r.range(4, 8), h = r.range(7, 11);
		const pts = [
			new THREE.Vector3(Math.cos(a) * 2, -4, Math.sin(a) * 2),
			new THREE.Vector3(Math.cos(a) * out * 0.4, h * 0.45, Math.sin(a) * out * 0.4),
			new THREE.Vector3(Math.cos(a) * out, h, Math.sin(a) * out),
		];
		const col = i % 2 ? main : 'coral_pink';
		parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 5, 1.7, 5, false), col));
		parts.push(part(place(new THREE.IcosahedronGeometry(2.1, 0), { x: pts[2].x, y: pts[2].y, z: pts[2].z }), col));
	}
	return merge(parts);
}

export function coralTable(seed) {
	const r = rng(seed);
	return merge([
		part(place(new THREE.CylinderGeometry(2.2, 2.8, 9, 6), { y: -0.5 }), 'coral_cream'),
		part(wobble(place(new THREE.CylinderGeometry(11, 9, 2.2, 10), { y: 4.6, rz: 0.12 }), 1.4, 0.15, seed), 'coral_purple'),
		part(wobble(place(new THREE.IcosahedronGeometry(6, 1), { x: 9, y: -1, z: 4, sy: 0.7 }), 1.0, 0.25, seed + 1), 'coral_orange'),
		part(wobble(place(new THREE.IcosahedronGeometry(4, 1), { x: -7, y: -2, z: 6, sy: 0.8 }), 0.8, 0.25, seed + 2), 'coral_pink'),
		part(place(new THREE.IcosahedronGeometry(2.2, 0), { x: r.range(-3, 3), y: 6.4, z: r.range(-3, 3) }), 'coral_pink'),
	]);
}

// ---------- 浮冰 ----------
function floeSlab(r, cx, cz, radius, y0, y1) {
	const shape = new THREE.Shape();
	const n = 7;
	for (let i = 0; i < n; i++) {
		const a = (i / n) * Math.PI * 2 + r.range(-0.3, 0.3);
		const rr = radius * r.range(0.75, 1.2);
		i ? shape.lineTo(Math.cos(a) * rr, Math.sin(a) * rr) : shape.moveTo(Math.cos(a) * rr, Math.sin(a) * rr);
	}
	const depth = y1 - y0 - 2;
	const g = new THREE.ExtrudeGeometry(shape, { depth, bevelEnabled: true, bevelThickness: 1, bevelSize: 1.4, bevelSegments: 1 });
	g.rotateX(-Math.PI / 2);   // 挤出方向朝上
	place(g, { x: cx, y: y0 + 1, z: cz });
	return part(g, (c) => (c.y > y1 - 1.2 ? 'ice_top' : 'ice_side'));
}

function iceFloe(seed) {
	const r = rng(seed);
	const parts = [floeSlab(r, 0, 0, r.range(20, 24), -5, 3)];
	if (seed % 2) { parts.push(floeSlab(r, 30, -8, r.range(9, 11), -4, 2)); }
	parts.push(part(wobble(place(new THREE.IcosahedronGeometry(5.5, 1), { x: r.range(-6, 6), y: 3.2, z: r.range(-6, 6), sy: 0.45 }), 1, 0.2, seed), 'snow'));
	return merge(parts);
}

// ---------- 火山口 ----------
function volcanoCrater(seed) {
	const r = rng(seed);
	const prof = [[0.5, 23.8], [11, 23.8], [15.5, 29.5], [18, 30], [22, 27], [30, 18], [38, 8], [44, -2]].reverse()
		.map(([x, y]) => new THREE.Vector2(x, y));
	const cone = new THREE.LatheGeometry(prof, 11);
	wobble(cone, 2.2, 0.06, seed);
	const parts = [part(cone, (c) => {
		const rad = Math.hypot(c.x, c.z);
		if (rad < 16) { return 'basalt'; }          // 口内壁
		return c.y > 17 ? 'rock_ash' : 'basalt';
	})];
	parts.push(part(place(new THREE.CylinderGeometry(11.5, 11.5, 0.8, 11), { y: 24 }), 'lava'));
	parts.push(part(wobble(place(new THREE.IcosahedronGeometry(6.5, 1), { y: 24.4, sy: 0.18 }), 1.2, 0.3, seed), 'lava_hot'));
	for (const a of [0.6, 2.4, 4.3]) {     // 熔岩痕：顺着外坡往下
		const pts = [[16.5, 29.6], [24, 24], [33, 13]].map(([d, y]) => new THREE.Vector3(Math.cos(a) * d, y + 0.8, Math.sin(a) * d));
		parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 6, 1.5, 4, false), 'ember'));
	}
	return merge(parts);
}

// ---------- 地热口 ----------
function geoVent(seed, puffs) {
	const r = rng(seed);
	const prof = [[0.5, 4.6], [5, 4.6], [6.5, 6.6], [9, 6], [13, 3], [15.5, -1]].reverse().map(([x, y]) => new THREE.Vector2(x, y));
	const mound = wobble(new THREE.LatheGeometry(prof, 10), 1.2, 0.12, seed);
	const parts = [part(mound, (c) => (Math.hypot(c.x, c.z) < 5.5 ? 'window' : c.y > 4 ? 'rock_ash' : 'mud'))];
	const n = 4 + Math.floor(r() * 3);
	for (let i = 0; i < n; i++) {      // 硫磺结晶
		const a = r() * Math.PI * 2, d = r.range(7, 12), h = r.range(4, 7);
		const crystal = place(new THREE.ConeGeometry(1.5, h, 4), { y: h / 2 + 1.5, rz: r.range(-0.4, 0.4), rx: r.range(-0.4, 0.4) });
		parts.push(part(place(crystal, { x: Math.cos(a) * d, z: Math.sin(a) * d }), 'sulfur'));
	}
	let y = 10;
	for (let k = 0; k < puffs; k++) {  // 一缕蒸汽
		const s = 4 + k * 1.3;
		parts.push(part(wobble(place(new THREE.IcosahedronGeometry(s, 1), { x: r.range(-2, 2) + k * 1.6, y, z: r.range(-2, 2), sy: 0.8 }), s * 0.18, 0.2, seed + k), 'steam'));
		y += s * 1.35;
	}
	return merge(parts);
}

export const DECOR = [
	{ name: 'Prim_Reeds_A', build: () => reeds(11) },
	{ name: 'Prim_Reeds_B', build: () => reeds(12) },
	{ name: 'Prim_Coral_A', build: () => coralBranch(21) },
	{ name: 'Prim_Coral_B', build: () => coralTable(22) },
	{ name: 'Prim_Coral_C', build: () => coralBranch(23) },
	{ name: 'Prim_IceFloe_A', build: () => iceFloe(31) },
	{ name: 'Prim_IceFloe_B', build: () => iceFloe(32) },
	{ name: 'Prim_VolcanoCrater', build: () => volcanoCrater(41) },
	{ name: 'Prim_GeoVent_A', build: () => geoVent(51, 3) },
	{ name: 'Prim_GeoVent_B', build: () => geoVent(52, 4) },
];
