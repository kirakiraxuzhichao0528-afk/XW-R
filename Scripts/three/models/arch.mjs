// 建筑类低模共用零件（2026-10-25 低模重做，用户定：不沿用旧低模，配色走《咩咩启示录》）。
// 造型语言：敦实、略歪（每件随机一点倾斜，手作感）、屋顶高尖出檐、深色收边；墙骨白，屋顶祭红 / 暗紫，木件墨褐，点缀金与小烛光。
// 坐标：Y 朝上、厘米；门朝 +Z（MapModels 里 Yaw 180 转成朝镜头）；原点在底面中心。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { V2, lathe, ico, v3, taperGeo } from './relics.mjs';

export { THREE, part, place, merge, wobble, beam, rng, V2, lathe, ico, v3, taperGeo };

/** 让一件几何略歪：顶部朝一边偏 lean（厘米），手作感；在 part 之前调用 */
export function crook(g, lean, seed = 1, height = null) {
	const r = rng(seed);
	g.computeBoundingBox();
	const h = height ?? Math.max(1, g.boundingBox.max.y - g.boundingBox.min.y), y0 = g.boundingBox.min.y;
	const dx = r.range(-lean, lean), dz = r.range(-lean, lean);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const t = (p.getY(i) - y0) / h;
		p.setX(i, p.getX(i) + dx * t);
		p.setZ(i, p.getZ(i) + dz * t);
	}
	return g;
}

/** 方块（底在 y） */
export const box = (w, h, d, col, t = {}) => part(place(new THREE.BoxGeometry(w, h, d), { ...t, y: (t.y ?? 0) + h / 2 }), col);
/** 圆柱（底在 y） */
export const cyl = (r0, r1, h, col, seg = 8, t = {}) => part(place(new THREE.CylinderGeometry(r1, r0, h, seg), { ...t, y: (t.y ?? 0) + h / 2 }), col);
/** 圆锥（底在 y） */
export const cone = (r, h, col, seg = 8, t = {}) => part(place(new THREE.ConeGeometry(r, h, seg), { ...t, y: (t.y ?? 0) + h / 2 }), col);

/** 两坡顶：沿 Z 方向是屋脊（宽 w 跨 X、长 d），高 h，出檐 over；墙顶在 y；带一道深色收边的山墙 */
export function gable(w, d, h, y, col, { over = 3, trim = 'ink', ridge = null } = {}) {
	const W = w / 2 + over, D = d / 2 + over;
	const tri = new THREE.Shape();
	tri.moveTo(-W, 0); tri.lineTo(W, 0); tri.lineTo(0, h); tri.lineTo(-W, 0);
	const g = new THREE.ExtrudeGeometry(tri, { depth: D * 2, bevelEnabled: false });
	g.translate(0, y, -D);
	const parts = [part(g, col)];
	parts.push(part(place(new THREE.BoxGeometry(1.4, 1.4, d + over * 2 + 1), { y: y + h + 0.3 }), ridge ?? trim));
	for (const s of [-1, 1]) { parts.push(part(beam([-W, y - 0.3, s * (D + 0.2)], [0, y + h + 0.2, s * (D + 0.2)], 1.3, 1.3), trim), part(beam([W, y - 0.3, s * (D + 0.2)], [0, y + h + 0.2, s * (D + 0.2)], 1.3, 1.3), trim)); }
	return merge(parts);
}

/** 圆锥顶（尖顶帐、塔帽）：带一圈深色檐口 */
export function coneRoof(r, h, y, col, { seg = 8, trim = 'ink', tip = null } = {}) {
	const parts = [cone(r, h, col, seg, { y }), cyl(r * 1.02, r * 1.02, 1.2, trim, seg, { y: y - 0.6 })];
	if (tip) { parts.push(part(place(ico(r * 0.12, 0), { y: y + h + r * 0.08 }), tip)); }
	return merge(parts);
}

/** 门洞（贴在墙面 z 处）：拱顶深色门洞 + 门框 */
export function door(x, z, w, h, { y = 0, frame = 'ink', hole = 'ink' } = {}) {
	const parts = [box(w, h * 0.75, 1, hole, { x, y, z: z + 0.3 })];
	parts.push(part(place(new THREE.CylinderGeometry(w / 2, w / 2, 1, 8, 1, false, 0, Math.PI), { x, y: y + h * 0.75, z: z + 0.3, rx: Math.PI / 2, rz: Math.PI / 2 }), hole));
	parts.push(box(1.2, h * 0.8, 1.6, frame, { x: x - w / 2 - 0.6, y, z: z + 0.4 }), box(1.2, h * 0.8, 1.6, frame, { x: x + w / 2 + 0.6, y, z: z + 0.4 }));
	return merge(parts);
}

/** 小烛 / 灯：一根蜡烛加一颗发光的火 */
export function candle(x, y, z, h = 3, glow = 'glow_gold') {
	return merge([cyl(0.6, 0.6, h, 'bone_warm', 5, { x, y, z }), anim(part(place(new THREE.OctahedronGeometry(0.9, 0), { x, y: y + h + 0.8, z, sy: 1.6 }), glow), 'flame', 'height')]);
}

/** 眼纹徽记（贴在墙上，朝 +Z）：本作「神在看」的母题 */
export function sigil(x, y, z, s, glow = 'glow_red', ring = 'gold') {
	const parts = [part(place(new THREE.TorusGeometry(s, s * 0.14, 4, 12), { x, y, z }), ring)];
	parts.push(part(place(new THREE.SphereGeometry(1, 8, 4), { x, y, z: z + 0.2, sx: s * 0.75, sy: s * 0.42, sz: 0.5 }), 'bone_warm'));
	parts.push(part(place(new THREE.SphereGeometry(1, 6, 4), { x, y, z: z + 0.6, sx: s * 0.28, sy: s * 0.28, sz: 0.5 }), glow));
	return merge(parts);
}

