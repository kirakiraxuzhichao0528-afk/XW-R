// 哥特 / 西幻建筑零件（2026-10-25 用户定：建筑只出一套，哥特为主、西洋风辅助，更西幻；配色仍走《咩咩启示录》）。
// 参考：哥特（尖拱、肋拱、飞扶壁、尖塔与小尖塔、玫瑰窗、陡顶）· 罗曼式（圆拱、厚墙、圆塔）· 都铎木骨屋（上层外挑、山墙朝街）·
// 城堡（城垛、圆塔楼、托臂挑台）。时代：远古 = 早期中世纪木石（长屋、立石）、古典 = 罗曼—哥特石作、蒸汽 = 维多利亚哥特复兴（砖、铁、玻璃、钟楼）。
import { THREE, part, place, merge, wobble, beam, rng, anim } from '../lib.mjs';
import { lathe, ico, v3, taperGeo } from './relics.mjs';
import { cbox, masonry, roundMasonry, stoneWall, timberWall, roof, conicalRoof, windowAt, plankDoor, chimney, lanternPost } from './detail.mjs';

export const AT = (g, x = 0, y = 0, z = 0) => g.translate(x, y, z);
export const ROT = (g, ry, x = 0, z = 0, y = 0) => { g.rotateY(ry); g.translate(x, y, z); return g; };

/** 拱的轮廓：type = round 圆拱 / pointed 尖拱 / lancet 细高尖拱 / ogee 葱形拱 / rect 平口；中心 cx、底 y0、宽 w、高 h */
export function archPath(path, type, cx, y0, w, h) {
	const r = w / 2;
	const rise = type === 'rect' ? 0 : type === 'round' ? r : type === 'lancet' ? w * 1.2 : w * 0.85;
	const spring = y0 + h - rise;
	path.moveTo(cx - r, y0);
	path.lineTo(cx + r, y0);
	if (type === 'rect') { path.lineTo(cx + r, y0 + h); path.lineTo(cx - r, y0 + h); }
	else if (type === 'round') { path.lineTo(cx + r, spring); path.absarc(cx, spring, r, 0, Math.PI, false); }
	else if (type === 'ogee') { path.lineTo(cx + r, spring); path.bezierCurveTo(cx + r, spring + r * 0.9, cx + r * 0.1, spring + r * 0.3, cx, y0 + h); path.bezierCurveTo(cx - r * 0.1, spring + r * 0.3, cx - r, spring + r * 0.9, cx - r, spring); }
	else { path.lineTo(cx + r, spring); path.quadraticCurveTo(cx + r, y0 + h - rise * 0.25, cx, y0 + h); path.quadraticCurveTo(cx - r, y0 + h - rise * 0.25, cx - r, spring); }
	path.lineTo(cx - r, y0);
	return path;
}

/** 带一排拱洞的墙（拱廊、立面、窗墙）：宽 w、高 h、厚 d，n 个拱洞（宽 aw、高 ah、离地 ay），洞后是深色或发光的背板；
 *  mullion 给每个洞加一根竖棂和顶上一个小圆花窗（哥特窗格）；朝 ±Z */
