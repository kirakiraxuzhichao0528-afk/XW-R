// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/WorldContentPasses.h"

#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"
#include "World/ResourceTypes.h"
#include "Core/XWLog.h"

// ===========================================================================
// Pass 9 —— 大陆标记
// ===========================================================================

void FContinentLabelPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexHeight.Num() != HexCount)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

	Context.HexContinentId.Reset();
	Context.HexContinentId.Init(INDEX_NONE, HexCount);
	Context.ContinentSizes.Reset();

	TArray<int32> Stack;
	TArray<int32> Neighbors;

	for (int32 SeedIndex = 0; SeedIndex < HexCount; ++SeedIndex)
	{
		if (!Context.IsHexLand(SeedIndex) || Context.HexContinentId[SeedIndex] != INDEX_NONE)
		{
			continue;
		}

		// 泛洪填充：从这一格出发把所有相连的陆地标成同一块大陆
		const int32 ContinentId = Context.ContinentSizes.Num();
		int32 Size = 0;

		Stack.Reset();
		Stack.Push(SeedIndex);
		Context.HexContinentId[SeedIndex] = ContinentId;

		while (Stack.Num() > 0)
		{
			const int32 Current = Stack.Pop();
			++Size;

			Grid.GetNeighbors(Current, Neighbors);
			for (int32 Neighbor : Neighbors)
			{
				if (Context.IsHexLand(Neighbor) && Context.HexContinentId[Neighbor] == INDEX_NONE)
				{
					Context.HexContinentId[Neighbor] = ContinentId;
					Stack.Push(Neighbor);
				}
			}
		}

		Context.ContinentSizes.Add(Size);
	}
}


// ===========================================================================
// Pass 10 —— 资源投放
// ===========================================================================

namespace
{
	/** 筛出一种资源的合法格：还空着、不在树根上、不是冰火山火山土地热裂缝；水上只放允许长在水里的资源 */
	void CollectResourceCandidates(const FMapGenContext& Context, const FResourceDefinition& Definition, TArray<int32>& Candidates)
	{
		const int32 HexCount = Context.GetHexTileCount();

		Candidates.Reset();
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (Context.HexResource[Index] != INDEX_NONE || Context.IsTreeRoot(Index))
			{
				continue;   // 已被别的资源占了；树根上不放
			}
			// 冰、火山、火山土、地热裂缝上不放资源：civilopedia 这四个地貌页都没有「有效资源」栏
			{
				const EFeatureType Feature = Context.HexFeature[Index];
				if (Feature == EFeatureType::Ice
					|| Feature == EFeatureType::Volcano
					|| Feature == EFeatureType::VolcanicSoil
					|| Feature == EFeatureType::GeothermalFissure)
				{
					continue;
				}
			}
			// 水域资源（如鱼）允许长在水里，其余只在陆地
			const bool bIsWater = !Context.IsHexLand(Index);
			const bool bAllowsWater = Definition.AllowsWater();
			if (bIsWater != bAllowsWater && bIsWater)
			{
				continue;
			}

			if (Definition.Matches(Context.HexTerrain[Index],
				Context.HexFeature[Index], Context.HexElevation[Index]))
			{
				Candidates.Add(Index);
			}
		}
	}

	/** 一种资源：合法格随机打乱后依次放置，同种之间保持间距避免扎堆（打乱按合法格数抽随机数） */
	void PlaceSpacedResource(FMapGenContext& Context, const FHexGrid& Grid, FRandomStream& Stream,
		EResourceClass ResourceClass, int32 DefIndex, int32 Quota, TArray<int32>& Candidates, TArray<int32>& Ring)
	{
		const FMapGenParams& Params = Context.GetParams();

		// 随机打乱后依次放置，同类之间保持间距避免扎堆
		for (int32 i = Candidates.Num() - 1; i > 0; --i)
		{
			Swap(Candidates[i], Candidates[Stream.RandRange(0, i)]);
		}

		// 安抚物配额没满时，第二轮把同种间距放宽到 1：冢花、梦脂必须保证有而且数量均衡。
		//    沼泽、雨林是成片的，间距 2 会把成片的合法格大半卡掉。
		//    只对安抚物：奖励 / 战略 / 奇珍放不满可以接受。
		const int32 SpacingRounds = (ResourceClass == EResourceClass::Appeasement) ? 2 : 1;

		int32 Placed = 0;
		for (int32 Round = 0; Round < SpacingRounds && Placed < Quota; ++Round)
		for (int32 TileIndex : Candidates)
		{
			const int32 MinSpacing = (Round == 0) ? Params.ResourceMinSpacing : FMath::Min(1, Params.ResourceMinSpacing);
			if (Placed >= Quota)
			{
				break;
			}
			if (Context.HexResource[TileIndex] != INDEX_NONE)
			{
				continue;
			}

			// 间距检查：附近有同种资源就跳过
			bool bTooClose = false;
			for (int32 Radius = 1; Radius <= MinSpacing && !bTooClose; ++Radius)
			{
				Grid.GetRing(TileIndex, Radius, Ring);
				for (int32 Near : Ring)
				{
					if (Context.HexResource[Near] == DefIndex)
					{
						bTooClose = true;
						break;
					}
				}
			}
			if (bTooClose)
			{
				continue;
			}

			Context.HexResource[TileIndex] = DefIndex;
			++Placed;
		}
	}
}

void FResourcePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexTerrain.Num() != HexCount)
	{
		return;
	}

	Context.HexResource.Reset();
	Context.HexResource.Init(INDEX_NONE, HexCount);

	const TArray<FResourceDefinition>& Definitions = XWPlaceholderResources::Get();
	if (Definitions.Num() == 0)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	int32 LandCount = 0;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.IsHexLand(Index)) { ++LandCount; }
	}

	const float ClassDensity[static_cast<int32>(EResourceClass::Num)] =
	{
		Params.BonusResourceDensity,
		0.0f,   // 安抚物：不上地图（只靠挖宝获得）
		Params.StrategicResourceDensity,
		// ⚠️ 这个数组按 `EResourceClass::Num` 定长 —— 往枚举里加一类，
		//    **这里漏一行不会编译错，只会让那一类一个点位都不投放**（静默）。
		Params.LuxuryResourceDensity,
	};

	TArray<int32> Candidates;
	TArray<int32> Ring;

	// 逐类投放。每种资源先筛出自己的合法格，再按权重分配名额。
	for (int32 ClassIndex = 0; ClassIndex < static_cast<int32>(EResourceClass::Num); ++ClassIndex)
	{
		const EResourceClass ResourceClass = static_cast<EResourceClass>(ClassIndex);
		const int32 TargetCount = FMath::RoundToInt(LandCount * ClassDensity[ClassIndex]);
		if (TargetCount <= 0)
		{
			continue;
		}

		// 该类下各资源的权重总和
		float TotalWeight = 0.0f;
		for (const FResourceDefinition& Definition : Definitions)
		{
			if (Definition.Class == ResourceClass)
			{
				TotalWeight += Definition.Weight;
			}
		}
		if (TotalWeight <= 0.0f)
		{
			continue;
		}

		for (int32 DefIndex = 0; DefIndex < Definitions.Num(); ++DefIndex)
		{
			const FResourceDefinition& Definition = Definitions[DefIndex];
			if (Definition.Class != ResourceClass)
			{
				continue;
			}

			const int32 Quota = FMath::RoundToInt(TargetCount * Definition.Weight / TotalWeight);
			if (Quota <= 0)
			{
				continue;
			}

			// 筛出这种资源的合法格
			CollectResourceCandidates(Context, Definition, Candidates);

			if (Candidates.Num() == 0)
			{
				continue;
			}

			PlaceSpacedResource(Context, Grid, Stream, ResourceClass, DefIndex, Quota, Candidates, Ring);
		}
	}
}


// ===========================================================================
// Pass 11 —— 神迹投放（硬约束）
// ===========================================================================

namespace
{
	/** 一格能不能当这种神迹的一部分（整块「挨着什么」由 GroupFitsSite 判） */
	bool TileFitsSite(const FMapGenContext& Context, int32 Index, ELandmarkSite Site, bool bAnchor)
	{
		const ETerrainType Terrain = Context.HexTerrain[Index];
		const EFeatureType Feature = Context.HexFeature[Index];
		const EElevationType Elevation = Context.HexElevation[Index];
		const bool bLand = Context.IsHexLand(Index) && Terrain != ETerrainType::Lake;
		const bool bLandNotMountain = bLand && Elevation != EElevationType::Mountains;

		switch (Site)
		{
		case ELandmarkSite::Coast:         return Terrain == ETerrainType::Coast && Feature != EFeatureType::Ice;
		case ELandmarkSite::Ocean:         return Terrain == ETerrainType::Ocean && Feature != EFeatureType::Ice;
		case ELandmarkSite::Lake:          return Terrain == ETerrainType::Lake;
		case ELandmarkSite::FlatGrassland: return bLandNotMountain && Terrain == ETerrainType::Grassland && Elevation == EElevationType::Flat;
		case ELandmarkSite::FlatDesert:    return bLandNotMountain && Terrain == ETerrainType::Desert && Elevation == EElevationType::Flat;
		case ELandmarkSite::Desert:        return bLandNotMountain && Terrain == ETerrainType::Desert;
		case ELandmarkSite::Hills:         return bLandNotMountain && Elevation == EElevationType::Hills;
		case ELandmarkSite::Flat:          return bLandNotMountain && Elevation == EElevationType::Flat;
		case ELandmarkSite::AnyLand:
		case ELandmarkSite::CoastalLand:
		case ELandmarkSite::WaterfrontLand:
		case ELandmarkSite::NearForest:
		case ELandmarkSite::NearMountain:
			return bLandNotMountain;
		case ELandmarkSite::Mountains:
			return bLand && Elevation == EElevationType::Mountains && Feature == EFeatureType::None;
		case ELandmarkSite::FlatDesertOrPlains:
			return bLandNotMountain && Elevation == EElevationType::Flat
				&& (Terrain == ETerrainType::Desert || Terrain == ETerrainType::Plains);
		case ELandmarkSite::PlainsOrGrassland:
			return bLandNotMountain && (Terrain == ETerrainType::Plains || Terrain == ETerrainType::Grassland);
		case ELandmarkSite::Rainforest:
			return bLandNotMountain && Feature == EFeatureType::Rainforest;
		case ELandmarkSite::Volcano:
			// 第一格是火山，其余是与它相连的山脉
			return bAnchor
				? Feature == EFeatureType::Volcano
				: (bLand && Elevation == EElevationType::Mountains && Feature == EFeatureType::None);
		default:
			return false;
		}
	}

	/** 整块的条件：临海 / 临水 / 森林旁 / 山脉旁 —— 至少一格挨着 */
	bool GroupFitsSite(const FMapGenContext& Context, const FHexGrid& Grid,
		const TArray<int32>& Shape, ELandmarkSite Site)
	{
		if (Site != ELandmarkSite::CoastalLand && Site != ELandmarkSite::WaterfrontLand
			&& Site != ELandmarkSite::NearForest && Site != ELandmarkSite::NearMountain)
		{
			return true;
		}
		TArray<int32> Neighbors;
		for (int32 Index : Shape)
		{
			Grid.GetNeighbors(Index, Neighbors);
			for (int32 Near : Neighbors)
			{
				if (Shape.Contains(Near)) { continue; }
				const ETerrainType T = Context.HexTerrain[Near];
				const bool bSea = T == ETerrainType::Coast || T == ETerrainType::Ocean;
				switch (Site)
				{
				case ELandmarkSite::CoastalLand:    if (bSea) { return true; } break;
				case ELandmarkSite::WaterfrontLand: if (bSea || T == ETerrainType::Lake) { return true; } break;
				case ELandmarkSite::NearForest:     if (Context.HexFeature[Near] == EFeatureType::Forest) { return true; } break;
				case ELandmarkSite::NearMountain:   if (Context.HexElevation[Near] == EElevationType::Mountains) { return true; } break;
				default: break;
				}
			}
		}
		return false;
	}