/** 柱子（带柱础、柱头） */
export function column(x, z, h, r, col = 'marble', { y = 0, cap = null, seg = 8 } = {}) {
	return merge([cyl(r * 1.3, r * 1.3, r * 0.6, cap ?? col, seg, { x, y, z }), cyl(r, r * 0.86, h - r * 1.2, col, seg, { x, y: y + r * 0.6, z }), box(r * 2.8, r * 0.6, r * 2.8, cap ?? col, { x, y: y + h - r * 0.6, z })]);
}

/** 台阶：沿 +Z 往下，n 级，总宽 w */
export function steps(w, n, stepH, stepD, z0, col, { y = 0, x = 0 } = {}) {
	const parts = [];
	for (let i = 0; i < n; i++) { parts.push(box(w, stepH * (n - i), stepD, col, { x, y, z: z0 + stepD * (i + 0.5) })); }
	return merge(parts);
}

/** 一圈栅栏 / 木桩：沿多边形点列，桩间距 gap */
export function palisade(pts, h, col = 'wood_dark', gap = 5, { y = 0, pointed = true, skip = null } = {}) {
	const parts = [];
	for (let i = 0; i < pts.length - 1; i++) {
		const [x0, z0] = pts[i], [x1, z1] = pts[i + 1];
		const len = Math.hypot(x1 - x0, z1 - z0), n = Math.max(1, Math.round(len / gap));
		for (let k = 0; k < n; k++) {
			const t = k / n, x = x0 + (x1 - x0) * t, z = z0 + (z1 - z0) * t;
			if (skip && skip(x, z)) { continue; }
			const hh = h * (0.85 + 0.3 * ((k * 7 + i * 3) % 5) / 5);
			parts.push(cyl(1.1, 1, hh, col, 5, { x, y, z }));
			if (pointed) { parts.push(cone(1.1, 2.4, col, 5, { x, y: y + hh, z })); }
		}
	}
	return merge(parts);
}

/** 六边形底座（区域格）：外接 R、厚 h，上表面颜色 top、侧面 side；可以给一个按位置取色的函数 */
export function hexBase(R, h, top, side = 'ink_light', seg = 6) {
	const g = new THREE.CylinderGeometry(R, R + 1.5, h, seg, 1);
	place(g, { y: h / 2, ry: 0 });
	return part(g, (c, f) => (c.y > h - 0.2 ? (typeof top === 'function' ? top(c, f) : top) : side));
}

/** 石板铺地：半径 rad 的圆里按错缝网格铺满，石板间留缝；n 是保留参数（不用了），cols 轮流取色 */
export function paving(rad, n, y, cols, seed, size = 7) {
	const r = rng(seed);
	const parts = [];
	const step = size * 1.08;
	for (let j = -Math.ceil(rad / step); j <= Math.ceil(rad / step); j++) {
		for (let i = -Math.ceil(rad / step); i <= Math.ceil(rad / step); i++) {
			const x = i * step + (j % 2 ? step / 2 : 0), z = j * step;
			if (Math.hypot(x, z) > rad) { continue; }
			parts.push(box(size * r.range(0.86, 0.98), 0.7, size * r.range(0.86, 0.98), cols[Math.floor(r() * cols.length)], { x: x + r.range(-0.4, 0.4), y, z: z + r.range(-0.4, 0.4), ry: r.range(-0.05, 0.05) }));
		}
	}
	return merge(parts);
}

/** 文明色布条 / 幡（A = 0.5，乘文明色） */
export function flag(x, z, h, { y = 0, w = 7, pole = 'ink', ry = 0 } = {}) {
	const parts = [cyl(0.55, 0.45, h, pole, 5, { x, y, z })];
	const cloth = new THREE.BoxGeometry(0.4, h * 0.38, w, 1, 2, 3);
	const p = cloth.attributes.position;
	for (let i = 0; i < p.count; i++) { p.setX(i, p.getX(i) + Math.sin(p.getZ(i) * 0.5) * 0.9); }
	place(cloth, { x, y: y + h * 0.76, z: z + w / 2 + 0.5 });
	parts.push(part(cloth, 'civ'));
	parts.push(part(place(new THREE.OctahedronGeometry(1, 0), { x, y: y + h + 0.8, z }), 'gold'));
	const m = merge(parts);
	if (ry) { m.translate(-x, 0, -z); m.rotateY(ry); m.translate(x, 0, z); }
	return m;
}

/** 草皮 / 茅草顶的一团（圆鼓） */
export function thatchMound(r, h, y, col = 'thatch', x = 0, z = 0, seed = 1) {
	return part(wobble(place(new THREE.SphereGeometry(r, 10, 5, 0, Math.PI * 2, 0, Math.PI / 2), { x, y, z, sy: h / r }), r * 0.06, 0.2, seed, 0.3), (c, f) => (f % 4 ? col : col === 'thatch' ? 'thatch_dark' : col));
}

/** 几颗头骨（祭品、装饰；咩咩味） */
export function skulls(cx, cz, n, y = 0, s = 2.2, seed = 1) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) {
		const x = cx + r.range(-s * 2, s * 2), z = cz + r.range(-s * 2, s * 2);
		parts.push(part(place(ico(s, 1), { x, y: y + s * 0.8, z, sy: 0.9 }), 'bone_warm'));
		for (const sx of [-1, 1]) { parts.push(part(place(ico(s * 0.28, 0), { x: x + sx * s * 0.38, y: y + s * 0.9, z: z + s * 0.82 }), 'ink')); }
	}
	return merge(parts);
}
