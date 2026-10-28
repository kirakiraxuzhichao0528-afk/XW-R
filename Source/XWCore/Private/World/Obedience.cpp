// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Obedience.h"

#include "Algo/StableSort.h"
#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"
#include "World/Authority.h"
#include "World/Network.h"
#include "World/Commands.h"
#include "World/Governor.h"
#include "World/Regime.h"
#include "World/WorldEvents.h"
#include "World/Items.h"
#include "World/ResourceTypes.h"
#include "World/Tastes.h"
#include "World/XWWorld.h"

const TCHAR* GetBargainTermId(EBargainTerm Term)
{
	switch (Term)
	{
	case EBargainTerm::Reward:    return TEXT("Reward");
	case EBargainTerm::Companion: return TEXT("Companion");
	case EBargainTerm::Favor:     return TEXT("Favor");
	case EBargainTerm::Promise:   return TEXT("Promise");
	case EBargainTerm::Gift:      return TEXT("Gift");
	case EBargainTerm::Spare:     return TEXT("Spare");
	default:                      return TEXT("?");
	}
}

namespace XWObedience
{
namespace
{
	const TCHAR* DefFile = TEXT("Obedience.csv");

	TMap<ECommandVerb, float>& Dangers()
	{
		static TMap<ECommandVerb, float> Map;
		return Map;
	}

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Verb"), TEXT("Danger") };
		FXWCsvTable T;
		TMap<ECommandVerb, float> Out;
		if (!XWData::LoadCsv(DefFile, Required, T, OutErrors)) { Dangers().Reset(); return; }
		const int32 VerbCol = T.FindColumn(TEXT("Verb")), DangerCol = T.FindColumn(TEXT("Danger"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			ECommandVerb Verb;
			if (!XWData::FindEnumByName(T.Get(Row, VerbCol).TrimStartAndEnd(), &GetCommandVerbId, Verb)) { OutErrors.Add(T.Where(Row, TEXT("Verb")) + TEXT(" unknown command verb")); continue; }
			float Danger = 0.0f;
			if (!XWData::ParseFloat(T, Row, DangerCol, Danger, OutErrors)) { continue; }
			if (Out.Contains(Verb)) { OutErrors.Add(T.Where(Row, TEXT("Verb")) + TEXT(" duplicate")); continue; }
			Out.Add(Verb, Danger);
		}
		Dangers() = MoveTemp(Out);
	}