	/** 就地改：把一格改成合这种神迹条件的地形、起伏、地貌（只改这三样，湖另外清高度层与坡） */
	void CarveTileToSite(FMapGenContext& Context, ELandmarkSite Site, int32 I, bool bAnchor)
	{
		switch (Site)
		{
		case ELandmarkSite::FlatGrassland: Context.HexTerrain[I] = ETerrainType::Grassland; Context.HexElevation[I] = EElevationType::Flat; Context.HexFeature[I] = EFeatureType::None; break;
		case ELandmarkSite::FlatDesert:    Context.HexTerrain[I] = ETerrainType::Desert; Context.HexElevation[I] = EElevationType::Flat; Context.HexFeature[I] = EFeatureType::None; break;
		case ELandmarkSite::Desert:        Context.HexTerrain[I] = ETerrainType::Desert; if (Context.HexElevation[I] == EElevationType::Mountains) { Context.HexElevation[I] = EElevationType::Hills; } Context.HexFeature[I] = EFeatureType::None; break;
		case ELandmarkSite::Hills:         Context.HexElevation[I] = EElevationType::Hills; break;
		case ELandmarkSite::Flat:          Context.HexElevation[I] = EElevationType::Flat; break;
		case ELandmarkSite::FlatDesertOrPlains: Context.HexTerrain[I] = ETerrainType::Plains; Context.HexElevation[I] = EElevationType::Flat; Context.HexFeature[I] = EFeatureType::None; break;
		case ELandmarkSite::PlainsOrGrassland:  Context.HexTerrain[I] = ETerrainType::Plains; if (Context.HexElevation[I] == EElevationType::Mountains) { Context.HexElevation[I] = EElevationType::Hills; } break;
		case ELandmarkSite::Rainforest:    if (Context.HexTerrain[I] != ETerrainType::Plains) { Context.HexTerrain[I] = ETerrainType::Grassland; } if (Context.HexElevation[I] == EElevationType::Mountains) { Context.HexElevation[I] = EElevationType::Hills; } Context.HexFeature[I] = EFeatureType::Rainforest; break;
		case ELandmarkSite::Mountains:     Context.HexElevation[I] = EElevationType::Mountains; Context.HexFeature[I] = EFeatureType::None; break;
		case ELandmarkSite::Volcano:       Context.HexElevation[I] = EElevationType::Mountains; Context.HexFeature[I] = bAnchor ? EFeatureType::Volcano : EFeatureType::None; break;
		case ELandmarkSite::Lake:
			Context.HexTerrain[I] = ETerrainType::Lake; Context.HexElevation[I] = EElevationType::Flat; Context.HexFeature[I] = EFeatureType::None;
			if (Context.HexTerrace.IsValidIndex(I)) { Context.HexTerrace[I].Tier = -1; Context.HexTerrace[I].SlopeDir = FTileTerrace::NoSlope; }
			break;
		default:                           if (Context.HexElevation[I] == EElevationType::Mountains) { Context.HexElevation[I] = EElevationType::Hills; } break;   // 任意陆地、临森林 / 山脉：只要不是山
		}
	}

	/** 神迹投放各步共用的状态 */
	struct FLandmarkPlacer
	{
		FMapGenContext& Context;
		const FMapGenParams& Params;
		const FHexGrid& Grid;
		FRandomStream& Stream;
		const TArray<FLandmarkDef>& Defs;
		int32 HexCount = 0;
		TArray<bool> Used;
		TArray<bool> ContinentCovered;
		TArray<int32> Neighbors;   // GrowShape 与就地改复用的缓冲

		/** 和已放的每座神迹都隔开 LandmarkMinDistance */
		bool IsFarEnough(const TArray<int32>& Shape) const
		{
			for (const TArray<int32>& Placed : Context.LandmarkShapes)
			{
				for (int32 A : Placed)
				{
					for (int32 B : Shape)
					{
						if (Grid.GetDistance(A, B) < Params.LandmarkMinDistance) { return false; }
					}
				}
			}
			return true;
		}

		/** 从锚点往外长一片：广度优先，按邻居顺序取 —— 确定性 */
		bool GrowShape(int32 Anchor, const FLandmarkDef& Def, TArray<int32>& OutShape)
		{
			OutShape.Reset();
			OutShape.Add(Anchor);
			for (int32 Cursor = 0; Cursor < OutShape.Num() && OutShape.Num() < Def.TileCount; ++Cursor)
			{
				Grid.GetNeighbors(OutShape[Cursor], Neighbors);
				for (int32 Near : Neighbors)
				{
					if (OutShape.Num() >= Def.TileCount) { break; }
					if (Used[Near] || OutShape.Contains(Near)) { continue; }
					if (TileFitsSite(Context, Near, Def.Site, false)) { OutShape.Add(Near); }
				}
			}
			return OutShape.Num() == Def.TileCount && GroupFitsSite(Context, Grid, OutShape, Def.Site);
		}

		bool IsUncoveredBigContinent(int32 Index) const
		{
			const int32 C = Context.HexContinentId[Index];
			return C != INDEX_NONE && Context.ContinentSizes.IsValidIndex(C)
				&& Context.ContinentSizes[C] >= Params.LandmarkContinentMinSize && !ContinentCovered[C];
		}

