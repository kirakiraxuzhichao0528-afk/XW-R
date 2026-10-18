// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Wandering.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "Hex/HexGrid.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MovementRules.h"
#include "World/Bonds.h"
#include "World/Kin.h"
#include "World/Network.h"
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
			if (!XWMovement::IsStandable(World.GetMap(), Neighbor, World.MovementParams)
				|| !XWMovement::CanCrossTerrace(World.GetMap(), Here, Neighbor, World.MovementParams))
			{
				continue;   // 2026-09-26：断崖 / 孤台也不走
			}
			// ⭐ 与游戏里其他地方同一套「站不站得上」—— 同格上限、异信仰不同格
			if (!World.CanStandAt(Handle, Neighbor)) { continue; }

			if (Neighbor == Previous) { WayBack = Neighbor; continue; }
			Options.Add(Neighbor);
		}

		// ⭐ 死路才允许回头
		if (Options.Num() == 0 && WayBack != INDEX_NONE) { Options.Add(WayBack); }
		if (Options.Num() == 0) { break; }

		// ⭐ 随机只决定下标 —— ⚠️ 走世界随机流（游荡），确定性全靠它
		const int32 Pick = Options[World.GetRandom(EXWRandom::Wandering).RandHelper(Options.Num())];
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
		if (!XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams))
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
	const int32 WhisperRadius = XWOuterGods::GetWhisperRadius(World);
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

// ---------------------------------------------------------------------------
// ⭐⭐ XY-9：信徒迁入
// ---------------------------------------------------------------------------

/** ⭐ 这座城的文明信他的神吗 —— ⭐ 用户定：**主信、次信都算** */
static bool CityAccepts(FCityHandle CityHandle, FGodHandle God, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }
	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	return Civ && Civ->BelievesIn(God);
}

/** ⭐ 他这格的视野半径 —— ⚠️ 视野本是按文明算的，无归属的人只能用自己脚下现算 */
static int32 GetPersonalSightRadius(int32 Tile, const FXWWorld& World)
{
	const FVisionParams& V = World.VisionParams;
	int32 Radius = V.BaseSightRadius;
	const EElevationType Elevation = World.GetMap().GetTile(Tile).Elevation;
	if (Elevation == EElevationType::Hills)     { Radius += V.HillsSightBonus; }
	if (Elevation == EElevationType::Mountains) { Radius += V.MountainSightBonus; }
	return Radius;
}

/** 他对这座城的向往（N15，重做落地 2e）：对城所属文明的认同 + 城里他最在乎的那个人的在乎度（取最高的一个，不加总，免得大城总赢） */
static float ScoreCity(FPersonHandle Handle, FCityHandle CityHandle, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return 0.0f; }
	float Care = 0.0f;
	for (FPersonHandle Citizen : City->Citizens) { Care = FMath::Max(Care, XWBonds::GetCare(World, Handle, Citizen)); }
	return XWNetwork::Get(World, FNetNode::Of(Handle), TEXT("Identification"), FNetNode::Of(City->Civilization)) + Care;
}

/**
 * 他想去哪座「信他的神」的城（主信、次信都算）：候选 = 视野里的（看见任意一格城境就算，从近到远）
 * + 他的亲友住着、得分大于 0 的城（看不见也算，2026-10-18 用户定甲；按离城中心从近到远排在后面）。
 * 得分最高的那座（`ScoreCity`）；一样高挑排在前面的（更近的）。全是 0 时就是视野里最近的那座 —— 和原来一样。
 */
static FCityHandle FindWelcomingCity(FPersonHandle Handle, const FPerson& Person, const FXWWorld& World, float& OutScore)
{
	TArray<FCityHandle> Seen, Candidates;
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Person.TileIndex,
		GetPersonalSightRadius(Person.TileIndex, World), Disk);

	for (int32 Tile : Disk)
	{
		if (!World.GetGrid().IsValidIndex(Tile)) { continue; }
		const FCityHandle Owner = World.GetCities().GetTileOwner(Tile);
		if (!Owner.IsSet() || Seen.Contains(Owner)) { continue; }
		Seen.Add(Owner);
		if (CityAccepts(Owner, Person.MainGod, World)) { Candidates.Add(Owner); }
	}

	// 亲友所在的城：他关系簿里的人，加上他的孩子（父母对子女不一定有一条关系）
	TArray<FPersonHandle> Close;
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Handle)))
	{
		for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.Kind == ENetNodeKind::Person) { Close.Add(Tie.Target.AsPerson()); } }
	}
	TArray<FPersonHandle> Kids;
	XWKin::GetChildren(World, Handle, Kids);
	Close.Append(Kids);
	TArray<FCityHandle> Far;
	for (FPersonHandle Other : Close)
	{
		const FCityHandle Home = World.GetCities().GetCityOf(Other);
		if (!Home.IsSet() || Seen.Contains(Home) || Far.Contains(Home) || !CityAccepts(Home, Person.MainGod, World)) { continue; }
		if (ScoreCity(Handle, Home, World) > 0.0f) { Far.Add(Home); }
	}
	const FHexGrid& Grid = World.GetGrid();
	Far.Sort([&World, &Grid, &Person](const FCityHandle& A, const FCityHandle& B)
		{
			const int32 DA = Grid.GetDistance(Person.TileIndex, World.GetCities().Find(A)->CenterTile);
			const int32 DB = Grid.GetDistance(Person.TileIndex, World.GetCities().Find(B)->CenterTile);
			return DA != DB ? DA < DB : A.Index < B.Index;
		});
	Candidates.Append(Far);

	FCityHandle Best;
	OutScore = 0.0f;
	for (FCityHandle City : Candidates)
	{
		const float Score = ScoreCity(Handle, City, World);
		if (!Best.IsSet() || Score > OutScore) { Best = City; OutScore = Score; }
	}
	return Best;
}

