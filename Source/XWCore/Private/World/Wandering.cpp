// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Wandering.h"

#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "Hex/HexGrid.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MovementRules.h"
#include "World/OuterGods.h"
#include "World/XWWorld.h"

namespace XWWandering
{

bool WalkToward(FPersonHandle Handle, int32 GoalTile, FXWWorld& World)
{
	// ⭐ 规划**整条**路（不受本回合移动力限制），⚠️ 且绕开站不上去的格子 ——
	//    用户定：「路被别人挡住就绕行」。
	const FPathResult Path = World.PlanPath(Handle, GoalTile,
		/*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ true);
	if (!Path.bSuccess || Path.GetStepCount() == 0) { return false; }

	// ⭐ 沿路一格一格走，走到移动力用完。
	//    ⚠️ 每一步都走 `MovePersonTo` 而不是直接改坐标 ——
	//       ⭐ 占位索引、移动力扣减、视野刷新都在那一个入口里，绕开它就会漏一样。
	bool bMoved = false;
	for (int32 Step = 1; Step < Path.Tiles.Num(); ++Step)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->MovementLeft <= 0.0f) { break; }

		if (!World.MovePersonTo(Handle, Path.Tiles[Step])) { break; }
		bMoved = true;
	}
	return bMoved;
}

/**
 * ⭐ 随机游荡：每一步挑一个能走、站得上的邻格，⚠️ **不走回头路**（死路除外），
 *    一直走到这回合移动力用完（用户 2026-09-21 定：走满移动力，约 2 格）。
 *
 * ⚠️ 不走回头路是为了让人**真的散开** —— ⭐ 纯随机的话，两步里有六分之一
 *    会原地折返，看上去像在原地抖。
 */
static bool Wander(FPersonHandle Handle, FXWWorld& World)
{
	const FHexGrid& Grid = World.GetGrid();

	int32 Previous = INDEX_NONE;
	bool bMoved = false;

	TArray<int32> Neighbors;
	TArray<int32> Options;

	// ⚠️ 上限 8 步只是防死循环的护栏 —— ⭐ 正常情况下移动力 2 两步就用完了。
	for (int32 Guard = 0; Guard < 8; ++Guard)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || !Person->IsOnMap() || Person->MovementLeft <= 0.0f) { break; }

		const int32 Here = Person->TileIndex;
		Grid.GetNeighbors(Here, Neighbors);

		Options.Reset();
		int32 WayBack = INDEX_NONE;
		for (int32 Neighbor : Neighbors)   // ⚠️ 邻格顺序固定 —— 确定性
		{
			if (!Grid.IsValidIndex(Neighbor)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Neighbor),
				World.MovementParams))
			{
				continue;
			}
			// ⭐ 与游戏里其他地方同一套「站不站得上」—— 同格上限、异信仰不同格
			if (!World.CanStandAt(Handle, Neighbor)) { continue; }

			if (Neighbor == Previous) { WayBack = Neighbor; continue; }
			Options.Add(Neighbor);
		}

		// ⭐ 死路才允许回头
		if (Options.Num() == 0 && WayBack != INDEX_NONE) { Options.Add(WayBack); }
		if (Options.Num() == 0) { break; }

		// ⭐ 随机只决定下标 —— ⚠️ 走 `SimulationStream`，确定性全靠它
		const int32 Pick = Options[World.GetSimulationStream().RandHelper(Options.Num())];
		if (!World.MovePersonTo(Handle, Pick)) { break; }

		Previous = Here;
		bMoved = true;
	}

	return bMoved;
}

/** ⭐ 收齐某圈里「能走、他站得上」的格子，⚠️ 按「离他近 → 下标小」排好 */
static void CollectFreeTiles(FPersonHandle Handle, int32 Center, int32 Radius,
	int32 From, const FXWWorld& World, TArray<int32>& Out)
{
	const FHexGrid& Grid = World.GetGrid();

	TArray<int32> Disk;
	Grid.GetSpiral(Center, Radius, Disk);

	Out.Reset();
	for (int32 Tile : Disk)
	{
		if (!Grid.IsValidIndex(Tile)) { continue; }
		if (!XWMovement::IsPassable(World.GetMap().GetTile(Tile), World.MovementParams))
		{
			continue;
		}
		if (!World.CanStandAt(Handle, Tile)) { continue; }
		Out.Add(Tile);
	}

	Out.Sort([&Grid, From](int32 A, int32 B)
		{
			const int32 DA = Grid.GetDistance(From, A);
			const int32 DB = Grid.GetDistance(From, B);
			return DA != DB ? DA < DB : A < B;
		});
}

