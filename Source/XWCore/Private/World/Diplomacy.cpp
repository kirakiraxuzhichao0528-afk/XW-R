// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Diplomacy.h"
#include "World/Crafting.h"
#include "World/Modifiers.h"
#include "World/Governor.h"
#include "World/AppeasementRoll.h"
#include "World/EquipmentTypes.h"
#include "World/Tastes.h"
#include "Core/XWParams.h"
#include "Core/XWData.h"
#include "World/Interests.h"
#include "World/Relations.h"
#include "World/Network.h"
#include "World/Documents.h"
#include "World/WorldEvents.h"

#include "Entity/CityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Chronicle.h"
#include "World/CityDefense.h"
#include "World/Items.h"
#include "World/ItemTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillResearch.h"
#include "World/ResourceTypes.h"
#include "Movement/MovementRules.h"
#include "Entity/DistrictRegistry.h"
#include "World/TradeRoutes.h"
#include "World/XWWorld.h"
#include "World/Regime.h"
#include "World/RegimeTypes.h"
#include "World/Aging.h"
#include "World/Institutions.h"
#include "World/Offices.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

const TCHAR* GetDiplomaticStateName(EDiplomaticState State)
{
	switch (State)
	{
	case EDiplomaticState::Peace:   return XWText::Ptr(TEXT("Enum.EDiplomaticState.Peace"));
	case EDiplomaticState::Guarded: return XWText::Ptr(TEXT("Enum.EDiplomaticState.Guarded"));
	case EDiplomaticState::War:     return XWText::Ptr(TEXT("Enum.EDiplomaticState.War"));
	default:                        return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetDiplomaticStateName */
const TCHAR* GetDiplomaticStateId(EDiplomaticState Value)
{
	switch (Value)
	{
	case EDiplomaticState::Peace: return TEXT("Peace");
	case EDiplomaticState::Guarded: return TEXT("Guarded");
	case EDiplomaticState::War: return TEXT("War");
	default: return TEXT("?");
	}
}

const TCHAR* GetDiploOrderName(EDiploOrder Order)
{
	switch (Order)
	{
	case EDiploOrder::Guard:        return XWText::Ptr(TEXT("Enum.EDiploOrder.Guard"));
	case EDiploOrder::LiftGuard:    return XWText::Ptr(TEXT("Enum.EDiploOrder.LiftGuard"));
	case EDiploOrder::FormalWar:    return XWText::Ptr(TEXT("Enum.EDiploOrder.FormalWar"));
	case EDiploOrder::SurpriseWar:  return XWText::Ptr(TEXT("Enum.EDiploOrder.SurpriseWar"));
	case EDiploOrder::HolyWar:      return XWText::Ptr(TEXT("Enum.EDiploOrder.HolyWar"));
	case EDiploOrder::ProposePeace: return XWText::Ptr(TEXT("Enum.EDiploOrder.ProposePeace"));
	case EDiploOrder::AcceptPeace:  return XWText::Ptr(TEXT("Enum.EDiploOrder.AcceptPeace"));
	case EDiploOrder::RejectPeace:  return XWText::Ptr(TEXT("Enum.EDiploOrder.RejectPeace"));
	case EDiploOrder::SendDelegation: return XWText::Ptr(TEXT("Enum.EDiploOrder.SendDelegation"));
	default:                        return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetDiploOrderName */
const TCHAR* GetDiploOrderId(EDiploOrder Value)
{
	switch (Value)
	{
	case EDiploOrder::Guard: return TEXT("Guard");
	case EDiploOrder::LiftGuard: return TEXT("LiftGuard");
	case EDiploOrder::FormalWar: return TEXT("FormalWar");
	case EDiploOrder::SurpriseWar: return TEXT("SurpriseWar");
	case EDiploOrder::HolyWar: return TEXT("HolyWar");
	case EDiploOrder::ProposePeace: return TEXT("ProposePeace");
	case EDiploOrder::AcceptPeace: return TEXT("AcceptPeace");
	case EDiploOrder::RejectPeace: return TEXT("RejectPeace");
	case EDiploOrder::SendDelegation: return TEXT("SendDelegation");
	default: return TEXT("?");
	}
}

const TCHAR* GetDiploOrderResultName(EDiploOrderResult Result)
{
	switch (Result)
	{
	case EDiploOrderResult::Ok:              return TEXT("Ok");
	case EDiploOrderResult::BadCivilization: return TEXT("BadCivilization");
	case EDiploOrderResult::NoKing:          return TEXT("NoKing");
	case EDiploOrderResult::WrongState:      return TEXT("WrongState");
	case EDiploOrderResult::InTruce:         return TEXT("InTruce");
	case EDiploOrderResult::GuardTooShort:   return TEXT("GuardTooShort");
	case EDiploOrderResult::NotUnlocked:     return TEXT("NotUnlocked");
	case EDiploOrderResult::NoOffer:         return TEXT("NoOffer");
	case EDiploOrderResult::FaithConflict:   return TEXT("FaithConflict");
	case EDiploOrderResult::FaithTooLow:     return TEXT("FaithTooLow");
	case EDiploOrderResult::NotExplored:     return TEXT("NotExplored");
	case EDiploOrderResult::NoEnvoy:         return TEXT("NoEnvoy");
	case EDiploOrderResult::Allied:          return TEXT("Allied");
	case EDiploOrderResult::IsVassal:        return TEXT("IsVassal");
	case EDiploOrderResult::AlreadySent:     return TEXT("AlreadySent");
	case EDiploOrderResult::PeaceTooSoon:    return TEXT("PeaceTooSoon");
	default:                                 return TEXT("?");
	}
}

const TCHAR* GetOpinionSourceName(EOpinionSource Source)
{
	switch (Source)
	{
	case EOpinionSource::WarOnUs:       return XWText::Ptr(TEXT("Enum.EOpinionSource.WarOnUs"));
	case EOpinionSource::WarOnOthers:   return XWText::Ptr(TEXT("Enum.EOpinionSource.WarOnOthers"));
	case EOpinionSource::TookOurCities: return XWText::Ptr(TEXT("Enum.EOpinionSource.TookOurCities"));
	case EOpinionSource::MadePeace:     return XWText::Ptr(TEXT("Enum.EOpinionSource.MadePeace"));
	case EOpinionSource::TradedWithUs:  return XWText::Ptr(TEXT("Enum.EOpinionSource.TradedWithUs"));
	case EOpinionSource::BrokeDeal:     return XWText::Ptr(TEXT("Enum.EOpinionSource.BrokeDeal"));
	case EOpinionSource::DemandedFromUs: return XWText::Ptr(TEXT("Enum.EOpinionSource.DemandedFromUs"));
	case EOpinionSource::RejectedDemand: return XWText::Ptr(TEXT("Enum.EOpinionSource.RejectedDemand"));
	case EOpinionSource::LiberatedOurCity: return XWText::Ptr(TEXT("Enum.EOpinionSource.LiberatedOurCity"));
	case EOpinionSource::Story:         return XWText::Ptr(TEXT("Enum.EOpinionSource.Story"));
	case EOpinionSource::GiftedUs:      return XWText::Ptr(TEXT("Enum.EOpinionSource.GiftedUs"));
	case EOpinionSource::Slandered:     return XWText::Ptr(TEXT("Enum.EOpinionSource.Slandered"));
	case EOpinionSource::PlotExposed:   return XWText::Ptr(TEXT("Enum.EOpinionSource.PlotExposed"));
	case EOpinionSource::BetrayedAlliance: return XWText::Ptr(TEXT("Enum.EOpinionSource.BetrayedAlliance"));
	case EOpinionSource::MarriageTie: return XWText::Ptr(TEXT("Enum.EOpinionSource.MarriageTie"));
	case EOpinionSource::Aided: return XWText::Ptr(TEXT("Enum.EOpinionSource.Aided"));
	case EOpinionSource::Taught: return XWText::Ptr(TEXT("Enum.EOpinionSource.Taught"));
	case EOpinionSource::Embargoed: return XWText::Ptr(TEXT("Enum.EOpinionSource.Embargoed"));
	case EOpinionSource::LoanUnpaid: return XWText::Ptr(TEXT("Enum.EOpinionSource.LoanUnpaid"));
	case EOpinionSource::HeldCaptives: return XWText::Ptr(TEXT("Enum.EOpinionSource.HeldCaptives"));
	case EOpinionSource::Pillaged: return XWText::Ptr(TEXT("Enum.EOpinionSource.Pillaged"));
	case EOpinionSource::Massacred: return XWText::Ptr(TEXT("Enum.EOpinionSource.Massacred"));
	case EOpinionSource::ForcedYield: return XWText::Ptr(TEXT("Enum.EOpinionSource.ForcedYield"));
	case EOpinionSource::Ultimate: return XWText::Ptr(TEXT("Enum.EOpinionSource.Ultimate"));
	case EOpinionSource::AtWar:         return XWText::Ptr(TEXT("Enum.EOpinionSource.AtWar"));
	case EOpinionSource::Delegation:    return XWText::Ptr(TEXT("Enum.EOpinionSource.Delegation"));
	case EOpinionSource::TradeRoutes:   return XWText::Ptr(TEXT("Enum.EOpinionSource.TradeRoutes"));
	case EOpinionSource::FaithFriction: return XWText::Ptr(TEXT("Enum.EOpinionSource.FaithFriction"));
	case EOpinionSource::Covenant: return XWText::Ptr(TEXT("Enum.EOpinionSource.Covenant"));
	case EOpinionSource::SameFront: return XWText::Ptr(TEXT("Enum.EOpinionSource.SameFront"));
	case EOpinionSource::BorderTension: return XWText::Ptr(TEXT("Enum.EOpinionSource.BorderTension"));
	case EOpinionSource::RegimeClash: return XWText::Ptr(TEXT("Enum.EOpinionSource.RegimeClash"));
	case EOpinionSource::GodFeud: return XWText::Ptr(TEXT("Enum.EOpinionSource.GodFeud"));
	default:                            return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetOpinionSourceName */
const TCHAR* GetOpinionSourceId(EOpinionSource Value)
{
	switch (Value)
	{
	case EOpinionSource::WarOnUs: return TEXT("WarOnUs");
	case EOpinionSource::WarOnOthers: return TEXT("WarOnOthers");
	case EOpinionSource::TookOurCities: return TEXT("TookOurCities");
	case EOpinionSource::MadePeace: return TEXT("MadePeace");
	case EOpinionSource::TradedWithUs: return TEXT("TradedWithUs");
	case EOpinionSource::BrokeDeal: return TEXT("BrokeDeal");
	case EOpinionSource::DemandedFromUs: return TEXT("DemandedFromUs");
	case EOpinionSource::RejectedDemand: return TEXT("RejectedDemand");
	case EOpinionSource::LiberatedOurCity: return TEXT("LiberatedOurCity");
	case EOpinionSource::Story: return TEXT("Story");
	case EOpinionSource::GiftedUs: return TEXT("GiftedUs");
	case EOpinionSource::Slandered: return TEXT("Slandered");
	case EOpinionSource::PlotExposed: return TEXT("PlotExposed");
	case EOpinionSource::BetrayedAlliance: return TEXT("BetrayedAlliance");
	case EOpinionSource::MarriageTie: return TEXT("MarriageTie");
	case EOpinionSource::Aided: return TEXT("Aided");
	case EOpinionSource::Taught: return TEXT("Taught");
	case EOpinionSource::Embargoed: return TEXT("Embargoed");
	case EOpinionSource::LoanUnpaid: return TEXT("LoanUnpaid");
	case EOpinionSource::HeldCaptives: return TEXT("HeldCaptives");
	case EOpinionSource::Pillaged: return TEXT("Pillaged");
	case EOpinionSource::Massacred: return TEXT("Massacred");
	case EOpinionSource::ForcedYield: return TEXT("ForcedYield");
	case EOpinionSource::Ultimate: return TEXT("Ultimate");
	case EOpinionSource::AtWar: return TEXT("AtWar");
	case EOpinionSource::Delegation: return TEXT("Delegation");
	case EOpinionSource::TradeRoutes: return TEXT("TradeRoutes");
	case EOpinionSource::FaithFriction: return TEXT("FaithFriction");
	case EOpinionSource::Covenant: return TEXT("Covenant");
	case EOpinionSource::SameFront: return TEXT("SameFront");
	case EOpinionSource::BorderTension: return TEXT("BorderTension");
	case EOpinionSource::RegimeClash: return TEXT("RegimeClash");
	case EOpinionSource::GodFeud: return TEXT("GodFeud");
	default: return TEXT("?");
	}
}

const TCHAR* GetDealItemKindName(EDealItemKind Kind)
{
	switch (Kind)
	{
	case EDealItemKind::Gold:            return XWText::Ptr(TEXT("Enum.EDealItemKind.Gold"));
	case EDealItemKind::GoldPerTurn:     return XWText::Ptr(TEXT("Enum.EDealItemKind.GoldPerTurn"));
	case EDealItemKind::Resource:        return XWText::Ptr(TEXT("Enum.EDealItemKind.Resource"));
	case EDealItemKind::Item:            return XWText::Ptr(TEXT("Enum.EDealItemKind.Item"));
	case EDealItemKind::Blueprint:       return XWText::Ptr(TEXT("Enum.EDealItemKind.Blueprint"));
	case EDealItemKind::City:            return XWText::Ptr(TEXT("Enum.EDealItemKind.City"));
	case EDealItemKind::NoPreachPromise: return XWText::Ptr(TEXT("Enum.EDealItemKind.NoPreachPromise"));
	case EDealItemKind::OpenBorders:     return XWText::Ptr(TEXT("Enum.EDealItemKind.OpenBorders"));
	default:                             return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetDealItemKindName */
const TCHAR* GetDealItemKindId(EDealItemKind Value)
{
	switch (Value)
	{
	case EDealItemKind::Gold: return TEXT("Gold");
	case EDealItemKind::GoldPerTurn: return TEXT("GoldPerTurn");
	case EDealItemKind::Resource: return TEXT("Resource");
	case EDealItemKind::Item: return TEXT("Item");
	case EDealItemKind::Blueprint: return TEXT("Blueprint");
	case EDealItemKind::City: return TEXT("City");
	case EDealItemKind::NoPreachPromise: return TEXT("NoPreachPromise");
	case EDealItemKind::OpenBorders: return TEXT("OpenBorders");
	default: return TEXT("?");
	}
}

const TCHAR* GetDealResultName(EDealResult Result)
{
	switch (Result)
	{
	case EDealResult::Ok:              return TEXT("Ok");
	case EDealResult::BadCivilization: return TEXT("BadCivilization");
	case EDealResult::NoKing:          return TEXT("NoKing");
	case EDealResult::NoTradeRoute:    return TEXT("NoTradeRoute");
	case EDealResult::Empty:           return TEXT("Empty");
	case EDealResult::NotHostile:      return TEXT("NotHostile");
	case EDealResult::BadItem:         return TEXT("BadItem");
	case EDealResult::HasBlueprint:    return TEXT("HasBlueprint");
	case EDealResult::NoRoom:          return TEXT("NoRoom");
	case EDealResult::NoOffer:         return TEXT("NoOffer");
	default:                           return TEXT("?");
	}
}

namespace XWDiplomacy
{

namespace
{
	/** 最近发生的事（AI b5）：交易 / 协议 / 代表团这一类，主角是文明 */
	void NoteDeal(FXWWorld& World, EWorldEventKind Kind, FCivilizationHandle Civ, FCivilizationHandle Other, uint8 DealKind)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Civ = Civ;
		E.OtherCiv = Other;
		E.Count = DealKind;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 每回合查还不认识的那几对（1g-3，定义在「认识」一节） */
	void TickAcquaintance(FXWWorld& World, const TArray<FCivilizationHandle>& Civs);

	/** 关系网络里的信仰摩擦（国际关系模块，重做落地 1g） */
	/** 两国主信的神的途径在神谱上刻意拉远（神谱宿怨，L9c 相遇与打仗） */
	bool HasGodFeud(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
	{
		const FGod* Mine = World.GetGods().Find(World.FindGodOf(From));
		const FGod* Theirs = World.GetGods().Find(World.FindGodOf(Toward));
		if (!Mine || !Theirs || Mine->Pathway == Theirs->Pathway) { return false; }
		const FString A = Mine->Pathway.ToString(), B = Theirs->Pathway.ToString();
		for (const FPantheonRelation& R : XWPantheonContent::GetRelations()) { if (!R.bNear && ((R.A == A && R.B == B) || (R.A == B && R.B == A))) { return true; } }
		return false;
	}
	constexpr int32 NationMergeAlways = 1 << 20;

	/** 国际关系里一种数值改成 Value（夹在 0~100）；同一事由并成一条来源 */
	void SetNationValue(FXWWorld& World, FCivilizationHandle From, FName Kind, FCivilizationHandle Toward, float Value, FName Reason)
	{
		const FNetNode Me = FNetNode::Of(From), Other = FNetNode::Of(Toward);
		const float Delta = FMath::Clamp(Value, 0.0f, 100.0f) - XWNetwork::Get(World, Me, Kind, Other);
		if (FMath::Abs(Delta) < KINDA_SMALL_NUMBER) { return; }
		FRelationWriteOptions Options;
		Options.Reason = Reason;
		Options.MergeTurns = NationMergeAlways;
		Options.bQuiet = true;
		XWNetwork::Add(World, Me, Kind, Other, Delta, Options);
	}

	/** 厌战（重做落地 1g-2）：本国活着的人绝望 + Amount（事由 WarWeary，并成一条） */
	void AddWarDespair(FXWWorld& World, FCivilizationHandle Civ, float Amount)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C || Amount <= 0.0f) { return; }
		FRelationWriteOptions Options;
		Options.Reason = TEXT("WarWeary");
		Options.MergeTurns = NationMergeAlways;
		const TArray<FPersonHandle> People = C->People;   // 名单序 —— 确定性
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster()) { continue; }
			XWNetwork::Add(World, FNetNode::Of(H), TEXT("Despair"), FNetNode::MakeSelf(), Amount, Options);
		}
	}
}

// --- 代表团、协议、提议的存法（第一版落地 L7a-1，用户定 1 乙：三档关系留在外交，这三样搬走）-------------
//   代表团：关系网络国际关系的身份「代表团」（派出方 → 对方）
//   协议：关系网络的计数（给出方 → 收方，值 = 到哪一回合为止；每回合金币另记数额 ×100）
//   提议：文书（种类 DealOffer，说话的是提议方、听的是对方，钉住 = 还挂着；条目写成事实）

namespace
{
	const FName EnvoyKind(TEXT("Envoy"));   // 驻使：人 → 国（2.0 落地 B8-5，替掉国 → 国的代表团）
	const FName EnvoyOffice(TEXT("Office.Envoy"));
	XWDiplomacy::FHoldHandler& HoldHandler() { static XWDiplomacy::FHoldHandler H = nullptr; return H; }
	const FName PactGoldTurn(TEXT("PactGold"));
	const FName PactGoldAmount(TEXT("PactGoldAmount"));
	const FName PactNoPreach(TEXT("PactNoPreach"));
	const FName PactOpenBorders(TEXT("PactOpenBorders"));
	const FName DealOfferDoc(TEXT("DealOffer"));

	/** 一种协议记在哪个计数上 */
	FName PactCounter(uint8 Kind)
	{
		switch ((EDealItemKind)Kind)
		{
		case EDealItemKind::GoldPerTurn:     return PactGoldTurn;
		case EDealItemKind::NoPreachPromise: return PactNoPreach;
		case EDealItemKind::OpenBorders:     return PactOpenBorders;
		default:                             return NAME_None;
		}
	}

	void ClearCount(FXWWorld& World, FNetNode A, FNetNode B, FName Counter)
	{
		const int32 N = XWNetwork::GetCount(World, A, B, Counter);
		if (N != 0) { XWNetwork::AddCount(World, A, B, Counter, -N); }
	}

	void SetCount(FXWWorld& World, FNetNode A, FNetNode B, FName Counter, int32 Value)
	{
		const int32 N = XWNetwork::GetCount(World, A, B, Counter);
		if (N != Value) { XWNetwork::AddCount(World, A, B, Counter, Value - N); }
	}

	/** 记一条协议（同种的旧协议换掉） */
	void AddAgreement(FXWWorld& World, FCivilizationHandle Giver, const FDealAgreement& Ag)
	{
		const FName Counter = PactCounter(Ag.Kind);
		if (Counter.IsNone()) { return; }
		SetCount(World, FNetNode::Of(Giver), FNetNode::Of(Ag.Receiver), Counter, Ag.UntilTurn);
		if (Counter == PactGoldTurn) { SetCount(World, FNetNode::Of(Giver), FNetNode::Of(Ag.Receiver), PactGoldAmount, FMath::RoundToInt(Ag.Amount * 100.0f)); }
	}

	void RemoveAgreement(FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, uint8 Kind)
	{
		const FName Counter = PactCounter(Kind);
		if (Counter.IsNone()) { return; }
		ClearCount(World, FNetNode::Of(Giver), FNetNode::Of(Receiver), Counter);
		if (Counter == PactGoldTurn) { ClearCount(World, FNetNode::Of(Giver), FNetNode::Of(Receiver), PactGoldAmount); }
	}

	/** 两国之间（两个方向）的协议全作废 */
	void RemoveAgreementsBetween(FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
	{
		for (uint8 Kind : { (uint8)EDealItemKind::GoldPerTurn, (uint8)EDealItemKind::NoPreachPromise, (uint8)EDealItemKind::OpenBorders })
		{
			RemoveAgreement(World, A, B, Kind);
			RemoveAgreement(World, B, A, Kind);
		}
	}

	// 交易提议写成文书：每一项一条事实。Key = Give / Want / Stay / Demand；TrueId = 种类 Id；TrueValue = 数额；StatedId = 资源或图纸 Id；
	// About = 城；物品的句柄记在 StatedValue（下标）与 AlteredBy（借它的世代号）；Stay 的 TrueValue = 跟着第几项、About = 人
	void EncodeItems(const TArray<FDealItem>& Items, FName Key, TArray<FDocFact>& Out)
	{
		for (int32 I = 0; I < Items.Num(); ++I)
		{
			const FDealItem& D = Items[I];
			FDocFact& F = Out.AddDefaulted_GetRef();
			F.Key = Key;
			F.TrueId = FName(GetDealItemKindId((EDealItemKind)D.Kind));
			F.TrueValue = D.Amount;
			F.StatedId = D.Id;
			F.About = D.City.IsSet() ? FNetNode::Of(D.City) : FNetNode();
			F.StatedValue = (float)D.Item.Index;
			F.AlteredBy = FPersonHandle(D.Item.Generation, 0);
			for (FPersonHandle H : D.Stay)
			{
				FDocFact& S = Out.AddDefaulted_GetRef();
				S.Key = Key == TEXT("Give") ? FName(TEXT("StayGive")) : FName(TEXT("StayWant"));
				S.TrueValue = (float)I;
				S.About = FNetNode::Of(H);
			}
		}
	}

	FDealOffer DecodeOffer(const FDocument& Doc)
	{
		FDealOffer Offer;
		Offer.Turn = Doc.Turn;
		for (const FDocFact& F : Doc.Facts)
		{
			if (F.Key == TEXT("Demand")) { Offer.bDemand = true; continue; }
			if (F.Key == TEXT("Give") || F.Key == TEXT("Want"))
			{
				FDealItem D;
				EDealItemKind Kind = EDealItemKind::Gold;
				XWData::FindEnumByName(F.TrueId.ToString(), &GetDealItemKindId, Kind);
				D.Kind = (uint8)Kind;
				D.Amount = F.TrueValue;
				D.Id = F.StatedId;
				D.City = F.About.AsCity();
				D.Item = FItemHandle((int32)F.StatedValue, F.AlteredBy.Index);
				(F.Key == TEXT("Give") ? Offer.Gives : Offer.Wants).Add(MoveTemp(D));
			}
		}
		for (const FDocFact& F : Doc.Facts)
		{
			TArray<FDealItem>* Side = F.Key == TEXT("StayGive") ? &Offer.Gives : F.Key == TEXT("StayWant") ? &Offer.Wants : nullptr;
			const int32 I = (int32)F.TrueValue;
			if (Side && Side->IsValidIndex(I)) { (*Side)[I].Stay.Add(F.About.AsPerson()); }
		}
		return Offer;
	}

	/** Proposer 对 Target 还挂着的那份提议的文书 */
	const FDocument* FindOfferDoc(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Target)
	{
		const FNetNode From = FNetNode::Of(Proposer), To = FNetNode::Of(Target);
		for (const FDocument& D : World.Documents.List)
		{
			if (D.bPinned && D.Kind == DealOfferDoc && D.Speaker == From && D.Audience.Num() > 0 && D.Audience[0] == To) { return &D; }
		}
		return nullptr;
	}

	void DropOffer(FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Target)
	{
		if (const FDocument* D = FindOfferDoc(World, Proposer, Target)) { XWDocs::SetPinned(World, D->Id, false); }
	}
}

bool HasDelegation(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To)
{
	return GetEnvoy(World, From, To).IsSet();
}

FPersonHandle GetEnvoy(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To)
{
	if (!From.IsSet() || !To.IsSet() || From == To) { return FPersonHandle(); }
	TArray<FPersonHandle> Holders;
	XWOffices::GetHolders(World, From, EnvoyOffice, Holders);
	for (FPersonHandle H : Holders) { if (XWNetwork::HasLabel(World, FNetNode::Of(H), EnvoyKind, FNetNode::Of(To))) { return H; } }
	return FPersonHandle();
}

bool IsEnvoy(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle* OutHost)
{
	FNetNode Host;
	if (!XWNetwork::HasLabelAny(World, FNetNode::Of(Person), EnvoyKind, &Host)) { return false; }
	if (OutHost) { *OutHost = Host.AsCivilization(); }
	return true;
}

FPersonHandle PostEnvoy(FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Host, FPersonHandle Picker, FName Reason)
{
	const FOfficeDef* Office = XWOffices::Find(EnvoyOffice);
	const FCityHandle Home = World.GetCities().GetCapitalOf(Civ);
	if (!Office || !Home.IsSet() || !World.GetCities().GetCapitalOf(Host).IsSet() || HasDelegation(World, Civ, Host) || !XWOffices::HasOfficialRoom(World, Civ)) { return FPersonHandle(); }
	const FPersonHandle Pick = XWOffices::PickForOffice(World, Civ, *Office, Picker);
	if (!Pick.IsSet() || !XWOffices::Appoint(World, Pick, EnvoyOffice, Reason)) { return FPersonHandle(); }
	// 撤下地图、不在任何城的名单里（同关着的人）：住在对方首都，不算对方市民；俸禄照旧从出发的首都领（出发城）
	if (const FCityHandle In = World.GetCities().GetCityOf(Pick); In.IsSet()) { World.GetCities().RemoveCitizen(In, Pick); }
	else if (const FPerson* P0 = World.GetEntities().FindPerson(Pick); P0 && P0->IsOnMap()) { World.TakePersonOffMap(Pick); }
	if (FPerson* P = World.GetEntities().FindPerson(Pick))
	{
		P->State = EPersonState::OnMap;
		P->TileIndex = INDEX_NONE;
		P->MoveGoal = INDEX_NONE;
		P->FromCity = Home;
	}
	World.Errands.Walks.Remove(Pick);
	XWNetwork::SetLabel(World, FNetNode::Of(Pick), EnvoyKind, FNetNode::Of(Host), true, Reason, FNetNode::Of(Picker));
	NoteDeal(World, EWorldEventKind::DelegationArrived, Civ, Host, 0);
	return Pick;
}

void RecallEnvoy(FXWWorld& World, FPersonHandle Envoy, FName Reason)
{
	FCivilizationHandle Host;
	if (!IsEnvoy(World, Envoy, &Host)) { return; }
	XWNetwork::SetLabel(World, FNetNode::Of(Envoy), EnvoyKind, FNetNode::Of(Host), false, Reason);
	XWOffices::DismissFrom(World, Envoy, EnvoyOffice, Reason);
	const FPerson* P = World.GetEntities().FindPerson(Envoy);
	const FCityHandle Home = P && P->Civilization.IsSet() ? World.GetCities().GetCapitalOf(P->Civilization) : FCityHandle();
	if (Home.IsSet() && !World.GetCities().GetCityOf(Envoy).IsSet()) { World.GetCities().AddCitizen(Home, Envoy, World.GetEntities()); }
}

void SetHoldHandler(FHoldHandler Handler) { HoldHandler() = Handler; }

void HoldPerson(FXWWorld& World, FPersonHandle Person, FCityHandle Prison, FPersonHandle By, FName Reason)
{
	if (HoldHandler() && Prison.IsSet()) { HoldHandler()(World, Person, Prison, By, Reason); }
}

FCityHandle GetPrisonOf(const FXWWorld& World, FPersonHandle Person)
{
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	for (const FRelationTie& T : Book ? Book->Ties : TArray<FRelationTie>()) { if (T.Target.Kind == ENetNodeKind::City && T.HasLabel(TEXT("Captive"))) { return T.Target.AsCity(); } }
	return FCityHandle();
}

void AddEnvoySight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& Tiles)
{
	TArray<FPersonHandle> Holders;
	XWOffices::GetHolders(World, Civ, EnvoyOffice, Holders);
	for (FPersonHandle H : Holders)
	{
		FCivilizationHandle Host;
		const FCity* Capital = IsEnvoy(World, H, &Host) ? World.GetCities().Find(World.GetCities().GetCapitalOf(Host)) : nullptr;
		if (!Capital) { continue; }
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Capital->CenterTile, FMath::Max(0, World.DiplomacyParams.EnvoySightRadius), Disk);
		Tiles.Append(Disk);
	}
}

namespace
{
	/** 给认识了、没在打仗、还没有使节的国补使节（Picker 挑人；一国一人） */
	void FillEnvoys(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Picker, FName Reason)
	{
		TArray<FCivilizationHandle> Known;
		GetKnownCivilizations(World, Civ, Known);
		for (FCivilizationHandle Other : Known)
		{
			if (XWRelations::IsAtWar(World.GetEntities(), Civ, Other) || HasDelegation(World, Civ, Other)) { continue; }
			if (!PostEnvoy(World, Civ, Other, Picker, Reason).IsSet()) { return; }   // 挑不出人了
		}
	}

	/** 机构每年办事 `Duty.Envoys`（外交与宗教部；2.0 落地 B8-5，汇总第 34 条）：部里办事的人挑人补使节 */
	void EnvoysDuty(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Doer, int32 /*Count*/) { FillEnvoys(World, Civ, Doer, TEXT("ForeignFaithAppointed")); }
	/** 使节名额：认识了、没在打仗的国（官职表 Seats = Civ） */
	int32 EnvoySeats(const FXWWorld& World, FCivilizationHandle Civ)
	{
		TArray<FCivilizationHandle> Known;
		GetKnownCivilizations(World, Civ, Known);
		int32 N = 0;
		for (FCivilizationHandle Other : Known) { N += !XWRelations::IsAtWar(World.GetEntities(), Civ, Other); }
		return N;
	}
	struct FEnvoyRegistrar
	{
		FEnvoyRegistrar()
		{
			XWInstitutions::RegisterDuty(TEXT("Duty.Envoys"), &EnvoysDuty);
			XWOffices::SetEnvoySeatCounter(&EnvoySeats);
		}
	} GEnvoys;

	/** 每回合：使节常驻的那一国没了首都（灭了），或他的国没了首都，就召回；驻使身份没了（被扣了）的撤官 */
	void TickEnvoys(FXWWorld& World, const TArray<FCivilizationHandle>& Civs)
	{
		for (FCivilizationHandle Civ : Civs)
		{
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, Civ, EnvoyOffice, Holders);
			for (FPersonHandle H : Holders)
			{
				FCivilizationHandle Host;
				if (!IsEnvoy(World, H, &Host)) { XWOffices::DismissFrom(World, H, EnvoyOffice, TEXT("NoPost")); continue; }
				if (!World.GetCities().GetCapitalOf(Host).IsSet() || !World.GetCities().GetCapitalOf(Civ).IsSet()) { RecallEnvoy(World, H, TEXT("HostGone")); }
			}
		}
	}
}

void GetAgreements(const FXWWorld& World, FCivilizationHandle Giver, TArray<FDealAgreement>& Out)
{
	Out.Reset();
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Giver));
	if (!Book) { return; }
	TArray<const FRelationTie*> Ties;
	for (const FRelationTie& T : Book->Ties) { if (T.Target.Kind == ENetNodeKind::Civilization && World.GetEntities().FindCivilization(T.Target.AsCivilization())) { Ties.Add(&T); } }
	Ties.Sort([](const FRelationTie& A, const FRelationTie& B) { return A.Target < B.Target; });
	for (const FRelationTie* T : Ties)
	{
		for (uint8 Kind : { (uint8)EDealItemKind::GoldPerTurn, (uint8)EDealItemKind::NoPreachPromise, (uint8)EDealItemKind::OpenBorders })
		{
			const int32 Until = T->GetCount(PactCounter(Kind));
			if (Until <= 0) { continue; }
			FDealAgreement Ag;
			Ag.Receiver = T->Target.AsCivilization();
			Ag.Kind = Kind;
			Ag.UntilTurn = Until;
			if (Kind == (uint8)EDealItemKind::GoldPerTurn) { Ag.Amount = T->GetCount(PactGoldAmount) / 100.0f; }
			Out.Add(Ag);
		}
	}
}

bool HasAgreement(const FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, EDealItemKind Kind)
{
	const FName Counter = PactCounter((uint8)Kind);
	return !Counter.IsNone() && XWNetwork::GetCount(World, FNetNode::Of(Giver), FNetNode::Of(Receiver), Counter) > 0;
}

bool FindDealOffer(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Target, FDealOffer& Out)
{
	const FDocument* D = FindOfferDoc(World, Proposer, Target);
	if (!D) { return false; }
	Out = DecodeOffer(*D);
	return true;
}

void GetDealOffers(const FXWWorld& World, FCivilizationHandle Civ, bool bFromCiv, TArray<TPair<FCivilizationHandle, FDealOffer>>& Out)
{
	Out.Reset();
	const FNetNode Me = FNetNode::Of(Civ);
	for (const FDocument& D : World.Documents.List)
	{
		if (!D.bPinned || D.Kind != DealOfferDoc || D.Audience.Num() == 0) { continue; }
		if (bFromCiv && D.Speaker == Me) { Out.Emplace(D.Audience[0].AsCivilization(), DecodeOffer(D)); }
		else if (!bFromCiv && D.Audience[0] == Me) { Out.Emplace(D.Speaker.AsCivilization(), DecodeOffer(D)); }
	}
	Out.StableSort([](const TPair<FCivilizationHandle, FDealOffer>& A, const TPair<FCivilizationHandle, FDealOffer>& B) { return A.Key.Index < B.Key.Index; });
}

bool SetState(FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B, EDiplomaticState State, int32 Turn)
{
	if (!SetState(World.GetEntities(), A, B, State, Turn)) { return false; }
	if (State == EDiplomaticState::War)   // 开战：双方常驻的使节按几率被对方扣下或杀掉，没扣的放回（2.0 落地 B8-5）；两国之间的 30 回合协议作废（w4）
	{
		const FDiplomacyParams& P = World.DiplomacyParams;
		for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : { TPair<FCivilizationHandle, FCivilizationHandle>(A, B), TPair<FCivilizationHandle, FCivilizationHandle>(B, A) })
		{
			const FPersonHandle Envoy = GetEnvoy(World, Pair.Key, Pair.Value);
			if (!Envoy.IsSet()) { continue; }
			FRandomStream& Rng = World.GetRandom(EXWRandom::Rules);
			if (Rng.FRand() * 100.0f >= P.EnvoySeizeChance) { RecallEnvoy(World, Envoy, TEXT("WarReleased")); continue; }   // 没扣：放回本国首都
			XWNetwork::SetLabel(World, FNetNode::Of(Envoy), EnvoyKind, FNetNode::Of(Pair.Value), false, TEXT("War"));
			XWOffices::DismissFrom(World, Envoy, EnvoyOffice, TEXT("War"));
			const FPersonHandle HostKing = World.GetRulerOf(Pair.Value);
			if (Rng.FRand() * 100.0f < P.EnvoyKillChance)
			{
				XWRelations::AddOpinion(World, Pair.Key, Pair.Value, EOpinionSource::HeldCaptives, -P.GrievanceEnvoyKilled);
				World.KillPerson(Envoy, HostKing, TEXT("EnvoyKilled"));
				continue;
			}
			XWRelations::AddOpinion(World, Pair.Key, Pair.Value, EOpinionSource::HeldCaptives, -P.GrievanceEnvoyHeld);
			HoldPerson(World, Envoy, World.GetCities().GetCapitalOf(Pair.Value), HostKing, TEXT("EnvoyHeld"));
		}
		RemoveAgreementsBetween(World, A, B);
	}
	return true;
}

bool SetState(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B, EDiplomaticState State, int32 Turn)
{
	if (!A.IsSet() || !B.IsSet() || A == B || State == EDiplomaticState::Num) { return false; }
	FCivilization* CA = Entities.FindCivilization(A);
	FCivilization* CB = Entities.FindCivilization(B);
	if (!CA || !CB) { return false; }
	if (State == EDiplomaticState::Peace)   // 和平就是「没记」
	{
		CA->Relations.Remove(B);
		CB->Relations.Remove(A);
	}
	else
	{
		FDiplomaticTie Tie;
		Tie.State = (uint8)State;
		Tie.SinceTurn = Turn;
		CA->Relations.Add(B, Tie);
		CB->Relations.Add(A, Tie);
	}
	return true;
}

// --- 宣战与议和（w2）---------------------------------------------------------

namespace
{
	FDiplomaticTie* FindTieMutable(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
	{
		FCivilization* Civ = Entities.FindCivilization(A);
		return Civ ? Civ->Relations.Find(B) : nullptr;
	}

	bool InTruce(const FDiplomaticTie* Tie) { return Tie && Tie->TruceUntil != INDEX_NONE; }

	/** 有没有王（首都城主）——有就能下外交指令，人在哪、倒没倒下都行（2026-10-03 用户改：原来要人在首都城里） */
	EDiploOrderResult CheckKing(const FXWWorld& World, FCivilizationHandle Civ)
	{
		return World.GetEntities().FindPerson(World.GetKingOf(Civ)) ? EDiploOrderResult::Ok : EDiploOrderResult::NoKing;
	}

	/** Proposer 提的议和还在不在（没过期） */
	bool HasLiveOffer(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Answerer)
	{
		const FDiplomaticTie* Tie = XWRelations::FindTie(World.GetEntities(), Proposer, Answerer);
		return Tie && Tie->State == (uint8)EDiplomaticState::War && Tie->PeaceOfferTurn != INDEX_NONE
			&& World.GetCurrentTurn() - Tie->PeaceOfferTurn <= World.DiplomacyParams.PeaceOfferTurns;
	}

	void NoteChronicle(FXWWorld& World, EChronicleKind Kind, FCivilizationHandle Civ, FCivilizationHandle Other, int32 Count)
	{
		const FCivilization* A = World.GetEntities().FindCivilization(Civ);
		const FCivilization* B = World.GetEntities().FindCivilization(Other);
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.Civ = Civ;
		Entry.OtherCiv = Other;
		Entry.SubjectName = A ? A->Name : FString();
		Entry.OtherName = B ? B->Name : FString();
		Entry.Count = Count;
		XWChronicle::Note(World, MoveTemp(Entry));
	}
}

EDiploOrderResult CanIssue(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, EDiploOrder Order)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(By);
	if (!Civ || !Entities.FindCivilization(Target) || By == Target || Order >= EDiploOrder::Num) { return EDiploOrderResult::BadCivilization; }

	// 要有王（首都城主）
	if (const EDiploOrderResult King = CheckKing(World, By); King != EDiploOrderResult::Ok) { return King; }

	const EDiplomaticState State = XWRelations::GetState(Entities, By, Target);
	const FDiplomaticTie* Tie = XWRelations::FindTie(Entities, By, Target);
	const bool bWarOrder = Order == EDiploOrder::FormalWar || Order == EDiploOrder::SurpriseWar || Order == EDiploOrder::HolyWar;
	// 宽限（2.0 落地 B1-13，汇总第 17 条甲：6 国各一两个人）：护犹格照旧；真开局（亚当生人的开局）别国之间也护；玩家自己宣战不拦
	if (bWarOrder && !World.IsPlayerControlled(By) && (World.IsPlayerControlled(Target) || World.CivBirthParams.bHumanEmergence) && World.GetCurrentTurn() < World.YogStartParams.GraceTurns)
	{
		return EDiploOrderResult::InTruce;   // 开局宽限（第一版落地 L8a，用户定乙）：前几回合别国不对犹格文明宣战，按停战算
	}
	if (Order == EDiploOrder::FormalWar || Order == EDiploOrder::SurpriseWar || Order == EDiploOrder::HolyWar || Order == EDiploOrder::Guard)   // 盟约（L7a）：同盟之间不能宣战；藩属不能单独宣战（对宗主宣战就是求独立）
	{
		if (XWNetwork::HasLabel(World, FNetNode::Of(By), TEXT("Ally"), FNetNode::Of(Target))) { return EDiploOrderResult::Allied; }
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(By));
		const bool bVassal = Book && Book->Ties.ContainsByPredicate([](const FRelationTie& T) { return T.HasLabel(TEXT("VassalOf")); });
		if (bVassal && !XWNetwork::HasLabel(World, FNetNode::Of(By), TEXT("VassalOf"), FNetNode::Of(Target))) { return EDiploOrderResult::IsVassal; }
	}
	switch (Order)
	{
	case EDiploOrder::Guard:
		return State == EDiplomaticState::Peace ? EDiploOrderResult::Ok : EDiploOrderResult::WrongState;

	case EDiploOrder::LiftGuard:
		if (State != EDiplomaticState::Guarded) { return EDiploOrderResult::WrongState; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }   // 停战期里不能撤防（L9c，b50o 查出：撤防把这一对重建成和平，停战跟着没了，宣战的一方隔几回合又打）
		// 信仰摩擦任一方向还在第一道线上：解不了（w2b）
		if (GetFaithFriction(World, By, Target) >= World.DiplomacyParams.FrictionGuardLine
			|| GetFaithFriction(World, Target, By) >= World.DiplomacyParams.FrictionGuardLine)
		{
			return EDiploOrderResult::FaithConflict;
		}
		return EDiploOrderResult::Ok;

	case EDiploOrder::FormalWar:
		if (State != EDiplomaticState::Guarded) { return EDiploOrderResult::WrongState; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }
		if (!XWProgress::IsUnlocked(EUnlockType::Other, TEXT("BorderControl"), Civ->Progress, World.GetTrees())) { return EDiploOrderResult::NotUnlocked; }
		if (World.GetCurrentTurn() - Tie->SinceTurn < World.DiplomacyParams.GuardTurnsBeforeWar) { return EDiploOrderResult::GuardTooShort; }
		return EDiploOrderResult::Ok;

	case EDiploOrder::SurpriseWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		return InTruce(Tie) ? EDiploOrderResult::InTruce : EDiploOrderResult::Ok;

	case EDiploOrder::HolyWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }
		return GetFaithFriction(World, By, Target) >= World.DiplomacyParams.FrictionHolyWarLine ? EDiploOrderResult::Ok : EDiploOrderResult::FaithTooLow;

	case EDiploOrder::ProposePeace:
		if (State != EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		return Tie && World.GetCurrentTurn() - Tie->SinceTurn < World.DiplomacyParams.PeaceMinTurns ? EDiploOrderResult::PeaceTooSoon : EDiploOrderResult::Ok;   // 开战满几回合才能谈（L9c 相遇与打仗）

	case EDiploOrder::AcceptPeace:
	case EDiploOrder::RejectPeace:
		if (State != EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		return HasLiveOffer(World, Target, By) ? EDiploOrderResult::Ok : EDiploOrderResult::NoOffer;

	case EDiploOrder::SendDelegation:   // 派使节（2.0 落地 B8-5）：王从首都挑一个人去常驻
	{
		if (State == EDiplomaticState::War) { return EDiploOrderResult::WrongState; }
		if (HasDelegation(World, By, Target)) { return EDiploOrderResult::AlreadySent; }
		// 认知地图上探到过对方首都才派得出去
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Target));
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(By);
		if (!Capital || Capital->Civilization != Target || !Knowledge || !Knowledge->IsExplored(Capital->CenterTile)) { return EDiploOrderResult::NotExplored; }
		const FOfficeDef* Office = XWOffices::Find(EnvoyOffice);
		TArray<FPersonHandle> Holders;
		XWOffices::GetHolders(World, By, EnvoyOffice, Holders);
		if (!Office || Holders.Num() >= XWOffices::GetSeatLimit(World, By, *Office) || !XWOffices::HasOfficialRoom(World, By) || !XWOffices::PickForOffice(World, By, *Office, World.GetRulerOf(By)).IsSet()) { return EDiploOrderResult::NoEnvoy; }
		return EDiploOrderResult::Ok;
	}

	default:
		return EDiploOrderResult::BadCivilization;
	}
}