		/** 记下放好的一片：占格、清资源、标大陆已有神迹、写进 Context */
		void CommitShape(const TArray<int32>& Shape, int32 DefIndex)
		{
			for (int32 Index : Shape)
			{
				Used[Index] = true;
				Context.HexResource[Index] = INDEX_NONE;   // ⚠️ 资源 pass 在前，神迹格上的资源清掉
				const int32 C = Context.HexContinentId[Index];
				if (C != INDEX_NONE && ContinentCovered.IsValidIndex(C)) { ContinentCovered[C] = true; }
			}
			Context.LandmarkTiles.Add(Shape[0]);
			Context.LandmarkDefIndices.Add(DefIndex);
			Context.LandmarkShapes.Add(Shape);
		}

		/** 按条件找一片放下（锚点洗牌抽随机数）；放下返回 true */
		bool TryPlace(int32 DefIndex)
		{
			const FLandmarkDef& Def = Defs[DefIndex];

			TArray<int32> Anchors;
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				if (!Used[Index] && TileFitsSite(Context, Index, Def.Site, true)) { Anchors.Add(Index); }
			}
			for (int32 i = Anchors.Num() - 1; i > 0; --i)
			{
				Swap(Anchors[i], Anchors[Stream.RandRange(0, i)]);
			}
			// 每块够大的大陆至少一个：还没有神迹的大陆上的锚点排前面（稳定排序，保留随机次序）
			Anchors.StableSort([&](int32 A, int32 B)
			{
				return IsUncoveredBigContinent(A) && !IsUncoveredBigContinent(B);
			});

			TArray<int32> Shape;
			const int32 Tries = FMath::Min(Anchors.Num(), Params.LandmarkPlacementAttempts);
			for (int32 t = 0; t < Tries; ++t)
			{
				if (GrowShape(Anchors[t], Def, Shape) && IsFarEnough(Shape))
				{
					CommitShape(Shape, DefIndex);
					return true;
				}
				++Context.LandmarkPlacementRetries;
			}
			return false;
		}

		/** 就地改的候选格：没被占、陆地、不是湖、没有河；挖湖还要不是山、四周都是陆地 */
		bool IsCarveFree(int32 I, bool bLake) const
		{
			if (Used[I] || !Context.IsHexLand(I) || Context.HexTerrain[I] == ETerrainType::Lake || (Context.HexRiverEdges.IsValidIndex(I) && Context.HexRiverEdges[I] != 0)) { return false; }
			if (!bLake) { return true; }
			if (Context.HexElevation[I] == EElevationType::Mountains) { return false; }
			TArray<int32> Around;
			Grid.GetNeighbors(I, Around);
			for (int32 N : Around) { if (!Context.IsHexLand(N)) { return false; } }
			return true;
		}

		/** 就地改：在离别的神迹够远的陆地上找要改的格最少的一片（锚点洗牌抽随机数）；返回要改几格，找不到时 OutBest 为空 */
		int32 FindCarveShape(const FLandmarkDef& Def, bool bLake, TArray<int32>& OutBest)
		{
			TArray<int32> Anchors;
			for (int32 Index = 0; Index < HexCount; ++Index) { if (IsCarveFree(Index, bLake)) { Anchors.Add(Index); } }
			for (int32 i = Anchors.Num() - 1; i > 0; --i) { Swap(Anchors[i], Anchors[Stream.RandRange(0, i)]); }
			TArray<int32> Shape;
			int32 BestCost = MAX_int32;
			const int32 Tries = FMath::Min(Anchors.Num(), Params.LandmarkPlacementAttempts);
			for (int32 t = 0; t < Tries; ++t)
			{
				Shape.Reset();
				Shape.Add(Anchors[t]);
				for (int32 Cursor = 0; Cursor < Shape.Num() && Shape.Num() < Def.TileCount; ++Cursor)
				{
					Grid.GetNeighbors(Shape[Cursor], Neighbors);
					for (int32 Near : Neighbors) { if (Shape.Num() < Def.TileCount && IsCarveFree(Near, bLake) && !Shape.Contains(Near)) { Shape.Add(Near); } }
				}
				if (Shape.Num() != Def.TileCount || !IsFarEnough(Shape)) { continue; }
				if ((Def.Site == ELandmarkSite::CoastalLand || Def.Site == ELandmarkSite::WaterfrontLand) && !GroupFitsSite(Context, Grid, Shape, Def.Site)) { continue; }   // 临水改不出来
				int32 Cost = 0;
				for (int32 i = 0; i < Shape.Num(); ++i) { Cost += TileFitsSite(Context, Shape[i], Def.Site, i == 0) ? 0 : 1; }
				if (Cost < BestCost) { BestCost = Cost; OutBest = Shape; if (Cost == 0) { break; } }
			}
			return BestCost;
		}

		/** 临森林 / 临山脉改不出来时：把一个邻格改成森林 / 山 */
		void CarveGroupNeighbor(const FLandmarkDef& Def, const TArray<int32>& Best, bool bLake)
		{
			for (int32 Index : Best)
			{
				Grid.GetNeighbors(Index, Neighbors);
				const int32* Near = Neighbors.FindByPredicate([&](int32 N) { return IsCarveFree(N, bLake) && !Best.Contains(N); });
				if (!Near) { continue; }
				if (Def.Site == ELandmarkSite::NearForest) { Context.HexFeature[*Near] = EFeatureType::Forest; if (Context.HexElevation[*Near] == EElevationType::Mountains) { Context.HexElevation[*Near] = EElevationType::Hills; } }
				if (Def.Site == ELandmarkSite::NearMountain) { Context.HexElevation[*Near] = EElevationType::Mountains; Context.HexFeature[*Near] = EFeatureType::None; }
				break;
			}
		}

