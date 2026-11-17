// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/WorldEvents.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetWorldEventKindName(EWorldEventKind Kind)
{
	switch (Kind)
	{
	case EWorldEventKind::Attacked:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.Attacked"));
	case EWorldEventKind::Downed:              return XWText::Ptr(TEXT("Enum.EWorldEventKind.Downed"));
	case EWorldEventKind::Rescued:             return XWText::Ptr(TEXT("Enum.EWorldEventKind.Rescued"));
	case EWorldEventKind::Executed:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.Executed"));
	case EWorldEventKind::EnteredBattle:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.EnteredBattle"));
	case EWorldEventKind::LeftBattle:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.LeftBattle"));
	case EWorldEventKind::Promoted:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.Promoted"));
	case EWorldEventKind::PreachDone:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.PreachDone"));
	case EWorldEventKind::PreachInterrupted:   return XWText::Ptr(TEXT("Enum.EWorldEventKind.PreachInterrupted"));
	case EWorldEventKind::ExploreDone:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.ExploreDone"));
	case EWorldEventKind::TrialDone:           return XWText::Ptr(TEXT("Enum.EWorldEventKind.TrialDone"));
	case EWorldEventKind::ExploreFound:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.ExploreFound"));
	case EWorldEventKind::Deported:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.Deported"));
	case EWorldEventKind::PickedUp:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.PickedUp"));
	case EWorldEventKind::Built:               return XWText::Ptr(TEXT("Enum.EWorldEventKind.Built"));
	case EWorldEventKind::ProjectDelivered:    return XWText::Ptr(TEXT("Enum.EWorldEventKind.ProjectDelivered"));
	case EWorldEventKind::PopulationChanged:   return XWText::Ptr(TEXT("Enum.EWorldEventKind.PopulationChanged"));
	case EWorldEventKind::BorderGrew:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.BorderGrew"));
	case EWorldEventKind::CityAttacked:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.CityAttacked"));
	case EWorldEventKind::ImprovementPillaged: return XWText::Ptr(TEXT("Enum.EWorldEventKind.ImprovementPillaged"));
	case EWorldEventKind::TradeRouteOpened:    return XWText::Ptr(TEXT("Enum.EWorldEventKind.TradeRouteOpened"));
	case EWorldEventKind::TradeRouteEnded:     return XWText::Ptr(TEXT("Enum.EWorldEventKind.TradeRouteEnded"));
	case EWorldEventKind::CityFounded:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.CityFounded"));
	case EWorldEventKind::ResearchDone:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.ResearchDone"));
	case EWorldEventKind::DealOffered:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.DealOffered"));
	case EWorldEventKind::DealAccepted:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.DealAccepted"));
	case EWorldEventKind::DealBroken:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.DealBroken"));
	case EWorldEventKind::AgreementExpired:    return XWText::Ptr(TEXT("Enum.EWorldEventKind.AgreementExpired"));
	case EWorldEventKind::DelegationArrived:   return XWText::Ptr(TEXT("Enum.EWorldEventKind.DelegationArrived"));
	case EWorldEventKind::Chronicle:           return XWText::Ptr(TEXT("Enum.EWorldEventKind.Chronicle"));
	case EWorldEventKind::Evaded:              return XWText::Ptr(TEXT("Enum.EWorldEventKind.Evaded"));
	case EWorldEventKind::Sheltered:           return XWText::Ptr(TEXT("Enum.EWorldEventKind.Sheltered"));
	case EWorldEventKind::PreachStarted:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.PreachStarted"));
	case EWorldEventKind::CityChangedHands:    return XWText::Ptr(TEXT("Enum.EWorldEventKind.CityChangedHands"));
	case EWorldEventKind::GodGazed:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.GodGazed"));
	case EWorldEventKind::Cheated:             return XWText::Ptr(TEXT("Enum.EWorldEventKind.Cheated"));
	case EWorldEventKind::RivalFound:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.RivalFound"));
	case EWorldEventKind::GovernorAppointed:   return XWText::Ptr(TEXT("Enum.EWorldEventKind.GovernorAppointed"));
	case EWorldEventKind::BeliefChanged:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.BeliefChanged"));
	case EWorldEventKind::DomainDeployed:      return XWText::Ptr(TEXT("Enum.EWorldEventKind.DomainDeployed"));
	case EWorldEventKind::DomainRetracted:     return XWText::Ptr(TEXT("Enum.EWorldEventKind.DomainRetracted"));
	case EWorldEventKind::ErrandStarted:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.ErrandStarted"));
	case EWorldEventKind::ErrandAdvanced:      return XWText::Ptr(TEXT("Enum.EWorldEventKind.ErrandAdvanced"));
	case EWorldEventKind::ErrandExposed:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.ErrandExposed"));
	case EWorldEventKind::ErrandEnded:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.ErrandEnded"));
	case EWorldEventKind::EdictIssued:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.EdictIssued"));
	case EWorldEventKind::EdictDone:           return XWText::Ptr(TEXT("Enum.EWorldEventKind.EdictDone"));
	case EWorldEventKind::EdictDistorted:      return XWText::Ptr(TEXT("Enum.EWorldEventKind.EdictDistorted"));
	case EWorldEventKind::EdictRejected:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.EdictRejected"));
	case EWorldEventKind::EdictForced:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.EdictForced"));
	case EWorldEventKind::EdictExposed:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.EdictExposed"));
	case EWorldEventKind::SchemeEnded:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.SchemeEnded"));
	case EWorldEventKind::MemorialSubmitted:   return XWText::Ptr(TEXT("Enum.EWorldEventKind.MemorialSubmitted"));
	case EWorldEventKind::MemorialRescripted:  return XWText::Ptr(TEXT("Enum.EWorldEventKind.MemorialRescripted"));
	case EWorldEventKind::MemorialSeenThrough: return XWText::Ptr(TEXT("Enum.EWorldEventKind.MemorialSeenThrough"));
	case EWorldEventKind::Defied:              return XWText::Ptr(TEXT("Enum.EWorldEventKind.Defied"));
	case EWorldEventKind::DefiedForLove:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.DefiedForLove"));
	case EWorldEventKind::SpareVowed:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.SpareVowed"));
	case EWorldEventKind::PolicyEnacted:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.PolicyEnacted"));
	case EWorldEventKind::PolicyRevoked:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.PolicyRevoked"));
	case EWorldEventKind::PolicyBlocked:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.PolicyBlocked"));
	case EWorldEventKind::FactionFormed:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.FactionFormed"));
	case EWorldEventKind::FactionPetition:     return XWText::Ptr(TEXT("Enum.EWorldEventKind.FactionPetition"));
	case EWorldEventKind::FactionEnded:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.FactionEnded"));
	case EWorldEventKind::InspectFound:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.InspectFound"));
	case EWorldEventKind::RemissionRequested:  return XWText::Ptr(TEXT("Enum.EWorldEventKind.RemissionRequested"));
	case EWorldEventKind::TaxYear:             return XWText::Ptr(TEXT("Enum.EWorldEventKind.TaxYear"));
	case EWorldEventKind::CityPlanEmptied:     return XWText::Ptr(TEXT("Enum.EWorldEventKind.CityPlanEmptied"));
	case EWorldEventKind::Fling:               return XWText::Ptr(TEXT("Enum.EWorldEventKind.Fling"));
	case EWorldEventKind::FellOut:             return XWText::Ptr(TEXT("Enum.EWorldEventKind.FellOut"));
	case EWorldEventKind::SwornOath:           return XWText::Ptr(TEXT("Enum.EWorldEventKind.SwornOath"));
	case EWorldEventKind::OathBroken:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.OathBroken"));
	case EWorldEventKind::SoulmateLost:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.SoulmateLost"));
	case EWorldEventKind::ForbiddenLoveFound:  return XWText::Ptr(TEXT("Enum.EWorldEventKind.ForbiddenLoveFound"));
	case EWorldEventKind::Adopted:             return XWText::Ptr(TEXT("Enum.EWorldEventKind.Adopted"));
	case EWorldEventKind::PactChanged:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.PactChanged"));
	case EWorldEventKind::SacrificePlea:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.SacrificePlea"));
	case EWorldEventKind::MoraleBroke:         return XWText::Ptr(TEXT("Enum.EWorldEventKind.MoraleBroke"));
	case EWorldEventKind::MoraleInspired:      return XWText::Ptr(TEXT("Enum.EWorldEventKind.MoraleInspired"));
	case EWorldEventKind::Captured:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.Captured"));
	case EWorldEventKind::CaptiveFreed:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.CaptiveFreed"));
	case EWorldEventKind::FledSacrifice:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.FledSacrifice"));
	case EWorldEventKind::CitySacked:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.CitySacked"));
	case EWorldEventKind::FactionBacklash:     return XWText::Ptr(TEXT("Enum.EWorldEventKind.FactionBacklash"));
	case EWorldEventKind::ItemBought:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.ItemBought"));
	case EWorldEventKind::ItemSold:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.ItemSold"));
	case EWorldEventKind::ItemAuctioned:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.ItemAuctioned"));
	case EWorldEventKind::Born:                return XWText::Ptr(TEXT("Enum.EWorldEventKind.Born"));
	case EWorldEventKind::Unsealed:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.Unsealed"));
	case EWorldEventKind::AdamFreed:           return XWText::Ptr(TEXT("Enum.EWorldEventKind.AdamFreed"));
	case EWorldEventKind::CityPacified:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.CityPacified"));
	case EWorldEventKind::DutyTakenOver:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.DutyTakenOver"));
	case EWorldEventKind::OfficialRetired:     return XWText::Ptr(TEXT("Enum.EWorldEventKind.OfficialRetired"));
	case EWorldEventKind::FiefVacant:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.FiefVacant"));
	case EWorldEventKind::BecameLovers:        return XWText::Ptr(TEXT("Enum.EWorldEventKind.BecameLovers"));
	case EWorldEventKind::CivMet:              return XWText::Ptr(TEXT("Enum.EWorldEventKind.CivMet"));
	case EWorldEventKind::Married:             return XWText::Ptr(TEXT("Enum.EWorldEventKind.Married"));
	case EWorldEventKind::Divorced:            return XWText::Ptr(TEXT("Enum.EWorldEventKind.Divorced"));
	case EWorldEventKind::FamilyFounded:       return XWText::Ptr(TEXT("Enum.EWorldEventKind.FamilyFounded"));
	case EWorldEventKind::FamilyHeadChanged:   return XWText::Ptr(TEXT("Enum.EWorldEventKind.FamilyHeadChanged"));
	case EWorldEventKind::EraChanged:          return XWText::Ptr(TEXT("Enum.EWorldEventKind.EraChanged"));
	default:                                   return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetWorldEventKindName */
const TCHAR* GetWorldEventKindId(EWorldEventKind Value)
{
	switch (Value)
	{
	case EWorldEventKind::Attacked: return TEXT("Attacked");
	case EWorldEventKind::Downed: return TEXT("Downed");
	case EWorldEventKind::Rescued: return TEXT("Rescued");
	case EWorldEventKind::Executed: return TEXT("Executed");
	case EWorldEventKind::EnteredBattle: return TEXT("EnteredBattle");
	case EWorldEventKind::LeftBattle: return TEXT("LeftBattle");
	case EWorldEventKind::Promoted: return TEXT("Promoted");
	case EWorldEventKind::PreachDone: return TEXT("PreachDone");
	case EWorldEventKind::PreachInterrupted: return TEXT("PreachInterrupted");
	case EWorldEventKind::ExploreDone: return TEXT("ExploreDone");
	case EWorldEventKind::TrialDone: return TEXT("TrialDone");
	case EWorldEventKind::ExploreFound: return TEXT("ExploreFound");
	case EWorldEventKind::Deported: return TEXT("Deported");
	case EWorldEventKind::PickedUp: return TEXT("PickedUp");
	case EWorldEventKind::Built: return TEXT("Built");
	case EWorldEventKind::ProjectDelivered: return TEXT("ProjectDelivered");
	case EWorldEventKind::PopulationChanged: return TEXT("PopulationChanged");
	case EWorldEventKind::BorderGrew: return TEXT("BorderGrew");
	case EWorldEventKind::CityAttacked: return TEXT("CityAttacked");
	case EWorldEventKind::ImprovementPillaged: return TEXT("ImprovementPillaged");
	case EWorldEventKind::TradeRouteOpened: return TEXT("TradeRouteOpened");
	case EWorldEventKind::TradeRouteEnded: return TEXT("TradeRouteEnded");
	case EWorldEventKind::CityFounded: return TEXT("CityFounded");
	case EWorldEventKind::ResearchDone: return TEXT("ResearchDone");
	case EWorldEventKind::DealOffered: return TEXT("DealOffered");
	case EWorldEventKind::DealAccepted: return TEXT("DealAccepted");
	case EWorldEventKind::DealBroken: return TEXT("DealBroken");
	case EWorldEventKind::AgreementExpired: return TEXT("AgreementExpired");
	case EWorldEventKind::DelegationArrived: return TEXT("DelegationArrived");
	case EWorldEventKind::Chronicle: return TEXT("Chronicle");
	case EWorldEventKind::Evaded: return TEXT("Evaded");
	case EWorldEventKind::Sheltered: return TEXT("Sheltered");
	case EWorldEventKind::PreachStarted: return TEXT("PreachStarted");
	case EWorldEventKind::CityChangedHands: return TEXT("CityChangedHands");
	case EWorldEventKind::GodGazed: return TEXT("GodGazed");
	case EWorldEventKind::Cheated: return TEXT("Cheated");
	case EWorldEventKind::RivalFound: return TEXT("RivalFound");
	case EWorldEventKind::GovernorAppointed: return TEXT("GovernorAppointed");
	case EWorldEventKind::BeliefChanged: return TEXT("BeliefChanged");
	case EWorldEventKind::DomainDeployed: return TEXT("DomainDeployed");
	case EWorldEventKind::DomainRetracted: return TEXT("DomainRetracted");
	case EWorldEventKind::ErrandStarted: return TEXT("ErrandStarted");
	case EWorldEventKind::ErrandAdvanced: return TEXT("ErrandAdvanced");
	case EWorldEventKind::ErrandExposed: return TEXT("ErrandExposed");
	case EWorldEventKind::ErrandEnded: return TEXT("ErrandEnded");
	case EWorldEventKind::EdictIssued: return TEXT("EdictIssued");
	case EWorldEventKind::EdictDone: return TEXT("EdictDone");
	case EWorldEventKind::EdictDistorted: return TEXT("EdictDistorted");
	case EWorldEventKind::EdictRejected: return TEXT("EdictRejected");
	case EWorldEventKind::EdictForced: return TEXT("EdictForced");
	case EWorldEventKind::EdictExposed: return TEXT("EdictExposed");
	case EWorldEventKind::SchemeEnded: return TEXT("SchemeEnded");
	case EWorldEventKind::MemorialSubmitted: return TEXT("MemorialSubmitted");
	case EWorldEventKind::MemorialRescripted: return TEXT("MemorialRescripted");
	case EWorldEventKind::MemorialSeenThrough: return TEXT("MemorialSeenThrough");
	case EWorldEventKind::Defied: return TEXT("Defied");
	case EWorldEventKind::DefiedForLove: return TEXT("DefiedForLove");
	case EWorldEventKind::SpareVowed: return TEXT("SpareVowed");
	case EWorldEventKind::PolicyEnacted: return TEXT("PolicyEnacted");
	case EWorldEventKind::PolicyRevoked: return TEXT("PolicyRevoked");
	case EWorldEventKind::PolicyBlocked: return TEXT("PolicyBlocked");
	case EWorldEventKind::FactionFormed: return TEXT("FactionFormed");
	case EWorldEventKind::FactionPetition: return TEXT("FactionPetition");
	case EWorldEventKind::FactionEnded: return TEXT("FactionEnded");
	case EWorldEventKind::InspectFound: return TEXT("InspectFound");
	case EWorldEventKind::RemissionRequested: return TEXT("RemissionRequested");
	case EWorldEventKind::TaxYear: return TEXT("TaxYear");
	case EWorldEventKind::CityPlanEmptied: return TEXT("CityPlanEmptied");
	case EWorldEventKind::Fling: return TEXT("Fling");
	case EWorldEventKind::FellOut: return TEXT("FellOut");
	case EWorldEventKind::SwornOath: return TEXT("SwornOath");
	case EWorldEventKind::OathBroken: return TEXT("OathBroken");
	case EWorldEventKind::SoulmateLost: return TEXT("SoulmateLost");
	case EWorldEventKind::ForbiddenLoveFound: return TEXT("ForbiddenLoveFound");
	case EWorldEventKind::Adopted: return TEXT("Adopted");
	case EWorldEventKind::PactChanged: return TEXT("PactChanged");
	case EWorldEventKind::SacrificePlea: return TEXT("SacrificePlea");
	case EWorldEventKind::MoraleBroke: return TEXT("MoraleBroke");
	case EWorldEventKind::MoraleInspired: return TEXT("MoraleInspired");
	case EWorldEventKind::Captured: return TEXT("Captured");
	case EWorldEventKind::CaptiveFreed: return TEXT("CaptiveFreed");
	case EWorldEventKind::FledSacrifice: return TEXT("FledSacrifice");
	case EWorldEventKind::CitySacked: return TEXT("CitySacked");
	case EWorldEventKind::FactionBacklash: return TEXT("FactionBacklash");
	case EWorldEventKind::ItemBought: return TEXT("ItemBought");
	case EWorldEventKind::ItemSold: return TEXT("ItemSold");
	case EWorldEventKind::ItemAuctioned: return TEXT("ItemAuctioned");
	case EWorldEventKind::Born: return TEXT("Born");
	case EWorldEventKind::Unsealed: return TEXT("Unsealed");
	case EWorldEventKind::AdamFreed: return TEXT("AdamFreed");
	case EWorldEventKind::CityPacified: return TEXT("CityPacified");
	case EWorldEventKind::DutyTakenOver: return TEXT("DutyTakenOver");
	case EWorldEventKind::OfficialRetired: return TEXT("OfficialRetired");
	case EWorldEventKind::FiefVacant: return TEXT("FiefVacant");
	case EWorldEventKind::BecameLovers: return TEXT("BecameLovers");
	case EWorldEventKind::CivMet: return TEXT("CivMet");
	case EWorldEventKind::Married: return TEXT("Married");
	case EWorldEventKind::Divorced: return TEXT("Divorced");
	case EWorldEventKind::FamilyFounded: return TEXT("FamilyFounded");
	case EWorldEventKind::FamilyHeadChanged: return TEXT("FamilyHeadChanged");
	case EWorldEventKind::EraChanged: return TEXT("EraChanged");
	default: return TEXT("?");
	}
}

namespace XWEvents
{

namespace
{
	TArray<FEventListener>& EventListeners() { static TArray<FEventListener> List; return List; }
	TArray<FSignalListener>& SignalListeners() { static TArray<FSignalListener> List; return List; }
	TArray<FDeathListener>& DeathListeners() { static TArray<FDeathListener> List; return List; }
}

TArray<FEventListener>& RawListeners() { static TArray<FEventListener> List; return List; }

void AddRawListener(FEventListener Listener)
{
	if (Listener) { RawListeners().AddUnique(Listener); }
}

void AddListener(FEventListener Listener)
{
	if (Listener) { EventListeners().Add(Listener); }
}

void AddSignalListener(FSignalListener Listener)
{
	if (Listener) { SignalListeners().Add(Listener); }
}

void AddDeathListener(FDeathListener Listener)
{
	if (Listener) { DeathListeners().Add(Listener); }
}

void NoteDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
{
	for (FDeathListener Listener : DeathListeners()) { Listener(World, Dead, Slayer, Cause); }
}

void Signal(FXWWorld& World, const TCHAR* Name, FPersonHandle Subject)
{
	const FString SignalName(Name);
	for (FSignalListener Listener : SignalListeners()) { Listener(World, SignalName, Subject); }
}

void Note(FXWWorld& World, FWorldEvent&& Event)
{
	Event.Turn = World.GetCurrentTurn();
	for (FEventListener Listener : RawListeners()) { Listener(World, Event); }   // 观战记录（C3 第 19 步）：逐条、合并之前
	const FEntityRegistry& Entities = World.GetEntities();

	// 挨打 / 城防挨打：同一回合同一对人合并（一次出手可能打好几下）
	if (Event.Kind == EWorldEventKind::Attacked || Event.Kind == EWorldEventKind::CityAttacked)
	{
		for (int32 I = World.RecentEvents.Num() - 1; I >= 0 && World.RecentEvents[I].Turn == Event.Turn; --I)
		{
			FWorldEvent& Old = World.RecentEvents[I];
			if (Old.Kind == Event.Kind && Old.Person == Event.Person && Old.Other == Event.Other)
			{
				Old.Amount += Event.Amount;
				++Old.Count;
				return;
			}
		}
		Event.Count = 1;
	}

	// 名字当场快照：主角取人 > 城 > 文明，对方取人 > 文明
	const FPerson* Person = Entities.FindPerson(Event.Person);
	const FCity* City = World.GetCities().Find(Event.City);
	if (Event.SubjectName.IsEmpty())
	{
		if (Person) { Event.SubjectName = Person->Name; }
		else if (City) { Event.SubjectName = City->Name; }
		else if (const FCivilization* Civ = Entities.FindCivilization(Event.Civ)) { Event.SubjectName = Civ->Name; }
	}
	if (Event.OtherName.IsEmpty())
	{
		if (const FPerson* Other = Entities.FindPerson(Event.Other)) { Event.OtherName = Other->Name; }
		else if (const FCivilization* OtherCiv = Entities.FindCivilization(Event.OtherCiv)) { Event.OtherName = OtherCiv->Name; }
	}
	if (!Event.Civ.IsSet())
	{
		if (Person) { Event.Civ = Person->Civilization; }
		else if (City) { Event.Civ = City->Civilization; }
	}
	if (Event.Tile == INDEX_NONE)
	{
		if (Person && Person->IsOnMap()) { Event.Tile = Person->TileIndex; }
		else if (City) { Event.Tile = City->CenterTile; }
	}
	for (FEventListener Listener : EventListeners()) { Listener(World, Event); }   // 人际（关系与经历，N18：经历 L8a 起并进人际事件表）、剧情引擎等订阅在这里（解耦 J2）
	World.RecentEvents.Add(MoveTemp(Event));
}

void Prune(FXWWorld& World, int32 KeepTurns)
{
	const int32 Oldest = World.GetCurrentTurn() - FMath::Max(1, KeepTurns) + 1;
	World.RecentEvents.RemoveAll([Oldest](const FWorldEvent& E) { return E.Turn < Oldest; });
}

} // namespace XWEvents

FXWEventListenerRegistrar::FXWEventListenerRegistrar(XWEvents::FEventListener OnEvent, XWEvents::FSignalListener OnSignal, XWEvents::FDeathListener OnDeath)
{
	XWEvents::AddListener(OnEvent);
	XWEvents::AddSignalListener(OnSignal);
	XWEvents::AddDeathListener(OnDeath);
}
