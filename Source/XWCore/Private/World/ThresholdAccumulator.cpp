// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ThresholdAccumulator.h"

const TCHAR* GetThresholdBandName(EThresholdBand Band)
{
	switch (Band)
	{
	case EThresholdBand::Calm:     return TEXT("平静");
	case EThresholdBand::Uneasy:   return TEXT("不安");
	case EThresholdBand::Critical: return TEXT("危急");
	case EThresholdBand::Over:     return TEXT("越界");
	default:                       return TEXT("未知");
	}
}
