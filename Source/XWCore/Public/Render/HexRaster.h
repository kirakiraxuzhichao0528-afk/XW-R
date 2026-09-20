// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 六边形网格的光栅化
 * ============================================================================
 *
 * 把「每格一色」的数组画成真正的尖顶六边形，以及反过来把像素位置换算回格子。
 *
 * 【为什么要有反向换算】
 *   调试面板要能**点地图选格子**。没有它就只能手输行列号，
 *   调试体验差一个量级。
 *
 * 【为什么不画成方块糊弄】
 *   六边形的错行排列本身就会影响对地图形状的判断。
 *   而且点击换算必须与绘制用同一套几何，否则"点哪不是哪"。
 * ============================================================================
 */
namespace XWHexRaster
{
	/** 给定格数与每格像素宽，算出整张图的像素尺寸 */
	XWCORE_API void GetImageSize(int32 HexWidth, int32 HexHeight, int32 CellPixels,
		int32& OutImageWidth, int32& OutImageHeight);

	/**
	 * 把每格一色的数组画成六边形。
	 *
	 * @param RiverEdges 可空。非空时沿六边形的**边**描出河流
	 */
	XWCORE_API void Rasterize(int32 HexWidth, int32 HexHeight,
		const TArray<FColor>& HexColors,
		const TArray<uint8>* RiverEdges,
		int32 CellPixels,
		TArray<FColor>& OutPixels, int32& OutImageWidth, int32& OutImageHeight);

	/**
	 * 像素位置 → 格子索引。
	 *
	 * 与 Rasterize 用同一套几何，保证"点哪就是哪"。
	 * @return 格子索引；点在图外或落在缝隙里时返回 INDEX_NONE
	 */
	XWCORE_API int32 HexFromPixel(float PixelX, float PixelY,
		int32 HexWidth, int32 HexHeight, int32 CellPixels);
}
