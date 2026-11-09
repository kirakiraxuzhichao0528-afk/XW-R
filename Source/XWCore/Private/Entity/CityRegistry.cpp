// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/CityRegistry.h"

#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "Movement/MapOccupancy.h"
#include "World/WorldMap.h"
#include "World/LandmarkTypes.h"

void FCityRegistry::Reset()
{
	Cities.Reset();
	TileToCity.Reset();
	PersonToCity.Reset();
}

// --- 查询 -------------------------------------------------------------------

FCity* FCityRegistry::Find(FCityHandle Handle)
{
	return Cities.Find(Handle);
}

const FCity* FCityRegistry::Find(FCityHandle Handle) const
{
	return Cities.Find(Handle);
}

FCityHandle FCityRegistry::GetTileOwner(int32 TileIndex) const
{
	if (const FCityHandle* Handle = TileToCity.Find(TileIndex))
	{
		return *Handle;
	}
	return FCityHandle();
}

void FCityRegistry::GetCitiesOf(FCivilizationHandle Civilization,
	TArray<FCityHandle>& OutHandles) const
{
	OutHandles.Reset();
	Cities.ForEach(
		[&OutHandles, Civilization](FCityHandle Handle, const FCity& City)
		{
			if (City.Civilization == Civilization)
			{
				OutHandles.Add(Handle);
			}
		});
}

FCityHandle FCityRegistry::GetCityOf(FPersonHandle Person) const
{
	if (const FCityHandle* Handle = PersonToCity.Find(Person))
	{
		return *Handle;
	}
	return FCityHandle();
}

// --- 建城 -------------------------------------------------------------------

bool FCityRegistry::HasFreshWaterAt(int32 TileIndex, const FWorldMap& Map,
	const FHexGrid& Grid)
{
	if (!Grid.IsValidIndex(TileIndex)) { return false; }
	if (Map.GetTile(TileIndex).IsAdjacentToRiver()) { return true; }

	TArray<int32> Neighbors;
	Grid.GetNeighbors(TileIndex, Neighbors);
	for (int32 NeighborIndex : Neighbors)
	{
		if (!Grid.IsValidIndex(NeighborIndex)) { continue; }
		// 神迹（ER-4-5c）：带「淡水」的给淡水；湖泊上带「不给淡水」的不给
		const FLandmarkDef* Landmark = XWLandmarks::FindAt(Map, NeighborIndex);
		if (Landmark && Landmark->HasEffect(ELandmarkEffect::FreshWater)) { return true; }
		if (Map.GetTile(NeighborIndex).Terrain == ETerrainType::Lake
			&& !(Landmark && Landmark->HasEffect(ELandmarkEffect::NoFreshWater)))
		{
			return true;
		}
	}
	return false;
}

bool FCityRegistry::IsCoastalAt(int32 TileIndex, const FWorldMap& Map,
	const FHexGrid& Grid)
{
	if (!Grid.IsValidIndex(TileIndex)) { return false; }

	TArray<int32> Neighbors;
	Grid.GetNeighbors(TileIndex, Neighbors);
	for (int32 NeighborIndex : Neighbors)
	{
		if (Grid.IsValidIndex(NeighborIndex)
			&& Map.GetTile(NeighborIndex).Terrain == ETerrainType::Coast)
		{
			return true;
		}
	}
	return false;
}

bool FCityRegistry::IsValidCitySite(int32 TileIndex, const FWorldMap& Map,
	const FHexGrid& Grid, const FCityFoundingParams& Params) const
{
	if (!Grid.IsValidIndex(TileIndex))
	{
		return false;
	}

	const FTile& Tile = Map.GetTile(TileIndex);

	// 水上、山上、湖上都不能建城
	if (Tile.IsWater() || Tile.Elevation == EElevationType::Mountains)
	{
		return false;
	}

	// ⭐ 神迹格上不能建城 —— 可工作的丰饶 / 庇护神迹也不行（civilopedia：自然奇观不可改动；2026-09-25）
	if (Tile.Landmark.IsValid() || Map.HasConstructedWonder(TileIndex))   // 构筑神迹格同样不能建城
	{
		return false;
	}

	// 已经属于别的城了
	if (GetTileOwner(TileIndex).IsSet())
	{
		return false;
	}

	// 与已有城市的间距
	bool bTooClose = false;
	Cities.ForEach(
		[&](FCityHandle, const FCity& City)
		{
			if (bTooClose)
			{
				return;
			}
			if (Grid.GetDistance(TileIndex, City.CenterTile) < Params.MinDistanceBetweenCities)
			{
				bTooClose = true;
			}
		});

	return !bTooClose;
}

