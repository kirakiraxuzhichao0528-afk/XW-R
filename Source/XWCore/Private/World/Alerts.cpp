// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Alerts.h"

#include "Entity/EntityRegistry.h"
#include "World/Captives.h"
#include "World/Commerce.h"
#include "World/Disasters.h"
#include "World/Errands.h"
#include "World/Factions.h"
#include "World/Holdings.h"
#include "World/Institutions.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/OuterGods.h"
#include "World/Oracles.h"
#include "World/Relations.h"
#include "World/Revenue.h"
#include "World/Sequence.h"
#include "World/XWWorld.h"

namespace XWAlerts
{

namespace
{
	/** 朋党不满满了就递联名上书（`Factions.cpp`：满 100）；「将满」= 四等分的最后一档 */
	constexpr float DiscontentFull = 100.0f;
	constexpr float DiscontentNearShare = 0.75f;

	FAlertLine& Line(TArray<FAlertLine>& Out, const TCHAR* Kind, bool bRed)
	{
		FAlertLine& L = Out.AddDefaulted_GetRef();
		L.Kind = Kind;
		L.bRed = bRed;
		return L;
	}
	void Drop(TArray<FAlertLine>& Out) { if (Out.Num() > 0 && Out.Last().Items.Num() == 0) { Out.Pop(); } }

	/** 可晋升的名单：逐人查关卡不便宜，界面每半秒问一次、地图层每帧问 → 按世界、国、回合、指令序号、人数缓存（下了任何一条指令就重算，代码规范 A6） */
	const TArray<FPersonHandle>& Promotable(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FPersonHandle>& People)
	{
		static const FXWWorld* LastWorld = nullptr;
		static FCivilizationHandle LastCiv;
		static int32 LastTurn = INDEX_NONE;
		static int32 LastSeq = INDEX_NONE;
		static int32 LastNum = INDEX_NONE;
		static TArray<FPersonHandle> Cached;
		if (LastWorld == &World && LastCiv == Civ && LastTurn == World.GetCurrentTurn() && LastSeq == World.NextCommandSeq && LastNum == People.Num()) { return Cached; }
		LastWorld = &World; LastCiv = Civ; LastTurn = World.GetCurrentTurn(); LastSeq = World.NextCommandSeq; LastNum = People.Num();
		Cached.Reset();
		TArray<XWSequence::FPromotionGate> Gates;
		for (FPersonHandle H : People)
		{
			if (XWSequence::GetPromotionGates(World, H, Gates) == ESequenceRank::Num || Gates.Num() == 0) { continue; }
			bool bAll = true;
			for (const XWSequence::FPromotionGate& G : Gates) { if (!G.bMet) { bAll = false; break; } }
			if (bAll) { Cached.Add(H); }
		}
		return Cached;
	}
}

/** 红的几行：交战、被围、饥荒、差事败露、火山、外神征兆、神谕反噬 */
static void CollectRed(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FCityHandle>& Cities, TArray<FAlertLine>& Out)
{
	{
		FAlertLine& L = Line(Out, TEXT("War"), true);
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle Other, const FCivilization&)
		{
			if (Other != Civ && XWRelations::GetState(World, Civ, Other) == EDiplomaticState::War) { FAlertItem I; I.Civ = Other; L.Items.Add(I); }
		});
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("Siege"), true);
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (City && City->SiegeStartTurn != INDEX_NONE) { FAlertItem I; I.City = CH; I.Civ = City->SiegeAttacker; I.Tile = City->CenterTile; L.Items.Add(I); }
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("Starving"), true);
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (City && City->bStarving) { FAlertItem I; I.City = CH; L.Items.Add(I); }
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("ErrandExposed"), true);
		const FHolder Treasury = FHolder::Treasury(Civ);
		for (const FErrand& E : World.Errands.List)
		{
			if (E.Status != EErrandStatus::Active || E.Exposures <= 0 || !(E.Beneficiary == Treasury)) { continue; }
			FAlertItem I; I.Errand = E.Id; I.Id = E.Kind; I.Person = E.Leader; I.Count = E.Exposures; L.Items.Add(I);
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("Volcano"), true);
		TArray<int32> Volcanoes;
		World.Disasters.ActiveVolcanoes.GetKeys(Volcanoes);
		Volcanoes.Sort();   // 按格号挑第一座（CS-10-01）
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (!City || XWModifiers::Get(World, FModifierTarget::OfCity(CH), TEXT("VolcanoWarningTurns")).Best <= 0.0f) { continue; }
			for (const int32 Volcano : Volcanoes)
			{
				if (World.GetGrid().GetDistance(City->CenterTile, Volcano) <= 3) { FAlertItem I; I.City = CH; I.Tile = Volcano; L.Items.Add(I); break; }
			}
		}
		Drop(Out);
	}
	{
		const int32 Omen = XWOuterGods::GetOmenTile(World);
		if (Omen != INDEX_NONE) { FAlertLine& L = Line(Out, TEXT("OuterOmen"), true); FAlertItem I; I.Tile = Omen; L.Items.Add(I); }
	}
	if (XWOracles::WillBacklash(World))
	{
		FAlertLine& L = Line(Out, TEXT("OracleBacklash"), true);
		L.Items.AddDefaulted();
	}
}

