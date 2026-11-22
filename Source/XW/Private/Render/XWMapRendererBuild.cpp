// Copyright Epic Games, Inc. All Rights Reserved.
//
// 地图渲染器 · 建图：BuildFromWorld（照生成结果建整张图）与天然神迹的色块、地标。

#include "Render/XWMapRenderer.h"
#include "World/LandmarkTypes.h"
#include "World/TilePalette.h"
#include "Hex/HexGrid.h"
#include "MapGen/MapGenerator.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Render/XWWonderLook.h"
#include "Render/XWReasonTree.h"
#include "Game/XWGameLog.h"
#include "MapGen/WorldMapBuilder.h"

namespace
{
	/** 神迹色块的颜色，按类别（ER-4 占位外观，2026-09-25） */
	FColor GetLandmarkClassColor(ELandmarkClass Class)
	{
		switch (Class)
		{
		case ELandmarkClass::Bounty:     return FColor(232, 190,  40);   // 丰饶 · 金黄
		case ELandmarkClass::Afterglow:  return FColor(240, 120,  40);   // 余辉 · 橙
		case ELandmarkClass::Revelation: return FColor(150,  80, 210);   // 启示 · 紫
		case ELandmarkClass::Sanctuary:  return FColor( 70, 205, 205);   // 庇护 · 青
		case ELandmarkClass::Calamity:   return FColor(205,  40,  40);   // 灾厄 · 红
		default:                         return FColor(255,   0, 255);
		}
	}
}

