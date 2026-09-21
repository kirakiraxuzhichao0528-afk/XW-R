// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ResourceTypes.h"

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
		Add(TEXT("Wheat"), TEXT("小麦"), EC::Bonus, 1.0f,
			{ ET::Plains }, {}, { EE::Flat })
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Rice"), TEXT("稻米"), EC::Bonus, 1.0f,
			{ ET::Grassland }, {}, { EE::Flat })
			.Yields.Set(EYieldType::Food, 1.0f);

		// ⭐ 唯一"用农场改良却产金币"的资源
		Add(TEXT("Maize"), TEXT("玉米"), EC::Bonus, 0.8f,
			{ ET::Grassland, ET::Plains }, {}, { EE::Flat })
			.Yields.Set(EYieldType::Gold, 2.0f);

		Add(TEXT("Bananas"), TEXT("香蕉"), EC::Bonus, 0.8f,
			{}, { EF::Rainforest })
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Cattle"), TEXT("牛"), EC::Bonus, 1.0f,
			{ ET::Grassland }, {}, { EE::Flat })
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Sheep"), TEXT("绵羊"), EC::Bonus, 1.0f,
			{ ET::Desert, ET::Grassland, ET::Plains }, {}, { EE::Hills })
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Deer"), TEXT("鹿"), EC::Bonus, 0.9f,
			{ ET::Tundra }, { EF::None, EF::Forest })
			.Yields.Set(EYieldType::Production, 1.0f);

		Add(TEXT("Fish"), TEXT("鱼"), EC::Bonus, 1.2f,
			{ ET::Coast })
			.Yields.Set(EYieldType::Food, 1.0f);

		Add(TEXT("Crabs"), TEXT("螃蟹"), EC::Bonus, 1.0f,
			{ ET::Coast })
			.Yields.Set(EYieldType::Gold, 2.0f);

		Add(TEXT("Stone"), TEXT("石材"), EC::Bonus, 1.0f,
			{ ET::Grassland }, {}, { EE::Flat, EE::Hills })
			.Yields.Set(EYieldType::Production, 1.0f);

		Add(TEXT("Copper"), TEXT("铜"), EC::Bonus, 0.9f,
			{ ET::Desert, ET::Grassland, ET::Plains }, {}, { EE::Hills })
			.Yields.Set(EYieldType::Gold, 2.0f);

		// ==================================================================
		// 战略资源（文明6 真数据）—— 7 种，⭐ 存量积累制
		// ==================================================================
		{
			FResourceDefinition& Horses = Add(TEXT("Horses"), TEXT("马"),
				EC::Strategic, 1.0f, { ET::Grassland, ET::Plains }, {}, { EE::Flat });
			Horses.Yields.Set(EYieldType::Food, 1.0f);
			Horses.Yields.Set(EYieldType::Production, 1.0f);
			Horses.StockpilePerTurn = 1.0f;
		}

		// ⭐⭐ 铁给的是**科技**，不是生产力 —— 反直觉，核对过的
		Add(TEXT("Iron"), TEXT("铁"), EC::Strategic, 1.0f,
			{ ET::Desert, ET::Grassland, ET::Plains, ET::Tundra }, {}, { EE::Hills })
			.Yields.Set(EYieldType::Science, 1.0f);
		Out.Last().StockpilePerTurn = 1.0f;

		{
			FResourceDefinition& Niter = Add(TEXT("Niter"), TEXT("硝石"),
				EC::Strategic, 0.8f,
				{ ET::Desert, ET::Grassland, ET::Plains, ET::Tundra }, {}, { EE::Flat });
			Niter.Yields.Set(EYieldType::Food, 1.0f);
			Niter.Yields.Set(EYieldType::Production, 1.0f);
			Niter.StockpilePerTurn = 1.0f;
		}

		Add(TEXT("Coal"), TEXT("煤炭"), EC::Strategic, 0.8f,
			{ ET::Grassland, ET::Plains }, {}, { EE::Hills })
			.Yields.Set(EYieldType::Production, 2.0f);
		Out.Last().StockpilePerTurn = 1.0f;

		Add(TEXT("Oil"), TEXT("石油"), EC::Strategic, 0.7f,
			{ ET::Coast, ET::Desert, ET::Snow, ET::Tundra })
			.Yields.Set(EYieldType::Production, 3.0f);
		Out.Last().StockpilePerTurn = 1.0f;

		// ⭐⭐ 铝同样给**科技**
		Add(TEXT("Aluminum"), TEXT("铝"), EC::Strategic, 0.7f,
			{ ET::Desert })
			.Yields.Set(EYieldType::Science, 1.0f);
		Out.Last().StockpilePerTurn = 1.0f;

		Add(TEXT("Uranium"), TEXT("铀"), EC::Strategic, 0.5f)
			.Yields.Set(EYieldType::Production, 2.0f);
		Out.Last().StockpilePerTurn = 1.0f;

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
		// ⏳ 名字与分布都是**占位**（同安抚物的先例：用户定"用我们自己的名字，先占位"）。
		// ⏳ 每种提供多少安宁度，等安宁度字段落地后填（🔗 H-98）。
		// ⚠️ 不给 `AppeasementRarityBoost` —— ⭐ 那是安抚物挖宝玩法的东西，奢侈品不走那条。
		Add(TEXT("Lux.Amberwine"), TEXT("琥珀酒"), EC::Luxury, 1.2f,
			{ ET::Grassland });

		Add(TEXT("Lux.Honeyreed"), TEXT("蜜苇"), EC::Luxury, 1.1f,
			{ ET::Plains });

		Add(TEXT("Lux.Bellfruit"), TEXT("铃果"), EC::Luxury, 1.0f,
			{}, { EF::Forest });

		Add(TEXT("Lux.Warmfur"), TEXT("暖裘"), EC::Luxury, 0.9f,
			{ ET::Tundra, ET::Snow });

		Add(TEXT("Lux.Sunstone"), TEXT("曦石"), EC::Luxury, 0.7f,
			{}, {}, { EE::Hills });

		Add(TEXT("Lux.Seasilk"), TEXT("海绸"), EC::Luxury, 0.6f,
			{ ET::Coast });

		return Out;
	}();

	return Table;
}

/**
 * ⚠️ 派生索引，不进存档 —— 与地块占位索引、相邻缓存、解锁反向索引同一套处理。
 */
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
