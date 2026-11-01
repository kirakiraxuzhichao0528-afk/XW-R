// 画风重做 G-0：区域建筑的样板。用户 2026-11-01 定：
//   · 一个建筑就是一格、占格子的大部分；格子里不放小房子凑数；
//   · 升级 = 同一座主体建筑变高、装饰更精细、纹路更细、更华丽（区域里的楼、挂件都做成长在主体上的部件）；
//   · 建筑之间高低错落（内城最高、学士塔细高、圣堂区敦实），人类的东西照常规整、不歪；不做围一圈的栅栏。
// 原点在格子顶面中心，+Z 朝镜头（门朝镜头），米为单位（格子内切 1 米）。
// 外观依据：美术总纲第四节（甲 气候带 · 乙 时代 · 丙 九位神的母题）与区域建筑改良美术需求表。
// 第一版（底座上摆几栋小楼）备份在 docs/.backup/20261101-画风样张建筑第一版（用户要求重做成整座主体建筑）/
import { THREE, C, T, Batch, jitter, rng, v2, halo, plight, piece, FLAMES } from './kit.mjs';

const PH = 0;   // 格子上的石基：用户 2026-11-01 定不要地砖、不要格边一圈路缘石，建筑直接站在地面上（原 0.06）
const GOLD = C.gold;
const shade = (col, k) => new THREE.Color(col).multiplyScalar(k).getHex();
// 在局部坐标里搭、整体摆到 (x, z)、绕 y 转
const local = (B, m) => ({ add: (ud, g, mm) => B.add(ud, g, mm ? m.clone().multiply(mm) : m) });

// ---------- 部件：砌石、瓦顶、窗、柱、雕像、金饰 ----------
// 墙面（用户 2026-11-01：不要满墙重复的砖块，参考图里的墙是整面平涂）：一整块平涂墙面，只在上面零星凸出几块大小不一的石头点缀；
// 原点在左下角，u 是沿墙的水平方向。cols[0] 是墙面色，其余是点缀石的颜色；bl0 / blR 是点缀石的宽度（大石墙传大的），course 只用来定石块的高
function accentStones(B, ox, oy, oz, ux, uz, len, h, cols, seed, course = 0.055, bl0 = 0.08, blR = 0.06, density = 7) {
	const r = rng(seed), nx = -uz, nz = ux, ry = Math.atan2(-uz, ux), n = Math.max(1, Math.round(len * h * density / Math.max(0.6, bl0 / 0.08)));
	for (let k = 0; k < n; k++) {
		const w = Math.min(len * 0.6, bl0 + r() * blR), hh = Math.min(h * 0.8, course * (0.7 + r() * 0.6)), c = w / 2 + r() * Math.max(0, len - w), yy = hh / 2 + r() * Math.max(0, h - hh);
		const col = cols.length > 1 ? cols[1 + ((r() * (cols.length - 1)) | 0)] : shade(cols[0], 0.85);
		B.add(col, jitter(new THREE.BoxGeometry(w, hh, 0.022, 1, 1, 1), 0.006, seed * 7 + k), T(ox + ux * c + nx * 0.008, oy + yy, oz + uz * c + nz * 0.008, 0, ry, 0));
	}
}
function blockFace(B, ox, oy, oz, ux, uz, len, h, cols, seed, course = 0.055, bl0 = 0.08, blR = 0.06) {
	const ry = Math.atan2(-uz, ux), nx = -uz, nz = ux;
	B.add(cols[0], new THREE.BoxGeometry(len, h, 0.02), T(ox + ux * len / 2 - nx * 0.006, oy + h / 2, oz + uz * len / 2 - nz * 0.006, 0, ry, 0));
	accentStones(B, ox, oy, oz, ux, uz, len, h, cols, seed, course, bl0, blR);
}
function masonryBox(B, cx, y0, cz, w, h, d, cols, seed, course, bl0, blR) {
	B.add(cols[0], new THREE.BoxGeometry(w, h, d), T(cx, y0 + h / 2, cz));
	const x0 = cx - w / 2, x1 = cx + w / 2, z0 = cz - d / 2, z1 = cz + d / 2;
	accentStones(B, x0, y0, z1, 1, 0, w, h, cols, seed, course, bl0, blR);
	accentStones(B, x1, y0, z1, 0, -1, d, h, cols, seed + 1, course, bl0, blR);
	accentStones(B, x1, y0, z0, -1, 0, w, h, cols, seed + 2, course, bl0, blR);
	accentStones(B, x0, y0, z0, 0, 1, d, h, cols, seed + 3, course, bl0, blR);
}
function masonryDrum(B, cx, y0, cz, r, h, n, cols, seed, course) {
	B.add(cols[0], new THREE.CylinderGeometry(r, r, h, Math.max(n, 12)), T(cx, y0 + h / 2, cz));
	const rr = rng(seed), m = Math.max(1, Math.round(6.28 * r * h * 7));
	for (let k = 0; k < m; k++) {
		const a = rr() * 6.28, w = 0.06 + rr() * 0.06, hh = Math.min(h * 0.8, (course || 0.055) * (0.7 + rr() * 0.6)), yy = hh / 2 + rr() * Math.max(0, h - hh);
		const col = cols.length > 1 ? cols[1 + ((rr() * (cols.length - 1)) | 0)] : shade(cols[0], 0.85);
		B.add(col, jitter(new THREE.BoxGeometry(w, hh, 0.022), 0.006, seed * 5 + k), T(cx + Math.cos(a) * (r + 0.004), y0 + yy, cz + Math.sin(a) * (r + 0.004), 0, Math.PI / 2 - a, 0));
	}
}
// 两坡瓦顶：每坡 rows 排，下沿一串鳞片（墨线勾出瓦片纹）；屋脊一根压条；drips 给茅草、苔藓顶
function tiledGable(B, cx, cz, ry, w, d, y, rise, col, o = {}) {
	const L = local(B, T(cx, 0, cz, 0, ry, 0)), rows = o.rows ?? 4, over = o.over ?? 0.05, t = o.t ?? 0.022, half = w / 2 + over, len = Math.hypot(half, rise), a = Math.atan2(rise, half), D = d + over * 2, dk = shade(col, 0.84);
	for (const s of [1, -1]) {
		const ex = s * half, dx = -s * Math.cos(a), dy = Math.sin(a), nx = s * Math.sin(a), ny = Math.cos(a);
		for (let i = 0; i < rows; i++) {
			const u0 = i * len / rows, u1 = Math.min(len + t, (i + 1) * len / rows + 0.02), uc = (u0 + u1) / 2, lift = t / 2 + (rows - 1 - i) * t * 0.3, c = i % 2 ? col : dk;
			L.add(c, new THREE.BoxGeometry(u1 - u0, t, D), T(ex + dx * uc + nx * lift, y + dy * uc + ny * lift, 0, 0, 0, -s * a));
			if (o.scallop !== false && i === 0) for (let z = -D / 2 + 0.05; z <= D / 2 - 0.04; z += 0.11) L.add(c, new THREE.SphereGeometry(1, 6, 3), T(ex + dx * u0 + nx * (lift + 0.003), y + dy * u0 + ny * (lift + 0.003), z, 0, 0, -s * a, 0.05, t * 0.55, 0.045));   // 只在檐口一排、稀疏大片（不要满屋顶重复的小鳞片）
		}
		if (o.drips) for (let z = -D / 2 + 0.012; z <= D / 2; z += 0.026) { const hh = 0.02 + Math.abs(Math.sin(z * 91 + s)) * 0.025; L.add(shade(col, 0.72), new THREE.ConeGeometry(0.011, hh, 4), T(ex, y - hh / 2, z, 0, 0.6, Math.PI)); }
	}
	L.add(o.ridge ?? shade(col, 0.7), new THREE.CylinderGeometry(0.018, 0.018, D + 0.02, 6), T(0, y + rise + t * 0.9, 0, Math.PI / 2, 0, 0));
	return L;
}
// 山墙（两坡顶两头的三角墙面）
function gableEnd(B, cx, cz, ry, w, y, rise, col, zOff) {
	const L = local(B, T(cx, 0, cz, 0, ry, 0)), g = new THREE.ExtrudeGeometry(new THREE.Shape([v2(-w / 2, 0), v2(w / 2, 0), v2(0, rise)]), { depth: 0.02, bevelEnabled: false });
	for (const s of [1, -1]) L.add(col, g, T(0, y, s * zOff - (s > 0 ? 0.02 : 0)));
}
// 圆锥顶：三圈叠起来，每圈下沿一串鳞片，顶上金饰
function coneRoof(B, cx, y, cz, r, h, col, n = 12) {
	const dk = shade(col, 0.84);
	for (let i = 0; i < 3; i++) {
		const t0 = i / 3, t1 = (i + 1) / 3 + (i < 2 ? 0.06 : 0), r0 = r * (1 - t0), r1 = r * Math.max(0, 1 - t1);
		B.add(i % 2 ? col : dk, new THREE.CylinderGeometry(r1, r0, h * (t1 - t0), n), T(cx, y + h * (t0 + t1) / 2, cz));
		for (let k = 0; k < n * 2; k++) { const a = k / (n * 2) * 6.28; B.add(i % 2 ? col : dk, new THREE.SphereGeometry(1, 6, 3), T(cx + Math.cos(a) * r0, y + h * t0, cz + Math.sin(a) * r0, 0, -a, 0, 0.022, 0.01, 0.03 * (1 - t0) + 0.012)); }
	}
	finial(B, cx, y + h, cz, 0.6);
}
function finial(B, x, y, z, k = 1) {
	B.add(GOLD, new THREE.SphereGeometry(0.025 * k, 8, 6), T(x, y + 0.02 * k, z));
	B.add(GOLD, new THREE.ConeGeometry(0.012 * k, 0.07 * k, 6), T(x, y + 0.07 * k, z));
}
// 拱窗：外框 + 窗扇（夜里亮，kit.mjs 的 setWindowGlow）+ 窗台
function archWindow(B, x, y, z, ry, w, h, frame = C.wood_dk) {
	const L = local(B, T(x, y, z, 0, ry, 0)), sh = (k) => { const s = new THREE.Shape(); s.moveTo(-w / 2 * k, 0); s.lineTo(-w / 2 * k, h - w / 2); s.absarc(0, h - w / 2, w / 2 * k, Math.PI, 0, true); s.lineTo(w / 2 * k, 0); return s; };
	L.add(frame, new THREE.ExtrudeGeometry(sh(1.3), { depth: 0.012, bevelEnabled: false, curveSegments: 6 }), T(0, -0.01, 0));
	L.add({ col: C.win, emi: true, win: true, snow: false }, new THREE.ExtrudeGeometry(sh(1), { depth: 0.016, bevelEnabled: false, curveSegments: 6 }), T(0, 0, 0));
	L.add(C.ink2, new THREE.BoxGeometry(0.008, h, 0.02), T(0, h / 2, 0.004));
	L.add(frame, new THREE.BoxGeometry(w * 1.5, 0.014, 0.03), T(0, -0.012, 0.01));
}
function column(B, x, y, z, h, r, col = C.marble) {
	B.add(shade(col, 0.9), new THREE.CylinderGeometry(r * 1.4, r * 1.5, 0.03, 10), T(x, y + 0.015, z));
	B.add(col, new THREE.CylinderGeometry(r * 0.88, r, h - 0.07, 10), T(x, y + 0.03 + (h - 0.07) / 2, z));
	B.add(shade(col, 0.9), new THREE.CylinderGeometry(r * 1.35, r * 0.95, 0.02, 10), T(x, y + h - 0.03, z));
	B.add(col, new THREE.BoxGeometry(r * 3, 0.022, r * 3), T(x, y + h - 0.011, z));
}
function statue(B, x, y, z, ry, col = C.marble) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add(C.stone2, new THREE.BoxGeometry(0.11, 0.08, 0.11), T(0, 0.04, 0));
	L.add(shade(col, 0.9), new THREE.BoxGeometry(0.13, 0.015, 0.13), T(0, 0.087, 0));
	L.add(col, new THREE.CylinderGeometry(0.028, 0.05, 0.16, 8), T(0, 0.175, 0));
	L.add(col, new THREE.SphereGeometry(0.024, 8, 6), T(0, 0.275, 0));
	L.add(col, new THREE.CylinderGeometry(0.009, 0.009, 0.12, 5), T(0.03, 0.27, 0.01, 0, 0, -0.4));
	L.add(GOLD, new THREE.TorusGeometry(0.018, 0.004, 4, 10), T(0, 0.302, 0, Math.PI / 2, 0, 0));
}
function obelisk(B, x, y, z, h, col = C.stone3) {
	B.add(C.stone2, new THREE.BoxGeometry(0.1, 0.05, 0.1), T(x, y + 0.025, z));
	B.add(col, new THREE.CylinderGeometry(0.022, 0.04, h, 4), T(x, y + 0.05 + h / 2, z, 0, Math.PI / 4, 0));
	B.add(GOLD, new THREE.ConeGeometry(0.03, 0.06, 4), T(x, y + 0.05 + h + 0.03, z, 0, Math.PI / 4, 0));
}
function stair(B, x, y, z, w, n, step = 0.03, depth = 0.05, col = C.stone3) { for (let i = 0; i < n; i++) B.add(i % 2 ? col : shade(col, 0.92), new THREE.BoxGeometry(w, step, depth), T(x, y + step * (i + 0.5), z - i * depth)); }
function brazier(B, g, x, y, z, k = 1) {
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.008 * k, 0.012 * k, 0.12 * k, 5), T(x, y + 0.06 * k, z));
	B.add(GOLD, new THREE.CylinderGeometry(0.05 * k, 0.03 * k, 0.04 * k, 10), T(x, y + 0.13 * k, z));
	const f = new Batch(); f.add({ col: C.ember, emi: true }, new THREE.ConeGeometry(0.035 * k, 0.09 * k, 6), T(x, y + 0.19 * k, z)); f.add({ col: C.flame_in, emi: true }, new THREE.ConeGeometry(0.018 * k, 0.05 * k, 6), T(x, y + 0.17 * k, z + 0.01 * k));
	const fm = new THREE.Group(); f.into(fm, { cast: false }); g.add(fm); FLAMES.push(fm);
	const h = halo(C.ember, 0.45 * k); h.position.set(x, y + 0.2 * k, z); g.add(h);
	const l = plight(C.ember, 0.5 * k, 2 * k); l.position.set(x, y + 0.3 * k, z); g.add(l);
}
// 墙上挂的幡（顶杆横挑出来），k 放大
function banner(B, x, y, z, civ, k = 1) {
	const L = local(B, T(x, y, z, 0, 0, 0));
	L.add(C.wood_dk, new THREE.CylinderGeometry(0.004 * k, 0.004 * k, 0.1 * k, 4), T(0, 0, 0.003, 0, 0, Math.PI / 2));
	for (const s of [-1, 1]) L.add(GOLD, new THREE.SphereGeometry(0.008 * k, 6, 4), T(s * 0.05 * k, 0, 0.003));
	const cloth = new THREE.Shape([v2(-0.045 * k, 0), v2(0.045 * k, 0), v2(0.045 * k, -0.17 * k), v2(0, -0.14 * k), v2(-0.045 * k, -0.17 * k)]);
	L.add({ col: civ, ds: true, snow: false }, new THREE.ShapeGeometry(cloth), T(0, -0.008 * k, 0.006));
	L.add({ col: GOLD, ds: true, snow: false }, new THREE.PlaneGeometry(0.09 * k, 0.01 * k), T(0, -0.025 * k, 0.007));
}
function mossBlob(B, x, y, z, s, seed) { B.add(C.moss, jitter(new THREE.IcosahedronGeometry(s, 1), s * 0.25, seed), T(x, y, z, 0, 0, 0, 1, 0.35, 1)); }
function candles(B, g, x, y, z, n, r, k = 1) {
	const fl = new Batch();
	for (let i = 0; i < n; i++) {
		const a = r() * 6.28, d = (0.02 + r() * 0.05) * k, h = (0.02 + r() * 0.035) * k, cx = x + Math.cos(a) * d, cz = z + Math.sin(a) * d;
		B.add(C.cream, new THREE.CylinderGeometry(0.007 * k, 0.008 * k, h, 5), T(cx, y + h / 2, cz));
		fl.add({ col: C.ember, emi: true }, new THREE.ConeGeometry(0.005 * k, 0.014 * k, 4), T(cx, y + h + 0.008 * k, cz));
	}
	fl.into(g, { cast: false });
	const hl = halo(C.ember, 0.25 * k, 'candle'); hl.position.set(x, y + 0.05 * k, z); g.add(hl);
}
// 格子石基：外圈一道路缘石，里面铺错缝地砖（砖缝被墨线勾出来），缝里偶尔长苔、冒草
const SQ3 = Math.sqrt(3);
const inHex = (x, z, R) => Math.abs(x) <= R * SQ3 / 2 && Math.abs(z) + Math.abs(x) / SQ3 <= R;
// 建筑脚下的地（用户 2026-11-02 定：不要铺满整格的密砖、不要格边一圈路缘石）：门前、屋脚十几块大小不一的不规则大石板，
// 石缝里是草；越往格边越稀，格边只剩草，相邻两格自然接上（咩咩启示录的铺地、Dorfromantik 的草地过渡）。
// 整片区域底下的踩实土色由地表画（样张 style_cluster.html 的地表画布、UE 的地表材质），格与格之间的小路是 pathStub
function hexBase(B, top, cols = [C.stone, C.stone2, C.stone3], seed = 3) {
	const r = rng(seed * 7 + 1);
	let placed = 0;
	for (let k = 0; k < 400 && placed < 18; k++) {
		const x = (r() - .5) * 1.7, z = (r() - .5) * 1.9;
		if (!inHex(x, z, 0.86)) continue;
		const d = Math.min(1, Math.hypot(x, z * 0.9) / 0.86), front = z > 0.15 ? 1 : 0.45;
		if (r() > (1 - d * d) * front) continue;
		const s = 0.06 + r() * 0.07;
		B.add({ col: cols[(r() * cols.length) | 0], detail: true }, jitter(new THREE.CylinderGeometry(s, s * 1.06, 0.014, 5 + ((r() * 3) | 0)), 0.012, k + seed), T(x, 0.005, z, 0, r() * 3, 0, 1, 1, 0.7 + r() * 0.5));
		placed++;
	}
	void top;
}
// 格与格之间的小路（B）：从格心外 0.42 米铺到格边中点（内切 1 米），沿 +Z；进游戏按挨着的区域转向摆，两格的半截在格边对上
export function pathStub(seed = 5) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	for (let z = 0.42; z < 1.0; z += 0.055) {
		const w = 0.13 + (r() - .5) * 0.03, x0 = (r() - .5) * 0.03;
		B.add({ col: r() < 0.5 ? C.dirt : C.dirt_lt }, new THREE.BoxGeometry(w, 0.006, 0.06), T(x0, 0.003, z, 0, (r() - .5) * 0.2, 0));
		if (r() < 0.7) { const s = 0.025 + r() * 0.03; B.add({ col: [C.stone, C.stone2, C.stone3][(r() * 3) | 0], detail: true }, jitter(new THREE.CylinderGeometry(s, s, 0.012, 6), 0.008, Math.round(z * 100)), T(x0 + (r() - .5) * 0.08, 0.008, z, 0, r() * 3, 0, 1, 1, 0.8)); }
	}
	B.into(g); return g;
}
// 参差的平台基（内城没城墙时）：中间一块实心台，四周一圈大小不一的大石块参差地伸出去，台脚散几块落石、长草，不要整块直边的板子
function raggedPodium(B, cx, y, cz, w, h, d, cols, seed) {
	const r = rng(seed);
	masonryBox(B, cx, y, cz, w - 0.12, h, d - 0.12, cols, seed, 0.06);
	const per = 2 * (w + d), n = Math.round(per / 0.11);
	for (let i = 0; i < n; i++) {
		let t = i / n * per, x, z;
		if (t < w) { x = -w / 2 + t; z = d / 2; } else if ((t -= w) < d) { x = w / 2; z = d / 2 - t; } else if ((t -= d) < w) { x = w / 2 - t; z = -d / 2; } else { t -= w; x = -w / 2; z = -d / 2 + t; }
		const s = 0.07 + r() * 0.06, hh = h * (0.55 + r() * 0.5);
		B.add(cols[(r() * cols.length) | 0], jitter(new THREE.BoxGeometry(s * 1.4, hh, s * 1.2), 0.012, i + seed), T(cx + x * (0.94 + r() * 0.06), y + hh / 2, cz + z * (0.94 + r() * 0.06), 0, r() * 0.6, 0));
		if (r() < 0.25) mossBlob(B, cx + x, y + hh, cz + z, 0.03 + r() * 0.02, i);
	}
	for (let i = 0; i < 10; i++) { const a = r() * 6.28; B.add(cols[(r() * cols.length) | 0], jitter(new THREE.DodecahedronGeometry(0.025 + r() * 0.03, 0), 0.008, i), T(cx + Math.cos(a) * (w / 2 + 0.1), y + 0.015, cz + Math.sin(a) * (d / 2 + 0.1), r(), r(), 0, 1, 0.6, 1)); }
}
const STONE = [C.stone, C.stone2, C.stone3], MARBLE = [C.marble, C.stone3, 0xd4cfc2], ASHLAR = [C.stone3, 0xc6c1b2, C.stone];   // 第一个是墙面色，其余是点缀石

