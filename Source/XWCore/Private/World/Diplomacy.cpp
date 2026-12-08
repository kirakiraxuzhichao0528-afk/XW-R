// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Diplomacy.h"
#include "World/DiplomacyShared.h"
#include "World/Modifiers.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "Progress/CivilizationProgress.h"
#include "Core/XWParams.h"
#include "Core/XWData.h"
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
#include "Movement/MovementRules.h"
#include "World/TradeRoutes.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/Pantheon.h"
#include "World/Regime.h"
#include "World/RegimeTypes.h"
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

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetDiplomaticStateName */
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

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetDiploOrderName */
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
	case EDiploOrderResult::AlreadyAtWar:    return TEXT("AlreadyAtWar");
	case EDiploOrderResult::NeedGuard:       return TEXT("NeedGuard");
	case EDiploOrderResult::NotAtWar:        return TEXT("NotAtWar");
	case EDiploOrderResult::NotGuarded:      return TEXT("NotGuarded");
	case EDiploOrderResult::NotOurGuard:     return TEXT("NotOurGuard");
	case EDiploOrderResult::AlreadyGuarded:  return TEXT("AlreadyGuarded");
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

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetOpinionSourceName。表只有一份，在关系模块（`XWRelations::GetOpinionSourceId`） */
const TCHAR* GetOpinionSourceId(EOpinionSource Value)
{
	return XWRelations::GetOpinionSourceId(Value);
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

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetDealItemKindName */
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
	/** 最近发生的事：交易 / 协议 / 代表团这一类，主角是文明 */
	void NoteDeal(FXWWorld& World, EWorldEventKind Kind, FCivilizationHandle Civ, FCivilizationHandle Other, uint8 DealKind)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Civ = Civ;
		E.OtherCiv = Other;
		E.Count = DealKind;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 两国主信的神的途径在神谱上刻意拉远（神谱宿怨） */
	bool HasGodFeud(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
	{
		const FGod* Mine = World.GetGods().Find(XWPantheon::FindGodOf(World, From));
		const FGod* Theirs = World.GetGods().Find(XWPantheon::FindGodOf(World, Toward));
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

	/** 厌战：本国活着的人绝望 + Amount（事由 WarWeary，并成一条） */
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

// --- 使节、协议、提议的存法（三档关系留在外交，这三样不在外交）-------------
//   使节：真人，官职 `Office.Envoy` + 关系网络身份「驻使」（人 → 驻在的国）
//   协议：关系网络的计数（给出方 → 收方，值 = 到哪一回合为止；每回合金币另记数额 ×100）
//   提议：文书（种类 DealOffer，说话的是提议方、听的是对方，钉住 = 还挂着；条目写成事实）

namespace
{
	const FName EnvoyKind(TEXT("Envoy"));   // 驻使：人 → 国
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
		switch (static_cast<EDealItemKind>(Kind))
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
		for (uint8 Kind : { static_cast<uint8>(EDealItemKind::GoldPerTurn), static_cast<uint8>(EDealItemKind::NoPreachPromise), static_cast<uint8>(EDealItemKind::OpenBorders) })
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
			F.TrueId = FName(GetDealItemKindId(static_cast<EDealItemKind>(D.Kind)));
			F.TrueValue = D.Amount;
			F.StatedId = D.Id;
			F.About = D.City.IsSet() ? FNetNode::Of(D.City) : FNetNode();
			F.StatedValue = static_cast<float>(D.Item.Index);
			F.AlteredBy = FPersonHandle(D.Item.Generation, 0);
			for (FPersonHandle H : D.Stay)
			{
				FDocFact& S = Out.AddDefaulted_GetRef();
				S.Key = Key == TEXT("Give") ? FName(TEXT("StayGive")) : FName(TEXT("StayWant"));
				S.TrueValue = static_cast<float>(I);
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
				// 种类 Id 是 EncodeItems 按枚举写的，认不出就是文书坏了（认不出时按金币读）
				ensureMsgf(XWData::FindEnumByName(F.TrueId.ToString(), &GetDealItemKindId, Kind), TEXT("[XW.Diplo] deal offer has unknown item kind %s"), *F.TrueId.ToString());
				D.Kind = static_cast<uint8>(Kind);
				D.Amount = F.TrueValue;
				D.Id = F.StatedId;
				D.City = F.About.AsCity();
				D.Item = FItemHandle(static_cast<int32>(F.StatedValue), F.AlteredBy.Index);
				(F.Key == TEXT("Give") ? Offer.Gives : Offer.Wants).Add(MoveTemp(D));
			}
		}
		for (const FDocFact& F : Doc.Facts)
		{
			TArray<FDealItem>* Side = F.Key == TEXT("StayGive") ? &Offer.Gives : F.Key == TEXT("StayWant") ? &Offer.Wants : nullptr;
			const int32 I = static_cast<int32>(F.TrueValue);
			if (Side && ensureMsgf(Side->IsValidIndex(I), TEXT("[XW.Diplo] deal offer stay entry points at item %d of %d"), I, Side->Num())) { (*Side)[I].Stay.Add(F.About.AsPerson()); }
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
}

namespace Shared
{
void AddAgreement(FXWWorld& World, FCivilizationHandle Giver, const FDealAgreement& Ag)
{
	const FName Counter = PactCounter(Ag.Kind);
	if (Counter.IsNone()) { return; }
	SetCount(World, FNetNode::Of(Giver), FNetNode::Of(Ag.Receiver), Counter, Ag.UntilTurn);
	if (Counter == PactGoldTurn) { SetCount(World, FNetNode::Of(Giver), FNetNode::Of(Ag.Receiver), PactGoldAmount, FMath::RoundToInt(Ag.Amount * 100.0f)); }
}

void DropOffer(FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Target)
{
	if (const FDocument* D = FindOfferDoc(World, Proposer, Target)) { XWDocs::SetPinned(World, D->Id, false); }
}

void WriteOfferDoc(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand)
{
	FDocument Doc;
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
	else if (const FPerson* P0 = World.GetEntities().FindPerson(Pick); P0 && P0->IsOnMap()) { XWMovement::TakePersonOffMap(World, Pick); }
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

	/** 机构每年办事 `Duty.Envoys`（外交与宗教部）：部里办事的人挑人补使节 */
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
		for (uint8 Kind : { static_cast<uint8>(EDealItemKind::GoldPerTurn), static_cast<uint8>(EDealItemKind::NoPreachPromise), static_cast<uint8>(EDealItemKind::OpenBorders) })
		{
			const int32 Until = T->GetCount(PactCounter(Kind));
			if (Until <= 0) { continue; }
			FDealAgreement Ag;
			Ag.Receiver = T->Target.AsCivilization();
			Ag.Kind = Kind;
			Ag.UntilTurn = Until;
			if (Kind == static_cast<uint8>(EDealItemKind::GoldPerTurn)) { Ag.Amount = T->GetCount(PactGoldAmount) / 100.0f; }
			Out.Add(Ag);
		}
	}
}

bool HasAgreement(const FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, EDealItemKind Kind)
{
	const FName Counter = PactCounter(static_cast<uint8>(Kind));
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
	if (State == EDiplomaticState::War)   // 开战：双方常驻的使节按几率被对方扣下或杀掉，没扣的放回；两国之间的 30 回合协议作废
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
		Tie.State = static_cast<uint8>(State);
		Tie.SinceTurn = Turn;
		CA->Relations.Add(B, Tie);
		CB->Relations.Add(A, Tie);
	}
	return true;
}

// --- 宣战与议和 ---------------------------------------------------------------

namespace
{
	FDiplomaticTie* FindTieMutable(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B)
	{
		FCivilization* Civ = Entities.FindCivilization(A);
		return Civ ? Civ->Relations.Find(B) : nullptr;
	}

	bool InTruce(const FDiplomaticTie* Tie) { return Tie && Tie->TruceUntil != INDEX_NONE; }

	/** Proposer 提的议和还在不在（没过期） */
	bool HasLiveOffer(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Answerer)
	{
		const FDiplomaticTie* Tie = XWRelations::FindTie(World.GetEntities(), Proposer, Answerer);
		return Tie && Tie->State == static_cast<uint8>(EDiplomaticState::War) && Tie->PeaceOfferTurn != INDEX_NONE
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

namespace Shared
{
EDiploOrderResult CheckKing(const FXWWorld& World, FCivilizationHandle Civ)
{
	return World.GetEntities().FindPerson(XWGovernor::GetMonarch(World, Civ)) ? EDiploOrderResult::Ok : EDiploOrderResult::NoKing;
}
}

bool HasBorderControl(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	return C && XWProgress::IsUnlocked(EUnlockType::Other, TEXT("BorderControl"), C->Progress, World.GetTrees());
}

EDiploOrderResult CanIssue(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, EDiploOrder Order)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(By);
	if (!Civ || !Entities.FindCivilization(Target) || By == Target || Order >= EDiploOrder::Num) { return EDiploOrderResult::BadCivilization; }

	// 要有王（首都城主）
	if (const EDiploOrderResult King = Shared::CheckKing(World, By); King != EDiploOrderResult::Ok) { return King; }

	const EDiplomaticState State = XWRelations::GetState(Entities, By, Target);
	const FDiplomaticTie* Tie = XWRelations::FindTie(Entities, By, Target);
	const bool bWarOrder = Order == EDiploOrder::FormalWar || Order == EDiploOrder::SurpriseWar || Order == EDiploOrder::HolyWar;
	// 开局宽限：护犹格文明；真开局（亚当生人的开局，各国只有一两个人）别国之间也护；玩家自己宣战不拦
	if (bWarOrder && !World.IsPlayerControlled(By) && (World.IsPlayerControlled(Target) || World.CivBirthParams.bHumanEmergence) && World.GetCurrentTurn() < World.YogStartParams.GraceTurns)
	{
		return EDiploOrderResult::InTruce;   // 开局宽限：前几回合不许宣战，按停战算
	}
	if (Order == EDiploOrder::FormalWar || Order == EDiploOrder::SurpriseWar || Order == EDiploOrder::HolyWar || Order == EDiploOrder::Guard)   // 盟约：同盟之间不能宣战；藩属不能单独宣战（对宗主宣战就是求独立）
	{
		if (XWNetwork::HasLabel(World, FNetNode::Of(By), TEXT("Ally"), FNetNode::Of(Target))) { return EDiploOrderResult::Allied; }
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(By));
		const bool bVassal = Book && Book->Ties.ContainsByPredicate([](const FRelationTie& T) { return T.HasLabel(TEXT("VassalOf")); });
		if (bVassal && !XWNetwork::HasLabel(World, FNetNode::Of(By), TEXT("VassalOf"), FNetNode::Of(Target))) { return EDiploOrderResult::IsVassal; }
	}
	switch (Order)
	{
	case EDiploOrder::Guard:
		if (State == EDiplomaticState::Guarded) { return EDiploOrderResult::AlreadyGuarded; }
		if (State == EDiplomaticState::War) { return EDiploOrderResult::AlreadyAtWar; }
		return State == EDiplomaticState::Peace ? EDiploOrderResult::Ok : EDiploOrderResult::WrongState;

	case EDiploOrder::LiftGuard:
		if (State != EDiplomaticState::Guarded) { return EDiploOrderResult::NotGuarded; }
		if (const FDiplomaticTie* Theirs = XWRelations::FindTie(Entities, Target, By); Theirs && Theirs->bDeclaredByUs) { return EDiploOrderResult::NotOurGuard; }   // 对方宣布的戒备只能由对方解除（信仰摩擦引起的没人宣布，两边都能解）
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }   // 停战期里不能撤防：撤防把这一对重建成和平，停战跟着没了，宣战的一方隔几回合又打
		// 信仰摩擦任一方向还在第一道线上：解不了
		if (GetFaithFriction(World, By, Target) >= World.DiplomacyParams.FrictionGuardLine
			|| GetFaithFriction(World, Target, By) >= World.DiplomacyParams.FrictionGuardLine)
		{
			return EDiploOrderResult::FaithConflict;
		}
		return EDiploOrderResult::Ok;

	case EDiploOrder::FormalWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::AlreadyAtWar; }
		if (!HasBorderControl(World, By)) { return EDiploOrderResult::NotUnlocked; }   // 全国一条的关先报：没解锁时对哪一国都宣不了，谕令单举这一条不误导
		if (State != EDiplomaticState::Guarded) { return EDiploOrderResult::NeedGuard; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }
		if (World.GetCurrentTurn() - Tie->SinceTurn < World.DiplomacyParams.GuardTurnsBeforeWar) { return EDiploOrderResult::GuardTooShort; }
		return EDiploOrderResult::Ok;

	case EDiploOrder::SurpriseWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::AlreadyAtWar; }
		return InTruce(Tie) ? EDiploOrderResult::InTruce : EDiploOrderResult::Ok;

	case EDiploOrder::HolyWar:
		if (State == EDiplomaticState::War) { return EDiploOrderResult::AlreadyAtWar; }
		if (InTruce(Tie)) { return EDiploOrderResult::InTruce; }
		return GetFaithFriction(World, By, Target) >= World.DiplomacyParams.FrictionHolyWarLine ? EDiploOrderResult::Ok : EDiploOrderResult::FaithTooLow;

	case EDiploOrder::ProposePeace:
		if (State != EDiplomaticState::War) { return EDiploOrderResult::NotAtWar; }
		return Tie && World.GetCurrentTurn() - Tie->SinceTurn < World.DiplomacyParams.PeaceMinTurns ? EDiploOrderResult::PeaceTooSoon : EDiploOrderResult::Ok;   // 开战满几回合才能谈

	case EDiploOrder::AcceptPeace:
	case EDiploOrder::RejectPeace:
		if (State != EDiplomaticState::War) { return EDiploOrderResult::NotAtWar; }
		return HasLiveOffer(World, Target, By) ? EDiploOrderResult::Ok : EDiploOrderResult::NoOffer;

	case EDiploOrder::SendDelegation:   // 派使节：王从首都挑一个人去常驻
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
	/** 宣战（正式、突袭、圣战；施压的倒计时满了按正式宣战走这里，不查规则） */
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
		// 厌战：宣战方本国的人绝望一次性涨
		AddWarDespair(World, By, bSurprise ? P.WearinessDespairSurpriseWar : bHoly ? P.WearinessDespairFormalWar * P.HolyWarWearinessScale : P.WearinessDespairFormalWar);
		// 关系值：被宣战方记「对我宣战」；认识宣战方的别国记「对别国宣战」；先记账再发编年史（盟约听它召集盟友）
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
			bSurprise ? TEXT("surprise") : bHoly ? TEXT("holy") : TEXT("formal"), GetWarWeariness(World, By), GetWarWeariness(World, Target));   // 长跑诊断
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
		FindTieMutable(Entities, By, Target)->bDeclaredByUs = true;   // 记下是谁宣布的：只有他能解除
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
		// 长跑诊断：打了几回合、谁宣的、谁提的和、双方当时的厌战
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
		NoteDeal(World, EWorldEventKind::PeaceRejected, Target, By, 0);   // 提议的一方要知道被拒了（犹格之国递禀报）
		UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] turn %d peace offer by %s rejected by %s"), World.GetCurrentTurn(), *Entities.FindCivilization(Target)->Name, *Entities.FindCivilization(By)->Name);
		break;

	case EDiploOrder::SendDelegation:
		PostEnvoy(World, By, Target, World.GetRulerOf(By), TEXT("KingAppointed"));
		break;

	default:
		break;
	}
	return EDiploOrderResult::Ok;
}

