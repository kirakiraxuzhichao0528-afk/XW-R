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

void SXWAdamChildPicker::Construct(const FArguments& InArgs)
{
	Candidates = InArgs._Candidates;
	OnConfirm = InArgs._OnConfirm;
	OnCancel = InArgs._OnCancel;

	TSharedRef<SHorizontalBox> Columns = SNew(SHorizontalBox);
	for (int32 I = 0; I < Candidates.Num(); ++I)
	{
		Columns->AddSlot().AutoWidth().Padding(8.0f, 0.0f)[ MakeColumn(I) ];
	}

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim))
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SXWPanel)
			.Padding(FMargin(32.0f, 24.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(XWText::Get(TEXT("AdamChildPicker.Title")))
					.Font(FXWStyle::Font(EXWFontSize::Title, true))
					.ColorAndOpacity(XWColors::GoldHi)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(XWText::Get(TEXT("AdamChildPicker.Hint")))
					.Font(FXWStyle::Font(EXWFontSize::Caption))
					.ColorAndOpacity(XWColors::Paper)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 14.0f)
				[
					XWMakeDivider()
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					Columns
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 20.0f, 0.0f, 0.0f)
				.HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 14.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(XWText::Get(TEXT("AdamChildPicker.NameLabel")))
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::Paper)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(260.0f)
						[
							SAssignNew(NameBox, SEditableTextBox)
							.Style(&FXWStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(FXWStyle::EditableTextBox))
							.Font(FXWStyle::Font(EXWFontSize::Body))
							.Text(FText::FromString(Candidates.IsValidIndex(0) ? Candidates[0].Name : FString()))
							.SelectAllTextWhenFocused(true)
							.HintText(XWText::Get(TEXT("AdamChildPicker.NameHint")))
							.OnTextChanged_Lambda([this](const FText& Text)
							{
								if (Text.ToString().Len() > MaxNameLength) { NameBox->SetText(FText::FromString(Text.ToString().Left(MaxNameLength))); }
							})
							.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type) { if (Type == ETextCommit::OnEnter) { Confirm(); } })
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(18.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SXWButton)
						.Kind(EXWButtonKind::Primary)
						.MinWidth(150.0f)
						.Text(XWText::Get(TEXT("AdamChildPicker.Confirm")))
						.IsEnabled_Lambda([this]() { return !CleanName().IsEmpty(); })
						.DisabledReason(XWText::Get(TEXT("AdamChildPicker.NeedName")))
						.OnClicked_Lambda([this]() { Confirm(); })
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(12.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SXWButton)
						.Kind(EXWButtonKind::Secondary)
						.MinWidth(120.0f)
						.Text(XWText::Get(TEXT("AdamChildPicker.Later")))
						.Visibility(OnCancel.IsBound() ? EVisibility::Visible : EVisibility::Collapsed)
						.OnClicked_Lambda([this]() { OnCancel.ExecuteIfBound(); })
					]
				]
			]
		]
	];
}

TSharedRef<SWidget> SXWAdamChildPicker::MakeColumn(int32 Index)
{
	const FXWChildCandidate& C = Candidates[Index];
	TSharedRef<SVerticalBox> Growth = SNew(SVerticalBox);
	for (int32 A = 0; A < C.Growth.Num(); ++A)
	{
		const float Fraction = FMath::Clamp(C.Growth[A] / GrowthBarMax, 0.0f, 1.0f);
		const float Pct = C.GrowthPercentile.IsValidIndex(A) ? C.GrowthPercentile[A] : 0.0f;
		Growth->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 3.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(34.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(C.AttributeNames.IsValidIndex(A) ? C.AttributeNames[A] : FString()))
					.Font(FXWStyle::Font(EXWFontSize::Caption))
					.ColorAndOpacity(XWColors::PaperDim)
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(GrowthBarWidth)
				.HeightOverride(8.0f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SBorder)
						.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
						.BorderBackgroundColor(XWColors::GoldFaint)
					]
					+ SOverlay::Slot()
					.HAlign(HAlign_Left)
					[
						SNew(SBox)
						.WidthOverride(GrowthBarWidth * Fraction)
						[
							SNew(SBorder)
							.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
							.BorderBackgroundColor(ChildPercentileColor(Pct))
						]
					]
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%.2f"), C.Growth[A])))
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::Paper)
			]
		];
	}

	return SNew(SButton)
		.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
		.OnClicked_Lambda([this, Index]() { Select(Index); return FReply::Handled(); })
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
			.BorderBackgroundColor_Lambda([this, Index]() { return FSlateColor(Selected == Index ? XWColors::Gold : XWColors::GoldFaint); })
			.Padding(2.0f)
			[
				SNew(SBorder)
				.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
				.Padding(FMargin(18.0f, 14.0f))
				[
					SNew(SBox)
					.WidthOverride(230.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(C.Name))
							.Font(FXWStyle::Font(EXWFontSize::Title, true))
							.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(Selected == Index ? XWColors::GoldHi : XWColors::Paper); })
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.0f, 4.0f, 0.0f, 10.0f)
						[
							SNew(STextBlock)
							.Text(FText::FormatNamed(XWText::Get(TEXT("AdamChildPicker.GenderAge")), TEXT("Gender"), FText::FromString(C.Gender), TEXT("Age"), XWText::Int(C.Age)))
							.Font(FXWStyle::Font(EXWFontSize::Caption))
							.ColorAndOpacity(XWColors::PaperDim)
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FormatNamed(XWText::Get(TEXT("AdamChildPicker.Reason")), TEXT("Reason"), XWText::Num(C.ReasonCapacity)))
							.Font(FXWStyle::Font(EXWFontSize::Body))
							.ColorAndOpacity(XWColors::Paper)
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.0f, 2.0f, 0.0f, 10.0f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(ChildPercentileText(C.ReasonPercentile)))
							.Font(FXWStyle::Font(EXWFontSize::Caption))
							.ColorAndOpacity(ChildPercentileColor(C.ReasonPercentile))
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text(XWText::Get(TEXT("AdamChildPicker.GrowthTitle")))
							.Font(FXWStyle::Font(EXWFontSize::Caption))
							.ColorAndOpacity(XWColors::PaperDim)
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							Growth
						]
					]
				]
			]
		];
}

void SXWAdamChildPicker::Select(int32 Index)
{
	if (!Candidates.IsValidIndex(Index)) { return; }
	Selected = Index;
	if (NameBox.IsValid()) { NameBox->SetText(FText::FromString(Candidates[Index].Name)); }
}

FString SXWAdamChildPicker::CleanName() const
{
	return NameBox.IsValid() ? NameBox->GetText().ToString().TrimStartAndEnd() : FString();
}

void SXWAdamChildPicker::Confirm(const FString& Name)
{
	if (!Name.IsEmpty() && NameBox.IsValid()) { NameBox->SetText(FText::FromString(Name.Left(MaxNameLength))); }
	const FString Use = CleanName();
	if (Use.IsEmpty()) { return; }
	OnConfirm.ExecuteIfBound(Selected, Use);
}

TSharedPtr<SWidget> SXWAdamChildPicker::GetFocusTarget() const
{
	return NameBox;
}

