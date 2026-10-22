// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Improving.h"
#include "World/Church.h"
#include "World/Modifiers.h"
#include "World/Era.h"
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

namespace XWImprove
{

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

EImproveResult CanBuildAt(const FXWWorld& World, FCivilizationHandle CivHandle, int32 TileIndex, FName ImprovementId)
{
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	if (!Def)
	{
		return EImproveResult::UnknownImprovement;
	}

	if (!World.GetGrid().IsValidIndex(TileIndex) || !IsInOwnTerritory(TileIndex, CivHandle, World))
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
	if (Def && !XWEra::AreTiersOpen(World, Def->Tags))   // 按时代开放（3d-5）：改良带的级别标签都开了才能建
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
	if (Def.Placement.Num() == 0) { return true; }
	const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(TileIndex));
	const FTile& Here = World.GetMap().GetTile(TileIndex);
	const int32 HereTier = World.GetMap().GetTerrace(TileIndex).Tier;
	TArray<int32> Around;
	World.GetGrid().GetNeighbors(TileIndex, Around);
	auto AnyAround = [&Around](auto&& Pred) { return Around.ContainsByPredicate(Pred); };
	auto IsTerrain = [&World](int32 T, ETerrainType A, ETerrainType B) { const ETerrainType X = World.GetMap().GetTile(T).Terrain; return X == A || X == B; };

	auto Test = [&](const FImprovementPlacement& P) -> bool
	{
		const FName K = P.Kind;
		if (K == TEXT("MinCenter") || K == TEXT("MaxCenter"))
		{
			if (!City) { return false; }
			const int32 D = World.GetGrid().GetDistance(TileIndex, City->CenterTile);
			return K == TEXT("MinCenter") ? D >= P.Number : D <= P.Number;
		}
		if (K == TEXT("NearDistrict"))
		{
			return AnyAround([&](int32 T)
			{
				const FDistrict* Di = World.GetDistricts().Find(World.GetDistricts().GetDistrictAt(T));
				return Di && P.Names.Contains(FName(GetDistrictTypeId(Di->Type)));
			});
		}
		if (K == TEXT("NearImprovement"))
		{
			return AnyAround([&](int32 T)
			{
				const FImprovementId Imp = World.GetMap().GetTile(T).Improvement;
				return Imp.IsValid() && P.Names.ContainsByPredicate([Imp](FName N) { return XWImprovements::IsKind(Imp, N); });
			});
		}
		if (K == TEXT("River")) { return Here.RiverEdges != 0; }
		if (K == TEXT("Lake")) { return AnyAround([&](int32 T) { return IsTerrain(T, ETerrainType::Lake, ETerrainType::Lake); }); }
		if (K == TEXT("Sea")) { return AnyAround([&](int32 T) { return IsTerrain(T, ETerrainType::Coast, ETerrainType::Ocean); }); }
		if (K == TEXT("High") || K == TEXT("Low"))   // 高低差（台地层）：只比陆地邻格
		{
			bool bLower = false, bHigher = false;
			for (int32 T : Around)
			{
				const int32 Tier = World.GetMap().GetTerrace(T).Tier;
				if (Tier < 0) { continue; }
				bLower |= Tier < HereTier;
				bHigher |= Tier > HereTier;
			}
			return K == TEXT("High") ? (bLower && !bHigher) : (bHigher && !bLower);
		}
		if (K == TEXT("Border"))
		{
			return City && AnyAround([&](int32 T)
			{
				const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T));
				return !Owner || Owner->Civilization != City->Civilization;
			});
		}
		if (K == TEXT("Wet"))
		{
			if (Here.Feature == EFeatureType::Marsh || Here.Feature == EFeatureType::Rainforest || Here.Feature == EFeatureType::Floodplains) { return true; }
			return Here.Elevation == EElevationType::Flat
				&& (Here.RiverEdges != 0 || AnyAround([&](int32 T) { return World.GetMap().GetTile(T).IsWater(); }));
		}
		if (K == TEXT("Spaced"))
		{
			return !AnyAround([&](int32 T) { const FImprovementId Imp = World.GetMap().GetTile(T).Improvement; return Imp.IsValid() && XWImprovements::IsKind(Imp, Def.Id); });
		}
		return false;
	};

	for (const TArray<FImprovementPlacement>& Group : Def.Placement)
	{
		if (!Group.ContainsByPredicate(Test)) { return false; }
	}
	return true;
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
	// 玩家介入 A-7b：建一次花金币，全部文明一样
	const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
	const bool bFree = IsDoctrineConversion(World, Person->TileIndex, ImprovementId);   // 改建教义场所不花金币（5j 用户定）
	if (!Civ || (!bFree && Civ->GetTreasury(EYieldType::Gold) < GetGoldCost(World)))
	{
		return EImproveResult::NotEnoughGold;
	}
	return EImproveResult::Ok;
}

float GetGoldCost(const FXWWorld& World)
{
	return FMath::Max(0.0f, World.DistrictParams.ImprovementGoldCost);
}

EImproveResult Start(FPersonHandle PersonHandle, FName ImprovementId, FXWWorld& World)
{
	const EImproveResult Check = CanStart(PersonHandle, ImprovementId, World);
	if (Check != EImproveResult::Ok)
	{
		return Check;
	}

	// 2026-10-04 用户定：改良**瞬间建好**（对照文明6 建造者一次落成），不再有工期、不用站着等；
	//   建完这个人这回合的移动力用完（同地块动作「做一次耗尽移动力」）
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	const bool bFree = IsDoctrineConversion(World, Person->TileIndex, ImprovementId);
	World.GetMapMutable().SetImprovement(Person->TileIndex, XWImprovements::FindId(ImprovementId));
	Person = World.GetEntities().FindPerson(PersonHandle);
	if (Person)
	{
		Person->MovementLeft = 0.0f;
		if (FCivilization* Civ = bFree ? nullptr : World.GetEntities().FindCivilization(Person->Civilization))   // 扣金币（A-7b）；改建教义场所不扣（5j）
		{
			Civ->Treasury.Add(EYieldType::Gold, -GetGoldCost(World));
		}
	}

	return EImproveResult::Ok;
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

} // namespace XWImprove