// ---------- 圣堂区 HolySite ----------
// 0 档：划好地基、立了木桩；1 档 祈祷祭坛（远古）：石砌圣所，巨石门、四角立石、石板顶；
// 2 档 大圣堂（古典）：同一座圣所长成围柱神庙——三级台基、柱廊、山花浮雕、红陶鳞瓦、金饰、雕像；巨石门留在里面当内门
// 挂件长在主体上：医馆 = 左侧带白篷的半圆后殿与草药架；宗教格 = 屋脊上的圆顶钟亭
export function holySite({ tier = 1, god = 'none', infirmary = false, doctrine = false, civ = 0x3a6fc8, seed = 7 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), dream = god === 'dream', IB = new Batch(), DB = new Batch(), gd = piece(g, 'doctrine');
	hexBase(B, 0, tier >= 2 ? MARBLE : STONE, seed);
	const y = PH + 0.006;
	if (tier === 0) {
		masonryBox(B, 0, y, -0.05, 1.1, 0.06, 0.8, STONE, seed, 0.06);
		const P = [[-0.55, 0.35], [0.55, 0.35], [0.55, -0.45], [-0.55, -0.45]];
		P.forEach(([px, pz], i) => {
			B.add(C.wood, new THREE.CylinderGeometry(0.015, 0.02, 0.35, 5), T(px, y + 0.175, pz));
			const [qx, qz] = P[(i + 1) % 4], l = Math.hypot(qx - px, qz - pz);
			B.add(C.cream_sh, new THREE.BoxGeometry(l, 0.006, 0.006), T((px + qx) / 2, y + 0.3, (pz + qz) / 2, 0, -Math.atan2(qz - pz, qx - px), 0));
		});
		candles(B, g, 0, y + 0.06, -0.05, 7, r, 1.4);
		B.into(g); return g;
	}
	const cz = -0.1;
	if (tier === 1) {
		masonryDrum(B, 0, y, cz, 0.72, 0.12, 16, STONE, seed, 0.06);
		stair(B, 0, y, 0.68, 0.36, 3, 0.04, 0.06);
		const y1 = y + 0.12, w = 0.72, d = 0.56, h = 0.4, hz = cz - 0.04;
		masonryBox(B, 0, y1, hz, w, h, d, STONE, seed + 5, 0.06);
		tiledGable(B, 0, hz, 0, w + 0.04, d, y1 + h, 0.2, C.stone_dk, { rows: 3, t: 0.035, over: 0.06, scallop: false, ridge: C.stone2 });
		gableEnd(B, 0, hz, 0, w + 0.02, y1 + h, 0.2, C.stone2, d / 2);
		for (let k = 0; k < 5; k++) mossBlob(B, (r() - .5) * 0.6, y1 + h + 0.12, hz + (r() - .5) * 0.4, 0.05 + r() * 0.03, seed + k);
		// 巨石门 + 门楣上的红色符纹
		const fz = hz + d / 2 + 0.05;
		for (const s of [-1, 1]) B.add(C.stone3, jitter(new THREE.BoxGeometry(0.1, 0.42, 0.1), 0.01, s), T(s * 0.12, y1 + 0.21, fz));
		B.add(C.stone2, new THREE.BoxGeometry(0.4, 0.08, 0.13), T(0, y1 + 0.46, fz));
		eyeSigil(B, g, 0, y1 + 0.46, fz + 0.07, 0, 0.6);
		B.add(C.ink2, new THREE.BoxGeometry(0.14, 0.36, 0.02), T(0, y1 + 0.18, fz - 0.035));
		for (const s of [-1, 1]) { tentacleSpiral(B, s * 0.48, y1, hz + 0.36, 0.085, 0.6, 1.4, C.stone_dk, 0.016); skull(B, s * 0.48, y1 + 0.72, hz - 0.36, 0, 0.9); }
		runeRing(B, 0, y1 + 0.003, fz + 0.2, 0.12); redCandles(B, g, 0.12, y1, fz + 0.24, 5, r, 1.2);
		// 四角立石
		for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { const hh = 0.62 + (sx + sz + 2) * 0.03; B.add(sz > 0 ? C.stone3 : C.stone, jitter(new THREE.CylinderGeometry(0.05, 0.08, hh, 4, 3), 0.012, sx * 3 + sz), T(sx * 0.48, y1 + hh / 2 - 0.02, hz + sz * 0.36, 0, 0.78, 0)); mossBlob(B, sx * 0.48, y1 + hh * 0.7, hz + sz * 0.36, 0.045, sx + sz * 5); }
		brazier(B, g, -0.3, y1, fz + 0.12, 1.5); brazier(B, g, 0.3, y1, fz + 0.12, 1.5);
		candles(B, g, 0.2, y1, fz + 0.02, 5, r, 1.3);
		for (const s of [-1, 1]) banner(B, s * 0.26, y1 + h - 0.04, hz + d / 2 + 0.012, civ, 2.2);
		if (dream) dreamTouch(B, g, 0, y1, fz, r, w, d, hz, h);
		if (infirmary) infirmaryWing(IB, -w / 2 - 0.02, y1, hz, 1);
		if (doctrine) doctrineShrine(DB, gd, doctrine, 0, y1 + h + 0.2, hz, 1);
	}
	if (tier >= 2) {   // 哥特式圣堂（血源治愈教会、暗黑地牢修道院）：尖拱大门、双钟塔尖顶、眼纹玫瑰窗、飞扶壁，门柱缠触须
		const czT = cz - 0.04, W = 0.66, D = 0.9, Hn = 0.6;
		[[1.3, 1.24], [1.22, 1.16]].forEach(([w2, d2], i) => masonryBox(B, 0, y + i * 0.045, czT, w2, 0.045, d2, ASHLAR, seed + i, 0.045));
		const y1 = y + 0.09, fz2 = czT + D / 2 + 0.012;
		stair(B, 0, y, czT + 0.68, 0.36, 2, 0.045, 0.05, C.stone3);
		masonryBox(B, 0, y1, czT, W, Hn, D, ASHLAR, seed + 9, 0.06);
		tiledGable(B, 0, czT, 0, W, D, y1 + Hn, 0.46, C.slate, { rows: 3, t: 0.026, over: 0.05, ridge: C.stone_dk });
		gableEnd(B, 0, czT, 0, W, y1 + Hn, 0.46, ASHLAR[0], D / 2 + 0.01);
		const pa = new THREE.Shape(); pa.moveTo(-0.09, 0); pa.lineTo(-0.09, 0.2); pa.quadraticCurveTo(-0.09, 0.32, 0, 0.37); pa.quadraticCurveTo(0.09, 0.32, 0.09, 0.2); pa.lineTo(0.09, 0);
		B.add(C.stone3, new THREE.ExtrudeGeometry(pa, { depth: 0.02, bevelEnabled: false, curveSegments: 6 }), T(0, y1, fz2 - 0.004, 0, 0, 0, 1.3, 1.12, 1));
		B.add(C.ink2, new THREE.ExtrudeGeometry(pa, { depth: 0.02, bevelEnabled: false, curveSegments: 6 }), T(0, y1, fz2));
		for (const s of [-1, 1]) { column(B, s * 0.15, y1, fz2 + 0.035, 0.36, 0.018, C.stone3); tentacleSpiral(B, s * 0.15, y1, fz2 + 0.035, 0.026, 0.36, 1.8, C.stone_dk, 0.012); }
		// 眼纹玫瑰窗
		const ry2 = y1 + Hn + 0.13;
		B.add(GOLD, new THREE.TorusGeometry(0.1, 0.012, 5, 24), T(0, ry2, fz2 + 0.014));
		for (let k = 0; k < 8; k++) { const a = k / 8 * 6.28; B.add(GOLD, new THREE.BoxGeometry(0.006, 0.09, 0.006), T(Math.cos(a) * 0.055, ry2 + Math.sin(a) * 0.055, fz2 + 0.016, 0, 0, a + Math.PI / 2)); }
		B.add({ col: C.win, emi: true, win: true, snow: false }, new THREE.CylinderGeometry(0.095, 0.095, 0.01, 24), T(0, ry2, fz2 + 0.006, Math.PI / 2, 0, 0));
		eyeSigil(B, g, 0, ry2, fz2 + 0.02, 0, 0.85);
		// 两座钟塔：方塔、四角小尖、四棱尖顶、顶上卷曲触须
		for (const s of [-1, 1]) {
			const tx = s * (W / 2 + 0.09), tzz = czT + D / 2 - 0.09;
			masonryBox(B, tx, y1, tzz, 0.2, 0.95, 0.2, ASHLAR, seed + 20 + s, 0.06);
			for (const yy of [0.35, 0.66]) archWindow(B, tx, y1 + yy, tzz + 0.102, 0, 0.04, 0.13, GOLD);
			B.add(C.stone3, new THREE.BoxGeometry(0.24, 0.03, 0.24), T(tx, y1 + 0.965, tzz));
			for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.stone3, new THREE.ConeGeometry(0.02, 0.09, 4), T(tx + dx * 0.1, y1 + 1.025, tzz + dz * 0.1));
			B.add(C.slate, new THREE.ConeGeometry(0.12, 0.5, 4), T(tx, y1 + 1.23, tzz, 0, Math.PI / 4, 0));
			tentacleCurl(B, tx, y1 + 1.47, tzz, 0.7, C.stone_dk, s > 0 ? Math.PI : 0);
		}
		// 飞扶壁：两侧各三道，扶壁顶小尖，中间高拱窗
		for (const s of [-1, 1]) for (let k = 0; k < 3; k++) {
			const z = czT - D / 2 + 0.12 + k * 0.26, px = s * (W / 2 + 0.17);
			masonryBox(B, px, y1, z, 0.07, 0.4, 0.09, ASHLAR, seed + 40 + k, 0.06);
			B.add(C.stone3, new THREE.ConeGeometry(0.04, 0.13, 4), T(px, y1 + 0.465, z, 0, Math.PI / 4, 0));
			B.add(ASHLAR[0], new THREE.BoxGeometry(0.2, 0.035, 0.05), T(s * (W / 2 + 0.08), y1 + 0.47, z, 0, 0, -s * 0.5));
			if (k < 2) archWindow(B, s * (W / 2 + 0.004), y1 + 0.18, z + 0.13, s * Math.PI / 2, 0.05, 0.26, GOLD);
		}
		runeRing(B, 0, y + 0.004, 0.68, 0.22);
		for (const s of [-1, 1]) cultBanner(B, s * 0.62, y, 0.5, 0.62);
		if (dream) dreamTouch(B, g, 0, y1, fz2, r, W, D, czT, Hn + 0.1);
		if (infirmary) infirmaryWing(IB, -0.5, y, 0.52, 1.0);
		if (doctrine) doctrineShrine(DB, gd, doctrine, 0, y1 + Hn + 0.38, czT - 0.15, 1.0);
	}
	B.into(g); IB.into(piece(g, 'infirmary')); DB.into(gd);
	return g;
}
// 沉梦（梦殿）：神的东西可以不对称（A1-05）——檐下挂海藻、门前一滩青水、贝壳与藤壶、门上一道歪着的青铜环
function dreamTouch(B, g, x, y, fz, r, w, d, cz, h) {
	B.add({ col: 0x2f7f86, snow: false }, new THREE.CylinderGeometry(0.3, 0.3, 0.006, 18), T(x, y - 0.1, fz + 0.4));
	for (let k = 0; k < 18; k++) { const sx = -w / 2 + k * w / 17, hh = 0.05 + r() * 0.09; B.add(C.seaweed, new THREE.ConeGeometry(0.012, hh, 4), T(sx, y + h - hh / 2, cz + d / 2 + 0.06, 0, 0, Math.PI + (r() - .5) * 0.3)); }
	for (let k = 0; k < 10; k++) B.add(r() < 0.5 ? C.bone : 0xd8c8b8, new THREE.SphereGeometry(0.014, 6, 4), T(x + (r() - .5) * w * 0.8, y + r() * h * 0.8, cz + d / 2 + 0.02, 0, 0, 0, 1.3, 0.8, 0.6));
	B.add(0x2f6a70, new THREE.TorusGeometry(0.08, 0.012, 5, 14, Math.PI * 1.4), T(x + 0.02, y + 0.42, fz + 0.06, 0, 0, 0.3));
	void g;
}
// 医馆（圣堂区的古典分支）：主体左侧的半圆后殿（石板圆顶、金饰），前面白篷与草药架
function infirmaryWing(B, x, y, z, k = 1) {
	const R0 = 0.2 * k, ax = x - R0 * 0.5;
	masonryDrum(B, ax, y, z, R0, 0.3 * k, 10, ASHLAR, 31, 0.05);
	B.add(C.slate, new THREE.SphereGeometry(R0 + 0.02, 12, 6, 0, 6.28, 0, Math.PI / 2), T(ax, y + 0.3 * k, z, 0, 0, 0, 1, 0.7, 1));
	finial(B, ax, y + 0.3 * k + R0 * 0.7, z, 0.8);
	archWindow(B, ax, y + 0.1 * k, z + R0, 0, 0.06, 0.14, C.wood_dk);
	for (const dz of [0.22, 0.42]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.008, 0.26 * k, 5), T(x - 0.3 * k, y + 0.13 * k, z + dz * k));
	B.add({ col: C.cream, ds: true }, new THREE.PlaneGeometry(0.34 * k, 0.32 * k), T(x - 0.16 * k, y + 0.27 * k, z + 0.32 * k, -Math.PI / 2, 0, 0.35));
	for (let i = 0; i < 4; i++) B.add({ fol: 'shrub' }, new THREE.IcosahedronGeometry(0.022 * k, 0), T(x - 0.22 * k, y + 0.04, z + (0.2 + i * 0.07) * k));
	B.add(C.wood, new THREE.BoxGeometry(0.06 * k, 0.03, 0.3 * k), T(x - 0.22 * k, y + 0.015, z + 0.3 * k));
}
// 宗教格的教义建筑（第 4 批）：kind = true（通用圆亭）/ watch 静默礼拜堂 / stargazing 观星塔 / return 迎神祭坛 / metamorphosis 蜕皮之池（在圣堂右前方地上）
function doctrineShrine(B, g, kind, x, y, z, k) {
	if (kind === true || kind === 'generic') return belfry(B, g, x, y, z, k);
	if (kind === 'watch') {   // 封口小堂：没有窗，门上一只闭着的眼
		masonryBox(B, x, y, z, 0.2 * k, 0.16 * k, 0.16 * k, ASHLAR, 41, 0.05);
		tiledGable(B, x, z, Math.PI / 2, 0.16 * k, 0.22 * k, y + 0.16 * k, 0.1 * k, C.slate, { rows: 2, t: 0.016, over: 0.02, scallop: false });
		B.add(C.stone_dk, new THREE.BoxGeometry(0.06 * k, 0.1 * k, 0.01), T(x, y + 0.05 * k, z + 0.081 * k));
		B.add(C.stone3, new THREE.TorusGeometry(0.025 * k, 0.005 * k, 4, 12, Math.PI), T(x, y + 0.12 * k, z + 0.085 * k, 0, 0, Math.PI));
		for (let i = 0; i < 5; i++) B.add(C.ink, new THREE.BoxGeometry(0.003, 0.012 * k, 0.003), T(x - 0.02 * k + i * 0.01 * k, y + 0.105 * k, z + 0.086 * k));
		finial(B, x, y + 0.26 * k, z, 0.6 * k);
		return;
	}
	if (kind === 'stargazing') {   // 细高塔 + 金浑天仪 + 星盘
		masonryDrum(B, x, y, z, 0.05 * k, 0.32 * k, 8, ASHLAR, 43, 0.05);
		B.add(C.stone3, new THREE.CylinderGeometry(0.07 * k, 0.07 * k, 0.02, 10), T(x, y + 0.33 * k, z));
		for (let i = 0; i < 3; i++) B.add(GOLD, new THREE.TorusGeometry(0.06 * k, 0.004 * k, 4, 20), T(x, y + 0.42 * k, z, i * 1.05, i * 0.6, 0));
		B.add({ col: 0x9ad0ff, emi: true }, new THREE.SphereGeometry(0.015 * k, 8, 6), T(x, y + 0.42 * k, z));
		for (let i = 0; i < 6; i++) { const a = i / 6 * 6.28; B.add({ col: 0xfff0b0, emi: true }, new THREE.OctahedronGeometry(0.008 * k, 0), T(x + Math.cos(a) * 0.09 * k, y + 0.5 * k, z + Math.sin(a) * 0.09 * k)); }
		const h = halo(0x9ad0ff, 0.4 * k, 'lamp'); h.position.set(x, y + 0.42 * k, z); g.add(h);
		return;
	}
	if (kind === 'return') {   // 露天祭坛：门形石框敞开、红烛一圈、门里一道暗紫
		B.add(C.stone2, new THREE.BoxGeometry(0.2 * k, 0.03 * k, 0.16 * k), T(x, y + 0.015 * k, z));
		for (const s of [-1, 1]) B.add(C.stone3, new THREE.BoxGeometry(0.03 * k, 0.2 * k, 0.03 * k), T(x + s * 0.06 * k, y + 0.13 * k, z));
		B.add(C.stone3, new THREE.BoxGeometry(0.17 * k, 0.03 * k, 0.04 * k), T(x, y + 0.245 * k, z));
		B.add({ col: 0x4a2a7a, emi: true }, new THREE.PlaneGeometry(0.09 * k, 0.18 * k), T(x, y + 0.12 * k, z));
		for (let i = 0; i < 8; i++) { const a = i / 8 * 6.28; B.add(C.occult, new THREE.CylinderGeometry(0.005 * k, 0.005 * k, 0.03 * k, 5), T(x + Math.cos(a) * 0.08 * k, y + 0.045 * k, z + Math.sin(a) * 0.065 * k)); B.add({ col: C.ember, emi: true }, new THREE.ConeGeometry(0.004 * k, 0.01 * k, 4), T(x + Math.cos(a) * 0.08 * k, y + 0.066 * k, z + Math.sin(a) * 0.065 * k)); }
		return;
	}
	// metamorphosis：圣堂右前方地上的池子，漂着蜕下的壳
	const px = 0.56, py = PH + 0.006, pz = 0.5;
	B.add(C.stone3, new THREE.CylinderGeometry(0.17, 0.18, 0.04, 14), T(px, py + 0.02, pz));
	B.add({ col: 0x3f8a6a, snow: false }, new THREE.CylinderGeometry(0.145, 0.145, 0.006, 14), T(px, py + 0.041, pz));
	for (let i = 0; i < 5; i++) { const a = i * 1.3; B.add({ col: 0xd8d0a8, ds: true }, new THREE.CylinderGeometry(0.02, 0.028, 0.06, 7, 1, true), T(px + Math.cos(a) * 0.07, py + 0.05, pz + Math.sin(a) * 0.06, 1.3, a, 0)); }
	tentacleSpiral(B, px - 0.12, py + 0.04, pz - 0.08, 0.02, 0.2, 1.8, 0x4f8a3a, 0.01);
}
// 宗教格：屋脊上的圆顶钟亭（国教教义那一栋的示意；教义换了圆顶与灯的颜色跟着换）
function belfry(B, g, x, y, z, k) {
	B.add(C.marble, new THREE.BoxGeometry(0.2 * k, 0.06 * k, 0.2 * k), T(x, y + 0.03 * k, z));
	for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) column(B, x + dx * 0.075 * k, y + 0.06 * k, z + dz * 0.075 * k, 0.18 * k, 0.012 * k);
	B.add(C.marble, new THREE.BoxGeometry(0.22 * k, 0.03 * k, 0.22 * k), T(x, y + 0.255 * k, z));
	B.add(0x3f7f9a, new THREE.SphereGeometry(0.1 * k, 12, 6, 0, 6.28, 0, Math.PI / 2), T(x, y + 0.27 * k, z));
	for (let i = 0; i < 8; i++) { const a = i / 8 * 6.28; B.add(GOLD, new THREE.BoxGeometry(0.004 * k, 0.07 * k, 0.004 * k), T(x + Math.cos(a) * 0.07 * k, y + 0.31 * k, z + Math.sin(a) * 0.07 * k, Math.sin(a) * 0.7, 0, -Math.cos(a) * 0.7)); }
	finial(B, x, y + 0.37 * k, z, k);
	B.add({ col: 0xffd38a, emi: true }, new THREE.SphereGeometry(0.03 * k, 8, 6), T(x, y + 0.15 * k, z));
	const h = halo(0xffc070, 0.5 * k); h.position.set(x, y + 0.15 * k, z); g.add(h);
}

