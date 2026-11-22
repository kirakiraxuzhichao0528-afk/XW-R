// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWChroniclePanel.h"

#include "UI/C3/SXWBattleView.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWYearReport.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Story/StoryEngine.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Aging.h"
#include "World/Chronicle.h"
#include "World/CourtDay.h"
#include "World/XWWorld.h"

namespace XWC3ChronImpl
{
	using namespace XWTheme;
	using namespace XWC3;
	using XWC3Chronicle::EFilter;
	using XWC3Chronicle::FFocus;

	struct FState
	{
		EFilter Filter = EFilter::All;
		FFocus Focus;
		TSet<int32> OpenCourts;
		TSet<int32> OpenYears;
		bool bInit = false;
	};
	FState& S() { static FState V; return V; }
	void Refresh();

	const FXWWorld* W() { return XWC3Court::World(); }
	FCivilizationHandle Me() { return W() ? XWChronicle::FindPlayerCiv(*W()) : FCivilizationHandle(); }
	XWCourtDay::FCalendar Cal(int32 Turn) { return W() ? XWCourtDay::GetCalendarOfTurn(*W(), Turn) : XWCourtDay::FCalendar(); }
	int32 PerCourt() { return W() ? FMath::Max(1, W()->AgingParams.TurnsPerCourt) : 5; }

	/** 一行：一条编年史或一段剧情 */
	struct FRow
	{
		int32 Turn = 0;
		int32 Court = 1;
		int32 Year = 1;
		int32 Importance = 1;
		int32 Order = 0;
		const FChronicleEntry* Entry = nullptr;
		const FStoryRecord* Story = nullptr;
	};

	FString GroupOf(const FChronicleEntry& E) { return XWChronicle::GetKindInfo(E.Kind).Group; }

	bool FocusMatches(const FChronicleEntry& E)
	{
		const FFocus& F = S().Focus;
		if (F.CivA.IsSet() && F.CivB.IsSet())
		{
			const bool bA = E.Civ == F.CivA || E.OtherCiv == F.CivA;
			const bool bB = E.Civ == F.CivB || E.OtherCiv == F.CivB;
			return bA && bB;
		}
		if (F.CivA.IsSet()) { return E.Civ == F.CivA || E.OtherCiv == F.CivA; }
		if (F.Person.IsSet()) { return E.Person == F.Person; }
		if (F.City.IsSet()) { return E.City == F.City; }
		return true;
	}
	bool HasFocus() { const FFocus& F = S().Focus; return F.CivA.IsSet() || F.Person.IsSet() || F.City.IsSet(); }

	bool Matches(const FChronicleEntry& E, EFilter F)
	{
		switch (F)
		{
		case EFilter::Civ:    return GroupOf(E) == TEXT("Civ");
		case EFilter::Person: return GroupOf(E) == TEXT("Person");
		case EFilter::World:  return GroupOf(E) == TEXT("World");
		case EFilter::God:    return GroupOf(E) == TEXT("God");
		case EFilter::War:    return XWChronicle::IsWar(E.Kind);
		case EFilter::Top:    return XWChronicle::GetImportance(E) >= 3;
		case EFilter::Story:  return false;
		default:              return true;
		}
	}

	/** 本国看得到的全部行（剧情 16-1 甲：只列本国的或玩家选的） */
	void Collect(EFilter F, TArray<FRow>& Out)
	{
		Out.Reset();
		const FXWWorld* Wd = W();
		if (!Wd) { return; }
		const FCivilizationHandle Viewer = Me();
		const TArray<FChronicleEntry>& All = Wd->GetChronicle().GetEntries();
		if (F != EFilter::Story)
		{
			for (int32 i = 0; i < All.Num(); ++i)
			{
				const FChronicleEntry& E = All[i];
				if (!XWChronicle::IsVisibleTo(E, Viewer) || !Matches(E, F) || !FocusMatches(E)) { continue; }
				const XWCourtDay::FCalendar C = Cal(E.Turn);
				FRow R; R.Turn = E.Turn; R.Court = C.CourtNo; R.Year = C.Year; R.Importance = XWChronicle::GetImportance(E); R.Order = i; R.Entry = &E;
				Out.Add(R);
			}
		}
		if ((F == EFilter::All || F == EFilter::Story) && !HasFocus())
		{
			for (int32 i = 0; i < Wd->StoryState.Records.Num(); ++i)
			{
				const FStoryRecord& St = Wd->StoryState.Records[i];
				if (Viewer.IsSet() && St.Civ != Viewer && !St.bByPlayer) { continue; }
				const XWCourtDay::FCalendar C = Cal(St.Turn);
				FRow R; R.Turn = St.Turn; R.Court = C.CourtNo; R.Year = C.Year; R.Importance = 2; R.Order = 1000000 + i; R.Story = &St;
				Out.Add(R);
			}
		}
		// 新的在前：临世组、年都倒序；年内按重要度、再按时间（U7）
		Out.Sort([](const FRow& A, const FRow& B)
		{
			if (A.Court != B.Court) { return A.Court > B.Court; }
			if (A.Year != B.Year) { return A.Year > B.Year; }
			if (A.Importance != B.Importance) { return A.Importance > B.Importance; }
			return A.Order > B.Order;
		});
	}