export function archedWall(w, h, d, n, aw, ah, { type = 'pointed', ay = 0, col = 'bone_warm', back = 'ink', trim = null, mullion = false, x = 0, y = 0, z = 0, ry = 0, colFn = null } = {}) {
	const s = new THREE.Shape();
	s.moveTo(-w / 2, 0); s.lineTo(w / 2, 0); s.lineTo(w / 2, h); s.lineTo(-w / 2, h); s.lineTo(-w / 2, 0);
	const step = w / n;
	for (let k = 0; k < n; k++) { const hole = new THREE.Path(); archPath(hole, type, -w / 2 + step * (k + 0.5), ay, aw, ah); s.holes.push(hole); }
	const g = new THREE.ExtrudeGeometry(s, { depth: d, bevelEnabled: true, bevelThickness: 0.25, bevelSize: 0.25, bevelSegments: 1, curveSegments: 8 });
	g.translate(0, 0, -d / 2);
	const parts = [part(g, colFn ?? col)];
	if (back) { parts.push(cbox(w - 0.6, h - 0.6, 0.4, back, { y: 0.3, z: -d / 2 + 0.3, b: 0.05 })); }
	for (let k = 0; k < n; k++) {
		const cx = -w / 2 + step * (k + 0.5);
		if (trim) {
			const path = new THREE.Path();
			archPath(path, type, cx, ay, aw + 1.2, ah + 0.7);
			const pts = path.getPoints(10).filter((p) => p.y > ay + 0.1).map((p) => v3(p.x, p.y, d / 2 + 0.15));
			if (pts.length > 2) { parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 14, Math.max(0.3, aw * 0.07), 4, false), trim)); }
		}
		if (mullion && aw > 1.6) {
			const rise = type === 'round' ? aw / 2 : aw * 0.85;
			parts.push(cbox(Math.max(0.3, aw * 0.1), ah - rise * 0.8, 0.5, col, { x: cx, y: ay, z: -d / 2 + 0.7, b: 0.05 }));
			parts.push(part(place(new THREE.TorusGeometry(aw * 0.2, Math.max(0.15, aw * 0.05), 3, 10), { x: cx, y: ay + ah - rise * 0.55, z: -d / 2 + 0.7 }), col));
		}
	}
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 四面开拱窗的楼身：宽 w、高 h、深 d，正背面 nx 个、两侧 nz 个窗 */
export function archedBlock(w, h, d, nx, nz, { type = 'pointed', col = 'bone_warm', back = 'glow_gold', trim = null, aw = null, ah = null, ay = 1, mullion = false, colFn = null } = {}) {
	const t = 1.6;
	const awx = aw ?? (w / nx) * 0.5, awz = aw ?? (d / nz) * 0.5, ahh = ah ?? h * 0.62;
	const o = { type, col, back, trim, ay, mullion, colFn };
	return merge([
		archedWall(w, h, t, nx, awx, ahh, { ...o, z: d / 2 - t / 2 }),
		archedWall(w, h, t, nx, awx, ahh, { ...o, z: -d / 2 + t / 2, ry: Math.PI }),
		archedWall(d - 2 * t, h, t, nz, awz, ahh, { ...o, x: w / 2 - t / 2, ry: Math.PI / 2 }),
		archedWall(d - 2 * t, h, t, nz, awz, ahh, { ...o, x: -w / 2 + t / 2, ry: -Math.PI / 2 }),
		cbox(w - 2 * t, 0.6, d - 2 * t, 'ink', { y: h - 0.6, b: 0.1 }),
	]);
}

/** 小尖塔（pinnacle）：方柱身 + 四面小山花 + 尖锥，锥上一排卷叶（crocket） */
export function pinnacle(x, y, z, h, { col = 'granite', cap = 'granite_dark', finial = 'gold' } = {}) {
	const w = h * 0.16;
	const parts = [cbox(w, h * 0.45, w, col, { x, y, z, b: w * 0.08 })];
	for (let k = 0; k < 4; k++) { parts.push(ROT(part(place(new THREE.ConeGeometry(w * 0.55, h * 0.14, 3), { y: h * 0.45 + h * 0.05, rz: 0 }), cap), (k * Math.PI) / 2, x + Math.cos((k * Math.PI) / 2) * w * 0.4, z - Math.sin((k * Math.PI) / 2) * w * 0.4, y)); }
	parts.push(part(place(new THREE.ConeGeometry(w * 0.62, h * 0.55, 4), { x, y: y + h * 0.45 + h * 0.275, z, ry: Math.PI / 4 }), cap));
	for (let k = 0; k < 3; k++) { const t = 0.2 + k * 0.25; parts.push(part(place(ico(w * 0.14, 0), { x: x + w * 0.62 * (1 - t) * 0.7, y: y + h * 0.45 + h * 0.55 * t, z: z + w * 0.62 * (1 - t) * 0.7 }), cap)); }
	if (finial) { parts.push(part(place(new THREE.OctahedronGeometry(w * 0.22, 0), { x, y: y + h + w * 0.15, z, sy: 1.6 }), finial)); }
	return merge(parts);
}

