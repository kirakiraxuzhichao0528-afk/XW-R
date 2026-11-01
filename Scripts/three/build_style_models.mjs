// 画风重做 G-6c：样张件（style/registry.mjs）→ ArtGen/three/<名字>.glb + ModelFX.json 里 Lamb_* 的效果。
// 之后照旧跑 Scripts/import_prim_models.py 导进 /Game/XW/Prim/Meshes（材质 M_XWPrimVC）。约定见 style/export.mjs。
//
// 用法（本机 Node 不在 PATH 上时写全路径，见美术工作流「工具」）：
//   node Scripts/three/build_style_models.mjs                  全部
//   node Scripts/three/build_style_models.mjs Lamb_Campus_T1   只建这几个（效果数据仍按全部重写 Lamb_* 那部分）
import './node_three.mjs';
import fs from 'node:fs';
import path from 'node:path';

const THREE = await import('three');
const { GLTFExporter } = await import('./vendor/jsm/exporters/GLTFExporter.js');
const { STYLE_MODELS } = await import('./style/registry.mjs');
const { collect, CIV } = await import('./style/export.mjs');

const ROOT = path.resolve(import.meta.dirname, '..', '..');
const OUT = path.join(ROOT, 'ArtGen', 'three');
fs.mkdirSync(OUT, { recursive: true });

const only = new Set(process.argv.slice(2));
const exporter = new GLTFExporter();
const fxAll = {};
let total = 0, n = 0;
for (const model of STYLE_MODELS) {
	const got = collect(model.make(CIV), model.piece);
	if (!got) { console.log(`${model.name}: nothing in piece '${model.piece}'`); continue; }
	if (got.fx.length) fxAll[model.name] = { react: 'building', whisper: null, fx: got.fx, emitters: [] };
	if (only.size && !only.has(model.name)) continue;
	const geometry = got.geometry;
	geometry.setAttribute('uv', geometry.attributes.uv1.clone());   // 同 build_models.mjs：母材质读 UV0 的动画标记
	geometry.computeBoundingBox();
	const b = geometry.boundingBox;
	const mesh = new THREE.Mesh(geometry, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1 }));
	mesh.name = model.name;
	const root = new THREE.Group();
	root.name = model.name;
	root.scale.setScalar(0.01);   // 厘米 → 米（glTF）
	root.add(mesh);
	const glb = await exporter.parseAsync(root, { binary: true });
	fs.writeFileSync(path.join(OUT, model.name + '.glb'), Buffer.from(glb));
	const tris = geometry.attributes.position.count / 3;
	total += tris; n++;
	console.log(`${model.name.padEnd(34)} ${String(tris).padStart(6)} tris  ${(b.max.x - b.min.x).toFixed(0)} x ${(b.max.z - b.min.z).toFixed(0)} x ${(b.max.y - b.min.y).toFixed(0)} cm  fx ${got.fx.length}`);
}
// 效果数据：只换 Lamb_* 那部分，旧模型的条目等 G-9 删旧模型时一起删
const fxFile = path.join(ROOT, 'Content', 'XW', 'Data', 'ModelFX.json');
const doc = JSON.parse(fs.readFileSync(fxFile, 'utf8'));
for (const k of Object.keys(doc.models)) if (k.startsWith('Lamb_')) delete doc.models[k];
Object.assign(doc.models, fxAll);
fs.writeFileSync(fxFile, JSON.stringify(doc, null, 1));
console.log(`${n} models, ${total | 0} tris; fx for ${Object.keys(fxAll).length} Lamb_ models -> ${path.relative(ROOT, fxFile)}`);
