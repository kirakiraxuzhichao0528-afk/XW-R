// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BuildingTiles.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/GodTypes.h"
#include "World/HomeTerrain.h"
#include "World/Offices.h"
#include "World/Placement.h"
#include "World/XWWorld.h"

namespace
{
	const FName PalaceId(TEXT("Palace"));

	TArray<FHomeBuildSite>& HomeSites() { static TArray<FHomeBuildSite> T; return T; }
	bool& HomeSitesLoaded() { static bool b = false; return b; }

	/** 读 `HomeBuildSites.csv`（B2-14 的数据，2.0 落地 B5 接规则） */
	void LoadHomeSites(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Path"), TEXT("Kind"), TEXT("Site"), TEXT("Buildings"), TEXT("Improvements"), TEXT("KeepFeature"), TEXT("Workable"), TEXT("Look") };
		static const TArray<FString> Kinds = { TEXT("Terrain"), TEXT("Feature"), TEXT("Elevation") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("HomeBuildSites.csv"), Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		TArray<FHomeBuildSite> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FHomeBuildSite S;
			S.Path = FName(*T.Get(Row, C(TEXT("Path"))));
			const FString Kind = T.Get(Row, C(TEXT("Kind")));
			if (!Kinds.Contains(Kind)) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" must be Terrain, Feature or Elevation")); continue; }
			S.Kind = FName(*Kind);
			S.Site = FName(*T.Get(Row, C(TEXT("Site"))));
			const FString Buildings = T.Get(Row, C(TEXT("Buildings"))).TrimStartAndEnd();
			if (Buildings == TEXT("All")) { S.bAllBuildings = true; }
			else { XWData::ParseIdList(T, Row, TEXT("Buildings"), S.Lines); }
			XWData::ParseIdList(T, Row, TEXT("Improvements"), S.Improvements);
			XWData::ParseBoolCell(T, Row, C(TEXT("KeepFeature")), S.bKeepFeature, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("Workable")), S.bWorkable, OutErrors);
			S.Look = FName(*T.Get(Row, C(TEXT("Look"))));
			Out.Add(MoveTemp(S));
		}
		HomeSites() = MoveTemp(Out);
		HomeSitesLoaded() = true;
	}

	FXWDataTableRegistrar GHomeSitesTable(TEXT("HomeBuildSites"), [](TArray<FString>& OutErrors) { LoadHomeSites(OutErrors); });

	const TArray<FHomeBuildSite>& GetHomeSites()
	{
		if (!HomeSitesLoaded())
		{
			TArray<FString> Errors;
			LoadHomeSites(Errors);
			XWData::LogErrors(TEXT("HomeBuildSites"), Errors);
		}
		return HomeSites();
	}

	bool SiteMatches(const FHomeBuildSite& S, const FTile& Tile)
	{
		if (S.Kind == TEXT("Terrain")) { return S.Site == GetTerrainId(Tile.Terrain); }
		if (S.Kind == TEXT("Feature")) { return Tile.Feature != EFeatureType::None && S.Site == GetFeatureId(Tile.Feature); }
		return S.Site == GetElevationId(Tile.Elevation);
	}

	/** 楼表 `Placement` 读一次存着（按楼的 Id） */
	const FPlacementGroups& PlacementOf(const FBuildingDef& Def)
	{
		static TMap<FName, FPlacementGroups> Cache;
		if (const FPlacementGroups* Found = Cache.Find(Def.Id)) { return *Found; }
		FPlacementGroups Groups;
		FString Error;
		if (!XWPlacement::Parse(Def.Placement, Groups, Error))
		{
			UE_LOG(LogTemp, Warning, TEXT("[XW] Buildings.csv %s Placement: %s"), *Def.Id.ToString(), *Error);
			Groups.Reset();
		}
		return Cache.Add(Def.Id, MoveTemp(Groups));
	}

	/** 照常能不能在这一格建楼：陆地、不是山、不是神迹；`HomeBuildSites` 给这位神的人放开（`Line` 在名单里） */
	bool IsBuildableTerrain(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FName Line)
	{
		const FTile& T = World.GetMap().GetTile(Tile);
		if (T.Landmark.IsValid()) { return false; }
		const bool bNormal = !T.IsWater() && T.Elevation != EElevationType::Mountains && T.Feature != EFeatureType::Volcano && T.Feature != EFeatureType::Ice;
		if (bNormal) { return true; }
		const FHomeBuildSite* S = XWBuildingTiles::FindHomeSite(World, Civ, Tile);
		return S && (S->bAllBuildings || S->Lines.Contains(Line));
	}
}

namespace XWBuildingTiles
{

FName GetPalaceId()
{
	return PalaceId;
}

bool CityHasBuilding(const FXWWorld& World, FCityHandle City, FName BuildingId)
{
	if (BuildingId == PalaceId)
	{
		const FCity* C = World.GetCities().Find(City);
		return C && C->bIsCapital;
	}
	return World.GetDistricts().CityHasBuilding(City, BuildingId);
}

FDistrictHandle FindLine(const FXWWorld& World, FCityHandle City, FName Line)
{
	return World.GetDistricts().FindLine(City, Line);
}

void GetHomeWorkable(const FXWWorld& World, FCityHandle CityHandle, TSet<int32>& Out)
{
	Out.Reset();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !City->Civilization.IsSet() || !XWHomeTerrain::GetPathwayOf(World, City->Civilization)) { return; }
	for (int32 Tile : City->OwnedTiles)   // 本国领土：这座城的
	{
		const FHomeBuildSite* S = FindHomeSite(World, City->Civilization, Tile);
		if (S && S->bWorkable) { Out.Add(Tile); }
	}
}

