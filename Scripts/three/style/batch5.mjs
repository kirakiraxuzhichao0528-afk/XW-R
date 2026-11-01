// 画风重做 · 第 5、6 批（DevDocs/5-Flow/Plans/方案草稿/画风重做-第2至9批.md）：改良、神的特色改良、工地、被破坏。
// 改良铺满六边形、贴合格子（同第 1 批麦田的做法）；比区域矮（高 ≤ 0.5 米），远看是一块有图案的地，近看有小件。
// 原点在格子顶面中心，+Z 朝镜头，米（格子内切 1 米、外接 1.155 米）。每件都带一点克系（骷髅稻草人、眼、触须、红烛）。
import { THREE, C, T, Batch, jitter, rng, halo, plight, FLAMES } from './kit.mjs';
import * as F from './flora.mjs';
import { GOLD, shade, masonryBox, masonryDrum, tiledGable, coneRoof, finial, column, statue, brazier, banner, mossBlob, eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles, farm } from './build.mjs';

const R = 1.1547, SQ3 = Math.sqrt(3);
const inHex = (x, z, k = 0.92) => Math.abs(x) <= R * k * SQ3 / 2 && Math.abs(z) + Math.abs(x) / SQ3 <= R * k;
// 一块贴合格子的地（薄六边形），盖住格子本来的颜色
function patch(B, col, k = 0.96, y = 0.004) { B.add({ col }, new THREE.CylinderGeometry(R * k, R * k, 0.008, 6), T(0, y, 0)); }
// 格边一圈矮土埂 / 矮石墙 / 木栅
function edge(B, kind, k = 0.92) {
	for (let e = 0; e < 6; e++) {
		const a0 = Math.PI / 2 - e * Math.PI / 3, a1 = a0 - Math.PI / 3, R0 = R * k, p0 = [Math.cos(a0) * R0, Math.sin(a0) * R0], p1 = [Math.cos(a1) * R0, Math.sin(a1) * R0];
		const L = Math.hypot(p1[0] - p0[0], p1[1] - p0[1]), ry = -Math.atan2(p1[1] - p0[1], p1[0] - p0[0]), mx = (p0[0] + p1[0]) / 2, mz = (p0[1] + p1[1]) / 2;
		if (kind === 'stone') { const n = 7; for (let i = 0; i < n; i++) { const t = (i + 0.5) / n; B.add(i % 2 ? C.stone : C.stone2, jitter(new THREE.BoxGeometry(L / n + 0.01, 0.06, 0.05), 0.006, e * 9 + i), T(p0[0] + (p1[0] - p0[0]) * t, 0.03, p0[1] + (p1[1] - p0[1]) * t, 0, ry, 0)); } }
		else if (kind === 'fence') { B.add(C.wood, new THREE.BoxGeometry(L, 0.012, 0.012), T(mx, 0.07, mz, 0, ry, 0)); B.add(C.wood, new THREE.BoxGeometry(L, 0.012, 0.012), T(mx, 0.035, mz, 0, ry, 0)); for (let i = 0; i <= 4; i++) { const t = i / 4; B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, 0.1, 5), T(p0[0] + (p1[0] - p0[0]) * t, 0.05, p0[1] + (p1[1] - p0[1]) * t)); } }
		else B.add(C.dirt_lt, new THREE.CapsuleGeometry(0.035, L - 0.06, 2, 6).rotateZ(Math.PI / 2), T(mx, 0.01, mz, 0, ry, 0, 1, 0.6, 1));
	}
}
// 骷髅稻草人：十字木架、破布、骷髅头、红绳
function scarecrow(B, x, z, k = 1, head = 'skull') {
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.008 * k, 0.01 * k, 0.32 * k, 5), T(x, 0.16 * k, z));
	B.add(C.wood_dk, new THREE.BoxGeometry(0.2 * k, 0.012 * k, 0.012 * k), T(x, 0.24 * k, z));
	B.add({ col: C.thatch_dk, ds: true }, new THREE.PlaneGeometry(0.14 * k, 0.12 * k), T(x, 0.19 * k, z + 0.006));
	B.add({ col: C.occult, ds: true }, new THREE.PlaneGeometry(0.03 * k, 0.1 * k), T(x + 0.08 * k, 0.2 * k, z + 0.008, 0, 0, 0.2));
	if (head === 'skull') skull(B, x, 0.34 * k, z, 0, 0.9 * k);
	else { B.add(0xf2ead8, new THREE.SphereGeometry(0.035 * k, 10, 8, 0, Math.PI), T(x, 0.34 * k, z + 0.005, 0, 0, 0, 1, 1.25, 0.5)); for (const s of [-1, 1]) B.add(C.ink, new THREE.SphereGeometry(0.007 * k, 6, 4), T(x + s * 0.013 * k, 0.35 * k, z + 0.02)); }
}
function lantern(B, g, x, y, z, col = 0xffc070) {
	B.add({ col, emi: true }, new THREE.CylinderGeometry(0.016, 0.016, 0.035, 6), T(x, y, z));
	B.add(C.wood_dk, new THREE.ConeGeometry(0.02, 0.018, 6), T(x, y + 0.026, z));
	const h = halo(col, 0.28, 'lamp'); h.position.set(x, y, z); g.add(h);
}
function campfire(B, g, x, z, k = 1) {
	for (let i = 0; i < 7; i++) { const a = i / 7 * 6.28; B.add(C.stone2, new THREE.DodecahedronGeometry(0.018 * k, 0), T(x + Math.cos(a) * 0.05 * k, 0.012, z + Math.sin(a) * 0.05 * k)); }
	for (let i = 0; i < 3; i++) B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.08 * k, 4), T(x, 0.02, z, 1.2, i * 2.1, 0));
	const f = new Batch(); f.add({ col: C.ember, emi: true }, new THREE.ConeGeometry(0.025 * k, 0.07 * k, 6), T(x, 0.05 * k, z)); f.add({ col: C.flame_in, emi: true }, new THREE.ConeGeometry(0.013 * k, 0.045 * k, 6), T(x, 0.045 * k, z));
	const fm = new THREE.Group(); f.into(fm, { cast: false }); g.add(fm); FLAMES.push(fm);
	const l = plight(C.ember, 0.5, 1.6); l.position.set(x, 0.12, z); g.add(l);
}
function tent(B, x, z, ry, col = C.cream, k = 1) {
	const sh = new THREE.Shape(); sh.moveTo(-0.09 * k, 0); sh.lineTo(0, 0.13 * k); sh.lineTo(0.09 * k, 0); sh.lineTo(-0.09 * k, 0);
	B.add({ col, ds: true }, new THREE.ExtrudeGeometry(sh, { depth: 0.18 * k, bevelEnabled: false }), T(x, 0, z, 0, ry, 0).multiply(T(0, 0, -0.09 * k)));
	B.add(C.ink2, new THREE.BoxGeometry(0.06 * k, 0.07 * k, 0.004), T(x, 0.035 * k, z, 0, ry, 0).multiply(T(0, 0, 0.092 * k)));
}
function yurt(B, x, z, k = 1, col = C.cream) {
	B.add(col, new THREE.CylinderGeometry(0.12 * k, 0.12 * k, 0.09 * k, 12), T(x, 0.045 * k, z));
	B.add(shade(col, 0.88), new THREE.ConeGeometry(0.13 * k, 0.07 * k, 12), T(x, 0.125 * k, z));
	B.add(C.occult, new THREE.TorusGeometry(0.04 * k, 0.006, 4, 12), T(x, 0.16 * k, z, Math.PI / 2, 0, 0));
	B.add(C.ink2, new THREE.BoxGeometry(0.045 * k, 0.06 * k, 0.004), T(x, 0.03 * k, z + 0.12 * k));
}
function sheep(B, x, z, ry, black = false) {
	B.add(black ? 0x2a2228 : C.cream, jitter(new THREE.IcosahedronGeometry(0.045, 1), 0.006, x * 100 | 0), T(x, 0.06, z, 0, ry, 0, 1.3, 0.9, 0.9));
	B.add(0x2a2228, new THREE.SphereGeometry(0.022, 8, 6), T(x + Math.sin(ry) * 0.055, 0.075, z + Math.cos(ry) * 0.055));
	for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(0x2a2228, new THREE.CylinderGeometry(0.006, 0.006, 0.04, 4), T(x + dx * 0.025, 0.02, z + dz * 0.02));
	if (black) B.add(C.occult, new THREE.TorusGeometry(0.012, 0.003, 3, 8), T(x + Math.sin(ry) * 0.06, 0.1, z + Math.cos(ry) * 0.06));
}
function boat(B, x, z, ry, civ, k = 1) {
	const L = 0.3 * k, sh = new THREE.Shape(); sh.moveTo(-L / 2, 0.02); sh.quadraticCurveTo(0, -0.05 * k, L / 2, 0.02); sh.lineTo(L / 2 + 0.02, 0.05 * k); sh.lineTo(-L / 2 - 0.02, 0.05 * k);
	B.add(C.wood, new THREE.ExtrudeGeometry(sh, { depth: 0.09 * k, bevelEnabled: false }), T(x, 0, z, 0, ry, 0).multiply(T(0, 0, -0.045 * k)));
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.004, 0.005, 0.24 * k, 4), T(x, 0.14 * k, z));
	B.add({ col: civ, ds: true }, new THREE.PlaneGeometry(0.1 * k, 0.12 * k), T(x, 0.16 * k, z, 0, ry + Math.PI / 2, 0).multiply(T(0.05 * k, 0, 0)));
}
// 一块露出来的石面，切成台阶状
function cutRock(B, x, z, w, h, d, col, n = 3) { for (let i = 0; i < n; i++) B.add(i % 2 ? col : shade(col, 0.88), new THREE.BoxGeometry(w - i * w * 0.18, h / n, d - i * d * 0.16), T(x, h / n * (i + 0.5), z - i * d * 0.06)); }

