// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWWidgets.h"

#include "GeneralProjectSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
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
			.ColorAndOpacity(XWColors::PaperFaint)
		];
}


// ============================================================================
// 多边形、斜纹（R-9）
// ============================================================================

void XWPaintPolygon(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& Geometry,
	TConstArrayView<FVector2f> LocalPoints, const FLinearColor& Color)
{
	const int32 N = LocalPoints.Num();
	if (N < 3 || Color.A <= 0.0f) { return; }
	const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")));
	const FSlateRenderTransform& Xf = Geometry.GetAccumulatedRenderTransform();
	const FColor C = Color.ToFColor(true);
	FVector2f Centre(0.0f, 0.0f);
	for (const FVector2f& P : LocalPoints) { Centre += P; }
	Centre /= (float)N;
	TArray<FSlateVertex> Verts;
	TArray<SlateIndex> Indices;
	Verts.Reserve(N + 1);
	Indices.Reserve(N * 3);
	Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, Centre, FVector2f(0.5f, 0.5f), C));
	for (const FVector2f& P : LocalPoints) { Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, P, FVector2f(0.5f, 0.5f), C)); }
	for (int32 I = 0; I < N; ++I)
	{
		Indices.Add(0);
		Indices.Add((SlateIndex)(1 + I));
		Indices.Add((SlateIndex)(1 + (I + 1) % N));
	}
	FSlateDrawElement::MakeCustomVerts(OutDrawElements, Layer, White, Verts, Indices, nullptr, 0, 0);
}

void XWPaintStripes(FSlateWindowElementList& OutDrawElements, int32 Layer, const FGeometry& Geometry,
	const FVector2f& Size, float Spacing, const FLinearColor& Color)
{
	if (Spacing <= 1.0f || Size.X <= 0.0f || Size.Y <= 0.0f) { return; }
	// 135°：线族 x + y = k，裁到矩形里
	for (float K = Spacing; K < Size.X + Size.Y; K += Spacing)
	{
		TArray<FVector2f> Line = { FVector2f(FMath::Max(0.0f, K - Size.Y), FMath::Min(Size.Y, K)), FVector2f(FMath::Min(Size.X, K), FMath::Max(0.0f, K - Size.X)) };
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, Geometry.ToPaintGeometry(), MoveTemp(Line), ESlateDrawEffect::None, Color, true, 1.5f);
	}
}

// ============================================================================
// SXWPanel
// ============================================================================

void SXWPanel::Construct(const FArguments& InArgs)
{
	bCorners = InArgs._bCorners;
	Accent = InArgs._Accent;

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
			.BlurStrength(10.0f)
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
	auto Line = [&](TArray<FVector2f> Points, const FLinearColor& Colour)
	{
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, Paint, MoveTemp(Points), ESlateDrawEffect::None, Colour, false, 1.0f);
	};

	// ⭐ 毛玻璃的边：上沿一道暖白高光（原型 inset 0 1px rgba(255,240,220,.12)），四周一圈极淡的骨白，压在地图上分得出边
	Line({ FVector2f(0.0f, 0.5f), FVector2f(W, 0.5f) }, FLinearColor::FromSRGBColor(FColor(0xFF, 0xF0, 0xDC, 0x2E)));
	Line({ FVector2f(0.5f, 0.5f), FVector2f(W - 0.5f, 0.5f), FVector2f(W - 0.5f, H - 0.5f), FVector2f(0.5f, H - 0.5f), FVector2f(0.5f, 0.5f) },
		FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0x14)));

	if (Accent.A > 0.0f)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(W, 2.0f), FSlateLayoutTransform()),
			FXWStyle::Get().GetBrush(FXWStyle::BrushWhite), ESlateDrawEffect::None, Accent);
	}

	if (bCorners)
	{
		// ⭐ 金色角括号：左上、右下各一个 12 px 的 L，离边 6 px，75% 不透明（原型 .brk）
		FLinearColor G = XWColors::Gold;
		G.A = 0.75f;
		Line({ FVector2f(6.0f, 18.0f), FVector2f(6.0f, 6.0f), FVector2f(18.0f, 6.0f) }, G);
		Line({ FVector2f(W - 18.0f, H - 6.0f), FVector2f(W - 6.0f, H - 6.0f), FVector2f(W - 6.0f, H - 18.0f) }, G);
	}

	return Layer;
}

