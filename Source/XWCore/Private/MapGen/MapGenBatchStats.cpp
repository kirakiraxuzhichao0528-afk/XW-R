// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenBatchStats.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"
#include "World/LandmarkTypes.h"
#include "World/ResourceTypes.h"

namespace
{
	/** 逐格：群系、起伏、水文、资源；返回这张图的陆地格数 */
	int32 AccumulateTiles(const FMapGenContext& Context, int32 HexCount, FMapGenBatchStats& S)
	{
		int32 LandThisMap = 0;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			const ETerrainType Terrain = Context.HexTerrain[Index];
			S.TerrainCells[static_cast<int32>(Terrain)] += 1;

			if (Context.HexFeature.IsValidIndex(Index))
			{
				S.FeatureCells[static_cast<int32>(Context.HexFeature[Index])] += 1;
			}

			if (Context.IsHexLand(Index))
			{
				++LandThisMap;

				switch (Context.HexElevation[Index])
				{
				case EElevationType::Hills:     ++S.HillCells; break;
				case EElevationType::Mountains: ++S.MountainCells; break;
				default: break;
				}

				if (Context.HexRiverEdges.IsValidIndex(Index)
					&& Context.HexRiverEdges[Index] != 0)
				{
					++S.LandNextToRiverCells;
				}
			}

			if (Terrain == ETerrainType::Lake)
			{
				++S.LakeCells;
			}

			if (Context.HexRiverEdges.IsValidIndex(Index))
			{
				S.RiverEdgeHalves += FMath::CountBits(Context.HexRiverEdges[Index]);
			}

			if (Context.HexResource.IsValidIndex(Index)
				&& Context.HexResource[Index] != INDEX_NONE)
			{
				++S.ResourceCells;
			}
		}
		return LandThisMap;
	}

	/** 河边落差：每条边只数一次 */
	void AccumulateRiverBanks(const FMapGenContext& Context, const FHexGrid& Grid, int32 HexCount, FMapGenBatchStats& S)
	{
		if (Context.HexRiverEdges.Num() == HexCount && Context.HexTerrace.Num() == HexCount)
		{
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				if (!Context.IsHexLand(Index)) { continue; }
				if (Context.HexTerrace[Index].bStranded) { ++S.StrandedTiles; }
				for (int32 D = 0; D < HexDirectionCount; ++D)
				{
					if ((Context.HexRiverEdges[Index] & (1u << D)) == 0) { continue; }
					const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
					if (Nb == INDEX_NONE || Nb < Index || !Context.IsHexLand(Nb)) { continue; }
					++S.RiverBankEdges;
					if (Context.HexTerrace[Index].Tier != Context.HexTerrace[Nb].Tier) { ++S.RiverTierCliffEdges; }
					else if (Context.HexElevation[Index] != Context.HexElevation[Nb]) { ++S.RiverReliefWallEdges; }
				}
			}
			S.RiverValleyLowered += Context.RiverValleyLowered;
		}
	}

	/** 神迹约束：每块够大的大陆至少一处（数量由神迹表定） */
	void AccumulateLandmarks(const FMapGenContext& Context, const FMapGenParams& Params, FMapGenBatchStats& S)
	{
		S.LandmarkTotal += Context.LandmarkTiles.Num();
		S.LandmarkRetryTotal += Context.LandmarkPlacementRetries;
		S.LandmarkRetryMax = FMath::Max(S.LandmarkRetryMax, Context.LandmarkPlacementRetries);

		{
			bool bOk = Context.LandmarkTiles.Num() > 0;

			if (bOk)
			{
				TMap<int32, int32> PerContinent;
				for (int32 TileIndex : Context.LandmarkTiles)
				{
					if (Context.HexContinentId.IsValidIndex(TileIndex))
					{
						const int32 ContinentId = Context.HexContinentId[TileIndex];
						if (ContinentId != INDEX_NONE)
						{
							PerContinent.FindOrAdd(ContinentId) += 1;
						}
					}
				}

				for (int32 ContinentId = 0;
					ContinentId < Context.ContinentSizes.Num() && bOk; ++ContinentId)
				{
					if (Context.ContinentSizes[ContinentId] < Params.LandmarkContinentMinSize)
					{
						continue;   // 太小的岛不在约束内
					}
					const int32* Count = PerContinent.Find(ContinentId);
					if (!Count || *Count < 1)
					{
						bOk = false;
					}
				}
			}

			if (bOk)
			{
				++S.LandmarkConstraintOkMaps;
			}
		}
	}

	/** 起始点：数量达标 + 互不重复；并量一次图内评分方差 */
	void AccumulateStarts(const FMapGenContext& Context, const FMapGenParams& Params, int32 HexCount, FMapGenBatchStats& S)
	{
		const TSet<int32> Unique(Context.StartPositions);
		const bool bOk = Context.StartPositions.Num() == Params.CivilizationCount
			&& Unique.Num() == Context.StartPositions.Num();

		if (bOk)
		{
			++S.StartConstraintOkMaps;
		}

		if (Context.StartPositions.Num() > 1
			&& Context.HexStartScore.Num() == HexCount)
		{
			double Mean = 0.0;
			for (int32 TileIndex : Context.StartPositions)
			{
				Mean += Context.HexStartScore[TileIndex];
			}
			Mean /= Context.StartPositions.Num();

			double Variance = 0.0;
			for (int32 TileIndex : Context.StartPositions)
			{
				const double Diff = Context.HexStartScore[TileIndex] - Mean;
				Variance += Diff * Diff;
			}
			S.StartScoreVarianceSum += Variance / Context.StartPositions.Num();
		}
	}

	/** 内容兜底：神迹全放下没有、每种资源够不够下限、就地改了多少 */
	void AccumulateGuarantees(const FMapGenContext& Context, const FMapGenParams& Params, int32 HexCount, int32 LandThisMap, FMapGenBatchStats& S)
	{
		S.MapsAllLandmarks += Context.LandmarkTiles.Num() >= FMath::Min(XWLandmarks::CountPlaceable(), FMath::Max(1, LandThisMap / FMath::Max(1, Params.LandmarkLandPerWonder))) ? 1 : 0;   // 小图按陆地少放，满了就算全放
		const TArray<FResourceDefinition>& Defs = XWPlaceholderResources::Get();
		TArray<int32> Have;
		Have.Init(0, Defs.Num());
		for (int32 Index = 0; Index < HexCount; ++Index) { if (Context.HexResource.IsValidIndex(Index) && Defs.IsValidIndex(Context.HexResource[Index])) { ++Have[Context.HexResource[Index]]; } }
		bool bAll = true;
		for (int32 D = 0; D < Defs.Num() && bAll; ++D)
		{
			const int32 Min = Defs[D].Class == EResourceClass::Luxury ? Params.GuaranteeLuxuryMin : Defs[D].Class == EResourceClass::Strategic ? Params.GuaranteeStrategicMin : Defs[D].Class == EResourceClass::Bonus ? Params.GuaranteeBonusMin : 0;
			bAll = Have[D] >= Min;
		}
		S.MapsAllResources += bAll ? 1 : 0;
		S.LandmarkCarvedTotal += Context.LandmarkCarved;
		S.LandmarkCarvedTileTotal += Context.LandmarkCarvedTiles;
		S.ResourceTopUpTotal += Context.ResourceTopUps;
		S.ResourceCarvedTileTotal += Context.ResourceCarvedTiles;
	}

	/** 地形混合与起伏：城址混合度、最大连片、低地山 */
	void AccumulateTerrainMix(const FMapGenContext& Context, const FHexGrid& Grid, int32 HexCount, int32 LandThisMap, FMapGenBatchStats& S)
	{
		auto IsLandTile = [&Context](int32 I) { return I != INDEX_NONE && Context.IsHexLand(I); };
		const bool bTiers = Context.HexTerrace.Num() == HexCount;
		TArray<int32> Disk;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			const FHexOffset O = Grid.ToOffset(Index);
			if (O.Row % 4 != 0 || O.Col % 4 != 0 || !IsLandTile(Index) || Context.HexElevation[Index] == EElevationType::Mountains) { continue; }
			Disk.Reset();
			Grid.GetSpiral(Index, 2, Disk);
			TSet<int32> Terrains, Combos, Full, Tiers;
			for (int32 T : Disk)
			{
				if (!IsLandTile(T)) { continue; }
				Terrains.Add(static_cast<int32>(Context.HexTerrain[T]));
				Combos.Add(static_cast<int32>(Context.HexTerrain[T]) * 8 + static_cast<int32>(Context.HexElevation[T]));
				Full.Add((static_cast<int32>(Context.HexTerrain[T]) * 8 + static_cast<int32>(Context.HexElevation[T])) * 64 + (Context.HexFeature.IsValidIndex(T) ? static_cast<int32>(Context.HexFeature[T]) : 0));
				if (bTiers && Context.HexElevation[T] != EElevationType::Mountains) { Tiers.Add(Context.HexTerrace[T].Tier); }
			}
			++S.SiteCount;
			S.SiteTerrainKinds += Terrains.Num();
			S.SiteComboKinds += Combos.Num();
			S.SiteFullKinds += Full.Num();
			S.SiteMultiTier += Tiers.Num() >= 2 ? 1 : 0;
		}

		// 连片：同一判据的相邻陆地连成一块，取最大的那块
		auto Largest = [&](TFunctionRef<int32(int32)> KeyOf)   // 键 < 0 = 不算
		{
			TArray<uint8> Seen;
			Seen.Init(0, HexCount);
			int32 Best = 0;
			TArray<int32> Stack;
			for (int32 Start = 0; Start < HexCount; ++Start)
			{
				if (Seen[Start] || !IsLandTile(Start) || KeyOf(Start) < 0) { continue; }
				const int32 Key = KeyOf(Start);
				int32 Size = 0;
				Stack.Reset();
				Stack.Add(Start);
				Seen[Start] = 1;
				while (Stack.Num() > 0)
				{
					const int32 Cur = Stack.Pop(EAllowShrinking::No);
					++Size;
					for (int32 D = 0; D < HexDirectionCount; ++D)
					{
						const int32 Nb = Grid.GetNeighbor(Cur, static_cast<EHexDirection>(D));
						if (IsLandTile(Nb) && !Seen[Nb] && KeyOf(Nb) == Key) { Seen[Nb] = 1; Stack.Add(Nb); }
					}
				}
				Best = FMath::Max(Best, Size);
			}
			return Best;
		};
		if (LandThisMap > 0)
		{
			S.LargestTerrainPatchShare += static_cast<double>(Largest([&Context](int32 I) { return static_cast<int32>(Context.HexTerrain[I]); })) / LandThisMap;
		}
		S.LargestHillPatch += Largest([&Context](int32 I) { return Context.HexElevation[I] == EElevationType::Hills ? 1 : -1; });
		S.LargestMountainPatch += Largest([&Context](int32 I) { return Context.HexElevation[I] == EElevationType::Mountains ? 1 : -1; });
		S.LargestPlain += Largest([&Context](int32 I)
		{
			const ETerrainType T = Context.HexTerrain[I];
			const EFeatureType F = Context.HexFeature.IsValidIndex(I) ? Context.HexFeature[I] : EFeatureType::None;
			const bool bOpen = F != EFeatureType::Forest && F != EFeatureType::Rainforest && F != EFeatureType::Marsh;
			return Context.HexElevation[I] == EElevationType::Flat && bOpen && (T == ETerrainType::Grassland || T == ETerrainType::Plains) ? 1 : -1;
		});

		TArray<float> Heights;
		for (int32 Index = 0; Index < HexCount; ++Index) { if (IsLandTile(Index)) { Heights.Add(Context.HexHeight.IsValidIndex(Index) ? Context.HexHeight[Index] : 0.0f); } }
		if (Heights.Num() > 0 && Context.HexHeight.Num() == HexCount)
		{
			Heights.Sort();
			const float Median = Heights[Heights.Num() / 2];
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				if (IsLandTile(Index) && Context.HexElevation[Index] == EElevationType::Mountains && Context.HexHeight[Index] < Median) { ++S.LowlandMountains; }
			}
		}
	}
}