namespace
{
	/** 宣战（正式、突袭、圣战；L7a 施压的倒计时满了按正式宣战走这里，不查规则） */
	void DoDeclareWar(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, bool bSurprise, bool bHoly)
	{
		FEntityRegistry& Entities = World.GetEntities();
		const FDiplomacyParams& P = World.DiplomacyParams;
		SetState(World, By, Target, EDiplomaticState::War, World.GetCurrentTurn());
		FindTieMutable(Entities, By, Target)->bDeclaredByUs = true;
		for (FDiplomaticTie* T : { FindTieMutable(Entities, By, Target), FindTieMutable(Entities, Target, By) })
		{
			T->bSurprise = bSurprise;
			T->bHolyWar = bHoly;
		}
		// 厌战（重做落地 1g-2）：宣战方本国的人绝望一次性涨
		AddWarDespair(World, By, bSurprise ? P.WearinessDespairSurpriseWar : bHoly ? P.WearinessDespairFormalWar * P.HolyWarWearinessScale : P.WearinessDespairFormalWar);
		// 关系值（w3）：被宣战方记「对我宣战」；认识宣战方的别国记「对别国宣战」（重做落地 1g-3）；先记账再发编年史（盟约听它召集盟友）
		XWRelations::AddOpinion(World, Target, By, EOpinionSource::WarOnUs, bSurprise ? P.OpinionWarOnUsSurprise : bHoly ? P.OpinionWarOnUsHoly : P.OpinionWarOnUsFormal);
		TArray<FCivilizationHandle> Others;
		Entities.ForEachCivilization([&Others](FCivilizationHandle H, const FCivilization&) { Others.Add(H); });
		for (FCivilizationHandle Other : Others)
		{
			if (Other == By || Other == Target || !Knows(World, Other, By)) { continue; }
			XWRelations::AddOpinion(World, Other, By, EOpinionSource::WarOnOthers, bSurprise ? P.OpinionWarOnOthersSurprise : bHoly ? P.OpinionWarOnOthersHoly : P.OpinionWarOnOthersFormal);
		}
		NoteChronicle(World, EChronicleKind::WarDeclared, By, Target, bSurprise ? 1 : bHoly ? 2 : 0);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] turn %d war %s > %s (%s) | weariness %.1f / %.1f"), World.GetCurrentTurn(), *Entities.FindCivilization(By)->Name, *Entities.FindCivilization(Target)->Name,
			bSurprise ? TEXT("surprise") : bHoly ? TEXT("holy") : TEXT("formal"), GetWarWeariness(World, By), GetWarWeariness(World, Target));   // 长跑诊断（L9c 相遇与打仗）
	}
}

