// 展示页「区域与建筑」分类：一座都城的拼图（7 格高低错落）、每种区域单独看、各类建筑分组看。
// 楼位（底座不转时的 three 坐标）：后排中间 (0, -36)、前左 (-38, 30)、前右 (38, 30)（与 MapModels.csv 的偏移对应）。
const B = (name, x = 0, z = 0, s = 1) => ({ name: 'Prim_Bld_' + name, x, z, y: 3, s });
const D = (name) => ({ name: 'Prim_District_' + name });
const H = (name, x, z, rot = 0) => ({ name: 'Prim_House_' + name, x, z, y: 3, rot });
const BACK = [0, -36], FL = [-38, 30], FR = [38, 30];

/** 环形排 n 格（轴坐标） */
export function spiral(n) {
	const out = [[0, 0]];
	const dirs = [[1, 0], [1, -1], [0, -1], [-1, 0], [-1, 1], [0, 1]];
	for (let ring = 1; out.length < n; ring++) {
		let q = -ring, r = ring;
		for (let side = 0; side < 6 && out.length < n; side++) { for (let k = 0; k < ring && out.length < n; k++) { out.push([q, r]); q += dirs[side][0]; r += dirs[side][1]; } }
	}
	return out;
}
/** 一排楼各占一格（草地），用来分组看 */
function gallery(id, label, sub, names, ground = 'grass', pre = 'Prim_Bld_') {
	return { id, label, sub, text: '', height: 90, ring: ['grass', 'forest', 'plains'], ringN: 1, tiles: spiral(names.length).map(([q, r], i) => ({ q, r, ground, models: [{ name: pre + names[i], y: 0 }] })) };
}
const cityHouses = [H('Domus', -62, -6, 0.6), H('Insula', -50, 56, 0.3), H('Domus', 62, -8, -0.6), H('Insula', 54, 58, -0.3), H('Villa', -10, 70, 0), H('Domus', 20, 72, 0.1), H('Insula', -72, 24, 1.2), H('Insula', 74, 22, -1.2)];