	FXWDataTableRegistrar GObedienceTable(TEXT("Obedience"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	/** 讨价还价条件的偏好：每种条件看哪个性格系数（`BargainTerms.csv`，表序是同分时的先后） */
	TArray<TPair<EBargainTerm, EPersonalityTrait>>& TermTable()
	{
		static TArray<TPair<EBargainTerm, EPersonalityTrait>> List;
		return List;
	}

	void LoadTerms(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Trait") };
		FXWCsvTable T;
		TArray<TPair<EBargainTerm, EPersonalityTrait>> Out;
		if (!XWData::LoadCsv(TEXT("BargainTerms.csv"), Required, T, OutErrors)) { TermTable().Reset(); return; }
		const int32 IdCol = T.FindColumn(TEXT("Id")), TraitCol = T.FindColumn(TEXT("Trait"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			EBargainTerm Term;
			EPersonalityTrait Trait;
			if (!XWData::FindEnumByName(T.Get(Row, IdCol).TrimStartAndEnd(), &GetBargainTermId, Term)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" unknown bargain term")); continue; }
			if (!XWData::FindEnumByName(T.Get(Row, TraitCol).TrimStartAndEnd(), &GetPersonalityTraitId, Trait)) { OutErrors.Add(T.Where(Row, TEXT("Trait")) + TEXT(" unknown personality trait")); continue; }
			Out.Add({ Term, Trait });
		}
		TermTable() = MoveTemp(Out);
	}

	FXWDataTableRegistrar GBargainTable(TEXT("BargainTerms"), [](TArray<FString>& OutErrors) { LoadTerms(OutErrors); });

	/** 他在乎、又在身边（地图上挨着一格，或同一座城里）能一起去的本国人：好感最高的，同分取先登记的 */
	FPersonHandle FindCompanion(const FXWWorld& World, FPersonHandle Actor, const FPerson& P)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Actor));
		if (!Book) { return FPersonHandle(); }
		const FCityHandle MyCity = World.GetCities().GetCityOf(Actor);
		FPersonHandle Best;
		float BestAffection = -1.0f;
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FPersonHandle H = Tie.Target.AsPerson();
			const FPerson* O = World.GetEntities().FindPerson(H);
			if (!O || O->IsMonster() || O->bProtagonist || O->Civilization != P.Civilization || !O->IsStanding()) { continue; }
			const float Affection = Tie.Get(TEXT("Affection"));
			const bool bCherished = Affection >= XWParams::Get<FObedienceParams>().CompanionAffection || Tie.HasLabel(TEXT("Lover")) || Tie.HasLabel(TEXT("BestFriend")) || Tie.HasLabel(TEXT("Friend"));
			if (!bCherished) { continue; }
			const bool bNear = MyCity.IsSet() ? World.GetCities().GetCityOf(H) == MyCity
				: (O->IsOnMap() && P.IsOnMap() && World.GetGrid().GetDistance(O->TileIndex, P.TileIndex) <= 1);
			if (!bNear) { continue; }
			if (Affection > BestAffection || (Affection == BestAffection && H.Index < Best.Index)) { Best = H; BestAffection = Affection; }
		}
		return Best;
	}

	FCivilization* CivOfActor(FXWWorld& World, FPersonHandle Actor)
	{
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		return P ? World.GetEntities().FindCivilization(P->Civilization) : nullptr;
	}

	const FObedienceParams& Params() { return XWParams::Get<FObedienceParams>(); }

	/** 要一件东西（补完 C3b-2）：王能送他的东西里补得最多的一件 —— 最爱或补上需求的补 GiftLoveCovers，喜欢的补 GiftLikeCovers；
	 *  无所谓、讨厌的不要；王就是他本人、没有王时不开这一条。同样多取好感高的（GetGiftOptions 已按好感排好） */
	bool PickGift(const FXWWorld& World, FPersonHandle Actor, const FPerson& P, FBargainTerm& Out)
	{
		const FPersonHandle Ruler = World.GetRulerOf(P.Civilization);
		if (!Ruler.IsSet() || Ruler == Actor) { return false; }
		TArray<FGiftOption> Options;
		XWTastes::GetGiftOptions(World, Ruler, Actor, Options);
		float Best = 0.0f;
		for (const FGiftOption& O : Options)
		{
			const float Covers = (O.bFillsNeed || O.Tier == ETasteTier::Love) ? Params().GiftLoveCovers
				: O.Tier == ETasteTier::Like ? Params().GiftLikeCovers : 0.0f;
			if (Covers <= Best) { continue; }
			Best = Covers;
			Out.Covers = Covers;
			Out.Luxury = O.Luxury;
			Out.Item = O.Item;
		}
		return Best > 0.0f;
	}
}

float GetDanger(ECommandVerb Verb)
{
	const float* Danger = Dangers().Find(Verb);
	return Danger ? *Danger : -1.0f;
}

namespace
{
	TArray<FObedienceVeto>& Vetoes() { static TArray<FObedienceVeto> List; return List; }

	/** 这个人的家在哪座城（在城里 = 那座城，在地图上 = 出发的城） */
	FCityHandle HomeOf(const FXWWorld& World, FPersonHandle H)
	{
		const FCityHandle In = World.GetCities().GetCityOf(H);
		if (In.IsSet()) { return In; }
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->FromCity : FCityHandle();
	}
}

void AddVeto(FObedienceVeto Veto)
{
	if (Veto) { Vetoes().AddUnique(Veto); }
}

