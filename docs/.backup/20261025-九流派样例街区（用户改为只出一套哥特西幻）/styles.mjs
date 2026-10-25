// 九种现实建筑流派的风格零件与样例街区（2026-10-25 用户：参考现实几大流派的建筑美学；所有建筑放在一起高低错落、叠上地形高低差像大都市；先各出一套例子看）。
// 流派对照（待用户看过样例后定是每个派系一套，还是合成一套）：
// | 神 · 古文明 | 流派 | 关键造型 |
// | 犹格·索托斯 · 亚狄斯 | 拜占庭—伊斯兰 | 金穹顶、尖拱拱廊、宣礼塔、伊旺门 |
// | 达贡 · 伊哈·恩斯雷 | 威尼斯—地中海海港 | 水上宫邸、葱形尖拱窗、钟楼、系船柱 |
// | 克图格亚 · 福马尔哈特 | 波斯—两河 | 塔庙、四拱火神殿、柱厅、釉砖 |
// | 格赫罗斯 · 斯特雷戈伊卡瓦尔 | 古埃及 | 塔门、方尖碑、纸莎草柱厅、石像 |
// | 伊格 · 瓦卢西亚 | 中美洲 | 斜坡竖板阶梯金字塔、顶上神庙、羽蛇头 |
// | 克苏鲁 · 拉莱耶 | 哥特 | 双塔立面、尖塔、飞扶壁、玫瑰窗、陡顶木骨屋 |
// | 撒托古亚 · 恩盖伊 | 北欧—斯拉夫木构 | 木板教堂层叠顶、龙头、木城塔、原木屋 |
// | 伊塔库亚 · 波瑞亚 | 藏式—蒙古 | 收分白墙宫堡（红宫顶带）、佛塔、经幡、毡帐 |
// | 哈斯塔 · 卡尔克萨 | 中式宫殿 | 台基、红柱、斗拱、明黄琉璃反宇飞檐、多层塔、戏台 |
import { THREE, part, place, merge, wobble, beam, rng, anim } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, eye, tentacle } from './relics.mjs';
import { hexBase, flag, candle, sigil, skulls, crook } from './arch.mjs';
import { cbox, masonry, roundMasonry, stoneWall, plankWall, timberWall, roof, conicalRoof, windowAt, plankDoor, chimney, barrel, crate, sack, pot, woodpile, lanternPost, stoneSteps, fineColumn, cornice, clutter } from './detail.mjs';

const ROT = (g, ry, x = 0, z = 0, y = 0) => { g.rotateY(ry); g.translate(x, y, z); return g; };
const AT = (g, x = 0, y = 0, z = 0) => g.translate(x, y, z);

// ============================================================ 通用的风格零件

/** 拱的轮廓（加进 Shape 当洞或外形）：type = round 圆拱 / pointed 尖拱 / horseshoe 马蹄拱 / ogee 葱形拱 / rect 平口；中心 cx、底 y0、宽 w、高 h（拱脚到顶） */
export function archPath(path, type, cx, y0, w, h) {
	const r = w / 2, spring = y0 + h - (type === 'rect' ? 0 : type === 'pointed' || type === 'ogee' ? w * 0.85 : r);
	path.moveTo(cx - r, y0);
	path.lineTo(cx + r, y0);
	if (type === 'rect') { path.lineTo(cx + r, y0 + h); path.lineTo(cx - r, y0 + h); }
	else if (type === 'round') { path.lineTo(cx + r, spring); path.absarc(cx, spring, r, 0, Math.PI, false); }
	else if (type === 'horseshoe') { path.lineTo(cx + r * 0.86, spring - r * 0.3); path.absarc(cx, spring, r, -0.55, Math.PI + 0.55, false); path.lineTo(cx - r, y0); }
	else if (type === 'pointed') { path.lineTo(cx + r, spring); path.quadraticCurveTo(cx + r, y0 + h - r * 0.2, cx, y0 + h); path.quadraticCurveTo(cx - r, y0 + h - r * 0.2, cx - r, spring); }
	else if (type === 'ogee') { path.lineTo(cx + r, spring); path.bezierCurveTo(cx + r, spring + r * 0.9, cx + r * 0.1, spring + r * 0.3, cx, y0 + h); path.bezierCurveTo(cx - r * 0.1, spring + r * 0.3, cx - r, spring + r * 0.9, cx - r, spring); }
	path.lineTo(cx - r, y0);
	return path;
}

/** 带一排拱洞的墙（拱廊、立面）：宽 w、高 h、厚 d，n 个拱洞（宽 aw、高 ah、离地 ay），洞里是深色或发光的背板；朝 ±Z */
export function archedWall(w, h, d, n, aw, ah, { type = 'pointed', ay = 0, col = 'bone_warm', back = 'ink', trim = null, x = 0, y = 0, z = 0, ry = 0, cols = null } = {}) {
	const s = new THREE.Shape();
	s.moveTo(-w / 2, 0); s.lineTo(w / 2, 0); s.lineTo(w / 2, h); s.lineTo(-w / 2, h); s.lineTo(-w / 2, 0);
	const step = w / n;
	for (let k = 0; k < n; k++) {
		const hole = new THREE.Path();
		archPath(hole, type, -w / 2 + step * (k + 0.5), ay, aw, ah);
		s.holes.push(hole);
	}
	const g = new THREE.ExtrudeGeometry(s, { depth: d, bevelEnabled: true, bevelThickness: 0.25, bevelSize: 0.25, bevelSegments: 1, curveSegments: 8 });
	g.translate(0, 0, -d / 2);
	const parts = [part(g, cols ? (c, f) => cols[Math.floor(c.y / 4) % cols.length] : col)];
	if (back) { parts.push(cbox(w - 0.6, h - 0.6, 0.4, back, { y: 0.3, z: -d / 2 + 0.4, b: 0.05 })); }
	if (trim) {
		for (let k = 0; k < n; k++) {
			const path = new THREE.Path();
			archPath(path, type, -w / 2 + step * (k + 0.5), ay, aw + 1.4, ah + 0.8);
			const pts = path.getPoints(10).filter((p) => p.y > ay + 0.1).map((p) => v3(p.x, p.y, d / 2 + 0.2));
			if (pts.length > 2) { parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 14, 0.45, 4, false), trim)); }
		}
	}
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 四面拱墙围成的一座楼身（每面 n 个拱洞），顶上可盖东西 */
export function archedBlock(w, h, d, nx, nz, { type = 'pointed', col = 'bone_warm', back = 'glow_gold', trim = 'gold', aw = null, ah = null, ay = 1, cols = null } = {}) {
	const t = 1.6;
	const awx = aw ?? (w / nx) * 0.5, awz = aw ?? (d / nz) * 0.5, ahh = ah ?? h * 0.62;
	const o = { type, col, back, trim, ay, cols };
	return merge([
		archedWall(w, h, t, nx, awx, ahh, { ...o, z: d / 2 - t / 2 }),
		archedWall(w, h, t, nx, awx, ahh, { ...o, z: -d / 2 + t / 2, ry: Math.PI }),
		archedWall(d - 2 * t, h, t, nz, awz, ahh, { ...o, x: w / 2 - t / 2, ry: Math.PI / 2 }),
		archedWall(d - 2 * t, h, t, nz, awz, ahh, { ...o, x: -w / 2 + t / 2, ry: -Math.PI / 2 }),
		cbox(w - 2 * t, 0.6, d - 2 * t, 'ink', { y: h - 0.6, b: 0.1 }),
	]);
}

/** 穹顶：鼓座（一圈小拱窗）+ 半球（金或釉色，带肋）+ 顶饰；底在 y */
export function dome(r, y, { col = 'gold', ribs = 'brass_dark', drum = 'bone_warm', drumH = null, win = 'glow_gold', finial = 'gold', profile = 'half', seg = 20 } = {}) {
	const parts = [];
	const dh = drumH ?? r * 0.45;
	if (dh > 0) {
		parts.push(part(place(new THREE.CylinderGeometry(r, r + 0.4, dh, seg), { y: y + dh / 2 }), drum));
		const n = Math.max(6, Math.round(seg / 2));
		for (let k = 0; k < n; k++) { const a = (k / n) * Math.PI * 2; parts.push(ROT(archedWall(r * 0.36, dh * 0.7, 0.6, 1, r * 0.2, dh * 0.5, { type: 'round', col: drum, back: win, ay: dh * 0.08 }), -a + Math.PI / 2, Math.cos(a) * (r + 0.1), Math.sin(a) * (r + 0.1), y + dh * 0.1)); }
		parts.push(part(place(new THREE.TorusGeometry(r + 0.4, 0.6, 3, seg), { y: y + dh, rx: Math.PI / 2 }), 'ink'));
	}
	const y0 = y + dh;
	let prof;
	if (profile === 'onion') { prof = [[r * 1.0, 0], [r * 1.18, r * 0.45], [r * 1.05, r * 0.95], [r * 0.6, r * 1.45], [r * 0.18, r * 1.85], [0.01, r * 2.05]]; }
	else if (profile === 'pointed') { prof = [[r, 0], [r * 0.96, r * 0.35], [r * 0.82, r * 0.72], [r * 0.55, r * 1.05], [r * 0.2, r * 1.3], [0.01, r * 1.4]]; }
	else { prof = []; for (let k = 0; k <= 6; k++) { const a = (k / 6) * Math.PI / 2; prof.push([Math.cos(a) * r + (k === 6 ? 0.01 : 0), Math.sin(a) * r]); } }
	const dg = lathe(prof, seg);
	dg.translate(0, y0, 0);
	parts.push(part(dg, (c, f) => col));
	if (ribs) {
		const curve = prof.map(([a, b]) => [a, b]);
		for (let k = 0; k < 8; k++) {
			const ang = (k / 8) * Math.PI * 2;
			const pts = curve.map(([a, b]) => v3(Math.cos(ang) * (a + 0.25), y0 + b, Math.sin(ang) * (a + 0.25)));
			parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 10, 0.35, 3, false), ribs));
		}
	}
	const top = y0 + prof[prof.length - 1][1];
	if (finial) { parts.push(part(lathe([[0.01, 0], [0.9, 0.3], [1.2, 1.4], [0.5, 2.2], [0.9, 2.8], [0.01, 4.2]], 8), finial).translate(0, top - 0.3, 0)); }
	return merge(parts);
}

