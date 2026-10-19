// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/TileTypes.h"

/**
 * 地图上的地貌装饰与起伏（像素化 3D 落地 L-4b / L-4c，2026-10-18；美术总纲第三节）
 *
 * | 项 | 说明 |
 * | --- | --- |
 * | 数据 | `Content/XW/Data/MapDecor.csv` |
 * | Kind | Feature（地貌，Id = `EFeatureType` 英文 Id）/ Relief（起伏，Id = Hills / Mountains）/ Ground（地被，Id = `ETerrainType` 英文 Id；低模地图美术 M-3d，美术总纲 A1-07：不高过 15 厘米、成团撒） |
 * | Terrain | 空 = 任何地形；填了只对那种地形。同一种 Id 有地形专属的行优先 |
 * | GroundCap | 可选列，只对 Feature 行：这种地貌的格子上最多叠几组地表组（空 = 不限；0 = 不叠）。低模地图美术 M-7c |
 * | UnderFeature | 可选列，只对 Ground 行：有地貌的格子上只从这几个组里挑（`;` 隔开；空 = 有地貌的格子不放）。M-7c |
 * | Models | `;` 隔开，相对 `/Game/XW/`；`模型@倍数` 让这个模型在行的缩放上再乘一个数（同一行里树和灌木高矮不同）；`KayKit/Decoration/` 下的套 KayKit 装饰材质，其余用模型自带的 |
 * | 改完 | `XW.Data.Reload`，下一次建图生效 |
 */
struct FXWMapDecorRow
{
	bool bRelief = false;
	bool bGround = false;   // 地被：按地形撒，只在镜头附近画
	FName Id;
	bool bAnyTerrain = true;
	ETerrainType Terrain = ETerrainType::Grassland;
	TArray<FString> Models;
	TArray<float> ModelScales;   // 与 Models 同序，`@倍数`，没写 = 1
	float ScaleMin = 1.0f;
	float ScaleMax = 1.0f;
	int32 CountMin = 1;
	int32 CountMax = 1;
	float Radius = 0.0f;
	int32 GroundCap = -1;           // Feature 行：这种地貌的格子上最多叠几组地表组；-1 = 不限
	TArray<FString> UnderFeature;   // Ground 行：有地貌的格子上只从这几个组里挑
};

namespace XWMapDecor
{
	/** 地貌装饰用哪一行：有这种地形专属行就用它，否则用不限地形的行；都没有返回 nullptr */
	const FXWMapDecorRow* FindFeature(EFeatureType Feature, ETerrainType Terrain);

	/** 起伏用哪一行（平地返回 nullptr） */
	const FXWMapDecorRow* FindRelief(EElevationType Elevation, ETerrainType Terrain);

	/** 这种地形的地被行；没有返回 nullptr */
	const FXWMapDecorRow* FindGround(ETerrainType Terrain);
}
