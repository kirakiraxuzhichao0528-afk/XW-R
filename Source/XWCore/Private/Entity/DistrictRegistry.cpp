// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/DistrictRegistry.h"

#include "Core/XWParams.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "World/WorldMap.h"

void FDistrictRegistry::Reset()
{
	Districts.Reset();
	TileToDistrict.Reset();
}

FDistrict* FDistrictRegistry::Find(FDistrictHandle Handle)
{
	return Districts.Find(Handle);
}

const FDistrict* FDistrictRegistry::Find(FDistrictHandle Handle) const
{
	return Districts.Find(Handle);
}

void FDistrictRegistry::GetDistrictsOf(FCityHandle City,
	TArray<FDistrictHandle>& OutHandles) const
{
	OutHandles.Reset();

	// ⚠️ 按注册表槽位遍历，不按哈希 —— 保证同一局面每次结果相同
	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);

	for (FDistrictHandle Handle : All)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && District->City == City)
		{
			OutHandles.Add(Handle);
		}
	}
}

FDistrictHandle FDistrictRegistry::GetDistrictAt(int32 TileIndex) const
{
	if (const FDistrictHandle* Found = TileToDistrict.Find(TileIndex))
	{
		return *Found;
	}
	return FDistrictHandle();
}

FDistrictHandle FDistrictRegistry::FindLine(FCityHandle City, FName Line) const
{
	if (Line.IsNone()) { return FDistrictHandle(); }
	TArray<FDistrictHandle> Handles;
	GetDistrictsOf(City, Handles);
	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && District->GetLine() == Line) { return Handle; }
	}
	return FDistrictHandle();
}

bool FDistrictRegistry::CityHasBuilding(FCityHandle City, FName BuildingId) const
{
	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	if (!Def) { return false; }
	const FDistrict* District = Districts.Find(FindLine(City, Def->Line));
	return District && District->HasBuilding(BuildingId);
}

EDistrictPlacementResult FDistrictRegistry::CanPlaceDistrict(FCityHandle CityHandle,
	int32 TileIndex, FName BuildingId,
	const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
	const FDistrictParams& Params) const
{
	const FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return EDistrictPlacementResult::InvalidCity;
	}
	if (!Grid.IsValidIndex(TileIndex))
	{
		return EDistrictPlacementResult::InvalidTile;
	}
	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	if (!Def)
	{
		return EDistrictPlacementResult::UnknownBuilding;
	}
	if (Def->Level != 1)
	{
		return EDistrictPlacementResult::WrongLevel;   // 新建只能建第一级；升级在原来那格
	}
	if (TileIndex == City->CenterTile)
	{
		return EDistrictPlacementResult::TileIsCityCenter;
	}
	if (Grid.GetDistance(City->CenterTile, TileIndex) > Params.MaxDistanceFromCenter)
	{
		return EDistrictPlacementResult::TooFarFromCenter;
	}
	if (Cities.GetTileOwner(TileIndex) != CityHandle)
	{
		return EDistrictPlacementResult::NotOwnedByCity;
	}
	if (HasDistrictAt(TileIndex))
	{
		return EDistrictPlacementResult::TileAlreadyHasDistrict;
	}
	if (Map.HasConstructedWonder(TileIndex))
	{
		return EDistrictPlacementResult::TileHasWonder;
	}
	// 一条线一座城一格（世界构造第九节：一种功能只在一处）
	if (FindLine(CityHandle, Def->Line).IsSet())
	{
		return EDistrictPlacementResult::CityAlreadyHasThisDistrict;
	}
	return EDistrictPlacementResult::Ok;
}

FDistrictHandle FDistrictRegistry::PlaceDistrict(FCityHandle CityHandle, int32 TileIndex,
	FName BuildingId,
	const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
	const FDistrictParams& Params)
{
	if (CanPlaceDistrict(CityHandle, TileIndex, BuildingId, Cities, Map, Grid, Params)
		!= EDistrictPlacementResult::Ok)
	{
		return FDistrictHandle();
	}

	FDistrict District;
	District.TileIndex = TileIndex;
	District.City = CityHandle;
	District.Building = BuildingId;
	return AddPrebuiltDistrict(MoveTemp(District));
}

