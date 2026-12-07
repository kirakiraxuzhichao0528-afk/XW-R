// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWHud.h"

#include "UI/C3/SXWBattleView.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/SXWErrandsPanel.h"
#include "UI/C3/SXWMarketPanel.h"
#include "UI/C3/SXWRegimePanel.h"
#include "Widgets/Layout/SScaleBox.h"
#include "UI/C3/SXWCityPage.h"
#include "UI/C3/XWC3Person.h"
#include "UI/C3/SXWAllGates.h"
#include "UI/C3/SXWCourtDialogs.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWDocsPage.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWLensBox.h"
#include "UI/C3/SXWOraclePage.h"
#include "UI/C3/SXWYearReport.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Menus.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Engine/World.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "Game/XWDemoPlayerController.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Adam.h"
#include "World/Alerts.h"
#include "World/Ultimates.h"
#include "World/YogAbilities.h"
#include "UI/XWMapHighlights.h"
#include "Framework/Application/SlateApplication.h"
#include "World/Cases.h"
#include "World/Chronicle.h"
#include "World/Documents.h"
#include "World/CourtDay.h"
#include "World/Era.h"
#include "World/Errands.h"
#include "World/Holdings.h"
#include "World/Institutions.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/OuterGods.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"
#include "World/CityYields.h"
#include "World/Sequence.h"
#include "Game/XWGameLog.h"

namespace XWC3HudImpl
{
	using XWC3Hud::EMode;

	EMode& Forced() { static EMode V = EMode::Auto; return V; }
	TMap<FName, int32>& Ignored() { static TMap<FName, int32> V; return V; }   // 忽略时那一类的件数（变多再出）
	TSharedPtr<SWidget>& Root() { static TSharedPtr<SWidget> V; return V; }
	AXWDemoPlayerController* Controller();
	EYogAbility& Aim() { static EYogAbility V = EYogAbility::Num; return V; }   // 权能栏左键进的选目标
	const FName AimRange(TEXT("C3.PowerAim"));