/** 宣礼塔 / 钟楼一类的高塔：方或圆塔身分几段、每段一圈挑台，顶上尖帽或洋葱顶 */
export function minaret(x, z, h, r, { shape = 'round', col = 'bone_warm', band = 'glaze_blue', cap = 'cone', capCol = 'gold', balconies = 2, win = 'glow_gold' } = {}) {
	const parts = [];
	const seg = shape === 'round' ? 12 : shape === 'oct' ? 8 : 4;
	const rot = shape === 'square' ? Math.PI / 4 : 0;
	const segs = balconies + 1;
	let y = 0;
	for (let i = 0; i < segs; i++) {
		const hh = (h * 0.82) / segs * (i === 0 ? 1.25 : 0.88), rr = r * (1 - i * 0.12);
		parts.push(part(place(new THREE.CylinderGeometry(rr * 0.97, rr, hh, seg), { y: y + hh / 2, ry: rot }), (c, f) => (Math.floor((c.y - y) / 3) % 4 === 3 ? band : col)));
		for (let k = 0; k < Math.min(seg, 4); k++) { const a = (k / 4) * Math.PI * 2 + (shape === 'square' ? 0 : Math.PI / 4); parts.push(ROT(windowAt(0, 0, 0, rr * 0.35, rr * 0.7, { glow: win, arch: true, frame: 'ink' }), -a + Math.PI / 2, Math.cos(a) * rr * (shape === 'square' ? 0.72 : 0.98), Math.sin(a) * rr * (shape === 'square' ? 0.72 : 0.98), y + hh * 0.55)); }
		y += hh;
		if (i < segs - 1) {
			parts.push(part(place(new THREE.CylinderGeometry(rr * 1.45, rr * 1.0, 2, seg), { y: y + 1, ry: rot }), band), part(place(new THREE.CylinderGeometry(rr * 1.45, rr * 1.45, 1.6, seg), { y: y + 2.8, ry: rot }), 'ink'));
			for (let k = 0; k < seg * 2; k++) { const a = (k / (seg * 2)) * Math.PI * 2; parts.push(cbox(0.4, 1.8, 0.4, col, { x: Math.cos(a) * rr * 1.38, y: y + 2, z: Math.sin(a) * rr * 1.38, b: 0.05 })); }
			y += 3.6;
		}
	}
	const rr = r * (1 - (segs - 1) * 0.12);
	if (cap === 'onion') { parts.push(dome(rr * 0.95, y, { col: capCol, drumH: 0, profile: 'onion', ribs: null, seg: 12 })); }
	else if (cap === 'pyramid') { parts.push(part(place(new THREE.ConeGeometry(rr * 1.35, h * 0.22, 4), { y: y + h * 0.11, ry: Math.PI / 4 }), capCol), part(place(ico(0.9, 0), { y: y + h * 0.23 }), 'gold')); }
	else { parts.push(part(place(new THREE.ConeGeometry(rr * 1.05, h * 0.2, seg), { y: y + h * 0.1, ry: rot }), capCol), part(place(ico(0.8, 0), { y: y + h * 0.205 }), 'gold')); }
	const m = merge(parts);
	m.translate(x, 0, z);
	return m;
}

/** 反宇飞檐的四坡顶（中式、日式）：檐口一圈上翘、坡面下凹，瓦垄一条条；宽 w（X）、深 d、高 h、檐口在 y */
export function curvedRoof(w, d, h, y, { cols = ['yellow_silk', 'yellow_dark'], upturn = null, ridge = 'cult_red_dark', seg = 40, over = 4, ridgeLen = 0.4, finials = 'gold' } = {}) {
	const g = new THREE.CylinderGeometry(0.01, 1, 1, seg, 6, true);
	const p = g.attributes.position;
	const W = w / 2 + over, D = d / 2 + over, up = upturn ?? h * 0.35;
	for (let i = 0; i < p.count; i++) {
		const x = p.getX(i), z = p.getZ(i), yy = p.getY(i) + 0.5;     // yy: 0 檐口 → 1 顶
		const a = Math.atan2(z, x), t = 1 - yy;
		const sq = 1 / Math.max(Math.abs(Math.cos(a)), Math.abs(Math.sin(a)));
		const corner = Math.pow(Math.abs(Math.cos(a) * Math.sin(a)) * 2, 6);
		let X = Math.cos(a) * sq * t, Z = Math.sin(a) * sq * t;
		X = X * W; Z = Z * D;
		if (Math.abs(Z) < D * ridgeLen * (1 - t) * 0 + 1e9) { /* 屋脊段：上部压成一条脊（Z 方向的拉长交给 D > W） */ }
		const Y = y + h * Math.pow(1 - t, 1.0) * 0 + h * (1 - Math.pow(t, 0.55)) + up * corner * Math.pow(t, 3);
		p.setXYZ(i, X, Y, Z);
	}
	const parts = [part(g, (c, f) => (Math.floor(f / 2) % 2 ? cols[0] : cols[1 % cols.length]))];
	// 内面（从下面看檐底）：同一形状稍下移、翻面
	const under = g.clone();
	under.translate(0, -0.8, 0);
	const idx = under.index.array;
	for (let i = 0; i < idx.length; i += 3) { const t0 = idx[i]; idx[i] = idx[i + 1]; idx[i + 1] = t0; }
	parts.push(part(under, 'cult_red_dark'));
	parts.push(part(place(new THREE.BoxGeometry(Math.max(1.6, W * 0.25), 1.8, Math.max(1.6, D * 0.25)), { y: y + h + 0.2 }), ridge));
	if (finials) { for (const s of [-1, 1]) { parts.push(part(place(new THREE.ConeGeometry(0.9, 3.4, 5), { x: s * W * 0.12, y: y + h + 2.4, rz: s * 0.5 }), finials)); } }
	return merge(parts);
}

/** 阶梯台（金字塔、塔庙、宫堡的层台）：n 层，底宽 w0 → 顶宽 w1，总高 h；talud 为每层下半斜坡、上半竖板（中美洲 talud-tablero） */
export function stepped(n, w0, w1, d0, d1, h, { cols = ['sandstone', 'sandstone_dark'], talud = false, x = 0, y = 0, z = 0, panel = null } = {}) {
	const parts = [];
	for (let i = 0; i < n; i++) {
		const t = i / n, w = w0 + (w1 - w0) * t, d = d0 + (d1 - d0) * t, hh = h / n;
		if (talud) {
			parts.push(part(place(new THREE.CylinderGeometry(Math.SQRT1_2, Math.SQRT1_2 * 1.12, hh * 0.45, 4, 1), { y: y + i * hh + hh * 0.225, ry: Math.PI / 4, sx: w, sz: d }), cols[i % cols.length]));
			parts.push(cbox(w * 0.98, hh * 0.55, d * 0.98, panel ?? cols[(i + 1) % cols.length], { y: y + i * hh + hh * 0.45, b: 0.3 }));
			parts.push(cbox(w * 0.9, hh * 0.3, d * 1.0, 'ink_light', { y: y + i * hh + hh * 0.58, b: 0.1 }));
		} else { parts.push(cbox(w, hh, d, cols[i % cols.length], { y: y + i * hh, b: 0.4 })); }
	}
	const m = merge(parts);
	m.translate(x, 0, z);
	return m;
}

/** 收分墙（藏式、埃及塔门）：底宽顶窄的实心块 */
export function battered(w, h, d, batter, col, { x = 0, y = 0, z = 0, ry = 0, top = null } = {}) {
	const g = new THREE.BoxGeometry(w, h, d, 1, 1, 1);
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) { if (p.getY(i) > 0) { p.setX(i, p.getX(i) * (1 - batter)); p.setZ(i, p.getZ(i) * (1 - batter * 0.6)); } }
	g.translate(0, h / 2, 0);
	const parts = [part(g, col)];
	if (top) { parts.push(cbox(w * (1 - batter) + 1, 2.6, d * (1 - batter * 0.6) + 1, top, { y: h - 0.6, b: 0.3 })); }
	const m = merge(parts);
	m.rotateY(ry); m.translate(x, y, z);
	return m;
}

