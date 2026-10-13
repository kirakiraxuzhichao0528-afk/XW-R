// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWWidgets.h"

#include "GeneralProjectSettings.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


TSharedRef<SWidget> XWMakeDivider()
{
	return SNew(SBox)
		.HeightOverride(1.0f)
		[
			SNew(SImage)
			.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
			.ColorAndOpacity(XWColors::GoldDim)
		];
}


// ============================================================================
// SXWPanel
// ============================================================================

void SXWPanel::Construct(const FArguments& InArgs)
{
	bCorners = InArgs._bCorners;

	TSharedRef<SWidget> Body =
		SNew(SBorder)
		.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
		.Padding(InArgs._Padding)
		[
			InArgs._Content.Widget
		];

	if (InArgs._bBlur)
	{
		ChildSlot
		[
			SNew(SBackgroundBlur)
			.BlurStrength(8.0f)
			.Padding(0.0f)
			[
				Body
			]
		];
	}
	else
	{
		ChildSlot
		[
			Body
		];
	}
}

int32 SXWPanel::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect,
		OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	++Layer;

	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const float W = Size.X;
	const float H = Size.Y;
	const FPaintGeometry Paint = AllottedGeometry.ToPaintGeometry();

	auto Rect = [&](float Inset, const FLinearColor& Colour)
	{
		TArray<FVector2f> Points;
		Points.Add(FVector2f(Inset, Inset));
		Points.Add(FVector2f(W - Inset, Inset));
		Points.Add(FVector2f(W - Inset, H - Inset));
		Points.Add(FVector2f(Inset, H - Inset));
		Points.Add(FVector2f(Inset, Inset));
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, Paint, MoveTemp(Points),
			ESlateDrawEffect::None, Colour, false, 1.0f);
	};

	// ⭐ 双线描边：外线赤金，内线淡金，间隔 3 px（样稿同款）
	Rect(0.5f, XWColors::Gold);
	Rect(4.5f, XWColors::GoldDim);

	if (!bCorners)
	{
		return Layer;
	}

	// ⭐ 四角回纹：20×20 的格子里画一个 L 形 + 一段回旋，角尖放一粒朱砂。
	//    坐标取自样稿 SVG：M1 19 V1 H19 / M5 15 V5 H15 V10 H10。
	const float Out = 6.0f;
	struct FCorner { float OX, OY, SX, SY; };
	const FCorner Corners[] =
	{
		{ -Out,    -Out,     1.0f,  1.0f },
		{ W + Out, -Out,    -1.0f,  1.0f },
		{ -Out,    H + Out,  1.0f, -1.0f },
		{ W + Out, H + Out, -1.0f, -1.0f },
	};

	const FSlateBrush* White = FXWStyle::Get().GetBrush(FXWStyle::BrushWhite);

	for (const FCorner& C : Corners)
	{
		auto P = [&C](float X, float Y) { return FVector2f(C.OX + C.SX * X, C.OY + C.SY * Y); };

		// 先铺一小块墨底，压住描边，角花才不会和描边线糊在一起
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2f(14.0f, 14.0f),
				FSlateLayoutTransform(P(3.0f, 3.0f) - FVector2f(C.SX < 0 ? 14.0f : 0.0f, C.SY < 0 ? 14.0f : 0.0f))),
			White, ESlateDrawEffect::None, XWColors::Ink);

		TArray<FVector2f> Outer = { P(1.0f, 19.0f), P(1.0f, 1.0f), P(19.0f, 1.0f) };
		FSlateDrawElement::MakeLines(OutDrawElements, Layer + 1, Paint, MoveTemp(Outer),
			ESlateDrawEffect::None, XWColors::GoldHi, true, 1.5f);

		TArray<FVector2f> Inner = { P(5.0f, 15.0f), P(5.0f, 5.0f), P(15.0f, 5.0f), P(15.0f, 10.0f), P(10.0f, 10.0f) };
		FSlateDrawElement::MakeLines(OutDrawElements, Layer + 1, Paint, MoveTemp(Inner),
			ESlateDrawEffect::None, XWColors::Gold, true, 1.2f);

		const FVector2f DotMin(C.SX > 0 ? C.OX : C.OX - 3.0f, C.SY > 0 ? C.OY : C.OY - 3.0f);
		FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(3.0f, 3.0f), FSlateLayoutTransform(DotMin)),
			White, ESlateDrawEffect::None, XWColors::Cinnabar);
	}

	return Layer + 1;
}

// ============================================================================
// SXWButton
// ============================================================================