// ---------- 第 5 批：通用改良 ----------
export const IMPROVEMENTS = {
	Farm(B, g, r, civ) { patch(B, C.dirt); farm(B, F.grass, 0, 0, 0, r); scarecrow(B, -0.3, 0.1, 1.1); },
	Mine(B, g, r, civ) {
		// 后半格一座石丘，正面木框矿口（门楣一只眼、洞里红光），矿车轨伸出来、旁边废石堆与灯笼
		B.add(C.stone2, jitter(new THREE.DodecahedronGeometry(0.42, 1), 0.04, 3), T(0, 0.05, -0.3, 0, 0, 0, 1.3, 0.75, 0.9));
		B.add(C.stone, jitter(new THREE.DodecahedronGeometry(0.22, 1), 0.03, 4), T(0.42, 0.06, -0.12, 0, 0, 0, 1, 0.8, 1));
		mossBlob(B, -0.2, 0.36, -0.36, 0.08, 2);
		const mz = 0.05;
		B.add(C.ink, new THREE.BoxGeometry(0.18, 0.2, 0.06), T(0, 0.1, mz));
		for (const s of [-1, 1]) B.add(C.wood, new THREE.BoxGeometry(0.025, 0.24, 0.03), T(s * 0.1, 0.12, mz + 0.03));
		B.add(C.wood, new THREE.BoxGeometry(0.26, 0.03, 0.035), T(0, 0.25, mz + 0.03));
		eyeSigil(B, g, 0, 0.25, mz + 0.05, 0, 0.35);
		B.add({ col: C.red_glow, emi: true }, new THREE.PlaneGeometry(0.1, 0.08), T(0, 0.06, mz - 0.025));
		for (const s of [-1, 1]) B.add(0x5a5a62, new THREE.BoxGeometry(0.008, 0.008, 0.6), T(s * 0.04, 0.008, mz + 0.32));
		for (let i = 0; i < 8; i++) B.add(C.wood_dk, new THREE.BoxGeometry(0.12, 0.008, 0.02), T(0, 0.004, mz + 0.06 + i * 0.07));
		B.add(0x5a5a62, new THREE.BoxGeometry(0.1, 0.06, 0.14), T(0, 0.05, mz + 0.4)); B.add(C.stone_dk, new THREE.DodecahedronGeometry(0.04, 0), T(0, 0.09, mz + 0.4));
		for (let i = 0; i < 6; i++) B.add(i % 2 ? C.stone : C.stone_dk, new THREE.DodecahedronGeometry(0.04 + r() * 0.03, 0), T(-0.4 + r() * 0.15, 0.03, 0.35 + r() * 0.15));
		B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.008, 0.22, 4), T(0.2, 0.11, mz + 0.12)); lantern(B, g, 0.2, 0.23, mz + 0.12, C.ember);
	},
	Quarry(B, g, r, civ) {
		// 台阶状切开的石坑（切面露出一截化石触须）、吊杆起重、码好的石块
		patch(B, 0xa8a0a8);
		cutRock(B, -0.1, -0.3, 0.9, 0.36, 0.5, 0xc8c0c8, 4);
		tentacleCurl(B, -0.2, 0.18, -0.04, 0.9, 0x9a8a9a);
		for (let i = 0; i < 3; i++) for (let j = 0; j < 2; j++) B.add(j % 2 ? C.stone3 : C.stone, new THREE.BoxGeometry(0.1, 0.06, 0.07), T(0.35 + i * 0.11, 0.03 + j * 0.06, 0.32));
		B.add(C.wood, new THREE.CylinderGeometry(0.012, 0.016, 0.5, 5), T(0.45, 0.25, 0.0));
		B.add(C.wood, new THREE.CylinderGeometry(0.008, 0.008, 0.45, 5), T(0.3, 0.45, -0.06, 0, 0, 1.0));
		B.add(0x5a5a62, new THREE.CylinderGeometry(0.002, 0.002, 0.25, 3), T(0.12, 0.42, -0.06));
		B.add(C.stone3, new THREE.BoxGeometry(0.08, 0.06, 0.06), T(0.12, 0.27, -0.06));
		for (let i = 0; i < 5; i++) B.add(C.stone2, new THREE.DodecahedronGeometry(0.03, 0), T(-0.5 + r() * 0.3, 0.02, 0.3 + r() * 0.2));
	},
	Pasture(B, g, r, civ) {
		// 矮石墙围的草场、一个小棚、几只羊（一只黑羊挂红绳）
		patch(B, 0x86a062); edge(B, 'stone');
		for (let i = 0; i < 14; i++) { const x = (r() - .5) * 1.4, z = (r() - .5) * 1.4; if (inHex(x, z, 0.8)) F.grass(B, x, 0, z, r, 'g_temperate', 0.9, 4); }
		masonryBox(B, -0.42, 0, -0.32, 0.26, 0.14, 0.2, [C.stone, C.stone2, C.stone3], 21, 0.05);
		tiledGable(B, -0.42, -0.32, 0, 0.3, 0.24, 0.14, 0.1, C.thatch, { rows: 2, t: 0.02, over: 0.03, drips: true });
		const S = [[0.1, 0.2, 0.4], [0.3, -0.1, 2.1], [-0.15, 0.35, 1.2], [0.4, 0.3, 3.5], [-0.05, -0.05, 5]];
		S.forEach(([x, z, ry], i) => sheep(B, x, z, ry, i === 2));
	},
	Camp(B, g, r, civ) {
		// 林边：两顶帐篷、晾皮架（皮上画眼）、火堆、几棵树
		for (const [x, z] of [[-0.5, -0.4], [0.5, -0.45], [-0.6, 0.25]]) F.pine(B, x, 0, z, r, 1.2);
		tent(B, -0.15, -0.15, 0.3); tent(B, 0.25, -0.05, -0.4, C.cream_sh);
		campfire(B, g, 0.05, 0.25);
		for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.008, 0.26, 4), T(0.35 + s * 0.1, 0.13, 0.3));
		B.add(C.wood_dk, new THREE.BoxGeometry(0.24, 0.008, 0.008), T(0.35, 0.25, 0.3));
		B.add({ col: 0x8a6a4a, ds: true }, new THREE.PlaneGeometry(0.16, 0.14), T(0.35, 0.17, 0.3));
		eyeSigil(B, g, 0.35, 0.17, 0.305, 0, 0.25, false);
		for (let i = 0; i < 3; i++) B.add(C.bone, new THREE.CylinderGeometry(0.005, 0.005, 0.06, 4), T(-0.3 + i * 0.03, 0.01, 0.4, 0, i, Math.PI / 2));
	},
	Plantation(B, g, r, civ) {
		// 整齐几排矮果树（红果），其中一棵长着眼果；果篮
		patch(B, 0x6f8350); edge(B, 'dirt');
		for (let zz = -0.6; zz <= 0.6; zz += 0.3) for (let xx = -0.7; xx <= 0.7; xx += 0.28) {
			if (!inHex(xx, zz, 0.8)) continue;
			B.add(C.bark, new THREE.CylinderGeometry(0.012, 0.016, 0.1, 5), T(xx, 0.05, zz));
			B.add({ fol: 'decid' }, jitter(new THREE.IcosahedronGeometry(0.075, 1), 0.012, xx * 31 + zz * 7 | 0), T(xx, 0.15, zz, 0, 0, 0, 1, 0.85, 1));
			const eye = Math.abs(xx) < 0.1 && Math.abs(zz) < 0.1;
			for (let k = 0; k < 4; k++) { const a = k * 1.6 + xx; B.add(eye ? C.eye_white : C.berry, new THREE.SphereGeometry(0.014, 6, 4), T(xx + Math.cos(a) * 0.065, 0.14 + (k % 2) * 0.03, zz + Math.sin(a) * 0.065)); if (eye) B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.006, 6, 4), T(xx + Math.cos(a) * 0.076, 0.14 + (k % 2) * 0.03, zz + Math.sin(a) * 0.076)); }
		}
		B.add(C.wood_lt, new THREE.CylinderGeometry(0.04, 0.03, 0.04, 8), T(0.45, 0.02, 0.5)); for (let k = 0; k < 5; k++) B.add(C.berry, new THREE.SphereGeometry(0.012, 6, 4), T(0.45 + (r() - .5) * 0.04, 0.045, 0.5 + (r() - .5) * 0.04));
	},
	LumberMill(B, g, r, civ) {
		// 锯木棚（敞棚）、原木堆、树桩（年轮是符文圈）、几棵树
		for (const [x, z] of [[-0.55, -0.35], [-0.35, -0.6], [0.55, -0.45]]) F.decidTree(B, x, 0, z, r, 1.1, 'decid');
		for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.01, 0.012, 0.22, 5), T(0.1 + dx * 0.16, 0.11, -0.05 + dz * 0.11));
		tiledGable(B, 0.1, -0.05, 0, 0.38, 0.28, 0.22, 0.1, C.wood, { rows: 2, t: 0.02, over: 0.03, scallop: false });
		B.add(C.wood_lt, new THREE.BoxGeometry(0.26, 0.05, 0.06), T(0.1, 0.06, -0.05)); B.add(0x8a8a92, new THREE.CylinderGeometry(0.05, 0.05, 0.004, 12), T(0.1, 0.09, -0.02, Math.PI / 2, 0, 0));
		for (let i = 0; i < 3; i++) for (let j = 0; j < 3 - i; j++) B.add(C.bark, new THREE.CylinderGeometry(0.03, 0.03, 0.34, 8), T(-0.25 + j * 0.065 + i * 0.032, 0.03 + i * 0.055, 0.35, 0, 0, Math.PI / 2));
		B.add(C.bark, new THREE.CylinderGeometry(0.07, 0.08, 0.06, 10), T(0.4, 0.03, 0.35)); runeRing(B, 0.4, 0.062, 0.35, 0.05);
		B.add(0x6a6a72, new THREE.BoxGeometry(0.008, 0.08, 0.004), T(0.43, 0.1, 0.35, 0, 0, 0.6));
	},
	FishingBoats(B, g, r, civ) {
		// 水格：两只渔船、浮标、一张渔网（网里一截触须）、小栈桥
		boat(B, -0.25, 0.1, 0.4, civ); boat(B, 0.3, -0.2, -0.8, civ, 0.9);
		for (let i = 0; i < 5; i++) { const x = -0.5 + i * 0.25; B.add(i % 2 ? C.cream : C.occult, new THREE.SphereGeometry(0.018, 8, 6), T(x, 0.005, 0.5 - Math.abs(x) * 0.2)); }
		B.add({ col: 0x8a7a5a, ds: true }, new THREE.CircleGeometry(0.14, 12), T(0.2, 0.003, 0.3, -Math.PI / 2, 0, 0));
		tentacleCurl(B, 0.22, 0.0, 0.3, 0.5, 0x4a2a4a, 0.5);
		for (let i = 0; i < 4; i++) B.add(C.wood, new THREE.BoxGeometry(0.1, 0.012, 0.04), T(-0.6, 0.02, -0.4 + i * 0.045));
		for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.008, 0.12, 4), T(-0.6 + s * 0.04, -0.02, -0.4));
	},
	NomadTents(B, g, r, civ) {
		// 三顶毡帐围一圈、马桩、风幡杆、火堆
		patch(B, 0xbcb46c);
		yurt(B, -0.3, -0.2, 1.4); yurt(B, 0.32, -0.25, 1.2, C.cream_sh); yurt(B, 0.05, 0.38, 1.1);
		campfire(B, g, 0, 0.02);
		B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, 0.55, 5), T(-0.5, 0.27, 0.3));
		for (let k = 0; k < 3; k++) B.add({ col: [C.occult, C.cream, 0x3f7f9a][k], ds: true }, new THREE.PlaneGeometry(0.025, 0.2), T(-0.48, 0.45 - k * 0.04, 0.3, 0, 0, 1.3));
		B.add(C.wood, new THREE.BoxGeometry(0.3, 0.012, 0.012), T(0.45, 0.1, 0.25)); for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.007, 0.007, 0.1, 4), T(0.45 + s * 0.14, 0.05, 0.25));
	},
	Outpost(B, g, r, civ) {
		// 木栅小寨、瞭望塔（塔顶邪教旗）、篝火
		const n = 18; for (let k = 0; k < n; k++) { const a = k / n * 6.28; if (Math.abs(a - Math.PI / 2) < 0.25) continue; B.add(C.wood, new THREE.CylinderGeometry(0.018, 0.02, 0.2 + (k % 2) * 0.03, 5), T(Math.cos(a) * 0.5, 0.11, Math.sin(a) * 0.45)); B.add(C.wood_dk, new THREE.ConeGeometry(0.02, 0.04, 5), T(Math.cos(a) * 0.5, 0.23 + (k % 2) * 0.03, Math.sin(a) * 0.45)); }
		for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.01, 0.012, 0.5, 5), T(-0.15 + dx * 0.06, 0.25, -0.15 + dz * 0.06));
		B.add(C.wood_lt, new THREE.BoxGeometry(0.18, 0.02, 0.18), T(-0.15, 0.5, -0.15));
		tiledGable(B, -0.15, -0.15, 0, 0.2, 0.2, 0.58, 0.08, C.thatch, { rows: 2, t: 0.016, over: 0.02, scallop: false });
		cultBanner(B, 0.15, 0, -0.25, 0.42);
		campfire(B, g, 0.12, 0.12);
		banner(B, -0.15, 0.52, -0.05, civ, 1.4);
	},
	OilWell(B, g, r, civ) {
		// 木架井塔、油桶，渗出的黑油带紫光
		patch(B, 0x4a4040);
		const h = 0.55; for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, h, 4), T(dx * 0.1 * 0.6, h / 2, dz * 0.1 * 0.6, dz * 0.12, 0, -dx * 0.12));
		for (const yy of [0.15, 0.3, 0.45]) B.add(C.wood, new THREE.BoxGeometry(0.2 - yy * 0.15, 0.008, 0.008), T(0, yy, 0.06 - yy * 0.05));
		B.add({ col: 0x1a1020, snow: false }, new THREE.CylinderGeometry(0.2, 0.2, 0.004, 14), T(0.1, 0.008, 0.25, 0, 0, 0, 1.3, 1, 0.8));
		B.add({ col: 0x7a3ab0, emi: true }, new THREE.TorusGeometry(0.16, 0.004, 3, 16), T(0.1, 0.011, 0.25, Math.PI / 2, 0, 0));
		for (let i = 0; i < 3; i++) B.add(0x3a3a40, new THREE.CylinderGeometry(0.035, 0.035, 0.09, 8), T(-0.35 + i * 0.08, 0.045, 0.3));
	},
};

