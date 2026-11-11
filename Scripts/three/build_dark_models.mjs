// C3-9 黑暗奇幻模型 → ArtGen/three/Dark_<名字>.glb + ModelFX.json 里 Dark_* 的效果（用户 2026-11-12：楼整体放大、做进 UE）。
// 件从预览页的排表来（c3_dark.mjs 的 ROWS3、c3_dark2.mjs 的 ROWS5、c3_dark3.mjs 的 ROWS6），约定同 build_style_models.mjs（style/export.mjs）。
// 之后：XW_PRIM_PREFIX=Dark_ 跑 Scripts/import_prim_models.py 只导这一批，再在 MapModels.csv 等表里接上。
//
// 用法（Node 写全路径，见美术工作流）：
//   node Scripts/three/build_dark_models.mjs            全部导出
//   node Scripts/three/build_dark_models.mjs --measure  只量尺寸、不写文件
import './node_three.mjs';
import fs from 'node:fs';
import path from 'node:path';

const THREE = await import('three');
const { GLTFExporter } = await import('./vendor/jsm/exporters/GLTFExporter.js');
const { collect, CIV } = await import('./style/export.mjs');
const { ROWS3 } = await import('./c3_dark.mjs');
const { ROWS5 } = await import('./c3_dark2.mjs');
const { ROWS6 } = await import('./c3_dark3.mjs');
const { fitBuilding, isDarkBuilding, darkName } = await import('./c3_dark_scale.mjs');

const ROOT = path.resolve(import.meta.dirname, '..', '..');
const OUT = path.join(ROOT, 'ArtGen', 'three');
const measure = process.argv.includes('--measure');
fs.mkdirSync(OUT, { recursive: true });

const items = [];
for (const row of [...ROWS3, ...ROWS5, ...ROWS6]) for (const it of row.items) if (!/_(Granary|Library)$/.test(it.id) || !/^D_(Stilt|Monolith|IceHall|Forge|Canopy|Spire)_/.test(it.id)) items.push(it);   // 底座 + 楼的组合只是预览，不导

const exporter = new GLTFExporter();
const fxAll = {};
let total = 0, n = 0;
for (const it of items) {
	const name = darkName(it.id);
	const building = isDarkBuilding(it.id), s = building ? 1.5 : 1;
	const obj = building ? fitBuilding(it.make(CIV)) : it.make(CIV);
	const got = collect(obj, 'body');
	if (!got) { console.log(`${name}: empty`); continue; }
	const geometry = got.geometry;
	geometry.computeBoundingBox();
	const b = geometry.boundingBox, tris = geometry.attributes.position.count / 3;
	const ext = Math.max(-b.min.x, b.max.x, -b.min.z, b.max.z);
	console.log(`${name.padEnd(30)} x${s.toFixed(2)} ${String(tris | 0).padStart(6)} tris  ${(b.max.x - b.min.x).toFixed(0)} x ${(b.max.z - b.min.z).toFixed(0)} x ${(b.max.y - b.min.y).toFixed(0)} cm  reach ${ext.toFixed(0)}  fx ${got.fx.length}`);
	if (measure) continue;
	if (got.fx.length) fxAll[name] = { react: 'building', whisper: null, fx: got.fx, emitters: [] };
	geometry.setAttribute('uv', geometry.attributes.uv1.clone());   // 母材质读 UV0 的动画标记
	const mesh = new THREE.Mesh(geometry, new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 1 }));
	mesh.name = name;
	const root = new THREE.Group();
	root.name = name;
	root.scale.setScalar(0.01);   // 厘米 → 米（glTF）
	root.add(mesh);
	const glb = await exporter.parseAsync(root, { binary: true });
	fs.writeFileSync(path.join(OUT, name + '.glb'), Buffer.from(glb));
	total += tris; n++;
}
if (!measure) {
	const fxFile = path.join(ROOT, 'Content', 'XW', 'Data', 'ModelFX.json');
	const doc = JSON.parse(fs.readFileSync(fxFile, 'utf8'));
	for (const k of Object.keys(doc.models)) if (k.startsWith('Dark_')) delete doc.models[k];
	Object.assign(doc.models, fxAll);
	fs.writeFileSync(fxFile, JSON.stringify(doc, null, 1));
	console.log(`${n} models, ${total | 0} tris; fx for ${Object.keys(fxAll).length} Dark_ models -> ${path.relative(ROOT, fxFile)}`);
}
