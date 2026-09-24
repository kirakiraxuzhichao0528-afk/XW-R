// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenBatchStats.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"

namespace
{
	const TCHAR* TerrainName(ETerrainType T)
	{
		switch (T)
		{
		case ETerrainType::Grassland: return TEXT("草原");
		case ETerrainType::Plains:    return TEXT("平原");
		case ETerrainType::Desert:    return TEXT("沙漠");
		case ETerrainType::Tundra:    return TEXT("苔原");
		case ETerrainType::Snow:      return TEXT("雪原");
		case ETerrainType::Coast:     return TEXT("海岸");
		case ETerrainType::Ocean:     return TEXT("大洋");
		case ETerrainType::Lake:      return TEXT("湖泊");
		default:                      return TEXT("?");
		}
	}

	const TCHAR* FeatureName(EFeatureType F)
	{
		switch (F)
		{
		case EFeatureType::None:        return TEXT("无");
		case EFeatureType::Forest:      return TEXT("森林");
		case EFeatureType::Rainforest:  return TEXT("雨林");
		case EFeatureType::Marsh:       return TEXT("沼泽");
		case EFeatureType::Oasis:       return TEXT("绿洲");
		case EFeatureType::Ice:         return TEXT("冰");
		case EFeatureType::Floodplains: return TEXT("泛滥平原");
		case EFeatureType::Reef:        return TEXT("礁石");
		case EFeatureType::Volcano:           return TEXT("火山");
		case EFeatureType::VolcanicSoil:      return TEXT("火山土");
		case EFeatureType::GeothermalFissure: return TEXT("地热裂缝");
		default:                        return TEXT("?");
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
		return TEXT("没有统计到任何地图。");
	}

	const double Maps = (double)MapCount;
	const double Cells = (double)FMath::Max<int64>(TotalCells, 1);
	const double Land = (double)FMath::Max<int64>(LandCells, 1);

	auto Pct = [](double Part, double Whole)
	{
		return Whole > 0.0 ? 100.0 * Part / Whole : 0.0;
	};

	FString Out;
	Out += FString::Printf(TEXT("=== 地图生成批量统计 · %d 张 ===\n\n"), MapCount);

	Out += FString::Printf(
		TEXT("耗时      平均 %.1f ms   最慢 %.1f ms   合计 %.1f s\n"),
		TotalMs / Maps, MaxMs, TotalMs / 1000.0);

	if (MalformedMaps > 0)
	{
		Out += FString::Printf(
			TEXT("⚠️⚠️ 结构不完整的图 %d 张 —— 这一项应恒为 0\n"), MalformedMaps);
	}

	Out += TEXT("\n--- 海陆 ---\n");
	Out += FString::Printf(
		TEXT("陆地占比  平均 %.1f%%   最低 %.1f%%   最高 %.1f%%   目标 %.1f%%\n"),
		100.0 * LandRatioSum / Maps, 100.0 * LandRatioMin, 100.0 * LandRatioMax,
		100.0 * TargetLandRatio);
	Out += FString::Printf(
		TEXT("起伏      丘陵占陆地 %.1f%%   山脉占陆地 %.1f%%\n"),
		Pct((double)HillCells, Land), Pct((double)MountainCells, Land));

	Out += TEXT("\n--- 基础地形（占全图） ---\n");
	for (int32 i = 0; i < (int32)ETerrainType::Num; ++i)
	{
		if (TerrainCells[i] == 0) { continue; }
		Out += FString::Printf(TEXT("  %-8s %5.1f%%\n"),
			TerrainName((ETerrainType)i), Pct((double)TerrainCells[i], Cells));
	}

	Out += TEXT("\n--- 地貌（占陆地） ---\n");
	for (int32 i = 1; i < (int32)EFeatureType::Num; ++i)   // 跳过 None
	{
		if (FeatureCells[i] == 0) { continue; }
		Out += FString::Printf(TEXT("  %-10s %5.1f%%\n"),
			FeatureName((EFeatureType)i), Pct((double)FeatureCells[i], Land));
	}

	Out += TEXT("\n--- 水文 ---\n");
	Out += FString::Printf(
		TEXT("河段      平均 %.0f 条 / 图\n"), (RiverEdgeHalves / 2.0) / Maps);
	Out += FString::Printf(
		TEXT("临河陆地  %.1f%% 的陆地\n"), Pct((double)LandNextToRiverCells, Land));
	Out += FString::Printf(
		TEXT("湖泊      平均 %.1f 格 / 图\n"), (double)LakeCells / Maps);

	Out += TEXT("\n--- 内容投放 ---\n");
	Out += FString::Printf(
		TEXT("资源      %.1f%% 的陆地   平均 %.0f 处 / 图\n"),
		Pct((double)ResourceCells, Land), (double)ResourceCells / Maps);

	const double LandmarkRate = 100.0 * LandmarkConstraintOkMaps / Maps;
	Out += FString::Printf(
		TEXT("神迹      硬约束满足率 %.2f%%（%d / %d）%s\n"),
		LandmarkRate, LandmarkConstraintOkMaps, MapCount,
		LandmarkConstraintOkMaps == MapCount ? TEXT("") : TEXT("   ⏳ 神迹内容待设计，未升级为硬失败"));
	Out += FString::Printf(
		TEXT("          平均 %.1f 处 / 图   重试 平均 %.0f 次、最多 %d 次\n"),
		(double)LandmarkTotal / Maps, (double)LandmarkRetryTotal / Maps, LandmarkRetryMax);

	const double StartRate = 100.0 * StartConstraintOkMaps / Maps;
	Out += FString::Printf(
		TEXT("起始点    满足率 %.2f%%（%d / %d）%s\n"),
		StartRate, StartConstraintOkMaps, MapCount,
		StartConstraintOkMaps == MapCount ? TEXT("   ★ 这一项必须是 100%") : TEXT("   ⚠️⚠️ 未达 100%，是缺陷"));
	Out += FString::Printf(
		TEXT("          图内评分方差 平均 %.1f（越小越公平）\n"),
		StartScoreVarianceSum / Maps);

	Out += FString::Printf(
		TEXT("语义地标  存在率 %.2f%%   平均 %.1f 条 / 图\n"),
		100.0 * SemanticTagPresentMaps / Maps, (double)SemanticTagTotal / Maps);

	return Out;
}
