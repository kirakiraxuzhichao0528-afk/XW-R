// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Entity/EntityRegistry.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MapOccupancy.h"
#include "World/WorldMap.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 移动与寻路的测试
 * ============================================================================
 *
 * 用**手工构造的地图**，不用生成器产出的 —— 因为要精确控制地形来验证
 * "绕开山脉"、"跨接缝走近路"这类具体行为，随机地图做不到。
 * ============================================================================
 */

namespace XWMoveTest
{
	/** 造一张全是草原平地的空白地图 */
	static void MakeFlatMap(FWorldMap& Map, int32 Width, int32 Height)
	{
		Map.Initialize(Width, Height);

		FWorldMapBulkScope Scope(Map);
		for (int32 Index = 0; Index < Map.GetTileCount(); ++Index)
		{
			Map.SetTerrain(Index, ETerrainType::Grassland);
			Map.SetElevation(Index, EElevationType::Flat);
			Map.SetFeature(Index, EFeatureType::None);
		}
	}

	static int32 At(const FWorldMap& Map, int32 Col, int32 Row)
	{
		return Map.GetGrid().ToIndex(FHexOffset(Col, Row));
	}
}


// ---------------------------------------------------------------------------
// 1. 移动消耗规则
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMovementCostTest,
	"XW.Movement.Cost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMovementCostTest::RunTest(const FString& Parameters)
{
	const FMovementCostParams Params;

	auto MakeTile = [](ETerrainType Terrain, EElevationType Elevation, EFeatureType Feature)
	{
		FTile Tile;
		Tile.Terrain = Terrain;
		Tile.Elevation = Elevation;
		Tile.Feature = Feature;
		return Tile;
	};

	// --- 基础 ---
	TestEqual(TEXT("草原平地应为 1"),
		XWMovement::GetEnterCost(
			MakeTile(ETerrainType::Grassland, EElevationType::Flat, EFeatureType::None), Params),
		1.0f);

	TestEqual(TEXT("丘陵应为 2"),
		XWMovement::GetEnterCost(
			MakeTile(ETerrainType::Grassland, EElevationType::Hills, EFeatureType::None), Params),
		2.0f);

	// --- 地貌与起伏**取最大值，不相加**（文明6 的规则） ---
	//
	// ⚠️⚠️ 这条断言 2026-09-10 翻过一次：原先测的是「丘陵(2) + 森林(1) = 3」。
	//    ⭐ 而决策记录写的是「移动力与地形移动消耗：沿用文明6」，
	//       文明6 里「林地丘陵」就是 2 —— 相加是偏差，不是设计。
	//    规则翻了，断言跟着翻，不是删掉。
	TestEqual(TEXT("平地森林应为 2"),
		XWMovement::GetEnterCost(
			MakeTile(ETerrainType::Grassland, EElevationType::Flat, EFeatureType::Forest), Params),
		2.0f);

	TestEqual(TEXT("丘陵森林仍为 2 —— 不叠加，谁贵算谁"),
		XWMovement::GetEnterCost(
			MakeTile(ETerrainType::Grassland, EElevationType::Hills, EFeatureType::Forest), Params),
		2.0f);

	// 移动力上限是 2.0，所以这一条同时守着「单步不超预算」——
	// 相加的话丘陵森林是 3，任何单步都超预算，得靠兜底规则才走得动。
	TestTrue(TEXT("最贵的常见地形不应超过移动力上限"),
		XWMovement::GetEnterCost(
			MakeTile(ETerrainType::Grassland, EElevationType::Hills, EFeatureType::Forest), Params)
		<= 2.0f);

	// --- 不可通行 ---
	TestFalse(TEXT("山脉不可通行"),
		XWMovement::IsPassable(
			MakeTile(ETerrainType::Grassland, EElevationType::Mountains, EFeatureType::None),
			Params));

	TestFalse(TEXT("大洋不可通行（陆上活动）"),
		XWMovement::IsPassable(
			MakeTile(ETerrainType::Ocean, EElevationType::Flat, EFeatureType::None), Params));

	TestFalse(TEXT("海岸不可通行（陆上活动）"),
		XWMovement::IsPassable(
			MakeTile(ETerrainType::Coast, EElevationType::Flat, EFeatureType::None), Params));

	// 开了水域通行就应该能走
	{
		FMovementCostParams WaterParams;
		WaterParams.bWaterPassable = true;
		TestTrue(TEXT("允许水域通行时海岸应可走"),
			XWMovement::IsPassable(
				MakeTile(ETerrainType::Coast, EElevationType::Flat, EFeatureType::None),
				WaterParams));
	}

	// --- 渡河 ---
	// ⚠️ 消耗值是未决规则，这里只验证「机制生效」，不验证具体数字
	{
		FTile From = MakeTile(ETerrainType::Grassland, EElevationType::Flat, EFeatureType::None);
		const FTile To = From;

		const float NoRiver = XWMovement::GetStepCost(
			From, To, EHexDirection::East, Params);

		From.RiverEdges |= (1u << (uint8)EHexDirection::East);
		const float WithRiver = XWMovement::GetStepCost(
			From, To, EHexDirection::East, Params);

		TestEqual(TEXT("渡河应额外消耗设定的数值"),
			WithRiver - NoRiver, Params.RiverCrossingExtraCost);

		// 只有跨过有河那条边才算渡河
		const float OtherDirection = XWMovement::GetStepCost(
			From, To, EHexDirection::West, Params);
		TestEqual(TEXT("走别的方向不应算渡河"), OtherDirection, NoRiver);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 寻路：最优性、绕障、环绕
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPathfinderTest,
	"XW.Movement.Pathfinder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPathfinderTest::RunTest(const FString& Parameters)
{
	FWorldMap Map;
	XWMoveTest::MakeFlatMap(Map, 30, 20);

	const FHexGrid& Grid = Map.GetGrid();
	const FHexPathfinder Pathfinder(Grid, Map);

	// --- 起点即终点 ---
	{
		FPathRequest Request;
		Request.StartTile = XWMoveTest::At(Map, 5, 5);
		Request.GoalTile = Request.StartTile;

		const FPathResult Result = Pathfinder.FindPath(Request);
		TestTrue(TEXT("起点即终点应成功"), Result.bSuccess);
		TestEqual(TEXT("路径应只含一格"), Result.Tiles.Num(), 1);
		TestEqual(TEXT("消耗应为 0"), Result.TotalCost, 0.0f);
	}

	// --- 空地上的直线：消耗应等于距离 ---
	{
		FPathRequest Request;
		Request.StartTile = XWMoveTest::At(Map, 3, 10);
		Request.GoalTile = XWMoveTest::At(Map, 12, 10);

		const FPathResult Result = Pathfinder.FindPath(Request);
		TestTrue(TEXT("平地上应能找到路"), Result.bSuccess);

		const int32 Distance = Grid.GetDistance(Request.StartTile, Request.GoalTile);
		TestEqual(TEXT("全平地时消耗应等于六边形距离"),
			Result.TotalCost, static_cast<float>(Distance));
		TestEqual(TEXT("步数应等于距离"), Result.GetStepCount(), Distance);

		// 路径必须首尾正确且逐格相邻
		TestEqual(TEXT("路径应从起点开始"), Result.Tiles[0], Request.StartTile);
		TestEqual(TEXT("路径应到终点结束"), Result.Tiles.Last(), Request.GoalTile);

		for (int32 Index = 0; Index + 1 < Result.Tiles.Num(); ++Index)
		{
			if (Grid.GetDistance(Result.Tiles[Index], Result.Tiles[Index + 1]) != 1)
			{
				AddError(FString::Printf(
					TEXT("路径第 %d 步不是相邻格 —— 路径断了"), Index));
				return false;
			}
		}
	}

	// --- 绕开山脉 ---
	{
		// 在第 10 列竖一堵山墙，只在第 3 行留一个缺口
		{
			FWorldMapBulkScope Scope(Map);
			for (int32 Row = 0; Row < Grid.GetHeight(); ++Row)
			{
				if (Row == 3) { continue; }
				Map.SetElevation(XWMoveTest::At(Map, 10, Row), EElevationType::Mountains);
			}
		}

		FPathRequest Request;
		Request.StartTile = XWMoveTest::At(Map, 8, 10);
		Request.GoalTile = XWMoveTest::At(Map, 12, 10);

		const FPathResult Result = Pathfinder.FindPath(Request);
		TestTrue(TEXT("有缺口时应能绕过去"), Result.bSuccess);

		// 路径里绝不能出现山脉
		for (int32 TileIndex : Result.Tiles)
		{
			if (Map.GetTile(TileIndex).Elevation == EElevationType::Mountains)
			{
				AddError(TEXT("★ 路径穿过了不可通行的山脉"));
				return false;
			}
		}

		// 必须从缺口过
		bool bPassedGap = Result.Tiles.Contains(XWMoveTest::At(Map, 10, 3));
		TestTrue(TEXT("应从唯一的缺口通过"), bPassedGap);

		// 绕路必然比直线远
		TestTrue(TEXT("绕路的消耗应大于直线距离"),
			Result.TotalCost > Grid.GetDistance(Request.StartTile, Request.GoalTile));

		// --- 把缺口也堵上 ---
		// ⚠️ 注意：**一堵贯穿南北的山墙在筒状地图上并不能隔断东西**。
		//    从第 8 列往西绕过接缝，能从第 29 列绕回第 12 列，全程不碰第 10 列。
		//    这不是 bug，正是 X 轴环绕生效的证明。
		{
			FWorldMapBulkScope Scope(Map);
			Map.SetElevation(XWMoveTest::At(Map, 10, 3), EElevationType::Mountains);
		}

		const FPathResult Detour = Pathfinder.FindPath(Request);
		TestTrue(TEXT("★ 筒状地图上单条经线墙隔不断东西，应绕接缝走通"), Detour.bSuccess);
		TestTrue(TEXT("绕接缝的路应远长于原来穿缺口的路"),
			Detour.GetStepCount() > Result.GetStepCount() * 1.5f);

		for (int32 TileIndex : Detour.Tiles)
		{
			if (Map.GetTile(TileIndex).Elevation == EElevationType::Mountains)
			{
				AddError(TEXT("绕行路径仍穿过了山脉"));
				return false;
			}
		}
	}

	// --- 真正的无路可达：把终点整个围死 ---
	// 要在筒状地图上隔断，得围一圈，不能只砌一道墙。
	{
		FWorldMap Sealed;
		XWMoveTest::MakeFlatMap(Sealed, 30, 20);
		const FHexPathfinder Finder(Sealed.GetGrid(), Sealed);

		const int32 Goal = XWMoveTest::At(Sealed, 20, 10);
		{
			FWorldMapBulkScope Scope(Sealed);
			TArray<int32> Ring;
			Sealed.GetGrid().GetRing(Goal, 1, Ring);
			for (int32 TileIndex : Ring)
			{
				Sealed.SetElevation(TileIndex, EElevationType::Mountains);
			}
		}

		FPathRequest Request;
		Request.StartTile = XWMoveTest::At(Sealed, 5, 10);
		Request.GoalTile = Goal;

		const FPathResult Result = Finder.FindPath(Request);
		TestFalse(TEXT("终点被围死时应失败"), Result.bSuccess);
		TestEqual(TEXT("失败时不应返回路径"), Result.Tiles.Num(), 0);
	}

	// --- 终点本身不可通行 ---
	{
		FWorldMap Blocked;
		XWMoveTest::MakeFlatMap(Blocked, 30, 20);
		const FHexPathfinder Finder(Blocked.GetGrid(), Blocked);

		const int32 Goal = XWMoveTest::At(Blocked, 20, 10);
		{
			FWorldMapBulkScope Scope(Blocked);
			Blocked.SetElevation(Goal, EElevationType::Mountains);
		}

		FPathRequest Request;
		Request.StartTile = XWMoveTest::At(Blocked, 5, 10);
		Request.GoalTile = Goal;

		TestFalse(TEXT("终点是山脉时应失败"), Finder.FindPath(Request).bSuccess);

		// 但允许"走到不可通行的终点"时应能找到路（用于走向敌人/城市这类需求）
		Request.bAllowBlockedGoal = true;
		TestTrue(TEXT("允许阻挡终点时应能规划到那里"),
			Finder.FindPath(Request).bSuccess);
	}

	// --- X 轴环绕：应走近路 ---
	{
		FWorldMap WrapMap;
		XWMoveTest::MakeFlatMap(WrapMap, 30, 20);
		const FHexPathfinder WrapFinder(WrapMap.GetGrid(), WrapMap);

		const int32 Left = XWMoveTest::At(WrapMap, 1, 10);
		const int32 Right = XWMoveTest::At(WrapMap, 28, 10);

		FPathRequest Request;
		Request.StartTile = Left;
		Request.GoalTile = Right;

		const FPathResult Result = WrapFinder.FindPath(Request);
		TestTrue(TEXT("跨接缝应能找到路"), Result.bSuccess);

		// 绕过去只要 3 步，直着走要 27 步
		const int32 WrapDistance = WrapMap.GetGrid().GetDistance(Left, Right);
		TestEqual(TEXT("★ 跨接缝应走近路"),
			Result.TotalCost, static_cast<float>(WrapDistance));
		TestTrue(TEXT("近路应远短于横穿地图"), Result.GetStepCount() < 10);
	}

	// --- 移动力上界 ---
	{
		FWorldMap SmallMap;
		XWMoveTest::MakeFlatMap(SmallMap, 30, 20);
		const FHexPathfinder Finder(SmallMap.GetGrid(), SmallMap);

		FPathRequest Request;
		Request.StartTile = XWMoveTest::At(SmallMap, 3, 10);
		Request.GoalTile = XWMoveTest::At(SmallMap, 15, 10);
		Request.MaxCost = 5.0f;

		const FPathResult Result = Finder.FindPath(Request);
		TestFalse(TEXT("超出移动力预算时应失败"), Result.bSuccess);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. 可达范围
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWReachableTest,
	"XW.Movement.Reachable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWReachableTest::RunTest(const FString& Parameters)
{
	FWorldMap Map;
	XWMoveTest::MakeFlatMap(Map, 30, 20);

	const FHexGrid& Grid = Map.GetGrid();
	const FHexPathfinder Pathfinder(Grid, Map);
	const FMovementCostParams Params;

	const int32 Center = XWMoveTest::At(Map, 15, 10);

	TMap<int32, float> Reachable;
	Pathfinder.FindReachable(Center, 2.0f, Params, Reachable);

	// 全平地、每步 1，所以 2 点移动力 = 半径 2 的范围 = 6 + 12 = 18 格（不含中心）
	TestEqual(TEXT("2 点移动力应覆盖两环共 18 格"), Reachable.Num(), 18);
	TestFalse(TEXT("结果不应包含起点自身"), Reachable.Contains(Center));

	// 每格记录的消耗应等于它到中心的距离
	for (const auto& Pair : Reachable)
	{
		const int32 Distance = Grid.GetDistance(Center, Pair.Key);
		if (!FMath::IsNearlyEqual(Pair.Value, static_cast<float>(Distance)))
		{
			AddError(FString::Printf(
				TEXT("格子 %d 的消耗 %.1f 与距离 %d 不符"),
				Pair.Key, Pair.Value, Distance));
			return false;
		}
	}

	// 与逐个寻路的结果必须一致 —— 两条代码路径不能给出不同答案
	for (const auto& Pair : Reachable)
	{
		FPathRequest Request;
		Request.StartTile = Center;
		Request.GoalTile = Pair.Key;

		const FPathResult Result = Pathfinder.FindPath(Request);
		if (!Result.bSuccess || !FMath::IsNearlyEqual(Result.TotalCost, Pair.Value))
		{
			AddError(FString::Printf(
				TEXT("★ 可达范围说到格子 %d 要 %.1f，但寻路给出 %.1f —— 两条路径不一致"),
				Pair.Key, Pair.Value, Result.TotalCost));
			return false;
		}
	}

	// 地形变贵之后，同样的移动力应该覆盖更少
	{
		FWorldMapBulkScope Scope(Map);
		TArray<int32> Ring;
		Grid.GetRing(Center, 1, Ring);
		for (int32 TileIndex : Ring)
		{
			Map.SetElevation(TileIndex, EElevationType::Hills);
		}
	}

	TMap<int32, float> AfterHills;
	Pathfinder.FindReachable(Center, 2.0f, Params, AfterHills);
	TestTrue(TEXT("周围变丘陵后可达范围应缩小"), AfterHills.Num() < Reachable.Num());

	return true;
}


// ---------------------------------------------------------------------------
// 4. 控制区（ZoC）与占位索引
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWZoneOfControlTest,
	"XW.Movement.ZoneOfControl",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWZoneOfControlTest::RunTest(const FString& Parameters)
{
	FWorldMap Map;
	XWMoveTest::MakeFlatMap(Map, 30, 20);
	const FHexGrid& Grid = Map.GetGrid();

	FEntityRegistry Registry;

	FCivilization CivA;
	CivA.Name = TEXT("我方");
	const FCivilizationHandle Mine = Registry.AddCivilization(MoveTemp(CivA));

	FCivilization CivB;
	CivB.Name = TEXT("敌方");
	const FCivilizationHandle Theirs = Registry.AddCivilization(MoveTemp(CivB));

	// 敌人站在 (15,10)
	const int32 EnemyTile = XWMoveTest::At(Map, 15, 10);
	{
		FPerson Enemy;
		Enemy.Name = TEXT("敌兵");
		Enemy.State = EPersonState::OnMap;
		Enemy.TileIndex = EnemyTile;
		Registry.AddPerson(Theirs, MoveTemp(Enemy));
	}

	FMapOccupancy Occupancy;
	Occupancy.Rebuild(Registry);

	// --- 索引本身 ---
	TestEqual(TEXT("应有一格被占据"), Occupancy.GetOccupiedTileCount(), 1);
	TestEqual(TEXT("敌人所在格应有 1 人"),
		Occupancy.GetPeopleAt(EnemyTile).Num(), 1);
	TestTrue(TEXT("对我方而言该格有外国人"),
		Occupancy.HasForeignerAt(EnemyTile, Mine, Registry));
	TestFalse(TEXT("对敌方自己而言不算外国人"),
		Occupancy.HasForeignerAt(EnemyTile, Theirs, Registry));

	// --- 控制区覆盖敌人自身与相邻一圈 ---
	TestTrue(TEXT("敌人脚下应在控制区内"),
		Occupancy.IsInForeignZoneOfControl(EnemyTile, Mine, Registry, Grid));

	TArray<int32> Ring;
	Grid.GetRing(EnemyTile, 1, Ring);
	for (int32 TileIndex : Ring)
	{
		if (!Occupancy.IsInForeignZoneOfControl(TileIndex, Mine, Registry, Grid))
		{
			AddError(TEXT("敌人相邻格应在控制区内"));
			return false;
		}
	}

	Grid.GetRing(EnemyTile, 3, Ring);
	for (int32 TileIndex : Ring)
	{
		if (Occupancy.IsInForeignZoneOfControl(TileIndex, Mine, Registry, Grid))
		{
			AddError(TEXT("离敌人 3 格不该在控制区内"));
			return false;
		}
	}

	// --- ZoC 会中止移动 ---
	// 规则：从控制区内的一格走到控制区内的另一格，移动到此为止。
	// 所以穿过敌人身侧的路径会被截断。
	{
		const FHexPathfinder Pathfinder(Grid, Map);

		FZoneOfControlQuery ZoCQuery;
		ZoCQuery.BindLambda(
			[&Occupancy, Mine, &Registry, &Grid](int32 TileIndex)
			{
				return Occupancy.IsInForeignZoneOfControl(TileIndex, Mine, Registry, Grid);
			});

		// 从敌人西侧走到东侧，直线会连穿两格控制区
		FPathRequest Request;
		Request.StartTile = XWMoveTest::At(Map, 12, 10);
		Request.GoalTile = XWMoveTest::At(Map, 18, 10);
		Request.IsInEnemyZoC = ZoCQuery;

		const FPathResult WithZoC = Pathfinder.FindPath(Request);

		// 对照组：不考虑 ZoC
		FPathRequest Plain = Request;
		Plain.IsInEnemyZoC = FZoneOfControlQuery();
		const FPathResult WithoutZoC = Pathfinder.FindPath(Plain);

		TestTrue(TEXT("不考虑 ZoC 时应能直穿"), WithoutZoC.bSuccess);

		// 有 ZoC 时要么绕远，要么走不通 —— 总之不该和直穿一样便宜
		if (WithZoC.bSuccess)
		{
			TestTrue(TEXT("★ 有控制区时路径不该与无视控制区时一样便宜"),
				WithZoC.TotalCost > WithoutZoC.TotalCost);
		}
	}

	// --- ⭐⭐ **重伤者不施加控制区**（M7.3，2026-09-06 用户定）---
	//
	//   ⚠️ 用户原话：「**重伤者，不能有 ZoC**」。
	//      ⭐ 他不能移动、不能攻击、不占格 ——
	//      ⭐⭐ 那就没有理由让一具躺在地上的躯体**逼停一支军队**。
	{
		TArray<FPersonHandle> All;
		Registry.GetAllPeople(All);
		const FPersonHandle Enemy = All[0];

		TestTrue(TEXT("★ 打倒之前，他的确施加控制区"),
			Occupancy.IsInForeignZoneOfControl(EnemyTile, Mine, Registry, Grid));

		if (FPerson* Fallen = Registry.FindPerson(Enemy))
		{
			Fallen->bIncapacitated = true;
		}

		TestFalse(TEXT("★★⭐ 倒下之后**控制区没了** —— "
			"⚠️ 一具既打不了你也拦不住你的躯体，⭐ 不该逼停一支军队"),
			Occupancy.IsInForeignZoneOfControl(EnemyTile, Mine, Registry, Grid));

		TArray<int32> Around;
		Grid.GetRing(EnemyTile, 1, Around);
		for (int32 TileIndex : Around)
		{
			if (Occupancy.IsInForeignZoneOfControl(TileIndex, Mine, Registry, Grid))
			{
				AddError(TEXT("★ 倒下的人相邻格也不该在控制区内"));
				break;
			}
		}

		// ⚠️ `HasForeignerAt` 的语义**没变** —— ⭐ 他还在那儿，只是躺着
		TestTrue(TEXT("★⭐ 但「这格有没有外国人」的答案没变 —— "
			"⚠️ 别顺手改掉那个函数的语义"),
			Occupancy.HasForeignerAt(EnemyTile, Mine, Registry));

		// ⭐ 站起来，控制区回来
		if (FPerson* Risen = Registry.FindPerson(Enemy))
		{
			Risen->bIncapacitated = false;
		}
		TestTrue(TEXT("★ 站起来之后控制区又有了"),
			Occupancy.IsInForeignZoneOfControl(EnemyTile, Mine, Registry, Grid));
	}

	// --- 索引随移动更新 ---
	{
		TArray<FPersonHandle> All;
		Registry.GetAllPeople(All);
		const FPersonHandle Enemy = All[0];

		const int32 NewTile = XWMoveTest::At(Map, 20, 10);
		Occupancy.OnPersonMoved(Enemy, EnemyTile, NewTile);

		TestEqual(TEXT("旧格应已清空"), Occupancy.GetPeopleAt(EnemyTile).Num(), 0);
		TestEqual(TEXT("新格应有人"), Occupancy.GetPeopleAt(NewTile).Num(), 1);
		TestEqual(TEXT("被占据的格数仍应为 1"), Occupancy.GetOccupiedTileCount(), 1);

		// 离开地图
		Occupancy.OnPersonRemoved(Enemy, NewTile);
		TestEqual(TEXT("离开地图后不应再占据任何格"),
			Occupancy.GetOccupiedTileCount(), 0);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