FDistrictHandle FDistrictRegistry::AddPrebuiltDistrict(FDistrict&& District)
{
	const int32 TileIndex = District.TileIndex;
	if (TileIndex == INDEX_NONE || HasDistrictAt(TileIndex))
	{
		return FDistrictHandle();
	}

	const FDistrictHandle Handle = Districts.Add(MoveTemp(District));
	if (!Handle.IsSet())
	{
		return FDistrictHandle();
	}
	TileToDistrict.Add(TileIndex, Handle);
	return Handle;
}

bool FDistrictRegistry::RemoveDistrict(FDistrictHandle Handle)
{
	const FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return false;
	}

	const int32 TileIndex = District->TileIndex;
	Districts.Remove(Handle);
	TileToDistrict.Remove(TileIndex);
	return true;
}

void FDistrictRegistry::SwapTiles(const TMap<int32, int32>& Moves, const TSet<FCityHandle>& Moved)
{
	TArray<FDistrictHandle> Gone;
	Districts.ForEachMutable([&](FDistrictHandle H, FDistrict& D)
	{
		const int32* To = Moves.Find(D.TileIndex);
		const bool bCity = Moved.Contains(D.City);
		if (bCity && To) { D.TileIndex = *To; }
		else if (bCity || To) { Gone.Add(H); }
	});
	for (FDistrictHandle H : Gone) { Districts.Remove(H); }
	RebuildTileIndex();
}

bool FDistrictRegistry::Upgrade(FDistrictHandle Handle)
{
	FDistrict* District = Districts.Find(Handle);
	const FBuildingDef* Next = District ? XWBuilding::FindNext(District->Building) : nullptr;
	if (!Next)
	{
		return false;
	}
	District->Building = Next->Id;
	const int32 Max = GetSpecialistSlots(Handle);
	while (District->Workers.Num() > Max)
	{
		District->Workers.Pop();
	}
	return true;
}

bool FDistrictRegistry::Downgrade(FDistrictHandle Handle)
{
	FDistrict* District = Districts.Find(Handle);
	if (!District) { return false; }
	const int32 Level = District->GetLevel();
	const FBuildingDef* Prev = Level > 1 ? XWBuilding::FindLevel(District->GetLine(), Level - 1) : nullptr;
	if (!Prev) { return RemoveDistrict(Handle); }
	District->Building = Prev->Id;
	const int32 Max = GetSpecialistSlots(Handle);
	while (District->Workers.Num() > Max) { District->Workers.Pop(); }
	return true;
}

void FDistrictRegistry::RebuildTileIndex()
{
	TileToDistrict.Reset();

	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);
	for (FDistrictHandle Handle : All)
	{
		if (const FDistrict* District = Districts.Find(Handle))
		{
			TileToDistrict.Add(District->TileIndex, Handle);
		}
	}
}

FArchive& operator<<(FArchive& Ar, FDistrictRegistry& Registry)
{
	Ar << Registry.Districts;

	// ⚠️ TileToDistrict 是派生索引，不进存档 —— 读档后重建
	if (Ar.IsLoading())
	{
		Registry.RebuildTileIndex();
	}
	return Ar;
}

/** 把这座城每格楼（现在这一级）喂给 Fn */
template <typename TFunc>
static void ForEachBuildingOf(const FDistrictRegistry& Registry, FCityHandle City,
	TFunc&& Fn)
{
	TArray<FDistrictHandle> Handles;
	Registry.GetDistrictsOf(City, Handles);

	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = Registry.Find(Handle);
		if (!District) { continue; }
		const FBuildingDef* Def = XWBuilding::Find(District->Building);
		if (!ensureMsgf(Def, TEXT("[XW.Data] unknown building %s in district"), *District->Building.ToString())) { continue; }
		Fn(*District, *Def);
	}
}

