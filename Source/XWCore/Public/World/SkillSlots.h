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
 *   凡人的槽 1：装本文明**已解开**的构筑术式，等级不高于 `MortalMaxGrade`（D）
 *   兵种门槛（ER-6-11c e）：术式兵种是「全」谁都能装；否则主手武器的兵种要在术式的兵种列表里，空手只能装「全」
 *
 * 非凡者的槽 1 = 晋升时选的神赐术式（ER-6-11g c1）：不卸、不能换；主手兵种不符时保留但不发动。槽 2 / 3 等中阶。
 * 一条术式可以多人同时装。效果不执行（旧 H-58），D 级在凡人槽里的投射比例待定。
 *
 * 装上后失效（升成初阶、换了文明而新文明不会、表里删了这条、换了主手兵种不符）由 `TickValidate` 每回合统一卸下，
 * 晋升 / 移民 / 改信各条路径都不必分别处理；穿脱主手时另外当场查一次（`ValidatePerson`）。
 * ============================================================================
 */

/** 术式槽的可调参数（数值在 `Params.csv` 的 SkillSlot 段） */
struct FSkillSlotParams
{
	/** 凡人槽 1 能装的最高等级（填等级名，如 D） */
	FName MortalMaxGrade;

	/** 神赐术式的投射比例，按 初阶 | 中阶 | 高阶 | 圣徒 | 天使 | 准神（ER-6-11g c1） */
	float GodSkillProjection[6];
};

enum class ESkillSlotResult : uint8
{
	Ok = 0,
	NoPerson,
	NoCivilization,   // 「会不会」按文明算
	BadSlot,          // 槽号不在 1 ~ 4
	SlotClosed,       // 这个槽还没开放
	NotMortal,        // 非凡者的槽 1 是神赐术式（旧 H-121）
	UnknownSkill,     // 中立构筑池里没有这条
	GradeTooHigh,
	NotUnlocked,      // 本文明还没解开这张图纸
	WrongWeapon,      // 主手武器的兵种不对（空手只能装「全」；ER-6-11c e）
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

	/** 刷新这个人「哪几格神赐术式兵种不符」（`FPerson::SkillWeaponOff`；ER-6-11g c5c）：换装备、换槽、晋升、每回合都刷 */
	XWCORE_API void RefreshWeaponFlags(FXWWorld& World, FPersonHandle Person);

	/** 主手武器的兵种合不合这条术式（「全」谁都行；空手只合「全」） */
	XWCORE_API bool WeaponFits(const FXWWorld& World, FPersonHandle Person, const FNeutralSkillDef& Skill);

	/**
	 * 这条术式在这个人身上按多少比例投射（ER-6-11g c1）：神赐术式按阶取 `GodSkillProjection`，其余 1（凡人槽 D 级 100%）。
	 * 连续量（伤害率、恢复率、属性与伤害增减、状态数值）与发动几率乘它；回合、次数、目标数不乘。
	 */
	XWCORE_API float GetProjection(const FXWWorld& World, FPersonHandle Person, FName Skill);
}
