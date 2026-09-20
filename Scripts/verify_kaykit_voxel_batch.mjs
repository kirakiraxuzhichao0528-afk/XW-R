import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import validator from '../Saved/KayKitVoxel/validator/package/index.js';
const root=path.resolve(import.meta.dirname,'..'),out=path.join(root,'RawAssets/体素化版KayKit'),source=path.join(root,'RawAssets/KayKit-MedievalHexagon');
const m=JSON.parse(fs.readFileSync(path.join(out,'转换清单.json'),'utf8')),report={validator:validator.version(),checked:0,errors:[],warnings:[],entries:[]};
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
const originals=fs.readdirSync(path.join(source,'Models'),{recursive:true}).filter(f=>f.endsWith('.fbx'));
if(m.entries.length!==originals.length)report.errors.push(`Expected ${originals.length} converted models; got ${m.entries.length}`);
for(const e of m.entries){try{
 const b=fs.readFileSync(path.join(out,e.output));if(hash(b)!==e.outputSHA256)throw Error('Output SHA mismatch');if(hash(fs.readFileSync(path.join(source,'Models',e.file)))!==e.sourceSHA256)throw Error('Original source changed');
 const validated=await validator.validateBytes(new Uint8Array(b),{uri:e.output,maxIssues:20});
 const jsonLength=b.readUInt32LE(12),g=JSON.parse(b.subarray(20,20+jsonLength).toString('utf8')),binStart=20+jsonLength+8;
 if(g.asset.generator!=='Codex KayKit surface voxel converter v2')throw Error('Stale conversion generation');
 if(g.images.length!==4||g.materials.length!==4)throw Error('Season material/image count mismatch');
 for(const img of g.images){const view=g.bufferViews[img.bufferView],embedded=b.subarray(binStart+view.byteOffset,binStart+view.byteOffset+view.byteLength);if(hash(embedded)!==hash(fs.readFileSync(path.join(source,'Textures',img.name))))throw Error('Embedded palette differs from source')}
 const get=i=>{const a=g.accessors[i],v=g.bufferViews[a.bufferView],start=binStart+v.byteOffset+(a.byteOffset??0),count=a.count*({VEC2:2,VEC3:3,SCALAR:1}[a.type]);return a.componentType===5125?new Uint32Array(b.buffer,b.byteOffset+start,count):new Float32Array(b.buffer,b.byteOffset+start,count)};
 const pos=get(0),norm=get(1),uv=get(2),indices=get(3);
 if(e.file==='tiles/base/hex_grass.fbx'){let inspected=0;for(let i=0;i<pos.length;i+=3){if(norm[i+1]===1&&Math.abs(pos[i])<.5&&Math.abs(pos[i+2])<.5&&pos[i+1]>-.1){inspected++;if(Math.abs(pos[i+1]-.02)>1e-6)throw Error('Flat base top has a spurious quantization step')}}if(!inspected)throw Error('Flat base regression check found no top vertices')}
 for(let i=0;i<indices.length;i+=3){const ia=indices[i]*3,ib=indices[i+1]*3,ic=indices[i+2]*3;const ax=pos[ib]-pos[ia],ay=pos[ib+1]-pos[ia+1],az=pos[ib+2]-pos[ia+2],bx=pos[ic]-pos[ia],by=pos[ic+1]-pos[ia+1],bz=pos[ic+2]-pos[ia+2];const dot=(ay*bz-az*by)*norm[ia]+(az*bx-ax*bz)*norm[ia+1]+(ax*by-ay*bx)*norm[ia+2];if(!(dot>0))throw Error('Degenerate/reversed triangle');for(let k=1;k<3;k++){if(uv[indices[i]*2]!==uv[indices[i+k]*2]||uv[indices[i]*2+1]!==uv[indices[i+k]*2+1])throw Error('Voxel face UV is not constant')}}
 for(let d=0;d<3;d++){if(Math.abs(e.sourceBounds.min[d]-e.outputBounds.min[d])>.02001||Math.abs(e.sourceBounds.max[d]-e.outputBounds.max[d])>.02001)throw Error('Bounds changed by more than one voxel')}
 report.checked++;const r={file:e.output,errors:validated.issues.numErrors,warnings:validated.issues.numWarnings,triangles:indices.length/3};report.entries.push(r);
 if(r.errors)report.errors.push({file:e.output,issues:validated.issues});if(r.warnings)report.warnings.push({file:e.output,issues:validated.issues});
 if(report.checked%50===0)console.log(JSON.stringify({checked:report.checked,errors:report.errors.length,warnings:report.warnings.length}));
 }catch(error){report.errors.push({file:e.output,error:error.message})}}
report.finishedAt=new Date().toISOString();fs.writeFileSync(path.join(out,'验证报告.json'),JSON.stringify(report,null,2));console.log(JSON.stringify({checked:report.checked,expected:originals.length,errors:report.errors,warnings:report.warnings.slice(0,2)}));if(report.errors.length)process.exitCode=1;
