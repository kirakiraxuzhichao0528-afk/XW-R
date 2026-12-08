// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWEventCards.h"

#include "UI/C3/SXWEraBanner.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/SequenceTable.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Chronicle.h"
#include "World/CourtDay.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/OuterGods.h"
#include "World/Pacts.h"
#include "World/ReasonPool.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3EventImpl
{
	struct FCard { FName Card; FChronicleEntry Entry; FWorldEvent Event; bool bEvent = false; };   // bEvent：神迹揭晓两种读世界事件
	TArray<FCard>& Queue() { static TArray<FCard> V; return V; }
	int32& Index() { static int32 V = 0; return V; }
	int32& ReportYear() { static int32 V = 0; return V; }
	bool& Open() { static bool bValue = false; return bValue; }
	bool& Docked() { static bool bValue = false; return bValue; }   // 「查看位置」后卡缩到左边
	FSimpleDelegate& Done() { static FSimpleDelegate V; return V; }

	void Refresh();

	FText NodeName(const FXWWorld& W, FNetNode N) { return N.IsSet() ? FText::FromString(XWNetwork::GetNodeName(W, N)) : FText::GetEmpty(); }

	/** 标题与色（bGod = 紫缎带） */
	FText Title(const FCard& C, bool& bGod)
	{
		const FString K = C.Card.ToString();
		bGod = K == TEXT("OuterLanded") || K == TEXT("Barrier") || K == TEXT("UltimateOnUs") || K == TEXT("Backlash");
		if (K == TEXT("Barrier")) { return XWText::Get(C.Entry.Count > 0 ? TEXT("UI.Events.Title.BarrierOuter") : TEXT("UI.Events.Title.Barrier")); }
		if (K == TEXT("QuasiGod"))
		{
			if (C.Entry.Kind == EChronicleKind::Promoted) { return XWText::Get(TEXT("UI.Events.Title.QuasiGodUp")); }
			return XWText::Get(C.Entry.Count >= static_cast<int32>(ESequenceRank::QuasiGod) ? TEXT("UI.Events.Title.QuasiGodDied") : TEXT("UI.Events.Title.AngelDied"));
		}
		return XWText::Get(*(TEXT("UI.Events.Title.") + K));
	}

	/** 卡上那幅图：按卡的种类挑现成图标与色（原来一律是交叉的剑染红，叶落人间这类看着像缺图的红叉） */
	FString ArtOf(const FCard& C, FLinearColor& OutCol)
	{
		using namespace XWTheme;
		const FString K = C.Card.ToString();
		OutCol = Gold;
		if (K == TEXT("LeafFound")) { return TEXT("oracle/g-leaf"); }
		if (K == TEXT("WonderCleared")) { return TEXT("deco/w-site"); }
		if (K == TEXT("Unsealed")) { return TEXT("seal/waxdoor"); }
		if (K == TEXT("QuasiGod")) { OutCol = C.Entry.Kind == EChronicleKind::Promoted ? Gold : Dim; return C.Entry.Kind == EChronicleKind::Promoted ? TEXT("alert/promote") : TEXT("icon/ic-grave"); }
		if (K == TEXT("OuterLanded") || K == TEXT("Barrier") || K == TEXT("UltimateOnUs") || K == TEXT("Backlash")) { OutCol = GodLight; return TEXT("oracle/g-eye"); }
		OutCol = Red;
		if (K == TEXT("CityLost")) { return TEXT("alert/siege"); }
		if (K == TEXT("CityTurned")) { return TEXT("alert/faction"); }
		return TEXT("alert/war");
	}

	/** 栏：规则拼得出的才画 */
	void Rows(const FXWWorld& W, const FCard& C, TArray<TPair<FText, FText>>& Out)
	{
		const FChronicleEntry& E = C.Entry;
		const FString K = C.Card.ToString();
		auto Row = [&Out](const TCHAR* Key, const FText& V) { if (!V.IsEmpty()) { Out.Add(TPair<FText, FText>(XWText::Get(Key), V)); } };
		if (C.bEvent)   // 神迹揭晓（规格 X14 / X15）
		{
			const FWorldEvent& Ev = C.Event;
			const FCity* Cap = W.GetCities().Find(W.GetCities().GetCapitalOf(XWC3Court::YogCiv()));
			if (K == TEXT("WonderCleared"))
			{
				FString Wonder;
				for (const FChronicleEntry& X : W.GetChronicle().GetEntries()) { if (X.Kind == EChronicleKind::LandmarkCleared && X.Tile == Ev.Tile) { Wonder = X.OtherName; } }
				Row(TEXT("UI.Events.Row.Wonder"), Wonder.IsEmpty() ? FText::GetEmpty() : XWTheme::Fmt(TEXT("UI.Events.WonderClosed"), TEXT("Name"), FText::FromString(Wonder)));
				Row(TEXT("UI.Events.Row.Clearer"), Ev.SubjectName.IsEmpty() ? FText::GetEmpty() : XWTheme::Fmt(TEXT("UI.Events.TeamOf"), TEXT("Who"), FText::FromString(Ev.SubjectName)));
				Row(TEXT("UI.Events.Row.Got"), FText::FromString(Ev.OtherName));
				Row(TEXT("UI.Events.Row.Where"), XWText::Get(TEXT("UI.Events.ToBlueprints")));
			}
			else
			{
				Row(TEXT("UI.Events.Row.Explorer"), FText::FromString(Ev.SubjectName));
				Row(TEXT("UI.Events.Row.Got"), FText::FromString(Ev.OtherName));
				Row(TEXT("UI.Events.Row.Where"), Cap ? XWTheme::Fmt(TEXT("UI.Events.ToStore"), TEXT("City"), FText::FromString(Cap->Name)) : FText::GetEmpty());
			}
			return;
		}
		const FCity* City = E.City.IsSet() ? W.GetCities().Find(E.City) : nullptr;
		const FText CityText = City ? FText::FromString(City->Name) : FText::FromString(E.SubjectName);
		if (K == TEXT("CityLost")) { Row(TEXT("UI.Events.Row.City"), CityText); Row(TEXT("UI.Events.Row.Taker"), NodeName(W, FNetNode::Of(E.Civ))); }
		else if (K == TEXT("OuterLanded"))
		{
			Row(TEXT("UI.Events.Row.Who"), FText::FromString(E.SubjectName));
			Row(TEXT("UI.Events.Row.Awake"), XWTheme::Fmt(TEXT("UI.Events.AwakeValue"), TEXT("N"), XWText::Int(XWOuterGods::CountAwakeOnEarth(W)), TEXT("M"), XWText::Int(XWParams::Get<FReasonPoolParams>().WakeCount)));
		}
		else if (K == TEXT("WarOnUs"))
		{
			Row(TEXT("UI.Events.Row.Civ"), NodeName(W, FNetNode::Of(E.Civ)));
			if (E.Count == 1 || E.Count == 2) { Row(TEXT("UI.Events.Row.Reason"), XWText::Get(E.Count == 1 ? TEXT("UI.Events.WarRaid") : TEXT("UI.Events.WarHoly"))); }   // 正式宣战和标题同义：只写突袭、圣战
			if (const FWarRecord* War = XWPacts::FindWar(W, E.Civ, E.OtherCiv); War && War->Kind < static_cast<uint8>(EWarGoalKind::Num))   // 他要什么（战争目标）
			{
				const EWarGoalKind GK = static_cast<EWarGoalKind>(War->Kind);
				FText What = XWText::Get(*(FString(TEXT("WarGoals.")) + GetWarGoalKindId(GK) + TEXT(".Name")));
				if (GK == EWarGoalKind::City && War->City.IsSet()) { What = FText::Format(FText::FromString(TEXT("{0} · {1}")), What, NodeName(W, FNetNode::Of(War->City))); }
				if (GK == EWarGoalKind::Person && War->Person.IsSet()) { What = FText::Format(FText::FromString(TEXT("{0} · {1}")), What, NodeName(W, FNetNode::Of(War->Person))); }
				if (GK == EWarGoalKind::Gold) { What = FText::Format(FText::FromString(TEXT("{0} · {1}")), What, XWText::Int(FMath::RoundToInt(War->Amount))); }
				Row(TEXT("UI.Events.Row.Goal"), What);
			}
		}
		else if (K == TEXT("CityTurned"))
		{
			Row(TEXT("UI.Events.Row.City"), CityText);
			Row(TEXT("UI.Events.Row.To"), E.Kind == EChronicleKind::CityDisbanded ? XWText::Get(TEXT("UI.Events.Disbanded")) : NodeName(W, FNetNode::Of(E.Civ)));
		}
		else if (K == TEXT("Barrier")) { Row(TEXT("UI.Events.Row.Awake"), XWTheme::Fmt(TEXT("UI.Events.AwakeValue"), TEXT("N"), XWText::Int(XWOuterGods::CountAwakeOnEarth(W)), TEXT("M"), XWText::Int(XWParams::Get<FReasonPoolParams>().WakeCount))); }
		else if (K == TEXT("UltimateOnUs")) { Row(TEXT("UI.Events.Row.Caster"), NodeName(W, FNetNode::Of(E.Person))); Row(TEXT("UI.Events.Row.Power"), FText::FromString(E.OtherName)); }
		else if (K == TEXT("Backlash"))
		{
			Row(TEXT("UI.Events.Row.Cause"), FText::FromString(E.OtherName));
			const FCityHandle Capital = W.GetCities().GetCapitalOf(XWC3Court::YogCiv());
			const float Pct = Capital.IsSet() ? XWOracles::GetBlightPercent(W, Capital) : 0.f;
			if (Pct > 0.f) { Row(TEXT("UI.Events.Row.Effect"), XWTheme::Fmt(TEXT("UI.Events.BlightValue"), TEXT("N"), XWText::Int(FMath::RoundToInt(Pct)))); }
		}
		else if (K == TEXT("Unsealed")) { Row(TEXT("UI.Events.Row.Who"), NodeName(W, FNetNode::Of(E.Person))); }
		else if (K == TEXT("QuasiGod")) { Row(TEXT("UI.Events.Row.Person"), NodeName(W, FNetNode::Of(E.Person))); }
	}

	int32 TileOf(const FXWWorld& W, const FCard& Card)
	{
		if (Card.bEvent) { return Card.Event.Tile; }
		const FChronicleEntry& E = Card.Entry;
		if (E.Tile != INDEX_NONE) { return E.Tile; }
		const FCity* C = E.City.IsSet() ? W.GetCities().Find(E.City) : nullptr;
		return C ? C->CenterTile : INDEX_NONE;
	}

	void Close()
	{
		if (!Open()) { return; }
		Open() = false;
		Docked() = false;
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
		const FSimpleDelegate D = Done();
		Done().Unbind();
		D.ExecuteIfBound();
	}

	void Next()
	{
		if (Index() + 1 >= Queue().Num()) { Close(); return; }
		++Index();
		Docked() = false;
		Refresh();
	}

	class SCards : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCards) {}
		SLATE_END_ARGS()
		static TWeakPtr<SCards>& Live() { static TWeakPtr<SCards> V; return V; }
		void Construct(const FArguments&) { ChildSlot[SAssignNew(Body, SBox)]; Rebuild(); }
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter) { Next(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			if (!W || !Queue().IsValidIndex(Index())) { Body->SetContent(SNullWidget::NullWidget); return; }
			const FCard& C = Queue()[Index()];
			bool bGod = false;
			const FText Head = Title(C, bGod);
			FLinearColor ArtCol;
			const FString ArtPath = ArtOf(C, ArtCol);
			TArray<TPair<FText, FText>> Rs;
			Rows(*W, C, Rs);
			const int32 Tile = TileOf(*W, C);
			TSharedRef<SVerticalBox> RowBox = SNew(SVerticalBox);
			for (const TPair<FText, FText>& R : Rs)
			{
				RowBox->AddSlot().AutoHeight().Padding(0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(96.f)[Label(R.Key, Sans(ESize::S), Dim)]]
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(R.Value, Sans(ESize::M, true), XWTheme::Text, true, 240.f)]
				];
			}
			TSharedRef<SHorizontalBox> Dots = SNew(SHorizontalBox);
			for (int32 I = 0; I < Queue().Num(); ++I) { Dots->AddSlot().AutoWidth().Padding(3.f, 0.f)[SNew(SBox).WidthOverride(7.f).HeightOverride(7.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(I == Index() ? Gold : Dim))]]; }
			FSlateFontInfo Italic = Kai(ESize::M);
			TSharedRef<SWidget> Card = SNew(SBox).WidthOverride(420.f).HeightOverride(600.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SPanelC3).bCorners(true).bDash(true).Padding(FMargin(22.f, 18.f, 22.f, 16.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)   // 画：暗底剪影的占位（强调色一圈）
						[
							SNew(SBox).WidthOverride(360.f).HeightOverride(190.f)
							[
								SNew(SOverlay)
								+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Ink2))]
								+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110.f).HeightOverride(110.f)[SNew(SImage).Image(Image(ArtPath)).ColorAndOpacity(FSlateColor(ArtCol))]]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)[RibbonTitle(Head, bGod)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 6.f)[Label(C.bEvent ? XWText::Get(*(TEXT("UI.Events.Flavor.") + C.Card.ToString())) : FText::FromString(XWChronicle::Describe(C.Entry)), Italic, God, true, 360.f)]
						+ SVerticalBox::Slot().FillHeight(1.f)[RowBox]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
							[SNew(SBox).Visibility(Tile != INDEX_NONE ? EVisibility::Visible : EVisibility::Collapsed)[SNew(SButtonC3).Kind(EButton::Second).Width(150.f).Text(XWText::Get(TEXT("UI.Events.Locate"))).OnClicked(FSimpleDelegate::CreateLambda([Tile]() { XWC3Court::FocusTile(Tile); Docked() = true; Refresh(); }))]]
							+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Main).Width(150.f).Text(XWText::Get(TEXT("UI.Events.Continue"))).OnClicked(FSimpleDelegate::CreateStatic(&Next))]
						]
					]]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -10.f, -10.f, 0.f))[SNew(SBox).WidthOverride(56.f).HeightOverride(56.f)[SNew(SImage).Image(Image(TEXT("seal/wax")))]]
				];
			TSharedRef<SWidget> Under = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)[Dots]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
				[Label(XWTheme::Fmt(TEXT("UI.Events.Queue"), TEXT("I"), XWText::Int(Index() + 1), TEXT("N"), XWText::Int(Queue().Num()), TEXT("Year"), XWText::Int(ReportYear())), Sans(ESize::S), Cream)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Events.Continue")) } })];
			TSharedRef<SWidget> Stack = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Card] + SVerticalBox::Slot().AutoHeight()[Under];
			if (Docked())   // 卡缩到左边、不压暗，左键放回正中
			{
				Body->SetContent(SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(20.f, 0.f, 0.f, 0.f))
					[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f).OnClicked_Lambda([]() { Docked() = false; Refresh(); return FReply::Handled(); })
					[SNew(SBox).RenderTransform(FSlateRenderTransform(FScale2f(0.6f))).RenderTransformPivot(FVector2D(0.0, 0.5))[Stack]]]);
				return;
			}
			Body->SetContent(SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([]() { return FReply::Handled(); })[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(XWTheme::Dark))]]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Stack]);
		}
	private:
		TSharedPtr<SBox> Body;
	};

	void Refresh() { if (TSharedPtr<SCards> S = SCards::Live().Pin()) { S->Rebuild(); } }

	void Push()
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		if (Open()) { Host->Pop(SXWLayerHost::ELayer::Card); }
		Open() = true;
		Docked() = false;
		TSharedRef<SCards> S = SNew(SCards);
		SCards::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Card, S);
	}
}

