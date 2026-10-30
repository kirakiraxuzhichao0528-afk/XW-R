// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/EquipmentTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 穿戴（ER-6-11c d；第 4 步 4c 起武器一格、防具一格）
 * ============================================================================
 *
 *   在哪穿脱     人在本文明的城里（或站在本文明的市中心格上）；从首都库取，脱下放回首都库（库不设上限）
 *   品级         有就能穿，不看序列（装备重核 6g-1）
 *   搭配         任何武器都能穿任何防具（4c 用户定乙）
 *   同槽再穿     旧的自动脱回首都库
 *   加值         穿脱后重算 `FPerson::EquipBonus`；四维一律读 `FPerson::GetEffectiveAttribute`
 *   死亡         掉在原地（死在城里掉在市中心格），见 `XWItems::DropAllOnDeath`
 *   捡拾         有文明的人站在有东西的格上，回合结算时捡起来，传回他文明离这格最近的城（特质不算）
 * ============================================================================
 */

enum class EEquipResult : uint8
{
	Ok = 0,
	NoPerson,
	NoCivilization,
	NotInOwnCity,      // 要在本文明的城里（或站在本文明的市中心格上）
	NoItem,
	NotEquipment,
	NotInVault,        // 装备要带在自己身上（L9c 交易第二轮起；名字沿用，原来是「要在本文明首都库里」）

	Num
};

namespace XWEquip
{
	/** 天生武器的射程（怪物登记，2026-10-26 拆环：装备不回头调怪物）：不是天生武器的返回 0 */
	using FNaturalRange = int32 (*)(const FXWWorld& World, FPersonHandle Person);
	XWCORE_API void SetNaturalRange(FNaturalRange Lookup);

	XWCORE_API const TCHAR* GetResultName(EEquipResult Result);

	/** 身上某槽的装备定义；空槽返回 nullptr */
	XWCORE_API const FEquipmentDef* GetWorn(const FXWWorld& World, FPersonHandle Person, EEquipSlot Slot);

	/** 射程：武器的距离档，空手 1；怪物用天生武器 */
	XWCORE_API int32 GetWeaponRange(const FXWWorld& World, FPersonHandle Person);

	XWCORE_API EEquipResult CanEquip(const FXWWorld& World, FPersonHandle Person, FItemHandle Item);

	/** 穿上：同槽旧的脱回首都库 */
	XWCORE_API EEquipResult Equip(FXWWorld& World, FPersonHandle Person, FItemHandle Item);

	/** 脱下放回首都库（同样要在本文明的城里）。空槽 / 不在城里返回对应原因 */
	XWCORE_API EEquipResult Unequip(FXWWorld& World, FPersonHandle Person, EEquipSlot Slot);

	/** 脱下的检查（不改世界；`Unequip` 先调它，AI 第 b2 步抽出来） */
	XWCORE_API EEquipResult CanUnequip(const FXWWorld& World, FPersonHandle Person, EEquipSlot Slot);

	/** 重算 `FPerson::EquipBonus` */
	XWCORE_API void RecomputeBonus(FXWWorld& World, FPersonHandle Person);

	/** 每回合：捡地上的东西。@return 捡了几件 */
	XWCORE_API int32 TickPickup(FXWWorld& World);

}


