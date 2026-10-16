// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Wonders.h"

#include "World/Chronicle.h"
#include "Core/XWData.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/CityBorders.h"
#include "World/ImprovementTypes.h"
#include "World/ProductionItem.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/ProductionQueue.h"
#include "Core/XWText.h"

namespace XWWonder
{

namespace
{
	const TCHAR* WonderFile = TEXT("Wonders.csv");

	TArray<FWonderDef>& WonderStorage() { static TArray<FWonderDef> T; return T; }
	bool& WonderLoaded() { static bool b = false; return b; }

	/**
	 * 读 `Wonders.csv`（2026-09-27 起数据驱动，ER-6-10D D-5；原来写死在这个文件里，靠 Git 兜底）。
	 * 造价、放置、自带产出照 civilopedia 奇观页（`/wonders/building_*`）；解锁节点在星位图（EUnlockType::Wonder）。
	 * ⚠️ 表里只有名字、造价、自带产出 / 住房和给人看的放置要求；放置规则（`MatchesSite`）与特殊效果在本文件下面。
	 */
	void LoadWonders(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Civ6Name"), TEXT("ProductionCost"),
			TEXT("Yields"), TEXT("Housing") };

		TArray<FWonderDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(WonderFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };

		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FWonderDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.DisplayName = XWData::Text(TEXT("Wonders"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.Civ6Name = T.Get(Row, C(TEXT("Civ6Name")));
			XWData::ParseFloat(T, Row, C(TEXT("ProductionCost")), D.ProductionCost, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("Yields")), D.Yields, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Housing")), D.Housing, OutErrors);
			D.PlacementText = XWData::Text(TEXT("Wonders"), D.Id.ToString(), TEXT("Placement"));
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}

		WonderStorage() = MoveTemp(Out);
		WonderLoaded() = true;
	}

