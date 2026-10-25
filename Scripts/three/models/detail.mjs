// 精细零件（2026-10-25 用户：「细节太差，都得加精细度」）：倒角方块、逐块砌的石墙、木板墙、木骨架、
// 一片片的瓦 / 木瓦 / 茅草顶、带框与暖光的窗、带铁箍的门、桶箱袋罐等小道具。都返回 part 过的几何，丢进 merge。
// 面数放宽：一栋楼 3k ~ 10k 三角形，神迹 1 万 ~ 3 万（远景走 HISM，每张图神迹只有几个）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo } from './relics.mjs';

const pick = (r, cols) => cols[Math.floor(r() * cols.length) % cols.length];

/** 倒角方块（棱边一圈小斜面，受光时出高光，比直角方块精致得多）；底在 y */
export function cbox(w, h, d, col, { x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0, b = null } = {}) {
	const bev = Math.min(b ?? Math.min(w, h, d) * 0.12, w / 2 - 0.05, h / 2 - 0.05, d / 2 - 0.05);
	const s = new THREE.Shape();
	const hw = w / 2 - bev, hh = h / 2 - bev;
	s.moveTo(-hw, -hh); s.lineTo(hw, -hh); s.lineTo(hw, hh); s.lineTo(-hw, hh); s.lineTo(-hw, -hh);
	const g = new THREE.ExtrudeGeometry(s, { depth: Math.max(0.01, d - bev * 2), bevelEnabled: bev > 0.02, bevelThickness: bev, bevelSize: bev, bevelSegments: 1, curveSegments: 1 });
	g.translate(0, 0, -(d - bev * 2) / 2);
	place(g, { x, y: y + h / 2, z, rx, ry, rz });
	return part(g, col);
}

