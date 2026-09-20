// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "World/WorldMap.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 地块数据与变更广播的单元测试
 * ============================================================================
 *
 * 变更广播是设计文档架构原则 1「地图是活的」的实现基座 ——
 * 所有依赖地块的缓存（区域相邻加成、AI 选址评估、寻路）都要挂在它上面。
 * 它一旦有漏，表现是"某些缓存偶尔不更新"，属于最难查的一类 bug。
 * ============================================================================
 */

namespace XWMapTest
{
	/** 记录收到的变更通知，供断言检查 */
	struct FChangeRecorder
	{
		TArray<TPair<int32, ETileChangeFlags>> Events;

		void Bind(FWorldMap& Map)
		{
			Map.OnTileChanged().AddRaw(this, &FChangeRecorder::OnChanged);
		}

		void OnChanged(int32 TileIndex, ETileChangeFlags Changes)
		{
			Events.Emplace(TileIndex, Changes);
		}

		void Reset() { Events.Reset(); }

		int32 CountFor(int32 TileIndex) const
		{
			int32 Count = 0;
			for (const auto& Event : Events)
			{
				if (Event.Key == TileIndex)
				{
					++Count;
				}
			}
			return Count;
		}

		/** 该格收到的所有变更标志的并集 */
		ETileChangeFlags MergedFlagsFor(int32 TileIndex) const
		{
			ETileChangeFlags Merged = ETileChangeFlags::None;
			for (const auto& Event : Events)
			{
				if (Event.Key == TileIndex)
				{
					Merged |= Event.Value;
				}
			}
			return Merged;
		}
	};
}


// ---------------------------------------------------------------------------
// 1. 初始化与基本读写
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMapBasicTest,
	"XW.World.MapBasic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMapBasicTest::RunTest(const FString& Parameters)
{
	FWorldMap Map;
	Map.Initialize(24, 16);

	TestTrue(TEXT("地图应为有效状态"), Map.IsValid());
	TestEqual(TEXT("地块数应为 24*16"), Map.GetTileCount(), 24 * 16);
	TestEqual(TEXT("网格宽度"), Map.GetGrid().GetWidth(), 24);

	// 默认值：大洋 / 平地 / 无地貌 / 无河
	const FTile& First = Map.GetTile(0);
	TestTrue(TEXT("默认地形应为水域"), First.IsWater());
	TestEqual(TEXT("默认起伏应为平地"), First.Elevation, EElevationType::Flat);
	TestEqual(TEXT("默认地貌应为无"), First.Feature, EFeatureType::None);
	TestFalse(TEXT("默认不应临河"), First.IsAdjacentToRiver());
	TestFalse(TEXT("默认资源应无效"), First.Resource.IsValid());

	// 写入后能读回
	const int32 Target = Map.GetGrid().ToIndex(FHexOffset(5, 5));
	Map.SetTerrain(Target, ETerrainType::Grassland);
	Map.SetElevation(Target, EElevationType::Hills);
	Map.SetFeature(Target, EFeatureType::Forest);
	Map.SetAppeal(Target, 3);

	TestEqual(TEXT("地形写入后应能读回"), Map.GetTile(Target).Terrain, ETerrainType::Grassland);
	TestEqual(TEXT("起伏写入后应能读回"), Map.GetTile(Target).Elevation, EElevationType::Hills);
	TestEqual(TEXT("地貌写入后应能读回"), Map.GetTile(Target).Feature, EFeatureType::Forest);
	TestEqual(TEXT("魅力度写入后应能读回"), (int32)Map.GetTile(Target).Appeal, 3);
	TestFalse(TEXT("草原不应是水域"), Map.GetTile(Target).IsWater());

	// FTile 的体积守卫（缓存友好性的底线）
	TestTrue(TEXT("FTile 不应超过 20 字节"), sizeof(FTile) <= 20);

	return true;
}