	FXWDataTableRegistrar GWonderTable(TEXT("Wonders"), [](TArray<FString>& OutErrors) { LoadWonders(OutErrors); });
	FXWTextRefreshRegistrar GWonderText([]() { for (FWonderDef& D : WonderStorage()) { D.DisplayName = XWData::Text(TEXT("Wonders"), D.Id.ToString(), TEXT("Name")); D.PlacementText = XWData::Text(TEXT("Wonders"), D.Id.ToString(), TEXT("Placement")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FWonderDef>& GetAll()
{
	if (!WonderLoaded())
	{
		TArray<FString> Errors;
		LoadWonders(Errors);
		XWData::LogErrors(TEXT("Wonders"), Errors);
	}
	return WonderStorage();
}

const FWonderDef* Find(FName Id)
{
	for (const FWonderDef& Def : GetAll())
	{
		if (Def.Id == Id) { return &Def; }
	}
	return nullptr;
}

const TCHAR* GetResultName(EWonderResult Result)
{
	switch (Result)
	{
	case EWonderResult::Ok:                return XWText::Ptr(TEXT("Enum.EWonderResult.Ok"));
	case EWonderResult::UnknownWonder:     return XWText::Ptr(TEXT("Enum.EWonderResult.UnknownWonder"));
	case EWonderResult::InvalidCity:       return XWText::Ptr(TEXT("Enum.EWonderResult.InvalidCity"));
	case EWonderResult::NotUnlocked:       return XWText::Ptr(TEXT("Enum.EWonderResult.NotUnlocked"));
	case EWonderResult::AlreadyBuilt:      return XWText::Ptr(TEXT("Enum.EWonderResult.AlreadyBuilt"));
	case EWonderResult::AlreadyQueued:     return XWText::Ptr(TEXT("Enum.EWonderResult.AlreadyQueued"));
	case EWonderResult::TooFarFromCenter:  return XWText::Ptr(TEXT("Enum.EWonderResult.TooFarFromCenter"));
	case EWonderResult::NotOwnedByCity:    return XWText::Ptr(TEXT("Enum.EWonderResult.NotOwnedByCity"));
	case EWonderResult::TileOccupied:      return XWText::Ptr(TEXT("Enum.EWonderResult.TileOccupied"));
	case EWonderResult::TerrainNotAllowed: return XWText::Ptr(TEXT("Enum.EWonderResult.TerrainNotAllowed"));
	default:                               return XWText::Ptr(TEXT("Enum.EWonderResult.Default"));
	}
}

namespace
{
	bool HasNeighbor(const FXWWorld& World, int32 Tile, TFunctionRef<bool(const FTile&)> Pred)
	{
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Tile, Neighbors);
		for (int32 Nb : Neighbors)
		{
			if (Nb != INDEX_NONE && Pred(World.GetMap().GetTile(Nb))) { return true; }
		}
		return false;
	}

	bool IsTerrain(const FTile& T, std::initializer_list<ETerrainType> Allowed)
	{
		for (ETerrainType A : Allowed) { if (T.Terrain == A) { return true; } }
		return false;
	}

	/** 各自的地形要求（civilopedia 奇观页「放置」栏） */
	bool CheckTerrainRule(const FXWWorld& World, FName Id, int32 Tile)
	{
		const FTile& T = World.GetMap().GetTile(Tile);
		using ET = ETerrainType;

		if (Id == TEXT("GreatBath"))
		{
			return T.Feature == EFeatureType::Floodplains && IsTerrain(T, { ET::Desert, ET::Grassland, ET::Plains });
		}
		if (Id == TEXT("Stonehenge"))
		{
			const FResourceId Stone = XWResources::FindId(TEXT("Stone"));
			return IsTerrain(T, { ET::Grassland, ET::Plains })
				&& HasNeighbor(World, Tile, [Stone](const FTile& N) { return N.Resource == Stone; });
		}
		if (Id == TEXT("HangingGardens"))
		{
			return T.IsAdjacentToRiver();
		}
		if (Id == TEXT("Etemenanki"))
		{
			return T.Feature == EFeatureType::Marsh
				|| (T.Feature == EFeatureType::Floodplains && IsTerrain(T, { ET::Desert, ET::Grassland }));
		}
		if (Id == TEXT("TempleOfArtemis"))
		{
			const FImprovementId Camp = XWImprovements::FindId(TEXT("Camp"));
			return HasNeighbor(World, Tile, [Camp](const FTile& N) { return N.GetWorkingImprovement() == Camp; });   // 被破坏的不算（d4-c）
		}
		if (Id == TEXT("Pyramids"))
		{
			return T.Terrain == ET::Desert && T.Elevation != EElevationType::Hills;
		}
		if (Id == TEXT("Oracle"))
		{
			return T.Elevation == EElevationType::Hills && IsTerrain(T, { ET::Grassland, ET::Plains, ET::Tundra });
		}
		return false;
	}

	/** 已投的生产力：一半留给本城队列里接在这一项后面的那一项，一半折金币进国库（占位）；后面没东西就全折金币 */
	void Compensate(FXWWorld& World, FCityHandle CityHandle, float Invested, int32 NextIndex, const FString& Why)
	{
		FCity* City = World.GetCities().Find(CityHandle);
		if (!City || Invested <= 0.0f) { return; }

		float ToGold = Invested * World.WonderParams.LostRaceGoldShare;
		float ToNext = Invested - ToGold;
		if (City->ProductionQueue.IsValidIndex(NextIndex))
		{
			City->ProductionQueue[NextIndex].AccumulatedProduction += ToNext;
		}
		else
		{
			ToGold += ToNext;
			ToNext = 0.0f;
		}
		if (FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization))
		{
			Civ->Treasury.Values[(int32)EYieldType::Gold] += ToGold;
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] %s %s: %.0f production invested, %.0f moved to the next item, %.0f converted to gold"),
			*City->Name, *Why, Invested, ToNext, ToGold);
	}

	/** 真的落地：占格、撤掉别城在建的同一座、扩边 */
	void Complete(FXWWorld& World, FCityHandle CityHandle, FName Id, int32 Tile)
	{
		World.GetMapMutable().SetConstructedWonder(Tile, Id);
		const FWonderDef* Def = Find(Id);
		if (const FCity* Builder = World.GetCities().Find(CityHandle))
		{
			FChronicleEntry Entry;   // 编年史：构筑神迹建成（C1）
			Entry.Kind = EChronicleKind::WonderBuilt;
			Entry.Civ = Builder->Civilization;
			Entry.City = CityHandle;
			Entry.Id = Id;
			Entry.Tile = Tile;
			Entry.SubjectName = Builder->Name;
			if (Def) { Entry.OtherName = Def->DisplayName; }
			XWChronicle::Note(World, MoveTemp(Entry));
		}

		// 别城在建的同一座：撤下并补偿（按注册表序 —— 确定性）
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle Other : Cities)
		{
			FCity* OtherCity = World.GetCities().Find(Other);
			if (!OtherCity) { continue; }
			for (int32 Index = OtherCity->ProductionQueue.Num() - 1; Index >= 0; --Index)
			{
				const FProductionItem& Item = OtherCity->ProductionQueue[Index];
				if (Item.Type != EProductionItemType::Wonder || Item.BuildingId != Id) { continue; }
				const float Invested = Item.AccumulatedProduction;
				OtherCity->ProductionQueue.RemoveAt(Index);
				Compensate(World, Other, Invested, Index,
					XWText::Fmt(TEXT("Wonder.Lost"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : Id.ToString())));
				OtherCity = World.GetCities().Find(Other);
			}
		}

		// 扩边：多占 2 格（与文化扩边同一个挑格规则）
		int32 Claimed = 0;
		for (int32 Index = 0; Index < World.WonderParams.BorderTilesOnComplete; ++Index)
		{
			const int32 Next = XWBorders::FindNextCultureTile(World, CityHandle);
			if (Next == INDEX_NONE || !World.GetCities().ClaimTile(CityHandle, Next)) { break; }
			++Claimed;
		}

		const FCity* City = World.GetCities().Find(CityHandle);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s built wonder %s (tile %d); borders grew by %d tiles."),
			City ? *City->Name : TEXT("?"), Def ? *Def->DisplayName : *Id.ToString(), Tile, Claimed);
	}
}

EWonderResult CanPlace(const FXWWorld& World, FCityHandle CityHandle, FName Id, int32 Tile)
{
	if (!Find(Id)) { return EWonderResult::UnknownWonder; }

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EWonderResult::InvalidCity; }

	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Wonder, Id, Civ->Progress, World.GetTrees()))
	{
		return EWonderResult::NotUnlocked;
	}

	const FWorldMap& Map = World.GetMap();
	if (Map.FindConstructedWonder(Id) != INDEX_NONE) { return EWonderResult::AlreadyBuilt; }

	if (!World.GetGrid().IsValidIndex(Tile)) { return EWonderResult::TileOccupied; }
	if (World.GetGrid().GetDistance(City->CenterTile, Tile) > World.WonderParams.MaxDistanceFromCenter) { return EWonderResult::TooFarFromCenter; }
	if (World.GetCities().GetTileOwner(Tile) != CityHandle) { return EWonderResult::NotOwnedByCity; }

	const FTile& T = Map.GetTile(Tile);
	if (Tile == City->CenterTile || World.GetDistricts().HasDistrictAt(Tile) || T.Improvement.IsValid()
		|| T.Landmark.IsValid() || Map.HasConstructedWonder(Tile) || T.IsWater()
		|| T.Elevation == EElevationType::Mountains || Map.GetTerrace(Tile).bStranded)
	{
		return EWonderResult::TileOccupied;
	}

	return CheckTerrainRule(World, Id, Tile) ? EWonderResult::Ok : EWonderResult::TerrainNotAllowed;
}

