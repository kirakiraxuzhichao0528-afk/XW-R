// Offline KayKit surface voxel conversion. Inputs are read-only.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {registerHooks} from 'node:module';
import {pathToFileURL} from 'node:url';
import {Worker,isMainThread,parentPort,workerData} from 'node:worker_threads';
const ROOT=path.resolve(import.meta.dirname,'..');
const SOURCE=path.join(ROOT,'RawAssets/KayKit-MedievalHexagon');
const OUTPUT=path.join(ROOT,'RawAssets/体素化版KayKit');
const STEP=.02; const VERSION=2;
const cellCoord=value=>{const q=value/STEP,rounded=Math.round(q);return Math.abs(q-rounded)<1e-4?rounded:Math.floor(q)};
const paletteNames=['hexagons_medieval.png','hexagons_medieval_Summer.png','hexagons_medieval_Fall.png','hexagons_medieval_Winter.png'];
const palettes=paletteNames.map(n=>fs.readFileSync(path.join(SOURCE,'Textures',n)));
const WIDTH=palettes[0].readUInt32BE(16),HEIGHT=palettes[0].readUInt32BE(20);
registerHooks({resolve(specifier,context,next){if(specifier==='three')return {url:pathToFileURL(path.join(ROOT,'kaykit-voxel-lab/dist/vendor/build/three.module.js')).href,shortCircuit:true};return next(specifier,context)}});
const T=await import('three');T.TextureLoader.prototype.load=function(){return new T.Texture()};
const {FBXLoader}=await import('../kaykit-voxel-lab/dist/vendor/jsm/loaders/FBXLoader.js');
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
const isCurrentGeneration=file=>{const b=fs.readFileSync(file);const json=JSON.parse(b.subarray(20,20+b.readUInt32LE(12)).toString('utf8'));return json.asset.generator==='Codex KayKit surface voxel converter v'+VERSION};

