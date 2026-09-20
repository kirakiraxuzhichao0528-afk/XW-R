// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/UnitActions.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/Gathering.h"
#include "World/XWWorld.h"

const TCHAR* GetUnitActionName(EUnitAction Action)
{
	switch (Action)
	{
	case EUnitAction::Gather:          return TEXT("采集");
	case EUnitAction::ClearWoods:      return TEXT("砍伐森林");
	case EUnitAction::ClearRainforest: return TEXT("砍伐雨林");
	case EUnitAction::DrainMarsh:      return TEXT("排干沼泽");
	default:                           return TEXT("未知动作");
	}
}

const TCHAR* GetUnitActionResultName(EUnitActionResult Result)
{
	switch (Result)
	{
	case EUnitActionResult::Ok:              return TEXT("可以做");
	case EUnitActionResult::InvalidPerson:   return TEXT("没有这个人");
	case EUnitActionResult::NotOnMap:        return TEXT("这个人不在地图上");
	case EUnitActionResult::NotUnlocked:     return TEXT("这个文明还不会这个动作");
	case EUnitActionResult::WrongTileHere:   return TEXT("脚下这一格没有可做的对象");
	case EUnitActionResult::GatherFailed:    return TEXT("采集本身的条件不满足");
	case EUnitActionResult::NoCityToReceive: return TEXT("没有城可以收下这笔产出");
	default:                                 return TEXT("未知原因");
	}
}

namespace XWUnitAction
{

FName GetUnlockId(EUnitAction Action)
{
	switch (Action)
	{
	case EUnitAction::Gather:          return TEXT("Gather");
	case EUnitAction::ClearWoods:      return TEXT("ClearWoods");
	case EUnitAction::ClearRainforest: return TEXT("ClearRainforest");
	case EUnitAction::DrainMarsh:      return TEXT("DrainMarsh");
	default:                           return NAME_None;
	}
}

/** ⭐ 这个动作要脚下有什么地貌。⚠️ 采集看的是资源，不在这张表里 */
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

bool IsUnlocked(EUnitAction Action, FCivilizationHandle Civ, const FXWWorld& World)
{
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData)
	{
		return false;
	}

	// ⚠️⚠️ 与改良设施踩过的坑同一条：**没有任何节点提到它 = 不需要解锁**。
	//    ⭐ 所以新增动作时**必须同时在树上挂一个节点**，
	//       ⚠️ 漏挂不会锁死，而是**开局白送**。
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

	// ⚠️ 人得真的站在那一格上 —— 这一层做的都是"走过去动手"，不是遥控
	if (!Person->IsOnMap())
	{
		return EUnitActionResult::NotOnMap;
	}

	if (!IsUnlocked(Action, Person->Civilization, World))
	{
		return EUnitActionResult::NotUnlocked;
	}

	// ⭐ 采集有它自己一整套原因（冷却 / 背包满 / 犹格池空），别在这里重写一遍
	if (Action == EUnitAction::Gather)
	{
		return (XWGather::CanGather(PersonHandle, World) == EGatherResult::Ok)
			? EUnitActionResult::Ok
			: EUnitActionResult::GatherFailed;
	}

	if (IsClearAction(Action))
	{
		const FTile& Tile = World.GetMap().GetTile(Person->TileIndex);
		if (Tile.Feature != GetRequiredFeature(Action))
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
 * ⭐ 砍下来的东西交给**最近的自家城**（用户 2026-09-11 定）。
 *
 * ⚠️ 文明6 交给"拥有这块地的城"。⭐ 两者在领土内几乎总是同一座，
 *    而**领土外**砍树时文明6 压根不给 —— 我们这里给最近的城，
 *    ⏳ 于是"跑出去砍一片林子送回首都"是成立的，这是刻意的差异。
 */
static FCityHandle FindNearestOwnCity(FPersonHandle PersonHandle,
	const FXWWorld& World)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person)
	{
		return FCityHandle();
	}

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Person->Civilization, Cities);

	FCityHandle Best;
	int32 BestDistance = MAX_int32;

	for (FCityHandle Handle : Cities)   // ⚠️ 注册表序 —— 确定性
	{
		const FCity* City = World.GetCities().Find(Handle);
		if (!City || City->CenterTile == INDEX_NONE)
		{
			continue;
		}

		const int32 Distance =
			World.GetGrid().GetDistance(Person->TileIndex, City->CenterTile);

		// ⚠️ 严格小于 —— 同距取注册表里靠前的那座，重放才稳
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Handle;
		}
	}

	return Best;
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

	if (Action == EUnitAction::Gather)
	{
		// ⭐ 采集整套逻辑（掷品级、扣理性、进背包）都在 `Gathering` 里，
		//    ⚠️ 这一层只负责"能不能做"这道统一的门。
		if (XWGather::Gather(PersonHandle, World) != EGatherResult::Ok)
		{
			Outcome.Result = EUnitActionResult::GatherFailed;
		}
		return Outcome;
	}

	// --- 以下是砍伐三条 ---

	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	const int32 TileIndex = Person->TileIndex;

	const FCityHandle Receiver = FindNearestOwnCity(PersonHandle, World);
	if (!Receiver.IsSet())
	{
		// ⚠️ 一座城都没有就不给砍 —— 砍下来的东西没有去处，
		//    ⭐ 那等于"白白毁掉一片林子"，不该是默认行为。
		Outcome.Result = EUnitActionResult::NoCityToReceive;
		return Outcome;
	}
	Outcome.ReceivingCity = Receiver;

	// ⭐⭐ 一次性产出**随时代递增**（文明6 真行为）——
	//    ⚠️ 没有这一条的话「留着以后砍」永远是亏的，
	//       而"什么时候砍"本来是这套动作里唯一的决策。
	int32 Era = 0;
	if (const FCivilization* Civ =
		World.GetEntities().FindCivilization(Person->Civilization))
	{
		Era = Civ->Progress.Era;
	}

	const FUnitActionParams& Params = World.UnitActionParams;
	const float Total = Params.ClearBaseYield + Params.ClearYieldPerEra * (float)Era;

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
		break;
	}

	if (Outcome.FoodGranted > 0.0f)
	{
		if (FCity* City = World.GetCities().Find(Receiver))
		{
			City->FoodStockpile += Outcome.FoodGranted;
		}
	}

	// ⚠️ 地貌最后才拿掉 —— ⭐ 上面任何一步提前返回时世界都还没被改。
	//    ⚠️⚠️ 拿掉地貌会改产出与移动消耗，所以要走 `SetFeature` 那条正路，
	//       让魅力缓存之类的派生数据跟着失效。
	World.GetMapMutable().SetFeature(TileIndex, EFeatureType::None);

	return Outcome;
}

} // namespace XWUnitAction
