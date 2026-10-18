// 彩脊（张掖丹霞）的单个条纹丘包：车削出圆丘、压成椭圆、噪声只在水平方向推拉成不规则，按高度一层层红、橙、黄、米色（条纹是平的岩层）。
// 神迹用 Scatter 摆法每格撒 7 个、互相压着连成一片（WonderLook.csv；美术总纲 A1-08）。
import { THREE, part, place, merge, wobble, rng } from '../lib.mjs';

const BANDS = ['danxia_red', 'danxia_orange', 'danxia_yellow', 'danxia_cream', 'danxia_red', 'danxia_orange', 'danxia_red', 'danxia_yellow'];

function hump(seed, rx, rz, height) {
	const r = rng(seed);
	// 剖面：底部略外鼓、肩部圆、顶上微平
	const pts = [];
	const n = 8;   // 剖面的点正好落在 8 条色带的分界上，每一圈就是一条色带，条纹是平的
	for (let i = 0; i <= n; i++) {
		const t = i / n;
		const w = Math.cos(t * Math.PI * 0.5) ** 0.75;
		pts.push(new THREE.Vector2(Math.max(w, 0.02), t));
	}
	pts.unshift(new THREE.Vector2(0.001, -0.08));
	pts.splice(1, 0, new THREE.Vector2(1.04, -0.08));
	const g = new THREE.LatheGeometry(pts, 11);
	place(g, { sx: rx, sy: height, sz: rz, ry: r() * Math.PI });
	wobble(g, Math.min(rx, rz) * 0.09, 0.05, seed, 0);   // 只推水平方向，不动高度
	const off = Math.floor(r() * 4);
	const band = height / 8;
	return merge([part(g, (c) => BANDS[(Math.max(0, Math.floor(c.y / band)) + off) % BANDS.length])]);
}

export const humpA = { name: 'Prim_Wonder_DanxiaHump_A', build: () => hump(115, 72, 50, 40) };
export const humpB = { name: 'Prim_Wonder_DanxiaHump_B', build: () => hump(116, 56, 40, 30) };
