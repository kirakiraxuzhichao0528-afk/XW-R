// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/XWC3Widgets.h"

#include "UI/C3/SXWLayerHost.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SLeafWidget.h"
#include "Core/XWText.h"
#include "World/Oracles.h"

namespace XWC3
{
	using namespace XWTheme;   // 只在 XWC3 里（统一构建时不漏到别的文件）

	namespace
	{
		/** 钮上的字放不下（长文案、日文）：先收字距，再一号一号缩，至多缩到 14 */
		void FitFont(const FText& InText, float Avail, FSlateFontInfo& Font)
		{
			if (InText.IsEmpty() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) { return; }
			const TSharedRef<FSlateFontMeasure> M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			auto Width = [&M, &InText](const FSlateFontInfo& F) { return static_cast<float>(M->Measure(InText, F).X); };
			if (Width(Font) <= Avail) { return; }
			Font.LetterSpacing = 0;
			while (Width(Font) > Avail && Font.Size > 14.f) { Font.Size -= 1.f; }
		}

		const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
		const FSlateBrush* None() { return FCoreStyle::Get().GetBrush("NoBrush"); }
		const FSlateBrush* Round(float Radius)
		{
			static TMap<int32, TUniquePtr<FSlateRoundedBoxBrush>> Cache;
			const int32 Key = FMath::RoundToInt(Radius * 10.f);
			if (const TUniquePtr<FSlateRoundedBoxBrush>* F = Cache.Find(Key)) { return F->Get(); }
			TUniquePtr<FSlateRoundedBoxBrush> Owned = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, Radius);
			FSlateRoundedBoxBrush* B = Owned.Get();
			Cache.Add(Key, MoveTemp(Owned));
			return B;
		}
		FLinearColor WithAlpha(FLinearColor C, float A) { C.A = A; return C; }

