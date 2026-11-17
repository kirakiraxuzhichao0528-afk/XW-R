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
#include "World/Oracles.h"
#include "World/Relations.h"
#include "World/Revenue.h"
#include "World/XWWorld.h"

namespace XWAlerts
{

namespace
{
	/** 朋党不满满了就递联名上书（`Factions.cpp`：满 100）；「将满」= 四等分的最后一档（9-10 甲） */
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
}

void Collect(const FXWWorld& World, FCivilizationHandle Civ, TArray<FAlertLine>& Out)
{
	Out.Reset();
	if (!Civ.IsSet()) { return; }
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);

	// --- 红 ---
	{
		FAlertLine& L = Line(Out, TEXT("War"), true);
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle Other, const FCivilization&)
		{
			if (Other != Civ && XWRelations::GetState(World, Civ, Other) == EDiplomaticState::War) { FAlertItem I; I.Civ = Other; L.Items.Add(I); }
		});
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
		for (FCityHandle CH : Cities)
		{
			const FCity* City = World.GetCities().Find(CH);
			if (!City || XWModifiers::Get(World, FModifierTarget::OfCity(CH), TEXT("VolcanoWarningTurns")).Best <= 0.0f) { continue; }
			for (const TPair<int32, int32>& V : World.Disasters.ActiveVolcanoes)
			{
				if (World.GetGrid().GetDistance(City->CenterTile, V.Key) <= 3) { FAlertItem I; I.City = CH; I.Tile = V.Key; L.Items.Add(I); break; }
			}
		}
		Drop(Out);
	}
	if (XWOracles::WillBacklash(World))
	{
		FAlertLine& L = Line(Out, TEXT("OracleBacklash"), true);
		L.Items.AddDefaulted();
	}

	// --- 金 ---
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
}

} // namespace XWAlerts
