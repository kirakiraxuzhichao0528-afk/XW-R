// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWYearReport.h"

#include "UI/C3/SXWDocsPage.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/SXWOracleReveal.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Cases.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Family.h"
#include "World/Holdings.h"
#include "World/Memorials.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"
#include "World/YearReport.h"

namespace XWC3YearImpl
{
	int32& Turn() { static int32 V = 0; return V; }
	int32& LastOpened() { static int32 V = INDEX_NONE; return V; }
	FSimpleDelegate& Closed() { static FSimpleDelegate V; return V; }
	int32& Page() { static int32 V = 0; return V; }
	bool& Expanded() { static bool V = false; return V; }   // 「还有 N 条」展开（8-2 甲）
	bool& Accounts() { static bool V = false; return V; }   // 年账一行展开（8-3 甲）
	const EYearReportColumn Pages[] = { EYearReportColumn::Urgent, EYearReportColumn::Orders, EYearReportColumn::News, EYearReportColumn::Inform };
	const TCHAR* PageKeys[] = { TEXT("UI.YearReport.TabUrgent"), TEXT("UI.YearReport.TabOrders"), TEXT("UI.YearReport.TabNews"), TEXT("UI.YearReport.TabInform") };
	const int32 PageRows = 5;

	void Refresh();

	int32 YearOfTurn(int32 T) { return T / FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear); }

	FText ReasonName(FName Reason)
	{
		const FString Key = TEXT("LedgerReasons.") + Reason.ToString();
		return XWText::Has(*Key) ? XWText::Get(*Key) : XWText::Get(TEXT("LedgerReasons.Other"));
	}

	FText Signed(float V)
	{
		const int32 N = FMath::RoundToInt(V);
		return FText::FromString(N > 0 ? FString::Printf(TEXT("+%d"), N) : N < 0 ? FString::Printf(TEXT("−%d"), -N) : FString(TEXT("0")));
	}

	/** 下一次临世：从现在往后找第一个临世年；就是这一年写「即将开始」（8-1 甲） */
	FText NextCourt(const FXWWorld& W)
	{
		const int32 Now = W.GetCurrentTurn();
		const int32 NowYear = XWCourtDay::GetCalendarOfTurn(W, Now).Year;
		for (int32 T = Now; T < Now + 200; ++T)
		{
			const XWCourtDay::FCalendar C = XWCourtDay::GetCalendarOfTurn(W, T);
			if (!C.bCourtBefore) { continue; }
			const int32 N = C.Year - NowYear;
			return N <= 0 ? XWText::Get(TEXT("UI.YearReport.NextNow")) : XWTheme::Fmt(TEXT("UI.YearReport.NextIn"), TEXT("N"), XWText::Int(N));
		}
		return XWText::Get(TEXT("UI.YearReport.OracleNone"));
	}

	FText OracleLine(const FXWWorld& W)
	{
		const FOracleCard* C = W.Oracles.Cards.Num() > 0 ? &W.Oracles.Cards.Last() : nullptr;
		if (!C) { return XWText::Get(TEXT("UI.YearReport.OracleNone")); }
		const TCHAR* St = C->Status == EOracleCardStatus::Done ? TEXT("UI.YearReport.OracleDone") : C->Status == EOracleCardStatus::Failed ? TEXT("UI.YearReport.OracleFailed") : TEXT("UI.YearReport.OracleActive");
		return FText::Format(FText::FromString(TEXT("{0} · {1}")), XWText::Get(*(TEXT("OracleArcana.") + C->Arcana.ToString() + TEXT(".Name"))), XWText::Get(St));
	}

	/** 一个读数：名在上、值在下；Tip 非空就悬停出拆分 */
	TSharedRef<SWidget> Readout(const FString& Icon, const FText& Name, const FText& Value, const FLinearColor& Col, XWC3::FTipFactory Tip)
	{
		using namespace XWTheme;
		using namespace XWC3;
		// 样张 11 .rd：深底框、名字暗、值亮（11-20 试玩：原来用纸面墨色，深底上几乎看不见）
		TSharedRef<SWidget> W = SNew(SBox).WidthOverride(240.f).Padding(FMargin(4.f, 4.f))
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x2c, 0x24, 0x30))).Padding(1.5f)
				[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x0b, 0x09, 0x0c))).Padding(FMargin(10.f, 6.f))
				[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(Dim))]]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Label(Name, Sans(ESize::XS), Dim)]
					+ SVerticalBox::Slot().AutoHeight()[Label(Value, Kai(ESize::L, true), Col)]
				]
				]
				]
			];
		return Tip ? WithTip(W, Tip) : W;
	}

	/** 神性、金币一年的净变化与悬停（按来源列正负，8-4 甲：看的那一年） */
	TSharedRef<SWidget> FlowReadout(const FXWWorld& W, EYieldType Yield, const FString& Icon, const TCHAR* NameKey)
	{
		using namespace XWTheme;
		using namespace XWC3;
		TArray<TPair<FName, float>> By;
		const float Net = XWHoldings::GetYearFlow(W, FHolder::Treasury(XWC3Court::YogCiv()), Yield, YearOfTurn(Turn()), By);
		const FText Name = XWText::Get(NameKey);
		FTipFactory Tip = [By, Name](int32)
		{
			FTipContent C;
			C.Title = Name;
			if (By.Num() == 0) { C.Rows.Add(Label(XWText::Get(TEXT("UI.YearReport.FlowNone")), Sans(ESize::M), Dim)); }
			for (const TPair<FName, float>& P : By)
			{
				C.Rows.Add(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(ReasonName(P.Key), Sans(ESize::M), XWTheme::Text)]
					+ SHorizontalBox::Slot().AutoWidth()[Label(Signed(P.Value), Sans(ESize::M, true), P.Value >= 0.f ? Good : Bad)]);
			}
			return C;
		};
		return Readout(Icon, Name, Signed(Net), Net > 0.f ? Up : Net < 0.f ? Bad : Cream, Tip);
	}

	/** 一般奏报的一本（只读小卡）：呈报人与他的话 */
	void ShowMemorial(int32 Id)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* W = XWC3Court::World();
		const FMemorial* M = W ? XWMemorials::Find(*W, Id) : nullptr;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false);
		if (!M || !Host.IsValid()) { return; }
		const FText Who = M->Author.IsSet() ? FText::FromString(XWFamily::GetDisplayName(*W, M->Author)) : XWText::Get(TEXT("UI.Court.Nobody"));
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); } };
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([Close]() { Close(); return FReply::Handled(); })]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				Scroll(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Memorials.ReporterLine"), TEXT("Who"), Who), Sans(ESize::S), WoodText)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(FText::FromString(XWMemorials::RenderSaid(*W, *M)), Sans(ESize::L), WoodDark, true, 520.f)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 14.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::PaperLine).Width(120.f).Text(XWText::Get(TEXT("UI.YearReport.Close"))).OnClicked(FSimpleDelegate::CreateLambda(Close))], 600.f)
			]);
	}

	/** 一行（规格 Y5）：图标 · 标题 + 下一行一句 · 右边去处；紧急的红 */
	TSharedRef<SWidget> Row(const FYearReportLine& L, int32 AccountCount = 0)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FString Icon = TEXT("icon/g-docs");
		FText Go;
		bool bGo = true;
		FText Why;
		const FString I = L.Icon.ToString();
		if (I == TEXT("Sudden")) { Icon = TEXT("alert/exposed"); Go = XWText::Get(XWC3Court::IsCourtDue() ? TEXT("UI.YearReport.ToCourt") : TEXT("UI.YearReport.GoRack")); }
		else if (I == TEXT("Volcano")) { Icon = TEXT("alert/volcano"); Go = XWText::Get(TEXT("UI.YearReport.GoMap")); }
		else if (I == TEXT("News")) { Icon = TEXT("menu/locate"); Go = XWText::Get(TEXT("UI.YearReport.GoMap")); bGo = L.City.IsSet() || L.Tile != INDEX_NONE; }
		else if (I == TEXT("Errand")) { Icon = TEXT("icon/g-summon"); Go = XWText::Get(TEXT("UI.YearReport.GoErrand")); bGo = false; Why = XWText::Get(TEXT("UI.YearReport.ErrandLater")); }
		else { Icon = TEXT("icon/g-docs"); }
		const FText Title = AccountCount > 0 ? XWTheme::Fmt(TEXT("UI.YearReport.Accounts"), TEXT("N"), XWText::Int(AccountCount)) : FText::FromString(L.Title);
		const FText Sub = AccountCount > 0 ? FText::GetEmpty() : FText::FromString(L.Sub);
		const FYearReportLine Copy = L;
		const bool bAccount = AccountCount > 0;
		auto Click = [Copy, bAccount]()
		{
			if (bAccount) { Accounts() = !Accounts(); Refresh(); return; }
			const FString Ic = Copy.Icon.ToString();
			if (Ic == TEXT("Sudden") && XWC3Court::IsCourtDue()) { return; }   // 10b-8 甲：进临世处理
			if (Ic == TEXT("Sudden") && Copy.Case != INDEX_NONE) { XWC3Docs::Carry(Copy.Case); XWC3Docs::OpenYear(); return; }   // 栏里那份亮金圈，开年里的突发页
			if (Ic == TEXT("Errand")) { return; }
			if (Copy.Memorial != INDEX_NONE && (Ic == TEXT("Inform") || Ic == TEXT("Account"))) { ShowMemorial(Copy.Memorial); return; }
			const FXWWorld* W = XWC3Court::World();
			const FCity* C = W && Copy.City.IsSet() ? W->GetCities().Find(Copy.City) : nullptr;
			XWC3Court::FocusTile(Copy.Tile != INDEX_NONE ? Copy.Tile : C ? C->CenterTile : INDEX_NONE);   // 镜头移过去，年报留着
		};
		const FLinearColor TitleCol = L.bUrgent ? RedDeep : WoodDark;
		TSharedRef<SWidget> Body = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(L.bUrgent ? FLinearColor(0.64f, 0.08f, 0.12f, 0.10f) : FLinearColor(0.f, 0.f, 0.f, 0.f)))]
				+ SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(L.bUrgent ? 3.f : 0.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(RedDeep))]]
				+ SOverlay::Slot().Padding(FMargin(10.f, 7.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
					[SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(L.bUrgent ? RedDeep : WoodText))]]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(Title, Kai(ESize::L, true), TitleCol, true, 400.f)]
						+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(Sub.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)[Label(Sub, Sans(ESize::S), WoodText, true, 400.f)]]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(Go, Sans(ESize::S, true), bGo ? WoodDark : WoodText)]
				]
			];
		if (!bGo && !Why.IsEmpty()) { const FText W2 = Why; return WithTip(Body, [W2](int32) { FTipContent C; C.Title = W2; return C; }); }
		return Body;
	}

	class SYearReport : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SYearReport) {}
		SLATE_END_ARGS()
		static TWeakPtr<SYearReport>& Live() { static TWeakPtr<SYearReport> V; return V; }
		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.28f))).Visibility(EVisibility::HitTestInvisible)]   // 轻压暗，两侧露地图
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SAssignNew(Body, SBox)]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 80.f, 22.f, 0.f))[SAssignNew(Rack, XWC3::SRack)]
			];
			Rebuild();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Left) { Page() = (Page() + 3) % 4; Expanded() = false; Rebuild(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Right) { Page() = (Page() + 1) % 4; Expanded() = false; Rebuild(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Escape) { Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Page); }
			Live().Reset();
			const FSimpleDelegate D = Closed();   // 10b：该开临世出进入提醒
			Closed().Unbind();
			D.ExecuteIfBound();
		}
		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			if (!W) { Body->SetContent(SNullWidget::NullWidget); return; }
			TArray<FYearReportLine> Lines;
			XWYearReport::Build(*W, XWC3Court::YogCiv(), Turn(), Lines);
			int32 Counts[4] = { 0, 0, 0, 0 };
			for (const FYearReportLine& L : Lines) { for (int32 P = 0; P < 4; ++P) { if (L.Column == Pages[P]) { ++Counts[P]; } } }

			// 读数两行两列
			TSharedRef<SWidget> Reads = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Readout(TEXT("menu/presence"), XWText::Get(TEXT("UI.YearReport.NextCourt")), NextCourt(*W), Cream, FTipFactory())]
					+ SHorizontalBox::Slot().AutoWidth()[Readout(TEXT("oracle/g-eye"), XWText::Get(TEXT("UI.YearReport.Oracle")), OracleLine(*W), Cream, FTipFactory())]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[FlowReadout(*W, EYieldType::Divinity, TEXT("oracle/g-div"), TEXT("UI.YearReport.Divinity"))]
					+ SHorizontalBox::Slot().AutoWidth()[FlowReadout(*W, EYieldType::Gold, TEXT("alert/unpaid"), TEXT("UI.YearReport.Gold"))]
				];

			// 页签
			TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
			for (int32 P = 0; P < 4; ++P)
			{
				Tabs->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(STab).Text(XWTheme::Fmt(TEXT("UI.YearReport.TabCount"), TEXT("Name"), XWText::Get(PageKeys[P]), TEXT("N"), XWText::Int(Counts[P])))
					.bOn(P == Page()).bDot(P == 0 && Counts[0] > 0)
					.OnClicked(FSimpleDelegate::CreateLambda([P]() { Page() = P; Expanded() = false; Refresh(); }))
				];
			}

			// 这一页的行：有警报 > 有期限 > 其余（U7；规则层同一栏里已按先后）；年账并成一行（8-3 甲）
			TArray<FYearReportLine> Mine;
			TArray<FYearReportLine> Acc;
			for (const FYearReportLine& L : Lines)
			{
				if (L.Column != Pages[Page()]) { continue; }
				if (L.Icon == FName(TEXT("Account"))) { Acc.Add(L); continue; }
				Mine.Add(L);
			}
			Mine.StableSort([](const FYearReportLine& A, const FYearReportLine& B) { return A.bUrgent && !B.bUrgent; });
			TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
			int32 Shown = 0;
			const int32 Limit = Expanded() ? MAX_int32 : PageRows;
			if (Acc.Num() > 0)
			{
				List->AddSlot().AutoHeight()[Row(Acc[0], Acc.Num())];
				++Shown;
				if (Accounts()) { for (const FYearReportLine& L : Acc) { List->AddSlot().AutoHeight().Padding(24.f, 0.f, 0.f, 0.f)[Row(L)]; } }
			}
			for (const FYearReportLine& L : Mine)
			{
				if (Shown >= Limit) { break; }
				List->AddSlot().AutoHeight()[Row(L)];
				++Shown;
			}
			const int32 Left = (Mine.Num() + (Acc.Num() > 0 ? 1 : 0)) - Shown;
			if (Left > 0)
			{
				List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f)
				[SNew(SButtonC3).Kind(EButton::PaperLine).Width(180.f).Text(XWTheme::Fmt(TEXT("UI.YearReport.More"), TEXT("N"), XWText::Int(Left))).OnClicked(FSimpleDelegate::CreateLambda([]() { Expanded() = true; Refresh(); }))];
			}
			if (Mine.Num() == 0 && Acc.Num() == 0) { List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 30.f)[Label(XWText::Get(TEXT("UI.YearReport.Empty")), Sans(ESize::M), WoodText)]; }

			// 底行：这一年新开的突发 · 页码圆点 · 关闭
			int32 NewSudden = 0;
			const int32 Year = XWCourtDay::GetCalendarOfTurn(*W, Turn()).Year;
			TArray<FRackToken> Tokens;
			for (const FDocCase& C : W->Documents.Cases)
			{
				if (!C.bSudden || C.Civ != XWC3Court::YogCiv()) { continue; }
				if (XWCourtDay::GetCalendarOfTurn(*W, C.OpenedTurn).Year == Year) { ++NewSudden; }
				if (!C.IsOpen() || C.bWithheld) { continue; }
				FRackToken T;
				T.Icon = XWC3Court::KindIcon(C);
				T.bUrgent = true;
				T.Title = XWC3Court::ShortName(C);
				T.Line = XWC3Court::WhoAsks(C);
				T.Thread = C.Thread;
				const int32 Th = C.Thread;
				T.OnClicked = FSimpleDelegate::CreateLambda([Th]() { if (XWC3Court::IsCourtDue()) { return; } XWC3Docs::Carry(Th); XWC3Docs::OpenYear(); });
				Tokens.Add(T);
			}
			Rack->SetTokens(Tokens);   // 年里的祈愿栏：只放开着的突发（8-5 甲）
			Rack->SetVisibility(Tokens.Num() > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
			TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
			for (int32 P = 0; P < 4; ++P) { Dots->AddSlot().AutoWidth().Padding(4.f, 0.f)[SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(P == Page() ? RedDeep : WoodText))]]; }

			TSharedRef<SWidget> Content = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[RibbonTitle(XWTheme::Fmt(TEXT("UI.YearReport.Title"), TEXT("N"), XWText::Int(Year)), false)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 6.f)[Reads]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 6.f)[Tabs]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(360.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(NewSudden > 0 ? XWTheme::Fmt(TEXT("UI.YearReport.SuddenIn"), TEXT("N"), XWText::Int(NewSudden)) : FText::GetEmpty(), Sans(ESize::S, true), RedDeep, true, 220.f)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[Dots]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::PaperLine).Width(120.f).Text(XWText::Get(TEXT("UI.YearReport.Close"))).OnClicked(FSimpleDelegate::CreateStatic(&SYearReport::Close))]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)
				[Keys({ { FText::FromString(TEXT("← →")), XWText::Get(TEXT("UI.YearReport.KeySwitchDo")) }, { XWText::Get(TEXT("UI.YearReport.KeyClick")), XWText::Get(TEXT("UI.YearReport.KeyClickDo")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.YearReport.Close")) } })];
			Body->SetContent(Scroll(Content, 600.f, false, FMargin(36.f, 24.f, 36.f, 18.f)));
		}
	private:
		TSharedPtr<SBox> Body;
		TSharedPtr<XWC3::SRack> Rack;
	};

	void Refresh()
	{
		if (TSharedPtr<SYearReport> S = SYearReport::Live().Pin()) { S->Rebuild(); }
	}
}

namespace XWC3YearReport
{
	using namespace XWC3YearImpl;

	void Open(int32 InTurn, FSimpleDelegate OnClosed)
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!W || !Host.IsValid()) { return; }
		Turn() = InTurn == INDEX_NONE ? FMath::Max(0, W->GetCurrentTurn() - 1) : InTurn;
		LastOpened() = Turn();
		Expanded() = false; Accounts() = false;
		TArray<FYearReportLine> Lines;
		XWYearReport::Build(*W, XWC3Court::YogCiv(), Turn(), Lines);
		Page() = Lines.ContainsByPredicate([](const FYearReportLine& L) { return L.Column == EYearReportColumn::Urgent; }) ? 0 : 1;   // 有紧急事项停在那页，没有停在敕令进展
		if (SYearReport::Live().IsValid()) { SYearReport::Close(); }
		Closed() = OnClosed;
		TSharedRef<SYearReport> S = SNew(SYearReport);
		SYearReport::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Page, S);
		XWC3OracleReveal::MaybeShow();   // 年里完成、还没揭过的神谕牌先弹（卡片层压在年报上，7-2 甲）
	}

	int32 LastOpenedTurn() { return LastOpened(); }

	void DevPage(int32 InPage)
	{
		Page() = FMath::Clamp(InPage, 0, 3);
		Expanded() = false;
		Refresh();
	}
}