/** 石砌墙：一层层错缝的石块（每块略凸、大小与颜色抖动），缝里是深色灰浆。墙面朝 ±Z，宽 w（X）、高 h、厚 d */
export function stoneWall(w, h, d, { x = 0, y = 0, z = 0, ry = 0, cols = ['bone_warm', 'marble_shade', 'sandstone'], mortar = 'ink_light', course = 4, block = 7, seed = 1, rough = 0.5 } = {}) {
	const r = rng(seed);
	const parts = [cbox(w - 0.4, h - 0.2, d - 0.6, mortar, { b: 0.1 })];
	const rows = Math.max(1, Math.round(h / course)), ch = h / rows;
	for (let i = 0; i < rows; i++) {
		let xx = -w / 2 + (i % 2 ? block * 0.5 : 0) * r.range(0.6, 1);
		const first = xx;
		xx = -w / 2;
		let k = 0;
		while (xx < w / 2 - 0.5) {
			let bw = block * r.range(0.7, 1.25);
			if (k === 0 && i % 2) { bw *= 0.55; }
			bw = Math.min(bw, w / 2 - xx);
			parts.push(cbox(bw - 0.45, ch - 0.45, d + rough * r.range(0.2, 1), pick(r, cols), { x: xx + bw / 2, y: i * ch + 0.2, b: Math.min(0.5, ch * 0.12) }));
			xx += bw; k++;
		}
		void first;
	}
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 石砌体：四面都是错缝石块的实心块（台基、墙体、塔身）；top 给顶面盖一块压顶石板的颜色 */
export function masonry(w, h, d, { x = 0, y = 0, z = 0, ry = 0, cols = ['bone_warm', 'marble_shade', 'sandstone'], mortar = 'ink_light', course = 4, block = 7, seed = 1, top = null, rough = 0.5 } = {}) {
	const t = 1.4, o = { cols, mortar, course, block, rough };
	const parts = [cbox(w - 1, h - 0.1, d - 1, mortar, { b: 0.1 })];
	parts.push(stoneWall(w, h, t, { ...o, z: d / 2 - t / 2, seed }), stoneWall(w, h, t, { ...o, z: -d / 2 + t / 2, seed: seed + 1 }));
	parts.push(stoneWall(d - 2 * t, h, t, { ...o, ry: Math.PI / 2, x: w / 2 - t / 2, seed: seed + 2 }), stoneWall(d - 2 * t, h, t, { ...o, ry: Math.PI / 2, x: -w / 2 + t / 2, seed: seed + 3 }));
	if (top) { parts.push(cbox(w + 0.8, 1.1, d + 0.8, top, { y: h - 0.4, b: 0.3 })); }
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 圆形石砌体（圆塔、圆屋墙、井）：一圈圈错缝的弧形石块 */
export function roundMasonry(rad, h, { x = 0, y = 0, z = 0, cols = ['bone_warm', 'marble_shade'], mortar = 'ink_light', course = 4, block = 7, seed = 1, top = null } = {}) {
	const r = rng(seed);
	const parts = [part(place(new THREE.CylinderGeometry(rad - 0.6, rad - 0.6, h, 16), { y: h / 2 }), mortar)];
	const rows = Math.max(1, Math.round(h / course)), ch = h / rows;
	const n = Math.max(6, Math.round((2 * Math.PI * rad) / block));
	for (let i = 0; i < rows; i++) {
		for (let k = 0; k < n; k++) {
			const a0 = ((k + (i % 2) * 0.5) / n) * Math.PI * 2, da = (Math.PI * 2) / n;
			const g = new THREE.CylinderGeometry(rad + r.range(0, 0.4), rad + r.range(0, 0.4), ch - 0.4, 2, 1, false, a0 + 0.02, da - 0.04);
			place(g, { y: i * ch + ch / 2 });
			parts.push(part(g, pick(r, cols)));
		}
	}
	if (top) { parts.push(part(place(new THREE.CylinderGeometry(rad + 0.8, rad + 0.8, 1.1, 16), { y: h + 0.1 }), top)); }
	const m = merge(parts);
	m.translate(x, y, z);
	return m;
}

/** 木板墙：竖板一条条（深浅交替、略不齐），朝 ±Z */
export function plankWall(w, h, d, { x = 0, y = 0, z = 0, ry = 0, cols = ['wood', 'wood_dark'], plank = 3.2, seed = 2 } = {}) {
	const r = rng(seed);
	const parts = [];
	const n = Math.max(1, Math.round(w / plank)), pw = w / n;
	for (let k = 0; k < n; k++) { parts.push(cbox(pw - 0.25, h * r.range(0.97, 1.02), d, pick(r, cols), { x: -w / 2 + pw * (k + 0.5), b: 0.25 })); }
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 抹灰墙 + 木骨架（转角柱、横梁、斜撑），朝 ±Z：都铎 / 欧洲木骨架屋的样子 */
export function timberWall(w, h, d, { x = 0, y = 0, z = 0, ry = 0, plaster = 'bone_warm', timber = 'wood_dark', braces = true, seed = 3 } = {}) {
	const parts = [cbox(w, h, d, plaster, { b: 0.2 })];
	const t = 1.4, o = d / 2 + 0.25;
	for (const s of [-1, 1]) {
		parts.push(cbox(t, h, 0.8, timber, { x: -w / 2 + t / 2, z: s * o, b: 0.2 }), cbox(t, h, 0.8, timber, { x: w / 2 - t / 2, z: s * o, b: 0.2 }));
		parts.push(cbox(w, t, 0.8, timber, { y: h - t, z: s * o, b: 0.2 }), cbox(w, t, 0.8, timber, { y: 0, z: s * o, b: 0.2 }), cbox(w, t * 0.8, 0.8, timber, { y: h * 0.48, z: s * o, b: 0.2 }));
		const n = Math.max(1, Math.round(w / 10));
		for (let k = 1; k < n; k++) { parts.push(cbox(t * 0.8, h, 0.8, timber, { x: -w / 2 + (w * k) / n, z: s * o, b: 0.2 })); }
		if (braces) {
			const bw = w / n;
			parts.push(part(beam([-w / 2 + t, t, s * o], [-w / 2 + bw - t / 2, h * 0.48, s * o], t * 0.7, 0.7), timber), part(beam([w / 2 - t, t, s * o], [w / 2 - bw + t / 2, h * 0.48, s * o], t * 0.7, 0.7), timber));
		}
	}
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/**
 * 两坡顶（一片片铺）：屋脊沿 Z，跨度 w（X）、长 d、高 h，墙顶在 y。
 * kind：'tile'（筒瓦一垄垄）、'shingle'（木瓦错缝）、'thatch'（茅草厚层、毛边）。两头山墙用 gableCol 补上，带封檐板与屋脊。
 */
export function roof(w, d, h, y, { kind = 'tile', cols = ['cult_red', 'cult_red_dark'], over = 3, gableCol = 'bone_warm', trim = 'ink', ridge = 'ink', seed = 4, rows = null } = {}) {
	const r = rng(seed);
	const parts = [];
	const W = w / 2 + over, D = d / 2 + over;
	const slope = Math.hypot(W, h), ang = Math.atan2(h, W);
	const nRows = rows ?? Math.max(3, Math.round(slope / (kind === 'thatch' ? 4.2 : 3.2)));
	const rowL = slope / nRows;
	for (const s of [-1, 1]) {
		for (let i = 0; i < nRows; i++) {
			const t = (i + 0.5) / nRows;
			const cx = s * W * (1 - t), cy = y + h * t;
			if (kind === 'tile') {
				const n = Math.max(2, Math.round((2 * D) / 2.4)) | 1;
				for (let k = 0; k < n; k++) {
					const zz = -D + ((k + 0.5) * 2 * D) / n;
					// 筒瓦：盖瓦（窄、高）与底瓦（宽、低）一垄隔一垄，沿坡面法线抬起；每排略压住下一排
					const up = k % 2 ? 0.7 : 0.1;
					const shade = (i % 2 === 0 && k % 2) ? cols[1 % cols.length] : cols[0];
					parts.push(cbox(rowL * 1.08, k % 2 ? 1.1 : 0.7, k % 2 ? 1.7 : 2.9, shade, { x: cx + s * Math.sin(ang) * up, y: cy + Math.cos(ang) * up - 0.2, z: zz, rz: -s * ang, b: 0.28 }));
				}
			} else {
				const segs = kind === 'thatch' ? Math.max(2, Math.round((2 * D) / 7)) : Math.max(2, Math.round((2 * D) / 4.5));
				for (let k = 0; k < segs; k++) {
					const zz = -D + ((k + 0.5 + (kind === 'shingle' && i % 2 ? 0.5 : 0)) * 2 * D) / segs;
					if (zz > D) { continue; }
					const th = kind === 'thatch' ? 2.4 : 0.8;
					const g = new THREE.BoxGeometry(rowL * 1.35, th, ((2 * D) / segs) * (kind === 'thatch' ? 1.08 : 0.94), 1, 1, 1);
					if (kind === 'thatch') { wobble(g, 0.5, 0.4, seed + i * 31 + k, 0.4); }
					place(g, { x: cx, y: cy + th * 0.4, z: zz, rz: -s * ang + r.range(-0.03, 0.03) });
					parts.push(part(g, pick(r, cols)));
				}
			}
		}
	}
	// 屋面底板（填住瓦片之间的缝，从下面看也是实的）
	for (const s of [-1, 1]) { parts.push(part(place(new THREE.BoxGeometry(slope, 0.6, 2 * D), { x: s * W / 2, y: y + h / 2 - 0.2, rz: -s * ang }), kind === 'thatch' ? cols[cols.length - 1] : 'ink')); }
	// 山墙（两头三角）：抹灰或木板
	const tri = new THREE.Shape();
	tri.moveTo(-w / 2, 0); tri.lineTo(w / 2, 0); tri.lineTo(0, h * (w / 2) / W); tri.lineTo(-w / 2, 0);
	for (const s of [-1, 1]) {
		const g = new THREE.ExtrudeGeometry(tri, { depth: 1, bevelEnabled: false });
		g.translate(0, y, s > 0 ? d / 2 - 1 : -d / 2);
		parts.push(part(g, gableCol));
		// 封檐板（两条斜板）
		parts.push(part(beam([-W, y - 0.4, s * D], [0, y + h + 0.4, s * D], 1.6, 1.1), trim), part(beam([W, y - 0.4, s * D], [0, y + h + 0.4, s * D], 1.6, 1.1), trim));
	}
	// 屋脊
	if (kind === 'thatch') { parts.push(part(wobble(place(new THREE.CylinderGeometry(2.2, 2.2, 2 * D + 1, 6, 4), { y: y + h + 0.6, rx: Math.PI / 2 }), 0.4, 0.3, seed, 0.3), cols[cols.length - 1])); }
	else { parts.push(cbox(2.2, 1.6, 2 * D + 1.4, ridge, { y: y + h - 0.2, b: 0.4 })); }
	return merge(parts);
}

/** 圆锥顶（一圈圈铺）：茅草一层压一层的厚檐、或瓦片一圈圈错开；顶上收一个尖帽 */
export function conicalRoof(rad, h, y, { kind = 'thatch', cols = ['thatch', 'thatch_dark'], tip = 'ink', seg = 14, layers = null, seed = 6 } = {}) {
	const r = rng(seed);
	const parts = [];
	const n = layers ?? Math.max(3, Math.round(h / (kind === 'thatch' ? 4 : 3)));
	for (let i = 0; i < n; i++) {
		const t0 = i / n, t1 = (i + 1.25) / n;
		const r0 = rad * (1 - t0) + 0.6, r1 = Math.max(0.3, rad * (1 - Math.min(1, t1)));
		const hh = h * (Math.min(1, t1) - t0);
		const g = new THREE.CylinderGeometry(r1, r0, hh, seg, 1, true, (i % 2) * (Math.PI / seg), Math.PI * 2);
		if (kind === 'thatch') { wobble(g, 0.4, 0.4, seed + i, 0.3); }
		place(g, { y: y + h * t0 + hh / 2 });
		parts.push(part(g, (c, f) => (kind === 'thatch' ? (f % 5 ? cols[0] : cols[1 % cols.length]) : (Math.floor(f / 2) + i) % 2 ? cols[0] : cols[1 % cols.length])));
		// 每层的檐口厚边
		parts.push(part(place(new THREE.TorusGeometry(r0 - 0.2, kind === 'thatch' ? 0.9 : 0.5, 3, seg), { y: y + h * t0 + 0.2, rx: Math.PI / 2 }), kind === 'thatch' ? cols[1 % cols.length] : 'ink'));
	}
	parts.push(part(place(new THREE.CylinderGeometry(rad + 0.4, rad + 0.4, 0.8, seg, 1, false), { y: y + 0.1 }), kind === 'thatch' ? cols[1 % cols.length] : 'ink'));
	if (tip) { parts.push(part(place(new THREE.ConeGeometry(rad * 0.14 + 0.6, h * 0.22, 6), { y: y + h + h * 0.08 }), tip)); }
	return merge(parts);
}

/** 窗：深色窗洞、四边窗框、窗台，窗里一块暖光（自发光，暮色下像屋里点着灯）；可加两扇外开的百叶。贴在 z 面上、朝 +Z */
export function windowAt(x, y, z, w, h, { frame = 'wood_dark', glow = 'glow_gold', shutters = null, arch = false, ry = 0 } = {}) {
	const parts = [anim(cbox(w, h, 0.6, glow, { x, y, z: z + 0.1, b: 0.1 }), glow.startsWith('glow') ? 'window' : 'rigid', 1)];
	parts.push(cbox(w + 1.4, 0.9, 1.2, frame, { x, y: y + h, z: z + 0.4, b: 0.2 }), cbox(w + 1.8, 0.9, 1.8, frame, { x, y: y - 0.9, z: z + 0.6, b: 0.25 }));
	parts.push(cbox(0.8, h, 1.2, frame, { x: x - w / 2 - 0.4, y, z: z + 0.4, b: 0.2 }), cbox(0.8, h, 1.2, frame, { x: x + w / 2 + 0.4, y, z: z + 0.4, b: 0.2 }));
	parts.push(cbox(0.4, h, 0.8, frame, { x, y, z: z + 0.4, b: 0.1 }), cbox(w, 0.4, 0.8, frame, { x, y: y + h / 2, z: z + 0.4, b: 0.1 }));
	if (arch) { parts.push(part(place(new THREE.CylinderGeometry(w / 2 + 0.7, w / 2 + 0.7, 1.2, 8, 1, false, -Math.PI / 2, Math.PI), { x, y: y + h + 0.9, z: z + 0.4, rx: Math.PI / 2 }), frame)); }
	if (shutters) { for (const s of [-1, 1]) { parts.push(cbox(w / 2, h, 0.5, shutters, { x: x + s * (w * 0.75 + 0.9), y, z: z + 0.5, b: 0.1 })); } }
	const m = merge(parts);
	if (ry) { m.translate(-x, 0, -z); m.rotateY(ry); m.translate(x, 0, z); }
	return m;
}

/** 木门：两扇竖板门、铁箍、门框、门槛石，朝 +Z；archTop 为拱门（拱上一圈门楣石） */
export function plankDoor(x, z, w, h, { y = 0, wood = 'wood', frame = 'ink', archTop = true, ry = 0 } = {}) {
	const parts = [];
	const n = Math.max(3, Math.round(w / 1.6));
	for (let k = 0; k < n; k++) { parts.push(cbox(w / n - 0.12, h, 0.7, k % 2 ? wood : 'wood_dark', { x: x - w / 2 + (w * (k + 0.5)) / n, y, z: z + 0.3, b: 0.1 })); }
	for (const t of [0.25, 0.7]) { parts.push(cbox(w, 0.5, 0.9, 'iron', { x, y: y + h * t, z: z + 0.5, b: 0.1 })); }
	parts.push(part(place(ico(0.35, 0), { x: x + w * 0.3, y: y + h * 0.48, z: z + 1 }), 'gold'));
	parts.push(cbox(1.4, h + 0.6, 1.6, frame, { x: x - w / 2 - 0.7, y, z: z + 0.4, b: 0.25 }), cbox(1.4, h + 0.6, 1.6, frame, { x: x + w / 2 + 0.7, y, z: z + 0.4, b: 0.25 }));
	if (archTop) {
		const ring = new THREE.TorusGeometry(w / 2 + 0.7, 0.8, 4, 10, Math.PI);
		parts.push(part(place(ring, { x, y: y + h, z: z + 0.4 }), frame));
		parts.push(part(place(new THREE.CircleGeometry(w / 2, 10, 0, Math.PI), { x, y: y + h, z: z + 0.25 }), 'wood_dark'));
	} else { parts.push(cbox(w + 2.8, 1.4, 1.8, frame, { x, y: y + h, z: z + 0.4, b: 0.3 })); }
	parts.push(cbox(w + 3, 0.8, 3, 'granite', { x, y: y - 0.4, z: z + 1.4, b: 0.3 }));
	const m = merge(parts);
	if (ry) { m.translate(-x, 0, -z); m.rotateY(ry); m.translate(x, 0, z); }
	return m;
}

/** 石砌烟囱，顶上冒一点火光 */
export function chimney(x, y, z, h, { cols = ['brick', 'brick_dark'], glow = 'glow_gold', seed = 5 } = {}) {
	const parts = [stoneWall(5, h, 5, { x, y, z, cols, mortar: 'ink', course: 2.4, block: 2.6, seed, rough: 0.3 })];
	parts.push(cbox(6.4, 1.2, 6.4, 'ink_light', { x, y: y + h, z, b: 0.3 }));
	if (glow) { parts.push(anim(part(place(new THREE.OctahedronGeometry(1.4, 0), { x, y: y + h + 2.4, z, sy: 1.6 }), glow), 'flame', 'height')); }
	parts.push(marker('smoke', x, y + h + 1.5, z));
	return merge(parts);
}

/** 木桶（两道铁箍） */
export function barrel(x, y, z, s = 1, col = 'wood') {
	const g = lathe([[0.01, 0], [2.2 * s, 0], [2.6 * s, 2.4 * s], [2.2 * s, 4.8 * s], [0.01, 4.8 * s]], 10);
	g.translate(x, y, z);
	return merge([part(g, col), part(place(new THREE.TorusGeometry(2.5 * s, 0.22 * s, 3, 10), { x, y: y + 1.2 * s, z, rx: Math.PI / 2 }), 'iron'), part(place(new THREE.TorusGeometry(2.5 * s, 0.22 * s, 3, 10), { x, y: y + 3.6 * s, z, rx: Math.PI / 2 }), 'iron')]);
}

/** 木箱（四边加框、对角一条斜板） */
export function crate(x, y, z, s = 4, { ry = 0, col = 'wood' } = {}) {
	const parts = [cbox(s, s, s, col, { b: s * 0.06 })];
	for (const sz of [-1, 1]) { parts.push(part(beam([-s / 2 + 0.4, 0.4, sz * (s / 2 + 0.15)], [s / 2 - 0.4, s - 0.4, sz * (s / 2 + 0.15)], s * 0.14, 0.3), 'wood_dark')); }
	parts.push(cbox(s + 0.3, s * 0.12, s + 0.3, 'wood_dark', { y: 0, b: 0.1 }), cbox(s + 0.3, s * 0.12, s + 0.3, 'wood_dark', { y: s * 0.88, b: 0.1 }));
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 麻袋（鼓的、顶上一撮扎口） */
export function sack(x, y, z, s = 1, col = 'thatch') {
	return merge([part(wobble(place(new THREE.SphereGeometry(2 * s, 8, 6), { x, y: y + 1.7 * s, z, sy: 0.9 }), 0.25 * s, 0.4, x * 3 + z, 0.3), col), part(place(new THREE.ConeGeometry(0.7 * s, 1.4 * s, 5), { x, y: y + 3.6 * s, z }), 'thatch_dark')]);
}

/** 陶罐 / 双耳瓶 */
export function pot(x, y, z, s = 1, col = 'terracotta', amphora = false) {
	const prof = amphora ? [[0.01, 0], [0.8, 0.2], [2.2, 2], [2.4, 3.6], [1.2, 5.4], [0.9, 6.6], [1.3, 7.2], [0.01, 7.2]] : [[0.01, 0], [1.6, 0.3], [2.4, 2], [2, 3.6], [1.3, 4.4], [1.6, 4.9], [0.01, 4.9]];
	const g = lathe(prof.map(([a, b]) => [a * s, b * s]), 9);
	g.translate(x, y, z);
	const parts = [part(g, (c, f) => (c.y > y + (amphora ? 5.6 : 3.8) * s ? 'cult_red_dark' : col))];
	if (amphora) { for (const sx of [-1, 1]) { parts.push(part(place(new THREE.TorusGeometry(0.9 * s, 0.22 * s, 3, 6, Math.PI), { x: x + sx * 1.3 * s, y: y + 5.6 * s, z, rz: sx * 1.2 }), col)); } }
	return merge(parts);
}

/** 柴堆（圆木横放两三层） */
export function woodpile(x, y, z, len = 10, { ry = 0 } = {}) {
	const parts = [];
	for (let row = 0; row < 3; row++) {
		for (let k = 0; k < 4 - row; k++) { parts.push(part(place(new THREE.CylinderGeometry(1.1, 1.1, len, 7), { x: (k - (3 - row) / 2) * 2.2, y: 1.1 + row * 1.9, rz: Math.PI / 2, ry: Math.PI / 2 }), (c, f) => (f < 14 ? 'log_end' : 'wood'))); }
	}
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 立在杆上的灯笼（铁框、发光） */
export function lanternPost(x, y, z, h = 12, glow = 'glow_gold') {
	return merge([cbox(0.9, h, 0.9, 'ink', { x, y, z, b: 0.2 }), part(beam([x, y + h - 0.5, z], [x + 3, y + h - 0.5, z], 0.6, 0.6), 'ink'), cbox(1.8, 2.4, 1.8, glow, { x: x + 3, y: y + h - 3.6, z, b: 0.2 }), part(place(new THREE.ConeGeometry(1.6, 1.2, 4), { x: x + 3, y: y + h - 0.6, z, ry: Math.PI / 4 }), 'ink')]);
}

/** 石台阶（一级级倒角石条），沿 +Z 往下 */
export function stoneSteps(w, n, stepH, stepD, z0, { y = 0, x = 0, cols = ['bone_warm', 'marble_shade'] } = {}) {
	const parts = [];
	for (let i = 0; i < n; i++) { parts.push(cbox(w, stepH * (n - i), stepD, cols[i % cols.length], { x, y, z: z0 + stepD * (i + 0.5), b: 0.3 })); }
	return merge(parts);
}

/** 柱子（倒角柱础、带凹槽的柱身、柱头），古典味 */
export function fineColumn(x, z, h, r, { y = 0, col = 'marble', cap = 'marble_shade', flutes = 10 } = {}) {
	const parts = [cbox(r * 2.8, r * 0.5, r * 2.8, cap, { x, y, z, b: r * 0.15 }), part(place(new THREE.CylinderGeometry(r * 1.25, r * 1.35, r * 0.5, 12), { x, y: y + r * 0.75, z }), cap)];
	parts.push(part(place(new THREE.CylinderGeometry(r * 0.88, r, h - r * 2.2, flutes, 1), { x, y: y + r + (h - r * 2.2) / 2, z }), (c, f) => (f % 2 ? col : cap)));
	parts.push(part(place(new THREE.CylinderGeometry(r * 1.3, r * 0.9, r * 0.6, 12), { x, y: y + h - r * 0.9, z }), cap), cbox(r * 2.9, r * 0.6, r * 2.9, cap, { x, y: y + h - r * 0.6, z, b: r * 0.12 }));
	return merge(parts);
}

/** 檐口线脚：沿矩形一圈的横条（墙顶的收边） */
export function cornice(w, d, y, col = 'ink', t = 1.2) {
	return merge([cbox(w + t * 2, t, t * 1.6, col, { y, z: d / 2 + t * 0.3, b: 0.2 }), cbox(w + t * 2, t, t * 1.6, col, { y, z: -d / 2 - t * 0.3, b: 0.2 }), cbox(t * 1.6, t, d, col, { y, x: w / 2 + t * 0.3, b: 0.2 }), cbox(t * 1.6, t, d, col, { y, x: -w / 2 - t * 0.3, b: 0.2 })]);
}

/** 地上的小杂物一簇（桶、箱、袋、罐随机组合） */
export function clutter(x, z, n, seed, { y = 0, spread = 6 } = {}) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) {
		const xx = x + r.range(-spread, spread), zz = z + r.range(-spread * 0.6, spread * 0.6), t = r();
		parts.push(t < 0.3 ? barrel(xx, y, zz, r.range(0.7, 1)) : t < 0.55 ? crate(xx, y, zz, r.range(3, 4.5), { ry: r() }) : t < 0.8 ? sack(xx, y, zz, r.range(0.7, 1)) : pot(xx, y, zz, r.range(0.7, 1), 'terracotta', r() < 0.5));
	}
	return merge(parts);
}

export { pick };
