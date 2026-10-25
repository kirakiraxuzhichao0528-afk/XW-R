// 天然神迹共用的地貌与神骸零件（地图美术重做 R-2）。坐标同 nw_sanctuary.mjs：格心原点、顶面 y = 0；临水的以水面 y = 0，朝 +X 是水的一侧（WonderLook 的 Yaw = Out）。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, tentacle, eye } from './relics.mjs';

/** 尖顶六边形里（到 6 条边都小于 ri） */
export const inHex = (x, z, ri = 96) => { for (let i = 0; i < 6; i++) { const a = (i * 60 + 30) * Math.PI / 180; if (x * Math.sin(a) + z * Math.cos(a) > ri) { return false; } } return true; };

/** 一圈林子：r0 ~ r1 之间、六边形内撒 n 棵暗绿针叶树（会摆），避开 skip(角度) */
export function forestRing(n, r0, r1, seed, { y = 0, skip = null, cols = ['pine', 'karst_green', 'jungle'], scale = 1 } = {}) {
	const r = rng(seed);
	const parts = [];
	let placed = 0;
	for (let k = 0; k < n * 6 && placed < n; k++) {
		const a = r() * Math.PI * 2, d = r.range(r0, r1), x = Math.cos(a) * d, z = Math.sin(a) * d;
		if (!inHex(x, z) || (skip && skip(a))) { continue; }
		const s = (0.7 + r() * 0.6) * scale, h = 26 * s * (0.9 + r() * 0.3);
		parts.push(part(place(new THREE.CylinderGeometry(1.6 * s, 2 * s, 9 * s, 5), { x, y: y + 4.5 * s, z }), 'wood_dark'));
		const c = new THREE.ConeGeometry(9 * s, h, 6);
		c.translate(x, y + 8 * s + h / 2, z);
		parts.push(anim(part(c, (cc, f) => (f % 9 === 0 ? 'pine_dark' : cols[placed % cols.length])), 'foliage', (xx, yy) => THREE.MathUtils.clamp((yy - y - 8 * s) / h, 0, 1) * 0.8));
		placed++;
	}
	return merge(parts);
}


/** 一块岩体：车削轮廓 + 噪声推拉；prof 是 [[半径, 高], …]（由下往上），colorOf(相对高 t, 面序号) → 调色板名 */
export function rockMass(prof, { seed = 1, seg = 18, amp = 3, scale = 0.05, x = 0, z = 0, sx = 1, sz = 1, ry = 0, colorOf = (t, f) => (f % 3 ? 'granite' : 'granite_dark') } = {}) {
	const g = lathe(prof, seg);
	g.scale(sx, 1, sz); g.rotateY(ry);
	wobble(g, amp, scale, seed, 0.35);
	g.translate(x, 0, z);
	const top = prof[prof.length - 1][1], bot = prof[0][1];
	return part(g, (c, f) => colorOf((c.y - bot) / Math.max(1, top - bot), f));
}

/** 撒一片东西：在六边形里撒 n 个，fn(x, z, i, r) 返回零件（或零件数组） */
export function scatter(n, seed, fn, { ri = 92, minD = 0, avoid = null, r0 = 0 } = {}) {
	const r = rng(seed);
	const out = [], pts = [];
	for (let k = 0; k < n * 8 && pts.length < n; k++) {
		const a = r() * Math.PI * 2, d = r0 + (ri - r0) * Math.sqrt(r()), x = Math.cos(a) * d, z = Math.sin(a) * d;
		if (!inHex(x, z, ri) || (avoid && avoid(x, z)) || pts.some(([px, pz]) => Math.hypot(x - px, z - pz) < minD)) { continue; }
		pts.push([x, z]);
		const g = fn(x, z, pts.length - 1, r);
		if (Array.isArray(g)) { out.push(...g); } else if (g) { out.push(g); }
	}
	return out;
}

/** 草叶一丛（会摆） */
export function tuft(x, z, h, cols = ['grass', 'grass_dark', 'grass_light'], seed = 1, n = 6, y = 0) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) {
		const hh = h * r.range(0.6, 1.1);
		const g = new THREE.ConeGeometry(0.5 + h * 0.03, hh, 3);
		g.translate(0, hh / 2, 0);
		place(g, { x: x + r.range(-2, 2), y, z: z + r.range(-2, 2), rx: r.range(-0.3, 0.3), rz: r.range(-0.3, 0.3) });
		parts.push(anim(part(g, cols[k % cols.length]), 'foliage', 'height'));
	}
	return merge(parts);
}

/** 芦苇一丛（会摆，顶上香蒲） */
export function reedClump(x, z, h, seed = 1, y = 0) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < 7; k++) {
		const xx = x + r.range(-3, 3), zz = z + r.range(-3, 3), hh = h * r.range(0.7, 1.1);
		parts.push(anim(part(taperGeo([[xx, y, zz], [xx + r.range(-1, 1), y + hh * 0.6, zz + r.range(-1, 1)], [xx + r.range(-2, 2), y + hh, zz + r.range(-2, 2)]], 0.4, 0.15, 4, 3), k % 3 ? 'reed' : 'reed_dark'), 'foliage', 'height'));
		if (k % 3 === 0) { parts.push(anim(part(place(new THREE.CylinderGeometry(0.7, 0.7, 3, 5), { x: xx, y: y + hh * 0.82, z: zz }), 'cattail'), 'foliage', 0.8)); }
	}
	return merge(parts);
}

