// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWCourtHub.h"

#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWGuide.h"
#include "UI/C3/SXWOraclePage.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/SXWDocsPage.h"
#include "UI/C3/SXWEdictSheet.h"
#include "UI/C3/SXWTalkWindow.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Input/Events.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/CourtDay.h"
#include "World/Edicts.h"
#include "World/Institutions.h"
#include "World/Offices.h"
#include "World/XWWorld.h"

namespace XWC3HubImpl
{
	/** 拖进来带着的那一份（召见、群聊接收时读） */
	int32& CarriedThread() { static int32 V = INDEX_NONE; return V; }
	/** 可选的四样，照样张 05 的次序 */
	struct FItem { const TCHAR* Seg; const TCHAR* Icon; };
	const FItem Items[] = {
		{ TEXT("Seg.Docs"), TEXT("g-docs") },
		{ TEXT("Seg.Summons"), TEXT("g-summon") },
		{ TEXT("Seg.SmallCouncil"), TEXT("g-small") },
		{ TEXT("Seg.SecretOrder"), TEXT("g-secret") },
	};
	constexpr int32 NumItems = UE_ARRAY_COUNT(Items);

	int32& Sel() { static int32 S = 0; return S; }
	TWeakPtr<SXWCourtShell>& ShellRef() { static TWeakPtr<SXWCourtShell> W; return W; }

	/** 这一样开着没有（立了它要的机构）；没开时 OutWhy 写「需要：设立……」 */
	bool IsOpen(FName Seg, FText* OutWhy = nullptr)
	{
		const FXWWorld* W = XWC3Court::World();
		const FCourtSegmentDef* Def = XWCourtDay::GetAllSegments().FindByPredicate([Seg](const FCourtSegmentDef& D) { return D.Id == Seg; });
		if (!W || !Def) { return false; }
		if (Def->Requires.IsNone() || XWInstitutions::IsFounded(*W, XWC3Court::YogCiv(), Def->Requires)) { return true; }
		const FInstitutionDef* I = XWInstitutions::Find(Def->Requires);
		if (OutWhy) { *OutWhy = XWTheme::Fmt(TEXT("UI.Court.NeedInst"), TEXT("Institution"), FText::FromString(I ? I->DisplayName : Def->Requires.ToString())); }
		return false;
	}

	FText Key(const TCHAR* Seg, const TCHAR* Field) { return XWText::Get(*FString::Printf(TEXT("UI.Court.Hub.%s.%s"), Seg, Field)); }

	void Enter(int32 I)
	{
		if (I < 0 || I >= NumItems || !IsOpen(Items[I].Seg)) { return; }
		if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->EnterSegment(Items[I].Seg); }
	}

	/**
	 * 入口页背景 bg/hall 正中那道门拱：上半截在面板后面，面板下面只剩两道金竖线伸到底，像多出一个空框。
	 * 用地面的颜色把面板以下的两道竖线和底边盖掉（金线在 1600 × 900 里 x 638 ~ 641、958 ~ 961，底边 y 896 ~ 899）
	 */
	class SArchMask : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SArchMask) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1600.0, 900.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2f K = FVector2f(Geo.GetLocalSize()) / FVector2f(1600.f, 900.f);
			const FLinearColor Floor = FLinearColor::FromSRGBColor(FColor(0x13, 0x0b, 0x12));
			const FLinearColor Inside = FLinearColor::FromSRGBColor(FColor(0x11, 0x0a, 0x13));
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(634.f, 560.f) * K, FVector2f(12.f, 340.f) * K, Floor);
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(954.f, 560.f) * K, FVector2f(12.f, 340.f) * K, Floor);
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(646.f, 893.f) * K, FVector2f(308.f, 7.f) * K, Inside);
			return Layer;
		}
	};

	/** 切换条「返回」前的「<」（样张 .back 的 M10 2 4 8l6 6） */
	class SChevron : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SChevron) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(16.0, 16.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			TArray<FVector2f> Pts = { FVector2f(10.f, 2.f), FVector2f(4.f, 8.f), FVector2f(10.f, 14.f) };
			FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, XWTheme::Text, true, 2.2f);
			return Layer;
		}
	};

	/** 切换条的底：不透明深底（样张 rgba(10,8,11,.88)；半透明时宽面板左上角的花饰透上来）、2px 墨框、里面一道细金线；「返回」右边一道竖分隔由内容自己画 */
	class SSwitchFrame : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSwitchFrame) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { ChildSlot.Padding(FMargin(10.f, 6.f))[A._Content.Widget]; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			XWC3::PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, FLinearColor::FromSRGBColor(FColor(0x0a, 0x08, 0x0b)));
			XWC3::PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, XWTheme::Ink, 2.f, XWTheme::Gold.CopyWithNewOpacity(0.45f), 1.f);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
		}
	};

	/** 分隔：一道线，正中一颗红菱 */
	class SDiamondRule : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDiamondRule) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(420.0, 14.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const FLinearColor L = FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a));
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(20.f, S.Y * 0.5f), FVector2f(S.X * 0.5f - 34.f, 1.f), L);
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(S.X * 0.5f + 14.f, S.Y * 0.5f), FVector2f(S.X * 0.5f - 34.f, 1.f), L);
			const FVector2f C(S.X * 0.5f, S.Y * 0.5f);
			XWC3::PaintPolygon(Out, Layer, Geo, { C + FVector2f(0.f, -5.f), C + FVector2f(5.f, 0.f), C + FVector2f(0.f, 5.f), C + FVector2f(-5.f, 0.f) }, XWTheme::RedDeep);
			return Layer;
		}
	};
}

