// 水上与地热装饰（地图美术重做 R-6）：芦苇、珊瑚、浮冰（以水面 y = 0）、火山口、地热喷口；名字照 MapDecor.csv。规矩见 flora.mjs。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, taperGeo } from './relics.mjs';
import { rocks, iceFloe } from './flora.mjs';
import { reedClump, coral } from './nw_common.mjs';

const D = (name, build, react = 'tree') => ({ name, build, react });

const reedsA = () => merge([reedClump(0, 0, 24, 5001), reedClump(6, 4, 18, 5002)]);
const reedsB = () => merge([reedClump(0, 0, 22, 5011), reedClump(-6, -4, 20, 5012), reedClump(4, -8, 14, 5013)]);
const coralA = () => merge([coral(0, 0, 16, 'branch', 5021), coral(6, 4, 10, 'brain', 5022)]);
const coralB = () => merge([coral(0, 0, 20, 'table', 5031), coral(-8, 6, 10, 'branch', 5032)]);
const coralC = () => merge([coral(0, 0, 18, 'branch', 5041, ['coral_purple', 'coral_pink']), coral(5, -5, 8, 'brain', 5042)]);
const iceA = () => iceFloe(5051, 24);
const iceB = () => iceFloe(5061, 16);
// 火山口：宽缓的火山锥，口里一池岩浆（流动），口沿透红、冒烟
function volcanoCrater() {
	const prof = [[0.01, 26], [12, 26], [16, 30], [22, 32], [30, 24], [40, 12], [44, -3]].reverse();
	const parts = [part(wobble(lathe(prof, 28), 2.4, 0.05, 5071, 0.35), (c, f) => { const j = Math.floor(f / 2) % (prof.length - 1); return j >= 4 ? (f % 3 ? 'rock_ash' : 'ink_light') : f % 3 ? 'basalt' : 'ink'; })];
	parts.push(anim(part(place(new THREE.CircleGeometry(12.4, 16), { y: 26.4, rx: -Math.PI / 2 }), 'lava_hot'), 'lava', 1), anim(part(place(new THREE.TorusGeometry(13.2, 1, 4, 16), { y: 27, rx: Math.PI / 2 }), 'ember'), 'lava', 1), marker('smoke', 0, 28, 0), marker('spark', 0, 27, 0));
	for (const a of [0.6, 2.8]) { parts.push(anim(part(beam([Math.cos(a) * 18, 30, Math.sin(a) * 18], [Math.cos(a) * 38, 8, Math.sin(a) * 38], 2, 0.6), 'lava'), 'lava', 1)); }
	return merge(parts);
}
// 地热喷口：一圈黄色硫磺壳的泉口，口里冒蒸汽（一个矮、一个高的石笋状喷口）
function geoVent(tall) {
	const h = tall ? 30 : 14;
	const parts = [part(wobble(lathe([[14, -1], [12, 2], [7, h * 0.5], [4, h], [2.6, h], [2, h - 2], [0.01, h - 2]], 12), 1, 0.15, tall ? 5081 : 5091, 0.3), (c, f) => (c.y > h * 0.7 ? (f % 2 ? 'sulfur' : 'sulfur_dark') : f % 3 ? 'rock_ash' : 'sulfur_dark'))];
	parts.push(anim(part(place(new THREE.CircleGeometry(2, 10), { y: h - 1.6, rx: -Math.PI / 2 }), 'spring'), 'water', 1), marker('steam', 0, h, 0));
	parts.push(rocks(tall ? 5082 : 5092, 3, 3, { cols: ['rock_ash', 'sulfur_dark'], top: 'sulfur', x: 12, z: 6 }));
	return merge(parts);
}

export const DECOR = [
	D('Prim_Reeds_A', reedsA), D('Prim_Reeds_B', reedsB),
	D('Prim_Coral_A', coralA, 'water'), D('Prim_Coral_B', coralB, 'water'), D('Prim_Coral_C', coralC, 'water'),
	D('Prim_IceFloe_A', iceA, 'water'), D('Prim_IceFloe_B', iceB, 'water'),
	D('Prim_VolcanoCrater', volcanoCrater, 'lava'), D('Prim_GeoVent_A', () => geoVent(false), 'lava'), D('Prim_GeoVent_B', () => geoVent(true), 'lava'),
];
// 旧的天然神迹文件还引用这几个零件
export const reeds = (seed) => reedClump(0, 0, 18, seed);
export const coralBranch = (seed) => coral(0, 0, 10, 'branch', seed);
export const coralTable = (seed) => coral(0, 0, 12, 'table', seed);
