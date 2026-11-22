// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/** 各文明的视野与认知刷新（实现在 `WorldVision.cpp`）。与 `Vision/CivilizationKnowledge.h` 同一个命名空间，这里是读写 `FXWWorld` 的那一半 */
namespace XWVision
{
	/** 该文明此刻能看见哪些格 */
	XWCORE_API void GetVisibleTiles(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& OutTiles);

	/** 刷新某文明的认知 */
	XWCORE_API void RefreshKnowledge(FXWWorld& World, FCivilizationHandle Civ);

	/** 刷新所有文明的认知 */
	XWCORE_API void RefreshAllKnowledge(FXWWorld& World);
}
