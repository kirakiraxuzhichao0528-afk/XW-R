// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/DistrictTypes.h"

#include "Core/XWText.h"
#include "Entity/BuildingTypes.h"

bool FDistrict::HasBuilding(FName Id) const
{
	const FBuildingDef* Here = XWBuilding::Find(Building);
	const FBuildingDef* Want = XWBuilding::Find(Id);
	return Here && Want && Here->Line == Want->Line && Here->Level >= Want->Level;
}

FName FDistrict::GetLine() const
{
	const FBuildingDef* Def = XWBuilding::Find(Building);
	return Def ? Def->Line : FName();
}

int32 FDistrict::GetLevel() const
{
	const FBuildingDef* Def = XWBuilding::Find(Building);
	return Def ? Def->Level : 0;
}

const TCHAR* GetPlacementResultName(EDistrictPlacementResult Result)
{
	switch (Result)
	{
	case EDistrictPlacementResult::Ok:                         return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.Ok"));
	case EDistrictPlacementResult::InvalidCity:                return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.InvalidCity"));
	case EDistrictPlacementResult::InvalidTile:                return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.InvalidTile"));
	case EDistrictPlacementResult::TooFarFromCenter:           return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TooFarFromCenter"));
	case EDistrictPlacementResult::NotOwnedByCity:             return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.NotOwnedByCity"));
	case EDistrictPlacementResult::TileAlreadyHasDistrict:     return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TileAlreadyHasDistrict"));
	case EDistrictPlacementResult::CityAlreadyHasThisDistrict: return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.CityAlreadyHasThisDistrict"));
	case EDistrictPlacementResult::TileIsCityCenter:           return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TileIsCityCenter"));
	case EDistrictPlacementResult::TerrainNotAllowed:          return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TerrainNotAllowed"));
	case EDistrictPlacementResult::PopulationTooLow:           return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.PopulationTooLow"));
	case EDistrictPlacementResult::TileHasWonder:              return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.TileHasWonder"));
	case EDistrictPlacementResult::UnknownBuilding:            return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.UnknownBuilding"));
	case EDistrictPlacementResult::WrongLevel:                 return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.WrongLevel"));
	case EDistrictPlacementResult::BadPlacement:               return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.BadPlacement"));
	case EDistrictPlacementResult::CapitalOnly:                return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.CapitalOnly"));
	case EDistrictPlacementResult::FiefSeatOnly:               return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.FiefSeatOnly"));
	default:                                                   return XWText::Ptr(TEXT("Enum.EDistrictPlacementResult.Default"));
	}
}
