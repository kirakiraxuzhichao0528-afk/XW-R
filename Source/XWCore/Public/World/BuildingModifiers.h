// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Modifiers.h"
#include "World/YieldTypes.h"

/**
 * 建筑这一类加成的提供方（重做落地 3d-3，2026-10-20；卡片 BASE.Effects）。
 *
 * `Buildings.csv` 的 `Effects` 列在这里解析、校验，按城交给效果骨架：读一座城的加成时，
 * 这座城每栋楼的条目都算进去（来源种类 `Building`）。放在效果这一层而不是建筑表里，
 * 是因为建筑表在世界数据层（L1），不往上调效果骨架（L2）。
 */
namespace XWBuildingModifiers
{
	/** 一栋楼自己的加成条目（读表后解析好的；不在表里或没写返回空） */
	XWCORE_API const TArray<FModifierEntry>& GetEntries(FName BuildingId);

	/** 一栋楼无条件给的某个效果（界面、规则兜底给楼打分用；有条件的条目不算） */
	XWCORE_API float GetOwnValue(FName BuildingId, FName Effect);

	/** 一栋楼无条件给的产出（`Yield.*` 各项） */
	XWCORE_API FYields GetOwnYields(FName BuildingId);
}