void ForceWar(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
{
	if (!World.GetEntities().FindCivilization(By) || !World.GetEntities().FindCivilization(Target) || By == Target || XWRelations::IsAtWar(World.GetEntities(), By, Target)) { return; }
	DoDeclareWar(World, By, Target, false, false);
}

EDiploOrderResult Issue(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, EDiploOrder Order)
{
	const EDiploOrderResult Result = CanIssue(World, By, Target, Order);
	if (Result != EDiploOrderResult::Ok) { return Result; }

	FEntityRegistry& Entities = World.GetEntities();
	const int32 Turn = World.GetCurrentTurn();
	const FDiplomacyParams& P = World.DiplomacyParams;
	switch (Order)
	{
	case EDiploOrder::Guard:
		SetState(Entities, By, Target, EDiplomaticState::Guarded, Turn);
		break;

	case EDiploOrder::LiftGuard:
		SetState(Entities, By, Target, EDiplomaticState::Peace, Turn);
		break;

	case EDiploOrder::FormalWar:
	case EDiploOrder::SurpriseWar:
	case EDiploOrder::HolyWar:
		DoDeclareWar(World, By, Target, Order == EDiploOrder::SurpriseWar, Order == EDiploOrder::HolyWar);
		break;

	case EDiploOrder::ProposePeace:
		FindTieMutable(Entities, By, Target)->PeaceOfferTurn = Turn;
		break;

	case EDiploOrder::AcceptPeace:
		// 长跑诊断（L9c 相遇与打仗）：打了几回合、谁宣的、谁提的和、双方当时的厌战
		if (const FDiplomaticTie* War = XWRelations::FindTie(Entities, By, Target))
		{
			UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] turn %d peace %s ~ %s after %d turns | declared by %s | proposed by %s | weariness %.1f / %.1f"), Turn, *Entities.FindCivilization(By)->Name, *Entities.FindCivilization(Target)->Name,
				Turn - War->SinceTurn, War->bDeclaredByUs ? *Entities.FindCivilization(By)->Name : XWRelations::FindTie(Entities, Target, By) && XWRelations::FindTie(Entities, Target, By)->bDeclaredByUs ? *Entities.FindCivilization(Target)->Name : TEXT("-"),
				*Entities.FindCivilization(Target)->Name, GetWarWeariness(World, By), GetWarWeariness(World, Target));
		}
		// 停战：戒备 N 回合，期间谁都不能宣战，到了自动回和平
		SetState(Entities, By, Target, EDiplomaticState::Guarded, Turn);
		FindTieMutable(Entities, By, Target)->TruceUntil = Turn + P.TruceTurns;
		FindTieMutable(Entities, Target, By)->TruceUntil = Turn + P.TruceTurns;
		NoteChronicle(World, EChronicleKind::PeaceMade, Target, By, 0);
		XWRelations::AddOpinion(World, By, Target, EOpinionSource::MadePeace, P.OpinionPeaceMade);
		XWRelations::AddOpinion(World, Target, By, EOpinionSource::MadePeace, P.OpinionPeaceMade);
		break;

	case EDiploOrder::RejectPeace:
		FindTieMutable(Entities, Target, By)->PeaceOfferTurn = INDEX_NONE;
		break;

	case EDiploOrder::SendDelegation:
		PostEnvoy(World, By, Target, World.GetRulerOf(By), TEXT("KingAppointed"));
		break;

	default:
		break;
	}
	return EDiploOrderResult::Ok;
}

