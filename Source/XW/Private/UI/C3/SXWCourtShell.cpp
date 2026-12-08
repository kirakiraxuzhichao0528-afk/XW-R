// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWCourtShell.h"

#include "UI/C3/SXWCourtDialogs.h"
#include "UI/C3/SXWCourtHub.h"
#include "UI/C3/SXWGuide.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWOraclePage.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/SXWDocsPage.h"
#include "UI/C3/SXWEdictSheet.h"
#include "UI/C3/SXWTalkWindow.h"
#include "UI/C3/SXWPetitionPaper.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3ShellImpl
{
	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

	/** 固定的几段（开着的，表序）与现在在第几段（不在固定段里 = 段数） */
	void Fixed(const FXWWorld& W, TArray<const FCourtSegmentDef*>& Out, int32& Current)
	{
		TArray<const FCourtSegmentDef*> All;
		XWCourtDay::GetSegments(W, XWC3Court::YogCiv(), All);
		Out.Reset();
		for (const FCourtSegmentDef* D : All) { if (D->bFixed) { Out.Add(D); } }
		const FCourtSegmentDef* Cur = XWCourtDay::GetCurrentSegment(W);
		Current = Cur && Cur->bFixed ? Out.IndexOfByKey(Cur) : Out.Num();
	}

	/** 段在顶条上的短名（神谕 · 呈册 · 议事会 · 召见……） */
	FText SegName(FName Id) { return XWText::Get(*(FString(TEXT("UI.Court.Seg.")) + Id.ToString())); }

	/** 背景：整页暗底 + 左右压暗（S11；各段自己的背景由各段那一步出） */
	class SBackdrop : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBackdrop) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(16.0, 16.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			XWC3::PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, FLinearColor::FromSRGBColor(FColor(0x14, 0x0d, 0x17)));
			const int32 Bands = 112;   // 分得细，1280 宽下也看不出竖条色阶
			const float W = S.X * 0.22f / Bands;
			for (int32 I = 0; I < Bands; ++I)   // 四周压暗（左右两边）
			{
				const float A = 0.6f * (1.f - (I + 0.5f) / Bands);
				XWC3::PaintRect(Out, Layer, Geo, FVector2f(W * I, 0.f), FVector2f(W + 0.5f, S.Y), FLinearColor(0.f, 0.f, 0.f, A));
				XWC3::PaintRect(Out, Layer, Geo, FVector2f(S.X - W * (I + 1), 0.f), FVector2f(W + 0.5f, S.Y), FLinearColor(0.f, 0.f, 0.f, A));
			}
			return Layer;
		}
	};

	/** 顶条底：上深下浅的一条，下沿一道细线 */
	class STopStrip : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STopStrip) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { ChildSlot[A._Content.Widget]; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			for (int32 I = 0; I < 8; ++I)
			{
				const float A = FMath::Lerp(1.f, 0.75f, I / 7.f);
				XWC3::PaintRect(Out, Layer, Geo, FVector2f(0.f, S.Y * I / 8.f), FVector2f(S.X, S.Y / 8.f + 0.5f), FLinearColor::FromSRGBColor(FColor(0x0e, 0x0a, 0x11)) * FLinearColor(1.f, 1.f, 1.f, A));
			}
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(0.f, S.Y - 1.f), FVector2f(S.X, 1.f), FLinearColor::FromSRGBColor(FColor(0x2c, 0x22, 0x30)));
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
		}
	};

	/** S2 段进度条：每段一道斜切短杠（样张 .steps：38 × 6、skew -20°、间 6）；走过的暗红、现在的亮红、没到的灰（灰提亮一档，深底上看得出） */
	class SCourtSegBars : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCourtSegBars) {}
			SLATE_ATTRIBUTE(int32, Count)
			SLATE_ATTRIBUTE(int32, Current)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Count = A._Count; Current = A._Current; }
		virtual FVector2D ComputeDesiredSize(float) const override { const int32 N = FMath::Max(1, Count.Get()); return FVector2D(N * 38.0 + (N - 1) * 6.0 + 3.0, 14.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const int32 N = Count.Get(), Cur = Current.Get();
			const float Y0 = 4.f, H = 6.f, Skew = H * 0.364f;   // tan 20°
			for (int32 I = 0; I < N; ++I)
			{
				const FLinearColor C = I < Cur ? FLinearColor::FromSRGBColor(FColor(0x7d, 0x2a, 0x33)) : I == Cur ? XWTheme::Red : FLinearColor::FromSRGBColor(FColor(0x57, 0x4a, 0x5c));
				const float X = I * 44.f;
				XWC3::PaintPolygon(Out, Layer, Geo, { FVector2f(X + Skew, Y0), FVector2f(X + 38.f + Skew, Y0), FVector2f(X + 38.f, Y0 + H), FVector2f(X, Y0 + H) }, C);
			}
			return Layer;
		}
	private:
		TAttribute<int32> Count, Current;
	};

	/** 神谕入口：金框小格、金线眼形里一颗红瞳（照样张 .oracle 画，图标要大、亮）；牌应验了右下压一枚小印 */
	class SOracleBox : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOracleBox) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SBox).WidthOverride(34.f).HeightOverride(44.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, -8.f, -6.f))
					[
						SNew(SBox).WidthOverride(16.f).HeightOverride(16.f).Visibility_Lambda([]()
						{
							const FXWWorld* W = XWC3Court::World();
							const FOracleCard* C = W ? XWOracles::GetCurrentCard(*W) : nullptr;
							return C && C->Status == EOracleCardStatus::Done ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
						})
						[SNew(SImage).Image(XWTheme::Image(TEXT("seal/wax")))]
					]
				]
			];
		}
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() != EKeys::LeftMouseButton || XWC3Guide::IsBlocking()) { return FReply::Unhandled(); }
			XWC3Oracle::ShowOverlay();   // 神谕浮层
			return FReply::Handled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const FLinearColor Edge = IsHovered() ? XWTheme::GoldLight : XWTheme::Gold;
			XWC3::PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, XWTheme::Slot);
			XWC3::PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, Edge, 2.f, FLinearColor::Transparent, 0.f);
			// 眼：样张 viewBox 26 里 M3 13c4-7 16-7 20 0-4 7-16 7-20 0z，瞳 r 3.5；放大 1.1 倍（10 px 太小）
			const float K = 1.1f;
			const FVector2f O = S * 0.5f - FVector2f(13.f, 13.f) * K;
			auto P = [&O, K](float X, float Y) { return O + FVector2f(X, Y) * K; };
			FSlateDrawElement::MakeCubicBezierSpline(Out, Layer + 1, Geo.ToPaintGeometry(), P(3.f, 13.f), P(7.f, 6.f), P(19.f, 6.f), P(23.f, 13.f), 2.f, ESlateDrawEffect::None, Edge);
			FSlateDrawElement::MakeCubicBezierSpline(Out, Layer + 1, Geo.ToPaintGeometry(), P(23.f, 13.f), P(19.f, 20.f), P(7.f, 20.f), P(3.f, 13.f), 2.f, ESlateDrawEffect::None, Edge);
			TArray<FVector2f> Pupil;
			for (int32 I = 0; I < 16; ++I) { const float A = I * UE_TWO_PI / 16.f; Pupil.Add(P(13.f, 13.f) + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 3.8f * K); }
			XWC3::PaintPolygon(Out, Layer + 1, Geo, Pupil, IsHovered() ? XWTheme::RedLight : XWTheme::Red);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}
	};

	XWC3::FTipContent OracleTip()
	{
		XWC3::FTipContent C;
		const FXWWorld* W = XWC3Court::World();
		const FOracleCard* Card = W ? XWOracles::GetCurrentCard(*W) : nullptr;
		if (!Card) { C.Title = XWText::Get(TEXT("UI.Court.OracleNone")); return C; }
		C.Title = XWText::Get(*(FString(TEXT("OracleArcana.")) + Card->Arcana.ToString() + TEXT(".Name")));
		const TCHAR* Key = Card->Status == EOracleCardStatus::Done ? TEXT("UI.Court.OracleDone") : Card->Status == EOracleCardStatus::Failed ? TEXT("UI.Court.OracleFailed") : TEXT("UI.Court.OracleActive");
		C.Rows.Add(XWC3::Label(XWText::Get(Key), XWTheme::Sans(XWTheme::ESize::M), Card->Status == EOracleCardStatus::Done ? XWTheme::Gold : XWTheme::Text));
		C.Rows.Add(XWC3::Label(XWText::Get(TEXT("UI.Court.OracleLater")), XWTheme::Sans(XWTheme::ESize::S), XWTheme::Dim, true));
		C.Flavor = XWText::Get(Card->Status == EOracleCardStatus::Done ? TEXT("UI.Court.OracleFlavorDone") : TEXT("UI.Court.OracleFlavor"));
		return C;
	}
}

