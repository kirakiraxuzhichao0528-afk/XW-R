// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 人身上的术式槽（ER-6-11a，规格 05「槽位与阶梯」）
 * ============================================================================
 *
 * 槽存在 `FPerson::SkillSlots`（4 个，下标 0 = 槽 1）。现在只开放一种：
 *
 *   凡人的槽 1：装本文明**已解开**的构筑术式，等级不高于 `MortalMaxGrade`（D）
 *
 * 其余（槽 2 ~ 4、非凡者的槽 1 = 神赐术式）还没开放：神赐术式等 H-121，槽 2 / 3 等中阶。
 * 一条术式可以多人同时装。效果不执行（H-58），D 级在凡人槽里的投射比例待定。
 *
 * 装上后失效（升成初阶、换了文明而新文明不会、表里删了这条）由 `TickValidate` 每回合统一卸下，
 * 晋升 / 移民 / 改信各条路径都不必分别处理。
 * ============================================================================
 */

/** 术式槽的可调参数（数值在 `Params.csv` 的 SkillSlot 段） */
struct FSkillSlotParams
{
	/** 凡人槽 1 能装的最高等级（填等级名，如 D） */
	FName MortalMaxGrade;
};

enum class ESkillSlotResult : uint8
{
	Ok = 0,
	NoPerson,
	NoCivilization,   // 「会不会」按文明算
	BadSlot,          // 槽号不在 1 ~ 4
	SlotClosed,       // 这个槽还没开放
	NotMortal,        // 非凡者的槽 1 是神赐术式（H-121）
	UnknownSkill,     // 中立构筑池里没有这条
	GradeTooHigh,
	NotUnlocked,      // 本文明还没解开这张图纸

	Num
};

namespace XWSkillSlots
{
	XWCORE_API const TCHAR* GetResultName(ESkillSlotResult Result);

	/** @param Slot 0 起（0 = 槽 1） */
	XWCORE_API ESkillSlotResult CanEquip(const FXWWorld& World, FPersonHandle Person, int32 Slot, FName Skill);

	XWCORE_API ESkillSlotResult Equip(FXWWorld& World, FPersonHandle Person, int32 Slot, FName Skill);

	/** 卸下；本来就空返回 false */
	XWCORE_API bool Unequip(FXWWorld& World, FPersonHandle Person, int32 Slot);

	/** 每回合：不再合规的一律卸下。@return 卸下了几个 */
	XWCORE_API int32 TickValidate(FXWWorld& World);
}
