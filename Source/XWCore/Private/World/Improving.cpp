// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Improving.h"
#include "World/Church.h"
#include "World/Modifiers.h"
#include "Entity/CityTypes.h"
#include "World/ProductionItem.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "World/ProductionQueue.h"
#include "World/Errands.h"
#include "World/MoveOrders.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "Core/XWText.h"

const TCHAR* GetImproveResultName(EImproveResult Result)
{
	switch (Result)
	{
	case EImproveResult::Ok:                 return XWText::Ptr(TEXT("Enum.EImproveResult.Ok"));
	case EImproveResult::InvalidPerson:      return XWText::Ptr(TEXT("Enum.EImproveResult.InvalidPerson"));
	case EImproveResult::NotOnMap:           return XWText::Ptr(TEXT("Enum.EImproveResult.NotOnMap"));
	case EImproveResult::OutsideTerritory:   return XWText::Ptr(TEXT("Enum.EImproveResult.OutsideTerritory"));
	case EImproveResult::UnknownImprovement: return XWText::Ptr(TEXT("Enum.EImproveResult.UnknownImprovement"));
	case EImproveResult::NotUnlocked:        return XWText::Ptr(TEXT("Enum.EImproveResult.NotUnlocked"));
	case EImproveResult::WrongTerrain:       return XWText::Ptr(TEXT("Enum.EImproveResult.WrongTerrain"));
	case EImproveResult::AlreadyImproved:    return XWText::Ptr(TEXT("Enum.EImproveResult.AlreadyImproved"));
	case EImproveResult::OccupiedByDistrict: return XWText::Ptr(TEXT("Enum.EImproveResult.OccupiedByDistrict"));
	case EImproveResult::TileReserved: return XWText::Ptr(TEXT("Enum.EImproveResult.TileReserved"));
	case EImproveResult::NotEnoughGold:      return XWText::Ptr(TEXT("Enum.EImproveResult.NotEnoughGold"));
	case EImproveResult::WrongDoctrine:      return XWText::Ptr(TEXT("Enum.EImproveResult.WrongDoctrine"));
	case EImproveResult::BadPlacement:       return XWText::Ptr(TEXT("Enum.EImproveResult.BadPlacement"));
	case EImproveResult::Busy:               return XWText::Ptr(TEXT("Enum.EImproveResult.Busy"));
	case EImproveResult::TileBeingWorked:    return XWText::Ptr(TEXT("Enum.EImproveResult.TileBeingWorked"));
	default:                                 return XWText::Ptr(TEXT("Enum.EImproveResult.Default"));
	}
}

const TCHAR* GetRepairResultName(ERepairResult Result)
{
	switch (Result)
	{
	case ERepairResult::Ok:             return XWText::Ptr(TEXT("Enum.ERepairResult.Ok"));
	case ERepairResult::NoCity:         return XWText::Ptr(TEXT("Enum.ERepairResult.NoCity"));
	case ERepairResult::NotOwnedByCity: return XWText::Ptr(TEXT("Enum.ERepairResult.NotOwnedByCity"));
	case ERepairResult::NotPillaged:    return XWText::Ptr(TEXT("Enum.ERepairResult.NotPillaged"));
	case ERepairResult::AlreadyQueued:  return XWText::Ptr(TEXT("Enum.ERepairResult.AlreadyQueued"));
	default:                            return XWText::Ptr(TEXT("Enum.ERepairResult.Default"));
	}
}

namespace
{
	XWImprove::FBuiltHook GBuiltHook = nullptr;
	XWImprove::FOutsideCheck GOutsideCheck = nullptr;

