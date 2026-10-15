// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/WorldMap.h"
#include "World/XWWorld.h"

void FWorldMap::Initialize(int32 InWidth, int32 InHeight)
{
	Grid = FHexGrid(InWidth, InHeight);

	Tiles.Reset();
	Tiles.SetNum(Grid.GetTileCount());
	Terraces.Reset();
	Terraces.SetNum(Grid.GetTileCount());
	ConstructedWonders.Reset();

	PendingFlags.Reset();
	PendingIndices.Reset();
	BulkDepth = 0;
}

// ---------------------------------------------------------------------------
// 变更通知
// ---------------------------------------------------------------------------

void FWorldMap::MarkChanged(int32 TileIndex, ETileChangeFlags Changes)
{
	if (Changes == ETileChangeFlags::None)
	{
		return;
	}

	if (BulkDepth > 0)
	{
		// 用 PendingFlags 是否为空来判断该格是否已入列，避免重复
		if (PendingFlags[TileIndex] == ETileChangeFlags::None)
		{
			PendingIndices.Add(TileIndex);
		}
		PendingFlags[TileIndex] |= Changes;
		return;
	}

	TileChangedDelegate.Broadcast(TileIndex, Changes);
}

void FWorldMap::EnterBulk()
{
	if (BulkDepth == 0)
	{
		// 只在最外层进入时分配。ETileChangeFlags::None 即 0，SetNumZeroed 正好。
		PendingFlags.SetNumZeroed(Tiles.Num());
		PendingIndices.Reset();
	}
	++BulkDepth;
}

void FWorldMap::ExitBulk()
{
	check(BulkDepth > 0);
	--BulkDepth;

	// 嵌套的内层退出不广播，只有最外层退出才结算
	if (BulkDepth > 0)
	{
		return;
	}

	for (int32 TileIndex : PendingIndices)
	{
		const ETileChangeFlags Changes = PendingFlags[TileIndex];
		PendingFlags[TileIndex] = ETileChangeFlags::None;

		if (Changes != ETileChangeFlags::None)
		{
			TileChangedDelegate.Broadcast(TileIndex, Changes);
		}
	}

	PendingIndices.Reset();
}

// ---------------------------------------------------------------------------
// 写入
//
// 每个 Setter 都先比较新旧值 —— 值没变就不广播，避免无意义的缓存失效。
// 这在地图生成里尤其重要：很多 Pass 会把大片格子写成它本来就是的值。
// ---------------------------------------------------------------------------

void FWorldMap::SetTerrain(int32 TileIndex, ETerrainType NewTerrain)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	if (Tile.Terrain == NewTerrain)
	{
		return;
	}
	Tile.Terrain = NewTerrain;
	MarkChanged(TileIndex, ETileChangeFlags::Terrain);
}

void FWorldMap::SetElevation(int32 TileIndex, EElevationType NewElevation)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	if (Tile.Elevation == NewElevation)
	{
		return;
	}
	Tile.Elevation = NewElevation;
	MarkChanged(TileIndex, ETileChangeFlags::Elevation);
}

void FWorldMap::SetFeature(int32 TileIndex, EFeatureType NewFeature)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	if (Tile.Feature == NewFeature)
	{
		return;
	}
	Tile.Feature = NewFeature;
	MarkChanged(TileIndex, ETileChangeFlags::Feature);
}

void FWorldMap::SetResource(int32 TileIndex, FResourceId NewResource)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	if (Tile.Resource == NewResource)
	{
		return;
	}
	Tile.Resource = NewResource;
	MarkChanged(TileIndex, ETileChangeFlags::Resource);
}

void FWorldMap::SetImprovement(int32 TileIndex, FImprovementId NewImprovement)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	if (Tile.Improvement == NewImprovement)
	{
		return;
	}
	Tile.Improvement = NewImprovement;
	Tile.bImprovementPillaged = 0;   // 换了改良就不再是破坏状态（d4-c）
	MarkChanged(TileIndex, ETileChangeFlags::Improvement);
}