namespace XWMapGenBatch
{

void Accumulate(const FMapGenContext& Context, double ElapsedMs,
	FMapGenBatchStats& S)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();

	if (S.MapCount == 0)
	{
		S.TargetLandRatio = Params.TargetLandRatio;
	}

	++S.MapCount;
	S.TotalMs += ElapsedMs;
	S.MaxMs = FMath::Max(S.MaxMs, ElapsedMs);

	// ⚠️ 结构不完整就只记一笔，不往下统计 —— 否则脏数据会污染分布
	if (HexCount <= 0 || Context.HexTerrain.Num() != HexCount
		|| Context.HexElevation.Num() != HexCount)
	{
		++S.MalformedMaps;
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);

	// --- 逐格：群系、起伏、水文、资源 ---
	const int32 LandThisMap = AccumulateTiles(Context, HexCount, S);

	S.LandCells += LandThisMap;
	S.TotalCells += HexCount;

	// --- 河边落差：每条边只数一次 ---
	AccumulateRiverBanks(Context, Grid, HexCount, S);

	const float LandRatio = HexCount > 0 ? static_cast<float>(LandThisMap) / static_cast<float>(HexCount) : 0.0f;
	S.LandRatioSum += LandRatio;
	S.LandRatioMin = FMath::Min(S.LandRatioMin, LandRatio);
	S.LandRatioMax = FMath::Max(S.LandRatioMax, LandRatio);