// ---------------------------------------------------------------------------
// 2. 变更广播：该响的响，不该响的不响
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMapChangeNotifyTest,
	"XW.World.ChangeNotify",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMapChangeNotifyTest::RunTest(const FString& Parameters)
{
	FWorldMap Map;
	Map.Initialize(16, 12);

	XWMapTest::FChangeRecorder Recorder;
	Recorder.Bind(Map);

	const int32 Target = Map.GetGrid().ToIndex(FHexOffset(4, 4));

	// --- 值真的变了 → 必须广播，且标志正确 ---
	Map.SetTerrain(Target, ETerrainType::Desert);
	TestEqual(TEXT("改地形应广播 1 次"), Recorder.Events.Num(), 1);
	TestEqual(TEXT("广播的格子索引应正确"), Recorder.Events[0].Key, Target);
	TestEqual(TEXT("广播的标志应为 Terrain"),
		Recorder.Events[0].Value, ETileChangeFlags::Terrain);

	// --- 写入相同的值 → 不应广播 ---
	// 这条很重要：地图生成里大量 Pass 会把格子写成它本来就是的值，
	// 若每次都广播，缓存会被无谓地反复失效。
	Recorder.Reset();
	Map.SetTerrain(Target, ETerrainType::Desert);
	TestEqual(TEXT("写入相同值不应广播"), Recorder.Events.Num(), 0);

	// --- 各类变更的标志位对应关系 ---
	Recorder.Reset();
	Map.SetFeature(Target, EFeatureType::Oasis);
	Map.SetElevation(Target, EElevationType::Hills);
	Map.SetResource(Target, FResourceId(7));
	Map.SetImprovement(Target, FImprovementId(2));
	Map.SetLandmark(Target, FLandmarkId(1));
	Map.SetAppeal(Target, -2);

	TestEqual(TEXT("6 次不同的变更应广播 6 次"), Recorder.Events.Num(), 6);

	const ETileChangeFlags Merged = Recorder.MergedFlagsFor(Target);
	TestTrue(TEXT("应含 Feature"),     EnumHasAnyFlags(Merged, ETileChangeFlags::Feature));
	TestTrue(TEXT("应含 Elevation"),   EnumHasAnyFlags(Merged, ETileChangeFlags::Elevation));
	TestTrue(TEXT("应含 Resource"),    EnumHasAnyFlags(Merged, ETileChangeFlags::Resource));
	TestTrue(TEXT("应含 Improvement"), EnumHasAnyFlags(Merged, ETileChangeFlags::Improvement));
	TestTrue(TEXT("应含 Landmark"),    EnumHasAnyFlags(Merged, ETileChangeFlags::Landmark));
	TestTrue(TEXT("应含 Appeal"),      EnumHasAnyFlags(Merged, ETileChangeFlags::Appeal));

	// --- 组合标志：相邻加成的订阅者该被哪些变更吵醒 ---
	TestTrue(TEXT("Terrain 属于 AffectsAdjacency"),
		EnumHasAnyFlags(ETileChangeFlags::Terrain, ETileChangeFlags::AffectsAdjacency));
	TestTrue(TEXT("Landmark 属于 AffectsAdjacency"),
		EnumHasAnyFlags(ETileChangeFlags::Landmark, ETileChangeFlags::AffectsAdjacency));
	// ⚠️⚠️ 规则翻了，断言跟着翻（2026-09-11）：⭐ 改良**参与**相邻加成了 ——
	//    工业区吃「每 2 座矿山/采石场 +1 生产力」。
	//    ⭐⭐ 少了这一位，新建一座矿山不会把相邻缓存标脏，
	//       ⚠️ 加成要等别的原因碰巧刷新缓存才补上 —— 一个只会迟到、不会报错的 bug。
	TestTrue(TEXT("★★ Improvement 属于 AffectsAdjacency —— 矿山/采石场给工业区加成"),
		EnumHasAnyFlags(ETileChangeFlags::Improvement, ETileChangeFlags::AffectsAdjacency));

	return true;
}


