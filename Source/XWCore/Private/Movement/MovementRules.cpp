// Copyright Epic Games, Inc. All Rights Reserved.

#include "Movement/MovementRules.h"
#include "World/LandmarkTypes.h"
#include "World/WorldMap.h"

namespace XWMovement
{

void ApplyRoadEra(FMovementCostParams& Params, int32 EraIndex)
{
	const int32 E = FMath::Clamp(EraIndex, 0, 3);
	Params.RoadCost = Params.RoadCostByEra[E];
	Params.bRoadBridge = Params.RoadBridgeCostByEra[E] >= 0.0f;
	Params.RoadRiverCrossingCost = Params.bRoadBridge ? FMath::Max(Params.RoadBridgeCostByEra[E], Params.RoadCost) : Params.RoadRiverCrossingCost;
}


float GetEnterCost(const FTile& Tile, const FMovementCostParams& Params)
{
	if (Tile.bVoid) { return XW_ImpassableCost; }   // 隐藏带子的深渊（2.0 落地 B8c / B2-7）：谁都进不去，飞的也不行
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
		const bool bAbyss = Params.bAbyssEnterable && Landmark && Landmark->HasEffect(ELandmarkEffect::SweepAway);   // 吞舟渊放人进去（内容审核第 9 批），下面照水格算
		if (!Landmark || !(Landmark->bWorkable || bAbyss))
		{
			return XW_ImpassableCost;
		}
	}

	// 结冰的水格谁都走不了（会飞的除外，上面已经放过）
	const bool bFrozen = Tile.IsWater() && Tile.Feature == EFeatureType::Ice;
	// 地形特色（2.0 落地 B2-12）：克苏鲁的海岸与深海、哈斯塔的山对他放开（领土限制在 `GetMapStepCost`、`IsStandable` 里判，这里只看一格）
	const bool bWalkOn = Params.IsWalkOnTile(Tile) && !bFrozen;
	// 航海（2.0 落地 B2）：所有没结冰的水格都能走
	const bool bSail = Params.bCoastalWading && Tile.IsWater() && !bFrozen;

	if (Tile.Elevation == EElevationType::Mountains && !bWalkOn)
	{
		return XW_ImpassableCost;
	}

	// 水域：M1 只有陆上活动
	if (Tile.IsWater() && !Params.bWaterPassable && !bWalkOn && !bSail)
	{
		return XW_ImpassableCost;
	}

	// 偏爱的地形走路不减速：一律按平地（道路更省就照道路）
	if (Params.IsHomeTile(Tile))
	{
		return Tile.bHasRoad != 0 ? FMath::Min(Params.FlatCost, Params.RoadCost) : Params.FlatCost;
	}
	if (Tile.Elevation == EElevationType::Mountains || Tile.IsWater())
	{
		return Params.FlatCost;   // 放开了但不是偏爱的地形（数据里没有这种写法，兜底按平地）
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
		if (Params.bRoadBridge && From.bHasRoad != 0 && To.bHasRoad != 0)   // 土路（远古）没有桥：照没路过河（内容审核第 9 批）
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
	const FTile& T = Map.GetTile(Tile);
	return Params.bCoastalWading && T.IsWater() && T.Feature != EFeatureType::Ice && !T.bVoid;
}

/** 地形特色放开的格，领土限制过不过（2.0 落地 B2-12） */
static bool PassesWalkScope(const FTile& Tile, int32 TileIndex, const FMovementCostParams& Params)
{
	if (!Params.bWalkOwnOnly || Params.bFlying || !Params.IsWalkOnTile(Tile)) { return true; }
	return Params.IsOwnTile && Params.IsOwnTile(Params.OwnTileWorld, Params.OwnCiv, TileIndex);
}

bool IsStandable(const FWorldMap& Map, int32 Tile, const FMovementCostParams& Params)
{
	const FTile& T = Map.GetTile(Tile);
	const bool bPass = IsPassable(T, Params) && PassesWalkScope(T, Tile, Params);
	if (!bPass && !IsWadeable(Map, Tile, Params)) { return false; }
	return Params.bFlying || !Map.GetTerrace(Tile).bStranded;
}

bool StopsOnEnter(const FTile& Tile, const FMovementCostParams& Params)
{
	if (Params.bAbyssEnterable && Tile.Landmark.IsValid())   // 吞舟渊：进去就停（卷走），寻路不会从它穿过去（内容审核第 9 批）
	{
		const FLandmarkDef* Landmark = XWLandmarks::Find(Tile.Landmark);
		if (Landmark && Landmark->HasEffect(ELandmarkEffect::SweepAway)) { return true; }
	}
	return Tile.IsWater() && !Params.bFlying && !Params.bCoastalWading && !Params.IsWalkOnTile(Tile);
}

float GetMapStepCost(const FWorldMap& Map, int32 From, int32 To,
	EHexDirection Direction, const FMovementCostParams& Params)
{
	const FTile& FromTile = Map.GetTile(From);
	const FTile& ToTile = Map.GetTile(To);

	float Cost = GetStepCost(FromTile, ToTile, Direction, Params);
	if (Cost > 0.0f && !PassesWalkScope(ToTile, To, Params)) { Cost = XW_ImpassableCost; }   // 地形特色放开的格只许在本国领土里（2.0 落地 B2-12）

	// 航海：水格按平地消耗进（GetEnterCost 已放行，这里兜底）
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