	// --- 神迹约束：每块够大的大陆至少一处（数量由神迹表定）---
	AccumulateLandmarks(Context, Params, S);

	// --- 起始点：数量达标 + 互不重复；并量一次图内评分方差 ---
	AccumulateStarts(Context, Params, HexCount, S);

	// --- 语义地标 ---
	S.SemanticTagTotal += Context.SemanticTags.Num();
	if (Context.SemanticTags.Num() > 0)
	{
		++S.SemanticTagPresentMaps;
	}

	// --- 内容兜底 ---
	AccumulateGuarantees(Context, Params, HexCount, LandThisMap, S);

	// --- 地形混合与起伏 ---
	AccumulateTerrainMix(Context, Grid, HexCount, LandThisMap, S);
}

} // namespace XWMapGenBatch


namespace
{
	double BatchPct(double Part, double Whole)
	{
		return Whole > 0.0 ? 100.0 * Part / Whole : 0.0;
	}

	/** 报告：海陆与起伏 */
	void AppendLandSea(const FMapGenBatchStats& S, FString& Out, double Maps, double Land)
	{
		Out += TEXT("\n--- Land and sea ---\n");
		Out += FString::Printf(
			TEXT("Land ratio   average %.1f%%   min %.1f%%   max %.1f%%   target %.1f%%\n"),
			100.0 * S.LandRatioSum / Maps, 100.0 * S.LandRatioMin, 100.0 * S.LandRatioMax,
			100.0 * S.TargetLandRatio);
		Out += FString::Printf(
			TEXT("Relief       hills %.1f%% of land   mountains %.1f%% of land\n"),
			BatchPct(static_cast<double>(S.HillCells), Land), BatchPct(static_cast<double>(S.MountainCells), Land));
	}

