// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWBattleBar.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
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
		// 名字下一条心气（到底线变红），头上崩溃或振奋的标，兜底在打的名字后写「兜底」（第一版落地 L9a-12）
		const FText Name = E.bCity ? FText::FormatNamed(XWText::Get(TEXT("BattleBar.City")), TEXT("Name"), FText::FromString(E.Name))
			: E.bAuto ? FText::FormatNamed(XWText::Get(TEXT("BattleBar.Auto")), TEXT("Name"), FText::FromString(E.Name)) : FText::FromString(E.Name);
		TSharedRef<SVerticalBox> Cell = SNew(SVerticalBox);
		if (!E.Mark.IsEmpty())
		{
			Cell->AddSlot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(E.Mark)).Font(FXWStyle::Font(EXWFontSize::Caption, true)).ColorAndOpacity(E.bInspired ? XWColors::Mint : XWColors::CinnabarHi)
			];
		}
		Cell->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(Name).Font(FXWStyle::Font(EXWFontSize::Caption, E.bCurrent)).ColorAndOpacity(E.bAuto ? Color * FLinearColor(1.0f, 1.0f, 1.0f, 0.6f) : Color)
		];
		if (E.Morale >= 0.0f)
		{
			const FLinearColor Bar = E.Morale < 0.25f ? XWColors::CinnabarHi : XWColors::Mint;
			Cell->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(SBox).HeightOverride(3.0f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite)).BorderBackgroundColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.12f)) ]
					+ SOverlay::Slot().HAlign(HAlign_Fill)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(FMath::Max(0.001f, E.Morale)) [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite)).BorderBackgroundColor(Bar) ]
						+ SHorizontalBox::Slot().FillWidth(FMath::Max(0.001f, 1.0f - E.Morale)) [ SNullWidget::NullWidget ]
					]
				]
			];
		}
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Bottom)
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
					Cell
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