/** ⭐ 把人放回地图：从 `Center` 往外找第一格能走、站得上的 */
static bool PlaceNear(FPersonHandle Handle, int32 Center, FXWWorld& World)
{
	if (!World.GetGrid().IsValidIndex(Center)) { return false; }

	TArray<int32> Spiral;
	World.GetGrid().GetSpiral(Center, 6, Spiral);
	for (int32 Tile : Spiral)
	{
		if (!World.GetGrid().IsValidIndex(Tile)) { continue; }
		if (!XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { continue; }
		if (World.PlacePersonAt(Handle, Tile)) { return true; }
	}
	return false;
}

/**
 * ⭐⭐ 清理排队的人：队散了就放回地图。
 *
 * ```
 * 城已不存在             →  放回他入队时站的那格（QueueReturnTile）
 * 城还在，但不再信他的神  →  从队里摘掉，放回城附近
 * ```
 *
 * ⚠️⚠️ 进了队的人**不在地图上** —— ⭐ 没有这一步的话，城一没或一易主，
 *    他就会永远卡在一个看不见的地方，而那不报错。
 * ⏳ 眼下两种情况都走不到（AI 已删，没人打仗，🔗 旧 H-53），⭐ 但路要先铺好。
 */
static void ReleaseStaleImmigrants(FXWWorld& World)
{
	TArray<FPersonHandle> Queued;
	World.GetEntities().ForEachPerson(
		[&Queued](FPersonHandle Handle, const FPerson& Person)
		{
			if (Person.ImmigrantCity.IsSet() && !Person.IsOnMap()
				&& !Person.Civilization.IsSet())
			{
				Queued.Add(Handle);
			}
		});

	for (FPersonHandle Handle : Queued)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }

		const FCityHandle CityHandle = Person->ImmigrantCity;
		FCity* City = World.GetCities().Find(CityHandle);

		if (City && CityAccepts(CityHandle, Person->MainGod, World)) { continue; }

		int32 Back = Person->QueueReturnTile;
		if (City)
		{
			City->ImmigrantQueue.Remove(Handle);
			Back = City->CenterTile;
		}

		Person->ImmigrantCity = FCityHandle();
		Person->QueueReturnTile = INDEX_NONE;

		const FString Name = Person->Name;
		if (!PlaceNear(Handle, Back, World))
		{
			// ⚠️⚠️ 放不回去是真问题 —— 他会一直不在地图上
			UE_LOG(LogTemp, Warning,
				TEXT("[XW] The queue of %s broke up, but there is no tile nearby to put them back."), *Name);
		}
	}
}

/**
 * ⭐⭐ 信徒：看见信他的神的城 → 走进城境 → 入队（用户定：入队即从地图上消失）。
 *
 * @return true = 这一回合他在迁入这件事上**有动作**（⚠️ 调用方据此不再让他游荡）
 */