void TickDiplomacy(FXWWorld& World)
{
	FEntityRegistry& Entities = World.GetEntities();
	const FDiplomacyParams& P = World.DiplomacyParams;
	// 这里在回合结算里跑，回合号还没 +1：按「下一回合」判过期，下一回合一开始就已经是新状态
	const int32 Next = World.GetCurrentTurn() + 1;

	TArray<FCivilizationHandle> Civs;
	Entities.ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });   // 槽位序 —— 确定性

	// ⓪ 认识（重做落地 1g-3）：还不认识的那几对查一遍，认识了记进关系网络；使节常驻的国没了就召回（B8-5）
	TickAcquaintance(World, Civs);
	TickEnvoys(World, Civs);

	// ① 议和提议过期、停战到点回和平
	TArray<TPair<FCivilizationHandle, FCivilizationHandle>> TrucesOver;
	for (FCivilizationHandle H : Civs)
	{
		FCivilization* Civ = Entities.FindCivilization(H);
		if (!Civ) { continue; }
		for (TPair<FCivilizationHandle, FDiplomaticTie>& Pair : Civ->Relations)
		{
			FDiplomaticTie& Tie = Pair.Value;
			if (Tie.PeaceOfferTurn != INDEX_NONE && Next - Tie.PeaceOfferTurn > P.PeaceOfferTurns) { Tie.PeaceOfferTurn = INDEX_NONE; }
			if (Tie.TruceUntil != INDEX_NONE && Next >= Tie.TruceUntil && !TrucesOver.Contains(TPair<FCivilizationHandle, FCivilizationHandle>(Pair.Key, H)))
			{
				TrucesOver.Add({ H, Pair.Key });
			}
		}
	}
	for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : TrucesOver)
	{
		SetState(Entities, Pair.Key, Pair.Value, EDiplomaticState::Peace, Next);
	}

	// ② 信仰摩擦（w2b；2.0 落地 B8-2 起现算，见 `GetFaithFriction`）：过第一道线的和平关系自动转戒备
	for (FCivilizationHandle Victim : Civs)
	{
		for (FCivilizationHandle Source : Civs)
		{
			if (Source == Victim) { continue; }
			if (GetFaithFriction(World, Victim, Source) >= P.FrictionGuardLine && XWRelations::GetState(Entities, Victim, Source) == EDiplomaticState::Peace)
			{
				SetState(Entities, Victim, Source, EDiplomaticState::Guarded, Next);
				UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] Faith conflict: friction of %s toward %s is %.1f, over the line; switching to Guarded"),
					*Entities.FindCivilization(Victim)->Name, *Entities.FindCivilization(Source)->Name, GetFaithFriction(World, Victim, Source));
			}
		}
	}
	// ③ 交易（w4）：提议过期；30 回合协议——每回合金币付得起就转、付不起算违约，到期的清掉
	for (FCivilizationHandle H : Civs)
	{
		if (!Entities.FindCivilization(H)) { continue; }
		TArray<TPair<FCivilizationHandle, FDealOffer>> Offers;
		GetDealOffers(World, H, /*bFromCiv*/ true, Offers);
		for (const TPair<FCivilizationHandle, FDealOffer>& Pair : Offers)
		{
			if (Next - Pair.Value.Turn > P.DealOfferTurns || !Entities.FindCivilization(Pair.Key)) { DropOffer(World, H, Pair.Key); }
		}

		TArray<FDealAgreement> Agreements;
		GetAgreements(World, H, Agreements);
		for (const FDealAgreement& Ag : Agreements)
		{
			FCivilization* Receiver = Entities.FindCivilization(Ag.Receiver);
			bool bDrop = !Receiver;
			if (Receiver && Ag.Kind == (uint8)EDealItemKind::GoldPerTurn)
			{
				if (XWHoldings::Get(World, FHolder::Treasury(H), EYieldType::Gold) >= Ag.Amount)
				{
					XWHoldings::Transfer(World, FHolder::Treasury(H), FHolder::Treasury(Ag.Receiver), EYieldType::Gold, Ag.Amount, TEXT("GoldPerTurn"));
				}
				else
				{
					XWRelations::AddOpinion(World, Ag.Receiver, H, EOpinionSource::BrokeDeal, P.OpinionBrokeDeal);   // 付不起：违约
					NoteDeal(World, EWorldEventKind::DealBroken, H, Ag.Receiver, Ag.Kind);
					bDrop = true;
				}
			}
			if (Next >= Ag.UntilTurn)
			{
				if (!bDrop) { NoteDeal(World, EWorldEventKind::AgreementExpired, H, Ag.Receiver, Ag.Kind); }
				bDrop = true;
			}
			if (bDrop) { RemoveAgreement(World, H, Ag.Receiver, Ag.Kind); }
		}
	}

	// ③b 边界（w5）：站在不让进的领土里的外国人，传送到最近的境外空格（协议到期、转戒备、对方刚解开拓疆、城易手都走这一条）
	{
		TArray<FPersonHandle> People;
		Entities.GetAllPeople(People);   // 槽位序 —— 确定性
		TArray<int32> Disk;
		for (FPersonHandle PersonHandle : People)
		{
			const FPerson* Person = Entities.FindPerson(PersonHandle);
			if (!Person || !Person->IsOnMap() || MayEnterTerritory(World, PersonHandle, Person->TileIndex)) { continue; }
			const int32 From = Person->TileIndex;
			Disk.Reset();
			World.GetGrid().GetSpiral(From, 10, Disk);
			const FMovementCostParams Move = World.GetMovementParamsFor(PersonHandle);
			bool bMoved = false;
			for (int32 T : Disk)   // 由近到远
			{
				if (T == From || World.IsCityCenter(T) || !XWMovement::IsStandable(World.GetMap(), T, Move) || !World.CanStandAt(PersonHandle, T)) { continue; }
				bMoved = World.PlacePersonAt(PersonHandle, T);
				if (bMoved) { break; }
			}
			UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] Borders: %s stands in closed territory, %s"), *Person->Name, bMoved ? TEXT("moved outside the border") : TEXT("no free tile outside within 10 tiles, staying"));
			if (bMoved)
			{
				FWorldEvent E;
				E.Kind = EWorldEventKind::Deported;
				E.Person = PersonHandle;
				E.Tile = From;
				XWEvents::Note(World, MoveTemp(E));
			}
		}
	}

	// ④ 关系值记账（关系网络的国际关系，重做落地 1g）：和平 / 戒备时回落，交战时不动；接近 0 就归零
	for (FCivilizationHandle H : Civs)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
		if (!Book) { continue; }
		struct FCool { FCivilizationHandle Toward; FName Kind; float Value; };
		TArray<FCool> Cools;
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FCivilizationHandle Toward = Tie.Target.AsCivilization();
			if (!Entities.FindCivilization(Toward) || XWRelations::GetState(Entities, H, Toward) == EDiplomaticState::War) { continue; }
			for (const FRelationValue& V : Tie.Values)
			{
				const FRelationKindDef* Def = XWNetwork::FindKind(V.Kind);
				if (!Def || Def->Module != ERelationModule::Nation || (Def->Group != FName(TEXT("Goodwill")) && Def->Group != FName(TEXT("Grievance"))) || V.Value <= 0.0f) { continue; }   // 只回落恩、怨（2.0 落地 B8-1；态度、摩擦这些不回落）
				const float Kept = V.Value * P.OpinionRetain;
				Cools.Add({ Toward, V.Kind, Kept < 0.01f ? 0.0f : Kept });
			}
		}
		for (const FCool& C : Cools) { SetNationValue(World, H, C.Kind, C.Toward, C.Value, TEXT("Cooling")); }
	}

	// ⑤ 厌战（重做落地 1g-2）：自己宣的仗每打一回合，本国的人绝望涨（圣战按比例）；回落靠心境的淡忘
	for (FCivilizationHandle H : Civs)
	{
		const FCivilization* Civ = Entities.FindCivilization(H);
		if (!Civ) { continue; }
		float Growth = 0.0f;
		for (const TPair<FCivilizationHandle, FDiplomaticTie>& Pair : Civ->Relations)
		{
			if (Pair.Value.State != (uint8)EDiplomaticState::War || !Pair.Value.bDeclaredByUs) { continue; }
			Growth += P.WearinessDespairPerWarTurn * (Pair.Value.bHolyWar ? P.HolyWarWearinessScale : 1.0f);
		}
		AddWarDespair(World, H, Growth);
	}
}

