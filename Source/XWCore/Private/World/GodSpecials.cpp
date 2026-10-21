// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/GodSpecials.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodTypes.h"
#include "Progress/ProgressTree.h"
#include "World/XWWorld.h"

namespace XWGodSpecials
{

namespace
{
	FName PathwayOf(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		return C ? C->Pathway : FName();
	}

	FName BuildingReplaced(FName Id) { const FBuildingDef* Def = XWBuilding::Find(Id); return Def ? Def->Replaces : FName(); }

	FXWReplacedRegistrar GBuildingReplaced(EUnlockType::Building, &BuildingReplaced);

	/** 跨表：UniqueTo 要是途径表里的途径 */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("God specials"), [](TArray<FString>& OutErrors)
			{
				for (const FBuildingDef& D : XWBuilding::GetAll())
				{
					if (!D.UniqueTo.IsNone() && !XWPantheonContent::FindPathway(D.UniqueTo))
					{
						OutErrors.Add(FString::Printf(TEXT("Buildings.csv building \"%s\" UniqueTo \"%s\" is not a pathway"), *D.Id.ToString(), *D.UniqueTo.ToString()));
					}
				}
			});
		}
	} GCheck;
}

bool IsBuildingAvailable(const FXWWorld& World, FCivilizationHandle Civ, FName BuildingId)
{
	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	if (!Def) { return true; }
	const FName Pathway = PathwayOf(World, Civ);
	if (!Def->UniqueTo.IsNone()) { return Def->UniqueTo == Pathway; }
	if (Pathway.IsNone()) { return true; }
	for (const FBuildingDef& Other : XWBuilding::GetAll())   // 本国的特色替换了它
	{
		if (Other.UniqueTo == Pathway && Other.Replaces == BuildingId) { return false; }
	}
	return true;
}

FName ResolveBuilding(const FXWWorld& World, FCivilizationHandle Civ, FName BuildingId)
{
	const FName Pathway = PathwayOf(World, Civ);
	if (BuildingId.IsNone() || Pathway.IsNone()) { return BuildingId; }
	for (const FBuildingDef& Other : XWBuilding::GetAll())
	{
		if (Other.UniqueTo == Pathway && Other.Replaces == BuildingId) { return Other.Id; }
	}
	return BuildingId;
}

} // namespace XWGodSpecials