	/** 报告：城址的地形混合、最大连片、低地山 */
	void AppendTerrainMix(const FMapGenBatchStats& S, FString& Out, double Maps)
	{
		if (S.SiteCount > 0)
		{
			Out += TEXT("\n--- Terrain mix (city sites, radius 2) ---\n");
			Out += FString::Printf(
				TEXT("Per site     terrains %.2f   terrain+relief %.2f   terrain+relief+feature %.2f   sites with 2+ tiers %.1f%%   (%lld sites)\n"),
				static_cast<double>(S.SiteTerrainKinds) / S.SiteCount, static_cast<double>(S.SiteComboKinds) / S.SiteCount, static_cast<double>(S.SiteFullKinds) / S.SiteCount, BatchPct(static_cast<double>(S.SiteMultiTier), static_cast<double>(S.SiteCount)), S.SiteCount);
			Out += FString::Printf(
				TEXT("Largest      one terrain %.1f%% of land   hills %.0f tiles   mountains %.0f tiles   open plain %.0f tiles (per map)\n"),
				100.0 * S.LargestTerrainPatchShare / Maps, static_cast<double>(S.LargestHillPatch) / Maps, static_cast<double>(S.LargestMountainPatch) / Maps, static_cast<double>(S.LargestPlain) / Maps);
			Out += FString::Printf(
				TEXT("Lowland mountains %.1f per map (%.1f%% of mountains)\n"),
				static_cast<double>(S.LowlandMountains) / Maps, BatchPct(static_cast<double>(S.LowlandMountains), static_cast<double>(S.MountainCells)));
		}
	}