int32 FindPlaceableTile(const FXWWorld& World, FCityHandle CityHandle, FName Id)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return INDEX_NONE; }

	TArray<int32> Tiles = City->OwnedTiles;
	Tiles.Sort();
	for (int32 Tile : Tiles)
	{
		if (CanPlace(World, CityHandle, Id, Tile) == EWonderResult::Ok) { return Tile; }
	}
	return INDEX_NONE;
}

EWonderResult CanEnqueue(const FXWWorld& World, FCityHandle CityHandle, FName Id, int32 Tile)
{
	const EWonderResult Result = CanPlace(World, CityHandle, Id, Tile);
	if (Result != EWonderResult::Ok) { return Result; }

	const FCity* City = World.GetCities().Find(CityHandle);
	for (const FProductionItem& Queued : City->ProductionQueue)
	{
		if (Queued.Type == EProductionItemType::Wonder && Queued.BuildingId == Id) { return EWonderResult::AlreadyQueued; }
	}
	// 在建占格（2026-10-07）：这一格已经排给别的区域、神迹了——哪座城排的都算
	if (World.GetCities().IsTileReserved(Tile)) { return EWonderResult::TileOccupied; }
	return EWonderResult::Ok;
}

EWonderResult Enqueue(FXWWorld& World, FCityHandle CityHandle, FName Id, int32 Tile)
{
	const EWonderResult Result = CanEnqueue(World, CityHandle, Id, Tile);
	if (Result != EWonderResult::Ok) { return Result; }

	FCity* City = World.GetCities().Find(CityHandle);

	FProductionItem Item;
	Item.Type = EProductionItemType::Wonder;
	Item.BuildingId = Id;
	Item.TargetTile = Tile;
	Item.ProductionCost = Find(Id)->ProductionCost;
	Item.EnqueuedTurn = World.GetCurrentTurn();
	City->ProductionQueue.Add(Item);
	return EWonderResult::Ok;
}