FObedienceVerdict Judge(const FXWWorld& World, FPersonHandle Actor, ECommandVerb Verb, float DangerOverride, FPersonHandle HarmTarget)
{
	FObedienceVerdict V;
	V.Danger = DangerOverride >= 0.0f ? DangerOverride : GetDanger(Verb);
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	if (V.Danger < 0.0f || !P || P->bProtagonist || P->IsMonster() || !P->Civilization.IsSet()) { V.Danger = FMath::Max(0.0f, V.Danger); return V; }   // L8c5 起别国的人一样

	const FObedienceParams& Pa = Params();
	const FCivilizationHandle Civ = P->Civilization;
	const bool bCherished = HarmTarget.IsSet() && XWNetwork::Cares(World, Actor, HarmTarget, Pa.CherishedAffection);
	// 主角城里的人：直接指挥，只判危险的大事（L3d-4）
	const FCityHandle Home = HomeOf(World, Actor);
	const bool bHeroCity = Home.IsSet() && Home == HomeOf(World, World.GetProtagonist());
	if (bHeroCity && V.Danger < Pa.HeroCityDanger && !bCherished) { return V; }

	for (FObedienceVeto Veto : Vetoes())   // 一律抗旨（派系反扑，L3d-5）
	{
		const FName Why = Veto(World, Actor);
		if (Why.IsNone()) { continue; }
		V.Score = Pa.DelayLine - 1.0f;
		V.Answer = EObedience::Refuse;
		V.Reason = Why;
		V.Text = XWText::Fmt(TEXT("Obedience.Refuse"), TEXT("Name"), FText::FromString(P->Name), TEXT("Reason"), XWText::Get(*(FString(TEXT("Obedience.Reason.")) + Why.ToString())));
		return V;
	}
	const FWillParts Parts = XWAuthority::GetWillParts(World, Actor, Civ);
	float Base = Parts.Sum();
	if (Base > 0.0f) { Base *= XWPersonality::GetTrait(P->Personality, EPersonalityTrait::Deference); }   // 顺从只乘正的部分
	if (const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(Actor)); City && XWGovernor::GetGovernor(World, *City) == Actor)
	{
		Base += Pa.CentralizationWill * (XWRegime::GetCentralization(World, Civ) - 0.5f);   // 城主：集权高更肯听
	}
	if (Verb == ECommandVerb::IssueEdict)   // 个人目标（L8c6-7）：往上爬的抢着接，护家的不想出远门
	{
		if (XWNetwork::HasLabelAny(World, FNetNode::Of(Actor), TEXT("AimRise"))) { Base += Pa.GoalRiseWill; }
		if (XWNetwork::HasLabelAny(World, FNetNode::Of(Actor), TEXT("AimFamily"))) { V.Danger += Pa.GoalFamilyDanger; }
	}
	V.Score = Base - V.Danger - (bCherished ? Pa.CherishedPenalty : 0.0f);
	if (bCherished) { V.Cherished = HarmTarget; }
	if (bHeroCity) { V.Answer = V.Score >= Pa.HeroCityDelayLine ? EObedience::Obey : EObedience::Delay; }
	else { V.Answer = V.Score >= Pa.ObeyLine ? EObedience::Obey : V.Score >= Pa.BargainLine ? EObedience::Bargain : V.Score >= Pa.DelayLine ? EObedience::Delay : EObedience::Refuse; }
	if (V.Answer == EObedience::Obey) { return V; }

	// 理由：为了在乎的人 → 太危险（本来够、是危险度拖下来的）→ 拖后腿最多的那一项
	if (bCherished && Base - V.Danger >= Pa.ObeyLine) { V.Reason = TEXT("Cherished"); }
	else if (Base >= Pa.ObeyLine) { V.Reason = TEXT("TooDangerous"); }
	else
	{
		const TPair<FName, float> Drags[] = {
			{ TEXT("Resentful"), -Parts.Hate },
			{ TEXT("Illegitimate"), Parts.Legitimacy },
			{ TEXT("Disloyal"), Parts.Loyalty },
			{ TEXT("NoFaith"), Parts.Faith },
			{ TEXT("ChurchForbids"), Parts.Church },   // 教会不许（L8c6-9）
			{ TEXT("Unpaid"), -Parts.Arrears } };
		V.Reason = TEXT("Ungrateful");   // 都不拖后腿：王给他的恩不够
		float Worst = 0.0f;
		for (const TPair<FName, float>& D : Drags) { if (D.Value < Worst) { Worst = D.Value; V.Reason = D.Key; } }
	}
	const FText Reason = XWText::Get(*(FString(TEXT("Obedience.Reason.")) + V.Reason.ToString()));
	V.Text = XWText::Fmt(V.Answer == EObedience::Refuse ? TEXT("Obedience.Refuse") : TEXT("Obedience.Delay"),
		TEXT("Name"), FText::FromString(P->Name), TEXT("Reason"), Reason);
	return V;
}

FPersonHandle GetLordOf(const FXWWorld& World, FPersonHandle Actor)
{
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	if (!P || !P->Civilization.IsSet()) { return FPersonHandle(); }
	return World.IsPlayerControlled(P->Civilization) ? World.GetProtagonist() : World.GetRulerOf(P->Civilization);
}

bool IsJudged(const FXWWorld& World, const FXWCommand& C)
{
	if (C.Source == ECommandSource::Player) { return true; }
	if (C.Source != ECommandSource::Rule && C.Source != ECommandSource::Model) { return false; }
	const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
	if (!Issuer || Issuer->bProtagonist || !Issuer->Civilization.IsSet() || World.GetRulerOf(Issuer->Civilization) != C.Issuer) { return false; }
	return C.Actor.IsSet() && C.Actor != C.Issuer;   // 别国的王派本国别的人（L8c5）
}

