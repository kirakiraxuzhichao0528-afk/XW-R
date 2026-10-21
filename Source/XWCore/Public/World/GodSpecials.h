// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 神的特色（重做落地 3d-7，区域与建筑卡「神的特色」）。
 *
 * 建筑表的 `UniqueTo` / `Replaces` 两列（改良表同样两列，判断在 `XWImprovements::IsAvailableTo`）：特色内容只给主神是这条途径的文明，
 * 替换同类通用的一种 —— 那个文明就不能再建被替换的那种；特色跟着被替换的那种一起解锁（星位图登记）。
 * 前置、区域项目、岗位、相邻加成认「是不是这一种」走 `XWBuilding::IsKind` / `XWImprovements::IsKind`。
 */
namespace XWGodSpecials
{
	/** 这个文明能不能用这栋楼（不管解锁、时代） */
	XWCORE_API bool IsBuildingAvailable(const FXWWorld& World, FCivilizationHandle Civ, FName BuildingId);
	/** 这个文明建这一种楼时实际建哪栋：本国主神有替换它的特色就是那栋，否则原样（5d-1 政体送楼用）；NAME_None 原样返回 */
	XWCORE_API FName ResolveBuilding(const FXWWorld& World, FCivilizationHandle Civ, FName BuildingId);
}
