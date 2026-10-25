// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWDiploPanel.h"

#include "UI/XWLens.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Vision/VisionTypes.h"
#include "World/Chronicle.h"
#include "World/Pacts.h"
#include "World/Network.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Observation.h"
#include "World/XWWorld.h"

#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	FLinearColor StateColor(uint8 State)
	{
		switch ((EDiplomaticState)State)
		{
		case EDiplomaticState::Guarded: return XWColors::Gold;
		case EDiplomaticState::War:     return XWColors::CinnabarHi;
		default:                        return XWColors::Paper;
		}
	}

	FString FirstChar(const FString& S) { return S.IsEmpty() ? FString(TEXT("?")) : S.Left(1); }

	/** 关系值一行：「它对我们 +12（中立）：和我议和 +10 · 代表团 +5」 */
	FString OpinionLine(const FXWWorld& World, const FString& Who, const FOpinionBreakdown& B)
	{
		TArray<FString> Parts;
		for (int32 I = 0; I < (int32)EOpinionSource::Num; ++I)
		{
			if (FMath::Abs(B.Contributions[I]) >= 0.5f) { Parts.Add(FString::Printf(TEXT("%s %+.0f"), GetOpinionSourceName((EOpinionSource)I), B.Contributions[I])); }
		}
		return XWText::Fmt(TEXT("DiploPanel.OpinionLine"), TEXT("Who"), FText::FromString(Who), TEXT("Total"), XWText::Signed(B.Total), TEXT("Level"), FText::FromString(XWDiplomacy::GetOpinionLevelName(World, B.Total)),
			TEXT("Parts"), FText::FromString(Parts.Num() > 0 ? XWText::Str(TEXT("Common.Colon")) + FString::Join(Parts, TEXT(" · ")) : FString()));
	}

	/** 外交指令做不了的原因写成人话（指令层只给代码和一句笼统的话） */
	FString DiploWhy(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target, const FCommandResult& R)
	{
		const FDiplomacyParams& P = World.DiplomacyParams;
		if (R.Code == TEXT("WrongState"))    { return XWText::Str(TEXT("DiploPanel.WhyWrongState")); }
		if (R.Code == TEXT("InTruce"))       { return XWText::Str(TEXT("DiploPanel.WhyInTruce")); }
		if (R.Code == TEXT("GuardTooShort")) { return XWText::Fmt(TEXT("DiploPanel.WhyGuardShort"), TEXT("Turns"), XWText::Int(P.GuardTurnsBeforeWar)); }
		if (R.Code == TEXT("NotUnlocked"))   { return XWText::Str(TEXT("DiploPanel.WhyNotUnlocked")); }
		if (R.Code == TEXT("NoOffer"))       { return XWText::Str(TEXT("DiploPanel.WhyNoOffer")); }
		if (R.Code == TEXT("FaithConflict")) { return XWText::Fmt(TEXT("DiploPanel.WhyFaithConflict"), TEXT("Line"), XWText::Num(P.FrictionGuardLine)); }
		if (R.Code == TEXT("FaithTooLow"))   { return XWText::Fmt(TEXT("DiploPanel.WhyFaithTooLow"), TEXT("Friction"), XWText::Num(XWDiplomacy::GetFaithFriction(World, Viewer, Target), 1), TEXT("Line"), XWText::Num(P.FrictionHolyWarLine)); }
		if (R.Code == TEXT("NotExplored"))   { return XWText::Str(TEXT("DiploPanel.WhyNotExplored")); }
		if (R.Code == TEXT("NoGold"))        { return XWText::Fmt(TEXT("DiploPanel.WhyNoGold"), TEXT("Gold"), XWText::Num(P.DelegationGold)); }
		if (R.Code == TEXT("AlreadySent"))   { return XWText::Str(TEXT("DiploPanel.WhyAlreadySent")); }
		if (R.Code == TEXT("NoKing"))        { return XWText::Str(TEXT("DiploPanel.WhyNoKing")); }
		return R.Text;
	}

	const FObservedCiv* FindOther(const FCivObservation& Obs, FCivilizationHandle Target)
	{
		return Obs.Others.FindByPredicate([Target](const FObservedCiv& O) { return O.Handle == Target; });
	}
}