	/** 听世界事件：修改良的差事办成，这一格还建得了就建好（第一版落地 L2a-5b） */
	void ImproveOnErrandEnded(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::ErrandEnded || Event.Amount < 0.0f) { return; }
		if (!XWImprove::IsTileWorkKind(Event.Id) || Event.Id == XWImprove::GetQuickWorkKind()) { return; }
		const FErrand* E = XWErrands::Find(World, Event.Count);
		if (!E) { return; }
		const int32 Tile = E->TargetTile;
		const FName ImprovementId = E->Goal;
		if (XWImprove::CanBuildAt(World, Event.Civ, Tile, ImprovementId) != EImproveResult::Ok) { return; }
		World.GetMapMutable().SetImprovement(Tile, XWImprovements::FindId(ImprovementId));
		if (GBuiltHook) { GBuiltHook(World, Event.Civ, Tile, ImprovementId); }   // 登记的钩子：神的特色火耕田刀耕火种（L9b）
	}

	FXWEventListenerRegistrar GImproveListener(&ImproveOnErrandEnded, nullptr);

	/**
	 * 哨堡挡人（L2a-5b）：这一格或相邻的格有没破坏的 `HaltsEnemies` 改良、它所在城的文明与 Viewer 敌对，就算敌方控制区。
	 * 登记给移动（`XWMoveOrders::IsInHostileZoneOfControl`），移动不回头调改良
	 */
	bool ImproveOutpostHalts(const FXWWorld& World, int32 TileIndex, const FPerson& Viewer)
	{
		if (!World.GetGrid().IsValidIndex(TileIndex)) { return false; }
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(TileIndex, Around);
		Around.Add(TileIndex);
		for (int32 T : Around)
		{
			if (T == INDEX_NONE) { continue; }
			const FImprovementDef* Def = XWImprovements::Find(World.GetMap().GetTile(T).GetWorkingImprovement());
			if (!Def || !Def->bHaltsEnemies) { continue; }
			const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(T));
			if (!City || City->Civilization == Viewer.Civilization) { continue; }
			// 同城防（`XWCityDefense::IsHostileTo`）：别国的人要和这座城的文明交战才算；怪物、无文明的人照旧算
			if (Viewer.IsMonster() || !Viewer.Civilization.IsSet() || !City->Civilization.IsSet()
				|| XWRelations::IsAtWar(World.GetEntities(), Viewer.Civilization, City->Civilization))
			{
				return true;
			}
		}
		return false;
	}

	FXWZoneOfControlRegistrar GOutpostZoc(&ImproveOutpostHalts);
}

namespace XWImprove
{
namespace
{
	/** 修改良的钱：这一格所属的那座城的库（首都 = 国库，第一版落地 L4-1）；不在本国领土里从国库出 */
	FHolder PayerOf(const FXWWorld& World, const FPerson& P)
	{
		const FCityHandle Owner = World.GetCities().GetTileOwner(P.TileIndex);
		const FCity* City = World.GetCities().Find(Owner);
		return City && City->Civilization == P.Civilization ? FHolder::OfCity(Owner) : FHolder::Treasury(P.Civilization);
	}
}


/** 这块地在不在这个文明的领土里 */
static bool IsInOwnTerritory(int32 TileIndex, FCivilizationHandle Civ,
	const FXWWorld& World)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);

	for (FCityHandle Handle : Cities)
	{
		const FCity* City = World.GetCities().Find(Handle);
		if (City && City->OwnedTiles.Contains(TileIndex))
		{
			return true;
		}
	}
	return false;
}

void SetHooks(FBuiltHook OnBuilt, FOutsideCheck CanBuildOutside)
{
	GBuiltHook = OnBuilt;
	GOutsideCheck = CanBuildOutside;
}