		/**
		 * 就地改出来：陆地上的神迹找不到合条件的一片时，在离别的神迹够远的陆地上长一片，把不合条件的格改成合条件的
		 * （只改地形、起伏、地貌，湖另外清高度层与坡，不动河；水上的神迹——海岸、大洋——不改，放不下就算了，日志里看得到；湖在内陆平地上挖）
		 */
		bool TryCarve(int32 DefIndex)
		{
			const FLandmarkDef& Def = Defs[DefIndex];
			if (Def.Site == ELandmarkSite::Coast || Def.Site == ELandmarkSite::Ocean) { return false; }
			const bool bLake = Def.Site == ELandmarkSite::Lake;   // 湖：在内陆平地上挖一个小湖（四周都是陆地、没有河、不是山）
			TArray<int32> Best;
			const int32 BestCost = FindCarveShape(Def, bLake, Best);
			if (Best.Num() == 0) { return false; }
			for (int32 i = 0; i < Best.Num(); ++i)
			{
				const int32 I = Best[i];
				if (TileFitsSite(Context, I, Def.Site, i == 0)) { continue; }
				CarveTileToSite(Context, Def.Site, I, i == 0);
			}
			if (!GroupFitsSite(Context, Grid, Best, Def.Site))   // 临森林 / 临山脉：把一个邻格改成森林 / 山
			{
				CarveGroupNeighbor(Def, Best, bLake);
			}
			CommitShape(Best, DefIndex);
			++Context.LandmarkCarved;
			Context.LandmarkCarvedTiles += BestCost;
			return true;
		}
	};

	/**
	 * 术式分配：中立池换算好的构筑术式（`NeutralSkills.csv`），按神迹表 `Reward`：启示、灾厄、庇护 16 座各留 1 条 S，丰饶、余辉 16 座各留 2 条 A；
	 *   探完神迹的文明直接会；没留给神迹的进研究（A 18 条、S 4 条），留给神迹的研究得不到（`XWSkillResearch::GetCandidates`）
	 */
	void AssignLandmarkRewards(FMapGenContext& Context, const TArray<FLandmarkDef>& Defs, FRandomStream& Stream)
	{
		auto Shuffled = [&Stream](ESkillGrade Grade)
		{
			TArray<const FNeutralSkillDef*> Converted;
			XWNeutralSkills::GetConverted(Grade, Converted);   // 表序 —— 确定性
			TArray<FName> Pool;
			for (const FNeutralSkillDef* Def : Converted) { Pool.Add(Def->Id); }
			for (int32 i = Pool.Num() - 1; i > 0; --i) { Swap(Pool[i], Pool[Stream.RandRange(0, i)]); }
			return Pool;
		};
		const TArray<FName> APool = Shuffled(ESkillGrade::A);
		const TArray<FName> SPool = Shuffled(ESkillGrade::S);

		int32 ANext = 0, SNext = 0;
		Context.LandmarkRewards.Reset();
		Context.LandmarkRewards.SetNum(Context.LandmarkDefIndices.Num());
		for (int32 i = 0; i < Context.LandmarkDefIndices.Num(); ++i)
		{
			const FLandmarkDef& Def = Defs[Context.LandmarkDefIndices[i]];
			if (Def.Reward == ELandmarkReward::OneS && SNext < SPool.Num()) { Context.LandmarkRewards[i].Add(SPool[SNext++]); continue; }
			for (int32 k = 0; k < 2 && ANext < APool.Num(); ++k) { Context.LandmarkRewards[i].Add(APool[ANext++]); }   // 两条 A；S 不够也给两条 A
		}
	}
}

void FLandmarkPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexTerrain.Num() != HexCount || Context.HexContinentId.Num() != HexCount)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	Context.LandmarkTiles.Reset();
	Context.LandmarkDefIndices.Reset();
	Context.LandmarkShapes.Reset();
	Context.LandmarkPlacementRetries = 0;
	Context.LandmarkCarved = 0;
	Context.LandmarkCarvedTiles = 0;

	// 神迹表按类逐个放：每个按「放在哪」找一片连着的格子，找不到就就地改出来。
	const TArray<FLandmarkDef>& Defs = XWLandmarks::GetAll();

	FLandmarkPlacer Placer{ Context, Params, Grid, Stream, Defs, HexCount };
	Placer.Used.Init(false, HexCount);
	for (int32 I = 0; I < HexCount; ++I) { if (Context.IsTreeRoot(I)) { Placer.Used[I] = true; } }   // 树根上不放神迹
	Placer.ContinentCovered.Init(false, Context.ContinentSizes.Num());

	// 放置要求最苛刻的类先放（火山 / 大洋 / 湖泊），免得好位置先被要求宽松的占掉
	const ELandmarkClass Order[] = {
		ELandmarkClass::Calamity, ELandmarkClass::Sanctuary, ELandmarkClass::Revelation,
		ELandmarkClass::Afterglow, ELandmarkClass::Bounty };

	// 每座神迹至少分 LandmarkLandPerWonder 格陆地：默认图（80 × 52，约 1250 格陆地）够全放；更小的图（场景测试 40 × 26）按比例少放，免得把出生点挤没
	int32 LandTiles = 0;
	for (int32 Index = 0; Index < HexCount; ++Index) { LandTiles += Context.IsHexLand(Index) ? 1 : 0; }
	const int32 Placeable = XWLandmarks::CountPlaceable();   // 「坠落」那几行建图不放
	const float WonderShare = Placeable > 0 ? FMath::Clamp(static_cast<float>(LandTiles) / FMath::Max(1, Params.LandmarkLandPerWonder) / Placeable, 0.0f, 1.0f) : 0.0f;

	for (ELandmarkClass Class : Order)
	{
		TArray<int32> Pool;
		for (int32 i = 0; i < Defs.Num(); ++i)
		{
			if (Defs[i].Class == Class && Defs[i].Site != ELandmarkSite::Fallen) { Pool.Add(i); }
		}
		for (int32 i = Pool.Num() - 1; i > 0; --i)
		{
			Swap(Pool[i], Pool[Stream.RandRange(0, i)]);
		}
		// 每张图神迹全放（陆地不够的小图按 WonderShare 少放）；按条件找不到地方的就地改出来
		const int32 Quota = WonderShare >= 1.0f ? Pool.Num() : FMath::Max(1, FMath::RoundToInt(Pool.Num() * WonderShare));
		int32 Placed = 0;
		for (int32 DefIndex : Pool)
		{
			if (Placed >= Quota) { break; }
			if (Placer.TryPlace(DefIndex) || Placer.TryCarve(DefIndex)) { ++Placed; }
			else { UE_LOG(LogXWCore, Log, TEXT("[XW.MapGen] Landmark not placed: %s"), *Defs[DefIndex].Id.ToString()); }
		}
	}

	// -----------------------------------------------------------------
	// 术式分配
	// -----------------------------------------------------------------
	AssignLandmarkRewards(Context, Defs, Stream);
}