void SXWCourtShell::Open(bool bGuide)
{
	TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
	if (!Host.IsValid() || !XWC3Court::EnsureCourt()) { UE_LOG(LogXW, Warning, TEXT("[XW.UI] no game or court cannot open")); return; }
	Host->ClearAll();
	TSharedRef<SXWCourtShell> Shell = SNew(SXWCourtShell);
	Current() = Shell;
	Host->Push(SXWLayerHost::ELayer::Page, Shell);
	Host->KeepOnEsc(Shell);   // 离开临世只经「结束临世」：Esc 兜底不关外壳
	XWC3Guide::Start(bGuide);
}

TWeakPtr<SXWCourtShell>& SXWCourtShell::Current()
{
	static TWeakPtr<SXWCourtShell> S;
	return S;
}

void SXWCourtShell::ToggleRackForDev()
{
	if (TSharedPtr<SXWCourtShell> S = Current().Pin())
	{
		const FPointerEvent E(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
		S->Rack->OnMouseButtonDown(S->Rack->GetTickSpaceGeometry(), E);   // 点在栏头那一截（局部 0, 0）
	}
}

void SXWCourtShell::Construct(const FArguments& InArgs)
{
	using namespace XWTheme;
	using namespace XWC3ShellImpl;
	TSharedRef<SWidget> Top = MakeTopBar();
	SAssignNew(Rack, XWC3::SRack);
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([this]() { return bMapMode ? EVisibility::Collapsed : EVisibility::Visible; })[SNew(SBackdrop)]]
		+ SOverlay::Slot()[SAssignNew(Center, SBox).Visibility_Lambda([this]() { return bMapMode ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })]
		+ SOverlay::Slot().VAlign(VAlign_Top)[Top]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
		[SNew(SBox).Padding_Lambda([this]()
		{
			// 殿堂背景（入口页、召见 / 密室小议选人）右上挂着红旗：栏头放到旗下，不压旗
			const FXWWorld* W = XWC3Court::World();
			const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
			const bool bHall = IsHub() || (S && !bInHub && (S->Id == FName(TEXT("Seg.Summons")) || S->Id == FName(TEXT("Seg.SmallCouncil"))) && XWC3Talk::OpenDialogue() == INDEX_NONE);
			return FMargin(0.f, bHall ? 296.f : 70.f, 0.f, 0.f);
		})
		[SNew(SBox).WidthOverride(82.f).Visibility_Lambda([this]()
		{
			const FXWWorld* W = XWC3Court::World();
			const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
			return bMapMode || (S && S->Id == FName(TEXT("Seg.Oracle"))) ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;   // 神谕段不画栏（样张 02）
		})[Rack.ToSharedRef()]]]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(26.f, 0.f, 0.f, 12.f))
		[SNew(SBox).Visibility_Lambda([this]()
		{
			const TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
			const bool bPanelOver = H.IsValid() && H->HasAny(SXWLayerHost::ELayer::Panel);   // 星位图这类面板开在外壳上：它有自己的键位行，外壳左下的收起，不叠两行
			return bMapMode || bPanelOver ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;
		})[MakeBottomLeft()]]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 36.f, 24.f))
		[SNew(SBox).Visibility_Lambda([this]() { return bMapMode ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })[MakeMainButton()]]
	];
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Refresh(true);
}

