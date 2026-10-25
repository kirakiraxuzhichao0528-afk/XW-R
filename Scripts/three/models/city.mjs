// 城区生成（地图美术重做 R-3；用户 2026-10-25：建筑模型要铺满整个六边形，相邻格拼起来有整体感；所有建筑放在一起高低错落像大都市）。
// 区域底座 = 一块铺满整格的街面 + 沿 6 条格边一圈外围建筑（门朝格心、背靠格边），前排矮、后排高、后角立塔，格边中点留街口通到邻格；
// 三个楼位留在中间（MapModels 的偏移：后排中间 three (0, -34)，前左 / 前右 (±38, 28)；底座在 UE 里转 180°，three 的 +Z 是镜头那一侧）。
// 坐标：Y 朝上、厘米、尖顶六边形外接 115.47 / 内切 100。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo } from './relics.mjs';
import { cbox } from './detail.mjs';

const pick = (r, a) => a[Math.floor(r() * a.length) % a.length];
export const HEX_RI = 100, HEX_R = 115.47;
/** 尖顶六边形 6 条边：法向角（与 nw_common.inHex 同一套）a = i·60° + 30°，法向 (sin a, cos a)；+Z 是镜头那一侧 */
export const EDGES = [0, 1, 2, 3, 4, 5].map((i) => { const a = (i * 60 + 30) * Math.PI / 180; return { i, a, n: [Math.sin(a), Math.cos(a)], t: [Math.cos(a), -Math.sin(a)], front: Math.cos(a) > 0.5, back: Math.cos(a) < -0.5 }; });
export const inHex = (x, z, ri = HEX_RI) => EDGES.every((e) => x * e.n[0] + z * e.n[1] <= ri);

/** 简单倒角盒（不用倒角挤出，面数少）：底在 y */
const bx = (w, h, d, col, t = {}) => part(place(new THREE.BoxGeometry(w, h, d), { ...t, y: (t.y ?? 0) + h / 2 }), col);

/** 轻量两坡顶：一排排木瓦 / 瓦片（平板盒），屋脊沿 Z；跨度 w、长 d、高 h、墙顶 y */
export function liteRoof(w, d, h, y, cols, { over = 1.4, gable = null, ridge = 'ink', seed = 1 } = {}) {
	const r = rng(seed);
	const parts = [];
	const W = w / 2 + over, D = d / 2 + over, slope = Math.hypot(W, h), ang = Math.atan2(h, W);
	const rows = Math.max(3, Math.round(slope / 3.4));
	for (const s of [-1, 1]) {
		for (let i = 0; i < rows; i++) {
			const t = (i + 0.5) / rows;
			parts.push(part(place(new THREE.BoxGeometry(slope / rows * 1.25, 0.8, 2 * D), { x: s * W * (1 - t), y: y + h * t + 0.2, rz: -s * ang + r.range(-0.03, 0.03) }), cols[(i + (s > 0 ? 1 : 0)) % cols.length]));
		}
	}
	const tri = new THREE.Shape();
	tri.moveTo(-w / 2, 0); tri.lineTo(w / 2, 0); tri.lineTo(0, h * (w / 2) / W); tri.lineTo(-w / 2, 0);
	for (const s of [-1, 1]) {
		const g = new THREE.ShapeGeometry(tri); if (s < 0) { g.rotateY(Math.PI); }
		g.translate(0, y, s * (d / 2));
		parts.push(part(g, gable ?? 'bone_warm'));
		parts.push(part(beam([-W, y - 0.3, s * D], [0, y + h + 0.3, s * D], 1.2, 0.8), 'ink'), part(beam([W, y - 0.3, s * D], [0, y + h + 0.3, s * D], 1.2, 0.8), 'ink'));
	}
	parts.push(bx(1.8, 1.4, 2 * D + 1, ridge, { y: y + h - 0.4 }));
	return merge(parts);
}