// 内城按地形的变体（第 2 批，美术总纲第四节甲：气候带定材料与屋顶）：主体的形体、高度不变（王座等挂件共用），换墙、屋顶、木构与点缀
// temperate 温带木骨泥墙茅草顶 · desert 泥砖墙、砂色平缓瓦、侧翼圆顶与风塔 · nomad 草原：两翼换毡帐 · tropical 湿热：竹墙、陡叶顶下垂、挂藤、高脚柱 · cold 寒带：原木墙、石板顶压雪、烟囱多、檐下冰凌与骨饰
const CITY_STYLE = {
	temperate: { wall: C.plaster, wallSh: C.plaster_sh, roof: C.thatch, timber: true },
	desert: { wall: 0xd8a872, wallSh: 0xc08e5a, roof: 0xb4583a, timber: false, extra: desertExtra },
	nomad: { wall: C.plaster, wallSh: C.plaster_sh, roof: C.thatch, timber: true, yurtWings: true, extra: nomadExtra },
	tropical: { wall: 0xb89a62, wallSh: 0x9a7e4c, roof: 0x5f7a3a, timber: true, extra: tropicalExtra },
	cold: { wall: 0x6a4a3e, wallSh: 0x5a3e34, roof: C.slate, timber: false, extra: coldExtra },
};
let CS = CITY_STYLE.temperate;
function desertExtra(B, g, o) {
	// 侧翼上的蓝绿圆顶（顶上一只眼）、后面一座风塔（捕风口）
	const x = 0.52, z = o.hz + 0.08, y = o.y1 + 0.05 + 0.24;
	if (o.pop >= 2) { B.add(0x3f8a8a, new THREE.SphereGeometry(0.13, 14, 7, 0, 6.28, 0, Math.PI / 2), T(x, y + 0.2, z)); finial(B, x, y + 0.33, z, 0.7); eyeSigil(B, g, x, y + 0.24, z + 0.13, 0, 0.35); }
	masonryBox(B, -0.2, o.y1, o.hz - 0.34, 0.14, o.top - o.y1 + 0.3, 0.14, [0xd8a872, 0xc08e5a, 0xe0b888], o.seed + 60, 0.06);
	for (const s of [-1, 1]) B.add(C.ink2, new THREE.BoxGeometry(0.03, 0.1, 0.01), T(-0.2 + s * 0.035, o.top + 0.22, o.hz - 0.34 + 0.071));
	B.add(0xe0b888, new THREE.BoxGeometry(0.17, 0.03, 0.17), T(-0.2, o.top + 0.31, o.hz - 0.34));
	for (let k = 0; k < 3; k++) B.add({ col: C.occult, ds: true, snow: false }, new THREE.PlaneGeometry(0.1, 0.08), T(-0.3 + k * 0.3, o.y1 + 0.2, o.hz + o.hd / 2 + 0.03, -0.6, 0, 0));
}
function nomadExtra(B, g, o) {
	// 门前两根风幡杆、马桩
	for (const s of [-1, 1]) { B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, 0.6, 5), T(s * 0.38, o.y1 + 0.3, o.hz + o.hd / 2 + 0.2)); for (let k = 0; k < 3; k++) B.add({ col: [C.occult, C.cream, 0x3f7f9a][k], ds: true, snow: false }, new THREE.PlaneGeometry(0.03, 0.14), T(s * 0.38 + 0.02, o.y1 + 0.5 - k * 0.07, o.hz + o.hd / 2 + 0.2, 0, 0, 0.1 * s)); }
	B.add(C.wood, new THREE.BoxGeometry(0.3, 0.015, 0.015), T(0, o.y1 + 0.12, o.hz + o.hd / 2 + 0.32));
	for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.008, 0.12, 5), T(s * 0.14, o.y1 + 0.06, o.hz + o.hd / 2 + 0.32));
}
function tropicalExtra(B, g, o) {
	// 屋檐挂藤、主体四角高脚柱（站在台基上托檐）、门前两盆红花
	for (let k = 0; k < 14; k++) { const x = -o.hw / 2 + k * o.hw / 13, hh = 0.06 + ((k * 7) % 5) * 0.025; B.add({ fol: 'g_rain' }, new THREE.ConeGeometry(0.01, hh, 4), T(x, o.top - hh / 2 + 0.01, o.hz + o.hd / 2 + 0.05, 0, 0, Math.PI)); }
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.wood_lt, new THREE.CylinderGeometry(0.016, 0.02, o.top - o.y1, 6), T(sx * (o.hw / 2 + 0.03), o.y1 + (o.top - o.y1) / 2, o.hz + sz * (o.hd / 2 + 0.03)));
	for (const s of [-1, 1]) { B.add(C.terracotta, new THREE.CylinderGeometry(0.04, 0.03, 0.05, 8), T(s * 0.22, o.y1 + 0.025, o.hz + o.hd / 2 + 0.16)); for (let k = 0; k < 4; k++) B.add(C.petal_red, new THREE.IcosahedronGeometry(0.018, 0), T(s * 0.22 + (k - 1.5) * 0.015, o.y1 + 0.07, o.hz + o.hd / 2 + 0.16)); }
}
function coldExtra(B, g, o) {
	// 屋脊压一道雪、两根石烟囱、檐下冰凌与挂骨
	B.add({ col: 0xeef0fa, snow: false }, new THREE.BoxGeometry(o.hw + 0.12, 0.03, 0.08), T(0, o.top + 0.32, o.hz));
	for (const x of [-0.24, 0.24]) { masonryBox(B, x, o.top + 0.06, o.hz - 0.1, 0.07, 0.34, 0.07, STONE, o.seed + 70, 0.03); B.add(C.stone_dk, new THREE.BoxGeometry(0.09, 0.02, 0.09), T(x, o.top + 0.41, o.hz - 0.1)); }
	for (let k = 0; k < 12; k++) { const x = -o.hw / 2 + 0.03 + k * (o.hw - 0.06) / 11, hh = 0.03 + ((k * 5) % 4) * 0.012; B.add({ col: C.ice, snow: false }, new THREE.ConeGeometry(0.006, hh, 4), T(x, o.top - 0.02 - hh / 2, o.hz + o.hd / 2 + 0.06, 0, 0, Math.PI)); }
	for (const s of [-1, 1]) skull(B, s * 0.3, o.y1 + 0.3, o.hz + o.hd / 2 + 0.02, 0, 0.7);
}
// 毡帐翼（草原内城的两翼）：圆毡墙、低圆锥顶、文明色顶环、门帘
function yurt(B, x, y, z, w, d, h, seed) {
	const R0 = Math.min(w, d) * 0.55;
	B.add(C.cream, new THREE.CylinderGeometry(R0, R0, h * 0.8, 14), T(x, y + h * 0.4, z));
	B.add(C.cream_sh, new THREE.ConeGeometry(R0 + 0.02, h * 0.55, 14), T(x, y + h * 0.8 + h * 0.27, z));
	B.add(C.occult, new THREE.TorusGeometry(R0 * 0.35, 0.01, 4, 14), T(x, y + h * 1.2, z, Math.PI / 2, 0, 0));
	B.add(C.ink2, new THREE.BoxGeometry(0.07, 0.12, 0.01), T(x, y + 0.06, z + R0));
	for (let k = 0; k < 14; k++) { const a = k / 14 * 6.28; B.add(C.wood_dk, new THREE.BoxGeometry(0.004, h * 0.8, 0.004), T(x + Math.cos(a) * (R0 + 0.002), y + h * 0.4, z + Math.sin(a) * (R0 + 0.002))); }
	void seed;
}
// ---------- 市中心 CityCenter（远古 · 温带：木骨泥墙、茅草顶；美术总纲第四节甲）----------
// 一座王厅按人口长：1 口人只有大厅；2 加右翼；3 大厅加盖出挑的上层与老虎窗、加左翼；4 后面起一座砌石塔楼。
// 楼都长在主体上：王座（只在首都）= 屋脊一排金冠饰、门前双幡；先祖石碑 = 门前立石；粮仓 = 左前方的高脚粮仓；
// 城墙不围一圈（用户定），做成主体的台基：walls 1 城墙 = 独眼巨人式巨石台基 + 迈锡尼狮子门式的三角减压石门；2 古典城墙 = 方石台基、垛口、四角圆塔、双塔门楼
export function cityCenter({ pop = 2, walls = 1, palace = true, granary = true, monument = true, biome = 'temperate', domain = null, granaryKind = 'plain', monumentKind = 'plain', civ = 0x3a6fc8, seed = 11 } = {}) {
	if (walls === true) walls = 1; if (walls === false) walls = 0;
	CS = CITY_STYLE[biome] || CITY_STYLE.temperate;
	// 进 UE 时拆成挂件（piece）：walls 台基与门楼、palace 王座、granary 粮仓、monument 先祖石碑；主体只按人口变。台基高度三档一样，主体才不跟着城墙档变
	const g = new THREE.Group(), r = rng(seed), BB = new Batch(), WB = new Batch(), PB = new Batch(), GB = new Batch(), MB = new Batch(), gw = piece(g, 'walls'), gm = piece(g, 'monument');
	let B = WB;
	hexBase(BB, 0, [C.stone, C.stone2, 0x9a8a78], seed);
	const y = PH + 0.006, baseH = 0.16, bw = 1.42, bd = 1.12, bz = -0.08, gz = bz + bd / 2 + 0.02;
	if (walls === 1) {
		masonryBox(B, 0, y, bz, bw, baseH, bd, [0x8a8292, 0x6e6678, 0x9c94a2], seed, 0.08, 0.16, 0.14);
		for (const s of [-1, 1]) B.add(0x9c94a2, jitter(new THREE.BoxGeometry(0.11, 0.36, 0.15), 0.008, s), T(s * 0.15, y + 0.18, gz));
		B.add(0x8a8292, new THREE.BoxGeometry(0.44, 0.08, 0.17), T(0, y + 0.4, gz));
		const tri = new THREE.ExtrudeGeometry(new THREE.Shape([v2(-0.2, 0), v2(0.2, 0), v2(0, 0.17)]), { depth: 0.04, bevelEnabled: false });
		B.add(0xa8a294, tri, T(0, y + 0.44, gz + 0.04));
		for (const s of [-1, 1]) { B.add(0x7a7468, new THREE.BoxGeometry(0.035, 0.1, 0.02), T(s * 0.05, y + 0.5, gz + 0.085, 0, 0, s * 0.15)); B.add(0x7a7468, new THREE.SphereGeometry(0.018, 6, 4), T(s * 0.062, y + 0.565, gz + 0.085)); }
		B.add(0x7a7468, new THREE.CylinderGeometry(0.012, 0.016, 0.1, 6), T(0, y + 0.5, gz + 0.085));
		B.add(C.ink2, new THREE.BoxGeometry(0.17, 0.32, 0.02), T(0, y + 0.16, gz + 0.06));
		for (const s of [-1, 1]) banner(B, s * 0.15, y + 0.34, gz + 0.08, civ, 1.8);
	} else if (walls === 2) {
		masonryBox(B, 0, y, bz, bw, baseH, bd, STONE, seed, 0.05);
		for (let i = 0; i < 13; i++) { const x = -bw / 2 + 0.05 + i * (bw - 0.1) / 12; if (Math.abs(x) < 0.17) continue; B.add(C.stone3, new THREE.BoxGeometry(0.06, 0.06, 0.05), T(x, y + baseH + 0.03, bz + bd / 2 - 0.025)); }
		for (let i = 0; i < 10; i++) for (const s of [-1, 1]) { const z = bz - bd / 2 + 0.05 + i * (bd - 0.1) / 9; B.add(C.stone3, new THREE.BoxGeometry(0.05, 0.06, 0.06), T(s * (bw / 2 - 0.025), y + baseH + 0.03, z)); }
		for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { const tx = sx * (bw / 2 - 0.02), tz = bz + sz * (bd / 2 - 0.02); masonryDrum(B, tx, y, tz, 0.09, 0.42, 10, ASHLAR, seed + sx * 3 + sz, 0.05); coneRoof(B, tx, y + 0.42, tz, 0.11, 0.16, C.slate, 10); }
		for (const s of [-1, 1]) masonryBox(B, s * 0.15, y, gz, 0.12, 0.42, 0.14, ASHLAR, seed + s, 0.05);
		B.add(C.stone3, new THREE.BoxGeometry(0.42, 0.06, 0.16), T(0, y + 0.45, gz));
		for (let i = 0; i < 5; i++) B.add(C.stone3, new THREE.BoxGeometry(0.05, 0.05, 0.05), T(-0.18 + i * 0.09, y + 0.505, gz + 0.055));
		const arch = new THREE.Shape(); arch.moveTo(-0.085, 0); arch.lineTo(-0.085, 0.22); arch.absarc(0, 0.22, 0.085, Math.PI, 0, true); arch.lineTo(0.085, 0);
		B.add(C.ink2, new THREE.ExtrudeGeometry(arch, { depth: 0.02, bevelEnabled: false, curveSegments: 8 }), T(0, y, gz + 0.06));
		for (const s of [-1, 1]) banner(B, s * 0.15, y + 0.42, gz + 0.075, civ, 1.8);
		finial(B, 0, y + 0.53, gz, 0.9);
	} else if (walls === 3) {   // 万门城墙（犹格，第 3 批）：方石台基正面与两侧一排大小不一的拱门，门里是暗紫的虚空，正门是门中门
		masonryBox(B, 0, y, bz, bw, baseH, bd, ASHLAR, seed, 0.05);
		for (const [ux, uz, len, ox, oz, n] of [[1, 0, bw, -bw / 2, bz + bd / 2, 9], [0, 1, bd, bw / 2, bz - bd / 2, 6], [0, -1, bd, -bw / 2, bz + bd / 2, 6]]) {
			for (let i = 0; i < n; i++) {
				const t = (i + 0.5) / n, x = ox + ux * len * t, z = oz + uz * len * t, w = 0.05 + (i % 3) * 0.015, h = 0.08 + (i % 2) * 0.04;
				if (ux && Math.abs(x) < 0.2) continue;
				const ry = ux ? 0 : (uz > 0 ? Math.PI / 2 : -Math.PI / 2), a = new THREE.Shape(); a.moveTo(-w / 2, 0); a.lineTo(-w / 2, h - w / 2); a.absarc(0, h - w / 2, w / 2, Math.PI, 0, true); a.lineTo(w / 2, 0);
				B.add({ col: 0x4a2a7a, emi: true }, new THREE.ExtrudeGeometry(a, { depth: 0.005, bevelEnabled: false, curveSegments: 6 }), T(x + (ux ? 0 : 0.003 * Math.sign(-uz)), y + 0.02, z + (ux ? 0.003 : 0), 0, ry, 0));
				B.add(GOLD, new THREE.TorusGeometry(w / 2 + 0.006, 0.004, 3, 8, Math.PI), T(x, y + 0.02 + h - w / 2, z + (ux ? 0.006 : 0), 0, ry, 0));
			}
		}
		for (let k = 0; k < 4; k++) { const w = 0.26 - k * 0.05, h = 0.42 - k * 0.07, a = new THREE.Shape(); a.moveTo(-w / 2, 0); a.lineTo(-w / 2, h - w / 2); a.absarc(0, h - w / 2, w / 2, Math.PI, 0, true); a.lineTo(w / 2, 0); a.lineTo(w / 2 - 0.025, 0); a.lineTo(w / 2 - 0.025, h - w / 2); a.absarc(0, h - w / 2, w / 2 - 0.025, 0, Math.PI, false); a.lineTo(-w / 2 + 0.025, 0);
			B.add(k % 2 ? GOLD : C.stone3, new THREE.ExtrudeGeometry(a, { depth: 0.02, bevelEnabled: false, curveSegments: 8 }), T(0, y, gz + 0.04 - k * 0.025)); }
		B.add({ col: 0x4a2a7a, emi: true }, new THREE.PlaneGeometry(0.1, 0.18), T(0, y + 0.09, gz - 0.05));
		for (let k = 0; k < 5; k++) B.add(GOLD, new THREE.SphereGeometry(0.02 + (k % 2) * 0.01, 8, 6), T(-0.12 + k * 0.06, y + 0.48 + (k % 2) * 0.04, gz));
		for (const s of [-1, 1]) banner(B, s * 0.17, y + 0.36, gz + 0.06, civ, 1.8);
	} else raggedPodium(B, 0, y, bz, bw, baseH, bd, STONE, seed);
	if (walls === 1) for (const s of [-1, 1]) skull(B, s * 0.1, y + 0.47, gz + 0.09, 0, 0.8);
	B = BB;
	const y1 = y + baseH, hallH = pop >= 3 ? 0.28 : 0.36, hw = 0.8, hd = 0.54, hz = bz - 0.1;
	masonryBox(B, 0, y1, hz, hw, 0.07, hd, STONE, seed + 3, 0.035);
	B.add(CS.wall, new THREE.BoxGeometry(hw - 0.02, hallH, hd - 0.02), T(0, y1 + 0.07 + hallH / 2, hz));
	if (CS.timber) { halfTimber(B, 0, y1 + 0.07, hz + hd / 2 - 0.01, hw - 0.02, hallH, 0); halfTimber(B, hw / 2 - 0.01, y1 + 0.07, hz, hd - 0.02, hallH, Math.PI / 2); halfTimber(B, -hw / 2 + 0.01, y1 + 0.07, hz, hd - 0.02, hallH, -Math.PI / 2); }
	for (const s of [-1, 1]) archWindow(B, s * 0.24, y1 + 0.07 + hallH * 0.35, hz + hd / 2 + 0.005, 0, 0.06, 0.13);
	let top = y1 + 0.07 + hallH;
	if (pop >= 3) {   // 出挑的上层
		B.add(C.wood_dk, new THREE.BoxGeometry(hw + 0.06, 0.03, hd + 0.06), T(0, top + 0.015, hz));
		B.add(CS.wallSh, new THREE.BoxGeometry(hw + 0.04, 0.24, hd + 0.04), T(0, top + 0.03 + 0.12, hz));
		if (CS.timber) halfTimber(B, 0, top + 0.03, hz + hd / 2 + 0.015, hw + 0.04, 0.24, 0);
		for (const s of [-1, 0, 1]) archWindow(B, s * 0.24, top + 0.08, hz + hd / 2 + 0.025, 0, 0.055, 0.12);
		top += 0.27;
	}
	tiledGable(B, 0, hz, 0, hw + (pop >= 3 ? 0.06 : 0.02), hd + 0.06, top, 0.32, CS.roof, { rows: 4, t: 0.03, over: 0.07, drips: true, ridge: shade(CS.roof, 0.6) });
	gableEnd(B, 0, hz, 0, hw + 0.02, top, 0.32, CS.wallSh, (hd + 0.06) / 2 - 0.01);
	B.add({ col: civ, snow: false }, new THREE.BoxGeometry(hw + 0.2, 0.02, 0.03), T(0, top + 0.36, hz));
	if (palace) {   // 王座：屋脊一排金冠饰，山墙顶一顶金冠
		const B = PB;
		for (let k = -3; k <= 3; k++) finial(B, k * 0.12, top + 0.37, hz, 0.7);
		const cz2 = hz + (hd + 0.06) / 2 + 0.02;
		B.add(GOLD, new THREE.TorusGeometry(0.05, 0.01, 5, 16), T(0, top + 0.24, cz2));
		for (let k = 0; k < 5; k++) { const a = Math.PI * (0.15 + k * 0.175); B.add(GOLD, new THREE.ConeGeometry(0.012, 0.045, 4), T(Math.cos(a) * 0.05, top + 0.24 + Math.sin(a) * 0.05 + 0.02, cz2)); }
	}
	for (let k = 0; k < 4; k++) mossBlob(B, (r() - .5) * 0.6, top + 0.12 + r() * 0.1, hz + (r() - .5) * 0.3, 0.04 + r() * 0.03, seed + k);
	if (pop >= 3) for (const s of [-1, 1]) dormer(B, s * 0.22, top + 0.06, hz + 0.18);
	const pz = hz + hd / 2 + 0.09;
	for (const s of [-1, 1]) column(B, s * 0.12, y1, pz, 0.32, 0.022, C.wood);
	tiledGable(B, 0, pz - 0.02, Math.PI / 2, 0.2, 0.34, y1 + 0.32, 0.1, CS.roof, { rows: 2, t: 0.022, over: 0.03, drips: true });
	B.add(C.ink2, new THREE.BoxGeometry(0.14, 0.24, 0.02), T(0, y1 + 0.12, hz + hd / 2 + 0.002));
	finial(B, 0, y1 + 0.44, pz + 0.12, 0.8);
	if (palace) for (const s of [-1, 1]) banner(PB, s * 0.12, y1 + 0.29, pz + 0.025, civ, 1.6);
	if (pop >= 2) (CS.yurtWings ? yurt : wing)(B, 0.52, y1, hz + 0.08, 0.3, 0.42, 0.24, seed + 20, true);
	if (pop >= 3) (CS.yurtWings ? yurt : wing)(B, -0.52, y1, hz + 0.1, 0.3, 0.38, 0.2, seed + 30, false);
	if (CS.extra) CS.extra(B, g, { y1, top, hz, hd, hw, pop, seed, r });
	if (pop >= 4) keep(B, -0.42, y1, hz - 0.3, civ, seed);
	if (granary && granaryKind !== 'plain') godGranary(GB, gm, granaryKind, -0.55, y1, 0.32);
	else if (granary) {   // 粮仓：四根高脚（蘑菇头垫石防鼠）托着的编条小仓
		const B = GB;
		const gx = -0.55, gz2 = 0.32;
		for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { B.add(C.stone2, new THREE.CylinderGeometry(0.014, 0.02, 0.09, 6), T(gx + dx * 0.08, y1 + 0.045, gz2 + dz * 0.07)); B.add(C.stone3, new THREE.SphereGeometry(0.03, 8, 4, 0, 6.28, 0, Math.PI / 2), T(gx + dx * 0.08, y1 + 0.09, gz2 + dz * 0.07, 0, 0, 0, 1, 0.6, 1)); }
		B.add(C.wood, new THREE.BoxGeometry(0.22, 0.02, 0.2), T(gx, y1 + 0.105, gz2));
		B.add(C.wood_lt, new THREE.BoxGeometry(0.19, 0.14, 0.17), T(gx, y1 + 0.185, gz2));
		for (let k = 0; k < 4; k++) B.add(C.wood_dk, new THREE.BoxGeometry(0.19, 0.008, 0.172), T(gx, y1 + 0.13 + k * 0.035, gz2));
		tiledGable(B, gx, gz2, Math.PI / 2, 0.19, 0.22, y1 + 0.255, 0.1, CS.roof, { rows: 2, t: 0.022, over: 0.03, drips: true });
	}
	brazier(B, g, -0.3, y1, bz + bd / 2 - 0.12, 1.3); brazier(B, g, 0.3, y1, bz + bd / 2 - 0.12, 1.3);
	if (monument && monumentKind === 'stoneeye') stoneEyeHead(MB, gm, 0.56, y1, bz + bd / 2 - 0.15);
	else if (monument) obelisk(MB, 0.56, y1, bz + bd / 2 - 0.15, 0.42);
	// 克系（第 1 批第二版）：山墙头交叉的卷曲触须、山墙眼纹、先祖石碑缠触须嵌红眼、火塘红符阵、邪教红旗、巨石门楣上的骷髅
	const gzF = hz + (hd + 0.06) / 2 + 0.07;
	for (const s of [-1, 1]) tentacleCurl(B, s * 0.03, top + 0.32, gzF, 1.1, C.wood_dk, s > 0 ? 0 : Math.PI);
	eyeSigil(B, g, 0, top + 0.1, hz + (hd + 0.06) / 2 + 0.012, 0, 0.6);
	if (monument && monumentKind === 'plain') { tentacleSpiral(MB, 0.56, y1 + 0.05, bz + bd / 2 - 0.15, 0.04, 0.4, 1.6, C.stone_dk, 0.014); eyeSigil(MB, gm, 0.56, y1 + 0.32, bz + bd / 2 - 0.15 + 0.035, 0, 0.35); }
	runeRing(B, 0, y1 + 0.003, bz + bd / 2 - 0.14, 0.15);
	for (const s of [-1, 1]) cultBanner(B, s * 0.45, y, gz + 0.06, 0.55);
	if (pop >= 4) tentacleCurl(B, -0.42, y1 + 1.05 + 0.04 + 0.32, hz - 0.3, 0.8, C.stone_dk);
	// 领地格（第 2 批）：封建的领主城堡 / 贵族政体的贵族宅邸，长在主体后右角
	if (domain) { const DB = new Batch(), gdm = piece(g, 'domain'); (domain === 'castle' ? lordsCastle : nobleManor)(DB, gdm, 0.44, y1, -0.5, civ, seed); DB.into(gdm); }
	BB.into(g); WB.into(gw); PB.into(piece(g, 'palace')); GB.into(piece(g, 'granary')); MB.into(gm);
	return g;
}
// 内城的神的特色挂件（第 3 批）：达贡浴场（替换粮仓）= 下沉的圆浴池 + 贝壳顶小亭；蛇巢粮仓（替换粮仓）= 鳞纹螺旋陶仓
function godGranary(B, g, kind, x, y, z) {
	if (kind === 'tide') {
		B.add(C.marble, new THREE.CylinderGeometry(0.16, 0.17, 0.04, 16), T(x, y + 0.02, z));
		B.add({ col: 0x2f8f9c, snow: false }, new THREE.CylinderGeometry(0.13, 0.13, 0.006, 16), T(x, y + 0.041, z));
		for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) column(B, x + dx * 0.1, y + 0.04, z + dz * 0.1, 0.16, 0.01);
		B.add(0xe8c8b0, new THREE.SphereGeometry(0.15, 12, 6, 0, 6.28, 0, Math.PI / 2), T(x, y + 0.2, z, 0, 0, 0, 1, 0.5, 1));
		for (let k = 0; k < 10; k++) { const a = k / 10 * 6.28; B.add(0xc8a890, new THREE.BoxGeometry(0.004, 0.004, 0.15), T(x + Math.cos(a) * 0.07, y + 0.24, z + Math.sin(a) * 0.07, 0, -a, 0).multiply(T(0, 0, 0, 0.5, 0, 0))); }
		for (let k = 0; k < 4; k++) B.add(C.bone, new THREE.SphereGeometry(0.012, 6, 4), T(x + (k - 1.5) * 0.05, y + 0.045, z + 0.15));
	} else {
		B.add(0xb4583a, new THREE.CylinderGeometry(0.09, 0.11, 0.24, 12), T(x, y + 0.12, z));
		for (let k = 0; k < 18; k++) { const a = k * 0.9, yy = y + 0.02 + k * 0.012; B.add(k % 2 ? 0x4f8a3a : 0x3a6a2e, new THREE.SphereGeometry(0.02, 6, 4), T(x + Math.cos(a) * 0.105, yy, z + Math.sin(a) * 0.105, 0, 0, 0, 1, 0.5, 1)); }
		B.add(0x4f8a3a, new THREE.ConeGeometry(0.12, 0.14, 12), T(x, y + 0.31, z));
		B.add(0x4f8a3a, new THREE.SphereGeometry(0.028, 8, 6), T(x, y + 0.4, z + 0.02, 0, 0, 0, 1, 0.7, 1.5));
		B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.005, 6, 4), T(x + 0.01, y + 0.41, z + 0.06));
	}
	void g;
}
// 格赫罗斯像（替换先祖石碑）：一颗巨大的石头头像，一只独眼发红光
function stoneEyeHead(B, g, x, y, z) {
	B.add(C.stone2, new THREE.BoxGeometry(0.14, 0.06, 0.12), T(x, y + 0.03, z));
	B.add(C.stone, jitter(new THREE.SphereGeometry(0.1, 12, 10), 0.01, 5), T(x, y + 0.17, z, 0, 0, 0, 0.9, 1.2, 0.9));
	B.add(C.stone_dk, new THREE.BoxGeometry(0.12, 0.02, 0.05), T(x, y + 0.2, z + 0.07));
	B.add(C.eye_white, new THREE.SphereGeometry(0.035, 10, 8), T(x, y + 0.18, z + 0.08, 0, 0, 0, 1.2, 0.8, 0.5));
	B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.016, 8, 6), T(x, y + 0.18, z + 0.095));
	for (let k = 0; k < 4; k++) mossBlob(B, x + (k - 1.5) * 0.04, y + 0.27, z, 0.025, k);
	const h = halo(C.red_glow, 0.35, 'eye'); h.position.set(x, y + 0.18, z + 0.1); g.add(h);
}

