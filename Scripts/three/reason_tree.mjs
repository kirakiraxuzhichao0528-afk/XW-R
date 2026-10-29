// 理性之树与天空屏障的生成代码（第一版落地 L9d；设计见地图渲染器卡「理性之树与天空屏障」）。
// 从样张 RawAssets/UIProto/tree.html 第 3 版原样搬来：随机数种子 11，先空转 1120 次（样张先给 40 × 28 格地形各抽一次颜色），
// 之后的抽取顺序与样张一致，长出来和样张一模一样。单位米、Y 朝上（three）；导成 glb 进 UE 后是厘米、Z 朝上。
// 树冠照 ez-tree（github.com/dgreenheck/ez-tree，MIT）的分层生长；天枝照 three.js LightningStrike（MIT）的中点位移，代码自己写。
// 由 build_reason.mjs 调用；UE 那边的材质在 Scripts/import_reason_tree.py，摆放在 Render/XWReasonTree。
import * as THREE from 'three';

export const TRUNK = 560;        // 树冠撑开的高度（米）
export const SKY_RADIUS = 2800;  // 天穹半径（米）
export const SKY_LIMBS = 9;      // 天上的主枝数
export const LEAF_SIZE = 0.47;   // 光叶面片的半边（米；样张点精灵约 0.93 米宽），材质里再乘 0.6 ~ 1.4
export const FALL_SIZE = 0.16;   // 落叶面片的半边（米）