/** 窗（轻量）：一块暖光玻璃（窗光标记）+ 上下框，贴在 +Z 面 */
export function liteWindow(x, y, z, w, h, { frame = 'ink', lit = true } = {}) {
	return merge([anim(bx(w, h, 0.5, lit ? 'glow_gold' : 'ink', { x, y, z: z + 0.15 }), lit ? 'window' : 'rigid', 1), bx(w + 1.2, 0.7, 1, frame, { x, y: y + h, z: z + 0.3 }), bx(w + 1.6, 0.7, 1.4, frame, { x, y: y - 0.7, z: z + 0.4 }), bx(0.4, h, 0.8, frame, { x, y, z: z + 0.3 })]);
}

/**
 * 西幻街屋（轻量，约 600 ~ 1000 三角形）：石砌底层（门、窗、可选店招），上面 floors 层抹灰木骨、层层外挑，陡顶山墙朝 +Z（街面）；
 * 屋顶一根烟囱（冒烟标记）。style：timber 木骨 / stone 石楼 / brick 砖楼
 */
export function rowHouse(w, d, floors, { seed = 1, fh = 8, style = 'timber', plaster = null, roofCols = null, shop = false, tower = false } = {}) {
	const r = rng(seed);
	const pl = plaster ?? pick(r, ['bone_warm', 'bone_warm', 'flesh', 'marble_shade', 'yellow_silk']);
	const rc = roofCols ?? pick(r, [['cult_red', 'cult_red_dark'], ['violet_dark', 'ink_light'], ['ink_light', 'granite_dark'], ['cult_red_dark', 'brick_dark']]);
	const wallCol = style === 'brick' ? 'brick' : style === 'stone' ? 'granite' : 'granite';
	const parts = [bx(w, fh, d, wallCol)];
	for (let k = 0; k < Math.floor(w / 4); k++) { parts.push(bx(w + 0.2, 0.5, d + 0.2, 'ink_light', { y: fh * (0.25 + k * 0.25) })); }
	parts.push(bx(3, 5.4, 0.6, 'wood_dark', { x: -w * 0.22, z: d / 2 + 0.2 }), bx(4, 0.8, 1, 'ink', { x: -w * 0.22, y: 5.4, z: d / 2 + 0.3 }));
	parts.push(liteWindow(w * 0.2, 2.2, d / 2, Math.min(4, w * 0.3), 3));
	if (shop) { parts.push(anim(bx(w * 0.8, 0.3, 3.4, pick(r, ['cult_red', 'civ', 'teal_dark', 'yellow_dark']), { y: fh - 1.2, z: d / 2 + 1.8, rx: 0.35 }), 'cloth', 0.5), bx(3, 2, 0.4, 'gold', { x: w / 2 + 1.6, y: fh - 3, z: d / 2 - 1 })); }
	let y = fh, ow = w, od = d;
	for (let i = 0; i < floors; i++) {
		if (style === 'timber') { ow += 1.2; od += 1.2; }
		parts.push(bx(ow + 0.6, 0.9, od + 0.6, 'ink', { y }));
		const body = style === 'timber' ? pl : style === 'brick' ? 'brick' : 'bone_warm';
		parts.push(bx(ow, fh, od, body, { y: y + 0.9 }));
		if (style === 'timber') {
			for (const s of [-1, 1]) {
				parts.push(bx(1, fh, 0.6, 'ink', { x: s * (ow / 2 - 0.5), y: y + 0.9, z: od / 2 + 0.1 }), bx(1, fh, 0.6, 'ink', { x: s * (ow / 2 - 0.5), y: y + 0.9, z: -od / 2 - 0.1 }));
				parts.push(part(beam([s * (ow / 2 - 1), y + 1.2, od / 2 + 0.2], [s * ow * 0.08, y + fh * 0.9, od / 2 + 0.2], 0.8, 0.5), 'ink'));
			}
			parts.push(bx(ow, 0.8, 0.6, 'ink', { y: y + 0.9 + fh * 0.5, z: od / 2 + 0.1 }));
		} else {
			parts.push(bx(ow + 0.4, 0.7, od + 0.4, style === 'brick' ? 'brick_dark' : 'marble_shade', { y: y + fh * 0.5 }));
		}
		const n = Math.max(1, Math.round(ow / 6));
		for (let k = 0; k < n; k++) { const x = -ow / 2 + (ow * (k + 0.5)) / n; parts.push(liteWindow(x, y + 0.9 + fh * 0.28, od / 2 + 0.2, Math.min(3, ow / n * 0.5), fh * 0.45, { lit: r() < 0.75 })); }
		y += fh + 0.9;
	}
	if (tower) {
		const tw = Math.min(ow, od) * 0.6;
		parts.push(bx(tw, fh * 1.6, tw, 'bone_warm', { x: ow * 0.25, y, z: -od * 0.1 }), part(place(new THREE.ConeGeometry(tw * 0.85, fh * 2.4, 6), { x: ow * 0.25, y: y + fh * 1.6 + fh * 1.2, z: -od * 0.1 }), rc[0]));
	}
	parts.push(liteRoof(ow, od, ow * 0.85, y, rc, { gable: style === 'timber' ? pl : 'bone_warm', seed }));
	parts.push(liteWindow(0, y + ow * 0.18, od / 2 - 0.4, ow * 0.2, ow * 0.22));
	const cx = ow * 0.26 * (r() < 0.5 ? 1 : -1), cz = -od * 0.15;
	parts.push(bx(3, ow * 0.7, 3, 'brick_dark', { x: cx, y: y + ow * 0.2, z: cz }), bx(3.8, 0.8, 3.8, 'ink', { x: cx, y: y + ow * 0.9, z: cz }), marker('smoke', cx, y + ow * 0.9 + 1, cz));
	return merge(parts);
}

