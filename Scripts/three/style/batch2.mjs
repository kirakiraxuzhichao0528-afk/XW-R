// 画风重做 · 第 2 批（DevDocs/5-Flow/Plans/方案草稿/画风重做-第2至9批.md）：角斗场、使节区。内城的地形变体与领地格两栋在 build.mjs（cityCenter 的 biome / domain）。
// 规矩同 build.mjs：一格一座主体、占格子大部分；升级是同一座变高、更细、更华丽；人类的东西规整不歪。原点在格子顶面中心，+Z 朝镜头，米。
import { THREE, C, T, Batch, jitter, rng, halo, plight } from './kit.mjs';
import {
	PH, GOLD, shade, masonryBox, masonryDrum, tiledGable, gableEnd, coneRoof, finial, archWindow, column, stair, brazier, banner, candles, hexBase,
	STONE, MARBLE, ASHLAR, eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles,
} from './build.mjs';

const SAND = 0xd8b878, SAND_DK = 0xb8945a, BLOOD = 0x7a1420;

// 椭圆环上的一圈：每段一块，pts 回调给 (x, z, 段长, 段的朝向 ry, 朝外的 ry, 角度)
function ring(rx, rz, n, a0, a1, fn) {
	for (let k = 0; k < n; k++) {
		const a = a0 + (a1 - a0) * (k + 0.5) / n, x = Math.cos(a) * rx, z = Math.sin(a) * rz;
		const len = Math.hypot(rx * Math.sin(a), rz * Math.cos(a)) * (a1 - a0) / n;
		fn(x, z, len, -a - Math.PI / 2, -a + Math.PI / 2, a, k);
	}
}

