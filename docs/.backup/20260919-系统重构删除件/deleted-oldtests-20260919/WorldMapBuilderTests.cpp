// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/WorldMapBuilder.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * Context → FWorldMap 转写的测试
 * ============================================================================
 *
 * 这一步是"生成算法的数据布局"与"游戏运行时的数据布局"之间的交接面。
 * 交接漏字段是最容易发生、又最难发现的一类 bug ——
 * 游戏跑起来一切正常，只是某些格子的资源莫名其妙没了。
 * 所以这里逐格逐字段比对。
 * ============================================================================
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMapBuilderTest,
	"XW.World.MapBuilder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMapBuilderTest::RunTest(const FString& Parameters)
{
	const FMapGenerator Generator;

	FMapGenParams Params;
	Params.Seed = 20260829;

	FMapGenContext Context;
	Generator.Generate(Params, Context);

	FWorldGenResult Result;
	XWWorldMapBuilder::Build(Context, Result);

	TestTrue(TEXT("产物应有效"), Result.IsValid());
	TestEqual(TEXT("地块数应一致"), Result.Map.GetTileCount(), Context.GetHexTileCount());

	const int32 TileCount = Result.Map.GetTileCount();

	// -----------------------------------------------------------------
	// 逐格逐字段比对
	// -----------------------------------------------------------------
	for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
	{
		const FTile& Tile = Result.Map.GetTile(TileIndex);

		if (Tile.Terrain != Context.HexTerrain[TileIndex])
		{
			AddError(FString::Printf(TEXT("第 %d 格地形未正确转写"), TileIndex));
			return false;
		}
		if (Tile.Elevation != Context.HexElevation[TileIndex])
		{
			AddError(FString::Printf(TEXT("第 %d 格起伏未正确转写"), TileIndex));
			return false;
		}
		if (Tile.Feature != Context.HexFeature[TileIndex])
		{
			AddError(FString::Printf(TEXT("第 %d 格地貌未正确转写"), TileIndex));
			return false;
		}

		// --- 河流：两种表示必须完全一致 ---
		// Context 里是生成阶段直接写的位掩码，
		// FWorldMap 里是逐条边调 SetRiverOnEdge 写出来的。
		// 两者不一致说明 SetRiverOnEdge 的两侧同写逻辑与生成阶段的约定有出入。
		if (Tile.RiverEdges != Context.HexRiverEdges[TileIndex])
		{
			AddError(FString::Printf(
				TEXT("第 %d 格河流位掩码不一致：Context=0x%02X，WorldMap=0x%02X"),
				TileIndex, Context.HexRiverEdges[TileIndex], Tile.RiverEdges));
			return false;
		}

		// --- 资源 ---
		const int32 ExpectedResource = Context.HexResource[TileIndex];
		if (ExpectedResource == INDEX_NONE)
		{
			if (Tile.Resource.IsValid())
			{
				AddError(FString::Printf(TEXT("第 %d 格本不该有资源"), TileIndex));
				return false;
			}
		}
		else if (Tile.Resource.AsInt() != ExpectedResource)
		{
			AddError(FString::Printf(TEXT("第 %d 格资源未正确转写"), TileIndex));
			return false;
		}
	}

	// -----------------------------------------------------------------
	// 神迹：每处神迹的格上都该有引用，且 ID 能反查回原格
	// -----------------------------------------------------------------
	TestEqual(TEXT("神迹数量应一致"),
		Result.LandmarkTiles.Num(), Context.LandmarkTiles.Num());

	for (int32 LandmarkId = 0; LandmarkId < Result.LandmarkTiles.Num(); ++LandmarkId)
	{
		const int32 TileIndex = Result.LandmarkTiles[LandmarkId];
		const FTile& Tile = Result.Map.GetTile(TileIndex);

		if (!Tile.Landmark.IsValid() || Tile.Landmark.AsInt() != LandmarkId)
		{
			AddError(FString::Printf(
				TEXT("神迹 %d 所在的第 %d 格没有正确的神迹引用"), LandmarkId, TileIndex));
			return false;
		}
	}

	// 没有神迹的格不该带引用
	{
		TSet<int32> LandmarkTileSet(Result.LandmarkTiles);
		for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
		{
			if (!LandmarkTileSet.Contains(TileIndex)
				&& Result.Map.GetTile(TileIndex).Landmark.IsValid())
			{
				AddError(FString::Printf(TEXT("第 %d 格不该有神迹引用"), TileIndex));
				return false;
			}
		}
	}

	// -----------------------------------------------------------------
	// 非地块属性的数据应原样带出
	// -----------------------------------------------------------------
	TestEqual(TEXT("起始点应原样带出"),
		Result.StartPositions.Num(), Context.StartPositions.Num());
	TestEqual(TEXT("语义标签应原样带出"),
		Result.SemanticTags.Num(), Context.SemanticTags.Num());
	TestEqual(TEXT("大陆划分应原样带出"),
		Result.ContinentSizes.Num(), Context.ContinentSizes.Num());

	// -----------------------------------------------------------------
	// 整张生成的地图应能序列化往返
	// -----------------------------------------------------------------
	// M0.2 的序列化测试用的是随机填的数据，这里用真实生成的地图再验一次。
	{
		TArray<uint8> Bytes;
		{
			FMemoryWriter Writer(Bytes);
			Writer << Result.Map;
		}

		FWorldMap Restored;
		{
			FMemoryReader Reader(Bytes);
			Reader << Restored;
		}

		TestEqual(TEXT("反序列化后地块数应一致"),
			Restored.GetTileCount(), Result.Map.GetTileCount());

		for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
		{
			const FTile& A = Result.Map.GetTile(TileIndex);
			const FTile& B = Restored.GetTile(TileIndex);
			if (A.Terrain != B.Terrain || A.Elevation != B.Elevation
				|| A.Feature != B.Feature || A.RiverEdges != B.RiverEdges
				|| A.Resource != B.Resource || A.Landmark != B.Landmark)
			{
				AddError(FString::Printf(
					TEXT("真实地图序列化往返后第 %d 格不一致"), TileIndex));
				return false;
			}
		}
	}

	return true;
}


