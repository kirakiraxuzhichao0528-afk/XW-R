// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MapOccupancy.h"
#include "Vision/CivilizationKnowledge.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 视野与认知快照的测试
 * ============================================================================
 *
 * ⭐ 最要紧的一条：**真实地图变了，没看见的文明的认知不该跟着变。**
 *
 *   这条不成立的话，整个"AI 会误判"的设计就是空的 ——
 *   AI 会永远知道真相，只是假装看不见。
 * ============================================================================
 */

namespace XWVisionTest
{
	struct FScene
	{
		FWorldMap Truth;
		FEntityRegistry Registry;
		FMapOccupancy Occupancy;
		FKnowledgeSystem Knowledge;
		FVisionParams Params;

		FCivilizationHandle CivA;
		FCivilizationHandle CivB;

		const FHexGrid& GetGrid() const { return Truth.GetGrid(); }

		int32 At(int32 Col, int32 Row) const
		{
			return Truth.GetGrid().ToIndex(FHexOffset(Col, Row));
		}
	};

	/** 造一个两文明的场景：全平地草原，各有一个人在地图上 */
	static void BuildScene(FScene& Scene, int32 Width = 30, int32 Height = 20)
	{
		Scene.Truth.Initialize(Width, Height);
		{
			FWorldMapBulkScope Bulk(Scene.Truth);
			for (int32 Index = 0; Index < Scene.Truth.GetTileCount(); ++Index)
			{
				Scene.Truth.SetTerrain(Index, ETerrainType::Grassland);
				Scene.Truth.SetElevation(Index, EElevationType::Flat);
			}
		}

		FCivilization A;
		A.Name = TEXT("甲国");
		Scene.CivA = Scene.Registry.AddCivilization(MoveTemp(A));

		FCivilization B;
		B.Name = TEXT("乙国");
		Scene.CivB = Scene.Registry.AddCivilization(MoveTemp(B));

		Scene.Knowledge.InitializeCivilization(Scene.CivA, Width, Height);
		Scene.Knowledge.InitializeCivilization(Scene.CivB, Width, Height);
	}

	static FPersonHandle PlacePerson(FScene& Scene, FCivilizationHandle Civ,
		const TCHAR* Name, int32 TileIndex)
	{
		FPerson Person;
		Person.Name = Name;
		Person.State = EPersonState::OnMap;
		Person.TileIndex = TileIndex;

		const FPersonHandle Handle = Scene.Registry.AddPerson(Civ, MoveTemp(Person));
		Scene.Occupancy.OnPersonMoved(Handle, INDEX_NONE, TileIndex);
		return Handle;
	}

	static void Refresh(FScene& Scene, int32 Turn)
	{
		Scene.Knowledge.RefreshAll(Scene.Registry, Scene.Truth, Scene.Occupancy,
			Scene.GetGrid(), Scene.Params, Turn);
	}
}