namespace XWC3CourtHub
{
	TSharedRef<SWidget> MakeHub(const TWeakPtr<SXWCourtShell>& Shell)
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3HubImpl;
		ShellRef() = Shell;
		const FXWWorld* W = XWC3Court::World();
		const FEdictParams& P = XWParams::Get<FEdictParams>();
		const int32 Unhandled = W ? XWCourtDay::CountUnhandled(*W) : 0;
		if (!IsOpen(Items[FMath::Clamp(Sel(), 0, NumItems - 1)].Seg)) { Sel() = 0; }

		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (int32 I = 0; I < NumItems; ++I)
		{
			FText Why;
			const bool bOpen = IsOpen(Items[I].Seg, &Why);
			FText Prefix, Count, Unit;
			const FString Seg = Items[I].Seg;
			if (Seg == TEXT("Seg.Docs")) { Count = XWText::Int(Unhandled); Unit = XWText::Get(TEXT("UI.Court.Copies")); }
			else if (Seg == TEXT("Seg.Summons")) { Prefix = XWText::Get(TEXT("UI.Court.Left")); Count = XWText::Int(FMath::Max(0, P.SummonsPerCourt - (W ? W->Court.SummonsUsed : 0))); Unit = XWText::Get(TEXT("UI.Court.Times")); }
			else if (Seg == TEXT("Seg.SmallCouncil")) { Unit = XWText::Get(TEXT("UI.Court.NoLimit")); }
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHubRow).Icon(Items[I].Icon).Name(Key(Items[I].Seg, TEXT("Name"))).Desc(Key(Items[I].Seg, TEXT("Desc")))
				.Prefix(Prefix).Count(Count).Unit(Unit).bEnabled(bOpen).Why(Why)
				.bSelected_Lambda([I]() { return Sel() == I; })
				.OnHovered(FSimpleDelegate::CreateLambda([I]() { Sel() = I; }))
				.OnClicked(FSimpleDelegate::CreateLambda([I]() { Sel() = I; Enter(I); }))
				.OnThreadDropped(FOnThreadDropped::CreateLambda([I](int32 Thread) { Sel() = I; CarriedThread() = Thread; if (FString(Items[I].Seg) == TEXT("Seg.Docs")) { XWC3Docs::Carry(Thread); } else { XWC3Talk::CarryInto(Thread); } Enter(I); }))   // 拖一份祈愿到这一项上 = 带着这份进去（批阅文书停在这份；召见先选上递的人）
			];
		}

		// 结束临世：主钮 + 右边「还有 N 份祈愿未处理」
		TSharedRef<SWidget> End = SNew(SOverlay)
			+ SOverlay::Slot()
			[SNew(SButtonC3).Kind(EButton::Main).Width(466.f).TextShift(Unhandled > 0 ? 70.f : 0.f).Text(XWText::Get(TEXT("UI.Court.End"))).OnClicked(FSimpleDelegate::CreateLambda([]() { if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->TryEndCourt(); } }))]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 22.f, 0.f))
			[
				SNew(SBox).Visibility(Unhandled > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				[Label(XWTheme::Fmt(TEXT("UI.Court.UnhandledLeft"), TEXT("N"), XWText::Int(Unhandled)), Sans(ESize::ExtraSmall), Cream)]
			];
		XWC3Guide::Mark(TEXT("Court.End"), End);

		// 右边一张说明：现在选中的那一样做什么。照样张 05 的 .tip：不留空标题行，宽 320（300 会折出单字「实。」）
		const float HelpW = 320.f;
		TSharedRef<SWidget> Help = SNew(STextBlock).WrapTextAt(HelpW - 36.f).Font(Sans(ESize::M)).ColorAndOpacity(FSlateColor(XWTheme::Text)).LineHeightPercentage(1.15f)
			.Text_Lambda([]() { return Key(Items[FMath::Clamp(Sel(), 0, NumItems - 1)].Seg, TEXT("Help")); });
		TSharedRef<SWidget> HelpFlavor = SNew(STextBlock).WrapTextAt(HelpW - 36.f).Font(Kai(ESize::M)).ColorAndOpacity(FSlateColor(GodLight))
			.Text_Lambda([]() { return Key(Items[FMath::Clamp(Sel(), 0, NumItems - 1)].Seg, TEXT("Flavor")); });
		TSharedRef<SWidget> HelpCard = TipFrame(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Help]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[HelpFlavor],
			HelpW, FMargin(18.f, 22.f, 18.f, 12.f));

		return SNew(SOverlay)
			+ SOverlay::Slot()[MakeHallBackdrop()]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 156.f, 0.f, 0.f))
			[
				SNew(SBox).WidthOverride(532.f)
				[
					SNew(SPanelC3).bDash(true).Padding(FMargin(32.f, 66.f, 32.f, 30.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Rows]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 16.f)[SNew(SDiamondRule)]
						+ SVerticalBox::Slot().AutoHeight()[End]
					]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 100.f, 0.f, 0.f))[Picture(TEXT("deco/emblem_open"), 100.f)]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(1100.f, 262.f, 0.f, 0.f))[HelpCard];
	}

	TSharedRef<SWidget> MakeSegmentPage(const TWeakPtr<SXWCourtShell>& Shell, FName Segment, bool bOptional)
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3HubImpl;
		ShellRef() = Shell;
		const FXWWorld* W = XWC3Court::World();
		const FString Seg = Segment.ToString();
		if (Seg == TEXT("Seg.Oracle")) { return XWC3Oracle::MakePage(Shell); }   // 神谕页
		if (Seg == TEXT("Seg.Memorials") && XWC3Memorials::OwnsMain()) { return XWC3Memorials::MakePage(Shell); }   // 呈册（没有祈愿时走下面的「无事」页）
		if (Seg == TEXT("Seg.Docs") && XWC3Docs::IsActive()) { return XWC3Docs::MakePage(Shell); }   // 批阅文书（没有祈愿时走下面的「无事」页）
		if (Seg == TEXT("Seg.SecretOrder")) { return XWC3Edict::MakeSecretPage(Shell); }   // 密令
		if (Seg == TEXT("Seg.Council")) { return XWC3Talk::MakeCouncilPage(Shell); }   // 议事会、召见、密室小议
		if (Seg == TEXT("Seg.Summons")) { return XWC3Talk::MakeSummonsPage(Shell, TEXT("Summons")); }
		if (Seg == TEXT("Seg.SmallCouncil")) { return XWC3Talk::MakeSummonsPage(Shell, TEXT("SmallCouncil")); }
		// 这一段的页在第几步做（C3.md 第五节）
		int32 Step = 5;
		if (Seg == TEXT("Seg.Oracle")) { Step = 2; } else if (Seg == TEXT("Seg.Memorials")) { Step = 3; } else if (Seg == TEXT("Seg.Docs")) { Step = 4; } else if (Seg == TEXT("Seg.SecretOrder")) { Step = 6; }
		// 「无事」：要处理祈愿的几段，这次临世没有祈愿时
		const bool bNothing = W && (Seg == TEXT("Seg.Memorials") || Seg == TEXT("Seg.Council") || Seg == TEXT("Seg.Docs")) && XWCourtDay::CountUnhandled(*W) == 0;

		bool bNoOfficial = true;   // 一个神官都没有：没人递奏章，说清楚、指到任命
		if (const FCivilization* Yog = W ? W->GetEntities().FindCivilization(XWC3Court::YogCiv()) : nullptr)
		{
			for (FPersonHandle P : Yog->People) { if (XWOffices::GetOffice(*W, P)) { bNoOfficial = false; break; } }
		}
		TSharedRef<SWidget> Mid = bNothing
			? MakeEmptyState(XWText::Get(TEXT("UI.Court.Nothing")), XWText::Get(bNoOfficial ? TEXT("UI.Court.NothingNoOfficial") : TEXT("UI.Court.NothingFlavor")))
			: MakeEmptyState(XWText::Get(*(FString(TEXT("UI.Court.Seg.")) + Seg)), XWTheme::Fmt(TEXT("UI.Court.PageLater"), TEXT("Step"), XWText::Int(Step)));
		// 这一段自己的背景（「无事」页不用平的暗紫底，和前后几页连上）：批阅文书是书桌、呈册是呈册的底、议事会是议事厅
		const TCHAR* Bg = Seg == TEXT("Seg.Docs") ? TEXT("docs/desk") : Seg == TEXT("Seg.Memorials") ? TEXT("memo/bg") : Seg == TEXT("Seg.Council") ? TEXT("talk/council") : nullptr;
		TSharedRef<SOverlay> O = SNew(SOverlay);
		if (Bg) { O->AddSlot()[SNew(SImage).Image(Image(Bg))]; }
		O->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Mid];
		if (bOptional) { O->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(24.f, 72.f, 0.f, 0.f))[MakeSwitchStrip(Shell, Segment)]; }   // 左上一条切换：返回 + 四个小图标
		return O;
	}

	TSharedRef<SWidget> MakeHallBackdrop()
	{
		return SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(XWTheme::Image(TEXT("bg/hall")))]
			+ SOverlay::Slot()[SNew(XWC3HubImpl::SArchMask)];
	}

	TSharedRef<SWidget> MakeEmptyState(const FText& Title, const FText& Line)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FSlateFontInfo Big = Kai(ESize::Heading1, true);
		Big.Size = 40.f;
		Big.LetterSpacing = 300;
		// 字下垫一块暗底：书桌、殿堂这类亮一些的背景上也读得清
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.02f, 0.015f, 0.025f, 0.72f)).Padding(FMargin(56.f, 26.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Title, Big, Cream)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)[SNew(STextBlock).Text(Line).Font(Kai(ESize::ExtraLarge)).ColorAndOpacity(FSlateColor(Dim)).WrapTextAt(620.f).Justification(ETextJustify::Center)]   // 长句（没有神官时那句约 60 字）折成几行居中，不横穿整屏
			];
	}

	TSharedRef<SWidget> MakeSwitchStrip(const TWeakPtr<SXWCourtShell>& Shell, FName Segment)
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3HubImpl;
		ShellRef() = Shell;
		const FString Seg = Segment.ToString();
			TSharedRef<SHorizontalBox> Strip = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 10.f, 0.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(4.f, 0.f))
					.OnClicked_Lambda([]() { if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->ShowHub(); } return FReply::Handled(); })
					[
						SNew(SBox).HeightOverride(42.f).VAlign(VAlign_Center)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[SNew(SChevron)]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Get(TEXT("UI.Court.Back")), Sans(ESize::B), XWTheme::Text)]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 4.f, 8.f, 4.f)   // 「返回」右边一道竖分隔（样张 .back 的 border-right）
				[SNew(SBox).WidthOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(XWTheme::Line))]];
			for (int32 I = 0; I < NumItems; ++I)
			{
				const bool bOpen = IsOpen(Items[I].Seg);
				const bool bOn = Seg == Items[I].Seg;
				Strip->AddSlot().AutoWidth().Padding(3.f, 0.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).IsEnabled(bOpen)
					.OnClicked_Lambda([I]() { Sel() = I; Enter(I); return FReply::Handled(); })
					[
						SNew(SBox).WidthOverride(64.f).RenderOpacity(bOpen ? 1.f : 0.4f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[
								SNew(SBox).WidthOverride(42.f).HeightOverride(42.f)
								[
									SNew(SOverlay)
									+ SOverlay::Slot()[SNew(SImage).Image(Image(bOn ? TEXT("seal/medred") : TEXT("seal/medring")))]
									+ SOverlay::Slot().Padding(11.f)[SNew(SImage).Image(Image(FString(TEXT("icon/")) + Items[I].Icon)).ColorAndOpacity(FSlateColor(bOn ? Cream : Gold))]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Key(Items[I].Seg, TEXT("Name")), Sans(ESize::ExtraSmall), bOn ? Cream : Dim)]
						]
					]
				];
			}
			return SNew(SSwitchFrame)[Strip];   // 深底 + 墨框 + 细金线（不用平的灰紫块，那样像调试面板）
	}

	FReply OnHubKey(const FKeyEvent& E)
	{
		using namespace XWC3HubImpl;
		const FKey K = E.GetKey();
		if (K == EKeys::Up || K == EKeys::Down)
		{
			const int32 D = K == EKeys::Up ? -1 : 1;
			for (int32 Step = 1; Step <= NumItems; ++Step)
			{
				const int32 I = ((Sel() + D * Step) % NumItems + NumItems) % NumItems;
				if (IsOpen(Items[I].Seg)) { Sel() = I; break; }
			}
			return FReply::Handled();
		}
		if (K == EKeys::Enter) { Enter(Sel()); return FReply::Handled(); }
		return FReply::Unhandled();
	}
}
