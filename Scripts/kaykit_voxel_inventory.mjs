import {registerHooks} from 'node:module';
import {pathToFileURL} from 'node:url';
import fs from 'node:fs';
import path from 'node:path';
const root=path.resolve(import.meta.dirname,'..');
registerHooks({resolve(specifier,context,next){if(specifier==='three')return {url:pathToFileURL(path.join(root,'kaykit-voxel-lab/dist/vendor/build/three.module.js')).href,shortCircuit:true};return next(specifier,context)}});
const T=await import('three');
T.TextureLoader.prototype.load=function(){return new T.Texture()};
const {FBXLoader}=await import('../kaykit-voxel-lab/dist/vendor/jsm/loaders/FBXLoader.js');
const source=path.join(root,'RawAssets/KayKit-MedievalHexagon');
const files=fs.readdirSync(path.join(source,'Models'),{recursive:true}).filter(x=>x.endsWith('.fbx')).sort();
const entries=[];
for(const file of files){try{const b=fs.readFileSync(path.join(source,'Models',file));const model=new FBXLoader().parse(b.buffer.slice(b.byteOffset,b.byteOffset+b.byteLength),'');model.updateMatrixWorld(true);let meshes=0,skinned=0,triangles=0,missingUV=0;model.traverse(o=>{if(o.isMesh){meshes++;if(o.isSkinnedMesh)skinned++;triangles+=(o.geometry.index?.count??o.geometry.attributes.position.count)/3;if(!o.geometry.attributes.uv)missingUV++}});const bounds=new T.Box3().setFromObject(model);entries.push({file,meshes,skinned,animations:model.animations.length,triangles,missingUV,min:bounds.min.toArray(),max:bounds.max.toArray()})}catch(e){entries.push({file,error:e.message})}}
fs.mkdirSync(path.join(root,'Saved/KayKitVoxel'),{recursive:true});fs.writeFileSync(path.join(root,'Saved/KayKitVoxel/inventory.json'),JSON.stringify(entries,null,2));console.log(JSON.stringify({count:entries.length,errors:entries.filter(x=>x.error),animated:entries.filter(x=>x.animations||x.skinned),missingUV:entries.filter(x=>x.missingUV),base:entries.find(x=>x.file.replaceAll('\\','/')==='tiles/base/hex_grass.fbx')},null,2));
