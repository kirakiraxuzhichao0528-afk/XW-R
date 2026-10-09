// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWNotifyBar.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWNotifyBar"

void SXWNotifyBar::Construct(const FArguments& InArgs)
{
	EntriesGetter = InArgs._EntriesGetter;
	OnClick = InArgs._OnClick;
	OnDismiss = InArgs._OnDismiss;
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(300.0f)
		[
			SAssignNew(List, SVerticalBox)
		]
	];
	Rebuild();
}

void SXWNotifyBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const TArray<FXWNotifyEntry>* Entries = EntriesGetter ? EntriesGetter() : nullptr;
	FString Signature;
	if (Entries) { for (const FXWNotifyEntry& E : *Entries) { Signature += E.Key + TEXT("|") + E.Text + (E.bDismissable ? TEXT("|x") : TEXT("")) + TEXT("\n"); } }
	if (Signature != BuiltSignature) { Rebuild(); }
}

void SXWNotifyBar::Rebuild()
{
	if (!List.IsValid()) { return; }
	List->ClearChildren();
	const TArray<FXWNotifyEntry>* Entries = EntriesGetter ? EntriesGetter() : nullptr;
	BuiltSignature.Reset();
	if (!Entries) { return; }
	const FSlateBrush* White = FXWStyle::Get().GetBrush(FXWStyle::BrushWhite);
	for (int32 I = 0; I < Entries->Num(); ++I)
	{
		const FXWNotifyEntry& E = (*Entries)[I];
		BuiltSignature += E.Key + TEXT("|") + E.Text + (E.bDismissable ? TEXT("|x") : TEXT("")) + TEXT("\n");
		const FLinearColor Strip = E.Kind == 0 ? XWColors::Cinnabar : E.Kind == 1 ? XWColors::Gold : XWColors::PaperDim;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(4.0f) [ SNew(SBorder).BorderImage(White).BorderBackgroundColor(Strip) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			[
				SNew(SButton)
				.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
				.ContentPadding(FMargin(8.0f, 5.0f))
				.OnClicked_Lambda([this, I]() { OnClick.ExecuteIfBound(I); return FReply::Handled(); })
				[
					SNew(STextBlock).Text(FText::FromString(E.Text)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(E.Kind == 0 ? XWColors::CinnabarHi : XWColors::Paper).AutoWrapText(true)
				]
			];
		if (E.bDismissable)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
				.ContentPadding(FMargin(6.0f, 2.0f))
				.ToolTipText(E.bPutOff ? LOCTEXT("PutOffTip", "先不管：降成提醒，情况变了再挡") : LOCTEXT("Dismiss", "划掉"))
				.OnClicked_Lambda([this, I]() { OnDismiss.ExecuteIfBound(I); return FReply::Handled(); })
				[
					E.bPutOff
						? SNew(STextBlock).Text(LOCTEXT("PutOff", "先不管")).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Gold)
						: SNew(STextBlock).Text(FText::FromString(TEXT("×"))).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(XWColors::PaperDim)
				]
			];
		}
		List->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(0.0f) [ Row ]
		];
	}
}

#undef LOCTEXT_NAMESPACE
