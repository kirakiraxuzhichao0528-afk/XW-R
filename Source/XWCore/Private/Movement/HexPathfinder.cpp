// Copyright Epic Games, Inc. All Rights Reserved.

#include "Movement/HexPathfinder.h"

#include "Hex/HexGrid.h"
#include "World/WorldMap.h"

namespace
{
	/** A* 开放集里的一项 */
	struct FOpenNode
	{
		float EstimatedTotal = 0.0f;   // f = g + h
		float CostSoFar = 0.0f;        // g
		int32 TileIndex = INDEX_NONE;

		/**
		 * 排序键。比较 f，相同则比 TileIndex ——
		 * 加次级比较是为了**确定性**：f 相同时若顺序随机，
		 * 同样的输入会得出不同（但等长）的路径，模拟就不可复现了。
		 */
		bool operator<(const FOpenNode& Other) const
		{
			if (EstimatedTotal != Other.EstimatedTotal)
			{
				return EstimatedTotal < Other.EstimatedTotal;
			}
			return TileIndex < Other.TileIndex;
		}
	};

	constexpr float UnvisitedCost = TNumericLimits<float>::Max();
}

FHexPathfinder::FHexPathfinder(const FHexGrid& InGrid, const FWorldMap& InMap)
	: Grid(InGrid)
	, Map(InMap)
{
}

FPathResult FHexPathfinder::FindPath(const FPathRequest& Request) const
{
	FPathResult Result;

	if (!Grid.IsValidIndex(Request.StartTile) || !Grid.IsValidIndex(Request.GoalTile))
	{
		return Result;
	}

	if (Request.StartTile == Request.GoalTile)
	{
		Result.bSuccess = true;
		Result.Tiles.Add(Request.StartTile);
		return Result;
	}

	// 终点本身不可通行就直接失败，省得白搜一遍
	if (!Request.bAllowBlockedGoal
		&& !XWMovement::IsPassable(Map.GetTile(Request.GoalTile), Request.CostParams))
	{
		return Result;
	}

	const int32 TileCount = Grid.GetTileCount();

	TArray<float> CostSoFar;
	CostSoFar.Init(UnvisitedCost, TileCount);

	TArray<int32> CameFrom;
	CameFrom.Init(INDEX_NONE, TileCount);

	// 被 ZoC 中止的格子：可以走到，但不能从它继续往下走
	TArray<bool> bTerminal;
	bTerminal.Init(false, TileCount);

	TArray<bool> bClosed;
	bClosed.Init(false, TileCount);

	// 启发函数用六边形距离。每步最小消耗为 1，所以它是可采纳的（不会高估），
	// A* 求出的一定是最优解。距离本身已经考虑了 X 轴环绕。
	auto Heuristic = [this, &Request](int32 TileIndex)
	{
		return static_cast<float>(Grid.GetDistance(TileIndex, Request.GoalTile));
	};

	TArray<FOpenNode> Open;
	CostSoFar[Request.StartTile] = 0.0f;
	Open.Add({ Heuristic(Request.StartTile), 0.0f, Request.StartTile });
	Open.Heapify();

	TArray<int32> Neighbors;

	while (Open.Num() > 0)
	{
		FOpenNode Current;
		Open.HeapPop(Current);

		if (bClosed[Current.TileIndex])
		{
			continue;   // 堆里的过期条目
		}
		bClosed[Current.TileIndex] = true;

		if (Current.TileIndex == Request.GoalTile)
		{
			// 回溯
			Result.bSuccess = true;
			Result.TotalCost = CostSoFar[Request.GoalTile];

			int32 Trace = Request.GoalTile;
			while (Trace != INDEX_NONE)
			{
				Result.Tiles.Add(Trace);
				Trace = CameFrom[Trace];
			}
			Algo::Reverse(Result.Tiles);
			return Result;
		}

		// 被 ZoC 中止的格子不再往外扩展
		if (bTerminal[Current.TileIndex])
		{
			continue;
		}

		const FTile& FromTile = Map.GetTile(Current.TileIndex);
		const bool bFromInZoC = Request.IsInEnemyZoC.IsBound()
			&& Request.IsInEnemyZoC.Execute(Current.TileIndex);

		for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
		{
			const EHexDirection Direction = static_cast<EHexDirection>(DirIndex);
			const int32 NeighborIndex = Grid.GetNeighbor(Current.TileIndex, Direction);
			if (NeighborIndex == INDEX_NONE || bClosed[NeighborIndex])
			{
				continue;
			}

			// ⭐ XY-6：被挡的格子绕开 —— ⚠️ 未绑定时这一句什么都不做
			if (Request.IsBlocked.IsBound() && Request.IsBlocked.Execute(NeighborIndex))
			{
				continue;
			}

			const FTile& ToTile = Map.GetTile(NeighborIndex);
			float StepCost = XWMovement::GetStepCost(
				FromTile, ToTile, Direction, Request.CostParams);

			// ⭐ 2026-09-26（ER-6-8 6-b）：高低差 —— 断崖、没坡的一层落差、孤台都走不过去
			if (StepCost > 0.0f && !XWMovement::CanCrossTerrace(
				Map, Current.TileIndex, NeighborIndex, Direction, Request.CostParams))
			{
				StepCost = XW_ImpassableCost;
			}

			const bool bIsGoal = (NeighborIndex == Request.GoalTile);

			if (StepCost <= 0.0f)
			{
				// 终点允许阻挡时，**最后一步**用名义消耗放行。
				// 光在函数开头跳过预检是不够的 —— A* 扩展时照样会拒绝进入。
				if (!(Request.bAllowBlockedGoal && bIsGoal))
				{
					continue;   // 不可通行
				}
				StepCost = Request.CostParams.FlatCost;
			}

			const float NewCost = CostSoFar[Current.TileIndex] + StepCost;

			// ⚠️ 用 >= 0 而不是 > 0：0 是合法的预算值（移动力耗尽），
			//    不是"不限"的哨兵。哨兵是负数。
			if (Request.MaxCost >= 0.0f && NewCost > Request.MaxCost)
			{
				continue;   // 超出移动力预算
			}

			if (NewCost >= CostSoFar[NeighborIndex])
			{
				continue;   // 已有更好的路
			}

			CostSoFar[NeighborIndex] = NewCost;
			CameFrom[NeighborIndex] = Current.TileIndex;

			// 控制区：从敌方控制区内的格子走到另一个控制区内的格子会中止移动。
			// 所以这一格能到，但不能从它继续走 —— 标为终点。
			const bool bToInZoC = Request.IsInEnemyZoC.IsBound()
				&& Request.IsInEnemyZoC.Execute(NeighborIndex);

			// 放行进入的不可通行终点同样不能再往外走
			bTerminal[NeighborIndex] = (bFromInZoC && bToInZoC)
				|| (bIsGoal && Request.bAllowBlockedGoal
					&& !XWMovement::IsPassable(ToTile, Request.CostParams));

			Open.HeapPush({ NewCost + Heuristic(NeighborIndex), NewCost, NeighborIndex });
		}
	}

	return Result;   // 无路可达
}

