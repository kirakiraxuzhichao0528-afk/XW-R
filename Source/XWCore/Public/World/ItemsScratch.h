// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 道具放在世界临时块里的东西（`FWorldScratch::Items`；不进存档，读档清空）。只放结构，别带重头。

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

struct FItemsScratch
{
	/** 按城库存的缓存（`XWItems::GetStoredIn`）是哪个摆放版本算的（`XWItems::GetPlacementVersion`，从 1 起；0 = 还没算过）；版本一变整份作废 */
	uint32 StoredVersion = 0;
	TMap<FCityHandle, TArray<FItemHandle>> StoredByCity;
};