/** 经幡 / 彩旗绳：从 a 到 b 一条下垂的绳，挂一串小方旗（飘） */
export function flagLine(a, b, n, cols = ['glaze_blue', 'bone_warm', 'cult_red', 'copper_green', 'yellow_silk']) {
	const parts = [];
	const pts = [];
	for (let k = 0; k <= 10; k++) { const t = k / 10; pts.push(v3(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t - Math.sin(Math.PI * t) * 4, a[2] + (b[2] - a[2]) * t)); }
	parts.push(part(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(pts), 12, 0.12, 3, false), 'ink'));
	const curve = new THREE.CatmullRomCurve3(pts);
	for (let k = 0; k < n; k++) {
		const p = curve.getPointAt((k + 0.5) / n);
		const g = new THREE.BoxGeometry(1.8, 2.2, 0.1);
		g.translate(0, -1.1, 0);
		const ang = Math.atan2(b[2] - a[2], b[0] - a[0]);
		place(g, { x: p.x, y: p.y, z: p.z, ry: -ang });
		parts.push(anim(part(g, cols[k % cols.length]), 'cloth', 'height'));
	}
	return merge(parts);
}

/** 树（给街区配景）：干 + 几团树冠，树冠打枝叶标记会摆 */
export function tree(x, z, h, { crown = ['cult_red', 'cult_red_dark', 'flesh_dark'], trunk = 'wood_dark', seed = 1, y = 0, cypress = false } = {}) {
	const r = rng(seed);
	const parts = [part(taperGeo([[x, y, z], [x + r.range(-1, 1), y + h * 0.5, z], [x + r.range(-2, 2), y + h * 0.75, z]], h * 0.06, h * 0.03, 6, 5), trunk)];
	if (cypress) { parts.push(anim(part(wobble(place(new THREE.SphereGeometry(h * 0.16, 8, 6), { x, y: y + h * 0.62, z, sy: 2.6 }), h * 0.02, 0.3, seed, 0.3), crown[0]), 'foliage', 'height')); }
	else {
		for (let k = 0; k < 5; k++) {
			const a = r() * Math.PI * 2, d = r.range(0, h * 0.18);
			parts.push(anim(part(wobble(place(ico(h * r.range(0.16, 0.24), 1), { x: x + Math.cos(a) * d, y: y + h * r.range(0.66, 0.92), z: z + Math.sin(a) * d, sy: 0.8 }), h * 0.02, 0.3, seed + k, 0.3), crown[k % crown.length]), 'foliage', (xx, yy) => THREE.MathUtils.clamp((yy - y - h * 0.5) / (h * 0.5), 0, 1)));
		}
	}
	return merge(parts);
}

const base = (top, side = 'ink_light') => hexBase(88, 3, top, side);
const pave = (cols, seed, rad = 80, size = 9) => {
	const r = rng(seed); const parts = []; const step = size * 1.06;
	for (let j = -10; j <= 10; j++) { for (let i = -10; i <= 10; i++) { const x = i * step + (j % 2 ? step / 2 : 0), zz = j * step; if (Math.hypot(x, zz) > rad) { continue; } parts.push(cbox(size * 0.95, 0.6, size * 0.95, cols[Math.floor(r() * cols.length)], { x, y: 3, z: zz, b: 0.2 })); } }
	return merge(parts);
};

// ============================================================ 九组样例街区（一格 = 区域底座 + 主建筑 + 地标塔 + 民居）

// 拜占庭—伊斯兰（犹格·索托斯）：金穹顶的大殿（四面尖拱拱廊、釉蓝饰带），正门伊旺（高尖拱门、钟乳拱的金格），两座宣礼塔，
// 一排白墙平顶民居（木格窗、屋顶小穹），庭院水池
function sampleYog() {
	const parts = [base('sandstone'), pave(['bone_warm', 'sandstone', 'glaze_light'], 1001)];
	parts.push(archedBlock(40, 18, 34, 5, 4, { type: 'pointed', col: 'bone_warm', back: 'glow_gold', trim: 'gold', ay: 1.5 }).translate(0, 3.6, -14));
	parts.push(cbox(42, 2.4, 36, 'glaze_blue', { y: 21.6, z: -14, b: 0.3 }), cbox(40, 1, 34, 'gold', { y: 24, z: -14, b: 0.2 }));
	parts.push(dome(13, 25, { col: 'gold', drumH: 6, win: 'glow_gold' }).translate(0, 0, -14));
	for (const [x, z] of [[-14, -26], [14, -26], [-14, -2], [14, -2]]) { parts.push(dome(4.2, 25, { col: 'glaze_blue', drumH: 2, ribs: null, win: 'glow_gold' }).translate(x, 0, z)); }
	const iwan = archedWall(22, 34, 4, 1, 14, 26, { type: 'pointed', col: 'bone_warm', back: 'ink', trim: 'gold', ay: 0 });
	parts.push(iwan.translate(0, 3.6, 4.4));
	for (let i = 0; i < 4; i++) { for (let k = 0; k < 5 - i; k++) { parts.push(cbox(2.2, 1.6, 1.6, i % 2 ? 'gold' : 'glaze_light', { x: -4.4 + k * 2.2 + i * 1.1, y: 3.6 + 20 + i * 1.6, z: 3.6, b: 0.2 })); } }
	parts.push(cbox(24, 1.6, 5, 'glaze_blue', { y: 3.6 + 34, z: 4.4, b: 0.3 }), sigil(0, 3.6 + 30.5, 6.8, 2.2, 'glow_gold', 'gold'));
	parts.push(plankDoor(0, 4.6, 6, 10, { y: 3.6, wood: 'brass_dark' }));
	for (const x of [-24, 24]) { parts.push(minaret(x, 4, 92, 3.4, { cap: 'cone', capCol: 'glaze_blue', band: 'glaze_blue', balconies: 2 }).translate(0, 3, 0)); }
	parts.push(cbox(18, 0.8, 10, 'marble_shade', { y: 3.6, z: 22, b: 0.3 }), cbox(16, 0.4, 8, 'cetina', { y: 4.2, z: 22, b: 0.1 }));
	for (const [x, z, h, s] of [[-58, 10, 16, 11], [-50, 34, 22, 12], [-32, 52, 12, 10], [52, 18, 20, 12], [44, 42, 14, 11], [26, 58, 18, 10]]) {
		parts.push(masonry(s, h, s, { x, y: 3, z, cols: ['bone_warm', 'marble_shade'], course: 4, block: 6, seed: x * 7 + z }), cbox(s + 1, 1.2, s + 1, 'sandstone_dark', { x, y: 3 + h, z, b: 0.3 }));
		for (let fl = 0; fl < Math.floor(h / 8); fl++) { parts.push(windowAt(x, 3 + 3 + fl * 8, z + s / 2, 2.4, 3.6, { arch: true, frame: 'wood_dark', glow: 'glow_gold' })); }
		if (h > 15) { parts.push(dome(s * 0.22, 3 + h + 1.2, { col: 'glaze_light', drumH: 0, ribs: null, finial: null, seg: 10 }).translate(x, 0, z)); }
	}
	parts.push(tree(-30, 26, 22, { crown: ['copper_green', 'karst_green'], seed: 1002, cypress: true }), tree(32, 30, 26, { crown: ['copper_green'], seed: 1003, cypress: true }));
	return merge(parts);
}

