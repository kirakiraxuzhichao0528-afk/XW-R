// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWAdamChildPicker.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	/** 成长条按这个算满（亚当之子的成长上限 3.5） */
	constexpr float GrowthBarMax = 3.5f;
	constexpr float GrowthBarWidth = 110.0f;

	/** 百分位说成人话（同捏人面板） */
	FString ChildPercentileText(float Pct)
	{
		const float P = Pct * 100.0f;
		if (P >= 99.0f) { return XWText::Fmt(TEXT("AdamChildPicker.PctTop"), TEXT("Percent"), XWText::Num(FMath::FloorToInt(P * 10.0f) / 10.0f, 1)); }
		if (P >= 90.0f) { return XWText::Fmt(TEXT("AdamChildPicker.PctHigh"), TEXT("Percent"), XWText::Int(FMath::FloorToInt(P))); }
		return XWText::Fmt(TEXT("AdamChildPicker.PctMid"), TEXT("Percent"), XWText::Int(FMath::FloorToInt(P)));
	}

	FLinearColor ChildPercentileColor(float Pct)
	{
		if (Pct >= 0.99f) { return XWColors::CinnabarHi; }
		if (Pct >= 0.90f) { return XWColors::GoldHi; }
		return XWColors::PaperDim;
	}
}