float FDistrictRegistry::GetCityGoldMaintenance(FCityHandle City) const
{
	float Total = 0.0f;
	ForEachBuildingOf(*this, City,
		[&Total](const FDistrict&, const FBuildingDef& Def) { Total += Def.GoldMaintenance; });
	return Total;
}

// ---------------------------------------------------------------------------
// 工作位
// ---------------------------------------------------------------------------

int32 FDistrictRegistry::GetSpecialistSlots(FDistrictHandle Handle) const
{
	const FDistrict* District = Districts.Find(Handle);
	const FBuildingDef* Def = District ? XWBuilding::Find(District->Building) : nullptr;
	if (!Def) { return 0; }
	const int32* Extra = ExtraSlots.Find(Handle);
	return FMath::Max(0, Def->WorkerSlots + (Extra ? *Extra : 0));
}

void FDistrictRegistry::SetExtraSlots(TMap<FDistrictHandle, int32>&& Extra)
{
	ExtraSlots = MoveTemp(Extra);
	Districts.ForEachMutable([this](FDistrictHandle Handle, FDistrict& District)
	{
		const int32 Max = GetSpecialistSlots(Handle);
		while (District.Workers.Num() > Max) { District.Workers.Pop(); }
	});
}

int32 FDistrictRegistry::GetFreeSpecialistSlots(FDistrictHandle Handle) const
{
	const FDistrict* District = Districts.Find(Handle);
	if (!District)
	{
		return 0;
	}
	return FMath::Max(0, GetSpecialistSlots(Handle) - District->Workers.Num());
}

EAssignSpecialistResult FDistrictRegistry::CanAssignSpecialist(FDistrictHandle Handle, FPersonHandle Person) const
{
	if (!Districts.Find(Handle) || !Person.IsSet())
	{
		return EAssignSpecialistResult::NoDistrict;
	}
	if (GetSpecialistDistrict(Person) == Handle)
	{
		return EAssignSpecialistResult::AlreadyHere;
	}
	if (GetFreeSpecialistSlots(Handle) <= 0)
	{
		return EAssignSpecialistResult::NoSlot;
	}
	return EAssignSpecialistResult::Ok;
}

bool FDistrictRegistry::AssignSpecialist(FDistrictHandle Handle, FPersonHandle Person)
{
	if (CanAssignSpecialist(Handle, Person) != EAssignSpecialistResult::Ok)
	{
		return false;
	}

	// 一个人只在一处工作 —— 先把他从别处撤下来
	const FDistrictHandle Existing = GetSpecialistDistrict(Person);
	if (Existing.IsSet())
	{
		if (FDistrict* Old = Districts.Find(Existing)) { Old->Workers.Remove(Person); }
	}
	if (FDistrict* District = Districts.Find(Handle))
	{
		District->Workers.Add(Person);
		return true;
	}
	return false;
}

bool FDistrictRegistry::RemoveSpecialist(FDistrictHandle Handle, FPersonHandle Person,
	FEntityRegistry& Entities)
{
	FDistrict* District = Districts.Find(Handle);
	return District && District->Workers.Remove(Person) > 0;
}

FDistrictHandle FDistrictRegistry::GetSpecialistDistrict(FPersonHandle Person) const
{
	// ⚠️ 按注册表槽位遍历，不按哈希 —— 保证可复现
	TArray<FDistrictHandle> All;
	Districts.GetAllHandles(All);

	for (FDistrictHandle Handle : All)
	{
		const FDistrict* District = Districts.Find(Handle);
		if (District && District->Workers.Contains(Person))
		{
			return Handle;
		}
	}
	return FDistrictHandle();
}

bool FDistrictRegistry::CityHasBuildingTag(FCityHandle City, FName Tag) const
{
	bool bFound = false;
	ForEachBuildingOf(*this, City, [&bFound, Tag](const FDistrict&, const FBuildingDef& Def) { bFound |= Def.Tags.Contains(Tag); });
	return bFound;
}
