// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Treasure.h"
#include "World/WorldEvents.h"
#include "World/Monsters.h"
#include "World/AppeasementKinds.h"
#include "Entity/CivilizationTypes.h"
#include "Progress/CivilizationProgress.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MovementRules.h"
#include "World/AppeasementRoll.h"
#include "World/Items.h"
#include "World/ReasonPool.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetTreasureKindName(ETreasureKind Kind)
{
	switch (Kind)
	{
	case ETreasureKind::Pit:     return XWText::Ptr(TEXT("Enum.ETreasureKind.Pit"));
	case ETreasureKind::Village: return XWText::Ptr(TEXT("Enum.ETreasureKind.Village"));
	case ETreasureKind::Grotto:  return XWText::Ptr(TEXT("Enum.ETreasureKind.Grotto"));
	case ETreasureKind::Wreck:   return XWText::Ptr(TEXT("Enum.ETreasureKind.Wreck"));
	case ETreasureKind::Barrow:  return XWText::Ptr(TEXT("Enum.ETreasureKind.Barrow"));
	default:                     return XWText::Ptr(TEXT("Enum.ETreasureKind.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetTreasureKindName */
const TCHAR* GetTreasureKindId(ETreasureKind Value)
{
	switch (Value)
	{
	case ETreasureKind::Pit: return TEXT("Pit");
	case ETreasureKind::Village: return TEXT("Village");
	case ETreasureKind::Grotto: return TEXT("Grotto");
	case ETreasureKind::Wreck: return TEXT("Wreck");
	case ETreasureKind::Barrow: return TEXT("Barrow");
	default: return TEXT("?");
	}
}

namespace XWTreasure
{

FName GetMapDefId()
{
	return FName(TEXT("TreasureMap"));
}

float GetCheckChance(float Attribute)
{
	return FMath::Clamp((Attribute - 8.0f) / 10.0f, 0.10f, 0.95f);
}

const TCHAR* GetExploreResultName(EExploreResult Result)
{
	switch (Result)
	{
	case EExploreResult::Ok:               return XWText::Ptr(TEXT("Enum.EExploreResult.Ok"));
	case EExploreResult::NoPerson:         return XWText::Ptr(TEXT("Enum.EExploreResult.NoPerson"));
	case EExploreResult::NotAMap:          return XWText::Ptr(TEXT("Enum.EExploreResult.NotAMap"));
	case EExploreResult::NotYourMap:       return XWText::Ptr(TEXT("Enum.EExploreResult.NotYourMap"));
	case EExploreResult::NotOnSite:        return XWText::Ptr(TEXT("Enum.EExploreResult.NotOnSite"));
	case EExploreResult::AlreadyExploring: return XWText::Ptr(TEXT("Enum.EExploreResult.AlreadyExploring"));
	case EExploreResult::GuardianAlive:    return XWText::Ptr(TEXT("Enum.EExploreResult.GuardianAlive"));
	default:                               return XWText::Ptr(TEXT("Enum.EExploreResult.Default"));
	}
}

namespace
{
	/** 最近发生的事（AI b5）：探查完 */
	void NoteExplore(FXWWorld& World, FPersonHandle Explorer, int32 Tile, int32 Got, const FString& What)
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::ExploreDone;
		E.Person = Explorer;
		E.Tile = Tile;
		E.Count = Got;
		E.OtherName = What;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 这座城的库还放不放得下一件 */
	bool HasRoom(const FXWWorld& World, FCityHandle City)
	{
		const FItemLocation Where = FItemLocation::InCity(City);
		const int32 Capacity = XWItems::GetCapacity(World, Where);
		return Capacity < 0 || XWItems::GetUsedSlots(World, Where) < Capacity;   // -1 = 不限（2026-09-27 起城市库不设上限）
	}

	/**
	 * 城 `SearchRadius` 格内、从市中心走得到的格（广度优先，顺序确定）；已有藏宝点的格不算。
	 * 文明点亮了近海涉水：能涉水的水格也走得过去、也能放（ER-6-11g pre-2）；对不上安抚物种类的格（大洋）不放
	 */
	void CollectCandidates(const FXWWorld& World, FCityHandle CityHandle, TArray<int32>& Out)
	{
		const FHexGrid& Grid = World.GetGrid();
		const FWorldMap& Map = World.GetMap();
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const int32 Center = City->CenterTile;
		FMovementCostParams Move = World.MovementParams;
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization))
		{
			Move.bCoastalWading = XWProgress::IsUnlocked(EUnlockType::Other, TEXT("CoastalWading"), Civ->Progress, World.GetTrees());
		}

		TSet<int32> Taken;
		for (const FTreasureSite& Site : World.TreasureSites) { Taken.Add(Site.Tile); }

		TMap<int32, int32> Depth;
		TArray<int32> Queue;
		Depth.Add(Center, 0);
		Queue.Add(Center);

		TArray<int32> Neighbors;
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 Tile = Queue[Head];
			const int32 D = Depth[Tile];
			if (Tile != Center && !Taken.Contains(Tile) && !XWAppeasementKinds::FindForTile(Map.GetTile(Tile)).IsNone()) { Out.Add(Tile); }
			if (D >= World.TreasureParams.SearchRadius) { continue; }

			Neighbors.Reset();
			Grid.GetNeighbors(Tile, Neighbors);
			for (int32 Next : Neighbors)
			{
				if (Next == INDEX_NONE || Depth.Contains(Next)) { continue; }
				const FTile& T = Map.GetTile(Next);
				const bool bWade = T.IsWater() && XWMovement::IsWadeable(Map, Next, Move);   // 涉水（近海涉水点亮后）
				if ((T.IsWater() && !bWade) || !XWMovement::IsStandable(Map, Next, Move)
					|| (!bWade && !XWMovement::CanCrossTerrace(Map, Tile, Next, Move))) { continue; }
				Depth.Add(Next, D + 1);
				Queue.Add(Next);
			}
		}
	}

	/** 这一格能出哪几种（土穴任意陆地；弃村要平地的平原 / 草原；浅窟要丘陵），等概率挑一种 */
	ETreasureKind RollKind(const FTile& Tile, FRandomStream& Stream, float BarrowWeight)
	{
		if (Tile.IsWater()) { return ETreasureKind::Wreck; }   // 水格只出沉船（ER-6-11g pre-2）
		TArray<TPair<ETreasureKind, float>, TInlineAllocator<4>> Kinds;
		Kinds.Add({ ETreasureKind::Pit, 1.0f });
		if (Tile.Elevation == EElevationType::Flat
			&& (Tile.Terrain == ETerrainType::Plains || Tile.Terrain == ETerrainType::Grassland))
		{
			Kinds.Add({ ETreasureKind::Village, 1.0f });
		}
		if (Tile.Elevation == EElevationType::Hills)
		{
			Kinds.Add({ ETreasureKind::Grotto, 1.0f });
		}
		if (BarrowWeight > 0.0f) { Kinds.Add({ ETreasureKind::Barrow, BarrowWeight }); }   // 古冢：任意陆地，按权重（R4）
		float Total = 0.0f;
		for (const TPair<ETreasureKind, float>& K : Kinds) { Total += K.Value; }
		float Pick = Stream.FRand() * Total;
		for (const TPair<ETreasureKind, float>& K : Kinds)
		{
			if (Pick < K.Value) { return K.Key; }
			Pick -= K.Value;
		}
		return Kinds.Last().Key;
	}

	/** 古冢第一次探查满了：在旁边刷守墓者，图和藏宝点都留着（R4） */
	void RevealBarrow(FXWWorld& World, FTreasureSite& Site)
	{
		Site.bRevealed = true;
		Site.Explorer = FPersonHandle();
		Site.ExploreTurns = 0;
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Site.Tile, Neighbors);
		for (int32 N : Neighbors)
		{
			if (N == INDEX_NONE || World.GetMap().GetTile(N).IsWater()) { continue; }
			Site.Guardian = XWMonsters::Spawn(World, World.TreasureParams.BarrowGuardian, N);
			if (Site.Guardian.IsSet()) { break; }
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] Treasure site at tile %d revealed: a barrow. %s"), Site.Tile,
			Site.Guardian.IsSet() ? TEXT("a guardian appeared; defeat it before exploring") : TEXT("no room nearby for the guardian"));
	}

	/** 掷一次（场景可固定成 `FXWWorld::DebugTreasureRoll`） */
	float Roll(FXWWorld& World)
	{
		return World.DebugTreasureRoll >= 0.0f ? World.DebugTreasureRoll : World.GetRandom(EXWRandom::Exploration).FRand();
	}

	bool Check(float Attribute, FXWWorld& World)
	{
		return Roll(World) < GetCheckChance(Attribute);
	}


	/** 探查满了：判定、开安抚物、图用掉、藏宝点删掉 */
	void Resolve(FXWWorld& World, int32 SiteIndex)
	{
		if (World.TreasureSites[SiteIndex].Kind == ETreasureKind::Barrow && !World.TreasureSites[SiteIndex].bRevealed)
		{
			RevealBarrow(World, World.TreasureSites[SiteIndex]);
			return;
		}
		const FTreasureSite Site = World.TreasureSites[SiteIndex];
		FPerson* Person = World.GetEntities().FindPerson(Site.Explorer);
		FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);

		(void)Stream;
		bool bGot = true;   // 先判拿不拿得到（ER-6-11g pre-2：过了才拿得到，没过什么都没有）
		FString Detail;

		switch (Site.Kind)
		{
		case ETreasureKind::Village:
		{
			const float Attr = FMath::Max(Person->GetEffectiveAttribute(EAttribute::Strength),
				Person->GetEffectiveAttribute(EAttribute::Agility));
			bGot = Check(Attr, World);
			Detail = XWText::Fmt(TEXT("Treasure.CheckStrAgi"),
				TEXT("Value"), XWText::Num(Attr, 1), TEXT("Percent"), XWText::Num(GetCheckChance(Attr) * 100.0f), TEXT("Result"), FText::FromString(XWText::Str(bGot ? TEXT("Treasure.Passed") : TEXT("Treasure.Failed"))));
			break;
		}
		case ETreasureKind::Wreck:
		{
			const float Attr = FMath::Max(Person->GetEffectiveAttribute(EAttribute::Endurance),
				Person->GetEffectiveAttribute(EAttribute::Intelligence));
			bGot = Check(Attr, World);
			Detail = XWText::Fmt(TEXT("Treasure.CheckEndInt"),
				TEXT("Value"), XWText::Num(Attr, 1), TEXT("Percent"), XWText::Num(GetCheckChance(Attr) * 100.0f), TEXT("Result"), FText::FromString(XWText::Str(bGot ? TEXT("Treasure.Passed") : TEXT("Treasure.Failed"))));
			break;
		}
		case ETreasureKind::Grotto:
		{
			const float End = Person->GetEffectiveAttribute(EAttribute::Endurance);
			const float Agi = Person->GetEffectiveAttribute(EAttribute::Agility);
			const bool bEnd = Check(End, World);
			const bool bAgi = Check(Agi, World);
			Detail = XWText::Fmt(TEXT("Treasure.CheckBoth"),
				TEXT("End"), XWText::Num(End, 1), TEXT("EndPercent"), XWText::Num(GetCheckChance(End) * 100.0f), TEXT("EndResult"), FText::FromString(XWText::Str(bEnd ? TEXT("Treasure.Pass") : TEXT("Treasure.Failed"))),
				TEXT("Agi"), XWText::Num(Agi, 1), TEXT("AgiPercent"), XWText::Num(GetCheckChance(Agi) * 100.0f), TEXT("AgiResult"), FText::FromString(XWText::Str(bAgi ? TEXT("Treasure.Pass") : TEXT("Treasure.Failed"))));

			bGot = bEnd && bAgi;
			if (!bGot)
			{
				// 没过：掉 GrottoFailDivinityLoss 神性，全部进伤兵池（回城能捞回来）
				const float Lost = FMath::Min(World.TreasureParams.GrottoFailDivinityLoss, FMath::Max(0.0f, Person->GetHeldDivinity()));
				Person->BoundReason = FMath::Max(0.0f, Person->BoundReason - Lost);
				Person->WoundedTroops += Lost;
				if (Person->GetHeldDivinity() <= 0.0f) { Person->bIncapacitated = true; }
				Detail += XWText::Fmt(TEXT("Treasure.Lost"), TEXT("Amount"), XWText::Num(Lost));
			}
			break;
		}
		default:
			Detail = XWText::Str(TEXT("Treasure.NoCheck"));
			break;
		}

		if (!bGot)
		{
			// 没过：什么都没拿到，图用掉、藏宝点删掉（用户定甲）
			UE_LOG(LogTemp, Log, TEXT("[XW] %s explored a %s (%s): found nothing."), *Person->Name, GetTreasureKindId(Site.Kind), *Detail);
			NoteExplore(World, Site.Explorer, Site.Tile, 0, FString());
			XWItems::Destroy(World, Site.Map);
			World.TreasureSites.RemoveAt(SiteIndex);
			return;
		}

		// 拿到了：再掷品级（土穴只出普通；其余优秀 FineChance%）
		EAppeasementTier Tier = EAppeasementTier::Common;
		if (Site.Kind == ETreasureKind::Barrow)
		{
			// 古冢（R4）：优秀必得；到了 BarrowFlawlessFromEra 那个时代起有几率无暇（远古只出优秀，用户定）
			const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
			const bool bFlawlessEra = Civ && Civ->Progress.Era >= World.TreasureParams.BarrowFlawlessFromEra;
			Tier = (bFlawlessEra && Roll(World) < World.TreasureParams.BarrowFlawlessChance / 100.0f) ? EAppeasementTier::Flawless : EAppeasementTier::Fine;
			Detail = XWText::Str(TEXT("Treasure.GuardianDead"));
		}
		else if (Site.Kind != ETreasureKind::Pit && Roll(World) < World.TreasureParams.FineChance / 100.0f) { Tier = EAppeasementTier::Fine; }

		// 开出安抚物：种类看藏宝点的格（ER-6-11g pre-2）；凝固的理性从犹格池里划走（守恒）
		FName Kind = XWAppeasementKinds::FindForTile(World.GetMap().GetTile(Site.Tile));
		if (Kind.IsNone()) { Kind = FName(TEXT("Appeasement.Generic")); }
		FItemInstance Item = XWAppeasement::MakeAtTier(Kind, Tier);
		Item.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);

		// 放进本文明首都的库；放不下就留在藏宝点那一格
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Person->Civilization);
		const bool bToCapital = Capital.IsSet() && HasRoom(World, Capital);
		const FItemLocation Where = bToCapital ? FItemLocation::InCity(Capital) : FItemLocation::OnTile(Site.Tile);
		const FItemHandle Placed = XWItems::PlaceInstance(World, MoveTemp(Item), Where);

		UE_LOG(LogTemp, Log, TEXT("[XW] %s explored a %s (%s): found %s, %s."),
			*Person->Name, GetTreasureKindId(Site.Kind), *Detail,
			*XWItems::Describe(World, Placed), bToCapital ? TEXT("sent to the capital vault") : TEXT("capital vault full, left on site"));
		NoteExplore(World, Site.Explorer, Site.Tile, 1, XWItems::Describe(World, Placed));

		XWItems::Destroy(World, Site.Map);
		World.TreasureSites.RemoveAt(SiteIndex);
	}
}