/** 一棵枯树（扭的干、几根秃枝） */
export function deadTree(x, z, h, seed = 1, { y = 0, col = 'wood_dark' } = {}) {
	const r = rng(seed);
	const parts = [part(taperGeo([[x, y, z], [x + r.range(-2, 2), y + h * 0.5, z + r.range(-2, 2)], [x + r.range(-3, 3), y + h, z + r.range(-3, 3)]], h * 0.07, h * 0.02, 8, 5), col)];
	for (let k = 0; k < 4; k++) { const a = r() * Math.PI * 2, yy = y + h * r.range(0.4, 0.85); parts.push(part(taperGeo([[x, yy, z], [x + Math.cos(a) * h * 0.2, yy + h * 0.1, z + Math.sin(a) * h * 0.2], [x + Math.cos(a) * h * 0.32, yy + h * 0.06, z + Math.sin(a) * h * 0.32]], h * 0.03, h * 0.008, 4, 4), col)); }
	return merge(parts);
}

/** 一团珊瑚（枝状 / 桌状 / 脑状），尖上一点发光 */
export function coral(x, z, s, kind, seed = 1, cols = ['coral_pink', 'coral_orange', 'coral_purple', 'coral_cream']) {
	const r = rng(seed);
	const c = cols[Math.floor(r() * cols.length)];
	const parts = [];
	if (kind === 'branch') {
		for (let k = 0; k < 7; k++) { const a = r() * Math.PI * 2, h = s * r.range(0.6, 1.1); parts.push(anim(part(taperGeo([[x, -2, z], [x + Math.cos(a) * s * 0.2, h * 0.5, z + Math.sin(a) * s * 0.2], [x + Math.cos(a) * s * 0.45, h, z + Math.sin(a) * s * 0.45]], s * 0.08, s * 0.03, 5, 4), c), 'foliage', 'height')); parts.push(part(place(ico(s * 0.06, 0), { x: x + Math.cos(a) * s * 0.45, y: h + s * 0.03, z: z + Math.sin(a) * s * 0.45 }), k % 3 ? c : 'glow_pink')); }
	} else if (kind === 'table') {
		parts.push(part(place(new THREE.CylinderGeometry(s * 0.12, s * 0.16, s * 0.5, 6), { x, y: s * 0.2, z }), c), part(wobble(place(new THREE.CylinderGeometry(s * 0.7, s * 0.5, s * 0.12, 12), { x, y: s * 0.48, z }), s * 0.05, 0.2, seed, 0.2), c));
	} else {
		parts.push(part(wobble(place(new THREE.SphereGeometry(s * 0.45, 12, 8), { x, y: s * 0.15, z, sy: 0.7 }), s * 0.06, 0.4, seed, 0.3), (cc, f) => (f % 2 ? c : 'coral_cream')));
	}
	return merge(parts);
}

/** 高台（WonderLook 的 Ground）：顶面薄片 + 侧壁，同旧规格（薄片外接 117、侧壁一条格边宽、高 100、顶在 y = 0、朝 +X），只换配色与质感 */
export const capPiece = (cols) => merge([part(wobble(place(new THREE.CylinderGeometry(117, 117, 1.2, 6, 1), { y: 0.6 }), 0.3, 0.05, 1, 0), (c, f) => cols[f % cols.length])]);
export function skirtPiece(bands) {
	const parts = [];
	bands.forEach((col, i) => { const h = 100 / bands.length; parts.push(part(wobble(place(new THREE.BoxGeometry(1.5, h, 115.8, 1, 2, 6), { x: 0.75, y: -h * (i + 0.5) }), 0.4, 0.2, i, 0.2), col)); });
	return merge(parts);
}

/** 一节节的蛇身 / 虫身：沿点列粗细不变的分节管，节与节之间一道深色；颜色按节交替 */
export function segmentedBody(points, rad, cols = ['copper_dark', 'copper_green'], { ring = 'ink', segs = 40 } = {}) {
	const g = taperGeo(points, rad, rad * 0.9, segs, 9);
	return part(g, (c, f) => (Math.floor(f / 18) % 3 === 2 ? ring : cols[Math.floor(f / 18) % cols.length]));
}

/** 被石化的一群人（加塔诺托亚、美杜莎式）：跪或站的灰石人像，朝向中心 */
export function petrified(n, r0, r1, seed, { col = 'granite', y = 0, cx = 0, cz = 0 } = {}) {
	const r = rng(seed);
	const parts = [];
	for (let k = 0; k < n; k++) {
		const a = r() * Math.PI * 2, d = r.range(r0, r1), x = cx + Math.cos(a) * d, z = cz + Math.sin(a) * d, h = r.range(8, 12);
		const kneel = r() < 0.5;
		const body = lathe([[h * 0.2, 0], [h * 0.17, h * 0.4], [h * 0.12, h * (kneel ? 0.55 : 0.75)], [0.01, h * (kneel ? 0.56 : 0.76)]], 7);
		const head = place(ico(h * 0.11, 1), { y: h * (kneel ? 0.62 : 0.84) });
		const arm = beam([0, h * 0.5, 0], [h * 0.15, h * 0.75, h * 0.25], h * 0.07, h * 0.07);
		const g = merge([part(body, col), part(head, col), part(arm, col)]);
		if (kneel) { g.rotateX(0.3); }
		g.rotateY(-a - Math.PI / 2); g.translate(x, y, z);
		parts.push(g);
	}
	return merge(parts);
}

export { THREE, part, place, merge, wobble, beam, rng, anim, marker, lathe, ico, v3, taperGeo, tentacle, eye };
