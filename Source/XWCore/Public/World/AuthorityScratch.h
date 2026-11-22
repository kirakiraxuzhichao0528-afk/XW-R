// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * 王的威望与权能放在世界临时块（`FWorldScratch`，不进存档、读档清空）里的东西。
 * 名分 = 本国人对王尊敬的平均，每国每回合算一次；加名分、年头时作废（`XWAuthority`）
 */
struct FAuthorityScratch
{
	/** 名分缓存是哪一回合算的（INDEX_NONE = 作废） */
	int32 LegitTurn = INDEX_NONE;
	TMap<FCivilizationHandle, float> LegitCache;
};