/** 圆塔（城区天际线用）：石砌圆身、几扇窄窗、尖锥顶；轻量 */
export function liteTower(h, rad, { seed = 1, roof = ['cult_red', 'cult_red_dark'], body = 'bone_warm', flag = true } = {}) {
	const parts = [part(place(new THREE.CylinderGeometry(rad, rad * 1.06, h, 12), { y: h / 2 }), (c, f) => (Math.floor(c.y / 6) % 4 === 3 ? 'marble_shade' : body))];
	for (let k = 0; k < Math.floor(h / 14); k++) { const a = k * 1.9; parts.push(liteWindow(0, 0, 0, 1.6, 4).rotateY(-a + Math.PI / 2).translate(Math.cos(a) * rad, 8 + k * 14, Math.sin(a) * rad)); }
	parts.push(part(place(new THREE.CylinderGeometry(rad + 1.2, rad, 2, 12), { y: h + 1 }), 'ink'));
	parts.push(part(place(new THREE.ConeGeometry(rad + 2, rad * 3.4, 12), { y: h + 2 + rad * 1.7 }), (c, f) => (f % 2 ? roof[0] : roof[1 % roof.length])));
	if (flag) { const top = h + 2 + rad * 3.4; parts.push(bx(0.4, 7, 0.4, 'ink', { y: top }), anim(bx(0.2, 2.6, 4.6, 'civ', { y: top + 4, z: 2.4 }), 'cloth', (x, y, z) => THREE.MathUtils.clamp(z / 5, 0, 1))); }
	return merge(parts);
}

/**
 * 沿 6 条格边排一圈外围建筑：门朝格心、背靠格边；前排（+Z）矮、侧面中、后排高；格边中点留街口（gap）；后两个角立塔。
 * make(len, depth, floors, seed, edge) 返回一栋楼（门朝 +Z、底面中心在原点），默认是 rowHouse
 */