// 威尼斯—地中海海港（达贡）：一半是运河（水面会流光），宫邸立在木桩上（一排葱形尖拱窗、粉白相间的石面、雉堞形檐口），
// 方砖钟楼（尖锥顶、钟室发光），运河边条纹系船柱、拱桥、窄高的彩色民居（三四层、条纹遮阳篷）
function sampleDeep() {
	const parts = [base((c) => (c.x > 18 ? 'cetina' : 'sandstone'), 'ink_light')];
	parts.push(anim(cbox(70, 0.6, 170, 'cetina', { x: 54, y: 2.6, b: 0.1 }), 'water', 1));
	parts.push(pave(['bone_warm', 'terracotta', 'marble_shade'], 1101, 70, 9).translate(-14, 0, 0));
	const palazzo = merge([
		masonry(36, 9, 22, { cols: ['flesh', 'bone_warm'], mortar: 'flesh_dark', course: 3, block: 6, seed: 1102 }),
		archedWall(36, 9, 1.6, 6, 3.6, 7, { type: 'round', col: 'bone_warm', back: 'ink', trim: 'teal_dark', y: 0, z: 11.4 }),
		archedWall(36, 11, 1.6, 9, 2.2, 7.6, { type: 'ogee', col: 'flesh', back: 'glow_gold', trim: 'bone_warm', y: 9, z: 11.4, ay: 1.6 }),
		cbox(36, 11, 20, 'flesh', { y: 9, b: 0.2 }),
		archedWall(36, 9, 1.6, 7, 2.6, 6, { type: 'ogee', col: 'bone_warm', back: 'glow_gold', trim: 'teal_dark', y: 20, z: 11.4, ay: 1.2 }),
		cbox(36, 9, 20, 'bone_warm', { y: 20, b: 0.2 }),
		cbox(38, 1.4, 23, 'teal_dark', { y: 29, b: 0.3 }),
	]);
	for (let k = 0; k < 12; k++) { palazzo.merge?.(); }
	const crenels = [];
	for (let k = 0; k < 12; k++) { crenels.push(part(place(new THREE.ConeGeometry(1.2, 2.6, 4), { x: -16.5 + k * 3, y: 31.6, z: 11.4, ry: Math.PI / 4 }), 'bone_warm')); }
	parts.push(AT(merge([palazzo, ...crenels]), 4, 3, -24));
	for (let k = 0; k < 8; k++) { parts.push(anim(cbox(1.2, 14, 1.2, k % 2 ? 'bone_warm' : 'cult_red', { x: 24 + (k % 4) * 9, y: -6, z: -8 + Math.floor(k / 4) * 30, b: 0.2 }), 'rigid'), part(place(ico(1, 0), { x: 24 + (k % 4) * 9, y: 8.6, z: -8 + Math.floor(k / 4) * 30 }), 'gold')); }
	parts.push(masonry(11, 70, 11, { x: -30, y: 3, z: -20, cols: ['brick', 'brick_dark'], mortar: 'ink', course: 3, block: 4, seed: 1103 }));
	parts.push(archedBlock(12, 9, 12, 2, 2, { type: 'round', col: 'bone_warm', back: 'glow_gold', trim: 'gold' }).translate(-30, 73, -20));
	parts.push(cbox(13, 1.6, 13, 'bone_warm', { x: -30, y: 82, z: -20, b: 0.3 }), part(place(new THREE.ConeGeometry(7.6, 24, 4), { x: -30, y: 95.6, z: -20, ry: Math.PI / 4 }), 'teal_dark'), part(place(ico(1.2, 0), { x: -30, y: 108.6, z: -20 }), 'gold'));
	const bridge = new THREE.TorusGeometry(10, 1.8, 4, 12, Math.PI);
	parts.push(part(place(bridge, { x: 26, y: 2, z: 30, ry: Math.PI / 2, sz: 3 }), 'bone_warm'), cbox(5.6, 0.8, 22, 'marble_shade', { x: 26, y: 11.4, z: 30, b: 0.2 }));
	const cols = ['flesh', 'yellow_silk', 'teal', 'cult_red', 'bone_warm', 'ochre'];
	for (const [x, z, h, i] of [[-56, 20, 30, 0], [-46, 20, 36, 1], [-36, 20, 26, 2], [-56, 44, 24, 3], [-44, 46, 32, 4], [-28, 50, 28, 5], [6, 52, 34, 1], [16, 54, 26, 3]]) {
		parts.push(cbox(9.6, h, 12, cols[i], { x, y: 3, z, b: 0.3 }), roof(9.6, 12, 4.4, 3 + h, { kind: 'tile', cols: ['terracotta', 'cult_red_dark'], over: 1, gableCol: cols[i], seed: x + z }).translate(x, 0, z));
		for (let fl = 0; fl < Math.floor((h - 4) / 8); fl++) { parts.push(windowAt(x, 3 + 5 + fl * 8, z + 6, 2.6, 4, { shutters: fl % 2 ? 'teal_dark' : 'copper_green', glow: 'glow_gold' })); }
		const awn = new THREE.BoxGeometry(8, 0.3, 3.6, 4, 1, 1);
		parts.push(anim(part(place(awn, { x, y: 3 + 4.2, z: z + 7.6, rx: 0.4 }), (c, f) => (Math.floor((c.x + 50) / 2) % 2 ? 'cult_red' : 'bone_warm')), 'cloth', 0.5));
	}
	parts.push(lanternPost(14, 3, 14, 12), lanternPost(14, 3, -40, 12));
	const gondola = part(lathe([[0.01, -1.4], [2, -1], [2.4, 0.6], [0.01, 0.6]], 8), 'ink');
	gondola.scale(1, 1, 5); gondola.translate(48, 3.6, 4); parts.push(gondola, part(place(new THREE.ConeGeometry(0.6, 3, 4), { x: 48, y: 5, z: 16, rx: 0.4 }), 'gold'));
	parts.push(...tentacle([[64, 2.4, -30], [66, 10, -27], [63, 16, -24], [60, 18, -26]], 2, 0.4, 'teal_dark', 'teal', 'glow_teal').map((g) => anim(g, 'tentacle', 'height')));
	return merge(parts);
}

// 波斯—两河（克图格亚）：三层塔庙（坡道、釉蓝顶层、顶上火坛），四拱火神殿（中间圣火常燃），柱厅（双牛柱头），
// 土坯平顶民居（风塔）、椰枣树
function sampleEmber() {
	const parts = [base('sand_dark'), pave(['sandstone', 'adobe', 'sandstone_dark'], 1201, 82, 10)];
	parts.push(stepped(3, 48, 22, 44, 20, 42, { cols: ['adobe_dark', 'adobe', 'sandstone_dark'], x: -18, z: -22 }).translate(0, 3, 0));
	for (let k = 0; k < 3; k++) { parts.push(cbox(48 - k * 13, 1.4, 44 - k * 12, k === 2 ? 'glaze_blue' : 'sandstone', { x: -18, y: 3 + (k + 1) * 14 - 1.4, z: -22, b: 0.3 })); }
	parts.push(part(beam([-18, 3, 4], [-18, 17, -8], 6, 1.6), 'adobe_light'), part(beam([-18, 17, -8], [-18, 31, -14], 5, 1.4), 'adobe_light'));
	parts.push(archedBlock(14, 10, 14, 1, 1, { type: 'pointed', col: 'glaze_blue', back: 'glow_red', trim: 'gold' }).translate(-18, 45, -22), dome(6.6, 55, { col: 'glaze_blue', drumH: 1, ribs: 'gold', win: 'glow_red' }).translate(-18, 0, -22));
	const fire = (x, y, z, s) => merge([part(lathe([[0.01, 0], [3 * s, 0.4], [3.6 * s, 3 * s], [2.6 * s, 3.4 * s], [0.01, 3.4 * s]], 10), 'brass_dark').translate(x, y, z), anim(part(place(new THREE.OctahedronGeometry(3 * s, 0), { x, y: y + 6 * s, z, sy: 2 }), 'lava_hot'), 'flame', 'height'), anim(part(place(new THREE.OctahedronGeometry(1.8 * s, 0), { x, y: y + 9 * s, z, sy: 2.2, ry: 0.5 }), 'glow_gold'), 'flame', 'height')]);
	parts.push(archedBlock(20, 14, 20, 1, 1, { type: 'pointed', col: 'sandstone', back: null, trim: 'gold', aw: 12, ah: 11 }).translate(32, 3, -20), dome(10, 17, { col: 'adobe', drumH: 0, ribs: null, finial: 'gold' }).translate(32, 0, -20), fire(32, 3.6, -20, 1.2));
	for (let i = 0; i < 4; i++) { for (let j = 0; j < 2; j++) {
		const x = 18 + i * 9, z = 18 + j * 12;
		parts.push(fineColumn(x, z, 26, 1.3, { y: 3, col: 'sandstone', cap: 'sandstone_dark', flutes: 12 }));
		for (const s of [-1, 1]) { parts.push(part(place(ico(1.5, 1), { x: x + s * 2, y: 29.6, z, sx: 1.6 }), 'glaze_blue'), part(place(new THREE.ConeGeometry(0.4, 1.6, 4), { x: x + s * 3.4, y: 30.8, z, rz: -s * 0.8 }), 'gold')); }
	} }
	parts.push(cbox(36, 2, 18, 'cedar' in {} ? 'wood' : 'wood_dark', { x: 31.5, y: 30.4, z: 24, b: 0.4 }), cbox(37, 1.2, 19, 'glaze_blue', { x: 31.5, y: 32.4, z: 24, b: 0.3 }));
	for (const [x, z, h] of [[-62, 20, 14], [-48, 34, 18], [-30, 48, 12], [-58, 46, 16], [-14, 60, 14]]) {
		parts.push(cbox(13, h, 12, 'adobe', { x, y: 3, z, b: 0.6 }), cbox(13.6, 1.2, 12.6, 'adobe_dark', { x, y: 3 + h, z, b: 0.3 }), windowAt(x - 2, 3 + h * 0.5, z + 6, 2, 3, { glow: 'glow_red', arch: true, frame: 'adobe_dark' }), plankDoor(x + 3, z + 6, 3, 5, { y: 3 }));
		if (h > 13) { parts.push(cbox(4, 9, 4, 'adobe_light', { x: x - 3, y: 3 + h, z: z - 2, b: 0.4 }), cbox(4.4, 3, 4.4, 'ink', { x: x - 3, y: 3 + h + 5, z: z - 2, b: 0.2 }), cbox(4.6, 1, 4.6, 'adobe_dark', { x: x - 3, y: 3 + h + 9, z: z - 2, b: 0.2 })); }
	}
	for (const [x, z] of [[-6, 34], [62, -48], [-70, -10]]) { parts.push(part(taperGeo([[x, 3, z], [x + 1, 16, z], [x + 2, 26, z + 1]], 1.2, 0.8, 8, 5), 'palm_trunk')); for (let k = 0; k < 7; k++) { const a = (k / 7) * Math.PI * 2; parts.push(anim(part(taperGeo([[x + 2, 29, z + 1], [x + 2 + Math.cos(a) * 6, 30, z + 1 + Math.sin(a) * 6], [x + 2 + Math.cos(a) * 11, 25, z + 1 + Math.sin(a) * 11]], 1.4, 0.2, 6, 3), 'palm'), 'foliage', 1)); } }
	parts.push(fire(6, 3, 10, 0.7));
	return merge(parts);
}

