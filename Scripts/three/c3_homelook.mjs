// C3-9 第一批：各神的地形特色（HomeBuildSites.csv 的 Look 列；世界构造第十四节第二轮「能建在哪、画面」）。
// 做法（清单第九节问题 1 的甲，待用户定）：一位神一套「地形底座」——它顶替那一格的地面，同一条线的楼照常用通用主体、原样摆在底座上（不缩放、不另做一套楼）；
// 神的味道全在底座上（A1-05：神的东西才不对称、带曲线）。相邻几格都是底座时连成一片水上的城。
// 这一批两套：达贡 Stilt（近海、湖的浅水：高脚木台）、克苏鲁 Monolith（挨着本国海岸的深海：冒出海面的歪斜巨石）。
// 原点 = 水面中心（A1-09：水上的东西以水面为 0、下半截沉在水下），+Z 朝镜头，米为单位。
import { THREE, C, T, Batch, jitter, rng, halo, plight } from './style/kit.mjs';
import { shade, eyeSigil, skull, redCandles } from './style/build.mjs';
import { beam, lamp, tentacle, prism, flat } from './c3_parts.mjs';

const SQ3 = Math.sqrt(3);
// 尖顶六边形的角点（和格子同向）：外接半径 R，绕 y 转 rot；第 0 个角朝镜头
const hexPts = (R, rot = 0) => Array.from({ length: 6 }, (_, i) => { const a = Math.PI / 2 + i * Math.PI / 3 + rot; return [Math.cos(a) * R, Math.sin(a) * R]; });
const KELP = 0x2f6a4a, KELP_LT = 0x4f8a5a, BARNACLE = 0xd8d0b8, SHELL = 0xf0c8b0, ABYSS = 0x4a2a4a;

// 把楼摆到底座上：去掉楼自带的地面石板（细节件），抬到底座顶面
export function seat(building, top) {
	const drop = [];
	building.traverse(o => { if (o.isMesh && o.userData.detail) drop.push(o); });
	for (const o of drop) o.parent.remove(o);
	building.position.y = top;
	return building;
}

