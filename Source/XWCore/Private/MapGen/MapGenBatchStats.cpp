// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenBatchStats.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"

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
	int32 LandThisMap = 0;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		const ETerrainType Terrain = Context.HexTerrain[Index];
		S.TerrainCells[(int32)Terrain] += 1;

		if (Context.HexFeature.IsValidIndex(Index))
		{
			S.FeatureCells[(int32)Context.HexFeature[Index]] += 1;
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

	S.LandCells += LandThisMap;
	S.TotalCells += HexCount;

	const float LandRatio = HexCount > 0 ? (float)LandThisMap / (float)HexCount : 0.0f;
	S.LandRatioSum += LandRatio;
	S.LandRatioMin = FMath::Min(S.LandRatioMin, LandRatio);
	S.LandRatioMax = FMath::Max(S.LandRatioMax, LandRatio);

	// --- 神迹硬约束：总数达标 + 每块够大的大陆至少 LandmarkMinPerContinent 个 ---
	S.LandmarkTotal += Context.LandmarkTiles.Num();
	S.LandmarkRetryTotal += Context.LandmarkPlacementRetries;
	S.LandmarkRetryMax = FMath::Max(S.LandmarkRetryMax, Context.LandmarkPlacementRetries);

	{
		bool bOk = Context.LandmarkTiles.Num() >= Params.LandmarkCount;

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
				if (!Count || *Count < Params.LandmarkMinPerContinent)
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

	// --- 起始点：数量达标 + 互不重复；并量一次图内评分方差 ---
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

	// --- 语义地标 ---
	S.SemanticTagTotal += Context.SemanticTags.Num();
	if (Context.SemanticTags.Num() > 0)
	{
		++S.SemanticTagPresentMaps;
	}
}

} // namespace XWMapGenBatch


FString FMapGenBatchStats::ToReport() const
{
	if (MapCount <= 0)
	{
		return TEXT("No maps were measured.");
	}

	const double Maps = (double)MapCount;
	const double Cells = (double)FMath::Max<int64>(TotalCells, 1);
	const double Land = (double)FMath::Max<int64>(LandCells, 1);

	auto Pct = [](double Part, double Whole)
	{
		return Whole > 0.0 ? 100.0 * Part / Whole : 0.0;
	};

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

	Out += TEXT("\n--- Land and sea ---\n");
	Out += FString::Printf(
		TEXT("Land ratio   average %.1f%%   min %.1f%%   max %.1f%%   target %.1f%%\n"),
		100.0 * LandRatioSum / Maps, 100.0 * LandRatioMin, 100.0 * LandRatioMax,
		100.0 * TargetLandRatio);
	Out += FString::Printf(
		TEXT("Relief       hills %.1f%% of land   mountains %.1f%% of land\n"),
		Pct((double)HillCells, Land), Pct((double)MountainCells, Land));

	Out += TEXT("\n--- Terrain (of all tiles) ---\n");
	for (int32 i = 0; i < (int32)ETerrainType::Num; ++i)
	{
		if (TerrainCells[i] == 0) { continue; }
		Out += FString::Printf(TEXT("  %-8s %5.1f%%\n"),
			GetTerrainId((ETerrainType)i), Pct((double)TerrainCells[i], Cells));
	}

	Out += TEXT("\n--- Features (of land) ---\n");
	for (int32 i = 1; i < (int32)EFeatureType::Num; ++i)   // 跳过 None
	{
		if (FeatureCells[i] == 0) { continue; }
		Out += FString::Printf(TEXT("  %-10s %5.1f%%\n"),
			GetFeatureId((EFeatureType)i), Pct((double)FeatureCells[i], Land));
	}

	Out += TEXT("\n--- Water ---\n");
	Out += FString::Printf(
		TEXT("River edges  average %.0f per map\n"), (RiverEdgeHalves / 2.0) / Maps);
	Out += FString::Printf(
		TEXT("Riverside    %.1f%% of land\n"), Pct((double)LandNextToRiverCells, Land));
	Out += FString::Printf(
		TEXT("Lakes        average %.1f tiles per map\n"), (double)LakeCells / Maps);

	Out += TEXT("\n--- Content ---\n");
	Out += FString::Printf(
		TEXT("Resources    %.1f%% of land   average %.0f per map\n"),
		Pct((double)ResourceCells, Land), (double)ResourceCells / Maps);

	const double LandmarkRate = 100.0 * LandmarkConstraintOkMaps / Maps;
	Out += FString::Printf(
		TEXT("Landmarks    hard constraint met %.2f%% (%d / %d)%s\n"),
		LandmarkRate, LandmarkConstraintOkMaps, MapCount,
		LandmarkConstraintOkMaps == MapCount ? TEXT("") : TEXT("   (landmark content not designed yet; not a hard failure)"));
	Out += FString::Printf(
		TEXT("             average %.1f per map   retries average %.0f, max %d\n"),
		(double)LandmarkTotal / Maps, (double)LandmarkRetryTotal / Maps, LandmarkRetryMax);

	const double StartRate = 100.0 * StartConstraintOkMaps / Maps;
	Out += FString::Printf(
		TEXT("Start points met %.2f%% (%d / %d)%s\n"),
		StartRate, StartConstraintOkMaps, MapCount,
		StartConstraintOkMaps == MapCount ? TEXT("   (must be 100%)") : TEXT("   BELOW 100%: this is a bug"));
	Out += FString::Printf(
		TEXT("             score variance within a map average %.1f (lower is fairer)\n"),
		StartScoreVarianceSum / Maps);

	Out += FString::Printf(
		TEXT("Semantic tags present %.2f%%   average %.1f per map\n"),
		100.0 * SemanticTagPresentMaps / Maps, (double)SemanticTagTotal / Maps);

	return Out;
}
