// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Wonders.h"

#include "World/Chronicle.h"
#include "Core/XWData.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Church.h"
#include "World/Modifiers.h"
#include "World/Spatial.h"
#include "World/ProductionItem.h"
#include "World/XWWorld.h"
#include "World/ProductionQueue.h"
#include "Core/XWText.h"
#include "Core/XWDiag.h"

namespace XWWonder
{

namespace
{
	const TCHAR* WonderFile = TEXT("Wonders.csv");

	TArray<FWonderDef>& WonderStorage() { static TArray<FWonderDef> T; return T; }
	bool& WonderLoaded() { static bool b = false; return b; }

	const TCHAR* DoctrineFile = TEXT("WonderDoctrineEffects.csv");

	bool ParseEffects(const FXWCsvTable& T, int32 Row, const TCHAR* Column, TArray<FModifierEntry>& Out, TArray<FString>& OutErrors)
	{
		const FString Text = T.Get(Row, T.FindColumn(Column)).TrimStartAndEnd();
		FString Error;
		if (Text.IsEmpty() || XWModifiers::ParseEntries(Text, Out, Error)) { return true; }
		OutErrors.Add(T.Where(Row, Column) + TEXT(" ") + Error);
		return false;
	}

	/** 读 `Wonders.csv` 与 `WonderDoctrineEffects.csv`（第 6 步 6a 重做） */
	void LoadWonders(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Pathway"), TEXT("ProductionCost"),
			TEXT("SiteRange"), TEXT("Terrains"), TEXT("Features"), TEXT("Elevations"), TEXT("Placement"), TEXT("Effects") };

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
			D.Pathway = XWData::ParseIdCell(T, Row, TEXT("Pathway"));
			if (D.Pathway.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" is empty")); }
			XWData::ParseFloat(T, Row, C(TEXT("ProductionCost")), D.ProductionCost, OutErrors);
			D.SiteRange = XWData::ParseIdCell(T, Row, TEXT("SiteRange"));
			if (!XWSpatial::FindRange(D.SiteRange)) { OutErrors.Add(T.Where(Row, TEXT("SiteRange")) + TEXT(" is not a range in Ranges.csv")); }
			XWData::ParseEnumList(T, Row, TEXT("Terrains"), &GetTerrainId, D.Terrains, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Features"), &GetFeatureId, D.Features, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Elevations"), &GetElevationId, D.Elevations, OutErrors);
			{
				FString PlaceError;
				if (!XWPlacement::Parse(T.Get(Row, C(TEXT("Placement"))), D.Placement, PlaceError)) { OutErrors.Add(T.Where(Row, TEXT("Placement")) + TEXT(" ") + PlaceError); }
			}
			ParseEffects(T, Row, TEXT("Effects"), D.Effects, OutErrors);
			D.PlacementText = XWData::Text(TEXT("Wonders"), D.Id.ToString(), TEXT("Placement"));
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}

		// 按国教教义的作用（用户定甲：每座 × 每种教义一条）；教义 Id 的跨表校验在下面的 RegisterCheck（不回头调教会）
		static const TArray<FString> DocRequired = { TEXT("Wonder"), TEXT("Doctrine"), TEXT("Effects") };
		FXWCsvTable DT;
		XWData::LoadCsv(DoctrineFile, DocRequired, DT, OutErrors);
		for (int32 Row = 0; Row < DT.Rows.Num(); ++Row)
		{
			const FName Wonder = XWData::ParseIdCell(DT, Row, TEXT("Wonder"));
			const FName Doctrine = XWData::ParseIdCell(DT, Row, TEXT("Doctrine"));
			FWonderDef* Def = Out.FindByPredicate([Wonder](const FWonderDef& D) { return D.Id == Wonder; });
			if (!Def) { OutErrors.Add(DT.Where(Row, TEXT("Wonder")) + TEXT(" not in ") + WonderFile); continue; }
			if (Doctrine.IsNone() || Def->DoctrineEffects.Contains(Doctrine)) { OutErrors.Add(DT.Where(Row, TEXT("Doctrine")) + TEXT(" empty or duplicate for this wonder")); continue; }
			ParseEffects(DT, Row, TEXT("Effects"), Def->DoctrineEffects.Add(Doctrine), OutErrors);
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
	case EWonderResult::WrongPathway:      return XWText::Ptr(TEXT("Enum.EWonderResult.WrongPathway"));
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
	/** 地形、地貌、起伏要求与位置条件（表里写的；空 = 不限） */
	bool MatchesSite(const FXWWorld& World, const FWonderDef& Def, int32 Tile)
	{
		const FTile& T = World.GetMap().GetTile(Tile);
		return (Def.Terrains.Num() == 0 || Def.Terrains.Contains(T.Terrain)) && (Def.Features.Num() == 0 || Def.Features.Contains(T.Feature))
			&& (Def.Elevations.Num() == 0 || Def.Elevations.Contains(T.Elevation)) && XWPlacement::Check(World, Def.Placement, Tile);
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
		if (World.GetEntities().FindCivilization(City->Civilization))
		{
			XWHoldings::Earn(World, FHolder::OfCity(CityHandle), EYieldType::Gold, ToGold, TEXT("WonderRefund"));
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] %s %s: %.0f production invested, %.0f moved to the next item, %.0f converted to gold"),
			*City->Name, *Why, Invested, ToNext, ToGold);
	}

	/** 真的落地：占格、撤掉别城在建的同一座、扩边 */
	void Complete(FXWWorld& World, FCityHandle CityHandle, FName Id, int32 Tile)
	{
		World.GetMapMutable().SetConstructedWonder(Tile, Id);
		World.GetDistricts().InvalidateAdjacencyNear(Tile, World.GetGrid(), 1);   // 挨着神迹的区域（吟游者广场，L3a-3）重算相邻加成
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

		// 扩边（用户定 10-22）：领土往外整整扩一圈——挨着现有领土、没有主的格都归这座城（按格号，确定）
		TSet<int32> Ring;
		if (const FCity* Builder = World.GetCities().Find(CityHandle))
		{
			for (int32 Owned : Builder->OwnedTiles)
			{
				TArray<int32> Around;
				World.GetGrid().GetNeighbors(Owned, Around);
				for (int32 N : Around) { if (N != INDEX_NONE && !World.GetCities().GetTileOwner(N).IsSet()) { Ring.Add(N); } }
			}
		}
		TArray<int32> Claim = Ring.Array();
		Claim.Sort();
		int32 Claimed = 0;
		for (int32 T : Claim) { Claimed += World.GetCities().ClaimTile(CityHandle, T) ? 1 : 0; }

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

	const FWonderDef* Def = Find(Id);
	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	if (!Civ || Civ->Pathway != Def->Pathway) { return EWonderResult::WrongPathway; }   // 只有主神是这条途径的文明能建
	if (!XWProgress::IsUnlocked(EUnlockType::Wonder, Id, Civ->Progress, World.GetTrees())) { return EWonderResult::NotUnlocked; }   // 解锁它的星点亮了才能建（L2a）

	const FWorldMap& Map = World.GetMap();
	if (Map.FindConstructedWonder(Id) != INDEX_NONE) { return EWonderResult::AlreadyBuilt; }

	if (!World.GetGrid().IsValidIndex(Tile)) { return EWonderResult::TileOccupied; }
	const FRangeDef* Range = XWSpatial::FindRange(Def->SiteRange);   // 空间骨架（C0-15）
	if (!Range || XWSpatial::GetDistance(World, City->CenterTile, Tile, Range->Distance, Range->Radius + 1) > Range->Radius) { return EWonderResult::TooFarFromCenter; }
	if (World.GetCities().GetTileOwner(Tile) != CityHandle) { return EWonderResult::NotOwnedByCity; }

	const FTile& T = Map.GetTile(Tile);
	if (Tile == City->CenterTile || World.GetDistricts().HasDistrictAt(Tile) || T.Improvement.IsValid()
		|| T.Landmark.IsValid() || Map.HasConstructedWonder(Tile) || T.IsWater()
		|| T.Elevation == EElevationType::Mountains || Map.GetTerrace(Tile).bStranded)
	{
		return EWonderResult::TileOccupied;
	}

	return MatchesSite(World, *Def, Tile) ? EWonderResult::Ok : EWonderResult::TerrainNotAllowed;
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


// ---------------------------------------------------------------------------
// 作用（第 6 步 6a）：基本作用 + 按国教现在教义的那一份，交给效果骨架
// ---------------------------------------------------------------------------

namespace
{
	/** 一座神迹给一个对象的条目：城的给所在城（带 `>Civ` 的给本国每座城），文明的给全国，人的给本国人，格的给所在城的格 */
	void ProvideWonders(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Wonders");   // 性能取样（L9c 加成提速）
		FCivilizationHandle Civ;
		FCityHandle City;
		switch (Target.Scope)
		{
		case EModifierScope::Tile: City = World.GetCities().GetTileOwner(Target.Tile); break;
		case EModifierScope::City: City = Target.City; break;
		case EModifierScope::Civ: Civ = Target.Civ; break;
		case EModifierScope::Person: if (const FPerson* P = World.GetEntities().FindPerson(Target.Person); P && !P->IsMonster()) { Civ = P->Civilization; } break;
		default: return;
		}
		if (City.IsSet()) { if (const FCity* C = World.GetCities().Find(City)) { Civ = C->Civilization; } }
		if (!Civ.IsSet() || World.GetMap().GetConstructedWonders().Num() == 0) { return; }
		const FName Doctrine = XWChurch::GetStateDoctrine(World, Civ);
		for (const TPair<int32, FName>& Pair : World.GetMap().GetConstructedWonders())
		{
			const FCityHandle Owner = World.GetCities().GetTileOwner(Pair.Key);
			const FCity* OwnerCity = World.GetCities().Find(Owner);
			if (!OwnerCity || OwnerCity->Civilization != Civ) { continue; }
			const bool bOwnCity = !City.IsSet() || Owner == City;   // 城、格：这座城自己的神迹全给；别城的只给带 >Civ 的
			const FWonderDef* Def = Find(Pair.Value);
			if (!Def) { continue; }
			auto Emit = [&](const TArray<FModifierEntry>& List)
			{
				for (const FModifierEntry& E : List)
				{
					if (!Query.Wants(E.Effect)) { continue; }
					const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
					if (!Effect || Effect->Scope != Target.Scope) { continue; }
					if (Target.Scope == EModifierScope::City ? (E.bToCivCities ? false : !bOwnCity) : !bOwnCity) { continue; }
					FModifierHit& Hit = Out.AddDefaulted_GetRef();
					Hit.SourceKind = TEXT("Wonder");
					Hit.SourceId = Def->Id;
					if (Query.bNames) { Hit.SourceName = Def->DisplayName; }
					Hit.Entry = E;
				}
			};
			Emit(Def->Effects);
			if (const TArray<FModifierEntry>* ByDoctrine = Doctrine.IsNone() ? nullptr : Def->DoctrineEffects.Find(Doctrine)) { Emit(*ByDoctrine); }
		}
	}
	FXWModifierProviderRegistrar GWonderProvider(&ProvideWonders);

	/** 按教义那张表里的教义要在教义表里（读完全部表后查） */
	struct FWonderDoctrineCheck
	{
		FWonderDoctrineCheck()
		{
			XWData::RegisterCheck(TEXT("Wonder doctrine effects"), [](TArray<FString>& OutErrors)
			{
				for (const FWonderDef& Def : GetAll())
				{
					for (const TPair<FName, TArray<FModifierEntry>>& Pair : Def.DoctrineEffects)
					{
						if (!XWChurch::IsDoctrine(Pair.Key)) { OutErrors.Add(FString::Printf(TEXT("WonderDoctrineEffects.csv %s: %s is not in Doctrines.csv"), *Def.Id.ToString(), *Pair.Key.ToString())); }
					}
				}
			});
		}
	};
	FWonderDoctrineCheck GWonderDoctrineCheck;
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
