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
#include "UI/XWWidgets.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Input/Events.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/CourtDay.h"
#include "World/Edicts.h"
#include "World/Institutions.h"
#include "World/XWWorld.h"

namespace XWC3HubImpl
{
	/** 拖进来带着的那一份（第 5 步召见、群聊接收时读） */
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
			XWPaintPolygon(Out, Layer, Geo, { C + FVector2f(0.f, -5.f), C + FVector2f(5.f, 0.f), C + FVector2f(0.f, 5.f), C + FVector2f(-5.f, 0.f) }, XWTheme::RedDeep);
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
				.OnThreadDropped(FOnThreadDropped::CreateLambda([I](int32 Thread) { Sel() = I; CarriedThread() = Thread; if (FString(Items[I].Seg) == TEXT("Seg.Docs")) { XWC3Docs::Carry(Thread); } else { XWC3Talk::CarryInto(Thread); } Enter(I); }))   // 拖一份祈愿到这一项上 = 带着这份进去（批阅文书停在这份；召见第 5 步先选上递的人）
			];
		}

		// 结束临世：主钮 + 右边「还有 N 份祈愿未处理」
		TSharedRef<SWidget> End = SNew(SOverlay)
			+ SOverlay::Slot()
			[SNew(SButtonC3).Kind(EButton::Main).Width(466.f).TextShift(Unhandled > 0 ? 70.f : 0.f).Text(XWText::Get(TEXT("UI.Court.End"))).OnClicked(FSimpleDelegate::CreateLambda([]() { if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->TryEndCourt(); } }))]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 22.f, 0.f))
			[
				SNew(SBox).Visibility(Unhandled > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				[Label(XWTheme::Fmt(TEXT("UI.Court.UnhandledLeft"), TEXT("N"), XWText::Int(Unhandled)), Sans(ESize::XS), Cream)]
			];
		XWC3Guide::Mark(TEXT("Court.End"), End);

		// 右边一张说明：现在选中的那一样做什么
		TSharedRef<SWidget> Help = SNew(SBox).WidthOverride(296.f)
		[
			SNew(STextBlock).AutoWrapText(true).Font(Sans(ESize::M)).ColorAndOpacity(FSlateColor(XWTheme::Text))
			.Text_Lambda([]() { return Key(Items[FMath::Clamp(Sel(), 0, NumItems - 1)].Seg, TEXT("Help")); })
		];
		TSharedRef<SWidget> HelpFlavor = SNew(STextBlock).AutoWrapText(true).Font(Kai(ESize::M)).ColorAndOpacity(FSlateColor(GodLight))
			.Text_Lambda([]() { return Key(Items[FMath::Clamp(Sel(), 0, NumItems - 1)].Seg, TEXT("Flavor")); });
		FTipContent HelpBox;
		HelpBox.Rows.Add(Help);
		HelpBox.Rows.Add(HelpFlavor);

		return SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("bg/hall")))]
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
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(1104.f, 266.f, 0.f, 0.f))[TipBox(HelpBox, false, 296.f)];
	}

	TSharedRef<SWidget> MakeSegmentPage(const TWeakPtr<SXWCourtShell>& Shell, FName Segment, bool bOptional)
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3HubImpl;
		ShellRef() = Shell;
		const FXWWorld* W = XWC3Court::World();
		const FString Seg = Segment.ToString();
		if (Seg == TEXT("Seg.Oracle")) { return XWC3Oracle::MakePage(Shell); }   // C3 第 2 步：神谕页
		if (Seg == TEXT("Seg.Memorials") && XWC3Memorials::OwnsMain()) { return XWC3Memorials::MakePage(Shell); }
		if (Seg == TEXT("Seg.Docs") && XWC3Docs::IsActive()) { return XWC3Docs::MakePage(Shell); }
		if (Seg == TEXT("Seg.SecretOrder")) { return XWC3Edict::MakeSecretPage(Shell); }   // C3 第 6 步：密令
		if (Seg == TEXT("Seg.Council")) { return XWC3Talk::MakeCouncilPage(Shell); }   // C3 第 5 步：议事会、召见、密室小议
		if (Seg == TEXT("Seg.Summons")) { return XWC3Talk::MakeSummonsPage(Shell, TEXT("Summons")); }
		if (Seg == TEXT("Seg.SmallCouncil")) { return XWC3Talk::MakeSummonsPage(Shell, TEXT("SmallCouncil")); }   // C3 第 4 步：批阅文书（没有祈愿时照旧「无事」页）   // C3 第 3 步：呈册（没有祈愿时照旧「无事」页）
		// 这一段的页在第几步做（C3.md 第五节）
		int32 Step = 5;
		if (Seg == TEXT("Seg.Oracle")) { Step = 2; } else if (Seg == TEXT("Seg.Memorials")) { Step = 3; } else if (Seg == TEXT("Seg.Docs")) { Step = 4; } else if (Seg == TEXT("Seg.SecretOrder")) { Step = 6; }
		// 「无事」：要处理祈愿的几段，这次临世没有祈愿时
		const bool bNothing = W && (Seg == TEXT("Seg.Memorials") || Seg == TEXT("Seg.Council") || Seg == TEXT("Seg.Docs")) && XWCourtDay::CountUnhandled(*W) == 0;

		FSlateFontInfo Big = Kai(ESize::H1, true);
		Big.Size = 52.f;
		Big.LetterSpacing = 300;
		TSharedRef<SVerticalBox> Mid = SNew(SVerticalBox);
		if (bNothing)
		{
			Mid->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Court.Nothing")), Big, Cream)];
			Mid->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Court.NothingFlavor")), Kai(ESize::XL), Dim)];
		}
		else
		{
			Mid->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(*(FString(TEXT("UI.Court.Seg.")) + Seg)), Big, Cream)];
			Mid->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.Court.PageLater"), TEXT("Step"), XWText::Int(Step)), Sans(ESize::B), Dim)];
		}
		TSharedRef<SOverlay> O = SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Mid];
		if (bOptional) { O->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(24.f, 72.f, 0.f, 0.f))[MakeSwitchStrip(Shell, Segment)]; }   // 左上一条切换：返回 + 四个小图标
		return O;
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
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(8.f, 4.f))
					.OnClicked_Lambda([]() { if (TSharedPtr<SXWCourtShell> S = ShellRef().Pin()) { S->ShowHub(); } return FReply::Handled(); })
					[Label(XWText::Get(TEXT("UI.Court.Back")), Sans(ESize::B), Cream)]
				];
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
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Key(Items[I].Seg, TEXT("Name")), Sans(ESize::XS), bOn ? Cream : Dim)]
						]
					]
				];
			}
			return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.04f, 0.03f, 0.045f, 0.88f)).Padding(FMargin(6.f, 6.f))[Strip];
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
