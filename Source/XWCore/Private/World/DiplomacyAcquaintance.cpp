// Copyright Epic Games, Inc. All Rights Reserved.

// 外交 · 认识：两国怎样算认识（看见、领土、交战、使节、通商、交易）、每回合补记、年头听闻。

#include "World/Diplomacy.h"
#include "World/DiplomacyShared.h"
#include "Core/XWLog.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Aging.h"
#include "World/Network.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWDiplomacy
{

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
}

namespace Shared
{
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

} // namespace XWDiplomacy
