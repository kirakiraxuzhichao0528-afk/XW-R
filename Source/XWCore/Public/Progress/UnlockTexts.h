// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/** 一颗星点亮后解锁的一项：名字与一句说明 */
struct FUnlockLine
{
	FString Name;
	FString Text;
};

/**
 * 一颗星点亮后解锁什么（C3 第 18 步 18-1 甲，从旧星位图面板 `XWStarChart::GetUnlocks` 搬进来；新星位图、研究完成的布告都调它）。
 * 楼、改良、构筑神迹、项目、装备、国策、术式品级照各自的表写名字与说明；没有自带说明的照 `UnlockTexts.csv`（读表登记一起搬来）；
 * `Tag` 型展开成带这个标签的内容；最后一项是星自己的效果（有的话）。
 */
namespace XWProgress
{
	XWCORE_API void DescribeUnlocks(const FXWWorld& World, FName NodeId, TArray<FUnlockLine>& Out);
	/** 一行：解锁的名字用「、」连起来；什么都不解锁写「无」 */
	XWCORE_API FString DescribeUnlocksLine(const FXWWorld& World, FName NodeId);
}