float GetFaithFriction(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	if (!From.IsSet() || !Toward.IsSet() || From == Toward) { return 0.0f; }
	if (const float* Fixed = World.DebugFriction.Find({ From, Toward })) { return *Fixed; }   // 场景直接定的
	// 现算（2.0 落地 B8-2）：本国城里信对方神的人占几成、对方在本国传教的人数、神谱宿怨
	const FDiplomacyParams& P = World.DiplomacyParams;
	const FFaithFrictionParts Parts = GetFaithFrictionParts(World, From, Toward);
	return Parts.Share * P.FrictionShareWeight + Parts.Preachers * P.FrictionPerPreacher + (Parts.bGodFeud ? P.FrictionGodFeud : 0.0f);
}

FFaithFrictionParts GetFaithFrictionParts(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	FFaithFrictionParts Out;
	if (!From.IsSet() || !Toward.IsSet() || From == Toward) { return Out; }
	const FGodHandle TheirGod = World.FindGodOf(Toward);
	TArray<FCityHandle> Mine;
	World.GetCities().GetCitiesOf(From, Mine);
	int32 Citizens = 0, Believers = 0;
	for (FCityHandle H : Mine)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City) { continue; }
		for (FPersonHandle C : City->Citizens)
		{
			const FPerson* Person = World.GetEntities().FindPerson(C);
			if (!Person) { continue; }
			++Citizens;
			if (TheirGod.IsSet() && Person->MainGod == TheirGod) { ++Believers; }
		}
	}
	int32 Preachers = 0;
	if (const FCivilization* Them = World.GetEntities().FindCivilization(Toward))
	{
		for (FPersonHandle H : Them->People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			const FCity* Target = Person && Person->PreachCity.IsSet() ? World.GetCities().Find(Person->PreachCity) : nullptr;
			if (Target && Target->Civilization == From) { ++Preachers; }
		}
	}
	Out.Share = Citizens > 0 ? (float)Believers / (float)Citizens : 0.0f;
	Out.Preachers = Preachers;
	Out.bGodFeud = HasGodFeud(World, From, Toward);
	return Out;
}

float GetWarWeariness(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return 0.0f; }
	float Sum = 0.0f;
	int32 Count = 0;
	for (FPersonHandle H : C->People)
	{
		const FPerson* Person = World.GetEntities().FindPerson(H);
		if (!Person || Person->IsMonster()) { continue; }
		const FNetNode Me = FNetNode::Of(H), Self = FNetNode::MakeSelf();
		Sum += XWNetwork::Get(World, Me, TEXT("Grief"), Self) + XWNetwork::Get(World, Me, TEXT("Despair"), Self);
		++Count;
	}
	return Count > 0 ? Sum / Count : 0.0f;
}


// --- 关系值（w3）---------------------------------------------------------------

FOpinionBreakdown ComputeOpinion(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	FOpinionBreakdown Out;
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(From);
	const FCivilization* Other = Entities.FindCivilization(Toward);
	if (!Civ || !Other || From == Toward) { return Out; }
	const FDiplomacyParams& P = World.DiplomacyParams;

	// 记账：恩、怨两个数（关系网络的国际关系；2.0 落地 B8-1 并成两个，来源记在事由里）
	Out.Goodwill = XWRelations::GetGoodwill(World, From, Toward);
	Out.Grievance = XWRelations::GetGrievance(World, From, Toward);

	// 现状
	Out.Contributions[(int32)EOpinionSource::AtWar] = XWRelations::IsAtWar(Entities, From, Toward) ? P.OpinionAtWar : 0.0f;
	Out.Contributions[(int32)EOpinionSource::Delegation] = HasDelegation(World, Toward, From) ? P.OpinionEnvoy : 0.0f;
	int32 Routes = 0;
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Target = World.GetCities().Find(Route.TargetCity);
		if (Home && Target && Home->Civilization == Toward && Target->Civilization == From) { ++Routes; }
	}
	Out.Contributions[(int32)EOpinionSource::TradeRoutes] = FMath::Min(Routes * P.OpinionPerTradeRoute, P.OpinionTradeRouteMax);
	Out.Contributions[(int32)EOpinionSource::FaithFriction] = GetFaithFriction(World, From, Toward) * P.OpinionPerFriction;
	Out.Contributions[(int32)EOpinionSource::Covenant] = XWModifiers::Apply(World, FModifierTarget::OfCiv(Toward), TEXT("OpinionOfUs"), 0.0f);   // 盟约：对方的效果 OpinionOfUs（国策「朝贡册封」）
	{
		const FGod* Mine = World.GetGods().Find(World.FindGodOf(From));   // 同一阵线（L5c）：我主信的神已是古神，对犹格文明
		Out.Contributions[(int32)EOpinionSource::SameFront] = Mine && Mine->State == EGodState::Elder && World.IsPlayerControlled(Toward) ? P.OpinionSameFront : 0.0f;
	}
	{
		// 边境摩擦（L8c8-2）：它的城离我的城不超过 OpinionBorderTiles 格（格距）的每一对
		TArray<FCityHandle> MyCities, TheirCities;
		World.GetCities().GetCitiesOf(From, MyCities);
		World.GetCities().GetCitiesOf(Toward, TheirCities);
		int32 Pairs = 0;
		for (FCityHandle A : MyCities)
		{
			const FCity* CA = World.GetCities().Find(A);
			if (!CA || CA->CenterTile == INDEX_NONE) { continue; }
			for (FCityHandle B : TheirCities)
			{
				const FCity* CB = World.GetCities().Find(B);
				if (CB && CB->CenterTile != INDEX_NONE && World.GetGrid().GetDistance(CA->CenterTile, CB->CenterTile) <= P.OpinionBorderTiles) { ++Pairs; }
			}
		}
		Out.Contributions[(int32)EOpinionSource::BorderTension] = FMath::Max(Pairs * P.OpinionBorderPerPair, P.OpinionBorderMax);
		// 政体不同（L8c8-2）2026-11-08 删（D2-7：政体固定一套），这一项一直是 0
	}
	{
		// 神谱宿怨（L9c 相遇与打仗）：两国主信的神的途径在神谱上刻意拉远
		Out.Contributions[(int32)EOpinionSource::GodFeud] = HasGodFeud(World, From, Toward) ? P.OpinionGodFeud : 0.0f;
	}

	float Sum = Out.Goodwill - Out.Grievance;
	for (float V : Out.Contributions) { Sum += V; }
	Out.Total = FMath::Clamp(Sum, -P.OpinionLimit, P.OpinionLimit);
	return Out;
}

float GetOpinion(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	return ComputeOpinion(World, From, Toward).Total;
}

/** 英文 Id（日语版 T-1e）：Friendly / Neutral / Hostile */
const TCHAR* GetOpinionLevelId(const FXWWorld& World, float Opinion)
{
	if (Opinion >= World.DiplomacyParams.OpinionFriendlyLine) { return TEXT("Friendly"); }
	if (Opinion <= World.DiplomacyParams.OpinionHostileLine) { return TEXT("Hostile"); }
	return TEXT("Neutral");
}

const TCHAR* GetOpinionLevelName(const FXWWorld& World, float Opinion)
{
	if (Opinion >= World.DiplomacyParams.OpinionFriendlyLine) { return XWText::Ptr(TEXT("Enum.OpinionLevel.Friendly")); }
	if (Opinion <= World.DiplomacyParams.OpinionHostileLine) { return XWText::Ptr(TEXT("Enum.OpinionLevel.Hostile")); }
	return XWText::Ptr(TEXT("Enum.OpinionLevel.Neutral"));
}

EIntelLayer GetIntelLevel(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(Viewer);
	if (!Civ || !Entities.FindCivilization(Target)) { return EIntelLayer::Geography; }
	if (Viewer == Target) { return EIntelLayer::Omen; }

	// 外交算出来的：每个来源 +1 层，最高 L3 内政（L4、L5 留给犹格和间谍，用户 2026-10-03 定甲）
	int32 Sources = 0;
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Viewer);
	const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Target));
	if (Knowledge && Capital && Capital->Civilization == Target && Knowledge->IsExplored(Capital->CenterTile)) { ++Sources; }
	if (HasDelegation(World, Viewer, Target)) { ++Sources; }
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Dest = World.GetCities().Find(Route.TargetCity);
		if (Home && Dest && Home->Civilization == Viewer && Dest->Civilization == Target) { ++Sources; break; }
	}
	const int32 Diplomatic = FMath::Min((int32)EIntelLayer::Geography + Sources, (int32)EIntelLayer::Domestic);

	const int32 Granted = Knowledge ? (int32)Knowledge->GetIntelGrant(Target) : (int32)EIntelLayer::Geography;
	return (EIntelLayer)FMath::Max(Diplomatic, Granted);
}

FIntelSources GetIntelSources(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target)
{
	FIntelSources Out;
	const FEntityRegistry& Entities = World.GetEntities();
	if (!Entities.FindCivilization(Viewer) || !Entities.FindCivilization(Target) || Viewer == Target) { return Out; }
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Viewer);
	const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Target));
	Out.bCapital = Knowledge && Capital && Capital->Civilization == Target && Knowledge->IsExplored(Capital->CenterTile);
	Out.bEnvoy = HasDelegation(World, Viewer, Target);
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Dest = World.GetCities().Find(Route.TargetCity);
		if (Home && Dest && Home->Civilization == Viewer && Dest->Civilization == Target) { Out.bTradeRoute = true; break; }
	}
	Out.Granted = Knowledge ? Knowledge->GetIntelGrant(Target) : EIntelLayer::Geography;
	return Out;
}

void AddStoryOpinion(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, float Value)
{
	XWRelations::AddOpinion(World, From, Toward, EOpinionSource::Story, Value);
}


// --- 边界（w5）-----------------------------------------------------------------

bool MayEnterTerritory(const FXWWorld& World, FPersonHandle PersonHandle, int32 Tile)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || !Person->Civilization.IsSet() || Person->IsMonster()) { return true; }
	const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
	if (!City || !City->Civilization.IsSet() || City->Civilization == Person->Civilization) { return true; }
	const FCivilizationHandle Owner = City->Civilization;

	// 跑商的商人按商人的规矩（派商人时先登记商路再寻路，所以寻路那一刻就认得出）
	for (const FTradeRoute& Route : World.TradeRoutes) { if (Route.Merchant == PersonHandle) { return MayTraderEnter(World, Person->Civilization, Tile); } }

	switch (XWRelations::GetState(World.GetEntities(), Person->Civilization, Owner))
	{
	case EDiplomaticState::War:     return true;
	case EDiplomaticState::Guarded: return false;
	default:                        break;
	}

	const FCivilization* OwnerCiv = World.GetEntities().FindCivilization(Owner);
	if (!OwnerCiv || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("BorderControl"), OwnerCiv->Progress, World.GetTrees())) { return true; }   // 没有「边境控制」：对所有人敞开
	return HasAgreement(World, Owner, Person->Civilization, EDealItemKind::OpenBorders) || XWNetwork::HasLabel(World, FNetNode::Of(Owner), TEXT("Ally"), FNetNode::Of(Person->Civilization));   // 同盟之间边界互相开放（L7a-2）
}

bool MayTraderEnter(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
{
	const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
	if (!City || !City->Civilization.IsSet() || !Civ.IsSet() || City->Civilization == Civ) { return true; }
	return XWRelations::GetState(World.GetEntities(), Civ, City->Civilization) != EDiplomaticState::Guarded;   // 交战能进；戒备不能进；和平不受拓疆 / 开放边界限制
}

// --- 交易（w4）-----------------------------------------------------------------

bool HasTradeRouteBetween(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Dest = World.GetCities().Find(Route.TargetCity);
		if (Home && Dest && ((Home->Civilization == A && Dest->Civilization == B) || (Home->Civilization == B && Dest->Civilization == A))) { return true; }
	}
	return false;
}