// 领主城堡（封建）：砌石方塔、四角圆塔锥顶、垛口里嵌一只眼、文明色长幡、邪教旗
function lordsCastle(B, g, x, y, z, civ, seed) {
	const w = 0.22, h = 0.78;
	masonryBox(B, x, y, z, w, h, w, ASHLAR, seed + 80, 0.05);
	for (const yy of [0.3, 0.55]) archWindow(B, x, y + yy, z + w / 2 + 0.004, 0, 0.04, 0.1, C.stone_dk);
	B.add(C.stone3, new THREE.BoxGeometry(w + 0.05, 0.035, w + 0.05), T(x, y + h + 0.017, z));
	for (let i = 0; i < 3; i++) for (const s of [-1, 1]) { const t = -w / 2 + 0.04 + i * (w - 0.08) / 2; B.add(C.stone3, new THREE.BoxGeometry(0.04, 0.045, 0.04), T(x + t, y + h + 0.057, z + s * (w / 2 + 0.01))); B.add(C.stone3, new THREE.BoxGeometry(0.04, 0.045, 0.04), T(x + s * (w / 2 + 0.01), y + h + 0.057, z + t)); }
	for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) { const tx = x + sx * w / 2, tz = z + sz * w / 2; masonryDrum(B, tx, y, tz, 0.05, h + 0.12, 8, ASHLAR, seed + sx + sz * 3, 0.05); coneRoof(B, tx, y + h + 0.12, tz, 0.065, 0.16, C.slate, 8); }
	eyeSigil(B, g, x, y + h - 0.08, z + w / 2 + 0.01, 0, 0.5);
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.34, 4), T(x, y + h + 0.2, z));
	B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.12, 0.07), T(x + 0.06, y + h + 0.32, z));
	cultBanner(B, x - w / 2 - 0.03, y, z + w / 2 + 0.03, 0.5);
}
// 贵族宅邸（贵族政体）：两层宅邸、红瓦四坡、门廊两柱；旁边一圈矮墙围的花园、触须雕像喷泉
function nobleManor(B, g, x, y, z, civ, seed) {
	const w = 0.3, d = 0.2, h = 0.3;
	masonryBox(B, x, y, z, w, h, d, ASHLAR, seed + 90, 0.05);
	B.add(C.cream_sh, new THREE.BoxGeometry(w + 0.01, 0.015, d + 0.01), T(x, y + h * 0.5, z));
	for (const yy of [0.06, 0.18]) for (const dx of [-0.09, 0, 0.09]) archWindow(B, x + dx, y + yy, z + d / 2 + 0.004, 0, 0.035, 0.07, C.wood_dk);
	tiledGable(B, x, z, 0, w + 0.03, d + 0.03, y + h, 0.14, C.terracotta, { rows: 3, t: 0.022, over: 0.03, ridge: C.wood_dk });
	gableEnd(B, x, z, 0, w + 0.01, y + h, 0.14, C.marble, (d + 0.03) / 2 - 0.005);
	for (const s of [-1, 1]) column(B, x + s * 0.05, y, z + d / 2 + 0.05, 0.16, 0.012);
	B.add(C.marble, new THREE.BoxGeometry(0.14, 0.02, 0.07), T(x, y + 0.17, z + d / 2 + 0.035));
	for (const s of [-1, 1]) banner(B, x + s * 0.12, y + h - 0.03, z + d / 2 + 0.008, civ, 1.4);
	const fx = x - 0.24, fz = z + 0.06;
	B.add(C.marble, new THREE.CylinderGeometry(0.08, 0.085, 0.04, 14), T(fx, y + 0.02, fz));
	B.add({ col: 0x2f8f9c, snow: false }, new THREE.CylinderGeometry(0.07, 0.07, 0.005, 14), T(fx, y + 0.041, fz));
	tentacleSpiral(B, fx, y + 0.04, fz, 0.02, 0.18, 1.6, C.stone_dk, 0.01);
	for (let k = 0; k < 10; k++) { const a = k / 10 * 6.28; B.add(k % 3 ? { fol: 'shrub' } : C.petal_red, new THREE.IcosahedronGeometry(0.02, 0), T(fx + Math.cos(a) * 0.13, y + 0.02, fz + Math.sin(a) * 0.13)); }
	void g;
}

