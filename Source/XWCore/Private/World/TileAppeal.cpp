// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/TileAppeal.h"
#include "World/LandmarkTypes.h"

#include "Entity/DistrictRegistry.h"
#include "Hex/HexGrid.h"
#include "World/WorldMap.h"
#include "Core/XWText.h"

const TCHAR* GetAppealBandName(EAppealBand Band)
{
	switch (Band)
	{
	case EAppealBand::Disgusting:   return XWText::Ptr(TEXT("Enum.EAppealBand.Disgusting"));
	case EAppealBand::Uninviting:   return XWText::Ptr(TEXT("Enum.EAppealBand.Uninviting"));
	case EAppealBand::Average:      return XWText::Ptr(TEXT("Enum.EAppealBand.Average"));
	case EAppealBand::Charming:     return XWText::Ptr(TEXT("Enum.EAppealBand.Charming"));
	case EAppealBand::Breathtaking: return XWText::Ptr(TEXT("Enum.EAppealBand.Breathtaking"));
	default:                        return XWText::Ptr(TEXT("Enum.EAppealBand.Default"));
	}
}

EAppealBand GetAppealBand(int32 Appeal)
{
	// ⚠️ 分档是文明6 真值：≥4 惊艳 / 2~3 迷人 / −1~1 一般 / −3~−2 不宜 / ≤−4 恶心
	if (Appeal >= 4)  { return EAppealBand::Breathtaking; }
	if (Appeal >= 2)  { return EAppealBand::Charming; }
	if (Appeal >= -1) { return EAppealBand::Average; }
	if (Appeal >= -3) { return EAppealBand::Uninviting; }
	return EAppealBand::Disgusting;
}