// ---------------------------------------------------------------------------
// 1. 迷雾三态
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWFogOfWarTest,
	"XW.Vision.FogOfWar",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWFogOfWarTest::RunTest(const FString& Parameters)
{
	XWVisionTest::FScene Scene;
	XWVisionTest::BuildScene(Scene);

	const int32 Home = Scene.At(10, 10);
	const FPersonHandle Scout = XWVisionTest::PlacePerson(Scene, Scene.CivA, TEXT("斥候"), Home);

	const FCivilizationKnowledge* Knowledge = Scene.Knowledge.Find(Scene.CivA);
	if (!Knowledge)
	{
		AddError(TEXT("找不到甲国的认知"));
		return false;
	}

	// --- 刷新前：全图未探索 ---
	TestEqual(TEXT("开局应全图未探索"), Knowledge->GetExploredCount(), 0);
	TestEqual(TEXT("开局应无可见格"), Knowledge->GetVisibleCount(), 0);

	// --- 刷新后：视野半径 2 → 19 格可见 ---
	XWVisionTest::Refresh(Scene, 1);

	const int32 ExpectedVisible = 1 + 3 * 2 * (2 + 1);   // 1 + 3R(R+1)，R=2 → 19
	TestEqual(TEXT("视野半径 2 应可见 19 格"), Knowledge->GetVisibleCount(), ExpectedVisible);
	TestEqual(TEXT("已探索数应等于可见数"),
		Knowledge->GetExploredCount(), ExpectedVisible);

	TestTrue(TEXT("脚下应可见"), Knowledge->IsVisible(Home));
	TestFalse(TEXT("远处应仍未探索"), Knowledge->IsExplored(Scene.At(25, 10)));

	// --- 人走开后：原地降为"已探索"，不再是"可见" ---
	{
		const int32 FarAway = Scene.At(25, 15);
		FPerson* Person = Scene.Registry.FindPerson(Scout);
		Scene.Occupancy.OnPersonMoved(Scout, Person->TileIndex, FarAway);
		Person->TileIndex = FarAway;
	}
	XWVisionTest::Refresh(Scene, 2);

	TestFalse(TEXT("离开后原地不应再可见"), Knowledge->IsVisible(Home));
	TestTrue(TEXT("★ 但仍应保持已探索"), Knowledge->IsExplored(Home));
	TestTrue(TEXT("新位置应可见"), Knowledge->IsVisible(Scene.At(25, 15)));

	// 已探索的总数只增不减
	TestTrue(TEXT("已探索总数应增加"),
		Knowledge->GetExploredCount() > ExpectedVisible);

	// --- 站上丘陵应看得更远 ---
	{
		XWVisionTest::FScene HillScene;
		XWVisionTest::BuildScene(HillScene);

		const int32 HillTile = HillScene.At(10, 10);
		{
			FWorldMapBulkScope Bulk(HillScene.Truth);
			HillScene.Truth.SetElevation(HillTile, EElevationType::Hills);
		}

		XWVisionTest::PlacePerson(HillScene, HillScene.CivA, TEXT("哨兵"), HillTile);
		XWVisionTest::Refresh(HillScene, 1);

		const int32 HillVisible =
			HillScene.Knowledge.Find(HillScene.CivA)->GetVisibleCount();
		TestTrue(TEXT("站丘陵应比站平地看得多"), HillVisible > ExpectedVisible);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ★★ 认知与真相的分离
// ---------------------------------------------------------------------------
/**
 * 整个系统存在的理由。这条不成立，"AI 会误判"就是空话。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWKnowledgeDivergenceTest,
	"XW.Vision.KnowledgeDivergence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWKnowledgeDivergenceTest::RunTest(const FString& Parameters)
{
	XWVisionTest::FScene Scene;
	XWVisionTest::BuildScene(Scene);

	const int32 Watched = Scene.At(10, 10);
	const FPersonHandle Scout =
		XWVisionTest::PlacePerson(Scene, Scene.CivA, TEXT("斥候"), Watched);

	XWVisionTest::Refresh(Scene, 1);

	const FCivilizationKnowledge* Knowledge = Scene.Knowledge.Find(Scene.CivA);

	// 此刻认知与真相一致
	TestEqual(TEXT("看得见时认知应与真相一致"),
		(int32)Knowledge->GetBelievedMap().GetTile(Watched).Terrain,
		(int32)Scene.Truth.GetTile(Watched).Terrain);

	// --- 人走开，然后真相改变 ---
	{
		const int32 FarAway = Scene.At(25, 15);
		FPerson* Person = Scene.Registry.FindPerson(Scout);
		Scene.Occupancy.OnPersonMoved(Scout, Person->TileIndex, FarAway);
		Person->TileIndex = FarAway;
	}
	XWVisionTest::Refresh(Scene, 2);

	// 地图是活的：地形被改变了（神性腐化、灾害…）
	{
		FWorldMapBulkScope Bulk(Scene.Truth);
		Scene.Truth.SetTerrain(Watched, ETerrainType::Desert);
		Scene.Truth.SetFeature(Watched, EFeatureType::None);
		Scene.Truth.SetElevation(Watched, EElevationType::Hills);
		// ⭐ 道路也是「地图是活的」的一部分（M5.3：商人往返踩出来的）
		Scene.Truth.SetRoad(Watched, true);
	}

	XWVisionTest::Refresh(Scene, 3);

	// ★★ 核心断言
	TestEqual(TEXT("★★ 真相已变为沙漠"),
		(int32)Scene.Truth.GetTile(Watched).Terrain, (int32)ETerrainType::Desert);
	TestEqual(TEXT("★★ 但没看见的文明仍以为是草原"),
		(int32)Knowledge->GetBelievedMap().GetTile(Watched).Terrain,
		(int32)ETerrainType::Grassland);
	TestEqual(TEXT("★★ 起伏也应停留在旧值"),
		(int32)Knowledge->GetBelievedMap().GetTile(Watched).Elevation,
		(int32)EElevationType::Flat);
	TestFalse(TEXT("★★ 道路也应停留在旧值 —— 那时这格还没有路"),
		Knowledge->GetBelievedMap().GetTile(Watched).bHasRoad != 0);

	// --- 回去看一眼，认知应追上真相 ---
	{
		FPerson* Person = Scene.Registry.FindPerson(Scout);
		Scene.Occupancy.OnPersonMoved(Scout, Person->TileIndex, Watched);
		Person->TileIndex = Watched;
	}
	XWVisionTest::Refresh(Scene, 4);

	TestEqual(TEXT("重新看见后认知应同步到最新"),
		(int32)Knowledge->GetBelievedMap().GetTile(Watched).Terrain,
		(int32)ETerrainType::Desert);
	TestEqual(TEXT("起伏也应同步"),
		(int32)Knowledge->GetBelievedMap().GetTile(Watched).Elevation,
		(int32)EElevationType::Hills);
	TestTrue(TEXT("道路也应同步"),
		Knowledge->GetBelievedMap().GetTile(Watched).bHasRoad != 0);

	return true;
}


// ---------------------------------------------------------------------------
// 3. 各文明的认知互相独立
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWKnowledgeIsolationTest,
	"XW.Vision.KnowledgeIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWKnowledgeIsolationTest::RunTest(const FString& Parameters)
{
	XWVisionTest::FScene Scene;
	XWVisionTest::BuildScene(Scene);

	// 两个文明各在地图一端
	const int32 WestTile = Scene.At(3, 10);
	const int32 EastTile = Scene.At(20, 10);

	XWVisionTest::PlacePerson(Scene, Scene.CivA, TEXT("甲人"), WestTile);
	XWVisionTest::PlacePerson(Scene, Scene.CivB, TEXT("乙人"), EastTile);

	XWVisionTest::Refresh(Scene, 1);

	const FCivilizationKnowledge* A = Scene.Knowledge.Find(Scene.CivA);
	const FCivilizationKnowledge* B = Scene.Knowledge.Find(Scene.CivB);

	// 各看各的
	TestTrue(TEXT("甲国应看得见自己脚下"), A->IsVisible(WestTile));
	TestFalse(TEXT("甲国不该看得见乙国那边"), A->IsExplored(EastTile));

	TestTrue(TEXT("乙国应看得见自己脚下"), B->IsVisible(EastTile));
	TestFalse(TEXT("乙国不该看得见甲国那边"), B->IsExplored(WestTile));

	// 改变甲国看得见的那块地
	{
		FWorldMapBulkScope Bulk(Scene.Truth);
		Scene.Truth.SetTerrain(WestTile, ETerrainType::Desert);
	}
	XWVisionTest::Refresh(Scene, 2);

	TestEqual(TEXT("甲国应立刻知道"),
		(int32)A->GetBelievedMap().GetTile(WestTile).Terrain, (int32)ETerrainType::Desert);

	// 乙国从没去过那里，它的认知里那格甚至还是初始值
	TestFalse(TEXT("★ 乙国不该知道甲国那边发生了什么"), B->IsExplored(WestTile));

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐ 对他人位置的记忆会过时
// ---------------------------------------------------------------------------
/**
 * AI 误判的主要来源：敌人早就绕走了，但记忆里他还在老地方。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWStaleMemoryTest,
	"XW.Vision.StaleMemory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWStaleMemoryTest::RunTest(const FString& Parameters)
{
	XWVisionTest::FScene Scene;
	XWVisionTest::BuildScene(Scene);

	// 甲国的观察者，和一个近在咫尺的乙国的人
	const int32 WatcherTile = Scene.At(10, 10);
	const int32 EnemyTile = Scene.At(11, 10);

	const FPersonHandle Watcher =
		XWVisionTest::PlacePerson(Scene, Scene.CivA, TEXT("观察者"), WatcherTile);
	const FPersonHandle Enemy =
		XWVisionTest::PlacePerson(Scene, Scene.CivB, TEXT("敌兵"), EnemyTile);

	XWVisionTest::Refresh(Scene, 1);

	const FCivilizationKnowledge* Knowledge = Scene.Knowledge.Find(Scene.CivA);

	// --- 看见了，记下来 ---
	{
		const FLastKnownOccupant& Memory = Knowledge->GetLastKnownOccupant(EnemyTile);
		TestTrue(TEXT("应记得这格有人"), Memory.WasOccupied());
		TestEqual(TEXT("应记得是 1 个人"), Memory.PersonCount, 1);
		TestTrue(TEXT("应记得是乙国的"), Memory.Civilization == Scene.CivB);
		TestEqual(TEXT("应记得是第 1 回合看到的"), Memory.LastSeenTurn, 1);
	}

	// --- 观察者转身走远，敌人也换了位置 ---
	{
		const int32 WatcherAway = Scene.At(3, 3);
		FPerson* W = Scene.Registry.FindPerson(Watcher);
		Scene.Occupancy.OnPersonMoved(Watcher, W->TileIndex, WatcherAway);
		W->TileIndex = WatcherAway;
	}
	XWVisionTest::Refresh(Scene, 2);

	const int32 EnemyNewTile = Scene.At(20, 10);
	{
		FPerson* E = Scene.Registry.FindPerson(Enemy);
		Scene.Occupancy.OnPersonMoved(Enemy, E->TileIndex, EnemyNewTile);
		E->TileIndex = EnemyNewTile;
	}
	XWVisionTest::Refresh(Scene, 3);

	// ★ 记忆应当过时：以为敌人还在老地方
	{
		const FLastKnownOccupant& Memory = Knowledge->GetLastKnownOccupant(EnemyTile);
		TestTrue(TEXT("★ 记忆里敌人仍在老地方"), Memory.WasOccupied());
		TestEqual(TEXT("★ 记忆停留在第 1 回合"), Memory.LastSeenTurn, 1);

		// 而真相是那里已经空了
		TestEqual(TEXT("真相是老地方已经没人"),
			Scene.Occupancy.GetPeopleAt(EnemyTile).Num(), 0);

		// 新位置甲国压根不知道
		const FLastKnownOccupant& NewPlace = Knowledge->GetLastKnownOccupant(EnemyNewTile);
		TestFalse(TEXT("★ 对敌人的新位置毫无记忆"), NewPlace.bHasKnowledge);
	}

	// --- 回去看一眼，记忆应更新为"这里没人了" ---
	{
		FPerson* W = Scene.Registry.FindPerson(Watcher);
		Scene.Occupancy.OnPersonMoved(Watcher, W->TileIndex, WatcherTile);
		W->TileIndex = WatcherTile;
	}
	XWVisionTest::Refresh(Scene, 4);

	{
		const FLastKnownOccupant& Memory = Knowledge->GetLastKnownOccupant(EnemyTile);
		TestTrue(TEXT("仍应有关于这格的记忆"), Memory.bHasKnowledge);
		TestFalse(TEXT("但应更新为「已无人」"), Memory.WasOccupied());
		TestEqual(TEXT("记忆时间应更新"), Memory.LastSeenTurn, 4);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. 序列化
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWKnowledgeSerializationTest,
	"XW.Vision.Serialization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWKnowledgeSerializationTest::RunTest(const FString& Parameters)
{
	XWVisionTest::FScene Scene;
	XWVisionTest::BuildScene(Scene);

	XWVisionTest::PlacePerson(Scene, Scene.CivA, TEXT("甲人"), Scene.At(8, 8));
	XWVisionTest::PlacePerson(Scene, Scene.CivB, TEXT("乙人"), Scene.At(20, 12));
	XWVisionTest::Refresh(Scene, 1);

	// 制造一些过时的认知：改真相但不给甲国看
	{
		FWorldMapBulkScope Bulk(Scene.Truth);
		Scene.Truth.SetTerrain(Scene.At(20, 12), ETerrainType::Snow);
	}
	XWVisionTest::Refresh(Scene, 2);

	const FCivilizationKnowledge* Before = Scene.Knowledge.Find(Scene.CivA);
	const int32 ExploredBefore = Before->GetExploredCount();
	const int32 VisibleBefore = Before->GetVisibleCount();

	TArray<uint8> Bytes;
	{
		FMemoryWriter Writer(Bytes);
		Writer << Scene.Knowledge;
	}

	FKnowledgeSystem Restored;
	{
		FMemoryReader Reader(Bytes);
		Reader << Restored;
	}

	const FCivilizationKnowledge* After = Restored.Find(Scene.CivA);
	if (!After)
	{
		AddError(TEXT("反序列化后找不到甲国的认知"));
		return false;
	}

	TestEqual(TEXT("已探索数应一致"), After->GetExploredCount(), ExploredBefore);
	TestEqual(TEXT("可见数应一致"), After->GetVisibleCount(), VisibleBefore);

	// ★ 认知里的地图（含过时的部分）必须原样保留
	for (int32 Index = 0; Index < Scene.Truth.GetTileCount(); ++Index)
	{
		const FTile& A = Before->GetBelievedMap().GetTile(Index);
		const FTile& B = After->GetBelievedMap().GetTile(Index);
		if (A.Terrain != B.Terrain || A.Elevation != B.Elevation
			|| A.Feature != B.Feature || A.RiverEdges != B.RiverEdges)
		{
			AddError(FString::Printf(TEXT("第 %d 格的认知在往返后不一致"), Index));
			return false;
		}

		if (Before->GetVisibility(Index) != After->GetVisibility(Index))
		{
			AddError(FString::Printf(TEXT("第 %d 格的可见性在往返后不一致"), Index));
			return false;
		}

		const FLastKnownOccupant& MA = Before->GetLastKnownOccupant(Index);
		const FLastKnownOccupant& MB = After->GetLastKnownOccupant(Index);
		if (MA.bHasKnowledge != MB.bHasKnowledge
			|| MA.PersonCount != MB.PersonCount
			|| MA.LastSeenTurn != MB.LastSeenTurn
			|| MA.Civilization != MB.Civilization)
		{
			AddError(FString::Printf(TEXT("第 %d 格的记忆在往返后不一致"), Index));
			return false;
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
