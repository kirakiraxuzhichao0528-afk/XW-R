// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SkillOps.h"
#include "Entity/SequenceTable.h"

/**
 * 术式「做什么」（数据在 `Content/XW/Data/SkillEffects.json`）。
 *
 * 分工：品级、类型、距离、流派在 `NeutralSkills.csv` / `SignatureSkills.csv`；名字、目标、几率、缩放说明、效果描述在文字表；
 * 这里只放执行用的指令列表，外加几项 csv 表达不了的结构（准备回合、目标个数、待接）。
 * 恩赐（`Boon.*`）与装备词条（`Affix.*`）也写在这里，按被动读。执行（按地图挑目标、出手）在效果执行器（`XWEffectExec`）与战斗里。
 */
struct FSkillEffectDef
{
	FName Id;

	/** 指令列表 */
	TArray<FEffectOp> Ops;

	/** 掷中后要准备几回合才打出（乱击：1）；0 = 当场 */
	int32 Prepare = 0;

	/** 目标个数（「敌 1~2 个」= 1~2，掷出来取；单体 = 1） */
	int32 TargetsMin = 1;
	int32 TargetsMax = 1;

	/** 装着这条就不能普攻（如千刃红莲阵；JSON 键 `NoBasicAttack`） */
	bool bNoBasicAttack = false;

	/** 领域里写了 `DomainAura` 的指令下标：按站位实时挂的常驻效果（挂在别人身上的触发器不用写也算） */
	TArray<int32> DomainAuraOps;
};

struct FNeutralSkillDef;

namespace XWSkillEffects
{
	XWCORE_API const TArray<FSkillEffectDef>& GetAll();

	/** 查不到返回 nullptr */
	XWCORE_API const FSkillEffectDef* Find(FName SkillId);

	/** csv 的「几率」栏：「35%」→ 0.35；「25~35%」取上限 0.35；「—」「必发」或空 → 1（被动 / 必发） */
	XWCORE_API float GetChance(const FNeutralSkillDef& Skill);

	/** 恩赐：Id 以 `Boon.` 开头的条目不是术式，是人身上常驻的效果（`FPerson::Boons`），读法与被动术式相同 */
	XWCORE_API bool IsBoonId(FName Id);

	/** 装备词条：Id 以 `Affix.` 开头的条目也不是术式，是穿着的装备带的常驻效果（`FPerson::GearAffixes`），读法与恩赐相同 */
	XWCORE_API bool IsAffixId(FName Id);
	/** 词条给人看的效果（文字表 `Affix.<名>.Text`；面板用） */
	XWCORE_API FString GetAffixText(FName Id);

	/**
	 * Slots 里的被动（被动术式、恩赐、装备词条都按被动读）给某一维加多少（随时生效，像装备一样进有效四维）。
	 * 只算被动里「修改属性 · 自己 · 没写回合」的指令。
	 */
	XWCORE_API float GetPassiveAttributeBonus(const FName* Slots, int32 Num, EAttribute Attribute);

	/**
	 * 被动术式的常驻伤害修正（坚壁这类）：返回乘数（1 = 不变）。
	 * bDealt：造成 / 受到；Kind：攻击 或 策略（修正写「全部」的都算）。
	 */
	XWCORE_API float GetPassiveDamageMultiplier(const FName* Slots, int32 Num, bool bDealt, EDamageFilter Kind,
		EDamageFilter Source);

	/**
	 * 同上；修正写了条件的（装备词条：「被控制时受伤 −8%」看持有人身上的状态、「对神性低于一半的敌人 +15%」看对方的神性），
	 * 用 CondHolds 问这一下成不成立；不带它的版本照旧不看条件
	 */
	XWCORE_API float GetPassiveDamageMultiplier(const FName* Slots, int32 Num, bool bDealt, EDamageFilter Kind,
		EDamageFilter Source, TFunctionRef<bool(const FOpCondition& Cond)> CondHolds);

	/** 被动里写了回合的指令（先驱：挂先手 2 回合）——进入战斗时施加 */
	XWCORE_API void GetBattleEntryOps(FName SkillId, TArray<FEffectOp>& Out);
}
