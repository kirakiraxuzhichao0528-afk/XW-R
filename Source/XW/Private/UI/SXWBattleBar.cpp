// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWBattleBar.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


void SXWBattleQueueBar::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Row->AddSlot()
	.AutoWidth()
	.VAlign(VAlign_Center)
	.Padding(0.0f, 0.0f, 12.0f, 0.0f)
	[
		SNew(STextBlock)
		.Text(XWText::Get(TEXT("BattleBar.Title")))
		.Font(FXWStyle::Font(EXWFontSize::Caption))
		.ColorAndOpacity(XWColors::PaperDim)
	];
	for (int32 I = 0; I < InArgs._Entries.Num(); ++I)
	{
		const FXWQueueEntry& E = InArgs._Entries[I];
		FLinearColor Color = E.Side == 0 ? XWColors::GoldHi : E.Side == 1 ? XWColors::CinnabarHi : XWColors::PaperDim;
		if (E.bDone) { Color.A = 0.4f; }
		if (I > 0)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("›"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
			];
		}
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
			.BorderBackgroundColor(E.bCurrent ? Color : FLinearColor::Transparent)
			.Padding(1.5f)
			[
				SNew(SBorder)
				.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
				.Padding(FMargin(8.0f, 3.0f))
				[
					SNew(STextBlock)
					.Text(E.bCity ? FText::FormatNamed(XWText::Get(TEXT("BattleBar.City")), TEXT("Name"), FText::FromString(E.Name)) : FText::FromString(E.Name))
					.Font(FXWStyle::Font(EXWFontSize::Caption, E.bCurrent))
					.ColorAndOpacity(Color)
				]
			]
		];
	}
	ChildSlot
	[
		SNew(SXWPanel)
		.Padding(FMargin(16.0f, 8.0f))
		[
			Row
		]
	];
}

void SXWPointerNote::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	TFunction<TArray<FString>()> Get = InArgs._LinesGetter;
	auto Line = [Get](int32 Index) { return [Get, Index]() { const TArray<FString> L = Get ? Get() : TArray<FString>(); return L.IsValidIndex(Index) ? FText::FromString(L[Index]) : FText::GetEmpty(); }; };
	auto Shown = [Get](int32 Index) { return [Get, Index]() { const TArray<FString> L = Get ? Get() : TArray<FString>(); return L.IsValidIndex(Index) && !L[Index].IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }; };
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 I = 0; I < 4; ++I)
	{
		Box->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 1.0f)
		[
			SNew(STextBlock)
			.Text_Lambda(Line(I))
			.Visibility_Lambda(Shown(I))
			.Font(FXWStyle::Font(I == 0 ? EXWFontSize::Body : EXWFontSize::Caption, I == 0))
			.ColorAndOpacity(I == 0 ? XWColors::GoldHi : XWColors::Paper)
			.AutoWrapText(true)
		];
	}
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(280.0f)
		[
			SNew(SXWPanel)
			.Padding(FMargin(14.0f, 10.0f))
			[
				Box
			]
		]
	];
}