void FWorldMap::SetImprovementPillaged(int32 TileIndex, bool bPillaged)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	const uint8 Value = (bPillaged && Tile.Improvement.IsValid()) ? 1 : 0;
	if (Tile.bImprovementPillaged == Value) { return; }
	Tile.bImprovementPillaged = Value;
	MarkChanged(TileIndex, ETileChangeFlags::Improvement);
}

/**
 * ⭐ 铺路（M5.3）。
 *
 * ⚠️ 越界直接返回而不是 check —— 商人可能在地图边缘走，
 *    起点格偶尔是 INDEX_NONE，那不该让整个游戏崩掉。
 */
void FWorldMap::SetRoad(int32 TileIndex, bool bHasRoad)
{
	if (!Grid.IsValidIndex(TileIndex))
	{
		return;
	}

	FTile& Tile = Tiles[TileIndex];
	const uint8 Value = bHasRoad ? 1 : 0;
	if (Tile.bHasRoad == Value)
	{
		return;
	}

	Tile.bHasRoad = Value;
	MarkChanged(TileIndex, ETileChangeFlags::Road);
}

void FWorldMap::SetLandmark(int32 TileIndex, FLandmarkId NewLandmark)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	if (Tile.Landmark == NewLandmark)
	{
		return;
	}
	Tile.Landmark = NewLandmark;
	MarkChanged(TileIndex, ETileChangeFlags::Landmark);
}

void FWorldMap::SetAppeal(int32 TileIndex, int8 NewAppeal)
{
	check(Grid.IsValidIndex(TileIndex));
	FTile& Tile = Tiles[TileIndex];
	if (Tile.Appeal == NewAppeal)
	{
		return;
	}
	Tile.Appeal = NewAppeal;
	MarkChanged(TileIndex, ETileChangeFlags::Appeal);
}


void FWorldMap::CopyTileFrom(int32 TileIndex, const FTile& Source)
{
	check(Grid.IsValidIndex(TileIndex));

	SetTerrain(TileIndex, Source.Terrain);
	SetElevation(TileIndex, Source.Elevation);
	SetFeature(TileIndex, Source.Feature);
	SetResource(TileIndex, Source.Resource);
	SetImprovement(TileIndex, Source.Improvement);
	SetLandmark(TileIndex, Source.Landmark);
	SetAppeal(TileIndex, Source.Appeal);
	SetRoad(TileIndex, Source.bHasRoad != 0);
	SetImprovementPillaged(TileIndex, Source.bImprovementPillaged != 0);

	// 河流按位掩码直接覆写。
	// 不能走 SetRiverOnEdge —— 那个接口会连带改邻居，
	// 而这里是"照抄真相"，邻居自己会同步（或者根本不该被同步，因为还没看见）。
	FTile& Tile = Tiles[TileIndex];
	if (Tile.RiverEdges != Source.RiverEdges)
	{
		Tile.RiverEdges = Source.RiverEdges;
		MarkChanged(TileIndex, ETileChangeFlags::River);
	}
}

void FWorldMap::SetRiverOnEdge(int32 TileIndex, EHexDirection Direction, bool bHasRiver)
{
	check(Grid.IsValidIndex(TileIndex));

	const uint8 Bit = 1u << static_cast<uint8>(Direction);

	// --- 本侧 ---
	FTile& Tile = Tiles[TileIndex];
	const uint8 NewEdges = bHasRiver ? (Tile.RiverEdges | Bit) : (Tile.RiverEdges & ~Bit);
	if (Tile.RiverEdges != NewEdges)
	{
		Tile.RiverEdges = NewEdges;
		MarkChanged(TileIndex, ETileChangeFlags::River);
	}

	// --- 对侧 ---
	// 一条边被两格共享。两侧都写，读取时才不必去问邻居。
	const int32 NeighborIndex = Grid.GetNeighbor(TileIndex, Direction);
	if (NeighborIndex == INDEX_NONE)
	{
		return; // 越出上下边界，没有对侧
	}

	const uint8 OppositeBit =
		1u << ((static_cast<uint8>(Direction) + 3) % HexDirectionCount);

	FTile& NeighborTile = Tiles[NeighborIndex];
	const uint8 NewNeighborEdges = bHasRiver
		? (NeighborTile.RiverEdges | OppositeBit)
		: (NeighborTile.RiverEdges & ~OppositeBit);

	if (NeighborTile.RiverEdges != NewNeighborEdges)
	{
		NeighborTile.RiverEdges = NewNeighborEdges;
		MarkChanged(NeighborIndex, ETileChangeFlags::River);
	}
}

