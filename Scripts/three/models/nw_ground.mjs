// 天然神迹的高台（WonderLook.csv 的 Ground：全组陆地格抬到最高那格，铺一层薄片，往组外的格边补侧壁）——地图美术重做 R-2 的新版：
// 薄片外接 117（盖住格边的河）、侧壁一条格边宽、高 100、顶在 y = 0、朝 +X（规格同旧版，只换质感：薄片面色斑驳、侧壁一道道岩层与草根）。
import { THREE, part, place, merge, wobble, rng } from '../lib.mjs';

function cap(cols, seed) {
	const g = new THREE.CylinderGeometry(117, 117, 1.2, 6, 1);
	const top = new THREE.CircleGeometry(117, 6, Math.PI / 2, Math.PI * 2);
	const r = rng(seed);
	const parts = [part(place(g, { y: 0.6 }), cols[cols.length - 1])];
	// 顶面细分成一圈圈小三角，按位置抖色（远看是斑驳的地面）
	const t = new THREE.CircleGeometry(116, 36, 0, Math.PI * 2);
	t.rotateX(-Math.PI / 2); t.translate(0, 1.25, 0);
	parts.push(part(t, (c, f) => cols[Math.floor(r() * cols.length)]));
	return merge(parts);
}
function skirt(bands, seed) {
	const r = rng(seed);
	const parts = [];
	bands.forEach((col, i) => { const h = 100 / bands.length; parts.push(part(wobble(place(new THREE.BoxGeometry(1.5, h, 115.8, 1, 2, 8), { x: 0.75, y: -h * (i + 0.5) }), 0.5, 0.15, seed + i, 0.2), (c, f) => (f % 7 === 0 ? 'ink_light' : col))); });
	return merge(parts);
}

const C = (k, cols) => ({ name: 'Prim_NW_Cap_' + k, build: () => cap(cols, k.length * 7), react: 'rock' });
const S = (k, bands) => ({ name: 'Prim_NW_Skirt_' + k, build: () => skirt(bands, k.length * 11), react: 'rock' });

export const NW_GROUND = [
	C('Grass', ['grass_dark', 'grass', 'moss_dark']), C('Sand', ['sand_light', 'sand_dark', 'sandstone']), C('Marsh', ['sod_dark', 'moss_dark', 'mud']),
	C('Dry', ['dry_grass_dark', 'dry_grass', 'rock']), C('Jungle', ['jungle', 'jungle_dark', 'karst_green']), C('White', ['travertine', 'chalk_shade', 'marble_shade']),
	C('Danxia', ['danxia_cap', 'danxia_red', 'danxia_orange']), C('Rock', ['granite', 'granite_dark', 'rock']),
	S('Earth', ['grass_dark', 'mud', 'mud', 'rock', 'granite_dark']), S('Sand', ['sand_light', 'sandstone', 'sandstone_dark', 'sandstone', 'sandstone_dark']),
	S('Marsh', ['sod_dark', 'mud', 'mud', 'rock']), S('Rock', ['dry_grass_dark', 'rock', 'granite', 'rock', 'granite_dark']),
	S('Granite', ['grass_dark', 'granite_light', 'granite', 'granite_light', 'granite_dark']), S('Jungle', ['jungle', 'mud', 'mud', 'rock']),
	S('White', ['travertine', 'chalk_shade', 'travertine', 'chalk_shade']), S('Danxia', ['danxia_cap', 'danxia_red', 'danxia_orange', 'danxia_red', 'danxia_yellow', 'danxia_cap']),
];
