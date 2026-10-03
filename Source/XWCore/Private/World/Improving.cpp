// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Improving.h"
#include "World/Creeds.h"
#include "Entity/CityTypes.h"
#include "World/ProductionItem.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicySystem.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/Governor.h"

const TCHAR* GetImproveResultName(EImproveResult Result)
{
	switch (Result)
	{
	case EImproveResult::Ok:                 return TEXT("可以开工");
	case EImproveResult::InvalidPerson:      return TEXT("没有这个人");
	case EImproveResult::NotOnMap:           return TEXT("这个人不在地图上");
	case EImproveResult::OutsideTerritory:   return TEXT("这块地不在自己的领土里");
	case EImproveResult::UnknownImprovement: return TEXT("没有这种改良设施");
	case EImproveResult::NotUnlocked:        return TEXT("这个文明还没研出这种改良");
	case EImproveResult::WrongTerrain:       return TEXT("这种地形上建不了它");
	case EImproveResult::AlreadyImproved:    return TEXT("这块地已经改良过了");
	case EImproveResult::OccupiedByDistrict: return TEXT("这块地上有区域");
	default:                                 return TEXT("未知原因");
	}
}

const TCHAR* GetRepairResultName(ERepairResult Result)
{
	switch (Result)
	{
	case ERepairResult::Ok:             return TEXT("排进了");
	case ERepairResult::NoCity:         return TEXT("没有这座城");
	case ERepairResult::NotOwnedByCity: return TEXT("这一格不是这座城的领地");
	case ERepairResult::NotPillaged:    return TEXT("这一格没有已破坏的改良");
	case ERepairResult::AlreadyQueued:  return TEXT("已经排着修这一格");
	default:                            return TEXT("未知原因");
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

	const int32 TileIndex = Person->TileIndex;

	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	if (!Def)
	{
		return EImproveResult::UnknownImprovement;
	}

	if (!IsInOwnTerritory(TileIndex, Person->Civilization, World))
	{
		return EImproveResult::OutsideTerritory;
	}

	// ⚠️⚠️ 解锁检查 —— Improvement 是**最后一条接上的**。
	//    在此之前它和 District/Building/BuildTrack 一样，
	//    除了取名字之外从来没被查过。
	{
		const FCivilization* Civ =
			World.GetEntities().FindCivilization(Person->Civilization);
		if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Improvement, ImprovementId,
			Civ->Progress, World.GetTrees()))
		{
			return EImproveResult::NotUnlocked;
		}
	}

	const FTile& Tile = World.GetMap().GetTile(TileIndex);

	if (Tile.Improvement.IsValid())
	{
		return EImproveResult::AlreadyImproved;
	}

	// ⚠️ 区域占着的地不能再建改良 —— 一块地只能有一个用途
	if (World.GetDistricts().HasDistrictAt(TileIndex))
	{
		return EImproveResult::OccupiedByDistrict;
	}

	// ⭐ 地形要对得上。
	// ⚠️ 但**有对应资源时放行地形限制** —— 文明6 就是这样：
	//    山羊长在丘陵上，牧场就能建在丘陵上，哪怕牧场本身没写允许丘陵。
	// 资源显示（2026-09-26）：这个文明还看不见的资源当作不存在
	const FCivilization* OwnerCiv = World.GetEntities().FindCivilization(Person->Civilization);
	const FResourceDefinition* TileResource =
		Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr;
	const bool bResourceMatches =
		TileResource
		&& XWResources::IsVisibleTo(*TileResource, OwnerCiv ? &OwnerCiv->Progress : nullptr)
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

	return EImproveResult::Ok;
}