/**
 * ⭐⭐ 被呓语影响、还没成为信徒的人：**走向神的核心区，进了就停**。
 *
 * ⚠️⚠️ 目标**不是投影格本身** —— ⭐ 呓语含水域，投影格可能落在水上，
 *    那一格根本走不进去。所以目标是「核心区里离他最近、能走、站得上的格子」。
 *
 * ⚠️ 核心区只有 7 格，可能被挤满：
 *    ⭐ 他已经在呓语圈里 → **原地等**（他照样在攒回合，没必要乱挤）；
 *    ⭐ 他还在圈外      → 先走进呓语圈再说。
 */
static bool SeekCore(FPersonHandle Handle, const FGod& God, FXWWorld& World)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || !Person->IsOnMap()) { return false; }

	const FHexGrid& Grid = World.GetGrid();
	const int32 Here = Person->TileIndex;
	const int32 CoreRadius = FMath::Max(0, World.OuterGodParams.WhisperCoreRadius);
	const int32 WhisperRadius = XWOuterGods::GetWhisperRadius(World.OuterGodParams);
	const int32 Distance = Grid.GetDistance(Here, God.ProjectionTile);

	// ⭐ 用户原话：「进了核心区就停」
	if (Distance <= CoreRadius) { return false; }

	TArray<int32> Targets;
	CollectFreeTiles(Handle, God.ProjectionTile, CoreRadius, Here, World, Targets);

	if (Targets.Num() == 0)
	{
		// ⚠️ 核心区挤满了（或全是水）
		if (Distance <= WhisperRadius) { return false; }   // ⭐ 已在圈里，原地等
		CollectFreeTiles(Handle, God.ProjectionTile, WhisperRadius, Here, World, Targets);
	}

	// ⚠️ 最多试三个目标 —— ⭐ 最近的那格可能被一圈人围住走不到，
	//    但不值得为此把所有候选都跑一遍寻路。
	for (int32 Index = 0; Index < FMath::Min(3, Targets.Num()); ++Index)
	{
		if (WalkToward(Handle, Targets[Index], World)) { return true; }
	}
	return false;
}

int32 TickWandering(FXWWorld& World)
{
	// ⚠️ 先收句柄再动 —— ⭐ 在 ForEachPerson 里挪人是自找麻烦。
	TArray<FPersonHandle> Movers;
	World.GetEntities().ForEachPerson(
		[&Movers](FPersonHandle Handle, const FPerson& Person)
		{
			// ⭐ 只收**地图上、无归属、站着的凡人**
			//   ⚠️ 凡人这一条同时挡掉了亚当（天使之王，而且移动力本来就是 0）
			if (Person.Rank != ESequenceRank::Mortal) { return; }
			if (Person.Civilization.IsSet()) { return; }   // ⭐ 用户定：有文明的人先不管
			if (!Person.IsOnMap()) { return; }
			if (Person.IsIncapacitated()) { return; }
			Movers.Add(Handle);
		});

	int32 Moved = 0;

	for (FPersonHandle Handle : Movers)   // ⚠️ 按槽位顺序 —— 确定性
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }

		// --- ① 开国者 → 朝城址走，⭐ 到了就原地等（建城在文明诞生那一步）---
		if (Person->FounderSite != INDEX_NONE)
		{
			if (Person->TileIndex != Person->FounderSite
				&& WalkToward(Handle, Person->FounderSite, World))
			{
				++Moved;
			}
			continue;
		}

		// --- ② 被影响过、还没成为信徒 → 走向核心区 ---
		if (Person->WhisperSource.IsSet() && !Person->BelievedGod.IsSet())
		{
			const FGod* God = World.GetGods().Find(Person->WhisperSource);

			// ⚠️ 神陨落了 / 没投影 —— ⭐ 没有可追的东西了，退回游荡
			if (God && God->IsAlive() && God->HasProjection())
			{
				if (SeekCore(Handle, *God, World)) { ++Moved; }
				continue;   // ⚠️ 到了核心区就停，**不**掉进下面的游荡
			}
		}

		// --- ③ 其余 → 随机游荡 ---
		if (Wander(Handle, World)) { ++Moved; }
	}

	return Moved;
}

} // namespace XWWandering
