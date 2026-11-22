// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 构筑神迹的可调参数（数值在 `Params.csv` 的 Wonder 段） */
struct FWonderParams
{
	/** 被别城抢建时，已投生产力折成金币的比例（其余留给队列下一项；占位） */
	float LostRaceGoldShare;
};