	/** 选目标时亮紫的格：本国的人站着的格与本国的城心（无所不知、无处不在要那一格有本国神仆；准不准以指令层检查为准） */
	/** 选格的权能在这一格下哪条令（万子同感要那一格站着人；没有返回 Verb = Num） */
	FXWCommand AimCommand(const FXWWorld& W, EYogAbility A, int32 Tile)
	{
		FXWCommand C;
		C.Issuer = W.GetProtagonist();
		C.Source = ECommandSource::Player;
		if (A == EYogAbility::Omniscience) { C.Verb = ECommandVerb::YogPresence; C.Tile = Tile; }
		else if (A == EYogAbility::Omnipresence) { C.Verb = ECommandVerb::YogOmnipresence; C.Tile = Tile; }
		else if (A == EYogAbility::KinSense)   // 万子同感：那一格站着的人
		{
			W.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P) { if (!C.Target.IsSet() && P.IsOnMap() && P.TileIndex == Tile && !P.IsMonster()) { C.Target = H; } });
			if (C.Target.IsSet()) { C.Verb = ECommandVerb::YogPanel; }
		}
		return C;
	}

	void ShowAimTiles()
	{
		const FXWWorld* W = XWC3Court::World();
		AXWDemoPlayerController* PC = Controller();
		TSharedPtr<FXWMapHighlights> H = PC ? PC->GetMapHighlightsPtr() : TSharedPtr<FXWMapHighlights>();
		if (!W || !H.IsValid()) { return; }
		TSet<int32> Tiles;
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		W->GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P) { if (P.Civilization == Civ && P.IsOnMap()) { Tiles.Add(P.TileIndex); } });
		TArray<FCityHandle> Cities;
		W->GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle C : Cities) { if (const FCity* P = W->GetCities().Find(C)) { Tiles.Add(P->CenterTile); } }
		TArray<int32> Legal;   // 只亮规则认的格（主角自己的格、已经在那里的城心不亮）
		for (int32 T : Tiles)
		{
			const FXWCommand C = AimCommand(*W, Aim(), T);
			if (C.Verb != ECommandVerb::Num && XWCommand::Check(*W, C).bOk) { Legal.Add(T); }
		}
		Legal.Sort();
		H->SetRange(AimRange, Legal, FLinearColor(0.61f, 0.48f, 0.94f, 0.40f));
	}
	void EndAim()
	{
		Aim() = EYogAbility::Num;
		AXWDemoPlayerController* PC = Controller();
		if (TSharedPtr<FXWMapHighlights> H = PC ? PC->GetMapHighlightsPtr() : TSharedPtr<FXWMapHighlights>()) { H->ClearRange(AimRange); }
	}
	TMap<FName, FSimpleDelegate>& NavHandlers() { static TMap<FName, FSimpleDelegate> V; return V; }
	struct FFeedLine { FText Line; int32 Tile = INDEX_NONE; int32 Turn = 0; };
	TArray<FFeedLine>& Pushed() { static TArray<FFeedLine> V; return V; }   // 年里新发生的（PushFeed）

	/** 左侧导航八项（样张 10 的次序）：Id、图标、名字键、没登记时写第几步 */
	struct FNavDef { const TCHAR* Id; const TCHAR* Icon; int32 Step; };
	const FNavDef Navs[] = {
		{ TEXT("Report"), TEXT("nav/report"), 8 }, { TEXT("Person"), TEXT("nav/person"), 12 }, { TEXT("Church"), TEXT("nav/church"), 14 }, { TEXT("Diplomacy"), TEXT("nav/diplomacy"), 17 },
		{ TEXT("Stars"), TEXT("nav/stars"), 18 }, { TEXT("Errands"), TEXT("nav/errands"), 15 }, { TEXT("Market"), TEXT("nav/market"), 20 }, { TEXT("Chronicle"), TEXT("nav/chronicle"), 16 } };   // 样张 10 导航的八个符号

	/** 常驻层底行（键位、透镜盒、权能栏、「结束这一年」）：面板、整页、弹卡开着时收起（不和它们的键位、框叠在一起） */
	EVisibility BottomRowVisibility()
	{
		const TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		const bool bOwnKeys = XWC3Battle::IsOpen() || (H.IsValid() && H->HasAny(SXWLayerHost::ELayer::Modal));   // 观战页（不压暗）、时代横幅这类模态有自己的键位行：底行收起，不叠两行
		return H.IsValid() && (H->IsCovered() || bOwnKeys) ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;
	}
	/** 从导航打开的那一项：面板开着时高亮（样张 10 当前项红圈） */
	FName& ActiveNav() { static FName V; return V; }

	/** 警报归到导航哪一项（红点，规格 H1） */
	FName NavOfAlert(FName Kind)
	{
		const FString K = Kind.ToString();
		if (K == TEXT("War")) { return TEXT("Diplomacy"); }
		if (K == TEXT("Arrears") || K == TEXT("FactionDiscontent") || K == TEXT("GraftExposed") || K == TEXT("HeadVacant")) { return TEXT("Church"); }
		if (K == TEXT("ErrandExposed")) { return TEXT("Errands"); }
		if (K == TEXT("Outbid")) { return TEXT("Market"); }
		return NAME_None;
	}

	AXWDemoPlayerController* Controller()
	{
		UWorld* W = GWorld;
		return W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr;
	}

	FText Signed(float V)
	{
		const int32 N = FMath::RoundToInt(V);
		return FText::FromString(N > 0 ? FString::Printf(TEXT("+%d"), N) : N < 0 ? FString::Printf(TEXT("−%d"), -N) : FString(TEXT("±0")));
	}

	int32 YearOfTurn(int32 T) { return T / FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear); }

	/** 下一次临世：往后找第一个临世年，写「第 N 年结束后」；就在这一年结束后写「本年结束后」 */
	FText NextCourt(const FXWWorld& W)
	{
		const int32 Now = W.GetCurrentTurn();
		for (int32 T = Now + 1; T < Now + 200; ++T)
		{
			if (!XWCourtDay::GetCalendarOfTurn(W, T).bCourtBefore) { continue; }
			const int32 N = T - Now - 1;
			return N <= 0 ? XWText::Get(TEXT("UI.Hud.CourtAfterYear")) : XWTheme::Fmt(TEXT("UI.Hud.CourtIn"), TEXT("Year"), XWText::Int(XWCourtDay::GetCalendarOfTurn(W, T - 1).Year));   // 写哪一年结束后：「4 年后」容易读成少一年
		}
		return FText::GetEmpty();
	}

	FText ReasonName(FName Reason)
	{
		const FString Key = TEXT("LedgerReasons.") + Reason.ToString();
		return XWText::Has(*Key) ? XWText::Get(*Key) : XWText::Get(TEXT("LedgerReasons.Other"));
	}

	/** 研究：在研哪颗、还要几年（剩余造价 ÷ 每年燃料，向上取整；同旧顶栏） */
	FText Research(const FXWWorld& W, EProgressTree Tree, bool& bEmpty)
	{
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		const FCivilization* C = W.GetEntities().FindCivilization(Civ);
		bEmpty = true;
		if (!C) { return FText::GetEmpty(); }
		const FName Cur = C->Progress.GetCurrentResearch(Tree);
		const FProgressNode* Node = Cur.IsNone() ? nullptr : W.GetTrees().FindNode(Cur);
		if (!Node) { return XWText::Get(TEXT("UI.Hud.TechNone")); }
		bEmpty = false;
		const float Left = FMath::Max(0.0f, Node->Cost - C->Progress.GetInvested(Cur));
		const float Fuel = XWCityYields::ComputeCivilizationYields(W, Civ).Get(Tree == EProgressTree::Technology ? EYieldType::Science : EYieldType::Culture);
		const int32 Years = Fuel > 0.0f ? FMath::Max(1, FMath::CeilToInt(Left / Fuel)) : 0;
		return Years > 0 ? XWTheme::Fmt(TEXT("UI.Hud.TechYears"), TEXT("Node"), FText::FromString(Node->DisplayName), TEXT("N"), XWText::Int(Years)) : XWTheme::Fmt(TEXT("UI.Hud.TechStalled"), TEXT("Node"), FText::FromString(Node->DisplayName));
	}

	/** 一格：页头格 + 悬停；可点的包一层钮 */
	TSharedRef<SWidget> Cell(const FText& Name, const FText& Value, const FText& Sub, bool bYear, bool bGod, XWC3::FTipFactory Tip, FSimpleDelegate OnClick = FSimpleDelegate())
	{
		TSharedRef<SWidget> C = XWC3::Cell(Name, Value, Sub, bYear, bGod);
		if (OnClick.IsBound())
		{
			C = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([OnClick]() { OnClick.ExecuteIfBound(); return FReply::Handled(); })[C];
		}
		return Tip ? XWC3::WithTip(C, Tip) : C;
	}

	/** 流水悬停：上一年按事由列正负 */
	XWC3::FTipFactory FlowTip(EYieldType Yield, const FText& Head, const FText& First, bool bDebt)
	{
		return [Yield, Head, First, bDebt](int32)
		{
			using namespace XWTheme;
			XWC3::FTipContent T;
			T.Title = Head;
			const FXWWorld* W = XWC3Court::World();
			if (!First.IsEmpty()) { T.Rows.Add(XWC3::Label(First, Sans(ESize::S), XWTheme::Text, true, 300.f)); }
			if (bDebt) { T.Rows.Add(XWC3::Label(XWText::Get(TEXT("UI.Hud.Debt")), Sans(ESize::S, true), Bad)); }
			if (!W) { return T; }
			TArray<TPair<FName, float>> By;
			XWHoldings::GetYearFlow(*W, FHolder::Treasury(XWC3Court::YogCiv()), Yield, YearOfTurn(W->GetCurrentTurn() - 1), By);
			T.Rows.Add(XWC3::Label(XWText::Get(By.Num() > 0 ? TEXT("UI.Hud.LastYear") : TEXT("UI.YearReport.FlowNone")), Sans(ESize::ExtraSmall), Dim));
			for (int32 I = 0; I < By.Num() && I < 8; ++I)
			{
				T.Rows.Add(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[XWC3::Label(ReasonName(By[I].Key), Sans(ESize::M), XWTheme::Text)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(16.f, 0.f, 0.f, 0.f)[XWC3::Label(Signed(By[I].Value), Sans(ESize::M, true), By[I].Value >= 0.f ? Good : Bad)]);
			}
			return T;
		};
	}

	/** 警报一类的样子：图标、一件一句、左键去哪 */
	FString AlertIcon(FName Kind)
	{
		static const TMap<FName, FString> Icons = {
			{ TEXT("War"), TEXT("war") }, { TEXT("ErrandExposed"), TEXT("exposed") }, { TEXT("Volcano"), TEXT("volcano") }, { TEXT("OracleBacklash"), TEXT("oracle/g-eye") },
			{ TEXT("Arrears"), TEXT("unpaid") }, { TEXT("FactionDiscontent"), TEXT("faction") }, { TEXT("GraftExposed"), TEXT("graft") }, { TEXT("Captives"), TEXT("captive") },
			{ TEXT("HeadVacant"), TEXT("vacancy") }, { TEXT("Outbid"), TEXT("outbid") },
			{ TEXT("Siege"), TEXT("siege") }, { TEXT("Starving"), TEXT("starve") }, { TEXT("OuterOmen"), TEXT("omen") }, { TEXT("Promotable"), TEXT("promote") } };
		const FString* S = Icons.Find(Kind);
		return S ? *S : FString(TEXT("war"));
	}

	FText ItemLine(const FXWWorld& W, FName Kind, const FAlertItem& I)
	{
		auto Who = [&W](FPersonHandle P) { return P.IsSet() ? FText::FromString(XWNetwork::GetNodeName(W, FNetNode::Of(P))) : FText::GetEmpty(); };
		auto CityName = [&W](FCityHandle C) { const FCity* P = C.IsSet() ? W.GetCities().Find(C) : nullptr; return P ? FText::FromString(P->Name) : FText::GetEmpty(); };
		const FString K = TEXT("UI.Hud.Alert.") + Kind.ToString() + TEXT(".Item");
		if (Kind == TEXT("War")) { return XWTheme::Fmt(*K, TEXT("Civ"), FText::FromString(XWNetwork::GetNodeName(W, FNetNode::Of(I.Civ)))); }
		if (Kind == TEXT("ErrandExposed"))
		{
			const FErrandKindDef* D = XWErrands::FindKind(I.Id);
			return XWTheme::Fmt(*K, TEXT("Errand"), FText::FromString(D ? D->DisplayName : I.Id.ToString()), TEXT("N"), XWText::Int(I.Count));
		}
		if (Kind == TEXT("Volcano")) { return XWTheme::Fmt(*K, TEXT("City"), CityName(I.City)); }
		if (Kind == TEXT("Arrears")) { return XWTheme::Fmt(*K, TEXT("City"), CityName(I.City), TEXT("Who"), Who(I.Person), TEXT("N"), XWText::Int(I.Count)); }
		if (Kind == TEXT("FactionDiscontent")) { return XWTheme::Fmt(*K, TEXT("Who"), Who(I.Person)); }
		if (Kind == TEXT("GraftExposed")) { return XWTheme::Fmt(*K, TEXT("Who"), Who(I.Person), TEXT("N"), XWText::Int(FMath::RoundToInt(I.Amount))); }
		if (Kind == TEXT("Captives")) { return XWTheme::Fmt(*K, TEXT("City"), CityName(I.City), TEXT("N"), XWText::Int(I.Count)); }
		if (Kind == TEXT("HeadVacant")) { return XWTheme::Fmt(*K, TEXT("Inst"), XWText::Get(*(TEXT("Institutions.") + I.Id.ToString() + TEXT(".Name")))); }
		if (Kind == TEXT("Outbid")) { return XWTheme::Fmt(*K, TEXT("Who"), Who(I.Person), TEXT("N"), XWText::Int(FMath::RoundToInt(I.Amount))); }
		if (Kind == TEXT("Siege") || Kind == TEXT("Starving")) { return XWTheme::Fmt(*K, TEXT("City"), CityName(I.City)); }
		if (Kind == TEXT("Promotable")) { return XWTheme::Fmt(*K, TEXT("Who"), Who(I.Person)); }
		return XWText::Get(*K);
	}

	/** 左键去哪：城被围、饿死人开那座城的城市面板，可晋升开那人的人物面板；其余地图上有落点的移镜头 */
	void GoTo(const FXWWorld& W, FName Kind, const FAlertItem& I)
	{
		if ((Kind == TEXT("Siege") || Kind == TEXT("Starving")) && I.City.IsSet()) { XWC3City::Open(I.City); return; }
		if (Kind == TEXT("Promotable") && I.Person.IsSet()) { XWC3Person::Open(I.Person); return; }
		if (I.Tile != INDEX_NONE) { XWC3Court::FocusTile(I.Tile); return; }
		const FCity* C = I.City.IsSet() ? W.GetCities().Find(I.City) : nullptr;
		if (C) { XWC3Court::FocusTile(C->CenterTile); }
	}

	/** 权能栏一格：图标、名字、紫色小字（做不了的整格淡、小字红写原因）；悬停一句 */
	TSharedRef<SWidget> PowerCell(EYogAbility A, const FString& Icon, const FText& Note, bool bOn, bool bAiming, FSimpleDelegate OnClick)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FText Name = XWText::Get(*(TEXT("UI.Powers.") + FString(GetYogAbilityId(A))));
		const FText Tip = XWText::Get(*(TEXT("UI.Powers.") + FString(GetYogAbilityId(A)) + TEXT(".Tip")));
		TSharedRef<SWidget> Cell = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).IsEnabled(bOn)
			.OnClicked_Lambda([OnClick]() { OnClick.ExecuteIfBound(); return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(120.f).Padding(FMargin(4.f, 6.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBox).WidthOverride(58.f).HeightOverride(58.f)   // 圆托与图标定死尺寸，五格一样大、名字同一基线
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[SNew(SImage).Image(Image(bAiming ? TEXT("seal/medgod") : TEXT("seal/medring")))]
							+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)[SNew(SImage).Image(Image(Icon)).ColorAndOpacity(FSlateColor(bOn ? GodText : OffText))]]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f, 0.f, 0.f)[Label(Name, Sans(ESize::S, true), bOn ? Cream : OffText)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Note, Sans(ESize::ExtraSmall), bOn ? GodLight : Bad, true, 114.f)]
				]
			];
		return WithTip(Cell, [Name, Tip](int32) { FTipContent T; T.Title = Name; T.bTitleGod = true; T.Rows.Add(Label(Tip, Sans(ESize::M), XWTheme::Text, true, 300.f)); return T; });
	}

	/** T1 年份格的悬停：时代、离下一时代还差几人、信徒数 */
	XWC3::FTipContent HudYearTip(int32)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FTipContent T;
		const FXWWorld* Wd = XWC3Court::World();
		if (!Wd) { return T; }
		T.Title = FText::FromString(GetEraName(XWEra::GetEra(*Wd)));
		EEra Next = EEra::Num;
		int32 Have = 0, Need = 0;
		if (XWEra::GetNextProgress(*Wd, Next, Have, Need))
		{
			T.Rows.Add(Label(XWTheme::Fmt(TEXT("UI.Hud.EraNext"), TEXT("Era"), FText::FromString(GetEraName(Next)), TEXT("N"), XWText::Int(FMath::Max(0, Need - Have)), TEXT("Rank"), FText::FromString(GetSequenceRankName(XWEra::GetEntryRank(Next)))), Sans(ESize::M), XWTheme::Text, true, 300.f));
		}
		int32 MineUp = 0, MineAll = 0, WorldUp = 0, WorldAll = 0;
		const FCivilizationHandle Mine = XWC3Court::YogCiv();
		Wd->GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
		{
			if (P.IsMonster() || !P.Civilization.IsSet()) { return; }
			const bool bUp = P.Rank >= ESequenceRank::Believer;
			++WorldAll; WorldUp += bUp ? 1 : 0;
			if (P.Civilization == Mine) { ++MineAll; MineUp += bUp ? 1 : 0; }
		});
		T.Rows.Add(Label(XWTheme::Fmt(TEXT("UI.Hud.Believers"), TEXT("A"), XWText::Int(MineUp), TEXT("B"), XWText::Int(MineAll), TEXT("C"), XWText::Int(WorldUp), TEXT("D"), XWText::Int(WorldAll)), Sans(ESize::S), Dim, true, 300.f));
		return T;
	}

	/** T2 临世与神谕格的悬停：当前神谕牌、神的不悦 */
	XWC3::FTipContent HudOracleTip(int32)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FTipContent T;
		const FXWWorld* Wd = XWC3Court::World();
		const FOracleCard* Cd = Wd ? XWOracles::GetCurrentCard(*Wd) : nullptr;
		T.Title = XWText::Get(TEXT("UI.Hud.Oracle"));
		if (!Cd) { T.Rows.Add(Label(XWText::Get(TEXT("UI.Hud.OracleNone")), Sans(ESize::M), Dim)); return T; }
		const TCHAR* St = Cd->Status == EOracleCardStatus::Done ? TEXT("UI.YearReport.OracleDone") : Cd->Status == EOracleCardStatus::Failed ? TEXT("UI.YearReport.OracleFailed") : TEXT("UI.YearReport.OracleActive");
		T.Rows.Add(Label(FText::Format(FText::FromString(TEXT("{0} · {1}")), XWText::Get(*(TEXT("OracleArcana.") + Cd->Arcana.ToString() + TEXT(".Name"))), XWText::Get(St)), Sans(ESize::M, true), Cream));
		const float D = XWOracles::GetDispleasure(*Wd), Full = FMath::Max(1.f, XWOracles::GetDispleasureFull());
		const float Share = D / Full;
		const TCHAR* Word = Share < 0.25f ? TEXT("UI.Hud.Displeasure0") : Share < 0.5f ? TEXT("UI.Hud.Displeasure1") : Share < 0.75f ? TEXT("UI.Hud.Displeasure2") : TEXT("UI.Hud.Displeasure3");
		T.Rows.Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Label(XWText::Get(TEXT("UI.Oracle.Displeasure")), Sans(ESize::S), Dim)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[DispleasureBar(D, D, Full, 140.f, 10.f)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(XWText::Get(Word), Sans(ESize::S, true), Share >= 0.75f ? Bad : Cream)]);
		if (Cd->Status == EOracleCardStatus::Active) { T.Flavor = XWText::Get(TEXT("UI.Hud.OracleFlavor")); }
		return T;
	}

	/** T6 外神格的悬停：在地上醒着的外神、屏障、征兆 */
	XWC3::FTipContent HudOuterTip(int32)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FTipContent T;
		const FXWWorld* Wd = XWC3Court::World();
		T.Title = XWText::Get(TEXT("UI.Hud.Outer"));
		if (!Wd) { return T; }
		TArray<FGodHandle> Gods;
		XWOuterGods::GetAwakeOnEarth(*Wd, Gods);
		for (FGodHandle G : Gods) { const FGod* Gd = Wd->GetGods().Find(G); if (Gd) { T.Rows.Add(Label(FText::FromString(Gd->Name), Sans(ESize::M, true), GodLight)); } }
		if (Gods.Num() == 0) { T.Rows.Add(Label(XWText::Get(TEXT("UI.Hud.OuterNone")), Sans(ESize::M), Dim)); }
		T.Rows.Add(Label(XWText::Get(XWOuterGods::IsBarrierUp(*Wd) ? TEXT("UI.Hud.BarrierUp") : TEXT("UI.Hud.BarrierDown")), Sans(ESize::S), XWTheme::Text));
		if (XWOuterGods::GetOmenTile(*Wd) != INDEX_NONE) { T.Flavor = XWText::Get(TEXT("UI.Hud.Omen")); }
		return T;
	}

	class SHud : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHud) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SBox).Visibility_Lambda([]()
				{
					const FXWWorld* W = XWC3Court::World();
					return W && !XWCourtDay::IsInCourt(*W) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;   // 临世里外壳自己的顶条代替
				})
				[
					SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Top)[SAssignNew(Top, SBox)]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 70.f, 0.f, 0.f))[SAssignNew(Alerts, SBox)]
					// 左侧导航：底下让出透镜盒与键位（约 100）；窗口不够高时整列等比缩小（只缩不放），不压到透镜盒
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Fill).Padding(FMargin(14.f, 84.f, 0.f, 100.f))
					[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left).VAlign(VAlign_Top)[SAssignNew(Nav, SBox)]]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 80.f, 22.f, 0.f))[SAssignNew(Rack, XWC3::SRack)]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 200.f, 112.f, 0.f))[SAssignNew(Feed, SBox)]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 20.f, 20.f))[SAssignNew(End, SBox).Visibility_Lambda(&BottomRowVisibility)]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 300.f, 20.f))[SAssignNew(Powers, SBox).Visibility_Lambda(&BottomRowVisibility)]   // 权能栏
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(100.f, 0.f, 0.f, 52.f))[SNew(SBox).Visibility_Lambda(&BottomRowVisibility)[XWC3Lens::MakeBox()]]   // 透镜盒与图例（O13、O14）；左 100 = 导航列右边，图例往上展开不压导航
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(14.f, 0.f, 0.f, 16.f))
					[
						SNew(SOverlay).Visibility_Lambda(&BottomRowVisibility)
						+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([]() { return XWC3Lens::IsLegendOpen() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
							[XWC3::Keys({ { XWText::Get(TEXT("UI.Hud.KeyRight")), XWText::Get(TEXT("UI.Hud.KeyRightDo")) }, { XWText::Get(TEXT("UI.Hud.KeyRack")), XWText::Get(TEXT("UI.Hud.KeyRackDo")) }, { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Hud.EndYear")) } })]]
						// 图例展开时换图例那套键位（样张 33）
						+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([]() { return XWC3Lens::IsLegendOpen() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
							[XWC3::Keys({ { XWText::Get(TEXT("UI.Overlay.KeyLeft")), XWText::Get(TEXT("UI.Overlay.KeyMark")) }, { XWText::Get(TEXT("UI.Hud.KeyRight")), XWText::Get(TEXT("UI.Hud.KeyRightDo")) }, { XWText::Get(TEXT("UI.Overlay.KeyLeft")), XWText::Get(TEXT("UI.Overlay.KeyLens")) }, { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Hud.EndYear")) } })]]
					]
				]
			];
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			if (Now < NextCheck) { return; }
			NextCheck = Now + 0.5;
			const FXWWorld* W = XWC3Court::World();
			if (!W) { return; }
			const EMode M = CurrentMode();
			TArray<FAlertLine> Lines;
			XWAlerts::Collect(*W, XWC3Court::YogCiv(), Lines);
			FString Sig = FString::Printf(TEXT("%d|%d|%.0f|%.0f|%d"), W->GetCurrentTurn(), static_cast<int32>(M),
				XWHoldings::Get(*W, FHolder::Treasury(XWC3Court::YogCiv()), EYieldType::Gold), XWHoldings::Get(*W, FHolder::Treasury(XWC3Court::YogCiv()), EYieldType::Divinity), W->Oracles.Cards.Num());
			for (const FAlertLine& L : Lines) { Sig += FString::Printf(TEXT("|%s%d%d"), *L.Kind.ToString(), L.Items.Num(), Ignored().FindRef(L.Kind)); }
			int32 CourtNo = 0;
			const bool bDue = XWC3Court::IsCourtDue(&CourtNo);
			Sig += FString::Printf(TEXT("|s%d|d%d|e%d|f%d|r%d|n%d|a%d|g%d|c%d|p%d|o%.0f"), XWCases::CountOpenSudden(*W, XWC3Court::YogCiv()), bDue ? 1 : 0, XWC3Court::IsEndingYear() ? 1 : 0, Pushed().Num(), XWC3YearReport::LastOpenedTurn(), NavHandlers().Num(),
				static_cast<int32>(Aim()), XWC3AllGates::IsActive() ? 1 : 0, XWAdam::IsCaged(*W) ? 1 : 0, W->YogAbilities.PresenceTile, XWYogAbilities::GetCost(*W, EYogAbility::Omnipresence));
			{ const TSharedPtr<SXWLayerHost> NH = SXWLayerHost::Get(false); Sig += FString::Printf(TEXT("|nav%s%d"), *ActiveNav().ToString(), NH.IsValid() && NH->HasAny(SXWLayerHost::ELayer::Panel) ? 1 : 0); }   // 导航当前项
			if (Sig == LastSig) { return; }
			LastSig = Sig;
			Top->SetContent(MakeTop(*W, M));
			Alerts->SetContent(MakeAlerts(*W, Lines));
			Nav->SetContent(MakeNav(*W, Lines));
			Feed->SetContent(MakeFeed(*W));
			End->SetContent(MakeEnd(*W, bDue, CourtNo));
			Powers->SetContent(MakePowers(*W));
			RefreshRack(*W);
		}
		virtual bool SupportsKeyboardFocus() const override { return false; }
	private:
		TSharedPtr<SBox> Top;
		TSharedPtr<SBox> Alerts;
		TSharedPtr<SBox> Nav;
		TSharedPtr<SBox> Feed;
		TSharedPtr<SBox> End;
		TSharedPtr<XWC3::SRack> Rack;
		TSharedPtr<SBox> Powers;

		/** W1 ~ W5 权能栏（临世里只亮无所不知；常驻层在临世里本来不画） */
		TSharedRef<SWidget> MakePowers(const FXWWorld& W)
		{
			using namespace XWTheme;
			using namespace XWC3;
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			auto Aiming = [](EYogAbility A) { return Aim() == A; };
			auto StartAim = [](EYogAbility A) { return FSimpleDelegate::CreateLambda([A]() { if (Aim() == A) { EndAim(); } else { Aim() = A; ShowAimTiles(); } }); };
			// 无所不知：看地方不花；一年一处
			const bool bSeen = W.YogAbilities.PresenceTile != INDEX_NONE;
			Row->AddSlot().AutoWidth()[PowerCell(EYogAbility::Omniscience, TEXT("oracle/g-eye"), XWText::Get(bSeen ? TEXT("UI.Menu.SeenThisYear") : TEXT("UI.Powers.PlaceFree")), !bSeen, Aiming(EYogAbility::Omniscience), StartAim(EYogAbility::Omniscience))];
			// 无处不在：本年首次免费 / 神性 N
			const float Cost = XWYogAbilities::GetCost(W, EYogAbility::Omnipresence);
			Row->AddSlot().AutoWidth()[PowerCell(EYogAbility::Omnipresence, TEXT("menu/presence"), Cost <= 0.f ? XWText::Get(TEXT("UI.Menu.FirstFree")) : XWTheme::Fmt(TEXT("UI.Menu.Divinity"), TEXT("N"), XWText::Int(FMath::RoundToInt(Cost))), true, Aiming(EYogAbility::Omnipresence), StartAim(EYogAbility::Omnipresence))];
			// 万门归一：禁制、国库
			const FUltimateDef* U = XWUltimates::FindForPath(XWSequence::GetPathwayOf(W, W.GetProtagonist()));
			const EUltimateResult R = XWUltimates::CheckReady(W, W.GetProtagonist());
			const int32 UCost = U ? FMath::RoundToInt(U->Cost) : 0;
			const FText UNote = XWC3AllGates::IsActive() ? XWText::Get(TEXT("UI.Powers.Picking"))   // 进了选片：格子亮起、不再写锁着的原因
				: R == EUltimateResult::Ok ? XWTheme::Fmt(TEXT("UI.Menu.Divinity"), TEXT("N"), XWText::Int(UCost))
				: R == EUltimateResult::Sealed ? (XWHoldings::Get(W, FHolder::Treasury(XWC3Court::YogCiv()), EYieldType::Divinity) < UCost   // 禁制没解：国库也不够就两条都写（进选片只是预览，发动灰着）
					? FText::FromString(XWText::Get(TEXT("UI.Powers.NeedUnsealed")).ToString() + TEXT(" · ") + XWTheme::Fmt(TEXT("UI.Powers.NeedDivinity"), TEXT("N"), XWText::Int(UCost)).ToString())
					: XWText::Get(TEXT("UI.Powers.NeedUnsealed")))
				: R == EUltimateResult::NoDivinity ? XWTheme::Fmt(TEXT("UI.Powers.NeedDivinity"), TEXT("N"), XWText::Int(UCost))
				: XWText::Get(*(TEXT("UI.AllGates.Why.") + FString(GetUltimateResultId(R))));
			Row->AddSlot().AutoWidth()[PowerCell(EYogAbility::AllGates, TEXT("seal/waxdoor"), UNote, R == EUltimateResult::Ok || R == EUltimateResult::Sealed || XWC3AllGates::IsActive(), XWC3AllGates::IsActive(), FSimpleDelegate::CreateStatic(&XWC3AllGates::Begin))];   // 禁制没解开也能进选片、预览（发动灰着）
			if (XWAdam::IsCaged(W))   // 亚当借的两格：组头收进底板，在这两格上面
			{
				Row->AddSlot().AutoWidth().VAlign(VAlign_Fill).Padding(6.f, 8.f)[SNew(SBox).WidthOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]];
				TSharedRef<SHorizontalBox> Lent = SNew(SHorizontalBox);
				Row->AddSlot().AutoWidth()[SNew(SOverlay)   // 组头叠在两格上方，不占高度：五格同一基线
					+ SOverlay::Slot()[Lent]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, -16.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.Powers.AdamLentHead")), Sans(ESize::ExtraSmall), GodLight)]];
				Lent->AddSlot().AutoWidth()[PowerCell(EYogAbility::KinSense, TEXT("menu/listen"), XWText::Get(TEXT("UI.Menu.AdamLent")), true, Aiming(EYogAbility::KinSense), StartAim(EYogAbility::KinSense))];
				const int32 Cool = XWYogAbilities::GetCooldownLeft(W, EYogAbility::BloodPull);
				Lent->AddSlot().AutoWidth()[PowerCell(EYogAbility::BloodPull, TEXT("icon/ic-chain"), Cool > 0 ? XWTheme::Fmt(TEXT("UI.Powers.Cooldown"), TEXT("N"), XWText::Int(Cool)) : XWText::Get(TEXT("UI.Powers.NeedErrands")), false, false, FSimpleDelegate())];   // 差事面板里用
			}
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
			if (Aim() != EYogAbility::Num) { V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 4.f)[Label(XWText::Get(TEXT("UI.Powers.AimHint")), Sans(ESize::S, true), GodText)]; }
			V->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 250))).Padding(FMargin(6.f, 18.f, 6.f, 2.f))[Row]];   // 底板不透：地图上的红眼睛不透出来（透出来像「两段红虚线」）
			return V;
		}

		/** H1 左侧导航：一项一格（46 圆图标 + 名字），有警报的右上红点；没登记的灰着悬停写「第 N 步」 */
		TSharedRef<SWidget> MakeNav(const FXWWorld& W, const TArray<FAlertLine>& Lines)
		{
			using namespace XWTheme;
			using namespace XWC3;
			TSet<FName> Dots;
			for (const FAlertLine& L : Lines) { const FName N = NavOfAlert(L.Kind); if (!N.IsNone()) { Dots.Add(N); } }
			if (XWC3YearReport::LastOpenedTurn() != W.GetCurrentTurn() - 1 && W.GetCurrentTurn() > 0) { Dots.Add(TEXT("Report")); }   // 上一年的年报还没打开过
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
			for (const FNavDef& D : Navs)
			{
				const FName Id(D.Id);
				const FSimpleDelegate* Open = NavHandlers().Find(Id);
				const bool bOn = Open && Open->IsBound();
				const FSimpleDelegate Click = bOn ? *Open : FSimpleDelegate();
				const TSharedPtr<SXWLayerHost> NavHost = SXWLayerHost::Get(false);
				const bool bCurrent = ActiveNav() == Id && NavHost.IsValid() && NavHost->HasAny(SXWLayerHost::ELayer::Panel);
				const FText Name = XWText::Get(*(TEXT("UI.Hud.Nav.") + Id.ToString()));
				const FText Later = XWTheme::Fmt(TEXT("UI.Hud.NavLater"), TEXT("N"), XWText::Int(D.Step));
				TSharedRef<SWidget> Item = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).IsEnabled(bOn)
					.OnClicked_Lambda([Click, Id]() { ActiveNav() = Id; Click.ExecuteIfBound(); return FReply::Handled(); })
					[
						SNew(SBox).WidthOverride(64.f).Padding(FMargin(0.f, 6.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[
								SNew(SBox).WidthOverride(46.f).HeightOverride(46.f)   // 圆框与图标都定死尺寸：格子怎么拉都保持正圆（不定死的话窄高窗口里被拉成椭圆）
								[
								SNew(SOverlay)
								+ SOverlay::Slot()[SNew(SImage).Image(Image(bCurrent ? TEXT("seal/medred") : TEXT("seal/medring")))]
								+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(22.f).HeightOverride(22.f)[SNew(SImage).Image(Image(D.Icon)).ColorAndOpacity(FSlateColor(bOn ? Cream : OffText))]]
								+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
								[SNew(SBox).WidthOverride(10.f).HeightOverride(10.f).Visibility(Dots.Contains(Id) ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Red))]]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f, 0.f, 0.f)[Label(Name, Sans(ESize::ExtraSmall), bOn ? Cream : OffText)]
						]
					];
				V->AddSlot().AutoHeight()[WithTip(Item, [Name, bOn, Later](int32) { FTipContent T; T.Title = Name; if (!bOn) { T.Rows.Add(Label(Later, Sans(ESize::S), Dim)); } return T; })];
			}
			return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 200))).Padding(FMargin(4.f, 6.f))[V];
		}

		/** H2 祈愿栏（年里）：只放开着、没压下的突发；左键开年里的突发页停在这份 */
		void RefreshRack(const FXWWorld& W)
		{
			TArray<XWC3::FRackToken> Tokens;
			TArray<const FDocCase*> Book;
			XWCases::GetBook(W, XWC3Court::YogCiv(), Book);
			for (const FDocCase* C : Book)
			{
				if (!C || !C->bSudden) { continue; }
				XWC3::FRackToken T;
				T.Icon = XWC3Court::KindIcon(*C);
				T.bUrgent = true;
				T.Title = XWC3Court::ShortName(*C);
				T.Line = XWC3Court::WhoAsks(*C);
				T.Thread = C->Thread;
				const int32 Th = C->Thread;
				T.OnClicked = FSimpleDelegate::CreateLambda([Th]() { if (XWC3Court::IsCourtDue()) { return; } XWC3Docs::Carry(Th); XWC3Docs::OpenYear(); });   // 该开临世时只出悬停，进临世处理
				Tokens.Add(T);
			}
			Rack->SetTokens(Tokens);
			Rack->SetVisibility(Tokens.Num() > 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
		}

		/** H3 世界动向：上一年结算记下的、本国看得到且要布告的，加年里新发生的；最新在上，最多 5 条，第 3 条起淡 */
		TSharedRef<SWidget> MakeFeed(const FXWWorld& W)
		{
			using namespace XWTheme;
			using namespace XWC3;
			TArray<FFeedLine> Lines;
			for (int32 I = Pushed().Num() - 1; I >= 0; --I) { if (Pushed()[I].Turn == W.GetCurrentTurn()) { Lines.Add(Pushed()[I]); } }
			const TArray<FChronicleEntry>& All = W.GetChronicle().GetEntries();
			for (int32 I = All.Num() - 1; I >= 0 && Lines.Num() < 5; --I)
			{
				const FChronicleEntry& E = All[I];
				if (E.Turn < W.GetCurrentTurn() - 1) { break; }
				if (E.Turn != W.GetCurrentTurn() - 1 || !XWChronicle::IsVisibleTo(E, XWC3Court::YogCiv()) || !XWChronicle::ShouldNotice(E)) { continue; }
				FFeedLine F;
				F.Line = FText::FromString(XWChronicle::Describe(E));
				const FCity* C = E.City.IsSet() ? W.GetCities().Find(E.City) : nullptr;
				F.Tile = E.Tile != INDEX_NONE ? E.Tile : C ? C->CenterTile : INDEX_NONE;
				Lines.Add(F);
			}
			if (Lines.Num() > 5) { Lines.SetNum(5); }
			if (Lines.Num() == 0) { return SNullWidget::NullWidget; }
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
			for (int32 I = 0; I < Lines.Num(); ++I)
			{
				const FFeedLine F = Lines[I];
				V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.OnClicked_Lambda([F]() { if (F.Tile != INDEX_NONE) { XWC3Court::FocusTile(F.Tile); } return FReply::Handled(); })
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 200))).Padding(FMargin(10.f, 6.f)).RenderOpacity(I >= 2 ? 0.55f : 1.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[Label(F.Line, Sans(ESize::S), XWTheme::Text, true, 280.f)]
							+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility(F.Tile != INDEX_NONE ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[Label(XWText::Get(TEXT("UI.Hud.FeedClick")), Sans(ESize::ExtraSmall), Dim)]]
						]
					]
				];
			}
			return SNew(SBox).WidthOverride(300.f)[V];
		}

		/** H5 结束这一年：平常 · 灰着（有突发）· 进入第 N 次临世 · 结算中 */
		TSharedRef<SWidget> MakeEnd(const FXWWorld& W, bool bDue, int32 CourtNo)
		{
			using namespace XWTheme;
			using namespace XWC3;
			const int32 Sudden = XWCases::CountOpenSudden(W, XWC3Court::YogCiv());
			const bool bEnding = XWC3Court::IsEndingYear();
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
			if (bDue)
			{
				V->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 6.f)[Keys({ { FText::FromString(TEXT("Enter")), XWTheme::Fmt(TEXT("UI.Hud.EnterCourt"), TEXT("N"), XWText::Int(CourtNo)) } })];   // 键帽贴着主钮
				V->AddSlot().AutoHeight()[SNew(SButtonC3).Kind(EButton::FoldMain).Width(300.f).Text(XWTheme::Fmt(TEXT("UI.Hud.EnterCourt"), TEXT("N"), XWText::Int(CourtNo))).OnClicked(FSimpleDelegate::CreateStatic(&XWC3Hud::PressEndYear))];
				return V;
			}
			if (Sudden > 0 && !bEnding)
			{
				V->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
					.OnClicked_Lambda([]()
					{
						TArray<const FDocCase*> Book;
						if (const FXWWorld* Wd = XWC3Court::World()) { XWCases::GetBook(*Wd, XWC3Court::YogCiv(), Book); }
						for (const FDocCase* C : Book) { if (C && C->bSudden) { XWC3Docs::Carry(C->Thread); XWC3Docs::OpenYear(); break; } }
						return FReply::Handled();
					})
					[Label(XWTheme::Fmt(TEXT("UI.Hud.NeedSudden"), TEXT("N"), XWText::Int(Sudden)), Sans(ESize::S, true), Bad)]
				];
			}
			if (Sudden == 0 && !bEnding) { V->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 6.f)[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Hud.EndYear")) } })]; }   // 键帽贴着主钮
			V->AddSlot().AutoHeight()[SNew(SButtonC3).Kind(EButton::FoldMain).Width(260.f).Text(XWText::Get(TEXT("UI.Hud.EndYear"))).bEnabled(Sudden == 0 && !bEnding).OnClicked(FSimpleDelegate::CreateStatic(&XWC3Hud::PressEndYear))];
			return V;
		}
		FString LastSig;
		double NextCheck = 0.0;

		EMode CurrentMode() const
		{
			if (Forced() != EMode::Auto) { return Forced(); }
			TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
			if (H.IsValid() && H->HasAny(SXWLayerHost::ELayer::Page)) { return EMode::Report; }   // 年报（整页层）开着：两格
			if (H.IsValid() && H->HasAny(SXWLayerHost::ELayer::Panel)) { return EMode::Compact; }   // 只读面板开着：四格
			return EMode::Full;
		}

		TSharedRef<SWidget> MakeTop(const FXWWorld& W, EMode M)
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FCivilizationHandle Civ = XWC3Court::YogCiv();
			const FCivilization* C = W.GetEntities().FindCivilization(Civ);
			TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
			auto Add = [&H](const TSharedRef<SWidget>& Wd) { H->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[Wd]; };

			// T1 年份
			const int32 Year = XWCourtDay::GetCalendarOfTurn(W, W.GetCurrentTurn()).Year;
			const FText EraName = FText::FromString(GetEraName(XWEra::GetEra(W)));
			Add(Cell(FText::GetEmpty(), XWTheme::Fmt(TEXT("UI.Hud.Year"), TEXT("N"), XWText::Int(Year)), EraName, true, false, [](int32 Level) { return HudYearTip(Level); }));

			// T2 临世与神谕
			const FOracleCard* Card = XWOracles::GetCurrentCard(W);
			const FText CardName = Card ? XWText::Get(*(TEXT("OracleArcana.") + Card->Arcana.ToString() + TEXT(".Name"))) : XWText::Get(TEXT("UI.Hud.OracleNone"));
			const FText CourtText = M == EMode::Full ? XWTheme::Fmt(TEXT("UI.Hud.CourtOracle"), TEXT("Court"), NextCourt(W), TEXT("Card"), CardName) : NextCourt(W);
			Add(Cell(XWText::Get(TEXT("UI.Hud.Court")), CourtText, FText::GetEmpty(), false, false, M != EMode::Full ? FTipFactory() : FTipFactory([](int32 Level) { return HudOracleTip(Level); }), Card && M == EMode::Full ? FSimpleDelegate::CreateStatic(&XWC3Oracle::ShowOverlay) : FSimpleDelegate()));
			H->AddSlot().FillWidth(1.f)[SNullWidget::NullWidget];   // 年份、临世靠左，读数格贴右排（样张 10 / m10）

			if (M == EMode::Report) { return Wrap(H); }

			// T3 金币、T4 神性
			const float GoldNow = XWHoldings::Get(W, FHolder::Treasury(Civ), EYieldType::Gold);
			const float Div = XWHoldings::Get(W, FHolder::Treasury(Civ), EYieldType::Divinity);
			TArray<TPair<FName, float>> By;
			const float GoldNet = XWHoldings::GetYearFlow(W, FHolder::Treasury(Civ), EYieldType::Gold, YearOfTurn(W.GetCurrentTurn() - 1), By);
			const float DivNet = XWHoldings::GetYearFlow(W, FHolder::Treasury(Civ), EYieldType::Divinity, YearOfTurn(W.GetCurrentTurn() - 1), By);
			const bool bDebt = C && C->bInGoldDebt;
			FText GoldSub = FText::GetEmpty();
			if (M == EMode::Full)
			{
				const FPersonHandle King = W.GetRulerOf(Civ);
				GoldSub = King.IsSet() ? FText::Format(FText::FromString(TEXT("{0} · {1}")), Signed(GoldNet), XWTheme::Fmt(TEXT("UI.Hud.Privy"), TEXT("N"), XWText::Int(FMath::RoundToInt(XWHoldings::Get(W, FHolder::OfPerson(King), EYieldType::Gold))))) : Signed(GoldNet);
			}
			const FText GoldValue = bDebt ? FText::Format(FText::FromString(TEXT("{0}!")), XWText::Int(FMath::RoundToInt(GoldNow))) : XWText::Int(FMath::RoundToInt(GoldNow));
			Add(Cell(XWText::Get(TEXT("UI.Hud.Gold")), GoldValue, GoldSub, false, false, M == EMode::Full ? FlowTip(EYieldType::Gold, XWText::Get(TEXT("UI.Hud.Gold")), FText::GetEmpty(), bDebt) : FTipFactory()));
			Add(Cell(XWText::Get(TEXT("UI.Hud.Divinity")), XWText::Int(FMath::RoundToInt(Div)), M == EMode::Full ? Signed(DivNet) : FText::GetEmpty(), false, true,
				M == EMode::Full ? FlowTip(EYieldType::Divinity, XWText::Get(TEXT("UI.Hud.DivinityTitle")), XWText::Get(TEXT("UI.Hud.DivinityUse")), false) : FTipFactory()));
			if (M == EMode::Compact) { return Wrap(H); }

			// T5 科技（格上只写科技，两条树干都在悬停里；有一条空着亮红点）
			bool bTechEmpty = false, bCivicEmpty = false;
			const FText Tech = Research(W, EProgressTree::Technology, bTechEmpty);
			Research(W, EProgressTree::Civic, bCivicEmpty);
			TSharedRef<SWidget> TechCell = Cell(XWText::Get(TEXT("UI.Hud.Tech")), Tech, FText::GetEmpty(), false, false, [](int32)
			{
				FTipContent T;
				const FXWWorld* Wd = XWC3Court::World();
				T.Title = XWText::Get(TEXT("UI.Hud.TechTitle"));
				if (!Wd) { return T; }
				for (EProgressTree Tr : { EProgressTree::Technology, EProgressTree::Civic })
				{
					bool bE = false;
					const FText R = Research(*Wd, Tr, bE);
					T.Rows.Add(Label(FText::Format(FText::FromString(TEXT("{0}\uff1a{1}")), FText::FromString(GetProgressTreeName(Tr)), bE ? XWText::Get(TEXT("UI.Hud.TechNoneRule")) : R), Sans(ESize::M), bE ? Bad : XWTheme::Text, true, 320.f));
				}
				return T;
			}, FSimpleDelegate::CreateStatic(&XWC3Court::OpenStarChart));
			Add(SNew(SOverlay)
				+ SOverlay::Slot()[TechCell]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 4.f, 4.f, 0.f))
				[SNew(SBox).WidthOverride(8.f).HeightOverride(8.f).Visibility(bTechEmpty || bCivicEmpty ? EVisibility::HitTestInvisible : EVisibility::Collapsed)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Red))]]);

			// T6 外神
			Add(Cell(XWText::Get(TEXT("UI.Hud.Outer")), XWTheme::Fmt(TEXT("UI.Hud.OuterValue"), TEXT("N"), XWText::Int(XWOuterGods::CountAwakeOnEarth(W)), TEXT("M"), XWText::Int(XWParams::Get<FReasonPoolParams>().WakeCount)), FText::GetEmpty(), false, false, [](int32 Level) { return HudOuterTip(Level); }));
			return Wrap(H);
		}

		/** 顶栏通栏暗底（样张 00 .top）：底下 2px 墨线 + 1px 内框线，格与格之间不露地图 */
		TSharedRef<SWidget> Wrap(const TSharedRef<SHorizontalBox>& H) const
		{
			using namespace XWTheme;
			const FSlateBrush* W = FCoreStyle::Get().GetBrush("WhiteBrush");
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(W).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(14, 10, 17, 232))).Padding(0.f)
					[SNew(SBox).HeightOverride(64.f).Padding(FMargin(14.f, 10.f, 14.f, 10.f)).HAlign(HAlign_Fill)[H]]
				]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(2.f)[SNew(SImage).Image(W).ColorAndOpacity(FSlateColor(Ink))]]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(W).ColorAndOpacity(FSlateColor(Line))]];
		}

		TSharedRef<SWidget> MakeAlerts(const FXWWorld& W, const TArray<FAlertLine>& Lines)
		{
			using namespace XWC3;
			TArray<FAlert> Dots;
			for (const FAlertLine& L : Lines)
			{
				if (const int32* Was = Ignored().Find(L.Kind)) { if (L.Items.Num() <= *Was) { continue; } }   // 忽略了，件数没变多
				FAlert A;
				A.Icon = AlertIcon(L.Kind);
				A.bRed = L.bRed;
				A.Count = L.Items.Num() > 1 ? L.Items.Num() : 0;
				A.Line = XWText::Get(*(TEXT("UI.Hud.Alert.") + L.Kind.ToString()));
				if (L.Kind != TEXT("OracleBacklash")) { for (const FAlertItem& I : L.Items) { A.More.Add(ItemLine(W, L.Kind, I)); } }
				else { A.More.Add(XWText::Get(TEXT("UI.Hud.Alert.OracleBacklash.Item"))); }
				const FAlertItem First = L.Items.Num() > 0 ? L.Items[0] : FAlertItem();
				const FName ClickKind = L.Kind;
				A.OnClicked = FSimpleDelegate::CreateLambda([First, ClickKind]() { if (const FXWWorld* Wd = XWC3Court::World()) { GoTo(*Wd, ClickKind, First); } });
				const FName Kind = L.Kind;
				const int32 N = L.Items.Num();
				A.OnIgnore = FSimpleDelegate::CreateLambda([Kind, N]() { Ignored().Add(Kind, N); });
				Dots.Add(A);
			}
			if (Dots.Num() == 0) { return SNullWidget::NullWidget; }
			return AlertRow(XWText::Get(TEXT("UI.Hud.Alerts")), Dots);
		}
	};
}

