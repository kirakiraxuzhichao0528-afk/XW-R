// 神迹与构筑神迹共用的「神骸」零件（2026-10-25 神迹重做：神迹 = 死去之神的陨落之地，神死而不僵、还在散发特质；
// 配色走《咩咩启示录》：骨白、祭红、暗紫、墨黑、金，发光色 glow_* 是自发光面）。
// 都返回已上色的零件（part 过的），直接丢进 merge。坐标同各模型：Y 朝上、厘米。
import { THREE, part, place, merge, wobble, beam, rng } from '../lib.mjs';

export const V2 = (pts) => pts.map(([x, y]) => new THREE.Vector2(x, y));
export const lathe = (pts, seg) => new THREE.LatheGeometry(V2(pts), seg);
export const ico = (r, d = 1) => new THREE.IcosahedronGeometry(r, d);
export const v3 = (x, y, z) => new THREE.Vector3(x, y, z);

/** 沿曲线由粗到细的管子（触须、蛇身、象鼻、藤）：r0 根部、r1 末端；末端收成尖 */
export function taperGeo(points, r0, r1, segs = 16, radial = 6) {
	const curve = new THREE.CatmullRomCurve3(points.map((p) => (p.isVector3 ? p : v3(...p))));
	const frames = curve.computeFrenetFrames(segs, false);
	const pos = [], idx = [];
	for (let i = 0; i <= segs; i++) {
		const t = i / segs, p = curve.getPointAt(t), r = r0 + (r1 - r0) * t;
		const N = frames.normals[i], B = frames.binormals[i];
		for (let j = 0; j < radial; j++) {
			const a = (j / radial) * Math.PI * 2;
			pos.push(p.x + (N.x * Math.cos(a) + B.x * Math.sin(a)) * r, p.y + (N.y * Math.cos(a) + B.y * Math.sin(a)) * r, p.z + (N.z * Math.cos(a) + B.z * Math.sin(a)) * r);
		}
	}
	for (let i = 0; i < segs; i++) {
		for (let j = 0; j < radial; j++) {
			const a = i * radial + j, b = i * radial + (j + 1) % radial, c = a + radial, d = b + radial;
			idx.push(a, c, b, b, c, d);
		}
	}
	const tip = curve.getPointAt(1).add(curve.getTangentAt(1).multiplyScalar(r1 * 2 + 0.5));
	const ti = pos.length / 3;
	pos.push(tip.x, tip.y, tip.z);
	for (let j = 0; j < radial; j++) { idx.push(segs * radial + j, ti, segs * radial + (j + 1) % radial); }
	const g = new THREE.BufferGeometry();
	g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
	g.setIndex(idx);
	return g;
}

/** 触须：颜色按根到梢分两段，梢上可带一圈发光吸盘 */
export function tentacle(points, r0, r1, col = 'flesh_dark', tipCol = 'flesh', glow = null) {
	const g = taperGeo(points, r0, r1, 18, 6);
	const out = [part(g, (c, f) => (f / (18 * 6 * 2) > 0.55 ? tipCol : col))];
	if (glow) {
		const curve = new THREE.CatmullRomCurve3(points.map((p) => (p.isVector3 ? p : v3(...p))));
		for (let k = 1; k <= 4; k++) {
			const t = 0.35 + k * 0.13, p = curve.getPointAt(t), r = (r0 + (r1 - r0) * t) * 0.45;
			out.push(part(place(ico(r, 0), { x: p.x, y: p.y + r * 0.6, z: p.z }), glow));
		}
	}
	return out;
}