// ===========================================================================
// Pass 11b —— 内容兜底：资源每种至少几处
// ===========================================================================

void FContentGuaranteePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	Context.ResourceTopUps = 0;
	Context.ResourceCarvedTiles = 0;
	if (Context.HexTerrain.Num() != HexCount || Context.HexResource.Num() != HexCount) { return; }
	const TArray<FResourceDefinition>& Definitions = XWPlaceholderResources::Get();
	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	TArray<bool> Landmark;
	Landmark.Init(false, HexCount);
	for (const TArray<int32>& Shape : Context.LandmarkShapes) { for (int32 I : Shape) { if (Landmark.IsValidIndex(I)) { Landmark[I] = true; } } }
	auto Blocked = [&Context](int32 I)
	{
		const EFeatureType F = Context.HexFeature[I];   // 同资源投放：冰、火山、火山土、地热裂缝上不放
		return F == EFeatureType::Ice || F == EFeatureType::Volcano || F == EFeatureType::VolcanicSoil || F == EFeatureType::GeothermalFissure || Context.IsTreeRoot(I);   // 树根也不放
	};
	auto Free = [&](int32 I) { return Context.HexResource[I] == INDEX_NONE && !Landmark[I] && !Blocked(I); };

	TArray<int32> Count;
	Count.Init(0, Definitions.Num());
	for (int32 I = 0; I < HexCount; ++I) { if (Definitions.IsValidIndex(Context.HexResource[I])) { ++Count[Context.HexResource[I]]; } }

	TArray<int32> Candidates;
	for (int32 DefIndex = 0; DefIndex < Definitions.Num(); ++DefIndex)
	{
		const FResourceDefinition& Def = Definitions[DefIndex];
		const int32 Min = Def.Class == EResourceClass::Luxury ? Params.GuaranteeLuxuryMin
			: Def.Class == EResourceClass::Strategic ? Params.GuaranteeStrategicMin
			: Def.Class == EResourceClass::Bonus ? Params.GuaranteeBonusMin : 0;   // 安抚物不上地图
		if (Count[DefIndex] >= Min || Def.Weight <= 0.0f) { continue; }   // 权重 0 = 退役（石油、铝、铀），不保底补

		// 先在合条件的空格上补（水陆分流同资源投放）
		Candidates.Reset();
		for (int32 I = 0; I < HexCount; ++I)
		{
			const bool bWater = !Context.IsHexLand(I);
			if (!Free(I) || (bWater && !Def.AllowsWater())) { continue; }
			if (Def.Matches(Context.HexTerrain[I], Context.HexFeature[I], Context.HexElevation[I])) { Candidates.Add(I); }
		}
		for (int32 i = Candidates.Num() - 1; i > 0; --i) { Swap(Candidates[i], Candidates[Stream.RandRange(0, i)]); }
		for (int32 I : Candidates)
		{
			if (Count[DefIndex] >= Min) { break; }
			Context.HexResource[I] = DefIndex;
			++Count[DefIndex];
			++Context.ResourceTopUps;
		}
		if (Count[DefIndex] >= Min) { continue; }

		// 还不够：在陆地上挑空格，改成它的第一条放置条件（只改地形、起伏、地貌；水上的资源不改）
		const FResourcePlacement* Want = Def.Placements.Num() > 0 ? &Def.Placements[0] : nullptr;
		if (Want && (Want->Terrain == ETerrainType::Coast || Want->Terrain == ETerrainType::Ocean || Want->Terrain == ETerrainType::Lake || Want->Feature == EFeatureType::Reef)) { continue; }
		Candidates.Reset();
		for (int32 I = 0; I < HexCount; ++I)
		{
			if (Free(I) && Context.IsHexLand(I) && Context.HexTerrain[I] != ETerrainType::Lake && Context.HexElevation[I] != EElevationType::Mountains) { Candidates.Add(I); }
		}
		for (int32 i = Candidates.Num() - 1; i > 0; --i) { Swap(Candidates[i], Candidates[Stream.RandRange(0, i)]); }
		for (int32 I : Candidates)
		{
			if (Count[DefIndex] >= Min) { break; }
			if (Want)
			{
				if (Want->Terrain != ETerrainType::Num) { Context.HexTerrain[I] = Want->Terrain; }
				if (Want->Elevation != EElevationType::Num) { Context.HexElevation[I] = Want->Elevation; }
				Context.HexFeature[I] = Want->Feature;
			}
			else
			{
				if (Def.AllowedTerrains.Num() > 0) { Context.HexTerrain[I] = Def.AllowedTerrains[0]; }
				if (Def.AllowedElevations.Num() > 0) { Context.HexElevation[I] = Def.AllowedElevations[0]; }
				if (Def.AllowedFeatures.Num() > 0) { Context.HexFeature[I] = Def.AllowedFeatures[0]; }
			}
			if (!Def.Matches(Context.HexTerrain[I], Context.HexFeature[I], Context.HexElevation[I])) { continue; }
			Context.HexResource[I] = DefIndex;
			++Count[DefIndex];
			++Context.ResourceTopUps;
			++Context.ResourceCarvedTiles;
		}
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.MapGen] Content guarantee: landmarks %d placed (%d carved, %d tiles changed) | resources topped up %d (%d tiles changed)"),
		Context.LandmarkTiles.Num(), Context.LandmarkCarved, Context.LandmarkCarvedTiles, Context.ResourceTopUps, Context.ResourceCarvedTiles);
}