		void PaintCircle(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Center, float R, const FLinearColor& C)
		{
			FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(FVector2f(R * 2.f, R * 2.f), FSlateLayoutTransform(Center - FVector2f(R, R))), Round(R), ESlateDrawEffect::None, C);
		}

		void PaintLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& A, const FVector2f& B, const FLinearColor& C, float W)
		{
			TArray<FVector2f> P{ A, B };
			FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), P, ESlateDrawEffect::None, C, true, W);
		}

		/** 一条虚线（名词虚线、链接点线、面板内圈） */
		void PaintDashes(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& A, const FVector2f& B, const FLinearColor& C, float W, float Dash, float Space)
		{
			const FVector2f D = B - A;
			const float Len = D.Size();
			if (Len <= 0.f) { return; }
			const FVector2f U = D / Len;
			for (float S = 0.f; S < Len; S += Dash + Space)
			{
				PaintLine(Out, Layer, Geo, A + U * S, A + U * FMath::Min(S + Dash, Len), C, W);
			}
		}

		/** 横向渐变：从左 From 到右 To，分 Bands 段画 */
		void PaintHGradient(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& From, const FLinearColor& To, int32 Bands = 16)
		{
			Bands = FMath::Max(Bands, 32);
		const float W = Size.X / Bands;
			for (int32 I = 0; I < Bands; ++I)
			{
				PaintRect(Out, Layer, Geo, Pos + FVector2f(W * I, 0.f), FVector2f(W + 0.5f, Size.Y), FMath::Lerp(From, To, (I + 0.5f) / Bands));
			}
		}

		/** 悬停一段时间后出提示（名词、警报、对比条共用） */
		struct FHoverTimer
		{
			double Since = -1.0;
			bool bShown = false;
			/** 返回这一帧该不该出提示 */
			bool Tick(bool bHovered, double Now, int32 Level, double Delay = 0.4)
			{
				const TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
				if (bShown && (!Host.IsValid() || !Host->GetTip(Level).IsValid())) { bShown = false; }
				if (!bHovered) { Since = -1.0; return false; }
				if (Since < 0.0) { Since = Now; }
				if (!bShown && Now - Since >= Delay) { bShown = true; return true; }
				return false;
			}
		};

		/** 一块会出提示的东西（警报、对比条用；名词用 STerm） */
		class SHoverTip : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SHoverTip) {}
				SLATE_DEFAULT_SLOT(FArguments, Content)
				SLATE_ARGUMENT(FTipFactory, Tip)
			SLATE_END_ARGS()
			void Construct(const FArguments& InArgs) { Tip = InArgs._Tip; ChildSlot[InArgs._Content.Widget]; }
			virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
			{
				if (Timer.Tick(IsHovered(), Now, 1) && Tip)
				{
					if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->ShowTip(1, TipBox(Tip(1)), Geo, SharedThis(this)); }
				}
			}
		private:
			FTipFactory Tip;
			FHoverTimer Timer;
		};
	}

	// --- 基础 ------------------------------------------------------------------

	TSharedRef<SWidget> Label(const FText& InText, const FSlateFontInfo& Font, const FLinearColor& Color, bool bWrap, float WrapAt)
	{
		return SNew(STextBlock).Text(InText).Font(Font).ColorAndOpacity(FSlateColor(Color)).AutoWrapText(bWrap && WrapAt <= 0.f).WrapTextAt(WrapAt);
	}

	void PaintRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), White(), ESlateDrawEffect::None, Color);
	}

	void PaintFrame(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Pos, const FVector2f& Size,
		const FLinearColor& Outer, float OuterW, const FLinearColor& Inner, float InnerW, bool bSkipBottom)
	{
		auto Ring = [&](FVector2f P, FVector2f S, const FLinearColor& C, float W)
		{
			if (W <= 0.f) { return; }
			PaintRect(Out, Layer, Geo, P, FVector2f(S.X, W), C);
			PaintRect(Out, Layer, Geo, P + FVector2f(0.f, W), FVector2f(W, S.Y - W * (bSkipBottom ? 1.f : 2.f)), C);
			PaintRect(Out, Layer, Geo, P + FVector2f(S.X - W, W), FVector2f(W, S.Y - W * (bSkipBottom ? 1.f : 2.f)), C);
			if (!bSkipBottom) { PaintRect(Out, Layer, Geo, P + FVector2f(0.f, S.Y - W), FVector2f(S.X, W), C); }
		};
		Ring(Pos, Size, Outer, OuterW);
		Ring(Pos + FVector2f(OuterW, OuterW), Size - FVector2f(OuterW * 2.f, bSkipBottom ? OuterW : OuterW * 2.f), Inner, InnerW);
	}

	void PaintPolygon(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, TConstArrayView<FVector2f> LocalPoints, const FLinearColor& Color)
	{
		const int32 N = LocalPoints.Num();
		if (N < 3 || Color.A <= 0.0f) { return; }
		const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")));
		const FSlateRenderTransform& Xf = Geo.GetAccumulatedRenderTransform();
		const FColor C = Color.ToFColor(true);
		FVector2f Centre(0.0f, 0.0f);
		for (const FVector2f& P : LocalPoints) { Centre += P; }
		Centre /= static_cast<float>(N);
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
		FSlateDrawElement::MakeCustomVerts(Out, Layer, White, Verts, Indices, nullptr, 0, 0);
	}

	void PaintDashedRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color, float Dash)
	{
		const FVector2f A = Pos, B = Pos + FVector2f(Size.X, 0.f), C = Pos + Size, D = Pos + FVector2f(0.f, Size.Y);
		PaintDashes(Out, Layer, Geo, A, B, Color, 1.f, Dash, Dash);
		PaintDashes(Out, Layer, Geo, B, C, Color, 1.f, Dash, Dash);
		PaintDashes(Out, Layer, Geo, D, C, Color, 1.f, Dash, Dash);
		PaintDashes(Out, Layer, Geo, A, D, Color, 1.f, Dash, Dash);
	}

	// --- P1 ~ P3 面板 ----------------------------------------------------------

	TSharedRef<SWidget> RibbonTitle(const FText& InText, bool bGod)
	{
		FSlateFontInfo F = Kai(ESize::Heading2, true);
		F.LetterSpacing = 357;   // 10px / 28px
		return SNew(SBox).HeightOverride(48.f).MinDesiredWidth(200.f)
		[
			SNew(SBorder).BorderImage(Ribbon(bGod ? TEXT("ribbon/title_god") : TEXT("ribbon/title_red"))).Padding(FMargin(50.f, 0.f)).VAlign(VAlign_Center).HAlign(HAlign_Center)
			[
				Label(InText, F, Cream)
			]
		];
	}

	void SPanelC3::Construct(const FArguments& InArgs)
	{
		Kind = InArgs._Kind;
		bDash = InArgs._bDash || Kind == EPanel::God;
		const float Edge = Kind == EPanel::Big ? 5.f : 3.f;
		TSharedRef<SOverlay> O = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBox).Padding(InArgs._Padding + FMargin(Edge))[InArgs._Content.Widget]];
		if (InArgs._bCorners)
		{
			const FString Orn = TEXT("deco/orn");
			auto Corner = [&](EHorizontalAlignment H, EVerticalAlignment V, FVector2f Flip)
			{
				O->AddSlot().HAlign(H).VAlign(V).Padding(-6.f)
				[
					SNew(SBox).WidthOverride(62.f).HeightOverride(62.f).RenderTransform(FSlateRenderTransform(FScale2f(Flip.X, Flip.Y))).RenderTransformPivot(FVector2D(0.5, 0.5))
					[SNew(SImage).Image(Image(Orn))]
				];
			};
			Corner(HAlign_Left, VAlign_Top, FVector2f(1.f, 1.f));
			Corner(HAlign_Right, VAlign_Top, FVector2f(-1.f, 1.f));
			Corner(HAlign_Left, VAlign_Bottom, FVector2f(1.f, -1.f));
			Corner(HAlign_Right, VAlign_Bottom, FVector2f(-1.f, -1.f));
		}
		if (!InArgs._Title.IsEmpty())
		{
			O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, -24.f, 0.f, 0.f))[RibbonTitle(InArgs._Title, Kind == EPanel::God)];
		}
		ChildSlot[O];
	}

	int32 SPanelC3::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		const bool bBig = Kind == EPanel::Big;
		PaintRect(Out, Layer, Geo, FVector2f(0.f, bBig ? 14.f : 8.f), S, bBig ? WithAlpha(Shadow, 0.55f) : Shadow);   // 下沉投影，不模糊
		PaintRect(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, XWTheme::Panel);
		PaintFrame(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, Ink, bBig ? 3.f : 2.f, Line, bBig ? 2.f : 1.f);
		if (bDash) { PaintDashedRect(Out, Layer + 1, Geo, FVector2f(6.f, 6.f), S - FVector2f(12.f, 12.f), GoldLine, 4.f); }
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
	}

	// --- P4 ~ P6 按钮 ----------------------------------------------------------

	void SButtonC3::Construct(const FArguments& InArgs)
	{
		const EButton K = InArgs._Kind;
		auto Br = [](const TCHAR* N) { const FSlateBrush* B = Ribbon(N); return B ? *B : FSlateBrush(); };
		FVector2f Size(240.f, 56.f);
		FSlateFontInfo F = Kai(ESize::Heading3, true);
		FLinearColor Ink0 = Cream;
		switch (K)
		{
		case EButton::Main:
			Style.SetNormal(Br(TEXT("ribbon/main"))).SetHovered(Br(TEXT("ribbon/main_hover"))).SetPressed(Br(TEXT("ribbon/main_down"))).SetDisabled(Br(TEXT("ribbon/main_off")));
			break;
		case EButton::God:
			Style.SetNormal(Br(TEXT("ribbon/god"))).SetHovered(Br(TEXT("ribbon/god_hover"))).SetPressed(Br(TEXT("ribbon/god"))).SetDisabled(Br(TEXT("ribbon/main_off")));
			break;
		case EButton::Second:
			Size = FVector2f(200.f, 46.f); F = Kai(ESize::ExtraLarge, true); Ink0 = XWTheme::Text;
			Style.SetNormal(Br(TEXT("ribbon/second"))).SetHovered(Br(TEXT("ribbon/second_hover"))).SetPressed(Br(TEXT("ribbon/second"))).SetDisabled(Br(TEXT("ribbon/second")));
			break;
		case EButton::Paper:
			Size = FVector2f(130.f, 46.f); F = Kai(ESize::ExtraLarge, true);
			Style.SetNormal(Br(TEXT("ribbon/paper"))).SetHovered(Br(TEXT("ribbon/paper_hover"))).SetPressed(Br(TEXT("ribbon/paper"))).SetDisabled(Br(TEXT("ribbon/main_off")));
			break;
		case EButton::FoldMain:
			Size = FVector2f(304.f, 70.f);
			Style.SetNormal(Br(TEXT("ribbon/fold_main"))).SetHovered(Br(TEXT("ribbon/fold_main_hover"))).SetPressed(Br(TEXT("ribbon/fold_main_down"))).SetDisabled(Br(TEXT("ribbon/fold_main_off")));
			break;
		case EButton::FoldDark:
			Size = FVector2f(294.f, 57.f); F = Kai(ESize::ExtraLarge, true); Ink0 = XWTheme::Text;
			Style.SetNormal(Br(TEXT("ribbon/fold_dark"))).SetHovered(Br(TEXT("ribbon/fold_dark_hover"))).SetPressed(Br(TEXT("ribbon/fold_dark"))).SetDisabled(Br(TEXT("ribbon/fold_dark")));
			break;
		case EButton::PaperLine:
		{
			Size = FVector2f(130.f, 46.f); F = Kai(ESize::ExtraLarge, true); Ink0 = WoodText;
			const FSlateRoundedBoxBrush L(FLinearColor::Transparent, 0.f, WoodLine, 1.5f);
			const FSlateRoundedBoxBrush LH(WithAlpha(WoodLine, 0.15f), 0.f, WoodLine, 1.5f);
			Style.SetNormal(L).SetHovered(LH).SetPressed(LH).SetDisabled(L);
			break;
		}
		}
		F.LetterSpacing = 180;   // 4px
		if (InArgs._Width > 0.f) { Size.X = InArgs._Width; }
		FitFont(InArgs._Text, Size.X * (K == EButton::Main || K == EButton::God || K == EButton::FoldMain || K == EButton::FoldDark || K == EButton::Second ? 0.74f : 0.86f), F);   // 缎带两头是尾巴：字只在中间那段
		const float FoldDrop = K == EButton::FoldMain ? 16.f : K == EButton::FoldDark ? 13.f : 0.f;   // 折尾往下垂的那一截：字放在缎带本身上
		Style.SetNormalPadding(FMargin(0.f, 0.f, 0.f, FoldDrop)).SetPressedPadding(FMargin(0.f, 2.f, 0.f, FoldDrop - 2.f));   // 按下沉 2px
		const bool bEnabled = InArgs._bEnabled;
		const FSimpleDelegate OnClicked = InArgs._OnClicked;
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).WidthOverride(Size.X).HeightOverride(Size.Y)
				[
					SAssignNew(Button, SButton).ButtonStyle(&Style).IsEnabled(bEnabled).IsFocusable(false).HAlign(HAlign_Center).VAlign(VAlign_Center)   // 点了不留焦点：Enter 归这一页
					.OnClicked_Lambda([OnClicked]() { OnClicked.ExecuteIfBound(); return FReply::Handled(); })
					[
						SNew(SBox).Padding(FMargin(0.f, (K == EButton::Main || K == EButton::God || K == EButton::FoldMain || K == EButton::FoldDark) ? 10.f : 0.f, InArgs._TextShift * 2.f, 0.f))   // 缎带钮：楷体行框下沿留得多，字看着偏上，往下挪 6 落在正面中线
						[
							SNew(STextBlock).Text(InArgs._Text).Font(F)
							.ColorAndOpacity_Lambda([this, Ink0, bEnabled]()
							{
								if (!bEnabled) { return FSlateColor(OffText); }
								return FSlateColor(Button.IsValid() && Button->IsHovered() && Ink0 == XWTheme::Text ? Cream : Ink0);
							})
						]
					]
				]
			];
		if (!bEnabled && !InArgs._Why.IsEmpty())   // 做不了的不藏，下面写原因；叠在钮下方、不占行高：一排钮同高同基线
		{
			ChildSlot[SNew(SOverlay)
				+ SOverlay::Slot()[V]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, -22.f)[Label(InArgs._Why, Sans(ESize::ExtraSmall), Bad)]];
			return;
		}
		ChildSlot[V];
	}

	// --- P7 页签 ---------------------------------------------------------------

	void STab::Construct(const FArguments& InArgs)
	{
		bOn = InArgs._bOn;
		bDot = InArgs._bDot;
		OnClicked = InArgs._OnClicked;
		FSlateFontInfo F = Kai(ESize::L);
		F.LetterSpacing = 125;   // 2px
		// 图标 + 名 + 数目小牌一行居中（样张 .tab：gap 8；数目不套页签名的字距）
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		if (!InArgs._Icon.IsEmpty())
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)
				[
					SNew(SImage).Image(Image(InArgs._Icon))
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(bOn.Get() ? Cream : IsHovered() ? XWTheme::Text : Dim); })
				]
			];
		}
		H->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(InArgs._Text).Font(F)
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(bOn.Get() ? Cream : IsHovered() ? XWTheme::Text : Dim); })
		];
		if (!InArgs._Count.IsEmpty())
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[CountPill(InArgs._Count, InArgs._bCountRed)];
		}
		ChildSlot
		[
			SNew(SBox).HeightOverride(52.f).Padding(FMargin(10.f, 0.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				H
			]
		];
	}

	int32 STab::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		const bool bSel = bOn.Get();
		PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, bSel ? RedTab : IsHovered() ? XWTheme::Panel2 : Ink2);
		PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, Line2, 1.5f, FLinearColor::Transparent, 0.f, true);   // 不画下边
		if (bSel) { PaintRect(Out, Layer + 1, Geo, FVector2f(1.5f, 1.5f), FVector2f(S.X - 3.f, 3.f), Red); }
		if (bDot)
		{
			PaintCircle(Out, Layer + 1, Geo, FVector2f(S.X - 15.f, 13.f), 7.f, Ink);
			PaintCircle(Out, Layer + 2, Geo, FVector2f(S.X - 15.f, 13.f), 5.f, Red);
		}
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 3, Style, bParentEnabled);
	}

	FReply STab::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
		OnClicked.ExecuteIfBound();
		return FReply::Handled();
	}

	// --- P8 折叠块 -------------------------------------------------------------

	void SFold::Construct(const FArguments& InArgs)
	{
		bOpen = InArgs._bOpen;
		Body = InArgs._Content.Widget;
		FSlateFontInfo F = Kai(ESize::L, true);
		F.LetterSpacing = 125;
		ChildSlot
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder).BorderImage(None()).Padding(FMargin(36.f, 0.f, 14.f, 0.f))
				.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& E)
				{
					if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
					bOpen = !bOpen;
					return FReply::Handled();
				})
				[
					SNew(SBox).MinDesiredHeight(40.f).VAlign(VAlign_Center).Padding(FMargin(0.f, 3.f))   // 至少 40：摘要折成两行时标题栏跟着长高，不裁第二行
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, InArgs._Icon.IsEmpty() ? 0.f : 10.f, 0.f)
						[
							InArgs._Icon.IsEmpty() ? SNullWidget::NullWidget
							: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)[SNew(SImage).Image(Image(InArgs._Icon)).ColorAndOpacity(FSlateColor(Gold))])
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(InArgs._Title, F, Gold)]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(InArgs._bSummaryLeft ? HAlign_Left : HAlign_Right).VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)
						[InArgs._Summary.IsValid() ? InArgs._Summary.ToSharedRef() : SNullWidget::NullWidget]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).Padding(FMargin(16.f, 10.f, 16.f, 12.f)).Visibility_Lambda([this]() { return bOpen ? EVisibility::Visible : EVisibility::Collapsed; })
				[Body.IsValid() ? Body.ToSharedRef() : SNullWidget::NullWidget]
			]
		];
	}

	int32 SFold::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, Ink2);
		PaintRect(Out, Layer, Geo, FVector2f(1.5f, 1.5f), FVector2f(S.X - 3.f, 40.f), XWTheme::Panel2);
		PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, Line2, 1.5f, FLinearColor::Transparent, 0.f);
		// 金三角：收着朝右，展开朝下
		const FVector2f C(22.f, 21.5f);
		TArray<FVector2f> Tri = bOpen
			? TArray<FVector2f>{ C + FVector2f(-6.f, -4.5f), C + FVector2f(6.f, -4.5f), C + FVector2f(0.f, 4.5f) }
			: TArray<FVector2f>{ C + FVector2f(-4.5f, -6.f), C + FVector2f(4.5f, 0.f), C + FVector2f(-4.5f, 6.f) };
		XWC3::PaintPolygon(Out, Layer + 1, Geo, Tri, Gold);
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
	}

	// --- P9、P10 条 ------------------------------------------------------------

	namespace
	{
		class SBarC3 : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SBarC3) {}
				SLATE_ARGUMENT(float, Fraction)
				SLATE_ARGUMENT(FLinearColor, Fill)
				SLATE_ARGUMENT(float, Width)
				SLATE_ARGUMENT(TOptional<FLinearColor>, Right)   // 对比条：右边那一色
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { Frac = FMath::Clamp(A._Fraction, 0.f, 1.f); Fill = A._Fill; W = A._Width; Right = A._Right; }
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(W, 14.f); }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, XWTheme::Slot);
				const FVector2f In(3.f, 3.f), InS = S - FVector2f(6.f, 6.f);
				if (Right.IsSet()) { PaintRect(Out, Layer + 1, Geo, In, InS, Right.GetValue()); }
				PaintRect(Out, Layer + 1, Geo, In, FVector2f(InS.X * Frac, InS.Y), Fill);
				PaintFrame(Out, Layer + 2, Geo, FVector2f::ZeroVector, S, Ink, 1.5f, Line, 1.f);
				return Layer + 2;
			}
		private:
			float Frac = 0.f, W = 220.f;
			FLinearColor Fill;
			TOptional<FLinearColor> Right;
		};
	}

	TSharedRef<SWidget> Bar(float Fraction, const FLinearColor& Fill, float Width)
	{
		return SNew(SBarC3).Fraction(Fraction).Fill(Fill).Width(Width);
	}

	namespace
	{
		/** P10 对比条的条身（样张 00 .cmp）：22 高，我方金渐变、对方紫渐变，分界处一个墨底金框小牌写词 */
		class SCompareBody : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SCompareBody) {}
				SLATE_ARGUMENT(float, Share)
				SLATE_ARGUMENT(float, Width)
				SLATE_ARGUMENT(FText, Word)
			SLATE_END_ARGS()
			void Construct(const FArguments& A)
			{
				Share = FMath::Clamp(A._Share, 0.f, 1.f);
				W = A._Width;
				FSlateFontInfo F = Kai(ESize::S, true);
				// 词牌：先量宽，摆在分界处居中（不出条外）
				const FVector2f WS = FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(A._Word, F)) + FVector2f(16.f, 4.f);
				const float X = FMath::Clamp(W * Share - WS.X * 0.5f, 0.f, FMath::Max(0.f, W - WS.X));
				ChildSlot
				[
					SNew(SBox).WidthOverride(W).HeightOverride(22.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(X, 0.f, 0.f, 0.f))
						[
							SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Gold).Padding(1.5f)
							[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Ink).Padding(FMargin(6.f, 0.f))[Label(A._Word, F, GoldLight)]]
						]
					]
				];
			}
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				const float Split = S.X * Share;
				PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, XWTheme::Slot);
				const FLinearColor OurA = FLinearColor::FromSRGBColor(FColor(0x8a, 0x6a, 0x20)), OurB = Gold;
				const FLinearColor TheirA = FLinearColor::FromSRGBColor(FColor(0x3a, 0x2a, 0x5a)), TheirB = FLinearColor::FromSRGBColor(FColor(0x6a, 0x4a, 0xa0));
				if (Split > 0.f) { PaintHGradient(Out, Layer + 1, Geo, FVector2f(2.f, 2.f), FVector2f(FMath::Max(0.f, Split - 2.f), S.Y - 4.f), OurA, OurB); }
				if (Split < S.X) { PaintHGradient(Out, Layer + 1, Geo, FVector2f(Split, 2.f), FVector2f(FMath::Max(0.f, S.X - Split - 2.f), S.Y - 4.f), TheirB, TheirA); }
				PaintFrame(Out, Layer + 2, Geo, FVector2f::ZeroVector, S, Ink, 1.5f, Line, 1.f);
				return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 3, Style, bParentEnabled);
			}
		private:
			float Share = 0.5f, W = 300.f;
		};
	}

	TSharedRef<SWidget> CompareBar(const FText& Ours, const FText& Theirs, float OursShare, const FText& Word, const FText& Approx, float Width)
	{
		FTipFactory Tip = [Word, Approx](int32) { FTipContent C; C.Title = Word; C.Rows.Add(Label(Approx, Sans(ESize::M), XWTheme::Text)); return C; };
		// 样张：两边名字和条在同一行，词压在分界处
		return SNew(SHoverTip).Tip(Tip)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Label(Ours, Sans(ESize::S), XWTheme::Text)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SCompareBody).Share(OursShare).Width(Width).Word(Word)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(Theirs, Sans(ESize::S), XWTheme::Text)]
		];
	}

	// --- P11 悬停框 ------------------------------------------------------------

	namespace
	{
		class STipFrame : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(STipFrame) {}
				SLATE_DEFAULT_SLOT(FArguments, Content)
				SLATE_ATTRIBUTE(bool, bPinned)
				SLATE_ARGUMENT(float, Width)
				SLATE_ARGUMENT(FMargin, Padding)
			SLATE_END_ARGS()
			void Construct(const FArguments& A)
			{
				bPinned = A._bPinned;
				ChildSlot[SNew(SBox).WidthOverride(A._Width).Padding(A._Padding)[A._Content.Widget]];
			}
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				PaintRect(Out, Layer, Geo, FVector2f(0.f, 8.f), S, Shadow);
				if (bPinned.Get()) { PaintFrame(Out, Layer, Geo, FVector2f(-2.f, -2.f), S + FVector2f(4.f, 4.f), WithAlpha(God, 0.45f), 2.f, FLinearColor::Transparent, 0.f); }
				PaintRect(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, XWTheme::Panel);
				PaintFrame(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, Ink, 2.f, Line, 1.f);
				// 上沿正中一个墨色梯形小舌，指向来源
				const float Cx = S.X * 0.5f;
				XWC3::PaintPolygon(Out, Layer + 2, Geo, { FVector2f(Cx - 23.f, 0.f), FVector2f(Cx + 23.f, 0.f), FVector2f(Cx + 15.f, 12.f), FVector2f(Cx - 15.f, 12.f) }, Ink);
				return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 3, Style, bParentEnabled);
			}
		private:
			TAttribute<bool> bPinned;
		};
	}

	TSharedRef<SWidget> TipBox(const FTipContent& C, TAttribute<bool> bPinned, float Width)
	{
		FSlateFontInfo TF = Kai(ESize::ExtraLarge, true);
		TF.LetterSpacing = 110;
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		if (!C.PinnedLabel.IsEmpty())   // 「已钉住」单独一行、在标题上面（和标题同一行会贴着标题右括号）
		{
			V->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 2.f)
			[
				SNew(STextBlock).Text(C.PinnedLabel).Font(Sans(ESize::ExtraSmall)).ColorAndOpacity(FSlateColor(GodLight))
				.Visibility_Lambda([bPinned]() { return bPinned.Get() ? EVisibility::Visible : EVisibility::Collapsed; })
			];
		}
		V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Label(C.Title, TF, C.bTitleGod ? GodLight : Gold, true)];
		for (const TSharedRef<SWidget>& Row : C.Rows) { V->AddSlot().AutoHeight().Padding(0.f, 1.f)[Row]; }
		if (!C.Flavor.IsEmpty())
		{
			V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Line2))]];
			V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(C.Flavor, Kai(ESize::M), Dim, true)];
		}
		return SNew(STipFrame).bPinned(bPinned).Width(Width).Padding(FMargin(18.f, 22.f, 18.f, 12.f))[V];
	}

	// --- P12 名词虚线 ----------------------------------------------------------

	void STerm::Construct(const FArguments& InArgs)
	{
		Level = FMath::Clamp(InArgs._Level, 1, 2);
		Tip = InArgs._Tip;
		ChildSlot.Padding(0.f, 0.f, 0.f, 3.f)[Label(InArgs._Text, InArgs._Font, InArgs._Color)];
	}

	void STerm::OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E)
	{
		SCompoundWidget::OnMouseEnter(Geo, E);
		HoverStart = FSlateApplication::Get().GetCurrentTime();
	}

	void STerm::Tick(const FGeometry& Geo, const double Now, const float Dt)
	{
		const TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
		if (bShown && (!Host.IsValid() || !Host->GetTip(Level).IsValid())) { bShown = false; }
		if (!IsHovered()) { HoverStart = -1.0; return; }
		if (HoverStart < 0.0) { HoverStart = Now; }
		if (bShown || !Tip || !Host.IsValid() || Now - HoverStart < 0.4) { return; }
		bShown = true;
		const int32 L = Level;
		TWeakPtr<SXWLayerHost> WeakHost = Host;
		Host->ShowTip(L, TipBox(Tip(L), TAttribute<bool>::CreateLambda([WeakHost, L]() { const TSharedPtr<SXWLayerHost> H = WeakHost.Pin(); return H.IsValid() && H->IsPinned(L); })), Geo, SharedThis(this));
	}

	int32 STerm::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const int32 L = SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer, Style, bParentEnabled);
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		PaintDashes(Out, L + 1, Geo, FVector2f(0.f, S.Y - 1.f), FVector2f(S.X, S.Y - 1.f), God, 1.5f, 4.f, 3.f);
		return L + 1;
	}

	// --- P13 链接 --------------------------------------------------------------

	void SLink::Construct(const FArguments& InArgs)
	{
		OnClicked = InArgs._OnClicked;
		Menu = InArgs._Menu;
		ChildSlot.Padding(0.f, 0.f, 0.f, 3.f)
		[
			SNew(STextBlock).Text(InArgs._Text).Font(InArgs._Font)
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(IsHovered() ? GoldLight : XWTheme::Text); })
		];
	}

	int32 SLink::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const int32 L = SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer, Style, bParentEnabled);
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		PaintDashes(Out, L + 1, Geo, FVector2f(0.f, S.Y - 1.f), FVector2f(S.X, S.Y - 1.f), IsHovered() ? GoldLight : WithAlpha(Gold, 0.75f), 1.5f, 1.5f, 2.f);
		return L + 1;
	}

	FReply SLink::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
	{
		if (E.GetEffectingButton() == EKeys::LeftMouseButton) { OnClicked.ExecuteIfBound(); return FReply::Handled(); }
		if (E.GetEffectingButton() == EKeys::RightMouseButton && Menu)
		{
			if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true)) { Host->ShowMenu(Menu(), E.GetScreenSpacePosition()); }
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	// --- P14 右键菜单 ----------------------------------------------------------

	namespace
	{
		class SMenuRow : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SMenuRow) {}
				SLATE_ARGUMENT(FMenuItem, Item)
			SLATE_END_ARGS()
			void Construct(const FArguments& A)
			{
				Item = A._Item;
				const FLinearColor Off = FLinearColor::FromSRGBColor(FColor(0x6b, 0x60, 0x68));
				const FLinearColor IconC = !Item.bEnabled ? Off : Item.bPower ? GodLight : XWTheme::Text;
				ChildSlot
				[
					SNew(SBox).MinDesiredHeight(36.f).Padding(FMargin(14.f, 0.f)).VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)[SNew(SImage).Image(Image(TEXT("menu/") + Item.Icon)).ColorAndOpacity(FSlateColor(IconC))]]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(Item.Text).Font(Sans(ESize::B, true))   // 样张 .ctx .it：黑体 15 粗
							.ColorAndOpacity_Lambda([this, Off]() { return FSlateColor(!Item.bEnabled ? Off : IsHovered() ? Cream : XWTheme::Text); })
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
						[Label(Item.Note, Sans(ESize::ExtraSmall), !Item.bEnabled ? Bad : Item.bPower ? GodLight : Dim)]
					]
				];
			}
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				if (Item.bEnabled && IsHovered())   // 悬停：左 3px 神紫竖条 + 紫渐变
				{
					const FVector2f S = FVector2f(Geo.GetLocalSize());
					PaintHGradient(Out, Layer, Geo, FVector2f::ZeroVector, S, WithAlpha(God, 0.35f), WithAlpha(God, 0.f), FMath::Clamp(FMath::CeilToInt(S.X / 2.f), 32, 400));
					PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, FVector2f(3.f, S.Y), God);
				}
				return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
			}
			virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
			{
				if (!Item.bEnabled) { return FReply::Handled(); }
				if (E.GetEffectingButton() == EKeys::LeftMouseButton)
				{
					Item.OnClicked.ExecuteIfBound();
					if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->CloseMenu(); }
				}
				return FReply::Handled();
			}
		private:
			FMenuItem Item;
		};

		TSharedRef<SWidget> Separator()
		{
			return SNew(SBox).HeightOverride(1.f).Padding(0.f)[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Line2))];
		}
	}

	TSharedRef<SWidget> ContextMenu(const TSharedRef<SWidget>& Header, const TArray<FMenuItem>& Items, float Width)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(14.f, 0.f, 14.f, 6.f)[Header]
			+ SVerticalBox::Slot().AutoHeight()[Separator()];
		for (const FMenuItem& It : Items)
		{
			if (It.bSeparatorBefore) { V->AddSlot().AutoHeight().Padding(0.f, 4.f)[Separator()]; }
			V->AddSlot().AutoHeight()[SNew(SMenuRow).Item(It)];
		}
		return SNew(STipFrame).Width(Width).bPinned(false).Padding(FMargin(0.f, 14.f, 0.f, 8.f))[V];
	}

	// --- P15 警报行 ------------------------------------------------------------

	namespace
	{
		class SAlertDot : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SAlertDot) {}
				SLATE_ARGUMENT(FAlert, Alert)
			SLATE_END_ARGS()
			void Construct(const FArguments& A)
			{
				Alert = A._Alert;
				const FLinearColor C = Alert.bRed ? Red : WarnMinor;   // 警告两级：最急红、要紧橙
				TSharedRef<SOverlay> O = SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[SNew(SBox).WidthOverride(22.f).HeightOverride(22.f)[SNew(SImage).Image(Image(Alert.Icon.Contains(TEXT("/")) ? Alert.Icon : TEXT("alert/") + Alert.Icon)).ColorAndOpacity(FSlateColor(Cream))]];
				if (Alert.Count > 0)
				{
					O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -8.f, -8.f, 0.f))
					[
						SNew(SBorder).BorderImage(Round(9.f)).BorderBackgroundColor(Ink).Padding(2.f)
						[
							SNew(SBorder).BorderImage(Round(7.f)).BorderBackgroundColor(C).Padding(FMargin(4.f, 0.f))
							[Label(FText::AsNumber(Alert.Count), Sans(ESize::ExtraSmall, true), Ink)]
						]
					];
				}
				ChildSlot[SNew(SBox).WidthOverride(44.f).HeightOverride(44.f)[O]];
			}
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FLinearColor C = Alert.bRed ? Red : WarnMinor;   // 警告两级：最急红、要紧橙
				const FVector2f Ctr = FVector2f(Geo.GetLocalSize()) * 0.5f;
				if (IsHovered()) { PaintCircle(Out, Layer, Geo, Ctr, 29.f, WithAlpha(C, 0.35f)); }
				PaintCircle(Out, Layer, Geo, Ctr, 22.f, C);      // 外 2px 色环
				PaintCircle(Out, Layer + 1, Geo, Ctr, 20.f, Ink);   // 3px 墨框
				PaintCircle(Out, Layer + 2, Geo, Ctr, 17.f, XWTheme::Slot);
				return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 3, Style, bParentEnabled);
			}
			virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
			{
				if (Timer.Tick(IsHovered(), Now, 1))
				{
					FTipContent T; T.Title = Alert.Line;
					for (int32 I = 0; I < Alert.More.Num() && I < 5; ++I) { T.Rows.Add(Label(Alert.More[I], Sans(ESize::S), XWTheme::Text, true, 260.f)); }
					if (Alert.More.Num() > 5) { T.Rows.Add(Label(FText::Format(XWText::Get(TEXT("UI.Hud.AlertMore")), FText::AsNumber(Alert.More.Num() - 5)), Sans(ESize::ExtraSmall), Dim)); }
					if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->ShowTip(1, TipBox(T, false), Geo, SharedThis(this)); }
				}
			}
			virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
			{
				if (E.GetEffectingButton() == EKeys::LeftMouseButton && Alert.OnClicked.IsBound()) { Alert.OnClicked.Execute(); return FReply::Handled(); }
				if (E.GetEffectingButton() == EKeys::RightMouseButton && Alert.OnIgnore.IsBound())
				{
					FMenuItem M;
					M.Icon = TEXT("locate");
					M.Text = XWText::Get(TEXT("UI.Hud.Ignore"));
					M.OnClicked = Alert.OnIgnore;
					if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->ShowMenu(ContextMenu(Label(Alert.Line, Sans(ESize::S), Cream, true, 212.f), { M }, 240.f), E.GetScreenSpacePosition()); }
					return FReply::Handled();
				}
				return FReply::Unhandled();
			}
		private:
			FAlert Alert;
			FHoverTimer Timer;
		};
	}

	TSharedRef<SWidget> AlertRow(const FText& LabelText, const TArray<FAlert>& Alerts)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[Label(LabelText, Sans(ESize::ExtraSmall), Dim)];
		for (const FAlert& A : Alerts) { H->AddSlot().AutoWidth().Padding(5.f, 0.f)[SNew(SAlertDot).Alert(A)]; }
		return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 209))).Padding(FMargin(14.f, 4.f))[H];
	}

	// --- P16 页头格 ------------------------------------------------------------

	namespace
	{
		class SCellFrame : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SCellFrame) {}
				SLATE_DEFAULT_SLOT(FArguments, Content)
				SLATE_ARGUMENT(bool, bYear)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { bYear = A._bYear; ChildSlot[SNew(SBox).HeightOverride(44.f).Padding(FMargin(14.f, 0.f, bYear ? 26.f : 14.f, 0.f)).VAlign(VAlign_Center)[A._Content.Widget]]; }
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				if (bYear)   // 朱底，右端斜切
				{
					XWC3::PaintPolygon(Out, Layer, Geo, { FVector2f(0.f, 0.f), FVector2f(S.X, 0.f), FVector2f(S.X * 0.94f, S.Y * 0.5f), FVector2f(S.X, S.Y), FVector2f(0.f, S.Y) }, Red);
				}
				else
				{
					PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, XWTheme::Panel);
					PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, Ink, 1.5f, IsHovered() ? Gold : Line, 1.f);
				}
				return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
			}
		private:
			bool bYear = false;
		};
	}

	TSharedRef<SWidget> Cell(const FText& LabelText, const FText& Value, const FText& Sub, bool bYear, bool bGodValue)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		if (bYear)
		{
			FSlateFontInfo F = Kai(ESize::Heading3, true);
			F.LetterSpacing = 136;
			H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(Value, F, Cream)];
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 3.f, 0.f, 0.f)[Label(Sub, Sans(ESize::ExtraSmall), FLinearColor::FromSRGBColor(FColor(0xff, 0xe3, 0xdc)))];
		}
		else
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 2.f, 8.f, 0.f)[Label(LabelText, Sans(ESize::ExtraSmall), Dim)];
			H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(Value, Sans(ESize::ExtraLarge, true), bGodValue ? GodLight : Cream)];
			if (!Sub.IsEmpty()) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 3.f, 0.f, 0.f)[Label(Sub, Sans(ESize::ExtraSmall), Up)]; }
		}
		return SNew(SCellFrame).bYear(bYear)[H];
	}

	TSharedRef<SWidget> CountPill(const FText& N, bool bRed)
	{
		return SNew(SBox).MinDesiredWidth(20.f).HeightOverride(20.f)
		[
			SNew(SBorder).BorderImage(Round(10.f)).BorderBackgroundColor(bRed ? Red : Line3).Padding(FMargin(5.f, 0.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[Label(N, Sans(ESize::ExtraSmall, true), Cream)]
		];
	}

	TSharedRef<SWidget> IconDisc(const FString& Icon, float Size, const FLinearColor& Tint, const FString& Ring)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Image(Ring))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(Size * 0.5f).HeightOverride(Size * 0.5f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(Tint))]]
		];
	}

	TSharedRef<SWidget> IconCell(const FIconCell& C)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		if (!C.Icon.IsEmpty())
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[IconDisc(C.Icon, 30.f)];
		}
		if (C.Tip)
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 2.f, 8.f, 0.f)[SNew(STerm).Text(C.Label).Tip(C.Tip).Font(Sans(ESize::ExtraSmall)).Color(Dim)];
		}
		else
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 2.f, 8.f, 0.f)[Label(C.Label, Sans(ESize::ExtraSmall), Dim)];
		}
		H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(C.Value, Sans(ESize::ExtraLarge, true), C.ValueColor.A > 0.f ? C.ValueColor : Cream)];
		if (!C.Sub.IsEmpty()) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 3.f, 0.f, 0.f)[Label(C.Sub, Sans(ESize::ExtraSmall), Up)]; }
		return SNew(SCellFrame).bYear(false)[H];
	}

	namespace
	{
		/** 一道从左往右渐隐的金线（小标题后面） */
		class SFadeLine : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SFadeLine) {}
			SLATE_END_ARGS()
			void Construct(const FArguments&) {}
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(40.0, 1.0); }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				PaintHGradient(Out, Layer, Geo, FVector2f::ZeroVector, FVector2f(S.X, 1.f), WithAlpha(Gold, 0.6f), WithAlpha(Gold, 0.f));
				return Layer;
			}
		};

		class SCheckMark : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SCheckMark) : _Kind(ECheck::Ok), _Size(18.f) {}
				SLATE_ARGUMENT(ECheck, Kind)
				SLATE_ARGUMENT(float, Size)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { Kind = A._Kind; Sz = A._Size; }
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Sz, Sz); }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const float K = static_cast<float>(Geo.GetLocalSize().X) / 18.f;
				switch (Kind)
				{
				case ECheck::Ok:
					PaintLine(Out, Layer, Geo, FVector2f(3.f, 9.5f) * K, FVector2f(7.5f, 14.f) * K, Good, 2.4f * K);
					PaintLine(Out, Layer, Geo, FVector2f(7.f, 14.f) * K, FVector2f(15.f, 4.f) * K, Good, 2.4f * K);
					break;
				case ECheck::No:
					PaintLine(Out, Layer, Geo, FVector2f(4.f, 4.f) * K, FVector2f(14.f, 14.f) * K, Bad, 2.4f * K);
					PaintLine(Out, Layer, Geo, FVector2f(14.f, 4.f) * K, FVector2f(4.f, 14.f) * K, Bad, 2.4f * K);
					break;
				case ECheck::Lock:
					PaintRect(Out, Layer, Geo, FVector2f(4.f, 8.f) * K, FVector2f(10.f, 8.f) * K, OffText);
					PaintLine(Out, Layer, Geo, FVector2f(6.5f, 8.f) * K, FVector2f(6.5f, 5.f) * K, OffText, 1.8f * K);
					PaintLine(Out, Layer, Geo, FVector2f(11.5f, 8.f) * K, FVector2f(11.5f, 5.f) * K, OffText, 1.8f * K);
					PaintLine(Out, Layer, Geo, FVector2f(6.5f, 5.f) * K, FVector2f(9.f, 2.8f) * K, OffText, 1.8f * K);
					PaintLine(Out, Layer, Geo, FVector2f(9.f, 2.8f) * K, FVector2f(11.5f, 5.f) * K, OffText, 1.8f * K);
					break;
				}
				return Layer;
			}
		private:
			ECheck Kind = ECheck::Ok;
			float Sz = 18.f;
		};
	}

	TSharedRef<SWidget> GoldHeading(const FText& Heading)
	{
		FSlateFontInfo F = Kai(ESize::B, true);
		F.LetterSpacing = 125;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Heading, F, Gold)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(12.f, 2.f, 0.f, 0.f)[SNew(SFadeLine)];
	}

	TSharedRef<SWidget> CheckMark(ECheck Kind, float Size)
	{
		return SNew(SCheckMark).Kind(Kind).Size(Size);
	}

	// --- P17 ~ P21 -------------------------------------------------------------

	TSharedRef<SWidget> Picture(const FString& Name, float Size)
	{
		const FSlateBrush* B = Image(Name);
		const FVector2f S = B ? FVector2f(B->ImageSize) : FVector2f(16.f, 16.f);
		const float W = Size > 0.f ? Size : S.X;
		const float H = Size > 0.f ? Size * S.Y / FMath::Max(1.f, S.X) : S.Y;
		return SNew(SBox).WidthOverride(W).HeightOverride(H)[SNew(SImage).Image(B)];
	}

	TSharedRef<SWidget> Portrait(const FString& Frame, const FLinearColor& Face, float Size)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("frame/") + Frame))]
			+ SOverlay::Slot().Padding(Size * 0.16f)[SNew(SImage).Image(Image(TEXT("frame/bust"))).ColorAndOpacity(FSlateColor(Face))]
		];
	}

	namespace
	{
		class SCloseX : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SCloseX) {}
			SLATE_END_ARGS()
			void Construct(const FArguments&) {}
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(40.0, 40.0); }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const float K = static_cast<float>(Geo.GetLocalSize().X) / 76.f;   // 样张的 viewBox 76
				PaintLine(Out, Layer, Geo, FVector2f(28.f, 28.f) * K, FVector2f(48.f, 48.f) * K, Gold, 3.f * K);
				PaintLine(Out, Layer, Geo, FVector2f(48.f, 28.f) * K, FVector2f(28.f, 48.f) * K, Gold, 3.f * K);
				return Layer;
			}
		};
	}

	TSharedRef<SWidget> Scroll(const TSharedRef<SWidget>& Content, float Width, bool bDark, const FMargin& Padding)
	{
		auto Fill = [](const FLinearColor& Col, float W, float H)
		{
			return SNew(SBox).WidthOverride(W > 0.f ? FOptionalSize(W) : FOptionalSize()).HeightOverride(H > 0.f ? FOptionalSize(H) : FOptionalSize())
				[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col))];
		};
		auto Rod = [&Fill, Width]()
		{
			return SNew(SBox).WidthOverride(Width + 56.f).HeightOverride(22.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().Padding(FMargin(14.f, 3.f))[Fill(WoodDark, 0.f, 0.f)]
					+ SOverlay::Slot().VAlign(VAlign_Center).Padding(FMargin(14.f, 0.f))[Fill(WoodLine, 0.f, 2.f)]
					+ SOverlay::Slot().HAlign(HAlign_Left)[Fill(Gold, 18.f, 22.f)]
					+ SOverlay::Slot().HAlign(HAlign_Right)[Fill(Gold, 18.f, 22.f)]
				];
		};
		// 端正的纸页（3 黑边 + 2 木色内线 + 纸色底，卷上的字是木墨色）；密令卷是面板色底、银字。不借批阅文书桌上那张歪放的纸 docs/paper（整页会是斜的）
		TSharedRef<SWidget> Paper = bDark
			? StaticCastSharedRef<SWidget>(SNew(SOverlay) + SOverlay::Slot()[Fill(Ink2, 0.f, 0.f)] + SOverlay::Slot().Padding(3.f)[Fill(Panel, 0.f, 0.f)])
			: StaticCastSharedRef<SWidget>(SNew(SOverlay)
				+ SOverlay::Slot()[Fill(Ink, 0.f, 0.f)]
				+ SOverlay::Slot().Padding(3.f)[Fill(WoodLine, 0.f, 0.f)]
				+ SOverlay::Slot().Padding(5.f)[Fill(FLinearColor::FromSRGBColor(FColor(0xe9, 0xdc, 0xbc)), 0.f, 0.f)]);
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Rod()]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SBox).WidthOverride(Width)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[Paper]
					+ SOverlay::Slot().Padding(Padding)[Content]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Rod()];
	}

	TSharedRef<SWidget> CloseButton(FSimpleDelegate OnClicked)
	{
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked_Lambda([OnClicked]() { OnClicked.ExecuteIfBound(); return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(40.f).HeightOverride(40.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring")))]
					+ SOverlay::Slot()[SNew(SCloseX)]
				]
			];
	}

	namespace
	{
		class SQuoteFrame : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SQuoteFrame) {}
				SLATE_DEFAULT_SLOT(FArguments, Content)
				SLATE_ARGUMENT(bool, bVoice)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { bVoice = A._bVoice; ChildSlot[A._Content.Widget]; }
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				const FLinearColor C = bVoice ? Voice : God;
				PaintHGradient(Out, Layer, Geo, FVector2f::ZeroVector, S, WithAlpha(C, 0.16f), WithAlpha(Ink2, 0.9f), FMath::Clamp(FMath::CeilToInt(S.X / 2.f), 32, 400));   // 一段 2px 以内，看不出色带
				PaintFrame(Out, Layer + 1, Geo, FVector2f::ZeroVector, S,
					bVoice ? FLinearColor::FromSRGBColor(FColor(0x2a, 0x5a, 0x50)) : FLinearColor::FromSRGBColor(FColor(0x3c, 0x2f, 0x5a)), 1.5f, FLinearColor::Transparent, 0.f);
				return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
			}
		private:
			bool bVoice = false;
		};
	}

	namespace
	{
		FSlateFontInfo QuoteGlyphFont() { FSlateFontInfo F = Kai(ESize::Heading1, true); F.Size = 46.f; return F; }
	}

	TSharedRef<SWidget> Quote(const FText& InText, bool bVoice, float Width)
	{
		const FLinearColor C = bVoice ? FLinearColor::FromSRGBColor(FColor(0xc8, 0xf5, 0xea)) : GodText;
		return SNew(SBox).WidthOverride(Width)
		[
			SNew(SQuoteFrame).bVoice(bVoice)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(14.f, 2.f, 10.f, 0.f)   // 样张：左上一个大引号
				[SNew(SBox).WidthOverride(28.f).HeightOverride(44.f)[Label(FText::FromString(TEXT("\u201C")), QuoteGlyphFont(), bVoice ? Voice : GodLight)]]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 12.f, 18.f, 12.f)[Label(InText, bVoice ? VoiceFont(ESize::ExtraLarge) : Kai(ESize::ExtraLarge), C, true)]
			]
		];
	}

	TSharedRef<SWidget> Keys(const TArray<FKeyHint>& Pairs)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		static FSlateRoundedBoxBrush Cap(FLinearColor::Transparent, 4.f, FLinearColor::FromSRGBColor(FColor(0xa8, 0x9a, 0x86)), 1.5f);
		for (const FKeyHint& P : Pairs)
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 5.f, 0.f)
			[SNew(SBorder).BorderImage(&Cap).Padding(FMargin(6.f, 1.f))[Label(P.Key, Sans(ESize::ExtraSmall), Cream)]];
			H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(P.Text, Sans(ESize::ExtraSmall), Dim)];
		}
		static FSlateRoundedBoxBrush Back(WithAlpha(XWTheme::Ink, 0.62f), 4.f);   // 压在地图上也看得清（选首都这类贴地图的页）
		return SNew(SBorder).BorderImage(&Back).Padding(FMargin(0.f, 3.f, 10.f, 3.f))[H];
	}
	// --- 临世外壳的部件 ---------------------------------------

	namespace
	{
		class SSegBars : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SSegBars) {}
				SLATE_ATTRIBUTE(int32, Count)
				SLATE_ATTRIBUTE(int32, Current)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { Count = A._Count; Current = A._Current; }
			virtual FVector2D ComputeDesiredSize(float) const override { const int32 N = FMath::Max(1, Count.Get()); return FVector2D(N * 40.0 + (N - 1) * 6.0, 14.0); }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const int32 N = Count.Get(), Cur = Current.Get();
				for (int32 I = 0; I < N; ++I)
				{
					const FLinearColor C = I < Cur ? FLinearColor::FromSRGBColor(FColor(0x8a, 0x1a, 0x26)) : I == Cur ? Red : Line3;
					PaintRect(Out, Layer, Geo, FVector2f(I * 46.f, 5.f), FVector2f(40.f, 5.f), C);
				}
				return Layer;
			}
		private:
			TAttribute<int32> Count, Current;
		};

		class SPipRow : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SPipRow) {}
				SLATE_ATTRIBUTE(int32, Total)
				SLATE_ATTRIBUTE(int32, Used)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { Total = A._Total; Used = A._Used; }
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(FMath::Max(1, Total.Get()) * 16.0, 16.0); }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const int32 N = Total.Get(), U = Used.Get();
				for (int32 I = 0; I < N; ++I)
				{
					const FVector2f C(I * 16.f + 8.f, 8.f);   // 用了的从右边灭
					XWC3::PaintPolygon(Out, Layer, Geo, { C + FVector2f(0.f, -6.5f), C + FVector2f(6.5f, 0.f), C + FVector2f(0.f, 6.5f), C + FVector2f(-6.5f, 0.f) }, I < N - U ? Red : Line3);
				}
				return Layer;
			}
		private:
			TAttribute<int32> Total, Used;
		};
	}

	TSharedRef<SWidget> WithTip(const TSharedRef<SWidget>& Content, FTipFactory Tip)
	{
		return SNew(SHoverTip).Tip(Tip)[Content];
	}

	TSharedRef<SWidget> SegmentBars(TAttribute<int32> Count, TAttribute<int32> Current, TAttribute<FText> Name, FTipFactory Tip)
	{
		FSlateFontInfo F = Kai(ESize::L, true);
		F.LetterSpacing = 125;
		return SNew(SHoverTip).Tip(Tip)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)[SNew(SSegBars).Count(Count).Current(Current)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(Name).Font(F).ColorAndOpacity(FSlateColor(Cream))]
		];
	}

	TSharedRef<SWidget> Pips(const FText& Name, TAttribute<int32> Total, TAttribute<int32> Used, FTipFactory Tip)
	{
		return SNew(SHoverTip).Tip(Tip)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 3.f)[Label(Name, Sans(ESize::L), Cream)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SPipRow).Total(Total).Used(Used)]
		];
	}

	namespace
	{
		/** 祈愿栏的空位：虚线圆（样张 03 的 .tok.empty） */
		class SEmptySlot : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SEmptySlot) {}
			SLATE_END_ARGS()
			void Construct(const FArguments&) {}
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(54.0, 54.0); }
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				const FVector2f C = S * 0.5f;
				const float R = FMath::Min(S.X, S.Y) * 0.5f - 2.f;
				for (int32 I = 0; I < 24; I += 2)   // 12 段虚线
				{
					TArray<FVector2f> Pts;
					for (int32 K = 0; K <= 4; ++K)
					{
						const float A = (I + K * 0.25f) * UE_TWO_PI / 24.f;
						Pts.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R);
					}
					FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(FColor(0x4b, 0x3f, 0x55)), true, 2.f);
				}
				return Layer;
			}
		};
	}

	namespace
	{
		/** 栏里一份小牌：没动就松开 = 左键；按着拖 = 拖这一份（FPetitionDragOp） */
		class SRackToken : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SRackToken) : _Thread(INDEX_NONE) {}
				SLATE_DEFAULT_SLOT(FArguments, Content)
				SLATE_ARGUMENT(int32, Thread)
				SLATE_ARGUMENT(FString, Icon)
				SLATE_EVENT(FSimpleDelegate, OnClicked)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { Thread = A._Thread; Icon = A._Icon; OnClicked = A._OnClicked; ChildSlot[A._Content.Widget]; }
			virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
			{
				if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
				return Thread != INDEX_NONE ? FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton).CaptureMouse(SharedThis(this)) : FReply::Handled().CaptureMouse(SharedThis(this));
			}
			virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
			{
				if (E.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture()) { return FReply::Unhandled(); }
				OnClicked.ExecuteIfBound();
				return FReply::Handled().ReleaseMouseCapture();
			}
			virtual FReply OnDragDetected(const FGeometry& Geo, const FPointerEvent& E) override
			{
				return FReply::Handled().ReleaseMouseCapture().BeginDragDrop(FPetitionDragOp::New(Thread, Icon));
			}
			virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
		private:
			int32 Thread = INDEX_NONE;
			FString Icon;
			FSimpleDelegate OnClicked;
		};
	}

	void SRack::Construct(const FArguments& InArgs)
	{
		ChildSlot.Padding(FMargin(12.f, 74.f, 12.f, 16.f))[SAssignNew(List, SVerticalBox)];
	}

	void SRack::SetTokens(const TArray<FRackToken>& Tokens)
	{
		Count = Tokens.Num();
		List->ClearChildren();
		List->SetVisibility(bCollapsed ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
		constexpr int32 MaxShown = 8;
		for (int32 I = 0; I < Tokens.Num() && I < MaxShown; ++I)
		{
			const FRackToken T = Tokens[I];
			if (T.bEmpty)   // 空位：虚线圆（呈册段还没收下）
			{
				List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 10.f)[SNew(SBox).WidthOverride(58.f).HeightOverride(58.f)[SNew(SEmptySlot)]];
				continue;
			}
			TSharedRef<SOverlay> O = SNew(SOverlay);
			if (T.bCurrent) { O->AddSlot().Padding(FMargin(-5.f))[SNew(SImage).Image(Image(TEXT("seal/medring"))).ColorAndOpacity(FSlateColor(GoldLight))]; }   // 正在处理：外圈金光
			O->AddSlot()[SNew(SImage).Image(Image(TEXT("seal/medal")))];
			O->AddSlot().Padding(12.f)[SNew(SImage).Image(Image(TEXT("icon/") + T.Icon)).ColorAndOpacity(FSlateColor(Cream))];
			if (T.bUrgent) { O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -4.f, -6.f, 0.f))[SNew(SBox).WidthOverride(22.f).HeightOverride(22.f)[SNew(SImage).Image(Image(TEXT("seal/wax")))]]; }
			FTipFactory Tip = T.Tip
				? FTipFactory([T](int32) { return T.Tip(); })
				: FTipFactory([T](int32) { FTipContent C; C.Title = T.Title; C.Rows.Add(Label(T.Line, Sans(ESize::M), XWTheme::Text, true)); return C; });
			List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHoverTip).Tip(Tip)
				[
					SNew(SRackToken).Thread(T.Thread).Icon(T.Icon).OnClicked(T.OnClicked)
					[SNew(SBox).WidthOverride(58.f).HeightOverride(58.f)[O]]
				]
			];
		}
		if (Tokens.Num() > MaxShown)
		{
			List->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label(FText::FromString(FString::Printf(TEXT("+%d"), Tokens.Num() - MaxShown)), Sans(ESize::S, true), Dim)];
		}
	}

	FReply SRack::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
	{
		const FVector2f P = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition()));
		if (E.GetEffectingButton() != EKeys::LeftMouseButton || P.Y > 70.f) { return FReply::Unhandled(); }   // 栏头与下拉钮那一截
		bCollapsed = !bCollapsed;
		List->SetVisibility(bCollapsed ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
		return FReply::Handled();
	}

	int32 SRack::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		PaintRect(Out, Layer, Geo, FVector2f(0.f, 8.f), S, Shadow);
		PaintRect(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, XWTheme::Panel2);
		PaintFrame(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, Ink, 2.f, Line, 1.f);
		PaintDashedRect(Out, Layer + 1, Geo, FVector2f(6.f, 6.f), S - FVector2f(12.f, 12.f), GoldLine, 4.f);
		// 栏头：rackhd + 件数红章 + 下面一个墨色小舌
		const FSlateBrush* Hd = Image(TEXT("deco/rackhd"));
		const float Cx = S.X * 0.5f;
		if (Hd) { FSlateDrawElement::MakeBox(Out, Layer + 2, Geo.ToPaintGeometry(FVector2f(48.f, 42.f), FSlateLayoutTransform(FVector2f(Cx - 24.f, 10.f))), Hd); }
		XWC3::PaintPolygon(Out, Layer + 2, Geo, { FVector2f(Cx - 22.f, 52.f), FVector2f(Cx + 22.f, 52.f), FVector2f(Cx + 14.f, 66.f), FVector2f(Cx - 14.f, 66.f) }, Ink);
		if (bCollapsed) { XWC3::PaintPolygon(Out, Layer + 3, Geo, { FVector2f(Cx - 3.f, 53.f), FVector2f(Cx + 3.f, 58.f), FVector2f(Cx - 3.f, 63.f) }, Gold); }
		else { XWC3::PaintPolygon(Out, Layer + 3, Geo, { FVector2f(Cx - 6.f, 55.f), FVector2f(Cx + 6.f, 55.f), FVector2f(Cx, 61.f) }, Gold); }
		if (Count > 0)
		{
			PaintCircle(Out, Layer + 3, Geo, FVector2f(S.X - 16.f, 16.f), 12.f, Ink);
			PaintCircle(Out, Layer + 4, Geo, FVector2f(S.X - 16.f, 16.f), 10.f, Red);
			const FString N = FString::FromInt(Count);
			const FSlateFontInfo F = Kai(ESize::S, true);
			const TSharedRef<FSlateFontMeasure> M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FVector2f TS = FVector2f(M->Measure(N, F));
			FSlateDrawElement::MakeText(Out, Layer + 5, Geo.ToPaintGeometry(TS, FSlateLayoutTransform(FVector2f(S.X - 16.f, 16.f) - TS * 0.5f)), N, F, ESlateDrawEffect::None, Cream);
		}
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 6, Style, bParentEnabled);
	}

	void SHubRow::Construct(const FArguments& InArgs)
	{
		bEnabled = InArgs._bEnabled;
		bSelected = InArgs._bSelected;
		OnClicked = InArgs._OnClicked;
		OnThreadDropped = InArgs._OnThreadDropped;
		OnHovered = InArgs._OnHovered;
		FSlateFontInfo NF = Kai(ESize::ExtraLarge, true);
		NF.LetterSpacing = 220;
		const FLinearColor Off = FLinearColor::FromSRGBColor(FColor(0x6b, 0x60, 0x68));
		TSharedRef<SHorizontalBox> Right = SNew(SHorizontalBox);
		if (!bEnabled) { Right->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(InArgs._Why, Sans(ESize::B), Bad)]; }
		else
		{
			if (!InArgs._Prefix.IsEmpty()) { Right->AddSlot().AutoWidth().VAlign(VAlign_Bottom).Padding(0.f, 0.f, 4.f, 3.f)[Label(InArgs._Prefix, Sans(ESize::S), Cream)]; }
			if (!InArgs._Count.IsEmpty()) { Right->AddSlot().AutoWidth().VAlign(VAlign_Bottom).Padding(0.f, 0.f, 4.f, 0.f)[Label(InArgs._Count, Kai(ESize::Heading3, true), Gold)]; }
			Right->AddSlot().AutoWidth().VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 3.f)[Label(InArgs._Unit, Sans(ESize::S), Cream)];
		}
		const FString Icon = InArgs._Icon;
		ChildSlot
		[
			SNew(SBox).HeightOverride(82.f).Padding(FMargin(18.f, 0.f, 22.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
				[
					SNew(SBox).WidthOverride(56.f).HeightOverride(56.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SImage).Image_Lambda([this]() { return Image(bSelected.Get() ? TEXT("seal/medred") : TEXT("seal/medring")); })]
						+ SOverlay::Slot().Padding(15.f)[SNew(SImage).Image(Image(TEXT("icon/") + Icon)).ColorAndOpacity_Lambda([this, Off]() { return FSlateColor(!bEnabled ? Off : bSelected.Get() ? Cream : Gold); })]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(InArgs._Name).Font(NF).ColorAndOpacity_Lambda([this, Off]() { return FSlateColor(bEnabled ? Cream : Off); })]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(InArgs._Desc, Sans(ESize::S), bEnabled ? XWTheme::Text : Off)]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Right]
			]
		];
	}

	int32 SHubRow::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
	{
		const FVector2f S = FVector2f(Geo.GetLocalSize());
		const float Cut = 12.f;   // 两头斜切（样张 05 的行）
		const bool bSel = bSelected.Get() && bEnabled;
		const FLinearColor Fill = bSel ? RedDeep : IsHovered() && bEnabled ? XWTheme::Panel : FLinearColor::FromSRGBColor(FColor(0x12, 0x0e, 0x14));
		XWC3::PaintPolygon(Out, Layer, Geo, { FVector2f(0.f, 0.f), FVector2f(S.X, 0.f), FVector2f(S.X - Cut, S.Y), FVector2f(Cut, S.Y) }, Fill);
		if (bSel)
		{
			XWC3::PaintPolygon(Out, Layer + 1, Geo, { FVector2f(0.f, 0.f), FVector2f(S.X, 0.f), FVector2f(S.X - Cut * 0.5f, S.Y * 0.5f), FVector2f(Cut * 0.5f, S.Y * 0.5f) }, WithAlpha(Red, 0.55f));
		}
		if (bDropHot) { PaintFrame(Out, Layer + 1, Geo, FVector2f::ZeroVector, FVector2f(Geo.GetLocalSize()), GoldLight, 2.f, FLinearColor::Transparent, 0.f); }   // 拖着一份祈愿停在上面
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
	}

	void SHubRow::OnDragEnter(const FGeometry& Geo, const FDragDropEvent& E)
	{
		bDropHot = bEnabled && E.GetOperationAs<FPetitionDragOp>().IsValid();
	}

	void SHubRow::OnDragLeave(const FDragDropEvent& E)
	{
		bDropHot = false;
	}

	FReply SHubRow::OnDrop(const FGeometry& Geo, const FDragDropEvent& E)
	{
		bDropHot = false;
		const TSharedPtr<FPetitionDragOp> Op = E.GetOperationAs<FPetitionDragOp>();
		if (!Op.IsValid() || !bEnabled) { return FReply::Unhandled(); }
		OnThreadDropped.ExecuteIfBound(Op->Thread);
		return FReply::Handled();
	}

	TSharedRef<FPetitionDragOp> FPetitionDragOp::New(int32 InThread, const FString& InIcon)
	{
		TSharedRef<FPetitionDragOp> Op = MakeShared<FPetitionDragOp>();
		Op->Thread = InThread;
		Op->Icon = InIcon;
		Op->Construct();
		return Op;
	}

	TSharedPtr<SWidget> FPetitionDragOp::GetDefaultDecorator() const
	{
		return SNew(SBox).WidthOverride(58.f).HeightOverride(58.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medal")))]
				+ SOverlay::Slot().Padding(12.f)[SNew(SImage).Image(Image(TEXT("icon/") + Icon)).ColorAndOpacity(FSlateColor(Cream))]
			];
	}

	FReply SHubRow::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton || !bEnabled) { return FReply::Handled(); }
		OnClicked.ExecuteIfBound();
		return FReply::Handled();
	}

	void SHubRow::OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E)
	{
		SCompoundWidget::OnMouseEnter(Geo, E);
		if (bEnabled) { OnHovered.ExecuteIfBound(); }
	}

	namespace
	{
		class SSmallFrame : public SCompoundWidget
		{
		public:
			SLATE_BEGIN_ARGS(SSmallFrame) {}
				SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { ChildSlot[A._Content.Widget]; }
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				// 细边至少一个物理像素、宽度取整到物理像素：缩放小于 1 时右边那道才不会丢
				const float Phys = FMath::Max(0.01f, Geo.Scale);
				const float OuterW = FMath::Max(1.5f, 1.f / Phys);
				const float InnerW = FMath::Max(1.f, 1.f / Phys);
				const FVector2f Snap(FMath::FloorToFloat(S.X * Phys) / Phys, FMath::FloorToFloat(S.Y * Phys) / Phys);
				PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, Snap, IsHovered() ? XWTheme::Panel : Ink2);
				PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, Snap, Ink, OuterW, IsHovered() ? Gold : Line, InnerW);
				return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
			}
		};
	}

	TSharedRef<SWidget> SmallButton(const FString& Icon, const FText& InText, TAttribute<FText> Note, bool bEnabled, FSimpleDelegate OnClicked, const FText& Why)
	{
		FSlateFontInfo F = Kai(ESize::L, true);
		F.LetterSpacing = 125;
		const FLinearColor Off = FLinearColor::FromSRGBColor(FColor(0x6b, 0x60, 0x68));
		TSharedRef<SWidget> Body = SNew(SSmallFrame)
		[
			SNew(SBox).HeightOverride(44.f).Padding(FMargin(16.f, 0.f)).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[SNew(SBox).WidthOverride(18.f).HeightOverride(18.f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(bEnabled ? XWTheme::Text : Off))]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(InText, F, bEnabled ? Cream : Off)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 2.f, 0.f, 0.f)[SNew(STextBlock).Text(Note).Font(Sans(ESize::ExtraSmall)).ColorAndOpacity(FSlateColor(Dim))]
			]
		];
		TSharedRef<SWidget> Btn = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClicked]() { OnClicked.ExecuteIfBound(); return FReply::Handled(); })[Body];
		if (bEnabled || Why.IsEmpty()) { return Btn; }
		FTipFactory Tip = [Why](int32) { FTipContent C; C.Title = Why; return C; };
		return SNew(SHoverTip).Tip(Tip)[Btn];
	}

	// --- 神谕的部件 ---------------------------------------------

	TSharedRef<SWidget> TipFrame(const TSharedRef<SWidget>& Content, float Width, const FMargin& Padding)
	{
		return SNew(STipFrame).Width(Width).bPinned(false).Padding(Padding)[Content];
	}

	namespace
	{
		FString Roman(int32 N)
		{
			if (N <= 0) { return TEXT("0"); }   // 愚者是 0（莱德-韦特的写法）
			static const int32 V[] = { 10, 9, 5, 4, 1 };
			static const TCHAR* S[] = { TEXT("X"), TEXT("IX"), TEXT("V"), TEXT("IV"), TEXT("I") };
			FString R;
			for (int32 I = 0; I < 5; ++I) { while (N >= V[I]) { R += S[I]; N -= V[I]; } }
			return R;
		}

		/** 火漆：蜡滴 + 字，整块转 -14 度 */
		TSharedRef<SWidget> SealWidget(bool bDone)
		{
			FSlateFontInfo F = Kai(ESize::Heading2, true);
			F.Size = bDone ? 30.f : 21.f;
			F.LetterSpacing = bDone ? 0 : -40;   // 三个字挤一点，留在蜡印的圈里
			return SNew(SBox).WidthOverride(130.f).HeightOverride(130.f)
				.RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(-14.f)))).RenderTransformPivot(FVector2D(0.5, 0.5))
				.Visibility(EVisibility::HitTestInvisible)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image(Image(bDone ? TEXT("oracle/seal_done") : TEXT("oracle/seal_fail")))]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 4.f))
					[Label(XWText::Get(bDone ? TEXT("UI.Oracle.Done") : TEXT("UI.Oracle.Failed")), F, bDone ? Cream : Dim)]
				];
		}
	}

	void SOracleCard::Construct(const FArguments& InArgs)
	{
		const FString Id = InArgs._Arcana.ToString();
		FSlateFontInfo NumF = Kai(ESize::L, true);
		NumF.LetterSpacing = 125;
		FSlateFontInfo NameF = Kai(ESize::Heading3, true);
		NameF.LetterSpacing = 270;   // 6px
		TSharedRef<SOverlay> Card = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("oracle/frame")))]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(20.f, 44.f, 0.f, 0.f))
			[SNew(SBox).WidthOverride(200.f).HeightOverride(300.f)[SNew(SImage).Image(Image(TEXT("Tarot/") + Id))]]
			+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("oracle/frame_over")))]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 10.f, 0.f, 0.f))
			[Label(FText::FromString(Roman(XWOracles::GetArcanaNumber(InArgs._Arcana))), NumF, Cream)]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 18.f))
			[
				SNew(SBox).WidthOverride(180.f).HeightOverride(38.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("oracle/name")))]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(XWText::Get(*(TEXT("OracleArcana.") + Id + TEXT(".Name"))), NameF, Cream)]
				]
			];
		if (InArgs._Seal != EOracleSeal::None)   // 样张：右下压出牌外 40px、离底 72px
		{
			Card->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, -40.f, 72.f))[SealWidget(InArgs._Seal == EOracleSeal::Done)];
		}
		const float K = InArgs._Scale;
		ChildSlot
		[
			SNew(SBox).WidthOverride(240.f * K).HeightOverride(412.f * K)
			[
				SNew(SDPIScaler).DPIScale(K)[SNew(SBox).WidthOverride(240.f).HeightOverride(412.f)[Card]]
			]
		];
	}

	TSharedRef<SWidget> SuitToken(FName Suit, bool bLit, TAttribute<bool> bHot, float Size)
	{
		const float Icon = Size * 0.5f;   // 图标占圆托一半
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size).RenderOpacity(bLit ? 1.f : 0.58f)   // 没亮的也看得出花色
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(-6.f))
				[
					SNew(SBox).WidthOverride(Size + 12.f).HeightOverride(Size + 12.f)
					.Visibility_Lambda([bHot]() { return bHot.Get() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
					[SNew(SImage).Image(Image(TEXT("seal/medring"))).ColorAndOpacity(FSlateColor(WithAlpha(Cream, 0.35f)))]
				]
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring"))).ColorAndOpacity(FSlateColor(bLit ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f, 1.f)))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(Icon).HeightOverride(Icon)
					[
						SNew(SImage).Image(Image(TEXT("oracle/suit_") + Suit.ToString()))
						.ColorAndOpacity_Lambda([bLit, bHot]() { return FSlateColor(!bLit ? Dim : bHot.Get() ? GoldLight : Gold); })
					]
				]
			];
	}

	namespace
	{
		class SDispleasureBar : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SDispleasureBar) {}
				SLATE_ARGUMENT(float, Before)
				SLATE_ARGUMENT(float, Now)
				SLATE_ARGUMENT(float, Full)
				SLATE_ARGUMENT(FVector2D, Size)
			SLATE_END_ARGS()
			void Construct(const FArguments& A) { Before = A._Before; Now = A._Now; Full = FMath::Max(1.f, A._Full); Size = A._Size; }
			virtual FVector2D ComputeDesiredSize(float) const override { return Size; }
			virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
			{
				const FVector2f S = FVector2f(Geo.GetLocalSize());
				const float D = S.Y * 0.5f;   // 两端菱形半宽
				const FVector2f P(D, S.Y * 0.14f), Q(S.X - 2.f * D, S.Y * 0.72f);   // 槽
				PaintRect(Out, Layer, Geo, P, Q, FLinearColor::FromSRGBColor(FColor(0x2a, 0x22, 0x30)));
				const float A = FMath::Clamp(Before / Full, 0.f, 1.f), B = FMath::Clamp(Now / Full, 0.f, 1.f);
				PaintRect(Out, Layer + 1, Geo, P, FVector2f(Q.X * FMath::Min(A, B), Q.Y), God);
				if (B > A) { PaintRect(Out, Layer + 1, Geo, FVector2f(P.X + Q.X * A, P.Y), FVector2f(Q.X * (B - A), Q.Y), Red); }   // 这次涨的那截
				for (int32 I = 1; I < 4; ++I) { PaintRect(Out, Layer + 2, Geo, FVector2f(P.X + Q.X * I / 4.f, P.Y), FVector2f(1.f, Q.Y), FLinearColor::FromSRGBColor(FColor(0x12, 0x0b, 0x18))); }
				PaintFrame(Out, Layer + 2, Geo, P, Q, FLinearColor::FromSRGBColor(FColor(0x4b, 0x3f, 0x55)), 1.5f, FLinearColor::Transparent, 0.f);
				for (const float X : { D, S.X - D })
				{
					XWC3::PaintPolygon(Out, Layer + 3, Geo, { FVector2f(X - D, D), FVector2f(X, 0.f), FVector2f(X + D, D), FVector2f(X, S.Y) }, Gold);
				}
				return Layer + 3;
			}
		private:
			float Before = 0.f, Now = 0.f, Full = 100.f;
			FVector2D Size;
		};
	}

	TSharedRef<SWidget> DispleasureBar(float Before, float Now, float Full, float Width, float Height)
	{
		return SNew(SDispleasureBar).Before(Before).Now(Now).Full(Full).Size(FVector2D(Width, Height));
	}

	// --- 呈册的部件 ---------------------------------------------

	void SPetitionCard::Construct(const FArguments& InArgs)
	{
		FSlateFontInfo TF = Kai(ESize::ExtraLarge, true);
		TF.Size = 21.f;
		TF.LetterSpacing = 190;   // 4px
		TAttribute<bool> Hot = InArgs._bHot;
		TSharedRef<SOverlay> O = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("memo/pet")))]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(36.f, 26.f, 0.f, 0.f))[SNew(SBox).WidthOverride(84.f).HeightOverride(84.f)[SNew(SImage).Image(Image(TEXT("memo/medal")))]]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(50.f, 40.f, 0.f, 0.f))
			[SNew(SBox).WidthOverride(56.f).HeightOverride(56.f).Padding(8.f)[SNew(SImage).Image(Image(TEXT("icon/") + InArgs._Icon)).ColorAndOpacity(FSlateColor(Cream))]]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(16.f, 128.f, 0.f, 0.f))
			[
				SNew(SBox).WidthOverride(124.f).HeightOverride(36.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SImage).Image_Lambda([Hot]() { return Image(Hot.Get() ? TEXT("memo/ttl_hot") : TEXT("memo/ttl")); })]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(6.f, 0.f))   // 短名四字以上放不下：按宽度缩小（不为放得下改回两字缩写）
					[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)[Label(InArgs._Title, TF, Cream)]]
				]
			];
		if (InArgs._bUrgent)
		{
			O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -14.f, -14.f, 0.f))[SNew(SBox).WidthOverride(46.f).HeightOverride(46.f)[SNew(SImage).Image(Image(TEXT("seal/wax")))]];
		}
		const float K = InArgs._Scale;
		ChildSlot
		[
			SNew(SBox).WidthOverride(156.f * K).HeightOverride(216.f * K)
			[
				SNew(SDPIScaler).DPIScale(K)[SNew(SBox).WidthOverride(156.f).HeightOverride(216.f)[O]]
			]
		];
	}
	// --- 只读面板框 ---

	TSharedRef<SWidget> ReadPane(const FReadPaneArgs& Args)
	{
		FSlateFontInfo TF = Kai(ESize::Heading2, true);
		TF.LetterSpacing = 357;
		const TCHAR* RibbonName = Args.Ribbon == EPaneRibbon::God ? TEXT("ribbon/title_god") : TEXT("ribbon/title_red");
		const FLinearColor Tint = Args.Ribbon == EPaneRibbon::Dead ? FLinearColor(0.32f, 0.30f, 0.33f, 1.f) : FLinearColor::White;
		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).HeightOverride(48.f).MinDesiredWidth(200.f)
				[
					SNew(SBorder).BorderImage(Ribbon(RibbonName)).BorderBackgroundColor(Tint).Padding(FMargin(50.f, 0.f)).VAlign(VAlign_Center).HAlign(HAlign_Center)
					[Label(Args.Title, TF, Args.Ribbon == EPaneRibbon::Dead ? Dim : Cream)]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(22.f, 6.f, 14.f, 0.f)[Label(Args.Sub, Kai(ESize::M), Dim)];
		for (const TSharedRef<SWidget>& R : Args.Reads) { Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[R]; }
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(18.f, 0.f, 0.f, 0.f)[CloseButton(Args.OnClose)];

		TSharedRef<SVerticalBox> Col = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(84.f).Padding(FMargin(0.f, 0.f, 0.f, 6.f))[Head]];
		if (Args.Tabs.Num() > 0)
		{
			TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
			for (int32 I = 0; I < Args.Tabs.Num(); ++I)
			{
				const bool bDot = Args.TabDots.IsValidIndex(I) && Args.TabDots[I];
				const FText Why = Args.TabLocked.IsValidIndex(I) ? Args.TabLocked[I] : FText::GetEmpty();
				TAttribute<int32> Cur = Args.Tab;
				TFunction<void(int32)> On = Args.OnTab;
				TSharedRef<SWidget> T = SNew(STab).Text(Args.Tabs[I]).bDot(bDot)
					.Icon(Args.TabIcons.IsValidIndex(I) ? Args.TabIcons[I] : FString())
					.Count(Args.TabCounts.IsValidIndex(I) ? Args.TabCounts[I] : FText::GetEmpty())
					.bCountRed(Args.TabCountRed.IsValidIndex(I) && Args.TabCountRed[I])
					.bOn_Lambda([Cur, I]() { return Cur.Get() == I; })
					.OnClicked_Lambda([On, I, Why]() { if (Why.IsEmpty() && On) { On(I); } });
				if (!Why.IsEmpty())
				{
					T = WithTip(SNew(SBox).RenderOpacity(0.55f)[T], [Why](int32) { FTipContent C; C.Title = Why; return C; });
				}
				Tabs->AddSlot().FillWidth(1.f).Padding(I > 0 ? 6.f : 0.f, 0.f, 0.f, 0.f)[T];
			}
			Col->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Tabs];
		}
		Col->AddSlot().FillHeight(1.f)[Args.Body.IsValid() ? Args.Body.ToSharedRef() : SNullWidget::NullWidget];

		// 摆在居中的 1600 x 900 设计框里（左 112、上 134）：窗口宽高比不是 16:9 时也居中（不居中会偏左下）
		// 键位行一律在框外左下（样张 .keys left 120、bottom 8，各只读面板统一）：面板底到 846，下面留一行给键位，不压框线
		TSharedRef<SOverlay> Frame = SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(112.f, 134.f, 0.f, 0.f))
			[
				SNew(SBox).WidthOverride(1366.f).HeightOverride(712.f)
				[
					SNew(SPanelC3).bDash(true).Padding(FMargin(24.f, 10.f, 24.f, 18.f))[Col]
				]
			];
		if (Args.KeyRow.Num() > 0)
		{
			Frame->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(142.f, 0.f, 0.f, 4.f))[Keys(Args.KeyRow)];   // 让开左下角花
		}
		return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(1600.f).HeightOverride(900.f)[Frame]
			];
	}
}
