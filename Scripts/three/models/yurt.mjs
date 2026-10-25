// 毡帐（平原民居，远古与古典都用；地图美术重做 R-3）：木格毡墙、一层层毡顶（骨白与浅灰）、顶上烟口冒烟、门帘祭红、一圈绳与压石
import { THREE, part, place, merge, anim, marker } from '../lib.mjs';
import { bx } from './city.mjs';
import { conicalRoof } from './detail.mjs';

function yurt() {
	const parts = [part(place(new THREE.CylinderGeometry(15, 15.6, 11, 18), { y: 5.5 }), (c, f) => (f % 3 ? 'bone_warm' : 'felt_shade'))];
	for (let k = 0; k < 18; k++) { const a = (k / 18) * Math.PI * 2; parts.push(bx(0.5, 11, 0.5, 'wood_dark', { x: Math.cos(a) * 15.7, z: Math.sin(a) * 15.7 })); }
	parts.push(part(place(new THREE.TorusGeometry(15.8, 0.4, 3, 18), { y: 7, rx: Math.PI / 2 }), 'cult_red'));
	parts.push(conicalRoof(17, 10, 11, { kind: 'tile', cols: ['bone_warm', 'felt_shade'], tip: 'ink', seg: 18, layers: 3, seed: 4501 }));
	parts.push(bx(5, 8, 1, 'cult_red_dark', { z: 15.4 }), bx(6, 1, 1.4, 'wood', { y: 8, z: 15.6 }), marker('smoke', 0, 22, 0));
	for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2 + 0.3; parts.push(part(place(new THREE.IcosahedronGeometry(1.4, 0), { x: Math.cos(a) * 20, y: 0.8, z: Math.sin(a) * 20 }), 'granite')); }
	return merge(parts);
}

export default { name: 'Prim_Yurt', build: yurt };