FString FXWLeaderBarData::Signature() const
{
	FString S;
	for (const FXWLeaderEntry& E : Entries) { S += E.Tooltip + E.Initial + (E.bPending ? TEXT("!") : TEXT("")) + E.Border.ToString() + E.King.ToString(); }
	return S;
}

FString FXWDiploPanelData::Signature() const
{
	FString S = Title + Subtitle + LeaderLine + FString::Join(OpinionLines, TEXT("/")) + FString::Join(InfoLines, TEXT("/")) + FString::Join(Recent, TEXT("/")) + FString::Join(DealLines, TEXT("/"));
	for (const TArray<FXWDiploAction>* List : { &Actions, &PeaceAnswers, &DealAnswers })
	{
		for (const FXWDiploAction& A : *List) { S += A.Label + A.Why + (A.bEnabled ? TEXT("1") : TEXT("0")); }
	}
	return S;
}

void XWDiploPanel::BuildLeaderBar(const FXWWorld& World, FCivilizationHandle Viewer, FXWLeaderBarData& Out)
{
	Out = FXWLeaderBarData();
	if (!World.GetEntities().FindCivilization(Viewer)) { return; }
	Out.bValid = true;
	const FCivObservation Obs = XWObserve::ObserveCivilization(World, Viewer);
	for (const FObservedCiv& O : Obs.Others)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(O.Handle);
		if (!C) { continue; }
		FXWLeaderEntry E;
		E.Civ = O.Handle;
		E.King = World.GetKingOf(O.Handle);
		const FPerson* King = World.GetEntities().FindPerson(E.King);
		E.Initial = FirstChar(King ? King->Name : C->Name);
		E.Color = XWLens::GodColor(World.FindGodOf(O.Handle));
		E.Border = StateColor(O.State);
		FDealOffer PendingOffer;
		E.bPending = O.bTheyOfferPeace || XWDiplomacy::FindDealOffer(World, O.Handle, Viewer, PendingOffer);
		E.Tooltip = XWText::Fmt(TEXT("DiploPanel.Tooltip"), TEXT("Civ"), FText::FromString(C->Name), TEXT("King"), FText::FromString(King ? King->Name : XWText::Str(TEXT("DiploPanel.KingVacant"))), TEXT("State"), FText::FromString(GetDiplomaticStateName((EDiplomaticState)O.State)),
			TEXT("Opinion"), XWText::Signed(O.MyOpinion.Total), TEXT("Level"), FText::FromString(XWDiplomacy::GetOpinionLevelName(World, O.MyOpinion.Total)), TEXT("Pending"), FText::FromString(E.bPending ? TEXT(" · ") + XWText::Str(TEXT("DiploPanel.PendingOffer")) : FString()));
		Out.Entries.Add(MoveTemp(E));
	}
}

FXWCommand XWDiploPanel::MakeCommand(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target, const FXWDiploAction& Action)
{
	FXWCommand C;
	C.Verb = Action.Verb;
	C.Issuer = World.GetKingOf(Viewer);
	C.Source = ECommandSource::Player;
	C.TargetCiv = Target;
	C.bFlag = Action.bFlag;
	return C;
}

