// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenContext.h"

void FMapGenContext::Initialize(const FMapGenParams& InParams)
{
	check(InParams.IsValid());

	Params = InParams;
	FieldWidth = Params.GetFieldWidth();
	FieldHeight = Params.GetFieldHeight();

	const int32 CellCount = FieldWidth * FieldHeight;

	PlateId.Reset();
	PlateId.Init(INDEX_NONE, CellCount);

	BoundaryProximity.Init(FieldWidth, FieldHeight, 0.0f);
	Convergence.Init(FieldWidth, FieldHeight, 0.0f);
	Height.Init(FieldWidth, FieldHeight, 0.0f);
	Temperature.Init(FieldWidth, FieldHeight, 0.0f);
	WindZonal.Init(FieldWidth, FieldHeight, 0.0f);
	Rainfall.Init(FieldWidth, FieldHeight, 0.0f);

	Plates.Reset();
	SeaLevel = 0.0f;
	HexSeaLevel = 0.0f;

	// Hex 分辨率的数据由降采样 Pass 填充，这里先清空
	HexHeight.Reset();
	HexTemperature.Reset();
	HexRainfall.Reset();
	HexElevation.Reset();
	HexTerrain.Reset();
	HexFeature.Reset();
	HexRiverEdges.Reset();
	HexContinentId.Reset();
	HexTerrace.Reset();
	ContinentSizes.Reset();
	HexResource.Reset();
	LandmarkTiles.Reset();
	LandmarkDefIndices.Reset();
	LandmarkShapes.Reset();
	LandmarkRewards.Reset();
	TreasureSkills.Reset();
	StartPositions.Reset();
	HexStartScore.Reset();
	SemanticTags.Reset();
	LandmarkPlacementRetries = 0;
}

FRandomStream FMapGenContext::MakeStream(int32 PassIndex) const
{
	// 把地图种子与 Pass 序号混合，得到该 Pass 专属的、稳定的初始种子。
	// 乘一个大奇数再异或，避免相邻 PassIndex 产生相关的序列。
	const uint32 Mixed =
		static_cast<uint32>(Params.Seed) * 0x9E3779B1u
		^ (static_cast<uint32>(PassIndex + 1) * 0x85EBCA77u);

	return FRandomStream(static_cast<int32>(Mixed));
}