namespace
{
	/** ① 议和提议过期、停战到点回和平（Next = 下一回合的回合号） */
	void TickPeaceOffersAndTruces(FXWWorld& World, const TArray<FCivilizationHandle>& Civs, int32 Next)
	{
		FEntityRegistry& Entities = World.GetEntities();
		const FDiplomacyParams& P = World.DiplomacyParams;
		TArray<TPair<FCivilizationHandle, FCivilizationHandle>> TrucesOver;
		for (FCivilizationHandle H : Civs)
		{
			FCivilization* Civ = Entities.FindCivilization(H);
			if (!Civ) { continue; }
			TArray<FCivilizationHandle> Others;   // 按对方句柄排了再走：到点的停战按这个先后改回和平
			Civ->Relations.GetKeys(Others);
			Others.Sort([](const FCivilizationHandle& A, const FCivilizationHandle& B) { return A.Index < B.Index; });
			for (FCivilizationHandle Other : Others)
			{
				FDiplomaticTie& Tie = Civ->Relations[Other];
				if (Tie.PeaceOfferTurn != INDEX_NONE && Next - Tie.PeaceOfferTurn > P.PeaceOfferTurns) { Tie.PeaceOfferTurn = INDEX_NONE; }
				if (Tie.TruceUntil != INDEX_NONE && Next >= Tie.TruceUntil && !TrucesOver.Contains(TPair<FCivilizationHandle, FCivilizationHandle>(Other, H)))
				{
					TrucesOver.Add({ H, Other });
				}
			}
		}
		for (const TPair<FCivilizationHandle, FCivilizationHandle>& Pair : TrucesOver)
		{
			SetState(Entities, Pair.Key, Pair.Value, EDiplomaticState::Peace, Next);
		}
	}

