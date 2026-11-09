// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/GeologyPass.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"

namespace
{
	/** 六边形格中心在高分辨率栅格上的板块边界距离（与 Pass 6 降采样同一套坐标换算） */
	float SampleBoundary(const FMapGenContext& Context, const FHexGrid& Grid, int32 HexIndex)
	{
		const int32 M = Context.GetParams().ResolutionMultiplier;
		const FHexOffset Offset = Grid.ToOffset(HexIndex);
		const float RowOffset = (Offset.Row & 1) ? M * 0.5f : 0.0f;
		const int32 X = FMath::RoundToInt(Offset.Col * M + RowOffset) + M / 2;
		const int32 Y = Offset.Row * M + M / 2;
		return Context.BoundaryProximity.At(X, Y);
	}

	/** 按分数从高到低，隔开最小间距挑 Count 个 */
	void PickSpaced(TArray<int32>& Candidates, const TArray<float>& Score, const FHexGrid& Grid,
		int32 Count, int32 MinDistance, TArray<int32>& OutPicked)
	{
		Candidates.Sort([&Score](int32 A, int32 B)
		{
			return Score[A] != Score[B] ? Score[A] > Score[B] : A < B;   // ⚠️ 同分按下标，保证确定性
		});
		for (int32 Index : Candidates)
		{
			if (OutPicked.Num() >= Count) { break; }
			bool bTooClose = false;
			for (int32 Picked : OutPicked)
			{
				if (Grid.GetDistance(Index, Picked) < MinDistance) { bTooClose = true; break; }
			}
			if (!bTooClose) { OutPicked.Add(Index); }
		}
	}
}

void FGeologyPass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const int32 HexCount = Context.GetHexTileCount();
	if (Context.HexFeature.Num() != HexCount || !Context.BoundaryProximity.IsValid())
	{
		return;
	}

	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	FRandomStream Stream = Context.MakeStream(GetPassIndex());

	// 离板块边界多近留给地图（地震读，2.0 落地 B8b-1）
	Context.HexPlateProximity.SetNumZeroed(HexCount);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		Context.HexPlateProximity[Index] = (uint8)FMath::Clamp(FMath::RoundToInt(SampleBoundary(Context, Grid, Index) * 255.0f), 0, 255);
	}

	int32 LandCount = 0;
	TArray<float> Score;
	Score.Init(0.0f, HexCount);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (!Context.IsHexLand(Index) || Context.HexTerrain[Index] == ETerrainType::Lake) { continue; }
		++LandCount;
		// 边界距离为主，加一点抖动打散同分
		Score[Index] = SampleBoundary(Context, Grid, Index) + Stream.FRand() * 0.05f;
	}

	TArray<int32> Candidates;
	TArray<int32> Picked;
	TArray<int32> Neighbors;

	// --- 火山：山脉格 ---
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.IsHexLand(Index)
			&& Context.HexTerrain[Index] != ETerrainType::Lake
			&& Context.HexElevation[Index] == EElevationType::Mountains
			&& Context.HexFeature[Index] == EFeatureType::None)
		{
			Candidates.Add(Index);
		}
	}
	PickSpaced(Candidates, Score, Grid,
		FMath::RoundToInt(LandCount * Params.VolcanoDensity), Params.VolcanoMinDistance, Picked);

	for (int32 Volcano : Picked)
	{
		Context.HexFeature[Volcano] = EFeatureType::Volcano;
	}

	// --- 火山土：火山相邻的非山陆地 ---
	for (int32 Volcano : Picked)
	{
		Grid.GetNeighbors(Volcano, Neighbors);
		for (int32 Near : Neighbors)
		{
			if (!Context.IsHexLand(Near)
				|| Context.HexTerrain[Near] == ETerrainType::Lake
				|| Context.HexElevation[Near] == EElevationType::Mountains)
			{
				continue;
			}
			// ⚠️ 只盖空地与林子；泛滥平原、绿洲、别的火山土不动
			const EFeatureType Feature = Context.HexFeature[Near];
			const bool bReplaceable = Feature == EFeatureType::None
				|| Feature == EFeatureType::Forest
				|| Feature == EFeatureType::Rainforest;
			if (bReplaceable && Stream.FRand() < Params.VolcanicSoilChance)
			{
				Context.HexFeature[Near] = EFeatureType::VolcanicSoil;
			}
		}
	}

	// --- 地热裂缝：平地 / 丘陵、无地貌的陆地 ---
	Candidates.Reset();
	Picked.Reset();
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Context.IsHexLand(Index)
			&& Context.HexTerrain[Index] != ETerrainType::Lake
			&& Context.HexElevation[Index] != EElevationType::Mountains
			&& Context.HexFeature[Index] == EFeatureType::None)
		{
			Candidates.Add(Index);
		}
	}
	PickSpaced(Candidates, Score, Grid,
		FMath::RoundToInt(LandCount * Params.GeothermalDensity), Params.GeothermalMinDistance, Picked);

	for (int32 Fissure : Picked)
	{
		Context.HexFeature[Fissure] = EFeatureType::GeothermalFissure;
	}
}