// 木构架：竖柱、腰梁、X 斜撑（墨线勾出来就是木骨泥墙的纹路）
function halfTimber(B, x, y, z, w, h, ry) {
	const L = local(B, T(x, y, z, 0, ry, 0)), n = Math.max(2, Math.round(w / 0.16));
	for (let i = 0; i <= n; i++) L.add(C.wood_dk, new THREE.BoxGeometry(0.018, h, 0.012), T(-w / 2 + i * w / n, h / 2, 0.006));
	for (const yy of [0.008, h * 0.5, h - 0.008]) L.add(C.wood_dk, new THREE.BoxGeometry(w, 0.016, 0.012), T(0, yy, 0.006));
	for (let i = 0; i < n; i += 2) { const cw = w / n, ln = Math.hypot(cw, h * 0.5), a = Math.atan2(h * 0.5, cw); for (const s of [1, -1]) L.add(C.wood_dk, new THREE.BoxGeometry(ln, 0.012, 0.01), T(-w / 2 + (i + 0.5) * cw, h * 0.25, 0.008, 0, 0, s * a)); }
}
function dormer(B, x, y, z) {
	B.add(CS.wall, new THREE.BoxGeometry(0.1, 0.09, 0.1), T(x, y + 0.045, z));
	archWindow(B, x, y + 0.012, z + 0.051, 0, 0.04, 0.07);
	tiledGable(B, x, z, Math.PI / 2, 0.12, 0.12, y + 0.09, 0.05, CS.roof, { rows: 2, t: 0.016, over: 0.015, scallop: false });
}
function wing(B, x, y, z, w, d, h, seed, chimney) {
	masonryBox(B, x, y, z, w, 0.05, d, STONE, seed, 0.025);
	B.add(CS.wall, new THREE.BoxGeometry(w - 0.02, h, d - 0.02), T(x, y + 0.05 + h / 2, z));
	if (CS.timber) halfTimber(B, x, y + 0.05, z + d / 2 - 0.01, w - 0.02, h, 0);
	archWindow(B, x, y + 0.05 + h * 0.3, z + d / 2 - 0.004, 0, 0.055, 0.11);
	tiledGable(B, x, z, Math.PI / 2, d, w, y + 0.05 + h, 0.2, CS.roof, { rows: 3, t: 0.026, over: 0.05, drips: true });
	if (chimney) { masonryBox(B, x + 0.06, y + 0.05 + h, z - 0.08, 0.07, 0.24, 0.07, STONE, seed + 7, 0.03); B.add(C.stone_dk, new THREE.BoxGeometry(0.09, 0.02, 0.09), T(x + 0.06, y + 0.05 + h + 0.25, z - 0.08)); }
	mossBlob(B, x, y + 0.05 + h + 0.12, z, 0.04, seed);
}
// 塔楼：砌石方塔，正面三层拱窗，顶上垛口与锥顶、文明色长幡
function keep(B, x, y, z, civ, seed) {
	const w = 0.3, h = 1.05;
	masonryBox(B, x, y, z, w, h, w, ASHLAR, seed + 40, 0.05);
	for (const yy of [0.32, 0.62, 0.86]) archWindow(B, x, y + yy, z + w / 2 + 0.004, 0, 0.05, 0.11, C.stone_dk);
	B.add(C.stone3, new THREE.BoxGeometry(w + 0.06, 0.04, w + 0.06), T(x, y + h + 0.02, z));
	for (let i = 0; i < 4; i++) for (const s of [-1, 1]) {
		const t = -w / 2 + 0.02 + i * (w - 0.04) / 3;
		B.add(C.stone3, new THREE.BoxGeometry(0.05, 0.05, 0.05), T(x + t, y + h + 0.065, z + s * (w / 2 + 0.01)));
		B.add(C.stone3, new THREE.BoxGeometry(0.05, 0.05, 0.05), T(x + s * (w / 2 + 0.01), y + h + 0.065, z + t));
	}
	coneRoof(B, x, y + h + 0.04, z, 0.15, 0.32, C.slate, 12);
	banner(B, x, y + h - 0.12, z + w / 2 + 0.006, civ, 2.4);
}

