// 区域底座、远古城墙、长屋（地图美术重做 R-3：哥特为主、西洋风辅助、西幻；底座铺满整格，外围一圈建筑让相邻区域拼成一整片城）。
// 楼位留在中间：后排中间 three (0, -34)，前左 / 前右 (±38, 28)（MapModels.csv 的偏移，底座在 UE 里转 180°）。规矩见 city.mjs。
import { THREE, part, place, merge, wobble, beam, rng, anim, marker } from '../lib.mjs';
import { lathe, ico, v3, taperGeo, glyphSlab } from './relics.mjs';
import { cbox, roof, windowAt, plankDoor, barrel, crate, sack, pot, woodpile, clutter } from './detail.mjs';
import { candle, sigil, skulls, flag } from './arch.mjs';
import { archedWall, pinnacle, spire, buttress, roseWindow, crenellation, gargoyle, bunting, tree } from './gothic.mjs';
import { EDGES, HEX_RI, HEX_R, inHex, bx, liteRoof, liteWindow, rowHouse, liteTower, perimeter, streetBase, streetLamp, fountain } from './city.mjs';

const R = (seed) => rng(seed);
const lamps = (pts) => merge(pts.map(([x, z]) => streetLamp(x, z)));

/** 一段回廊墙（圣所、学院）：石墙一排尖拱、墙顶红瓦小坡顶；长 len、高 h，朝 +Z */
function cloister(len, h, depth, seed, { col = 'bone_warm', roofCols = ['cult_red', 'cult_red_dark'], back = 'ink' } = {}) {
	const n = Math.max(2, Math.round(len / 8));
	return merge([archedWall(len, h, 1.6, n, len / n * 0.55, h * 0.72, { type: 'pointed', col, back, z: depth / 2 - 0.8 }), bx(len, h, depth - 2, col, { z: -1 }), liteRoof(depth, len, depth * 0.5, h, roofCols, { gable: col, seed }).rotateY(Math.PI / 2)]);
}
/** 学院楼（秘学院外围）：两三层石楼、一排细高尖拱窗（窗光）、陡紫顶、山墙尖塔 */
function collegeHall(len, depth, floors, seed) {
	const fh = 9, h = fh * floors;
	const n = Math.max(2, Math.round(len / 7));
	const parts = [bx(len, h, depth, 'bone_warm')];
	for (let f = 0; f < floors; f++) { parts.push(archedWall(len, fh, 0.8, n, len / n * 0.4, fh * 0.75, { type: 'lancet', col: 'bone_warm', back: 'glow_gold', y: f * fh, z: depth / 2 + 0.2, ay: 1 })); }
	parts.push(liteRoof(depth, len, depth * 0.75, h, ['violet_dark', 'ink_light'], { gable: 'bone_warm', seed }).rotateY(Math.PI / 2));
	parts.push(pinnacle(len / 2 - 2, h, 0, 12, { col: 'bone_warm', cap: 'violet_dark' }), pinnacle(-len / 2 + 2, h, 0, 12, { col: 'bone_warm', cap: 'violet_dark' }));
	return merge(parts);
}
/** 作坊（工匠区外围）：砖墙单坡棚、高砖烟囱（冒烟）、门口木料 */
function workshopShed(len, depth, floors, seed) {
	const r = R(seed);
	const h = 9 + floors * 4;
	const parts = [bx(len, h, depth, r() < 0.5 ? 'brick' : 'wood_dark'), part(place(new THREE.BoxGeometry(len + 2, 1, depth + 3), { y: h + 2, rx: 0.25 }), r() < 0.5 ? 'ink_light' : 'cult_red_dark')];
	parts.push(liteWindow(-len * 0.2, 3, depth / 2, 3, 3), bx(4, 6, 0.6, 'wood_dark', { x: len * 0.2, z: depth / 2 + 0.2 }));
	const cx = len * 0.3, ch = h + r.range(10, 22);
	parts.push(bx(3.4, ch, 3.4, 'brick_dark', { x: cx, z: -depth * 0.2 }), bx(4.2, 1, 4.2, 'ink', { x: cx, y: ch, z: -depth * 0.2 }), marker('smoke', cx, ch + 1, -depth * 0.2));
	if (r() < 0.5) { parts.push(anim(bx(3, 3, 0.6, 'lava_hot', { x: -len * 0.2, y: 1, z: depth / 2 + 0.3 }), 'flame', 0.4), marker('spark', -len * 0.2, 2, depth / 2 + 1)); }
	return merge(parts);
}
/** 兵营 / 箭楼墙（英灵殿外围）：石墙带城垛、墙后营房、角上箭楼 */
function barracksWall(len, depth, floors, seed) {
	const h = 12 + floors * 3;
	return merge([bx(len, h, depth, 'granite'), crenellation(len, depth, h, { col: 'granite', h: 2.6 }), liteWindow(0, h * 0.5, depth / 2, 2, 4, { lit: true }), anim(bx(0.2, 6, 4, 'civ', { y: h - 7, z: depth / 2 + 0.3 }), 'cloth', 1)]);
}
/** 货栈（港湾外围）：木桩上的木板仓、吊臂 */
function warehouse(len, depth, floors, seed) {
	const h = 10 + floors * 5;
	const r = R(seed);
	return merge([bx(len, h, depth, r() < 0.5 ? 'wood' : 'wood_dark'), liteRoof(len, depth, len * 0.4, h, ['ink_light', 'cult_red_dark'], { gable: 'wood', seed }), bx(4, 5, 0.6, 'ink', { z: depth / 2 + 0.2, y: 1 }), part(beam([len * 0.3, h + 2, depth / 2], [len * 0.3, h + 2, depth / 2 + 8], 0.8, 0.8), 'wood_dark'), bx(0.3, 6, 0.3, 'ink', { x: len * 0.3, y: h - 4, z: depth / 2 + 8 })]);
}
/** 看台（竞技场外围）：一层层石阶看台、背后高墙、文明色篷 */
function stands(len, depth, floors, seed) {
	const parts = [];
	for (let k = 0; k < 4; k++) { parts.push(bx(len, 4 + k * 4, depth * (1 - k * 0.22), k % 2 ? 'sandstone' : 'bone_warm', { z: -depth * k * 0.11 })); }
	parts.push(bx(len, 26, 2, 'sandstone_dark', { z: -depth / 2 + 1 }), anim(part(place(new THREE.BoxGeometry(len, 0.4, depth * 0.6), { y: 24, z: 0, rx: -0.3 }), 'civ'), 'cloth', 0.5));
	return merge(parts);
}

