// 按气候带的民居（美术总纲第四节甲：乡土建筑）。宽约 30 ~ 34 厘米，城按气候带换模型时再缩放；门朝 +Z。
// 毡帐在 yurt.mjs。
import { THREE, part, place, merge, wobble, beam } from '../lib.mjs';

const box = (w, h, d, t) => place(new THREE.BoxGeometry(w, h, d), t);

// ---------- 荒漠夯土房（参照普韦布洛 / 北非土屋）：平顶、女儿墙、伸出的木梁头，上面叠一个小块，梯子，土烤炉 ----------
function adobe() {
	const parts = [];
	const wall = (w, h, d, t, seed) => part(wobble(place(new THREE.BoxGeometry(w, h, d, 3, 2, 3), t), 0.5, 0.15, seed, 0.2), (c) => (c.y > t.y + h / 2 - 0.2 ? 'adobe_light' : 'adobe'));
	parts.push(wall(30, 15, 24, { y: 7.5 }, 1));
	for (const [w, d, x, z] of [[30, 1.6, 0, -11.2], [30, 1.6, 0, 11.2], [1.6, 24, -14.2, 0], [1.6, 24, 14.2, 0]]) {   // 女儿墙
		parts.push(part(box(w, 2, d, { x, y: 16, z }), 'adobe_dark'));
	}
	parts.push(wall(15, 10, 16, { x: -5, y: 20, z: -3 }, 2));                                // 上面那一块
	for (let i = 0; i < 5; i++) {                                                            // 木梁头
		parts.push(part(place(new THREE.CylinderGeometry(0.75, 0.75, 3, 5), { x: -10 + i * 5, y: 13, z: 12.6, rx: Math.PI / 2 }), 'wood_dark'));
	}
	for (let i = 0; i < 3; i++) {
		parts.push(part(place(new THREE.CylinderGeometry(0.7, 0.7, 2.6, 5), { x: -10 + i * 4, y: 23, z: 5.6, rx: Math.PI / 2 }), 'wood_dark'));
	}
	parts.push(part(box(5, 9, 0.8, { x: 6, y: 4.5, z: 12.2 }), 'door'));
	parts.push(part(box(4, 4, 0.8, { x: -8, y: 8, z: 12.2 }), 'window'));
	parts.push(part(box(4, 3, 0.8, { x: -6, y: 20, z: 5.2 }), 'window'));
	// 梯子：立在下层屋顶上，斜靠上层那一块的前墙（普韦布洛靠梯子上楼）
	for (const dx of [-1.6, 1.6]) { parts.push(part(beam([-2 + dx, 15, 9.5], [-2 + dx, 27, 5.4], 0.7, 0.7), 'wood')); }
	for (let k = 1; k < 5; k++) {
		const t = k / 5;
		parts.push(part(beam([-3.6, 15 + 12 * t, 9.5 - 4.1 * t], [-0.4, 15 + 12 * t, 9.5 - 4.1 * t], 0.5, 0.5), 'wood'));
	}
	// 土烤炉（horno）
	parts.push(part(place(new THREE.SphereGeometry(4.2, 8, 4, 0, Math.PI * 2, 0, Math.PI / 2), { x: 18, z: 6 }), 'adobe_dark'));
	parts.push(part(box(2, 2, 0.6, { x: 18, y: 1, z: 10 }), 'window'));
	return merge(parts);
}

