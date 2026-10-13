// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/UnitActions.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/ResourceTypes.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetUnitActionName(EUnitAction Action)
{
	switch (Action)
	{
	case EUnitAction::ClearWoods:       return XWText::Ptr(TEXT("Enum.EUnitAction.ClearWoods"));
	case EUnitAction::ClearRainforest:  return XWText::Ptr(TEXT("Enum.EUnitAction.ClearRainforest"));
	case EUnitAction::DrainMarsh:       return XWText::Ptr(TEXT("Enum.EUnitAction.DrainMarsh"));
	case EUnitAction::HarvestCopper:    return XWText::Ptr(TEXT("Enum.EUnitAction.HarvestCopper"));
	case EUnitAction::HarvestStone:     return XWText::Ptr(TEXT("Enum.EUnitAction.HarvestStone"));
	case EUnitAction::HarvestFarmBonus: return XWText::Ptr(TEXT("Enum.EUnitAction.HarvestFarmBonus"));
	default:                            return XWText::Ptr(TEXT("Enum.EUnitAction.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetUnitActionName */
const TCHAR* GetUnitActionId(EUnitAction Value)
{
	switch (Value)
	{
	case EUnitAction::ClearWoods: return TEXT("ClearWoods");
	case EUnitAction::ClearRainforest: return TEXT("ClearRainforest");
	case EUnitAction::DrainMarsh: return TEXT("DrainMarsh");
	case EUnitAction::HarvestCopper: return TEXT("HarvestCopper");
	case EUnitAction::HarvestStone: return TEXT("HarvestStone");
	case EUnitAction::HarvestFarmBonus: return TEXT("HarvestFarmBonus");
	default: return TEXT("?");
	}
}

const TCHAR* GetUnitActionResultName(EUnitActionResult Result)
{
	switch (Result)
	{
	case EUnitActionResult::Ok:             return XWText::Ptr(TEXT("Enum.EUnitActionResult.Ok"));
	case EUnitActionResult::InvalidPerson:  return XWText::Ptr(TEXT("Enum.EUnitActionResult.InvalidPerson"));
	case EUnitActionResult::NotOnMap:       return XWText::Ptr(TEXT("Enum.EUnitActionResult.NotOnMap"));
	case EUnitActionResult::NotUnlocked:    return XWText::Ptr(TEXT("Enum.EUnitActionResult.NotUnlocked"));
	case EUnitActionResult::WrongTileHere:  return XWText::Ptr(TEXT("Enum.EUnitActionResult.WrongTileHere"));
	case EUnitActionResult::NotInTerritory: return XWText::Ptr(TEXT("Enum.EUnitActionResult.NotInTerritory"));
	case EUnitActionResult::NoMovementLeft: return XWText::Ptr(TEXT("Enum.EUnitActionResult.NoMovementLeft"));
	default:                                return XWText::Ptr(TEXT("Enum.EUnitActionResult.Default"));
	}
}

namespace XWUnitAction
{

FName GetUnlockId(EUnitAction Action)
{
	switch (Action)
	{
	case EUnitAction::ClearWoods:       return TEXT("ClearWoods");
	case EUnitAction::ClearRainforest:  return TEXT("ClearRainforest");
	case EUnitAction::DrainMarsh:       return TEXT("DrainMarsh");
	case EUnitAction::HarvestCopper:    return TEXT("HarvestCopper");
	case EUnitAction::HarvestStone:     return TEXT("HarvestStone");
	case EUnitAction::HarvestFarmBonus: return TEXT("HarvestFarmBonus");
	default:                            return NAME_None;
	}
}

/** ⭐ 这个动作要脚下有什么地貌。⚠️ 收获看的是资源，不在这张表里 */
static EFeatureType GetRequiredFeature(EUnitAction Action)
{
	switch (Action)
	{
	case EUnitAction::ClearWoods:      return EFeatureType::Forest;
	case EUnitAction::ClearRainforest: return EFeatureType::Rainforest;
	case EUnitAction::DrainMarsh:      return EFeatureType::Marsh;
	default:                           return EFeatureType::None;
	}
}

static bool IsClearAction(EUnitAction Action)
{
	return Action == EUnitAction::ClearWoods
		|| Action == EUnitAction::ClearRainforest
		|| Action == EUnitAction::DrainMarsh;
}

/** 收获动作能收哪几种资源（按资源名）。不是收获动作返回 false */
static bool GetHarvestTargets(EUnitAction Action, TArray<FName, TInlineAllocator<3>>& Out)
{
	Out.Reset();
	switch (Action)
	{
	case EUnitAction::HarvestCopper:    Out.Add(TEXT("Copper")); return true;
	case EUnitAction::HarvestStone:     Out.Add(TEXT("Stone")); return true;
	case EUnitAction::HarvestFarmBonus: Out.Add(TEXT("Wheat")); Out.Add(TEXT("Rice")); Out.Add(TEXT("Maize")); return true;
	default:                            return false;
	}
}

/**
 * 这一格归本文明哪座城；不在本文明领土内返回空。
 *
 * ⭐ 2026-09-26 用户定：砍伐、清沼泽、收获统一照文明6 —— 只能在领土内做，产出交给这一格所属的城。
 *    （原来 2026-09-11 定的是「领土外也能砍、交给最近的自家城」，已改掉。）
 */
static FCityHandle GetOwnOwnerCity(int32 TileIndex, FCivilizationHandle Civ, const FXWWorld& World)
{
	const FCityHandle Owner = World.GetCities().GetTileOwner(TileIndex);
	const FCity* City = World.GetCities().Find(Owner);
	return (City && City->Civilization == Civ) ? Owner : FCityHandle();
}

bool IsUnlocked(EUnitAction Action, FCivilizationHandle Civ, const FXWWorld& World)
{
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData)
	{
		return false;
	}

	// ⭐ 星位图（2026-09-26）起：没有任何节点提到它 = 锁着。新增动作要在星位图上挂节点
	return XWProgress::IsUnlocked(EUnlockType::Other, GetUnlockId(Action),
		CivData->Progress, World.GetTrees());
}

EUnitActionResult CanDo(FPersonHandle PersonHandle, EUnitAction Action,
	const FXWWorld& World)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person)
	{
		return EUnitActionResult::InvalidPerson;
	}

	// ⚠️ 人得真的站在那一格上（城外）—— 这一层做的都是"走过去动手"，不是遥控
	if (!Person->IsOnMap())
	{
		return EUnitActionResult::NotOnMap;
	}

	if (!IsUnlocked(Action, Person->Civilization, World))
	{
		return EUnitActionResult::NotUnlocked;
	}

	// ⭐ 2026-09-26：只能在本文明领土内做；做一次耗尽本回合移动力
	if (!GetOwnOwnerCity(Person->TileIndex, Person->Civilization, World).IsSet())
	{
		return EUnitActionResult::NotInTerritory;
	}
	if (Person->MovementLeft <= 0.0f)
	{
		return EUnitActionResult::NoMovementLeft;
	}

	const FTile& Tile = World.GetMap().GetTile(Person->TileIndex);

	if (IsClearAction(Action))
	{
		return (Tile.Feature == GetRequiredFeature(Action))
			? EUnitActionResult::Ok : EUnitActionResult::WrongTileHere;
	}

	// 收获：脚下得有这种资源，而且本文明看得见它
	TArray<FName, TInlineAllocator<3>> Targets;
	if (GetHarvestTargets(Action, Targets))
	{
		const FResourceDefinition* Def = XWResources::Find(Tile.Resource);
		const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
		if (!Def || !Targets.Contains(Def->Name) || !Civ || !XWResources::IsVisibleTo(*Def, &Civ->Progress))
		{
			return EUnitActionResult::WrongTileHere;
		}
		return EUnitActionResult::Ok;
	}

	return EUnitActionResult::WrongTileHere;
}

void GetAvailable(FPersonHandle Person, const FXWWorld& World,
	TArray<EUnitAction>& OutActions)
{
	OutActions.Reset();

	// ⚠️ 按枚举序 —— 确定性，不按哈希。面板与重放都要求同一个顺序。
	for (int32 Index = 0; Index < (int32)EUnitAction::Num; ++Index)
	{
		const EUnitAction Action = (EUnitAction)Index;
		if (CanDo(Person, Action, World) == EUnitActionResult::Ok)
		{
			OutActions.Add(Action);
		}
	}
}

/**
 * ⭐⭐ 一次性生产力**投进这座城正在建的那一项**。
 *
 * ⚠️ 队列空的话这笔就没了 —— ⭐ 文明6 也是这样：
 *    砍下来的锤子进的是"当前生产项"，没在建东西就白砍。
 *    ⚠️ 所以返回值要如实报 0，别假装收下了。
 */
static float GrantProduction(FCityHandle CityHandle, float Amount, FXWWorld& World)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->ProductionQueue.Num() == 0 || Amount <= 0.0f)
	{
		return 0.0f;
	}

	City->ProductionQueue[0].AccumulatedProduction += Amount;
	return Amount;
}