// ---------------------------------------------------------------- 区域底座
// 内城：铺满整格的石板街、中心广场一口井（喷泉）与集市十字碑的位置空着（楼位）；外围留给渲染器按人口撒的民居，所以这里只铺街面、灯与井
function cityCenter() {
	return merge([streetBase(801, { plazaR: 50 }), fountain(0, 0, 10), lamps([[20, 12], [-20, 12], [0, -18], [52, 54], [-52, 54], [70, -10], [-70, -10]])]);
}
// 圣所：深色石地、地上一圈发光祭阵；外围是带尖拱回廊的修道院墙，后角一座钟楼（钟声标记），前面一片墓园
function holySite() {
	const r = R(810);
	const parts = [streetBase(810, { cols: ['ink_light', 'granite_dark', 'ink'], plaza: ['ink_light', 'granite_dark'], plazaR: 0 })];
	parts.push(part(place(new THREE.TorusGeometry(40, 0.8, 3, 48), { y: 3.6, rx: Math.PI / 2 }), 'glow_red'));
	for (let k = 0; k < 5; k++) { const a0 = (k / 5) * Math.PI * 2, a1 = ((k + 2) / 5) * Math.PI * 2; parts.push(part(beam([Math.sin(a0) * 40, 3.6, Math.cos(a0) * 40], [Math.sin(a1) * 40, 3.6, Math.cos(a1) * 40], 1.2, 0.3), 'glow_red')); }
	parts.push(...perimeter(811, { depth: 12, floors: { front: [1, 1], side: [1, 2], back: [2, 2] }, make: (len, depth, fl, seed) => cloister(len, 9 + fl * 4, depth, seed), towers: false, skipEdges: [0, 5] }));
	const bell = merge([bx(12, 64, 12, 'granite'), archedWall(12, 12, 1, 2, 3, 9, { type: 'pointed', col: 'granite', back: 'glow_gold', y: 50, z: 6.2 }), bx(14, 2, 14, 'ink', { y: 64 }), spire(0, 66, 0, 30, 7.4, { col: 'violet_dark', band: 'ink_light', glowTip: 'glow_red' }), marker('bell', 0, 56, 0)]);
	parts.push(bell.translate(-50, 3, -64));
	for (let k = 0; k < 16; k++) { const x = -60 + (k % 8) * 15 + r.range(-2, 2), z = 64 + Math.floor(k / 8) * 12; if (!inHex(x, z, 92)) { continue; } parts.push(bx(3.4, 5, 1, 'granite', { x, y: 3, z, rz: r.range(-0.15, 0.15) }), part(place(new THREE.CylinderGeometry(1.7, 1.7, 1, 8, 1, false, 0, Math.PI), { x, y: 8, z, rx: Math.PI / 2, rz: Math.PI / 2 }), 'granite')); if (k % 3 === 0) { parts.push(candle(x + 2, 3, z + 1.4, 1.6)); } }
	parts.push(tree(66, 50, 30, { crown: ['cult_red', 'cult_red_dark'], trunk: 'ink', seed: 812, y: 3 }));
	return merge(parts);
}
// 秘学院：骨白石板方庭，四角石柱托紫光球；外围一圈三层学院楼（细高尖拱窗、紫顶、山墙尖塔），后角一座观星圆塔
function campus() {
	const parts = [streetBase(820, { cols: ['bone_warm', 'marble_shade', 'sandstone'], plaza: ['marble', 'marble_shade'], plazaR: 60 })];
	parts.push(part(place(new THREE.TorusGeometry(22, 0.6, 3, 40), { y: 3.6, rx: Math.PI / 2 }), 'glow_violet'));
	for (const [x, z] of [[-30, -10], [30, -10], [-30, 40], [30, 40]]) { parts.push(bx(4, 20, 4, 'marble', { x, y: 3, z }), bx(6, 2, 6, 'ink', { x, y: 23, z }), part(place(ico(3, 1), { x, y: 28, z }), 'glow_violet')); }
	parts.push(...perimeter(821, { depth: 13, floors: { front: [1, 1], side: [2, 3], back: [3, 3] }, make: (len, depth, fl, seed) => collegeHall(len, depth, fl, seed), towers: false }));
	const obs = merge([liteTower(70, 8, { seed: 822, roof: ['violet', 'violet_dark'], flag: false }), part(place(new THREE.TorusGeometry(14, 0.4, 3, 40), { y: 100, rx: 1.2 }), 'glow_violet')]);
	parts.push(obs.translate(56, 3, -60));
	return merge(parts);
}
// 英灵殿：沙土练武场、稻草人靶、兵器架；外围一圈石墙营房带城垛，后两角箭楼
function encampment() {
	const parts = [streetBase(830, { cols: ['sand_dark', 'mud', 'pebble'], plaza: ['sand_dark', 'sand_light'], plazaR: 64 })];
	for (const [x, z] of [[-40, 10], [40, 10], [-20, -6]]) { parts.push(bx(1, 18, 1, 'wood', { x, y: 3, z }), bx(14, 1.4, 1.4, 'wood', { x, y: 15, z }), part(place(ico(5, 0), { x, y: 13, z, sy: 1.3 }), 'thatch'), part(place(ico(2.6, 0), { x, y: 21, z }), 'bone_warm')); }
	parts.push(...perimeter(831, { depth: 12, floors: { front: [1, 1], side: [1, 2], back: [2, 2] }, make: (len, depth, fl, seed) => barracksWall(len, depth, fl, seed), towers: true }));
	parts.push(skulls(0, 46, 3, 3, 2.2, 832), flag(-14, 60, 30, { y: 3, w: 8 }), flag(14, 60, 30, { y: 3, w: 8 }));
	return merge(parts);
}
// 圣林：一整格的古林（深色树干、祭红秋叶、会摆），林间一圈界石、落叶、发光菌菇；中间留一片林中空地给楼位
function preserve() {
	const r = R(840);
	const parts = [part(place(new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6), { y: 1.5 }), (c) => (c.y > 2.8 ? 'moss_dark' : 'ink_light'))];
	for (let k = 0; k < 120; k++) { const a = r() * Math.PI * 2, d = HEX_RI * Math.sqrt(r()); const x = Math.cos(a) * d, z = Math.sin(a) * d; if (!inHex(x, z, 96)) { continue; } parts.push(part(place(new THREE.CircleGeometry(r.range(1.4, 2.6), 4), { x, y: 3.1, z, rx: -Math.PI / 2, rz: r() * 3 }), ['cult_red', 'ochre', 'cult_red_dark', 'yellow_dark'][k % 4])); }
	let n = 0;
	for (let k = 0; k < 200 && n < 26; k++) { const a = r() * Math.PI * 2, d = r.range(58, 100), x = Math.cos(a) * d, z = Math.sin(a) * d; if (!inHex(x, z, 94)) { continue; } parts.push(tree(x, z, r.range(36, 56), { crown: ['cult_red', 'cult_red_dark', 'flesh_dark', 'karst_green'], seed: 841 + k, y: 3 })); n++; }
	for (let k = 0; k < 12; k++) { const a = (k / 12) * Math.PI * 2; parts.push(bx(4, 9, 3, 'granite', { x: Math.cos(a) * 52, y: 3, z: Math.sin(a) * 52, ry: -a })); }
	for (let k = 0; k < 10; k++) { const a = r() * Math.PI * 2, d = r.range(20, 50); parts.push(bx(0.6, 1.6, 0.6, 'bone_warm', { x: Math.cos(a) * d, y: 3, z: Math.sin(a) * d }), part(place(new THREE.SphereGeometry(1.5, 7, 3, 0, Math.PI * 2, 0, Math.PI / 2), { x: Math.cos(a) * d, y: 4.6, z: Math.sin(a) * d }), k % 3 ? 'cult_red' : 'glow_teal')); }
	parts.push(marker('leaves', 0, 40, 0));
	return merge(parts);
}
// 王城：大理石广场、中间一圈金线；外围是王宫两翼（三四层石楼、尖拱窗、红瓦、每段一面文明色幡），后角两座圆塔
function governmentPlaza() {
	const parts = [streetBase(850, { cols: ['bone_warm', 'marble_shade', 'granite'], plaza: ['marble', 'marble_shade', 'bone_warm'], plazaR: 64 })];
	parts.push(part(place(new THREE.TorusGeometry(34, 1, 3, 48), { y: 3.8, rx: Math.PI / 2 }), 'gold'));
	parts.push(...perimeter(851, { depth: 14, floors: { front: [1, 2], side: [3, 3], back: [3, 4] }, make: (len, depth, fl, seed) => merge([rowHouse(len, depth, fl, { seed, style: 'stone', roofCols: ['cult_red', 'cult_red_dark'] }), anim(bx(0.2, 9, 4, 'civ', { y: 14, z: depth / 2 + 0.4 }), 'cloth', 1)]), towers: true, shopChance: 0 }));
	for (const x of [-30, 30]) { parts.push(flag(x, 50, 44, { y: 3, w: 10 })); }
	parts.push(lamps([[0, 50], [-50, 30], [50, 30]]));
	return merge(parts);
}
// 工匠区：泥地石板、木料堆、拉货车；外围一圈砖木作坊，高烟囱冒烟、炉口发光
function workshop() {
	const parts = [streetBase(860, { cols: ['mud', 'pebble', 'sand_dark'], plaza: ['mud', 'sand_dark'], plazaR: 58 })];
	parts.push(...perimeter(861, { depth: 14, floors: { front: [0, 1], side: [1, 2], back: [2, 3] }, make: (len, depth, fl, seed) => workshopShed(len, depth, fl, seed), towers: false }));
	parts.push(woodpile(-30, 3, 10, 12), woodpile(26, 3, -6, 10, { ry: 1 }), clutter(0, 40, 6, 862, { y: 3, spread: 10 }));
	parts.push(bx(14, 5, 8, 'wood', { x: 40, y: 3, z: 40, ry: 0.4 }));
	return merge(parts);
}
// 行会区：石板街、中间一圈摊位（文明色篷）；外围是带店招、遮阳篷的街屋（多数开铺）
function commercial() {
	const r = R(870);
	const parts = [streetBase(870, { cols: ['bone_warm', 'sandstone', 'terracotta'], plaza: ['bone_warm', 'sandstone_dark'], plazaR: 60 })];
	parts.push(...perimeter(871, { depth: 13, floors: { front: [1, 2], side: [2, 3], back: [3, 4] }, shopChance: 0.85, towers: true }));
	for (let k = 0; k < 5; k++) { const a = (k / 5) * Math.PI * 2 + 0.6, x = Math.cos(a) * 18, z = Math.sin(a) * 18 + 10; parts.push(bx(10, 6, 6, 'wood', { x, y: 3, z }), anim(liteRoof(10, 7, 3, 12, ['civ', 'bone_warm'], { gable: 'civ', seed: k }), 'cloth', 0.3).translate(x, 0, z), clutter(x, z + 5, 3, 872 + k, { y: 3, spread: 3 })); }
	parts.push(bunting([-60, 30, 50], [60, 30, 50], 18));
	return merge(parts);
}
// 港湾：以水面为 y = 0；铺满整格的码头（木栈道沿三条临水边、石岸沿陆地边），陆地一侧一排货栈与吊臂，水里系着船，桥头灯
function harbor() {
	const r = R(880);
	const parts = [];
	const deck = new THREE.CylinderGeometry(HEX_R, HEX_R, 3, 6, 1);
	deck.translate(0, 1.5, 0);
	parts.push(part(deck, (c, f) => (c.y > 2.8 ? (Math.floor((c.x + 200) / 4) % 2 ? 'wood' : 'wood_dark') : 'ink')));
	for (let k = 0; k < 24; k++) { const a = (k / 24) * Math.PI * 2, d = 96; parts.push(bx(2.2, 24, 2.2, 'ink', { x: Math.cos(a) * d, y: -22, z: Math.sin(a) * d })); }
	parts.push(...perimeter(881, { depth: 16, floors: { front: [0, 0], side: [1, 2], back: [2, 3] }, make: (len, depth, fl, seed) => warehouse(len, depth, fl, seed), towers: false, skipEdges: [0, 5, 1], inset: 2 }).map((g) => g.translate(0, 3, 0)));
	for (const [x, z, ry] of [[30, 70, 0.3], [-40, 74, -0.2]]) {
		const hull = part(lathe([[0.01, -3], [6, -2], [8, 2], [8.4, 4], [0.01, 4]], 10), (c) => (c.y > 3 ? 'wood' : 'cult_red_dark'));
		hull.scale(1, 1, 2.8); hull.rotateY(ry); hull.translate(x, 0, z);
		parts.push(hull, bx(0.6, 24, 0.6, 'wood_dark', { x, y: 2, z }), anim(part(place(new THREE.BoxGeometry(0.4, 14, 10), { x: x + 0.6, y: 14, z }), 'bone_warm'), 'cloth', 0.6));
	}
	parts.push(lamps([[60, 40], [-60, 40], [0, 80]]).translate(0, 0, 0), clutter(10, 30, 6, 882, { y: 3, spread: 12 }));
	return merge(parts);
}
// 竞技场：椭圆沙场一圈矮墙；外围一圈石阶看台（背后高墙、文明色篷）
function arena() {
	const parts = [streetBase(890, { cols: ['sandstone', 'bone_warm'], plaza: ['sand_light', 'sand_dark'], plazaR: 62 })];
	parts.push(...perimeter(891, { depth: 18, gap: 16, floors: { front: [0, 0], side: [1, 1], back: [1, 1] }, make: (len, depth, fl, seed) => stands(len, depth, fl, seed), towers: true }));
	parts.push(part(place(new THREE.TorusGeometry(56, 1.6, 4, 40), { y: 4, rx: Math.PI / 2, sx: 1 }), 'sandstone_dark'));
	return merge(parts);
}
// 诗坛广场：中心一座小露天剧场（半圆石阶）、外围街屋多开酒馆（店招）、满街彩旗
function bardPlaza() {
	const parts = [streetBase(900, { cols: ['bone_warm', 'terracotta', 'granite'], plaza: ['marble_shade', 'bone_warm'], plazaR: 56 })];
	parts.push(...perimeter(901, { depth: 13, floors: { front: [1, 2], side: [2, 3], back: [3, 3] }, shopChance: 0.7, towers: false }));
	for (let k = 0; k < 4; k++) { const g = new THREE.CylinderGeometry(30 - k * 5, 30 - k * 5, 2 + k * 2, 24, 1, false, Math.PI * 0.6, Math.PI * 0.8); g.translate(0, 3 + (1 + k), 18); parts.push(part(g, k % 2 ? 'marble_shade' : 'bone_warm')); }
	parts.push(bunting([-56, 34, 40], [56, 34, 40], 18), bunting([-56, 30, -30], [56, 34, -20], 18));
	return merge(parts);
}
// 使节区：石板街、中间一圈旗杆（各国的旗，这里用文明色与几种布色），外围是石砌使馆楼
function envoyQuarter() {
	const parts = [streetBase(910, { cols: ['bone_warm', 'marble_shade', 'granite'], plaza: ['marble', 'bone_warm'], plazaR: 54 })];
	parts.push(...perimeter(911, { depth: 14, floors: { front: [1, 2], side: [2, 3], back: [3, 4] }, make: (len, depth, fl, seed) => rowHouse(len, depth, fl, { seed, style: 'stone', roofCols: ['ink_light', 'granite_dark'] }), towers: true, shopChance: 0 }));
	const cols = ['civ', 'cult_red', 'teal', 'yellow_silk', 'violet', 'glaze_blue'];
	for (let k = 0; k < 6; k++) { const a = (k / 6) * Math.PI * 2, x = Math.cos(a) * 26, z = Math.sin(a) * 26 + 6; parts.push(bx(0.6, 26, 0.6, 'ink', { x, y: 3, z }), anim(bx(0.2, 4, 6, cols[k], { x, y: 23, z: z + 3 }), 'cloth', (xx, yy, zz) => THREE.MathUtils.clamp((zz - z) / 6, 0, 1))); }
	return merge(parts);
}

