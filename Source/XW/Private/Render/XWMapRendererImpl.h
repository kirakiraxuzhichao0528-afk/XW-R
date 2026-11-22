// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UPointLightComponent;
struct FXWModelFX;

/**
 * AXWMapRenderer 只在 XWMapRenderer*.cpp 里读写的运行期数据：不进反射、不存档，
 * 渲染器构造时建一份（`AXWMapRenderer::Impl`）。
 */

// --- 效果层（地图美术重做 R-8；`XWModelFX.h`、`Scripts/import_prim_fx.py`）---------------------------------
//   两组：0 = 地图层（装饰、天然神迹，重建地图时清），1 = 标记层（区域、楼、改良、构筑神迹，刷新标记时清）
struct FXWReactRef
{
	TWeakObjectPtr<UInstancedStaticMeshComponent> Layer;
	int32 Id = INDEX_NONE;
	/** 点击时刻写进第几个实例数据：模型 3（M_XWPrimVC）、粒子 6、着色面 1 */
	int32 ClickIndex = 3;
	/** 是效果（粒子、着色面），不是模型本身：藏装饰时一起藏 */
	bool bFX = false;
};
struct FXWPlacedFX
{
	const FXWModelFX* FX = nullptr;
	FTransform Xf;
	/** 模型顶上（世界坐标），低语浮在这 */
	FVector Top = FVector::ZeroVector;
};
struct FXWFXLight
{
	TWeakObjectPtr<UPointLightComponent> Light;
	float Base = 0.0f;
	float Pulse = 0.0f;
	float Flash = 0.0f;
	float Phase = 0.0f;
	TArray<int32> Tiles;
	int32 Set = 0;
};

struct FXWMapRendererImpl
{
	/** 上一次建崖壁时每格见没见过（变了才重建） */
	TArray<uint8> AbyssExploredCache;

	/** 到河道的距离图的 CPU 一份（装饰让开河），格距 `AXWMapRenderer::RiverSdfStep` */
	TArray<float> RiverSdfCm;
	FVector2D RiverSdfMin = FVector2D::ZeroVector;
	int32 RiverSdfW = 0;
	int32 RiverSdfH = 0;

	/** 地块几何每格 6 个角与格心的高度（局部，未加 ZLift），BuildPixelTerrain 填 */
	TArray<float> PixelCornerZ;
	TArray<float> PixelCenterZ;

	/** 每格撒下的装饰实例（层 + 下标）：建了区域的格子把它们缩成 0 藏起来。重建地图时清空 */
	TMultiMap<int32, TPair<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, int32>> DecorInstancesByTile;

	/** 已经藏过装饰的格子 */
	TSet<int32> DecorHiddenTiles;

	/** 效果层登记，下标 = 组（见上） */
	TMultiMap<int32, FXWReactRef> ReactByTile[2];
	TMultiMap<int32, FXWPlacedFX> PlacedFXByTile[2];
	TArray<FXWFXLight> FXLights;
	/** 只在点击时出现的粒子（落叶、钟声）：放完这一阵就清 */
	double BurstUntil = -1.0;
};
