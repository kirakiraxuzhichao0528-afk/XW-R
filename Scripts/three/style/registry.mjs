// 画风重做：要导进 UE 的样张件清单（build_style_models.mjs 导出、style_gallery.html 审核都读它）。一项 = 一个 glb：
// name、make(civ)（建出 THREE.Group；导出时 civ 传 export.mjs 的占位色，审核页传真文明色）、piece（导哪一部分，默认 body）、batch（第几批，审核页筛选）。
// 名字前缀 Lamb_；摆法写在 Content/XW/Data/MapModels.csv（区域按档 District 行，楼按 Building 行，挂件按 piece）。
import { holySite, cityCenter, campus } from './build.mjs';
import { barracks, forge, market, harbor, grove, council, bardPlaza } from './batch1.mjs';
import { arena, envoy } from './batch2.mjs';
import { GOD_DISTRICTS, godDistrict, godBuilding } from './batch3.mjs';
import { improvement } from './batch5.mjs';
import { FLORA, floraCluster, oasis, iceFloe, geoVent, volcano } from './batch7.mjs';
import { NATURAL, CAPS, SKIRTS, naturalWonder, cap, skirt } from './batch8.mjs';
import { WONDERS, builtWonder } from './batch9.mjs';

const M = [];
let BATCH = 1;
// o：note 审核页上的说明（游戏里的用处）· water 水上的件 · tall 标签高度
const add = (name, make, piece = 'body', o = {}) => M.push({ name, make, piece, batch: BATCH, ...o });
export const BATCH_NAMES = { 1: '1 区域（上）', 2: '2 区域（下）与内城变体', 3: '3 神的专属区域', 4: '4 政体与教义', 5: '5 改良', 6: '6 神的改良与工地', 7: '7 植被', 8: '8 天然神迹', 9: '9 构筑神迹' };

// ---------- 第 1 批：区域（上） ----------
add('Lamb_Foundation', civ => holySite({ tier: 0, civ }), 'body', { note: '没建楼的区域' });   // 没建楼的区域：划好地基、立了木桩
for (const t of [1, 2]) {
	const era = t === 1 ? '远古' : '古典';
	add(`Lamb_HolySite_T${t}`, civ => holySite({ tier: t, civ }), 'body', { note: `圣堂 ${era}` });
	add(`Lamb_HolySite_T${t}_Infirmary`, civ => holySite({ tier: t, infirmary: true, civ }), 'infirmary', { note: `圣堂 ${era} + 医院` });
	add(`Lamb_HolySite_T${t}_Doctrine`, civ => holySite({ tier: t, doctrine: true, civ }), 'doctrine', { note: `圣堂 ${era} + 教义亭` });
	add(`Lamb_Campus_T${t}`, civ => campus({ tier: t, civ }), 'body', { note: `学院 ${era}` });
	add(`Lamb_Encampment_T${t}`, civ => barracks({ tier: t, civ }), 'body', { note: `军营 ${era}` });
	add(`Lamb_Workshop_T${t}`, civ => forge({ tier: t, civ }), 'body', { note: `铁匠街 ${era}` });
	add(`Lamb_Commercial_T${t}`, civ => market({ tier: t, civ }), 'body', { note: `商业区 ${era}` });
	add(`Lamb_Preserve_T${t}`, civ => grove({ tier: t, civ }), 'body', { note: `神木林 ${era}` });
	add(`Lamb_GovernmentPlaza_T${t}`, civ => council({ tier: t, civ }), 'body', { note: `议政厅 ${era}` });
}
add('Lamb_Polity_ElderHall', civ => council({ tier: 1, polity: 'elder', civ }), 'polity', { note: '政体格 长老议事厅' });
add('Lamb_Polity_KingsTent', civ => council({ tier: 1, polity: 'king', civ }), 'polity', { note: '政体格 王帐' });
for (const t of [0, 1]) {
	add(`Lamb_Harbor_T${t}`, civ => harbor({ tier: t, civ }), 'body', { note: t ? '港口 船坞' : '港口 刚建', water: true });
	add(`Lamb_BardPlaza_T${t}`, civ => bardPlaza({ tier: t, civ }), 'body', { note: t ? '诗人广场 歌者舞台' : '诗人广场 刚建' });
}
// 内城：主体按人口 1 ~ 4 档；台基 / 城墙、王座（人口 3 档起屋顶加高，分高低两件）、粮仓、先祖石碑是挂件
for (const p of [1, 2, 3, 4]) add(`Lamb_City_Grassland_P${p}`, civ => cityCenter({ pop: p, walls: 0, palace: false, granary: false, monument: false, civ }), 'body', { note: `内城 温带 人口 ${p} 档` });
add('Lamb_City_Podium', civ => cityCenter({ pop: 1, walls: 0, civ }), 'walls', { note: '没城墙的平台基' });
add('Lamb_City_Walls_Ancient', civ => cityCenter({ pop: 1, walls: 1, civ }), 'walls', { note: '城墙' });
add('Lamb_City_Walls_Classical', civ => cityCenter({ pop: 1, walls: 2, civ }), 'walls', { note: '古典城墙' });
add('Lamb_City_Palace_Low', civ => cityCenter({ pop: 2, walls: 0, civ }), 'palace', { note: '王座（人口 1 ~ 2 档）' });
add('Lamb_City_Palace_High', civ => cityCenter({ pop: 3, walls: 0, civ }), 'palace', { note: '王座（人口 3 档起）' });
add('Lamb_City_Granary', civ => cityCenter({ pop: 1, walls: 0, civ }), 'granary', { note: '粮仓' });
add('Lamb_City_Monument', civ => cityCenter({ pop: 1, walls: 0, civ }), 'monument', { note: '先祖石碑' });