// ---------------------------------------------------------------- 远古城墙：夯土石基、上面木栅（削尖），一段 = 一条格边（朝 +X 城外、原点在格边中点、收在格内 6）
function ancientWall(gate) {
	const L = 120, parts = [];
	const seg = (len, z) => merge([bx(7, 8, len, 'granite_dark', { x: -6, z }), bx(6, 6, len, 'mud', { x: -6, y: 8, z })]);
	if (gate) { parts.push(seg(L / 2 - 12, -(L / 4 + 6)), seg(L / 2 - 12, L / 4 + 6)); } else { parts.push(seg(L, 0)); }
	for (let k = 0; k < 30; k++) {
		const z = -L / 2 + 2 + k * 4;
		if (gate && Math.abs(z) < 13) { continue; }
		const h = 9 + (k % 3);
		parts.push(part(place(new THREE.CylinderGeometry(1.2, 1.3, h, 6), { x: -6, y: 14 + h / 2, z }), 'wood_dark'), part(place(new THREE.ConeGeometry(1.2, 2.6, 6), { x: -6, y: 14 + h + 1.3, z }), 'wood'));
	}
	if (gate) {
		for (const z of [-12, 12]) { parts.push(bx(10, 32, 8, 'wood_dark', { x: -6, z }), part(place(new THREE.ConeGeometry(7, 9, 4), { x: -6, y: 36.5, z, ry: Math.PI / 4 }), 'cult_red_dark'), anim(bx(0.3, 8, 5, 'civ', { x: -0.8, y: 20, z }), 'cloth', 1)); }
		parts.push(bx(10, 4, 32, 'wood_dark', { x: -6, y: 24 }), skulls(-1, 0, 1, 28, 2.4, 861), bx(1, 18, 16, 'wood', { x: -2.6 }));
	}
	return merge(parts);
}

