// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SEditableTextBox;

/** 亚当之子的一个候选（给选人卡看的；由 PlayerController 从世界里取好） */
struct FXWChildCandidate
{
	FString Name;
	FString Gender;
	int32 Age = 0;
	float ReasonCapacity = 0.0f;
	/** 和普通人比的百分位（0 ~ 1） */
	float ReasonPercentile = 0.0f;
	/** 四维：名字、成长、和普通人比的百分位 */
	TArray<FString> AttributeNames;
	TArray<float> Growth;
	TArray<float> GrowthPercentile;
};

