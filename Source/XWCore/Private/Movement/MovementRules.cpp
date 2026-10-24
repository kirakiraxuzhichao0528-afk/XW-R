// Copyright Epic Games, Inc. All Rights Reserved.

#include "Movement/MovementRules.h"
#include "World/LandmarkTypes.h"
#include "World/WorldMap.h"

namespace XWMovement
{

float GetEnterCost(const FTile& Tile, const FMovementCostParams& Params)
{
	// ⭐⭐ **飞行**（M6.5，用户定：无视地形消耗 + 能跨水域）——
	//    ⚠️ 它绕开下面所有的地形规则，所以放在最前面。
	//    ⭐ 天使长出翅膀就飞得起来（`Rank >= Angel`）。
	//
	//    ⚠️ 山脉也放行 —— 那一条是推的不是明说的，见 `bFlying` 的注释。
	if (Params.bFlying)
	{
		// ⭐ 道路对飞行没有意义 —— 它压根没沾地
		return Params.FlatCost;
	}

	// 山脉：不可通行。设计文档 L0-2 把山脉定为"不可通行但给相邻加成"
	// ⭐ 神迹（2026-09-25，ER-4-5a）：不可工作的神迹格不可通行（余辉 / 启示 / 灾厄等）
	if (Tile.Landmark.IsValid())
	{
		const FLandmarkDef* Landmark = XWLandmarks::Find(Tile.Landmark);
		if (!Landmark || !Landmark->bWorkable)
		{
			return XW_ImpassableCost;
		}
	}

	if (Tile.Elevation == EElevationType::Mountains)
	{
		return XW_ImpassableCost;
	}

	// 水域：M1 只有陆上活动
	if (Tile.IsWater() && !Params.bWaterPassable)
	{
		return XW_ImpassableCost;
	}

	// 起伏定基础消耗
	float Cost = (Tile.Elevation == EElevationType::Hills)
		? Params.HillsCost
		: Params.FlatCost;

	// 地貌：⚠️ **取最大值，不与起伏相加**（文明6 的规则，2026-09-10 修正）
	switch (Tile.Feature)
	{
	case EFeatureType::Forest:     Cost = FMath::Max(Cost, Params.ForestCost);     break;
	case EFeatureType::Rainforest: Cost = FMath::Max(Cost, Params.RainforestCost); break;
	case EFeatureType::Marsh:      Cost = FMath::Max(Cost, Params.MarshCost);      break;
	default: break;
	}

	// ⭐ 神迹「移动 +1」（巧克力山 / 潘塔纳尔 / 戈布斯坦 / 乌布苏型）：与林子同一口径，取最大值
	if (Tile.Landmark.IsValid())
	{
		if (const FLandmarkDef* Landmark = XWLandmarks::Find(Tile.Landmark))
		{
			if (Landmark->HasEffect(ELandmarkEffect::MovePlusOne))
			{
				Cost = FMath::Max(Cost, Params.ForestCost);
			}
		}
	}

	// ⭐ 道路（M5.3）—— 商人往返踩出来的。
	//
	// ⚠️ 是**覆盖**不是打折：文明6 里道路给的是固定的低消耗。
	//    打折的话"在山里修路"会比"在平地修路"省得多，反了。
	if (Tile.bHasRoad != 0)
	{
		Cost = FMath::Min(Cost, Params.RoadCost);
	}

	return Cost;
}

bool IsPassable(const FTile& Tile, const FMovementCostParams& Params)
{
	return GetEnterCost(Tile, Params) > 0.0f;
}

float GetStepCost(const FTile& From, const FTile& To,
	EHexDirection Direction, const FMovementCostParams& Params)
{
	const float EnterCost = GetEnterCost(To, Params);
	if (EnterCost <= 0.0f)
	{
		return XW_ImpassableCost;
	}

	float Cost = EnterCost;

	// ⭐ 飞行不渡河 —— ⚠️ 它压根没沾地
	if (Params.bFlying)
	{
		return Cost;
	}

	// 渡河：河流挂在两格之间的那条**边**上。
	// 因为 M0.2 定的约定是两侧同写，所以查自己这一侧就够了，不用问邻居。
	if (From.HasRiverOnEdge(Direction))
	{
		// ⭐⭐ **两头都有路才算沿路渡河**（2026-09-11）。
		//
		// ⚠️ 只看一头的话，「从路上跳进河对岸的荒地」也会享受到桥 ——
		//    ⭐ 而桥是架在**两段路之间**的，一头没路就没有桥。
		if (From.bHasRoad != 0 && To.bHasRoad != 0)
		{
			// ⚠️ 沿路渡河是**总消耗**，不是在 EnterCost 上再加 ——
			//    ⭐ 文明6 的道路给的是固定消耗，桥同理。
			return Params.RoadRiverCrossingCost;
		}

		Cost += Params.RiverCrossingExtraCost;
	}

	return Cost;
}

bool CanCrossTerrace(const FWorldMap& Map, int32 From, int32 To,
	EHexDirection Direction, const FMovementCostParams& Params)
{
	if (Params.bFlying) { return true; }
	if (Map.GetTerrace(To).bStranded) { return false; }
	return FTileTerrace::CanStep(Map.GetTerrace(From), Map.GetTerrace(To), static_cast<uint8>(Direction))
		|| IsClimbStep(Map, From, To, Direction, Params);   // 攀岩（L2a-3）
}

bool IsClimbStep(const FWorldMap& Map, int32 From, int32 To, EHexDirection Direction, const FMovementCostParams& Params)
{
	if (!Params.bClimbing || Params.bFlying) { return false; }
	const FTileTerrace& A = Map.GetTerrace(From);
	const FTileTerrace& B = Map.GetTerrace(To);
	if (A.Tier < 0 || B.Tier < 0 || B.bStranded || FMath::Abs(B.Tier - A.Tier) != 1) { return false; }   // 只跨陆上一层的落差
	return !FTileTerrace::CanStep(A, B, static_cast<uint8>(Direction));   // 有坡就是照常走，不算攀岩
}

bool IsClimbStep(const FWorldMap& Map, int32 From, int32 To, const FMovementCostParams& Params)
{
	for (int32 Dir = 0; Dir < HexDirectionCount; ++Dir)
	{
		if (Map.GetGrid().GetNeighbor(From, static_cast<EHexDirection>(Dir)) == To) { return IsClimbStep(Map, From, To, static_cast<EHexDirection>(Dir), Params); }
	}
	return false;
}

bool CanCrossTerrace(const FWorldMap& Map, int32 From, int32 To, const FMovementCostParams& Params)
{
	for (int32 Dir = 0; Dir < HexDirectionCount; ++Dir)
	{
		if (Map.GetGrid().GetNeighbor(From, static_cast<EHexDirection>(Dir)) == To)
		{
			return CanCrossTerrace(Map, From, To, static_cast<EHexDirection>(Dir), Params);
		}
	}
	return false;
}

bool IsWadeable(const FWorldMap& Map, int32 Tile, const FMovementCostParams& Params)
{
	return Params.bCoastalWading && Map.GetTile(Tile).IsWater()
		&& Map.GetTerrace(Tile).LandDistance <= Params.WadingMaxLandDistance;
}

bool IsStandable(const FWorldMap& Map, int32 Tile, const FMovementCostParams& Params)
{
	if (!IsPassable(Map.GetTile(Tile), Params) && !IsWadeable(Map, Tile, Params)) { return false; }
	return Params.bFlying || !Map.GetTerrace(Tile).bStranded;
}

float GetMapStepCost(const FWorldMap& Map, int32 From, int32 To,
	EHexDirection Direction, const FMovementCostParams& Params)
{
	const FTile& FromTile = Map.GetTile(From);
	const FTile& ToTile = Map.GetTile(To);

	float Cost = GetStepCost(FromTile, ToTile, Direction, Params);

	// 近海涉水：浅水按平地消耗进（「耗尽剩余移动力」由寻路把水格当作本回合的终点来实现）
	if (Cost <= 0.0f && IsWadeable(Map, To, Params))
	{
		Cost = Params.FlatCost;
	}

	if (Cost > 0.0f && !CanCrossTerrace(Map, From, To, Direction, Params))
	{
		return XW_ImpassableCost;
	}
	return Cost;
}

} // namespace XWMovement