// 长屋（远古民居）：北欧长屋——石基、木板墙、草皮 / 茅草高脊顶、山墙交叉的龙头椽、门口火盆
function longhouse(seed) {
	const r = R(seed);
	const L = r.range(30, 36), W = r.range(16, 19);
	const parts = [bx(W + 2, 2.4, L + 2, 'granite_dark'), bx(W, 9, L, 'wood_dark', { y: 2.4 })];
	for (let k = 0; k < Math.floor(L / 3.4); k++) { parts.push(bx(W + 0.4, 9, 0.6, 'wood', { y: 2.4, z: -L / 2 + 1.7 + k * 3.4 })); }
	parts.push(liteRoof(W, L, r.range(13, 16), 11.4, seed % 2 ? ['thatch', 'thatch_dark'] : ['sod', 'sod_dark'], { over: 2.4, gable: 'wood_dark', seed }));
	for (const s of [-1, 1]) { parts.push(part(taperGeo([[-3, 24, s * (L / 2 + 2)], [0, 30, s * (L / 2 + 3)], [3, 34, s * (L / 2 + 2)]], 0.9, 0.4, 6, 4), 'wood')); }
	parts.push(bx(4, 6, 0.6, 'ink', { y: 2.4, z: L / 2 + 0.3 }), liteWindow(5, 6, L / 2, 2.4, 2.4), anim(bx(2.4, 2, 2.4, 'lava_hot', { x: -6, y: 0.4, z: L / 2 + 5 }), 'flame', 0.5), marker('smoke', 0, 26, 0));
	return merge(parts);
}

export const DISTRICTS = [
	{ name: 'Prim_District_CityCenter', build: cityCenter },
	{ name: 'Prim_District_HolySite', build: holySite },
	{ name: 'Prim_District_Campus', build: campus },
	{ name: 'Prim_District_Encampment', build: encampment },
	{ name: 'Prim_District_Preserve', build: preserve, react: 'tree' },
	{ name: 'Prim_District_GovernmentPlaza', build: governmentPlaza },
	{ name: 'Prim_District_Workshop', build: workshop },
	{ name: 'Prim_District_Commercial', build: commercial },
	{ name: 'Prim_District_Harbor', build: harbor },
	{ name: 'Prim_District_Arena', build: arena },
	{ name: 'Prim_District_BardPlaza', build: bardPlaza },
	{ name: 'Prim_District_EnvoyQuarter', build: envoyQuarter },
	{ name: 'Prim_Wall_Ancient_Straight', build: () => ancientWall(false) },
	{ name: 'Prim_Wall_Ancient_Gate', build: () => ancientWall(true) },
	{ name: 'Prim_House_Longhouse_A', build: () => longhouse(871) },
	{ name: 'Prim_House_Longhouse_B', build: () => longhouse(872) },
];
