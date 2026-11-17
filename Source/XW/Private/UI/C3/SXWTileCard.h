// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 20 步：地块小卡（规格-20 三之三，样张 c3-flow/32-地块 第二版）。340 宽的小卡贴在那一格旁边，跟着那一格在屏幕上走
 * （20-16 甲：每帧按格的屏幕位置摆，出了屏幕就藏），地图不压暗；放在弹卡层，Esc 关它。
 *   卡头（地形 · 地貌或神迹名、一行位置）+「地面」「人与事」两组（空的行不出）+ 卡底一句。没探明的格只写「未探明」；
 *   不在视野的格地面读本国的认知地图、人与事写「未知（不在视野内）」（32-3 甲）；这一年这一片全开时卡边淡紫。局内只读。
 */
namespace XWC3Tile
{
	/** 在 Tile 旁边开小卡（已开着就换成这一格）；bOmniPreview = 照「这一年这一片全开」的样子画（截图用，不发指令） */
	void Open(int32 Tile, bool bOmniPreview = false);
	void Close();
}