// ---------------------------------------------------------------------------
// 3. 批量作用域：期间不广播，退出时合并广播
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMapBulkScopeTest,
	"XW.World.BulkScope",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMapBulkScopeTest::RunTest(const FString& Parameters)
{
	FWorldMap Map;
	Map.Initialize(16, 12);

	XWMapTest::FChangeRecorder Recorder;
	Recorder.Bind(Map);

	const int32 Target = Map.GetGrid().ToIndex(FHexOffset(4, 4));

	// --- 同一格的多次变更应合并成一次广播 ---
	{
		FWorldMapBulkScope Scope(Map);

		Map.SetTerrain(Target, ETerrainType::Tundra);
		Map.SetFeature(Target, EFeatureType::Forest);
		Map.SetElevation(Target, EElevationType::Hills);

		TestEqual(TEXT("批量作用域内不应广播"), Recorder.Events.Num(), 0);
	}

	TestEqual(TEXT("退出作用域后同一格应只广播 1 次"), Recorder.CountFor(Target), 1);

	const ETileChangeFlags Merged = Recorder.Events[0].Value;
	TestTrue(TEXT("合并后的标志应含 Terrain"),
		EnumHasAnyFlags(Merged, ETileChangeFlags::Terrain));
	TestTrue(TEXT("合并后的标志应含 Feature"),
		EnumHasAnyFlags(Merged, ETileChangeFlags::Feature));
	TestTrue(TEXT("合并后的标志应含 Elevation"),
		EnumHasAnyFlags(Merged, ETileChangeFlags::Elevation));

	// --- 批量写全图：每格恰好一次广播 ---
	Recorder.Reset();
	{
		FWorldMapBulkScope Scope(Map);
		for (int32 Index = 0; Index < Map.GetTileCount(); ++Index)
		{
			Map.SetTerrain(Index, ETerrainType::Plains);
			Map.SetAppeal(Index, 1);
		}
	}
	TestEqual(TEXT("批量写全图应每格恰好广播一次"),
		Recorder.Events.Num(), Map.GetTileCount());

	// --- 嵌套作用域：只有最外层退出才广播 ---
	Recorder.Reset();
	{
		FWorldMapBulkScope Outer(Map);
		Map.SetTerrain(Target, ETerrainType::Snow);
		{
			FWorldMapBulkScope Inner(Map);
			Map.SetFeature(Target, EFeatureType::Ice);
		}
		TestEqual(TEXT("内层作用域退出时不应广播"), Recorder.Events.Num(), 0);
	}
	TestEqual(TEXT("最外层退出后应广播 1 次"), Recorder.Events.Num(), 1);

	// --- 作用域退出后，广播应恢复为立即模式 ---
	Recorder.Reset();
	Map.SetTerrain(Target, ETerrainType::Desert);
	TestEqual(TEXT("作用域外应立即广播"), Recorder.Events.Num(), 1);

	return true;
}


// ---------------------------------------------------------------------------
// 4. 河流：边属性的两侧一致性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMapRiverTest,
	"XW.World.River",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMapRiverTest::RunTest(const FString& Parameters)
{
	FWorldMap Map;
	Map.Initialize(16, 12);
	const FHexGrid& Grid = Map.GetGrid();

	const int32 Target = Grid.ToIndex(FHexOffset(8, 6));

	// 对每个方向，设河后两侧都应看到它
	for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
	{
		const EHexDirection Dir = static_cast<EHexDirection>(DirIndex);
		const EHexDirection Opposite =
			static_cast<EHexDirection>((DirIndex + 3) % HexDirectionCount);

		const int32 Neighbor = Grid.GetNeighbor(Target, Dir);
		if (Neighbor == INDEX_NONE)
		{
			continue;
		}

		Map.SetRiverOnEdge(Target, Dir, true);

		if (!Map.HasRiverOnEdge(Target, Dir))
		{
			AddError(FString::Printf(TEXT("方向 %d：本侧没有记录河流"), DirIndex));
			return false;
		}
		if (!Map.HasRiverOnEdge(Neighbor, Opposite))
		{
			AddError(FString::Printf(
				TEXT("方向 %d：对侧格子没有记录同一条河 —— 边属性两侧不一致"), DirIndex));
			return false;
		}

		// 清除后两侧也都应消失
		Map.SetRiverOnEdge(Target, Dir, false);
		if (Map.HasRiverOnEdge(Target, Dir) || Map.HasRiverOnEdge(Neighbor, Opposite))
		{
			AddError(FString::Printf(TEXT("方向 %d：清除河流后仍有残留"), DirIndex));
			return false;
		}
	}

	// 设河应广播 River 标志，且两侧格子都收到
	XWMapTest::FChangeRecorder Recorder;
	Recorder.Bind(Map);

	const int32 EastNeighbor = Grid.GetNeighbor(Target, EHexDirection::East);
	Map.SetRiverOnEdge(Target, EHexDirection::East, true);

	TestEqual(TEXT("设河应广播 2 次（两侧各一次）"), Recorder.Events.Num(), 2);
	TestTrue(TEXT("本侧应收到 River 标志"),
		EnumHasAnyFlags(Recorder.MergedFlagsFor(Target), ETileChangeFlags::River));
	TestTrue(TEXT("对侧应收到 River 标志"),
		EnumHasAnyFlags(Recorder.MergedFlagsFor(EastNeighbor), ETileChangeFlags::River));

	// 重复设置相同状态不应再广播
	Recorder.Reset();
	Map.SetRiverOnEdge(Target, EHexDirection::East, true);
	TestEqual(TEXT("重复设置相同的河流状态不应广播"), Recorder.Events.Num(), 0);

	// 临河判定
	TestTrue(TEXT("设河后应判定为临河"), Map.GetTile(Target).IsAdjacentToRiver());

	// 环绕处：最左列的西边设河，应正确写到最右列
	const int32 Leftmost = Grid.ToIndex(FHexOffset(0, 5));
	const int32 Rightmost = Grid.ToIndex(FHexOffset(Grid.GetWidth() - 1, 5));
	Map.SetRiverOnEdge(Leftmost, EHexDirection::West, true);
	TestTrue(TEXT("环绕边界的对侧（最右列）应记录到这条河"),
		Map.HasRiverOnEdge(Rightmost, EHexDirection::East));

	return true;
}