	/** 报告：各地形占全部格、各地貌占陆地 */
	void AppendTerrainShares(const FMapGenBatchStats& S, FString& Out, double Cells, double Land)
	{
		Out += TEXT("\n--- Terrain (of all tiles) ---\n");
		for (int32 i = 0; i < static_cast<int32>(ETerrainType::Num); ++i)
		{
			if (S.TerrainCells[i] == 0) { continue; }
			Out += FString::Printf(TEXT("  %-8s %5.1f%%\n"),
				GetTerrainId(static_cast<ETerrainType>(i)), BatchPct(static_cast<double>(S.TerrainCells[i]), Cells));
		}

		Out += TEXT("\n--- Features (of land) ---\n");
		for (int32 i = 1; i < static_cast<int32>(EFeatureType::Num); ++i)   // 跳过 None
		{
			if (S.FeatureCells[i] == 0) { continue; }
			Out += FString::Printf(TEXT("  %-10s %5.1f%%\n"),
				GetFeatureId(static_cast<EFeatureType>(i)), BatchPct(static_cast<double>(S.FeatureCells[i]), Land));
		}
	}

	/** 报告：河、湖、河边落差 */
	void AppendWater(const FMapGenBatchStats& S, FString& Out, double Maps, double Land)
	{
		Out += TEXT("\n--- Water ---\n");
		Out += FString::Printf(
			TEXT("River edges  average %.0f per map\n"), (S.RiverEdgeHalves / 2.0) / Maps);
		Out += FString::Printf(
			TEXT("Riverside    %.1f%% of land\n"), BatchPct(static_cast<double>(S.LandNextToRiverCells), Land));
		Out += FString::Printf(
			TEXT("Lakes        average %.1f tiles per map\n"), static_cast<double>(S.LakeCells) / Maps);
		Out += FString::Printf(
			TEXT("River banks  %.0f land-both edges per map   tier cliff %.1f%%   relief wall %.1f%%   valley lowered %.1f tiles per map   stranded %.1f tiles per map\n"),
			static_cast<double>(S.RiverBankEdges) / Maps, BatchPct(static_cast<double>(S.RiverTierCliffEdges), static_cast<double>(S.RiverBankEdges)), BatchPct(static_cast<double>(S.RiverReliefWallEdges), static_cast<double>(S.RiverBankEdges)),
			static_cast<double>(S.RiverValleyLowered) / Maps, static_cast<double>(S.StrandedTiles) / Maps);
	}