namespace { FBargainAnswerer& Answerer() { static FBargainAnswerer A = nullptr; return A; } }

void SetBargainAnswerer(FBargainAnswerer A) { Answerer() = A; }

bool AnswerByRule(const FXWWorld& World, FPersonHandle Actor, const FXWCommand& Command, const TArray<FBargainTerm>& Terms)
{
	if (!CanPay(World, Actor, Terms) || !CanStillGive(World, Actor, Terms)) { return false; }
	return Answerer() && Answerer()(World, Command.Issuer, Actor, Command, Terms);
}

void NoteDisobeyed(FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict)
{
	const FPersonHandle Protagonist = GetLordOf(World, Actor);   // 他的王（犹格文明是主角，L8c5）
	if (!Protagonist.IsSet() || Verdict.Answer == EObedience::Obey) { return; }
	const FObedienceParams& Pa = Params();
	FRelationWriteOptions Options;
	Options.Reason = TEXT("Disobeyed");
	XWNetwork::Add(World, FNetNode::Of(Protagonist), TEXT("Trust"), FNetNode::Of(Actor),
		-(Verdict.Answer == EObedience::Refuse ? Pa.TrustLossOnRefuse : Pa.TrustLossOnDelay), Options);
	if (Verdict.Answer != EObedience::Refuse) { return; }
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	FWorldEvent E;   // 抗旨（敕令记「抗旨没受罚」，L3d-4）
	E.Kind = EWorldEventKind::Defied;
	E.Person = Actor;
	E.Other = Verdict.Cherished;
	E.Civ = P ? P->Civilization : FCivilizationHandle();
	XWEvents::Note(World, FWorldEvent(E));
	if (Verdict.Cherished.IsSet())   // 为情抗旨：星位图「夜莺」的灵感听它
	{
		E.Kind = EWorldEventKind::DefiedForLove;
		XWEvents::Note(World, MoveTemp(E));
	}
}

bool MakeBargain(const FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict, TArray<FBargainTerm>& OutTerms, FString& OutText)
{
	OutTerms.Reset();
	OutText.Reset();
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	const FCivilization* Civ = P ? World.GetEntities().FindCivilization(P->Civilization) : nullptr;
	if (!P || !Civ) { return false; }
	const FObedienceParams& Pa = Params();
	float Gap = Pa.ObeyLine - Verdict.Score;

	// 按性格排：系数高的先开口（同分按表序）
	TArray<TPair<EBargainTerm, float>> Order;
	for (const TPair<EBargainTerm, EPersonalityTrait>& Row : TermTable()) { Order.Add({ Row.Key, XWPersonality::GetTrait(P->Personality, Row.Value) }); }
	Algo::StableSortBy(Order, [](const TPair<EBargainTerm, float>& X) { return -X.Value; });

	TArray<FText> Parts;
	for (const TPair<EBargainTerm, float>& O : Order)
	{
		if (Gap <= 0.0f) { break; }
		FBargainTerm Term;
		Term.Kind = O.Key;
		switch (O.Key)
		{
		case EBargainTerm::Companion:
			Term.Companion = FindCompanion(World, Actor, *P);
			if (!Term.Companion.IsSet() || Verdict.Danger <= 0.0f) { continue; }
			Term.Covers = Verdict.Danger * Pa.CompanionDangerShare;
			Parts.Add(FText::FromString(XWText::Fmt(TEXT("Obedience.Term.Companion"), TEXT("Who"), FText::FromString(World.GetEntities().FindPerson(Term.Companion)->Name))));
			break;
		case EBargainTerm::Favor:
			Term.Covers = Pa.FavorCovers;
			Parts.Add(XWText::Get(TEXT("Obedience.Term.Favor")));
			break;
		case EBargainTerm::Promise:
			Term.Covers = Pa.PromiseCovers;
			Parts.Add(XWText::Get(TEXT("Obedience.Term.Promise")));
			break;
		case EBargainTerm::Spare:   // 保他：敕令的对象是他在乎的人（L3d-4）
		{
			const FPerson* Who = World.GetEntities().FindPerson(Verdict.Cherished);
			if (!Who) { continue; }
			Term.Spared = Verdict.Cherished;
			Term.Covers = Pa.CherishedPenalty;
			Parts.Add(FText::FromString(XWText::Fmt(TEXT("Obedience.Term.Spare"), TEXT("Who"), FText::FromString(Who->Name), TEXT("Years"), XWText::Int(FMath::RoundToInt(Pa.SpareYears)))));
			break;
		}
		case EBargainTerm::Gift:
			if (!PickGift(World, Actor, *P, Term)) { continue; }
			Parts.Add(FText::FromString(XWText::Fmt(TEXT("Obedience.Term.Gift"), TEXT("Thing"), FText::FromString(GetGiftName(World, Term)))));
			break;
		case EBargainTerm::Reward:
		{
			const float Divinity = FMath::CeilToFloat(Gap * Pa.RewardDivinityPerPoint);
			if (XWHoldings::Get(World, FHolder::Treasury(P->Civilization), EYieldType::Divinity) < Divinity) { continue; }
			Term.Covers = Gap;
			Term.Divinity = Divinity;
			Parts.Add(FText::FromString(XWText::Fmt(TEXT("Obedience.Term.Reward"), TEXT("Amount"), XWText::Int((int32)Divinity))));
			break;
		}
		default: continue;
		}
		Gap -= Term.Covers;
		OutTerms.Add(Term);
	}
	if (Gap > 0.0f || OutTerms.IsEmpty()) { OutTerms.Reset(); return false; }
	OutText = XWText::Fmt(TEXT("Obedience.Bargain"), TEXT("Name"), FText::FromString(P->Name), TEXT("Terms"), FText::Join(XWText::Get(TEXT("Obedience.TermJoin")), Parts));
	return true;
}