// ---------- 第 6 批：神的特色改良 ----------
const ICE = 0xcfe8f4, ICE_DK = 0x8ab8d8, TEAL = 0x2f8f9c, YELLOW = 0xe8c040, LAVA = 0xff5a1a;
export const GOD_IMPROVEMENTS = {
	TideFishery(B, g, r, civ) {   // 达贡：贝壳围的潮池、祭潮石柱（水格）
		for (let k = 0; k < 16; k++) { const a = k / 16 * 6.28; B.add(k % 3 ? 0xe8c8b0 : C.bone, new THREE.SphereGeometry(0.03, 8, 4, 0, 6.28, 0, Math.PI / 2), T(Math.cos(a) * 0.4, 0.0, Math.sin(a) * 0.36, 0, 0, 0, 1.3, 0.6, 1)); }
		column(B, 0, 0, 0, 0.42, 0.03, C.stone2); tentacleSpiral(B, 0, 0, 0, 0.045, 0.42, 2, 0x2f6a70, 0.014);
		eyeSigil(B, g, 0, 0.36, 0.035, 0, 0.35);
		boat(B, 0.5, 0.3, -0.6, civ, 0.8);
		for (let k = 0; k < 5; k++) B.add(k % 2 ? C.coral_pink : C.coral_org, jitter(new THREE.ConeGeometry(0.025, 0.1, 5), 0.008, k), T(-0.3 + r() * 0.6, 0.02, -0.5 + r() * 0.15));
	},
	BurnField(B, g, r, civ) {   // 克图格亚：焦黑垄沟、余烬、零星火苗
		patch(B, 0x2a2224); edge(B, 'dirt');
		for (let zz = -0.8; zz <= 0.8; zz += 0.2) { const hw = Math.min(R * 0.86 * SQ3 / 2, (R * 0.86 - Math.abs(zz)) * SQ3) - 0.08; if (hw < 0.1) continue; B.add(0x3a2a28, new THREE.CapsuleGeometry(0.05, hw * 2, 2, 6).rotateZ(Math.PI / 2), T(0, 0.008, zz, 0, 0, 0, 1, 0.4, 1)); for (let t = -hw; t < hw; t += 0.12) if (r() < 0.35) B.add({ col: LAVA, emi: true }, new THREE.SphereGeometry(0.008, 5, 3), T(t, 0.02, zz + (r() - .5) * 0.04)); }
		for (const [x, z] of [[-0.3, 0.2], [0.35, -0.3], [0.1, 0.5]]) { const f = new Batch(); f.add({ col: C.ember, emi: true }, new THREE.ConeGeometry(0.02, 0.07, 5), T(x, 0.04, z)); const fm = new THREE.Group(); f.into(fm, { cast: false }); g.add(fm); FLAMES.push(fm); }
		F.charTree(B, -0.55, 0, -0.35, r, 1);
	},
	WatchQuarry(B, g, r, civ) {   // 格赫罗斯：石坑里立一排石像，眼朝外
		patch(B, 0xa8a0a8);
		cutRock(B, 0, -0.35, 0.9, 0.3, 0.4, 0xc8c0c8, 3);
		for (let k = 0; k < 4; k++) { const x = -0.45 + k * 0.3; statue(B, x, 0, 0.15 + (k % 2) * 0.08, 0, C.stone2); eyeSigil(B, g, x, 0.27, 0.15 + (k % 2) * 0.08 + 0.03, 0, 0.22, false); }
		for (let i = 0; i < 5; i++) B.add(C.stone, new THREE.BoxGeometry(0.08, 0.05, 0.06), T(0.4 + (i % 2) * 0.09, 0.025 + Math.floor(i / 2) * 0.05, 0.45));
	},
	SerpentDen(B, g, r, civ) {   // 伊格：鳞纹土丘 + 螺旋洞口 + 蜕下的皮
		B.add(0x5a6a3a, jitter(new THREE.SphereGeometry(0.42, 14, 8, 0, 6.28, 0, Math.PI / 2), 0.03, 5), T(0, 0, -0.15, 0, 0, 0, 1.3, 0.7, 1));
		for (let k = 0; k < 40; k++) { const a = r() * 6.28, h = r() * 0.8; B.add(k % 2 ? 0x4f8a3a : 0x3a6a2e, new THREE.CylinderGeometry(0.03, 0.03, 0.006, 6), T(Math.cos(a) * 0.5 * Math.cos(h) * 1.1, 0.29 * Math.sin(h) + 0.01, -0.15 + Math.sin(a) * 0.4 * Math.cos(h), Math.sin(a) * h, 0, -Math.cos(a) * h)); }
		B.add(C.ink, new THREE.CircleGeometry(0.1, 12), T(0, 0.1, 0.24, -0.3, 0, 0));
		for (let k = 0; k < 10; k++) { const a = k * 0.6, rr = 0.03 + k * 0.009; B.add(0x8a7a4a, new THREE.SphereGeometry(0.012, 6, 4), T(Math.cos(a) * rr, 0.1 + Math.sin(a) * rr * 0.8, 0.25)); }
		for (let k = 0; k < 4; k++) B.add({ col: 0xd8d0a8, ds: true }, new THREE.CylinderGeometry(0.02, 0.03, 0.18, 8, 1, true), T(-0.5 + k * 0.32, 0.02, 0.45, 0, k, Math.PI / 2));
	},
	DreamGarden(B, g, r, civ) {   // 克苏鲁：歪斜的花坛、发光的蓝花、半沉的石门
		patch(B, 0x3f6a5a);
		for (let k = 0; k < 5; k++) { const x = -0.55 + k * 0.28, z = (k % 2 ? 0.2 : -0.15); B.add(C.stone2, new THREE.BoxGeometry(0.22, 0.05, 0.16), T(x, 0.02, z, 0.08 * (k % 2 ? 1 : -1), 0.2 * k, 0.06)); for (let m = 0; m < 5; m++) { B.add({ col: 0x6ad8ff, emi: true }, new THREE.IcosahedronGeometry(0.014, 0), T(x + (r() - .5) * 0.16, 0.08, z + (r() - .5) * 0.1)); B.add(C.seaweed, new THREE.ConeGeometry(0.006, 0.05, 4), T(x + (r() - .5) * 0.16, 0.06, z + (r() - .5) * 0.1)); } }
		const sub = new Batch();
		for (const s of [-1, 1]) sub.add(C.stone2, new THREE.BoxGeometry(0.05, 0.32, 0.05), T(s * 0.1, 0.16, 0));
		sub.add(C.stone2, new THREE.BoxGeometry(0.28, 0.05, 0.06), T(0, 0.33, 0));
		sub.add({ col: 0x2f6a70, emi: true }, new THREE.PlaneGeometry(0.15, 0.3), T(0, 0.15, 0));
		const gs = new THREE.Group(); sub.into(gs); gs.position.set(0.05, -0.04, -0.55); gs.rotation.set(0.1, 0.2, 0.18); g.add(gs);
		const h = halo(0x6ad8ff, 0.6, 'lamp'); h.position.set(0, 0.1, 0); g.add(h);
	},
	FrostMine(B, g, r, civ) {   // 撒托古亚：冰封矿口、冰晶、冻住的矿车
		B.add(ICE_DK, jitter(new THREE.DodecahedronGeometry(0.4, 1), 0.04, 6), T(0, 0.05, -0.3, 0, 0, 0, 1.3, 0.75, 0.9));
		B.add({ col: 0xeef4fa, snow: false }, jitter(new THREE.DodecahedronGeometry(0.3, 1), 0.03, 7), T(-0.05, 0.22, -0.35, 0, 0, 0, 1.3, 0.4, 0.9));
		B.add(C.ink, new THREE.BoxGeometry(0.18, 0.2, 0.06), T(0, 0.1, 0.05));
		B.add({ col: ICE, snow: false }, new THREE.BoxGeometry(0.2, 0.22, 0.02), T(0, 0.11, 0.08));
		for (let k = 0; k < 7; k++) { const x = -0.5 + r(), z = 0.2 + r() * 0.35; for (let m = 0; m < 3; m++) B.add({ col: m ? ICE : ICE_DK, snow: false }, new THREE.ConeGeometry(0.02, 0.1 + r() * 0.08, 5), T(x + (m - 1) * 0.025, 0.06, z, (r() - .5) * 0.5, 0, (r() - .5) * 0.5)); }
		B.add(0x5a5a62, new THREE.BoxGeometry(0.1, 0.06, 0.14), T(0.3, 0.04, 0.3)); B.add({ col: ICE, snow: false }, new THREE.BoxGeometry(0.13, 0.1, 0.17), T(0.3, 0.05, 0.3));
	},
	HunterCamp(B, g, r, civ) {   // 伊塔库亚：高台帐篷 + 羽毛风幡 + 兽骨架
		for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.wood, new THREE.CylinderGeometry(0.008, 0.01, 0.3, 5), T(-0.2 + dx * 0.1, 0.15, -0.2 + dz * 0.1));
		B.add(C.wood_lt, new THREE.BoxGeometry(0.26, 0.02, 0.26), T(-0.2, 0.3, -0.2));
		B.add(C.cream, new THREE.ConeGeometry(0.12, 0.18, 8), T(-0.2, 0.4, -0.2));
		for (const [x, z] of [[0.4, -0.3], [0.45, 0.3], [-0.5, 0.3]]) { B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.008, 0.6, 4), T(x, 0.3, z)); for (let k = 0; k < 3; k++) B.add({ col: [C.cream, C.occult, 0x6a8ab0][k], ds: true }, new THREE.PlaneGeometry(0.025, 0.22), T(x + 0.015, 0.5 - k * 0.04, z, 0, 0, 1.2)); B.add(0xe8e0d0, new THREE.ConeGeometry(0.01, 0.05, 4), T(x, 0.62, z, 0.3, 0, 0.4)); }
		for (let k = 0; k < 5; k++) B.add(C.bone, new THREE.TorusGeometry(0.06, 0.008, 4, 10, Math.PI), T(0.15, 0.06, 0.25 + k * 0.035, 0, Math.PI / 2, 0));
		skull(B, 0.15, 0.06, 0.45, 0, 1.2);
		campfire(B, g, -0.05, 0.3);
	},
	YellowFlowerField(B, g, r, civ) {   // 哈斯塔：一整格黄花，中间一个面具稻草人
		patch(B, 0x8a8a3a); edge(B, 'dirt');
		for (let k = 0; k < 220; k++) { const x = (r() - .5) * 1.8, z = (r() - .5) * 2; if (!inHex(x, z, 0.86)) continue; B.add(r() < 0.85 ? YELLOW : 0xf0d870, new THREE.IcosahedronGeometry(0.014, 0), T(x, 0.05 + r() * 0.03, z)); if (k % 3 === 0) B.add({ fol: 'g_plains' }, new THREE.ConeGeometry(0.004, 0.06, 3), T(x, 0.03, z)); }
		scarecrow(B, 0, 0, 1.3, 'mask');
		B.add({ col: YELLOW, ds: true }, new THREE.PlaneGeometry(0.06, 0.22), T(0.05, 0.25, 0.01, 0, 0, 0.15));
	},
	SlumberStones(B, g, r, civ) {   // 镇眠石圈：一圈冰石，中间一只茧
		for (let k = 0; k < 9; k++) { const a = k / 9 * 6.28; B.add(k % 2 ? ICE : ICE_DK, jitter(new THREE.CylinderGeometry(0.04, 0.06, 0.26 + (k % 3) * 0.06, 5, 2), 0.01, k), T(Math.cos(a) * 0.5, 0.15, Math.sin(a) * 0.45, 0, a, 0)); }
		B.add(0x8a6a8a, new THREE.SphereGeometry(0.09, 12, 10), T(0, 0.14, 0, 0, 0, 0, 0.8, 1.5, 0.8));
		for (let k = 0; k < 8; k++) B.add(0xd8d0e0, new THREE.TorusGeometry(0.075 - Math.abs(k - 3.5) * 0.008, 0.004, 3, 12), T(0, 0.04 + k * 0.03, 0, Math.PI / 2, 0, 0));
		runeRing(B, 0, 0.005, 0, 0.3);
	},
	StarPlatform(B, g, r, civ) {   // 观星石台：圆石台、刻星图、一根指星石
		B.add(C.stone3, new THREE.CylinderGeometry(0.42, 0.46, 0.08, 18), T(0, 0.04, 0));
		for (let k = 0; k < 12; k++) { const a = k / 12 * 6.28, rr = 0.15 + (k % 3) * 0.08; B.add({ col: 0xfff0b0, emi: true }, new THREE.OctahedronGeometry(0.012, 0), T(Math.cos(a) * rr, 0.085, Math.sin(a) * rr, 0, 0, 0, 1, 0.3, 1)); }
		B.add(GOLD, new THREE.TorusGeometry(0.34, 0.006, 3, 32), T(0, 0.082, 0, Math.PI / 2, 0, 0));
		B.add(C.stone2, jitter(new THREE.CylinderGeometry(0.03, 0.05, 0.5, 4, 3), 0.008, 3), T(0.1, 0.33, -0.1, 0.25, 0, -0.2));
		const h = halo(0xfff0b0, 0.5, 'lamp'); h.position.set(0, 0.12, 0); g.add(h);
	},
	SacrificeStone(B, g, r, civ) {   // 献祭石台：黑石台、血槽、红烛一圈
		B.add(0x2e2630, new THREE.BoxGeometry(0.4, 0.12, 0.24), T(0, 0.06, 0));
		B.add({ col: 0x7a1420, snow: false }, new THREE.BoxGeometry(0.34, 0.006, 0.03), T(0, 0.123, 0));
		B.add({ col: 0x7a1420, snow: false }, new THREE.CylinderGeometry(0.12, 0.12, 0.004, 12), T(0.25, 0.004, 0.15, 0, 0, 0, 1, 1, 0.7));
		runeRing(B, 0, 0.004, 0, 0.42);
		redCandles(B, g, 0, 0, 0, 12, r, 1.3);
		for (const s of [-1, 1]) skull(B, s * 0.15, 0.13, 0, 0, 0.8);
	},
	MoltingNest(B, g, r, civ) {   // 蜕壳巢：一堆层层剥落的壳 + 螺旋巢
		for (let k = 0; k < 6; k++) B.add(0x8a7a4a, new THREE.TorusGeometry(0.3 - k * 0.045, 0.03, 5, 18), T(0, 0.03 + k * 0.035, 0, Math.PI / 2, 0, k * 0.4));
		for (let k = 0; k < 8; k++) { const a = r() * 6.28, rr = 0.35 + r() * 0.2; B.add({ col: 0xd8d0a8, ds: true }, new THREE.CylinderGeometry(0.03, 0.045, 0.16, 8, 1, true), T(Math.cos(a) * rr, 0.03, Math.sin(a) * rr, 0, a, 1.5)); }
		B.add(0x4f8a3a, new THREE.SphereGeometry(0.06, 10, 8), T(0, 0.2, 0, 0, 0, 0, 1, 1.4, 1));
		B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.01, 6, 4), T(0.02, 0.25, 0.05));
	},
};