	int32 CountOf(EFilter F) { TArray<FRow> R; Collect(F, R); return R.Num(); }

	FText Diamonds(int32 N) { FString S; for (int32 i = 0; i < 3; ++i) { S += i < N ? TEXT("◆") : TEXT("◇"); } return FText::FromString(S); }
	FText ImportanceName(int32 N) { return XWText::Get(N >= 3 ? TEXT("UI.Chronicle.Imp3") : N == 2 ? TEXT("UI.Chronicle.Imp2") : TEXT("UI.Chronicle.Imp1")); }
	TSharedRef<SWidget> DiamondW(int32 N)
	{
		const FText Name = ImportanceName(N);
		// 样张 27 .imp：亮的金色实心、没到的暗色实心（巡检 F4：原来白 / 灰空心）
		FString Lit, Unlit;
		for (int32 i = 0; i < 3; ++i) { (i < N ? Lit : Unlit) += TEXT("\u25C6"); }
		TSharedRef<SWidget> D = SNew(SBox).MinDesiredWidth(46.f).HAlign(HAlign_Right)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Label(FText::FromString(Lit), Sans(ESize::S), Gold)]
				+ SHorizontalBox::Slot().AutoWidth()[Label(FText::FromString(Unlit), Sans(ESize::S), XWTheme::Line)]
			];
		return WithTip(D, [Name](int32)
			{ FTipContent C; C.Title = XWText::Get(TEXT("UI.Chronicle.Importance")); C.Rows.Add(Label(Name, Sans(ESize::M), XWTheme::Text)); return C; });
	}

	FString IconOf(const FRow& R)
	{
		if (R.Story) { return TEXT("icon/g-docs"); }
		const FString G = GroupOf(*R.Entry);
		return G == TEXT("Civ") ? TEXT("icon/ic-crown") : G == TEXT("Person") ? TEXT("icon/ic-person") : G == TEXT("God") ? TEXT("oracle/g-eye") : TEXT("menu/locate");
	}
	bool IsGodRow(const FRow& R) { return R.Entry && GroupOf(*R.Entry) == TEXT("God"); }

	/** 一条的整句（组、年标题的「最重要的一条」用；16-6 甲：整句，长了截断） */
	FText Sentence(const FRow& R)
	{
		if (R.Story) { return FText::FromString(R.Story->Summary); }
		TArray<XWChronicle::FPart> Parts;
		XWChronicle::DescribeParts(*R.Entry, true, Parts);
		FString S;
		for (const XWChronicle::FPart& P : Parts) { S += P.Text; }
		return FText::FromString(S);
	}
	FText Short(const FText& T, int32 Max = 34) { const FString S = T.ToString(); return S.Len() > Max ? FText::FromString(S.Left(Max) + TEXT("…")) : T; }

	/** 句子拆成几段：国名做成链接（16 第五节 ①）；人、城的面板是第 12、13 步，先出平字 */
	TSharedRef<SWidget> SentenceW(const FChronicleEntry& E)
	{
		TArray<XWChronicle::FPart> Parts;
		XWChronicle::DescribeParts(E, true, Parts);
		const FXWWorld* Wd = W();
		TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true);
		for (const XWChronicle::FPart& P : Parts)
		{
			FCivilizationHandle Link;
			if (P.Slot == XWChronicle::EPartSlot::Civ) { Link = E.Civ; }
			else if (P.Slot == XWChronicle::EPartSlot::Other && E.OtherCiv.IsSet())
			{
				const FCivilization* C = Wd ? Wd->GetEntities().FindCivilization(E.OtherCiv) : nullptr;
				if (C && C->Name == P.Text) { Link = E.OtherCiv; }
			}
			const bool bAlive = Link.IsSet() && Wd && Wd->GetEntities().FindCivilization(Link);
			if (bAlive) { Box->AddSlot().VAlign(VAlign_Center)[XWC3Diplomacy::CivLink(Link)]; }
			else { Box->AddSlot().VAlign(VAlign_Center)[Label(FText::FromString(P.Text), Sans(ESize::B), P.Slot == XWChronicle::EPartSlot::None ? XWTheme::Text : Cream)]; }
		}
		return Box;
	}

	/** 一条的悬停（N7）：事的名字 · 第 N 年；按种类给数（UI.Chronicle.Tip.<种类>）；拍卖会最高成交整句一行 */
	FTipContent EntryTip(const FChronicleEntry& E)
	{
		FTipContent C;
		const XWCourtDay::FCalendar Ca = Cal(E.Turn);
		C.Title = Fmt(TEXT("UI.Chronicle.TipTitle"), TEXT("Kind"), FText::FromString(GetChronicleKindName(E.Kind)), TEXT("Year"), XWText::Int(Ca.Year));
		const FString Key = FString(TEXT("UI.Chronicle.Tip.")) + GetChronicleKindId(E.Kind);
		if (XWText::Has(*Key))
		{
			C.Rows.Add(Label(Fmt(*Key, TEXT("Count"), XWText::Int(E.Count), TEXT("Amount"), XWText::Int(FMath::RoundToInt(E.Amount))), Sans(ESize::M), XWTheme::Text, true, 270.f));
		}
		if (E.Kind == EChronicleKind::Auction && E.Count > 0 && !E.OtherName.IsEmpty()) { C.Rows.Add(Label(FText::FromString(E.OtherName), Sans(ESize::M), XWTheme::Text, true, 270.f)); }
		C.Rows.Add(Label(Fmt(TEXT("UI.Chronicle.TipImportance"), TEXT("Word"), ImportanceName(XWChronicle::GetImportance(E))), Sans(ESize::S), Dim));
		if (E.Kind == EChronicleKind::Auction) { C.Rows.Add(Label(XWText::Get(TEXT("UI.Chronicle.AuctionLater")), Sans(ESize::S), Dim)); }
		return C;
	}

	/** 战事一条：这一年两国交过手、观战记录还在，就挂「观战 ›」（第 19 步） */
	TSharedRef<SWidget> WatchW(const FChronicleEntry& E)
	{
		if (!XWChronicle::IsWar(E.Kind) || !E.Civ.IsSet() || !E.OtherCiv.IsSet() || !XWC3Battle::HasPair(E.Civ, E.OtherCiv, E.Turn)) { return SNullWidget::NullWidget; }
		const FCivilizationHandle A = E.Civ, B = E.OtherCiv;
		const int32 Turn = E.Turn;
		return SNew(SLink).Text(XWText::Get(TEXT("UI.Chronicle.Watch"))).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateLambda([A, B, Turn]() { XWC3Battle::OpenPair(A, B, Turn); }));
	}

	TSharedRef<SWidget> RowW(const FRow& R)
	{
		// 样张 27 .ce .ic：32 圆章（神的用紫托），图标占一半（巡检 F4：原来 22 的暗色细线）
		TSharedRef<SWidget> Icon = IconDisc(IconOf(R), 32.f, Cream, IsGodRow(R) ? TEXT("seal/medgod") : TEXT("seal/medring"));
		if (R.Story)
		{
			const FStoryRecord* St = R.Story;
			TSharedRef<SWidget> Body = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Icon]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(FText::FromString(St->Summary), Kai(ESize::B), XWTheme::Text, true, 760.f)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).Visibility(St->bAwaitingPlayer ? EVisibility::Visible : EVisibility::Collapsed)[Label(XWText::Get(TEXT("UI.Chronicle.Awaiting")), Sans(ESize::S, true), Gold)]];
			// 16-1 甲：展开写角色与所选（这里放进悬停，免得列表里再套一层折叠）
			return WithTip(SNew(SBox).Padding(FMargin(10.f, 6.f))[Body], [St](int32)
			{
				FTipContent C;
				C.Title = XWText::Get(TEXT("UI.Chronicle.FilterStory"));
				for (const FStoryRoleRecord& Ro : St->Roles) { C.Rows.Add(Label(Fmt(TEXT("UI.Chronicle.Role"), TEXT("Who"), FText::FromString(Ro.Name)), Sans(ESize::M), XWTheme::Text)); }
				if (const FXWWorld* Wd = W()) { C.Rows.Add(Label(Fmt(TEXT("UI.Chronicle.Chosen"), TEXT("What"), FText::FromString(XWStoryEngine::DescribeChoices(*Wd, *St))), Sans(ESize::M), XWTheme::Text, true, 270.f)); }
				return C;
			});
		}
		const FChronicleEntry* E = R.Entry;
		TSharedRef<SWidget> Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Icon]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SentenceW(*E)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[WatchW(*E)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[DiamondW(R.Importance)];
		return WithTip(SNew(SBox).Padding(FMargin(10.f, 6.f))[Body], [E](int32) { return EntryTip(*E); });
	}

	/** 组、年的标题行（左键展开 / 收起） */
	TSharedRef<SWidget> HeadW(const TSharedRef<SWidget>& Left, const TSharedRef<SWidget>& Right, bool bOpen, bool bYear, FSimpleDelegate Toggle)
	{
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked_Lambda([Toggle]() { Toggle.ExecuteIfBound(); return FReply::Handled(); })
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(bOpen ? RedTab : (bYear ? Ink2 : Panel2))).Padding(FMargin(bYear ? 24.f : 12.f, 8.f, 12.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(FText::FromString(bOpen ? TEXT("▼") : TEXT("▶")), Sans(ESize::ExtraSmall), Gold)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Left]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Right]
				]
			];
	}

	TSharedRef<SWidget> CourtTerm()
	{
		const FText T = XWText::Get(TEXT("UI.Chronicle.Court"));
		const FText Tip = XWText::Get(TEXT("UI.Chronicle.CourtTip"));
		return SNew(STerm).Text(T).Tip([T, Tip](int32) { FTipContent C; C.Title = T; C.Rows.Add(Label(Tip, Sans(ESize::M), XWTheme::Text, true, 270.f)); return C; });
	}

	TSharedRef<SWidget> ListW()
	{
		TArray<FRow> Rows;
		Collect(S().Filter, Rows);
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		const FXWWorld* Wd = W();
		const XWCourtDay::FCalendar NowCal = Cal(Wd ? Wd->GetCurrentTurn() : 0);
		// 有哪些临世组：从第 1 次到现在这一次都画（空组写 N9）
		TArray<int32> Courts;
		for (int32 C = NowCal.CourtNo; C >= 1; --C) { Courts.Add(C); }
		if (!S().bInit) { S().OpenCourts.Add(NowCal.CourtNo); S().OpenYears.Add(NowCal.Year); S().bInit = true; }
		for (int32 Court : Courts)
		{
			TArray<const FRow*> InCourt;
			for (const FRow& R : Rows) { if (R.Court == Court) { InCourt.Add(&R); } }
			const int32 A = Cal((Court - 1) * PerCourt() + 1).Year;
			const int32 B = Cal(Court * PerCourt()).Year;
			const bool bNow = Court == NowCal.CourtNo;
			const FRow* Top = nullptr;
			for (const FRow* R : InCourt) { if (!Top || R->Importance > Top->Importance || (R->Importance == Top->Importance && R->Turn > Top->Turn)) { Top = R; } }
			const bool bOpen = S().OpenCourts.Contains(Court);
			TSharedRef<SHorizontalBox> Left = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Fmt(TEXT("UI.Chronicle.CourtNo"), TEXT("N"), XWText::Int(Court)), Kai(ESize::L, true), Cream)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)[CourtTerm()]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Label(bNow ? Fmt(TEXT("UI.Chronicle.YearsNow"), TEXT("A"), XWText::Int(A), TEXT("B"), XWText::Int(B), TEXT("N"), XWText::Int(NowCal.Year)) : Fmt(TEXT("UI.Chronicle.Years"), TEXT("A"), XWText::Int(A), TEXT("B"), XWText::Int(B)), Sans(ESize::S), Dim)];
			TSharedRef<SHorizontalBox> Right = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[Label(Top ? Short(Sentence(*Top)) : FText::GetEmpty(), Sans(ESize::S), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Fmt(TEXT("UI.Chronicle.Count"), TEXT("N"), XWText::Int(InCourt.Num())), Sans(ESize::S, true), XWTheme::Text)];
			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[HeadW(Left, Right, bOpen, false, FSimpleDelegate::CreateLambda([Court]() { if (!S().OpenCourts.Remove(Court)) { S().OpenCourts.Add(Court); } Refresh(); }))];
			if (!bOpen) { continue; }
			if (InCourt.Num() == 0) { List->AddSlot().AutoHeight().Padding(24.f, 6.f)[Label(XWText::Get(TEXT("UI.Chronicle.Empty")), Sans(ESize::M), Dim)]; continue; }
			// 组里按年
			TArray<int32> Years;
			for (const FRow* R : InCourt) { Years.AddUnique(R->Year); }
			for (int32 Y : Years)
			{
				TArray<const FRow*> InYear;
				for (const FRow* R : InCourt) { if (R->Year == Y) { InYear.Add(R); } }
				const bool bYOpen = S().OpenYears.Contains(Y);
				const int32 TurnOfYear = InYear[0]->Turn;
				TSharedRef<SHorizontalBox> YL = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Fmt(TEXT("UI.Chronicle.Year"), TEXT("N"), XWText::Int(Y)), Kai(ESize::B, true), Cream)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Label(Fmt(TEXT("UI.Chronicle.Count"), TEXT("N"), XWText::Int(InYear.Num())), Sans(ESize::S), Dim)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Label(Short(Sentence(*InYear[0]), 30), Sans(ESize::S), Dim)];
				TSharedRef<SWidget> YR = SNew(SLink).Text(XWText::Get(TEXT("UI.Chronicle.YearReport"))).Font(Sans(ESize::S)).OnClicked(FSimpleDelegate::CreateLambda([TurnOfYear]() { XWC3YearReport::Open(TurnOfYear); }));
				List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[HeadW(YL, YR, bYOpen, true, FSimpleDelegate::CreateLambda([Y]() { if (!S().OpenYears.Remove(Y)) { S().OpenYears.Add(Y); } Refresh(); }))];
				if (!bYOpen) { continue; }   // 16-8 甲：只拼展开了的年
				for (const FRow* R : InYear) { List->AddSlot().AutoHeight().Padding(24.f, 0.f, 0.f, 0.f)[RowW(*R)]; }
			}
		}
		return SNew(SScrollBox) + SScrollBox::Slot()[List];
	}

	FText FocusName()
	{
		const FXWWorld* Wd = W();
		const FFocus& F = S().Focus;
		auto Civ = [Wd](FCivilizationHandle H) { const FCivilization* C = Wd ? Wd->GetEntities().FindCivilization(H) : nullptr; return C ? C->Name : FString(); };
		if (F.CivA.IsSet() && F.CivB.IsSet()) { return Fmt(TEXT("UI.Chronicle.FocusPair"), TEXT("A"), FText::FromString(Civ(F.CivA)), TEXT("B"), FText::FromString(Civ(F.CivB))); }
		if (F.CivA.IsSet()) { return FText::FromString(Civ(F.CivA)); }
		if (F.Person.IsSet() && Wd) { const FPerson* P = Wd->GetEntities().FindPerson(F.Person); return P ? FText::FromString(P->Name) : FText::GetEmpty(); }
		if (F.City.IsSet() && Wd) { const FCity* C = Wd->GetCities().Find(F.City); return C ? FText::FromString(C->Name) : FText::GetEmpty(); }
		return FText::GetEmpty();
	}

	/** 筛选一类的圆章图标（样张 27 .fl .ic） */
	FString FilterIcon(EFilter F)
	{
		switch (F)
		{
		case EFilter::Civ:    return TEXT("icon/ic-crown");
		case EFilter::Person: return TEXT("icon/ic-person");
		case EFilter::World:  return TEXT("menu/locate");
		case EFilter::God:    return TEXT("oracle/g-eye");
		case EFilter::War:    return TEXT("alert/war");
		case EFilter::Story:  return TEXT("icon/g-docs");
		case EFilter::Top:    return TEXT("nav/report");
		default:              return TEXT("nav/chronicle");
		}
	}

	TSharedRef<SWidget> FilterW()
	{
		struct FItem { EFilter F; const TCHAR* Key; };
		static const FItem Items[] = { { EFilter::All, TEXT("UI.Chronicle.FilterAll") }, { EFilter::Civ, TEXT("Chronicle.Group.Civ") }, { EFilter::Person, TEXT("Chronicle.Group.Person") },
			{ EFilter::World, TEXT("Chronicle.Group.World") }, { EFilter::God, TEXT("Chronicle.Group.God") }, { EFilter::War, TEXT("UI.Chronicle.FilterWar") },
			{ EFilter::Story, TEXT("UI.Chronicle.FilterStory") }, { EFilter::Top, TEXT("UI.Chronicle.FilterTop") } };
		const FSlateBrush* WhiteB = FCoreStyle::Get().GetBrush("WhiteBrush");
		TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
		FText Current;
		for (const FItem& I : Items) { if (I.F == S().Filter) { Current = XWText::Get(I.Key); } }
		// 样张 27 左栏：一块折叠块（块头红左条 + 金三角 + 「筛选」+ 现在的筛选），块里一行一类、前面圆章图标；整块带框（巡检 F4）
		FSlateFontInfo HF = Kai(ESize::B, true);
		HF.LetterSpacing = 125;
		TSharedRef<SWidget> Head = SNew(SBox).HeightOverride(40.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(WhiteB).ColorAndOpacity(FSlateColor(RedTab))]
				+ SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(3.f)[SNew(SImage).Image(WhiteB).ColorAndOpacity(FSlateColor(XWTheme::Red))]]
				+ SOverlay::Slot().Padding(FMargin(14.f, 0.f, 12.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Label(FText::FromString(TEXT("\u25BC")), Sans(ESize::ExtraSmall), Gold)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Get(TEXT("UI.Chronicle.Filter")), HF, Cream)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Label(Current, Sans(ESize::S), Dim)]
				]
			];
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		if (HasFocus())
		{
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([]() { S().Focus = FFocus(); Refresh(); return FReply::Handled(); })
				[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(RedDark)).Padding(FMargin(8.f, 3.f))[Label(Fmt(TEXT("UI.Chronicle.FocusTag"), TEXT("Name"), FocusName()), Sans(ESize::S, true), Cream)]]
			];
		}
		for (const FItem& I : Items)
		{
			const EFilter F = I.F;
			const bool bOn = F == S().Filter;
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([F]() { S().Filter = F; Refresh(); return FReply::Handled(); })
				[
					SNew(SBorder).BorderImage(WhiteB).BorderBackgroundColor(FSlateColor(bOn ? RedTab : Ink2)).Padding(FMargin(8.f, 4.f, 12.f, 4.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[IconDisc(FilterIcon(F), 28.f, bOn ? Cream : XWTheme::Text, F == EFilter::God ? TEXT("seal/medgod") : TEXT("seal/medring"))]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(XWText::Get(I.Key), Sans(ESize::M, bOn), bOn ? Cream : XWTheme::Text)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Int(CountOf(F)), Sans(ESize::M), Dim)]
					]
				]
			];
		}
		Col->AddSlot().AutoHeight()
		[
			SNew(SBorder).BorderImage(WhiteB).BorderBackgroundColor(FSlateColor(Line2)).Padding(1.5f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Head]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderImage(WhiteB).BorderBackgroundColor(FSlateColor(Ink2)).Padding(FMargin(6.f, 8.f))[Rows]]
			]
		];
		// 「仅显示本国可知的记录」放左栏最底（样张 .foot2）
		Col->AddSlot().FillHeight(1.f)[SNullWidget::NullWidget];
		Col->AddSlot().AutoHeight().Padding(30.f, 10.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Chronicle.VisibleNote")), Sans(ESize::S), Dim, true, 220.f)];   // 让开左下角花（R2-G6）
		return Col;
	}

	class SChroniclePanel : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SChroniclePanel) {}
		SLATE_END_ARGS()
		static TWeakPtr<SChroniclePanel>& Live() { static TWeakPtr<SChroniclePanel> V; return V; }
		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Dark))]
				+ SOverlay::Slot()[SAssignNew(Body, SBox)]   // ReadPane 自己摆进 1600 x 900 设计框（left 112、top 134）
			];
			Rebuild();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Escape) { Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Panel); }
			Live().Reset();
		}
		void Rebuild()
		{
			if (!W()) { Body->SetContent(SNullWidget::NullWidget); return; }
			// 只读面板框统一（巡检 F4）：缎带在框内左上、氛围句同一行、关闭收在页头行；键位行在框外左下
			FReadPaneArgs A;
			A.Title = XWText::Get(TEXT("UI.Chronicle.Title"));
			A.Sub = XWText::Get(TEXT("UI.Chronicle.Flavor"));
			A.OnClose = FSimpleDelegate::CreateStatic(&SChroniclePanel::Close);
			A.KeyRow = { { XWText::Get(TEXT("UI.Chronicle.KeyHover")), XWText::Get(TEXT("UI.Chronicle.KeyHoverDo")) }, { XWText::Get(TEXT("UI.Chronicle.KeyLeft")), XWText::Get(TEXT("UI.Chronicle.KeyLeftDo")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Chronicle.Close")) } };
			A.Body = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(270.f)[FilterW()]]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(18.f, 0.f, 0.f, 0.f)[ListW()];
			Body->SetContent(ReadPane(A));
		}
	private:
		TSharedPtr<SBox> Body;
	};

	void Refresh()
	{
		if (TSharedPtr<SChroniclePanel> P = SChroniclePanel::Live().Pin()) { P->Rebuild(); }
	}
}

