// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/WorldEvents.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Experience.h"
#include "World/XWWorld.h"

const TCHAR* GetWorldEventKindName(EWorldEventKind Kind)
{
	switch (Kind)
	{
	case EWorldEventKind::Attacked:            return TEXT("挨打");
	case EWorldEventKind::Downed:              return TEXT("倒下");
	case EWorldEventKind::Rescued:             return TEXT("被救");
	case EWorldEventKind::Executed:            return TEXT("被处决");
	case EWorldEventKind::EnteredBattle:       return TEXT("进入交战");
	case EWorldEventKind::LeftBattle:          return TEXT("离开交战");
	case EWorldEventKind::Promoted:            return TEXT("晋升");
	case EWorldEventKind::PreachDone:          return TEXT("传教完成");
	case EWorldEventKind::PreachInterrupted:   return TEXT("传教被打断");
	case EWorldEventKind::ExploreDone:         return TEXT("探查完");
	case EWorldEventKind::TrialDone:           return TEXT("闯神迹");
	case EWorldEventKind::Deported:            return TEXT("被送出境");
	case EWorldEventKind::PickedUp:            return TEXT("捡到东西");
	case EWorldEventKind::Built:               return TEXT("建成");
	case EWorldEventKind::ProjectDelivered:    return TEXT("项目交付");
	case EWorldEventKind::PopulationChanged:   return TEXT("人口变化");
	case EWorldEventKind::BorderGrew:          return TEXT("扩边");
	case EWorldEventKind::CityAttacked:        return TEXT("城防挨打");
	case EWorldEventKind::ImprovementPillaged: return TEXT("改良被破坏");
	case EWorldEventKind::UnrestStarted:       return TEXT("信仰动荡开始");
	case EWorldEventKind::UnrestEnded:         return TEXT("信仰动荡结束");
	case EWorldEventKind::TradeRouteOpened:    return TEXT("商路建立");
	case EWorldEventKind::TradeRouteEnded:     return TEXT("商路结束");
	case EWorldEventKind::RogueSpawned:        return TEXT("冒出失控者");
	case EWorldEventKind::CityFounded:         return TEXT("建城");
	case EWorldEventKind::ResearchDone:        return TEXT("研究完成");
	case EWorldEventKind::DealOffered:         return TEXT("交易提议");
	case EWorldEventKind::DealAccepted:        return TEXT("交易成交");
	case EWorldEventKind::DealBroken:          return TEXT("违约");
	case EWorldEventKind::AgreementExpired:    return TEXT("协议到期");
	case EWorldEventKind::DelegationArrived:   return TEXT("代表团到达");
	case EWorldEventKind::Chronicle:           return TEXT("大事");
	case EWorldEventKind::Evaded:              return TEXT("规避");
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
	case EWorldEventKind::Deported: return TEXT("Deported");
	case EWorldEventKind::PickedUp: return TEXT("PickedUp");
	case EWorldEventKind::Built: return TEXT("Built");
	case EWorldEventKind::ProjectDelivered: return TEXT("ProjectDelivered");
	case EWorldEventKind::PopulationChanged: return TEXT("PopulationChanged");
	case EWorldEventKind::BorderGrew: return TEXT("BorderGrew");
	case EWorldEventKind::CityAttacked: return TEXT("CityAttacked");
	case EWorldEventKind::ImprovementPillaged: return TEXT("ImprovementPillaged");
	case EWorldEventKind::UnrestStarted: return TEXT("UnrestStarted");
	case EWorldEventKind::UnrestEnded: return TEXT("UnrestEnded");
	case EWorldEventKind::TradeRouteOpened: return TEXT("TradeRouteOpened");
	case EWorldEventKind::TradeRouteEnded: return TEXT("TradeRouteEnded");
	case EWorldEventKind::RogueSpawned: return TEXT("RogueSpawned");
	case EWorldEventKind::CityFounded: return TEXT("CityFounded");
	case EWorldEventKind::ResearchDone: return TEXT("ResearchDone");
	case EWorldEventKind::DealOffered: return TEXT("DealOffered");
	case EWorldEventKind::DealAccepted: return TEXT("DealAccepted");
	case EWorldEventKind::DealBroken: return TEXT("DealBroken");
	case EWorldEventKind::AgreementExpired: return TEXT("AgreementExpired");
	case EWorldEventKind::DelegationArrived: return TEXT("DelegationArrived");
	case EWorldEventKind::Chronicle: return TEXT("Chronicle");
	case EWorldEventKind::Evaded: return TEXT("Evaded");
	default: return TEXT("?");
	}
}

namespace XWEvents
{

void Note(FXWWorld& World, FWorldEvent&& Event)
{
	Event.Turn = World.GetCurrentTurn();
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
	XWExperience::OnEvent(World, Event);   // 经历账本（玩家介入 A-3e）：按 Experiences.csv 给相关的人记
	XWStoryEngine::OnEvent(World, Event);   // 碎片剧情的触发点（A-3f1）
	World.RecentEvents.Add(MoveTemp(Event));
}

void Prune(FXWWorld& World, int32 KeepTurns)
{
	const int32 Oldest = World.GetCurrentTurn() - FMath::Max(1, KeepTurns) + 1;
	World.RecentEvents.RemoveAll([Oldest](const FWorldEvent& E) { return E.Turn < Oldest; });
}

} // namespace XWEvents
