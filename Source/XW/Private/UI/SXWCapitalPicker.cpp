// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWCapitalPicker.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	/** 卡片上的一行小字：标签 + 内容；内容空就不占位 */
	TSharedRef<SWidget> InfoLine(const FText& Label, TFunction<FString()> Value)
	{
		return SNew(SHorizontalBox)
			.Visibility_Lambda([Value]() { return Value().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 10.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::PaperDim)
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([Value]() { return FText::FromString(Value()); })
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::Paper)
				.AutoWrapText(true)
			];
	}

	/** 一格信息的几行（悬停卡片、确认卡共用）；Get 现取 */
	TSharedRef<SWidget> InfoBlock(TFunction<const FXWTileInfo*()> Get)
	{
		auto Field = [Get](TFunction<FString(const FXWTileInfo&)> F) { return [Get, F]() { const FXWTileInfo* I = Get(); return I ? F(*I) : FString(); }; };
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Terrain")), Field([](const FXWTileInfo& I) { return I.Terrain; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Yields")), Field([](const FXWTileInfo& I) { return I.Yields.IsEmpty() ? XWText::Str(TEXT("CapitalPicker.None")) : I.Yields; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Resource")), Field([](const FXWTileInfo& I) { return I.Resource; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Water")), Field([](const FXWTileInfo& I) { return I.Water; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Score")), Field([](const FXWTileInfo& I)
				{
					if (!I.WhyNot.IsEmpty()) { return FString(); }
					return I.Rank > 0 ? XWText::Fmt(TEXT("CapitalPicker.ScoreRank"), TEXT("Score"), XWText::Num(I.Score), TEXT("Rank"), XWText::Int(I.Rank)) : FString::Printf(TEXT("%.0f"), I.Score);
				})) ];
	}
}

// ---------------------------------------------------------------------------

void SXWCapitalBanner::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SXWPanel)
		.Padding(FMargin(28.0f, 14.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(XWText::Get(TEXT("CapitalPicker.BannerTitle")))
					.Font(FXWStyle::Font(EXWFontSize::Title, true))
					.ColorAndOpacity(XWColors::GoldHi)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 4.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(XWText::Get(TEXT("CapitalPicker.BannerHint")))
					.Font(FXWStyle::Font(EXWFontSize::Caption))
					.ColorAndOpacity(XWColors::Paper)
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(24.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::Secondary)
				.Text(InArgs._NextText)
				.OnClicked(InArgs._OnNext)
			]
		]
	];
}

// ---------------------------------------------------------------------------

void SXWTileInfoCard::Construct(const FArguments& InArgs)
{
	InfoGetter = InArgs._InfoGetter;
	TFunction<const FXWTileInfo*()> Get = InfoGetter;
	SetVisibility(EVisibility::HitTestInvisible);   // 跟着鼠标走：不能挡鼠标
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(300.0f)
		[
			SNew(SXWPanel)
			.Padding(FMargin(16.0f, 12.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([Get]()
					{
						const FXWTileInfo* I = Get ? Get() : nullptr;
						if (!I) { return FText::GetEmpty(); }
						return I->WhyNot.IsEmpty() ? XWText::Get(TEXT("CapitalPicker.CanBuild")) : FText::FromString(I->WhyNot);
					})
					.Font(FXWStyle::Font(EXWFontSize::Body, true))
					.ColorAndOpacity_Lambda([Get]()
					{
						const FXWTileInfo* I = Get ? Get() : nullptr;
						return FSlateColor(I && I->WhyNot.IsEmpty() ? XWColors::GoldHi : XWColors::CinnabarHi);
					})
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					InfoBlock(Get)
				]
			]
		]
	];
}

// ---------------------------------------------------------------------------

void SXWCapitalConfirm::Construct(const FArguments& InArgs)
{
	OnConfirm = InArgs._OnConfirm;
	OnCancel = InArgs._OnCancel;
	const TSharedRef<FXWTileInfo> Info = MakeShared<FXWTileInfo>(InArgs._Info);

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(460.0f)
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
					.Text(XWText::Get(TEXT("CapitalPicker.ConfirmTitle")))
					.Font(FXWStyle::Font(EXWFontSize::Title, true))
					.ColorAndOpacity(XWColors::GoldHi)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 12.0f)
				[
					XWMakeDivider()
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					InfoBlock([Info]() { return &Info.Get(); })
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 18.0f, 0.0f, 0.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 14.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(XWText::Get(TEXT("CapitalPicker.NameLabel")))
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::Paper)
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SAssignNew(NameBox, SEditableTextBox)
						.Style(&FXWStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(FXWStyle::EditableTextBox))
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.Text(FText::FromString(InArgs._DefaultName))
						.SelectAllTextWhenFocused(true)
						.HintText(XWText::Get(TEXT("CapitalPicker.NameHint")))
						.OnTextChanged_Lambda([this](const FText& Text)
						{
							if (Text.ToString().Len() > MaxNameLength) { NameBox->SetText(FText::FromString(Text.ToString().Left(MaxNameLength))); }   // 超长截断
						})
						.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type) { if (Type == ETextCommit::OnEnter) { Confirm(); } })
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 22.0f, 0.0f, 0.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(SXWButton)
						.Kind(EXWButtonKind::Primary)
						.MinWidth(140.0f)
						.Text(XWText::Get(TEXT("CapitalPicker.Build")))
						.IsEnabled_Lambda([this]() { return !CleanName().IsEmpty(); })
						.DisabledReason(XWText::Get(TEXT("CapitalPicker.NeedName")))
						.OnClicked(FSimpleDelegate::CreateSP(this, &SXWCapitalConfirm::Confirm))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Kind(EXWButtonKind::Secondary)
						.MinWidth(140.0f)
						.Text(XWText::Get(TEXT("CapitalPicker.Other")))
						.OnClicked_Lambda([this]() { OnCancel.ExecuteIfBound(); })
					]
				]
			]
		]
	];
}

FString SXWCapitalConfirm::CleanName() const
{
	return NameBox.IsValid() ? NameBox->GetText().ToString().TrimStartAndEnd() : FString();
}

void SXWCapitalConfirm::Confirm()
{
	const FString Name = CleanName();
	if (Name.IsEmpty()) { return; }
	OnConfirm.ExecuteIfBound(Name);
}

FReply SXWCapitalConfirm::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		OnCancel.ExecuteIfBound();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

TSharedPtr<SWidget> SXWCapitalConfirm::GetFocusTarget() const
{
	return NameBox;
}