void GetCandidateTiles(const FXWWorld& World, FCityHandle City, TArray<int32>& Out)
{
	Out.Reset();
	CollectCandidates(World, City, Out);
}

FItemHandle CreateMapAt(FXWWorld& World, FCityHandle CityHandle, int32 Tile, ETreasureKind Kind)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FCityHandle Capital = City ? World.GetCities().GetCapitalOf(City->Civilization) : FCityHandle();
	if (!Capital.IsSet() || !World.GetGrid().IsValidIndex(Tile)) { return FItemHandle(); }
	FTreasureSite Site;
	Site.Tile = Tile;
	Site.Kind = Kind == ETreasureKind::Num ? RollKind(World.GetMap().GetTile(Tile), World.GetRandom(EXWRandom::Exploration), World.TreasureParams.BarrowWeight) : Kind;
	Site.Map = XWItems::Create(World, GetMapDefId(), FItemLocation::InCity(Capital));
	if (!Site.Map.IsSet()) { return FItemHandle(); }
	World.TreasureSites.Add(Site);
	return Site.Map;
}

FItemHandle CreateMap(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->CenterTile == INDEX_NONE) { return FItemHandle(); }

	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	if (!Capital.IsSet() || !HasRoom(World, Capital))
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW] %s hidden oracle cannot be issued: no capital or the vault is full; retry next turn"),
			*City->Name);
		return FItemHandle();
	}

	TArray<int32> Candidates;
	CollectCandidates(World, CityHandle, Candidates);
	if (Candidates.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW] %s has no reachable land within %d tiles; hidden oracle cannot be issued"),
			*City->Name, World.TreasureParams.SearchRadius);
		return FItemHandle();
	}

	FRandomStream& Stream = World.GetRandom(EXWRandom::Exploration);
	FTreasureSite Site;
	Site.Tile = Candidates[Stream.RandRange(0, Candidates.Num() - 1)];
	Site.Kind = RollKind(World.GetMap().GetTile(Site.Tile), Stream, World.TreasureParams.BarrowWeight);
	Site.Map = XWItems::Create(World, GetMapDefId(), FItemLocation::InCity(Capital));
	if (!Site.Map.IsSet()) { return FItemHandle(); }

	World.TreasureSites.Add(Site);

	UE_LOG(LogTemp, Log, TEXT("[XW] %s obtained a hidden oracle pointing to tile %d (type unknown until explored)."),
		*City->Name, Site.Tile);
	return Site.Map;
}