void SXWButton::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	bSelected = InArgs._bSelected;
	OnClickedDelegate = InArgs._OnClicked;

	FName StyleName = FXWStyle::ButtonSecondary;
	switch (Kind)
	{
	case EXWButtonKind::Primary:  StyleName = FXWStyle::ButtonPrimary; break;
	case EXWButtonKind::ListItem: StyleName = FXWStyle::ButtonListItem; break;
	default: break;
	}

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);

	if (Kind == EXWButtonKind::ListItem)
	{
		// 列表项选中标记：左侧一粒朱砂
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, 10.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(6.0f)
			.HeightOverride(6.0f)
			[
				SNew(SImage)
				.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
				.ColorAndOpacity_Lambda([this]()
				{
					return bSelected.Get() ? XWColors::CinnabarHi : FLinearColor::Transparent;
				})
			]
		];
	}

	Row->AddSlot()
	.FillWidth(1.0f)
	.HAlign(InArgs._HAlign)
	.VAlign(VAlign_Center)
	[
		SNew(STextBlock)
		.Text(InArgs._Text)
		.Font(FXWStyle::Font(InArgs._FontSize, Kind == EXWButtonKind::Primary))
		.ColorAndOpacity(this, &SXWButton::GetTextColor)
	];

	ChildSlot
	[
		SNew(SBox)
		.MinDesiredWidth(InArgs._MinWidth)
		[
			SNew(SButton)
			.ButtonStyle(&FXWStyle::Get().GetWidgetStyle<FButtonStyle>(StyleName))
			.IsFocusable(false)
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Center)
			.ToolTipText_Lambda([this, Reason = InArgs._DisabledReason]()
			{
				return IsEnabled() ? FText::GetEmpty() : Reason.Get(FText::GetEmpty());
			})
			.OnClicked_Lambda([this]()
			{
				OnClickedDelegate.ExecuteIfBound();
				return FReply::Handled();
			})
			[
				Row
			]
		]
	];
}

FSlateColor SXWButton::GetTextColor() const
{
	if (!IsEnabled())
	{
		return FLinearColor(XWColors::PaperDim.R, XWColors::PaperDim.G, XWColors::PaperDim.B, 0.5f);
	}
	switch (Kind)
	{
	case EXWButtonKind::Primary:  return FLinearColor::FromSRGBColor(FColor(0xF6, 0xEC, 0xDA));
	case EXWButtonKind::ListItem: return bSelected.Get() ? XWColors::GoldHi : XWColors::Paper;
	default:                      return XWColors::GoldHi;
	}
}

// ============================================================================
// SXWVersionLabel
// ============================================================================

FText SXWVersionLabel::GetVersionText()
{
	const UGeneralProjectSettings* Settings = GetDefault<UGeneralProjectSettings>();
	const FString Version = (Settings && !Settings->ProjectVersion.IsEmpty())
		? Settings->ProjectVersion : FString(TEXT("?"));
	return FText::FormatNamed(XWText::Get(TEXT("Widgets.VersionFmt")), TEXT("Version"), FText::FromString(Version));
}

void SXWVersionLabel::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(STextBlock)
		.Text(GetVersionText())
		.Font(FXWStyle::Font(EXWFontSize::Caption))
		.ColorAndOpacity(XWColors::PaperDim)
	];
}

// ============================================================================
// SXWConfirmDialog
// ============================================================================

void SXWConfirmDialog::Construct(const FArguments& InArgs)
{
	OnConfirm = InArgs._OnConfirm;
	OnCancel = InArgs._OnCancel;

	const FText ConfirmText = InArgs._ConfirmText.IsEmpty() ? XWText::Get(TEXT("Widgets.Confirm")) : InArgs._ConfirmText;
	const FText CancelText = InArgs._CancelText.IsEmpty() ? XWText::Get(TEXT("Widgets.Cancel")) : InArgs._CancelText;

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
			SNew(SBox)
			.WidthOverride(520.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(36.0f, 28.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(InArgs._Title)
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 16.0f, 0.0f, 24.0f)
					[
						SNew(STextBlock)
						.Text(InArgs._Message)
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::Paper)
						.AutoWrapText(true)
						.Justification(ETextJustify::Center)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(0.0f, 0.0f, 16.0f, 0.0f)
						[
							SNew(SXWButton)
							.Text(CancelText)
							.Kind(EXWButtonKind::Secondary)
							.MinWidth(150.0f)
							.OnClicked(OnCancel)
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SXWButton)
							.Text(ConfirmText)
							.Kind(EXWButtonKind::Primary)
							.MinWidth(150.0f)
							.OnClicked(OnConfirm)
						]
					]
				]
			]
		]
	];
}

FReply SXWConfirmDialog::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		OnCancel.ExecuteIfBound();
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Enter)
	{
		OnConfirm.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