void XWDiploPanel::Build(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target, FXWDiploPanelData& Out)
{
	Out = FXWDiploPanelData();
	const FCivilization* Them = World.GetEntities().FindCivilization(Target);
	if (!Them || !World.GetEntities().FindCivilization(Viewer)) { return; }
	const FCivObservation Obs = XWObserve::ObserveCivilization(World, Viewer);
	const FObservedCiv* O = FindOther(Obs, Target);
	const FDiplomacyParams& P = World.DiplomacyParams;
	Out.bValid = true;
	Out.Civ = Target;
	Out.King = World.GetKingOf(Target);
	const FPerson* King = World.GetEntities().FindPerson(Out.King);
	const FGod* God = World.GetGods().Find(World.FindGodOf(Target));
	const uint8 State = (uint8)XWRelations::GetState(World, Viewer, Target);
	Out.Initial = FirstChar(King ? King->Name : Them->Name);
	Out.Color = XWLens::GodColor(World.FindGodOf(Target));
	Out.Border = StateColor(State);
	Out.Title = Them->Name;
	FString Truce;
	if (O && O->TruceUntil != INDEX_NONE) { Truce = TEXT(" · ") + XWText::Fmt(TEXT("DiploPanel.Truce"), TEXT("Turns"), XWText::Int(FMath::Max(0, O->TruceUntil - World.GetCurrentTurn()))); }
	Out.Subtitle = XWText::Fmt(TEXT("DiploPanel.Subtitle"), TEXT("King"), FText::FromString(King ? King->Name : XWText::Str(TEXT("DiploPanel.Vacant"))), TEXT("God"), FText::FromString(God ? God->Name : XWText::Str(TEXT("DiploPanel.NoGod"))), TEXT("State"), FText::FromString(GetDiplomaticStateName((EDiplomaticState)State)), TEXT("Truce"), FText::FromString(Truce));

	// 关系值、情报
	Out.OpinionLines.Add(OpinionLine(World, XWText::Str(TEXT("DiploPanel.TheyToUs")), XWDiplomacy::ComputeOpinion(World, Target, Viewer)));
	Out.OpinionLines.Add(OpinionLine(World, XWText::Str(TEXT("DiploPanel.UsToThem")), XWDiplomacy::ComputeOpinion(World, Viewer, Target)));
	Out.InfoLines.Add(XWText::Fmt(TEXT("DiploPanel.Intel"), TEXT("Level"), FText::FromString(GetIntelLayerName(XWDiplomacy::GetIntelLevel(World, Viewer, Target)))));
	Out.InfoLines.Add(XWText::Fmt(TEXT("DiploPanel.Friction"),
		TEXT("Ours"), XWText::Num(XWDiplomacy::GetFaithFriction(World, Viewer, Target), 1), TEXT("Theirs"), XWText::Num(XWDiplomacy::GetFaithFriction(World, Target, Viewer), 1), TEXT("Guard"), XWText::Num(P.FrictionGuardLine), TEXT("Holy"), XWText::Num(P.FrictionHolyWarLine)));
	if (O)
	{
		Out.InfoLines.Add(XWText::Fmt(TEXT("DiploPanel.Delegations"), TEXT("Sent"), FText::FromString(O->bDelegationSent ? XWText::Str(TEXT("DiploPanel.Sent")) : XWText::Str(TEXT("DiploPanel.NotSent"))), TEXT("Received"), FText::FromString(O->bDelegationReceived ? XWText::Str(TEXT("DiploPanel.Sent")) : XWText::Str(TEXT("DiploPanel.NotSent"))), TEXT("Route"), FText::FromString(O->bTradeRoute ? XWText::Str(TEXT("DiploPanel.Has")) : XWText::Str(TEXT("DiploPanel.HasNot")))));
	}

	// 盟约（第一版落地 L7a，最小一行，L9a 重做）：同盟、宗藩、禁运、互市、借贷、施压进到哪一段
	{
		TArray<FString> Pacts;
		if (XWPacts::AreAllies(World, Viewer, Target)) { Pacts.Add(XWText::Str(TEXT("DiploPanel.PactAlly"))); }
		if (XWPacts::GetSuzerain(World, Target) == Viewer) { Pacts.Add(XWText::Str(TEXT("DiploPanel.PactOurVassal"))); }
		if (XWPacts::GetSuzerain(World, Viewer) == Target) { Pacts.Add(XWText::Str(TEXT("DiploPanel.PactOurSuzerain"))); }
		if (XWPacts::IsEmbargoed(World, Viewer, Target)) { Pacts.Add(XWText::Str(TEXT("DiploPanel.PactEmbargo"))); }
		if (XWNetwork::GetCount(World, FNetNode::Of(Viewer), FNetNode::Of(Target), TEXT("PactMarket")) > World.GetCurrentTurn()) { Pacts.Add(XWText::Str(TEXT("DiploPanel.PactMarket"))); }
		if (const int32 Owed = XWNetwork::GetCount(World, FNetNode::Of(Viewer), FNetNode::Of(Target), TEXT("LoanOwed")); Owed > 0) { Pacts.Add(XWText::Fmt(TEXT("DiploPanel.PactLoan"), TEXT("Gold"), XWText::Int(Owed))); }
		if (const FPressurePlay* Play = XWPacts::FindActivePlay(World, Viewer, Target))
		{
			const FString Demand = XWText::Str(*(FString(TEXT("Pressure.Demand.")) + GetPressureDemandId((EPressureDemand)Play->Demand)));
			const FString Stage = XWText::Str(*(FString(TEXT("Pressure.Stage.")) + FString::FromInt(Play->Stage)));
			Pacts.Add(XWText::Fmt(TEXT("DiploPanel.PactPressure"), TEXT("Demand"), FText::FromString(Demand), TEXT("Stage"), FText::FromString(Stage)));
		}
		if (Pacts.Num() > 0) { Out.InfoLines.Add(XWText::Fmt(TEXT("DiploPanel.Pacts"), TEXT("Items"), FText::FromString(FString::Join(Pacts, *XWText::Str(TEXT("Common.ListSep")))))); }
	}

	// 最近的事：编年史里两国之间的
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
	for (int32 I = Entries.Num() - 1; I >= 0 && Out.Recent.Num() < 5; --I)
	{
		const FChronicleEntry& E = Entries[I];
		if ((E.Civ == Target && E.OtherCiv == Viewer) || (E.Civ == Viewer && E.OtherCiv == Target))
		{
			Out.Recent.Add(XWText::Fmt(TEXT("DiploPanel.RecentEvent"), TEXT("Turn"), XWText::Int(E.Turn), TEXT("Event"), FText::FromString(XWChronicle::Describe(E))));
		}
	}

	// 外交指令：关系不对的不列，其余问指令层，三种宣战先确认
	auto Add = [&](TArray<FXWDiploAction>& List, ECommandVerb Verb, const FString& Label, bool bFlag, bool bHideWrongState, const FString& Confirm)
	{
		FXWDiploAction A;
		A.Verb = Verb;
		A.bFlag = bFlag;
		A.Label = Label;
		A.ConfirmText = Confirm;
		const FCommandResult R = XWCommand::Check(World, MakeCommand(World, Viewer, Target, A));
		if (!R.bOk && bHideWrongState && (R.Code == TEXT("WrongState") || R.Code == TEXT("NoOffer"))) { return; }
		A.bEnabled = R.bOk;
		A.Why = R.bOk ? FString() : DiploWhy(World, Viewer, Target, R);
		List.Add(MoveTemp(A));
	};
	auto WarText = [&](const FString& Kind, float Weariness, float PerTurn, float OnUs, float OnOthers)
	{
		return XWText::Fmt(TEXT("DiploPanel.WarConfirm"),
			TEXT("Civ"), FText::FromString(Them->Name), TEXT("Kind"), FText::FromString(Kind), TEXT("Weariness"), XWText::Num(Weariness, 1), TEXT("PerTurn"), XWText::Num(PerTurn, 2), TEXT("OnUs"), XWText::Num(OnUs), TEXT("OnOthers"), XWText::Num(OnOthers));
	};
	Add(Out.Actions, ECommandVerb::Guard, XWText::Str(TEXT("DiploPanel.Guard")), false, true, FString());
	Add(Out.Actions, ECommandVerb::LiftGuard, XWText::Str(TEXT("DiploPanel.LiftGuard")), false, true, FString());
	Add(Out.Actions, ECommandVerb::FormalWar, XWText::Str(TEXT("DiploPanel.FormalWar")), false, true, WarText(XWText::Str(TEXT("DiploPanel.FormalWar")), P.WearinessDespairFormalWar, P.WearinessDespairPerWarTurn, P.OpinionWarOnUsFormal, P.OpinionWarOnOthersFormal));
	Add(Out.Actions, ECommandVerb::SurpriseWar, XWText::Str(TEXT("DiploPanel.SurpriseWar")), false, true, WarText(XWText::Str(TEXT("DiploPanel.SurpriseWar")), P.WearinessDespairSurpriseWar, P.WearinessDespairPerWarTurn, P.OpinionWarOnUsSurprise, P.OpinionWarOnOthersSurprise));
	Add(Out.Actions, ECommandVerb::HolyWar, XWText::Str(TEXT("DiploPanel.HolyWar")), false, true, WarText(XWText::Str(TEXT("DiploPanel.DeclareHolyWar")), P.WearinessDespairFormalWar * P.HolyWarWearinessScale, P.WearinessDespairPerWarTurn * P.HolyWarWearinessScale, P.OpinionWarOnUsHoly, P.OpinionWarOnOthersHoly));
	Add(Out.Actions, ECommandVerb::ProposePeace, XWText::Str(TEXT("DiploPanel.ProposePeace")), false, true, FString());
	Add(Out.Actions, ECommandVerb::SendDelegation, XWText::Str(TEXT("DiploPanel.SendDelegation")), false, true, FString());
	{
		// 交易、索要：开谈判桌（E-4d）。没有商路的灰着；索要还要关系值到敌视
		const bool bRoute = XWDiplomacy::HasTradeRouteBetween(World, Viewer, Target);
		FXWDiploAction Deal;
		Deal.Verb = ECommandVerb::ProposeDeal;
		Deal.Label = XWText::Str(TEXT("DiploPanel.Deal"));
		Deal.bEnabled = bRoute;
		Deal.Why = bRoute ? FString() : XWText::Str(TEXT("DiploPanel.NoRoute"));
		Out.Actions.Add(Deal);
		FXWDiploAction Demand = Deal;
		Demand.Label = XWText::Str(TEXT("DiploPanel.Demand"));
		Demand.bFlag = true;
		const float Opinion = XWDiplomacy::GetOpinion(World, Viewer, Target);
		Demand.bEnabled = bRoute && Opinion <= P.OpinionHostileLine;
		Demand.Why = !bRoute ? Deal.Why : Demand.bEnabled ? FString() : XWText::Fmt(TEXT("DiploPanel.WhyDemand"), TEXT("Opinion"), XWText::Num(Opinion), TEXT("Line"), XWText::Num(P.OpinionHostileLine));
		Out.Actions.Add(Demand);
	}

	// 它的议和提议
	if (O && O->bTheyOfferPeace)
	{
		Add(Out.PeaceAnswers, ECommandVerb::AcceptPeace, XWText::Str(TEXT("DiploPanel.AcceptPeace")), false, false, FString());
		Add(Out.PeaceAnswers, ECommandVerb::RejectPeace, XWText::Str(TEXT("DiploPanel.RejectPeace")), false, false, FString());
	}

	// 它的交易提议：清单与我的估价
	FDealOffer TheirOffer;   // 提议是文书（L7a-1）
	if (XWDiplomacy::FindDealOffer(World, Target, Viewer, TheirOffer))
	{
		TArray<FString> G, W;
		for (const FDealItem& D : TheirOffer.Gives) { G.Add(XWDiplomacy::DescribeDealItem(World, D)); }
		for (const FDealItem& D : TheirOffer.Wants) { W.Add(XWDiplomacy::DescribeDealItem(World, D)); }
		Out.DealLines.Add(XWText::Fmt(TheirOffer.bDemand ? TEXT("DiploPanel.OfferDemand") : TEXT("DiploPanel.OfferDeal"), TEXT("Turn"), XWText::Int(TheirOffer.Turn)));
		if (!TheirOffer.bDemand) { Out.DealLines.Add(XWText::Fmt(TEXT("DiploPanel.TheyGive"), TEXT("Items"), FText::FromString(G.Num() > 0 ? FString::Join(G, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("DiploPanel.NoItems"))))); }
		Out.DealLines.Add(XWText::Fmt(TEXT("DiploPanel.TheyWant"), TEXT("Items"), FText::FromString(W.Num() > 0 ? FString::Join(W, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("DiploPanel.NoItems")))));
		const FDealValuation V = XWDiplomacy::EvaluateDeal(World, Viewer, Target, TheirOffer.Gives, TheirOffer.Wants, false);
		Out.DealLines.Add(XWText::Fmt(V.Received >= V.Given ? TEXT("DiploPanel.ValueGain") : TEXT("DiploPanel.ValueLoss"), TEXT("Received"), XWText::Num(V.Received), TEXT("Given"), XWText::Num(V.Given), TEXT("Diff"), XWText::Num(FMath::Abs(V.Received - V.Given))));
		FXWDiploAction Look;   // 在谈判桌上看、答（E-4d）
		Look.Verb = ECommandVerb::AnswerDeal;
		Look.Label = XWText::Str(TEXT("DiploPanel.ViewDeal"));
		Look.bEnabled = true;
		Out.DealAnswers.Add(Look);
	}
}