export function buildReason() {
	let seedN = 11;
	const rnd = () => (seedN = (seedN * 16807) % 2147483647) / 2147483647;
	const rr = (a, b) => a + (b - a) * rnd();
	const jitter = (s) => new THREE.Vector3(rnd() - 0.5, rnd() - 0.5, rnd() - 0.5).multiplyScalar(s);
	const UP = new THREE.Vector3(0, 1, 0);
	for (let i = 0; i < 40 * 28; i++) { rnd(); }   // 样张的地形配色

	// ---------- 渐细的管子：每圈一个半径，平行移动的标架；写沿枝长度、绕枝角度、种子 ----------
	class Tubes {
		constructor() { this.p = []; this.n = []; this.a = []; this.o = []; this.s = []; this.i = []; this.v = 0; }
		add(points, radii, radial, along0, seed, per = 2) {
			if (points.length < 2) { return 0; }
			const curve = new THREE.CatmullRomCurve3(points, false, 'centripetal');
			const n = (points.length - 1) * per, P = [], Rr = [];
			for (let k = 0; k <= n; k++) {
				P.push(curve.getPoint(k / n));
				const f = k / per, i0 = Math.min(Math.floor(f), radii.length - 2);
				Rr.push(THREE.MathUtils.lerp(radii[i0], radii[i0 + 1], f - i0));
			}
			const Tg = P.map((p, k) => P[Math.min(k + 1, n)].clone().sub(P[Math.max(k - 1, 0)]).normalize());
			const N = new THREE.Vector3(1, 0, 0); if (Math.abs(Tg[0].x) > 0.9) { N.set(0, 0, 1); }
			const base = this.v, B = new THREE.Vector3(), D = new THREE.Vector3(); let along = along0;
			for (let k = 0; k <= n; k++) {
				if (k > 0) { along += P[k].distanceTo(P[k - 1]); }
				N.addScaledVector(Tg[k], -N.dot(Tg[k])).normalize(); B.crossVectors(Tg[k], N);
				for (let j = 0; j <= radial; j++) {
					const ang = j / radial * Math.PI * 2;
					D.copy(N).multiplyScalar(Math.cos(ang)).addScaledVector(B, Math.sin(ang));
					this.p.push(P[k].x + D.x * Rr[k], P[k].y + D.y * Rr[k], P[k].z + D.z * Rr[k]); this.n.push(D.x, D.y, D.z);
					this.a.push(along); this.o.push(j / radial); this.s.push(seed); this.v++;
				}
			}
			for (let k = 0; k < n; k++) {
				for (let j = 0; j < radial; j++) {
					const a = base + k * (radial + 1) + j, b = a + radial + 1; this.i.push(a, b, a + 1, b, b + 1, a + 1);
				}
			}
			return along - along0;
		}
		build() {
			const g = new THREE.BufferGeometry();
			const uv = [], uv1 = [];
			for (let k = 0; k < this.v; k++) { uv.push(this.a[k], this.o[k]); uv1.push(this.s[k], 0); }
			g.setAttribute('position', new THREE.Float32BufferAttribute(this.p, 3));
			g.setAttribute('normal', new THREE.Float32BufferAttribute(this.n, 3));
			g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));    // 沿枝长度（米）· 绕枝角度 0 ~ 1
			g.setAttribute('uv1', new THREE.Float32BufferAttribute(uv1, 2));  // 种子
			g.setIndex(this.i); return g;
		}
	}

	// ---------- 理性之树 ----------
	const tree = new Tubes(), leaves = [];
	for (let s = 0; s < 7; s++) {   // 树干：七股拧在一起往上长
		const pts = [], rad = [], base = s / 7 * Math.PI * 2;
		for (let y = -4; y <= TRUNK; y += 28) {
			const f = Math.max(0, y) / TRUNK;
			const r0 = 30 * Math.pow(1 - f, 4) + 8 + 10 * THREE.MathUtils.smoothstep(f, 0.72, 1);
			const ang = base + y * 0.0065 + Math.sin(y * 0.02 + s) * 0.05;
			pts.push(new THREE.Vector3(Math.cos(ang) * r0, y, Math.sin(ang) * r0));
			rad.push(7.5 - 2.5 * f + 3 * Math.pow(1 - f, 6));
		}
		tree.add(pts, rad, 10, 0, rnd(), 3);
	}
	const LV = [   // 层：子枝数、夹角、长度、半径比、扭曲、弯曲、收细、生长力、子枝起点、分段、圆周段数
		null,
		{ kids: 5, angle: 42, len: 270, ratio: 1, gnarl: 0.1, bend: 0.17, taper: 0.55, force: 0.012, start: 0.28, sec: 14, seg: 8 },
		{ kids: 4, angle: 46, len: 125, ratio: 0.55, gnarl: 0.15, bend: 0.22, taper: 0.6, force: 0.018, start: 0.25, sec: 10, seg: 6 },
		{ kids: 3, angle: 50, len: 58, ratio: 0.55, gnarl: 0.2, bend: 0.22, taper: 0.7, force: 0.025, start: 0.3, sec: 7, seg: 4 },
		{ kids: 0, angle: 55, len: 26, ratio: 0.6, gnarl: 0.26, bend: 0.26, taper: 0.9, force: 0.03, start: 0.35, sec: 5, seg: 3 },
	];
	// 弯曲（在 ez-tree 的扭曲之外加的）：每根枝一个固定的弯曲方向，沿枝按余弦来回，弯成 S 形
	const perp = (d) => { const p = Math.abs(d.y) < 0.9 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0); return p.cross(d).normalize(); };
	function grow(origin, dir, len, radius, level, along0) {
		const L = LV[level], pts = [], rad = [], dirs = [], o = origin.clone(), d = dir.clone(), sl = len / L.sec, seed = rnd();
		const bendAx = perp(d).applyAxisAngle(d, rr(0, Math.PI * 2)), bendPh = rr(0, Math.PI * 2), bendW = rr(0.35, 0.7);
		for (let i = 0; i <= L.sec; i++) {
			const r = Math.max(0.25, radius * (1 - L.taper * i / L.sec));
			pts.push(o.clone()); rad.push(r); dirs.push(d.clone());
			o.addScaledVector(d, sl);
			const g = Math.max(1, 1 / Math.sqrt(r)) * L.gnarl;
			d.applyAxisAngle(perp(d), rr(-g, g)).applyAxisAngle(d.clone(), rr(-g, g)).normalize();
			const ax = bendAx.clone().addScaledVector(d, -bendAx.dot(d)).normalize();
			d.applyAxisAngle(ax, L.bend * Math.cos(i * bendW + bendPh)).normalize();
			d.lerp(UP, Math.min(1, L.force / r)).normalize();
		}
		const len2 = tree.add(pts, rad, L.seg, along0, seed);
		if (level === LV.length - 1) {
			for (let i = 1; i <= L.sec; i++) { for (let k = 0; k < 3; k++) { leaves.push(pts[i].clone().add(jitter(16))); } }
			return;
		}
		const N = LV[level + 1], off = rnd();
		for (let c = 0; c < L.kids; c++) {
			const t = rr(N.start, 1), f = t * L.sec, i0 = Math.min(Math.floor(f), L.sec - 1), a = f - i0;
			const p = pts[i0].clone().lerp(pts[i0 + 1], a), pd = dirs[i0].clone().lerp(dirs[i0 + 1], a).normalize();
			const pr = THREE.MathUtils.lerp(rad[i0], rad[i0 + 1], a);
			const cd = pd.clone().applyAxisAngle(perp(pd), THREE.MathUtils.degToRad(N.angle + rr(-8, 8))).applyAxisAngle(pd, Math.PI * 2 * (off + c / L.kids));
			grow(p, cd, N.len * rr(0.8, 1.15), pr * N.ratio, level + 1, along0 + len2 * t);
		}
	}
	for (let i = 0; i < 11; i++) {
		const a = i / 11 * Math.PI * 2 + rr(0, 0.3), e = THREE.MathUtils.degToRad(rr(28, 66));
		const start = new THREE.Vector3(Math.cos(a) * 12, TRUNK - rr(0, 70), Math.sin(a) * 12);
		grow(start, new THREE.Vector3(Math.cos(a) * Math.cos(e), Math.sin(e), Math.sin(a) * Math.cos(e)), 270 * rr(0.85, 1.2), 6.2, 1, TRUNK);
	}
	for (let i = 0; i < 3; i++) {   // 伸进天空、在高处淡掉的那几枝，接上天上的屏障
		const a = i * 2.1 + 0.4, pts = [], rad = [], p = new THREE.Vector3(Math.cos(a) * 8, TRUNK - 10, Math.sin(a) * 8), d = new THREE.Vector3(Math.cos(a) * 0.35, 1, Math.sin(a) * 0.35).normalize();
		for (let k = 0; k <= 14; k++) { pts.push(p.clone()); rad.push(5 - k * 0.25); d.add(jitter(0.12)).applyAxisAngle(perp(d), 0.16 * Math.cos(k * 0.55 + i)).normalize(); d.y = Math.max(d.y, 0.55); d.normalize(); p.addScaledVector(d, 70); }
		tree.add(pts, rad, 6, TRUNK, rnd());
	}
	// 树根：贴地伸出去。地形在 UE 里建图时才知道，这里只出中线（按样张同样的插值加密），高度由 UE 按地块顶面定（用户定甲）
	const roots = [];
	for (let i = 0; i < 14; i++) {
		const a = i / 14 * Math.PI * 2 + rr(0, 0.2), pts = [], rad = [], lift = [], L = rr(40, 95);
		for (let k = 0; k <= 9; k++) {
			const r0 = 20 + L * k / 9, aa = a + Math.sin(k * 0.7 + i) * 0.12;
			pts.push(new THREE.Vector3(Math.cos(aa) * r0, 0, Math.sin(aa) * r0)); rad.push(4.2 * (1 - k / 10) + 0.4); lift.push(k ? -0.1 : 5);
		}
		const seed = rnd(), per = 2, n = (pts.length - 1) * per;
		const curve = new THREE.CatmullRomCurve3(pts, false, 'centripetal'), out = [];
		for (let k = 0; k <= n; k++) {
			const q = curve.getPoint(k / n), f = k / per, i0 = Math.min(Math.floor(f), rad.length - 2);
			out.push([q.x, q.z, THREE.MathUtils.lerp(lift[i0], lift[i0 + 1], f - i0), THREE.MathUtils.lerp(rad[i0], rad[i0 + 1], f - i0)]);
		}
		roots.push({ seed, points: out });
	}

	// ---------- 光叶（挂在树冠上，闪）与落叶：一片一个四方面片，材质里转成朝镜头的柔光点 ----------
	function quads(list, fall, half) {
		const pos = [], nor = [], uv = [], uv1 = [], idx = [];
		const C = [[-1, -1], [1, -1], [1, 1], [-1, 1]];
		list.forEach((v, q) => {
			const sp = fall ? rr(5, 13) : rr(1, 4), ph = rnd();
			for (const [cx, cz] of C) { pos.push(v.x + cx * half, v.y, v.z + cz * half); nor.push(0, 1, 0); uv.push(cx, cz); uv1.push(sp, ph); }
			const b = q * 4; idx.push(b, b + 2, b + 1, b, b + 3, b + 2);
		});
		const g = new THREE.BufferGeometry();
		g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
		g.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
		g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));    // 角（−1 / 1），材质按它把面片转成朝镜头
		g.setAttribute('uv1', new THREE.Float32BufferAttribute(uv1, 2));  // 速度 · 相位
		g.setIndex(idx); return g;
	}
	const leafGeo = quads(leaves, false, LEAF_SIZE);
	const falling = [];
	for (let k = 0; k < 1600; k++) { const a = rnd() * 6.283, r0 = 20 + Math.sqrt(rnd()) * 380; falling.push(new THREE.Vector3(Math.cos(a) * r0, rr(480, 820), Math.sin(a) * r0)); }
	const fallGeo = quads(falling, true, FALL_SIZE);

	// ---------- 光束：从树冠往下罩的三层锥面；贴地两层薄雾 + 树根下一圈光 ----------
	const rayParts = [];
	for (const [rt, rb, h] of [[50, 190, 560], [90, 300, 540], [26, 110, 580]]) {
		const g = new THREE.CylinderGeometry(rt, rb, h, 64, 1, true); g.translate(0, h / 2, 0); rayParts.push(g);
	}
	const mistParts = [];
	for (const [h, sc] of [[6, 1], [16, 1.6]]) {   // uv1 = 噪声偏移 · 半径（米）
		const g = new THREE.CircleGeometry(300 * sc, 64); g.rotateX(-Math.PI / 2); g.translate(0, h + 1, 0);   // 样张：树底座 = 地面 − 1，雾 = 地面 + h
		g.setAttribute('uv1', new THREE.Float32BufferAttribute(new Array(g.attributes.position.count).fill(0).flatMap(() => [h, 300 * sc]), 2));
		mistParts.push(g);
	}
	{
		const g = new THREE.CircleGeometry(80, 64); g.rotateX(-Math.PI / 2); g.translate(0, 1.4, 0);   // 树根下一圈光：uv1.x = −1
		g.setAttribute('uv1', new THREE.Float32BufferAttribute(new Array(g.attributes.position.count).fill(0).flatMap(() => [-1, 80]), 2));
		mistParts.push(g);
	}

	// ---------- 天空屏障：理性之树伸到天上的枝，画在天穹上 ----------
	// 从天顶附近出发沿天穹往天边爬、边爬边分叉（蜘蛛闪电）；每段再按闪电的中点位移细分 3 次成锯齿；画成贴在天穹上的扁带
	const sk = { p: [], side: [], a: [], s: [], w: [], limb: [], i: [], v: 0 };
	function ribbon(pts, w0, w1, along0, seed, limb) {
		const n = pts.length; if (n < 2) { return 0; } let along = along0; const base = sk.v;
		for (let k = 0; k < n; k++) {
			if (k > 0) { along += pts[k].distanceTo(pts[k - 1]); }
			const t = pts[Math.min(k + 1, n - 1)].clone().sub(pts[Math.max(k - 1, 0)]).normalize();
			const side = new THREE.Vector3().crossVectors(t, pts[k].clone().normalize()).normalize();
			const w = THREE.MathUtils.lerp(w0, w1, k / (n - 1)) * 4.5;
			for (const sd of [-1, 1]) { const q = pts[k].clone().addScaledVector(side, sd * w); sk.p.push(q.x, q.y, q.z); sk.side.push(sd); sk.a.push(along); sk.s.push(seed); sk.w.push(w / 4.5); sk.limb.push(limb); sk.v++; }
		}
		for (let k = 0; k < n - 1; k++) { const a = base + k * 2; sk.i.push(a, a + 2, a + 1, a + 1, a + 2, a + 3); }
		return along - along0;
	}
	function jag(dirs, rough) {   // 中点位移：每段中间插一点、往侧面推一下，推的幅度跟段长成比例
		let pts = dirs;
		for (let lv = 0; lv < 3; lv++) {
			const out = [pts[0]];
			for (let k = 1; k < pts.length; k++) {
				const a = pts[k - 1], b = pts[k], m = a.clone().add(b).normalize(), len = a.angleTo(b);
				const side = new THREE.Vector3().crossVectors(b.clone().sub(a), m).normalize();
				m.addScaledVector(side, rr(-1, 1) * len * rough).normalize(); out.push(m, b);
			}
			pts = out; rough *= 0.9;
		}
		return pts.map((d) => d.multiplyScalar(SKY_RADIUS));
	}
	let skyCount = 0;
	function skyBranch(dir, heading, w, depth, along0, limb) {
		if (skyCount++ > 600) { return; }
		const dirs = [dir.clone()], d = dir.clone(), h = heading.clone(), forks = [];
		const steps = depth === 0 ? 16 : Math.max(3, 9 - depth * 1.5), step = depth === 0 ? 0.085 : 0.065;
		for (let s = 0; s < steps; s++) {
			h.applyAxisAngle(d, rr(-0.32, 0.32));
			d.multiplyScalar(Math.cos(step)).addScaledVector(h, Math.sin(step)).normalize();
			h.addScaledVector(d, -h.dot(d)).normalize();
			dirs.push(d.clone());
			if (d.y < 0.04) { break; }
			if (depth < 4 && s > 0 && rnd() < (depth === 0 ? 0.55 : 0.38)) { forks.push([d.clone(), h.clone(), s + 1]); }
		}
		const pts = jag(dirs, 0.34);
		const L = ribbon(pts, w, w * 0.5, along0, rnd(), limb);
		for (const [fd, fh, s] of forks) {
			const nh = fh.clone().applyAxisAngle(fd, (rnd() < 0.5 ? -1 : 1) * rr(0.4, 0.95));
			skyBranch(fd, nh, w * 0.55, depth + 1, along0 + L * s / (dirs.length - 1), limb);
		}
	}
	{
		const a0 = rnd() * 6.28;
		for (let i = 0; i < SKY_LIMBS; i++) {
			const a = a0 + i * (5.4 / SKY_LIMBS) + rr(-0.15, 0.15), e = THREE.MathUtils.degToRad(rr(74, 86));
			const dir = new THREE.Vector3(Math.cos(a) * Math.cos(e), Math.sin(e), Math.sin(a) * Math.cos(e));
			const head = new THREE.Vector3(Math.cos(a), 0, Math.sin(a)); head.addScaledVector(dir, -head.dot(dir)).normalize();
			skyBranch(dir, head, 13, 0, 0, i);
		}
	}
	const skyGeo = new THREE.BufferGeometry();
	{
		const nor = [], uv = [], uv1 = [], uv2 = [];
		for (let k = 0; k < sk.v; k++) {
			const x = sk.p[k * 3], y = sk.p[k * 3 + 1], z = sk.p[k * 3 + 2], l = Math.hypot(x, y, z);
			nor.push(-x / l, -y / l, -z / l); uv.push(sk.side[k], sk.a[k]); uv1.push(sk.s[k], sk.w[k]); uv2.push(sk.limb[k], 0);
		}
		skyGeo.setAttribute('position', new THREE.Float32BufferAttribute(sk.p, 3));
		skyGeo.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
		skyGeo.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));    // 横向 −1 / 1 · 沿枝长度（米）
		skyGeo.setAttribute('uv1', new THREE.Float32BufferAttribute(uv1, 2));  // 种子 · 宽度
		skyGeo.setAttribute('uv2', new THREE.Float32BufferAttribute(uv2, 2));  // 第几根主枝
		skyGeo.setIndex(sk.i);
	}

	// ---------- 外神的星：一片 1 米的面片（法线朝 −X，UE 里转向天穹中心），材质里画柔光点 ----------
	const starGeo = new THREE.PlaneGeometry(1, 1); starGeo.rotateY(Math.PI / 2);

	return {
		tree: tree.build(), leaves: leafGeo, fall: fallGeo,
		rays: mergeGeos(rayParts), mist: mergeGeos(mistParts), sky: skyGeo, star: starGeo,
		roots, counts: { leaves: leaves.length, falling: falling.length, skySegments: skyCount },
	};
}

// 几件几何拼成一件（属性取交集里有的：position / normal / uv / uv1）
function mergeGeos(list) {
	const names = ['position', 'normal', 'uv', 'uv1'].filter((k) => list.every((g) => g.attributes[k]));
	const out = new THREE.BufferGeometry(), data = {}, idx = [];
	for (const k of names) { data[k] = []; }
	let base = 0;
	for (const g of list) {
		const n = g.attributes.position.count;
		for (const k of names) { data[k].push(...g.attributes[k].array); }
		if (g.index) { for (const i of g.index.array) { idx.push(base + i); } } else { for (let i = 0; i < n; i++) { idx.push(base + i); } }
		base += n;
	}
	for (const k of names) { out.setAttribute(k, new THREE.Float32BufferAttribute(data[k], names.includes(k) && (k === 'uv' || k === 'uv1') ? 2 : 3)); }
	out.setIndex(idx); return out;
}
