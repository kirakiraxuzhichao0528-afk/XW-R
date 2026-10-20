// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Territory.h"

#include "Entity/CityRegistry.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/XWWorld.h"

namespace XWTerritory
{

namespace
{
	/** 关系种类：组织 → 城「控制」（`RelationKinds.csv`，资产模块） */
	const TCHAR* ControlsKind = TEXT("Controls");

	/** 交给加成骨架：同属一片领地的城（条目标「作用到领地」的铺开用） */
	void SharedForModifiers(const FXWWorld& World, FCityHandle City, TArray<FCityHandle>& Out)
	{
		GetSharedTerritory(World, City, Out);
	}

	FXWModifierTerritoryRegistrar GTerritoryLookup(&SharedForModifiers);
}

bool SetControl(FXWWorld& World, int32 Organization, FCityHandle City, bool bOn, FName Reason)
{
	if (!World.Network.Organizations.IsValidIndex(Organization) || !World.GetCities().Find(City)) { return false; }
	return XWNetwork::SetLabel(World, FNetNode::OfOrganization(Organization), ControlsKind, FNetNode::Of(City), bOn, Reason);
}

void GetCities(const FXWWorld& World, int32 Organization, TArray<FCityHandle>& Out)
{
	Out.Reset();
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::OfOrganization(Organization));
	if (!Book) { return; }
	for (const FRelationTie& Tie : Book->Ties)
	{
		const FCityHandle City = Tie.Target.AsCity();
		if (City.IsSet() && Tie.HasLabel(ControlsKind) && World.GetCities().Find(City)) { Out.Add(City); }
	}
	Out.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });
}

void GetControllers(const FXWWorld& World, FCityHandle City, TArray<int32>& Out)
{
	Out.Reset();
	const FNetNode Node = FNetNode::Of(City);
	for (int32 Org = 0; Org < World.Network.Organizations.Num(); ++Org)
	{
		if (XWNetwork::HasLabel(World, FNetNode::OfOrganization(Org), ControlsKind, Node)) { Out.Add(Org); }
	}
}

void GetSharedTerritory(const FXWWorld& World, FCityHandle City, TArray<FCityHandle>& Out)
{
	Out.Reset();
	TArray<int32> Orgs;
	GetControllers(World, City, Orgs);
	TArray<FCityHandle> Cities;
	for (int32 Org : Orgs)
	{
		GetCities(World, Org, Cities);
		for (FCityHandle C : Cities) { if (C != City) { Out.AddUnique(C); } }
	}
	Out.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });
}

} // namespace XWTerritory