namespace XWC3EventImpl
{
	/** 这一年本国攻下神迹、挖到落叶（世界事件 `TrialDone` 打赢、`ExploreDone` 开出东西）：排在大事卡后面 */
	void AddReveals(const FXWWorld& W, int32 T)
	{
		const FCivilizationHandle Me = XWC3Court::YogCiv();
		for (const FWorldEvent& Ev : W.RecentEvents)
		{
			if (Ev.Turn != T || Ev.Civ != Me) { continue; }
			FCard C;
			C.bEvent = true;
			C.Event = Ev;
			if (Ev.Kind == EWorldEventKind::TrialDone && Ev.Count == 2) { C.Card = TEXT("WonderCleared"); Queue().Add(C); }
			else if (Ev.Kind == EWorldEventKind::ExploreDone && Ev.Count > 0) { C.Card = TEXT("LeafFound"); Queue().Add(C); }
		}
	}

	int32 ShowCards(int32 T, FSimpleDelegate OnDone);
}

namespace XWC3EventCards
{
	using namespace XWC3EventImpl;

	int32 Show(int32 Turn, FSimpleDelegate OnDone)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { OnDone.ExecuteIfBound(); return 0; }
		const int32 T = Turn == INDEX_NONE ? FMath::Max(0, W->GetCurrentTurn() - 1) : Turn;
		if (XWC3EraBanner::IsDue(T))   // 时代横幅最先，关了再出大事卡、年报
		{
			XWC3EraBanner::Show(FSimpleDelegate::CreateLambda([T, OnDone]() { ShowCards(T, OnDone); }));
			return 1;
		}
		return ShowCards(T, OnDone);
	}
}

