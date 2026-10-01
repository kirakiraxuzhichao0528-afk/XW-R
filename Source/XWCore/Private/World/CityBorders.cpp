// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityBorders.h"
#include "World/Creeds.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Hex/HexGrid.h"
#include "Progress/ProgressTree.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Governor.h"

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
	};

	FEyes EyesOf(const FXWWorld& World, const FCity& City)
	{
		FEyes Eyes;
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization))
		{
			Eyes.Progress = &Civ->Progress;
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

		float Total = 0.0f;
		for (int32 Axis = 0; Axis < (int32)EYieldType::Num; ++Axis)
		{
			Total += Yields.Values[Axis];
		}
		return Total;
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


const TCHAR* GetPurchaseResultName(EPurchaseResult Result)
{
	switch (Result)
	{
	case EPurchaseResult::Ok:           return TEXT("成交");
	case EPurchaseResult::NoCity:       return TEXT("没有这座城");
	case EPurchaseResult::InvalidTile:  return TEXT("格子无效");
	case EPurchaseResult::AlreadyOwned: return TEXT("这格已经有主");
	case EPurchaseResult::TooFar:       return TEXT("超出购买半径");
	case EPurchaseResult::NotAdjacent:  return TEXT("不与本城领土相邻");
	case EPurchaseResult::NotEnoughGold:return TEXT("金币不够");
	default:                            return TEXT("？");
	}
}


float GetGameProgress(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ)
	{
		return 0.0f;
	}

	const FProgressTreeSet& Trees = World.GetTrees();

	// 文明6 取科技树与市政树完成度的较大者。
	// ⭐ 本作有三棵树，神学是独有的第三棵，一并纳入取最大。
	float Best = 0.0f;
	for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
	{
		const EProgressTree Tree = (EProgressTree)TreeIndex;

		TArray<FName> Ids;
		Trees.GetNodesOf(Tree, Ids);
		if (Ids.Num() == 0)
		{
			continue;
		}

		const float Fraction =
			(float)Civ->Progress.CountResearched(Tree, Trees) / (float)Ids.Num();
		Best = FMath::Max(Best, Fraction);
	}

	return FMath::Clamp(Best, 0.0f, 1.0f);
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
	const float Percent = XWCreeds::GetEffect(World, City->Civilization, TEXT("BorderCulturePercent"));   // 信条 · 哨站（ER-6-11f b2）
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
	EPurchaseResult CheckPurchasable(const FXWWorld& World, FCityHandle CityHandle,
		int32 TileIndex)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City)
		{
			return EPurchaseResult::NoCity;
		}
		if (!World.GetGrid().IsValidIndex(TileIndex))
		{
			return EPurchaseResult::InvalidTile;
		}
		if (IsOwnedByAnyone(World, TileIndex))
		{
			return EPurchaseResult::AlreadyOwned;
		}

		const int32 Distance = World.GetGrid().GetDistance(City->CenterTile, TileIndex);
		if (Distance > World.BorderParams.PurchaseMaxRadius || Distance <= 0)
		{
			return EPurchaseResult::TooFar;
		}

		// ⭐ 文明6 的规则：**买的那一格必须挨着自己已有的格**。
		//    文化扩张没有这一条（它靠环序保证连续），两条路在这里分岔。
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(TileIndex, Neighbors);

		for (int32 Neighbor : Neighbors)
		{
			if (World.GetCities().GetTileOwner(Neighbor) == CityHandle)
			{
				return EPurchaseResult::Ok;
			}
		}

		return EPurchaseResult::NotAdjacent;
	}
}


float GetTileGoldCost(const FXWWorld& World, FCityHandle CityHandle, int32 TileIndex)
{
	if (CheckPurchasable(World, CityHandle, TileIndex) != EPurchaseResult::Ok)
	{
		return -1.0f;
	}

	const FCity* City = World.GetCities().Find(CityHandle);
	const FBorderParams& P = World.BorderParams;

	const int32 Distance = World.GetGrid().GetDistance(City->CenterTile, TileIndex);

	// ⚠️ 越远越贵，不是一个价。文明6：二环 50、三环 75。
	const float Base = (Distance <= 2) ? P.GoldBaseRing2 : P.GoldBaseRing3;

	// ⭐ 随时代涨价：基础值 × (1 + 4 × 游戏进度)，满进度时五倍。
	const float Progress = GetGameProgress(World, City->Civilization);

	// ⭐ 土地测量员（城令，2026-09-26）：本城买地块便宜 N%，按本城城主智力缩放；最多打到 0
	const float Discount = FMath::Clamp(0.01f * XWGovernor::SumCityEffect(
		CityHandle, EPolicyEffectType::TilePurchaseDiscountPercent, World), 0.0f, 1.0f);

	return Base * (1.0f + P.GoldProgressScale * Progress) * (1.0f - Discount);
}


EPurchaseResult PurchaseTile(FXWWorld& World, FCityHandle CityHandle, int32 TileIndex)
{
	const EPurchaseResult Check = CheckPurchasable(World, CityHandle, TileIndex);
	if (Check != EPurchaseResult::Ok)
	{
		return Check;
	}

	const FCity* City = World.GetCities().Find(CityHandle);
	FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	if (!Civ)
	{
		return EPurchaseResult::NoCity;
	}

	const float Cost = GetTileGoldCost(World, CityHandle, TileIndex);
	if (Cost < 0.0f)
	{
		return EPurchaseResult::InvalidTile;
	}

	if (Civ->GetTreasury(EYieldType::Gold) < Cost)
	{
		return EPurchaseResult::NotEnoughGold;
	}

	if (!World.GetCities().ClaimTile(CityHandle, TileIndex))
	{
		return EPurchaseResult::AlreadyOwned;
	}

	Civ->Treasury.Values[(int32)EYieldType::Gold] -= Cost;

	// ⚠️ 买来的格**不计入 CultureTilesGained** ——
	//    那个数是文化扩张的代价基数，把买来的算进去会让文化扩张莫名其妙地贵。
	return EPurchaseResult::Ok;
}


int32 FindBestPurchasableTile(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !World.GetGrid().IsValidIndex(City->CenterTile))
	{
		return INDEX_NONE;
	}

	TArray<int32> Spiral;
	World.GetGrid().GetSpiral(City->CenterTile,
		FMath::Max(1, World.BorderParams.PurchaseMaxRadius), Spiral);

	int32 Best = INDEX_NONE;
	float BestScore = -1.0f;

	for (int32 TileIndex : Spiral)   // 螺旋序固定 —— 确定性
	{
		if (CheckPurchasable(World, CityHandle, TileIndex) != EPurchaseResult::Ok)
		{
			continue;
		}

		const float Score = ScoreTile(World, TileIndex, EyesOf(World, *City));
		if (Score > BestScore || (Score == BestScore && TileIndex < Best))
		{
			Best = TileIndex;
			BestScore = Score;
		}
	}

	return Best;
}

} // namespace XWBorders