EImproveResult CanBuildAt(const FXWWorld& World, FCivilizationHandle CivHandle, int32 TileIndex, FName ImprovementId)
{
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	if (!Def)
	{
		return EImproveResult::UnknownImprovement;
	}

	if (!World.GetGrid().IsValidIndex(TileIndex)
		|| (!IsInOwnTerritory(TileIndex, CivHandle, World) && !(GOutsideCheck && GOutsideCheck(World, CivHandle, TileIndex, ImprovementId))))   // 登记的钩子：游牧帐能建在国境外的无主地块（L9b）
	{
		return EImproveResult::OutsideTerritory;
	}

	// ⚠️⚠️ 解锁检查 —— Improvement 是**最后一条接上的**。
	//    在此之前它和 District/Building/BuildTrack 一样，
	//    除了取名字之外从来没被查过。
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Improvement, ImprovementId,
		Civ->Progress, World.GetTrees()))
	{
		return EImproveResult::NotUnlocked;
	}
	if (!XWImprovements::IsAvailableTo(ImprovementId, Civ->Pathway))   // 神的特色（3d-7）：只给对应途径，被本国特色替换的通用改良不能建
	{
		return EImproveResult::NotUnlocked;
	}
	if (!Def->Doctrine.IsNone() && XWChurch::GetStateDoctrine(World, CivHandle) != Def->Doctrine)   // 教义场所（5j）：只建国教现在教义的那一种
	{
		return EImproveResult::WrongDoctrine;
	}

	const FTile& Tile = World.GetMap().GetTile(TileIndex);

	if (Tile.Improvement.IsValid() && !IsDoctrineConversion(World, TileIndex, ImprovementId))   // 别种教义的场所可以直接改建（5j）
	{
		return EImproveResult::AlreadyImproved;
	}

	// ⚠️ 区域占着的地不能再建改良 —— 一块地只能有一个用途
	if (World.GetDistricts().HasDistrictAt(TileIndex))
	{
		return EImproveResult::OccupiedByDistrict;
	}

	// 在建占格（2026-10-07）：排给了区域、构筑神迹的地也不能建改良
	if (World.GetCities().IsTileReserved(TileIndex))
	{
		return EImproveResult::TileReserved;
	}

	// ⭐ 地形要对得上。
	// ⚠️ 但**有对应资源时放行地形限制** —— 文明6 就是这样：
	//    山羊长在丘陵上，牧场就能建在丘陵上，哪怕牧场本身没写允许丘陵。
	// 资源显示（2026-09-26）：这个文明还看不见的资源当作不存在
	const FResourceDefinition* TileResource =
		Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr;
	const bool bResourceMatches =
		TileResource
		&& XWResources::IsVisibleTo(*TileResource, &Civ->Progress)
		&& Def->Improves(TileResource->Name);

	// ⚠️⚠️ 只配资源的那几种（采石场 / 牧场 / 营地 / 种植园 / 渔船 / 油井）——
	//    没有配得上的资源就免谈。⭐ 缺这一条之前它们的地形列表全是空的，
	//    空的等于"不限"，于是一块空沙漠也能盖采石场。
	// ⭐ 神迹格上不能放改良（civilopedia：自然奇观不可改动；2026-09-25 ER-4-5a）
	if (Tile.Landmark.IsValid() || World.GetMap().HasConstructedWonder(TileIndex))   // 构筑神迹格同样不能改良
	{
		return EImproveResult::WrongTerrain;
	}

	if (Def->bRequiresResource && !bResourceMatches)
	{
		return EImproveResult::WrongTerrain;
	}

	if (!bResourceMatches
		&& !Def->MatchesTerrain(Tile.Terrain, Tile.Feature, Tile.Elevation))
	{
		return EImproveResult::WrongTerrain;
	}

	if (!CheckPlacement(World, *Def, TileIndex))   // 位置条件（5j）
	{
		return EImproveResult::BadPlacement;
	}

	return EImproveResult::Ok;
}

bool IsDoctrineConversion(const FXWWorld& World, int32 TileIndex, FName ImprovementId)
{
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	const FImprovementDef* Old = World.GetGrid().IsValidIndex(TileIndex) ? XWImprovements::Find(World.GetMap().GetTile(TileIndex).Improvement) : nullptr;
	return Def && Old && !Def->Doctrine.IsNone() && !Old->Doctrine.IsNone() && Old->Doctrine != Def->Doctrine;
}

bool CheckPlacement(const FXWWorld& World, const FImprovementDef& Def, int32 TileIndex)
{
	return XWPlacement::Check(World, Def.Placement, TileIndex, [&World, &Def, TileIndex](const FPlacementCond& P, bool& bResult)
	{
		if (P.Kind != TEXT("Spaced")) { return false; }   // 教义改良自己的：不挨着同一种
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(TileIndex, Around);
		bResult = !Around.ContainsByPredicate([&World, &Def](int32 T) { if (T == INDEX_NONE) { return false; } const FImprovementId Imp = World.GetMap().GetTile(T).Improvement; return Imp.IsValid() && XWImprovements::IsKind(Imp, Def.Id); });
		return true;
	});
}

EImproveResult CanStart(FPersonHandle PersonHandle, FName ImprovementId,
	const FXWWorld& World)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person)
	{
		return EImproveResult::InvalidPerson;
	}

	// ⚠️ 人得真的站在那块地上 —— 这是"派人走过去"，不是遥控
	if (!Person->IsOnMap())
	{
		return EImproveResult::NotOnMap;
	}

	if (!XWImprovements::Find(ImprovementId))
	{
		return EImproveResult::UnknownImprovement;
	}
	const EImproveResult Here = CanBuildAt(World, Person->Civilization, Person->TileIndex, ImprovementId);
	if (Here != EImproveResult::Ok)
	{
		return Here;
	}
	if (XWErrands::IsBusy(World, PersonHandle))
	{
		return EImproveResult::Busy;
	}
	if (IsTileBeingWorked(World, Person->TileIndex))
	{
		return EImproveResult::TileBeingWorked;
	}
	// 开工时付这一档的金币（L2a-5b），全部文明一样
	const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
	const bool bFree = IsDoctrineConversion(World, Person->TileIndex, ImprovementId);   // 改建教义场所不花金币（5j 用户定）
	if (!Civ || (!bFree && XWHoldings::Get(World, PayerOf(World, *Person), EYieldType::Gold) < GetGoldCost(World, ImprovementId)))
	{
		return EImproveResult::NotEnoughGold;
	}
	return EImproveResult::Ok;
}

