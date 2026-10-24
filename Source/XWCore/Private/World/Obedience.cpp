// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Obedience.h"

#include "Algo/StableSort.h"
#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"
#include "World/Network.h"
#include "World/Commands.h"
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

FObedienceVerdict Judge(const FXWWorld& World, FPersonHandle Actor, ECommandVerb Verb, float DangerOverride)
{
	FObedienceVerdict V;
	V.Danger = DangerOverride >= 0.0f ? DangerOverride : GetDanger(Verb);
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	if (V.Danger < 0.0f || !P || P->bProtagonist || P->IsMonster() || !World.IsPlayerControlled(P->Civilization)) { V.Danger = FMath::Max(0.0f, V.Danger); return V; }

	const FObedienceParams& Pa = Params();
	const FNetNode Me = FNetNode::Of(Actor);
	const FPersonHandle Ruler = World.GetRulerOf(P->Civilization);
	const FPersonHandle Protagonist = World.GetProtagonist();
	const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
	const float Loyalty = Ruler == Actor ? 100.0f : (Ruler.IsSet() ? XWNetwork::Get(World, Me, TEXT("Loyalty"), FNetNode::Of(Ruler)) : 0.0f);
	const float Trust = Protagonist.IsSet() ? XWNetwork::Get(World, Me, TEXT("Trust"), FNetNode::Of(Protagonist)) : 0.0f;
	const float Faith = Civ && Civ->PrimaryGod.IsSet() ? XWNetwork::Get(World, Me, TEXT("Faith"), FNetNode::Of(Civ->PrimaryGod)) : 0.0f;
	const float Willing = (Pa.LoyaltyWeight * Loyalty + Pa.TrustWeight * Trust + Pa.FaithWeight * Faith)
		* XWPersonality::GetTrait(P->Personality, EPersonalityTrait::Deference);
	V.Score = Willing - V.Danger;
	V.Answer = V.Score >= Pa.ObeyLine ? EObedience::Obey : V.Score >= Pa.BargainLine ? EObedience::Bargain : V.Score >= Pa.DelayLine ? EObedience::Delay : EObedience::Refuse;
	if (V.Answer == EObedience::Obey) { return V; }

	// 理由：本来够、是危险度拖下来的 → 太危险；否则取差得最多的那一项
	if (Willing >= Pa.ObeyLine) { V.Reason = TEXT("TooDangerous"); }
	else
	{
		const TPair<FName, float> Gaps[] = {
			{ TEXT("Disloyal"), Pa.LoyaltyWeight * (100.0f - Loyalty) },
			{ TEXT("Distrust"), Pa.TrustWeight * (100.0f - Trust) },
			{ TEXT("NoFaith"), Pa.FaithWeight * (100.0f - Faith) } };
		const TPair<FName, float>* Worst = &Gaps[0];
		for (const TPair<FName, float>& G : Gaps) { if (G.Value > Worst->Value) { Worst = &G; } }
		V.Reason = Worst->Key;
	}
	const FText Reason = XWText::Get(*(FString(TEXT("Obedience.Reason.")) + V.Reason.ToString()));
	V.Text = XWText::Fmt(V.Answer == EObedience::Refuse ? TEXT("Obedience.Refuse") : TEXT("Obedience.Delay"),
		TEXT("Name"), FText::FromString(P->Name), TEXT("Reason"), Reason);
	return V;
}

void NoteDisobeyed(FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict)
{
	const FPersonHandle Protagonist = World.GetProtagonist();
	if (!Protagonist.IsSet() || Verdict.Answer == EObedience::Obey) { return; }
	const FObedienceParams& Pa = Params();
	FRelationWriteOptions Options;
	Options.Reason = TEXT("Disobeyed");
	XWNetwork::Add(World, FNetNode::Of(Protagonist), TEXT("Trust"), FNetNode::Of(Actor),
		-(Verdict.Answer == EObedience::Refuse ? Pa.TrustLossOnRefuse : Pa.TrustLossOnDelay), Options);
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
	const FPersonHandle Protagonist = World.GetProtagonist();
	for (const FBargainTerm& T : Terms)
	{
		switch (T.Kind)
		{
		case EBargainTerm::Reward:
			if (CivOfActor(World, Actor)) { XWHoldings::Spend(World, FHolder::Treasury(World.GetEntities().FindPerson(Actor)->Civilization), EYieldType::Divinity, T.Divinity, TEXT("Bargain")); }
			break;
		case EBargainTerm::Companion: XWNetwork::AddCount(World, FNetNode::Of(Actor), FNetNode::Of(T.Companion), TEXT("WentTogether")); break;
		case EBargainTerm::Favor:     XWNetwork::AddCount(World, FNetNode::Of(Actor), FNetNode::Of(Protagonist), TEXT("FavorOwed")); break;
		case EBargainTerm::Promise:   XWNetwork::AddCount(World, FNetNode::Of(Actor), FNetNode::Of(Protagonist), TEXT("PromiseRest")); break;
		case EBargainTerm::Gift:      // 由王送他（走赠礼：好感、感恩照加）
			if (const FPerson* P = World.GetEntities().FindPerson(Actor)) { XWTastes::Give(World, World.GetRulerOf(P->Civilization), Actor, T.Luxury, T.Item); }
			break;
		default: break;
		}
	}
}
}
