// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/SkillOps.h"
#include "Entity/SequenceTable.h"

/**
 * 术式「做什么」（ER-6-11d d2-b，数据在 `Content/XW/Data/SkillEffects.json`）。
 *
 * 分工：名字、品级、类型、兵种、距离、目标、几率、缩放说明、中文效果描述都在 `NeutralSkills.csv`；
 * 这里只放执行用的指令列表，外加几项 csv 表达不了的结构（准备回合、目标个数、待接）。
 * 执行（按地图挑目标、主动 / 追击 / 被动接进出手）在 d2-c / d2-d。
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

	/** 非空 = 还没接执行（写接到哪一段，例如 d3）；检查放行，执行时计入「没接线」 */
	FString Pending;

	/** 装着它时打城多忽视几个百分点的城墙减伤（破垣：5；ER-6-11d d3-a） */
	float SiegeIgnorePercent = 0.0f;

	/** 装着这条就不能普攻（千刃红莲阵；`不能普攻`；ER-6-11g c5c） */
	bool bNoBasicAttack = false;

	/** 领域里写了 `DomainAura` 的指令下标：按站位实时挂的常驻效果（第 4 步 4e-2b1；挂在别人身上的触发器不用写也算） */
	TArray<int32> DomainAuraOps;
};

struct FNeutralSkillDef;

namespace XWSkillEffects
{
	XWCORE_API const TArray<FSkillEffectDef>& GetAll();

	/** 查不到返回 nullptr */
	XWCORE_API const FSkillEffectDef* Find(FName SkillId);

	/** csv 的「几率」栏：「35%」→ 0.35；「25~35%」取上限 0.35（ER-6-11g c1）；「—」「必发」或空 → 1（被动 / 必发）（d2-d） */
	XWCORE_API float GetChance(const FNeutralSkillDef& Skill);

	/**
	 * 身上装着的被动术式给某一维加多少（d2-d，用户定「随时生效」，像装备一样进有效四维）。
	 * 只算被动里「修改属性 · 自己 · 没写回合」的指令（投射已取消，重做落地 3b）。
	 */
	/** 恩赐（神注视 3c-2b）：Id 以 `Boon.` 开头的条目不是术式，是人身上常驻的效果（`FPerson::Boons`），读法与被动术式相同 */
	XWCORE_API bool IsBoonId(FName Id);

	/** 装备词条（装备重核 6g-2）：Id 以 `Affix.` 开头的条目也不是术式，是穿着的装备带的常驻效果（`FPerson::GearAffixes`），读法与恩赐相同 */
	XWCORE_API bool IsAffixId(FName Id);
	/** 词条给人看的效果（文字表 `Affix.<名>.Text`；面板用） */
	XWCORE_API FString GetAffixText(FName Id);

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

	/** 被动里写了回合的指令（先驱：挂先手 2 回合）——进入战斗时施加（d2-d） */
	XWCORE_API void GetBattleEntryOps(FName SkillId, TArray<FEffectOp>& Out);
}