/** 金的几行：欠俸、朋党不满、贪墨败露、囚、机构缺主事、拍卖被压价、可晋升 */
static void CollectGold(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FCityHandle>& Cities, TArray<FAlertLine>& Out)
{
	TArray<FPersonHandle> People;
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P) { if (P.Civilization == Civ && !P.IsMonster()) { People.Add(H); } });
	{
		FAlertLine& L = Line(Out, TEXT("Arrears"), false);
		for (FPersonHandle H : People)
		{
			for (FCityHandle CH : Cities)
			{
				const int32 Years = XWRevenue::GetArrears(World, H, CH);
				if (Years > 0) { FAlertItem I; I.Person = H; I.City = CH; I.Count = Years; L.Items.Add(I); }
			}
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("FactionDiscontent"), false);
		for (const FFactionState& F : World.Factions.List)
		{
			if (F.Civ != Civ || XWFactions::GetDiscontent(World, F.Org) < DiscontentFull * DiscontentNearShare) { continue; }
			FAlertItem I; I.Org = F.Org; I.Person = XWFactions::GetHead(World, F.Org); I.Amount = XWFactions::GetDiscontent(World, F.Org); L.Items.Add(I);
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("GraftExposed"), false);
		for (FPersonHandle H : People)
		{
			const float Amount = XWRevenue::GetExposed(World, H);
			if (Amount > 0.0f) { FAlertItem I; I.Person = H; I.Amount = Amount; L.Items.Add(I); }
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("Captives"), false);
		for (FCityHandle CH : Cities)
		{
			TArray<FPersonHandle> Held;
			XWCaptives::GetCaptivesIn(World, CH, Held);
			if (Held.Num() > 0) { FAlertItem I; I.City = CH; I.Count = Held.Num(); I.Person = Held[0]; L.Items.Add(I); }
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("HeadVacant"), false);
		for (const FInstitutionDef& D : XWInstitutions::GetAll())
		{
			if (XWInstitutions::IsFounded(World, Civ, D.Id) && !XWOffices::GetHead(World, Civ, D.Id).IsSet()) { FAlertItem I; I.Id = D.Id; L.Items.Add(I); }
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("Outbid"), false);
		for (const FAuctionBid& B : World.Commerce.Bids)
		{
			const FPerson* P = World.GetEntities().FindPerson(B.Bidder);
			if (!P || P->Civilization != Civ || B.Amount <= 0.0f) { continue; }
			float Best = 0.0f;
			for (const FAuctionBid& O : World.Commerce.Bids) { if (O.Lot == B.Lot) { Best = FMath::Max(Best, O.Amount); } }
			if (Best > B.Amount) { FAlertItem I; I.Person = B.Bidder; I.Lot = B.Lot; I.Amount = B.Amount; L.Items.Add(I); }
		}
		Drop(Out);
	}
	{
		FAlertLine& L = Line(Out, TEXT("Promotable"), false);
		for (FPersonHandle H : Promotable(World, Civ, People)) { FAlertItem I; I.Person = H; L.Items.Add(I); }
		Drop(Out);
	}
}

void Collect(const FXWWorld& World, FCivilizationHandle Civ, TArray<FAlertLine>& Out)
{
	Out.Reset();
	if (!Civ.IsSet()) { return; }
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);

	// --- 红 ---
	CollectRed(World, Civ, Cities, Out);

	// --- 金 ---
	CollectGold(World, Civ, Cities, Out);
}

} // namespace XWAlerts