// ====================================================================
// 达贡 · 浅水高脚台 Stilt
// 取材：贝宁冈维埃水上村（木桩上的屋、独木舟当街）、《霍比特人》长湖镇、血源渔村（藤壶爬满木屋）；母题照美术总纲第四节丙：海蚀拱、贝壳、珊瑚、潮痕。
// 一整块漂白的浮木平台占满一格（朝镜头的那个角削平，留出一座贴水的浮台和一条小船），十几根粗木桩插进水里：
// 水线以下发黑、水线上一道潮痕、结着藤壶、桩脚长珊瑚，台边垂海藻、桩与桩之间打斜撑。台角四根系缆桩挂青绿的鱼灯（夜里亮）。
// 浮台上方一座鲸骨拱门，拱顶贝壳上一只眼；左前晾着渔网，右前一根鱼首木像，脚下红烛。
// ====================================================================
export const STILT_TOP = 0.3;
const DR = 1.08, DA = DR * SQ3 / 2, FZ = 0.78, FX = DA * (1 - (FZ - DR / 2) / (DR / 2));
const DECK = [[-FX, FZ], [-DA, DR / 2], [-DA, -DR / 2], [0, -DR], [DA, -DR / 2], [DA, DR / 2], [FX, FZ]];
const deckHalf = z => (z > FZ ? 0 : Math.abs(z) <= DR / 2 ? DA : DA * (1 - (Math.abs(z) - DR / 2) / (DR / 2)));
const DRIFT = [0xa8947e, 0x9a8672, 0x8c7866], DRIFT_DK = 0x4e3e3a, PILE = 0x5a4038, PILE_WET = 0x24302e, FISHLAMP = 0x6ef0d2;
function pile(B, x, z, top, r, seed, up = 0) {
	B.add(PILE, new THREE.CylinderGeometry(r, r * 1.08, top + up + 0.02, 7), T(x, (top + up) / 2 - 0.01, z));
	B.add(PILE_WET, new THREE.CylinderGeometry(r * 1.1, r * 1.18, 0.56, 7), T(x, -0.225, z));
	const rr = rng(seed);
	for (let k = 0; k < 5; k++) { const a = rr() * 6.2832; B.add(BARNACLE, new THREE.ConeGeometry(0.012, 0.016, 5), T(x + Math.cos(a) * r * 1.16, 0.06 + rr() * 0.035, z + Math.sin(a) * r * 1.16, 0, -a, -Math.PI / 2)); }
}
export function stiltBase({ civ = 0x3a6fc8, seed = 101 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), top = STILT_TOP;
	// 台面：一块七边形木台，面上一道道木板，外圈一道边梁
	prism(B, DRIFT_DK, DECK, top - 0.06, top - 0.012);
	for (let z = -DR + 0.07; z < FZ - 0.03; z += 0.085) {
		const hw = Math.min(deckHalf(z - 0.04), deckHalf(z + 0.04)) - 0.012; if (hw < 0.06) continue;
		B.add(DRIFT[(r() * 3) | 0], new THREE.BoxGeometry(hw * 2, 0.014, 0.078), T(0, top - 0.007, z));
	}
	const edges = DECK.map((a, i) => [a, DECK[(i + 1) % DECK.length]]);
	for (const [a, b] of edges) beam(B, DRIFT_DK, [a[0], top - 0.035, a[1]], [b[0], top - 0.035, b[1]], 0.075, 0.05);
	// 木桩：每个角一根，长边中间再加；朝镜头的几条边打斜撑、垂海藻
	edges.forEach(([a, b], ei) => {
		const len = Math.hypot(b[0] - a[0], b[1] - a[1]), n = Math.max(1, Math.round(len / 0.5)), nx = (b[1] - a[1]) / len, nz = -(b[0] - a[0]) / len, out = (nx * (a[0] + b[0]) + nz * (a[1] + b[1])) > 0 ? 1 : -1;
		const pts = []; for (let k = 0; k <= n; k++) pts.push([a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n]);
		const front = a[1] + b[1] > -0.2;   // 背着镜头的边不用细做
		for (let k = 0; k < n; k++) {
			// 朝镜头的边：桩立在台沿外面、桩头冒出台面一截（从上面也看得出是打在水里的桩）
			const f = front ? 1.035 : 0.97, pr = 0.046 + r() * 0.008;
			pile(B, pts[k][0] * f, pts[k][1] * f, top - 0.05, pr, seed + ei * 7 + k, front ? 0.17 : 0);
			if (front) B.add(DRIFT[0], new THREE.CylinderGeometry(pr * 1.12, pr * 1.12, 0.02, 7), T(pts[k][0] * f, top + 0.135, pts[k][1] * f));
		}
		if (!front) return;
		for (let k = 0; k < n; k++) {
			const p = pts[k], q = pts[k + 1];
			beam(B, DRIFT_DK, [p[0] * 1.035, 0.03, p[1] * 1.035], [q[0] * 1.035, top - 0.08, q[1] * 1.035], 0.026);
			beam(B, DRIFT_DK, [q[0] * 1.035, 0.03, q[1] * 1.035], [p[0] * 1.035, top - 0.08, p[1] * 1.035], 0.026);
			for (let m = 0; m < 3; m++) {
				const t = (m + 0.5 + (r() - 0.5) * 0.5) / 3, hh = 0.07 + r() * 0.09, x = p[0] + (q[0] - p[0]) * t + nx * out * 0.03, z = p[1] + (q[1] - p[1]) * t + nz * out * 0.03;
				B.add({ col: m % 2 ? KELP : KELP_LT, ds: true, snow: false }, new THREE.PlaneGeometry(0.03, hh), T(x, top - 0.07 - hh / 2, z, 0, Math.atan2(nx * out, nz * out), (r() - 0.5) * 0.25));
			}
		}
	});
	for (const [x, z] of [[-0.45, 0.2], [0.45, 0.2], [0, -0.45], [-0.45, -0.4], [0.45, -0.4], [0, 0.35]]) pile(B, x, z, top - 0.05, 0.045, seed + Math.round(x * 10 + z * 7));
	// 桩脚的珊瑚
	for (const [x, z, col] of [[-FX - 0.02, FZ + 0.03, C.coral_pink], [FX + 0.05, FZ - 0.02, C.coral_org], [-DA + 0.02, DR / 2 + 0.04, C.coral_org], [DA - 0.01, DR / 2 + 0.05, C.coral_pink], [-DA - 0.03, 0, C.coral_pink]])
		for (let k = 0; k < 3; k++) B.add(col, jitter(new THREE.ConeGeometry(0.018, 0.07 + k * 0.02, 5), 0.006, seed + k), T(x + (k - 1) * 0.025, 0.02 + k * 0.008, z + (k % 2) * 0.02, (k - 1) * 0.3, 0, (k - 1) * -0.35));
	// 四根系缆桩：缠绳、挂鱼灯
	[[-FX, FZ], [FX, FZ], [-DA, DR / 2], [DA, DR / 2]].forEach(([x, z], i) => {
		const px = x * 1.035, pz = z * 1.035;
		B.add(PILE, new THREE.CylinderGeometry(0.036, 0.042, 0.4, 7), T(px, top + 0.2, pz));
		B.add(DRIFT[0], new THREE.TorusGeometry(0.045, 0.012, 5, 12), T(px, top + 0.26, pz, Math.PI / 2, 0, 0));
		B.add(DRIFT[0], new THREE.TorusGeometry(0.045, 0.012, 5, 12), T(px, top + 0.285, pz, Math.PI / 2, 0, 0));
		B.add(SHELL, new THREE.SphereGeometry(0.04, 8, 5, 0, 6.2832, 0, Math.PI / 2), T(px, top + 0.4, pz));
		beam(B, DRIFT_DK, [px, top + 0.37, pz], [px - Math.sign(x) * 0.11, top + 0.39, pz], 0.014);
		lamp(B, g, px - Math.sign(x) * 0.11, top + 0.33, pz, FISHLAMP, 1.5, i < 2, 'beacon');
	});
	// 削平的那一角：台阶下到贴水的浮台（木桶托着），旁边拴一条小船
	const sx = -0.09;
	for (const [dy, dz] of [[0.05, 0.02], [0.1, 0.05], [0.15, 0.08], [0.2, 0.11]]) B.add(DRIFT[1], new THREE.BoxGeometry(0.22, 0.03, 0.045), T(sx, top - dy, FZ + dz));
	B.add(DRIFT[2], new THREE.BoxGeometry(0.42, 0.03, 0.17), T(sx, 0.055, FZ + 0.1));
	for (let k = 0; k < 5; k++) B.add(DRIFT_DK, new THREE.BoxGeometry(0.006, 0.032, 0.172), T(sx - 0.17 + k * 0.085, 0.056, FZ + 0.1));
	for (const dx of [-0.16, 0, 0.16]) { B.add(C.wood_lt, new THREE.CylinderGeometry(0.042, 0.042, 0.16, 10), T(sx + dx, 0.005, FZ + 0.1, Math.PI / 2, 0, 0)); for (const dz of [-0.05, 0.05]) B.add(0x4a4a50, new THREE.TorusGeometry(0.043, 0.004, 4, 12), T(sx + dx, 0.005, FZ + 0.1 + dz)); }
	const bx = 0.27, bz = FZ + 0.09;
	// 小船：两头尖的船身、浅色的舱底、两道坐板、一支桨
	prism(B, DRIFT_DK, [[-0.14, 0], [-0.085, 0.052], [0.07, 0.056], [0.14, 0], [0.07, -0.056], [-0.085, -0.052]].map(([x, z]) => [bx + x, bz + z]), -0.02, 0.06);
	prism(B, DRIFT[0], [[-0.105, 0], [-0.07, 0.034], [0.055, 0.037], [0.105, 0], [0.055, -0.037], [-0.07, -0.034]].map(([x, z]) => [bx + x, bz + z]), 0.05, 0.063);
	for (const dx of [-0.04, 0.045]) B.add(DRIFT_DK, new THREE.BoxGeometry(0.022, 0.012, 0.095), T(bx + dx, 0.068, bz));
	beam(B, DRIFT[2], [bx - 0.1, 0.075, bz + 0.03], [bx + 0.16, 0.07, bz - 0.06], 0.01);
	beam(B, C.ink2, [bx - 0.12, 0.04, bz], [sx + 0.2, 0.075, FZ + 0.1], 0.005);
	// 鲸骨拱门：两根弯肋骨在台阶上方合拢，拱顶一枚贝壳、贝壳上一只眼
	const az = FZ - 0.05;
	for (const s of [-1, 1]) {
		const pts = []; for (let i = 0; i <= 10; i++) { const t = i / 10; pts.push([sx + s * (0.22 - 0.2 * t * t), top + Math.sin(t * Math.PI / 2) * 0.58, az + Math.sin(t * Math.PI) * 0.03]); }
		const curve = new THREE.CatmullRomCurve3(pts.map(p => new THREE.Vector3(p[0], p[1], p[2]))), geo = new THREE.TubeGeometry(curve, 16, 1, 6), p = geo.attributes.position;
		for (let i = 0; i < p.count; i++) { const t = Math.min(1, Math.floor(i / 7) / 16), c = curve.getPointAt(t), k = 0.03 * (1 - t * 0.55); p.setXYZ(i, c.x + (p.getX(i) - c.x) * k, c.y + (p.getY(i) - c.y) * k, c.z + (p.getZ(i) - c.z) * k); }
		geo.computeVertexNormals(); B.add(C.bone, geo);
		for (let k = 0; k < 3; k++) B.add(BARNACLE, new THREE.SphereGeometry(0.012, 5, 4), T(sx + s * (0.225 - 0.012 * k), top + 0.04 + k * 0.06, az + 0.02));
	}
	const shell = new THREE.Shape(); shell.moveTo(0, -0.06); shell.absarc(0, -0.06, 0.12, Math.PI * 0.18, Math.PI * 0.82, false); shell.lineTo(0, -0.06);
	B.add({ col: SHELL, ds: true }, new THREE.ExtrudeGeometry(shell, { depth: 0.024, bevelEnabled: false, curveSegments: 10 }), T(sx, top + 0.6, az - 0.012));
	for (let k = 0; k < 7; k++) { const a = Math.PI * (0.23 + k * 0.09); B.add(shade(SHELL, 0.8), new THREE.BoxGeometry(0.007, 0.1, 0.007), T(sx + Math.cos(a) * 0.06, top + 0.54 + Math.sin(a) * 0.06, az + 0.014, 0, 0, a - Math.PI / 2)); }
	eyeSigil(B, g, sx, top + 0.6, az + 0.02, 0, 0.6);
	// 左前：晾着的渔网（挂几只玻璃浮子、两条鱼干）
	const d = [0.866, 0.5], nrm = [0.5, -0.866], mx = (-FX - DA) / 2 + nrm[0] * 0.1, mz = (FZ + DR / 2) / 2 + nrm[1] * 0.1;
	for (const s of [-1, 1]) B.add(PILE, new THREE.CylinderGeometry(0.01, 0.012, 0.4, 5), T(mx + d[0] * s * 0.17, top + 0.2, mz + d[1] * s * 0.17));
	beam(B, PILE, [mx - d[0] * 0.19, top + 0.39, mz - d[1] * 0.19], [mx + d[0] * 0.19, top + 0.39, mz + d[1] * 0.19], 0.014);
	for (let k = 0; k < 9; k++) B.add({ col: 0xc8b890, ds: true, snow: false }, new THREE.PlaneGeometry(0.008, 0.28), T(mx + d[0] * (k - 4) * 0.04, top + 0.24, mz + d[1] * (k - 4) * 0.04, 0, -Math.PI / 6, 0));
	for (let k = 0; k < 7; k++) B.add({ col: 0xc8b890, ds: true, snow: false }, new THREE.PlaneGeometry(0.33, 0.008), T(mx, top + 0.11 + k * 0.043, mz, 0, -Math.PI / 6, 0));
	for (const [u, v] of [[-0.1, 0.3], [0.06, 0.2], [0.12, 0.33]]) B.add({ col: FISHLAMP, emi: true }, new THREE.SphereGeometry(0.018, 8, 6), T(mx + d[0] * u + nrm[0] * 0.02, top + v, mz + d[1] * u + nrm[1] * 0.02));
	for (const u of [-0.03, 0.02]) B.add(C.bone, new THREE.SphereGeometry(1, 8, 5), T(mx + d[0] * u + nrm[0] * 0.03, top + 0.3, mz + d[1] * u + nrm[1] * 0.03, 0, -Math.PI / 6, 0, 0.018, 0.05, 0.008));
	// 右前：鱼首木像（深海的父亲），脚下红烛与贝壳
	const ix = (FX + DA) / 2 - 0.5 * 0.11, iz = (FZ + DR / 2) / 2 - 0.866 * 0.11;
	B.add(PILE, jitter(new THREE.CylinderGeometry(0.045, 0.058, 0.36, 7), 0.006, seed + 3), T(ix, top + 0.18, iz));
	B.add(DRIFT[0], new THREE.SphereGeometry(1, 10, 8), T(ix, top + 0.41, iz + 0.012, 0, 0, 0, 0.075, 0.07, 0.095));
	B.add(DRIFT[2], new THREE.ConeGeometry(0.03, 0.08, 5), T(ix, top + 0.49, iz - 0.02, -0.5, 0, 0));
	for (const s of [-1, 1]) { B.add(DRIFT[2], new THREE.ConeGeometry(0.022, 0.07, 4), T(ix + s * 0.085, top + 0.4, iz - 0.01, 0, 0, -s * 1.2)); B.add({ col: C.eye_white, emi: true }, new THREE.SphereGeometry(0.02, 8, 6), T(ix + s * 0.045, top + 0.43, iz + 0.085)); B.add(C.ink, new THREE.SphereGeometry(0.009, 6, 4), T(ix + s * 0.047, top + 0.43, iz + 0.103)); }
	B.add(C.ink2, new THREE.BoxGeometry(0.07, 0.008, 0.01), T(ix, top + 0.385, iz + 0.1));
	redCandles(B, g, ix + 0.02, top, iz + 0.1, 5, r, 0.9);
	for (let k = 0; k < 4; k++) B.add(k % 2 ? SHELL : C.coral_pink, jitter(new THREE.SphereGeometry(0.02, 6, 4), 0.004, seed + 80 + k), T(ix - 0.1 + k * 0.035, top + 0.008, iz + 0.05 + (k % 2) * 0.05, 0, 0, 0, 1, 0.4, 1));
	void civ;
	B.into(g);
	return g;
}