// ===========================================================================
// Pass 12 —— 起始点
// ===========================================================================

namespace
{
	/** 起始点评分用的粮食代理值 */
	float StartFoodValue(ETerrainType Terrain, EFeatureType Feature)
	{
		float Value = 0.0f;
		switch (Terrain)
		{
		case ETerrainType::Grassland: Value = 3.0f; break;
		case ETerrainType::Plains:    Value = 2.0f; break;
		case ETerrainType::Coast:     Value = 1.5f; break;
		case ETerrainType::Lake:      Value = 2.0f; break;
		case ETerrainType::Tundra:    Value = 0.8f; break;
		case ETerrainType::Desert:    Value = 0.2f; break;
		case ETerrainType::Snow:      Value = 0.0f; break;
		default:                      Value = 0.3f; break;
		}
		if (Feature == EFeatureType::Floodplains) { Value += 1.5f; }
		if (Feature == EFeatureType::Oasis)       { Value += 2.0f; }
		if (Feature == EFeatureType::Rainforest)  { Value -= 0.5f; }
		return FMath::Max(0.0f, Value);
	}

	/** 起始点评分用的生产力代理值 */
	float StartProductionValue(EElevationType Elevation, EFeatureType Feature)
	{
		float Value = 0.5f;
		if (Elevation == EElevationType::Hills)     { Value += 1.5f; }
		if (Elevation == EElevationType::Mountains) { Value = 0.0f; }   // 山不可工作
		if (Feature == EFeatureType::Forest)        { Value += 1.0f; }
		if (Feature == EFeatureType::Rainforest)    { Value += 0.5f; }
		return Value;
	}

	/** ① 每个能建城的陆地格按 3 环工作范围打分，写进 HexStartScore */
	void ScoreStartTiles(FMapGenContext& Context, const FHexGrid& Grid)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexCount = Context.GetHexTileCount();

		TArray<int32> Workable;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			// 起始点本身必须是能建城的陆地
			if (!Context.IsHexLand(Index)
				|| Context.HexElevation[Index] == EElevationType::Mountains
				|| (Context.HexTerrace.IsValidIndex(Index) && Context.HexTerrace[Index].bStranded)   // 孤台按山处理
				|| Context.HexTerrain[Index] == ETerrainType::Lake
				|| Context.HexTerrain[Index] == ETerrainType::Snow)
			{
				continue;
			}

			Grid.GetSpiral(Index, 3, Workable);

			float Food = 0.0f;
			float Production = 0.0f;
			float Resources = 0.0f;

			for (int32 TileIndex : Workable)
			{
				Food += StartFoodValue(Context.HexTerrain[TileIndex], Context.HexFeature[TileIndex]);
				Production += StartProductionValue(
					Context.HexElevation[TileIndex], Context.HexFeature[TileIndex]);
				if (Context.HexResource.IsValidIndex(TileIndex)
					&& Context.HexResource[TileIndex] != INDEX_NONE)
				{
					Resources += 1.0f;
				}
			}

			// 淡水：临河、临湖。权重给得高 —— 文明6 里淡水直接决定城市住房上限，
			// 是早期建城选址的头号考量。
			float FreshWater = 0.0f;
			if (Context.HexRiverEdges.IsValidIndex(Index) && Context.HexRiverEdges[Index] != 0)
			{
				FreshWater = 1.0f;
			}
			else
			{
				TArray<int32> Neighbors;
				Grid.GetNeighbors(Index, Neighbors);
				for (int32 Neighbor : Neighbors)
				{
					if (Context.HexTerrain[Neighbor] == ETerrainType::Lake)
					{
						FreshWater = 1.0f;
						break;
					}
				}
			}

			Context.HexStartScore[Index] =
				Food * Params.StartScoreFoodWeight
				+ Production * Params.StartScoreProductionWeight
				+ Resources * Params.StartScoreResourceWeight
				+ FreshWater * Params.StartScoreFreshWaterWeight;