	/** ② 信仰摩擦（现算，见 `GetFaithFriction`）：过第一道线的和平关系自动转戒备 */
	void TickFaithGuard(FXWWorld& World, const TArray<FCivilizationHandle>& Civs, int32 Next)
	{
		FEntityRegistry& Entities = World.GetEntities();
		const FDiplomacyParams& P = World.DiplomacyParams;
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
	}

	/** ③ 交易：提议过期；30 回合协议——每回合金币付得起就转、付不起算违约，到期的清掉 */
	void TickDealsAndAgreements(FXWWorld& World, const TArray<FCivilizationHandle>& Civs, int32 Next)
	{
		FEntityRegistry& Entities = World.GetEntities();
		const FDiplomacyParams& P = World.DiplomacyParams;
		for (FCivilizationHandle H : Civs)
		{
			if (!Entities.FindCivilization(H)) { continue; }
			TArray<TPair<FCivilizationHandle, FDealOffer>> Offers;
			GetDealOffers(World, H, /*bFromCiv*/ true, Offers);
			for (const TPair<FCivilizationHandle, FDealOffer>& Pair : Offers)
			{
				if (Next - Pair.Value.Turn > P.DealOfferTurns || !Entities.FindCivilization(Pair.Key)) { Shared::DropOffer(World, H, Pair.Key); }
			}

			TArray<FDealAgreement> Agreements;
			GetAgreements(World, H, Agreements);
			for (const FDealAgreement& Ag : Agreements)
			{
				FCivilization* Receiver = Entities.FindCivilization(Ag.Receiver);
				bool bDrop = !Receiver;
				if (Receiver && Ag.Kind == static_cast<uint8>(EDealItemKind::GoldPerTurn))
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
	}

	/** ③b 边界：站在不让进的领土里的外国人，传送到最近的境外空格（协议到期、转戒备、对方刚解开边境控制、城易手都走这一条） */
	void TickBorders(FXWWorld& World)
	{
		FEntityRegistry& Entities = World.GetEntities();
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
			const FMovementCostParams Move = XWMovement::GetMovementParamsFor(World, PersonHandle);
			bool bMoved = false;
			for (int32 T : Disk)   // 由近到远
			{
				if (T == From || XWCityDefense::IsCityCenter(World, T) || !XWMovement::IsStandable(World.GetMap(), T, Move) || !XWMovement::CanStandAt(World, PersonHandle, T)) { continue; }
				bMoved = XWMovement::PlacePersonAt(World, PersonHandle, T);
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

	/** ④ 关系值记账（关系网络的国际关系）：和平 / 戒备时回落，交战时不动；接近 0 就归零 */
	void TickOpinionCooling(FXWWorld& World, const TArray<FCivilizationHandle>& Civs)
	{
		FEntityRegistry& Entities = World.GetEntities();
		const FDiplomacyParams& P = World.DiplomacyParams;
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
					if (!Def || Def->Module != ERelationModule::Nation || (Def->Group != FName(TEXT("Goodwill")) && Def->Group != FName(TEXT("Grievance"))) || V.Value <= 0.0f) { continue; }   // 只回落恩、怨（态度、摩擦这些不回落）
					const float Kept = V.Value * P.OpinionRetain;
					Cools.Add({ Toward, V.Kind, Kept < 0.01f ? 0.0f : Kept });
				}
			}
			for (const FCool& C : Cools) { SetNationValue(World, H, C.Kind, C.Toward, C.Value, TEXT("Cooling")); }
		}
	}

	/** ⑤ 厌战：自己宣的仗每打一回合，本国的人绝望涨（圣战按比例）；回落靠心境的淡忘 */
	void TickWarWeariness(FXWWorld& World, const TArray<FCivilizationHandle>& Civs)
	{
		FEntityRegistry& Entities = World.GetEntities();
		const FDiplomacyParams& P = World.DiplomacyParams;
		for (FCivilizationHandle H : Civs)
		{
			const FCivilization* Civ = Entities.FindCivilization(H);
			if (!Civ) { continue; }
			float Growth = 0.0f;
			TArray<FCivilizationHandle> Others;   // 按对方句柄排了再加：浮点累加要定序
			Civ->Relations.GetKeys(Others);
			Others.Sort([](const FCivilizationHandle& A, const FCivilizationHandle& B) { return A.Index < B.Index; });
			for (FCivilizationHandle Other : Others)
			{
				const FDiplomaticTie& Tie = Civ->Relations[Other];
				if (Tie.State != static_cast<uint8>(EDiplomaticState::War) || !Tie.bDeclaredByUs) { continue; }
				Growth += P.WearinessDespairPerWarTurn * (Tie.bHolyWar ? P.HolyWarWearinessScale : 1.0f);
			}
			AddWarDespair(World, H, Growth);
		}
	}
}

void TickDiplomacy(FXWWorld& World)
{
	FEntityRegistry& Entities = World.GetEntities();
	// 这里在回合结算里跑，回合号还没 +1：按「下一回合」判过期，下一回合一开始就已经是新状态
	const int32 Next = World.GetCurrentTurn() + 1;

	TArray<FCivilizationHandle> Civs;
	Entities.ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });   // 槽位序 —— 确定性

	// ⓪ 认识：还不认识的那几对查一遍，认识了记进关系网络；使节常驻的国没了就召回
	Shared::TickAcquaintance(World, Civs);
	TickEnvoys(World, Civs);

	TickPeaceOffersAndTruces(World, Civs, Next);   // ①
	TickFaithGuard(World, Civs, Next);             // ②
	TickDealsAndAgreements(World, Civs, Next);     // ③
	TickBorders(World);                            // ③b
	TickOpinionCooling(World, Civs);               // ④
	TickWarWeariness(World, Civs);                 // ⑤
}