void AXWMapRenderer::BuildFromWorld(const FWorldGenResult& Result, const FMapGenContext* GenContext)
{
	MeshComponent->ClearAllMeshSections();
	ClearKayKitLayers();
	PixelTerrainComponent->ClearAllMeshSections();
	PixelRiverComponent->ClearAllMeshSections();
	RiverFallComponent->ClearAllMeshSections();
	ToonSeaComponent->ClearAllMeshSections();

	if (!Result.IsValid())
	{
		return;
	}

	// ⭐ 两条渲染路径互斥：走 KayKit 素材就不再铺程序化网格。
	if (bUseKayKitMeshes)
	{
		LastMapWidth = Result.Map.GetGrid().GetWidth();
		LastMapHeight = Result.Map.GetMainHeight();
		bFogSnapNext = true;
		PrepareToonWater(Result);
		BuildKayKitTiles(Result, GenContext);
		FlushKayKitCustomData();
		HideLevelSkyActors();
		RebuildLandmarkOverlay(Result);
		if (ReasonTreeComponent && TileTopZCache.Num() == LastMapWidth * LastMapHeight)
		{
			// 树立在树根中心格上（2.0 落地 B2-4，地图生成记的那一格）；没有树根的旧图照旧放在地图几何中心
			float CX = GetMapWorldWidth(LastMapWidth) * 0.5f;
			float CY = LastMapHeight * 1.5f * HexRadius * 0.5f;
			if (Result.TreeCenterTile != INDEX_NONE) { const FVector C = GetTileWorldLocation(Result.TreeCenterTile, LastMapWidth, LastMapHeight); CX = C.X; CY = C.Y; }
			auto GroundAt = [this](float X, float Y)
			{
				const int32 T = LocalPointToTile(X, Y);
				return T != INDEX_NONE ? TileTopZCache[T] : WaterDepth + GetGeometryZLift();
			};
			ReasonTreeComponent->Build(FVector(CX, CY, GroundAt(CX, CY)), GroundAt);
		}
		return;
	}

	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画，2.0 落地 B8c / B2-7）
	const int32 GridWidth = Grid.GetWidth();
	const int32 GridHeight = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();
	const bool bSmooth = bSmoothTerrainPreview && GenContext
		&& GenContext->HexHeight.Num() == TileCount;
	TArray<float> SmoothHeights;
	if (bSmooth)
	{
		SmoothHeights.SetNumUninitialized(TileCount);
		const float Sea = GenContext->HexSeaLevel;
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			const FTile& SourceTile = Result.Map.GetTile(Index);
			const float AboveSea = FMath::Clamp(
				(GenContext->HexHeight[Index] - Sea) / FMath::Max(1.0f - Sea, 0.001f), 0.0f, 1.0f);
			SmoothHeights[Index] = SourceTile.IsWater() ? WaterDepth
				: FMath::Lerp(FlatHeight, MountainHeight, FMath::Sqrt(AboveSea));
		}
	}

	// 记下来，相机要靠它算环绕与限位
	LastMapWidth = GridWidth;
	LastMapHeight = GridHeight;
	bFogSnapNext = true;

	// ⭐ 顶面高度缓存清零重建 —— 屏幕叠加层（产出图标）靠它把格子投到屏幕上
	TileTopZCache.Reset();
	TileTopZCache.SetNumZeroed(TileCount);

	// 尖顶六边形的 6 个角（相对格心），自上顺时针：
	//   0上 1右上 2右下 3下 4左下 5左上
	// ⚠️ 与顶点拓扑、调试图光栅化用的是同一套角序，改一处要三处一起改。
	const float HalfWidth = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2f CornerOffsets[6] =
	{
		FVector2f(0.0f,       -HexRadius),
		FVector2f(HalfWidth,  -HexRadius * 0.5f),
		FVector2f(HalfWidth,   HexRadius * 0.5f),
		FVector2f(0.0f,        HexRadius),
		FVector2f(-HalfWidth,  HexRadius * 0.5f),
		FVector2f(-HalfWidth, -HexRadius * 0.5f),
	};

	// 侧裙的下沿。取最低的水面再往下一点，
	// 保证所有格子都有裙边、不会从侧面看穿。

	// ⭐⭐ 把整张图抬起来，让**裙底正好落在 Actor 原点**（局部 Z = 0）。
	//
	// ⚠️⚠️ 2026-09-10 用户实机截图：大陆之间空空如也，看不到任何海。
	//    根因是水面顶在局部 Z = WaterDepth（负值）、裙底到 −150，
	//    而关卡自带的地板就在 Z = 0 —— ⭐ **水域整个沉在地板下面**，
	//    只有陆地（顶面 +20）露在上面。模型一个都没缺，是被盖住了。
	//
	// ⭐ 抬起来之后所有几何都在 Actor 原点之上，
	//    把 Actor 放在任何地板上都不会再沉下去。相对高低完全不变。
	const float ZLift = GetGeometryZLift();
	const float SkirtBottom = 0.0f;

	const int32 CopyCount = bDrawWrapCopies ? 3 : 1;
	const float MapWorldWidth = GetMapWorldWidth(GridWidth);

	// 每格：顶面 7 顶点（中心+6角）+ 底环 6 顶点 = 13
	//       顶面 6 三角 + 侧裙 12 三角 = 18
	const int32 VertsPerTile = 13;
	const int32 TrisPerTile = 18;

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> VertexColors;
	TArray<FProcMeshTangent> Tangents;

	Vertices.Reserve(TileCount * VertsPerTile * CopyCount);
	Triangles.Reserve(TileCount * TrisPerTile * 3 * CopyCount);
	Normals.Reserve(TileCount * VertsPerTile * CopyCount);
	UVs.Reserve(TileCount * VertsPerTile * CopyCount);
	VertexColors.Reserve(TileCount * VertsPerTile * CopyCount);

	for (int32 Copy = 0; Copy < CopyCount; ++Copy)
	{
		// 三份：左(-1)、中(0)、右(+1)。
		// 地图横向环绕成筒状，多画两份让平移越过接缝时看起来连续。
		const float CopyOffsetX = (CopyCount == 3) ? (Copy - 1) * MapWorldWidth : 0.0f;

		for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
		{
			const FTile& Tile = Result.Map.GetTile(TileIndex);
			const FVector Center = GetTileWorldLocation(TileIndex, GridWidth, GridHeight)
				+ FVector(CopyOffsetX, 0.0f, 0.0f);
			const float TopZ = (bSmooth ? SmoothHeights[TileIndex] : GetTileTopHeight(Tile)) + ZLift;
			// ⚠️ 三份环绕拷贝的 Z 完全一样，只在第一遍记就够
			if (Copy == 0)
			{
				TileTopZCache[TileIndex] = TopZ;
			}
			const FColor Color = XWTilePalette::GetTileColor(Tile);   // 与调试面板、地图生成调试图同一份配色

			const int32 BaseVertex = Vertices.Num();

			// --- 顶面：中心 + 6 个角 ---
			Vertices.Add(FVector(Center.X, Center.Y, TopZ));
			Normals.Add(FVector::UpVector);
			UVs.Add(FVector2D(0.5, 0.5));
			VertexColors.Add(Color);

			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				float CornerZ = TopZ;
				if (bSmooth)
				{
					// 三格共用的角点按同一组格心求平均，避免格与格之间的高度断层。
					const float X = Center.X + CornerOffsets[Corner].X;
					const float Y = Center.Y + CornerOffsets[Corner].Y;
					float Sum = 0.0f;
					int32 Count = 0;
					const int32 Row = TileIndex / GridWidth;
					const int32 Col = TileIndex % GridWidth;
					for (int32 NearRow = FMath::Max(0, Row - 1); NearRow <= FMath::Min(GridHeight - 1, Row + 1); ++NearRow)
					{
						for (int32 NearCol = FMath::Max(0, Col - 1); NearCol <= FMath::Min(GridWidth - 1, Col + 1); ++NearCol)
						{
							const int32 NearIndex = NearRow * GridWidth + NearCol;
							const FVector NearCenter = GetTileWorldLocation(NearIndex, GridWidth, GridHeight)
								+ FVector(CopyOffsetX, 0.0f, 0.0f);
							if (FVector2D::Distance(FVector2D(X, Y), FVector2D(NearCenter.X, NearCenter.Y)) <= HexRadius * 1.01f)
							{
								Sum += SmoothHeights[NearIndex];
								++Count;
							}
						}
					}
					CornerZ = (Count > 0 ? Sum / Count : SmoothHeights[TileIndex]) + ZLift;
				}
				Vertices.Add(FVector(
					Center.X + CornerOffsets[Corner].X,
					Center.Y + CornerOffsets[Corner].Y,
					CornerZ));
				Normals.Add(FVector::UpVector);
				UVs.Add(FVector2D(
					0.5 + CornerOffsets[Corner].X / (HexRadius * 2.0f),
					0.5 + CornerOffsets[Corner].Y / (HexRadius * 2.0f)));
				VertexColors.Add(Color);
			}

			// --- 底环：顶面的角投到裙底 ---
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				Vertices.Add(FVector(
					Center.X + CornerOffsets[Corner].X,
					Center.Y + CornerOffsets[Corner].Y,
					SkirtBottom));
				Normals.Add(FVector(
					CornerOffsets[Corner].X, CornerOffsets[Corner].Y, 0.0f).GetSafeNormal());
				UVs.Add(FVector2D(Corner / 6.0, 1.0));

				// 侧面压暗，让格子之间有立体感，不至于是一片平涂
				VertexColors.Add(FColor(
					static_cast<uint8>(Color.R * 0.55f),
					static_cast<uint8>(Color.G * 0.55f),
					static_cast<uint8>(Color.B * 0.55f), 255));
			}

			// --- 顶面三角（中心扇形，绕序朝上） ---
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				const int32 Next = (Corner + 1) % 6;
				Triangles.Add(BaseVertex);
				Triangles.Add(BaseVertex + 1 + Next);
				Triangles.Add(BaseVertex + 1 + Corner);
			}

			// --- 侧裙（每条边两个三角） ---
			const int32 BottomBase = BaseVertex + 7;
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				const int32 Next = (Corner + 1) % 6;
				if (bSmooth)
				{
					static const EHexDirection EdgeDirections[6] = {
						EHexDirection::NorthEast, EHexDirection::East, EHexDirection::SouthEast,
						EHexDirection::SouthWest, EHexDirection::West, EHexDirection::NorthWest };
					const int32 Neighbor = Grid.GetNeighbor(TileIndex, EdgeDirections[Corner]);
					if (Neighbor != INDEX_NONE)
					{
						const FVector NeighborCenter = GetTileWorldLocation(Neighbor, GridWidth, GridHeight)
							+ FVector(CopyOffsetX, 0.0f, 0.0f);
						if (FVector2D::Distance(FVector2D(Center.X, Center.Y),
							FVector2D(NeighborCenter.X, NeighborCenter.Y)) < HexRadius * 2.0f)
						{
							continue; // 内部共边已经接平，不能再垂下一面裙子。
						}
					}
				}

				const int32 TopA = BaseVertex + 1 + Corner;
				const int32 TopB = BaseVertex + 1 + Next;
				const int32 BottomA = BottomBase + Corner;
				const int32 BottomB = BottomBase + Next;

				Triangles.Add(TopA);
				Triangles.Add(TopB);
				Triangles.Add(BottomA);

				Triangles.Add(TopB);
				Triangles.Add(BottomB);
				Triangles.Add(BottomA);
			}
		}
	}

	MeshComponent->CreateMeshSection(
		0, Vertices, Triangles, Normals, UVs, VertexColors, Tangents,
		/*bCreateCollision*/ false);

	ApplyVertexColorMaterial();

	UE_LOG(LogXW, Log,
		TEXT("[XW.Render] Built %d tiles x %d copies, %d vertices / %d triangles"),
		TileCount, CopyCount, Vertices.Num(), Triangles.Num() / 3);

	RebuildLandmarkOverlay(Result);
}