namespace XWAppeal
{

/** 这种区域是"难看的"还是"好看的" */
static int32 DistrictAppealDelta(EDistrictType Type, const FAppealParams& Params)
{
	switch (Type)
	{
	// ⚠️ 采掘与军事设施拉低魅力（文明6 真规则）
	case EDistrictType::Encampment:
		return Params.UglyDistrictPenalty;

	// ⭐ 文化与信仰设施抬高魅力
	case EDistrictType::HolySite:
	case EDistrictType::Preserve:
		return Params.PleasantDistrictBonus;

	default:
		return 0;
	}
}

static TArray<FExtractiveImprovementCheck>& ExtractiveChecks()
{
	static TArray<FExtractiveImprovementCheck> List;
	return List;
}

void AddExtractiveCheck(FExtractiveImprovementCheck Check)
{
	if (Check) { ExtractiveChecks().Add(Check); }
}

/** 这种改良设施拉低魅力吗 —— 判定由改良登记（`ImprovementContent.cpp`，解耦 J4） */
static bool IsExtractiveImprovement(FImprovementId Id)
{
	for (FExtractiveImprovementCheck Check : ExtractiveChecks())
	{
		if (Check(Id)) { return true; }
	}
	return false;
}

int32 Compute(int32 TileIndex, const FWorldMap& Map, const FHexGrid& Grid,
	const FDistrictRegistry& Districts, const FAppealParams& Params)
{
	if (!Grid.IsValidIndex(TileIndex))
	{
		return 0;
	}

	const FTile& Tile = Map.GetTile(TileIndex);

	int32 Appeal = 0;

	// ⭐ 单元格处于山脉之上 +4（civilopedia cities_11）。
	//    ⚠️ 2026-09-24 改：原先直接 return 4、「不受周围影响」—— 页面写的是一项加值，周围照常算；
	//       而「每个相邻山脉 +1」页面也有，是另一条（见下）。
	if (Tile.Elevation == EElevationType::Mountains)
	{
		Appeal += Params.MountainAppeal;
	}

	TArray<int32> Neighbors;
	Grid.GetNeighbors(TileIndex, Neighbors);

	// ⭐ 单元格位于河流或湖泊上 +1 —— 只算一次，不按边数、不按湖格数
	bool bOnRiverOrLake = Tile.IsAdjacentToRiver();

	// ⚠️ 只看**相邻一圈** —— 文明6 就是这样，不是半径 2
	for (int32 NeighborIndex : Neighbors)
	{
		const FTile& Neighbor = Map.GetTile(NeighborIndex);

		// --- 地貌 ---
		switch (Neighbor.Feature)
		{
		case EFeatureType::Forest:
			Appeal += Params.WoodsBonus;
			break;

		case EFeatureType::Oasis:
			Appeal += Params.OasisBonus;
			break;

		case EFeatureType::Rainforest:
		case EFeatureType::Marsh:
		case EFeatureType::Floodplains:
			Appeal += Params.UnpleasantFeaturePenalty;
			break;

		default:
			break;
		}

		// --- 水域：每个相邻海岸 +1；湖泊并进「位于河流或湖泊上」只算一次 ---
		if (Neighbor.Terrain == ETerrainType::Coast)
		{
			Appeal += Params.WaterBonus;
		}
		else if (Neighbor.Terrain == ETerrainType::Lake)
		{
			bOnRiverOrLake = true;
		}

		// --- 每个相邻山脉 +1（火山也是山脉格） ---
		if (Neighbor.Elevation == EElevationType::Mountains)
		{
			Appeal += Params.MountainNeighborBonus;
		}

		// --- 每个相邻自然奇观（神迹）+2；乌卢鲁 / 多佛白崖型 +4（神迹表 AdjacentAppeal）---
		if (Neighbor.Landmark.IsValid())
		{
			const FLandmarkDef* Landmark = XWLandmarks::Find(Neighbor.Landmark);
			Appeal += Landmark ? Landmark->AdjacentAppeal : Params.NaturalWonderBonus;
		}

		// --- 改良设施 ---
		if (Neighbor.GetWorkingImprovement().IsValid()   // 被破坏的不算（d4-c）
			&& IsExtractiveImprovement(Neighbor.Improvement))
		{
			Appeal += Params.ExtractiveImprovementPenalty;
		}

		// --- 区域 ---
		const FDistrictHandle Handle = Districts.GetDistrictAt(NeighborIndex);
		if (const FDistrict* District = Districts.Find(Handle))
		{
			Appeal += DistrictAppealDelta(District->Type, Params);
		}
	}

	if (bOnRiverOrLake)
	{
		Appeal += Params.RiverOrLakeBonus;
	}

	return Appeal;
}

int32 RecomputeDirty(FWorldMap& Map, const FHexGrid& Grid,
	const FDistrictRegistry& Districts, const FAppealParams& Params,
	TSet<int32>& DirtyTiles)
{
	if (DirtyTiles.Num() == 0)
	{
		return 0;
	}

	// ⚠️ 排序后再算 —— TSet 的遍历顺序不保证，
	//    而 SetAppeal 会发出变更广播，广播顺序影响订阅者。
	TArray<int32> Tiles = DirtyTiles.Array();
	Tiles.Sort();
	DirtyTiles.Reset();

	int32 Changed = 0;
	for (int32 TileIndex : Tiles)
	{
		if (!Grid.IsValidIndex(TileIndex)) { continue; }

		const int32 NewAppeal = Compute(TileIndex, Map, Grid, Districts, Params);
		if (Map.GetTile(TileIndex).Appeal == (int8)NewAppeal) { continue; }

		// ⚠️ 夹到 int8 —— 字段就这么宽，不夹的话会绕回去
		Map.SetAppeal(TileIndex,
			(int8)FMath::Clamp(NewAppeal, (int32)MIN_int8, (int32)MAX_int8));
		++Changed;
	}

	return Changed;
}

float ComputeAverage(const TArray<int32>& Tiles, const FWorldMap& Map)
{
	if (Tiles.Num() == 0)
	{
		return 0.0f;
	}

	int32 Sum = 0;
	for (int32 TileIndex : Tiles)
	{
		Sum += Map.GetTile(TileIndex).Appeal;
	}
	return (float)Sum / (float)Tiles.Num();
}

} // namespace XWAppeal