// ---------- 克系部件（用户 2026-11-01：建筑上要有克系元素，不能太像历史复原）----------
export const FLOATERS = [];   // 会上下浮动的东西（学院的飞书）
// 眼纹圆牌：黑底、红光环、白眼仁、红瞳，外围八道刻痕；朝 +Z（ry 转）
function eyeSigil(B, g, x, y, z, ry = 0, k = 1, glow = true) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add(C.ink2, new THREE.CylinderGeometry(0.06 * k, 0.06 * k, 0.012, 16), T(0, 0, 0, Math.PI / 2, 0, 0));
	L.add({ col: C.red_glow, emi: true }, new THREE.TorusGeometry(0.056 * k, 0.006 * k, 4, 18), T(0, 0, 0.007));
	L.add({ col: C.eye_white, emi: true }, new THREE.SphereGeometry(1, 12, 8), T(0, 0, 0.006, 0, 0, 0, 0.042 * k, 0.022 * k, 0.008));
	L.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.012 * k, 8, 6), T(0, 0, 0.012));
	L.add(C.ink, new THREE.SphereGeometry(1, 6, 4), T(0, 0, 0.019, 0, 0, 0, 0.004 * k, 0.01 * k, 0.003));
	for (let i = 0; i < 8; i++) { const a = i / 8 * 6.28; L.add({ col: C.red_glow, emi: true }, new THREE.BoxGeometry(0.004 * k, 0.018 * k, 0.004), T(Math.cos(a) * 0.072 * k, Math.sin(a) * 0.072 * k, 0.004, 0, 0, a - Math.PI / 2)); }
	if (glow) { const h = halo(C.red_glow, 0.35 * k, 'eye'); h.position.set(x + Math.sin(ry) * 0.02, y, z + Math.cos(ry) * 0.02); g.add(h); }
}
// 邪教红旗：深红布、奶白的眼、下摆三道泪痕
function cultBanner(B, x, y, z, h, k = 1, ry = 0) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add(C.wood_dk, new THREE.CylinderGeometry(0.006 * k, 0.008 * k, h, 5), T(0, h / 2, 0));
	L.add(C.wood_dk, new THREE.CylinderGeometry(0.004 * k, 0.004 * k, 0.11 * k, 4), T(0, h - 0.01, 0.003, 0, 0, Math.PI / 2));
	L.add(C.bone, new THREE.SphereGeometry(0.01 * k, 6, 4), T(0, h + 0.008, 0));
	const cloth = new THREE.Shape([v2(-0.05 * k, 0), v2(0.05 * k, 0), v2(0.05 * k, -0.2 * k), v2(0, -0.165 * k), v2(-0.05 * k, -0.2 * k)]);
	L.add({ col: C.occult, ds: true, snow: false }, new THREE.ShapeGeometry(cloth), T(0, h - 0.02 * k, 0.005));
	L.add({ col: C.cream, ds: true, snow: false }, new THREE.CircleGeometry(0.028 * k, 14), T(0, h - 0.085 * k, 0.007, 0, 0, 0, 1, 0.55, 1));
	L.add({ col: C.ink, ds: true, snow: false }, new THREE.CircleGeometry(0.011 * k, 10), T(0, h - 0.085 * k, 0.008));
	for (let i = 0; i < 3; i++) L.add({ col: C.cream, ds: true, snow: false }, new THREE.PlaneGeometry(0.004 * k, 0.03 * k), T((i - 1) * 0.022 * k, h - 0.135 * k, 0.007, 0, 0, (i - 1) * 0.3));
}
// 缠在柱子、塔身上的触须（带吸盘），从下往上变细
function tentacleSpiral(B, x, y0, z, r, h, turns = 1.5, col = C.stone_dk, thick = 0.012) {
	const pts = []; for (let i = 0; i <= 24; i++) { const t = i / 24, a = t * turns * 6.28; pts.push(new THREE.Vector3(x + Math.cos(a) * r, y0 + t * h, z + Math.sin(a) * r)); }
	const curve = new THREE.CatmullRomCurve3(pts), geo = new THREE.TubeGeometry(curve, 36, 1, 6), p = geo.attributes.position;
	for (let i = 0; i < p.count; i++) { const t = Math.floor(i / 7) / 36, c = curve.getPoint(Math.min(t, 1)), k = thick * (1 - t * 0.75); p.setXYZ(i, c.x + (p.getX(i) - c.x) * k, c.y + (p.getY(i) - c.y) * k, c.z + (p.getZ(i) - c.z) * k); }
	geo.computeVertexNormals(); B.add(col, geo);
	for (let i = 2; i < 22; i += 3) { const c = curve.getPoint(i / 24); B.add(shade(col, 1.3), new THREE.SphereGeometry(thick * 0.5 * (1 - i / 32), 5, 4), T(c.x, c.y, c.z)); }
}
// 卷起来的触须尖（顶饰、山墙头）
function tentacleCurl(B, x, y, z, k = 1, col = C.stone_dk, ry = 0) {
	const pts = [];
	for (let i = 0; i <= 18; i++) { const t = i / 18; if (t < 0.55) pts.push(new THREE.Vector3(0, t / 0.55 * 0.14 * k, 0)); else { const f = (t - 0.55) / 0.45 * 4.4; pts.push(new THREE.Vector3(0.035 * k - Math.cos(f) * 0.035 * k * (1 - f / 9), 0.14 * k + Math.sin(f) * 0.035 * k * (1 - f / 9), 0)); } }
	const curve = new THREE.CatmullRomCurve3(pts), geo = new THREE.TubeGeometry(curve, 24, 1, 6), p = geo.attributes.position;
	for (let i = 0; i < p.count; i++) { const t = Math.floor(i / 7) / 24, c = curve.getPoint(Math.min(t, 1)), r = 0.018 * k * (1 - t * 0.8); p.setXYZ(i, c.x + (p.getX(i) - c.x) * r, c.y + (p.getY(i) - c.y) * r, c.z + (p.getZ(i) - c.z) * r); }
	geo.computeVertexNormals(); B.add(col, geo, T(x, y, z, 0, ry, 0));
}
function skull(B, x, y, z, ry = 0, k = 1) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add(C.bone, new THREE.SphereGeometry(0.028 * k, 10, 8), T(0, 0.01 * k, 0, 0, 0, 0, 1, 0.95, 1.05));
	L.add(C.bone, new THREE.BoxGeometry(0.03 * k, 0.018 * k, 0.03 * k), T(0, -0.016 * k, 0.006 * k));
	for (const s of [-1, 1]) L.add(C.ink, new THREE.SphereGeometry(0.008 * k, 6, 4), T(s * 0.011 * k, 0.012 * k, 0.024 * k));
}
// 地上的红色符阵：两道红光圈、一圈刻痕、中间五芒连线
function runeRing(B, x, y, z, R) {
	B.add({ col: C.red_glow, emi: true, ds: true }, new THREE.RingGeometry(R - 0.012, R, 40), T(x, y, z, -Math.PI / 2, 0, 0));
	B.add({ col: C.red_glow, emi: true, ds: true }, new THREE.RingGeometry(R * 0.72 - 0.008, R * 0.72, 40), T(x, y, z, -Math.PI / 2, 0, 0));
	for (let k = 0; k < 10; k++) { const a = k / 10 * 6.28; B.add({ col: C.red_glow, emi: true }, new THREE.BoxGeometry(0.006, 0.003, R * 0.2), T(x + Math.cos(a) * R * 0.86, y, z + Math.sin(a) * R * 0.86, 0, -a + (k % 2 ? 0.5 : -0.5), 0)); }
	for (let k = 0; k < 5; k++) { const a0 = k / 5 * 6.28, a1 = (k + 2) / 5 * 6.28, rr = R * 0.7, x0 = Math.cos(a0) * rr, z0 = Math.sin(a0) * rr, x1 = Math.cos(a1) * rr, z1 = Math.sin(a1) * rr; B.add({ col: C.red_glow, emi: true }, new THREE.BoxGeometry(Math.hypot(x1 - x0, z1 - z0), 0.003, 0.006), T(x + (x0 + x1) / 2, y, z + (z0 + z1) / 2, 0, -Math.atan2(z1 - z0, x1 - x0), 0)); }
}
function redCandles(B, g, x, y, z, n, r, k = 1) {
	const fl = new Batch();
	for (let i = 0; i < n; i++) {
		const a = r() * 6.28, d = (0.02 + r() * 0.05) * k, h = (0.02 + r() * 0.04) * k, cx = x + Math.cos(a) * d, cz = z + Math.sin(a) * d;
		B.add(C.occult, new THREE.CylinderGeometry(0.008 * k, 0.009 * k, h, 5), T(cx, y + h / 2, cz));
		fl.add({ col: C.ember, emi: true }, new THREE.ConeGeometry(0.005 * k, 0.015 * k, 4), T(cx, y + h + 0.008 * k, cz));
	}
	fl.into(g, { cast: false });
	const hl = halo(C.ember, 0.28 * k, 'candle'); hl.position.set(x, y + 0.05 * k, z); g.add(hl);
}
function book(B, x, y, z, ry, s, cover) {
	const L = local(B, T(x, y, z, 0, ry, 0));
	L.add(cover, new THREE.BoxGeometry(0.08 * s, 0.022 * s, 0.11 * s), T(0, 0, 0));
	L.add(C.cream, new THREE.BoxGeometry(0.074 * s, 0.018 * s, 0.104 * s), T(0.004 * s, 0, 0));
}

