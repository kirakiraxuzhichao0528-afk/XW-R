// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FNeutralSkillDef;

/**
 * ============================================================================
 * 人身上的术式槽（ER-6-11a，规格 05「槽位与阶梯」）
 * ============================================================================
 *
 * 槽存在 `FPerson::SkillSlots`（4 个，下标 0 = 槽 1）。现在只开放一种：
 *
 *   构筑术式槽（重做落地 3c）：格数按序列表 `ConstructSlots`（凡人 0 · 信徒 1 · 司祭 2）；装本文明**已解开**的构筑术式，等级不高于 `ConstructMaxGrade`（D）；神赐术式不经装卸（3c-2 定在主教的神赐槽）
 *   术式不看武器（第 4 步 4c：兵种整套删了）
 *
 * 非凡者的神赐槽 = 晋升时选的神赐术式（ER-6-11g c1）：不卸、不能换。槽 2 / 3 等中阶。
 * 一条术式可以多人同时装。效果不执行（旧 H-58），D 级在凡人槽里的投射比例待定。
 *
 * 装上后失效（升成初阶、换了文明而新文明不会、表里删了这条）由 `TickValidate` 每回合统一卸下，
 * 晋升 / 移民 / 改信各条路径都不必分别处理。
 * ============================================================================
 */

/** 术式槽的可调参数（数值在 `Params.csv` 的 SkillSlot 段） */
struct FSkillSlotParams
{
	/** 构筑术式槽能装的最高等级（填等级名，如 D；第 4 步按时代研究品级重做） */
	FName ConstructMaxGrade;

};

enum class ESkillSlotResult : uint8
{
	Ok = 0,
	NoPerson,
	NoCivilization,   // 「会不会」按文明算
	BadSlot,          // 槽号不在 1 ~ 4
	SlotClosed,       // 这个槽还没开放
	NotMortal,        // 这一格是神赐术式，不能换（名字沿用；旧 H-121）
	UnknownSkill,     // 中立构筑池里没有这条
	GradeTooHigh,
	NotUnlocked,      // 本文明还没解开这张图纸
	EmptySlot,        // 卸术式：这个槽本来就空（AI b2）

	Num
};

namespace XWSkillSlots
{
	XWCORE_API const TCHAR* GetResultName(ESkillSlotResult Result);
XWCORE_API const TCHAR* GetResultId(ESkillSlotResult Result);   // 英文 Id（日志用，日语版 T-5d）

	/** @param Slot 0 起（0 = 槽 1） */
	XWCORE_API ESkillSlotResult CanEquip(const FXWWorld& World, FPersonHandle Person, int32 Slot, FName Skill);

	XWCORE_API ESkillSlotResult Equip(FXWWorld& World, FPersonHandle Person, int32 Slot, FName Skill);

	/** 卸下；本来就空返回 false */
	XWCORE_API bool Unequip(FXWWorld& World, FPersonHandle Person, int32 Slot);

	/** 卸下的检查（不改世界；`Unequip` 先调它，AI 第 b2 步抽出来）：人在、槽号对、槽里有东西；非凡者槽 1 的神赐术式不能卸（`NotMortal`） */
	XWCORE_API ESkillSlotResult CanUnequip(const FXWWorld& World, FPersonHandle Person, int32 Slot);

	/** 查一个人的各槽，不合规的卸下。@return 卸下了几个 */
	XWCORE_API int32 ValidatePerson(FXWWorld& World, FPersonHandle Person);

	/** 每回合：所有人不再合规的一律卸下。@return 卸下了几个 */
	XWCORE_API int32 TickValidate(FXWWorld& World);


}