// ============================================================================
// SXWShape / SXWShapeButton（R-9）
// ============================================================================

TArray<FVector2f> SXWShape::MakePoints(EXWShape InShape, const FVector2f& Size)
{
	const float W = Size.X;
	const float H = Size.Y;
	switch (InShape)
	{
	case EXWShape::SlantRight:
		return { FVector2f(0.0f, 0.0f), FVector2f(W, 0.0f), FVector2f(FMath::Max(0.0f, W - 16.0f), H), FVector2f(0.0f, H) };
	case EXWShape::Ribbon:
	{
		const float N = W * 0.08f;
		return { FVector2f(0.0f, 0.0f), FVector2f(W, 0.0f), FVector2f(W - N, H * 0.5f), FVector2f(W, H), FVector2f(0.0f, H), FVector2f(N, H * 0.5f) };
	}
	case EXWShape::Diamond:
		return { FVector2f(W * 0.5f, 0.0f), FVector2f(W, H * 0.5f), FVector2f(W * 0.5f, H), FVector2f(0.0f, H * 0.5f) };
	case EXWShape::CutBottomRight:
	{
		const float C = FMath::Min(16.0f, FMath::Min(W, H) * 0.5f);
		return { FVector2f(0.0f, 0.0f), FVector2f(W, 0.0f), FVector2f(W, H - C), FVector2f(W - C, H), FVector2f(0.0f, H) };
	}
	case EXWShape::CutTopRight:
	{
		const float C = FMath::Min(18.0f, FMath::Min(W, H) * 0.5f);
		return { FVector2f(0.0f, 0.0f), FVector2f(W - C, 0.0f), FVector2f(W, C), FVector2f(W, H), FVector2f(0.0f, H) };
	}
	default:
		return { FVector2f(0.0f, 0.0f), FVector2f(W, 0.0f), FVector2f(W, H), FVector2f(0.0f, H) };
	}
}

void SXWShape::Construct(const FArguments& InArgs)
{
	Shape = InArgs._Shape;
	Fill = InArgs._Fill;
	Outline = InArgs._Outline;
	bStripes = InArgs._bStripes;
	bBrackets = InArgs._bBrackets;
	ChildSlot
	.Padding(InArgs._Padding)
	[
		InArgs._Content.Widget
	];
}

int32 SXWShape::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const TArray<FVector2f> Points = MakePoints(Shape, Size);
	FLinearColor F = Fill.Get();
	F.A *= InWidgetStyle.GetColorAndOpacityTint().A;
	XWPaintPolygon(OutDrawElements, LayerId, AllottedGeometry, Points, F);

	if (bStripes)
	{
		// 斜纹只铺在外形里面：缎带两头的燕尾、回合块的斜边不铺（Slate 只能按矩形裁，所以把矩形往里收）
		const float L = Shape == EXWShape::Ribbon ? Size.X * 0.08f : 0.0f;
		const float R = Shape == EXWShape::Ribbon ? Size.X * 0.08f : (Shape == EXWShape::SlantRight ? 16.0f : 0.0f);
		const FGeometry Inner = AllottedGeometry.MakeChild(FVector2f(FMath::Max(0.0f, Size.X - L - R), Size.Y), FSlateLayoutTransform(FVector2f(L, 0.0f)));
		XWPaintStripes(OutDrawElements, LayerId + 1, Inner, Inner.GetLocalSize(), 9.0f, FLinearColor(0.0f, 0.0f, 0.0f, 0.13f));
	}

	const FLinearColor O = Outline.Get();
	if (O.A > 0.0f)
	{
		TArray<FVector2f> Loop = Points;
		Loop.Add(Points[0]);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), MoveTemp(Loop), ESlateDrawEffect::None, O, true, 1.0f);
	}

	if (bBrackets.Get())
	{
		FLinearColor G = XWColors::Gold;
		G.A = 0.75f;
		const float W = Size.X;
		const float H = Size.Y;
		TArray<FVector2f> A = { FVector2f(6.0f, 18.0f), FVector2f(6.0f, 6.0f), FVector2f(18.0f, 6.0f) };
		TArray<FVector2f> B = { FVector2f(W - 18.0f, H - 6.0f), FVector2f(W - 6.0f, H - 6.0f), FVector2f(W - 6.0f, H - 18.0f) };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), MoveTemp(A), ESlateDrawEffect::None, G, false, 1.0f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), MoveTemp(B), ESlateDrawEffect::None, G, false, 1.0f);
	}

	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