/** S3b 下一颗星的按钮（悬停两条树干各在研哪颗；左键开星位图） */
static TSharedRef<SWidget> MakeNextStarButton()
{
	using namespace XWTheme;
	using namespace XWC3;
	using namespace XWC3ShellImpl;
	return WithTip(
		SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
		.OnClicked_Lambda([]() { XWC3Court::OpenStarChart(); return FReply::Handled(); })
		[
			SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("deco/w-site")))]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
				[
					SNew(SBox).WidthOverride(10.f).HeightOverride(10.f).Visibility_Lambda([]() { bool bEmpty = false; XWC3Court::NextStars(bEmpty); return bEmpty ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Red))]
				]
			]
		],
		[](int32)
		{
			FTipContent C;
			bool bEmpty = false;
			C.Title = XWText::Get(TEXT("UI.Court.StarTitle"));
			C.Rows.Add(Label(XWC3Court::NextStars(bEmpty), Sans(ESize::M), XWTheme::Text, true));
			C.Rows.Add(Label(XWText::Get(TEXT("UI.Court.StarClick")), Sans(ESize::S), Dim, true));
			return C;
		});
}

/** S2 固定几段的进度条与段名（悬停列各段的状态） */
TSharedRef<SWidget> SXWCourtShell::MakeSegProgress()
{
	using namespace XWTheme;
	using namespace XWC3;
	using namespace XWC3ShellImpl;
	FSlateFontInfo SegF = Kai(ESize::L, true);
	SegF.LetterSpacing = 125;
	return WithTip(
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
		[
			SNew(SCourtSegBars)
			.Count_Lambda([]() { const FXWWorld* W = XWC3Court::World(); if (!W) { return 0; } TArray<const FCourtSegmentDef*> F; int32 Cur = 0; Fixed(*W, F, Cur); return F.Num(); })
			.Current_Lambda([]() { const FXWWorld* W = XWC3Court::World(); if (!W) { return 0; } TArray<const FCourtSegmentDef*> F; int32 Cur = 0; Fixed(*W, F, Cur); return Cur; })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
		SNew(STextBlock).Font(SegF).ColorAndOpacity(FSlateColor(Cream)).Text_Lambda([this]()
		{
			const FXWWorld* W = XWC3Court::World();
			if (!W) { return FText::GetEmpty(); }
			TArray<const FCourtSegmentDef*> F; int32 Cur = 0; Fixed(*W, F, Cur);
			if (Cur < F.Num()) { return SegName(F[Cur]->Id); }
			const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(*W);
			if (!bInHub && Seg) { return SegName(Seg->Id); }
			return F.Num() > 0 ? XWTheme::Fmt(TEXT("UI.Court.FixedDone"), TEXT("Last"), SegName(F.Last()->Id)) : FText::GetEmpty();
		})
		],
		[](int32)
		{
			FTipContent C;
			const FXWWorld* W = XWC3Court::World();
			C.Title = XWText::Get(TEXT("UI.Court.SegTitle"));
			if (!W) { return C; }
			TArray<const FCourtSegmentDef*> F; int32 Cur = 0; Fixed(*W, F, Cur);
			for (int32 I = 0; I < F.Num(); ++I)
			{
				const TCHAR* State = I < Cur ? TEXT("UI.Court.SegDone") : I == Cur ? TEXT("UI.Court.SegNow") : TEXT("UI.Court.SegLater");
				C.Rows.Add(Label(XWTheme::Fmt(TEXT("UI.Court.SegRow"), TEXT("Seg"), SegName(F[I]->Id), TEXT("State"), XWText::Get(State)), Sans(ESize::M), I == Cur ? Cream : Dim));
			}
			return C;
		});
}

