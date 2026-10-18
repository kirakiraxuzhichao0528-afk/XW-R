// 毡帐（参照蒙古包；美术总纲第四节甲：草原、寒冷干旱带的民居）。宽约 35 厘米，城按气候带换模型时再缩放。
// 用 three.js 重写 Scripts/gen_prim_models.py 的 yurt()：圆筒围壁、两道红绑带、矮锥顶上的木椽、顶圈、门框。
import { THREE, part, place, merge, beam } from '../lib.mjs';

export default {
	name: 'Prim_Yurt',
	build() {
		const seg = 16;
		const R = 16;
		const parts = [];
		parts.push(part(place(new THREE.CylinderGeometry(R, R * 1.02, 12, seg), { y: 6 }), 'felt'));          // 围壁
		for (const y of [3.2, 9.6]) {                                                                          // 绑带
			parts.push(part(place(new THREE.CylinderGeometry(R + 0.35, R + 0.35, 1.2, seg), { y }), 'felt_red'));
		}
		parts.push(part(place(new THREE.CylinderGeometry(3.6, R + 1.6, 8.5, seg), { y: 16.25 }), 'felt_shade')); // 矮锥顶
		// 屋顶的木椽：从顶圈顺着锥面一直到檐口，贴在顶面外侧
		for (let i = 0; i < 8; i++) {
			const a = (i / 8) * Math.PI * 2 + Math.PI / 8;
			const s = Math.sin(a), c = Math.cos(a);
			parts.push(part(beam([s * 4.2, 20.7, c * 4.2], [s * (R + 1.9), 12.0, c * (R + 1.9)], 0.9, 0.6), 'wood'));
		}
		parts.push(part(place(new THREE.TorusGeometry(3.4, 0.7, 6, seg), { y: 20.6, rx: Math.PI / 2 }), 'wood_dark')); // 顶圈
		parts.push(part(place(new THREE.CylinderGeometry(2.8, 2.8, 0.6, seg), { y: 20.7 }), 'wood'));
		// 门：朝 +Z
		parts.push(part(place(new THREE.BoxGeometry(6.4, 9.4, 1.0), { y: 4.7, z: R + 0.2 }), 'wood_dark'));
		parts.push(part(place(new THREE.BoxGeometry(5.0, 8.2, 1.2), { y: 4.1, z: R + 0.35 }), 'felt_red'));
		return merge(parts);
	},
};