// ---------------------------------------------------------------------------
// 5. 序列化往返
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMapSerializationTest,
	"XW.World.Serialization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMapSerializationTest::RunTest(const FString& Parameters)
{
	FWorldMap Original;
	Original.Initialize(20, 14);

	// 用固定种子填一张有内容的图，保证可复现
	FRandomStream Rand(20260829);
	{
		FWorldMapBulkScope Scope(Original);
		for (int32 Index = 0; Index < Original.GetTileCount(); ++Index)
		{
			Original.SetTerrain(Index,
				static_cast<ETerrainType>(Rand.RandRange(0, (int32)ETerrainType::Num - 1)));
			Original.SetElevation(Index,
				static_cast<EElevationType>(Rand.RandRange(0, (int32)EElevationType::Num - 1)));
			Original.SetFeature(Index,
				static_cast<EFeatureType>(Rand.RandRange(0, (int32)EFeatureType::Num - 1)));
			Original.SetAppeal(Index, (int8)Rand.RandRange(-5, 5));
			Original.SetResource(Index, FResourceId((int16)Rand.RandRange(-1, 20)));

			if (Rand.FRand() < 0.2f)
			{
				Original.SetRiverOnEdge(Index,
					static_cast<EHexDirection>(Rand.RandRange(0, HexDirectionCount - 1)), true);
			}
		}
	}

	// 写出
	TArray<uint8> Bytes;
	{
		FMemoryWriter Writer(Bytes);
		Writer << Original;
	}
	TestTrue(TEXT("序列化应产生数据"), Bytes.Num() > 0);

	// 读回
	FWorldMap Restored;
	{
		FMemoryReader Reader(Bytes);
		Reader << Restored;
	}

	TestEqual(TEXT("宽度应一致"),
		Restored.GetGrid().GetWidth(), Original.GetGrid().GetWidth());
	TestEqual(TEXT("高度应一致"),
		Restored.GetGrid().GetHeight(), Original.GetGrid().GetHeight());
	TestEqual(TEXT("地块数应一致"), Restored.GetTileCount(), Original.GetTileCount());

	for (int32 Index = 0; Index < Original.GetTileCount(); ++Index)
	{
		const FTile& A = Original.GetTile(Index);
		const FTile& B = Restored.GetTile(Index);

		const bool bSame =
			A.Terrain == B.Terrain &&
			A.Elevation == B.Elevation &&
			A.Feature == B.Feature &&
			A.RiverEdges == B.RiverEdges &&
			A.Appeal == B.Appeal &&
			A.Resource == B.Resource &&
			A.Improvement == B.Improvement &&
			A.Landmark == B.Landmark;

		if (!bSame)
		{
			AddError(FString::Printf(TEXT("第 %d 格序列化往返后数据不一致"), Index));
			return false;
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