	/** 报告：资源、神迹、内容兜底、起始点、语义地标 */
	void AppendContent(const FMapGenBatchStats& S, FString& Out, double Maps, double Land)
	{
		Out += TEXT("\n--- Content ---\n");
		Out += FString::Printf(
			TEXT("Resources    %.1f%% of land   average %.0f per map\n"),
			BatchPct(static_cast<double>(S.ResourceCells), Land), static_cast<double>(S.ResourceCells) / Maps);

		const double LandmarkRate = 100.0 * S.LandmarkConstraintOkMaps / Maps;
		Out += FString::Printf(
			TEXT("Landmarks    hard constraint met %.2f%% (%d / %d)%s\n"),
			LandmarkRate, S.LandmarkConstraintOkMaps, S.MapCount,
			S.LandmarkConstraintOkMaps == S.MapCount ? TEXT("") : TEXT("   (landmark content not designed yet; not a hard failure)"));
		Out += FString::Printf(
			TEXT("             average %.1f per map   retries average %.0f, max %d\n"),
			static_cast<double>(S.LandmarkTotal) / Maps, static_cast<double>(S.LandmarkRetryTotal) / Maps, S.LandmarkRetryMax);

		Out += FString::Printf(
			TEXT("Guarantee    all landmarks %d / %d maps, carved %.1f per map (%.1f tiles changed)   all resources at minimum %d / %d maps, topped up %.1f per map (%.1f tiles changed)\n"),
			S.MapsAllLandmarks, S.MapCount, static_cast<double>(S.LandmarkCarvedTotal) / Maps, static_cast<double>(S.LandmarkCarvedTileTotal) / Maps,
			S.MapsAllResources, S.MapCount, static_cast<double>(S.ResourceTopUpTotal) / Maps, static_cast<double>(S.ResourceCarvedTileTotal) / Maps);

		const double StartRate = 100.0 * S.StartConstraintOkMaps / Maps;
		Out += FString::Printf(
			TEXT("Start points met %.2f%% (%d / %d)%s\n"),
			StartRate, S.StartConstraintOkMaps, S.MapCount,
			S.StartConstraintOkMaps == S.MapCount ? TEXT("   (must be 100%)") : TEXT("   BELOW 100%: this is a bug"));
		Out += FString::Printf(
			TEXT("             score variance within a map average %.1f (lower is fairer)\n"),
			S.StartScoreVarianceSum / Maps);

		Out += FString::Printf(
			TEXT("Semantic tags present %.2f%%   average %.1f per map\n"),
			100.0 * S.SemanticTagPresentMaps / Maps, static_cast<double>(S.SemanticTagTotal) / Maps);
	}
}


FString FMapGenBatchStats::ToReport() const
{
	if (MapCount <= 0)
	{
		return TEXT("No maps were measured.");
	}

	const double Maps = static_cast<double>(MapCount);
	const double Cells = static_cast<double>(FMath::Max<int64>(TotalCells, 1));
	const double Land = static_cast<double>(FMath::Max<int64>(LandCells, 1));

	FString Out;
	Out += FString::Printf(TEXT("=== Map generation batch stats: %d maps ===\n\n"), MapCount);

	Out += FString::Printf(
		TEXT("Time         average %.1f ms   slowest %.1f ms   total %.1f s\n"),
		TotalMs / Maps, MaxMs, TotalMs / 1000.0);

	if (MalformedMaps > 0)
	{
		Out += FString::Printf(
			TEXT("Malformed maps %d (must always be 0)\n"), MalformedMaps);
	}

	AppendLandSea(*this, Out, Maps, Land);
	AppendTerrainMix(*this, Out, Maps);
	AppendTerrainShares(*this, Out, Cells, Land);
	AppendWater(*this, Out, Maps, Land);
	AppendContent(*this, Out, Maps, Land);

	return Out;
}
