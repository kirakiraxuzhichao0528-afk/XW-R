// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ThresholdAccumulator.h"
#include "Core/XWText.h"

const TCHAR* GetThresholdBandName(EThresholdBand Band)
{
	switch (Band)
	{
	case EThresholdBand::Calm:     return XWText::Ptr(TEXT("Enum.EThresholdBand.Calm"));
	case EThresholdBand::Uneasy:   return XWText::Ptr(TEXT("Enum.EThresholdBand.Uneasy"));
	case EThresholdBand::Critical: return XWText::Ptr(TEXT("Enum.EThresholdBand.Critical"));
	case EThresholdBand::Over:     return XWText::Ptr(TEXT("Enum.EThresholdBand.Over"));
	default:                       return XWText::Ptr(TEXT("Enum.EThresholdBand.Default"));
	}
}
