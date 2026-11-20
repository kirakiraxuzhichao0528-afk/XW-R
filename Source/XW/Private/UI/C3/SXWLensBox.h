// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;

/**
 * C3 第 26 步：透镜盒与图例（规格-26 O13、O14，样张 c3-flow/33）。常驻层左下：四个透镜钮（地图 · 改良 · 信仰 · 工作，一次只开一个）+「图例」；
 *   图例按三类分组（城上的小标 · 地上的标 · 权能），一行一个标名，悬停一句。切透镜走控制器 `SetLens`（工作 = 原岗位透镜 Posts）。
 */
namespace XWC3Lens
{
	TSharedRef<SWidget> MakeBox();
	/** 开发命令：切透镜（Map / Improve / Faith / Work）；展开 / 收起图例 */
	void DevSet(const FString& Lens);
	void DevLegend();
	/** 图例展开着没有（常驻层换键位行用） */
	bool IsLegendOpen();
}