// ---------- 工地（三档）与被破坏 ----------
export const STATES = {
	Building1(B, g, r, civ) {   // 打桩画线 + 木料堆 + 红色施工旗
		B.add({ col: C.dirt }, new THREE.CylinderGeometry(R * 0.8, R * 0.8, 0.006, 6), T(0, 0.004, 0));
		const P = [[-0.5, -0.4], [0.5, -0.4], [0.5, 0.4], [-0.5, 0.4]];
		P.forEach(([x, z], i) => { B.add(C.wood, new THREE.CylinderGeometry(0.01, 0.012, 0.18, 4), T(x, 0.09, z)); const [qx, qz] = P[(i + 1) % 4]; B.add(C.cream, new THREE.BoxGeometry(Math.hypot(qx - x, qz - z), 0.004, 0.004), T((x + qx) / 2, 0.15, (z + qz) / 2, 0, -Math.atan2(qz - z, qx - x), 0)); });
		for (let i = 0; i < 3; i++) B.add(C.wood_lt, new THREE.BoxGeometry(0.4, 0.03, 0.06), T(0.2, 0.015 + i * 0.03, 0.6 - i * 0.01));
		B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.4, 4), T(-0.6, 0.2, 0.2)); B.add({ col: C.occult, ds: true }, new THREE.PlaneGeometry(0.12, 0.08), T(-0.54, 0.34, 0.2));
	},
	Building2(B, g, r, civ) {   // 半起的墙 + 矮脚手架
		STATES.Building1(B, g, r, civ);
		masonryBox(B, 0, 0, 0, 1.0, 0.18, 0.8, [C.stone, C.stone2, C.stone3], 5, 0.06);
		for (let i = 0; i < 6; i++) B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.34, 4), T(-0.55 + i * 0.22, 0.17, 0.46));
		B.add(C.wood_lt, new THREE.BoxGeometry(1.1, 0.012, 0.08), T(0, 0.22, 0.46));
	},
	Building3(B, g, r, civ) {   // 脚手架包着快成的楼身 + 吊杆
		STATES.Building1(B, g, r, civ);
		masonryBox(B, 0, 0, 0, 1.0, 0.5, 0.8, [C.stone, C.stone2, C.stone3], 6, 0.06);
		for (let i = 0; i < 6; i++) B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.66, 4), T(-0.55 + i * 0.22, 0.33, 0.46));
		for (const yy of [0.22, 0.44, 0.64]) B.add(C.wood_lt, new THREE.BoxGeometry(1.1, 0.012, 0.08), T(0, yy, 0.46));
		B.add(C.wood, new THREE.CylinderGeometry(0.012, 0.016, 0.9, 5), T(0.6, 0.45, -0.3));
		B.add(C.wood, new THREE.CylinderGeometry(0.008, 0.008, 0.6, 5), T(0.42, 0.85, -0.2, 0, 0, 1.1));
		B.add(C.stone3, new THREE.BoxGeometry(0.08, 0.06, 0.06), T(0.18, 0.62, -0.2));
	},
	Pillaged(B, g, r, civ) {   // 焦黑碎木、倒下的旗、冒烟、一只乌鸦
		B.add({ col: 0x2a2224 }, new THREE.CylinderGeometry(R * 0.7, R * 0.7, 0.006, 6), T(0, 0.004, 0));
		for (let i = 0; i < 12; i++) B.add(i % 3 ? 0x2a2224 : C.wood_dk, new THREE.BoxGeometry(0.2 + r() * 0.2, 0.02, 0.03), T((r() - .5) * 1.0, 0.02, (r() - .5) * 1.0, 0, r() * 3, (r() - .5) * 0.3));
		B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.006, 0.4, 4), T(0.2, 0.03, 0.2, 0, 0, 1.4)); B.add({ col: civ, ds: true }, new THREE.PlaneGeometry(0.12, 0.08), T(0.0, 0.02, 0.22, -Math.PI / 2, 0, 0.3));
		for (let i = 0; i < 4; i++) B.add(0x4a4448, new THREE.SphereGeometry(0.04 + i * 0.02, 8, 6), T(-0.2 + i * 0.03, 0.1 + i * 0.1, -0.1));
		B.add(C.ink, new THREE.SphereGeometry(0.025, 8, 6), T(0.35, 0.05, -0.2, 0, 0, 0, 1.4, 1, 1)); B.add(C.ink, new THREE.ConeGeometry(0.008, 0.03, 4), T(0.39, 0.06, -0.2, 0, 0, -Math.PI / 2));
		skull(B, -0.35, 0.02, 0.3, 0.5, 1);
	},
};

/** 改良 / 状态件：kind 在三张表里找 */
export function improvement(kind, { civ = 0x3a6fc8, seed = 201 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed + kind.length * 13);
	const fn = IMPROVEMENTS[kind] || GOD_IMPROVEMENTS[kind] || STATES[kind];
	if (!fn) throw new Error('unknown improvement ' + kind);
	fn(B, g, r, civ);
	B.into(g);
	return g;
}
