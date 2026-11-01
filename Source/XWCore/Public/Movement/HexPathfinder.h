// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Movement/MovementRules.h"

class FHexGrid;
class FWorldMap;

/**
 * ============================================================================
 * 六边形寻路
 * ============================================================================
 *
 * A* 跑在 M0.1 的网格拓扑上，所以 **X 轴环绕是免费的** ——
 * 邻接与距离都已经处理了回卷，跨接缝的路径自然会走近路。
 *
 * 【性能：先正确，后优化】
 *   AI 每回合会跑大量寻路。但**现在没有 AI，没有真实负载**。
 *   猜不到 AI 会怎么用寻路，此刻优化多半优化错方向。
 *   等 M6 有真实负载再做（限制搜索半径、路径缓存、分帧）。
 *
 * 【无状态、可并行】
 *   寻路器不持有可变状态，只读网格与地图。
 *   将来 AI 并行评估多条路线时不用改。
 * ============================================================================
 */

/** 控制区（ZoC）的查询。返回该格是否处在敌方控制区内。 */
DECLARE_DELEGATE_RetVal_OneParam(bool, FZoneOfControlQuery, int32 /*TileIndex*/);

/**
 * ⭐ 「这一格对这个人来说被挡住了吗」的查询（XY-6，2026-09-21）。
 *
 * ⭐ 用户定：「路被别人挡住就**绕行**」。⚠️ 寻路器原本**只看地形和控制区**，
 *    完全不认「这格有人站着」—— 于是规划出来的路会直直穿过别人，
 *    走到一半才被 `CanStandAt` 拦下来。
 */
DECLARE_DELEGATE_RetVal_OneParam(bool, FTileBlockedQuery, int32 /*TileIndex*/);


struct FPathRequest
{
	int32 StartTile = INDEX_NONE;
	int32 GoalTile = INDEX_NONE;

	/** 移动消耗的可调参数（⚠️ 默认全 0，调用方要填：一般是 `World.GetMovementParamsFor`） */
	FMovementCostParams CostParams{};

	/**
	 * 搜索的消耗上界。
	 *
	 * ⚠️ **负数**表示不限；**0 表示寸步难行**（移动力耗尽）。
	 *
	 * 早期把 `<= 0` 定义成"不限"，结果移动力恰好为 0 时预算检查被整个跳过 ——
	 * 寸步难行反而成了无限移动。哨兵值不能和合法值重叠。
	 */
	float MaxCost = -1.0f;

	/**
	 * 控制区查询。未绑定时不考虑 ZoC。
	 *
	 * 规则（沿用文明6）：**从一个敌方控制区内的格子移动到另一个敌方控制区内的格子，
	 * 会中止移动**。所以这类格子在路径上只能作为终点，不能继续往下走。
	 */
	FZoneOfControlQuery IsInEnemyZoC;

	/**
	 * 终点不可通行时，是否仍允许路径**以它结尾**。
	 *
	 * 用于"走向敌人/城市/山中神迹"这类需求 —— 目标本身进不去，
	 * 但需要一条通往它的路线。最后一步按名义消耗计，且不能从终点继续往外走。
	 */
	bool bAllowBlockedGoal = false;

	/**
	 * ⭐ 被挡的格子当障碍绕开（XY-6）。
	 *
	 * ⚠️⚠️ **未绑定 = 行为与原来完全一样** —— ⭐ 现有调用方（商人、战斗单位……）
	 *    一个都不受影响，只有游荡与赶路会绑它。
	 * ⚠️ 终点被挡同样算走不通 —— ⭐ 调用方应当自己挑一个空的终点。
	 */
	FTileBlockedQuery IsBlocked;

	/**
	 * 互通的格（神的专属区域「门扉互通」，神的专属区域）：站在其中一格，下一步能直接到另一格，按名义消耗（平地一步）算。
	 * ⚠️ 只管寻路的「走一步」；范围查询（空间骨架的步行距离）不跟着变（用户 2026-11-01 定）。空 = 没有
	 */
	TArray<int32> LinkedTiles;
};


struct FPathResult
{
	bool bSuccess = false;

	/** 完整路径，含起点与终点 */
	TArray<int32> Tiles;

	/** 总移动消耗（不含站在起点的消耗） */
	float TotalCost = 0.0f;

	int32 GetStepCount() const { return FMath::Max(0, Tiles.Num() - 1); }
};


class XWCORE_API FHexPathfinder
{
public:
	FHexPathfinder(const FHexGrid& InGrid, const FWorldMap& InMap);

	/** A* 求最短路径 */
	FPathResult FindPath(const FPathRequest& Request) const;

	/**
	 * 求从起点出发、消耗不超过 MaxCost 的全部可达格。
	 *
	 * 用于移动范围显示与 AI 的可达性评估。
	 * 本质是不带启发的 Dijkstra —— 因为目标不是"某一格"，而是"所有能到的格"。
	 *
	 * @param OutReachable 格子索引 → 到达它的最小消耗（不含起点）
	 */
	void FindReachable(int32 StartTile, float MaxCost,
		const FMovementCostParams& CostParams,
		TMap<int32, float>& OutReachable,
		const FZoneOfControlQuery& IsInEnemyZoC = FZoneOfControlQuery()) const;

private:
	const FHexGrid& Grid;
	const FWorldMap& Map;
};