void FHexPathfinder::FindReachable(int32 StartTile, float MaxCost,
	const FMovementCostParams& CostParams,
	TMap<int32, float>& OutReachable,
	const FZoneOfControlQuery& IsInEnemyZoC) const
{
	OutReachable.Reset();

	if (!Grid.IsValidIndex(StartTile) || MaxCost <= 0.0f)
	{
		return;
	}

	const int32 TileCount = Grid.GetTileCount();

	TArray<float> CostSoFar;
	CostSoFar.Init(UnvisitedCost, TileCount);

	TArray<bool> bTerminal;
	bTerminal.Init(false, TileCount);

	TArray<bool> bClosed;
	bClosed.Init(false, TileCount);

	// 不带启发的 Dijkstra —— 目标不是"某一格"而是"所有能到的格"，
	// 没有可以引导搜索的方向。
	TArray<FOpenNode> Open;
	CostSoFar[StartTile] = 0.0f;
	Open.Add({ 0.0f, 0.0f, StartTile });
	Open.Heapify();

	while (Open.Num() > 0)
	{
		FOpenNode Current;
		Open.HeapPop(Current);

		if (bClosed[Current.TileIndex])
		{
			continue;
		}
		bClosed[Current.TileIndex] = true;

		if (Current.TileIndex != StartTile)
		{
			OutReachable.Add(Current.TileIndex, CostSoFar[Current.TileIndex]);
		}

		if (bTerminal[Current.TileIndex])
		{
			continue;
		}

		const FTile& FromTile = Map.GetTile(Current.TileIndex);
		const bool bFromInZoC = IsInEnemyZoC.IsBound()
			&& IsInEnemyZoC.Execute(Current.TileIndex);

		for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
		{
			const EHexDirection Direction = static_cast<EHexDirection>(DirIndex);
			const int32 NeighborIndex = Grid.GetNeighbor(Current.TileIndex, Direction);
			if (NeighborIndex == INDEX_NONE || bClosed[NeighborIndex])
			{
				continue;
			}

			const float StepCost = XWMovement::GetStepCost(
				FromTile, Map.GetTile(NeighborIndex), Direction, CostParams);
			if (StepCost <= 0.0f
				|| !XWMovement::CanCrossTerrace(Map, Current.TileIndex, NeighborIndex, Direction, CostParams))
			{
				continue;   // 不可通行，或高低差过不去（2026-09-26）
			}

			const float NewCost = CostSoFar[Current.TileIndex] + StepCost;
			if (NewCost > MaxCost || NewCost >= CostSoFar[NeighborIndex])
			{
				continue;
			}

			CostSoFar[NeighborIndex] = NewCost;

			const bool bToInZoC = IsInEnemyZoC.IsBound()
				&& IsInEnemyZoC.Execute(NeighborIndex);
			bTerminal[NeighborIndex] = bFromInZoC && bToInZoC;

			Open.HeapPush({ NewCost, NewCost, NeighborIndex });
		}
	}
}