// 古埃及（格赫罗斯）：大塔门（两座收分门楼、彩绘横带、门上眼纹、旗杆）→ 纸莎草柱厅 → 一对方尖碑、一列狮身石像；
// 平顶泥砖民居、棕榈
function sampleGaze() {
	const parts = [base('sand_light'), pave(['sandstone', 'sand_light', 'sandstone_dark'], 1301, 82, 11)];
	for (const x of [-15, 15]) {
		parts.push(battered(22, 46, 12, 0.22, 'sandstone', { x, y: 3, z: 14, top: 'sandstone_dark' }));
		for (const y of [10, 30]) { parts.push(cbox(18.6 - y * 0.08, 2, 0.5, y > 20 ? 'glaze_blue' : 'cult_red', { x, y: 3 + y, z: 20.2 - y * 0.03, b: 0.1 })); }
		parts.push(eye(x, 3 + 36, 20.4 - 1, 3.2, 'glow_red', { slit: false }));
		for (const s of [-1, 1]) { parts.push(cbox(0.8, 60, 0.8, 'wood_dark', { x: x + s * 6, y: 3, z: 21.6, b: 0.1 }), anim(cbox(0.2, 7, 4, 'civ', { x: x + s * 6 + 0.4, y: 3 + 50, z: 23.8, b: 0.05 }), 'cloth', 1)); }
	}
	parts.push(cbox(10, 34, 8, 'sandstone', { y: 3, z: 14, b: 0.4 }), cbox(9, 22, 0.6, 'ink', { y: 3, z: 18.2, b: 0.05 }), cbox(12, 3, 9, 'gold', { y: 37, z: 14, b: 0.3 }), sigil(0, 30, 18.4, 2.6, 'glow_red', 'gold'));
	for (let i = 0; i < 4; i++) { for (let j = 0; j < 3; j++) {
		const x = -15 + i * 10, z = -6 - j * 10;
		parts.push(part(lathe([[2.4, 0], [2.8, 1], [2.4, 3], [2.2, 20], [3.6, 24], [4.2, 27], [0.01, 27]], 10), (c, f) => (c.y > 22 ? 'copper_green' : c.y > 19 ? 'glaze_blue' : f % 2 ? 'sandstone' : 'sand_light')).translate(x, 3, z));
	} }
	parts.push(cbox(40, 2.4, 32, 'sandstone_dark', { y: 30, z: -16, b: 0.4 }), cbox(41, 1, 33, 'glaze_blue', { y: 32.4, z: -16, b: 0.2 }));
	for (const x of [-30, 30]) { parts.push(cbox(6, 2, 6, 'sandstone_dark', { x, y: 3, z: 34, b: 0.3 }), part(place(new THREE.CylinderGeometry(1.4, 2.6, 52, 4), { x, y: 31, z: 34, ry: Math.PI / 4 }), (c, f) => (f % 2 ? 'sandstone' : 'sand_light')), part(place(new THREE.ConeGeometry(2, 4, 4), { x, y: 59, z: 34, ry: Math.PI / 4 }), 'gold'), eye(x, 46, 35.8, 1.2, 'glow_red')); }
	for (let k = 0; k < 4; k++) {
		for (const s of [-1, 1]) {
			const x = s * 9, z = 42 + k * 9;
			parts.push(cbox(5, 2, 8, 'sandstone_dark', { x, y: 3, z, b: 0.3 }), cbox(4, 3, 6, 'sandstone', { x, y: 5, z: z - 0.6, b: 0.6 }), part(place(ico(1.8, 1), { x, y: 9, z: z + 2.4, sy: 1.2 }), 'sandstone'), cbox(4.4, 3, 1.2, 'glaze_blue', { x, y: 7.4, z: z + 1.6, b: 0.2 }));
		}
	}
	for (const [x, z, h] of [[-60, 6, 12], [-52, 26, 16], [-62, -24, 10], [52, 2, 14], [60, 24, 10], [44, -40, 18]]) { parts.push(cbox(12, h, 12, 'adobe_light', { x, y: 3, z, b: 0.6 }), cbox(12.4, 1, 12.4, 'sandstone_dark', { x, y: 3 + h, z, b: 0.2 }), windowAt(x, 3 + h * 0.55, z + 6, 2.4, 2, { glow: 'glow_gold', frame: 'ink' }), cbox(5, 2.4, 5, 'wood', { x: x + 2, y: 3 + h + 1, z: z - 2, b: 0.2 })); }
	for (const [x, z] of [[-40, 54], [40, 52], [-72, -6]]) { parts.push(part(taperGeo([[x, 3, z], [x + 1, 18, z], [x + 2, 28, z]], 1.2, 0.8, 8, 5), 'palm_trunk')); for (let k = 0; k < 7; k++) { const a = (k / 7) * Math.PI * 2; parts.push(anim(part(taperGeo([[x + 2, 31, z], [x + 2 + Math.cos(a) * 6, 32, z + Math.sin(a) * 6], [x + 2 + Math.cos(a) * 11, 27, z + Math.sin(a) * 11]], 1.4, 0.2, 6, 3), 'palm'), 'foliage', 1)); } }
	return merge(parts);
}

// 中美洲（伊格）：斜坡竖板阶梯金字塔（九层、正面大阶梯、两侧羽蛇头栏杆、顶上祭红神庙、冠饰墙），
// 球场一段、草顶石基民居、雨林树
function sampleScale() {
	const parts = [base('jungle'), pave(['karst', 'sandstone', 'karst_dark'], 1401, 70, 11)];
	parts.push(stepped(7, 64, 26, 60, 24, 56, { cols: ['bone_warm', 'karst'], talud: true, panel: 'cult_red_dark', z: -10 }).translate(0, 3, 0));
	parts.push(part(beam([0, 3, 26], [0, 59, -10 + 12], 12, 2), 'bone_warm'));
	for (let k = 0; k < 18; k++) { parts.push(cbox(11.4, 0.8, 1.2, k % 2 ? 'karst' : 'bone_warm', { y: 3 + k * 3.1, z: 24.6 - k * 1.0, b: 0.15 })); }
	for (const s of [-1, 1]) {
		parts.push(part(beam([s * 7, 4, 27], [s * 7, 60, -10 + 12], 2.4, 2.4), (c, f) => (f % 3 ? 'copper_green' : 'gold')));
		parts.push(part(place(ico(3.4, 1), { x: s * 7, y: 6, z: 28.6, sz: 1.5 }), 'copper_green'), part(place(new THREE.ConeGeometry(2, 3.6, 4), { x: s * 7, y: 4.6, z: 32.6, rx: Math.PI / 2 }), 'cult_red'), part(place(ico(0.6, 0), { x: s * 7 + s * 1.4, y: 8, z: 30.4 }), 'glow_gold'));
		for (let k = 0; k < 3; k++) { parts.push(anim(cbox(0.3, 3, 2, ['copper_green', 'cult_red', 'gold'][k], { x: s * 7, y: 7.6, z: 26.6 - k * 1.6, rx: -0.5 - k * 0.2, b: 0.05 }), 'cloth', 1)); }
	}
	parts.push(masonry(22, 12, 18, { y: 59, z: -10, cols: ['cult_red', 'cult_red_dark'], mortar: 'ink', course: 3, block: 5, seed: 1402 }), plankDoor(0, -1, 6, 7, { y: 59, wood: 'ink' }));
	parts.push(cbox(24, 1.6, 20, 'bone_warm', { y: 71, z: -10, b: 0.4 }), archedWall(22, 14, 1.4, 6, 2, 9, { type: 'rect', col: 'cult_red', back: null, y: 72.6, z: -14, ay: 2 }));
	parts.push(eye(0, 66, -0.6, 2.4, 'glow_gold'), sigil(0, 80, -13, 2.6, 'glow_gold', 'copper_green'));
	for (const s of [-1, 1]) { parts.push(stepped(3, 10, 4, 34, 30, 10, { cols: ['karst', 'bone_warm'], x: s * 54, z: -40 }).translate(0, 3, 0)); }
	parts.push(cbox(6, 0.3, 30, 'sand_dark', { y: 3.2, z: -40, b: 0.1 }), part(place(new THREE.TorusGeometry(2, 0.6, 4, 10), { x: 49.6, y: 10, z: -40, ry: Math.PI / 2 }), 'bone_warm'));
	for (const [x, z, s] of [[-54, 20, 1], [-44, 42, 0.9], [-22, 56, 0.8], [46, 26, 1], [30, 50, 0.9], [56, 46, 0.8]]) {
		parts.push(masonry(14 * s, 4, 12 * s, { x, y: 3, z, cols: ['karst', 'karst_dark'], course: 2, block: 4, seed: x + z }), cbox(12 * s, 8, 10 * s, 'adobe_light', { x, y: 7, z, b: 0.4 }));
		parts.push(roof(12 * s, 10 * s, 12 * s, 15, { kind: 'thatch', cols: ['thatch', 'thatch_dark', 'reed_dry'], over: 2.4, gableCol: 'adobe_light', seed: x * 3 + z }).translate(x, 0, z), plankDoor(x, z + 5 * s, 3, 5, { y: 7, archTop: false }));
	}
	for (const [x, z, h] of [[-70, -16, 40], [68, 0, 44], [-34, -58, 36], [18, 66, 38]]) { parts.push(tree(x, z, h, { crown: ['jungle', 'jungle_dark', 'jungle_light'], seed: x * 5 + z, y: 3 })); }
	return merge(parts);
}

