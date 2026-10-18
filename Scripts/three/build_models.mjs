// three.js 模型库 → glb（计划 DevDocs/5-Flow/Plans/低模地图美术.md M-1）。
// 读 models/index.mjs 的每个模型，建好后缩成米、用 GLTFExporter 存成 ArtGen/three/<名字>.glb；
// 再跑 Scripts/import_prim_models.py 导进 /Game/XW/Prim/Meshes（同名的以这里为准，材质用顶点色母材质 M_XWPrimVC）。
//
// 用法（本机 Node 不在 PATH 上时写全路径，见美术工作流「工具」）：
//   node Scripts/three/build_models.mjs            全部
//   node Scripts/three/build_models.mjs Prim_Yurt  只建这几个
import './node_three.mjs';
import fs from 'node:fs';
import path from 'node:path';

const THREE = await import('three');
const { GLTFExporter } = await import('./vendor/jsm/exporters/GLTFExporter.js');
const { MODELS } = await import('./models/index.mjs');

const ROOT = path.resolve(import.meta.dirname, '..', '..');
const OUT = path.join(ROOT, 'ArtGen', 'three');
fs.mkdirSync(OUT, { recursive: true });

const only = new Set(process.argv.slice(2));
const exporter = new GLTFExporter();
for (const model of MODELS) {
	if (only.size && !only.has(model.name)) { continue; }
	const geometry = model.build();
	geometry.computeBoundingBox();
	const b = geometry.boundingBox;
	const mesh = new THREE.Mesh(geometry, new THREE.MeshStandardMaterial({ vertexColors: true, flatShading: true, roughness: 1 }));
	mesh.name = model.name;
	const root = new THREE.Group();
	root.name = model.name;
	root.scale.setScalar(0.01);   // 厘米 → 米（glTF）
	root.add(mesh);
	const glb = await exporter.parseAsync(root, { binary: true });
	fs.writeFileSync(path.join(OUT, model.name + '.glb'), Buffer.from(glb));
	const tris = geometry.attributes.position.count / 3;
	console.log(`${model.name.padEnd(28)} ${String(tris).padStart(5)} tris  ${(b.max.x - b.min.x).toFixed(0)} x ${(b.max.z - b.min.z).toFixed(0)} x ${(b.max.y - b.min.y).toFixed(0)} cm (y ${b.min.y.toFixed(0)}..${b.max.y.toFixed(0)})`);
}
