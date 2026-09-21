// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Gathering.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/AppeasementRoll.h"
#include "World/ResourceTypes.h"
#include "World/Items.h"
#include "World/XWWorld.h"

const TCHAR* GetGatherResultName(EGatherResult Result)
{
	switch (Result)
	{
	case EGatherResult::Ok:             return TEXT("可以采");
	case EGatherResult::InvalidPerson:  return TEXT("没有这个人");
	case EGatherResult::NotOnMap:       return TEXT("这个人不在地图上");
	case EGatherResult::NoResourceHere: return TEXT("这一格没有资源");
	case EGatherResult::NotGatherable:  return TEXT("这种资源不能采集（要靠改良设施）");
	case EGatherResult::OnCooldown:     return TEXT("这一格刚采过，还在恢复");
	case EGatherResult::NotUnlocked:    return TEXT("这个文明还不会采集（要研市政的「手工业」）");
	case EGatherResult::CarryFull:      return TEXT("他身上装不下了");
	case EGatherResult::PoolExhausted:  return TEXT("犹格已经没有多余的理性可以凝固了");
	default:                            return TEXT("未知原因");
	}
}

namespace XWGather
{

EGatherResult CanGather(FPersonHandle PersonHandle, const FXWWorld& World)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person)
	{
		return EGatherResult::InvalidPerson;
	}

	// ⚠️ 人得真的站在那一格上 —— 采集是"走过去拾取"，不是遥控
	if (!Person->IsOnMap())
	{
		return EGatherResult::NotOnMap;
	}

	const FTile& Tile = World.GetMap().GetTile(Person->TileIndex);
	if (!Tile.Resource.IsValid())
	{
		return EGatherResult::NoResourceHere;
	}

	const FResourceDefinition* Resource = XWResources::Find(Tile.Resource);
	if (!Resource)
	{
		return EGatherResult::NoResourceHere;
	}

	// ⚠️ 只有**安抚物**与**奢侈品**能采。奖励与战略资源走的是改良设施那条路（M5.2），
	//    两套机制不能混 —— 混了就等于把"搬回来一件东西"和"这块地被开发了"
	//    当成一回事。
	//
	// ⭐⭐ 奢侈品是 2026-09-21 加进来的（用户：「可以再走采集，奢侈品采集回市中心放着」）。
	//    ⚠️⚠️ 它与安抚物**走同一条路但不是同一种东西**，见 `Gather()` 里的分叉：
	//       ⭐ 安抚物是**凝固的理性**（掷品级 + 从犹格池扣理性），
	//       ⭐⭐ 奢侈品**不凝固任何理性**，就是一件普通的东西。
	if (Resource->Class != EResourceClass::Appeasement
		&& Resource->Class != EResourceClass::Luxury)
	{
		return EGatherResult::NotGatherable;
	}

	if (World.GetGatherCooldown(Person->TileIndex) > 0)
	{
		return EGatherResult::OnCooldown;
	}

	// ⚠️⚠️ **2026-09-01 用户修订**：采集是**文明级的解锁**，不是"这个人会不会"。
	//
	//   原先按人存技能，量出来的问题是：概率型的初始化最容易出
	//   "大部分种子没问题、个别种子开局就废"这种 bug，
	//   而"这个人碰巧会不会"本身没有产生任何有意思的决策。
	//
	//   ⭐ 改成挂在市政树的「手工业」上之后，决策回到了树上：
	//      「先研采集去挖安抚物，还是先研别的」是一个真实的取舍。
	//
	//   ⚠️ 取消消耗品单位那一条**没有变** —— 仍然是派一个真人走过去，
	//      他仍然会在城外被杀。改的只是"谁能去"：解锁之后谁都能去。
	{
		const FCivilization* Civ =
			World.GetEntities().FindCivilization(Person->Civilization);
		if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Other,
			World.GatheringParams.GatherUnlock, Civ->Progress, World.GetTrees()))
		{
			return EGatherResult::NotUnlocked;
		}
	}

	// ⭐ 携带上限走统一的容量查询（M7.6）—— ⚠️ 没有第二个数
	{
		const FItemLocation Bag = FItemLocation::OnPerson(PersonHandle);
		const int32 Capacity = XWItems::GetCapacity(World, Bag);
		if (Capacity >= 0 && XWItems::GetUsedSlots(World, Bag) >= Capacity)
		{
			return EGatherResult::CarryFull;
		}
	}

	return EGatherResult::Ok;
}