float GetFaithFriction(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	if (!From.IsSet() || !Toward.IsSet() || From == Toward) { return 0.0f; }
	if (const float* Fixed = World.DebugFriction.Find({ From, Toward })) { return *Fixed; }   // 场景直接定的
	// 现算：本国城里信对方神的人占几成、对方在本国传教的人数、神谱宿怨
	const FDiplomacyParams& P = World.DiplomacyParams;
	const FFaithFrictionParts Parts = GetFaithFrictionParts(World, From, Toward);
	return Parts.Share * P.FrictionShareWeight + Parts.Preachers * P.FrictionPerPreacher + (Parts.bGodFeud ? P.FrictionGodFeud : 0.0f);
}

FFaithFrictionParts GetFaithFrictionParts(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	FFaithFrictionParts Out;
	if (!From.IsSet() || !Toward.IsSet() || From == Toward) { return Out; }
	const FGodHandle TheirGod = XWPantheon::FindGodOf(World, Toward);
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
	Out.Share = Citizens > 0 ? static_cast<float>(Believers) / static_cast<float>(Citizens) : 0.0f;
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


// --- 关系值 ---------------------------------------------------------------------

FOpinionBreakdown ComputeOpinion(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward)
{
	FOpinionBreakdown Out;
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(From);
	const FCivilization* Other = Entities.FindCivilization(Toward);
	if (!Civ || !Other || From == Toward) { return Out; }
	const FDiplomacyParams& P = World.DiplomacyParams;

	// 记账：恩、怨两个数（关系网络的国际关系；来源记在事由里）
	Out.Goodwill = XWRelations::GetGoodwill(World, From, Toward);
	Out.Grievance = XWRelations::GetGrievance(World, From, Toward);

	// 现状
	Out.Contributions[static_cast<int32>(EOpinionSource::AtWar)] = XWRelations::IsAtWar(Entities, From, Toward) ? P.OpinionAtWar : 0.0f;
	Out.Contributions[static_cast<int32>(EOpinionSource::Delegation)] = HasDelegation(World, Toward, From) ? P.OpinionEnvoy : 0.0f;
	int32 Routes = 0;
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Target = World.GetCities().Find(Route.TargetCity);
		if (Home && Target && Home->Civilization == Toward && Target->Civilization == From) { ++Routes; }
	}
	Out.Contributions[static_cast<int32>(EOpinionSource::TradeRoutes)] = FMath::Min(Routes * P.OpinionPerTradeRoute, P.OpinionTradeRouteMax);
	Out.Contributions[static_cast<int32>(EOpinionSource::FaithFriction)] = GetFaithFriction(World, From, Toward) * P.OpinionPerFriction;
	Out.Contributions[static_cast<int32>(EOpinionSource::Covenant)] = XWModifiers::Apply(World, FModifierTarget::OfCiv(Toward), TEXT("OpinionOfUs"), 0.0f);   // 盟约：对方的效果 OpinionOfUs（国策「朝贡册封」）
	{
		const FGod* Mine = World.GetGods().Find(XWPantheon::FindGodOf(World, From));   // 同一阵线：我主信的神已是古神，对犹格文明
		Out.Contributions[static_cast<int32>(EOpinionSource::SameFront)] = Mine && Mine->State == EGodState::Elder && World.IsPlayerControlled(Toward) ? P.OpinionSameFront : 0.0f;
	}
	{
		// 边境摩擦：它的城离我的城不超过 OpinionBorderTiles 格（格距）的每一对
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
		Out.Contributions[static_cast<int32>(EOpinionSource::BorderTension)] = FMath::Max(Pairs * P.OpinionBorderPerPair, P.OpinionBorderMax);
		// 政体不同（RegimeClash）一直是 0：政体固定一套
	}
	{
		// 神谱宿怨：两国主信的神的途径在神谱上刻意拉远
		Out.Contributions[static_cast<int32>(EOpinionSource::GodFeud)] = HasGodFeud(World, From, Toward) ? P.OpinionGodFeud : 0.0f;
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

/** 英文 Id：Friendly / Neutral / Hostile */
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

	// 外交算出来的：每个来源 +1 层，最高 L3 内政（L4、L5 留给犹格和间谍）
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
	const int32 Diplomatic = FMath::Min(static_cast<int32>(EIntelLayer::Geography) + Sources, static_cast<int32>(EIntelLayer::Domestic));

	const int32 Granted = Knowledge ? static_cast<int32>(Knowledge->GetIntelGrant(Target)) : static_cast<int32>(EIntelLayer::Geography);
	return static_cast<EIntelLayer>(FMath::Max(Diplomatic, Granted));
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


// --- 边界 ---------------------------------------------------------------------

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
	return HasAgreement(World, Owner, Person->Civilization, EDealItemKind::OpenBorders) || XWNetwork::HasLabel(World, FNetNode::Of(Owner), TEXT("Ally"), FNetNode::Of(Person->Civilization));   // 同盟之间边界互相开放
}

bool MayTraderEnter(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
{
	const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Tile));
	if (!City || !City->Civilization.IsSet() || !Civ.IsSet() || City->Civilization == Civ) { return true; }
	return XWRelations::GetState(World.GetEntities(), Civ, City->Civilization) != EDiplomaticState::Guarded;   // 交战能进；戒备不能进；和平不受边境控制 / 开放边界限制
}