// ---------- 角斗场 Arena ----------
// 1 档 沙地斗场：下沉的圆沙坑、三层木看台围大半圈（正面留口）、门口两根骨柱顶骷髅、坑心血色符文圈与拴人的木桩、火把
// 2 档 比武场：同一座长成石砌两层拱廊的椭圆斗场，正门是一张巨大的骷髅脸（眼窗发红光）、门柱缠触须，墙头一圈红旗、半边红色遮阳篷
export function arena({ tier = 1, civ = 0x3a6fc8, seed = 101 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, tier >= 2 ? ASHLAR : STONE, seed);
	const y = PH + 0.006, oz = -0.04;
	// 沙坑与坑心
	B.add({ col: SAND }, new THREE.CylinderGeometry(0.46, 0.46, 0.012, 28), T(0, y + 0.006, oz, 0, 0, 0, 1, 1, 0.86));
	for (let k = 0; k < 18; k++) B.add({ col: SAND_DK }, new THREE.SphereGeometry(0.02 + r() * 0.02, 6, 3, 0, 6.28, 0, Math.PI / 2), T((r() - .5) * 0.7, y + 0.012, oz + (r() - .5) * 0.5, 0, 0, 0, 1, 0.3, 1));
	runeRing(B, 0, y + 0.014, oz, 0.16);
	B.add({ col: BLOOD, snow: false }, new THREE.CylinderGeometry(0.1, 0.1, 0.003, 14), T(0.04, y + 0.014, oz + 0.03, 0, 0, 0, 1, 1, 0.7));
	B.add(C.wood_dk, new THREE.CylinderGeometry(0.014, 0.018, 0.2, 6), T(0, y + 0.1, oz));
	for (let k = 0; k < 6; k++) B.add(0x4a4a50, new THREE.TorusGeometry(0.01, 0.003, 3, 8), T(0.012, y + 0.16 - k * 0.018, oz + 0.004, 0, k % 2 ? Math.PI / 2 : 0, 0));
	if (tier < 2) {
		// 三层木看台，正面（+Z）留 70° 的口
		for (let s = 0; s < 3; s++) {
			const rx = 0.6 + s * 0.11, rz = 0.52 + s * 0.1, hh = 0.07 + s * 0.07;
			ring(rx, rz, 22, Math.PI / 2 + 0.62, Math.PI / 2 + 6.28 - 0.62, (x, z, len, ry) => {
				B.add(s % 2 ? C.wood : C.wood_lt, new THREE.BoxGeometry(len + 0.004, hh, 0.1), T(x, y + hh / 2, oz + z, 0, ry, 0));
			});
		}
		ring(0.84, 0.74, 10, Math.PI / 2 + 0.7, Math.PI / 2 + 6.28 - 0.7, (x, z, len, ry, out, a, k) => {
			B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, 0.42, 5), T(x, y + 0.21, oz + z));
			if (k % 2 === 0) B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.08, 0.06), T(x + Math.cos(a + Math.PI / 2) * 0.04, y + 0.38, oz + z + Math.sin(a + Math.PI / 2) * 0.04, 0, ry, 0));
		});
		// 正门两根骨柱，顶上骷髅，中间挂红布
		for (const s of [-1, 1]) {
			const x = s * 0.22, z = oz + 0.62;
			B.add(C.bone, jitter(new THREE.CylinderGeometry(0.03, 0.045, 0.42, 6, 3), 0.008, s), T(x, y + 0.21, z));
			for (let k = 0; k < 3; k++) B.add(C.bone, new THREE.TorusGeometry(0.045, 0.012, 4, 10), T(x, y + 0.08 + k * 0.12, z, Math.PI / 2, 0, 0));
			skull(B, x, y + 0.47, z, 0, 1.2);
			brazier(B, g, x + s * 0.12, y, z + 0.05, 1.1);
		}
		B.add({ col: C.occult, ds: true, snow: false }, new THREE.PlaneGeometry(0.4, 0.12), T(0, y + 0.36, oz + 0.62, 0, 0, 0));
		cultBanner(B, -0.62, y, 0.48, 0.5); cultBanner(B, 0.62, y, 0.48, 0.5);
	} else {
		// 内圈三级石座
		for (let s = 0; s < 3; s++) ring(0.56 + s * 0.08, 0.48 + s * 0.07, 26, 0, 6.28, (x, z, len, ry) => {
			if (Math.abs(Math.atan2(z, x) - Math.PI / 2) < 0.28) return;
			B.add(s % 2 ? C.stone3 : C.marble, new THREE.BoxGeometry(len + 0.004, 0.06 + s * 0.06, 0.08), T(x, y + 0.03 + s * 0.03, oz + z, 0, ry, 0));
		});
		// 外墙：两层拱廊
		const RX = 0.84, RZ = 0.72, H = 0.58;
		ring(RX, RZ, 30, 0, 6.28, (x, z, len, ry, out, a, k) => {
			if (Math.abs(a - Math.PI / 2) < 0.24) return;   // 正门
			B.add(k % 2 ? ASHLAR[0] : ASHLAR[1], new THREE.BoxGeometry(len + 0.006, H, 0.07), T(x, y + H / 2, oz + z, 0, ry, 0));
			const nx = Math.cos(a) * 0.036, nz = Math.sin(a) * 0.036;
			for (const [yy, hh] of [[0.06, 0.2], [0.32, 0.17]]) archWindow(B, x + nx, y + yy, oz + z + nz, out, len * 0.55, hh, C.stone_dk);
			B.add(C.stone3, new THREE.BoxGeometry(len + 0.01, 0.025, 0.09), T(x, y + 0.29, oz + z, 0, ry, 0));
			if (k % 3 === 0) { B.add(C.wood_dk, new THREE.CylinderGeometry(0.005, 0.005, 0.2, 4), T(x, y + H + 0.1, oz + z)); B.add({ col: k % 2 ? civ : C.occult, ds: true, snow: false }, new THREE.PlaneGeometry(0.07, 0.05), T(x + Math.cos(a + Math.PI / 2) * 0.035, y + H + 0.17, oz + z + Math.sin(a + Math.PI / 2) * 0.035, 0, ry, 0)); }
		});
		ring(RX, RZ, 30, 0, 6.28, (x, z, len, ry, out, a) => { if (Math.abs(a - Math.PI / 2) < 0.24) return; B.add(C.stone3, new THREE.BoxGeometry(len + 0.012, 0.03, 0.09), T(x, y + H + 0.015, oz + z, 0, ry, 0)); });
		// 后半圈红色遮阳篷（斜拉进场内）
		ring(RX - 0.08, RZ - 0.07, 14, Math.PI + 0.2, 2 * Math.PI - 0.2, (x, z, len, ry, out, a, k) => {
			B.add({ col: k % 2 ? C.occult : shade(C.occult, 0.8), ds: true, snow: false }, new THREE.PlaneGeometry(len + 0.01, 0.2), T(x, y + H - 0.04, oz + z, 0, ry, 0).multiply(T(0, 0, 0, 0.9, 0, 0)));
		});
		// 正门：巨大骷髅脸，眼窗红光，门柱缠触须
		const gz = oz + RZ + 0.02;
		B.add(C.bone, new THREE.SphereGeometry(0.2, 16, 12), T(0, y + 0.42, gz, 0, 0, 0, 1.15, 1, 0.55));
		B.add(C.bone, new THREE.BoxGeometry(0.28, 0.16, 0.12), T(0, y + 0.22, gz));
		for (let k = 0; k < 6; k++) B.add(C.cream, new THREE.BoxGeometry(0.03, 0.06, 0.03), T(-0.1 + k * 0.04, y + 0.15, gz + 0.06));
		for (const s of [-1, 1]) {
			B.add(C.ink, new THREE.SphereGeometry(0.055, 10, 8), T(s * 0.08, y + 0.45, gz + 0.08, 0, 0, 0, 1, 0.8, 0.5));
			B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.02, 8, 6), T(s * 0.08, y + 0.45, gz + 0.11));
			const h = halo(C.red_glow, 0.4, 'eye'); h.position.set(s * 0.08, y + 0.45, gz + 0.12); g.add(h);
			column(B, s * 0.2, y, gz + 0.03, 0.46, 0.022, C.stone3); tentacleSpiral(B, s * 0.2, y, gz + 0.03, 0.03, 0.46, 1.8, C.stone_dk, 0.012);
			brazier(B, g, s * 0.32, y, gz + 0.1, 1.2);
		}
		B.add(C.ink, new THREE.BoxGeometry(0.06, 0.04, 0.02), T(0, y + 0.36, gz + 0.1));
		B.add(C.ink2, new THREE.BoxGeometry(0.16, 0.16, 0.02), T(0, y + 0.08, gz + 0.065));
		for (const s of [-1, 1]) tentacleCurl(B, s * 0.12, y + 0.62, gz, 0.7, C.stone_dk, s > 0 ? Math.PI : 0);
	}
	B.into(g);
	return g;
}