namespace
{
	const FName MetKind(TEXT("Met"));

	/** 还没覆灭（有人或有城） */
	bool CivStillAround(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return false; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		return C->People.Num() > 0 || Cities.Num() > 0;
	}

	/** Me 的认知里记着的「上次看到这格上的人属于哪个文明」（全图扫一遍，只给还不认识的用） */
	void CollectRemembered(const FXWWorld& World, FCivilizationHandle Me, TSet<FCivilizationHandle>& Out)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Me);
		if (!Knowledge) { return; }
		for (int32 T = 0; T < World.GetGrid().GetTileCount(); ++T)
		{
			const FLastKnownOccupant& Memory = Knowledge->GetLastKnownOccupant(T);
			if (Memory.bHasKnowledge && Memory.Civilization.IsSet()) { Out.Add(Memory.Civilization); }
		}
	}

	/** 这一刻 Me 凭什么认识 Other（没有 → NAME_None）：Sighted / War / Delegation / TradeRoute / Deal（1g-3 事由） */
	FName MeetReason(const FXWWorld& World, FCivilizationHandle Me, FCivilizationHandle Other, const TSet<FCivilizationHandle>& Remembered)
	{
		const FEntityRegistry& Entities = World.GetEntities();
		const FCivilization* Mine = Entities.FindCivilization(Me);
		const FCivilization* Civ = Entities.FindCivilization(Other);
		if (!Mine || !Civ || Me == Other) { return NAME_None; }
		if (Remembered.Contains(Other)) { return TEXT("Sighted"); }
		if (const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Me))
		{
			for (FPersonHandle H : Civ->People)
			{
				const FPerson* P = Entities.FindPerson(H);
				if (P && P->IsOnMap() && Knowledge->IsVisible(P->TileIndex)) { return TEXT("Sighted"); }
			}
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Other, Cities);
			for (FCityHandle H : Cities)
			{
				const FCity* City = World.GetCities().Find(H);
				if (City && Knowledge->IsExplored(City->CenterTile)) { return TEXT("Sighted"); }
			}
		}
		for (FPersonHandle H : Mine->People)   // 本国的人走进了对方的领土（2.0 落地 B8-4）
		{
			const FPerson* P = Entities.FindPerson(H);
			const FCity* Owner = P && P->IsOnMap() ? World.GetCities().Find(World.GetCities().GetTileOwner(P->TileIndex)) : nullptr;
			if (Owner && Owner->Civilization == Other) { return TEXT("Territory"); }
		}
		const FDiplomaticTie* Tie = XWRelations::FindTie(Entities, Me, Other);
		if (Tie && Tie->State == (uint8)EDiplomaticState::War) { return TEXT("War"); }
		if (XWDiplomacy::HasDelegation(World, Me, Other) || XWDiplomacy::HasDelegation(World, Other, Me)) { return TEXT("Delegation"); }
		if (XWDiplomacy::HasTradeRouteBetween(World, Me, Other)) { return TEXT("TradeRoute"); }
		TArray<FDealAgreement> Mine2, Theirs;
		XWDiplomacy::GetAgreements(World, Me, Mine2);
		XWDiplomacy::GetAgreements(World, Other, Theirs);
		FDealOffer Unused;
		if (Mine2.ContainsByPredicate([Other](const FDealAgreement& A) { return A.Receiver == Other; })
			|| Theirs.ContainsByPredicate([Me](const FDealAgreement& A) { return A.Receiver == Me; })
			|| XWDiplomacy::FindDealOffer(World, Me, Other, Unused) || XWDiplomacy::FindDealOffer(World, Other, Me, Unused))
		{
			return TEXT("Deal");
		}
		return NAME_None;
	}

	const FName HeardFromKind(TEXT("HeardFrom"));

	/** 记身份「认识」、发世界事件（1g-3） */
	void Meet(FXWWorld& World, FCivilizationHandle Me, FCivilizationHandle Other, FName Reason)
	{
		XWNetwork::SetLabel(World, FNetNode::Of(Me), MetKind, FNetNode::Of(Other), true, Reason);
		FWorldEvent E;
		E.Kind = EWorldEventKind::CivMet;
		E.Civ = Me;
		E.OtherCiv = Other;
		XWEvents::Note(World, MoveTemp(E));
		UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] turn %d met %s > %s (%s)"), World.GetCurrentTurn(), *World.GetEntities().FindCivilization(Me)->Name,
			*World.GetEntities().FindCivilization(Other)->Name, *Reason.ToString());   // 长跑诊断（L9c 相遇与打仗）
	}

	/** 每回合（结算开头）：还不认识的那几对查一遍，认识了就记身份「认识」、发世界事件（1g-3）；年头再算听闻 */
	void TickAcquaintance(FXWWorld& World, const TArray<FCivilizationHandle>& Civs)
	{
		for (FCivilizationHandle Me : Civs)
		{
			if (!World.GetEntities().FindCivilization(Me)) { continue; }
			TSet<FCivilizationHandle> Remembered;
			bool bScanned = false;
			for (FCivilizationHandle Other : Civs)
			{
				if (Other == Me || !CivStillAround(World, Other) || XWNetwork::HasLabel(World, FNetNode::Of(Me), MetKind, FNetNode::Of(Other))) { continue; }
				if (!bScanned) { CollectRemembered(World, Me, Remembered); bScanned = true; }
				const FName Reason = MeetReason(World, Me, Other, Remembered);
				if (Reason.IsNone()) { continue; }
				Meet(World, Me, Other, Reason);
			}
		}

		// 听闻（L9c 相遇与打仗）：我认识 B、B 认识 C，两段都在之后满 HearsayYears 年，我也认识 C（事由 Heard）。
		// 「从哪一回合起两段都在」记进关系网络计数 HeardFrom（我 → C，值 = 回合 + 1，0 = 还没有）；年头查一次
		if (!XWAging::IsNewYear(World)) { return; }
		const int32 Turn = World.GetCurrentTurn();
		const int32 Need = World.DiplomacyParams.HearsayYears * FMath::Max(1, World.AgingParams.TurnsPerYear);
		for (FCivilizationHandle Me : Civs)
		{
			if (!World.GetEntities().FindCivilization(Me)) { continue; }
			const FNetNode MeNode = FNetNode::Of(Me);
			for (FCivilizationHandle Other : Civs)
			{
				if (Other == Me || !CivStillAround(World, Other) || XWNetwork::HasLabel(World, MeNode, MetKind, FNetNode::Of(Other))) { continue; }
				const bool bChain = Civs.ContainsByPredicate([&World, Me, Other, MeNode](FCivilizationHandle Mid)
				{
					return Mid != Me && Mid != Other && CivStillAround(World, Mid) && XWNetwork::HasLabel(World, MeNode, MetKind, FNetNode::Of(Mid)) && XWNetwork::HasLabel(World, FNetNode::Of(Mid), MetKind, FNetNode::Of(Other));
				});
				if (!bChain) { continue; }
				const int32 Since = XWNetwork::GetCount(World, MeNode, FNetNode::Of(Other), HeardFromKind);
				if (Since == 0) { XWNetwork::AddCount(World, MeNode, FNetNode::Of(Other), HeardFromKind, Turn + 1); continue; }
				if (Turn + 1 - Since < Need) { continue; }
				XWNetwork::AddCount(World, MeNode, FNetNode::Of(Other), HeardFromKind, -Since);
				Meet(World, Me, Other, TEXT("Heard"));
			}
		}
	}
}

bool Knows(const FXWWorld& World, FCivilizationHandle Me, FCivilizationHandle Other)
{
	if (!Me.IsSet() || !Other.IsSet() || Me == Other) { return false; }
	if (XWNetwork::HasLabel(World, FNetNode::Of(Me), MetKind, FNetNode::Of(Other))) { return true; }
	TSet<FCivilizationHandle> Remembered;
	CollectRemembered(World, Me, Remembered);
	return !MeetReason(World, Me, Other, Remembered).IsNone();   // 结算前刚满足的也算
}

void GetKnownCivilizations(const FXWWorld& World, FCivilizationHandle Me, TArray<FCivilizationHandle>& Out)
{
	if (!World.GetEntities().FindCivilization(Me)) { return; }
	TArray<FCivilizationHandle> All;
	World.GetEntities().GetAllCivilizations(All);
	TSet<FCivilizationHandle> Remembered;
	bool bScanned = false;
	for (FCivilizationHandle Other : All)
	{
		if (Other == Me || !CivStillAround(World, Other)) { continue; }   // 覆灭了
		bool bKnown = XWNetwork::HasLabel(World, FNetNode::Of(Me), MetKind, FNetNode::Of(Other));
		if (!bKnown)
		{
			if (!bScanned) { CollectRemembered(World, Me, Remembered); bScanned = true; }
			bKnown = !MeetReason(World, Me, Other, Remembered).IsNone();
		}
		if (bKnown) { Out.Add(Other); }
	}
}

namespace
{
	EDealResult FromOrder(EDiploOrderResult R)
	{
		return R == EDiploOrderResult::NoKing ? EDealResult::NoKing : EDealResult::Ok;
	}

	/** 能拿来交易的物品：在给出方某座城的库里（没穿在身上、没长在人身上），种类是安抚物 / 装备 / 宝图 / 特质 */
	bool IsTradableItem(const FXWWorld& World, FItemHandle Item, FCivilizationHandle Giver)
	{
		const FItemInstance* Instance = World.Items.Find(Item);
		if (!Instance || Instance->Where.Place != EItemPlace::City) { return false; }
		const FCity* City = World.GetCities().Find(Instance->Where.City);
		const FItemDef* Def = XWItems::FindDef(Instance->DefId);
		if (!City || City->Civilization != Giver || !Def) { return false; }
		return Def->Category == XWItems::GetAppeasementCategory() || Def->Category == XWItems::GetEquipmentCategory()
			|| Def->Category == XWItems::GetTraitCategory() || Def->Category == FName(TEXT("TreasureMap"));
	}

	bool HasBlueprint(const FCivilization& Civ, FName Skill)
	{
		return Civ.SkillBlueprints.ContainsByPredicate([Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
	}

	/** 交图纸（L9c T1 起不再白抄一份）：交一份本国城库里的抄本（第一份，城登记序）；全局唯一那几级不能交（B6-19） */
	FItemHandle FindCopyFor(const FXWWorld& World, FCivilizationHandle Giver, FName Skill)
	{
		TArray<FItemHandle> Copies;
		XWSkillResearch::GetStoredCopies(World, Giver, Copies);
		for (FItemHandle H : Copies) { FName S; if (XWSkillResearch::IsCopy(World, H, &S) && S == Skill) { return H; } }
		return FItemHandle();
	}

	/** Giver 给 Receiver 的这一边合不合规；OutItems = 要搬进收方首都库的件数 */
	EDealResult CheckSide(const FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, const TArray<FDealItem>& Items, int32& OutItems)
	{
		const FCivilization* G = World.GetEntities().FindCivilization(Giver);
		const FCivilization* R = World.GetEntities().FindCivilization(Receiver);
		if (!G || !R) { return EDealResult::BadCivilization; }
		float Gold = 0.0f;
		TMap<FName, float> Resources;
		TSet<FItemHandle> SeenItems;
		TSet<FCityHandle> SeenCities;
		TSet<FName> SeenBlueprints;
		bool bPromise = false;
		bool bOpenBorders = false;
		for (const FDealItem& D : Items)
		{
			switch ((EDealItemKind)D.Kind)
			{
			case EDealItemKind::Gold:
				if (D.Amount <= 0.0f) { return EDealResult::BadItem; }
				Gold += D.Amount;
				break;
			case EDealItemKind::GoldPerTurn:
				if (D.Amount <= 0.0f) { return EDealResult::BadItem; }
				break;
			case EDealItemKind::Resource:
			{
				const FResourceDefinition* Def = XWResources::Find(D.Id);   // 只有奇珍、战略资源按份存
				if (D.Amount <= 0.0f || !Def || (Def->Class != EResourceClass::Luxury && Def->Class != EResourceClass::Strategic)) { return EDealResult::BadItem; }
				Resources.FindOrAdd(D.Id) += D.Amount;
				break;
			}
			case EDealItemKind::Item:
				if (SeenItems.Contains(D.Item) || !IsTradableItem(World, D.Item, Giver)) { return EDealResult::BadItem; }
				SeenItems.Add(D.Item);
				++OutItems;
				break;
			case EDealItemKind::Blueprint:   // L9c T1：要有抄本；全局唯一那几级不能交（B6-19 删了原件）
				if (HasBlueprint(*R, D.Id)) { return EDealResult::HasBlueprint; }   // 对方已有先报
				if (SeenBlueprints.Contains(D.Id) || XWSkillResearch::IsUniqueGrade(World, D.Id) || !FindCopyFor(World, Giver, D.Id).IsSet()) { return EDealResult::BadItem; }
				SeenBlueprints.Add(D.Id);
				break;
			case EDealItemKind::City:
			{
				const FCity* City = World.GetCities().Find(D.City);
				if (!City || City->Civilization != Giver || City->bIsCapital || SeenCities.Contains(D.City)) { return EDealResult::BadItem; }
				for (FPersonHandle P : D.Stay) { if (!City->Citizens.Contains(P)) { return EDealResult::BadItem; } }
				SeenCities.Add(D.City);
				break;
			}
			case EDealItemKind::NoPreachPromise:
				if (bPromise) { return EDealResult::BadItem; }
				bPromise = true;
				break;
			case EDealItemKind::OpenBorders:   // 双方都要有「边境控制」（照文明6 的早期帝国；L2a 起由星「边界石」给）
				if (bOpenBorders || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("BorderControl"), G->Progress, World.GetTrees())
					|| !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("BorderControl"), R->Progress, World.GetTrees())) { return EDealResult::BadItem; }
				bOpenBorders = true;
				break;
			default:
				return EDealResult::BadItem;
			}
		}
		if (Gold > XWHoldings::Get(World, FHolder::Treasury(Giver), EYieldType::Gold)) { return EDealResult::BadItem; }
		for (const TPair<FName, float>& Pair : Resources) { if (Pair.Value > G->GetStockpile(Pair.Key)) { return EDealResult::BadItem; } }
		return EDealResult::Ok;
	}