TSharedRef<SWidget> SXWCourtShell::MakeTopBar()
{
	using namespace XWTheme;
	using namespace XWC3;
	using namespace XWC3ShellImpl;
	// S1 第 N 次临世（悬停：两年之间 + 味道句）
	TSharedRef<SWidget> S1 = WithTip(
		SNew(STextBlock).Font(Sans(ESize::L)).ColorAndOpacity(FSlateColor(Cream)).Text_Lambda([]()
		{
			const FXWWorld* W = XWC3Court::World();
			const int32 N = W ? W->Court.CourtNo : 0;
			const FText No = XWTheme::Fmt(TEXT("UI.Court.CourtNo"), TEXT("N"), XWText::Int(N));
			return W && XWCourtDay::IsTutorial(*W) ? XWTheme::Fmt(TEXT("UI.Court.CourtNoFirst"), TEXT("No"), No, TEXT("When"), XWC3Court::BetweenYears()) : No;
		}),
		[](int32)
		{
			FTipContent C;
			const FXWWorld* W = XWC3Court::World();
			const int32 N = W ? W->Court.CourtNo : 0;
			const int32 Before = W ? XWCourtDay::GetYearBeforeCourt(*W) : 0;
			C.Title = XWC3Court::BetweenYears();
			C.Flavor = Before <= 0 ? XWText::Get(TEXT("UI.Court.S1FlavorFirst")) : XWTheme::Fmt(TEXT("UI.Court.S1Flavor"), TEXT("A"), XWText::Int(Before), TEXT("B"), XWText::Int(Before + 1));
			return C;
		});
	XWC3Guide::Mark(TEXT("Court.S1"), S1);

	// S2 固定几段的进度（照规格-01 S2 与样张：每段一道斜杠，后面写段名；共用的 SegmentBars 杠太细、灰杠在深底上看不出，这里自画）
	TSharedRef<SWidget> S2 = MakeSegProgress();
	XWC3Guide::Mark(TEXT("Court.Bars"), S2);

	// S3b 下一颗星：悬停两条树干各在研哪颗、还要几年；空着亮红点；左键开星位图
	TSharedRef<SWidget> Star = MakeNextStarButton();

	// S3 神谕入口
	TSharedRef<SWidget> Oracle = WithTip(SNew(SOracleBox), [](int32) { return OracleTip(); });
	XWC3Guide::Mark(TEXT("Court.Oracle"), Oracle);

	// S4 敕令三颗、召见两颗
	auto UsesTip = [](bool bEdict)
	{
		return [bEdict](int32)
		{
			FTipContent C;
			const FXWWorld* W = XWC3Court::World();
			const FEdictParams& P = XWParams::Get<FEdictParams>();
			const int32 Left = W ? (bEdict ? P.CourtUses - W->Court.EdictsUsed : P.SummonsPerCourt - W->Court.SummonsUsed) : 0;
			C.Title = XWText::Get(bEdict ? TEXT("UI.Court.Edicts") : TEXT("UI.Court.Summons"));
			C.Rows.Add(Label(Left > 0 ? XWTheme::Fmt(bEdict ? TEXT("UI.Court.EdictsLeft") : TEXT("UI.Court.SummonsLeft"), TEXT("N"), XWText::Int(Left)) : XWText::Get(TEXT("UI.Court.UsedUp")), Sans(ESize::M), XWTheme::Text, true));
			if (Left <= 0) { C.Flavor = XWText::Get(TEXT("UI.Court.UsedUpFlavor")); }
			return C;
		};
	};
	TSharedRef<SWidget> Uses = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 26.f, 0.f)
		[Pips(XWText::Get(TEXT("UI.Court.Edicts")), XWParams::Get<FEdictParams>().CourtUses,
			TAttribute<int32>::CreateLambda([]() { const FXWWorld* W = XWC3Court::World(); return W ? W->Court.EdictsUsed : 0; }), UsesTip(true))]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[Pips(XWText::Get(TEXT("UI.Court.Summons")), XWParams::Get<FEdictParams>().SummonsPerCourt,
			TAttribute<int32>::CreateLambda([]() { const FXWWorld* W = XWC3Court::World(); return W ? W->Court.SummonsUsed : 0; }), UsesTip(false))];
	XWC3Guide::Mark(TEXT("Court.Uses"), Uses);

	return SNew(STopStrip)
	[
		SNew(SBox).HeightOverride(56.f).Padding(FMargin(26.f, 0.f, 24.f, 0.f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)[S1]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[S2]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 26.f, 0.f)[Star]   // 和神谕入口拉开（挤在一起看不出是两个钮）
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 26.f, 0.f)[Oracle]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Uses]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26.f, 0.f, 0.f, 0.f)   // 看地图时：回到临世
				[
					SNew(SBox).Visibility_Lambda([this]() { return bMapMode ? EVisibility::Visible : EVisibility::Collapsed; })
					[SNew(SButtonC3).Kind(EButton::Second).Width(170.f).Text(XWText::Get(TEXT("UI.Court.BackToCourt"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { bMapMode = false; }))]
				]
			]
		]
	];
}