export const CITY_SCENES = [
	{
		id: 'City.Capital', label: '都城（拼图）', sub: '7 格区域 · 高低错落', height: 130, ringN: 1, ring: ['grass', 'forest', 'plains'],
		text: '一座古典时代的都城：内城（王座大厅、方尖碑、家宅与民居）居中，四周是圣所、秘学院、行会区、王城、工匠区、英灵殿。区域底座铺满整格，外围街屋前排矮、后排高，格与格拼成一整片；叠上地形的高低差。点一格：窗一扇扇亮起来、烟囱冒烟、钟楼敲钟。',
		tiles: [
			{ q: 0, r: 0, ground: 'cobble', lift: 20, models: [D('CityCenter'), B('Palace', ...BACK), B('Monument', ...FR), B('Granary', ...FL), ...cityHouses] },
			{ q: 1, r: -1, ground: 'cobble', lift: 40, models: [D('HolySite'), B('Shrine', 0, 0), B('GrandTemple', -26, 28)] },
			{ q: 0, r: -1, ground: 'cobble', lift: 40, models: [D('Campus'), B('Library', ...BACK), B('SageAcademy', 0, 30)] },
			{ q: -1, r: 0, ground: 'cobble', lift: 20, models: [D('Commercial'), B('GuildHall', ...BACK), B('Market', 0, 30, 0.8)] },
			{ q: -1, r: 1, ground: 'cobble', lift: 0, models: [D('Workshop'), B('Smithy', 0, -20), B('Forgeworks', 0, 34)] },
			{ q: 0, r: 1, ground: 'cobble', lift: 0, models: [D('Encampment'), B('Barracks', 6, -38), B('KnightsHall', -34, 26), B('TourneyGround', 34, 26)] },
			{ q: 1, r: 0, ground: 'cobble', lift: 20, models: [D('GovernmentPlaza'), B('FealtyHall', ...BACK)] },
		],
	},
	...[['CityCenter', '内城', [B('Palace', ...BACK), B('Monument', ...FR), B('Granary', ...FL), ...cityHouses]], ['HolySite', '圣所', [B('Shrine', 0, 0), B('GrandTemple', -26, 28)]], ['Campus', '秘学院', [B('Library', ...BACK), B('SageAcademy', 0, 30)]], ['Encampment', '英灵殿', [B('Barracks', 6, -38), B('KnightsHall', -34, 26), B('TourneyGround', 34, 26)]], ['Preserve', '圣林', [B('Grove', 0, 0)]], ['GovernmentPlaza', '王城', [B('FealtyHall', ...BACK)]], ['Workshop', '工匠区', [B('Smithy', 0, -20), B('Forgeworks', 0, 34)]], ['Commercial', '行会区', [B('GuildHall', ...BACK), B('Market', 0, 30, 0.8)]], ['Harbor', '港湾', [B('Dockyard', -30, -40)]], ['Arena', '竞技场', [B('SandArena', 0, 0)]], ['BardPlaza', '诗坛广场', [B('BardStage', 0, -30)]], ['EnvoyQuarter', '使节区', [B('Embassy', ...BACK)]]]
		.map(([id, label, blds]) => ({ id: 'District.' + id, label, sub: '区域底座 + 楼位上的楼', text: '', height: 110, ringN: 1, ring: id === 'Harbor' ? ['sea', 'sea', 'grass'] : ['grass', 'cobble', 'forest'], tiles: [{ q: 0, r: 0, ground: id === 'Harbor' ? 'sea' : 'cobble', models: [D(id), ...blds] }] })),
	gallery('Bld.Ancient', '远古建筑', '早期中世纪：木构长屋、立石、塔楼', ['Palace', 'Monument', 'Granary', 'Shrine', 'Library', 'Barracks', 'Smithy', 'Grove', 'ElderHall', 'KingsTent']),
	gallery('Bld.God', '神的特色建筑', '九位神各换一栋', ['TideBaths', 'SerpentGranary', 'StoneEye', 'EmberForge', 'DreamHall', 'SlumberGrove', 'WindLodge', 'YellowLibrary']),
	gallery('Bld.Classical', '古典建筑', '罗曼到哥特石作', ['GrandTemple', 'SageAcademy', 'KnightsHall', 'TourneyGround', 'Forgeworks', 'GuildHall', 'Dockyard']),
	gallery('Bld.Regime', '政体格与领地格', '王城后排中间 · 内城', ['FealtyHall', 'DivineThrone', 'Senate', 'HouseOfNobles', 'LordsCastle', 'NobleManor']),
	gallery('Bld.Faith', '宗教格与其他', '按国教教义 · 补缺', ['QuietChapel', 'StarTower', 'WelcomingAltar', 'MoltingPool', 'BardStage', 'Embassy', 'Market', 'SandArena']),
	gallery('Bld.Houses', '民居', '按气候带与时代', ['Longhouse_A', 'Longhouse_B', 'Adobe', 'Stilt', 'LogSod', 'Domus', 'Insula', 'Villa', 'Courtyard', 'DongSon', 'Roundhouse', 'Broch'], 'grass', 'Prim_House_'),
	{ id: 'Bld.Walls', label: '城墙', sub: '远古 · 万门 · 古典（沿内城格边）', text: '', height: 70, ringN: 1, tiles: [0, 1, 2].map((i) => ({ q: i * 2 - 2, r: 0, ground: 'grass', models: [0, 1, 2, 3, 4, 5].map((e) => { const a = (e * 60 + 30) * Math.PI / 180; const kind = ['Ancient', 'Gate', 'Classical'][i]; return { name: `Prim_Wall_${kind}_${e === 1 ? 'Gate' : 'Straight'}`, x: Math.sin(a) * 100, z: Math.cos(a) * 100, rot: a - Math.PI / 2 }; }) })) },
];