// 哥特（克苏鲁）：双塔立面的大教堂（尖拱门三扇、玫瑰窗发青光、尖塔带小尖塔、飞扶壁、陡峭暗紫石板顶，整体往一侧歪着沉），
// 窄高的木骨屋（陡顶、山墙朝街、上层外挑）、墓碑、枯树
function sampleSlumber() {
	const parts = [base('moss_dark'), pave(['ink_light', 'granite_dark', 'granite'], 1501, 82, 8)];
	const nave = merge([
		archedBlock(22, 30, 54, 1, 6, { type: 'pointed', col: 'granite', back: 'glow_teal', trim: 'ink', aw: 3, ah: 18, ay: 6 }),
		roof(22, 54, 22, 30, { kind: 'tile', cols: ['violet_dark', 'ink_light'], over: 1.5, gableCol: 'granite', ridge: 'ink', seed: 1502 }),
	]);
	parts.push(AT(nave, 0, 3, -18));
	for (const s of [-1, 1]) {
		for (let k = 0; k < 5; k++) {
			const z = -38 + k * 10;
			parts.push(cbox(3, 24, 4, 'granite_dark', { x: s * 20, y: 3, z, b: 0.4 }), part(place(new THREE.ConeGeometry(1.8, 7, 4), { x: s * 20, y: 30.5, z, ry: Math.PI / 4 }), 'granite_dark'));
			parts.push(part(beam([s * 19, 26, z], [s * 11.6, 32, z], 1.6, 2), 'granite'));
		}
	}
	const front = merge([
		archedWall(26, 40, 3, 3, 5.4, 18, { type: 'pointed', col: 'granite', back: 'ink', trim: 'ink_light', ay: 0 }),
		part(place(new THREE.CircleGeometry(6, 16), { y: 28, z: 1.6 }), 'glow_teal'),
		part(place(new THREE.TorusGeometry(6.4, 1, 4, 16), { y: 28, z: 1.6 }), 'granite_dark'),
	]);
	for (let k = 0; k < 8; k++) { const a = (k / 8) * Math.PI * 2; front.merge?.(); parts.push(part(beam([Math.cos(a) * 0.8, 28 + Math.sin(a) * 0.8, 1.8], [Math.cos(a) * 6, 28 + Math.sin(a) * 6, 1.8], 0.6, 0.4), 'granite_dark').translate(0, 3, 9.6)); }
	parts.push(AT(front, 0, 3, 9.6));
	for (const s of [-1, 1]) {
		parts.push(masonry(12, 58, 12, { x: s * 18, y: 3, z: 8, cols: ['granite', 'granite_dark', 'ink_light'], mortar: 'ink', course: 4, block: 5, seed: 1503 + s }));
		for (const y of [16, 30, 44]) { parts.push(archedWall(8, 10, 0.8, 2, 2.2, 8, { type: 'pointed', col: 'granite', back: 'glow_teal', y: 3 + y, x: s * 18, z: 14.3 })); }
		parts.push(part(place(new THREE.CylinderGeometry(0.5, 7, 40, 8), { x: s * 18, y: 3 + 58 + 20, z: 8 }), (c, f) => (f % 2 ? 'violet_dark' : 'ink_light')), part(place(ico(1, 0), { x: s * 18, y: 3 + 58 + 41, z: 8 }), 'glow_teal'));
		for (const [dx, dz] of [[-6, -6], [6, -6], [-6, 6], [6, 6]]) { parts.push(part(place(new THREE.ConeGeometry(1.2, 10, 4), { x: s * 18 + dx, y: 3 + 58 + 5, z: 8 + dz }), 'granite_dark')); }
	}
	parts.push(eye(0, 3 + 48, 11.6, 3, 'glow_teal'));
	const church = merge(parts.splice(2));
	church.rotateZ(0.06); church.rotateX(-0.03); church.translate(0, -1.5, 0);
	parts.push(church);
	for (const [x, z, h, i] of [[-58, 16, 26, 0], [-48, 36, 32, 1], [-62, 40, 22, 2], [52, 12, 30, 3], [44, 34, 24, 4], [58, 38, 28, 5], [-28, 56, 20, 6], [28, 58, 24, 7]]) {
		const t = timberWall(10, h * 0.5, 10, { plaster: i % 2 ? 'bone_warm' : 'flesh', timber: 'ink', seed: i });
		const up = timberWall(11.6, h * 0.45, 11.6, { plaster: i % 3 ? 'bone_warm' : 'teal_dark', timber: 'ink', seed: i + 9 });
		parts.push(AT(merge([masonry(10, 4, 10, { cols: ['granite', 'granite_dark'], mortar: 'ink', course: 2, block: 3, seed: i }), AT(t, 0, 4, 0), AT(up, 0, 4 + h * 0.5, 0), AT(roof(11.6, 11.6, h * 0.5, 4 + h * 0.95, { kind: 'shingle', cols: ['violet_dark', 'ink_light', 'violet'], over: 1.4, gableCol: 'ink', seed: i * 3 }), 0, 0, 0), windowAt(0, 4 + h * 0.62, 5.9, 2.4, 3.4, { glow: 'glow_teal', frame: 'ink' }), windowAt(0, 4 + h * 0.18, 5.1, 2.4, 3, { glow: 'glow_gold', frame: 'ink' }), chimney(3, 4 + h * 0.8, -3, h * 0.35, { cols: ['granite_dark', 'ink_light'], glow: null, seed: i })]), x, 3, z));
	}
	for (let k = 0; k < 9; k++) { const x = -20 + (k % 3) * 8 - 46, z = -44 + Math.floor(k / 3) * 8; parts.push(cbox(3, 4.6, 1, 'granite', { x, y: 3, z, rz: (k % 3 - 1) * 0.12, b: 0.3 }), part(place(new THREE.CylinderGeometry(1.5, 1.5, 1, 8, 1, false, 0, Math.PI), { x, y: 7.6, z, rx: Math.PI / 2, rz: Math.PI / 2 }), 'granite')); }
	parts.push(tree(56, -40, 34, { crown: ['ink_light', 'violet_dark'], trunk: 'ink', seed: 1504, y: 3 }));
	return merge(parts);
}

