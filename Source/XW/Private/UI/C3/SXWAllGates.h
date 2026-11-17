// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 11 步：万门归一（规格-11 三之三，样张 c3-flow/30）。页顶三步条（① 选第一片 ② 选第二片 ③ 确认发动），
 *   地图上跟着鼠标亮半径 3 的圈（不行时红、写原因），选定的第一片留淡紫圈；两片都定下出右边的对调预览卡（`XWUltimates::PreviewSwap`）：
 *   两片各自的陆地 / 海、城、人、在地上的神；代价（国库神性 a → b、全世界 N 国各记怨 N、化身今年进入神话形态 11-6 甲）；「重选」「发动」。
 *   发动 = 指令 Ultimate（Tile = 甲、Tiles[0] = 乙）；之后世界动向两条。右键 / Esc 取消。禁制没解开时照样能选、预览，「发动」灰着。
 */
namespace XWC3AllGates
{
	void Begin();
	bool IsActive();
	void Cancel();
	/** 常驻层转来的地图左键 */
	void OnMapClicked(int32 Tile);
	/** 开发命令：直接到预览卡（两格都给）或第一步 */
	void DevOpen(int32 TileA, int32 TileB);
}