EImproveResult Start(FPersonHandle PersonHandle, FName ImprovementId, FXWWorld& World)
{
	const EImproveResult Check = CanStart(PersonHandle, ImprovementId, World);
	if (Check != EImproveResult::Ok)
	{
		return Check;
	}

	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	const int32 TileIndex = Person->TileIndex;
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);

	// ⭐ 进度记在**地块**上。
	//
	// ⚠️ 已经在建同一种时**不重置进度** —— 于是"建到一半被打断、
	//    后来换个人接着建"是成立的。
	//    ⚠️ 而换成建**另一种**时进度归零：那本来就是另一件工程。
	FImprovementWork& Work = World.ImprovementWorks.FindOrAdd(TileIndex);
	if (Work.ImprovementId != ImprovementId)
	{
		Work.ImprovementId = ImprovementId;
		Work.TurnsInvested = 0;
	}
	// ⭐ 徭役（政策卡）：改良建造速度 +30%（2026-09-11 接上）。
	//
	// ⚠️ 文明6 的原文是「建造者生产 +30%」—— ⭐ 本作没有建造者单位，
	//    改良是**人走过去做的**，所以落成"要的回合数除以 1.3"。
	// ⚠️⚠️ 速度是**开工那一刻**定死的：中途换卡不会改已开工的工程 ——
	//    ⭐ 否则一块地的工期会随政策来回跳，而进度是记在地块上的。
	// ⭐ 2026-09-26：徭役改成城令 —— 按这块地所属城的城主缩放
	float Speed = 1.0f;
	{
		const FCityHandle OwnerCity = World.GetCities().GetTileOwner(Person->TileIndex);
		if (OwnerCity.IsSet())
		{
			Speed += 0.01f * XWGovernor::SumCityEffect(
				OwnerCity, EPolicyEffectType::ImproveSpeedPercent, World);
		}
	}

	Work.TurnsRequired = FMath::Max(1,
		FMath::CeilToInt((float)Def->BuildTurns / FMath::Max(0.01f, Speed)));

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

int32 TickImprovements(FXWWorld& World)
{
	if (World.ImprovementWorks.Num() == 0)
	{
		return 0;
	}

	// ⭐ 先数一遍每块地上站着谁 —— 一次扫完，别在内层循环里反复找人
	TSet<int32> OccupiedTiles;
	World.GetEntities().ForEachPerson(
		[&OccupiedTiles](FPersonHandle, const FPerson& Person)
		{
			if (Person.IsOnMap() && !Person.IsMonster())   // 怪物站着不算施工（d4-a）
			{
				OccupiedTiles.Add(Person.TileIndex);
			}
		});

	int32 Completed = 0;
	TArray<int32> Finished;

	// ⚠️ 按地块索引排序后再推进 —— TMap 的遍历顺序不保证，
	//    而"这一回合先建成哪一处"会影响后续（住房、产出）。
	TArray<int32> Tiles;
	World.ImprovementWorks.GetKeys(Tiles);
	Tiles.Sort();

	for (int32 TileIndex : Tiles)
	{
		FImprovementWork& Work = World.ImprovementWorks[TileIndex];

		// ⚠️⚠️ **人走了就停** —— 不推进，但**也不清掉进度**。
		//    进度留在地块上，换个人回来接着建。
		if (!OccupiedTiles.Contains(TileIndex))
		{
			continue;
		}

		++Work.TurnsInvested;
		if (!Work.IsComplete())
		{
			continue;
		}

		const FImprovementId Id = XWImprovements::FindId(Work.ImprovementId);
		if (Id.IsValid())
		{
			World.GetMapMutable().SetImprovement(TileIndex, Id);
			++Completed;
		}
		Finished.Add(TileIndex);
	}

	// ⚠️ 建成的要**从表里删掉** —— 留着这张表只会越长越大，
	//    与采集冷却表同一个道理。
	for (int32 TileIndex : Finished)
	{
		World.ImprovementWorks.Remove(TileIndex);
	}

	return Completed;
}

float GetRepairCost(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const float Percent = City ? XWCreeds::GetEffect(World, City->Civilization, TEXT("RepairCostPercent")) : 0.0f;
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
		UE_LOG(LogTemp, Log, TEXT("[XW] 修复第 %d 格作废（不归这座城了，或已经不是破坏状态）"), Tile);
		return false;
	}
	World.GetMapMutable().SetImprovementPillaged(Tile, false);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s 修好了"), *Item.Describe());
	return true;
}

} // namespace XWImprove