FString XWDiploPanel::Describe(const FXWDiploPanelData& D)
{
	FString S = D.Title + TEXT(" | ") + D.Subtitle;
	if (!D.LeaderLine.IsEmpty()) { S += TEXT("\nthey say: ") + D.LeaderLine; }
	for (const FString& L : D.OpinionLines) { S += TEXT("\n") + L; }
	for (const FString& L : D.InfoLines) { S += TEXT("\n") + L; }
	for (const FString& L : D.Recent) { S += TEXT("\nrecent: ") + L; }
	auto List = [&S](const TCHAR* Title, const TArray<FXWDiploAction>& Actions, int32 Base)
	{
		for (int32 I = 0; I < Actions.Num(); ++I)
		{
			const FXWDiploAction& A = Actions[I];
			S += FString::Printf(TEXT("\n%s (%d) %s%s%s"), Title, Base + I, *A.Label, A.bEnabled ? TEXT(" | on") : *(TEXT(" | off: ") + A.Why), A.ConfirmText.IsEmpty() ? TEXT("") : TEXT(" | confirm first"));
		}
	};
	List(TEXT("button"), D.Actions, 0);
	List(TEXT("peace"), D.PeaceAnswers, 100);
	for (const FString& L : D.DealLines) { S += TEXT("\ndeal: ") + L; }
	List(TEXT("deal"), D.DealAnswers, 200);
	return S;
}