/** 一只眼：杏仁形眼白 + 发光虹膜 + 墨黑竖瞳，上下眼睑；朝 +Z 看，ry 转向、rx 仰俯 */
export function eye(x, y, z, size, glow = 'glow_red', { ry = 0, rx = 0, lid = 'ink', white = 'bone_warm', slit = true } = {}) {
	const g = [];
	g.push(part(place(new THREE.SphereGeometry(1, 12, 6), { sx: size, sy: size * 0.5, sz: size * 0.4 }), white));
	g.push(part(place(new THREE.SphereGeometry(1, 12, 6), { z: size * 0.18, sx: size * 0.46, sy: size * 0.42, sz: size * 0.26 }), glow));
	g.push(part(place(new THREE.SphereGeometry(1, 8, 4), { z: size * 0.3, sx: slit ? size * 0.09 : size * 0.18, sy: size * 0.36, sz: size * 0.16 }), 'ink'));
	for (const s of [-1, 1]) {
		const pts = [];
		for (let t = 0; t <= 6; t++) { const f = t / 6; pts.push(v3(-size * 1.05 + size * 2.1 * f, s * size * 0.52 * Math.sin(Math.PI * f), size * 0.18)); }
		g.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 8, size * 0.13, 5, false), lid));
	}
	const m = merge(g);
	m.rotateX(rx); m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 刻文石板：一块立着的石板，正面嵌几道发光刻痕；朝 +Z，ry 转向、lean 前后倒 */
export function glyphSlab(x, z, w, h, { ry = 0, lean = 0, y = -4, stone = 'ink_light', glow = 'glow_red', seed = 1 } = {}) {
	const r = rng(seed);
	const d = Math.max(4, w * 0.18);
	const parts = [part(wobble(place(new THREE.BoxGeometry(w, h, d, 2, 3, 1), { y: h / 2 }), w * 0.04, 0.15, seed, 0.2), stone)];
	const rows = Math.max(2, Math.round(h / (w * 0.45)));
	for (let i = 0; i < rows; i++) {
		const yy = h * (0.18 + 0.68 * i / Math.max(1, rows - 1));
		const n = 2 + Math.floor(r() * 2);
		for (let k = 0; k < n; k++) {
			const xx = (k - (n - 1) / 2) * w * 0.28;
			const vert = r() < 0.5;
			parts.push(part(place(new THREE.BoxGeometry(vert ? w * 0.05 : w * 0.18, vert ? w * 0.18 : w * 0.05, 1), { x: xx, y: yy, z: d / 2 + 0.3 }), glow));
		}
	}
	const m = merge(parts);
	m.rotateX(lean); m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 一对对弯起的肋骨（像半埋的胸廓）：沿 X 方向排 n 对，跨度 span、高 h */
export function ribCage(x, z, n, span, h, { ry = 0, rad = 3, col = 'bone_warm', spine = true, y = 0 } = {}) {
	const parts = [];
	for (let i = 0; i < n; i++) {
		const xx = (i - (n - 1) / 2) * span * 0.32;
		const hh = h * (1 - Math.abs(i - (n - 1) / 2) / n * 0.6);
		for (const s of [-1, 1]) {
			const pts = [];
			for (let t = 0; t <= 6; t++) {
				const f = t / 6;
				pts.push(v3(xx + f * span * 0.08, -4 + hh * Math.sin(Math.PI * 0.5 * f) * (1 - 0.25 * f * f), s * span * 0.5 * Math.sin(Math.PI * 0.5 * f + 0.2) * (1 - 0.55 * f * f) + s * 2));
			}
			parts.push(part(taperGeo(pts.reverse(), rad * 0.7, rad, 10, 5), col));
		}
	}
	if (spine) {
		for (let i = 0; i < n + 2; i++) {
			const xx = (i - (n + 1) / 2) * span * 0.32;
			parts.push(part(wobble(place(ico(rad * 1.8, 1), { x: xx, y: h * 0.82, sy: 0.8 }), rad * 0.2, 0.3, i + 3, 0.3), col));
		}
	}
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 一簇发光晶柱（神性凝结）：几根歪着的六棱尖柱 */
export function crystals(x, y, z, size, glow = 'glow_violet', seed = 1, n = 5, base = 'violet_dark') {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) {
		const h = size * r.range(0.5, 1.1) * (k ? 1 : 1.4), rr = size * r.range(0.1, 0.17);
		const g = new THREE.CylinderGeometry(0.01, rr, h, 6, 1);
		g.translate(0, h / 2, 0);
		place(g, { rx: k ? r.range(-0.6, 0.6) : 0, rz: k ? r.range(-0.6, 0.6) : 0 });
		place(g, { x: x + (k ? r.range(-size * 0.25, size * 0.25) : 0), y, z: z + (k ? r.range(-size * 0.25, size * 0.25) : 0) });
		parts.push(part(g, (c, f) => (f % 3 ? glow : base)));
	}
	return merge(parts);
}

/** 一圈发光的符文块（圈在地上或悬空）：半径 rad、高 y */
export function runeRing(rad, y, n, glow = 'glow_red', size = 3) {
	const parts = [];
	for (let k = 0; k < n; k++) {
		const a = (k / n) * Math.PI * 2;
		parts.push(part(place(new THREE.BoxGeometry(size * (k % 3 ? 1 : 1.8), size * 0.4, size * 0.7), { x: Math.cos(a) * rad, y, z: Math.sin(a) * rad, ry: -a }), glow));
	}
	return merge(parts);
}

/** 悬浮的碎石（神力托着的）：在半径 rad 一圈、高度 y0 ~ y1 */
export function floaters(rad, y0, y1, n, seed, col = 'ink_light', glowCol = null) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) {
		const a = (k / n) * Math.PI * 2 + r.range(-0.2, 0.2), s = r.range(4, 9);
		const x = Math.cos(a) * rad * r.range(0.85, 1.15), z = Math.sin(a) * rad * r.range(0.85, 1.15), y = r.range(y0, y1);
		parts.push(part(wobble(place(new THREE.OctahedronGeometry(s, 0), { x, y, z, sy: 1.5, rx: r(), ry: r() * 3 }), s * 0.15, 0.3, seed + k, 0.3), col));
		if (glowCol) { parts.push(part(place(new THREE.OctahedronGeometry(s * 0.3, 0), { x, y: y - s * 1.8, z }), glowCol)); }
	}
	return merge(parts);
}