/** 尖塔（spire）：八角细高尖锥，锥身一道道卷叶，底部一圈八个小山花；顶上金色十字花 / 眼 */
export function spire(x, y, z, h, r, { col = 'violet_dark', band = 'ink_light', finial = 'gold', glowTip = null } = {}) {
	const parts = [part(place(new THREE.CylinderGeometry(r * 0.05, r, h, 8, 6), { x, y: y + h / 2, z }), (c, f) => (Math.floor((c.y - y) / (h / 9)) % 3 === 2 ? band : col))];
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2 + Math.PI / 8; parts.push(part(place(new THREE.ConeGeometry(r * 0.32, r * 0.9, 3), { x: x + Math.cos(a) * r * 0.86, y: y + r * 0.45, z: z + Math.sin(a) * r * 0.86, ry: -a }), band)); }
	for (let i = 1; i < 6; i++) { const t = i / 6; for (let k = 0; k < 4; k++) { const a = (k / 4) * Math.PI * 2 + i; parts.push(part(place(ico(r * 0.09 * (1 - t * 0.6), 0), { x: x + Math.cos(a) * r * (1 - t) * 0.95, y: y + h * t, z: z + Math.sin(a) * r * (1 - t) * 0.95 }), band)); } }
	if (finial) {
		parts.push(cbox(r * 0.08, r * 0.9, r * 0.08, finial, { x, y: y + h - 0.2, z, b: 0.05 }), cbox(r * 0.5, r * 0.08, r * 0.08, finial, { x, y: y + h + r * 0.55, z, b: 0.03 }));
		if (glowTip) { parts.push(part(place(new THREE.OctahedronGeometry(r * 0.16, 0), { x, y: y + h + r * 1.05, z, sy: 1.5 }), glowTip)); }
	}
	return merge(parts);
}

/** 扶壁：贴墙的阶梯形石垛，一级级收，顶上一根小尖塔；朝 +Z 外凸（ry 转向） */
export function buttress(x, z, h, d, { ry = 0, col = 'granite', cap = 'granite_dark', y = 0 } = {}) {
	const parts = [];
	const n = 3, w = Math.max(2, d * 0.45);
	for (let i = 0; i < n; i++) {
		const hh = h * (1 - i * 0.22), dd = d * (1 - i * 0.3);
		parts.push(cbox(w, hh, dd, col, { z: dd / 2, b: 0.3 }), part(place(new THREE.BoxGeometry(w + 0.2, 1.6, dd * 0.8), { y: hh, z: dd * 0.45, rx: 0.5 }), cap));
	}
	parts.push(pinnacle(0, h * 1.02, d * 0.2, h * 0.32, { col, cap, finial: null }));
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 飞扶壁：从外面的扶壁顶斜着撑到高墙上的一道半拱 */
export function flyingButtress(p0, p1, { col = 'granite', thick = 1.6 } = {}) {
	const a = v3(...p0), b = v3(...p1);
	const mid = a.clone().lerp(b, 0.5).add(v3(0, -Math.abs(b.y - a.y) * 0.25, 0));
	const pts = [];
	for (let k = 0; k <= 8; k++) { const t = k / 8; pts.push(a.clone().multiplyScalar((1 - t) ** 2).add(mid.clone().multiplyScalar(2 * t * (1 - t))).add(b.clone().multiplyScalar(t * t))); }
	const g = new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 10, thick, 4, false);
	return merge([part(g, col), part(beam([p0[0], p0[1] + thick, p0[2]], [p1[0], p1[1] + thick * 1.2, p1[2]], thick * 0.6, thick * 0.6), col)]);
}

/** 玫瑰窗：圆形发光窗 + 放射窗棂 + 外圈石环；朝 +Z */
export function roseWindow(x, y, z, r, { glow = 'glow_teal', stone = 'granite_dark', petals = 12 } = {}) {
	const parts = [part(place(new THREE.CircleGeometry(r, 24), { x, y, z }), glow), part(place(new THREE.TorusGeometry(r + r * 0.08, r * 0.12, 4, 24), { x, y, z: z + 0.2 }), stone)];
	parts.push(part(place(new THREE.TorusGeometry(r * 0.35, r * 0.06, 3, 14), { x, y, z: z + 0.2 }), stone));
	for (let k = 0; k < petals; k++) {
		const a = (k / petals) * Math.PI * 2;
		parts.push(part(beam([x + Math.cos(a) * r * 0.35, y + Math.sin(a) * r * 0.35, z + 0.2], [x + Math.cos(a) * r, y + Math.sin(a) * r, z + 0.2], r * 0.06, r * 0.06), stone));
		parts.push(part(place(new THREE.TorusGeometry(r * 0.13, r * 0.035, 3, 8), { x: x + Math.cos(a + Math.PI / petals) * r * 0.7, y: y + Math.sin(a + Math.PI / petals) * r * 0.7, z: z + 0.2 }), stone));
	}
	return merge(parts);
}

