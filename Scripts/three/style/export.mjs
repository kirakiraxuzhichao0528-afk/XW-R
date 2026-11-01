// 画风重做 G-6c：样张件（style/*.mjs 建出来的 THREE.Group）→ 导出用的一份几何 + 效果数据。
// 输出和 lib.mjs 的模型同一个约定，好让 build_style_models.mjs 走原来的 glb → import_prim_models.py → M_XWPrimVC：
//
// | 项 | 约定 |
// | --- | --- |
// | 单位 | 厘米、Y 朝上、门朝 +Z（样张是米，这里 × 100） |
// | 颜色 | COLOR_0 = RGBA 线性：RGB 是样张的显示色转线性；A = 0 自发光、0.5 文明色（RGB 写浅灰，母材质乘文明色）、1 普通 |
// | 动画标记 | uv1 = (能动多少, 种类代码)，种类同 lib.mjs 的 ANIM：草摆、季节色叶子 → foliage；旗与布 → cloth；窗 → window；火苗 → flame；其余发光 → glow |
// | 挂件 | 零件按最近的 userData.piece 归属（kit.mjs 的 piece()），没有的是 body；一次只导一种 |
// | 效果 | 点光源 → ModelFX.json 的 light；光晕不导（UE 里靠自发光 + 泛光） |
import { THREE, mergeGeometries, FOL, FLAMES } from './kit.mjs';

export const CIV = 0xc1f0c1;   // 建模时传给 civ 的占位色：导出时认这个颜色当文明色
const CIV_RGB = [222 / 255, 222 / 255, 216 / 255];
const ANIM = { rigid: 0, foliage: 0.1, cloth: 0.2, window: 0.3, water: 0.4, lava: 0.5, ichor: 0.6, flame: 0.7, glow: 0.8, tentacle: 0.9 };
const lin = c => c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
const hexRGB = h => [((h >> 16) & 255) / 255, ((h >> 8) & 255) / 255, (h & 255) / 255];
const hexStr = h => '#' + h.toString(16).padStart(6, '0');

function pieceOf(o) { for (let p = o; p; p = p.parent) if (p.userData && p.userData.piece) return p.userData.piece; return 'body'; }
function inFlame(o) { for (let p = o; p; p = p.parent) if (FLAMES.includes(p)) return true; return false; }

/** 一个零件网格 → 带 color / uv1 的非索引几何（世界坐标、厘米） */
function convert(o) {
	const ud = o.userData;
	let g = o.geometry.index ? o.geometry.toNonIndexed() : o.geometry.clone();
	for (const k of Object.keys(g.attributes)) if (!['position', 'normal', 'color', 'sway'].includes(k)) g.deleteAttribute(k);
	if (!g.attributes.normal) g.computeVertexNormals();
	g.applyMatrix4(new THREE.Matrix4().makeScale(100, 100, 100).multiply(o.matrixWorld));
	const n = g.attributes.position.count, col = new Float32Array(n * 4), uv = new Float32Array(n * 2);
	let base = ud.fol ? (ud.fol === 'flower' ? (ud.flowerCol ?? 0xffffff) : (FOL[ud.fol]?.[1] ?? FOL[ud.fol]?.[0] ?? 0x4f8a3a)) : (ud.col ?? 0xffffff);
	const civ = base === CIV, emi = !!ud.emi && !civ;
	const rgb = civ ? CIV_RGB : hexRGB(base);
	const vc = g.attributes.color, sway = g.attributes.sway;
	let kind = 'rigid', flex = 0;
	if (inFlame(o)) { kind = 'flame'; flex = 1; }
	else if (ud.win) { kind = 'window'; flex = 1; }
	else if (emi) { kind = 'glow'; flex = 1; }
	else if (sway || ud.fol) { kind = 'foliage'; flex = 0.4; }
	else if (ud.ds) { kind = 'cloth'; flex = 0.6; }
	for (let i = 0; i < n; i++) {
		const m = vc ? [vc.getX(i), vc.getY(i), vc.getZ(i)] : [1, 1, 1];
		col[i * 4] = lin(rgb[0] * m[0]); col[i * 4 + 1] = lin(rgb[1] * m[1]); col[i * 4 + 2] = lin(rgb[2] * m[2]);
		col[i * 4 + 3] = emi ? 0 : civ ? 0.5 : 1;
		uv[i * 2] = sway ? Math.min(1, sway.getX(i)) : flex; uv[i * 2 + 1] = ANIM[kind];
	}
	const out = new THREE.BufferGeometry();
	out.setAttribute('position', g.attributes.position);
	out.setAttribute('normal', g.attributes.normal);
	out.setAttribute('color', new THREE.BufferAttribute(col, 4));
	out.setAttribute('uv1', new THREE.BufferAttribute(uv, 2));
	return out;
}

/** 导出一个样张件里属于 want 这一挂件的部分：{ geometry, fx } ；没有零件返回 null */
export function collect(group, want = 'body') {
	group.updateMatrixWorld(true);
	const parts = [], fx = [], v = new THREE.Vector3();
	group.traverse(o => {
		if (pieceOf(o) !== want) return;
		if (o.isMesh && o.geometry && o.layers.test(new THREE.Layers())) parts.push(convert(o));
		else if (o.isPointLight) {
			o.getWorldPosition(v);
			fx.push({ type: 'light', pos: [v.x * 100, v.y * 100, v.z * 100].map(x => Math.round(x * 10) / 10), color: hexStr(o.color.getHex()), intensity: +(o.userData.base * 2).toFixed(2), radius: Math.round(o.distance * 100), pulse: 0.6 });
		}
	});
	if (!parts.length) return null;
	return { geometry: mergeGeometries(parts, false), fx };
}