void AXWMapRenderer::RebuildLandmarkOverlay(const FWorldGenResult& Result)
{
	if (!LandmarkMeshComponent) { return; }
	LandmarkMeshComponent->ClearAllMeshSections();
	if (!bShowLandmarkOverlay || Result.Landmarks.Num() == 0) { return; }

	// 尖顶六边形 6 角（相对格心），与 `BuildFromWorld` / 边界描边同一套角序
	const float Radius = HexRadius * LandmarkOverlayScale;
	const float HalfWidth = FMath::Sqrt(3.0f) * Radius * 0.5f;
	const FVector2f CornerOffsets[6] =
	{
		FVector2f(0.0f,       -Radius),
		FVector2f(HalfWidth,  -Radius * 0.5f),
		FVector2f(HalfWidth,   Radius * 0.5f),
		FVector2f(0.0f,        Radius),
		FVector2f(-HalfWidth,  Radius * 0.5f),
		FVector2f(-HalfWidth, -Radius * 0.5f),
	};

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FColor> VertexColors;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;

	TArray<const FXWWonderLookRow*> LookRows;
	FString LookWhere;
	for (const FLandmarkInstance& Instance : Result.Landmarks)
	{
		const FLandmarkDef* Def = XWLandmarks::Find(Instance.DefId);
		if (!Def) { continue; }
		// 有外观的画成地标（L-4e），没有的照旧画色块
		XWWonderLook::Find(Instance.DefId, LookRows);
		if (LookRows.Num() > 0)
		{
			AddWonderLook(Result, Instance, LookRows);
			if (Instance.Tiles.Num() > 0)   // 截近景用（XW.Look.Goto <列> <行>）
			{
				LookWhere += FString::Printf(TEXT(" %s=%d,%d"), *Instance.DefId.ToString(), Instance.Tiles[0] % LastMapWidth, Instance.Tiles[0] / LastMapWidth);
			}
			continue;
		}
		const FColor Color = GetLandmarkClassColor(Def->Class);

		for (int32 TileIndex : Instance.Tiles)
		{
			const FVector Centre = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
			// ⚠️ 传 bWaterTile=false：水域格在缓存里存的是**水面**，色块要浮在水面上，不是海床
			const float TopZ = GetTileStandLocalZ(TileIndex, /*bWaterTile*/ false) + LandmarkOverlayLift;

			const int32 Base = Vertices.Num();
			Vertices.Add(FVector(Centre.X, Centre.Y, TopZ));
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				Vertices.Add(FVector(Centre.X + CornerOffsets[Corner].X, Centre.Y + CornerOffsets[Corner].Y, TopZ));
			}
			for (int32 I = 0; I < 7; ++I)
			{
				VertexColors.Add(Color);
				Normals.Add(FVector::UpVector);
				Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
				UVs.Add(FVector2D(0.0, 0.0));
			}
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				// 与地形顶面同一绕序（中心 → 下一角 → 本角，朝上可见）
				Triangles.Add(Base);
				Triangles.Add(Base + 1 + (Corner + 1) % 6);
				Triangles.Add(Base + 1 + Corner);
			}
		}
	}

	UE_LOG(LogXW, Log, TEXT("[XW.Render] Wonder looks:%s"), *LookWhere);
	if (Vertices.Num() == 0) { return; }
	LandmarkMeshComponent->CreateMeshSection(0, Vertices, Triangles, Normals, UVs,
		VertexColors, Tangents, false);

	// 与边界描边同一块顶点色调试材质 —— 占位阶段够用
	static const TCHAR* CandidatePaths[] =
	{
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"),
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_RGB.VertexColorViewMode_RGB"),
	};
	for (const TCHAR* Path : CandidatePaths)
	{
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path))
		{
			LandmarkMeshComponent->SetMaterial(0, Material);
			break;
		}
	}
}