/** 城垛：沿矩形一圈（宽 w、深 d），垛口高 h */
export function crenellation(w, d, y, { col = 'granite', h = 2.4, gap = 3.2 } = {}) {
	const parts = [];
	const along = (len, fn) => { const n = Math.max(2, Math.round(len / gap)); for (let k = 0; k < n; k += 2) { fn(-len / 2 + (len * (k + 0.5)) / n, len / n); } };
	along(w, (t, s) => { parts.push(cbox(s, h, 1.4, col, { x: t, y, z: d / 2 - 0.7, b: 0.2 }), cbox(s, h, 1.4, col, { x: t, y, z: -d / 2 + 0.7, b: 0.2 })); });
	along(d, (t, s) => { parts.push(cbox(1.4, h, s, col, { x: w / 2 - 0.7, y, z: t, b: 0.2 }), cbox(1.4, h, s, col, { x: -w / 2 + 0.7, y, z: t, b: 0.2 })); });
	return merge(parts);
}

/** 圆塔楼（城堡转角塔、法师塔）：石砌圆身、几层窄窗、托臂挑出的一圈、陡圆锥顶（或城垛平顶）、顶上旗 */
export function turret(x, z, h, r, { y = 0, cols = ['bone_warm', 'marble_shade', 'granite'], roofCols = ['cult_red', 'cult_red_dark'], crenel = false, win = 'glow_gold', flagOn = true, seed = 1, roofH = null } = {}) {
	const parts = [roundMasonry(r, h, { cols, mortar: 'ink_light', course: 4, block: Math.max(4, r * 0.9), seed })];
	const nf = Math.max(1, Math.floor(h / 14));
	for (let i = 0; i < nf; i++) { const a = i * 1.7 + 0.4; parts.push(ROT(archedWall(r * 0.5, 7, 0.8, 1, r * 0.22, 5.4, { type: 'pointed', col: cols[0], back: win, ay: 0.8 }), -a + Math.PI / 2, Math.cos(a) * (r + 0.1), Math.sin(a) * (r + 0.1), 6 + i * 14)); }
	const nc = Math.max(8, Math.round(r * 2.4));
	for (let k = 0; k < nc; k++) { const a = (k / nc) * Math.PI * 2; parts.push(cbox(1, 2, 1.6, 'granite_dark', { x: Math.cos(a) * (r + 0.6), y: h - 2, z: Math.sin(a) * (r + 0.6), ry: -a, b: 0.2 })); }
	parts.push(part(place(new THREE.CylinderGeometry(r + 1.4, r + 1.2, 1.4, 16), { y: h + 0.7 }), 'granite_dark'));
	if (crenel) { for (let k = 0; k < nc; k += 2) { const a = (k / nc) * Math.PI * 2; parts.push(cbox(2, 2.6, 1.2, cols[0], { x: Math.cos(a) * (r + 0.8), y: h + 1.4, z: Math.sin(a) * (r + 0.8), ry: -a, b: 0.2 })); } }
	else { parts.push(conicalRoof(r + 2.2, roofH ?? r * 3.2, h + 1.2, { kind: 'tile', cols: roofCols, tip: 'gold', seg: 14, seed })); }
	if (flagOn) { const top = h + 1.2 + (crenel ? 1 : (roofH ?? r * 3.2)); parts.push(cbox(0.4, 8, 0.4, 'ink', { y: top, b: 0.05 }), anim(cbox(0.2, 2.8, 5, 'civ', { y: top + 4.6, z: 2.6, b: 0.05 }), 'cloth', (xx, yy, zz) => zz / 5)); }
	const m = merge(parts);
	m.translate(x, y, z);
	return m;
}

/**
 * 西幻街屋（都铎木骨 + 哥特）：底层石砌（门、店招、暖光窗），上面 floors 层木骨层层外挑，山墙朝 +Z 街面的陡尖顶，
 * 屋顶一扇老虎窗、一根烟囱；w × d 占地，fh 层高
 */