/**
 * 批量作用域在真实转写场景下的效果。
 *
 * 这条直接验证 M0.2 建的那套批量机制有没有达到设计目的 ——
 * 若失效，转写 4500 格会触发上万次广播，把所有下游缓存反复推倒重算。
 *
 * 顺带验证 Build 会保留调用者已挂的订阅（调试面板换参数重新生成就靠这个）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMapBuilderBulkTest,
	"XW.World.MapBuilderBulk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMapBuilderBulkTest::RunTest(const FString& Parameters)
{
	const FMapGenerator Generator;

	FMapGenParams Params;
	Params.Seed = 4242;
	Params.HexWidth = 40;
	Params.HexHeight = 26;
	Params.ResolutionMultiplier = 3;

	FMapGenContext Context;
	Generator.Generate(Params, Context);

	// 先挂监听，再 Build —— 订阅必须活过 Build
	FWorldGenResult Result;
	TMap<int32, int32> NotificationsPerTile;
	Result.Map.OnTileChanged().AddLambda(
		[&NotificationsPerTile](int32 TileIndex, ETileChangeFlags)
		{
			++NotificationsPerTile.FindOrAdd(TileIndex);
		});

	XWWorldMapBuilder::Build(Context, Result);

	if (NotificationsPerTile.Num() == 0)
	{
		AddError(TEXT("Build 期间一次广播都没有 —— 调用者预挂的订阅被丢弃了"));
		return false;
	}

	// ★ 每格最多一次。批量作用域失效的话，光地形/起伏/地貌就是每格三次。
	for (const auto& Pair : NotificationsPerTile)
	{
		if (Pair.Value > 1)
		{
			AddError(FString::Printf(
				TEXT("第 %d 格收到了 %d 次变更通知，批量作用域没有生效"),
				Pair.Key, Pair.Value));
			return false;
		}
	}

	// --- 转写应当幂等 ---
	FWorldGenResult Again;
	XWWorldMapBuilder::Build(Context, Again);

	for (int32 TileIndex = 0; TileIndex < Result.Map.GetTileCount(); ++TileIndex)
	{
		const FTile& A = Result.Map.GetTile(TileIndex);
		const FTile& B = Again.Map.GetTile(TileIndex);
		if (A.Terrain != B.Terrain || A.RiverEdges != B.RiverEdges
			|| A.Resource != B.Resource || A.Landmark != B.Landmark)
		{
			AddError(FString::Printf(TEXT("转写不幂等：第 %d 格两次结果不同"), TileIndex));
			return false;
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ⭐ MF.4（2026-09-16 用户定）：真开局不校验起始点，改为「地图成形 + 亚当有地方降生」。
 *
 *   1. 文明数远超地图容量 → 直开局的 Validate() 不通过，真开局的 ValidateForNewGame() 通过
 *   2. 整张图改成大洋 → ValidateForNewGame() 不通过（亚当无处降生）
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldGenValidateForNewGameTest,
	"XW.World.ValidateForNewGame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldGenValidateForNewGameTest::RunTest(const FString& Parameters)
{
	FMapGenParams Params;
	Params.Seed = 4242;
	Params.HexWidth = 20;
	Params.HexHeight = 14;
	Params.ResolutionMultiplier = 3;
	Params.CivilizationCount = 60;   // 20×14 的小图不可能放下 60 个起始点

	const FMapGenerator Generator;
	FMapGenContext Context;
	Generator.Generate(Params, Context);

	FWorldGenResult Result;
	XWWorldMapBuilder::Build(Context, Result);

	TestTrue(TEXT("前提：起始点确实不够 60 个"), Result.StartPositions.Num() < 60);
	TestFalse(TEXT("直开局 Validate()：起始点不够 → 不通过"), Result.Validate().bOk);

	const FWorldGenValidation NewGame = Result.ValidateForNewGame();
	TestTrue(*FString::Printf(TEXT("真开局 ValidateForNewGame()：不查起始点 → 通过（原因：%s）"), *NewGame.Reason), NewGame.bOk);

	// 整张图淹成大洋：没有一块能站人的地
	for (int32 TileIndex = 0; TileIndex < Result.Map.GetTileCount(); ++TileIndex)
	{
		Result.Map.SetTerrain(TileIndex, ETerrainType::Ocean);
	}
	const FWorldGenValidation Flooded = Result.ValidateForNewGame();
	TestFalse(TEXT("全是大洋 → ValidateForNewGame() 不通过（亚当无处降生）"), Flooded.bOk);
	TestTrue(TEXT("失败原因提到亚当"), Flooded.Reason.Contains(TEXT("亚当")));

	return true;
}

#endif