TSharedRef<SWidget> SXWCourtShell::MakeBottomLeft()
{
	using namespace XWTheme;
	using namespace XWC3;
	TSharedRef<SWidget> Map = WithTip(SmallButton(TEXT("menu/locate"), XWText::Get(TEXT("UI.Court.Map")), FText::GetEmpty(), true,
		FSimpleDelegate::CreateLambda([this]() { if (!XWC3Guide::IsBlocking()) { bMapMode = true; } })),
		[](int32) { FTipContent C; C.Title = XWText::Get(TEXT("UI.Court.MapTip")); C.Flavor = XWText::Get(TEXT("UI.Court.MapFlavor")); return C; });
	XWC3Guide::Mark(TEXT("Court.Map"), Map);
	TSharedRef<SWidget> Edict = SmallButton(TEXT("icon/g-docs"), XWText::Get(TEXT("UI.Court.Edict")),
		TAttribute<FText>::CreateLambda([]()
		{
			const FXWWorld* W = XWC3Court::World();
			return XWTheme::Fmt(TEXT("UI.Court.EdictLeft"), TEXT("N"), XWText::Int(W ? FMath::Max(0, XWParams::Get<FEdictParams>().CourtUses - W->Court.EdictsUsed) : 0));
		}),
		true, FSimpleDelegate::CreateLambda([this]() { if (!XWC3Guide::IsBlocking() && !bMapMode) { XWC3Edict::OpenFull(); } }));   // 谕令单完整版
	XWC3Guide::Mark(TEXT("Court.Edict"), Edict);   // 教学：任命第一位神官
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[Map]
			+ SHorizontalBox::Slot().AutoWidth()[Edict]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
		// 谕令单弹层开着时外壳的键位行收起：谕令单自己在压暗层之上画键位（外壳的画在压暗层下面）
		SNew(SBox).Visibility_Lambda([]() { return XWC3Edict::IsOverlayOpen() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
		[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(-12.f, 8.f, 0.f, 0.f)
		[
			SNew(SBox).Visibility_Lambda([this]() { return IsHub() || XWC3Oracle::OwnsMain() || XWC3Memorials::OwnsMain() || (XWC3Docs::IsActive() && !bInHub) || XWC3Talk::OpenDialogue() != INDEX_NONE || XWC3Talk::CouncilOwnsMain() ? EVisibility::Collapsed : EVisibility::Visible; })
			[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Court.KeyNext")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Court.KeyClose")) } })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(-12.f, 8.f, 0.f, 0.f)   // 群聊
		[
			SNew(SBox).Visibility_Lambda([]() { return XWC3Talk::OpenDialogue() != INDEX_NONE || XWC3Talk::CouncilOwnsMain() ? EVisibility::Visible : EVisibility::Collapsed; })
			[Keys({ { XWText::Get(TEXT("UI.Talk.KeyRight")), XWText::Get(TEXT("UI.Talk.KeyRightDo")) }, { XWText::Get(TEXT("UI.Talk.KeySpace")), XWText::Get(TEXT("UI.Talk.KeySpaceDo")) }, { XWText::Get(TEXT("UI.Talk.KeyDrag")), XWText::Get(TEXT("UI.Talk.KeyDragDo")) } })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(-12.f, 8.f, 0.f, 0.f)   // 批阅文书
		[
			SNew(SBox).Visibility_Lambda([this]() { return XWC3Docs::IsActive() && !bInHub ? EVisibility::Visible : EVisibility::Collapsed; })
			[Keys({ { XWText::Get(TEXT("UI.Docs.KeySeal")), XWText::Get(TEXT("UI.Docs.KeySealDo")) }, { XWText::Get(TEXT("UI.Docs.KeyHover")), XWText::Get(TEXT("UI.Docs.KeyHoverDo")) }, { XWText::Get(TEXT("UI.Docs.KeyPile")), XWText::Get(TEXT("UI.Docs.KeyPileDo")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Docs.KeyEsc")) } })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(-12.f, 8.f, 0.f, 0.f)   // 呈册
		[
			SNew(SBox).Visibility_Lambda([]() { return XWC3Memorials::OwnsMain() ? EVisibility::Visible : EVisibility::Collapsed; })
			[Keys({ { XWText::Get(TEXT("UI.Memorials.KeyHover")), XWText::Get(TEXT("UI.Memorials.KeyHoverDo")) }, { XWText::Get(TEXT("UI.Memorials.KeyClick")), XWText::Get(TEXT("UI.Memorials.KeyClickDo")) }, { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Memorials.Receive")) } })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(-12.f, 8.f, 0.f, 0.f)   // 神谕页第一屏
		[
			SNew(SBox).Visibility_Lambda([]() { return XWC3Oracle::Screen() == 1 ? EVisibility::Visible : EVisibility::Collapsed; })
			[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Oracle.Continue")) } })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(-12.f, 8.f, 0.f, 0.f)   // 神谕页第二屏
		[
			SNew(SBox).Visibility_Lambda([]() { return XWC3Oracle::Screen() == 2 ? EVisibility::Visible : EVisibility::Collapsed; })
			[Keys({ { XWText::Get(TEXT("UI.Oracle.KeyHover")), XWText::Get(TEXT("UI.Oracle.KeyHoverDo")) }, { FText::FromString(TEXT("R")), XWText::Get(TEXT("UI.Oracle.Swap")) }, { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Oracle.Confirm")) } })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(-12.f, 8.f, 0.f, 0.f)
		[
			SNew(SBox).Visibility_Lambda([this]() { return IsHub() ? EVisibility::Visible : EVisibility::Collapsed; })
			[Keys({ { FText::FromString(TEXT("↑ ↓")), XWText::Get(TEXT("UI.Court.KeySelect")) }, { XWText::Get(TEXT("UI.Court.KeyEnterLeft")), XWText::Get(TEXT("UI.Court.KeyEnter")) } })]
		]
		]
		];
}

TSharedRef<SWidget> SXWCourtShell::MakeMainButton()
{
	using namespace XWTheme;
	using namespace XWC3;
	// 固定段里「继续」；可选阶段的子页里「结束临世」；入口页里结束临世在入口页本身
	TSharedRef<SWidget> Next = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Font(Sans(ESize::S)).ColorAndOpacity(FSlateColor(GoldLight)).Text(XWText::Get(TEXT("UI.Court.NoReturn")))
			.Visibility_Lambda([]()
			{
				const FXWWorld* W = XWC3Court::World();
				const FCourtSegmentDef* Seg = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
				if (!Seg || !Seg->bFixed) { return EVisibility::Collapsed; }
				const bool bLeft = (Seg->Id == FName(TEXT("Seg.Oracle")) && XWOracles::CanSwap(*W)) || (Seg->Id != FName(TEXT("Seg.Oracle")) && XWCourtDay::CountUnhandled(*W) > 0);
				return bLeft ? EVisibility::HitTestInvisible : EVisibility::Collapsed;   // 这一段还有只能在这里做的事（没换牌、有没议的卷）
			})
		]
		+ SVerticalBox::Slot().AutoHeight()
		[WithTip(SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Court.Continue"))).OnClicked(FSimpleDelegate::CreateSP(this, &SXWCourtShell::Continue)),
			[](int32) { FTipContent C; C.Title = XWText::Get(TEXT("UI.Court.NextTip")); C.Flavor = XWText::Get(TEXT("UI.Court.NextFlavor")); return C; })];
	TSharedRef<SWidget> End = SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Court.End"))).OnClicked(FSimpleDelegate::CreateSP(this, &SXWCourtShell::TryEndCourt));
	XWC3Guide::Mark(TEXT("Court.Next"), Next);
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([]() { const FXWWorld* W = XWC3Court::World(); const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr; return S && S->bFixed && !XWC3Oracle::OwnsMain() && !XWC3Memorials::OwnsMain() && !XWC3Talk::CouncilOwnsMain() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[Next]]
		+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([]() { return XWC3Memorials::OwnsMain() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Memorials.Receive"))).OnClicked(FSimpleDelegate::CreateSP(this, &SXWCourtShell::Continue))]]   // 呈册：收下祈愿
		+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([this]() { const FXWWorld* W = XWC3Court::World(); const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr; return S && !S->bFixed && !bInHub ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })[End]];
}

void SXWCourtShell::Continue()
{
	if (XWC3Guide::IsBlocking()) { return; }
	FXWCommand C;
	C.Verb = ECommandVerb::CourtNext;
	const FCommandResult R = XWC3Court::Issue(C);
	UE_LOG(LogXW, Log, TEXT("[XW.UI] CourtNext: %s"), *R.Code);
	if (R.bOk) { XWC3Guide::OnNextSegment(); }
	Refresh(true);
}

bool SXWCourtShell::IsHub() const
{
	const FXWWorld* W = XWC3Court::World();
	const FCourtSegmentDef* Seg = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
	return Seg && !Seg->bFixed && bInHub;
}

void SXWCourtShell::ShowHub()
{
	bInHub = true;
	Refresh(true);
}

void SXWCourtShell::ShowSegmentForDev()
{
	if (TSharedPtr<SXWCourtShell> S = Current().Pin()) { S->bShownFixed = false; S->bInHub = false; S->Refresh(true); }
}

void SXWCourtShell::EnterSegment(FName Segment)
{
	if (XWC3Guide::IsBlocking()) { return; }
	FXWCommand C;
	C.Verb = ECommandVerb::CourtGoTo;
	C.Id = Segment;
	const FCommandResult R = XWC3Court::Issue(C);
	UE_LOG(LogXW, Log, TEXT("[XW.UI] CourtGoTo %s: %s %s"), *Segment.ToString(), *R.Code, *R.Text);
	if (R.bOk) { bInHub = false; }
	Refresh(true);
}

void SXWCourtShell::TryEndCourt()
{
	if (XWC3Guide::IsBlocking()) { return; }
	XWC3CourtDialogs::ShowEndConfirm();   // 有没处理的先确认；没有直接散朝、出横幅
}

void SXWCourtShell::Refresh(bool bForce)
{
	const FXWWorld* W = XWC3Court::World();
	if (!W) { return; }
	const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(*W);
	const FName Id = Seg ? Seg->Id : NAME_None;
	if (Id != ShownSegment && Seg && !Seg->bFixed) { bInHub = bShownFixed; }   // 段换了：从固定的几段（或刚打开）走进可选阶段的停在入口页，可选阶段里换段的直接显示那一段
	if (Id != ShownSegment) { bShownFixed = !Seg || Seg->bFixed; }
	const bool bHub = Seg && !Seg->bFixed && bInHub;
	TArray<const FDocCase*> Book;
	XWC3Court::Book(Book);
	const int32 Current = XWC3Docs::IsActive() ? XWC3Docs::CurrentThread() : XWC3Talk::CurrentThread();   // 正在批 / 正在议的那份
	if (bForce || Id != ShownSegment || bHub != bShownHub || Book.Num() != ShownBook || Current != ShownCurrent)
	{
		ShownCurrent = Current;
		const bool bReachedHub = bHub && !bShownHub;
		ShownSegment = Id;
		bShownHub = bHub;
		ShownBook = Book.Num();
		RebuildCenter();
		TArray<XWC3::FRackToken> Tokens;
		const bool bEmpty = XWC3Memorials::OwnsMain();   // 呈册段还没收下：空位（规格-03 M6）
		for (const FDocCase* C : Book)
		{
			XWC3::FRackToken T;
			T.bEmpty = bEmpty;
			T.bCurrent = C->Thread == Current;   // 批阅文书正在批的那份
			T.Thread = bEmpty ? INDEX_NONE : C->Thread;   // 收下以后才能拖
			T.Icon = XWC3Court::KindIcon(*C);
			T.bUrgent = C->bSudden;
			T.Title = XWC3Court::ShortName(*C);
			T.Line = XWC3Court::WhoAsks(*C);
			const int32 Thread = C->Thread;
			T.Tip = [Thread]()
			{
				const FXWWorld* W = XWC3Court::World();
				const FDocCase* Case = W ? XWDocs::FindCase(*W, Thread) : nullptr;
				return Case ? XWC3Memorials::CaseTip(*Case) : XWC3::FTipContent();
			};
			T.OnClicked = FSimpleDelegate::CreateLambda([Thread]() { if (XWC3Docs::IsActive()) { XWC3Docs::SetThread(Thread); } else { XWC3Petition::Show(Thread); } });   // 批阅文书里 = 换到那份
			Tokens.Add(T);
		}
		Rack->SetTokens(Tokens);
		if (bReachedHub) { XWC3Guide::OnHub(); }
	}
}

void SXWCourtShell::RebuildCenter()
{
	const FXWWorld* W = XWC3Court::World();
	const FCourtSegmentDef* Seg = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
	if (!Seg) { Center->SetContent(SNullWidget::NullWidget); return; }
	TWeakPtr<SXWCourtShell> Self = SharedThis(this);
	if (!Seg->bFixed && bInHub) { Center->SetContent(XWC3CourtHub::MakeHub(Self)); return; }
	Center->SetContent(XWC3CourtHub::MakeSegmentPage(Self, Seg->Id, !Seg->bFixed));
}

void SXWCourtShell::Tick(const FGeometry& Geo, const double Now, const float Dt)
{
	SCompoundWidget::Tick(Geo, Now, Dt);
	const FXWWorld* W = XWC3Court::World();
	if (!W || !XWCourtDay::IsInCourt(*W))   // 临世散了（结束临世、读档）：外壳收起
	{
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Page); }
		return;
	}
	if (Now >= NextRefresh) { NextRefresh = Now + 0.25; Refresh(false); }
}

FReply SXWCourtShell::OnKeyDown(const FGeometry& Geo, const FKeyEvent& E)
{
	if (XWC3Guide::IsBlocking()) { return FReply::Unhandled(); }
	const FXWWorld* W = XWC3Court::World();
	const FCourtSegmentDef* Seg = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
	if (bMapMode)
	{
		if (E.GetKey() == EKeys::Escape) { bMapMode = false; return FReply::Handled(); }
		return FReply::Unhandled();
	}
	if (XWC3Edict::IsOpen()) { const FReply R = XWC3Edict::OnKey(E); if (R.IsEventHandled()) { return R; } }   // 密令段
	if (XWC3Docs::IsActive() && !bInHub) { const FReply R = XWC3Docs::OnKey(E); if (R.IsEventHandled()) { return R; } }
	{ const FReply R = XWC3Talk::OnKey(E); if (R.IsEventHandled()) { return R; } }   // 群聊：空格暂停   // 批阅文书：拿着印时 Esc 先放回
	if (Seg && !Seg->bFixed && !bInHub && E.GetKey() == EKeys::Escape) { ShowHub(); return FReply::Handled(); }   // 子页 Esc 回入口
	if (Seg && !Seg->bFixed && !bInHub) { const FReply R = XWC3Talk::OnPickKey(E); if (R.IsEventHandled()) { return R; } }   // 召见 / 密室小议选人页：Enter 下一步
	if (XWC3Oracle::OwnsMain()) { return XWC3Oracle::OnKey(E); }   // 神谕页：Enter 继续 / 确认、R 换一张
	if (Seg && Seg->bFixed && E.GetKey() == EKeys::Enter) { Continue(); return FReply::Handled(); }
	if (Seg && !Seg->bFixed && bInHub) { return XWC3CourtHub::OnHubKey(E); }
	return FReply::Unhandled();
}
