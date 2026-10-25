// UE 那边效果层用的两块网格（2026-10-25 地图美术重做 R-8）：网页里粒子是 Points、特殊着色面是 CircleGeometry，UE 没有现成的，
// 所以导一块圆盘（雾、眼、岩浆池、水池……都铺在它上面，材质按本地坐标算，半径 100 厘米）和一块四方面片（一颗粒子一个实例，
// 材质在世界位置偏移里把它转向镜头、按轨迹挪走，像素按到中心的距离做圆形柔边，同 fx.mjs 的点精灵；2026-10-26 由小八面体换来）。只给 UE 用，预览页不列。
import * as THREE from 'three';

function disc() {
	const g = new THREE.CircleGeometry(100, 72).toNonIndexed();
	g.rotateX(-Math.PI / 2);   // 躺平，法线朝上（three 的 y）
	g.deleteAttribute('uv');
	return g;
}

function quad() {
	const g = new THREE.PlaneGeometry(2, 2).toNonIndexed();   // 角在 (±1, ±1) 厘米；材质按本地坐标认角，躺平免得朝向依赖导入
	g.rotateX(-Math.PI / 2);
	g.deleteAttribute('uv');
	return g;
}

export const FX_MESHES = [
	{ name: 'Prim_FX_Disc', build: disc, react: 'building' },
	{ name: 'Prim_FX_Quad', build: quad, react: 'building' },
];