function convert(file){
 const start=performance.now(),raw=fs.readFileSync(path.join(SOURCE,'Models',file));
 const model=new FBXLoader().parse(raw.buffer.slice(raw.byteOffset,raw.byteOffset+raw.byteLength),'');model.updateMatrixWorld(true);
 if(model.animations.length)throw Error('Animated source requires a separate animation workflow');
 const box=new T.Box3().setFromObject(model),lo=box.min.toArray().map(v=>Math.floor(v/STEP)-1),hi=box.max.toArray().map(v=>Math.floor(v/STEP)+1),dims=hi.map((v,i)=>v-lo[i]+1),strides=[1,dims[0],dims[0]*dims[1]];
 if(dims.reduce((a,b)=>a*b,1)>Number.MAX_SAFE_INTEGER)throw Error('Coordinate grid too large');
 const cells=new Map();let triangles=0;const a=new T.Vector3(),b=new T.Vector3(),c=new T.Vector3();
 model.traverse(o=>{
  if(!o.isMesh)return;if(o.isSkinnedMesh)throw Error('Skinned source requires a separate workflow');
  const g=o.geometry.clone().applyMatrix4(o.matrixWorld),p=g.attributes.position,uv=g.attributes.uv,idx=g.index,n=idx?.count??p.count;
  if(!uv)throw Error('Missing source UV');
  for(let i=0;i<n;i+=3){triangles++;const ia=idx?idx.getX(i):i,ib=idx?idx.getX(i+1):i+1,ic=idx?idx.getX(i+2):i+2;a.fromBufferAttribute(p,ia);b.fromBufferAttribute(p,ib);c.fromBufferAttribute(p,ic);
   const sub=Math.max(1,Math.ceil(Math.max(a.distanceTo(b),b.distanceTo(c),c.distanceTo(a))/(STEP*.45)));
   const ua=uv.getX(ia),ub=uv.getX(ib),uc=uv.getX(ic),va=uv.getY(ia),vb=uv.getY(ib),vc=uv.getY(ic);
   for(let j=0;j<=sub;j++)for(let k=0;k<=sub-j;k++){
    const wb=j/sub,wc=k/sub,wa=1-wb-wc;
    const x=cellCoord(a.x*wa+b.x*wb+c.x*wc)-lo[0],y=cellCoord(a.y*wa+b.y*wb+c.y*wc)-lo[1],z=cellCoord(a.z*wa+b.z*wb+c.z*wc)-lo[2];
    const key=x+y*strides[1]+z*strides[2];if(cells.has(key))continue;
    const px=Math.max(0,Math.min(WIDTH-1,Math.floor((ua*wa+ub*wb+uc*wc)*WIDTH))),py=Math.max(0,Math.min(HEIGHT-1,Math.floor((1-(va*wa+vb*wb+vc*wc))*HEIGHT)));
    cells.set(key,px+py*WIDTH);
   }
  }g.dispose();
 });
 if(!cells.size)throw Error('No voxels generated');
 const positions=[],normals=[],uvs=[],indices=[];let exposed=0,quads=0;
 // Omit touching internal cube faces; greedily join coplanar faces only with identical UV texels.
 for(let axis=0;axis<3;axis++)for(const sign of [-1,1]){
  const u=(axis+1)%3,v=(axis+2)%3,planes=new Map();
  for(const [key,color] of cells){if(cells.has(key+sign*strides[axis]))continue;exposed++;
   const xyz=[key%dims[0],Math.floor(key/dims[0])%dims[1],Math.floor(key/strides[2])],plane=xyz[axis]+(sign>0?1:0);
   if(!planes.has(plane))planes.set(plane,new Map());planes.get(plane).set(xyz[u]+xyz[v]*dims[u],color);
  }
  for(const [plane,faces] of planes){
   for(const id of [...faces.keys()].sort((a,b)=>a-b)){
    if(!faces.has(id))continue;const color=faces.get(id),x=id%dims[u],y=Math.floor(id/dims[u]);let w=1,h=1;
    while(x+w<dims[u]&&faces.get(id+w)===color)w++;
    row:while(y+h<dims[v]){for(let k=0;k<w;k++)if(faces.get(id+h*dims[u]+k)!==color)break row;h++}
    for(let dy=0;dy<h;dy++)for(let dx=0;dx<w;dx++)faces.delete(id+dy*dims[u]+dx);
    const base=positions.length/3,corners=sign>0?[[0,0],[w,0],[w,h],[0,h]]:[[0,0],[0,h],[w,h],[w,0]];
    for(const [du,dv] of corners){const xyz=[0,0,0],normal=[0,0,0];xyz[axis]=(plane+lo[axis])*STEP;xyz[u]=(x+du+lo[u])*STEP;xyz[v]=(y+dv+lo[v])*STEP;normal[axis]=sign;positions.push(...xyz);normals.push(...normal);uvs.push(((color%WIDTH)+.5)/WIDTH,(Math.floor(color/WIDTH)+.5)/HEIGHT)}
    indices.push(base,base+1,base+2,base,base+2,base+3);quads++;
   }
  }
 }
 const outputFile=path.join(OUTPUT,'Models',file.replace(/\.fbx$/i,'.glb'));
 const pos=new Float32Array(positions),normal=new Float32Array(normals),uv=new Float32Array(uvs),index=new Uint32Array(indices);
 const min=[Infinity,Infinity,Infinity],max=[-Infinity,-Infinity,-Infinity];for(let i=0;i<pos.length;i++){const d=i%3;min[d]=Math.min(min[d],pos[i]);max[d]=Math.max(max[d],pos[i])}
 const views=[],chunks=[];let length=0;
 const add=(data,target)=>{const b=Buffer.isBuffer(data)?data:Buffer.from(data.buffer,data.byteOffset,data.byteLength);const id=views.length;views.push({buffer:0,byteOffset:length,byteLength:b.length,...(target?{target}:{})});chunks.push(b);length+=b.length;const padding=(4-length%4)%4;if(padding){chunks.push(Buffer.alloc(padding));length+=padding}return id};
 const pv=add(pos,34962),nv=add(normal,34962),uvv=add(uv,34962),iv=add(index,34963),imageViews=palettes.map(p=>add(p));
 const gltf={asset:{version:'2.0',generator:'Codex KayKit surface voxel converter v2',extras:{source:file.replaceAll('\\','/'),sourceSHA256:hash(raw),voxelSize:STEP,unit:'meter',surfaceShell:true,internalTouchingFacesRemoved:true}},scene:0,scenes:[{nodes:[0]}],nodes:[{name:path.basename(file,'.fbx'),mesh:0}],meshes:[{name:path.basename(file,'.fbx')+'_voxel',primitives:[{attributes:{POSITION:0,NORMAL:1,TEXCOORD_0:2},indices:3,material:0,extensions:{KHR_materials_variants:{mappings:[{material:1,variants:[0]},{material:2,variants:[1]},{material:3,variants:[2]}]}}}]}],extensionsUsed:['KHR_materials_variants'],extensions:{KHR_materials_variants:{variants:[{name:'Summer'},{name:'Fall'},{name:'Winter'}]}},materials:paletteNames.map((n,i)=>({name:n.replace('.png',''),pbrMetallicRoughness:{baseColorTexture:{index:i},metallicFactor:0,roughnessFactor:1},doubleSided:false})),textures:paletteNames.map((_,i)=>({sampler:0,source:i})),samplers:[{magFilter:9728,minFilter:9728,wrapS:33071,wrapT:33071}],images:imageViews.map((bufferView,i)=>({name:paletteNames[i],mimeType:'image/png',bufferView})),accessors:[{bufferView:pv,componentType:5126,count:pos.length/3,type:'VEC3',min,max},{bufferView:nv,componentType:5126,count:normal.length/3,type:'VEC3'},{bufferView:uvv,componentType:5126,count:uv.length/2,type:'VEC2'},{bufferView:iv,componentType:5125,count:index.length,type:'SCALAR'}],bufferViews:views,buffers:[{byteLength:length}]};
 const j=Buffer.from(JSON.stringify(gltf)),json=Buffer.concat([j,Buffer.alloc((4-j.length%4)%4,32)]),bin=Buffer.concat(chunks);const header=Buffer.alloc(12),jh=Buffer.alloc(8),bh=Buffer.alloc(8);header.writeUInt32LE(0x46546c67);header.writeUInt32LE(2,4);header.writeUInt32LE(12+8+json.length+8+bin.length,8);jh.writeUInt32LE(json.length);jh.writeUInt32LE(0x4e4f534a,4);bh.writeUInt32LE(bin.length);bh.writeUInt32LE(0x004e4942,4);const output=Buffer.concat([header,jh,json,bh,bin]);fs.mkdirSync(path.dirname(outputFile),{recursive:true});fs.writeFileSync(outputFile+'.tmp',output);fs.renameSync(outputFile+'.tmp',outputFile);
 return {file:file.replaceAll('\\','/'),output:path.relative(OUTPUT,outputFile).replaceAll('\\','/'),sourceSHA256:hash(raw),outputSHA256:hash(output),sourceTriangles:triangles,voxels:cells.size,exposedFaces:exposed,mergedQuads:quads,triangles:indices.length/3,bytes:output.length,sourceBounds:{min:box.min.toArray(),max:box.max.toArray()},outputBounds:{min,max},seconds:Math.round((performance.now()-start)/10)/100};
}

