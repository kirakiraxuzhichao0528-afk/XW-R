// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ImprovementTypes.h"

namespace XWImprovements
{

using ET = ETerrainType;
using EF = EFeatureType;
using EE = EElevationType;

const TArray<FImprovementDef>& GetAll()
{
	// ⚠️⚠️ **文明6 真数据**，2026-09-01 上网查证过，不要凭印象改。
	//
	// ⭐ 查证时抓到进步树里一个错：
	//    **农场在文明6 里不需要任何科技**（开局就能建），
	//    灌溉解锁的是**种植园**。原先写成了"灌溉→农场"。
	//    ⭐ 于是农场在进步树里**不挂任何节点** ——
	//       「没有节点解锁它 = 不需要解锁」正好就是文明6 的行为。
	//
	// ⚠️⚠️ 2026-09-11 第二次上网核对（官方 wiki 的改良列表），又抓到五处：
	//    1. **种植园给金币 +2，不是 +1**
	//    2. **营地给金币 +2，不是 +1**
	//    3. 硝石在文明6 由**矿山**改良 —— 原先矿山的资源列表漏了它，
	//       于是硝石格永远配不上任何改良，战略存量拿不到
	//    4. 少了**伐木场**（机械学，森林）—— 森林格原先没有任何改良路径
	//    5. 少了**渔船**与**油井**。⭐ 渔船原先的缺席理由是"科技树还没有航海"，
	//       而 `Tech.Sailing` 早就在树里了 —— 那条注释已经过期。
	//
	// ⏳ 渔船与海上的油井目前**建不了**：水域对陆地单位不可通行（`MovementRules`），
	//    登船是海军那一块的事。数据先按文明6 摆对。
	static const TArray<FImprovementDef> Table = []()
	{
		TArray<FImprovementDef> Out;

		auto Add = [&Out](const TCHAR* Id, const TCHAR* Name, int32 BuildTurns)
			-> FImprovementDef&
		{
			FImprovementDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Id;
			Def.DisplayName = Name;
			Def.BuildTurns = BuildTurns;
			return Def;
		};

		// --- 农场：⭐ 无科技需求 ---
		{
			FImprovementDef& Farm = Add(TEXT("Farm"), TEXT("农场"), 4);
			Farm.Yields.Set(EYieldType::Food, 1.0f);
			Farm.Housing = 0.5f;
			Farm.AllowedTerrains = { ET::Grassland, ET::Plains };
			// ⚠️ 有林子就得先砍 —— 空地或泛滥平原才能开农田
			// ⭐ 2026-09-24（ER-1-6）：火山土是肥沃的土地，照样能种
			Farm.AllowedFeatures = { EF::None, EF::Floodplains, EF::VolcanicSoil };
			Farm.AllowedElevations = { EE::Flat };
			// ⭐ 泛滥平原一律能种，哪怕底下是沙漠（文明6 真行为）
			Farm.TerrainOverrideFeatures = { EF::Floodplains };
			Farm.ImprovedResources = { TEXT("Wheat"), TEXT("Rice"), TEXT("Maize") };
		}

		// --- 矿山：采矿 ---
		{
			FImprovementDef& Mine = Add(TEXT("Mine"), TEXT("矿山"), 5);
			Mine.Yields.Set(EYieldType::Production, 1.0f);
			// ⚠️ 同农场：林子底下的矿要先砍了树才挖得到
			Mine.AllowedFeatures = { EF::None, EF::VolcanicSoil };   // ⭐ 2026-09-24（ER-1-6）
			Mine.AllowedElevations = { EE::Hills };
			// ⚠️ 硝石也归矿山（2026-09-11 补上的那一个）
			Mine.ImprovedResources = {
				TEXT("Copper"), TEXT("Iron"), TEXT("Niter"), TEXT("Coal"),
				TEXT("Aluminum"), TEXT("Uranium") };
		}

		// --- 采石场：采矿 ---
		{
			FImprovementDef& Quarry = Add(TEXT("Quarry"), TEXT("采石场"), 5);
			Quarry.Yields.Set(EYieldType::Production, 1.0f);
			Quarry.bRequiresResource = true;
			Quarry.ImprovedResources = { TEXT("Stone") };
		}

		// --- 牧场：畜牧 ---
		{
			FImprovementDef& Pasture = Add(TEXT("Pasture"), TEXT("牧场"), 4);
			Pasture.Yields.Set(EYieldType::Production, 1.0f);
			Pasture.Housing = 0.5f;
			Pasture.bRequiresResource = true;
			Pasture.ImprovedResources = {
				TEXT("Cattle"), TEXT("Sheep"), TEXT("Horses") };
		}

		// --- 营地：畜牧。⚠️ 给的是**金币 +2**，不是生产力 ---
		{
			FImprovementDef& Camp = Add(TEXT("Camp"), TEXT("营地"), 4);
			Camp.Yields.Set(EYieldType::Gold, 2.0f);
			Camp.Housing = 0.5f;
			Camp.bRequiresResource = true;
			Camp.ImprovedResources = { TEXT("Deer") };
		}

		// --- 种植园：灌溉。⚠️ 同样给**金币 +2** ---
		{
			FImprovementDef& Plantation = Add(TEXT("Plantation"), TEXT("种植园"), 4);
			Plantation.Yields.Set(EYieldType::Gold, 2.0f);
			Plantation.Housing = 0.5f;
			Plantation.bRequiresResource = true;
			Plantation.ImprovedResources = { TEXT("Bananas") };
		}

		// --- 伐木场：机械学。⚠️ 只在森林上 ---
		//
		// ⭐ 文明6 的原版与迭起兴衰给 +1 生产力，风云变幻改成 +2；
		//    表里其余各条走的都是原版数值，这里跟着走原版。
		// ⏳ 原版还有"临河再 +1"，属于相邻加成，等 M3 的相邻缓存再说。
		{
			FImprovementDef& LumberMill = Add(TEXT("LumberMill"), TEXT("伐木场"), 4);
			LumberMill.Yields.Set(EYieldType::Production, 1.0f);
			LumberMill.AllowedFeatures = { EF::Forest };
		}

		// --- 渔船：航海。⏳ 建不了，见文件头 ---
		{
			FImprovementDef& Boats = Add(TEXT("FishingBoats"), TEXT("渔船"), 4);
			Boats.Yields.Set(EYieldType::Food, 1.0f);
			Boats.Housing = 0.5f;
			Boats.AllowedTerrains = { ET::Coast, ET::Lake };
			Boats.bRequiresResource = true;
			Boats.ImprovedResources = { TEXT("Fish"), TEXT("Crabs") };
		}

		// --- 油井：钢铁。⚠️ 生产力 +2，且和矿山一样拉低魅力 ---
		//
		// ⚠️ 我们的石油既长在陆地也长在海岸。文明6 那边海上的叫**海上钻井平台**，
		//    是另一条改良；⭐ 但"一种资源只配一种改良"是我们表里的硬约束
		//    所以海岸上的石油暂时够不着。
		{
			FImprovementDef& OilWell = Add(TEXT("OilWell"), TEXT("油井"), 5);
			OilWell.Yields.Set(EYieldType::Production, 2.0f);
			OilWell.bRequiresResource = true;
			OilWell.ImprovedResources = { TEXT("Oil") };
		}

		return Out;
	}();

	return Table;
}

const FImprovementDef* Find(FImprovementId Id)
{
	const TArray<FImprovementDef>& All = GetAll();
	return All.IsValidIndex(Id.AsInt()) ? &All[Id.AsInt()] : nullptr;
}

/** ⚠️ 派生索引，不进存档 */
const FImprovementDef* Find(FName Name)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FImprovementDef>& All = GetAll();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Name);
	return Found ? &GetAll()[*Found] : nullptr;
}

FImprovementId FindId(FName Name)
{
	const TArray<FImprovementDef>& All = GetAll();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Id == Name)
		{
			return FImprovementId(static_cast<int16>(i));
		}
	}
	return FImprovementId();
}

FName FindImprovementForResource(FName ResourceName)
{
	// ⚠️ 按表的顺序取第一个能配的 —— 确定性，不按哈希。
	//    ⭐ 一种资源配一种改良，所以先遇到的就是答案。
	for (const FImprovementDef& Def : GetAll())
	{
		if (Def.Improves(ResourceName))
		{
			return Def.Id;
		}
	}
	return NAME_None;
}

} // namespace XWImprovements
