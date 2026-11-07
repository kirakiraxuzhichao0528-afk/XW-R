// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityBorders.h"
#include "World/Modifiers.h"
#include "World/AIRules.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Hex/HexGrid.h"
#include "Progress/ProgressTree.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"
#include "Vision/CivilizationKnowledge.h"
#include "Core/XWText.h"

namespace XWBorders
{

namespace
{
	/**
	 * 一格值不值得要。
	 *
	 * ⏳ 占位评分：⭐ 七元产出**不加权**求和。
	 * ⚠️ 真正的权衡（缺食物时优先粮、要建区域时优先平地）留给 M8 的效用层，
	 *    别在这里悄悄做厚 —— 那会变成第二套说法不一的选址规则。
	 */
	/**
	 * 这座城所属文明的「眼睛」（2026-09-26，ER-6-3 1-e）：
	 * 科技层（学会没有）+ 视野层（见过没有）。AI 只读自己的认知，不读真相。
	 */
	struct FEyes
	{
		const FCivilizationProgress* Progress = nullptr;
		const FCivilizationKnowledge* Knowledge = nullptr;
		/** 产出权重按它的方针调（AI g5d） */
		const FCivilization* Civ = nullptr;
	};

	FEyes EyesOf(const FXWWorld& World, const FCity& City)
	{
		FEyes Eyes;
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization))
		{
			Eyes.Progress = &Civ->Progress;
			Eyes.Civ = Civ;
		}
		Eyes.Knowledge = World.GetKnowledge(City.Civilization);
		return Eyes;
	}

	float ScoreTile(const FXWWorld& World, int32 TileIndex, const FEyes& Eyes)
	{
		if (!World.GetGrid().IsValidIndex(TileIndex))
		{
			return -1.0f;
		}

		// ⭐ 没见过的格不知道有什么，不算值（2026-09-26）。
		//    ⚠️ 查不到认知记录时退回真相 —— 宁可多看，也别让扩张整个停掉。
		const bool bHasKnowledge = Eyes.Knowledge && Eyes.Knowledge->IsValid();
		if (bHasKnowledge && !Eyes.Knowledge->IsExplored(TileIndex))
		{
			return 0.0f;
		}
		const FWorldMap& SeenMap = bHasKnowledge ? Eyes.Knowledge->GetBelievedMap() : World.GetMap();

		const FTile& Tile = SeenMap.GetTile(TileIndex);

		// 山脉与水域拿到手也没法工作，排在最后
		if (Tile.Elevation == EElevationType::Mountains || Tile.IsWater())
		{
			return 0.0f;
		}

		const FYields Yields = FYieldTable::GetPlaceholder().ComputeTileYields(
			SeenMap, TileIndex, Eyes.Progress);

		// 按「产出权重」折算（旧 H-20，2026-10-04：原先七项直接相加，1 点神性 = 1 点食物）
		return XWAIRules::WeightedYield(Yields, Eyes.Civ);
	}

	/** 这一格现在有主吗（任何一座城都算） */
	bool IsOwnedByAnyone(const FXWWorld& World, int32 TileIndex)
	{
		return World.GetCities().GetTileOwner(TileIndex).IsSet();
	}

	/** 在一环里挑最好的无主格。⭐ 同分取索引小的 —— 确定性 */
	int32 BestUnownedInRing(const FXWWorld& World, int32 Center, int32 Radius,
		const FEyes& Eyes)
	{
		TArray<int32> Ring;
		World.GetGrid().GetRing(Center, Radius, Ring);

		int32 Best = INDEX_NONE;
		float BestScore = -1.0f;

		for (int32 TileIndex : Ring)   // 环序固定
		{
			if (IsOwnedByAnyone(World, TileIndex))
			{
				continue;
			}

			const float Score = ScoreTile(World, TileIndex, Eyes);
			if (Score > BestScore || (Score == BestScore && TileIndex < Best))
			{
				Best = TileIndex;
				BestScore = Score;
			}
		}

		return Best;
	}
}


// ---------------------------------------------------------------------------
// 文化扩张
// ---------------------------------------------------------------------------

float GetCultureCost(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City)
	{
		return 0.0f;
	}

	const FBorderParams& P = World.BorderParams;

	// 文明6：10 + 6 × n^1.3，n = 已由文化取得的格数
	// ⚠️ 用「由文化取得的」而不是「拥有的」—— 建城送的初始领土与买来的都不算，
	//    否则一座买过地的城再靠文化扩张会莫名其妙地贵。
	const float N = (float)FMath::Max(0, City->CultureTilesGained);
	const float Percent = XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("BorderCulturePct")).Percent;   // 效果骨架：教义 · 哨站（5c）
	return (P.CultureBase + P.CultureCoefficient * FMath::Pow(N, P.CultureExponent)) * FMath::Max(0.0f, 1.0f + Percent / 100.0f);
}


int32 FindNextCultureTile(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !World.GetGrid().IsValidIndex(City->CenterTile))
	{
		return INDEX_NONE;
	}

	const int32 MaxRadius = FMath::Max(1, World.BorderParams.CultureMaxRadius);

	// ⭐ 环完成规则：从内往外找**第一个还有空格的环**。
	//    一整环填满才会去下一环 —— 环序本身保证了不会出现飞地，
	//    所以文化扩张不需要相邻判定（金币购买才需要）。
	for (int32 Radius = 1; Radius <= MaxRadius; ++Radius)
	{
		const int32 Found = BestUnownedInRing(World, City->CenterTile, Radius,
			EyesOf(World, *City));
		if (Found != INDEX_NONE)
		{
			return Found;
		}
	}

	return INDEX_NONE;
}


bool TickBorderGrowth(FXWWorld& World, FCityHandle CityHandle, float CultureThisTurn)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City)
	{
		return false;
	}

	City->CultureStockpile += FMath::Max(0.0f, CultureThisTurn);

	const float Cost = GetCultureCost(World, CityHandle);
	if (City->CultureStockpile < Cost)
	{
		return false;
	}

	const int32 Target = FindNextCultureTile(World, CityHandle);
	if (Target == INDEX_NONE)
	{
		// 周围被占满或已到半径上限。⚠️ **不清空存量** ——
		// 邻国崩掉腾出格子时应当立刻能扩，而不是从零再攒一遍。
		return false;
	}

	if (!World.GetCities().ClaimTile(CityHandle, Target))
	{
		return false;
	}

	// ⚠️ 每回合最多扩一格：攒了很多文化也不会一次吃掉一整圈。
	City->CultureStockpile -= Cost;
	City->CultureTilesGained += 1;

	return true;
}


// ---------------------------------------------------------------------------
// 金币购买
// ---------------------------------------------------------------------------

namespace
{
	/** 购买的三条前置：半径内、无主、与本城领土相邻 */
}


} // namespace XWBorders