if(!isMainThread){try{parentPort.postMessage({ok:true,result:convert(workerData.file)})}catch(e){parentPort.postMessage({ok:false,file:workerData.file,error:e.stack})}}
else {
 const args=process.argv.slice(2);if(!args.includes('--run')){console.log('Use --run [--sample] to produce GLB files. No files written.');process.exit(0)}
 fs.mkdirSync(OUTPUT,{recursive:true});const manifestPath=path.join(OUTPUT,'转换清单.json');
 const files=fs.readdirSync(path.join(SOURCE,'Models'),{recursive:true}).filter(f=>f.endsWith('.fbx')).sort();
 const sample=['tiles/base/hex_grass.fbx','decoration/nature/mountain_A_grass_trees.fbx','buildings/blue/building_castle_blue.fbx','units/blue/cannon_blue_accent.fbx'];
 let queue=args.includes('--sample')?files.filter(f=>sample.includes(f.replaceAll('\\','/'))):files;
 const manifest=fs.existsSync(manifestPath)?JSON.parse(fs.readFileSync(manifestPath,'utf8')):{version:VERSION,source:SOURCE,voxelSize:STEP,format:'GLB',entries:[],errors:[]};
 if(manifest.voxelSize!==STEP)throw Error('Existing output uses a different voxel size');
 queue=queue.filter(f=>{const old=manifest.entries.find(e=>e.file===f.replaceAll('\\','/'));return manifest.version!==VERSION||!old||!fs.existsSync(path.join(OUTPUT,old.output))||hash(fs.readFileSync(path.join(SOURCE,'Models',f)))!==old.sourceSHA256||hash(fs.readFileSync(path.join(OUTPUT,old.output)))!==old.outputSHA256||!isCurrentGeneration(path.join(OUTPUT,old.output))});
 const save=()=>{manifest.version=VERSION;manifest.updatedAt=new Date().toISOString();fs.writeFileSync(manifestPath+'.tmp',JSON.stringify(manifest,null,2));fs.renameSync(manifestPath+'.tmp',manifestPath)};
 console.log(JSON.stringify({totalSources:files.length,pending:queue.length,completed:manifest.entries.length,output:OUTPUT}));let cursor=0;
 async function runner(){while(cursor<queue.length){const file=queue[cursor++];const message=await new Promise((resolve,reject)=>{const worker=new Worker(new URL(import.meta.url),{workerData:{file}});worker.once('message',resolve);worker.once('error',reject);worker.once('exit',code=>{if(code!==0)reject(Error(`Worker exit ${code}: ${file}`))})}).catch(e=>({ok:false,file,error:e.message}));if(message.ok){manifest.entries=manifest.entries.filter(e=>e.file!==message.result.file);manifest.entries.push(message.result);manifest.errors=manifest.errors.filter(e=>e.file!==file);console.log(JSON.stringify({done:manifest.entries.length,...message.result}));}else{manifest.errors.push(message);console.error(JSON.stringify(message))}save()}}
 await Promise.all([runner(),runner(),runner()]);manifest.entries.sort((a,b)=>a.file.localeCompare(b.file));save();console.log(JSON.stringify({finished:true,converted:manifest.entries.length,errors:manifest.errors.length,totalBytes:manifest.entries.reduce((s,e)=>s+e.bytes,0)}));if(manifest.errors.length)process.exitCode=1;
}