bool OnProductionFinished(FXWWorld& World, FCityHandle CityHandle, const FProductionItem& Item)
{
	const EWonderResult Result = CanPlace(World, CityHandle, Item.BuildingId, Item.TargetTile);
	if (Result != EWonderResult::Ok)
	{
		// 同一回合别的城先建成了、或者格子排队期间失效了 —— 照补偿规则退（队首已经撤下，下一项就是新队首）
		const FWonderDef* Def = Find(Item.BuildingId);
		Compensate(World, CityHandle, Item.AccumulatedProduction, 0,
			XWText::Fmt(TEXT("Wonder.Failed"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : Item.BuildingId.ToString()), TEXT("Reason"), FText::FromString(GetResultName(Result))));
		return false;
	}

	Complete(World, CityHandle, Item.BuildingId, Item.TargetTile);
	return true;
}

EWonderResult BuildNow(FXWWorld& World, FCityHandle CityHandle, FName Id, int32 Tile)
{
	const EWonderResult Result = CanPlace(World, CityHandle, Id, Tile);
	if (Result == EWonderResult::Ok)
	{
		Complete(World, CityHandle, Id, Tile);
	}
	return Result;
}

FCityHandle GetOwnerCity(const FXWWorld& World, FName Id)
{
	const int32 Tile = World.GetMap().FindConstructedWonder(Id);
	return Tile == INDEX_NONE ? FCityHandle() : World.GetCities().GetTileOwner(Tile);
}

bool CivHas(const FXWWorld& World, FCivilizationHandle Civ, FName Id)
{
	const FCity* City = World.GetCities().Find(GetOwnerCity(World, Id));
	return City && City->Civilization == Civ;
}

// ---------------------------------------------------------------------------
// 效果（9-b 照搬三座 · 9-c 重写四座）
// ---------------------------------------------------------------------------

namespace
{
	/** 这座城有没有这一座（那一格归这座城） */
	bool CityHas(const FXWWorld& World, FCityHandle City, FName Id)
	{
		const int32 Tile = World.GetMap().FindConstructedWonder(Id);
		return Tile != INDEX_NONE && World.GetCities().GetTileOwner(Tile) == City;
	}

	/** 神迹自带的产出与住房（表里的 Yields / Housing） */
	void GetOwnYields(FName Id, FYields& OutYields, float& OutHousing)
	{
		const FWonderDef* Def = Find(Id);
		OutYields = Def ? Def->Yields : FYields();
		OutHousing = Def ? Def->Housing : 0.0f;
	}
}

