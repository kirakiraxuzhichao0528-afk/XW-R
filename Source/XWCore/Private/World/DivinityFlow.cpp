// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivinityFlow.h"


#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "Movement/MapOccupancy.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWDivinityFlow
{

// ---------------------------------------------------------------------------
// ⭐ 散落在地图上的神性
// ---------------------------------------------------------------------------

void Scatter(FXWWorld& World, int32 TileIndex, float Amount)
{
	if (Amount <= 0.0f) { return; }

	if (TileIndex == INDEX_NONE)
	{
		// 没有落脚点 —— 散掉（神性不守恒，不记账）
		return;
	}

	World.ScatteredDivinity.FindOrAdd(TileIndex) += Amount;
	if (!World.ScatteredSince.Contains(TileIndex)) { World.ScatteredSince.Add(TileIndex, World.GetCurrentTurn()); }   // 融合体计时（d4-e）
}

float GetScatteredAt(const FXWWorld& World, int32 TileIndex)
{
	const float* Found = World.ScatteredDivinity.Find(TileIndex);
	return Found ? *Found : 0.0f;
}

float TakeScatteredAt(FXWWorld& World, int32 TileIndex, float Amount)
{
	float* Found = World.ScatteredDivinity.Find(TileIndex);
	if (!Found || Amount <= 0.0f) { return 0.0f; }

	const float Taken = FMath::Min(Amount, *Found);
	*Found -= Taken;

	// ⚠️ 取空了就把这一格从表里摘掉 —— ⭐ 否则一局跑下来这张表会长满全图
	if (*Found <= KINDA_SMALL_NUMBER)
	{
		World.ScatteredDivinity.Remove(TileIndex);
		World.ScatteredSince.Remove(TileIndex);
	}

	return Taken;
}

// ---------------------------------------------------------------------------
// ⭐⭐ 陨落释放（M6.7-3）
// ---------------------------------------------------------------------------

/** ⭐ 一位神的神性该散在哪儿 */
static int32 FindReleaseSite(const FGod& God, const FXWWorld& World)
{
	// ⚠️⚠️ 原先的首选是「它化身站过的那一格」——「神死在哪儿，神性就散在哪儿」。
	//    ⭐ 2026-09-19 化身删除，神再也不在地图上，那一档没有来源了。
	//    ⚠️ 于是**首都成了首选** —— ⏳ 等神的新死法定下来，
	//       「神性散在哪儿」多半要跟着一起重定。

	// ⭐ 首选：信徒文明的首都
	if (God.PrimaryBeliever.IsSet())
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(God.PrimaryBeliever, Cities);
		for (FCityHandle Handle : Cities)
		{
			const FCity* City = World.GetCities().Find(Handle);
			if (City && City->bIsCapital) { return City->CenterTile; }
		}
	}

	// ⚠️ 都没有 —— ⭐ 调用方会把它当散逸处理（`Scatter` 收到 INDEX_NONE 就散逸）
	return INDEX_NONE;
}

float ReleaseOnFall(FGodHandle GodHandle, FXWWorld& World)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return 0.0f; }

	// ⚠️⚠️ 只释放一次 —— ⭐ 没有这道闸，每回合扫到它就再放一遍
	if (God->bDivinityReleased) { return 0.0f; }

	const float Total = God->Divinity;
	if (Total <= 0.0f)
	{
		God->bDivinityReleased = true;
		return 0.0f;
	}

	God->bDivinityReleased = true;
	God->Divinity = 0.0f;

	const int32 Site = FindReleaseSite(*God, World);
	const FCivilizationHandle Civ = God->PrimaryBeliever;
	const FString GodName = God->Name;

	// ⭐ 1/3 进原文明国库，其余散在地上（原来给弑神者的 1/3 并入散落：神性不能灌给人）
	float ToTreasury = Total / 3.0f;
	float ToScatter = Total - ToTreasury;

	// --- ⭐ 留在原文明的国库 ---
	if (FCivilization* Civilization = World.GetEntities().FindCivilization(Civ))
	{
		Civilization->Treasury.Values[(int32)EYieldType::Divinity] += ToTreasury;
	}
	else
	{
		// ⚠️ 文明已经没了 —— ⭐ 那一份也散在地上，不能凭空消失
		ToScatter += ToTreasury;
		ToTreasury = 0.0f;
	}

	// --- ⭐ 散落在地图上 ---
	Scatter(World, Site, ToScatter);

	UE_LOG(LogTemp, Log,
		TEXT("[XW] %s fell, releasing %.1f divinity: scattered %.1f | left to the original civilization %.1f"),
		*GodName, Total, ToScatter, ToTreasury);

	return Total;
}

// ---------------------------------------------------------------------------
// ⭐⭐ 登临神位（M6.7-4）
// ---------------------------------------------------------------------------

/** ⭐ 这条途径现在的神（⚠️ 可能已经陨落） */
static FGodHandle FindGodOfPathway(const FXWWorld& World, FName Pathway)
{
	FGodHandle Result;
	World.GetGods().ForEachGod(
		[&Result, Pathway](FGodHandle Handle, const FGod& God)
		{
			// ⚠️ 只认**活着**的那位 —— ⭐ 一条途径上可以躺着好几位死神
			//    （旧神死了、新神登位、新神又死了…）
			if (!Result.IsSet() && God.Pathway == Pathway && God.IsAlive())
			{
				Result = Handle;
			}
		});
	return Result;
}

/** ⭐ 从人脚下与四周把散落的神性收上来 */
static float DrawScatteredAround(FXWWorld& World, int32 CenterTile,
	int32 Radius, float Wanted)
{
	if (Wanted <= 0.0f || CenterTile == INDEX_NONE) { return 0.0f; }

	TArray<int32> Spiral;
	World.GetGrid().GetSpiral(CenterTile, FMath::Max(0, Radius), Spiral);

	float Got = 0.0f;
	for (int32 TileIndex : Spiral)   // ⚠️ 螺旋顺序固定 —— 确定性
	{
		if (Got >= Wanted) { break; }
		Got += TakeScatteredAt(World, TileIndex, Wanted - Got);
	}
	return Got;
}

} // namespace XWDivinityFlow
