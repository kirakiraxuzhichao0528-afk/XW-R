// 展示页（showcase.html）的目录：分类 → 场景（一组格子 + 每格摆哪些模型）。模型都来自 index.mjs 的 MODELS（导出的也是这些）。
import { MODELS } from './index.mjs';
import { NW_SANCTUARY_SCENES } from './nw_sanctuary.mjs';
import { NW_BOUNTY_SCENES } from './nw_bounty.mjs';
import { NW_AFTERGLOW_SCENES } from './nw_afterglow.mjs';
import { NW_REVELATION_SCENES } from './nw_revelation.mjs';
import { NW_SANCTUARY2_SCENES } from './nw_sanctuary2.mjs';
import { NW_CALAMITY_SCENES } from './nw_calamity.mjs';
import { CITY_SCENES, IMP_SCENES, DECOR_SCENES } from './catalog_city.mjs';

// 构筑神迹：一座一格；途径（神）、原型、时代
const CWL = [
	['IshtarGate', '伊什塔尔城门', '犹格 · 远古', 'sand'], ['GreatLibrary', '亚历山大图书馆', '犹格 · 古典', 'grass'], ['BigBen', '大本钟', '犹格 · 蒸汽', 'cobble'],
	['GreatBath', '大浴场', '达贡 · 远古', 'sand'], ['GreatLighthouse', '亚历山大灯塔', '达贡 · 古典', 'sea'], ['StatueOfLiberty', '自由女神像', '达贡 · 蒸汽', 'sea'],
	['Etemenanki', '埃特曼安吉', '克图格亚 · 远古', 'sand'], ['TerracottaArmy', '兵马俑', '克图格亚 · 古典', 'plains'], ['RuhrValley', '鲁尔工业区', '克图格亚 · 蒸汽', 'rock'],
	['Stonehenge', '巨石阵', '格赫罗斯 · 远古', 'grass'], ['UlughBegObservatory', '兀鲁伯天文台', '格赫罗斯 · 古典', 'sand'], ['EiffelTower', '埃菲尔铁塔', '格赫罗斯 · 蒸汽', 'grass'],
	['HangingGardens', '空中花园', '伊格 · 远古', 'grass'], ['ChichenItza', '奇琴伊察', '伊格 · 古典', 'jungle'], ['PanamaCanal', '巴拿马运河', '伊格 · 蒸汽', 'jungle'],
	['Pyramids', '金字塔', '克苏鲁 · 远古', 'sand'], ['MausoleumHalicarnassus', '摩索拉斯王陵墓', '克苏鲁 · 古典', 'marsh'], ['Hermitage', '埃尔米塔日博物馆', '克苏鲁 · 蒸汽', 'lake'],
	['LascauxCave', '拉斯科洞窟', '撒托古亚 · 远古', 'snow'], ['Petra', '佩特拉', '撒托古亚 · 古典', 'sand'], ['OxfordUniversity', '牛津大学', '撒托古亚 · 蒸汽', 'snow'],
	['TempleOfArtemis', '阿耳忒弥斯神庙', '伊塔库亚 · 远古', 'grass'], ['MachuPicchu', '马丘比丘', '伊塔库亚 · 古典', 'forest'], ['GoldenGateBridge', '金门大桥', '伊塔库亚 · 蒸汽', 'sea'],
	['OracleOfDelphi', '德尔斐神谕', '哈斯塔 · 远古', 'rock'], ['Colosseum', '罗马斗兽场', '哈斯塔 · 古典', 'plains'], ['BolshoiTheatre', '莫斯科大剧院', '哈斯塔 · 蒸汽', 'cobble'],
];
const CW_SCENES = CWL.map(([id, label, sub, ground]) => ({ id: 'CW.' + id, label, sub, text: '', height: 140, ringN: 1, ring: ['sea', 'lake'].includes(ground) ? ['sea', 'grass', 'sea'] : ['grass', 'forest', 'plains'], tiles: [{ q: 0, r: 0, ground, models: [{ name: 'Prim_CW_' + id }] }] }));

export const MODELS_BY_NAME = Object.fromEntries(MODELS.map((m) => [m.name, m]));

export const CATEGORIES = [
	{ id: 'city', label: '区域与建筑', scenes: CITY_SCENES },
	{ id: 'cw', label: '构筑神迹', scenes: CW_SCENES },
	{ id: 'imp', label: '改良', scenes: IMP_SCENES },
	{ id: 'decor', label: '地块装饰', scenes: DECOR_SCENES },
	{ id: 'nw', label: '天然神迹', scenes: [...NW_BOUNTY_SCENES, ...NW_AFTERGLOW_SCENES, ...NW_REVELATION_SCENES, ...NW_SANCTUARY_SCENES, ...NW_SANCTUARY2_SCENES, ...NW_CALAMITY_SCENES] },
];