// ---------------------------------------------------------------------------
// 序列化
// ---------------------------------------------------------------------------

void FWorldMap::SetConstructedWonder(int32 TileIndex, FName WonderId)
{
	check(Grid.IsValidIndex(TileIndex));
	if (WonderId.IsNone()) { ConstructedWonders.Remove(TileIndex); }
	else { ConstructedWonders.Add(TileIndex, WonderId); }
}

int32 FWorldMap::FindConstructedWonder(FName WonderId) const
{
	for (const TPair<int32, FName>& Pair : ConstructedWonders)
	{
		if (Pair.Value == WonderId) { return Pair.Key; }
	}
	return INDEX_NONE;
}

void FWorldMap::SetTerrace(int32 TileIndex, const FTileTerrace& NewTerrace)
{
	check(Grid.IsValidIndex(TileIndex));
	Terraces[TileIndex] = NewTerrace;
}

FArchive& operator<<(FArchive& Ar, FWorldMap& Map)
{
	int32 Width = Map.Grid.GetWidth();
	int32 Height = Map.Grid.GetHeight();
	Ar << Width;
	Ar << Height;

	if (Ar.IsLoading())
	{
		Map.Initialize(Width, Height);
	}

	for (FTile& Tile : Map.Tiles)
	{
		Ar << Tile;
	}

	// ⭐ 2026-09-26（ER-6-8 6-a）：高度层与坡
	for (FTileTerrace& Terrace : Map.Terraces)
	{
		Ar << Terrace;
	}

	// ⭐ 2026-09-26（ER-6-9）：构筑神迹（按格序写，确定性）
	{
		TArray<int32> Keys;
		Map.ConstructedWonders.GetKeys(Keys);
		Keys.Sort();
		int32 Count = Keys.Num();
		Ar << Count;
		if (Ar.IsLoading()) { Map.ConstructedWonders.Reset(); }
		for (int32 Index = 0; Index < Count; ++Index)
		{
			int32 Tile = Ar.IsLoading() ? INDEX_NONE : Keys[Index];
			FName Id = Ar.IsLoading() ? NAME_None : Map.ConstructedWonders[Tile];
			Ar << Tile;
			Ar << Id;
			if (Ar.IsLoading()) { Map.ConstructedWonders.Add(Tile, Id); }
		}
	}

	return Ar;
}

namespace XWWorldMap
{

float GetMapScale(const FXWWorld& World)
{
	if (World.CachedMapScale >= 0.0f) { return World.CachedMapScale; }
	const float Reference = World.CivBirthParams.ScaleReferenceLand;
	int32 Land = 0;
	const int32 Count = World.GetGrid().GetTileCount();
	for (int32 T = 0; T < Count; ++T) { if (!World.GetMap().GetTile(T).IsWater()) { ++Land; } }
	World.CachedMapScale = Reference > 0.0f ? FMath::Max(1.0f, Land / Reference) : 1.0f;   // 只放大不缩小（用户 2026-10-07 定甲）
	UE_LOG(LogTemp, Log, TEXT("[XW] Map scale %.2f: land %d tiles / base %.0f (Adam drops x scale, murmur radius x sqrt scale)"), World.CachedMapScale, Land, Reference);
	return World.CachedMapScale;
}

} // namespace XWWorldMap