namespace XWC3Hud
{
	using namespace XWC3HudImpl;

	void Open(EMode Mode)
	{
		Forced() = Mode;
		if (!NavHandlers().Contains(TEXT("Report"))) { SetNavHandler(TEXT("Report"), FSimpleDelegate::CreateLambda([]() { XWC3YearReport::Open(); })); }
		static bool bClickHooked = false;   // 地图左键转给常驻层（权能选目标、万门归一）
		if (!bClickHooked) { if (AXWDemoPlayerController* PC = Controller()) { PC->OnTileClicked.AddLambda([](int32 Tile) { if (XWC3Hud::IsOpen()) { XWC3Hud::OnMapClicked(Tile); } }); bClickHooked = true; } }
		if (!NavHandlers().Contains(TEXT("Stars"))) { SetNavHandler(TEXT("Stars"), FSimpleDelegate::CreateStatic(&XWC3Court::OpenStarChart)); }
		if (!NavHandlers().Contains(TEXT("Diplomacy"))) { SetNavHandler(TEXT("Diplomacy"), FSimpleDelegate::CreateLambda([]() { XWC3Diplomacy::Open(XWC3Diplomacy::ETab::Nations, FCivilizationHandle()); })); }
		if (!NavHandlers().Contains(TEXT("Chronicle"))) { SetNavHandler(TEXT("Chronicle"), FSimpleDelegate::CreateLambda([]() { XWC3Chronicle::Open(); })); }
		// 人物、教廷、差事、集市的面板挂上导航
		if (!NavHandlers().Contains(TEXT("Person"))) { SetNavHandler(TEXT("Person"), FSimpleDelegate::CreateLambda([]() { if (const FXWWorld* Wd = XWC3Court::World()) { XWC3Person::Open(Wd->GetProtagonist()); } })); }   // 化身自己的人物面板
		if (!NavHandlers().Contains(TEXT("Church"))) { SetNavHandler(TEXT("Church"), FSimpleDelegate::CreateLambda([]() { XWC3Regime::Open(0); })); }
		if (!NavHandlers().Contains(TEXT("Errands"))) { SetNavHandler(TEXT("Errands"), FSimpleDelegate::CreateLambda([]() { XWC3Errands::Open(); })); }
		if (!NavHandlers().Contains(TEXT("Market"))) { SetNavHandler(TEXT("Market"), FSimpleDelegate::CreateLambda([]() { XWC3Market::Open(); })); }
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		if (!Root().IsValid())
		{
			Root() = SNew(SHud);
			Host->Push(SXWLayerHost::ELayer::Resident, Root().ToSharedRef());
		}
	}