// ====================================================================
// 克苏鲁 · 海中巨石 Monolith
// 取材：洛夫克拉夫特《克苏鲁的呼唤》的拉莱耶——「长满海草的巨石砌体」「顶着巨石碑的城寨」「锐角却像钝角」的错位几何；Ingwersen《Monstrous Geometries》（美术总纲参考来源）。
// 三层墨绿巨石从深海里冒出来：每层由三块风筝形的大石拼成，接缝成 Y 形；下两层各自歪着，只有最上一层是平的、给楼站。
// 顶层的接缝里透出青光；台边垂海藻、水线一圈藤壶。后面两根向外倒的高石碑（碑面一串发光的刻痕）、左前一截断碑——「顶着巨石碑」。
// 左前的石面上一扇上宽下窄的歪门，门缝透青光、门楣一只眼；右前一道贴着石壁往上爬的歪台阶；水里伸出两条触须。
// ====================================================================
export const MONO_TOP = 0.36;
const BAS = [0x2f4a46, 0x3a5a52, 0x243a3c, 0x4a6e62], BAS_TOP = [0x4a6e62, 0x3f6259, 0x55796c], BAS_WET = [0x18282e, 0x203438, 0x142228], GLYPH = 0x4af0c8, GLYPH_UD = { col: GLYPH, emi: true, snow: false };
// 一组发光的刻痕（几段细条，不是任何现实文字）；M 是所在面的变换，面朝 +Z
function glyphMark(B, M, k, variant) {
	const sets = [[[0, 0, 0.07, 0.25], [0.022, 0.03, 0.04, -0.9], [-0.02, -0.028, 0.035, 1.1]], [[0, 0, 0.06, 1.2], [0, 0.036, 0.05, 0], [0.02, -0.03, 0.03, -0.6]], [[0, 0, 0.05, -0.3], [-0.016, 0.03, 0.045, 0.9], [0.022, 0, 0.03, 1.57]]];
	for (const [dx, dy, len, a] of sets[variant % 3]) B.add(GLYPH_UD, new THREE.BoxGeometry(len * k, 0.01 * k, 0.005), M.clone().multiply(T(dx * k, dy * k, 0, 0, 0, a)));
}
export function monolithBase({ civ = 0x3a6fc8, seed = 131 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed), top = MONO_TOP;
	// 一层巨石：三块风筝形大石（c 是接缝交点）；tx / tz 让整层歪一点
	const tier = (R, rot, y0, y1, tx, tz, cols, jit, sd) => {
		const V = hexPts(R, rot), c = [R * 0.08, -R * 0.05], m = new THREE.Matrix4().makeRotationFromEuler(new THREE.Euler(tx, 0, tz));
		for (let k = 0; k < 3; k++) prism(B, cols[k % cols.length], [c, V[(k * 2) % 6], V[(k * 2 + 1) % 6], V[(k * 2 + 2) % 6]], y0, y1 + (jit ? (k - 1) * 0.022 : 0), { jit, seed: sd + k, m });
		return { V, c };
	};
	tier(1.14, 0.3, -0.5, 0.06, 0.03, -0.025, BAS_WET, 0.02, seed);
	tier(1.08, -0.22, -0.05, 0.2, -0.03, 0.035, [BAS[0], BAS[2], BAS[1]], 0.016, seed + 10);
	const { V, c } = tier(0.98, 0.04, 0.1, top, 0, 0, BAS_TOP, 0, seed + 20);
	// 顶层接缝里的青光（Y 形）+ 沿边一圈发光的刻痕
	for (const k of [0, 2, 4]) beam(B, GLYPH_UD, [c[0], top + 0.004, c[1]], [V[k][0] * 0.985, top + 0.004, V[k][1] * 0.985], 0.008, 0.02);
	for (let e = 0; e < 6; e++) {
		const a = V[e], b = V[(e + 1) % 6], len = Math.hypot(b[0] - a[0], b[1] - a[1]), nx = (a[1] + b[1]) / 2, nz0 = (a[0] + b[0]) / 2, nl = Math.hypot(nx, nz0), ox = nz0 / nl, oz = nx / nl;
		if (oz < -0.3) continue;   // 背着镜头的面不刻
		for (let k = 0; k < 3; k++) { const t = 0.22 + k * 0.28, M = T(a[0] + (b[0] - a[0]) * t + ox * 0.004, top - 0.11, a[1] + (b[1] - a[1]) * t + oz * 0.004, 0, Math.atan2(ox, oz), 0); glyphMark(B, M, 1.15, e + k); }
		// 台边垂下的海藻
		for (let k = 0; k < 5; k++) { const t = 0.08 + (k + r() * 0.6) * 0.17, hh = 0.07 + r() * 0.11; B.add({ col: k % 2 ? KELP : KELP_LT, ds: true, snow: false }, new THREE.PlaneGeometry(0.034, hh), T(a[0] + (b[0] - a[0]) * t + ox * 0.012, top - 0.005 - hh / 2, a[1] + (b[1] - a[1]) * t + oz * 0.012, 0, Math.atan2(ox, oz), (r() - 0.5) * 0.2)); }
		void len;
	}
	// 水线一圈藤壶
	for (let k = 0; k < 40; k++) { const a = r() * 6.2832, rr = 1.02 + r() * 0.06; if (Math.sin(a) < -0.5) continue; B.add(BARNACLE, new THREE.ConeGeometry(0.013, 0.018, 5), T(Math.cos(a) * rr * 0.93, 0.03 + r() * 0.06, Math.sin(a) * rr * 0.93, 0, -a, -Math.PI / 2)); }
	// 石碑：四棱、上窄下宽、往外倒；碑面一串发光的刻痕
	const mono = (x, z, h, rb, rt, lx, lz, ry, col, n, cap) => {
		const M = T(x, 0.0, z, lx, ry, lz);
		B.add(col, flat(jitter(new THREE.CylinderGeometry(rt, rb, h, 4).rotateY(Math.PI / 4).translate(0, h / 2, 0), 0.014, seed + Math.round(x * 10))), M);
		if (cap) B.add(shade(col, 1.3), flat(new THREE.ConeGeometry(rt, rt * 1.5, 4).rotateY(Math.PI / 4)), M.clone().multiply(T(0, h + rt * 0.75, 0)));
		for (let k = 0; k < n; k++) { const t = 0.3 + k * (0.6 / n), dd = (rb + (rt - rb) * t) * 0.7071 + 0.006; glyphMark(B, M.clone().multiply(T(0, h * t, dd)), 1.0, k + 1); }
	};
	mono(-0.86, -0.5, 1.95, 0.155, 0.08, -0.1, 0.13, 0.25, BAS[2], 6, true);
	mono(0.82, -0.52, 1.45, 0.14, 0.075, -0.07, -0.11, -0.2, BAS[0], 4, true);
	mono(-0.94, 0.3, 0.7, 0.13, 0.105, 0.08, 0.2, 0.5, BAS[2], 2, false);
	// 左前石面上的歪门：一块凸出来的门墩，门洞上宽下窄，门缝透青光，门楣一只眼
	{
		const ry = -Math.PI / 6, px = -0.425 - 0.5 * 0.025, pz = 0.735 + 0.866 * 0.025, M = T(px, 0, pz, 0, ry, 0);
		B.add(BAS[2], flat(jitter(new THREE.BoxGeometry(0.42, 0.52, 0.16, 1, 1, 1), 0.016, seed + 31)), M.clone().multiply(T(0, 0.2, 0, 0, 0, 0.05)));
		const door = new THREE.Shape([new THREE.Vector2(-0.075, 0), new THREE.Vector2(0.065, 0), new THREE.Vector2(0.115, 0.34), new THREE.Vector2(-0.125, 0.31)]);
		const slit = new THREE.Shape([new THREE.Vector2(-0.05, 0.015), new THREE.Vector2(0.042, 0.015), new THREE.Vector2(0.085, 0.31), new THREE.Vector2(-0.095, 0.285)]);
		B.add(GLYPH_UD, new THREE.ExtrudeGeometry(door, { depth: 0.006, bevelEnabled: false }), M.clone().multiply(T(0, 0.02, 0.084, 0, 0, 0.05)));
		B.add(C.ink, new THREE.ExtrudeGeometry(slit, { depth: 0.008, bevelEnabled: false }), M.clone().multiply(T(0, 0.02, 0.088, 0, 0, 0.05)));
		const hl = halo(GLYPH, 0.6, 'eye'); hl.position.set(px - 0.5 * 0.12, 0.18, pz + 0.866 * 0.12); g.add(hl);
		const l = plight(GLYPH, 0.7, 2.2); l.position.set(px - 0.5 * 0.3, 0.25, pz + 0.866 * 0.3); g.add(l);
		eyeSigil(B, g, px - 0.5 * 0.092, 0.41, pz + 0.866 * 0.092, ry, 0.6);
	}
	// 右前贴着石壁往上爬的歪台阶：每一级都不平、不齐
	{
		const a = V[5], b = V[0], ex = (b[0] - a[0]), ez = (b[1] - a[1]), el = Math.hypot(ex, ez), dx = ex / el, dz = ez / el, ox = 0.5, oz = 0.866, ry = Math.atan2(-dz, dx);
		for (let k = 0; k < 6; k++) {
			const t = 0.1 + k * 0.14, yy = -0.02 + k * 0.066;
			B.add(BAS[k % 2 ? 3 : 1], flat(jitter(new THREE.BoxGeometry(0.16, 0.06, 0.13), 0.01, seed + 40 + k)), T(a[0] + ex * t + ox * 0.055, yy, a[1] + ez * t + oz * 0.055, (k % 2 ? 1 : -1) * 0.09, ry + (k - 2.5) * 0.07, (k % 3 - 1) * 0.1));
		}
	}
	// 水里伸出的触须：正前一条卷上台角，左边一条
	const tent = (x, z, lean, h, ph) => { const pts = []; for (let i = 0; i <= 16; i++) { const t = i / 16, a = t * 3.6 + ph; pts.push([x + lean[0] * t * t * 0.5 - Math.sin(a) * 0.1 * t, -0.12 + t * h, z + lean[1] * t * t * 0.5 + Math.cos(a) * 0.1 * t - 0.1 * t]); } tentacle(B, ABYSS, pts, 0.075, 0.01, 32); };
	tent(0.06, 1.05, [0.1, -0.3], 0.85, 0.4);
	tent(-1.0, -0.1, [0.2, 0.1], 0.7, 2.0);
	// 顶层朝镜头的台角：信徒献的红烛、一只骷髅；苔
	redCandles(B, g, 0.1, top, 0.82, 5, r, 0.9);
	skull(B, 0.2, top + 0.02, 0.78, 0.3, 1.1);
	void civ;
	B.into(g);
	return g;
}

// 预览页与以后的摆放表读：top 底座顶面高（水面以上），water 那一格的水（浅 / 深）
export const LOOKS = [
	{ id: 'Stilt', zh: '浅水高脚台', god: '达贡', where: '近海、湖', base: stiltBase, top: STILT_TOP, water: 'shallow' },
	{ id: 'Monolith', zh: '海中巨石', god: '克苏鲁', where: '挨着本国海岸的深海', base: monolithBase, top: MONO_TOP, water: 'deep' },
];