const FTreasureSite* FindSiteOfMap(const FXWWorld& World, FItemHandle Map)
{
	for (const FTreasureSite& Site : World.TreasureSites)
	{
		if (Site.Map == Map) { return &Site; }
	}
	return nullptr;
}

EExploreResult CanStartExplore(const FXWWorld& World, FPersonHandle PersonHandle, FItemHandle Map)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || Person->IsIncapacitated()) { return EExploreResult::NoPerson; }

	int32 SiteIndex = INDEX_NONE;
	for (int32 Index = 0; Index < World.TreasureSites.Num(); ++Index)
	{
		if (World.TreasureSites[Index].Map == Map) { SiteIndex = Index; break; }
	}
	const FItemInstance* MapItem = World.Items.Find(Map);
	if (SiteIndex == INDEX_NONE || !MapItem) { return EExploreResult::NotAMap; }

	const FCity* Holder = MapItem->Where.Place == EItemPlace::City
		? World.GetCities().Find(MapItem->Where.City) : nullptr;
	if (!Holder || Holder->Civilization != Person->Civilization) { return EExploreResult::NotYourMap; }

	const FTreasureSite& Site = World.TreasureSites[SiteIndex];
	if (!Person->IsOnMap() || Person->TileIndex != Site.Tile) { return EExploreResult::NotOnSite; }

	// 古冢揭晓过、守墓者还活着：先打死它（R4）
	if (Site.Kind == ETreasureKind::Barrow && Site.bRevealed && World.GetEntities().FindPerson(Site.Guardian))
	{
		return EExploreResult::GuardianAlive;
	}

	if (Site.Explorer.IsSet() && Site.Explorer != PersonHandle
		&& World.GetEntities().FindPerson(Site.Explorer))
	{
		return EExploreResult::AlreadyExploring;
	}
	return EExploreResult::Ok;
}

