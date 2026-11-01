// 画风重做：要导进 UE 的样张件清单（build_style_models.mjs 读它）。一项 = 一个 glb：name、make()（建出 THREE.Group）、piece（导哪一部分，默认 body）。
// 名字前缀 Lamb_；摆法写在 Content/XW/Data/MapModels.csv（区域按档 District 行，楼按 Building 行，挂件按 piece）。
import { holySite, cityCenter, campus } from './build.mjs';
import { barracks, forge, market, harbor, grove, council, bardPlaza } from './batch1.mjs';
import { CIV } from './export.mjs';

const M = [];
const add = (name, make, piece = 'body') => M.push({ name, make, piece });

// ---------- 第 1 批：区域（上） ----------
add('Lamb_Foundation', () => holySite({ tier: 0, civ: CIV }));   // 没建楼的区域：划好地基、立了木桩
for (const t of [1, 2]) {
	add(`Lamb_HolySite_T${t}`, () => holySite({ tier: t, civ: CIV }));
	add(`Lamb_HolySite_T${t}_Infirmary`, () => holySite({ tier: t, infirmary: true, civ: CIV }), 'infirmary');
	add(`Lamb_HolySite_T${t}_Doctrine`, () => holySite({ tier: t, doctrine: true, civ: CIV }), 'doctrine');
	add(`Lamb_Campus_T${t}`, () => campus({ tier: t, civ: CIV }));
	add(`Lamb_Encampment_T${t}`, () => barracks({ tier: t, civ: CIV }));
	add(`Lamb_Workshop_T${t}`, () => forge({ tier: t, civ: CIV }));
	add(`Lamb_Commercial_T${t}`, () => market({ tier: t, civ: CIV }));
	add(`Lamb_Preserve_T${t}`, () => grove({ tier: t, civ: CIV }));
	add(`Lamb_GovernmentPlaza_T${t}`, () => council({ tier: t, civ: CIV }));
}
add('Lamb_Polity_ElderHall', () => council({ tier: 1, polity: 'elder', civ: CIV }), 'polity');
add('Lamb_Polity_KingsTent', () => council({ tier: 1, polity: 'king', civ: CIV }), 'polity');
for (const t of [0, 1]) {
	add(`Lamb_Harbor_T${t}`, () => harbor({ tier: t, civ: CIV }));
	add(`Lamb_BardPlaza_T${t}`, () => bardPlaza({ tier: t, civ: CIV }));
}
// 内城：主体按人口 1 ~ 4 档；台基 / 城墙、王座（人口 3 档起屋顶加高，分高低两件）、粮仓、先祖石碑是挂件
for (const p of [1, 2, 3, 4]) add(`Lamb_City_Grassland_P${p}`, () => cityCenter({ pop: p, walls: 0, palace: false, granary: false, monument: false, civ: CIV }));
add('Lamb_City_Podium', () => cityCenter({ pop: 1, walls: 0, civ: CIV }), 'walls');
add('Lamb_City_Walls_Ancient', () => cityCenter({ pop: 1, walls: 1, civ: CIV }), 'walls');
add('Lamb_City_Walls_Classical', () => cityCenter({ pop: 1, walls: 2, civ: CIV }), 'walls');
add('Lamb_City_Palace_Low', () => cityCenter({ pop: 2, walls: 0, civ: CIV }), 'palace');
add('Lamb_City_Palace_High', () => cityCenter({ pop: 3, walls: 0, civ: CIV }), 'palace');
add('Lamb_City_Granary', () => cityCenter({ pop: 1, walls: 0, civ: CIV }), 'granary');
add('Lamb_City_Monument', () => cityCenter({ pop: 1, walls: 0, civ: CIV }), 'monument');

export const STYLE_MODELS = M;
