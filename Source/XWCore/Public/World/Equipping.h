// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/EquipmentTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 穿戴（ER-6-11c d，规格 08「槽位」「护甲按主手距离分档」）
 * ============================================================================
 *
 *   在哪穿脱     人在本文明的城里（或站在本文明的市中心格上）；从首都库取，脱下放回首都库（库不设上限）
 *   品级上限     按序列：序列表 `Sequences.csv` 的 `MaxGearTier`（凡人普通 · 信徒优秀 · 司祭无暇 · 主教完美 · 天使传说 · 准神 / 神神话）
 *   搭配         双手主手占副手（两边互相挡）；防具档 ≤ 主手的 MaxArmorTier，空手按 `UnarmedMaxArmorTier`
 *   换主手       射程更远、配不上现有防具时，防具自动脱回首都库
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
	NotInVault,        // 装备要在本文明首都库里
	TierTooHigh,       // 这个序列穿不了这么高的品级
	OffHandOccupied,   // 双手武器要先脱副手
	TwoHandedWeapon,   // 拿着双手武器，穿不了副手
	ArmorTooHeavy,     // 主手射程太远，配不上这档防具

	Num
};

namespace XWEquip
{
	XWCORE_API const TCHAR* GetResultName(EEquipResult Result);

	/** 身上某槽的装备定义；空槽返回 nullptr */
	XWCORE_API const FEquipmentDef* GetWorn(const FXWWorld& World, FPersonHandle Person, EEquipSlot Slot);

	/** 射程：主手武器的 Range，空手 1 */
	XWCORE_API int32 GetWeaponRange(const FXWWorld& World, FPersonHandle Person);

	XWCORE_API EEquipResult CanEquip(const FXWWorld& World, FPersonHandle Person, FItemHandle Item);

	/** 穿上：同槽旧的脱回首都库；换了主手配不上的防具也脱回去 */
	XWCORE_API EEquipResult Equip(FXWWorld& World, FPersonHandle Person, FItemHandle Item);

	/** 脱下放回首都库（同样要在本文明的城里）。空槽 / 不在城里返回对应原因 */
	XWCORE_API EEquipResult Unequip(FXWWorld& World, FPersonHandle Person, EEquipSlot Slot);

	/** 脱下的检查（不改世界；`Unequip` 先调它，AI 第 b2 步抽出来） */
	XWCORE_API EEquipResult CanUnequip(const FXWWorld& World, FPersonHandle Person, EEquipSlot Slot);

	/** 重算 `FPerson::EquipBonus` */
	XWCORE_API void RecomputeBonus(FXWWorld& World, FPersonHandle Person);

	/** 每回合：捡地上的东西。@return 捡了几件 */
	XWCORE_API int32 TickPickup(FXWWorld& World);

	/**
	 * 装备变了（解耦 J7）：别的系统（术式：兵种合不合、神赐术式武器标记）在自己的 cpp 里用
	 * `FXWEquipListenerRegistrar` 登记来听，装备不回头调它们。当场同步叫，时机与原来直接调用相同。
	 *   Recomputed       重算装备加成（`RecomputeBonus`）开头
	 *   MainHandChanged  穿上或脱下主手之后
	 */
	enum class EEquipChange : uint8 { Recomputed, MainHandChanged };
	using FEquipListener = void (*)(FXWWorld& World, FPersonHandle Person, EEquipChange Change);
	XWCORE_API void AddListener(FEquipListener Listener);
}

/** 在 .cpp 里用：`static FXWEquipListenerRegistrar GListen(&OnEquipChanged);` */
struct XWCORE_API FXWEquipListenerRegistrar
{
	explicit FXWEquipListenerRegistrar(XWEquip::FEquipListener Listener) { XWEquip::AddListener(Listener); }
};