FCityHandle FCityRegistry::GetCapitalOf(FCivilizationHandle Civilization) const
{
	TArray<FCityHandle> Mine;
	GetCitiesOf(Civilization, Mine);
	if (Mine.Num() == 0) { return FCityHandle(); }

	// ⚠️ 按槽位序找 —— ⭐ 确定性，不按哈希
	for (FCityHandle Handle : Mine)
	{
		const FCity* City = Find(Handle);
		if (City && City->bIsCapital) { return Handle; }
	}

	// ⭐ 首都没了就退回第一座 —— ⚠️ 见头文件：不能返回无效句柄
	return Mine[0];
}

bool FCityRegistry::IsTileReserved(int32 TileIndex) const
{
	if (TileIndex == INDEX_NONE) { return false; }
	TArray<FCityHandle> All;
	GetAllCities(All);
	for (FCityHandle Handle : All)
	{
		const FCity* City = Find(Handle);
		if (!City) { continue; }
		for (const FProductionItem& Item : City->ProductionQueue)
		{
			if ((Item.Type == EProductionItemType::Building || Item.Type == EProductionItemType::Wonder) && Item.TargetTile == TileIndex)
			{
				return true;
			}
		}
	}
	return false;
}

int32 FCityRegistry::GatherFoundersAt(int32 TileIndex, FCivilizationHandle Civilization,
	const FEntityRegistry& Entities, const FMapOccupancy& Occupancy,
	TArray<FPersonHandle>& OutFounders) const
{
	OutFounders.Reset();

	for (FPersonHandle Handle : Occupancy.GetPeopleAt(TileIndex))
	{
		const FPerson* Person = Entities.FindPerson(Handle);
		if (!Person || !Person->IsOnMap())
		{
			continue;
		}
		if (Person->Civilization != Civilization)
		{
			continue;
		}
		OutFounders.Add(Handle);
	}

	return OutFounders.Num();
}

bool FCityRegistry::CanFoundCityAt(int32 TileIndex, FCivilizationHandle Civilization,
	const FEntityRegistry& Entities, const FMapOccupancy& Occupancy,
	const FWorldMap& Map, const FHexGrid& Grid,
	const FCityFoundingParams& Params) const
{
	if (!IsValidCitySite(TileIndex, Map, Grid, Params))
	{
		return false;
	}

	TArray<FPersonHandle> Founders;
	return GatherFoundersAt(TileIndex, Civilization, Entities, Occupancy, Founders)
		>= Params.RequiredFounders;
}

