// C3-9 黑暗奇幻：导出名与楼的放大（用户 2026-11-12 定甲：楼整体放大到约 1.5 倍，主体占格子大部分）。
// 预览页（c3_buildings.html）和导出（build_dark_models.mjs）都用 fitBuilding，两边看到的一样大。
//
// 做法：整栋按 BUILDING_SCALE 放大；放大后水平方向伸到 EDGE0 以外的顶点（门前的蜡烛、旗、台阶边这类零碎）往格心软压，
// 最远不超过 EDGE1（格子内切 1 米、外接 1.155 米），免得一栋楼的零碎压到邻格。主体在 EDGE0 以内，原样放大、不变形。
// 改良、底座、地形、残骸不放大（底座已按格子做满，改良按格子铺）。
import { THREE } from './style/kit.mjs';

export const BUILDING_SCALE = 1.5, EDGE0 = 0.92, EDGE1 = 1.1;
// 预览排表的 id → 导出的模型名（/Game/XW/Prim/Meshes/<名字>）
export const darkName = id => 'Dark_' + id.replace(/^D_/, '');
const BUILDINGS = new Set(['Granary', 'GrainTower', 'Monument', 'Shrine', 'GrandTemple', 'Smithy', 'Forgeworks', 'SteamForge', 'Barracks', 'KnightsHall', 'MusketHall',
	'Library', 'SageAcademy', 'PrintingHouse', 'LeafSeeker', 'LeafAltar', 'ForestRetreat', 'Market', 'GuildHall', 'Exchange', 'Dockyard', 'SteamDock',
	'SandArena', 'GrandArena', 'BardStage', 'GrandTheater', 'QuakeTower', 'VolcanoWatch', 'Embassy', 'SkyTower', 'LordsCastle', 'Palace']);
export const isDarkBuilding = id => BUILDINGS.has(id.replace(/^D_/, ''));

const soft = r => r <= EDGE0 ? r : EDGE0 + (EDGE1 - EDGE0) * Math.tanh((r - EDGE0) / (EDGE1 - EDGE0));
function warp(v) {   // v：楼自己坐标里的点（已放大），只动水平方向
	const r = Math.hypot(v.x, v.z);
	if (r > EDGE0) { const k = soft(r) / r; v.x *= k; v.z *= k; }
	return v;
}
/** 把一栋楼（make() 返回的 Group）就地放大并收进格子；返回同一个 Group */
export function fitBuilding(g, s = BUILDING_SCALE) {
	g.updateMatrixWorld(true);
	const inv = new THREE.Matrix4().copy(g.matrixWorld).invert(), m = new THREE.Matrix4(), v = new THREE.Vector3();
	const meshes = [], others = [];
	g.traverse(o => { if (o === g) return; if (o.isMesh && o.geometry) meshes.push(o); else if (o.isSprite || o.isLight) others.push(o); });
	const S = new THREE.Matrix4().makeScale(s, s, s);
	for (const o of meshes) {
		// 几何烘进楼自己的坐标、放大、软压，再挂回楼下面（原来的父子关系与变换清掉）
		m.copy(inv).multiply(o.matrixWorld).premultiply(S);
		const geo = o.geometry.clone();
		geo.applyMatrix4(m);
		const p = geo.attributes.position;
		for (let i = 0; i < p.count; i++) { warp(v.fromBufferAttribute(p, i)); p.setXYZ(i, v.x, v.y, v.z); }
		p.needsUpdate = true; geo.computeBoundingBox(); geo.computeBoundingSphere();
		o.geometry = geo;
		o.parent.remove(o); o.position.set(0, 0, 0); o.rotation.set(0, 0, 0); o.scale.set(1, 1, 1); g.add(o);
	}
	for (const o of others) {
		o.updateMatrixWorld(true);
		v.setFromMatrixPosition(o.matrixWorld).applyMatrix4(inv).multiplyScalar(s); warp(v);
		o.parent.remove(o); o.position.copy(v); g.add(o);
		if (o.isSprite) o.scale.multiplyScalar(s);
		if (o.isLight) o.distance *= s;
	}
	g.updateMatrixWorld(true);
	return g;
}