// ---------- 第 2 批：区域（下）与内城变体 ----------
BATCH = 2;
add('Lamb_Arena_T1', civ => arena({ tier: 1, civ }), 'body', { note: '角斗场 沙地斗场' });
add('Lamb_Arena_T2', civ => arena({ tier: 2, civ }), 'body', { note: '角斗场 比武场' });
add('Lamb_EnvoyQuarter_T0', civ => envoy({ tier: 0, civ }), 'body', { note: '使节区 刚建（迎宾帐）' });
add('Lamb_EnvoyQuarter_T1', civ => envoy({ tier: 1, civ }), 'body', { note: '使节区 使馆' });
for (const [biome, name, zh] of [['desert', 'Desert', '荒漠'], ['nomad', 'Nomad', '草原游牧'], ['tropical', 'Tropical', '热带湿地'], ['cold', 'Cold', '寒带']]) {
	for (const p of [1, 2, 3, 4]) add(`Lamb_City_${name}_P${p}`, civ => cityCenter({ pop: p, walls: 0, palace: false, granary: false, monument: false, biome, civ }), 'body', { note: `内城 ${zh} 人口 ${p} 档` });
}
add('Lamb_City_LordsCastle', civ => cityCenter({ pop: 4, walls: 0, domain: 'castle', civ }), 'domain', { note: '领地格 领主城堡' });
add('Lamb_City_NobleManor', civ => cityCenter({ pop: 4, walls: 0, domain: 'manor', civ }), 'domain', { note: '领地格 贵族宅邸' });

// ---------- 第 3 批：神的专属区域与特色楼 ----------
BATCH = 3;
const TIERS = { Harbor: [0, 1], BardPlaza: [0, 1] };
for (const [id, base, , zh] of GOD_DISTRICTS) for (const t of TIERS[base] || [1, 2]) add(`Lamb_God_${id}_T${t}`, civ => godDistrict(id, t, civ), 'body', { note: `${zh} ${t} 档`, water: base === 'Harbor' });
for (const [id, zh] of [['DreamHall', '梦殿'], ['YellowLibrary', '哈斯塔书阁'], ['WindLodge', '猎风营'], ['EmberForge', '焚炉'], ['SlumberGrove', '静眠林']]) add(`Lamb_GodBld_${id}`, civ => godBuilding(id, civ), 'body', { note: zh });
add('Lamb_City_Walls_Gate', civ => cityCenter({ pop: 1, walls: 3, civ }), 'walls', { note: '万门城墙' });
add('Lamb_City_TideBaths', civ => cityCenter({ pop: 1, walls: 0, granaryKind: 'tide', civ }), 'granary', { note: '达贡浴场' });
add('Lamb_City_SerpentGranary', civ => cityCenter({ pop: 1, walls: 0, granaryKind: 'serpent', civ }), 'granary', { note: '蛇巢粮仓' });
add('Lamb_City_StoneEye', civ => cityCenter({ pop: 1, walls: 0, monumentKind: 'stoneeye', civ }), 'monument', { note: '格赫罗斯像' });

// ---------- 第 4 批：古典政体与教义 ----------
BATCH = 4;
for (const [id, polity, zh] of [['FealtyHall', 'fealty', '效忠大厅'], ['DivineThrone', 'divine', '神授王座'], ['Senate', 'senate', '元老院'], ['HouseOfNobles', 'nobles', '贵族院']]) add(`Lamb_Polity_${id}`, civ => council({ tier: 2, polity, civ }), 'polity', { note: `政体格 ${zh}` });
for (const t of [1, 2]) for (const [id, kind, zh] of [['QuietChapel', 'watch', '静默礼拜堂'], ['StarTower', 'stargazing', '观星塔'], ['WelcomingAltar', 'return', '迎神祭坛'], ['MoltingPool', 'metamorphosis', '蜕皮之池']]) add(`Lamb_HolySite_T${t}_${id}`, civ => holySite({ tier: t, doctrine: kind, civ }), 'doctrine', { note: `宗教格 ${zh}（圣堂 ${t} 档）` });