EGatherResult Gather(FPersonHandle PersonHandle, FXWWorld& World)
{
	const EGatherResult Check = CanGather(PersonHandle, World);
	if (Check != EGatherResult::Ok)
	{
		return Check;
	}

	const FPerson* Reader = World.GetEntities().FindPerson(PersonHandle);
	const int32 TileIndex = Reader->TileIndex;
	const FResourceDefinition* Resource =
		XWResources::Find(World.GetMap().GetTile(TileIndex).Resource);

	// --- ⭐⭐ 奢侈品：不掷品级、不扣理性（2026-09-21）---
	//
	//   ⚠️⚠️ 这是与安抚物的**根本区别**：
	//     ⭐ 安抚物是「**凝固的理性**」—— 采一件就要从犹格的池子里真的扣走那一份，
	//        所以它有品级、有词条，而且**池子空了就采不到**。
	//     ⭐⭐ 奢侈品只是奢侈品 —— **一点理性都不凝固**，
	//        ⚠️ 于是它既不影响守恒审计，也不会被池子卡住。
	if (Resource->Class == EResourceClass::Luxury)
	{
		FItemInstance Item;
		Item.DefId = Resource->Name;
		// ⚠️ `StoredReason` 保持 0 —— ⭐ 守恒审计只看这一栏，这里必须是 0。

		XWItems::PlaceInstance(World, MoveTemp(Item),
			FItemLocation::OnPerson(PersonHandle));

		World.SetGatherCooldown(TileIndex, World.GatheringParams.CooldownTurns);
		return EGatherResult::Ok;
	}

	// ⭐ 掷一件出来。⚠️ 用世界的模拟随机流 —— 同种子必得同结果
	FItemInstance Rolled = XWAppeasement::Roll(
		Resource->Name, World.GetSimulationStream(), World.AppeasementRollParams);

	// ⚠️⚠️ 凝固的理性**当场从犹格池里扣掉**。
	//
	//    扣不出来就采不到 —— ⭐ 这不是一个失败分支，是设定的必然结果：
	//    世界上已经没有多余的理性可以凝固了。
	//    ⚠️ 而且必须**先扣再给**：反过来的话中间那一瞬守恒是破的，
	//       若此时有别的系统读了池子，读到的就是错账。
	const float Withdrawn = World.GetReasonPool().Withdraw(Rolled.StoredReason);
	if (Withdrawn < Rolled.StoredReason - KINDA_SMALL_NUMBER)
	{
		// 取不足就原样退回去，不留半件东西
		World.GetReasonPool().Deposit(Withdrawn);
		return EGatherResult::PoolExhausted;
	}

	// --- ⭐⭐ 造进他的道具栏（M7.6）---
	//
	//   ⚠️ 以前是 `Person->CarriedAppeasements.Add(Rolled)` ——
	//      ⭐ 现在东西**归世界所有**，人只是它的位置。
	XWItems::PlaceInstance(World, MoveTemp(Rolled),
		FItemLocation::OnPerson(PersonHandle));

	World.SetGatherCooldown(TileIndex, World.GatheringParams.CooldownTurns);

	return EGatherResult::Ok;
}

int32 DepositTo(FPersonHandle PersonHandle, FCityHandle CityHandle, FXWWorld& World)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	FCity* City = World.GetCities().Find(CityHandle);
	if (!Person || !City)
	{
		return 0;
	}

	// ⚠️ 要在这座城的领土内才卸得下 —— "背回城市"这件事得真的走回去
	if (!Person->IsOnMap() || !City->OwnedTiles.Contains(Person->TileIndex))
	{
		return 0;
	}

	// --- ⭐ 换个位置而已（M7.6）---
	//
	//   ⚠️ **不碰 `StoredReason`** —— ⭐ 那份理性早在采集时就从池子里划走了，
	//      这里再动一次就是重复记账。
	TArray<FItemHandle> Carried;
	XWItems::GetCarriedBy(World, PersonHandle, Carried);

	int32 Moved = 0;
	for (FItemHandle Handle : Carried)
	{
		if (XWItems::MoveTo(World, Handle, FItemLocation::InCity(CityHandle)))
		{
			++Moved;
		}
	}

	return Moved;
}

} // namespace XWGather