	/** 两边都查，再查收方首都库放不放得下 */
	/** 外交只谈金币、每回合金币、城、不传教、开放边界；货（奇珍与战略资源、物品、图纸）一律走集市与拍卖会（L9c 货物流通收拢 G1，用户定） */
	bool IsGoods(const FDealItem& D)
	{
		const EDealItemKind K = (EDealItemKind)D.Kind;
		return K == EDealItemKind::Resource || K == EDealItemKind::Item || K == EDealItemKind::Blueprint;
	}

	EDealResult CheckDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants)
	{
		if (Gives.ContainsByPredicate(IsGoods) || Wants.ContainsByPredicate(IsGoods)) { return EDealResult::BadItem; }
		int32 ToTarget = 0, ToBy = 0;
		EDealResult R = CheckSide(World, By, Target, Gives, ToTarget);
		if (R != EDealResult::Ok) { return R; }
		R = CheckSide(World, Target, By, Wants, ToBy);
		if (R != EDealResult::Ok) { return R; }
		for (const TPair<FCivilizationHandle, int32>& Need : { TPair<FCivilizationHandle, int32>(Target, ToTarget), TPair<FCivilizationHandle, int32>(By, ToBy) })
		{
			if (Need.Value == 0) { continue; }
			const FItemLocation Vault = FItemLocation::InCity(World.GetCities().GetCapitalOf(Need.Key));
			const int32 Capacity = XWItems::GetCapacity(World, Vault);
			if (Capacity >= 0 && Capacity - XWItems::GetUsedSlots(World, Vault) < Need.Value) { return EDealResult::NoRoom; }
		}
		return EDealResult::Ok;
	}

	/** 城市易手：Stay 跟着城走，其余当场迁到给出方最近的城；不算打下来的 */
	void TransferCity(FXWWorld& World, FCityHandle CityHandle, FCivilizationHandle Giver, FCivilizationHandle Receiver, const TArray<FPersonHandle>& Stay)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const int32 Center = City->CenterTile;
		FCityHandle Refuge;
		int32 Best = MAX_int32;
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(Giver, Mine);
		for (FCityHandle H : Mine)   // 注册表序：同距离取先登记的
		{
			const FCity* C = World.GetCities().Find(H);
			const int32 D = C && H != CityHandle ? World.GetGrid().GetDistance(Center, C->CenterTile) : MAX_int32;
			if (D < Best) { Best = D; Refuge = H; }
		}
		TArray<FPersonHandle> Movers;
		for (FPersonHandle H : City->Citizens) { if (!Stay.Contains(H)) { Movers.Add(H); } }
		for (FPersonHandle H : Movers)
		{
			const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H);
			if (Post.IsSet()) { World.GetDistricts().RemoveSpecialist(Post, H, World.GetEntities()); }
			World.GetCities().RemoveCitizen(CityHandle, H);
			if (!Refuge.IsSet() || !World.GetCities().AddCitizen(Refuge, H, World.GetEntities()))
			{
				World.GetCities().AddCitizen(CityHandle, H, World.GetEntities());   // 迁不走就跟着城走
			}
		}
		if (FCity* After = World.GetCities().Find(CityHandle); After && XWGovernor::GetGovernor(World, *After).IsSet() && !After->Citizens.Contains(XWGovernor::GetGovernor(World, *After)))
		{
			XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("LeftCity"));   // 城主迁走了：空缺，等继承
		}
		XWCityDefense::Capture(World, CityHandle, Receiver, /*bConquest*/ false);
	}

	void Settle(FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, const TArray<FDealItem>& Items)
	{
		const int32 Turn = World.GetCurrentTurn();
		const FCityHandle Vault = World.GetCities().GetCapitalOf(Receiver);
		for (const FDealItem& D : Items)   // 城市放到最后：清单里的物品就算在那座城的库里，也先搬走
		{
			FCivilization* G = World.GetEntities().FindCivilization(Giver);
			FCivilization* R = World.GetEntities().FindCivilization(Receiver);
			switch ((EDealItemKind)D.Kind)
			{
			case EDealItemKind::Gold:
				XWHoldings::Transfer(World, FHolder::Treasury(Giver), FHolder::Treasury(Receiver), EYieldType::Gold, D.Amount, TEXT("Deal"));
				break;
			case EDealItemKind::GoldPerTurn:
			case EDealItemKind::NoPreachPromise:
			case EDealItemKind::OpenBorders:
			{
				FDealAgreement Ag;   // 同种的旧协议换掉（续签；每回合金币同一方向只留一条，L7a-1 并进关系网络起）
				Ag.Receiver = Receiver;
				Ag.Kind = D.Kind;
				Ag.Amount = D.Amount;
				if (D.Kind == (uint8)EDealItemKind::GoldPerTurn && HasAgreement(World, Giver, Receiver, EDealItemKind::GoldPerTurn))
				{
					TArray<FDealAgreement> Old;
					GetAgreements(World, Giver, Old);
					for (const FDealAgreement& O : Old) { if (O.Receiver == Receiver && O.Kind == D.Kind) { Ag.Amount += O.Amount; } }
				}
				Ag.UntilTurn = Turn + World.DiplomacyParams.DealTurns;
				AddAgreement(World, Giver, Ag);
				break;
			}
			case EDealItemKind::Resource:
				G->ResourceStockpile.FindOrAdd(D.Id) -= D.Amount;
				R->ResourceStockpile.FindOrAdd(D.Id) += D.Amount;
				break;
			case EDealItemKind::Item:
				XWItems::MoveTo(World, D.Item, FItemLocation::InCity(Vault));
				break;
			case EDealItemKind::Blueprint:   // L9c T1：交一份抄本，进对方首都库、当场用掉（原件 B6-19 删）
			{
				if (const FItemHandle Copy = FindCopyFor(World, Giver, D.Id); Copy.IsSet()) { XWItems::MoveTo(World, Copy, FItemLocation::InCity(Vault)); XWSkillResearch::UseCopy(World, Receiver, Copy); }
				break;
			}
			default:
				break;
			}
		}
		for (const FDealItem& D : Items)
		{
			if ((EDealItemKind)D.Kind == EDealItemKind::City) { TransferCity(World, D.City, Giver, Receiver, D.Stay); }
		}
	}
}

void CedeCity(FXWWorld& World, FCityHandle City, FCivilizationHandle Giver, FCivilizationHandle Receiver)
{
	TransferCity(World, City, Giver, Receiver, TArray<FPersonHandle>());   // 城里的人迁到给出方最近的城（交易的城同一套）
}

bool CanTradeItem(const FXWWorld& World, FItemHandle Item, FCivilizationHandle Giver)
{
	return IsTradableItem(World, Item, Giver);
}

EDealResult CanProposeDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand)
{
	const FEntityRegistry& Entities = World.GetEntities();
	if (!Entities.FindCivilization(By) || !Entities.FindCivilization(Target) || By == Target) { return EDealResult::BadCivilization; }
	if (const EDealResult King = FromOrder(CheckKing(World, By)); King != EDealResult::Ok) { return King; }
	if (!HasTradeRouteBetween(World, By, Target)) { return EDealResult::NoTradeRoute; }
	if (bDemand ? (Gives.Num() > 0 || Wants.Num() == 0) : (Gives.Num() + Wants.Num() == 0)) { return EDealResult::Empty; }
	if (bDemand && GetOpinion(World, By, Target) > World.DiplomacyParams.OpinionHostileLine) { return EDealResult::NotHostile; }
	return CheckDeal(World, By, Target, Gives, Wants);
}

EDealResult ProposeDeal(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand)
{
	if (const EDealResult R = CanProposeDeal(World, By, Target, Gives, Wants, bDemand); R != EDealResult::Ok) { return R; }

	DropOffer(World, By, Target);   // 新提议替换旧提议
	FDocument Doc;   // 提议写成一份文书（L7a-1）
	Doc.Kind = DealOfferDoc;
	Doc.Speaker = FNetNode::Of(By);
	Doc.Audience.Add(FNetNode::Of(Target));
	EncodeItems(Gives, TEXT("Give"), Doc.Facts);
	EncodeItems(Wants, TEXT("Want"), Doc.Facts);
	if (bDemand) { FDocFact& F = Doc.Facts.AddDefaulted_GetRef(); F.Key = TEXT("Demand"); }
	Doc.Said.Source = EWordingSource::Template;
	Doc.Said.Key = bDemand ? TEXT("Deal.DemandSaid") : TEXT("Deal.OfferSaid");
	Doc.bPinned = true;
	XWDocs::Write(World, MoveTemp(Doc));
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::DealOffered;
		E.Civ = By;
		E.OtherCiv = Target;
		E.Count = bDemand ? 1 : 0;
		XWEvents::Note(World, MoveTemp(E));
	}
	if (bDemand) { XWRelations::AddOpinion(World, Target, By, EOpinionSource::DemandedFromUs, World.DiplomacyParams.OpinionDemanded); }
	return EDealResult::Ok;
}

EDealResult CanAnswerDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Proposer, bool bAccept)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* From = Entities.FindCivilization(Proposer);
	if (!From || !Entities.FindCivilization(By) || By == Proposer) { return EDealResult::BadCivilization; }
	if (const EDealResult King = FromOrder(CheckKing(World, By)); King != EDealResult::Ok) { return King; }
	FDealOffer Found;
	if (!FindDealOffer(World, Proposer, By, Found) || World.GetCurrentTurn() - Found.Turn > World.DiplomacyParams.DealOfferTurns) { return EDealResult::NoOffer; }
	if (!bAccept) { return EDealResult::Ok; }
	if (!HasTradeRouteBetween(World, By, Proposer)) { return EDealResult::NoTradeRoute; }
	return CheckDeal(World, Proposer, By, Found.Gives, Found.Wants);
}

EDealResult AnswerDeal(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Proposer, bool bAccept)
{
	// 先只查「提议在不在」：同意但查不过也算作废（提议照样撤下），所以同意那半段放在撤下之后
	if (const EDealResult R = CanAnswerDeal(World, By, Proposer, false); R != EDealResult::Ok) { return R; }
	FEntityRegistry& Entities = World.GetEntities();
	FCivilization* From = Entities.FindCivilization(Proposer);
	FDealOffer Offer;
	FindDealOffer(World, Proposer, By, Offer);
	DropOffer(World, Proposer, By);   // 答复了就撤下：同意但查不过也算作废

	if (!bAccept)
	{
		if (Offer.bDemand) { XWRelations::AddOpinion(World, Proposer, By, EOpinionSource::RejectedDemand, World.DiplomacyParams.OpinionDemandRejected); }
		return EDealResult::Ok;
	}
	if (!HasTradeRouteBetween(World, By, Proposer)) { return EDealResult::NoTradeRoute; }
	if (const EDealResult R = CheckDeal(World, Proposer, By, Offer.Gives, Offer.Wants); R != EDealResult::Ok) { return R; }

	Settle(World, Proposer, By, Offer.Gives);
	Settle(World, By, Proposer, Offer.Wants);
	if (!Offer.bDemand)
	{
		XWRelations::AddOpinion(World, Proposer, By, EOpinionSource::TradedWithUs, World.DiplomacyParams.OpinionTraded);
		XWRelations::AddOpinion(World, By, Proposer, EOpinionSource::TradedWithUs, World.DiplomacyParams.OpinionTraded);
	}
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::DealAccepted;
		E.Civ = Proposer;
		E.OtherCiv = By;
		XWEvents::Note(World, MoveTemp(E));
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] Deal done: %s -> %s %d items, %s -> %s %d items%s"),
		*From->Name, *Entities.FindCivilization(By)->Name, Offer.Gives.Num(), *Entities.FindCivilization(By)->Name, *From->Name, Offer.Wants.Num(), Offer.bDemand ? TEXT(" (demand)") : TEXT(""));
	return EDealResult::Ok;
}

namespace
{
	/** 开始传教（世界事件 PreachStarted，重做落地 1g）：查「承诺不对我传教」，违约就记账、作废承诺 */
	void OnPreachStarted(FXWWorld& World, FCivilizationHandle Preacher, FCivilizationHandle CityOwner)
{
	FCivilization* Civ = World.GetEntities().FindCivilization(Preacher);
	if (!Civ || !CityOwner.IsSet() || !XWDiplomacy::HasAgreement(World, Preacher, CityOwner, EDealItemKind::NoPreachPromise)) { return; }
	RemoveAgreement(World, Preacher, CityOwner, (uint8)EDealItemKind::NoPreachPromise);
	XWRelations::AddOpinion(World, CityOwner, Preacher, EOpinionSource::BrokeDeal, World.DiplomacyParams.OpinionBrokeDeal);
	NoteDeal(World, EWorldEventKind::DealBroken, Preacher, CityOwner, (uint8)EDealItemKind::NoPreachPromise);
	UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] %s broke a deal: preached to the other side during the promise"), *World.GetEntities().FindCivilization(Preacher)->Name);
}

	/** 外交听的世界事件（重做落地 1g，`C1-14`）：城易主记关系值、开始传教查承诺 */
	void OnDiplomacyEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		const FDiplomacyParams& P = World.DiplomacyParams;
		if (Event.Kind == EWorldEventKind::CityChangedHands)
		{
			if (Event.Count == 1)   // 攻下：原主记「占了我的城」
			{
				XWRelations::AddOpinion(World, Event.OtherCiv, Event.Civ, EOpinionSource::TookOurCities, P.OpinionCityTaken);
				const FCivilization* Taker = World.GetEntities().FindCivilization(Event.Civ);
				const FCivilization* Loser = World.GetEntities().FindCivilization(Event.OtherCiv);
				UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] turn %d city %s < %s"), World.GetCurrentTurn(), Taker ? *Taker->Name : TEXT("-"), Loser ? *Loser->Name : TEXT("-"));   // 长跑诊断（L9c 相遇与打仗）
			}
			else if (Event.Count == 2) { XWRelations::AddOpinion(World, Event.Civ, Event.OtherCiv, EOpinionSource::LiberatedOurCity, P.OpinionCityLiberated); }   // 解放：原主（新主人）对解放者记一笔
		}
		else if (Event.Kind == EWorldEventKind::PreachStarted)
		{
			OnPreachStarted(World, Event.Civ, Event.OtherCiv);
		}
	}

	FXWEventListenerRegistrar GDiplomacyListener(&OnDiplomacyEvent, nullptr);
}