// 北欧—斯拉夫木构（撒托古亚）：木板教堂（四层层叠的陡木瓦顶、檐角龙头、顶上小洋葱顶），木城塔（帐篷顶），
// 原木屋（草皮 / 木瓦顶、雕花山墙）、屋顶积雪、冰挂、门口茧
function sampleTorpor() {
	const parts = [base('snow_shadow'), pave(['wood_dark', 'wood', 'ink_light'], 1601, 70, 10)];
	const r = rng(1602);
	const tiers = [[34, 34, 14, 3], [26, 26, 12, 17], [18, 18, 10, 29], [11, 11, 9, 39]];
	for (const [w, d, h, y] of tiers) {
		parts.push(plankWall(w, h, 1, { y, z: d / 2 }), plankWall(w, h, 1, { y, z: -d / 2 }), plankWall(d, h, 1, { y, x: w / 2, ry: Math.PI / 2 }), plankWall(d, h, 1, { y, x: -w / 2, ry: Math.PI / 2 }));
		const rf = roof(w + 4, d + 4, 7, y + h - 4, { kind: 'shingle', cols: ['wood_dark', 'ink_light', 'wood'], over: 2, gableCol: 'wood_dark', ridge: 'ink', seed: y });
		parts.push(rf, ROT(roof(w + 4, d + 4, 7, y + h - 4, { kind: 'shingle', cols: ['wood_dark', 'ink_light'], over: 2, gableCol: 'wood_dark', seed: y + 1 }), Math.PI / 2));
		parts.push(cbox(w + 7, 0.8, 1.6, 'snow', { y: y + h - 3.6, z: d / 2 + 3, b: 0.3 }));
		for (const [sx, sz] of [[-1, 1], [1, 1], [-1, -1], [1, -1]]) { parts.push(part(taperGeo([[sx * (w / 2 + 3), y + h - 4, sz * (d / 2 + 3)], [sx * (w / 2 + 6), y + h - 1, sz * (d / 2 + 6)], [sx * (w / 2 + 7), y + h + 2, sz * (d / 2 + 5)]], 1, 0.3, 6, 4), 'ink')); }
	}
	parts.push(dome(3, 51, { col: 'gold', drumH: 2, profile: 'onion', ribs: null, win: 'glow_gold', seg: 10 }));
	parts.push(plankDoor(0, 17.6, 6, 9, { y: 3 }), sigil(0, 14, 17.8, 2, 'glow_gold', 'gold'));
	for (let k = 0; k < 12; k++) { parts.push(part(place(new THREE.ConeGeometry(0.4, r.range(2, 5), 4), { x: -15 + k * 2.7, y: 3 + 14 - 4.6, z: 21.4, rx: Math.PI }), 'ice_side')); }
	const tw = merge([plankWall(14, 50, 1, { z: 7 }), plankWall(14, 50, 1, { z: -7 }), plankWall(14, 50, 1, { x: 7, ry: Math.PI / 2 }), plankWall(14, 50, 1, { x: -7, ry: Math.PI / 2 }), cbox(18, 8, 18, 'wood_dark', { y: 50, b: 0.4 }), part(place(new THREE.ConeGeometry(13, 26, 4), { y: 71, ry: Math.PI / 4 }), (c, f) => (f % 2 ? 'wood_dark' : 'ink_light')), part(place(new THREE.ConeGeometry(4, 3, 4), { y: 64, ry: Math.PI / 4 }), 'snow')]);
	for (let k = 0; k < 4; k++) { tw.merge?.(); }
	parts.push(AT(merge([tw, windowAt(0, 52, 9, 3, 3, { glow: 'glow_gold' }), anim(cbox(0.2, 6, 5, 'civ', { x: 0.2, y: 86, z: 2.6, b: 0.05 }), 'cloth', 1), cbox(0.6, 6, 0.6, 'ink', { y: 84, b: 0.1 })]), -44, 3, -28));
	for (const [x, z, s] of [[-56, 18, 1], [-40, 44, 0.9], [44, -10, 1], [56, 18, 0.9], [36, 44, 1.1], [-12, 58, 0.8]]) {
		const logs = [];
		for (let k = 0; k < 6; k++) { for (const [w, d, ox, oz, ry] of [[16 * s, 0, 0, 6 * s, 0], [16 * s, 0, 0, -6 * s, 0], [12 * s, 0, 8 * s, 0, Math.PI / 2], [12 * s, 0, -8 * s, 0, Math.PI / 2]]) { logs.push(part(place(new THREE.CylinderGeometry(1.1, 1.1, w + 2, 6), { x: ox, y: 1.1 + k * 2, z: oz, rz: Math.PI / 2, ry }), k % 2 ? 'wood' : 'wood_dark')); } }
		logs.push(roof(16 * s, 12 * s, 9 * s, 12, { kind: 'shingle', cols: ['sod', 'sod_dark', 'moss'], over: 2, gableCol: 'wood', seed: x + z }).rotateY(Math.PI / 2), cbox(18 * s, 1, 3, 'snow', { y: 12 + 8 * s, b: 0.3 }), plankDoor(0, 6.4 * s, 3.6, 6, { archTop: false }), windowAt(5 * s, 4, 6.4 * s, 2.4, 2.4, { shutters: 'cult_red_dark' }), chimney(-4 * s, 14, -2, 8, { cols: ['granite', 'granite_dark'], seed: x }));
		parts.push(AT(merge(logs), x, 3, z));
	}
	for (const [x, z] of [[18, 26], [-22, 30]]) { parts.push(part(wobble(place(new THREE.SphereGeometry(3.6, 10, 8), { x, y: 6.6, z, sy: 1.6 }), 0.4, 0.3, x, 0.2), 'bone_warm'), anim(cbox(0.5, 3.6, 0.3, 'glow_gold', { x, y: 5, z: z + 3.5, b: 0.05 }), 'glow', 1)); }
	for (const [x, z, h] of [[66, -30, 40], [-70, 2, 36], [10, -66, 34]]) { parts.push(part(place(new THREE.CylinderGeometry(0.9, 1.4, h * 0.3, 5), { x, y: 3 + h * 0.15, z }), 'wood_dark')); for (let k = 0; k < 4; k++) { parts.push(anim(part(place(new THREE.ConeGeometry(h * (0.28 - k * 0.05), h * 0.3, 7), { x, y: 3 + h * (0.35 + k * 0.17), z }), k % 2 ? 'pine_dark' : 'pine'), 'foliage', 'height'), part(place(new THREE.ConeGeometry(h * (0.2 - k * 0.04), h * 0.12, 7), { x, y: 3 + h * (0.42 + k * 0.17), z }), 'snow')); } }
	return merge(parts);
}

// 藏式—蒙古（伊塔库亚）：依山而起的宫堡（三层收分白墙、一排排梯形黑框窗、顶层红宫墙带、金顶），白色佛塔，
// 经幡一道道从宫顶拉到塔尖，毡帐、玛尼石堆
function sampleWind() {
	const parts = [base('dry_grass_dark'), pave(['granite', 'granite_dark', 'sandstone'], 1701, 82, 11)];
	const lv = [[64, 22, 30, -26, 0], [50, 22, 26, -30, 22], [34, 20, 22, -32, 44]];
	for (const [w, h, d, z, y] of lv) {
		parts.push(battered(w, h, d, 0.1, y === 44 ? 'cult_red' : 'bone_warm', { y: 3 + y, z, top: y === 44 ? 'cult_red_dark' : 'ink_light' }));
		const n = Math.floor(w / 7);
		for (let fl = 0; fl < 2; fl++) { for (let k = 0; k < n; k++) {
			const x = -w * 0.42 + (w * 0.84 * k) / Math.max(1, n - 1), yy = 3 + y + 5 + fl * 9;
			parts.push(part(place(new THREE.CylinderGeometry(1.5, 2.2, 5, 4, 1), { x, y: yy + 2.5, z: z + d / 2 - 0.4 - (yy - y - 3) * 0.06, ry: Math.PI / 4, sz: 0.25 }), 'ink'), cbox(2.2, 3, 0.6, 'glow_gold', { x, y: yy + 1, z: z + d / 2 - 0.2 - (yy - y - 3) * 0.06, b: 0.05 }), cbox(3.6, 0.6, 1.2, 'cult_red_dark', { x, y: yy + 5, z: z + d / 2 - (yy - y - 3) * 0.06, b: 0.1 }));
		} }
	}
	parts.push(cbox(30, 1.6, 20, 'gold', { y: 3 + 64, z: -32, b: 0.3 }));
	for (const x of [-9, 9]) { parts.push(curvedRoof(9, 9, 6, 3 + 66, { cols: ['gold', 'brass'], upturn: 2, ridge: 'gold', over: 1.5, finials: 'gold' }).translate(x, 0, -32), part(lathe([[0.01, 0], [1, 0.4], [1.4, 2], [0.4, 4], [0.01, 6]], 8), 'gold').translate(x, 3 + 73, -32)); }
	for (let k = 0; k < 8; k++) { parts.push(anim(cbox(1.6, 10, 0.4, k % 2 ? 'cult_red_dark' : 'ink', { x: -13 + k * 3.7, y: 3 + 47, z: -21.6, b: 0.05 }), 'cloth', 'height')); }
	parts.push(stepped(3, 18, 12, 18, 12, 9, { cols: ['bone_warm', 'marble_shade'], x: 44, z: 24 }).translate(0, 3, 0));
	parts.push(part(lathe([[7, 0], [7.4, 4], [6.6, 10], [3.4, 14], [0.01, 14.4]], 14), 'bone_warm').translate(44, 12, 24), cbox(4, 2.4, 4, 'bone_warm', { x: 44, y: 26, z: 24, b: 0.3 }));
	for (let k = 0; k < 9; k++) { parts.push(part(place(new THREE.CylinderGeometry(1.8 - k * 0.15, 1.9 - k * 0.15, 1.2, 10), { x: 44, y: 29 + k * 1.3, z: 24 }), 'gold')); }
	parts.push(part(place(new THREE.ConeGeometry(2.6, 2, 10, 1, false), { x: 44, y: 41.6, z: 24, rx: Math.PI }), 'gold'), part(place(ico(1.2, 1), { x: 44, y: 43.6, z: 24 }), 'glow_gold'), eye(44, 20.4, 30.6, 1.6, 'glow_gold'));
	parts.push(flagLine([0, 3 + 66, -22], [44, 44, 24], 16), flagLine([-24, 3 + 44, -14], [44, 30, 24], 14), flagLine([24, 3 + 44, -14], [64, 14, 52], 12));
	for (const [x, z, s] of [[-50, 30, 1], [-28, 50, 0.85], [-58, 52, 0.75], [20, 58, 0.9]]) {
		parts.push(AT(merge([part(place(new THREE.CylinderGeometry(9 * s, 9.6 * s, 7 * s, 16), { y: 3.5 * s }), (c, f) => (f % 3 ? 'bone_warm' : 'felt_shade')), conicalRoof(10 * s, 6 * s, 7 * s, { kind: 'tile', cols: ['bone_warm', 'felt_shade'], tip: 'ink', seg: 16, layers: 2, seed: x }), part(place(new THREE.TorusGeometry(9.5 * s, 0.4, 3, 16), { y: 3.6 * s, rx: Math.PI / 2 }), 'cult_red'), cbox(4 * s, 5.6 * s, 1, 'cult_red_dark', { z: 9.4 * s, b: 0.2 })]), x, 3, z));
	}
	for (const [x, z] of [[62, -28], [-70, -6], [8, 40]]) { for (let k = 0; k < 6; k++) { parts.push(part(wobble(place(ico(3.4 - k * 0.4, 0), { x: x + (k % 2) * 0.6, y: 4 + k * 2.4, z, sy: 0.6, ry: k }), 0.3, 0.3, k + x, 0.3), k === 5 ? 'glow_gold' : k % 2 ? 'granite' : 'bone_warm')); } }
	return merge(parts);
}

