// 理性之树与天空屏障 → glb + 树根中线（第一版落地 L9d）。生成代码在 reason_tree.mjs（照样张 RawAssets/UIProto/tree.html 第 3 版）。
// 写 ArtGen/three/Reason_*.glb（单位米，glTF 原样；不像 build_models.mjs 那样从厘米缩），
// 树根中线写 Content/XW/Data/ReasonRoots.json（UE 厘米：X = three x、Y = three z；Lift = 离地高度、R = 半径），UE 建图时按地块顶面定高再生成管子。
// 再跑 Scripts/import_reason_tree.py 导进 /Game/XW/Reason。
//
// 用法（本机 Node 不在 PATH 上时写全路径，见美术工作流「工具」）：
//   node Scripts/three/build_reason.mjs
import './node_three.mjs';
import fs from 'node:fs';
import path from 'node:path';

const THREE = await import('three');
const { GLTFExporter } = await import('./vendor/jsm/exporters/GLTFExporter.js');
const { buildReason } = await import('./reason_tree.mjs');

const ROOT = path.resolve(import.meta.dirname, '..', '..');
const OUT = path.join(ROOT, 'ArtGen', 'three');
fs.mkdirSync(OUT, { recursive: true });

const built = buildReason();
const exporter = new GLTFExporter();
const parts = { Reason_Tree: built.tree, Reason_Leaves: built.leaves, Reason_Fall: built.fall, Reason_Rays: built.rays, Reason_Mist: built.mist, Reason_Sky: built.sky, Reason_Star: built.star };
for (const [name, geometry] of Object.entries(parts)) {
	geometry.computeBoundingBox();
	const b = geometry.boundingBox;
	const mesh = new THREE.Mesh(geometry, new THREE.MeshBasicMaterial());
	mesh.name = name;
	const root = new THREE.Group();
	root.name = name;
	root.add(mesh);
	const glb = await exporter.parseAsync(root, { binary: true });
	fs.writeFileSync(path.join(OUT, name + '.glb'), Buffer.from(glb));
	const tris = geometry.index ? geometry.index.count / 3 : geometry.attributes.position.count / 3;
	console.log(`${name.padEnd(14)} ${String(geometry.attributes.position.count).padStart(7)} verts ${String(tris | 0).padStart(7)} tris  ${(b.max.x - b.min.x).toFixed(0)} x ${(b.max.z - b.min.z).toFixed(0)} x ${(b.max.y - b.min.y).toFixed(0)} m (y ${b.min.y.toFixed(0)}..${b.max.y.toFixed(0)})`);
}

const rootsFile = path.join(ROOT, 'Content', 'XW', 'Data', 'ReasonRoots.json');
const cm = (v) => Math.round(v * 1000) / 10;
fs.writeFileSync(rootsFile, JSON.stringify({
	about: 'Reason tree roots exported by Scripts/three/build_reason.mjs (first release L9d). UE cm relative to the tree base: [X, Y, Lift, Radius]; Z comes from tile tops at build time.',
	roots: built.roots.map((r) => ({ seed: Math.round(r.seed * 1e6) / 1e6, points: r.points.map(([x, z, lift, rad]) => [cm(x), cm(z), cm(lift), cm(rad)]) })),
}, null, 1));
console.log(`leaves ${built.counts.leaves}, falling ${built.counts.falling}, sky segments ${built.counts.skySegments}, roots ${built.roots.length} -> ${path.relative(ROOT, rootsFile)}`);