float GetGoldCost(const FXWWorld& World, FName ImprovementId)
{
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	const FDistrictParams& P = World.DistrictParams;
	const float Cost = !Def ? 0.0f : Def->Tier >= 3 ? P.ImprovementGoldTier3 : Def->Tier == 2 ? P.ImprovementGoldTier2 : P.ImprovementGoldTier1;
	return FMath::Max(0.0f, Cost);
}

FName GetTileWorkKind(int32 Tier)
{
	static const FName Kinds[] = { FName(TEXT("TileWork1")), FName(TEXT("TileWork2")), FName(TEXT("TileWork3")) };
	return Kinds[FMath::Clamp(Tier, 1, 3) - 1];
}

FName GetQuickWorkKind()
{
	static const FName Kind(TEXT("TileWorkQuick"));
	return Kind;
}

bool IsTileWorkKind(FName Kind)
{
	return Kind == GetQuickWorkKind() || Kind == GetTileWorkKind(1) || Kind == GetTileWorkKind(2) || Kind == GetTileWorkKind(3);
}

bool IsTileBeingWorked(const FXWWorld& World, int32 TileIndex)
{
	return World.Errands.List.ContainsByPredicate([TileIndex](const FErrand& E)
		{ return E.Status == EErrandStatus::Active && E.TargetTile == TileIndex && IsTileWorkKind(E.Kind); });
}

bool StartTileWork(FXWWorld& World, FPersonHandle PersonHandle, FName Kind, FName Goal)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	const FErrandKindDef* KindDef = XWErrands::FindKind(Kind);
	if (!Person || !KindDef) { return false; }
	FErrandOrder Order;
	Order.Kind = Kind;
	Order.Leader = PersonHandle;
	Order.TargetTile = Person->TileIndex;
	Order.Goal = Goal;
	Order.Turns = KindDef->DefaultTurns * FMath::Max(1, World.DistrictParams.TileWorkDeadlineFactor);
	return XWErrands::Start(World, Order) != INDEX_NONE;
}

EImproveResult Start(FPersonHandle PersonHandle, FName ImprovementId, FXWWorld& World)
{
	const EImproveResult Check = CanStart(PersonHandle, ImprovementId, World);
	if (Check != EImproveResult::Ok)
	{
		return Check;
	}

	// 第一版落地 L2a-5b：不再当场建好 —— 付钱、开一桩差事，这个人一直待在这一格，差事办成时建好（`ImproveOnErrandEnded`）
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	const FCivilizationHandle CivHandle = Person->Civilization;
	const bool bFree = IsDoctrineConversion(World, Person->TileIndex, ImprovementId);
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	if (!StartTileWork(World, PersonHandle, GetTileWorkKind(Def->Tier), ImprovementId))
	{
		return EImproveResult::Busy;
	}
	if (FPerson* Doer = World.GetEntities().FindPerson(PersonHandle))
	{
		Doer->MovementLeft = 0.0f;
	}
	if (!bFree && World.GetEntities().FindCivilization(CivHandle))   // 开工就付钱；改建教义场所不付（5j）
	{
		XWHoldings::Spend(World, PayerOf(World, *Person), EYieldType::Gold, GetGoldCost(World, ImprovementId), TEXT("Improve"));
	}
	return EImproveResult::Ok;
}

void TickTileWorks(FXWWorld& World)
{
	for (int32 I = 0; I < World.Errands.List.Num(); ++I)   // 按派出的先后 —— 确定性
	{
		const FErrand& E = World.Errands.List[I];
		if (E.Status != EErrandStatus::Active || !IsTileWorkKind(E.Kind)) { continue; }
		const FPerson* Person = World.GetEntities().FindPerson(E.Leader);
		bool bKeep = Person && Person->IsOnMap() && Person->TileIndex == E.TargetTile;
		if (bKeep && E.Kind != GetQuickWorkKind())
		{
			bKeep = CanBuildAt(World, Person->Civilization, E.TargetTile, E.Goal) == EImproveResult::Ok;
		}
		if (!bKeep)
		{
			const int32 Id = E.Id;
			XWErrands::Abandon(World, Id);
		}
	}
}