// ---------- 第 5 批：通用改良（Improvements.csv 的 Id） ----------
BATCH = 5;
const WATER_IMP = new Set(['FishingBoats', 'TideFishery']);
for (const [id, zh] of [['Farm', '麦田'], ['Mine', '矿井'], ['Quarry', '采石场'], ['Pasture', '牧场'], ['Camp', '猎人营地'], ['Plantation', '果园'], ['LumberMill', '伐木场'], ['FishingBoats', '渔村'], ['NomadTents', '游牧帐'], ['Outpost', '哨堡'], ['OilWell', '油井']]) add(`Lamb_Imp_${id}`, civ => improvement(id, { civ }), 'body', { note: zh, water: WATER_IMP.has(id), tall: 1.4 });
// ---------- 第 6 批：神的特色改良、工地、被破坏 ----------
BATCH = 6;
for (const [id, zh] of [['TideFishery', '祭潮渔场'], ['BurnField', '火耕田'], ['WatchQuarry', '哨石场'], ['SerpentDen', '蛇窟'], ['DreamGarden', '梦花园'], ['FrostMine', '冻土矿'], ['HunterCamp', '猎营'], ['YellowFlowerField', '黄花田'], ['SlumberStones', '镇眠石圈'], ['StarPlatform', '观星石台'], ['SacrificeStone', '献祭石台'], ['MoltingNest', '蜕壳巢']]) add(`Lamb_Imp_${id}`, civ => improvement(id, { civ }), 'body', { note: zh, water: WATER_IMP.has(id), tall: 1.4 });
for (const [id, zh] of [['Building1', '工地 1 档'], ['Building2', '工地 2 档'], ['Building3', '工地 3 档'], ['Pillaged', '被破坏']]) add(`Lamb_State_${id}`, civ => improvement(id, { civ }), 'body', { note: zh, tall: 1.6 });

// ---------- 第 7 批：植被装饰组（MapDecor.csv 用）：每种一簇两个变体 ----------
BATCH = 7;
for (const kind of Object.keys(FLORA)) for (const [v, seed] of [['A', 1], ['B', 2]]) add(`Lamb_Flora_${kind}_${v}`, () => floraCluster(kind, seed), 'body', { note: kind, water: kind.startsWith('Reef'), tall: 1.0 });
add('Lamb_Feature_Oasis', () => oasis(3), 'body', { note: '绿洲', tall: 1.2 });
add('Lamb_Feature_IceFloe', () => iceFloe(4), 'body', { note: '浮冰', water: true, tall: 1.0 });
add('Lamb_Feature_GeoVent', () => geoVent(5), 'body', { note: '地热裂缝', tall: 1.0 });
add('Lamb_Feature_Volcano', () => volcano(6), 'body', { note: '火山', tall: 1.4 });

// ---------- 第 8 批：天然神迹（WonderLook.csv 的 Main / Side / Cap / Skirt） ----------
BATCH = 8;
const WATER_NW = new Set(['BoneReef', 'TearLake', 'StillSea', 'HiddenBay', 'MawAbyss']);
for (const id of Object.keys(NATURAL)) {
	add(`Lamb_NW_${id}_Main`, () => naturalWonder(id, 'Main'), 'body', { note: `${id} 主格`, water: WATER_NW.has(id), tall: 2.2 });
	if (NATURAL[id][1]) add(`Lamb_NW_${id}_Side`, () => naturalWonder(id, 'Side'), 'body', { note: `${id} 侧格`, water: WATER_NW.has(id), tall: 2.0 });
}
for (const k of Object.keys(CAPS)) add(`Lamb_NW_Cap_${k}`, () => cap(k), 'body', { note: `高台 ${k}`, tall: 1 });
for (const k of Object.keys(SKIRTS)) add(`Lamb_NW_Skirt_${k}`, () => skirt(k), 'body', { note: `侧壁 ${k}`, tall: 1 });

// ---------- 第 9 批：构筑神迹（Lamb_CW_<Id>，渲染器按这个名字找） ----------
BATCH = 9;
for (const id of Object.keys(WONDERS)) add(`Lamb_CW_${id}`, civ => builtWonder(id, { civ }), 'body', { note: id, tall: 2.8 });

export const STYLE_MODELS = M;