namespace
{
	/** 开始传教（世界事件 PreachStarted）：查「承诺不对我传教」，违约就记账、作废承诺 */
	void OnPreachStarted(FXWWorld& World, FCivilizationHandle Preacher, FCivilizationHandle CityOwner)
{
	FCivilization* Civ = World.GetEntities().FindCivilization(Preacher);
	if (!Civ || !CityOwner.IsSet() || !XWDiplomacy::HasAgreement(World, Preacher, CityOwner, EDealItemKind::NoPreachPromise)) { return; }
	RemoveAgreement(World, Preacher, CityOwner, static_cast<uint8>(EDealItemKind::NoPreachPromise));
	XWRelations::AddOpinion(World, CityOwner, Preacher, EOpinionSource::BrokeDeal, World.DiplomacyParams.OpinionBrokeDeal);
	NoteDeal(World, EWorldEventKind::DealBroken, Preacher, CityOwner, static_cast<uint8>(EDealItemKind::NoPreachPromise));
	UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] %s broke a deal: preached to the other side during the promise"), *World.GetEntities().FindCivilization(Preacher)->Name);
}

	/** 外交听的世界事件（`C1-14`）：城易主记关系值、开始传教查承诺 */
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
				UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] turn %d city %s < %s"), World.GetCurrentTurn(), Taker ? *Taker->Name : TEXT("-"), Loser ? *Loser->Name : TEXT("-"));   // 长跑诊断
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

} // namespace XWDiplomacy