// ---------- 学院 Campus ----------
// 用户 2026-11-01：上一版（圆塔 → 风之塔）「根本不像学院」。改成一看就是读书地方的样子：
// 1 档 藏书室（远古）：石墙书院长厅（山墙朝镜头）、紫黑石板陡顶、拱门、门楣眼纹；左后一座矮圆读书塔；门前讲经台上摊开一本大书，
//   旁边卷轴架、书堆、红蜡烛
// 2 档 图书馆（古典）：长厅长高成两层（上下两排亮着的高拱窗），前山墙一扇眼纹玫瑰窗；读书塔长成细高尖塔（栏台、尖顶、金色浑仪），
//   一道触须状的石阶绕塔盘上去；塔边飘着几本发光的书；讲经台与大书留在门前，旁边一尊捧书的学者像
export function campus({ tier = 1, civ = 0x3a6fc8, seed = 17 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, STONE, seed);
	const y = PH + 0.006, hx = 0.12, hz = -0.16, W = 0.6, D = 0.82, H = tier >= 2 ? 0.62 : 0.34;
	masonryBox(B, hx, y, hz, W, H, D, tier >= 2 ? ASHLAR : STONE, seed, 0.06);
	tiledGable(B, hx, hz, 0, W, D, y + H, 0.38, C.slate, { rows: 3, t: 0.028, over: 0.06, ridge: C.stone_dk });
	gableEnd(B, hx, hz, 0, W, y + H, 0.38, tier >= 2 ? ASHLAR[0] : STONE[0], D / 2 + 0.01);
	const fz = hz + D / 2 + 0.012;
	// 正门（拱门 + 门楣眼纹）
	const arch = new THREE.Shape(); arch.moveTo(-0.07, 0); arch.lineTo(-0.07, 0.15); arch.absarc(0, 0.15, 0.07, Math.PI, 0, true); arch.lineTo(0.07, 0);
	B.add(C.ink2, new THREE.ExtrudeGeometry(arch, { depth: 0.02, bevelEnabled: false, curveSegments: 8 }), T(hx, y, fz - 0.01));
	B.add(C.stone3, new THREE.TorusGeometry(0.078, 0.014, 4, 12, Math.PI), T(hx, y + 0.15, fz + 0.006));
	stair(B, hx, y, fz + 0.06, 0.2, 2, 0.03, 0.05);
	// 侧墙的窗
	for (const row of tier >= 2 ? [0.08, 0.36] : [0.1]) for (let k = 0; k < 3; k++) archWindow(B, hx + W / 2 + 0.004, y + row, hz - 0.24 + k * 0.24, Math.PI / 2, 0.05, 0.16, tier >= 2 ? GOLD : C.wood_dk);
	if (tier >= 2) {
		for (const s of [-1, 1]) archWindow(B, hx + s * 0.17, y + 0.08, fz + 0.002, 0, 0.05, 0.16, GOLD);
		// 玫瑰窗：金框圆窗、中间一只眼
		B.add(GOLD, new THREE.TorusGeometry(0.11, 0.012, 5, 24), T(hx, y + H + 0.1, fz + 0.01));
		for (let k = 0; k < 8; k++) { const a = k / 8 * 6.28; B.add(GOLD, new THREE.BoxGeometry(0.006, 0.1, 0.006), T(hx + Math.cos(a) * 0.055, y + H + 0.1 + Math.sin(a) * 0.055, fz + 0.012, 0, 0, a + Math.PI / 2)); }
		B.add({ col: C.win, emi: true, win: true, snow: false }, new THREE.CylinderGeometry(0.105, 0.105, 0.01, 24), T(hx, y + H + 0.1, fz + 0.004, Math.PI / 2, 0, 0));
		eyeSigil(B, g, hx, y + H + 0.1, fz + 0.016, 0, 0.9);
		for (const s of [-1, 1]) banner(B, hx + s * 0.22, y + H - 0.04, fz + 0.006, civ, 2.2);
	} else eyeSigil(B, g, hx, y + 0.27, fz + 0.004, 0, 0.7);
	for (const s of [-1, 1]) tentacleCurl(B, hx + s * (W / 2 + 0.03), y + H - 0.02, fz, 0.9, C.stone_dk, s > 0 ? Math.PI : 0);
	// 读书塔：远古矮圆塔，古典长成细高尖塔 + 触须石阶
	const tx = -0.42, tz = -0.32;
	if (tier < 2) {
		masonryDrum(B, tx, y, tz, 0.17, 0.5, 12, STONE, seed + 30, 0.06);
		for (const yy of [0.18, 0.34]) archWindow(B, tx, y + yy, tz + 0.172, 0, 0.04, 0.1);
		coneRoof(B, tx, y + 0.5, tz, 0.21, 0.3, C.slate, 12);
	} else {
		masonryDrum(B, tx, y, tz, 0.17, 0.95, 12, ASHLAR, seed + 30, 0.06);
		for (const yy of [0.2, 0.45, 0.7]) archWindow(B, tx, y + yy, tz + 0.172, 0, 0.045, 0.12, GOLD);
		B.add(C.stone3, new THREE.CylinderGeometry(0.23, 0.2, 0.035, 14), T(tx, y + 0.97, tz));
		for (let k = 0; k < 16; k++) { const a = k / 16 * 6.28; B.add(C.wood_dk, new THREE.CylinderGeometry(0.004, 0.004, 0.06, 4), T(tx + Math.cos(a) * 0.215, y + 1.02, tz + Math.sin(a) * 0.215)); }
		masonryDrum(B, tx, y + 0.99, tz, 0.12, 0.38, 12, ASHLAR, seed + 31, 0.06);
		archWindow(B, tx, y + 1.1, tz + 0.122, 0, 0.04, 0.12, GOLD);
		coneRoof(B, tx, y + 1.37, tz, 0.16, 0.42, C.slate, 12);
		const ay = y + 1.92;   // 金色浑仪
		for (const [rx, rz] of [[0, 0], [Math.PI / 2, 0], [0.4, 0.9]]) B.add(GOLD, new THREE.TorusGeometry(0.06, 0.005, 5, 20), T(tx, ay, tz, rx, rz, 0));
		B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.018, 8, 6), T(tx, ay, tz));
		tentacleSpiral(B, tx, y, tz, 0.215, 0.95, 1.6, C.stone_dk, 0.03);
		// 飘着的书：几本发光的书绕着塔慢慢上下浮
		for (let k = 0; k < 5; k++) {
			const a = k / 5 * 6.28 + 0.3, bx = tx + Math.cos(a) * 0.36, bz = tz + Math.sin(a) * 0.3, by = y + 0.7 + k * 0.17, fb = new Batch();
			book(fb, 0, 0, 0, a, 1.2, [C.occult, C.slate, 0x2f6a5a][k % 3]);
			const fg = new THREE.Group(); fb.into(fg, { cast: false }); fg.position.set(bx, by, bz); fg.rotation.set(0.5, 0, 0.3); fg.userData.y0 = by; fg.userData.ph = k * 1.3; g.add(fg); FLOATERS.push(fg);
			const h = halo(0xffd890, 0.3, 'lamp'); h.position.set(bx, by, bz); fg.userData.halo = h; g.add(h);
		}
		statue(B, 0.52, y, 0.42, -0.4, C.bronze);
		book(B, 0.52 - 0.03, y + 0.27, 0.42 + 0.025, -0.4, 0.5, C.occult);
	}
	// 门前讲经台 + 摊开的大书 + 红蜡烛；卷轴架；书堆
	const lx = -0.32, lz = 0.36;
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.018, 0.026, 0.18, 6), T(lx, y + 0.09, lz));
	B.add(C.wood, new THREE.BoxGeometry(0.2, 0.025, 0.15), T(lx, y + 0.19, lz, -0.45, 0, 0));
	for (const s of [-1, 1]) B.add(C.cream, new THREE.BoxGeometry(0.085, 0.012, 0.13), T(lx + s * 0.045, y + 0.207, lz, -0.45, 0, s * -0.12));
	B.add(C.occult, new THREE.BoxGeometry(0.004, 0.016, 0.13), T(lx, y + 0.2, lz, -0.45, 0, 0));
	redCandles(B, g, lx + 0.14, y, lz + 0.04, 4, r, 1.1);
	const sx = 0.55, sz = 0.3;
	for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.BoxGeometry(0.015, 0.22, 0.015), T(sx + s * 0.08, y + 0.11, sz));
	for (let row = 0; row < 3; row++) for (let k = 0; k < 4; k++) B.add([C.cream, C.cream_sh, 0xd8c090][(row + k) % 3], new THREE.CylinderGeometry(0.014, 0.014, 0.08, 6), T(sx - 0.05 + k * 0.034, y + 0.05 + row * 0.06, sz, 0, 0, Math.PI / 2));
	for (let k = 0; k < 4; k++) book(B, 0.32 + (k % 2) * 0.03, y + 0.012 + k * 0.024, 0.52, k * 0.4, 1, [C.occult, C.slate, 0x2f6a5a, C.wood][k]);
	for (let k = 0; k < 3; k++) { const a = r() * 6.28; mossBlob(B, Math.cos(a) * 0.5, y + 0.02, Math.sin(a) * 0.5, 0.04, seed + k); }
	B.into(g);
	return g;
}