// 中式宫殿（哈斯塔）：三层汉白玉须弥座台基（栏杆、正面御路阶）上的大殿（红柱、斗拱一圈、明黄琉璃重檐反宇飞檐），
// 一座五层楼阁式塔（层层飞檐、檐角挂铃），一座戏台（单檐、台口挂黄幔、台中一张白面具），四合院民居（灰瓦）
function sampleYellow() {
	const parts = [base('granite_dark'), pave(['granite', 'marble_shade', 'granite_dark'], 1801, 82, 9)];
	for (let k = 0; k < 3; k++) {
		const w = 52 - k * 6, d = 38 - k * 5;
		parts.push(masonry(w, 3.4, d, { y: 3 + k * 3.4, z: -18, cols: ['marble', 'marble_shade'], mortar: 'marble_shade', course: 3.4, block: 7, seed: 1802 + k, top: 'marble' }));
		for (let i = 0; i < Math.floor(w / 3); i++) { parts.push(cbox(0.6, 1.8, 0.6, 'marble', { x: -w / 2 + 1 + i * 3, y: 3 + (k + 1) * 3.4, z: -18 + d / 2 - 0.6, b: 0.1 })); }
	}
	parts.push(part(beam([0, 3, 6], [0, 13, -4], 8, 0.8), 'marble'), part(beam([0, 3.4, 6], [0, 13.4, -4], 4, 0.4), 'marble_shade'));
	const bx = 34, bz = 22, by = 13.2;
	for (let i = 0; i < 7; i++) { for (const s of [-1, 1]) { parts.push(cyl(1.1, 1, 15, 'cult_red', { x: -bx / 2 + 2 + i * (bx - 4) / 6, y: by, z: -18 + s * (bz / 2 - 1) })); } }
	parts.push(cbox(bx - 4, 13, bz - 4, 'cult_red_dark', { y: by, z: -18, b: 0.3 }));
	for (let i = 0; i < 5; i++) { parts.push(windowAt(-12 + i * 6, by + 3, -18 + bz / 2 - 2, 3.6, 7, { frame: 'cult_red', glow: 'glow_gold' })); }
	for (let i = 0; i < 18; i++) { for (const s of [-1, 1]) { parts.push(cbox(1.2, 1.2, 1.6, i % 2 ? 'copper_green' : 'glaze_blue', { x: -bx / 2 + i * bx / 17, y: by + 15, z: -18 + s * (bz / 2 + 0.6), b: 0.2 })); } }
	parts.push(curvedRoof(bx + 2, bz + 2, 7, by + 16.6, { cols: ['yellow_silk', 'yellow_dark'], upturn: 4, ridge: 'yellow_dark', over: 5 }).translate(0, 0, -18));
	parts.push(cbox(bx - 8, 6, bz - 8, 'cult_red', { y: by + 22, z: -18, b: 0.3 }), curvedRoof(bx - 6, bz - 6, 9, by + 28, { cols: ['yellow_silk', 'yellow_dark'], upturn: 4, ridge: 'yellow_dark', over: 4 }).translate(0, 0, -18));
	parts.push(cbox(6, 3, 0.6, 'ink', { y: by + 23.4, z: -18 + (bz - 8) / 2 + 0.4, b: 0.1 }), sigil(0, by + 25, -18 + (bz - 8) / 2 + 0.8, 1.2, 'glow_yellow', 'gold'));
	const tx = -46, tz = 30;
	for (let k = 0; k < 5; k++) {
		const w = 15 - k * 2, y = 3 + k * 13;
		parts.push(cbox(w, 9, w, k % 2 ? 'cult_red_dark' : 'cult_red', { x: tx, y, z: tz, b: 0.3 }), windowAt(tx, y + 2.5, tz + w / 2, 2.6, 4, { frame: 'yellow_dark', glow: 'glow_gold' }));
		parts.push(curvedRoof(w + 1, w + 1, 4, y + 9, { cols: ['yellow_silk', 'yellow_dark'], upturn: 3, ridge: 'yellow_dark', over: 3.4, finials: null }).translate(tx, 0, tz));
		for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { parts.push(anim(part(place(new THREE.ConeGeometry(0.6, 1.4, 5), { x: tx + sx * (w / 2 + 3.6), y: y + 10.4, z: tz + sz * (w / 2 + 3.6) }), 'gold'), 'cloth', 1)); }
	}
	parts.push(part(lathe([[0.01, 0], [1, 0.5], [0.6, 3], [1.2, 4], [0.4, 9], [0.01, 12]], 8), 'gold').translate(tx, 3 + 5 * 13 + 2, tz));
	const sx0 = 46, sz0 = 30;
	parts.push(masonry(26, 7, 18, { x: sx0, y: 3, z: sz0, cols: ['granite', 'granite_dark'], mortar: 'ink', course: 3.5, block: 5, seed: 1803, top: 'wood' }));
	for (const [x, z] of [[-11, -7], [11, -7], [-11, 7], [11, 7]]) { parts.push(cyl(0.9, 0.9, 14, 'cult_red', { x: sx0 + x, y: 10, z: sz0 + z })); }
	parts.push(curvedRoof(26, 18, 7, 24, { cols: ['yellow_silk', 'yellow_dark'], upturn: 5, ridge: 'yellow_dark', over: 4 }).translate(sx0, 0, sz0));
	for (const s of [-1, 1]) { const c = new THREE.BoxGeometry(9, 12, 0.3, 5, 5, 1); const p = c.attributes.position; for (let i = 0; i < p.count; i++) { p.setZ(i, Math.sin(p.getX(i) * 1.4) * 0.6); } parts.push(anim(part(place(c, { x: sx0 + s * 7, y: 18, z: sz0 + 9.4 }), (cc, f) => (f % 6 < 2 ? 'yellow_dark' : 'yellow_silk')), 'cloth', 'height')); }
	parts.push(part(place(new THREE.SphereGeometry(3, 12, 8, 0, Math.PI * 2, 0, Math.PI / 2), { x: sx0, y: 17, z: sz0 - 6, rx: Math.PI / 2, sy: 0.5 }), 'bone_warm'), cbox(1, 0.6, 0.5, 'ink', { x: sx0 - 1.2, y: 17.6, z: sz0 - 4.4 }), cbox(1, 0.6, 0.5, 'ink', { x: sx0 + 1.2, y: 17.6, z: sz0 - 4.4 }));
	for (const [x, z, ry] of [[-4, 58, 0], [16, 58, 0], [-62, -8, Math.PI / 2], [62, -12, Math.PI / 2]]) {
		const h = merge([masonry(16, 10, 10, { cols: ['granite', 'ink_light'], mortar: 'ink', course: 2, block: 3, seed: x + z }), roof(16, 10, 5, 10, { kind: 'tile', cols: ['ink_light', 'granite_dark'], over: 2, gableCol: 'granite', seed: x * 2 + z }).rotateY(Math.PI / 2), plankDoor(0, 5, 3.6, 6, { wood: 'cult_red_dark', archTop: false }), windowAt(-5, 4, 5, 2.6, 2.6, { frame: 'cult_red_dark' }), windowAt(5, 4, 5, 2.6, 2.6, { frame: 'cult_red_dark' })]);
		parts.push(ROT(h, ry, x, z, 3));
	}
	for (const [x, z] of [[24, 4], [-24, 4]]) { parts.push(cbox(3, 6, 3, 'marble', { x, y: 3, z, b: 0.3 }), anim(cbox(3.4, 5, 3.4, 'glow_yellow', { x, y: 9, z, b: 0.4 }), 'glow', 1), curvedRoof(3, 3, 2, 14, { cols: ['ink_light'], upturn: 1, over: 1, finials: null }).translate(x, 0, z)); }
	return merge(parts);
}

export const STYLE_SAMPLES = [
	{ name: 'Prim_StyleSample_1_Yog_Byzantine', build: sampleYog },
	{ name: 'Prim_StyleSample_2_Deep_Venetian', build: sampleDeep },
	{ name: 'Prim_StyleSample_3_Ember_Persian', build: sampleEmber },
	{ name: 'Prim_StyleSample_4_Gaze_Egyptian', build: sampleGaze },
	{ name: 'Prim_StyleSample_5_Scale_Mesoamerican', build: sampleScale },
	{ name: 'Prim_StyleSample_6_Slumber_Gothic', build: sampleSlumber },
	{ name: 'Prim_StyleSample_7_Torpor_Norse', build: sampleTorpor },
	{ name: 'Prim_StyleSample_8_Wind_Tibetan', build: sampleWind },
	{ name: 'Prim_StyleSample_9_Yellow_Chinese', build: sampleYellow },
];
