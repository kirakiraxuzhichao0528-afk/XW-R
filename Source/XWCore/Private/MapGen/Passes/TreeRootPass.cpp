// Copyright Epic Games, Inc. All Rights Reserved.

// 树根：地图正中的浮空地块（规则见 TreeRootPass.h）

#include "MapGen/Passes/TreeRootPass.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"
#include "World/TileTypes.h"
#include "Core/XWLog.h"

void FTreeRootPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	const int32 HexCount = Grid.GetTileCount();

	Context.HexTreeRoot.Init(0, HexCount);
	Context.TreeCenterTile = INDEX_NONE;
	if (HexCount == 0 || Context.HexTerrace.Num() != HexCount || Context.HexTerrain.Num() != HexCount) { return; }

	// 1. 中心：正中那一格；是水就找附近最近的陆地（螺旋序：确定）
	int32 Center = Grid.ToIndex(FHexOffset(Params.HexWidth / 2, Params.HexHeight / 2));
	if (!ensureMsgf(Center != INDEX_NONE, TEXT("[XW.MapGen] tree root: map center off grid (%d x %d)"), Params.HexWidth, Params.HexHeight)) { return; }
	if (!Context.IsHexLand(Center) && Params.TreeRootSearchRadius > 0)
	{
		TArray<int32> Disk;
		Grid.GetSpiral(Center, Params.TreeRootSearchRadius, Disk);
		for (int32 T : Disk)
		{
			if (T != INDEX_NONE && Context.IsHexLand(T) && Context.HexTerrain[T] != ETerrainType::Lake) { Center = T; break; }
		}
	}

	// 2. 这几格：陆地、平地、没有地貌、没有河、不是坡
	TArray<int32> Root;
	Grid.GetSpiral(Center, FMath::Max(0, Params.TreeRootRadius), Root);
	Root.RemoveAll([](int32 T) { return T == INDEX_NONE; });

	int32 TopTier = 0;
	for (const FTileTerrace& T : Context.HexTerrace) { TopTier = FMath::Max<int32>(TopTier, T.Tier); }
	const int32 RootTier = FMath::Min(TopTier + FMath::Max(Params.TreeRootLift, 2), 127);

	for (int32 T : Root)
	{
		if (!Context.IsHexLand(T) || IsWaterTerrain(Context.HexTerrain[T]))
		{
			Context.HexHeight[T] = FMath::Max(Context.HexHeight[T], FMath::Min(1.0f, Context.HexSeaLevel + 0.05f));
			Context.HexTerrain[T] = ETerrainType::Grassland;
		}
		if (Context.HexElevation.IsValidIndex(T)) { Context.HexElevation[T] = EElevationType::Flat; }
		if (Context.HexFeature.IsValidIndex(T)) { Context.HexFeature[T] = EFeatureType::None; }
		if (Context.HexRiverEdges.IsValidIndex(T) && Context.HexRiverEdges[T] != 0)
		{
			// 河两侧同写：把邻格对着这一格的那条边一起清掉
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				if ((Context.HexRiverEdges[T] & (1 << D)) == 0) { continue; }
				const int32 Nb = Grid.GetNeighbor(T, static_cast<EHexDirection>(D));
				if (Context.HexRiverEdges.IsValidIndex(Nb)) { Context.HexRiverEdges[Nb] &= static_cast<uint8>(~(1 << ((D + HexDirectionCount / 2) % HexDirectionCount))); }
			}
			Context.HexRiverEdges[T] = 0;
		}
		FTileTerrace& Terrace = Context.HexTerrace[T];
		Terrace.Tier = static_cast<int8>(RootTier);
		Terrace.SlopeDir = FTileTerrace::NoSlope;
		Terrace.bStranded = 0;
		Terrace.LandDistance = 0;
		Context.HexTreeRoot[T] = 1;
		if (Context.HexWalkMainPiece.IsValidIndex(T)) { Context.HexWalkMainPiece[T] = 0; }
	}

	Context.TreeCenterTile = Center;
	UE_LOG(LogXWCore, Log, TEXT("[XW.MapGen] Tree root: center %d, %d tiles, tier %d (map top %d)"), Center, Root.Num(), RootTier, TopTier);
}
