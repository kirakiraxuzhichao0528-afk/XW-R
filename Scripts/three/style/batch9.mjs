// 画风重做 · 第 9 批：构筑神迹（27 座，Wonders.csv；每条途径远古、古典、蒸汽各一座）。现实原型给轮廓，叠这条途径神的母题（第 3 批同表）。
// 每座占一格、比区域高一截（1.4 ~ 2.0 米），站在格子地砖上。原点格子顶面中心，+Z 朝镜头，米。
import { THREE, C, T, Batch, jitter, rng, halo, plight } from './kit.mjs';
import * as F from './flora.mjs';
import {
	PH, GOLD, shade, masonryBox, masonryDrum, tiledGable, gableEnd, coneRoof, finial, archWindow, column, statue, obelisk, stair, brazier, banner, hexBase,
	STONE, MARBLE, ASHLAR, eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles,
} from './build.mjs';

const Y = PH + 0.006, GLAZE = [0x24508a, 0x3a6ab0, 0x1a3a6a], BRICK = [0x8e2a2e, 0x6e1f26, 0xa63838], IRON = 0x4a4650, SAND = [0xd8b878, 0xc8a060, 0xe6c890], TEAL = 0x2f8f9c, YELLOW = 0xe0b030;
function arch(w, h, t = 0) { const a = new THREE.Shape(); a.moveTo(-w / 2, 0); a.lineTo(-w / 2, h - w / 2); a.absarc(0, h - w / 2, w / 2, Math.PI, 0, true); a.lineTo(w / 2, 0); if (t) { a.lineTo(w / 2 - t, 0); a.lineTo(w / 2 - t, h - w / 2); a.absarc(0, h - w / 2, w / 2 - t, 0, Math.PI, false); a.lineTo(-w / 2 + t, 0); } return a; }
const ext = (s, d) => new THREE.ExtrudeGeometry(s, { depth: d, bevelEnabled: false, curveSegments: 10 });
function steps(B, n, w0, h, cols, cz = 0, shrink = 0.12) { for (let k = 0; k < n; k++) masonryBox(B, 0, Y + k * h, cz, w0 - k * shrink, h, w0 - k * shrink, cols, 300 + k, 0.06); return Y + n * h; }

