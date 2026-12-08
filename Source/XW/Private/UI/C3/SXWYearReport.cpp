// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWYearReport.h"

#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWDocsPage.h"
#include "UI/C3/SXWErrandsPanel.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/SXWOracleReveal.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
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
	bool& Expanded() { static bool bValue = false; return bValue; }   // 「还有 N 条」展开
	bool& Accounts() { static bool bValue = false; return bValue; }   // 年账一行展开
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
		return FText::FromString(N > 0 ? FString::Printf(TEXT("+%d"), N) : N < 0 ? FString::Printf(TEXT("−%d"), -N) : FString(TEXT("±0")));   // 与顶栏同写法
	}

	/**
	 * 下一次临世：这一回合该开、还没开的临世写「即将开始」；否则和顶栏同一算法往后找第一个临世回合，
	 * 写「第 N 年结束后」（下一年就开写「本年结束后」）——年报与顶栏两处对得上（从下一回合算起：本回合开过的那次不算「即将开始」）
	 */
	FText NextCourt(const FXWWorld& W)
	{
		if (XWC3Court::IsCourtDue()) { return XWText::Get(TEXT("UI.YearReport.NextNow")); }
		const int32 Now = W.GetCurrentTurn();
		for (int32 T = Now + 1; T < Now + 200; ++T)
		{
			if (!XWCourtDay::GetCalendarOfTurn(W, T).bCourtBefore) { continue; }
			const int32 N = T - Now - 1;
			return N <= 0 ? XWText::Get(TEXT("UI.Hud.CourtAfterYear")) : XWTheme::Fmt(TEXT("UI.YearReport.NextIn"), TEXT("Year"), XWText::Int(XWCourtDay::GetCalendarOfTurn(W, T - 1).Year));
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

	/**
	 * 一个读数（样张 11 .rd）：一行「图标 · 名 …… 值」，值靠右、按涨跌上色；Tip 非空时名字画名词虚线、悬停出拆分。
	 * 图标一律同一亮度的线条图（暗红小图标在深底上看不见）
	 */
	TSharedRef<SWidget> Readout(const FString& Icon, const FText& Name, const FText& Value, const FLinearColor& Col, XWC3::FTipFactory Tip)
	{
		using namespace XWTheme;
		using namespace XWC3;
		TSharedRef<SWidget> NameW = Tip ? StaticCastSharedRef<SWidget>(SNew(STerm).Text(Name).Tip(Tip).Font(Sans(ESize::M)).Color(Dim)) : Label(Name, Sans(ESize::M), Dim);
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Line2).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(10.f, 6.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(XWTheme::Text))]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[NameW]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(Value, Sans(ESize::L, true), Col)]
				]
			];
	}

	/** 神性、金币一年的净变化与悬停（按来源列正负，看的那一年） */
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
		const int32 N = FMath::RoundToInt(Net);
		const FLinearColor Col = N < 0 ? Bad : Yield == EYieldType::Divinity ? GodLight : N > 0 ? Up : Cream;   // 神性紫、涨绿跌红（样张 11 .rd b.god / .up）
		return Readout(Icon, Name, Signed(Net), Col, Tip);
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
					+ SVerticalBox::Slot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.Memorials.ReporterLine"), TEXT("Who"), Who), Sans(ESize::S), Dim)]   // 纸是深底：字用亮色（墨色字看不见）
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(FText::FromString(XWMemorials::RenderSaid(*W, *M)), Sans(ESize::L), XWTheme::Text, true, 520.f)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 14.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(XWText::Get(TEXT("UI.YearReport.Close"))).OnClicked(FSimpleDelegate::CreateLambda(Close))], 600.f)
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
		else if (I == TEXT("Errand")) { Icon = TEXT("icon/g-summon"); Go = XWText::Get(TEXT("UI.YearReport.GoErrand")); }
		else if (I == TEXT("War")) { Icon = TEXT("alert/war"); Go = XWText::Get(TEXT("UI.YearReport.GoWars")); }
		else { Icon = TEXT("icon/g-docs"); }
		const FText Title = AccountCount > 0 ? XWTheme::Fmt(TEXT("UI.YearReport.Accounts"), TEXT("N"), XWText::Int(AccountCount)) : FText::FromString(L.Title);
		const FText Sub = AccountCount > 0 ? FText::GetEmpty() : FText::FromString(L.Sub);
		const FYearReportLine Copy = L;
		const bool bAccount = AccountCount > 0;
		auto Click = [Copy, bAccount]()
		{
			if (bAccount) { Accounts() = !Accounts(); Refresh(); return; }
			const FString Ic = Copy.Icon.ToString();
			if (Ic == TEXT("Sudden") && XWC3Court::IsCourtDue()) { return; }   // 进临世处理
			if (Ic == TEXT("Sudden") && Copy.Case != INDEX_NONE) { XWC3Docs::Carry(Copy.Case); XWC3Docs::OpenYear(); return; }   // 栏里那份亮金圈，开年里的突发页
			if (Ic == TEXT("Errand")) { XWC3Errands::Open(); return; }   // 敕令进展：开差事面板
			if (Ic == TEXT("War")) { XWC3Diplomacy::Open(XWC3Diplomacy::ETab::Wars, Copy.Civ); return; }   // 战事：开外交战事页选这一场
			if (Copy.Memorial != INDEX_NONE && (Ic == TEXT("Inform") || Ic == TEXT("Account"))) { ShowMemorial(Copy.Memorial); return; }
			const FXWWorld* W = XWC3Court::World();
			const FCity* C = W && Copy.City.IsSet() ? W->GetCities().Find(Copy.City) : nullptr;
			XWC3Court::FocusTile(Copy.Tile != INDEX_NONE ? Copy.Tile : C ? C->CenterTile : INDEX_NONE);   // 镜头移过去，年报留着
		};
		const FLinearColor TitleCol = L.bUrgent ? Bad : Cream;   // 深底：亮字（墨色看不见）
		TSharedRef<SWidget> Body = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(L.bUrgent ? FLinearColor(0.64f, 0.08f, 0.12f, 0.10f) : FLinearColor(0.f, 0.f, 0.f, 0.f)))]
				+ SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(L.bUrgent ? 3.f : 0.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Red))]]
				+ SOverlay::Slot().Padding(FMargin(10.f, 7.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
					[SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(L.bUrgent ? Bad : XWTheme::Text))]]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Label(Title, Kai(ESize::L, true), TitleCol, true, 400.f)]
						+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(Sub.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)[Label(Sub, Sans(ESize::S), Dim, true, 400.f)]]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(Go, Sans(ESize::S, true), bGo ? Gold : OffText)]
				]
			];
		if (!bGo && !Why.IsEmpty()) { const FText W2 = Why; return WithTip(Body, [W2](int32) { FTipContent C; C.Title = W2; return C; }); }
		return Body;
	}

	// ---------- 年报卷（样张 11 .rep / .rod / .tab）----------

	/** 一团实心圆（圆轴头、红点） */
	void PaintDot(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& C, float R, const FLinearColor& Col)
	{
		TArray<FVector2f> Pts;
		for (int32 I = 0; I < 20; ++I) { const float A = 2.f * PI * I / 20.f; Pts.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
		XWC3::PaintPolygon(Out, Layer, Geo, Pts, Col);
	}

	/** 木轴：圆角深色轴身（墨边）+ 两头圆形金轴头（径向渐变用三层圆近似）。整件高 30：轴身在下 24，轴头上探 6 */
	class SRod : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRod) : _Width(668.f) {}
			SLATE_ARGUMENT(float, Width)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { Wd = A._Width; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Wd, 30.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			using namespace XWTheme;
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			// 轴身：3 墨边 + 深底（样张 .rod：#2a2230 → #120d14）；不用静态圆角画刷：画出来是一条白杠
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(12.f, 6.f), FVector2f(S.X - 24.f, 24.f), FLinearColor::FromSRGBColor(FColor(0x0a, 0x07, 0x0b)));
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(15.f, 9.f), FVector2f(S.X - 30.f, 18.f), FLinearColor::FromSRGBColor(FColor(0x1e, 0x18, 0x22)));
			XWC3::PaintRect(Out, Layer + 1, Geo, FVector2f(26.f, 10.f), FVector2f(S.X - 52.f, 2.f), FLinearColor::FromSRGBColor(FColor(0x2a, 0x22, 0x30)));   // 上沿一道亮边（渐变的意思）
			for (const float X : { 14.f, S.X - 14.f })
			{
				const FVector2f C(X, 15.f);
				PaintDot(Out, Layer + 2, Geo, C, 15.f, Ink);
				PaintDot(Out, Layer + 3, Geo, C, 12.f, FLinearColor::FromSRGBColor(FColor(0x8a, 0x6a, 0x20)));
				PaintDot(Out, Layer + 4, Geo, C + FVector2f(-1.5f, -1.5f), 8.f, Gold);
				PaintDot(Out, Layer + 5, Geo, C + FVector2f(-3.f, -3.f), 3.5f, GoldLight);
			}
			return Layer + 5;
		}
	private:
		float Wd = 668.f;
	};

	/** 卷面：深底 rgba(23,19,26,.96)、3 墨边 + 2 内线、下沉投影、内圈 9 的金虚线 */
	class SRepPaper : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRepPaper) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { ChildSlot[A._Content.Widget]; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			using namespace XWTheme;
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(0.f, 14.f), S, FLinearColor(0.f, 0.f, 0.f, 0.55f));
			XWC3::PaintRect(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, FLinearColor::FromSRGBColor(FColor(23, 19, 26, 245)));
			XWC3::PaintFrame(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, Ink, 3.f, XWTheme::Line, 2.f);
			XWC3::PaintDashedRect(Out, Layer + 1, Geo, FVector2f(9.f, 9.f), S - FVector2f(18.f, 18.f), GoldLine, 4.f);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}
	};

	/** 分页签（样张 11 .tab）：上图标（30 圆章）、下名；件数是右上角圆角小牌（紧急事项红）；选中上沿 3px 朱 */
	class SRepTab : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRepTab) : _bOn(false), _bUrgent(false), _Count(0) {}
			SLATE_ARGUMENT(FString, Icon)
			SLATE_ARGUMENT(FText, Name)
			SLATE_ARGUMENT(bool, bOn)
			SLATE_ARGUMENT(bool, bUrgent)
			SLATE_ARGUMENT(int32, Count)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			using namespace XWTheme;
			bOn = A._bOn;
			OnClicked = A._OnClicked;
			const FLinearColor Ink0 = bOn ? Cream : Dim;
			TSharedRef<SOverlay> O = SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 8.f, 0.f, 8.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[XWC3::IconDisc(A._Icon, 30.f, Ink0, A._bUrgent ? TEXT("seal/medred") : TEXT("seal/medring"))]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 0.f)[XWC3::Label(A._Name, Sans(ESize::M), Ink0)]
				];
			O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 6.f, 8.f, 0.f)[XWC3::CountPill(XWText::Int(A._Count), A._bUrgent && A._Count > 0)];
			ChildSlot[O];
		}
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			using namespace XWTheme;
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			XWC3::PaintRect(Out, Layer, Geo, FVector2f::ZeroVector, S, bOn ? RedTab : IsHovered() ? XWTheme::Panel2 : Ink2);
			XWC3::PaintFrame(Out, Layer, Geo, FVector2f::ZeroVector, S, Line2, 1.5f, FLinearColor::Transparent, 0.f, true);
			if (bOn) { XWC3::PaintRect(Out, Layer + 1, Geo, FVector2f(1.5f, 1.5f), FVector2f(S.X - 3.f, 3.f), Red); }
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
			OnClicked.ExecuteIfBound();
			return FReply::Handled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
	private:
		bool bOn = false;
		FSimpleDelegate OnClicked;
	};

	const TCHAR* PageIcons[] = { TEXT("alert/exposed"), TEXT("icon/g-summon"), TEXT("menu/locate"), TEXT("icon/g-docs") };   // 与各页行的图标同一套

	/** 年报卷上的四个读数：下一次临世 · 神谕 · 神性 · 金币 */
	TSharedRef<SWidget> YearReadouts(const FXWWorld* W)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FText OracleTitle = XWText::Get(TEXT("UI.YearReport.Oracle"));
		const FText OracleNow = OracleLine(*W);
		FTipFactory OracleTip = [OracleTitle, OracleNow](int32) { FTipContent C; C.Title = OracleTitle; C.Rows.Add(Label(OracleNow, Sans(ESize::M), XWTheme::Text, true, 260.f)); return C; };
		TSharedRef<SWidget> Reads = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)[Readout(TEXT("menu/presence"), XWText::Get(TEXT("UI.YearReport.NextCourt")), NextCourt(*W), Cream, FTipFactory())]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[Readout(TEXT("menu/listen"), OracleTitle, OracleNow, Cream, OracleTip)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)[FlowReadout(*W, EYieldType::Divinity, TEXT("oracle/g-div"), TEXT("UI.YearReport.Divinity"))]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[FlowReadout(*W, EYieldType::Gold, TEXT("alert/unpaid"), TEXT("UI.YearReport.Gold"))]
			];
		return Reads;
	}

	/** 当前这一页的行（年账并成一行、超过 PageRows 收起） */
	TSharedRef<SVerticalBox> PageList(const TArray<FYearReportLine>& Lines)
	{
		using namespace XWTheme;
		using namespace XWC3;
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
			[SNew(SButtonC3).Kind(EButton::Second).Width(180.f).Text(XWTheme::Fmt(TEXT("UI.YearReport.More"), TEXT("N"), XWText::Int(Left))).OnClicked(FSimpleDelegate::CreateLambda([]() { Expanded() = true; Refresh(); }))];
		}
		if (Mine.Num() == 0 && Acc.Num() == 0) { List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 30.f)[Label(XWText::Get(TEXT("UI.YearReport.Empty")), Sans(ESize::M), Dim)]; }
		return List;
	}

	class SYearReport : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SYearReport) {}
		SLATE_END_ARGS()
		static TWeakPtr<SYearReport>& Live() { static TWeakPtr<SYearReport> V; return V; }
		void Construct(const FArguments&)
		{
			using namespace XWC3;
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.28f))).Visibility(EVisibility::HitTestInvisible)]   // 轻压暗，两侧露地图
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)   // 1600 x 900 设计框居中；卷顶 130、高 640（样张 11，上轴离顶栏留 40 以上）
				[
					SNew(SBox).WidthOverride(1600.f).HeightOverride(900.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 130.f - 14.f, 0.f, 0.f))[SAssignNew(Body, SBox)]
						+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(12.f, 0.f, 0.f, 10.f))   // 键位行在屏幕左下（样张 .keys left 24 bottom 10）
						[Keys({ { FText::FromString(TEXT("← →")), XWText::Get(TEXT("UI.YearReport.KeySwitchDo")) }, { XWText::Get(TEXT("UI.YearReport.KeyClick")), XWText::Get(TEXT("UI.YearReport.KeyClickDo")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.YearReport.Close")) } })]
					]
				]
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
			const FSimpleDelegate D = Closed();   // 该开临世时出进入提醒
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

			// 读数两行两列（样张 11 .reads：grid 两列、gap 8）
			TSharedRef<SWidget> Reads = YearReadouts(W);

			// 页签：四格等分，图标在上、名在下，件数是右上角小牌（紧急事项红；样张 11 .tab）
			TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
			for (int32 P = 0; P < 4; ++P)
			{
				Tabs->AddSlot().FillWidth(1.f).Padding(P > 0 ? 6.f : 0.f, 0.f, 0.f, 0.f)
				[
					SNew(SRepTab).Icon(PageIcons[P]).Name(XWText::Get(PageKeys[P])).Count(Counts[P]).bUrgent(P == 0).bOn(P == Page())
					.OnClicked(FSimpleDelegate::CreateLambda([P]() { Page() = P; Expanded() = false; Refresh(); }))
				];
			}

			// 这一页的行：有警报 > 有期限 > 其余（U7；规则层同一栏里已按先后）；年账并成一行
			TSharedRef<SVerticalBox> List = PageList(Lines);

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
			Rack->SetTokens(Tokens);   // 年里的祈愿栏：只放开着的突发
			Rack->SetVisibility(Tokens.Num() > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
			TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
			for (int32 P = 0; P < 4; ++P) { Dots->AddSlot().AutoWidth().Padding(4.f, 0.f)[SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(P == Page() ? Red : Line3))]]; }

			auto HLine = [](float H, const FLinearColor& Col) { return SNew(SBox).HeightOverride(H)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col))]; };
			TSharedRef<SWidget> Content = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 22.f, 0.f, 0.f)[RibbonTitle(XWTheme::Fmt(TEXT("UI.YearReport.Title"), TEXT("N"), XWText::Int(Year)), false)]
				+ SVerticalBox::Slot().AutoHeight().Padding(34.f, 16.f, 34.f, 6.f)[Reads]
				+ SVerticalBox::Slot().AutoHeight().Padding(30.f, 12.f, 30.f, 0.f)[Tabs]
				+ SVerticalBox::Slot().AutoHeight().Padding(30.f, 0.f)[HLine(2.f, Ink)]
				+ SVerticalBox::Slot().AutoHeight().Padding(30.f, 0.f)[HLine(1.f, XWTheme::Line)]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(30.f, 8.f, 30.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
				+ SVerticalBox::Slot().AutoHeight().Padding(30.f, 6.f, 30.f, 0.f)[HLine(1.f, Line2)]
				+ SVerticalBox::Slot().AutoHeight().Padding(30.f, 10.f, 30.f, 26.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(NewSudden > 0 ? XWTheme::Fmt(TEXT("UI.YearReport.SuddenIn"), TEXT("N"), XWText::Int(NewSudden)) : FText::GetEmpty(), Sans(ESize::M), Bad, true, 220.f)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[Dots]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(XWText::Get(TEXT("UI.YearReport.Close"))).OnClicked(FSimpleDelegate::CreateStatic(&SYearReport::Close))]   // P5 红缎带（样张 .ribbon）
				];
			// 卷：600 x 640 的卷面，上下木轴各探出卷面 22（轴头再探 12），轴身压卷边 14（样张 .rod.t top -14 / .rod.b bottom -14）
			Body->SetContent(
				SNew(SBox).WidthOverride(668.f).HeightOverride(668.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().Padding(FMargin(34.f, 14.f, 34.f, 14.f))[SNew(SRepPaper)[Content]]
					+ SOverlay::Slot().VAlign(VAlign_Top).Padding(FMargin(0.f, -6.f, 0.f, 0.f))[SNew(SRod).Width(668.f)]
					+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SRod).Width(668.f)]
				]);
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
		Page() = 1;   // 停在第一页有事的（紧急、敕令进展、世界大事、一般奏报的次序）；都没有停在敕令进展
		for (int32 P = 0; P < 4; ++P)
		{
			if (Lines.ContainsByPredicate([P](const FYearReportLine& L) { return L.Column == Pages[P]; })) { Page() = P; break; }
		}
		if (SYearReport::Live().IsValid()) { SYearReport::Close(); }
		Closed() = OnClosed;
		TSharedRef<SYearReport> S = SNew(SYearReport);
		SYearReport::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Page, S);
		XWC3OracleReveal::MaybeShow();   // 年里完成、还没揭过的神谕牌先弹（卡片层压在年报上）
	}

	int32 LastOpenedTurn() { return LastOpened(); }

	void DevPage(int32 InPage)
	{
		Page() = FMath::Clamp(InPage, 0, 3);
		Expanded() = false;
		Refresh();
	}
}