export function townhouse(w, d, floors, { seed = 1, fh = 8, plaster = null, roofCols = null, shop = false, ry = 0, x = 0, z = 0, y = 0 } = {}) {
	const r = rng(seed);
	const pl = plaster ?? ['bone_warm', 'flesh', 'bone_warm', 'teal', 'yellow_silk'][Math.floor(r() * 5)];
	const rc = roofCols ?? [['violet_dark', 'ink_light'], ['cult_red', 'cult_red_dark'], ['ink_light', 'granite_dark']][Math.floor(r() * 3)];
	const parts = [masonry(w, fh, d, { cols: ['granite', 'granite_dark', 'bone_warm'], mortar: 'ink', course: 2.6, block: 3.6, seed })];
	parts.push(plankDoor(-w * 0.22, d / 2, 3, 5.6, { archTop: true }), windowAt(w * 0.2, 2.4, d / 2, w * 0.3, 3.4, { glow: 'glow_gold', frame: 'ink', shutters: shop ? null : 'cult_red_dark' }));
	if (shop) { parts.push(anim(cbox(w * 0.7, 0.3, 3, r() < 0.5 ? 'cult_red' : 'civ', { y: fh - 1, z: d / 2 + 1.6, rx: 0.35, b: 0.05 }), 'cloth', 0.4), cbox(0.4, 3, 0.4, 'ink', { x: w / 2 + 0.6, y: fh - 3, z: d / 2 - 1, b: 0.05 }), cbox(3, 2, 0.4, 'gold', { x: w / 2 + 2.2, y: fh - 3, z: d / 2 - 1, b: 0.1 })); }
	let yy = fh, ow = w, od = d;
	for (let i = 0; i < floors; i++) {
		ow += 1.6; od += 1.6;
		parts.push(cbox(ow + 0.6, 1, od + 0.6, 'ink', { y: yy, b: 0.2 }));
		parts.push(AT(timberWall(ow, fh, od, { plaster: pl, timber: 'ink', seed: seed + i * 7, braces: i % 2 === 0 }), 0, yy + 1, 0));
		for (const s of [-1, 1]) { parts.push(windowAt(s * ow * 0.24, yy + 1 + fh * 0.3, od / 2 + 0.2, Math.min(3.2, ow * 0.18), fh * 0.45, { glow: r() < 0.7 ? 'glow_gold' : 'ink', frame: 'ink' })); }
		yy += fh + 1;
	}
	const rh = ow * 0.95;
	parts.push(roof(ow, od, rh, yy, { kind: 'shingle', cols: rc, over: 1.6, gableCol: pl, ridge: 'ink', seed: seed + 3 }));
	parts.push(windowAt(0, yy + rh * 0.25, od / 2 - 0.6, ow * 0.22, rh * 0.28, { glow: 'glow_gold', frame: 'ink', arch: true }));
	parts.push(chimney(ow * 0.28, yy + rh * 0.3, -od * 0.2, rh * 0.75, { cols: ['brick', 'brick_dark'], seed, glow: r() < 0.5 ? 'glow_gold' : null }));
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 穹顶（西洋辅助：文艺复兴、维多利亚的铜绿穹顶）：鼓座一圈小窗 + 半球（带肋）+ 灯笼亭 */
export function dome(r, y, { col = 'copper_green', ribs = 'copper_dark', drum = 'bone_warm', drumH = null, win = 'glow_gold', finial = 'gold', seg = 20 } = {}) {
	const parts = [];
	const dh = drumH ?? r * 0.45;
	if (dh > 0) {
		parts.push(part(place(new THREE.CylinderGeometry(r, r + 0.4, dh, seg), { y: y + dh / 2 }), drum));
		const n = Math.max(6, Math.round(seg / 2));
		for (let k = 0; k < n; k++) { const a = (k / n) * Math.PI * 2; parts.push(ROT(archedWall(r * 0.36, dh * 0.7, 0.6, 1, r * 0.18, dh * 0.5, { type: 'round', col: drum, back: win, ay: dh * 0.08 }), -a + Math.PI / 2, Math.cos(a) * (r + 0.1), Math.sin(a) * (r + 0.1), y + dh * 0.1)); }
	}
	const y0 = y + dh, prof = [];
	for (let k = 0; k <= 7; k++) { const a = (k / 7) * Math.PI / 2; prof.push([Math.cos(a) * r + (k === 7 ? 0.01 : 0), Math.sin(a) * r * 1.1]); }
	parts.push(part(lathe(prof, seg).translate(0, y0, 0), col));
	if (ribs) { for (let k = 0; k < 8; k++) { const ang = (k / 8) * Math.PI * 2; parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(prof.map(([a, b]) => v3(Math.cos(ang) * (a + 0.25), y0 + b, Math.sin(ang) * (a + 0.25)))), 10, 0.35, 3, false), ribs)); } }
	const top = y0 + r * 1.1;
	parts.push(part(place(new THREE.CylinderGeometry(r * 0.18, r * 0.2, r * 0.35, 8), { y: top + r * 0.17 }), drum), part(place(new THREE.ConeGeometry(r * 0.24, r * 0.3, 8), { y: top + r * 0.5 }), col));
	if (finial) { parts.push(part(place(ico(r * 0.06 + 0.4, 0), { y: top + r * 0.7 }), finial)); }
	return merge(parts);
}

