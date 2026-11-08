// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/**
 * 位置条件（教义改良 5j、构筑神迹 6b 共用；系统卡 LAND.Improvements「位置条件」）。
 *
 * 写法：`A ; B | C` = A 而且（B 或者 C）。条件：
 *
 * | 条件 | 意思 |
 * | --- | --- |
 * | `MinCenter:N` / `MaxCenter:N` | 离所在城的市中心至少 / 至多 N 格 |
 * | `NearCenter` | 挨着所在城的市中心 |
 * | `NearBuilding:<楼线>+<楼线>` | 挨着这几条楼线之一（2.0 落地 B5：原 NearDistrict） |
 * | `WithinFeature:<地貌>` | `District.WithinFeatureRadius` 格内有这种地貌（火山瞭望塔） |
 * | `NearResource:<资源>+<资源>` | 挨着这几种资源之一 |
 * | `NearImprovement:<改良>+<改良>` | 挨着这几种改良之一（被破坏的不算） |
 * | `River` | 这一格边上有河 |
 * | `Lake` / `Sea` | 挨着湖 / 海（海岸、大洋） |
 * | `High` / `Low` | 高处（陆地邻格有比它低一层以上的、没有比它高的，按台地层）/ 低处（反过来） |
 * | `Wet` | 湿地：沼泽、雨林、泛滥平原，或临河临水的平地 |
 *
 * 各系统自己的条件（教义改良的 `Spaced` 不挨着同一种）由调用方在 `Extra` 里判。
 */
struct FPlacementCond
{
	FName Kind;
	/** 楼线、资源、改良、地貌的 Id（`Near*`、`WithinFeature`，几种用 + 连） */
	TArray<FName> Names;
	/** 格数（`MinCenter` / `MaxCenter`） */
	int32 Number = 0;
};

/** 外层每一组都要满足（`;`），组里满足一条就行（`|`） */
using FPlacementGroups = TArray<TArray<FPlacementCond>>;

namespace XWPlacement
{
	/** 读一格 `Placement` 的字；`ExtraKinds` 是调用方自己认的条件（不带参数）。读不通返回 false，OutError 写原因 */
	XWCORE_API bool Parse(const FString& Text, FPlacementGroups& Out, FString& OutError, const TArray<FString>& ExtraKinds = TArray<FString>());

	/** 这一格合不合；`Extra` 判调用方自己的条件（返回 true = 认得这一条，bResult 是结果） */
	XWCORE_API bool Check(const FXWWorld& World, const FPlacementGroups& Groups, int32 Tile,
		TFunctionRef<bool(const FPlacementCond& Cond, bool& bResult)> Extra);
	XWCORE_API bool Check(const FXWWorld& World, const FPlacementGroups& Groups, int32 Tile);
}