bool CanPay(const FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms)
{
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	const FCivilization* Civ = P ? World.GetEntities().FindCivilization(P->Civilization) : nullptr;
	float Need = 0.0f;
	for (const FBargainTerm& T : Terms) { Need += T.Divinity; }
	return Civ && XWHoldings::Get(World, FHolder::Treasury(P->Civilization), EYieldType::Divinity) >= Need;
}

bool CanStillGive(const FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms)
{
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	for (const FBargainTerm& T : Terms)
	{
		if (T.Kind != EBargainTerm::Gift) { continue; }
		if (!P || XWTastes::CanGive(World, World.GetRulerOf(P->Civilization), Actor, T.Luxury, T.Item) != EGiftResult::Ok) { return false; }
	}
	return true;
}

FString GetGiftName(const FXWWorld& World, const FBargainTerm& Term)
{
	if (!Term.Luxury.IsNone())
	{
		const FResourceDefinition* Res = XWResources::Find(Term.Luxury);
		return Res ? Res->DisplayName : Term.Luxury.ToString();
	}
	return XWItems::Describe(World, Term.Item);
}

void ApplyTerms(FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms)
{
	const FPersonHandle Protagonist = GetLordOf(World, Actor);   // 人情、承诺记在他的王身上（L8c5）
	for (const FBargainTerm& T : Terms)
	{
		switch (T.Kind)
		{
		case EBargainTerm::Reward:
			if (CivOfActor(World, Actor)) { XWHoldings::Spend(World, FHolder::Treasury(World.GetEntities().FindPerson(Actor)->Civilization), EYieldType::Divinity, T.Divinity, TEXT("Bargain")); }
			break;
		case EBargainTerm::Companion: XWNetwork::AddCount(World, FNetNode::Of(Actor), FNetNode::Of(T.Companion), TEXT("WentTogether")); break;
		case EBargainTerm::Favor:     XWNetwork::AddCount(World, FNetNode::Of(Actor), FNetNode::Of(Protagonist), TEXT("FavorOwed")); break;
		case EBargainTerm::Promise:   XWNetwork::AddCount(World, FNetNode::Of(Actor), FNetNode::Of(Protagonist), TEXT("RestPromised")); break;   // 事后回城休养（违约与兑现在敕令，2026-10-26）
		case EBargainTerm::Gift:      // 由王送他（走赠礼：好感、感恩照加）
			if (const FPerson* P = World.GetEntities().FindPerson(Actor)) { XWTastes::Give(World, World.GetRulerOf(P->Civilization), Actor, T.Luxury, T.Item); }
			break;
		case EBargainTerm::Spare:     // 保他：敕令记一份承诺（到期前对那个人下坏事敕令算违约）
			if (const FPerson* P = World.GetEntities().FindPerson(Actor))
			{
				FWorldEvent E;
				E.Kind = EWorldEventKind::SpareVowed;
				E.Person = Actor;
				E.Other = T.Spared;
				E.Civ = P->Civilization;
				E.Amount = Params().SpareYears;
				XWEvents::Note(World, MoveTemp(E));
			}
			break;
		default: break;
		}
	}
}
}