static bool TryImmigrate(FPersonHandle Handle, FXWWorld& World, bool& bOutMoved)
{
	bOutMoved = false;
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || !Person->IsOnMap() || !Person->MainGod.IsSet()) { return false; }

	// --- 挑目标（N15，重做落地 2e）：得分最高的城；已有目标的，只有出现得分更高的才换 ---
	{
		float BestScore = 0.0f;
		const FCityHandle Best = FindWelcomingCity(Handle, *Person, World, BestScore);
		const bool bKeep = Person->ImmigrantCity.IsSet() && CityAccepts(Person->ImmigrantCity, Person->MainGod, World);
		if (!bKeep || (Best.IsSet() && BestScore > ScoreCity(Handle, Person->ImmigrantCity, World))) { Person->ImmigrantCity = Best; }
		if (!Person->ImmigrantCity.IsSet()) { return false; }   // ⭐ 没有可去的城 —— 照常游荡
	}

	const FCityHandle CityHandle = Person->ImmigrantCity;

	auto EnqueueIfInside = [&World, Handle, CityHandle]() -> bool
	{
		FPerson* P = World.GetEntities().FindPerson(Handle);
		FCity* City = World.GetCities().Find(CityHandle);
		if (!P || !City || !P->IsOnMap()) { return false; }
		if (World.GetCities().GetTileOwner(P->TileIndex) != CityHandle) { return false; }

		P->QueueReturnTile = P->TileIndex;
		City->ImmigrantQueue.AddUnique(Handle);   // ⭐ 到达顺序即队列顺序
		World.TakePersonOffMap(Handle);           // ⭐ 用户定：进了队就从地图上消失
		return true;
	};

	if (EnqueueIfInside()) { return true; }

	// --- 朝城境里离他最近、站得上的那格走 ---
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }

	const FHexGrid& Grid = World.GetGrid();
	const int32 Here = Person->TileIndex;

	TArray<int32> Targets;
	for (int32 Tile : City->OwnedTiles)
	{
		if (!Grid.IsValidIndex(Tile)) { continue; }
		if (!XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { continue; }
		if (!World.CanStandAt(Handle, Tile)) { continue; }
		Targets.Add(Tile);
	}
	Targets.Sort([&Grid, Here](int32 A, int32 B)
		{
			const int32 DA = Grid.GetDistance(Here, A);
			const int32 DB = Grid.GetDistance(Here, B);
			return DA != DB ? DA < DB : A < B;
		});

	for (int32 Index = 0; Index < FMath::Min(3, Targets.Num()); ++Index)
	{
		if (WalkToward(Handle, Targets[Index], World))
		{
			bOutMoved = true;
			break;
		}
	}

	// ⭐ 这一回合走进了城境就当场入队
	EnqueueIfInside();
	return true;
}

int32 TickWandering(FXWWorld& World)
{
	// ⭐ XY-9：先把散了队的人放回地图，他们这回合就能照常行动
	ReleaseStaleImmigrants(World);

	// ⚠️ 先收句柄再动 —— ⭐ 在 ForEachPerson 里挪人是自找麻烦。
	TArray<FPersonHandle> Movers;
	World.GetEntities().ForEachPerson(
		[&Movers](FPersonHandle Handle, const FPerson& Person)
		{
			// ⭐ 只收**地图上、无归属、站着的凡人**
			//   ⚠️ 凡人这一条同时挡掉了亚当（准神，而且移动力本来就是 0）
			if (Person.Rank != ESequenceRank::Mortal || Person.IsMonster()) { return; }   // 怪物自己行动（d4-a）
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
			int32 Goal = Person->FounderSite;

			// 城址被人占着（每格 1 人之后才会出现，ER-6-11d d1-a）：走到城址旁边等，
			// 挨着了由文明诞生那一步处理让路 / 等待（`TickFounders`）
			if (Person->TileIndex != Goal && !World.CanStandAt(Handle, Goal))
			{
				const FHexGrid& G = World.GetGrid();
				if (G.GetDistance(Person->TileIndex, Goal) <= 1) { continue; }

				TArray<int32> Around;
				G.GetNeighbors(Goal, Around);
				const FMovementCostParams Cost = World.GetMovementParamsFor(Handle);
				int32 Best = INDEX_NONE, BestDistance = MAX_int32;
				for (int32 Tile : Around)   // ⚠️ 网格邻格序 —— 确定性
				{
					if (!XWMovement::IsStandable(World.GetMap(), Tile, Cost) || !World.CanStandAt(Handle, Tile)) { continue; }
					const int32 D = G.GetDistance(Person->TileIndex, Tile);
					if (D < BestDistance) { BestDistance = D; Best = Tile; }
				}
				if (Best == INDEX_NONE) { continue; }
				Goal = Best;
			}

			if (Person->TileIndex != Goal && WalkToward(Handle, Goal, World))
			{
				++Moved;
			}
			continue;
		}

		// --- ② 被影响过、还没成为信徒 → 走向核心区 ---
		if (Person->WhisperSource.IsSet() && !Person->MainGod.IsSet())
		{
			const FGod* God = World.GetGods().Find(Person->WhisperSource);

			// ⚠️ 神陨落了 / 没投影 —— ⭐ 没有可追的东西了，退回游荡
			if (God && God->IsAlive() && God->HasProjection())
			{
				if (SeekCore(Handle, *God, World)) { ++Moved; }
				continue;   // ⚠️ 到了核心区就停，**不**掉进下面的游荡
			}
		}

		// --- ⭐ XY-9：信徒看见信他的神的城 → 走过去 → 入队 ---
		{
			bool bMovedToCity = false;
			if (TryImmigrate(Handle, World, bMovedToCity))
			{
				if (bMovedToCity) { ++Moved; }
				continue;
			}
		}

		// --- ③ 其余 → 随机游荡 ---
		if (Wander(Handle, World)) { ++Moved; }
	}

	return Moved;
}

} // namespace XWWandering