export const WONDERS = {
	// ---------- 犹格（门） ----------
	IshtarGate(B, g, r, civ) {   // 蓝釉门楼，门洞里一层层更小的门
		for (const s of [-1, 1]) { masonryBox(B, s * 0.34, Y, 0, 0.3, 0.9, 0.4, GLAZE, 11 + s, 0.08); for (let k = 0; k < 6; k++) B.add(GOLD, new THREE.BoxGeometry(0.33, 0.02, 0.02), T(s * 0.34, Y + 0.95 + (k % 2) * 0.0, -0.2 + k * 0.08)); for (let k = 0; k < 3; k++) B.add(C.cream, new THREE.BoxGeometry(0.1, 0.05, 0.005), T(s * 0.34, Y + 0.25 + k * 0.22, 0.203)); }
		masonryBox(B, 0, Y + 0.55, 0, 0.4, 0.35, 0.4, GLAZE, 13, 0.08);
		for (let k = 0; k < 5; k++) B.add(k % 2 ? GOLD : 0x3a6ab0, ext(arch(0.32 - k * 0.05, 0.55 - k * 0.08, 0.025), 0.02), T(0, Y, 0.2 - k * 0.04));
		B.add({ col: 0x4a2a7a, emi: true }, new THREE.PlaneGeometry(0.1, 0.22), T(0, Y + 0.11, 0.0));
		for (let k = 0; k < 9; k++) { const x = -0.48 + k * 0.12; B.add(0x3a6ab0, new THREE.BoxGeometry(0.06, 0.06, 0.06), T(x, Y + 0.93, 0.18)); }
		for (let k = 0; k < 5; k++) B.add(GOLD, new THREE.SphereGeometry(0.03 + (k % 2) * 0.015, 10, 8), T(-0.12 + k * 0.06, Y + 1.05 + (k % 3) * 0.05, 0));
	},
	GreatLibrary(B, g, r, civ) {   // 柱廊书殿，屋顶一圈金球
		const y1 = steps(B, 3, 1.4, 0.05, MARBLE, -0.05, 0.08);
		masonryBox(B, 0, y1, -0.15, 1.0, 0.5, 0.6, MARBLE, 21, 0.06);
		for (let k = 0; k < 8; k++) column(B, -0.5 + k * (1.0 / 7), y1, 0.2, 0.5, 0.028);
		tiledGable(B, 0, -0.05, 0, 1.1, 0.85, y1 + 0.5, 0.22, C.terracotta, { rows: 3, t: 0.024, over: 0.04 });
		gableEnd(B, 0, -0.05, 0, 1.08, y1 + 0.5, 0.22, C.marble, 0.42);
		for (let k = 0; k < 9; k++) { const a = k / 9 * Math.PI; B.add(GOLD, new THREE.SphereGeometry(0.035, 10, 8), T(Math.cos(a) * 0.4, y1 + 0.82 + Math.sin(a) * 0.08, -0.05)); }
		for (let k = 0; k < 3; k++) B.add(C.wood_dk, new THREE.BoxGeometry(0.06, 0.08, 0.04), T(-0.3 + k * 0.3, y1 + 0.05, 0.42)); eyeSigil(B, g, 0, y1 + 0.6, 0.38, 0, 0.6);
	},
	BigBen(B, g, r, civ) {   // 哥特钟楼，钟面是一扇门
		masonryBox(B, 0, Y, 0, 0.42, 1.3, 0.42, ASHLAR, 31, 0.07);
		for (const yy of [0.3, 0.6, 0.9]) for (const [ry, dx, dz] of [[0, 0, 0.212], [Math.PI / 2, 0.212, 0]]) archWindow(B, dx, Y + yy, dz, ry, 0.08, 0.18, GOLD);
		masonryBox(B, 0, Y + 1.3, 0, 0.48, 0.3, 0.48, ASHLAR, 32, 0.07);
		for (const [ry, dx, dz] of [[0, 0, 0.242], [Math.PI / 2, 0.242, 0]]) { B.add(GOLD, new THREE.TorusGeometry(0.13, 0.015, 5, 24), T(dx, Y + 1.45, dz, 0, ry, 0)); B.add({ col: 0x4a2a7a, emi: true }, ext(arch(0.12, 0.2), 0.005), T(dx, Y + 1.35, dz, 0, ry, 0)); }
		coneRoof(B, 0, Y + 1.6, 0, 0.3, 0.55, C.slate, 4); finial(B, 0, Y + 2.15, 0, 1.2);
		for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.stone3, new THREE.ConeGeometry(0.03, 0.18, 4), T(sx * 0.24, Y + 1.69, sz * 0.24));
	},
	// ---------- 达贡（海） ----------
	GreatBath(B, g, r, civ) {   // 下沉的阶梯浴池
		masonryBox(B, 0, Y, 0, 1.3, 0.12, 1.0, [0xa86a4a, 0x8a5a3a, 0xc08060], 41, 0.04);
		for (let k = 0; k < 4; k++) B.add(0x8a5a3a, new THREE.BoxGeometry(0.8 - k * 0.1, 0.02, 0.5 - k * 0.07), T(0, Y + 0.12 - k * 0.025, 0));
		B.add({ col: TEAL, snow: false }, new THREE.BoxGeometry(0.5, 0.01, 0.3), T(0, Y + 0.05, 0));
		for (let k = 0; k < 10; k++) { const a = k / 10 * 6.28; column(B, Math.cos(a) * 0.58, Y + 0.12, Math.sin(a) * 0.45, 0.32, 0.022, 0xc08060); }
		for (let k = 0; k < 6; k++) B.add(0xe8c8b0, new THREE.SphereGeometry(0.03, 8, 4, 0, 6.28, 0, Math.PI / 2), T(-0.5 + k * 0.2, Y + 0.12, 0.47));
		tentacleSpiral(B, 0, Y + 0.05, 0, 0.05, 0.3, 1.6, 0x2f6a70, 0.014);
	},
	GreatLighthouse(B, g, r, civ) {   // 三段塔，顶火是绿光
		masonryBox(B, 0, Y, 0, 0.6, 0.7, 0.6, MARBLE, 51, 0.07);
		masonryBox(B, 0, Y + 0.7, 0, 0.4, 0.5, 0.4, MARBLE, 52, 0.07);
		masonryDrum(B, 0, Y + 1.2, 0, 0.14, 0.35, 12, MARBLE, 53, 0.07);
		B.add({ col: 0x6aff9a, emi: true }, new THREE.SphereGeometry(0.1, 12, 8), T(0, Y + 1.65, 0));
		statue(B, 0, Y + 1.72, 0, 0, C.bronze);
		for (const [sx, sz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) tentacleCurl(B, sx * 0.28, Y + 0.7, sz * 0.28, 0.8, 0x2f6a70, Math.atan2(sx, sz));
		const l = plight(0x6aff9a, 2, 6); l.position.set(0, Y + 1.65, 0); g.add(l); const h = halo(0x6aff9a, 1.8, 'beacon'); h.position.set(0, Y + 1.65, 0); g.add(h);
	},
	StatueOfLiberty(B, g, r, civ) {   // 举灯的触须女神
		masonryBox(B, 0, Y, 0, 0.6, 0.45, 0.6, ASHLAR, 61, 0.07);
		B.add(C.bronze, new THREE.CylinderGeometry(0.1, 0.2, 0.9, 10), T(0, Y + 0.9, 0));
		B.add(C.bronze, new THREE.SphereGeometry(0.09, 12, 10), T(0, Y + 1.43, 0));
		for (let k = 0; k < 7; k++) { const a = -Math.PI / 2 + (k - 3) * 0.3; B.add(C.bronze, new THREE.ConeGeometry(0.015, 0.12, 4), T(Math.cos(a) * 0.08, Y + 1.53, Math.sin(a) * 0.08 + 0.02, 0, 0, Math.cos(a) * 0.6)); }
		B.add(C.bronze, new THREE.CylinderGeometry(0.025, 0.03, 0.4, 8), T(0.12, Y + 1.55, 0, 0, 0, -0.2));
		B.add({ col: 0x6aff9a, emi: true }, new THREE.ConeGeometry(0.05, 0.12, 8), T(0.17, Y + 1.8, 0));
		tentacleSpiral(B, 0, Y + 0.45, 0, 0.2, 0.5, 2, C.bronze, 0.022);
		const h = halo(0x6aff9a, 0.8, 'beacon'); h.position.set(0.17, Y + 1.8, 0); g.add(h);
	},
	// ---------- 克图格亚（火） ----------
	Etemenanki(B, g, r, civ) {   // 七层塔庙，顶上一盆火
		let y = Y; for (let k = 0; k < 7; k++) { masonryBox(B, 0, y, 0, 1.3 - k * 0.16, 0.16, 1.1 - k * 0.13, k % 2 ? BRICK : SAND, 71 + k, 0.06); y += 0.16; }
		stair(B, 0, Y, 0.62, 0.2, 10, 0.07, 0.05, SAND[0]);
		brazier(B, g, 0, y, 0, 2.2);
		for (let k = 0; k < 4; k++) cultBanner(B, -0.5 + k * 0.33, Y, 0.55, 0.5);
	},
	TerracottaArmy(B, g, r, civ) {   // 一排陶俑站在坑里
		masonryBox(B, 0, Y, 0, 1.4, 0.05, 1.1, [0x8a6a4a, 0x6a4a34], 81, 0.04);
		B.add(0x5a3c2a, new THREE.BoxGeometry(1.2, 0.02, 0.9), T(0, Y + 0.04, 0));
		for (let row = 0; row < 4; row++) for (let k = 0; k < 7; k++) { const x = -0.48 + k * 0.16, z = -0.3 + row * 0.2; statue(B, x, Y + 0.05, z, 0, 0xb4704a); }
		for (let k = 0; k < 3; k++) B.add(0x5a3c2a, new THREE.BoxGeometry(1.2, 0.08, 0.03), T(0, Y + 0.08, -0.4 + k * 0.4));
		brazier(B, g, -0.62, Y, 0.48, 1.4); brazier(B, g, 0.62, Y, 0.48, 1.4);
	},
	RuhrValley(B, g, r, civ) {   // 烟囱群与高炉
		masonryBox(B, -0.15, Y, -0.1, 0.8, 0.45, 0.6, BRICK, 91, 0.06);
		tiledGable(B, -0.15, -0.1, 0, 0.84, 0.64, Y + 0.45, 0.2, IRON, { rows: 3, t: 0.02, over: 0.03, scallop: false });
		for (let k = 0; k < 4; k++) { const x = -0.5 + k * 0.25; masonryDrum(B, x, Y + 0.45, -0.3, 0.05, 0.9 + (k % 2) * 0.3, 8, BRICK, 92 + k, 0.08); B.add(C.ink, new THREE.SphereGeometry(0.08, 8, 6), T(x, Y + 1.45 + (k % 2) * 0.3, -0.3)); }
		masonryDrum(B, 0.48, Y, 0.2, 0.18, 0.8, 12, [IRON, 0x5a5660], 96, 0.08);
		B.add({ col: 0xff5a1a, emi: true }, new THREE.CylinderGeometry(0.1, 0.1, 0.01, 12), T(0.48, Y + 0.81, 0.2));
		const l = plight(0xff5a1a, 1.4, 4); l.position.set(0.48, Y + 0.9, 0.2); g.add(l);
	},
	// ---------- 格赫罗斯（眼） ----------
	Stonehenge(B, g, r, civ) {   // 立石圈，中心一只石眼
		for (let k = 0; k < 10; k++) { const a = k / 10 * 6.28; B.add(C.stone2, jitter(new THREE.BoxGeometry(0.12, 0.6, 0.09), 0.01, k), T(Math.cos(a) * 0.62, Y + 0.3, Math.sin(a) * 0.55, 0, -a, 0)); if (k % 2 === 0) B.add(C.stone, new THREE.BoxGeometry(0.42, 0.08, 0.1), T(Math.cos(a + 0.31) * 0.62, Y + 0.64, Math.sin(a + 0.31) * 0.55, 0, -a - 0.31 + Math.PI / 2, 0)); }
		B.add(C.stone2, new THREE.SphereGeometry(0.14, 14, 10), T(0, Y + 0.14, 0, 0, 0, 0, 1.2, 0.8, 1));
		B.add(C.eye_white, new THREE.SphereGeometry(0.09, 12, 8), T(0, Y + 0.16, 0.1, 0, 0, 0, 1.2, 0.7, 0.4));
		B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.04, 10, 8), T(0, Y + 0.16, 0.14));
		runeRing(B, 0, Y + 0.004, 0, 0.35);
		const h = halo(C.red_glow, 0.7, 'eye'); h.position.set(0, Y + 0.18, 0.16); g.add(h);
	},
	UlughBegObservatory(B, g, r, civ) {   // 弧形观测墙
		masonryDrum(B, 0, Y, 0, 0.55, 0.45, 18, SAND, 111, 0.06);
		for (let k = 0; k < 12; k++) { const a = k / 12 * 6.28; archWindow(B, Math.sin(a) * 0.552, Y + 0.18, Math.cos(a) * 0.552, a, 0.07, 0.18, GLAZE[1]); }
		const sh = new THREE.Shape(); sh.moveTo(0, 0); sh.absarc(0, 0, 0.5, 0, Math.PI / 2, false); sh.lineTo(0, 0);
		B.add(SAND[1], ext(sh, 0.08), T(-0.25, Y + 0.45, -0.04, 0, Math.PI / 2, 0));
		for (let k = 0; k < 10; k++) B.add(GOLD, new THREE.BoxGeometry(0.004, 0.03, 0.084), T(-0.25, Y + 0.45 + Math.sin(k / 9 * Math.PI / 2) * 0.48, Math.cos(k / 9 * Math.PI / 2) * 0.48 - 0.04));
		B.add(GLAZE[1], new THREE.SphereGeometry(0.16, 14, 7, 0, 6.28, 0, Math.PI / 2), T(0.25, Y + 0.45, 0.1)); eyeSigil(B, g, 0.25, Y + 0.6, 0.25, 0, 0.4);
	},
	EiffelTower(B, g, r, civ) {   // 铁塔，塔顶一只眼
		const legs = [[-1, -1], [1, -1], [-1, 1], [1, 1]];
		for (const [sx, sz] of legs) { B.add(IRON, new THREE.CylinderGeometry(0.02, 0.04, 0.8, 4), T(sx * 0.32, Y + 0.38, sz * 0.32, -sz * 0.35, 0, sx * 0.35)); }
		B.add(IRON, new THREE.BoxGeometry(0.42, 0.04, 0.42), T(0, Y + 0.74, 0));
		B.add(IRON, new THREE.CylinderGeometry(0.04, 0.16, 0.7, 4), T(0, Y + 1.1, 0, 0, Math.PI / 4, 0));
		B.add(IRON, new THREE.BoxGeometry(0.16, 0.03, 0.16), T(0, Y + 1.45, 0));
		B.add(IRON, new THREE.CylinderGeometry(0.01, 0.04, 0.4, 4), T(0, Y + 1.66, 0, 0, Math.PI / 4, 0));
		for (const [sx, sz] of legs) B.add(IRON, new THREE.TorusGeometry(0.22, 0.012, 4, 10, Math.PI), T(sx * 0.0, Y + 0.0, sz * 0.32, 0, sx > 0 ? 0 : 0, 0));
		B.add(C.eye_white, new THREE.SphereGeometry(0.06, 12, 8), T(0, Y + 1.88, 0)); B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.03, 8, 6), T(0, Y + 1.88, 0.045));
		const h = halo(C.red_glow, 0.8, 'beacon'); h.position.set(0, Y + 1.88, 0.06); g.add(h);
	},
	// ---------- 伊格（鳞） ----------
	HangingGardens(B, g, r, civ) {   // 叠台花园，蛇盘在台间
		let y = Y; for (let k = 0; k < 4; k++) { masonryBox(B, 0, y, 0, 1.2 - k * 0.24, 0.2, 1.0 - k * 0.2, SAND, 131 + k, 0.06); for (let m = 0; m < 10 - k * 2; m++) { const a = m / (10 - k * 2) * 6.28; B.add({ fol: 'decid2' }, jitter(new THREE.IcosahedronGeometry(0.06, 1), 0.01, m + k * 10), T(Math.cos(a) * (0.58 - k * 0.12), y + 0.22, Math.sin(a) * (0.48 - k * 0.1))); B.add({ fol: 'g_rain' }, new THREE.ConeGeometry(0.01, 0.12, 4), T(Math.cos(a) * (0.6 - k * 0.12), y + 0.12, Math.sin(a) * (0.5 - k * 0.1), 0, 0, Math.PI)); } y += 0.2; }
		tentacleSpiral(B, 0, Y, 0, 0.4, 0.8, 1.5, 0x4f8a3a, 0.035);
		B.add(0x4f8a3a, new THREE.SphereGeometry(0.06, 10, 8), T(0, y + 0.06, 0.1, 0, 0, 0, 1, 0.7, 1.5)); for (const sd of [-1, 1]) B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.01, 6, 4), T(sd * 0.025, y + 0.08, 0.18));
	},
	ChichenItza(B, g, r, civ) {   // 阶梯金字塔，羽蛇头
		const y1 = steps(B, 8, 1.3, 0.1, [0xc8b890, 0xa89870, 0xd8c8a0], 0, 0.13);
		masonryBox(B, 0, y1, 0, 0.26, 0.2, 0.26, [0xc8b890, 0xa89870], 141, 0.06);
		for (const sd of [-1, 1]) { B.add(0x4f8a3a, new THREE.BoxGeometry(0.04, 0.04, 0.9), T(sd * 0.12, Y + 0.45, 0.45, -0.85, 0, 0)); B.add(0x4f8a3a, new THREE.SphereGeometry(0.06, 10, 8), T(sd * 0.12, Y + 0.05, 0.72, 0, 0, 0, 1, 0.8, 1.4)); B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.012, 6, 4), T(sd * 0.12 + 0.03, Y + 0.08, 0.78)); }
		stair(B, 0, Y, 0.62, 0.18, 16, 0.05, 0.035, 0xd8c8a0);
		trees(B, 5, r);
	},
	PanamaCanal(B, g, r, civ) {   // 船闸与闸门，一段水
		for (const sd of [-1, 1]) masonryBox(B, sd * 0.35, Y, 0, 0.3, 0.25, 1.6, ASHLAR, 151 + sd, 0.05);
		B.add({ col: TEAL, snow: false }, new THREE.BoxGeometry(0.4, 0.15, 1.6), T(0, Y + 0.075, 0));
		for (const z of [-0.4, 0.3]) { B.add(IRON, new THREE.BoxGeometry(0.42, 0.28, 0.04), T(0, Y + 0.14, z)); B.add(IRON, new THREE.BoxGeometry(0.06, 0.4, 0.06), T(-0.22, Y + 0.3, z)); }
		B.add(C.wood, new THREE.BoxGeometry(0.16, 0.06, 0.32), T(0, Y + 0.18, -0.05));
		for (let k = 0; k < 5; k++) tentacleCurl(B, -0.15 + k * 0.08, Y + 0.15, 0.6, 0.4, 0x4f8a3a, k);
	},
	// ---------- 克苏鲁（梦） ----------
	Pyramids(B, g, r, civ) {   // 斜沉的金字塔，顶端露出
		const sub = new THREE.Group(), P2 = new Batch(); P2.add(SAND[0], new THREE.ConeGeometry(0.75, 1.1, 4), T(0, 0.3, 0, 0, Math.PI / 4, 0)); P2.add(GOLD, new THREE.ConeGeometry(0.1, 0.15, 4), T(0, 0.88, 0, 0, Math.PI / 4, 0)); P2.into(sub); sub.position.set(0.05, 0, -0.1); sub.rotation.set(0.12, 0, -0.1); g.add(sub);
		B.add(SAND[1], new THREE.ConeGeometry(0.28, 0.35, 4), T(0.6, 0.12, 0.45, 0, Math.PI / 4 + 0.3, 0.2));
		for (let k = 0; k < 6; k++) B.add(C.seaweed, new THREE.ConeGeometry(0.012, 0.15, 4), T(-0.4 + k * 0.15, 0.07, 0.6));
	},
	MausoleumHalicarnassus(B, g, r, civ) {   // 阶梯顶陵墓，顶上沉睡者像
		masonryBox(B, 0, Y, 0, 0.9, 0.4, 0.75, MARBLE, 161, 0.07);
		for (let k = 0; k < 10; k++) column(B, -0.4 + k * (0.8 / 9), Y + 0.4, 0.3, 0.32, 0.02);
		masonryBox(B, 0, Y + 0.4, 0, 0.8, 0.32, 0.6, MARBLE, 162, 0.07);
		let y = Y + 0.72; for (let k = 0; k < 5; k++) { B.add(C.marble, new THREE.BoxGeometry(0.86 - k * 0.15, 0.06, 0.66 - k * 0.12), T(0, y + 0.03, 0)); y += 0.06; }
		B.add(0x2f6a70, new THREE.SphereGeometry(0.1, 12, 10), T(0, y + 0.06, 0, 0, 0, 0, 1.6, 0.6, 0.9));
		tentacles2(B, y);
	},
	Hermitage(B, g, r, civ) {   // 歪斜的宫殿立面
		const sub = new THREE.Group(), P2 = new Batch();
		masonryBox(P2, 0, 0, 0, 1.3, 0.55, 0.45, [0x3f8a7a, 0x2f6a5a, 0x5aaa9a], 171, 0.07);
		for (let k = 0; k < 10; k++) { column(P2, -0.6 + k * (1.2 / 9), 0, 0.235, 0.5, 0.016, C.marble); archWindow(P2, -0.6 + k * (1.2 / 9) + 0.06, 0.15, 0.228, 0, 0.05, 0.14, GOLD); }
		P2.add(C.marble, new THREE.BoxGeometry(1.34, 0.05, 0.5), T(0, 0.575, 0));
		for (let k = 0; k < 12; k++) statue(P2, -0.6 + k * 0.11, 0.6, 0.2, 0, C.bronze);
		P2.into(sub); sub.position.set(0, Y, -0.1); sub.rotation.z = 0.06; g.add(sub);
		for (let k = 0; k < 6; k++) B.add(C.seaweed, new THREE.ConeGeometry(0.012, 0.1, 4), T(-0.5 + k * 0.2, Y + 0.05, 0.25));
	},
	// ---------- 撒托古亚（冰） ----------
	LascauxCave(B, g, r, civ) {   // 岩丘与洞口，洞里画着壁画光
		B.add(C.stone2, jitter(new THREE.DodecahedronGeometry(0.6, 1), 0.05, 3), T(0, Y, -0.2, 0, 0, 0, 1.3, 0.8, 1));
		B.add(C.ink, ext(arch(0.3, 0.32), 0.1), T(0, Y, 0.35));
		B.add({ col: 0xff9a4a, emi: true }, new THREE.PlaneGeometry(0.2, 0.18), T(0, Y + 0.12, 0.34));
		for (let k = 0; k < 4; k++) B.add({ col: 0xff6a3a, emi: true }, new THREE.BoxGeometry(0.05, 0.02, 0.002), T(-0.06 + k * 0.04, Y + 0.12 + (k % 2) * 0.04, 0.346));
		for (let k = 0; k < 6; k++) { const a = r() * 6.28; B.add({ col: 0xcfe8f4, snow: false }, new THREE.ConeGeometry(0.03, 0.18, 5), T(Math.cos(a) * 0.7, Y + 0.05, Math.sin(a) * 0.6)); }
	},
	Petra(B, g, r, civ) {   // 崖壁凿出的门脸
		B.add(0xc0683a, jitter(new THREE.BoxGeometry(1.5, 1.2, 0.6, 3, 3, 2), 0.04, 5), T(0, Y + 0.6, -0.35));
		masonryBox(B, 0, Y, -0.04, 0.8, 0.9, 0.04, [0xd88a58, 0xc0683a], 191, 0.08);
		for (let k = 0; k < 6; k++) column(B, -0.32 + k * 0.128, Y, 0.0, 0.42, 0.022, 0xd88a58);
		B.add(0xd88a58, new THREE.BoxGeometry(0.8, 0.05, 0.08), T(0, Y + 0.44, 0));
		masonryDrum(B, 0, Y + 0.5, 0, 0.1, 0.25, 10, [0xd88a58, 0xc0683a], 192, 0.06); coneRoof(B, 0, Y + 0.75, 0, 0.12, 0.1, 0xd88a58, 10);
		B.add({ col: 0x4a2a7a, emi: true }, ext(arch(0.14, 0.28), 0.005), T(0, Y, 0.0));
		for (let k = 0; k < 6; k++) B.add({ col: 0xcfe8f4, snow: false }, new THREE.ConeGeometry(0.008, 0.08, 4), T(-0.35 + k * 0.14, Y + 0.48, 0.03, 0, 0, Math.PI));
	},
	OxfordUniversity(B, g, r, civ) {   // 方院与塔，覆雪
		for (const [x, z, w, d] of [[0, -0.45, 1.2, 0.25], [-0.5, 0.05, 0.25, 0.8], [0.5, 0.05, 0.25, 0.8]]) { masonryBox(B, x, Y, z, w, 0.38, d, ASHLAR, 201 + x * 10, 0.07); tiledGable(B, x, z, w > d ? 0 : Math.PI / 2, Math.max(w, d) + 0.04, Math.min(w, d) + 0.06, Y + 0.38, 0.14, C.slate, { rows: 2, t: 0.02, over: 0.03, scallop: false }); B.add({ col: 0xeef4fa, snow: false }, new THREE.BoxGeometry(w > d ? w : 0.06, 0.02, w > d ? 0.06 : d), T(x, Y + 0.53, z)); }
		masonryBox(B, 0, Y, -0.45, 0.22, 0.95, 0.22, ASHLAR, 205, 0.07);
		coneRoof(B, 0, Y + 0.95, -0.45, 0.16, 0.35, C.slate, 8); finial(B, 0, Y + 1.3, -0.45, 1);
		for (const [ry, dx, dz] of [[0, 0, -0.338]]) archWindow(B, dx, Y + 0.6, dz, ry, 0.08, 0.16, GOLD);
		B.add({ fol: 'g_temperate' }, new THREE.CylinderGeometry(0.3, 0.3, 0.01, 4), T(0, Y + 0.005, 0.1, 0, Math.PI / 4, 0));
		eyeSigil(B, g, 0, Y + 0.75, -0.33, 0, 0.5);
	},
	// ---------- 伊塔库亚（风） ----------
	TempleOfArtemis(B, g, r, civ) {   // 高台列柱，风幡
		const y1 = steps(B, 3, 1.4, 0.06, MARBLE, 0, 0.08);
		for (let i = 0; i < 2; i++) for (let k = 0; k < 8; k++) column(B, -0.5 + k * (1.0 / 7), y1, 0.32 - i * 0.7, 0.62, 0.028);
		for (const sd of [-1, 1]) for (let k = 1; k < 4; k++) column(B, sd * 0.5, y1, 0.32 - k * 0.175, 0.62, 0.028);
		tiledGable(B, 0, -0.03, 0, 1.15, 0.85, y1 + 0.62, 0.22, C.terracotta, { rows: 3, t: 0.024, over: 0.04 });
		gableEnd(B, 0, -0.03, 0, 1.12, y1 + 0.62, 0.22, C.marble, 0.42);
		for (const [x, z] of [[-0.62, 0.5], [0.62, 0.5]]) { B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, 1.1, 5), T(x, Y + 0.55, z)); for (let k = 0; k < 3; k++) B.add({ col: [C.cream, C.occult, 0x6a8ab0][k], ds: true }, new THREE.PlaneGeometry(0.03, 0.4), T(x + 0.02, Y + 0.95 - k * 0.04, z, 0, 0, 1.2)); }
	},
	MachuPicchu(B, g, r, civ) {   // 山脊梯田与石屋
		B.add(C.stone2, jitter(new THREE.ConeGeometry(0.35, 1.2, 7), 0.03, 9), T(-0.5, Y + 0.6, -0.5));
		let y = Y; for (let k = 0; k < 5; k++) { B.add(k % 2 ? 0x6a8a4a : 0x5a7a3a, new THREE.BoxGeometry(1.3 - k * 0.18, 0.1, 0.9 - k * 0.12), T(0.1, y + 0.05, 0.1)); B.add(C.stone, new THREE.BoxGeometry(1.3 - k * 0.18, 0.1, 0.02), T(0.1, y + 0.05, 0.1 + (0.9 - k * 0.12) / 2)); y += 0.1; }
		for (let k = 0; k < 6; k++) { const x = -0.2 + (k % 3) * 0.25, z = -0.1 + Math.floor(k / 3) * 0.25; masonryBox(B, x, y, z, 0.14, 0.1, 0.12, STONE, 211 + k, 0.05); tiledGable(B, x, z, 0, 0.16, 0.14, y + 0.1, 0.08, C.thatch, { rows: 2, t: 0.014, over: 0.02, scallop: false }); }
		for (let k = 0; k < 3; k++) B.add({ col: [C.cream, C.occult, 0x6a8ab0][k], ds: true }, new THREE.PlaneGeometry(0.025, 0.25), T(0.45, y + 0.3 - k * 0.03, -0.3, 0, 0, 1.2)); B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.008, 0.5, 5), T(0.43, y + 0.25, -0.3));
	},
	GoldenGateBridge(B, g, r, civ) {   // 一段红色吊桥
		B.add(0xc8402e, new THREE.BoxGeometry(0.22, 0.04, 1.9), T(0, 0.3, 0));
		for (const z of [-0.5, 0.5]) for (const sd of [-1, 1]) { B.add(0xc8402e, new THREE.BoxGeometry(0.05, 1.05, 0.06), T(sd * 0.1, 0.52, z)); B.add(0xc8402e, new THREE.BoxGeometry(0.25, 0.04, 0.06), T(0, 0.9 + (sd > 0 ? 0.1 : 0), z)); }
		for (const sd of [-1, 1]) { for (let k = 0; k <= 20; k++) { const t = k / 20, z = -0.95 + t * 1.9, yy = 0.32 + 0.7 * Math.pow((Math.abs(Math.abs(z) - 0.5) / 0.5), 2) * (Math.abs(z) < 0.5 ? 1 : 0.5); B.add(0xc8402e, new THREE.SphereGeometry(0.01, 4, 3), T(sd * 0.1, Math.min(1.0, yy), z)); } }
		for (let k = 0; k < 4; k++) tentacleCurl(B, (k % 2 ? 0.2 : -0.2), 0.0, -0.8 + k * 0.5, 0.6, 0x4a2a4a, k);
	},
	// ---------- 哈斯塔（黄） ----------
	OracleOfDelphi(B, g, r, civ) {   // 山腰神庙与三脚鼎
		B.add(C.stone2, jitter(new THREE.DodecahedronGeometry(0.55, 1), 0.04, 7), T(0, Y - 0.1, -0.45, 0, 0, 0, 1.6, 1.0, 0.8));
		const y1 = steps(B, 2, 1.0, 0.06, MARBLE, 0.1, 0.08);
		for (let k = 0; k < 6; k++) column(B, -0.35 + k * 0.14, y1, 0.32, 0.42, 0.022);
		for (let k = 0; k < 6; k++) column(B, -0.35 + k * 0.14, y1, -0.1, 0.42, 0.022);
		tiledGable(B, 0, 0.11, 0, 0.82, 0.58, y1 + 0.42, 0.16, C.terracotta, { rows: 2, t: 0.022, over: 0.03 });
		gableEnd(B, 0, 0.11, 0, 0.8, y1 + 0.42, 0.16, C.marble, 0.29);
		for (let k = 0; k < 3; k++) { const a = k / 3 * 6.28; B.add(GOLD, new THREE.CylinderGeometry(0.006, 0.008, 0.2, 4), T(0.45 + Math.cos(a) * 0.04, Y + 0.1, 0.5 + Math.sin(a) * 0.04, Math.sin(a) * 0.2, 0, -Math.cos(a) * 0.2)); }
		B.add(GOLD, new THREE.CylinderGeometry(0.06, 0.04, 0.05, 10), T(0.45, Y + 0.22, 0.5));
		B.add({ col: YELLOW, emi: true }, new THREE.SphereGeometry(0.03, 8, 6), T(0.45, Y + 0.27, 0.5));
	},
	Colosseum(B, g, r, civ) {   // 黄幔遮阳的椭圆场（借角斗场的环，再加一层与黄幔）
		const n = 32, RX = 0.86, RZ = 0.74, H = 0.8;
		for (let k = 0; k < n; k++) {
			const a = (k + 0.5) / n * 6.28, x = Math.cos(a) * RX, z = Math.sin(a) * RZ, len = Math.hypot(RX * Math.sin(a), RZ * Math.cos(a)) * 6.28 / n, ry = -a - Math.PI / 2;
			if (k > n * 0.62 && k < n * 0.88) { B.add(ASHLAR[1], new THREE.BoxGeometry(len + 0.006, H * 0.55, 0.07), T(x, Y + H * 0.275, z, 0, ry, 0)); continue; }   // 塌了一截
			B.add(k % 2 ? ASHLAR[0] : ASHLAR[1], new THREE.BoxGeometry(len + 0.006, H, 0.07), T(x, Y + H / 2, z, 0, ry, 0));
			for (const yy of [0.06, 0.3, 0.54]) archWindow(B, x + Math.cos(a) * 0.036, Y + yy, z + Math.sin(a) * 0.036, -a + Math.PI / 2, len * 0.55, 0.16, C.stone_dk);
			if (k % 2 === 0) B.add({ col: k % 4 ? YELLOW : 0xa87a18, ds: true, snow: false }, new THREE.PlaneGeometry(len + 0.02, 0.32), T(x * 0.86, Y + H - 0.04, z * 0.86, 0, ry, 0).multiply(T(0, 0, 0, 0.95, 0, 0)));
		}
		B.add({ col: 0xd8b878 }, new THREE.CylinderGeometry(0.5, 0.5, 0.01, 24), T(0, Y + 0.005, 0, 0, 0, 0, 1, 1, 0.85));
		runeRing(B, 0, Y + 0.012, 0, 0.18);
	},
	BolshoiTheatre(B, g, r, civ) {   // 柱廊剧院，黄幕
		masonryBox(B, 0, Y, -0.1, 1.2, 0.6, 0.75, [0xd8b878, 0xc8a060, 0xe6c890], 241, 0.07);
		for (let k = 0; k < 8; k++) column(B, -0.42 + k * 0.12, Y, 0.34, 0.55, 0.024);
		B.add(C.marble, new THREE.BoxGeometry(1.0, 0.05, 0.2), T(0, Y + 0.575, 0.3));
		B.add(C.marble, ext(new THREE.Shape([new THREE.Vector2(-0.5, 0), new THREE.Vector2(0.5, 0), new THREE.Vector2(0, 0.18)]), 0.04), T(0, Y + 0.6, 0.36));
		statue(B, 0, Y + 0.78, 0.36, 0, C.bronze);
		for (let k = 0; k < 7; k++) B.add({ col: k % 2 ? YELLOW : 0xa87a18, ds: true, snow: false }, new THREE.PlaneGeometry(0.1, 0.4), T(-0.36 + k * 0.12, Y + 0.25, 0.27));
		tiledGable(B, 0, -0.15, 0, 1.24, 0.6, Y + 0.6, 0.18, C.slate, { rows: 2, t: 0.02, over: 0.03, scallop: false });
	},
};
// 摩索拉斯王陵墓顶上的海藻触须（沉睡者）
function tentacles2(B, y) { for (let k = 0; k < 6; k++) { const a = k / 6 * 6.28; tentacleCurl(B, Math.cos(a) * 0.12, y + 0.02, Math.sin(a) * 0.08, 0.5, 0x2f6a70, a); } }
function trees(B, n, r) { for (let k = 0; k < n; k++) { const a = r() * 6.28; F.buttressTree(B, Math.cos(a) * 0.8, PH, Math.sin(a) * 0.72, r, 0.7); } }

