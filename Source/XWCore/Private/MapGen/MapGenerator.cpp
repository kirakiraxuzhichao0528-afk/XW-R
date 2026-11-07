// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/MapGenerator.h"

#include "MapGen/MapGenDebugImage.h"
#include "MapGen/Passes/BiomePass.h"
#include "MapGen/Passes/ClimatePasses.h"
#include "MapGen/Passes/HeightFieldPass.h"
#include "MapGen/Passes/HydrologyPass.h"
#include "MapGen/Passes/GeologyPass.h"
#include "MapGen/Passes/PlateTectonicsPass.h"
#include "MapGen/Passes/TerracePass.h"
#include "MapGen/Passes/TreeRootPass.h"
#include "MapGen/Passes/WorldContentPasses.h"

FMapGenerator::FMapGenerator()
{
	// ⚠️ 顺序即依赖顺序，不要随意调换。
	//    每个 Pass 的 GetPassIndex() 决定它取哪一路随机流，
	//    改动会让同种子生成出不同的图。
	// --- 高分辨率方形栅格上：连续场 ---
	Passes.Add(MakeUnique<FPlateTectonicsPass>());
	Passes.Add(MakeUnique<FHeightFieldPass>());
	Passes.Add(MakeUnique<FTemperaturePass>());
	Passes.Add(MakeUnique<FWindPass>());
	Passes.Add(MakeUnique<FRainfallPass>());

	// --- 落到六边形网格 ---
	Passes.Add(MakeUnique<FDownsampleToHexPass>());
	Passes.Add(MakeUnique<FBiomePass>());
	Passes.Add(MakeUnique<FHydrologyPass>());
	Passes.Add(MakeUnique<FGeologyPass>());
	Passes.Add(MakeUnique<FTerracePass>());   // ⭐ 2026-09-26（ER-6-8 6-a）高度层与坡；不用随机流，编号 15 不挤别人   // ⭐ 2026-09-24（ER-1-6）火山 · 火山土 · 地热裂缝
	Passes.Add(MakeUnique<FTreeRootPass>());   // 2.0 落地 B2-3：树根，排在高度层之后（修坡、孤台不会再碰它）、资源与神迹之前

	// --- 内容投放与分析 ---
	Passes.Add(MakeUnique<FContinentLabelPass>());
	Passes.Add(MakeUnique<FResourcePass>());
	Passes.Add(MakeUnique<FLandmarkPass>());
	Passes.Add(MakeUnique<FContentGuaranteePass>());   // L9c 地图 M2：资源每种至少几处；随机流编号 16 不挤别人
	Passes.Add(MakeUnique<FStartPositionPass>());
	Passes.Add(MakeUnique<FSemanticTagPass>());
}

const TCHAR* FMapGenerator::GetPassName(int32 Index) const
{
	return Passes.IsValidIndex(Index) ? Passes[Index]->GetName() : TEXT("<invalid>");
}

void FMapGenerator::Generate(const FMapGenParams& Params, FMapGenContext& OutContext) const
{
	RunUpTo(Params, Passes.Num(), OutContext);
}

void FMapGenerator::RunUpTo(const FMapGenParams& Params, int32 PassCount,
	FMapGenContext& OutContext) const
{
	check(Params.IsValid());

	OutContext.Initialize(Params);

	const int32 Count = FMath::Clamp(PassCount, 0, Passes.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Passes[Index]->Execute(OutContext);
	}

	if (!DebugImageDirectory.IsEmpty())
	{
		XWMapGenDebug::DumpAll(OutContext, DebugImageDirectory);
	}
}
