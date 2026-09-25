// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ResourceTypes.h"
#include "Progress/CivilizationProgress.h"

namespace XWResources
{

using ET = ETerrainType;
using EF = EFeatureType;
using EE = EElevationType;
using EC = EResourceClass;

const TArray<FResourceDefinition>& GetAll()
{
	// ⚠️⚠️ 奖励与战略两类是**文明6 的真数据**（2026-09-01 上网核对过，
	//      来源 CivFanatics 资源表 + Civ Wiki），不要凭印象改。
	//
	// ⭐ 核对时抓到我记错的两条，都很反直觉，记在这里免得又改回去：
	//      铁 Iron   → **科技 +1**，不是生产力
	//      铝 Aluminum → **科技 +1**，不是生产力
	//    （wiki 原话：很少有资源能给科技，直到铝出现）
	//    还有：玉米 Maize 给的是**金币 +2**，是唯一"用农场改良却产金币"的资源。
	//
	// ⚠️ 安抚物那一类**不是**文明6 的奢侈资源。
	//    本作里它是**采集点** —— 走过去拾取，掷出一件带品级与词条的实物。
	//    所以它在这张表里只有"哪里能采"，没有产出（产出的是物品，不是地块）。
	static const TArray<FResourceDefinition> Table = []()
	{
		TArray<FResourceDefinition> Out;

		auto Add = [&Out](const TCHAR* Id, const TCHAR* Name, EC Class, float Weight,
			TArray<ET> Terrains = {}, TArray<EF> Features = {},
			TArray<EE> Elevations = {}) -> FResourceDefinition&
		{
			FResourceDefinition& Def = Out.AddDefaulted_GetRef();
			Def.Name = FName(Id);
			Def.DisplayName = Name;
			Def.Class = Class;
			Def.Weight = Weight;
			Def.AllowedTerrains = MoveTemp(Terrains);
			Def.AllowedFeatures = MoveTemp(Features);
			Def.AllowedElevations = MoveTemp(Elevations);
			return Def;
		};

		// ==================================================================
		// 奖励资源（文明6 真数据）—— 11 种
		// ==================================================================
		Add(TEXT("Wheat"), TEXT("小麦"), EC::Bonus, 1.0f)
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Rice"), TEXT("稻米"), EC::Bonus, 1.0f)
			.Yields.Set(EYieldType::Food, 1.0f);

		// ⭐ 唯一"用农场改良却产金币"的资源
		Add(TEXT("Maize"), TEXT("玉米"), EC::Bonus, 0.8f)
			.Yields.Set(EYieldType::Gold, 2.0f);

		Add(TEXT("Bananas"), TEXT("香蕉"), EC::Bonus, 0.8f)
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Cattle"), TEXT("牛"), EC::Bonus, 1.0f)
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Sheep"), TEXT("绵羊"), EC::Bonus, 1.0f)
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Deer"), TEXT("鹿"), EC::Bonus, 0.9f)
			.Yields.Set(EYieldType::Production, 1.0f);

		Add(TEXT("Fish"), TEXT("鱼"), EC::Bonus, 1.2f)
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Crabs"), TEXT("螃蟹"), EC::Bonus, 1.0f)
			.Yields.Set(EYieldType::Gold, 2.0f);

		Add(TEXT("Stone"), TEXT("石材"), EC::Bonus, 1.0f)
			.Yields.Set(EYieldType::Production, 1.0f);

		Add(TEXT("Copper"), TEXT("铜"), EC::Bonus, 0.9f)
			.Yields.Set(EYieldType::Gold, 2.0f);

		// ==================================================================
		// 战略资源（文明6 真数据）—— 7 种，⭐ 存量积累制
		// ==================================================================
		{
			FResourceDefinition& Horses = Add(TEXT("Horses"), TEXT("马"),
				EC::Strategic, 1.0f);
			Horses.Yields.Set(EYieldType::Food, 1.0f);
			Horses.Yields.Set(EYieldType::Production, 1.0f);
			Horses.StockpilePerTurn = 2.0f;   // civilopedia：改良后每回合 +2
		}

		// ⭐⭐ 铁给的是**科技**，不是生产力 —— 反直觉，核对过的
		Add(TEXT("Iron"), TEXT("铁"), EC::Strategic, 1.0f)
			.Yields.Set(EYieldType::Science, 1.0f);
		Out.Last().StockpilePerTurn = 2.0f;   // civilopedia：改良后每回合 +2

		{
			FResourceDefinition& Niter = Add(TEXT("Niter"), TEXT("硝石"),
				EC::Strategic, 0.8f);
			Niter.Yields.Set(EYieldType::Food, 1.0f);
			Niter.Yields.Set(EYieldType::Production, 1.0f);
			Niter.StockpilePerTurn = 2.0f;   // civilopedia：改良后每回合 +2
		}

		Add(TEXT("Coal"), TEXT("煤炭"), EC::Strategic, 0.8f)
			.Yields.Set(EYieldType::Production, 2.0f);
		Out.Last().StockpilePerTurn = 3.0f;   // civilopedia：改良后每回合 +3

		Add(TEXT("Oil"), TEXT("石油"), EC::Strategic, 0.7f)
			.Yields.Set(EYieldType::Production, 3.0f);
		Out.Last().StockpilePerTurn = 3.0f;   // civilopedia：改良后每回合 +3

		// ⭐⭐ 铝同样给**科技**
		Add(TEXT("Aluminum"), TEXT("铝"), EC::Strategic, 0.7f)
			.Yields.Set(EYieldType::Science, 1.0f);
		Out.Last().StockpilePerTurn = 2.0f;   // civilopedia：改良后每回合 +2

		Add(TEXT("Uranium"), TEXT("铀"), EC::Strategic, 0.5f)
			.Yields.Set(EYieldType::Production, 2.0f);
		Out.Last().StockpilePerTurn = 3.0f;   // civilopedia：改良后每回合 +3

		// ==================================================================
		// ⭐⭐ 安抚物采集点 —— **本作独有，不是文明6 的奢侈资源**
		// ==================================================================
		//
		// ⚠️ 这一类**地块本身不产出任何东西**。
		//    产出的是"走过去能采到一件带品级与词条的实物"。
		//    所以下面每一行只回答一个问题：**在什么地方能采到**。
		//
		// ⏳ 名字是占位的（用户定：用我们自己的名字，先占位）。
		//
		// ⭐⭐ 这是**挖宝玩法**（2026-09-01 用户定）：
		//    `AppeasementRarityBoost` 决定这个点位掷出高品级的倍率。
		//    ⚠️ 越危险、越偏远的点位给得越高 —— 于是"跑三十格去山里那块静默矿"
		//       是一个有回报的决定，而不只是多走几步路。
		//
		// ⚠️ 权重（第 4 个参数）管的是"地图上有多少块"，
		//    Boost 管的是"每块掷出好货的概率"。两者刻意反着走：
		//    ⭐ 好点位又少又远，才叫挖宝。
		Add(TEXT("Balm.Ashsalt"), TEXT("灰盐"), EC::Appeasement, 1.2f,
			{ ET::Desert })
			.AppeasementRarityBoost = 1.0f;                    // 基准：常见、平庸

		Add(TEXT("Balm.Tidebone"), TEXT("潮骨"), EC::Appeasement, 1.1f,
			{ ET::Coast })
			.AppeasementRarityBoost = 1.1f;

		Add(TEXT("Balm.Dreamresin"), TEXT("梦脂"), EC::Appeasement, 1.0f,
			{}, { EF::Rainforest })
			.AppeasementRarityBoost = 1.4f;

		Add(TEXT("Balm.Graveflower"), TEXT("冢花"), EC::Appeasement, 0.7f,
			{}, { EF::Marsh })
			.AppeasementRarityBoost = 2.0f;

		Add(TEXT("Balm.Stillfrost"), TEXT("止息霜"), EC::Appeasement, 0.6f,
			{ ET::Tundra, ET::Snow })
			.AppeasementRarityBoost = 2.6f;                    // 冻土深处

		// ⭐ 最稀少、最偏远、掷得最好 —— 这一块是"值得为它派人跑一趟"的
		Add(TEXT("Balm.Quietore"), TEXT("静默矿"), EC::Appeasement, 0.4f,
			{}, {}, { EE::Mountains, EE::Hills })
			.AppeasementRarityBoost = 4.0f;

		// ==================================================================
		// ⭐⭐ 奢侈品（2026-09-21）—— **安宁度的来源**
		// ==================================================================
		//
		// ⚠️⚠️ 与上面的安抚物**是两条线**：⭐ 安抚物压制疯狂、给理性容量，
		//    ⭐⭐ 奢侈品让城里的人过得下去（安宁度）。
		//
		// 【⭐ 用户 2026-09-21 定：**先按文明6 的原版落地**】
		//
		//   ⭐ 名单是文明6 的 **34 种全部奢侈资源**。⚠️ 其中 6 种在文明6 不长在地图上
		//      （大商人 / 城邦产出），⭐ 用户 2026-09-21 定「**获取途径和普通的放到一起去**」，
		//      所以它们也在地图上采 —— 见本段末尾那一组。
		//
		//   ⭐ 每种 **+1 安宁度**（文明6 原值），⚠️ 香水 / 肉桂 / 丁香 **+2**（见末尾说明）。
		//   ⚠️⚠️ 但**覆盖规则不同**：文明6 是一种资源只覆盖 4 座城，
		//      ⭐⭐ 本作**直接覆盖全文明**（用户定）。
		//
		// 【放置规则】2026-09-24 起照 civilopedia 资源页逐条抓，写在本表末尾的 Civ6Placements。
		//
		// ⚠️ 权重统一 1.0 —— ⭐ 28 种平分这一类的名额，不做稀有度分层
		//    （安抚物那边的挖宝分层是另一条线的设计）。
		auto AddLux = [&Add](const TCHAR* Id, const TCHAR* Name,
			TArray<ET> Terrains = {}, TArray<EF> Features = {},
			TArray<EE> Elevations = {})
		{
			Add(Id, Name, EC::Luxury, 1.0f,
				MoveTemp(Terrains), MoveTemp(Features), MoveTemp(Elevations))
				.Serenity = 1.0f;          // ⭐ 文明6 原值：每种 +1
		};

		// --- 种植园类（文明6：Plantation）---
		AddLux(TEXT("Lux.Citrus"),   TEXT("柑橘"));
		AddLux(TEXT("Lux.Cocoa"),    TEXT("可可"));
		AddLux(TEXT("Lux.Coffee"),   TEXT("咖啡"));
		AddLux(TEXT("Lux.Cotton"),   TEXT("棉花"));
		AddLux(TEXT("Lux.Dyes"),     TEXT("染料"));
		AddLux(TEXT("Lux.Incense"),  TEXT("熏香"));
		AddLux(TEXT("Lux.Olives"),   TEXT("橄榄"));
		AddLux(TEXT("Lux.Silk"),     TEXT("丝绸"));
		AddLux(TEXT("Lux.Spices"),   TEXT("香料"));
		AddLux(TEXT("Lux.Sugar"),    TEXT("糖"));
		AddLux(TEXT("Lux.Tea"),      TEXT("茶叶"));
		AddLux(TEXT("Lux.Tobacco"),  TEXT("烟草"));
		AddLux(TEXT("Lux.Wine"),     TEXT("葡萄酒"));

		// --- 矿类（文明6：Mine）---
		AddLux(TEXT("Lux.Amber"),    TEXT("琥珀"));
		AddLux(TEXT("Lux.Diamonds"), TEXT("钻石"));
		AddLux(TEXT("Lux.Jade"),     TEXT("玉石"));
		AddLux(TEXT("Lux.Mercury"),  TEXT("汞"));
		AddLux(TEXT("Lux.Salt"),     TEXT("盐"));
		AddLux(TEXT("Lux.Silver"),   TEXT("白银"));

		// --- 营地类（文明6：Camp）---
		AddLux(TEXT("Lux.Furs"),     TEXT("毛皮"));
		AddLux(TEXT("Lux.Honey"),    TEXT("蜂蜜"));
		AddLux(TEXT("Lux.Ivory"),    TEXT("象牙"));
		AddLux(TEXT("Lux.Truffles"), TEXT("松露"));

		// --- 采石场类（文明6：Quarry）---
		AddLux(TEXT("Lux.Gypsum"),   TEXT("石膏"));
		AddLux(TEXT("Lux.Marble"),   TEXT("大理石"));

		// --- 渔船类（文明6：Fishing Boats）---
		AddLux(TEXT("Lux.Pearls"),   TEXT("珍珠"));
		AddLux(TEXT("Lux.Turtles"),  TEXT("海龟"));
		AddLux(TEXT("Lux.Whales"),   TEXT("鲸鱼"));

		// --- ⭐ 原本靠大商人 / 城邦获得的 6 种（2026-09-21 用户定：也放进地图采集）---
		//
		//   > 用户：「靠大商人和城邦的，**种类效果保留**，**获取途径和普通的放到一起去**」
		//
		//   ⭐ 文明6 里它们不长在地图上：化妆品 / 牛仔裤 / 香水 / 玩具是**大商人退休**的产出，
		//      肉桂 / 丁香来自**桑给巴尔城邦**。⚠️ 本作这两条渠道都没有，
		//      ⭐⭐ 所以按用户定的，改成和其余 28 种一样在地图上采。
		//
		//   ⚠️⚠️ **「种类效果保留」的落地方式**：文明6 里香水 / 肉桂 / 丁香覆盖 **6 座城**，
		//      其余覆盖 4 座 —— ⭐ 而本作已定**覆盖全文明**，这个差异**被拉平了**。
		//      ⭐⭐ 所以把那一层差异挪到**安宁度**上：这三种给 **+2**，其余 +1。
		//      ⏳ 这是我的映射，⚠️ 不是文明6 原值，用户可推翻。
		AddLux(TEXT("Lux.Cosmetics"), TEXT("化妆品"), { ET::Grassland, ET::Plains });
		AddLux(TEXT("Lux.Jeans"),     TEXT("牛仔裤"), { ET::Grassland, ET::Plains });
		AddLux(TEXT("Lux.Toys"),      TEXT("玩具"),   {}, { EF::Forest });

		// ⭐ 这三种在文明6 覆盖 6 座城（其余 4 座）—— 差异挪到安宁度上
		Add(TEXT("Lux.Perfume"),  TEXT("香水"), EC::Luxury, 1.0f,
			{ ET::Grassland, ET::Plains }).Serenity = 2.0f;
		Add(TEXT("Lux.Cinnamon"), TEXT("肉桂"), EC::Luxury, 1.0f,
			{}, { EF::Rainforest }).Serenity = 2.0f;
		Add(TEXT("Lux.Cloves"),   TEXT("丁香"), EC::Luxury, 1.0f,
			{}, { EF::Rainforest }).Serenity = 2.0f;

		// ==================================================================
		// ⭐ 放置规则：照 civilopedia 资源页「放置」栏（2026-09-24 逐页抓取，46 种）
		// ==================================================================
		//
		//   文明6 的规则：一格**有地貌就只看地貌**，**没有地貌才看地形 + 起伏**。
		//   ⚠️ 上面各条 Add 不再带地形参数 —— 旧的「地形 × 地貌 × 起伏」笛卡尔积
		//      表达不了「平原平地 或 沙漠丘陵」这类组合，而且好几条是按改良类型推的、不是查的。
		//   ⚠️ 「海岸」只放海岸格，不放湖泊（civilopedia 的海岸与湖泊是同一页，
		//      但页面不说哪些资源会长在湖里，保守处理）。
		//   ⚠️ 没在这张表里的 12 种仍走 Allowed*：安抚物 6 种（本作独有）与
		//      肉桂 · 丁香 · 麝香 · 亚麻 · 檀香 · 香水（文明6 地图上不长，页面没有「放置」栏）。
		{
			auto T = [](ET Terrain, EE Elevation)
			{
				FResourcePlacement P; P.Terrain = Terrain; P.Elevation = Elevation; return P;
			};
			auto F = [](EF Feature)
			{
				FResourcePlacement P; P.Feature = Feature; return P;
			};
			auto FP = [](ET Terrain)   // 泛滥平原分沙漠 / 草原 / 平原三种
			{
				FResourcePlacement P; P.Terrain = Terrain; P.Feature = EF::Floodplains; return P;
			};

			const TMap<FName, TArray<FResourcePlacement>> Civ6Placements =
			{
			{ TEXT("Wheat"), { T(ET::Plains, EE::Flat), FP(ET::Plains), FP(ET::Desert) } },
			{ TEXT("Rice"), { F(EF::Marsh), T(ET::Grassland, EE::Flat), FP(ET::Grassland) } },
			{ TEXT("Maize"), { T(ET::Plains, EE::Flat), FP(ET::Plains), T(ET::Grassland, EE::Flat), FP(ET::Grassland) } },
			{ TEXT("Bananas"), { F(EF::Rainforest) } },
			{ TEXT("Cattle"), { T(ET::Grassland, EE::Flat) } },
			{ TEXT("Sheep"), { T(ET::Tundra, EE::Hills), T(ET::Plains, EE::Hills), T(ET::Desert, EE::Hills), T(ET::Grassland, EE::Hills) } },
			{ TEXT("Deer"), { T(ET::Tundra, EE::Flat), T(ET::Tundra, EE::Hills), F(EF::Forest) } },
			{ TEXT("Fish"), { T(ET::Coast, EE::Num), F(EF::Reef) } },
			{ TEXT("Crabs"), { T(ET::Coast, EE::Num) } },
			{ TEXT("Stone"), { T(ET::Grassland, EE::Flat), T(ET::Grassland, EE::Hills) } },
			{ TEXT("Copper"), { T(ET::Tundra, EE::Hills), T(ET::Plains, EE::Hills), T(ET::Desert, EE::Hills), T(ET::Grassland, EE::Hills), T(ET::Snow, EE::Hills) } },
			{ TEXT("Horses"), { T(ET::Plains, EE::Flat), T(ET::Grassland, EE::Flat) } },
			{ TEXT("Iron"), { T(ET::Tundra, EE::Hills), T(ET::Plains, EE::Hills), T(ET::Desert, EE::Hills), T(ET::Grassland, EE::Hills) } },
			{ TEXT("Niter"), { T(ET::Tundra, EE::Flat), T(ET::Plains, EE::Flat), FP(ET::Plains), T(ET::Desert, EE::Flat), T(ET::Grassland, EE::Flat), FP(ET::Grassland) } },
			{ TEXT("Coal"), { T(ET::Plains, EE::Hills), F(EF::Forest), T(ET::Grassland, EE::Hills) } },
			{ TEXT("Oil"), { T(ET::Tundra, EE::Flat), T(ET::Desert, EE::Flat), FP(ET::Desert), F(EF::Marsh), T(ET::Coast, EE::Num), T(ET::Snow, EE::Flat) } },
			{ TEXT("Aluminum"), { T(ET::Plains, EE::Flat), T(ET::Desert, EE::Flat), T(ET::Desert, EE::Hills), F(EF::Rainforest) } },
			{ TEXT("Uranium"), { T(ET::Tundra, EE::Flat), T(ET::Tundra, EE::Hills), T(ET::Plains, EE::Flat), T(ET::Plains, EE::Hills), F(EF::Forest), T(ET::Desert, EE::Flat), T(ET::Desert, EE::Hills), T(ET::Grassland, EE::Flat), T(ET::Grassland, EE::Hills), F(EF::Rainforest), T(ET::Snow, EE::Flat), T(ET::Snow, EE::Hills) } },
			{ TEXT("Lux.Citrus"), { T(ET::Plains, EE::Flat), T(ET::Grassland, EE::Flat) } },
			{ TEXT("Lux.Cocoa"), { F(EF::Rainforest) } },
			{ TEXT("Lux.Coffee"), { T(ET::Grassland, EE::Flat), F(EF::Rainforest) } },
			{ TEXT("Lux.Cotton"), { T(ET::Plains, EE::Flat), FP(ET::Plains), FP(ET::Desert), T(ET::Grassland, EE::Flat), FP(ET::Grassland) } },
			{ TEXT("Lux.Dyes"), { F(EF::Forest), F(EF::Rainforest) } },
			{ TEXT("Lux.Incense"), { T(ET::Plains, EE::Flat), T(ET::Desert, EE::Flat) } },
			{ TEXT("Lux.Olives"), { T(ET::Grassland, EE::Flat) } },
			{ TEXT("Lux.Silk"), { F(EF::Forest) } },
			{ TEXT("Lux.Spices"), { F(EF::Forest), F(EF::Rainforest) } },
			{ TEXT("Lux.Sugar"), { FP(ET::Plains), FP(ET::Desert), F(EF::Marsh), FP(ET::Grassland) } },
			{ TEXT("Lux.Tea"), { T(ET::Grassland, EE::Flat), T(ET::Grassland, EE::Hills) } },
			{ TEXT("Lux.Tobacco"), { T(ET::Plains, EE::Flat), F(EF::Forest), T(ET::Grassland, EE::Flat), F(EF::Rainforest) } },
			{ TEXT("Lux.Wine"), { T(ET::Plains, EE::Flat), F(EF::Forest), T(ET::Grassland, EE::Flat) } },
			{ TEXT("Lux.Amber"), { F(EF::Forest), T(ET::Coast, EE::Num), F(EF::Rainforest) } },
			{ TEXT("Lux.Diamonds"), { T(ET::Tundra, EE::Hills), T(ET::Plains, EE::Hills), T(ET::Desert, EE::Hills), T(ET::Grassland, EE::Hills), F(EF::Rainforest) } },
			{ TEXT("Lux.Jade"), { T(ET::Tundra, EE::Flat), T(ET::Plains, EE::Flat), T(ET::Grassland, EE::Flat) } },
			{ TEXT("Lux.Mercury"), { T(ET::Plains, EE::Flat) } },
			{ TEXT("Lux.Salt"), { T(ET::Tundra, EE::Flat), T(ET::Plains, EE::Flat), T(ET::Desert, EE::Flat) } },
			{ TEXT("Lux.Silver"), { T(ET::Tundra, EE::Flat), T(ET::Tundra, EE::Hills), T(ET::Desert, EE::Flat), T(ET::Desert, EE::Hills) } },
			{ TEXT("Lux.Furs"), { T(ET::Tundra, EE::Flat), F(EF::Forest) } },
			{ TEXT("Lux.Honey"), { T(ET::Plains, EE::Flat), T(ET::Grassland, EE::Flat) } },
			{ TEXT("Lux.Ivory"), { T(ET::Plains, EE::Flat), T(ET::Plains, EE::Hills), F(EF::Forest), T(ET::Desert, EE::Flat), F(EF::Rainforest) } },
			{ TEXT("Lux.Truffles"), { F(EF::Forest), F(EF::Marsh), F(EF::Rainforest) } },
			{ TEXT("Lux.Gypsum"), { T(ET::Tundra, EE::Hills), T(ET::Plains, EE::Flat), T(ET::Plains, EE::Hills), T(ET::Desert, EE::Hills) } },
			{ TEXT("Lux.Marble"), { T(ET::Plains, EE::Hills), T(ET::Grassland, EE::Flat), T(ET::Grassland, EE::Hills) } },
			{ TEXT("Lux.Pearls"), { T(ET::Coast, EE::Num) } },
			{ TEXT("Lux.Turtles"), { F(EF::Reef) } },
			{ TEXT("Lux.Whales"), { T(ET::Coast, EE::Num) } },
			};

			for (FResourceDefinition& Def : Out)
			{
				if (const TArray<FResourcePlacement>* Found = Civ6Placements.Find(Def.Name))
				{
					Def.Placements = *Found;
				}
			}
		}

		// ==================================================================
		// ⭐ 奢侈品的地块产出：照 civilopedia 资源页「特点」栏（2026-09-24，28 种）
		// ==================================================================
		//   ⚠️ 原先奢侈品只给安宁度、没有地块产出。
		//   ⭐ 肉桂 · 丁香 · 麝香 · 亚麻 · 檀香 · 香水在文明6 **没有地块产出**（页面只列宜居度），
		//      用户 2026-09-24 定「要给数值，你看着给」—— 这六行是**本作值**，照文明6 奢侈品的常见档位
		//      （+1 文化 / 信仰 / 科技、+2 食物、+3 金币、+1 +1）按物种本身配。
		//   ⚠️ 代码 id 仍是旧的 Cosmetics / Jeans / Toys（= 麝香 / 亚麻 / 檀香），改名在 ER-2-1。
		{
			using EY = EYieldType;
			const TMap<FName, TArray<TPair<EY, float>>> Civ6LuxuryYields =
			{
				{ TEXT("Lux.Amber"),    { { EY::Culture, 1.0f } } },
				{ TEXT("Lux.Citrus"),   { { EY::Food, 2.0f } } },
				{ TEXT("Lux.Cocoa"),    { { EY::Gold, 3.0f } } },
				{ TEXT("Lux.Coffee"),   { { EY::Culture, 1.0f } } },
				{ TEXT("Lux.Cotton"),   { { EY::Gold, 3.0f } } },
				{ TEXT("Lux.Diamonds"), { { EY::Gold, 3.0f } } },
				{ TEXT("Lux.Dyes"),     { { EY::Faith, 1.0f } } },
				{ TEXT("Lux.Furs"),     { { EY::Food, 1.0f }, { EY::Gold, 1.0f } } },
				{ TEXT("Lux.Gypsum"),   { { EY::Production, 1.0f }, { EY::Gold, 1.0f } } },
				{ TEXT("Lux.Honey"),    { { EY::Food, 2.0f } } },
				{ TEXT("Lux.Incense"),  { { EY::Faith, 1.0f } } },
				{ TEXT("Lux.Ivory"),    { { EY::Production, 1.0f }, { EY::Gold, 1.0f } } },
				{ TEXT("Lux.Jade"),     { { EY::Culture, 1.0f } } },
				{ TEXT("Lux.Marble"),   { { EY::Culture, 1.0f } } },
				{ TEXT("Lux.Mercury"),  { { EY::Science, 1.0f } } },
				{ TEXT("Lux.Olives"),   { { EY::Production, 1.0f }, { EY::Gold, 1.0f } } },
				{ TEXT("Lux.Pearls"),   { { EY::Faith, 1.0f } } },
				{ TEXT("Lux.Salt"),     { { EY::Food, 1.0f }, { EY::Gold, 1.0f } } },
				{ TEXT("Lux.Silk"),     { { EY::Culture, 1.0f } } },
				{ TEXT("Lux.Silver"),   { { EY::Gold, 3.0f } } },
				{ TEXT("Lux.Spices"),   { { EY::Food, 2.0f } } },
				{ TEXT("Lux.Sugar"),    { { EY::Food, 2.0f } } },
				{ TEXT("Lux.Tea"),      { { EY::Science, 1.0f } } },
				{ TEXT("Lux.Tobacco"),  { { EY::Faith, 1.0f } } },
				{ TEXT("Lux.Truffles"), { { EY::Gold, 3.0f } } },
				{ TEXT("Lux.Turtles"),  { { EY::Science, 1.0f } } },
				{ TEXT("Lux.Whales"),   { { EY::Production, 1.0f }, { EY::Gold, 1.0f } } },
				{ TEXT("Lux.Wine"),     { { EY::Food, 1.0f }, { EY::Gold, 1.0f } } },
				// ⬇ 本作值（文明6 无地块产出）
				{ TEXT("Lux.Cinnamon"),  { { EY::Food, 2.0f } } },                          // 香料类，同香料
				{ TEXT("Lux.Cloves"),    { { EY::Science, 1.0f } } },                       // 自古入药
				{ TEXT("Lux.Cosmetics"), { { EY::Gold, 3.0f } } },                          // 麝香：极贵的贸易品
				{ TEXT("Lux.Jeans"),     { { EY::Production, 1.0f }, { EY::Gold, 1.0f } } }, // 亚麻：纤维与油料
				{ TEXT("Lux.Toys"),      { { EY::Faith, 1.0f } } },                         // 檀香：寺庙焚香
				{ TEXT("Lux.Perfume"),   { { EY::Culture, 1.0f } } },                       // 香水
			};
			for (FResourceDefinition& Def : Out)
			{
				if (const TArray<TPair<EY, float>>* Found = Civ6LuxuryYields.Find(Def.Name))
				{
					for (const TPair<EY, float>& Pair : *Found)
					{
						Def.Yields.Set(Pair.Key, Pair.Value);
					}
				}
			}
		}

		// --- 资源显示（2026-09-26，civilopedia「被解锁」栏；资源表第 17 行）---
		//
		//   远古：马 放牧（Tech.AnimalHusbandry）· 铁 冶铜（Tech.BronzeWorking）。
		//   ⚠️ 其余五种挂的是后面时代的文明6 节点 id，星位图还没做到那里，
		//      所以**现在谁也看不见** —— 做到那个时代时按星位图对上 id。
		{
			static const TPair<const TCHAR*, const TCHAR*> Reveals[] = {
				{ TEXT("Horses"),   TEXT("Tech.AnimalHusbandry") },
				{ TEXT("Iron"),     TEXT("Tech.BronzeWorking") },
				{ TEXT("Niter"),    TEXT("Tech.MilitaryEngineering") },
				{ TEXT("Coal"),     TEXT("Tech.Industrialization") },
				{ TEXT("Oil"),      TEXT("Tech.Refining") },
				{ TEXT("Aluminum"), TEXT("Tech.Radio") },
				{ TEXT("Uranium"),  TEXT("Tech.CombinedArms") },
			};
			for (FResourceDefinition& Def : Out)
			{
				for (const TPair<const TCHAR*, const TCHAR*>& Pair : Reveals)
				{
					if (Def.Name == Pair.Key) { Def.RevealedBy = Pair.Value; }
				}
			}
		}

		return Out;
	}();

	return Table;
}

/**
 * ⚠️ 派生索引，不进存档 —— 与地块占位索引、相邻缓存、解锁反向索引同一套处理。
 */
bool IsVisibleTo(const FResourceDefinition& Def, const FCivilizationProgress* Viewer)
{
	if (!Viewer || Def.RevealedBy.IsNone())
	{
		return true;
	}
	return Viewer->HasResearched(Def.RevealedBy);
}

const FResourceDefinition* Find(FResourceId Id)
{
	const TArray<FResourceDefinition>& All = GetAll();
	return All.IsValidIndex(Id.AsInt()) ? &All[Id.AsInt()] : nullptr;
}

const FResourceDefinition* Find(FName Name)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FResourceDefinition>& All = GetAll();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Name, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Name);
	return Found ? &GetAll()[*Found] : nullptr;
}

FResourceId FindId(FName Name)
{
	const TArray<FResourceDefinition>& All = GetAll();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Name == Name)
		{
			return FResourceId(static_cast<int16>(i));
		}
	}
	return FResourceId();
}

} // namespace XWResources