/** 彩旗绳（节日街景）：从 a 到 b 一条下垂的绳，挂一串三角小旗（会飘） */
export function bunting(a, b, n, cols = ['cult_red', 'bone_warm', 'yellow_silk', 'civ']) {
	const pts = [];
	for (let k = 0; k <= 10; k++) { const t = k / 10; pts.push(v3(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t - Math.sin(Math.PI * t) * 3, a[2] + (b[2] - a[2]) * t)); }
	const curve = new THREE.CatmullRomCurve3(pts);
	const parts = [part(new THREE.TubeGeometry(curve, 12, 0.1, 3, false), 'ink')];
	const ang = Math.atan2(b[2] - a[2], b[0] - a[0]);
	for (let k = 0; k < n; k++) {
		const p = curve.getPointAt((k + 0.5) / n);
		const g = new THREE.ConeGeometry(0.9, 2, 3);
		g.rotateX(Math.PI); g.translate(0, -1, 0); g.scale(1, 1, 0.15);
		place(g, { x: p.x, y: p.y, z: p.z, ry: -ang });
		parts.push(anim(part(g, cols[k % cols.length]), 'cloth', 'height'));
	}
	return merge(parts);
}

/** 街区配景树：干 + 几团树冠（祭红 / 暗紫的秋林），树冠会摆 */
export function tree(x, z, h, { crown = ['cult_red', 'cult_red_dark', 'flesh_dark'], trunk = 'wood_dark', seed = 1, y = 0 } = {}) {
	const r = rng(seed);
	const parts = [part(taperGeo([[x, y, z], [x + r.range(-1, 1), y + h * 0.5, z], [x + r.range(-2, 2), y + h * 0.75, z]], h * 0.06, h * 0.03, 6, 5), trunk)];
	for (let k = 0; k < 5; k++) {
		const a = r() * Math.PI * 2, d = r.range(0, h * 0.18);
		parts.push(anim(part(wobble(place(ico(h * r.range(0.16, 0.24), 1), { x: x + Math.cos(a) * d, y: y + h * r.range(0.66, 0.92), z: z + Math.sin(a) * d, sy: 0.8 }), h * 0.02, 0.3, seed + k, 0.3), crown[k % crown.length]), 'foliage', (xx, yy) => THREE.MathUtils.clamp((yy - y - h * 0.5) / (h * 0.5), 0, 1)));
	}
	return merge(parts);
}

/** 石兽（滴水嘴兽）：蹲在檐角的小怪物，朝外伸头 */
export function gargoyle(x, y, z, s = 1, ry = 0) {
	const parts = [part(wobble(place(ico(1.6 * s, 1), { sy: 0.8 }), 0.2 * s, 0.4, x + z, 0.3), 'granite_dark'), part(place(ico(1 * s, 1), { y: 0.4 * s, z: 1.6 * s }), 'granite_dark')];
	for (const sx of [-1, 1]) { parts.push(part(place(new THREE.ConeGeometry(0.3 * s, 1.2 * s, 4), { x: sx * 0.6 * s, y: 1.4 * s, z: 1.4 * s, rz: -sx * 0.4 }), 'granite_dark'), part(place(new THREE.BoxGeometry(0.1, 1.6 * s, 2 * s), { x: sx * 1.4 * s, y: 0.8 * s, z: -0.4 * s, rz: sx * 0.6 }), 'ink_light')); }
	parts.push(part(place(ico(0.25 * s, 0), { x: 0.4 * s, y: 0.7 * s, z: 2.4 * s }), 'glow_red'), part(place(ico(0.25 * s, 0), { x: -0.4 * s, y: 0.7 * s, z: 2.4 * s }), 'glow_red'));
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}