FUnitActionOutcome Perform(FPersonHandle PersonHandle, EUnitAction Action,
	FXWWorld& World)
{
	FUnitActionOutcome Outcome;

	Outcome.Result = CanDo(PersonHandle, Action, World);
	if (!Outcome.IsOk())
	{
		return Outcome;
	}

	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	const int32 TileIndex = Person->TileIndex;
	const FCivilizationHandle CivHandle = Person->Civilization;

	// 交给这一格所属的城（CanDo 已保证在本文明领土内）
	const FCityHandle Receiver = GetOwnOwnerCity(TileIndex, CivHandle, World);
	Outcome.ReceivingCity = Receiver;

	// ⭐⭐ 一次性产出**随时代递增**（文明6 真行为）——
	//    ⚠️ 没有这一条的话「留着以后砍」永远是亏的，
	//       而"什么时候砍"本来是这套动作里唯一的决策。
	int32 Era = 0;
	if (const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle))
	{
		Era = Civ->Progress.Era;
	}

	const FUnitActionParams& Params = World.UnitActionParams;
	// 巨陵（ER-6-9 9-c 重写，文明6 金字塔送建造者、多一次施工）：产出 +50%，只花 1 点移动力
	const bool bPyramids = XWWonder::CivHas(World, CivHandle, TEXT("Pyramids"));
	const float Total = (Params.ClearBaseYield + Params.ClearYieldPerEra * (float)Era) * (bPyramids ? 1.5f : 1.0f);

	switch (Action)
	{
	case EUnitAction::ClearWoods:
		// 文明6：森林只给**生产力**
		Outcome.ProductionGranted = GrantProduction(Receiver, Total, World);
		break;

	case EUnitAction::ClearRainforest:
	{
		// ⭐ 文明6：雨林给的是**食物 + 生产力**，不是只有锤子
		const float Food = Total * Params.RainforestFoodShare;
		Outcome.ProductionGranted = GrantProduction(Receiver, Total - Food, World);
		Outcome.FoodGranted = Food;
		break;
	}

	case EUnitAction::DrainMarsh:
		// 文明6：沼泽只给**食物**
		Outcome.FoodGranted = Total * Params.MarshFoodScale;
		break;

	default:
	{
		// 收获（2026-09-26）：按资源自己的产出类型分这笔量 ——
		//   食物进城、生产力进在建项目、其余（金币）进文明国库。量与砍伐同一条（占位，文明6 原值未核实）
		const FResourceDefinition* Def = XWResources::Find(World.GetMap().GetTile(TileIndex).Resource);
		float Sum = 0.0f;
		for (int32 Y = 0; Def && Y < (int32)EYieldType::Num; ++Y)
		{
			Sum += FMath::Max(0.0f, Def->Yields.Values[Y]);
		}
		for (int32 Y = 0; Def && Sum > 0.0f && Y < (int32)EYieldType::Num; ++Y)
		{
			const float Share = Total * FMath::Max(0.0f, Def->Yields.Values[Y]) / Sum;
			if (Share <= 0.0f) { continue; }

			switch ((EYieldType)Y)
			{
			case EYieldType::Food:
				Outcome.FoodGranted += Share;
				break;
			case EYieldType::Production:
				Outcome.ProductionGranted += GrantProduction(Receiver, Share, World);
				break;
			default:
				if (FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle))
				{
					Civ->Treasury.Values[Y] += Share;
					if ((EYieldType)Y == EYieldType::Gold) { Outcome.GoldGranted += Share; }
				}
				break;
			}
		}
		break;
	}
	}

	if (Outcome.FoodGranted > 0.0f)
	{
		if (FCity* City = World.GetCities().Find(Receiver))
		{
			City->FoodStockpile += Outcome.FoodGranted;
		}
	}

	// ⚠️ 地貌 / 资源最后才拿掉 —— ⭐ 上面任何一步提前返回时世界都还没被改。
	//    ⚠️⚠️ 走 `SetFeature` / `SetResource` 那条正路，让魅力缓存之类的派生数据跟着失效。
	if (IsClearAction(Action))
	{
		World.GetMapMutable().SetFeature(TileIndex, EFeatureType::None);
	}
	else
	{
		World.GetMapMutable().SetResource(TileIndex, FResourceId());
	}

	// ⭐ 2026-09-26：做一次耗尽本回合移动力
	if (FPerson* Doer = World.GetEntities().FindPerson(PersonHandle))
	{
		Doer->MovementLeft = bPyramids ? FMath::Max(0.0f, Doer->MovementLeft - 1.0f) : 0.0f;
	}

	return Outcome;
}

} // namespace XWUnitAction