// ---------- 改良 · 麦田（凯尔特田）：一行行土垄铺满整个六边形（每行按那一行的格宽截），格边一圈矮土埂；
// 麦子按季节（冬天只剩土垄）；田角一座草垛 ----------
export function farm(B, grassFn, x, y, z, r) {
	const RH = 1.1547 * 0.86, half = zz => Math.min(RH * SQ3 / 2, (RH - Math.abs(zz)) * SQ3);
	for (let zz = -RH + 0.16; zz <= RH - 0.12; zz += 0.2) {
		const hw = half(zz) - 0.06; if (hw < 0.12) continue;
		B.add(C.dirt, new THREE.CapsuleGeometry(0.055, hw * 2, 2, 6).rotateZ(Math.PI / 2), T(x, y + 0.008, z + zz, 0, 0, 0, 1, 0.45, 1));
		for (let t = -hw + 0.05; t <= hw - 0.05; t += 0.075) grassFn(B, x + t, y + 0.02, z + zz + (r() - .5) * 0.02, r, 'wheat', 0.62, 4);
	}
	// 格边一圈土埂：用户 2026-11-02 定不要
	B.add(C.thatch, new THREE.CylinderGeometry(0.09, 0.12, 0.14, 10), T(x + 0.62, y + 0.07, z + 0.42));
	B.add(C.thatch_dk, new THREE.ConeGeometry(0.11, 0.1, 10), T(x + 0.62, y + 0.19, z + 0.42));
}

// ---------- 外神遗骸的示意（异化区中心）：一汪紫水里睁着的眼，周围骨刺 ----------
export function eyePool(B, g, x, y, z, r) {
	B.add({ col: 0x2a1840, snow: false }, new THREE.CylinderGeometry(0.62, 0.62, 0.01, 18), T(x, y + 0.006, z));
	B.add({ col: C.eye_white, emi: true }, new THREE.SphereGeometry(0.3, 16, 8, 0, 6.28, 0, Math.PI / 2), T(x, y - 0.12, z, 0, 0, 0, 1, 0.75, 0.6));
	B.add({ col: C.eye_iris, emi: true }, new THREE.CylinderGeometry(0.13, 0.13, 0.02, 16), T(x, y + 0.11, z + 0.02));
	B.add({ col: 0x120818 }, new THREE.CylinderGeometry(0.05, 0.05, 0.03, 12), T(x, y + 0.12, z + 0.02, 0, 0, 0, 0.5, 1, 1.4));
	for (let k = 0; k < 9; k++) { const a = k / 9 * 6.28; B.add(C.bone, new THREE.ConeGeometry(0.04, 0.3 + r() * 0.15, 5), T(x + Math.cos(a) * 0.7, y + 0.15, z + Math.sin(a) * 0.7, Math.sin(a) * -0.5, 0, Math.cos(a) * 0.5)); }
	const h = halo(C.eye_iris, 1.6, 'eye'); h.position.set(x, y + 0.2, z); g.add(h);
	const l = plight(C.eye_iris, 1.4, 4); l.position.set(x, y + 0.5, z); g.add(l);
}

// 部件开放给 batch1.mjs（画风重做第 1 批）
export { PH, GOLD, SQ3, shade, local, inHex, blockFace, masonryBox, masonryDrum, tiledGable, gableEnd, coneRoof, finial, archWindow, column, statue, obelisk, stair, brazier, banner, mossBlob, candles, hexBase, halfTimber, keep, STONE, MARBLE, ASHLAR,
	eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles, book };