bool IsHomeWorkable(const FXWWorld& World, FCityHandle CityHandle, int32 Tile)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || World.GetCities().GetTileOwner(Tile) != CityHandle) { return false; }
	const FHomeBuildSite* S = FindHomeSite(World, City->Civilization, Tile);
	return S && S->bWorkable;
}

const FHomeBuildSite* FindHomeSite(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return nullptr; }
	const FPathwayDef* Path = XWHomeTerrain::GetPathwayOf(World, Civ);
	if (!Path) { return nullptr; }
	const FTile& T = World.GetMap().GetTile(Tile);
	for (const FHomeBuildSite& S : GetHomeSites())
	{
		if (S.Path == Path->Id && SiteMatches(S, T)) { return &S; }
	}
	return nullptr;
}

EDistrictPlacementResult CanBuild(const FXWWorld& World, FCityHandle CityHandle, int32 Tile, FName BuildingId)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EDistrictPlacementResult::InvalidCity; }
	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	if (!Def || BuildingId == PalaceId) { return EDistrictPlacementResult::UnknownBuilding; }
	if (!World.GetGrid().IsValidIndex(Tile)) { return EDistrictPlacementResult::InvalidTile; }

	if (Def->Level > 1)
	{
		// 升级：原地，这一格是本城这条线，正好低一级
		const FDistrict* Here = World.GetDistricts().Find(World.GetDistricts().GetDistrictAt(Tile));
		if (!Here || Here->City != CityHandle) { return EDistrictPlacementResult::NotOwnedByCity; }
		if (Here->GetLine() != Def->Line || Here->GetLevel() != Def->Level - 1) { return EDistrictPlacementResult::WrongLevel; }
	}
	else
	{
		const EDistrictPlacementResult Base = World.GetDistricts().CanPlaceDistrict(CityHandle, Tile, BuildingId,
			World.GetCities(), World.GetMap(), World.GetGrid(), World.DistrictParams);
		if (Base != EDistrictPlacementResult::Ok) { return Base; }
		if (!IsBuildableTerrain(World, City->Civilization, Tile, Def->Line)) { return EDistrictPlacementResult::TerrainNotAllowed; }
		if (!XWPlacement::Check(World, PlacementOf(*Def), Tile)) { return EDistrictPlacementResult::BadPlacement; }
	}

	if (Def->Only == TEXT("Capital") && !City->bIsCapital) { return EDistrictPlacementResult::CapitalOnly; }
	if (Def->Only == TEXT("FiefSeat") && !XWOffices::IsFiefSeat(World, CityHandle)) { return EDistrictPlacementResult::FiefSeatOnly; }
	if (City->GetPopulation() < Def->MinPop) { return EDistrictPlacementResult::PopulationTooLow; }
	return EDistrictPlacementResult::Ok;
}

FDistrictHandle Build(FXWWorld& World, FCityHandle CityHandle, int32 Tile, FName BuildingId)
{
	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!Def || !City) { return FDistrictHandle(); }

	FDistrictRegistry& Districts = World.GetDistricts();
	const FDistrictHandle Here = Districts.GetDistrictAt(Tile);
	if (const FDistrict* D = Districts.Find(Here))
	{
		// 升级：原地换成下一级
		if (D->City != CityHandle || D->GetLine() != Def->Line) { return FDistrictHandle(); }
		while (Districts.Find(Here) && Districts.Find(Here)->GetLevel() < Def->Level && Districts.Upgrade(Here)) {}
		return Here;
	}

	const FDistrictHandle Placed = Districts.PlaceDistrict(CityHandle, Tile, BuildingId,
		World.GetCities(), World.GetMap(), World.GetGrid(), World.DistrictParams);
	if (!Placed.IsSet()) { return Placed; }

	// 一格一个用途：原来的改良拆掉；地貌照常清掉（伊格的林中楼照 KeepFeature 留着）
	if (World.GetMap().GetTile(Tile).Improvement.IsValid())
	{
		World.GetMapMutable().SetImprovement(Tile, FImprovementId());
	}
	const FHomeBuildSite* Site = FindHomeSite(World, City->Civilization, Tile);
	const EFeatureType Feature = World.GetMap().GetTile(Tile).Feature;
	if (Feature != EFeatureType::None && Feature != EFeatureType::Volcano && !(Site && Site->bKeepFeature))
	{
		World.GetMapMutable().SetFeature(Tile, EFeatureType::None);
	}
	return Placed;
}

void GetOptions(const FXWWorld& World, FCityHandle CityHandle, TArray<TPair<FName, int32>>& Out)
{
	Out.Reset();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }

	const TArray<int32>& Owned = City->OwnedTiles;
	for (const FBuildingDef& Def : XWBuilding::GetAll())
	{
		if (Def.Id == PalaceId) { continue; }
		const FDistrictHandle Line = FindLine(World, CityHandle, Def.Line);
		if (const FDistrict* D = World.GetDistricts().Find(Line))
		{
			if (Def.Level == D->GetLevel() + 1 && CanBuild(World, CityHandle, D->TileIndex, Def.Id) == EDistrictPlacementResult::Ok)
			{
				Out.Add(TPair<FName, int32>(Def.Id, D->TileIndex));
			}
			continue;
		}
		if (Def.Level != 1) { continue; }
		for (int32 Tile : Owned)
		{
			if (CanBuild(World, CityHandle, Tile, Def.Id) == EDistrictPlacementResult::Ok)
			{
				Out.Add(TPair<FName, int32>(Def.Id, Tile));
			}
		}
	}
}

} // namespace XWBuildingTiles
