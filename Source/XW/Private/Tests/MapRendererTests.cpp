// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "GameFramework/SpringArmComponent.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/WorldMapBuilder.h"
#include "ProceduralMeshComponent.h"
#include "Render/XWMapCameraPawn.h"
#include "Render/XWMapRenderer.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 地图渲染器的测试
 * ============================================================================
 *
 * 测得了什么：不崩、几何数量对、格心位置的排布规律对。
 * 测不了什么：**好不好看**。那只能打开编辑器用眼睛看。
 * ============================================================================
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapRendererTest,
	"XW.Render.MapRenderer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapRendererTest::RunTest(const FString& Parameters)
{
	// 用小地图，跑得快
	FMapGenParams Params;
	Params.Seed = 777;
	Params.HexWidth = 24;
	Params.HexHeight = 16;
	Params.ResolutionMultiplier = 3;

	const FMapGenerator Generator;
	FMapGenContext Context;
	Generator.Generate(Params, Context);

	FWorldGenResult Result;
	XWWorldMapBuilder::Build(Context, Result);
	TestTrue(TEXT("generation result is valid"), Result.IsValid());

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld*/ false);
	if (!World)
	{
		AddError(TEXT("cannot create the test World"));
		return false;
	}

	AXWMapRenderer* Renderer = World->SpawnActor<AXWMapRenderer>();
	if (!Renderer)
	{
		World->DestroyWorld(false);
		AddError(TEXT("cannot spawn AXWMapRenderer"));
		return false;
	}

	// -----------------------------------------------------------------
	// 格心位置的排布规律
	// -----------------------------------------------------------------
	{
		const int32 MapWidth = Params.HexWidth;
		const int32 MapHeight = Params.HexHeight;
		const float ColumnSpacing = FMath::Sqrt(3.0f) * Renderer->HexRadius;
		const float RowSpacing = 1.5f * Renderer->HexRadius;

		// 同一行相邻两格：横向差恰为一个列距
		const FVector A = Renderer->GetTileWorldLocation(0, MapWidth, MapHeight);
		const FVector B = Renderer->GetTileWorldLocation(1, MapWidth, MapHeight);
		TestTrue(TEXT("horizontal spacing of neighbors in a row is one column step"),
			FMath::IsNearlyEqual(B.X - A.X, ColumnSpacing, 0.01f));
		TestTrue(TEXT("neighbors in a row have no vertical offset"),
			FMath::IsNearlyEqual(B.Y, A.Y, 0.01f));

		// 相邻两行：纵向差恰为一个行距，且奇数行右移半列（odd-r）
		const FVector Row1 = Renderer->GetTileWorldLocation(MapWidth, MapWidth, MapHeight);
		TestTrue(TEXT("vertical spacing of adjacent rows is one row step"),
			FMath::IsNearlyEqual(Row1.Y - A.Y, RowSpacing, 0.01f));
		TestTrue(TEXT("odd rows shift right by half a column (odd-r)"),
			FMath::IsNearlyEqual(Row1.X - A.X, ColumnSpacing * 0.5f, 0.01f));

		// 地图总宽应等于列数 × 列距（环绕复制要靠它对齐，错了会露缝）
		TestTrue(TEXT("map world width is columns x column step"),
			FMath::IsNearlyEqual(Renderer->GetMapWorldWidth(MapWidth),
				MapWidth * ColumnSpacing, 0.01f));
	}

	// -----------------------------------------------------------------
	// 网格构建
	// -----------------------------------------------------------------
	Renderer->bDrawWrapCopies = false;
	Renderer->BuildFromWorld(Result);

	UProceduralMeshComponent* Mesh =
		Renderer->FindComponentByClass<UProceduralMeshComponent>();
	if (!Mesh)
	{
		World->DestroyWorld(false);
		AddError(TEXT("renderer has no procedural mesh component"));
		return false;
	}

	TestEqual(TEXT("exactly one mesh section"), Mesh->GetNumSections(), 1);

	const FProcMeshSection* Section = Mesh->GetProcMeshSection(0);
	if (!Section)
	{
		World->DestroyWorld(false);
		AddError(TEXT("cannot get the mesh section"));
		return false;
	}

	const int32 TileCount = Params.HexWidth * Params.HexHeight;

	// 每格：顶面 7 顶点（中心+6角）+ 底环 6 顶点 = 13
	TestEqual(TEXT("13 vertices per tile"),
		Section->ProcVertexBuffer.Num(), TileCount * 13);

	// 每格：顶面 6 三角 + 侧裙 12 三角 = 18
	TestEqual(TEXT("18 triangles per tile"),
		Section->ProcIndexBuffer.Num(), TileCount * 18 * 3);

	// 索引不能越界 —— 越界会在渲染时崩，而不是构建时
	for (uint32 Index : Section->ProcIndexBuffer)
	{
		if (static_cast<int32>(Index) >= Section->ProcVertexBuffer.Num())
		{
			World->DestroyWorld(false);
			AddError(TEXT("triangle index out of range"));
			return false;
		}
	}

	// 连续地表原型：相邻格的公共角点必须同高，且地图不再只有平顶台阶。
	Renderer->bSmoothTerrainPreview = true;
	Renderer->BuildFromWorld(Result, &Context);
	const FProcMeshSection* SmoothSection = Mesh->GetProcMeshSection(0);
	if (SmoothSection)
	{
		TMap<FIntPoint, float> CornerHeights;
		bool bFoundSlopedTile = false;
		for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
		{
			const int32 Base = TileIndex * 13;
			const float CenterZ = SmoothSection->ProcVertexBuffer[Base].Position.Z;
			for (int32 Corner = 1; Corner <= 6; ++Corner)
			{
				const FVector& P = SmoothSection->ProcVertexBuffer[Base + Corner].Position;
				bFoundSlopedTile |= !FMath::IsNearlyEqual(P.Z, CenterZ, 0.01f);
				const FIntPoint Key(FMath::RoundToInt(P.X * 100.0f), FMath::RoundToInt(P.Y * 100.0f));
				if (const float* Existing = CornerHeights.Find(Key))
				{
					TestTrue(TEXT("shared corners of neighbors have the same height"), FMath::IsNearlyEqual(*Existing, P.Z, 0.05f));
				}
				else
				{
					CornerHeights.Add(Key, P.Z);
				}
			}
		}
		TestTrue(TEXT("continuous surface has at least one non-flat tile"), bFoundSlopedTile);
	}
	Renderer->bSmoothTerrainPreview = false;

	// -----------------------------------------------------------------
	// 环绕复制：三份，且总宽正好接得上
	// -----------------------------------------------------------------
	Renderer->bDrawWrapCopies = true;
	Renderer->BuildFromWorld(Result);

	const FProcMeshSection* WrapSection = Mesh->GetProcMeshSection(0);
	if (WrapSection)
	{
		TestEqual(TEXT("wrap copies triple the vertex count"),
			WrapSection->ProcVertexBuffer.Num(), TileCount * 13 * 3);
	}

	// -----------------------------------------------------------------
	// 反复重建不应堆积网格段
	// -----------------------------------------------------------------
	Renderer->BuildFromWorld(Result);
	Renderer->BuildFromWorld(Result);
	TestEqual(TEXT("still one mesh section after repeated rebuilds"), Mesh->GetNumSections(), 1);

	World->DestroyWorld(false);
	return true;
}


