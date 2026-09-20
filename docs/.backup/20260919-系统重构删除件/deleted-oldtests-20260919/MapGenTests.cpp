// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Algo/MaxElement.h"
#include "Hex/HexGrid.h"
#include "MapGen/MapGenDebugImage.h"
#include "MapGen/MapGenNoise.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/WorldMapBuilder.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 地图生成管线的单元测试（M0.3a：框架 + 板块 + 高度场）
 * ============================================================================
 *
 * 【测试能覆盖什么、不能覆盖什么】
 *   能覆盖：确定性、值域、环绕无缝、陆地比例、山脉确实长在碰撞边界上。
 *   不能覆盖：**地图好不好看**。那只能靠导出的调试图用眼睛看。
 *   两者缺一不可。
 * ============================================================================
 */

namespace XWMapGenTest
{
	/** 测试用的小尺寸参数，跑得快 */
	static FMapGenParams MakeTestParams(int32 Seed = 1234)
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.PlateCount = 8;
		return Params;
	}
}


// ---------------------------------------------------------------------------
// 1. 噪声：确定性 + X 方向无缝环绕
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenNoiseTest,
	"XW.MapGen.Noise",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenNoiseTest::RunTest(const FString& Parameters)
{
	// --- 确定性：同参数必得同值 ---
	for (int32 Trial = 0; Trial < 100; ++Trial)
	{
		const float X = Trial * 0.37f;
		const float Y = Trial * 0.11f;
		const float A = XWNoise::Perlin3D(X, Y, 0.5f, 777u);
		const float B = XWNoise::Perlin3D(X, Y, 0.5f, 777u);
		if (A != B)
		{
			AddError(TEXT("噪声不确定：同样的输入得到了不同的值"));
			return false;
		}
	}

	// --- 不同种子应产生不同的场（否则种子没起作用） ---
	int32 DifferentCount = 0;
	for (int32 Trial = 0; Trial < 100; ++Trial)
	{
		const float X = Trial * 0.37f;
		if (XWNoise::Perlin3D(X, 0.3f, 0.5f, 111u) != XWNoise::Perlin3D(X, 0.3f, 0.5f, 222u))
		{
			++DifferentCount;
		}
	}
	if (DifferentCount < 90)
	{
		AddError(FString::Printf(
			TEXT("换种子后只有 %d/100 个采样点变了 —— 种子没有真正生效"), DifferentCount));
		return false;
	}

	// --- 值域大致在 [-1,1] ---
	float MinValue = TNumericLimits<float>::Max();
	float MaxValue = TNumericLimits<float>::Lowest();
	for (int32 Trial = 0; Trial < 5000; ++Trial)
	{
		const float Value = XWNoise::Perlin3D(Trial * 0.13f, Trial * 0.29f, Trial * 0.07f, 42u);
		MinValue = FMath::Min(MinValue, Value);
		MaxValue = FMath::Max(MaxValue, Value);
	}
	TestTrue(TEXT("噪声值域不应超出 [-1.2, 1.2]"), MinValue >= -1.2f && MaxValue <= 1.2f);
	TestTrue(TEXT("噪声应有实际变化，不是常数"), (MaxValue - MinValue) > 0.5f);

	// --- ★ X 方向无缝环绕 ---
	// NormalizedX=0 与 NormalizedX=1 是同一个位置（绕了一圈），必须取到同一个值。
	// 若不满足，地图两侧接缝处会出现明显的地形断裂。
	for (int32 Trial = 0; Trial <= 20; ++Trial)
	{
		const float Y = Trial / 20.0f;
		const float AtZero = XWNoise::SampleCylindrical(0.0f, Y, 99u, 4.0f, 4, 0.5f, 2.0f);
		const float AtOne = XWNoise::SampleCylindrical(1.0f, Y, 99u, 4.0f, 4, 0.5f, 2.0f);

		if (!FMath::IsNearlyEqual(AtZero, AtOne, 1e-4f))
		{
			AddError(FString::Printf(
				TEXT("噪声在 X 方向未无缝环绕：Y=%.2f 处 X=0 得 %.6f，X=1 得 %.6f"),
				Y, AtZero, AtOne));
			return false;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 种子可复现 —— 硬约束
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenDeterminismTest,
	"XW.MapGen.Determinism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenDeterminismTest::RunTest(const FString& Parameters)
{
	const FMapGenParams Params = XWMapGenTest::MakeTestParams(20260829);
	const FMapGenerator Generator;

	FMapGenContext A, B;
	Generator.Generate(Params, A);
	Generator.Generate(Params, B);

	// --- 同种子必出逐字节一致的结果 ---
	if (A.PlateId != B.PlateId)
	{
		AddError(TEXT("同一种子两次生成的板块归属不一致"));
		return false;
	}
	if (A.Height.Data != B.Height.Data)
	{
		AddError(TEXT("同一种子两次生成的高度场不一致"));
		return false;
	}
	TestEqual(TEXT("同一种子的海平面应一致"), A.SeaLevel, B.SeaLevel);

	// --- 换种子必须产生不同的图 ---
	FMapGenContext C;
	Generator.Generate(XWMapGenTest::MakeTestParams(999), C);

	int32 DifferentCells = 0;
	for (int32 Index = 0; Index < A.Height.Num(); ++Index)
	{
		if (!FMath::IsNearlyEqual(A.Height[Index], C.Height[Index], 1e-6f))
		{
			++DifferentCells;
		}
	}
	const float DifferentRatio = static_cast<float>(DifferentCells) / A.Height.Num();
	if (DifferentRatio < 0.9f)
	{
		AddError(FString::Printf(
			TEXT("换种子后只有 %.1f%% 的格子变了 —— 种子对地图生成的影响不足"),
			DifferentRatio * 100.0f));
		return false;
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. Pass 1 板块构造
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenPlateTest,
	"XW.MapGen.Plates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenPlateTest::RunTest(const FString& Parameters)
{
	const FMapGenParams Params = XWMapGenTest::MakeTestParams();
	const FMapGenerator Generator;

	FMapGenContext Context;
	Generator.RunUpTo(Params, 1, Context);   // 只跑 Pass 1

	TestEqual(TEXT("板块数量应与参数一致"), Context.Plates.Num(), Params.PlateCount);

	// --- 每格都必须归属到某个有效板块 ---
	TArray<int32> CellsPerPlate;
	CellsPerPlate.Init(0, Params.PlateCount);
	for (int32 Index = 0; Index < Context.PlateId.Num(); ++Index)
	{
		const int16 PlateIndex = Context.PlateId[Index];
		if (!Context.Plates.IsValidIndex(PlateIndex))
		{
			AddError(FString::Printf(TEXT("第 %d 格的板块归属无效：%d"), Index, PlateIndex));
			return false;
		}
		++CellsPerPlate[PlateIndex];
	}

	// --- 每个板块都应该占到地，不能有"空板块" ---
	for (int32 PlateIndex = 0; PlateIndex < Params.PlateCount; ++PlateIndex)
	{
		if (CellsPerPlate[PlateIndex] == 0)
		{
			AddError(FString::Printf(TEXT("板块 %d 一格都没占到"), PlateIndex));
			return false;
		}
	}

	// --- 板块的运动向量应是单位向量 ---
	for (const FPlateInfo& Plate : Context.Plates)
	{
		if (!FMath::IsNearlyEqual(Plate.Motion.Size(), 1.0f, 1e-3f))
		{
			AddError(TEXT("板块的运动向量不是单位向量"));
			return false;
		}
	}

	// --- 大陆板块的数量应符合比例 ---
	int32 ContinentalCount = 0;
	for (const FPlateInfo& Plate : Context.Plates)
	{
		if (Plate.Type == EPlateType::Continental)
		{
			++ContinentalCount;
		}
	}
	const int32 Expected = FMath::RoundToInt(Params.PlateCount * Params.ContinentalPlateRatio);
	TestEqual(TEXT("大陆板块数量应符合设定比例"), ContinentalCount, Expected);

	// --- 边界贴近度应在 [0,1]，且既有靠近边界的格子也有远离的 ---
	float MinProximity, MaxProximity;
	Context.BoundaryProximity.GetRange(MinProximity, MaxProximity);
	TestTrue(TEXT("边界贴近度应在 [0,1]"), MinProximity >= 0.0f && MaxProximity <= 1.0f);
	TestTrue(TEXT("应存在贴近边界的格子"), MaxProximity > 0.8f);
	TestTrue(TEXT("应存在远离边界的格子"), MinProximity < 0.2f);

	// --- 聚合度应有正有负（既有碰撞边界也有张裂边界） ---
	float MinConvergence, MaxConvergence;
	Context.Convergence.GetRange(MinConvergence, MaxConvergence);
	TestTrue(TEXT("应存在碰撞边界（聚合度为正）"), MaxConvergence > 0.1f);
	TestTrue(TEXT("应存在张裂边界（聚合度为负）"), MinConvergence < -0.1f);

	return true;
}


// ---------------------------------------------------------------------------
// 4. Pass 2 高度场
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenHeightTest,
	"XW.MapGen.HeightField",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenHeightTest::RunTest(const FString& Parameters)
{
	const FMapGenerator Generator;

	// --- 值域与海平面 ---
	{
		const FMapGenParams Params = XWMapGenTest::MakeTestParams();
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		float MinHeight, MaxHeight;
		Context.Height.GetRange(MinHeight, MaxHeight);
		TestTrue(TEXT("高度应已归一化到 [0,1]"),
			MinHeight >= -1e-4f && MaxHeight <= 1.0f + 1e-4f);
		TestTrue(TEXT("海平面应落在高度值域内"),
			Context.SeaLevel > 0.0f && Context.SeaLevel < 1.0f);
	}

	// --- ★ 陆地比例必须稳定 ---
	// 海平面是按目标比例反推的，所以无论种子怎么换，陆地占比都应该贴近目标值。
	// 这条一旦失效，每张图的可玩性会天差地别。
	{
		for (float TargetRatio : { 0.20f, 0.30f, 0.45f })
		{
			for (int32 Seed : { 1, 500, 20260829 })
			{
				FMapGenParams Params = XWMapGenTest::MakeTestParams(Seed);
				Params.TargetLandRatio = TargetRatio;

				FMapGenContext Context;
				Generator.Generate(Params, Context);

				int32 LandCells = 0;
				for (int32 Index = 0; Index < Context.Height.Num(); ++Index)
				{
					if (Context.IsLand(Index))
					{
						++LandCells;
					}
				}

				const float ActualRatio = static_cast<float>(LandCells) / Context.Height.Num();
				if (FMath::Abs(ActualRatio - TargetRatio) > 0.02f)
				{
					AddError(FString::Printf(
						TEXT("种子 %d 目标陆地占比 %.2f，实际 %.3f —— 偏差过大"),
						Seed, TargetRatio, ActualRatio));
					return false;
				}
			}
		}
	}

	// --- ★ 山脉应长在碰撞边界上，而不是随机分布 ---
	// 这是"按真实成因模拟"是否真的生效的关键检验。
	// 做法：比较"强碰撞边界处的平均高度"与"全图陆地平均高度"。
	{
		FMapGenParams Params = XWMapGenTest::MakeTestParams(4321);
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		double CollisionHeightSum = 0.0;
		int32 CollisionCount = 0;
		double LandHeightSum = 0.0;
		int32 LandCount = 0;

		for (int32 Index = 0; Index < Context.Height.Num(); ++Index)
		{
			if (!Context.IsLand(Index))
			{
				continue;
			}

			LandHeightSum += Context.Height[Index];
			++LandCount;

			const bool bStrongCollision =
				Context.BoundaryProximity[Index] > 0.7f && Context.Convergence[Index] > 0.5f;
			if (bStrongCollision)
			{
				CollisionHeightSum += Context.Height[Index];
				++CollisionCount;
			}
		}

		if (CollisionCount < 10)
		{
			AddError(TEXT("陆地上找不到足够的强碰撞边界格子，无法检验山脉成因"));
			return false;
		}

		const double AverageCollisionHeight = CollisionHeightSum / CollisionCount;
		const double AverageLandHeight = LandHeightSum / LandCount;

		if (AverageCollisionHeight <= AverageLandHeight)
		{
			AddError(FString::Printf(
				TEXT("碰撞边界处的平均高度 %.4f 不高于陆地平均高度 %.4f")
				TEXT(" —— 构造抬升没有生效，山脉不会成链"),
				AverageCollisionHeight, AverageLandHeight));
			return false;
		}
	}

	// --- 高度场在 X 方向应无缝（左右两列不应有系统性断裂） ---
	{
		const FMapGenParams Params = XWMapGenTest::MakeTestParams(777);
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		const int32 W = Context.GetFieldWidth();
		const int32 H = Context.GetFieldHeight();

		// 比较"跨接缝的相邻列差异"与"图内部普通相邻列差异"，两者应量级相当
		double SeamDiff = 0.0;
		double InteriorDiff = 0.0;
		for (int32 Y = 0; Y < H; ++Y)
		{
			SeamDiff += FMath::Abs(Context.Height.At(W - 1, Y) - Context.Height.At(0, Y));
			InteriorDiff += FMath::Abs(Context.Height.At(W / 2, Y) - Context.Height.At(W / 2 + 1, Y));
		}
		SeamDiff /= H;
		InteriorDiff /= H;

		// 接缝处的差异不应显著大于内部（放宽到 3 倍，避免正常地形起伏造成误判）
		if (SeamDiff > FMath::Max(InteriorDiff * 3.0, 0.02))
		{
			AddError(FString::Printf(
				TEXT("地图接缝处存在断裂：跨接缝平均高差 %.5f，内部平均高差 %.5f"),
				SeamDiff, InteriorDiff));
			return false;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. 调试图导出
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenDebugImageTest,
	"XW.MapGen.DebugImage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenDebugImageTest::RunTest(const FString& Parameters)
{
	// 用一张手工构造的小图验证 BMP 的字节结构
	TArray<XWMapGenDebug::FDebugColor> Pixels;
	Pixels.Add(XWMapGenDebug::FDebugColor(255, 0, 0));
	Pixels.Add(XWMapGenDebug::FDebugColor(0, 255, 0));
	Pixels.Add(XWMapGenDebug::FDebugColor(0, 0, 255));
	Pixels.Add(XWMapGenDebug::FDebugColor(255, 255, 255));

	const FString TestPath = FPaths::Combine(
		XWMapGenDebug::GetDefaultDebugDirectory(), TEXT("__unittest.bmp"));

	TestTrue(TEXT("BMP 应能写出"), XWMapGenDebug::SaveBMP(TestPath, 2, 2, Pixels));

	TArray<uint8> Bytes;
	TestTrue(TEXT("写出的 BMP 应能读回"), FFileHelper::LoadFileToArray(Bytes, *TestPath));

	if (Bytes.Num() > 2)
	{
		TestEqual(TEXT("BMP 魔数第一字节应为 'B'"), (int32)Bytes[0], (int32)'B');
		TestEqual(TEXT("BMP 魔数第二字节应为 'M'"), (int32)Bytes[1], (int32)'M');
	}
	// 2×2 的 24 位 BMP：头 54 字节 + 每行 (2*3=6 → 补齐到 8) × 2 行 = 70 字节
	TestEqual(TEXT("2x2 BMP 的文件大小应为 70 字节"), Bytes.Num(), 70);

	IFileManager::Get().Delete(*TestPath);

	return true;
}

// ---------------------------------------------------------------------------
// 6. 水文：河流的不变量
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenHydrologyTest,
	"XW.MapGen.Hydrology",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenHydrologyTest::RunTest(const FString& Parameters)
{
	const FMapGenerator Generator;

	for (int32 Seed : { 11, 2222, 30303 })
	{
		FMapGenParams Params = XWMapGenTest::MakeTestParams(Seed);
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
		const int32 HexCount = Context.GetHexTileCount();

		if (Context.HexRiverEdges.Num() != HexCount)
		{
			AddError(TEXT("河流数据未生成"));
			return false;
		}

		int32 RiverEdgeCount = 0;

		for (int32 HexIndex = 0; HexIndex < HexCount; ++HexIndex)
		{
			const uint8 Edges = Context.HexRiverEdges[HexIndex];
			if (Edges == 0)
			{
				continue;
			}

			for (int32 DirIndex = 0; DirIndex < HexDirectionCount; ++DirIndex)
			{
				if ((Edges & (1u << DirIndex)) == 0)
				{
					continue;
				}
				++RiverEdgeCount;

				const EHexDirection Direction = static_cast<EHexDirection>(DirIndex);
				const int32 Neighbor = Grid.GetNeighbor(HexIndex, Direction);

				// --- 不变量 1：两侧同写 ---
				// 与 FWorldMap::SetRiverOnEdge 同一约定。破了的话读取时会看到"半条河"。
				if (Neighbor != INDEX_NONE)
				{
					const int32 OppositeDir = (DirIndex + 3) % HexDirectionCount;
					if ((Context.HexRiverEdges[Neighbor] & (1u << OppositeDir)) == 0)
					{
						AddError(FString::Printf(
							TEXT("种子 %d：格 %d 方向 %d 有河，但对侧格 %d 没有记录"),
							Seed, HexIndex, DirIndex, Neighbor));
						return false;
					}
				}

				// --- 不变量 2：至少一侧是陆地 ---
				// 两侧都是水的边是海，不是河。
				const bool bTouchesLand =
					Context.IsHexLand(HexIndex)
					|| (Neighbor != INDEX_NONE && Context.IsHexLand(Neighbor));
				if (!bTouchesLand)
				{
					AddError(FString::Printf(
						TEXT("种子 %d：格 %d 方向 %d 的河两侧都是水 —— 河流画进海里了"),
						Seed, HexIndex, DirIndex));
					return false;
				}
			}
		}

		// --- 不变量 3：应该真的生成了河 ---
		if (RiverEdgeCount == 0)
		{
			AddError(FString::Printf(TEXT("种子 %d：一条河都没生成"), Seed));
			return false;
		}

		// --- 不变量 4：临河陆地的比例应在合理区间 ---
		// 太少说明汇流或阈值有问题，太多说明河流泛滥成灾
		int32 LandCount = 0;
		int32 RiverAdjacentLand = 0;
		for (int32 HexIndex = 0; HexIndex < HexCount; ++HexIndex)
		{
			if (!Context.IsHexLand(HexIndex)) { continue; }
			++LandCount;
			if (Context.HexRiverEdges[HexIndex] != 0) { ++RiverAdjacentLand; }
		}

		const float Ratio = LandCount > 0
			? static_cast<float>(RiverAdjacentLand) / LandCount : 0.0f;
		if (Ratio < 0.05f || Ratio > 0.50f)
		{
			AddError(FString::Printf(
				TEXT("种子 %d：临河陆地占比 %.1f%%，超出合理区间 5%%~50%%"),
				Seed, Ratio * 100.0f));
			return false;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 7. 神迹 / 起始点 / 语义地标的硬约束
// ---------------------------------------------------------------------------
/**
 * 这几条是**事件系统能不能依赖生成器**的前提。
 * 神迹约束不满足，事件就会哑火；起始点不公平，开局就崩。
 * 所以这里跨多个种子批量验证，而不是抽查。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenWorldContentTest,
	"XW.MapGen.WorldContent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenWorldContentTest::RunTest(const FString& Parameters)
{
	const FMapGenerator Generator;

	// 用全尺寸中图，因为约束（间距、文明数）是按这个规模定的
	for (int32 Seed : { 5, 12345, 99999, 424242 })
	{
		FMapGenParams Params;
		Params.Seed = Seed;

		FMapGenContext Context;
		Generator.Generate(Params, Context);

		const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

		// --- 大陆标记 ---
		if (Context.ContinentSizes.Num() == 0)
		{
			AddError(FString::Printf(TEXT("种子 %d：一块大陆都没标出来"), Seed));
			return false;
		}
		int32 TotalLandFromContinents = 0;
		for (int32 Size : Context.ContinentSizes) { TotalLandFromContinents += Size; }

		int32 ActualLand = 0;
		for (int32 Index = 0; Index < Context.GetHexTileCount(); ++Index)
		{
			if (Context.IsHexLand(Index)) { ++ActualLand; }
		}
		if (TotalLandFromContinents != ActualLand)
		{
			AddError(FString::Printf(
				TEXT("种子 %d：大陆格数合计 %d 与实际陆地 %d 不符 —— 连通分量标记有漏"),
				Seed, TotalLandFromContinents, ActualLand));
			return false;
		}

		// --- 神迹：数量、间距、每大陆至少一个 ---
		if (Context.LandmarkTiles.Num() < Params.LandmarkCount)
		{
			AddError(FString::Printf(
				TEXT("种子 %d：只放下 %d 处神迹，目标 %d 处"),
				Seed, Context.LandmarkTiles.Num(), Params.LandmarkCount));
			return false;
		}

		for (int32 i = 0; i < Context.LandmarkTiles.Num(); ++i)
		{
			// 神迹必须在陆地上、不在山上
			const int32 TileIndex = Context.LandmarkTiles[i];
			if (!Context.IsHexLand(TileIndex)
				|| Context.HexElevation[TileIndex] == EElevationType::Mountains)
			{
				AddError(FString::Printf(
					TEXT("种子 %d：神迹落在了非法地块（水域或山脉）"), Seed));
				return false;
			}

			for (int32 j = i + 1; j < Context.LandmarkTiles.Num(); ++j)
			{
				const int32 Distance = Grid.GetDistance(TileIndex, Context.LandmarkTiles[j]);
				if (Distance < Params.LandmarkMinDistance)
				{
					AddError(FString::Printf(
						TEXT("种子 %d：两处神迹相距 %d，低于最小间距 %d"),
						Seed, Distance, Params.LandmarkMinDistance));
					return false;
				}
			}
		}

		// ★ 硬约束：每块够大的大陆至少一个神迹
		{
			TSet<int32> ContinentsWithLandmark;
			for (int32 TileIndex : Context.LandmarkTiles)
			{
				ContinentsWithLandmark.Add(Context.HexContinentId[TileIndex]);
			}
			for (int32 ContinentId = 0;
				ContinentId < Context.ContinentSizes.Num(); ++ContinentId)
			{
				if (Context.ContinentSizes[ContinentId] < Params.LandmarkContinentMinSize)
				{
					continue;
				}
				if (!ContinentsWithLandmark.Contains(ContinentId))
				{
					AddError(FString::Printf(
						TEXT("种子 %d：大陆 %d（%d 格）没有神迹 —— 硬约束未满足，事件系统会哑火"),
						Seed, ContinentId, Context.ContinentSizes[ContinentId]));
					return false;
				}
			}
		}

		// --- 起始点：数量、合法性、间距、公平性 ---
		if (Context.StartPositions.Num() != Params.CivilizationCount)
		{
			AddError(FString::Printf(
				TEXT("种子 %d：只分配到 %d 个起始点，需要 %d 个"),
				Seed, Context.StartPositions.Num(), Params.CivilizationCount));
			return false;
		}

		TSet<int32> UniqueStarts(Context.StartPositions);
		if (UniqueStarts.Num() != Context.StartPositions.Num())
		{
			AddError(FString::Printf(TEXT("种子 %d：有两个文明分到了同一格"), Seed));
			return false;
		}

		for (int32 StartTile : Context.StartPositions)
		{
			if (!Context.IsHexLand(StartTile)
				|| Context.HexElevation[StartTile] == EElevationType::Mountains
				|| Context.HexTerrain[StartTile] == ETerrainType::Snow
				|| Context.HexTerrain[StartTile] == ETerrainType::Lake)
			{
				AddError(FString::Printf(
					TEXT("种子 %d：起始点落在了不能建城的地块"), Seed));
				return false;
			}
		}

		// ★ 公平性：各起始点的评分不应相差太远
		{
			float MinScore = TNumericLimits<float>::Max();
			float MaxScore = 0.0f;
			double Sum = 0.0;
			for (int32 StartTile : Context.StartPositions)
			{
				const float Score = Context.HexStartScore[StartTile];
				MinScore = FMath::Min(MinScore, Score);
				MaxScore = FMath::Max(MaxScore, Score);
				Sum += Score;
			}
			const float Mean = static_cast<float>(Sum / Context.StartPositions.Num());
			const float Spread = (Mean > 0.0f) ? (MaxScore - MinScore) / Mean : 0.0f;

			// 阈值按实测水平（12%~20%）留出余量设定。
			// 早期只设下限不封上限时这里能到 62%，收紧后才有守护意义。
			if (Spread > 0.35f)
			{
				AddError(FString::Printf(
					TEXT("种子 %d：起始点评分极差达均值的 %.0f%%（最低 %.1f 最高 %.1f）—— 不够公平"),
					Seed, Spread * 100.0f, MinScore, MaxScore));
				return false;
			}
		}

		// --- 语义地标 ---
		if (Context.SemanticTags.Find(FName(TEXT("LargestContinent"))) == nullptr)
		{
			AddError(FString::Printf(TEXT("种子 %d：缺少「最大的大陆」标签"), Seed));
			return false;
		}
		if (Context.SemanticTags.Find(FName(TEXT("MostRemoteLandmark"))) == nullptr)
		{
			AddError(FString::Printf(TEXT("种子 %d：缺少「最偏远的神迹」标签"), Seed));
			return false;
		}
		// 每个文明都该有一条「所在的大陆」
		for (int32 CivIndex = 0; CivIndex < Params.CivilizationCount; ++CivIndex)
		{
			if (Context.SemanticTags.Find(FName(TEXT("CivContinent")), CivIndex) == nullptr)
			{
				AddError(FString::Printf(
					TEXT("种子 %d：文明 %d 缺少「所在的大陆」标签"), Seed, CivIndex));
				return false;
			}
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 8. 导出样张供肉眼检查
// ---------------------------------------------------------------------------
/**
 * 这个"测试"不断言任何东西，它的产出是**图片**。
 *
 * 因为地图好不好看是断言不出来的：板块划得自然吗、山脉成链吗、
 * 大陆的形状像不像真的 —— 只能看。跑完去 Saved/MapGenDebug/ 翻图。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenDumpSamplesTest,
	"XW.MapGen.DumpSamples",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenDumpSamplesTest::RunTest(const FString& Parameters)
{
	FMapGenerator Generator;
	Generator.SetDebugImageDirectory(XWMapGenDebug::GetDefaultDebugDirectory());

	// 全尺寸中图（84×54 hex，栅格 336×216），换几个种子看稳定性
	for (int32 Seed : { 1, 20260829, 777 })
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 84;
		Params.HexHeight = 54;
		Params.ResolutionMultiplier = 4;

		FMapGenContext Context;
		const double StartTime = FPlatformTime::Seconds();
		Generator.Generate(Params, Context);
		const double ElapsedMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;

		int32 LandCells = 0;
		for (int32 Index = 0; Index < Context.Height.Num(); ++Index)
		{
			if (Context.IsLand(Index)) { ++LandCells; }
		}

		AddInfo(FString::Printf(
			TEXT("种子 %d：%d×%d 栅格，耗时 %.1f ms，海平面 %.4f，陆地占比 %.1f%%"),
			Seed, Context.GetFieldWidth(), Context.GetFieldHeight(), ElapsedMs,
			Context.SeaLevel,
			100.0f * LandCells / Context.Height.Num()));

		// 陆地降水的分布 —— 判断归一化基准是否被极值绑架
		TArray<float> LandRain;
		LandRain.Reserve(LandCells);
		for (int32 Index = 0; Index < Context.Rainfall.Num(); ++Index)
		{
			if (Context.IsLand(Index)) { LandRain.Add(Context.Rainfall[Index]); }
		}
		if (LandRain.Num() > 0)
		{
			LandRain.Sort();
			auto Quantile = [&LandRain](float Q)
			{
				return LandRain[FMath::Clamp(
					FMath::FloorToInt(Q * LandRain.Num()), 0, LandRain.Num() - 1)];
			};
			// 归一化后应该看到：中位数落在中段，而不是紧贴 0
			AddInfo(FString::Printf(
				TEXT("        陆地降水分位：p10=%.3f p25=%.3f p50=%.3f p75=%.3f p90=%.3f p99=%.3f max=%.3f"),
				Quantile(0.10f), Quantile(0.25f), Quantile(0.50f),
				Quantile(0.75f), Quantile(0.90f), Quantile(0.99f), LandRain.Last()));
		}

		// Hex 分辨率下的实际构成 —— 这才是玩家真正会玩到的地图
		int32 HexLand = 0, HexHills = 0, HexMountains = 0;
		for (int32 Index = 0; Index < Context.GetHexTileCount(); ++Index)
		{
			if (!Context.IsHexLand(Index)) { continue; }
			++HexLand;
			if (Context.HexElevation[Index] == EElevationType::Hills) { ++HexHills; }
			else if (Context.HexElevation[Index] == EElevationType::Mountains) { ++HexMountains; }
		}
		const int32 HexTotal = FMath::Max(1, Context.GetHexTileCount());
		AddInfo(FString::Printf(
			TEXT("        Hex 地图：共 %d 格，陆地 %d (%.1f%%)，其中丘陵 %.1f%%、山脉 %.1f%%"),
			HexTotal, HexLand, 100.0f * HexLand / HexTotal,
			HexLand > 0 ? 100.0f * HexHills / HexLand : 0.0f,
			HexLand > 0 ? 100.0f * HexMountains / HexLand : 0.0f));

		// 生物群系构成 —— 看看有没有哪一类多得离谱或压根不出现
		if (Context.HexTerrain.Num() == Context.GetHexTileCount())
		{
			int32 TerrainCount[(int32)ETerrainType::Num] = {};
			int32 FeatureCount[(int32)EFeatureType::Num] = {};
			for (int32 Index = 0; Index < Context.GetHexTileCount(); ++Index)
			{
				++TerrainCount[(int32)Context.HexTerrain[Index]];
				++FeatureCount[(int32)Context.HexFeature[Index]];
			}
			AddInfo(FString::Printf(
				TEXT("        陆地地形：草原 %d  平原 %d  沙漠 %d  苔原 %d  雪原 %d   |  水域：海岸 %d  大洋 %d"),
				TerrainCount[(int32)ETerrainType::Grassland], TerrainCount[(int32)ETerrainType::Plains],
				TerrainCount[(int32)ETerrainType::Desert], TerrainCount[(int32)ETerrainType::Tundra],
				TerrainCount[(int32)ETerrainType::Snow],
				TerrainCount[(int32)ETerrainType::Coast], TerrainCount[(int32)ETerrainType::Ocean]));
			AddInfo(FString::Printf(
				TEXT("        地貌：森林 %d  雨林 %d  沼泽 %d  绿洲 %d  冰 %d  礁石 %d  泛滥平原 %d"),
				FeatureCount[(int32)EFeatureType::Forest], FeatureCount[(int32)EFeatureType::Rainforest],
				FeatureCount[(int32)EFeatureType::Marsh], FeatureCount[(int32)EFeatureType::Oasis],
				FeatureCount[(int32)EFeatureType::Ice], FeatureCount[(int32)EFeatureType::Reef],
				FeatureCount[(int32)EFeatureType::Floodplains]));
		}

		// 内容投放构成
		{
			int32 ResourceCount = 0;
			if (Context.HexResource.Num() == Context.GetHexTileCount())
			{
				for (int32 R : Context.HexResource)
				{
					if (R != INDEX_NONE) { ++ResourceCount; }
				}
			}

			// 起始点评分的离散程度 —— 检验「纯公平分配」是否真的公平
			float MinScore = TNumericLimits<float>::Max();
			float MaxScore = 0.0f;
			double ScoreSum = 0.0;
			for (int32 StartTile : Context.StartPositions)
			{
				const float Score = Context.HexStartScore[StartTile];
				MinScore = FMath::Min(MinScore, Score);
				MaxScore = FMath::Max(MaxScore, Score);
				ScoreSum += Score;
			}
			const float MeanScore = Context.StartPositions.Num() > 0
				? static_cast<float>(ScoreSum / Context.StartPositions.Num()) : 0.0f;

			AddInfo(FString::Printf(
				TEXT("        内容：大陆 %d 块（最大 %d 格），资源 %d 格，神迹 %d 处（重试 %d 次），起始点 %d 个"),
				Context.ContinentSizes.Num(),
				Context.ContinentSizes.Num() > 0
					? *Algo::MaxElement(Context.ContinentSizes) : 0,
				ResourceCount, Context.LandmarkTiles.Num(),
				Context.LandmarkPlacementRetries, Context.StartPositions.Num()));

			AddInfo(FString::Printf(
				TEXT("        起始点评分：最低 %.1f  平均 %.1f  最高 %.1f  极差/均值 %.1f%%   |  语义标签 %d 条"),
				MinScore, MeanScore, MaxScore,
				MeanScore > 0.0f ? 100.0f * (MaxScore - MinScore) / MeanScore : 0.0f,
				Context.SemanticTags.Num()));
		}

		// 水文构成
		if (Context.HexRiverEdges.Num() == Context.GetHexTileCount())
		{
			int32 RiverEdgeCount = 0;
			int32 LandNextToRiver = 0;
			int32 LakeTiles = 0;
			for (int32 Index = 0; Index < Context.GetHexTileCount(); ++Index)
			{
				const uint8 Edges = Context.HexRiverEdges[Index];
				RiverEdgeCount += FMath::CountBits(Edges);
				if (Context.HexTerrain[Index] == ETerrainType::Lake) { ++LakeTiles; }
				if (Edges != 0 && Context.IsHexLand(Index)) { ++LandNextToRiver; }
			}
			// 每条边被两侧各记一次，所以除以 2
			AddInfo(FString::Printf(
				TEXT("        水文：河段 %d 条，临河陆地 %d 格 (%.1f%% 的陆地)，湖泊 %d 格"),
				RiverEdgeCount / 2, LandNextToRiver,
				HexLand > 0 ? 100.0f * LandNextToRiver / HexLand : 0.0f,
				LakeTiles));
		}
	}

	AddInfo(FString::Printf(TEXT("调试图已导出到：%s"),
		*XWMapGenDebug::GetDefaultDebugDirectory()));

	return true;
}

// ---------------------------------------------------------------------------
// 9. ★ 挤压配置：小地图 + 多文明 + 大间距
// ---------------------------------------------------------------------------
/**
 * ⭐ 专门去踩起始点分配的**兜底分支**。
 *
 * ⚠️ WorldContent 那个测试只跑默认中图 + 默认 8 文明，
 *    而「放弃剩余名额」这类降级分支恰恰在**图小、陆地碎、文明多**时才触发。
 *    那种配置此前一次都没测过。
 *
 * 硬约束：**无论多挤，每个文明都必须拿到起始点，且互不重复**。
 * 允许的降级只有「起始点评分变低」，不允许「少给一个文明」。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenCrowdedStartsTest,
	"XW.MapGen.CrowdedStarts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenCrowdedStartsTest::RunTest(const FString& Parameters)
{
	const FMapGenerator Generator;

	for (int32 Seed : { 7, 31337 })
	{
		FMapGenParams Params;
		Params.Seed = Seed;

		// 小图：陆地格数被压到很少
		Params.HexWidth = 32;
		Params.HexHeight = 20;

		// ⭐ 文明多、间距还要求大 —— 默认窄带绝对装不下
		Params.CivilizationCount = 12;
		Params.StartMinDistance = 12;

		FMapGenContext Context;
		Generator.Generate(Params, Context);

		if (Context.StartPositions.Num() != Params.CivilizationCount)
		{
			AddError(FString::Printf(
				TEXT("种子 %d：挤压配置下起始点只有 %d 个，应为 %d 个"),
				Seed, Context.StartPositions.Num(), Params.CivilizationCount));
			continue;
		}

		TSet<int32> Unique(Context.StartPositions);
		if (Unique.Num() != Context.StartPositions.Num())
		{
			AddError(FString::Printf(
				TEXT("种子 %d：挤压配置下有两个文明分到了同一格"), Seed));
		}

		for (int32 TileIndex : Context.StartPositions)
		{
			if (!Context.IsHexLand(TileIndex))
			{
				AddError(FString::Printf(
					TEXT("种子 %d：起始点 %d 落在水里"), Seed, TileIndex));
			}
		}

		// ⭐ 走完 Build 再校验一次 —— Validate 是运行时那道闸
		FWorldGenResult Result;
		XWWorldMapBuilder::Build(Context, Result);
		const FWorldGenValidation Check = Result.Validate();
		if (!Check.bOk)
		{
			AddError(FString::Printf(TEXT("种子 %d：Validate 未通过 —— %s"),
				Seed, *Check.Reason));
		}
	}

	return true;
}


#endif // WITH_DEV_AUTOMATION_TESTS