FYields GetCityYields(const FXWWorld& World, FCityHandle CityHandle)
{
	FYields Total;
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Total; }

	// 神迹自带的
	for (const TPair<int32, FName>& Pair : World.GetMap().GetConstructedWonders())
	{
		if (World.GetCities().GetTileOwner(Pair.Key) != CityHandle) { continue; }
		FYields Own; float Housing = 0.0f;
		GetOwnYields(Pair.Value, Own, Housing);
		Total += Own;
	}

	// 工作格上的加成
	const bool bEtemenankiCiv  = CivHas(World, City->Civilization, TEXT("Etemenanki"));
	const bool bEtemenankiCity = CityHas(World, CityHandle, TEXT("Etemenanki"));
	const bool bGreatBathCity  = CityHas(World, CityHandle, TEXT("GreatBath"));
	if (!bEtemenankiCiv && !bGreatBathCity) { return Total; }

	for (const TPair<FPersonHandle, int32>& Work : City->WorkAssignments)
	{
		if (!World.GetGrid().IsValidIndex(Work.Value)) { continue; }
		const FTile& Tile = World.GetMap().GetTile(Work.Value);

		// 通天塔：全国沼泽 科技 +2 生产力 +1；本城泛滥平原 科技 +1 生产力 +1
		if (bEtemenankiCiv && Tile.Feature == EFeatureType::Marsh)
		{
			Total.Values[(int32)EYieldType::Science] += 2.0f;
			Total.Values[(int32)EYieldType::Production] += 1.0f;
		}
		if (bEtemenankiCity && Tile.Feature == EFeatureType::Floodplains)
		{
			Total.Values[(int32)EYieldType::Science] += 1.0f;
			Total.Values[(int32)EYieldType::Production] += 1.0f;
		}
		// 洗礼池：本城泛滥平原 信仰 +1（本作还没有洪水，先无条件给；防洪等灾害系统 Q-015）
		if (bGreatBathCity && Tile.Feature == EFeatureType::Floodplains)
		{
			Total.Values[(int32)EYieldType::Faith] += 1.0f;
		}
	}
	return Total;
}

float GetCityHousing(const FXWWorld& World, FCityHandle CityHandle)
{
	float Total = 0.0f;
	for (const TPair<int32, FName>& Pair : World.GetMap().GetConstructedWonders())
	{
		if (World.GetCities().GetTileOwner(Pair.Key) != CityHandle) { continue; }
		FYields Own; float Housing = 0.0f;
		GetOwnYields(Pair.Value, Own, Housing);
		Total += Housing;
	}
	return Total;
}

float GetGrowthMultiplier(const FXWWorld& World, FCityHandle CityHandle)
{
	// 悬圃：所有城市发展加速 15%（civilopedia）
	const FCity* City = World.GetCities().Find(CityHandle);
	return (City && CivHas(World, City->Civilization, TEXT("HangingGardens"))) ? 1.15f : 1.0f;
}

float GetCitySerenity(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return 0.0f; }

	float Total = 0.0f;

	// 洗礼池（9-c 重写）：本城安宁度 +1（文明6 是娱乐区域 +1 宜居度，本作没有娱乐区域）
	if (CityHas(World, CityHandle, TEXT("GreatBath"))) { Total += 1.0f; }

	// 月狩祠：神迹 4 格内（六边形格距）每个营地 / 牧场 / 种植园 +1 —— 给改良所属的城，只算神迹主人文明的城
	const int32 ArtemisTile = World.GetMap().FindConstructedWonder(TEXT("TempleOfArtemis"));
	if (ArtemisTile != INDEX_NONE && CivHas(World, City->Civilization, TEXT("TempleOfArtemis")))
	{
		static const FName Kinds[] = { TEXT("Camp"), TEXT("Pasture"), TEXT("Plantation") };
		for (int32 Tile : City->OwnedTiles)
		{
			if (World.GetGrid().GetDistance(ArtemisTile, Tile) > 4) { continue; }
			const FImprovementId Working = World.GetMap().GetTile(Tile).GetWorkingImprovement();   // 被破坏的不算（d4-c）
			const FImprovementDef* Def = Working.IsValid() ? XWImprovements::Find(Working) : nullptr;
			if (!Def) { continue; }
			for (FName Kind : Kinds)
			{
				if (Def->Id == Kind) { Total += 1.0f; break; }
			}
		}
	}
	return Total;
}

} // namespace XWWonder

// 登记给星位图的跨表校验（解耦 J5）：星位图不回头调构筑神迹
namespace
{
	bool WonderExistsForProgress(FName Id) { return XWWonder::Find(Id) != nullptr; }

	FXWUnlockTargetRegistrar GWonderUnlockTarget(EUnlockType::Wonder, &WonderExistsForProgress);
}

// 登记给生产项的显示名（解耦 J6）：生产不回头调构筑神迹
namespace
{
	bool FindWonderNameForProduction(FName Id, FString& OutName)
	{
		const FWonderDef* Def = XWWonder::Find(Id);
		if (!Def) { return false; }
		OutName = Def->DisplayName;
		return true;
	}

	FXWProductionNameRegistrar GWonderProductionName(EProductionItemType::Wonder, &FindWonderNameForProduction);
}