export function perimeter(seed, { depth = 14, gap = 12, floors = { front: [1, 2], side: [2, 3], back: [3, 4] }, make = null, towers = true, skipEdges = [], shopChance = 0.3, inset = 1.5 } = {}) {
	const r = rng(seed);
	const parts = [];
	const L = HEX_R; // 格边长
	for (const e of EDGES) {
		if (skipEdges.includes(e.i)) { continue; }
		const band = e.front ? floors.front : e.back ? floors.back : floors.side;
		const dist = HEX_RI - inset - depth / 2;
		// 这条边上沿切线方向排：从 -L/2 + 端部留角到 +L/2，中间留街口
		const ends = depth * 0.62;
		const segs = [[-L / 2 + ends, -gap / 2], [gap / 2, L / 2 - ends]];
		for (const [s0, s1] of segs) {
			let s = s0;
			while (s < s1 - 6) {
				const w = Math.min(s1 - s, r.range(9, 13));
				if (w < 6) { break; }
				const c = s + w / 2;
				const x = e.n[0] * dist + e.t[0] * c, z = e.n[1] * dist + e.t[1] * c;
				const fl = Math.round(r.range(band[0], band[1]));
				const g = make ? make(w - 0.6, depth, fl, Math.floor(r() * 1e6), e) : rowHouse(w - 0.6, depth, fl, { seed: Math.floor(r() * 1e6), shop: r() < shopChance, style: r() < 0.2 ? 'stone' : 'timber' });
				// 门朝格心：楼的 +Z 转到 -n 方向
				g.rotateY(Math.atan2(-e.n[0], -e.n[1]));
				g.translate(x, 0, z);
				parts.push(g);
				s += w;
			}
		}
	}
	if (towers) {
		// 后两个角（顶点在 -Z 一侧）各一座塔
		for (const k of [3, 4]) {
			const a = (k * 60) * Math.PI / 180;
			const vx = Math.sin(a) * (HEX_R - 14), vz = Math.cos(a) * (HEX_R - 14);
			parts.push(liteTower(r.range(46, 64), r.range(5.5, 7), { seed: Math.floor(r() * 1e6) }).translate(vx, 0, vz));
		}
	}
	return parts;
}

/** 铺满整格的街面：尖顶六边形石板路（外接 115.47，正好拼上邻格），中间广场换一种石色；厚 h */
export function streetBase(seed, { h = 3, cols = ['granite', 'granite_dark', 'ink_light'], plaza = ['bone_warm', 'marble_shade', 'sandstone'], plazaR = 56, size = 9 } = {}) {
	const r = rng(seed);
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, h, 6, 1), { y: h / 2 }), (c) => (c.y > h - 0.2 ? 'ink' : 'ink_light'))];
	const step = size * 1.06;
	for (let j = -12; j <= 12; j++) {
		for (let i = -12; i <= 12; i++) {
			const x = i * step + (j % 2 ? step / 2 : 0), z = j * step * 0.95;
			if (!inHex(x, z, HEX_RI - size * 0.45)) { continue; }
			const inPlaza = Math.hypot(x, z) < plazaR;
			parts.push(bx(size * r.range(0.86, 0.96), 0.5, size * 0.9 * r.range(0.86, 0.96), pick(r, inPlaza ? plaza : cols), { x, y: h, z, ry: r.range(-0.05, 0.05) }));
		}
	}
	return merge(parts);
}

/** 街灯（铁柱 + 发光灯笼，灯笼是火苗标记） */
export function streetLamp(x, z, h = 13, y = 3) {
	return merge([bx(0.8, h, 0.8, 'ink', { x, y, z }), part(beam([x, y + h - 0.5, z], [x + 2.6, y + h - 0.5, z], 0.5, 0.5), 'ink'), anim(bx(1.6, 2.2, 1.6, 'glow_gold', { x: x + 2.6, y: y + h - 3.3, z }), 'flame', 0.3), part(place(new THREE.ConeGeometry(1.5, 1.2, 4), { x: x + 2.6, y: y + h - 0.5, z, ry: Math.PI / 4 }), 'ink')]);
}

/** 一口石井 / 喷泉（广场中心）：石圈 + 水面（流光）+ 中间一根小柱 */
export function fountain(x, z, rad = 10, y = 3) {
	return merge([part(lathe([[rad, 0], [rad, 3], [rad - 1.4, 3.4], [rad - 1.4, 1], [0.01, 1]], 16), 'marble_shade').translate(x, y, z), anim(part(place(new THREE.CircleGeometry(rad - 1.5, 16), { x, y: y + 2.4, z, rx: -Math.PI / 2 }), 'pool'), 'water', 1), part(lathe([[2, 0], [1.4, 6], [3, 7], [0.6, 9], [0.01, 10]], 8), 'marble').translate(x, y + 2, z), marker('bubbles', x, y + 2.4, z)]);
}

export { bx, pick };