FCityHandle FCityRegistry::FoundCity(int32 TileIndex, FCivilizationHandle Civilization,
	FEntityRegistry& Entities, FMapOccupancy& Occupancy,
	const FWorldMap& Map, const FHexGrid& Grid,
	const FCityFoundingParams& Params, const FString& CityName)
{
	if (!IsValidCitySite(TileIndex, Map, Grid, Params))
	{
		return FCityHandle();
	}

	TArray<FPersonHandle> Founders;
	if (GatherFoundersAt(TileIndex, Civilization, Entities, Occupancy, Founders)
		< Params.RequiredFounders)
	{
		return FCityHandle();
	}

	// 只取所需人数。多出来的人留在地图上继续活动 ——
	// 他们没有被"消耗"，只是没参与建城。
	Founders.SetNum(Params.RequiredFounders);

	// --- 建城 ---
	FCity City;
	City.Name = CityName;
	City.Civilization = Civilization;
	City.FoundingCivilization = Civilization;
	City.CenterTile = TileIndex;

	// 住房：城市中心自带，临淡水与临海各有加成。
	// 「临淡水才好长」这条规则正好用上 M0 的河流数据 ——
	// 也是早期建城选址的头号考量。
	// ⭐ 这个文明的第一座城是首都 —— 首都自带宫殿（文明6 的金币主来源）
	{
		TArray<FCityHandle> Existing;
		GetCitiesOf(Civilization, Existing);
		City.bIsCapital = (Existing.Num() == 0);
	}

	// ⭐⭐ M8.6-5：盖上「这个文明**有过城**」的戳 ——
	//    ⚠️ 「丢光城就解散」的判据靠它区分**战败**与**还没建**。
	if (FCivilization* Owner = Entities.FindCivilization(Civilization))
	{
		Owner->bEverHadCity = true;
	}

	City.Housing = Params.BaseHousing;
	{
		// ⭐ XY-7：抽成共用函数 —— 开国者选址要用**同一套**判定，
		//    ⚠️ 两处各写一份的话，迟早会出现「选址时算临淡水、建成了却没加住房」。
		const bool bFreshWater = HasFreshWaterAt(TileIndex, Map, Grid);
		const bool bCoastal = IsCoastalAt(TileIndex, Map, Grid);

		// ⭐ 文明6 里这两条**不叠加**，是一张查找表：
		//      无淡水不临海 → 2
		//      临海         → 3
		//      临淡水       → 5   （临淡水优先，不再加临海的那 1）
		//
		// ⚠️ 曾写成相加，于是又临河又临海的城住房虚高一档。
		//    这类"把查找表照搬成加法"的错不会报错，只会让某些选址凭空变强。
		if (bFreshWater)
		{
			City.Housing += Params.FreshWaterHousingBonus;
		}
		else if (bCoastal)
		{
			City.Housing += Params.CoastalHousingBonus;
		}

		// ⚠️ 城市中心那一份单独记下来 —— Housing 每回合会被
		//    「基底 + 建筑」重算，不留一份基底就找不回来了。
		City.BaseHousing = City.Housing;
	}

	const FCityHandle Handle = Cities.Add(MoveTemp(City));

	// --- 初始领土 ---
	ClaimTile(Handle, TileIndex);
	if (Params.InitialOwnedRadius > 0)
	{
		TArray<int32> Ring;
		for (int32 Radius = 1; Radius <= Params.InitialOwnedRadius; ++Radius)
		{
			Grid.GetRing(TileIndex, Radius, Ring);
			for (int32 Near : Ring)
			{
				ClaimTile(Handle, Near);   // 已有主的格会被静默跳过
			}
		}
	}

	// --- 建城者转为市民 ---
	// ⚠️ 没有人消失。他们只是从【在地图上】变成【在城里】。
	for (FPersonHandle Founder : Founders)
	{
		FPerson* Person = Entities.FindPerson(Founder);
		if (!Person)
		{
			continue;
		}

		Occupancy.OnPersonRemoved(Founder, Person->TileIndex);

		Person->State = EPersonState::InCity;
		Person->TileIndex = INDEX_NONE;
		Person->MovementLeft = 0.0f;

		AddCitizen(Handle, Founder, Entities);
	}

	return Handle;
}

// --- 地块归属 ---------------------------------------------------------------

bool FCityRegistry::ClaimTile(FCityHandle CityHandle, int32 TileIndex)
{
	FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return false;
	}

	// 一格只能属于一座城。漏了这条会出现两座城同时在同一格上收产出，
	// 而那种 bug 只表现为"数值不太对"，极难定位。
	if (const FCityHandle* Existing = TileToCity.Find(TileIndex))
	{
		return *Existing == CityHandle;   // 已经是自己的就当成功
	}

	TileToCity.Add(TileIndex, CityHandle);
	City->OwnedTiles.AddUnique(TileIndex);
	++BorderVersion;
	return true;
}