namespace XWC3EventImpl
{
	int32 ShowCards(int32 T, FSimpleDelegate OnDone)
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W) { OnDone.ExecuteIfBound(); return 0; }
		TArray<XWChronicle::FUrgentEvent> Us;
		XWChronicle::GetUrgentFor(*W, XWC3Court::YogCiv(), T, Us);
		Queue().Reset();
		for (const XWChronicle::FUrgentEvent& U : Us) { if (U.Entry) { FCard C; C.Card = U.Card; C.Entry = *U.Entry; Queue().Add(C); } }
		AddReveals(*W, T);
		Index() = 0;
		ReportYear() = XWCourtDay::GetCalendarOfTurn(*W, T).Year;
		Done() = OnDone;
		if (Queue().Num() == 0)
		{
			UE_LOG(LogXW, Display, TEXT("[XW.UI] no urgent events for turn %d"), T);
			const FSimpleDelegate D = Done(); Done().Unbind(); D.ExecuteIfBound();
			return 0;
		}
		Push();
		return Queue().Num();
	}
}

namespace XWC3EventCards
{
	using namespace XWC3EventImpl;

	void ShowOne(FName Card)
	{
		const FXWWorld* W0 = XWC3Court::World();
		if (W0 && (Card == TEXT("WonderCleared") || Card == TEXT("LeafFound")))   // 揭晓卡：取最近一年本国那一种（截图用）
		{
			for (int32 T = W0->GetCurrentTurn(); T >= 0; --T)
			{
				Queue().Reset();
				AddReveals(*W0, T);
				Queue().RemoveAll([Card](const FCard& C) { return C.Card != Card; });
				if (Queue().Num() == 0) { continue; }
				Queue().SetNum(1);
				Index() = 0;
				ReportYear() = XWCourtDay::GetCalendarOfTurn(*W0, T).Year;
				Done().Unbind();
				Push();
				return;
			}
			UE_LOG(LogXW, Display, TEXT("[XW.UI] no recent %s event (world events keep only the last turns)"), *Card.ToString());
			return;
		}
		const FXWWorld* W = XWC3Court::World();
		if (!W) { return; }
		for (int32 T = W->GetCurrentTurn(); T >= 0; --T)
		{
			TArray<XWChronicle::FUrgentEvent> Us;
			XWChronicle::GetUrgentFor(*W, XWC3Court::YogCiv(), T, Us);
			for (const XWChronicle::FUrgentEvent& U : Us)
			{
				if (U.Card != Card || !U.Entry) { continue; }
				Queue().Reset();
				FCard C; C.Card = U.Card; C.Entry = *U.Entry; Queue().Add(C);
				Index() = 0;
				ReportYear() = XWCourtDay::GetCalendarOfTurn(*W, T).Year;
				Done().Unbind();
				Push();
				return;
			}
		}
		if (Card == TEXT("WarOnUs"))   // 截图用：编年史里还没有，拼一条样例（别国对本国宣战）只拿来画卡，不写进世界
		{
			TArray<FCivilizationHandle> Civs;
			W->GetEntities().GetAllCivilizations(Civs);
			const FCivilizationHandle Me = XWC3Court::YogCiv();
			const FCivilizationHandle* Other = Civs.FindByPredicate([Me](FCivilizationHandle H) { return H != Me; });
			const FCivilization* OtherC = Other ? W->GetEntities().FindCivilization(*Other) : nullptr;
			const FCivilization* MeC = W->GetEntities().FindCivilization(Me);
			if (OtherC && MeC)
			{
				FCard C; C.Card = Card;
				C.Entry.Turn = W->GetCurrentTurn(); C.Entry.Kind = EChronicleKind::WarDeclared;
				C.Entry.Civ = *Other; C.Entry.OtherCiv = Me; C.Entry.SubjectName = OtherC->Name; C.Entry.OtherName = MeC->Name;
				Queue().Reset(); Queue().Add(C); Index() = 0;
				ReportYear() = XWCourtDay::GetCalendarOfTurn(*W, W->GetCurrentTurn()).Year;
				Done().Unbind();
				Push();
				UE_LOG(LogXW, Display, TEXT("[XW.UI] no chronicle entry for event card %s: showing a sample"), *Card.ToString());
				return;
			}
		}
		UE_LOG(LogXW, Display, TEXT("[XW.UI] no chronicle entry for event card %s"), *Card.ToString());
	}

	bool IsOpen() { return Open(); }
}