EExploreResult StartExplore(FXWWorld& World, FPersonHandle PersonHandle, FItemHandle Map)
{
	if (const EExploreResult Check = CanStartExplore(World, PersonHandle, Map); Check != EExploreResult::Ok) { return Check; }
	FTreasureSite& Site = *World.TreasureSites.FindByPredicate([Map](const FTreasureSite& S) { return S.Map == Map; });
	if (Site.Explorer != PersonHandle)
	{
		Site.Explorer = PersonHandle;
		Site.ExploreTurns = 0;
	}
	return EExploreResult::Ok;
}

void TickExplore(FXWWorld& World)
{
	// ⚠️ 按藏宝点生成顺序 —— 确定性。结算会删掉当前这一处，所以删了就不前进
	for (int32 Index = 0; Index < World.TreasureSites.Num(); )
	{
		FTreasureSite& Site = World.TreasureSites[Index];

		// 图没了（城被毁、道具被销毁），这一处也就没了
		if (!World.Items.Find(Site.Map))
		{
			World.TreasureSites.RemoveAt(Index);
			continue;
		}

		if (!Site.Explorer.IsSet()) { ++Index; continue; }

		const FPerson* Person = World.GetEntities().FindPerson(Site.Explorer);
		if (!Person || Person->IsIncapacitated() || !Person->IsOnMap() || Person->TileIndex != Site.Tile)
		{
			// 人走开或倒下：这次探查作废
			Site.Explorer = FPersonHandle();
			Site.ExploreTurns = 0;
			++Index;
			continue;
		}

		if (++Site.ExploreTurns < World.TreasureParams.ExploreTurnsNeeded) { ++Index; continue; }

		Resolve(World, Index);
	}
}

} // namespace XWTreasure