			// 尽量避开走不出去的高地（不是排除：候选不够时照样能挑到）
			if (Context.HexWalkMainPiece.IsValidIndex(Index) && Context.HexWalkMainPiece[Index] == 0)
			{
				Context.HexStartScore[Index] *= Params.StartScoreSeparatePieceFactor;
			}
		}
	}

	/**
	 * ② 候选收窄到评分的优质窄带（上下都封口），带内按评分降序；AllCandidates 留一份未收窄的全量候选。
	 *   没有候选时返回 false。
	 */
	bool SelectStartBand(const FMapGenContext& Context, TArray<int32>& Candidates, TArray<int32>& AllCandidates)
	{
		const FMapGenParams& Params = Context.GetParams();
		const int32 HexCount = Context.GetHexTileCount();

		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (Context.HexStartScore[Index] > 0.0f)
			{
				Candidates.Add(Index);
			}
		}
		if (Candidates.Num() == 0)
		{
			return false;
		}

		// 按评分升序排，方便按分位取区间
		Candidates.Sort([&Context](int32 A, int32 B)
		{
			return Context.HexStartScore[A] < Context.HexStartScore[B];
		});

		// 取一条**上下都封口**的窄带。
		// 上限封口是关键：不封的话贪心会让第一个文明拿走全图最好的格，
		// 最后一个只剩区间底部的，评分能差出近一倍。
		const int32 CandidateCount = Candidates.Num();
		int32 LowIndex = FMath::Clamp(
			FMath::FloorToInt(Params.StartCandidateMinPercentile * CandidateCount),
			0, CandidateCount - 1);
		int32 HighIndex = FMath::Clamp(
			FMath::CeilToInt(Params.StartCandidateMaxPercentile * CandidateCount),
			0, CandidateCount);

		// 区间至少要装得下所有文明，否则往下放宽
		while (HighIndex - LowIndex < Params.CivilizationCount && LowIndex > 0)
		{
			LowIndex = FMath::Max(0, LowIndex - Params.CivilizationCount);
		}

		TArray<int32> Band;
		Band.Reserve(HighIndex - LowIndex);
		for (int32 i = LowIndex; i < HighIndex; ++i)
		{
			Band.Add(Candidates[i]);
		}

		// 带内再按评分降序，优先取带内较好的位置
		Band.Sort([&Context](int32 A, int32 B)
		{
			return Context.HexStartScore[A] > Context.HexStartScore[B];
		});
		// 留一份**未收窄**的全量候选，第 ③ 级兜底要用
		AllCandidates = Candidates;

		Candidates = MoveTemp(Band);
		return true;
	}

	/** ③ 贪心分配：按 Pool 次序挑，间距从 StartMinDistance 每轮减 2，最后一轮间距 1 */
	void GreedyFillStarts(FMapGenContext& Context, const FHexGrid& Grid, const TArray<int32>& Pool)
	{
		const FMapGenParams& Params = Context.GetParams();
		int32 MinDistance = Params.StartMinDistance;

		for (;;)
		{
			for (int32 TileIndex : Pool)
			{
				if (Context.StartPositions.Num() >= Params.CivilizationCount)
				{
					return;
				}
				if (Context.StartPositions.Contains(TileIndex))
				{
					continue;
				}

				bool bFarEnough = true;
				for (int32 Existing : Context.StartPositions)
				{
					if (Grid.GetDistance(TileIndex, Existing) < MinDistance)
					{
						bFarEnough = false;
						break;
					}
				}
				if (bFarEnough)
				{
					Context.StartPositions.Add(TileIndex);
				}
			}

			if (Context.StartPositions.Num() >= Params.CivilizationCount)
			{
				return;
			}

			// ⚠️ 间距 1 那一轮**必须真的跑过**再退出：
			//    判断放在 while 条件上的话，减到 1 就直接退出，最宽松的那一轮永远不跑。
			if (MinDistance <= 1)
			{
				return;
			}
			MinDistance = FMath::Max(1, MinDistance - 2);
		}
	}
}

void FStartPositionPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexTerrain.Num() != HexCount)
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

	Context.HexStartScore.Reset();
	Context.HexStartScore.Init(0.0f, HexCount);
	Context.StartPositions.Reset();

	// -----------------------------------------------------------------
	// ① 评分：以 3 环工作范围（37 格）为单位
	// -----------------------------------------------------------------
	// 用地形品质做代理指标（粮食、生产力、资源、淡水），不读产出系统。
	// -----------------------------------------------------------------
	ScoreStartTiles(Context, Grid);

	// -----------------------------------------------------------------
	// ② 挑选：只从优质区间里挑，再贪心保证间距
	// -----------------------------------------------------------------
	// 「纯公平」不是事后改地形补偿弱起始点，而是把候选限制在优质区间内，
	// 各起始点的评分自然接近，且不会在地图上留下人工痕迹。
	// -----------------------------------------------------------------
	TArray<int32> Candidates;
	TArray<int32> AllCandidates;
	if (!SelectStartBand(Context, Candidates, AllCandidates))
	{
		return;
	}


	// -----------------------------------------------------------------
	// ③ 贪心分配 —— 硬保证：每个文明都必须拿到起始点
	// -----------------------------------------------------------------
	// 分三级放宽，前一级不够才用后一级：
	//   ① 优质窄带内，间距 = StartMinDistance
	//   ② 同一窄带，间距逐步放宽到 1
	//   ③ 放开窄带，退到**全部合法格**，间距再走一遍
	//
	// 第 ③ 级的取舍：保证每个文明都有起始点，起始点的分数要求可以降低。
	//    公平让位于「开得了局」—— 一个文明没有起始点，这一局根本跑不起来。
	//
	// 走到这里还不够，就是**参数本身不合理**（文明数超过地图容量）。
	//    那种情况**不在这里静默吞掉**，由 FWorldGenResult::Validate() 显式报出。
	// -----------------------------------------------------------------
	GreedyFillStarts(Context, Grid, Candidates);

	if (Context.StartPositions.Num() < Params.CivilizationCount)
	{
		AllCandidates.Sort([&Context](int32 A, int32 B)
		{
			return Context.HexStartScore[A] > Context.HexStartScore[B];
		});
		GreedyFillStarts(Context, Grid, AllCandidates);
	}
}

// ===========================================================================
// Pass 13 —— 语义地标
// ===========================================================================

void FSemanticTagPass::Execute(FMapGenContext& Context)
{
	Context.SemanticTags.Reset();

	for (const FSemanticRule& Rule : XWSemanticRules::GetDefaultRules())
	{
		if (Rule.Evaluate)
		{
			Rule.Evaluate(Context, Context.SemanticTags);
		}
	}
}