// ---------- 热带干栏屋：木桩架高、平台、竹木墙、出檐很深的陡坡草顶、梯子 ----------
function stilt() {
	const parts = [];
	for (const x of [-11, 0, 11]) {
		for (const z of [-8, 8]) {
			parts.push(part(place(new THREE.CylinderGeometry(1.1, 1.3, 11, 6), { x, y: 5.5, z }), 'wood_dark'));
		}
	}
	parts.push(part(box(28, 2, 22, { y: 11 }), 'wood'));
	// 竹墙：竖条深浅相间
	parts.push(part(new THREE.BoxGeometry(22, 10, 16, 11, 1, 8).translate(0, 17, 0), (c) => (Math.floor((c.x + c.z + 40) / 2) % 2 ? 'thatch_dark' : 'wood')));
	// 陡坡四坡草顶：四棱台（顶边短成屋脊），出檐深
	const roof = new THREE.CylinderGeometry(3, 24, 15, 4, 2);
	roof.rotateY(Math.PI / 4);
	place(roof, { y: 28.5, sx: 1.18, sz: 0.86 });
	wobble(roof, 0.8, 0.2, 7, 0.3);
	parts.push(part(roof, (c) => (c.y < 23 ? 'thatch_dark' : 'thatch')));
	parts.push(part(box(6, 8, 0.6, { y: 16, z: 8.3 }), 'door'));
	for (const dx of [-2.6, 2.6]) { parts.push(part(beam([dx, 0, 17], [dx, 11, 11], 0.8, 0.8), 'wood')); }
	for (let k = 1; k < 4; k++) {
		const t = k / 4;
		parts.push(part(beam([-2.6, 11 * t, 17 - 6 * t], [2.6, 11 * t, 17 - 6 * t], 0.6, 0.6), 'wood'));
	}
	return merge(parts);
}

// ---------- 寒带原木草皮屋（参照北欧草顶木屋）：原木一根根横叠、转角交错露头，人字顶铺草皮，石砌烟囱 ----------
function logSod() {
	const parts = [];
	const r = 1.6;
	for (let k = 0; k < 4; k++) {
		const y = r + k * 3.2;
		for (const z of [-10.5, 10.5]) {        // 前后墙：沿 X
			parts.push(part(place(new THREE.CylinderGeometry(r, r, 33, 6), { y, z, rz: Math.PI / 2 }), k % 2 ? 'wood' : 'log_end'));
		}
		for (const x of [-15, 15]) {            // 两侧墙：沿 Z，比前后墙高半根，转角交错
			parts.push(part(place(new THREE.CylinderGeometry(r, r, 24.5, 6), { x, y: y + 1.6, rx: Math.PI / 2 }), k % 2 ? 'log_end' : 'wood'));
		}
	}
	// 山墙：两头的三角
	const gable = new THREE.Shape([new THREE.Vector2(-11, 0), new THREE.Vector2(11, 0), new THREE.Vector2(0, 7.6)]);
	for (const x of [-15, 15]) {
		const g = new THREE.ExtrudeGeometry(gable, { depth: 2, bevelEnabled: false });
		g.rotateY(Math.PI / 2);
		parts.push(part(place(g, { x: x - 1, y: 13.6 }), 'wood_dark'));
	}
	// 人字顶：两块厚板，上面一层草皮
	for (const side of [-1, 1]) {
		const slope = Math.atan2(10, 13.5);
		const plank = new THREE.BoxGeometry(36, 1.4, 16.6, 6, 1, 3);
		place(plank, { y: 18.4, z: side * 6.6, rx: side * slope });
		parts.push(part(plank, 'wood_dark'));
		const sod = new THREE.BoxGeometry(35, 1.8, 16, 7, 1, 4);
		place(sod, { y: 19.8, z: side * 6.2, rx: side * slope });
		wobble(sod, 0.9, 0.25, 3 + side, 0.6);
		parts.push(part(sod, (c) => (c.y > 20.5 ? 'sod' : 'sod_dark')));
	}
	for (let i = 0; i < 6; i++) {   // 檐口垂下的几簇草
		parts.push(part(place(new THREE.ConeGeometry(1.4, 3, 4), { x: -15 + i * 6, y: 12.6, z: 13.3, rx: Math.PI }), 'sod_dark'));
	}
	parts.push(part(box(4, 14, 4, { x: 9, y: 21, z: -3 }), 'stone'));       // 烟囱
	parts.push(part(box(4.6, 1, 4.6, { x: 9, y: 28.4, z: -3 }), 'window'));
	parts.push(part(box(6, 9, 0.8, { y: 4.5, z: 12.3 }), 'door'));
	return merge(parts);
}

export const HOUSES = [
	{ name: 'Prim_House_Adobe', build: adobe },
	{ name: 'Prim_House_Stilt', build: stilt },
	{ name: 'Prim_House_LogSod', build: logSod },
];