void SXWShapeButton::Construct(const FArguments& InArgs)
{
	Fill = InArgs._Fill;
	FillHover = InArgs._FillHover;
	HoverShift = InArgs._HoverShift;
	OnClickedDelegate = InArgs._OnClicked;
	const bool bUnderline = InArgs._bUnderline;
	const FLinearColor UnderlineColor = InArgs._UnderlineColor;

	// ⚠️ 子控件里只抓弱指针：抓 SharedPtr 会让按钮和自己的内容互相持有、永远不释放
	TWeakPtr<SXWShapeButton> WeakSelf = SharedThis(this);
	auto Hovered = [WeakSelf]() { const TSharedPtr<SXWShapeButton> S = WeakSelf.Pin(); return S.IsValid() && S->Button.IsValid() && S->Button->IsHovered() && S->IsEnabled(); };
	auto Pressed = [WeakSelf]() { const TSharedPtr<SXWShapeButton> S = WeakSelf.Pin(); return S.IsValid() && S->Button.IsValid() && S->Button->IsPressed(); };

	ChildSlot
	[
		SAssignNew(Button, SButton)
		.ButtonStyle(&FXWStyle::Get().GetWidgetStyle<FButtonStyle>(FXWStyle::ButtonBare))
		.ContentPadding(FMargin(0.0f))
		.IsFocusable(false)
		.ToolTipText(InArgs._ToolTipText)
		.OnClicked_Lambda([WeakSelf]()
		{
			if (const TSharedPtr<SXWShapeButton> S = WeakSelf.Pin()) { S->OnClickedDelegate.ExecuteIfBound(); }
			return FReply::Handled();
		})
		[
			SNew(SBox)
			.RenderTransform_Lambda([WeakSelf, Hovered, Pressed]()
			{
				const TSharedPtr<SXWShapeButton> S = WeakSelf.Pin();
				if (!S.IsValid() || !Hovered()) { return TOptional<FSlateRenderTransform>(); }
				const FVector2f Shift = Pressed() ? S->HoverShift * 0.5f : S->HoverShift;
				return TOptional<FSlateRenderTransform>(FSlateRenderTransform(Shift));
			})
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SXWShape)
					.Shape(InArgs._Shape)
					.bStripes(InArgs._bStripes)
					.bBrackets(InArgs._bBrackets)
					.Padding(InArgs._Padding)
					.Fill_Lambda([WeakSelf, Hovered]()
					{
						const TSharedPtr<SXWShapeButton> S = WeakSelf.Pin();
						if (!S.IsValid()) { return FLinearColor::Transparent; }
						FLinearColor C = Hovered() ? S->FillHover.Get() : S->Fill.Get();
						if (!S->IsEnabled()) { C.A *= 0.45f; }
						return C;
					})
					[
						InArgs._Content.Widget
					]
				]
				+ SOverlay::Slot()
				.VAlign(VAlign_Bottom)
				[
					SNew(SBox)
					.HeightOverride(3.0f)
					.Visibility(bUnderline ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
					[
						SNew(SImage)
						.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
						.ColorAndOpacity_Lambda([Hovered, UnderlineColor]() { return Hovered() ? FSlateColor(UnderlineColor) : FSlateColor(FLinearColor::Transparent); })
					]
				]
			]
		]
	];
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
		// 列表项选中标记：左侧一道猩红竖条（原型 .mrow .mk）
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, 10.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(3.0f)
			.HeightOverride(18.0f)
			[
				SNew(SImage)
				.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
				.ColorAndOpacity_Lambda([this]()
				{
					return bSelected.Get() ? XWColors::Cinnabar : FLinearColor::Transparent;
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
	case EXWButtonKind::Primary:  return FLinearColor::White;
	case EXWButtonKind::ListItem: return bSelected.Get() ? XWColors::GoldHi : XWColors::Paper;
	default:                      return XWColors::Paper;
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