// ---------------------------------------------------------------------------
// 交易估价与还价（玩家介入 E-4a）
// ---------------------------------------------------------------------------

namespace
{
	/** Civ 的人正在对 Target 的城传教（没暂停）几个 */
	int32 CountPreachersInto(const FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Target)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return 0; }
		int32 Count = 0;
		for (FPersonHandle H : C->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCity* City = P && P->PreachCity.IsSet() ? World.GetCities().Find(P->PreachCity) : nullptr;
			if (City && City->Civilization == Target) { ++Count; }
		}
		return Count;
	}

	float SumSide(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Other, const TArray<FDealItem>& Items, bool bReceives)
	{
		float Sum = 0.0f;
		for (const FDealItem& D : Items) { Sum += ValueDealItem(World, Evaluator, Other, D, bReceives); }
		return Sum;
	}

	/** 往清单里加一项：资源同种的合并份数 */
	void AddItem(TArray<FDealItem>& Items, const FDealItem& Add)
	{
		if ((EDealItemKind)Add.Kind == EDealItemKind::Resource || (EDealItemKind)Add.Kind == EDealItemKind::Gold)
		{
			for (FDealItem& D : Items)
			{
				if (D.Kind == Add.Kind && D.Id == Add.Id) { D.Amount += Add.Amount; return; }
			}
		}
		Items.Add(Add);
	}
}

float ValueDealItem(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Other, const FDealItem& D, bool bReceives)
{
	const FDiplomacyParams& P = World.DiplomacyParams;
	const FCivilization* E = World.GetEntities().FindCivilization(Evaluator);
	if (!E) { return 0.0f; }
	switch ((EDealItemKind)D.Kind)
	{
	case EDealItemKind::Gold:        return D.Amount;
	case EDealItemKind::GoldPerTurn: return D.Amount * P.DealTurns * P.DealPerTurnDiscount;
	case EDealItemKind::Resource:
	{
		const FResourceDefinition* Def = XWResources::Find(D.Id);
		if (!Def) { return 0.0f; }
		if (Def->Class == EResourceClass::Strategic) { return D.Amount * P.DealStrategicValue; }
		const float Have = E->ResourceStockpile.FindRef(D.Id);
		const int32 Pieces = FMath::Max(0, FMath::RoundToInt(D.Amount));
		// 王的好恶（补完 C3b-2）：王喜爱的换进来肯多给、让出去要得多；讨厌的反过来
		const FPersonHandle Ruler = World.GetRulerOf(Evaluator);
		const float Taste = Ruler.IsSet() ? XWInterests::GetTaste(World, Ruler, XWInterests::Find(D.Id)) : 0.0f;
		const float Scale = 1.0f + FMath::Clamp(Taste, -100.0f, 100.0f) / 100.0f * XWParams::Get<FTasteParams>().DealTasteSpan;
		if (bReceives)   // 第一份补上「没有」才值 New，其余按 Owned
		{
			return Scale * (Have < 1.0f ? P.DealLuxuryNewValue + (Pieces - 1) * P.DealLuxuryOwnedValue : Pieces * P.DealLuxuryOwnedValue);
		}
		return Scale * (Pieces >= FMath::RoundToInt(Have) ? P.DealLuxuryNewValue + (Pieces - 1) * P.DealLuxuryOwnedValue : Pieces * P.DealLuxuryOwnedValue);   // 给到一份不剩
	}
	case EDealItemKind::Item:
	{
		const FItemInstance* It = World.Items.Find(D.Item);
		if (!It) { return 0.0f; }
		if (FName Skill; XWSkillResearch::IsCopy(World, D.Item, &Skill))   // 图纸抄本按图纸的价（L9c T1）；收的那国已有这张就不值钱
		{
			if (bReceives && E->SkillBlueprints.ContainsByPredicate([Skill](const FSkillBlueprint& B) { return B.Skill == Skill; })) { return 0.0f; }
			return P.DealBlueprintValues[FMath::Clamp((int32)It->Tier, 0, 4)];
		}
		float Value = P.DealItemBaseValue + It->StoredReason * P.DealItemReasonValue;
		if (const FEquipmentDef* Gear = XWEquipment::Find(It->DefId))   // 装备不凝固理性，按打一件要的料算（补完 C3e）
		{
			const EGearTier Tier = (EGearTier)FMath::Min<int32>(It->Tier, (int32)EGearTier::Mythic);
			const EAppeasementTier Piece = Tier == EGearTier::Mythic ? EAppeasementTier::Mythic : Tier == EGearTier::Perfect ? EAppeasementTier::Perfect : EAppeasementTier::Fine;
			const FCraftRecipe R = XWCrafting::GetRecipe(World, *Gear, Tier);   // 凡品照减了的料单（L9c 货物流通收拢 G8）
			Value = Gear->GoldCost + R.StrategicUnits * P.DealStrategicValue + R.LuxuryUnits * P.DealLuxuryOwnedValue
				+ R.Appeasements * (P.DealItemBaseValue + XWAppeasement::GetTierStoredReason(Piece) * P.DealItemReasonValue);
		}
		if (Evaluator != Other && XWTastes::IsNeededInCiv(World, Evaluator, D.Item)) { Value *= P.DealNeedScale; }   // 本国有人用得上：收进来肯多给、交出去要得多；卖给本国的人不加（L9c 货物流通收拢：b50l 起本国集市的装备正是本国人缺的时候最贵，国库堆着卖不动）
		return Value;
	}
	case EDealItemKind::Blueprint:
	{
		if (bReceives && E->SkillBlueprints.ContainsByPredicate([&D](const FSkillBlueprint& B) { return B.Skill == D.Id; })) { return 0.0f; }
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(D.Id);
		return P.DealBlueprintValues[FMath::Clamp(Def ? (int32)Def->Grade : 0, 0, 4)];
	}
	case EDealItemKind::City:
	{
		const FCity* City = World.GetCities().Find(D.City);
		return City ? P.DealCityBase + City->GetPopulation() * P.DealCityPerPop : 0.0f;
	}
	case EDealItemKind::OpenBorders:
		if (bReceives) { return P.DealOpenBordersGain; }
		return P.DealOpenBordersCost * (CountPreachersInto(World, Other, Evaluator) > 0 ? 2.0f : 1.0f);
	case EDealItemKind::NoPreachPromise:
		if (bReceives) { return P.DealNoPreachGain + GetFaithFriction(World, Evaluator, Other); }
		return CountPreachersInto(World, Evaluator, Other) > 0 ? P.DealNoPreachCostPreaching : P.DealNoPreachCost;
	default:
		return 0.0f;
	}
}

FString DescribeDealItem(const FXWWorld& World, const FDealItem& D)
{
	switch ((EDealItemKind)D.Kind)
	{
	case EDealItemKind::Gold:        return XWText::Fmt(TEXT("Deal.Gold"), TEXT("Amount"), XWText::Num(D.Amount));
	case EDealItemKind::GoldPerTurn: return XWText::Fmt(TEXT("Deal.GoldPerTurn"), TEXT("Amount"), XWText::Num(D.Amount), TEXT("Turns"), XWText::Int(World.DiplomacyParams.DealTurns));
	case EDealItemKind::Resource:
	{
		const FResourceDefinition* Def = XWResources::Find(D.Id);
		return XWText::Fmt(Def && Def->Class == EResourceClass::Strategic ? TEXT("Deal.Strategic") : TEXT("Deal.Luxury"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : D.Id.ToString()), TEXT("Amount"), XWText::Num(D.Amount));
	}
	case EDealItemKind::Item:
	{
		const FItemInstance* It = World.Items.Find(D.Item);
		const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
		return XWText::Fmt(TEXT("Deal.Item"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : FString(TEXT("?"))));
	}
	case EDealItemKind::Blueprint:
	{
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(D.Id);
		return XWText::Fmt(TEXT("Deal.Blueprint"), TEXT("Name"), FText::FromString(Def ? Def->Name : D.Id.ToString()));
	}
	case EDealItemKind::City:
	{
		const FCity* City = World.GetCities().Find(D.City);
		return XWText::Fmt(TEXT("Deal.City"), TEXT("Name"), FText::FromString(City ? City->Name : FString(TEXT("?"))));
	}
	case EDealItemKind::NoPreachPromise: return XWText::Fmt(TEXT("Deal.NoPreach"), TEXT("Turns"), XWText::Int(World.DiplomacyParams.DealTurns));
	case EDealItemKind::OpenBorders:     return XWText::Fmt(TEXT("Deal.OpenBorders"), TEXT("Turns"), XWText::Int(World.DiplomacyParams.DealTurns));
	default:                             return TEXT("?");
	}
}

FDealValuation EvaluateDeal(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Proposer,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand)
{
	const FDiplomacyParams& P = World.DiplomacyParams;
	FDealValuation V;
	for (const FDealItem& D : Gives)
	{
		const float X = ValueDealItem(World, Evaluator, Proposer, D, true);
		V.Received += X;
		V.Lines.Add(XWText::Fmt(TEXT("Deal.ReceiveValue"), TEXT("Item"), FText::FromString(DescribeDealItem(World, D)), TEXT("Value"), XWText::Num(X)));
	}
	for (const FDealItem& D : Wants)
	{
		const float X = ValueDealItem(World, Evaluator, Proposer, D, false);
		V.Given += X;
		V.Lines.Add(XWText::Fmt(TEXT("Deal.GiveValue"), TEXT("Item"), FText::FromString(DescribeDealItem(World, D)), TEXT("Value"), XWText::Num(X)));
	}
	const float Opinion = GetOpinion(World, Evaluator, Proposer);
	if (Opinion >= P.OpinionFriendlyLine) { V.Required = 0.0f; }
	else if (Opinion <= P.OpinionHostileLine) { V.Required = V.Given * P.DealMarginHostilePercent / 100.0f + P.DealMarginHostileFlat; }
	else { V.Required = V.Given * P.DealMarginNeutralPercent / 100.0f + P.DealMarginNeutralFlat; }
	if (bDemand)
	{
		V.bAccept = false;
		V.Why = XWText::Str(TEXT("Deal.DemandRule"));
		return V;
	}
	V.bAccept = V.Received - V.Given >= V.Required;
	V.Why = V.bAccept ? XWText::Fmt(TEXT("Deal.Enough"), TEXT("Received"), XWText::Num(V.Received), TEXT("Given"), XWText::Num(V.Given), TEXT("Required"), XWText::Num(V.Required), TEXT("Opinion"), XWText::Num(Opinion))
		: XWText::Fmt(TEXT("Deal.Short"), TEXT("Received"), XWText::Num(V.Received), TEXT("Given"), XWText::Num(V.Given), TEXT("Short"), XWText::Num(V.Shortfall()), TEXT("Required"), XWText::Num(V.Required), TEXT("Opinion"), XWText::Num(Opinion));
	return V;
}

bool MakeFairer(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Proposer,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand,
	TArray<FDealItem>& OutGives, TArray<FDealItem>& OutWants, FString& OutWhy)
{
	OutGives = Gives;
	OutWants = Wants;
	if (bDemand) { OutWhy = XWText::Str(TEXT("DealTable.NoCounterOnDemand")); return false; }
	auto Valid = [&](const TArray<FDealItem>& G, const TArray<FDealItem>& W) { return CanProposeDeal(World, Proposer, Evaluator, G, W, false) == EDealResult::Ok; };
	auto Short = [&](const TArray<FDealItem>& G, const TArray<FDealItem>& W) { return EvaluateDeal(World, Evaluator, Proposer, G, W, false).Shortfall(); };
	if (const EDealResult R = CanProposeDeal(World, Proposer, Evaluator, Gives, Wants, false); R != EDealResult::Ok)
	{
		OutWhy = XWText::Fmt(TEXT("Deal.CannotPropose"), TEXT("Reason"), FText::FromString(GetDealResultName(R)));
		return false;
	}
	float Gap = Short(OutGives, OutWants);
	if (Gap <= 0.0f) { OutWhy = XWText::Str(TEXT("Deal.AlreadyOk")); return true; }

	// ① 向提议方多要金币
	if (const FCivilization* Prop = World.GetEntities().FindCivilization(Proposer))
	{
		float Already = 0.0f;
		for (const FDealItem& D : Gives) { if ((EDealItemKind)D.Kind == EDealItemKind::Gold) { Already += D.Amount; } }
		const float Need = FMath::CeilToFloat(Gap);
		if (XWHoldings::Get(World, FHolder::Treasury(Proposer), EYieldType::Gold) - Already >= Need)
		{
			TArray<FDealItem> G = Gives;
			FDealItem Gold;
			Gold.Kind = (uint8)EDealItemKind::Gold;
			Gold.Amount = Need;
			AddItem(G, Gold);
			if (Valid(G, Wants) && Short(G, Wants) <= 0.0f) { OutGives = G; OutWants = Wants; OutWhy = XWText::Fmt(TEXT("Deal.AddGold"), TEXT("Gold"), XWText::Num(Need)); return true; }
		}
	}

	// ② 原来从提议方能交的货里一件件加；L9c 货物流通收拢 G1 起外交不谈货，这一步去掉

	// ③ 从答复方给的那边按估价从大到小拿掉（至少留一项）
	{
		TArray<FDealItem> W = Wants;
		TArray<FString> Removed;
		while (W.Num() > 1)
		{
			int32 Best = 0;
			for (int32 I = 1; I < W.Num(); ++I)
			{
				if (ValueDealItem(World, Evaluator, Proposer, W[I], false) > ValueDealItem(World, Evaluator, Proposer, W[Best], false)) { Best = I; }
			}
			Removed.Add(DescribeDealItem(World, W[Best]));
			W.RemoveAt(Best);
			if (Valid(Gives, W) && Short(Gives, W) <= 0.0f) { OutGives = Gives; OutWants = W; OutWhy = XWText::Fmt(TEXT("Deal.RemoveItems"), TEXT("Items"), FText::FromString(FString::Join(Removed, *XWText::Str(TEXT("Common.ListSep"))))); return true; }
		}
	}

	OutGives = Gives;
	OutWants = Wants;
	OutWhy = XWText::Fmt(TEXT("Deal.CannotMeet"), TEXT("Gap"), XWText::Num(Gap));
	return false;
}

} // namespace XWDiplomacy