/**
 * 地图相机：视角写死、横向回卷、纵向限位。
 *
 * 测得了：几何约束（角度锁死、回卷正确、缩放钳位）。
 * 测不了：手感 —— 平移快慢、缩放阻尼、视角舒不舒服，只能人工试。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapCameraTest,
	"XW.Render.MapCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapCameraTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld*/ false);
	if (!World)
	{
		AddError(TEXT("cannot create the test World"));
		return false;
	}

	// 先放一张地图，相机要靠它取尺寸
	FMapGenParams Params;
	Params.Seed = 31337;
	Params.HexWidth = 30;
	Params.HexHeight = 20;
	Params.ResolutionMultiplier = 3;

	const FMapGenerator Generator;
	FMapGenContext Context;
	Generator.Generate(Params, Context);

	FWorldGenResult Result;
	XWWorldMapBuilder::Build(Context, Result);

	AXWMapRenderer* Renderer = World->SpawnActor<AXWMapRenderer>();
	AXWMapCameraPawn* CameraPawn = World->SpawnActor<AXWMapCameraPawn>();
	if (!Renderer || !CameraPawn)
	{
		World->DestroyWorld(false);
		AddError(TEXT("cannot spawn the renderer or camera"));
		return false;
	}

	Renderer->BuildFromWorld(Result);
	CameraPawn->UpdateMapBounds();

	const float ExpectedWidth = Renderer->GetMapWorldWidth(Params.HexWidth);
	TestTrue(TEXT("camera map width matches the renderer"),
		FMath::IsNearlyEqual(CameraPawn->GetMapWorldWidth(), ExpectedWidth, 0.01f));
	TestTrue(TEXT("map width is positive"), CameraPawn->GetMapWorldWidth() > 0.0f);

	// -----------------------------------------------------------------
	// 横向限位
	// -----------------------------------------------------------------
	// ⚠️⚠️ 规则翻过一次：2026-09-10 之前这里测的是**横向回卷**
	//      （越过右边界回到左侧），配的是渲染器左右各画一份副本。
	//      用户实机反馈拉远时看起来像三张地图拼接，于是改为
	//      **单张地图 + 自由镜头**，横向与纵向一样做限位。
	//
	//      ⭐ 断言跟着翻，不是删掉 —— 现在守的是「不会飞出单张图太远」。
	{
		const float Width = CameraPawn->GetMapWorldWidth();

		CameraPawn->SetFocusLocation(FVector(Width * 10.0f, 1000.0f, 0.0f));
		TestTrue(TEXT("x does not exceed the right edge by much"),
			CameraPawn->GetActorLocation().X <= Width * 1.2f);

		CameraPawn->SetFocusLocation(FVector(-Width * 10.0f, 1000.0f, 0.0f));
		TestTrue(TEXT("x does not go below the left edge by much"),
			CameraPawn->GetActorLocation().X >= -Width * 0.2f);

		// ⭐ 图内的位置必须原样保留，限位不能顺手挪动没越界的坐标
		CameraPawn->SetFocusLocation(FVector(Width * 0.5f, 1000.0f, 0.0f));
		TestTrue(TEXT("in-map coordinates are unchanged"),
			FMath::IsNearlyEqual(CameraPawn->GetActorLocation().X, Width * 0.5f, 1.0f));
	}

	// -----------------------------------------------------------------
	// 纵向限位：南北极不环绕
	// -----------------------------------------------------------------
	{
		const float Height = CameraPawn->GetMapWorldHeight();

		CameraPawn->SetFocusLocation(FVector(100.0f, Height * 10.0f, 0.0f));
		TestTrue(TEXT("y does not exceed the map height by much"),
			CameraPawn->GetActorLocation().Y <= Height * 1.2f);

		CameraPawn->SetFocusLocation(FVector(100.0f, -Height * 10.0f, 0.0f));
		TestTrue(TEXT("y does not go below the bottom edge by much"),
			CameraPawn->GetActorLocation().Y >= -Height * 0.2f);
	}

	// -----------------------------------------------------------------
	// 焦点落在地图平面上
	// -----------------------------------------------------------------
	CameraPawn->SetFocusLocation(FVector(100.0f, 100.0f, 9999.0f));
	TestTrue(TEXT("focus Z stays 0 (on the map plane)"),
		FMath::IsNearlyZero(CameraPawn->GetActorLocation().Z));

	// -----------------------------------------------------------------
	// 居中
	// -----------------------------------------------------------------
	CameraPawn->FocusOnMapCenter();
	TestTrue(TEXT("x is at the map middle after centering"),
		FMath::IsNearlyEqual(CameraPawn->GetActorLocation().X,
			CameraPawn->GetMapWorldWidth() * 0.5f, 1.0f));

	// -----------------------------------------------------------------
	// 视角必须锁死 —— 2.5D 的美术量全靠这条约束
	// -----------------------------------------------------------------
	{
		USpringArmComponent* Arm = CameraPawn->FindComponentByClass<USpringArmComponent>();
		if (!Arm)
		{
			World->DestroyWorld(false);
			AddError(TEXT("camera has no spring arm"));
			return false;
		}

		TestFalse(TEXT("does not inherit controller rotation"), Arm->bUsePawnControlRotation);
		TestFalse(TEXT("does not inherit pitch"), Arm->bInheritPitch);
		TestFalse(TEXT("does not inherit yaw"), Arm->bInheritYaw);
		TestFalse(TEXT("does not inherit roll"), Arm->bInheritRoll);
		TestFalse(TEXT("no collision test (the map camera avoids nothing)"), Arm->bDoCollisionTest);
	}

	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
