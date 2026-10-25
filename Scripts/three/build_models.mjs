// three.js 模型库 → glb + 效果数据（低模地图美术 M-1 起；2026-10-25 地图美术重做 R-7 改：走 lib.buildModel，抽出发射点、保留动画标记 UV1）。
// 读 models/index.mjs 的每个模型，建好后缩成米、用 GLTFExporter 存成 ArtGen/three/<名字>.glb（TEXCOORD_1 = 动画标记，lib.mjs 的 ANIM）；
// 再跑 Scripts/import_prim_models.py 导进 /Game/XW/Prim/Meshes（同名的以这里为准，材质用顶点色母材质 M_XWPrimVC）。
// 效果数据（灯、粒子、雾、特殊着色面、低语、发射点、点击反应类别）汇总写进 Content/XW/Data/ModelFX.json，UE 的效果组件按名字读。
// 坐标仍是 three 的（厘米、Y 朝上、门朝 +Z）；UE 那边换算成 (x, z, y)（见 ModelFX.json 的 axes 字段）。
//
// 用法（本机 Node 不在 PATH 上时写全路径，见美术工作流「工具」）：
//   node Scripts/three/build_models.mjs            全部
//   node Scripts/three/build_models.mjs Prim_Yurt  只建这几个（效果数据仍按全部重写）
import './node_three.mjs';
import fs from 'node:fs';
import path from 'node:path';

const THREE = await import('three');
const { GLTFExporter } = await import('./vendor/jsm/exporters/GLTFExporter.js');
const { MODELS } = await import('./models/index.mjs');
const { buildModel } = await import('./lib.mjs');

const ROOT = path.resolve(import.meta.dirname, '..', '..');
const OUT = path.join(ROOT, 'ArtGen', 'three');
fs.mkdirSync(OUT, { recursive: true });

const only = new Set(process.argv.slice(2));
const exporter = new GLTFExporter();
const fxAll = {};
let total = 0;
for (const model of MODELS) {
	const built = buildModel(model);
	const geometry = built.geometry;
	if (built.fx.length || built.emitters.length || built.whisper || built.react !== 'building') {
		fxAll[model.name] = { react: built.react, whisper: built.whisper, fx: built.fx, emitters: built.emitters };
	}
	if (only.size && !only.has(model.name)) { continue; }
	// 动画标记同时写进 TEXCOORD_0：UE 导入时只有 UV1 没有 UV0 会被挪位，而 UV1 又可能被自动生成的光照 UV 盖掉；母材质读第 0 套
	if (geometry.attributes.uv1) { geometry.setAttribute('uv', geometry.attributes.uv1.clone()); }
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
	total += tris;
	console.log(`${model.name.padEnd(34)} ${String(tris).padStart(6)} tris  ${(b.max.x - b.min.x).toFixed(0)} x ${(b.max.z - b.min.z).toFixed(0)} x ${(b.max.y - b.min.y).toFixed(0)} cm (y ${b.min.y.toFixed(0)}..${b.max.y.toFixed(0)})  fx ${built.fx.length} emit ${built.emitters.length}`);
}
const fxFile = path.join(ROOT, 'Content', 'XW', 'Data', 'ModelFX.json');
fs.writeFileSync(fxFile, JSON.stringify({
	about: 'Model effects exported by Scripts/three/build_models.mjs (map art redo R-7). Positions are three.js local cm (Y up, door +Z); UE uses (x, z, y). react: building / tree / water / lava / wonder / field / rock.',
	axes: 'ue = (x, z, y)',
	models: fxAll,
}, null, 1));
console.log(`total ${total | 0} tris; fx for ${Object.keys(fxAll).length} models -> ${path.relative(ROOT, fxFile)}`);