	void Close()
	{
		if (Root().IsValid())
		{
			if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->Pop(SXWLayerHost::ELayer::Resident); }
			Root().Reset();
		}
	}

	bool IsOpen() { return Root().IsValid(); }
	TSharedPtr<SWidget> GetRoot() { return Root(); }

	void OnMapClicked(int32 Tile)
	{
		if (XWC3AllGates::IsActive()) { XWC3AllGates::OnMapClicked(Tile); return; }
		const EYogAbility A = Aim();
		const FXWWorld* W = XWC3Court::World();
		if (A == EYogAbility::Num || !W || Tile == INDEX_NONE) { return; }
		const FXWCommand C = AimCommand(*W, A, Tile);
		if (C.Verb == ECommandVerb::Num)   // 万子同感点的格上没站着人
		{
			if (AXWDemoPlayerController* PC = Controller()) { PC->ShowToast(XWText::Get(TEXT("UI.Hud.AimNoPerson")), true); }
			return;
		}
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] power %s at %d: %s %s"), GetCommandVerbId(C.Verb), Tile, *R.Code, *R.Text);
		if (R.bOk) { EndAim(); return; }
		if (AXWDemoPlayerController* PC = Controller()) { PC->ShowToast(FText::FromString(R.Text), true); }   // 用不了：说原因，还在选格
	}

	bool IsAiming() { return Aim() != EYogAbility::Num || XWC3AllGates::IsActive(); }

	void OnMapRightClick(int32 Tile)
	{
		if (XWC3AllGates::IsActive()) { XWC3AllGates::Cancel(); return; }   // 右键取消选片
		if (Aim() != EYogAbility::Num) { EndAim(); return; }
		if (Tile == INDEX_NONE) { return; }
		XWC3Menus::ShowForTile(Tile, FSlateApplication::Get().GetCursorPos());
	}

	void PressEndYear()
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		if (!W || XWCourtDay::IsInCourt(*W) || XWC3Court::IsEndingYear()) { return; }
		if (H.IsValid() && (H->HasAny(SXWLayerHost::ELayer::Page) || H->HasAny(SXWLayerHost::ELayer::Panel) || H->HasAny(SXWLayerHost::ELayer::Card) || H->HasAny(SXWLayerHost::ELayer::Modal)))
		{
			if (AXWDemoPlayerController* PC = Controller()) { PC->ShowToast(XWText::Get(TEXT("UI.Hud.EndYearCovered"))); }   // 面板开着：先关面板，不顺手结束这一年
			return;
		}
		if (XWC3Court::IsCourtDue()) { XWC3CourtDialogs::ShowEntry(); return; }   // 进入临世优先
		if (const int32 Sudden = XWCases::CountOpenSudden(*W, XWC3Court::YogCiv()); Sudden > 0)
		{
			if (AXWDemoPlayerController* PC = Controller()) { PC->ShowToast(XWTheme::Fmt(TEXT("UI.Hud.NeedSudden"), TEXT("N"), XWText::Int(Sudden)), true); }
			return;
		}
		XWC3Court::EndYear();
	}

	void SetNavHandler(FName Item, FSimpleDelegate InOpen)
	{
		NavHandlers().Add(Item, InOpen);
	}

	void PushFeed(const FText& Line, int32 Tile)
	{
		const FXWWorld* W = XWC3Court::World();
		FFeedLine F; F.Line = Line; F.Tile = Tile; F.Turn = W ? W->GetCurrentTurn() : 0;
		Pushed().Add(F);
		if (Pushed().Num() > 20) { Pushed().RemoveAt(0); }
	}
}

namespace
{
	/** 切语言：常驻层整个重建（透镜页签、键位行这些是建的时候取一次字） */
	FXWTextRefreshRegistrar GHudTextRefresh([]()
	{
		if (!XWC3Hud::IsOpen()) { return; }
		const XWC3Hud::EMode Mode = XWC3HudImpl::Forced();
		XWC3Hud::Close();
		XWC3Hud::Open(Mode);
	});
}