/** 小人形石像（被石化的人、祭拜的信徒）：跪或站，朝 ry */
export function figure(x, z, h, col = 'granite', { kneel = false, ry = 0, y = 0, hood = false } = {}) {
	const parts = [];
	const bodyH = kneel ? h * 0.55 : h * 0.75;
	parts.push(part(lathe([[h * 0.2, 0], [h * 0.17, bodyH * 0.5], [h * 0.12, bodyH], [0.01, bodyH + 0.1]], 7), col));
	parts.push(part(place(ico(h * 0.11, 1), { y: bodyH + h * 0.08 }), col));
	if (hood) { parts.push(part(place(new THREE.ConeGeometry(h * 0.14, h * 0.24, 6), { y: bodyH + h * 0.12 }), col)); }
	const m = merge(parts);
	if (kneel) { m.rotateX(0.35); }
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 平顶六边形台基（构筑神迹的底座，同区域底座的尺寸习惯）：外接半径 R、高 h，分两层 */
export function hexPlinth(R, h, top = 'bone_warm', side = 'stone', steps = 2) {
	const parts = [];
	for (let i = 0; i < steps; i++) {
		const rr = R * (1 - i * 0.08), hh = h / steps;
		parts.push(part(place(new THREE.CylinderGeometry(rr, rr * 1.02, hh, 6), { y: hh * (i + 0.5), ry: 0 }), (c) => (c.y > hh * (i + 1) - 0.3 ? top : side)));
	}
	return merge(parts);
}

/** 文明色的幡：一根杆 + 一面布（A = 0.5 乘文明色） */
export function banner(x, z, h, { y = 0, ry = 0, pole = 'wood_dark', w = 8 } = {}) {
	const parts = [part(place(new THREE.CylinderGeometry(0.6, 0.8, h, 5), { x, y: y + h / 2, z }), pole)];
	const cloth = new THREE.BoxGeometry(w, h * 0.35, 0.4, 2, 2, 1);
	const p = cloth.attributes.position;
	for (let i = 0; i < p.count; i++) { p.setZ(i, p.getZ(i) + Math.sin(p.getX(i) * 0.4) * 1.2); }
	place(cloth, { x: x + w / 2 + 0.6, y: y + h * 0.78, z, ry });
	parts.push(part(cloth, 'civ'));
	return merge(parts);
}

export { THREE, part, place, merge, wobble, beam, rng };
