// UE 那边效果层用的两块网格（2026-10-25 地图美术重做 R-8）：网页里粒子是 Points、特殊着色面是 CircleGeometry，UE 没有现成的，
// 所以导一块圆盘（雾、眼、岩浆池、水池……都铺在它上面，材质按本地坐标算，半径 100 厘米）和一粒小晶体（一颗粒子一个实例，
// 轨迹在材质的世界位置偏移里算，同 fx.mjs 的粒子顶点着色器）。只给 UE 用，预览页不列。
import * as THREE from 'three';

function disc() {
	const g = new THREE.CircleGeometry(100, 72).toNonIndexed();
	g.rotateX(-Math.PI / 2);   // 躺平，法线朝上（three 的 y）
	g.deleteAttribute('uv');
	return g;
}

function spark() {
	const g = new THREE.OctahedronGeometry(1, 0).toNonIndexed();   // 半径 1 厘米，实例缩放 = 粒子大小
	g.deleteAttribute('uv');
	return g;
}

export const FX_MESHES = [
	{ name: 'Prim_FX_Disc', build: disc, react: 'building' },
	{ name: 'Prim_FX_Spark', build: spark, react: 'building' },
];
