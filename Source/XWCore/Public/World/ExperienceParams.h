// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 经历的数值（`Params.csv` 的 Experience 段） */
struct FExperienceParams
{
	/** 每人每种经历最多留几段：满了丢最旧的，第一段永远留 */
	int32 MaxSegmentsPerKind = 64;
};