// ---------- 使节区 EnvoyQuarter ----------
// 0 档（区域刚建）：迎宾大帐——条纹大帐篷、门前一张长桌与红烛，周围一圈各色旗
// 1 档 使馆：方石两层宅邸、石板四坡顶、中间一座钟楼；正面一排各国的旗（各色），门口一对触须狮守门、门环是一只眼
const NATION_COLS = [0x3a6fc8, 0x3f9a52, 0xd8a23a, 0x8a4ab0, 0x2f8f9c, 0xc8642a];
export function envoy({ tier = 0, civ = 0x3a6fc8, seed = 111 } = {}) {
	const g = new THREE.Group(), B = new Batch(), r = rng(seed);
	hexBase(B, 0, tier >= 1 ? MARBLE : STONE, seed);
	const y = PH + 0.006;
	if (tier < 1) {
		const R0 = 0.42, h = 0.24, cz = -0.08;
		for (let k = 0; k < 16; k++) { const a = k / 16 * 6.28; B.add({ col: k % 2 ? C.cream : C.occult, ds: true }, new THREE.PlaneGeometry(2 * R0 * Math.sin(Math.PI / 16) + 0.004, h), T(Math.cos(a) * R0, y + h / 2, cz + Math.sin(a) * R0, 0, -a + Math.PI / 2, 0)); }
		B.add({ col: C.cream, ds: true }, new THREE.ConeGeometry(R0 + 0.06, 0.3, 16, 1, true), T(0, y + h + 0.15, cz));
		for (let k = 0; k < 8; k++) { const a = k / 8 * 6.28; B.add(C.occult, new THREE.BoxGeometry(0.012, 0.31, 0.01), T(Math.cos(a) * (R0 / 2 + 0.03), y + h + 0.15, cz + Math.sin(a) * (R0 / 2 + 0.03), Math.sin(a) * 0.95, 0, -Math.cos(a) * 0.95)); }
		B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.008, 0.26, 4), T(0, y + h + 0.38, cz));
		B.add({ col: civ, ds: true, snow: false }, new THREE.PlaneGeometry(0.1, 0.06), T(0.05, y + h + 0.47, cz));
		B.add(C.ink2, new THREE.BoxGeometry(0.14, 0.18, 0.01), T(0, y + 0.09, cz + R0 + 0.002));
		B.add({ col: C.occult, ds: true }, new THREE.PlaneGeometry(0.24, 0.16), T(0, y + 0.22, cz + R0 + 0.07, -1.0, 0, 0));
		B.add(C.wood, new THREE.BoxGeometry(0.36, 0.02, 0.1), T(0, y + 0.08, cz + R0 + 0.2));
		for (const s of [-1, 1]) B.add(C.wood_dk, new THREE.BoxGeometry(0.02, 0.07, 0.08), T(s * 0.15, y + 0.035, cz + R0 + 0.2));
		redCandles(B, g, 0, y + 0.09, cz + R0 + 0.2, 5, r, 0.8);
		eyeSigil(B, g, 0, y + 0.2, cz + R0 + 0.008, 0, 0.45);
		for (let k = 0; k < 7; k++) {
			const a = Math.PI / 2 + 0.75 + k / 6 * (6.28 - 1.5), x = Math.cos(a) * 0.78, z = cz + Math.sin(a) * 0.7;
			B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.008, 0.4, 4), T(x, y + 0.2, z));
			B.add({ col: NATION_COLS[k % NATION_COLS.length], ds: true, snow: false }, new THREE.PlaneGeometry(0.08, 0.06), T(x + 0.04, y + 0.36, z));
		}
		candles(B, g, -0.35, y, cz + R0 + 0.15, 4, r, 1);
	} else {
		const w = 0.9, d = 0.56, H = 0.4, cz = -0.16, fz = cz + d / 2;
		masonryBox(B, 0, y, cz, w + 0.08, 0.06, d + 0.08, ASHLAR, seed, 0.04);
		const y1 = y + 0.06;
		masonryBox(B, 0, y1, cz, w, H, d, ASHLAR, seed + 3, 0.06);
		B.add(C.marble, new THREE.BoxGeometry(w + 0.02, 0.02, d + 0.02), T(0, y1 + H * 0.5, cz));
		for (const yy of [0.06, 0.26]) for (let k = 0; k < 6; k++) { const x = -0.375 + k * 0.15; if (yy < 0.1 && Math.abs(x) < 0.1) continue; archWindow(B, x, y1 + yy, fz + 0.004, 0, 0.05, 0.11, C.wood_dk); }
		tiledGable(B, 0, cz, 0, w + 0.06, d + 0.06, y1 + H, 0.24, C.slate, { rows: 3, t: 0.026, over: 0.04, ridge: C.stone_dk });
		for (const s of [-1, 1]) gableEnd(B, 0, cz, s > 0 ? 0 : Math.PI, w + 0.04, y1 + H, 0.24, ASHLAR[0], (d + 0.06) / 2 - 0.01);
		// 钟楼
		masonryBox(B, 0, y1 + H, cz, 0.18, 0.36, 0.18, ASHLAR, seed + 9, 0.05);
		for (const [ry, dx, dz] of [[0, 0, 0.092], [Math.PI / 2, 0.092, 0], [Math.PI, 0, -0.092], [-Math.PI / 2, -0.092, 0]]) archWindow(B, dx, y1 + H + 0.2, cz + dz, ry, 0.06, 0.12, GOLD);
		B.add(0x8a6a2a, new THREE.CylinderGeometry(0.03, 0.045, 0.06, 10), T(0, y1 + H + 0.24, cz));
		coneRoof(B, 0, y1 + H + 0.36, cz, 0.13, 0.26, C.slate, 4);
		finial(B, 0, y1 + H + 0.62, cz, 1);
		eyeSigil(B, g, 0, y1 + H + 0.12, cz + 0.092, 0, 0.5);
		// 门廊、门环眼
		for (const s of [-1, 1]) column(B, s * 0.08, y1, fz + 0.08, 0.24, 0.016);
		B.add(C.marble, new THREE.BoxGeometry(0.24, 0.025, 0.12), T(0, y1 + 0.25, fz + 0.06));
		B.add(C.ink2, new THREE.BoxGeometry(0.1, 0.18, 0.01), T(0, y1 + 0.09, fz + 0.004));
		eyeSigil(B, g, 0, y1 + 0.13, fz + 0.012, 0, 0.3);
		stair(B, 0, y, fz + 0.2, 0.26, 2, 0.03, 0.05, C.marble);
		// 一排各国旗
		for (let k = 0; k < 6; k++) {
			const x = -0.5 + k * 0.2 + (k >= 3 ? 0 : 0), z = fz + 0.36;
			if (Math.abs(x) < 0.12) continue;
			B.add(C.wood_dk, new THREE.CylinderGeometry(0.006, 0.008, 0.5, 4), T(x, y + 0.25, z));
			finial(B, x, y + 0.5, z, 0.4);
			B.add({ col: k === 2 ? civ : NATION_COLS[k], ds: true, snow: false }, new THREE.PlaneGeometry(0.1, 0.07), T(x + 0.05, y + 0.43, z));
		}
		// 触须狮守门
		for (const s of [-1, 1]) {
			const x = s * 0.2, z = fz + 0.2;
			B.add(C.stone3, new THREE.BoxGeometry(0.1, 0.05, 0.14), T(x, y + 0.025, z));
			B.add(C.stone2, new THREE.BoxGeometry(0.06, 0.07, 0.11), T(x, y + 0.085, z));
			B.add(C.stone2, new THREE.SphereGeometry(0.035, 10, 8), T(x, y + 0.14, z + 0.04));
			for (let k = 0; k < 5; k++) tentacleCurl(B, x + (k - 2) * 0.012, y + 0.15, z + 0.02, 0.22, C.stone_dk, k * 1.2);
			B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.006, 6, 4), T(x + 0.012, y + 0.15, z + 0.072));
		}
		cultBanner(B, -0.68, y, 0.42, 0.55); cultBanner(B, 0.68, y, 0.42, 0.55);
		const l = plight(0xffc070, 0.5, 2); l.position.set(0, y1 + H + 0.24, cz + 0.2); g.add(l);
	}
	B.into(g);
	return g;
}
