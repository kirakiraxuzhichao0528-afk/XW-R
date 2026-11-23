// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FNeutralSkillDef;

/**
 * ============================================================================
 * 人身上的术式槽
 * ============================================================================
 *
 * 槽存在 `FPerson::SkillSlots`（4 个，下标 0 = 槽 1）。现在只开放一种：
 *
 *   构筑术式槽：格数按序列表 `ConstructSlots`（凡人 0 · 信徒 1 · 司祭及以上 2）；装本文明会的构筑术式，不限等级（研究到什么就能装什么）；
 *   构筑领域要主教及以上；神赐术式不经装卸（升主教时放进构筑槽之后那一格）
 *   术式不看武器
 *
 * 主教及以上的神赐槽 = 升主教时选的神赐术式：不卸、不能换（改信掉回司祭时由序列那边卸下）。
 * 一条术式可以多人同时装。效果照 `SkillEffects.json` 执行。
 *
 * 装上后失效（槽位变少、换了文明而新文明不会、表里删了这条、构筑领域的人掉回司祭、术式被封）由 `TickValidate` 每回合统一卸下，
 * 晋升 / 移民 / 改信各条路径都不必分别处理。
 * ============================================================================
 */

enum class ESkillSlotResult : uint8
{
	Ok = 0,
	NoPerson,
	NoCivilization,   // 「会不会」按文明算
	BadSlot,          // 槽号不在 1 ~ 4
	SlotClosed,       // 这个槽还没开放
	NotMortal,        // 这一格是神赐术式，不能换（名字沿用）
	UnknownSkill,     // 中立构筑池里没有这条
	NotUnlocked,      // 本文明还不会这条
	EmptySlot,        // 卸术式：这个槽本来就空
	DomainNeedsBishop,   // 构筑领域只有主教及以上能装
	Sealed,              // 术式被封（主角的禁制）

	Num
};

namespace XWSkillSlots
{
	XWCORE_API const TCHAR* GetResultName(ESkillSlotResult Result);
XWCORE_API const TCHAR* GetResultId(ESkillSlotResult Result);   // 英文 Id（日志用）

	/** @param Slot 0 起（0 = 槽 1） */
	XWCORE_API ESkillSlotResult CanEquip(const FXWWorld& World, FPersonHandle Person, int32 Slot, FName Skill);

	XWCORE_API ESkillSlotResult Equip(FXWWorld& World, FPersonHandle Person, int32 Slot, FName Skill);

	/** 卸下；本来就空返回 false */
	XWCORE_API bool Unequip(FXWWorld& World, FPersonHandle Person, int32 Slot);

	/** 卸下的检查（不改世界；`Unequip` 先调它）：人在、槽号对、槽里有东西；神赐术式不能卸（`NotMortal`） */
	XWCORE_API ESkillSlotResult CanUnequip(const FXWWorld& World, FPersonHandle Person, int32 Slot);

	/** 查一个人的各槽，不合规的卸下。@return 卸下了几个 */
	XWCORE_API int32 ValidatePerson(FXWWorld& World, FPersonHandle Person);

	/** 每回合：所有人不再合规的一律卸下。@return 卸下了几个 */
	XWCORE_API int32 TickValidate(FXWWorld& World);


}