// ---------------- 改良（每件一格，按所在地形铺地表）
const IMP = [['Farm', 'plains'], ['Mine', 'rock'], ['Quarry', 'rock'], ['Pasture', 'grass'], ['Camp', 'forest'], ['Plantation', 'grass'], ['FishingBoats', 'lake'], ['LumberMill', 'forest'], ['OilWell', 'sand'],
	['NomadTents', 'plains'], ['TideFishery', 'sea'], ['BurnField', 'ash'], ['WatchQuarry', 'rock'], ['SerpentDen', 'jungle'], ['DreamGarden', 'grass'], ['FrostMine', 'snow'], ['HunterCamp', 'tundra'], ['YellowFlowerField', 'plains'],
	['SlumberStones', 'forest'], ['StarPlatform', 'rock'], ['SacrificeStone', 'grass'], ['MoltingNest', 'marsh'], ['Outpost', 'grass']];
const STATES = ['Pillaged', 'Building1', 'Building2', 'Building3'];
const impScene = (id, label, list, pre = 'Prim_Imp_') => ({ id, label, sub: list.length + ' 件', text: '', height: 70, ringN: 1, ring: ['grass', 'forest', 'plains'], tiles: spiral(list.length).map(([q, r], i) => ({ q, r, ground: Array.isArray(list[i]) ? list[i][1] : 'grass', models: [{ name: pre + (Array.isArray(list[i]) ? list[i][0] : list[i]) }] })) });
export const IMP_SCENES = [impScene('Imp.Common', '通用改良', IMP.slice(0, 9)), impScene('Imp.God', '神的特色改良', IMP.slice(9, 18)), impScene('Imp.Doctrine', '教义改良与哨堡', IMP.slice(18)), impScene('Imp.States', '被破坏与工地', STATES, 'Prim_State_')];