FName SuggestImprovement(int32 TileIndex, const FXWWorld& World,
	const FCivilizationProgress* Viewer)
{
	const FTile& Tile = World.GetMap().GetTile(TileIndex);

	// ⭐ 有资源就配那个资源的改良 —— 那才是这块地真正值钱的地方
	if (Tile.Resource.IsValid())
	{
		const FResourceDefinition* Resource = XWResources::Find(Tile.Resource);
		if (Resource && XWResources::IsVisibleTo(*Resource, Viewer))
		{
			// ⚠️ 安抚物采集点**不改良** —— 它走的是采集那条路（M5.1）
			if (Resource->Class != EResourceClass::Appeasement)
			{
				const FName Matched =
					XWImprovements::FindImprovementForResource(Resource->Name);
				if (!Matched.IsNone())
				{
					return Matched;
				}
			}
			else
			{
				return NAME_None;
			}
		}
	}

	// 没资源就看地形能建什么。⚠️ 按表的顺序取第一个 —— 确定性
	for (const FImprovementDef& Def : XWImprovements::GetAll())
	{
		// ⚠️ 只配资源的那几种不进兜底 —— 这里已经是"这块地没资源"的分支了
		if (Def.bRequiresResource) { continue; }

		if (Def.MatchesTerrain(Tile.Terrain, Tile.Feature, Tile.Elevation))
		{
			return Def.Id;
		}
	}

	return NAME_None;
}


float GetRepairCost(const FXWWorld& World, FCityHandle CityHandle)
{
	const float Percent = World.GetCities().Find(CityHandle) ? XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("RepairCostPct")).Percent : 0.0f;   // 效果骨架：教义（5c）
	return FMath::Max(0.0f, World.DistrictParams.ImprovementRepairCost * (1.0f + Percent / 100.0f));
}

ERepairResult CanEnqueueRepair(const FXWWorld& World, FCityHandle CityHandle, int32 Tile)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return ERepairResult::NoCity; }
	if (!World.GetGrid().IsValidIndex(Tile) || World.GetCities().GetTileOwner(Tile) != CityHandle) { return ERepairResult::NotOwnedByCity; }
	const FTile& T = World.GetMap().GetTile(Tile);
	if (!T.Improvement.IsValid() || !T.bImprovementPillaged) { return ERepairResult::NotPillaged; }
	for (const FProductionItem& Queued : City->ProductionQueue)
	{
		if (Queued.Type == EProductionItemType::Repair && Queued.TargetTile == Tile) { return ERepairResult::AlreadyQueued; }
	}
	return ERepairResult::Ok;
}

ERepairResult EnqueueRepair(FXWWorld& World, FCityHandle CityHandle, int32 Tile)
{
	if (const ERepairResult Check = CanEnqueueRepair(World, CityHandle, Tile); Check != ERepairResult::Ok) { return Check; }
	FCity* City = World.GetCities().Find(CityHandle);
	const FTile& T = World.GetMap().GetTile(Tile);

	const FImprovementDef* Def = XWImprovements::Find(T.Improvement);
	FProductionItem Item;
	Item.Type = EProductionItemType::Repair;
	Item.BuildingId = Def ? Def->Id : NAME_None;
	Item.TargetTile = Tile;
	Item.ProductionCost = GetRepairCost(World, CityHandle);
	Item.EnqueuedTurn = World.GetCurrentTurn();
	City->ProductionQueue.Add(Item);
	return ERepairResult::Ok;
}

bool OnRepairFinished(FXWWorld& World, FCityHandle CityHandle, const FProductionItem& Item)
{
	const int32 Tile = Item.TargetTile;
	if (!World.GetGrid().IsValidIndex(Tile) || World.GetCities().GetTileOwner(Tile) != CityHandle
		|| !World.GetMap().GetTile(Tile).bImprovementPillaged)
	{
		UE_LOG(LogTemp, Log, TEXT("[XW] Repair of tile %d dropped (no longer this city or no longer pillaged)"), Tile);
		return false;
	}
	World.GetMapMutable().SetImprovementPillaged(Tile, false);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s repaired"), *Item.Describe());
	return true;
}

bool Pillage(FXWWorld& World, int32 Tile, FPersonHandle By)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return false; }
	const FTile& T = World.GetMap().GetTile(Tile);
	if (!T.GetWorkingImprovement().IsValid()) { return false; }
	World.GetMapMutable().SetImprovementPillaged(Tile, true);
	const FImprovementDef* Def = XWImprovements::Find(T.Improvement);
	const FPerson* P = World.GetEntities().FindPerson(By);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s pillaged tile %d (%s)"), P ? *P->Name : TEXT("?"), Tile, Def ? *Def->DisplayName : TEXT("improvement"));
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::ImprovementPillaged;
		E.Other = By;
		E.Tile = Tile;
		E.City = World.GetCities().GetTileOwner(Tile);
		E.Id = Def ? Def->Id : NAME_None;
		XWEvents::Note(World, MoveTemp(E));
	}
	return true;
}

} // namespace XWImprove
