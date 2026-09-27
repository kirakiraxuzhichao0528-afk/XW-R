// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Serenity.h"
#include "World/Wonders.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "World/DivinityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"

const TCHAR* GetSerenityLevelName(ESerenityLevel Level)
{
	switch (Level)
	{
	case ESerenityLevel::Peace:   return TEXT("太平");
	case ESerenityLevel::Serene:  return TEXT("安宁");
	case ESerenityLevel::Calm:    return TEXT("平静");
	case ESerenityLevel::Uneasy:  return TEXT("不安");
	case ESerenityLevel::Fearful: return TEXT("惶惑");
	case ESerenityLevel::Turmoil: return TEXT("骚动");
	case ESerenityLevel::Frenzy:  return TEXT("疯乱");
	default:                      return TEXT("未知");
	}
}

FSerenityEffect GetSerenityEffect(ESerenityLevel Level)
{
	// ⭐⭐ 全部是《风云变幻》的原值（2026-09-21 联网查证，非记忆）。
	//
	// ⚠️⚠️ 与原版不同的两处，别拿错：
	//   ① 太平 / 安宁在这里是「**所有**产出」—— 原版是「非食物 + 增长」两件事
	//   ② 疯乱是 **−40%** —— 原版是 −60%
	FSerenityEffect Effect;
	switch (Level)
	{
	case ESerenityLevel::Peace:
		Effect.AllYieldMultiplier = 1.20f;
		break;
	case ESerenityLevel::Serene:
		Effect.AllYieldMultiplier = 1.10f;
		break;
	case ESerenityLevel::Calm:
		break;                                  // 无奖惩
	case ESerenityLevel::Uneasy:
		Effect.NonFoodMultiplier = 0.90f;
		Effect.GrowthMultiplier  = 0.85f;
		break;
	case ESerenityLevel::Fearful:
		Effect.NonFoodMultiplier = 0.80f;
		Effect.GrowthMultiplier  = 0.70f;
		break;
	case ESerenityLevel::Turmoil:
		Effect.NonFoodMultiplier = 0.70f;
		Effect.bSpawnsRogue      = true;
		break;
	case ESerenityLevel::Frenzy:
		Effect.NonFoodMultiplier = 0.60f;
		Effect.bSpawnsRogue      = true;
		break;
	default:
		break;
	}
	return Effect;
}

ESerenityLevel FCitySerenity::GetLevel() const
{
	const float Surplus = GetSurplus();

	// ⚠️ 阈值按**风云变幻**：太平要 ≥5（原版只要 ≥3），安宁是 3~4（原版 1~2）
	if (Surplus >= 5.0f)  { return ESerenityLevel::Peace;   }
	if (Surplus >= 3.0f)  { return ESerenityLevel::Serene;  }
	if (Surplus >= 0.0f)  { return ESerenityLevel::Calm;    }
	if (Surplus >= -2.0f) { return ESerenityLevel::Uneasy;  }
	if (Surplus >= -4.0f) { return ESerenityLevel::Fearful; }
	if (Surplus >= -6.0f) { return ESerenityLevel::Turmoil; }
	return ESerenityLevel::Frenzy;
}

namespace XWSerenity
{

float GetRequiredSerenity(int32 Population)
{
	// ⭐⭐ 风云变幻：`需求 = ⌈人口 ÷ 2⌉`，⚠️ **不送**首城那 1 点（首都除外）。
	//    ⚠️ 原版与迭起兴衰是送的 —— 别照那边的公式 `⌈人口/2 − 1⌉`。
	// ⏳ 首都的那点豁免还没做（🔗 待办）。
	return FMath::CeilToFloat(FMath::Max(0, Population) * 0.5f);
}

float GetCivilizationLuxurySerenity(FCivilizationHandle Civ, const FXWWorld& World)
{
	// ⭐ 照文明6（2026-09-27 ER-6-11c b）：本文明各城领土内、**已改良**、看得见的奇珍格，
	//    同一种只算一次、覆盖全文明。原来读的是城里存着的奇珍道具（那一类已作废）。
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData) { return 0.0f; }

	TSet<FName> Seen;
	float Total = 0.0f;

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);

	// ⚠️ 按注册表槽位顺序遍历 —— ⭐ 确定性，不按哈希
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }

		for (int32 TileIndex : City->OwnedTiles)
		{
			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (!Tile.Resource.IsValid()) { continue; }

			const FResourceDefinition* Res = XWResources::Find(Tile.Resource);
			if (!Res || Res->Class != EResourceClass::Luxury || Seen.Contains(Res->Name)) { continue; }
			if (!XWResources::IsVisibleTo(*Res, &CivData->Progress)) { continue; }

			const FImprovementDef* Imp = Tile.Improvement.IsValid() ? XWImprovements::Find(Tile.Improvement) : nullptr;
			if (!Imp || !Imp->Improves(Res->Name)) { continue; }

			Seen.Add(Res->Name);
			Total += Res->Serenity;
		}
	}

	return Total;
}

FCitySerenity ComputeCitySerenity(FCityHandle CityHandle, const FXWWorld& World)
{
	FCitySerenity Out;

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Out; }

	Out.Required = GetRequiredSerenity(City->GetPopulation());

	// ⭐ 奢侈资源那一份是**全文明共享**的（用户定：直接覆盖全文明）
	Out.FromLuxuries = GetCivilizationLuxurySerenity(City->Civilization, World);

	// 本城建筑
	Out.FromBuildings = World.GetDistricts().GetCityBuildingSerenity(CityHandle);

	// ⭐ 别的城投射过来的（`EffectRange` + `RangedSerenity`）
	Out.FromRanged = World.GetDistricts().GetRangedSerenityFor(
		CityHandle, World.GetCities(), World.GetGrid());

	// ⭐ 构筑神迹（2026-09-26，ER-6-9）
	Out.FromWonders = XWWonder::GetCitySerenity(World, CityHandle);

	return Out;
}

int32 TickSerenityRogues(FXWWorld& World)
{
	// ⚠️⚠️ 开关关着就什么都不做 —— ⭐ 见 `FSerenityParams::bEffectsEnabled`
	if (!World.SerenityParams.bEffectsEnabled) { return 0; }

	int32 Count = 0;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	// ⚠️ 按注册表槽位顺序 —— ⭐ 确定性，不按哈希
	for (FCityHandle CityHandle : Cities)
	{
		const FCitySerenity Serenity = ComputeCitySerenity(CityHandle, World);
		if (!GetSerenityEffect(Serenity.GetLevel()).bSpawnsRogue) { continue; }

		// ⭐ 掷一次 —— ⚠️ 走世界的模拟流，同种子必得同结果
		if (World.GetSimulationStream().FRand()
			>= World.SerenityParams.RogueChancePerTurn)
		{
			continue;
		}

		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }

		// ⚠️ 按市民数组序取**第一个还没失控的** —— ⭐ 确定性。
		//    ⏳ "挑谁失控"将来可以做得更有讲究（序列低的先？神性多的先？），
		//    ⚠️ 但那是设计问题，现在先要一个确定的答案。
		for (FPersonHandle Citizen : City->Citizens)
		{
			FPerson* Person = World.GetEntities().FindPerson(Citizen);
			if (!Person || Person->bRogue) { continue; }

			// ⭐ 走统一入口 —— ⚠️ 它**不清空体内神性**，失控是可逆的
			XWDivinity::GoRogue(*Person);
			++Count;
			break;   // ⭐ 一座城一回合最多一个
		}
	}

	return Count;
}

} // namespace XWSerenity