void FCityRegistry::SwapTerritory(const TMap<int32, int32>& Moves, const TSet<FCityHandle>& Moved)
{
	Cities.ForEachMutable([&Moves, &Moved](FCityHandle H, FCity& C)
	{
		const bool bMoved = Moved.Contains(H);
		TArray<int32> Owned;
		for (int32 T : C.OwnedTiles)
		{
			const int32* To = Moves.Find(T);
			if (bMoved) { if (To) { Owned.Add(*To); } }
			else if (!To) { Owned.Add(T); }
		}
		if (bMoved) { if (const int32* To = Moves.Find(C.CenterTile)) { C.CenterTile = *To; } }
		C.OwnedTiles = MoveTemp(Owned);
		for (auto It = C.WorkAssignments.CreateIterator(); It; ++It)
		{
			const int32* To = Moves.Find(It.Value());
			if (bMoved && To) { It.Value() = *To; }
			else if (bMoved || To) { It.RemoveCurrent(); }
		}
	});
	TileToCity.Reset();
	Cities.ForEach([this](FCityHandle H, const FCity& C) { for (int32 T : C.OwnedTiles) { TileToCity.Add(T, H); } });
	++BorderVersion;
}

bool FCityRegistry::TransferTile(FCityHandle CityHandle, int32 TileIndex)
{
	if (!Cities.Find(CityHandle)) { return false; }
	if (const FCityHandle* Existing = TileToCity.Find(TileIndex))
	{
		if (*Existing == CityHandle) { return true; }
		if (FCity* Old = Cities.Find(*Existing))
		{
			if (Old->CenterTile == TileIndex) { return false; }
			Old->OwnedTiles.Remove(TileIndex);
			for (auto It = Old->WorkAssignments.CreateIterator(); It; ++It) { if (It.Value() == TileIndex) { It.RemoveCurrent(); } }
		}
		TileToCity.Remove(TileIndex);
		++BorderVersion;
	}
	return ClaimTile(CityHandle, TileIndex);
}

void FCityRegistry::GetWorkableTiles(FCityHandle CityHandle, const FHexGrid& Grid,
	const FCityFoundingParams& Params, TArray<int32>& OutTiles) const
{
	OutTiles.Reset();

	const FCity* City = Cities.Find(CityHandle);
	if (!City || !Grid.IsValidIndex(City->CenterTile))
	{
		return;
	}

	// 3 环螺旋 = 37 格（含中心）。M0.1 早就验过这个数。
	Grid.GetSpiral(City->CenterTile, Params.WorkRadius, OutTiles);
}

// --- 市民 -------------------------------------------------------------------

bool FCityRegistry::AddCitizen(FCityHandle CityHandle, FPersonHandle Person,
	FEntityRegistry& Entities)
{
	FCity* City = Cities.Find(CityHandle);
	FPerson* PersonData = Entities.FindPerson(Person);
	if (!City || !PersonData)
	{
		return false;
	}

	// 先从原来的城里摘掉 —— 一个人只能属于一座城
	if (const FCityHandle* Old = PersonToCity.Find(Person))
	{
		if (*Old == CityHandle)
		{
			return true;
		}
		RemoveCitizen(*Old, Person);
	}

	City->Citizens.AddUnique(Person);
	PersonToCity.Add(Person, CityHandle);

	PersonData->State = EPersonState::InCity;
	PersonData->TileIndex = INDEX_NONE;

	return true;
}

bool FCityRegistry::RemoveCitizen(FCityHandle CityHandle, FPersonHandle Person)
{
	FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return false;
	}

	City->Citizens.Remove(Person);
	City->WorkAssignments.Remove(Person);
	PersonToCity.Remove(Person);

	// ⭐ 城主离开市民名单**不空缺**（2026-09-26 用户定）：出城、搬去别的城，加成照旧，死了才空缺。
	//    死亡不在这里判 —— 城主句柄指向的人找不到了就是空缺：读城主的地方一律 `FindPerson`，
	//    补人在 `XWGovernor::TickSuccession`。绕过世界层直接 `RemovePerson` 的路径（献祭等）也就一并兜住了。

	return true;
}

// --- 销毁 -------------------------------------------------------------------

bool FCityRegistry::DestroyCity(FCityHandle Handle)
{
	FCity* City = Cities.Find(Handle);
	if (!City)
	{
		return false;
	}

	if (!City->OwnedTiles.IsEmpty())
	{
		++BorderVersion;
	}
	for (int32 TileIndex : City->OwnedTiles)
	{
		TileToCity.Remove(TileIndex);
	}

	// 市民的去向（屠杀、逃散、易主）是玩法决策，这里只解除归属关系。
	for (FPersonHandle Person : City->Citizens)
	{
		PersonToCity.Remove(Person);
	}

	return Cities.Remove(Handle);
}