// ---------------------------------------------------------------------------
// 头像
// ---------------------------------------------------------------------------

TSharedRef<SWidget> XWMakePortrait(float Size, FPersonHandle King, const FString& Initial, const FLinearColor& Color, const FLinearColor& Border,
	TFunction<const FSlateBrush*(FPersonHandle)> PortraitGetter, bool bPending)
{
	auto Brush = [PortraitGetter, King]() -> const FSlateBrush* { return PortraitGetter ? PortraitGetter(King) : nullptr; };
	return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
	[
		SNew(SBorder)
		.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
		.BorderBackgroundColor(Border)
		.Padding(2.0f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder)   // 占位：主神色底 + 首字（头像拍好之前 / 拍不出来时）
				.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel))
				.BorderBackgroundColor(Color)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.Visibility_Lambda([Brush]() { return Brush() ? EVisibility::Collapsed : EVisibility::Visible; })
				[
					SNew(STextBlock).Text(FText::FromString(Initial)).Font(FXWStyle::Font(Size >= 80.0f ? EXWFontSize::Display : EXWFontSize::Title, true)).ColorAndOpacity(XWColors::Paper)
				]
			]
			+ SOverlay::Slot()
			[
				SNew(SImage)
				.Image_Lambda([Brush]() { return Brush(); })
				.Visibility_Lambda([Brush]() { return Brush() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
			[
				SNew(SBox).WidthOverride(10.0f).HeightOverride(10.0f).Visibility(bPending ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				[
					SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).BorderBackgroundColor(XWColors::CinnabarHi)
				]
			]
		]
	];
}