namespace XWC3Chronicle
{
	using namespace XWC3ChronImpl;

	void Open(EFilter Filter, const FFocus& Focus, int32 Turn)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!W() || !Host.IsValid()) { return; }
		if (Filter != EFilter::Keep) { S().Filter = Filter; }
		S().Focus = Focus;
		if (Turn != INDEX_NONE)
		{
			const XWCourtDay::FCalendar C = Cal(Turn);
			S().OpenCourts.Add(C.CourtNo);
			S().OpenYears.Add(C.Year);
			S().bInit = true;
		}
		else if (Focus.CivA.IsSet() || Focus.Person.IsSet() || Focus.City.IsSet())
		{
			// 带对象打开：展开最近一条所在的年（「这场仗的编年史」停在最近一条）
			TArray<FRow> Rows;
			Collect(S().Filter, Rows);
			if (Rows.Num() > 0) { S().OpenCourts.Add(Rows[0].Court); S().OpenYears.Add(Rows[0].Year); S().bInit = true; }
		}
		if (SChroniclePanel::Live().IsValid()) { Refresh(); return; }
		TSharedRef<SChroniclePanel> P = SNew(SChroniclePanel);
		SChroniclePanel::Live() = P;
		Host->Push(SXWLayerHost::ELayer::Panel, P);
	}

	void OpenDev(const FString& Filter, int32 Turn)
	{
		EFilter F = EFilter::All;
		if (Filter.Equals(TEXT("Civ"), ESearchCase::IgnoreCase)) { F = EFilter::Civ; }
		else if (Filter.Equals(TEXT("Person"), ESearchCase::IgnoreCase)) { F = EFilter::Person; }
		else if (Filter.Equals(TEXT("World"), ESearchCase::IgnoreCase)) { F = EFilter::World; }
		else if (Filter.Equals(TEXT("God"), ESearchCase::IgnoreCase)) { F = EFilter::God; }
		else if (Filter.Equals(TEXT("War"), ESearchCase::IgnoreCase)) { F = EFilter::War; }
		else if (Filter.Equals(TEXT("Story"), ESearchCase::IgnoreCase)) { F = EFilter::Story; }
		else if (Filter.Equals(TEXT("Top"), ESearchCase::IgnoreCase)) { F = EFilter::Top; }
		Open(F, FFocus(), Turn);
	}
}