// 每座的途径（Wonders.csv 的 Pathway），审核页按途径分组用
export const WONDER_PATH = { IshtarGate: 'yog', GreatLibrary: 'yog', BigBen: 'yog', GreatBath: 'deep', GreatLighthouse: 'deep', StatueOfLiberty: 'deep', Etemenanki: 'ember', TerracottaArmy: 'ember', RuhrValley: 'ember', Stonehenge: 'gaze', UlughBegObservatory: 'gaze', EiffelTower: 'gaze', HangingGardens: 'scale', ChichenItza: 'scale', PanamaCanal: 'scale', Pyramids: 'slumber', MausoleumHalicarnassus: 'slumber', Hermitage: 'slumber', LascauxCave: 'torpor', Petra: 'torpor', OxfordUniversity: 'torpor', TempleOfArtemis: 'wind', MachuPicchu: 'wind', GoldenGateBridge: 'wind', OracleOfDelphi: 'yellow', Colosseum: 'yellow', BolshoiTheatre: 'yellow' };

export function builtWonder(id, { civ = 0x3a6fc8, seed = 401 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed + id.length * 17);
	hexBase(B, 0, MARBLE, seed);
	WONDERS[id](B, g, r, civ);
	for (const s of [-1, 1]) banner(B, s * 0.78, Y + 0.3, 0.42, civ, 2);
	B.into(g);
	return g;
}