// ---------------------------------------------------------------------------
// 领袖条
// ---------------------------------------------------------------------------

void SXWLeaderBar::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	PortraitGetter = InArgs._PortraitGetter;
	OnClick = InArgs._OnClick;
	ChildSlot [ SAssignNew(Row, SHorizontalBox) ];
	Rebuild();
}

void SXWLeaderBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWLeaderBarData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

void SXWLeaderBar::Rebuild()
{
	if (!Row.IsValid()) { return; }
	Row->ClearChildren();
	const FXWLeaderBarData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	for (const FXWLeaderEntry& E : D->Entries)
	{
		const FCivilizationHandle Civ = E.Civ;
		Row->AddSlot().AutoWidth().Padding(4.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonStyle(FCoreStyle::Get(), "NoBorder")
			.ToolTipText(FText::FromString(E.Tooltip))
			.OnClicked_Lambda([this, Civ]() { OnClick.ExecuteIfBound(Civ); return FReply::Handled(); })
			[
				XWMakePortrait(52.0f, E.King, E.Initial, E.Color, E.Border, PortraitGetter, E.bPending)
			]
		];
	}
}

// ---------------------------------------------------------------------------
// 外交面板
// ---------------------------------------------------------------------------

void SXWDiploPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	PortraitGetter = InArgs._PortraitGetter;
	OnClose = InArgs._OnClose;
	OnAction = InArgs._OnAction;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(20.0f, 14.0f))
			[
				SNew(SBox).WidthOverride(900.0f).MaxDesiredHeight(680.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("DiploPanel.Close"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
					]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 16.0f, 0.0f)
						[
							SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Left, SVerticalBox) ]
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).WidthOverride(320.0f)
							[
								SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Right, SVerticalBox) ]
							]
						]
					]
				]
			]
		]
	];
	Rebuild();
}

void SXWDiploPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWDiploPanelData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWDiploPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWDiploPanel::Rebuild()
{
	if (!Left.IsValid() || !Right.IsValid()) { return; }
	Left->ClearChildren();
	Right->ClearChildren();
	const FXWDiploPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	auto Line = [](TSharedPtr<SVerticalBox>& Box, const FString& Text, const FLinearColor& Color, bool bBold = false)
	{
		Box->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(EXWFontSize::Caption, bBold)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	auto Section = [](TSharedPtr<SVerticalBox>& Box, const FText& Title)
	{
		Box->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock).Text(Title).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Gold)
		];
	};

	// 左：头像、名字、关系
	Left->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			XWMakePortrait(128.0f, D->King, D->Initial, D->Color, D->Border, PortraitGetter)
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(14.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::FromString(D->Title)).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(XWColors::GoldHi)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(D->Subtitle)).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(D->Border).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(D->LeaderLine.IsEmpty() ? FString() : XWText::Fmt(TEXT("DiploPanel.LeaderQuote"), TEXT("Line"), FText::FromString(D->LeaderLine)))).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(XWColors::Gold).AutoWrapText(true)
			]
		]
	];
	Section(Left, XWText::Get(TEXT("DiploPanel.Opinion")));
	for (const FString& L : D->OpinionLines) { Line(Left, L, XWColors::Paper); }
	for (const FString& L : D->InfoLines) { Line(Left, L, XWColors::PaperDim); }
	Section(Left, XWText::Get(TEXT("DiploPanel.Recent")));
	if (D->Recent.Num() == 0) { Line(Left, XWText::Str(TEXT("DiploPanel.NoRecent")), XWColors::PaperDim); }
	for (const FString& L : D->Recent) { Line(Left, L, XWColors::Paper); }

	// 右：按钮
	auto Buttons = [this, &Line](TSharedPtr<SVerticalBox>& Box, const TArray<FXWDiploAction>& List, int32 Base)
	{
		for (int32 I = 0; I < List.Num(); ++I)
		{
			const FXWDiploAction& A = List[I];
			const int32 Index = Base + I;
			Box->AddSlot().AutoHeight().Padding(0.0f, 3.0f).HAlign(HAlign_Left)
			[
				SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(FText::FromString(A.Label)).IsEnabled(A.bEnabled).DisabledReason(FText::FromString(A.Why))
				.OnClicked_Lambda([this, Index]() { OnAction.ExecuteIfBound(Index); })
			];
			if (!A.Why.IsEmpty()) { Line(Box, A.Why, XWColors::PaperDim); }
		}
	};
	Section(Right, XWText::Get(TEXT("DiploPanel.Orders")));
	Buttons(Right, D->Actions, 0);
	if (D->PeaceAnswers.Num() > 0)
	{
		Section(Right, XWText::Get(TEXT("DiploPanel.PeaceOffer")));
		Buttons(Right, D->PeaceAnswers, 100);
	}
	if (D->DealLines.Num() > 0)
	{
		Section(Right, XWText::Get(TEXT("DiploPanel.DealOffer")));
		for (const FString& L : D->DealLines) { Line(Right, L, XWColors::Paper); }
		Buttons(Right, D->DealAnswers, 200);
	}
}