// ---------------- 地块装饰（按地形带：每格撒几组，照游戏里一格 1 ~ 3 组；森林类铺满树）
const ring6 = (r) => [0, 1, 2, 3, 4, 5].map((k) => [Math.cos(k * 1.05 + 0.3) * r, Math.sin(k * 1.05 + 0.3) * r]);
const decorTile = (q, r, ground, names, { forest = false, seed = 1 } = {}) => {
	const models = [];
	if (forest) { let k = 0; for (const [x, z] of [[0, 0], ...ring6(40), ...ring6(76)]) { models.push({ name: names[(k++ + seed) % names.length], x: x + ((k * 7) % 9) - 4, z: z + ((k * 5) % 9) - 4, rot: k * 1.3 }); } }
	else { names.forEach((n, i) => { const a = i * 2.1 + seed; models.push({ name: n, x: Math.cos(a) * (i ? 52 : 10), z: Math.sin(a) * (i ? 52 : 10), rot: i * 1.7 }); }); }
	return { q, r, ground, models };
};
export const DECOR_SCENES = [
	{ id: 'Decor.Temperate', label: '温带：草原 · 平原 · 森林', sub: '成组单体与阔叶林', text: '', height: 60, ringN: 1, tiles: [decorTile(0, 0, 'grass', ['Prim_Group_Grass_Tree', 'Prim_Group_Grass_Flowers', 'Prim_Group_Grass_Bushes']), decorTile(1, 0, 'plains', ['Prim_Group_Plains_TallGrass', 'Prim_Group_Plains_Acacia', 'Prim_Group_Plains_Stones'], { seed: 2 }), decorTile(0, 1, 'forest', ['Prim_Tree_Oak', 'Prim_Tree_Oak', 'Prim_Tree_Beech', 'Prim_Tree_Ash', 'Prim_Bush_Forest'], { forest: true }), decorTile(1, -1, 'plains', ['Prim_Group_Plains_Needlegrass', 'Prim_Group_Plains_Sagebrush'], { seed: 3 }), decorTile(-1, 1, 'forest', ['Prim_Tree_Spruce_A', 'Prim_Tree_Spruce_B', 'Prim_Tree_Larch'], { forest: true, seed: 1 })] },
	{ id: 'Decor.Arid', label: '干旱：沙漠 · 绿洲', sub: '沙丘、柽柳、骆驼刺、梭梭', text: '', height: 60, ringN: 1, ring: ['sand', 'plains'], tiles: [decorTile(0, 0, 'sand', ['Prim_Group_Desert_Dune', 'Prim_Group_Desert_Tamarisk', 'Prim_Group_Desert_Rocks']), decorTile(1, 0, 'sand', ['Prim_Oasis_A']), decorTile(0, 1, 'sand', ['Prim_Group_Desert_CamelThorn', 'Prim_Group_Desert_Saxaul'], { seed: 2 }), decorTile(1, -1, 'sand', ['Prim_Oasis_B'])] },
	{ id: 'Decor.Cold', label: '寒带：苔原 · 雪地', sub: '灌丛、地衣石、草墩、雪松', text: '', height: 60, ringN: 1, ring: ['tundra', 'snow'], tiles: [decorTile(0, 0, 'tundra', ['Prim_Group_Tundra_Shrubs', 'Prim_Group_Tundra_LichenRocks', 'Prim_Group_Tundra_DeadTree']), decorTile(1, 0, 'tundra', ['Prim_Group_Tundra_DwarfWillow', 'Prim_Group_Tundra_Hummocks'], { seed: 2 }), decorTile(0, 1, 'snow', ['Prim_Group_Snow_Pines', 'Prim_Group_Snow_Rocks']), decorTile(1, -1, 'snow', ['Prim_Tree_SnowSpruce_A', 'Prim_Tree_SnowSpruce_B'], { forest: true })] },
	{ id: 'Decor.Wet', label: '湿热：雨林 · 沼泽 · 泛滥平原', sub: '板根大树、林下层、水塘、芦苇', text: '', height: 60, ringN: 1, ring: ['jungle', 'marsh', 'grass'], tiles: [decorTile(0, 0, 'jungle', ['Prim_Tree_Buttress_A', 'Prim_Tree_Buttress_B', 'Prim_Rain_Understory', 'Prim_Tree_Palm_A'], { forest: true }), decorTile(1, 0, 'marsh', ['Prim_Marsh_Pool', 'Prim_Group_Flood_Reeds', 'Prim_Tree_Cypress']), decorTile(0, 1, 'grass', ['Prim_Group_Flood_WetGrass', 'Prim_Group_Flood_Reeds'], { seed: 2 })] },
	{ id: 'Decor.Volcanic', label: '火山土 · 地热', sub: '蕨、苔石、焦木、玄武岩、喷口', text: '', height: 60, ringN: 1, ring: ['ash', 'rock'], tiles: [decorTile(0, 0, 'ash', ['Prim_Group_Volcanic_Ferns', 'Prim_Group_Volcanic_Snag', 'Prim_Basalt_Columns']), decorTile(1, 0, 'ash', ['Prim_VolcanoCrater']), decorTile(0, 1, 'rock', ['Prim_GeoVent_A', 'Prim_GeoVent_B', 'Prim_Group_Volcanic_MossRocks'], { seed: 2 })] },
	{ id: 'Decor.Water', label: '水上', sub: '芦苇、珊瑚、浮冰', text: '', height: 40, ringN: 1, ring: ['sea', 'lake'], tiles: [decorTile(0, 0, 'lake', ['Prim_Reeds_A', 'Prim_Reeds_B']), decorTile(1, 0, 'sea', ['Prim_Coral_A', 'Prim_Coral_B', 'Prim_Coral_C']), decorTile(0, 1, 'sea', ['Prim_IceFloe_A', 'Prim_IceFloe_B'])] },
];
