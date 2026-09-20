// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/TileTypes.h"

/**
 * ============================================================================
 * 地块的显示配色
 * ============================================================================
 *
 * 【为什么要收成一份】
 *   同一套配色有三个消费者：地图生成的调试图、3D 地块渲染、世界调试面板。
 *   各写一份的话，改了其中一处另外两处不动，
 *   最后会变成"面板里调好的效果，导出的图和游戏里都不是那个样子"。
 *
 * ⚠️ 这是**调试用**配色，不是美术。正式的地形表现要等美术阶段
 *    （地形混合、河流、边界线、季节等）。
 * ============================================================================
 */
namespace XWTilePalette
{
	/** 基础地形色（不含地貌与起伏） */
	XWCORE_API FColor GetTerrainColor(ETerrainType Terrain);

	/**
	 * 地块的最终显示色：基础地形 + 地貌覆盖 + 起伏叠加。
	 *
	 * 起伏的处理：丘陵压暗，山脉直接盖成灰白 ——
	 * 因为山脉不可通行，让它在视觉上明确区别于"只是高一点的地"。
	 */
	XWCORE_API FColor GetTileColor(const FTile& Tile);

	/** 按迷雾状态压暗。未探索返回近黑，已探索不可见返回压暗版本。 */
	XWCORE_API FColor ApplyFog(FColor Color, bool bExplored, bool bVisible);
}
