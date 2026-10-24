// Copyright Epic Games, Inc. All Rights Reserved.

// 建城规划（第一版落地 L4-8；规则见 CityPlans.h）

#include "World/CityPlans.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "World/Governor.h"
#include "World/Wonders.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

const TCHAR* GetCityPlanKindId(ECityPlanKind Kind)
{
	switch (Kind)
	{
	case ECityPlanKind::District: return TEXT("District");
	case ECityPlanKind::Building: return TEXT("Building");
	case ECityPlanKind::Wonder: return TEXT("Wonder");
	default: return TEXT("None");
	}
}

namespace XWCityPlans
{
namespace
{
	XWCityPlans::FPlanSuggester& Suggester() { static XWCityPlans::FPlanSuggester S = nullptr; return S; }

	bool DistrictTypeOf(FName Id, EDistrictType& Out) { return XWData::FindEnumByName(Id.ToString(), &GetDistrictTypeId, Out); }
}

const FCityPlan* Find(const FXWWorld& World, FCityHandle City)
{
	return World.CityPlans.Cities.Find(City);
}

const FCityPlan* FindProposed(const FXWWorld& World, FCityHandle City)
{
	return World.CityPlans.Proposed.Find(City);
}

void Insert(FXWWorld& World, FCityHandle City, const FCityPlanItem& Item, int32 Index)
{
	TArray<FCityPlanItem>& Items = World.CityPlans.Cities.FindOrAdd(City).Items;
	Items.Remove(Item);
	Items.Insert(Item, FMath::Clamp(Index, 0, Items.Num()));
}

void Set(FXWWorld& World, FCityHandle City, const FCityPlan& Plan)
{
	World.CityPlans.Cities.Add(City, Plan);
}

void Clear(FXWWorld& World, FCityHandle City)
{
	World.CityPlans.Cities.Remove(City);
}

void SetProposed(FXWWorld& World, FCityHandle City, const FCityPlan& Plan)
{
	World.CityPlans.Proposed.Add(City, Plan);
}

bool AdoptProposed(FXWWorld& World, FCityHandle City)
{
	FCityPlan Plan;
	if (!World.CityPlans.Proposed.RemoveAndCopyValue(City, Plan)) { return false; }
	Set(World, City, Plan);
	return true;
}

bool IsDone(const FXWWorld& World, FCityHandle City, const FCityPlanItem& Item)
{
	const FDistrictRegistry& Districts = World.GetDistricts();
	switch (Item.Kind)
	{
	case ECityPlanKind::District:
	{
		EDistrictType Type;
		if (!DistrictTypeOf(Item.Id, Type)) { return true; }   // 表里没了：当作做完
		if (Item.Tile != INDEX_NONE)
		{
			const FDistrict* D = Districts.Find(Districts.GetDistrictAt(Item.Tile));
			return D && D->Type == Type;
		}
		return Districts.HasDistrictTypeInCity(City, Type);
	}
	case ECityPlanKind::Building:
	{
		if (!XWBuilding::Find(Item.Id)) { return true; }
		TArray<FDistrictHandle> Mine;
		Districts.GetDistrictsOf(City, Mine);
		for (FDistrictHandle H : Mine) { const FDistrict* D = Districts.Find(H); if (D && D->HasBuilding(Item.Id)) { return true; } }
		return false;
	}
	case ECityPlanKind::Wonder:
	{
		if (!XWWonder::Find(Item.Id)) { return true; }
		for (const TPair<int32, FName>& W : World.GetMap().GetConstructedWonders()) { if (W.Value == Item.Id) { return true; } }   // 谁建的都算：神迹只有一座
		return false;
	}
	default: return true;
	}
}

bool IsKnown(const FCityPlanItem& Item)
{
	EDistrictType Type;
	switch (Item.Kind)
	{
	case ECityPlanKind::District: return DistrictTypeOf(Item.Id, Type) && Item.Tile != INDEX_NONE;
	case ECityPlanKind::Building: return XWBuilding::Find(Item.Id) != nullptr;
	case ECityPlanKind::Wonder: return XWWonder::Find(Item.Id) != nullptr && Item.Tile != INDEX_NONE;
	default: return false;
	}
}

FString Describe(const FCityPlanItem& Item)
{
	FString Name = Item.Id.ToString();
	EDistrictType Type;
	if (Item.Kind == ECityPlanKind::District && DistrictTypeOf(Item.Id, Type)) { Name = GetDistrictTypeName(Type); }
	if (Item.Kind == ECityPlanKind::Building) { if (const FBuildingDef* D = XWBuilding::Find(Item.Id)) { Name = D->DisplayName; } }
	if (Item.Kind == ECityPlanKind::Wonder) { if (const FWonderDef* D = XWWonder::Find(Item.Id)) { Name = D->DisplayName; } }
	return Item.Tile != INDEX_NONE ? FString::Printf(TEXT("%s (%d)"), *Name, Item.Tile) : Name;
}

void SetSuggester(FPlanSuggester InSuggester)
{
	Suggester() = InSuggester;
}

void Suggest(const FXWWorld& World, FCityHandle City, TArray<FCityPlanItem>& Out)
{
	Out.Reset();
	if (Suggester()) { Suggester()(World, City, Out); }
}

void TickTurn(FXWWorld& World)
{
	// 主角的国新有的分城（建的、打下的）：有城主了就当作规划排空，城主递第一本营建献策（N5b）
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	for (FCityHandle H : All)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || City->bIsCapital || !World.IsPlayerControlled(City->Civilization) || World.CityPlans.Cities.Contains(H) || !XWGovernor::GetGovernor(World, *City).IsSet()) { continue; }
		World.CityPlans.Cities.Add(H);
		FWorldEvent E;
		E.Kind = EWorldEventKind::CityPlanEmptied;
		E.Civ = City->Civilization;
		E.City = H;
		XWEvents::Note(World, MoveTemp(E));
	}

	TArray<FCityHandle> Keys;
	World.CityPlans.Cities.GetKeys(Keys);
	Keys.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });   // 确定的顺序
	for (FCityHandle H : Keys)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City) { World.CityPlans.Cities.Remove(H); World.CityPlans.Proposed.Remove(H); continue; }
		TArray<FCityPlanItem>& Items = World.CityPlans.Cities[H].Items;
		if (Items.Num() == 0) { continue; }
		Items.RemoveAll([&World, H](const FCityPlanItem& I) { return IsDone(World, H, I); });
		if (Items.Num() > 0) { continue; }
		FWorldEvent E;
		E.Kind = EWorldEventKind::CityPlanEmptied;
		E.Civ = City->Civilization;
		E.City = H;
		XWEvents::Note(World, MoveTemp(E));
	}
}

} // namespace XWCityPlans
