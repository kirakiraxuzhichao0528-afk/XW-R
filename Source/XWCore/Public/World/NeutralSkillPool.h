// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/SignatureSkills.h"

/**
 * ============================================================================
 * 中立构筑池 —— 学院「术式研究」从这里抽图纸（旧 H-103）
 * ============================================================================
 *
 * 数据在 `Content/XW/Data/NeutralSkills.csv`，`XW.Data.Reload` 重读。
 * 栏与自带池（`World/SignatureSkills.h`）同一套，少 Duration / Pathway；Weapon 可写多个。
 *
 *   D 级 39 条：已换算（`docs/基地/1-规格/附表/构筑术式-D级.md`，ER-6-11a）
 *   S 38 · A 78：还没换算（Q-046），Name 暂用率土原名，Kind 等栏空着
 *
 * 「已换算」= Kind 填了；填了 Kind 就必须填满 Weapon / Target / Effect。抽图纸只抽已换算的。
 * 效果、几率、缩放都只是文字，执行等 旧 H-58。
 * ============================================================================
 */

struct FNeutralSkillDef
{
	/** `Skill.<率土编号>`；几条合并的取最小编号 */
	FName Id;
	FString Name;
	/** 流派（2.0 落地 B6-18）：Assault 猛攻 · Bulwark 坚守 · Swift 迅击 · Stratagem 谋略 · General 通用；配装时和武器的流派比（B6-20） */
	FName School;
	/** 联动（B6-18）：ApplyBleed / ApplyBurn / ApplyControl / ReadBleed / ReadBurn / ReadControl / Stack；空 = 没有。现在只给面板和规则兜底挑术式用，执行仍看 Ops */
	FName Link;
	ESkillGrade Grade = ESkillGrade::D;
	/** Num = 还没换算 */
	ESkillKind Kind = ESkillKind::Num;
	/** 六边形格距；追击没有（INDEX_NONE） */
	int32 Range = INDEX_NONE;
	FString Target;
	FString Chance;
	FString Effect;
	FString Scaling;
	FString Notes;

	bool IsConverted() const { return Kind != ESkillKind::Num; }
};

namespace XWNeutralSkills
{
	/** 流派、联动的 Id 对不对（2.0 落地 B6-18；两张术式表、打法表、装备表共用） */
	XWCORE_API bool IsSchoolId(FName School);
	XWCORE_API bool IsLinkId(FName Link);

	/** 全部（CSV 顺序）；第一次调用时读表 */
	XWCORE_API const TArray<FNeutralSkillDef>& GetAll();

	XWCORE_API const FNeutralSkillDef* Find(FName Id);

	/** 构筑池里找，找不到再找神赐术式（`XWSignatureSkills::FindGodSkill`，Id 或名字；ER-6-11g c1）——槽里的术式一律用它查 */
	XWCORE_API const FNeutralSkillDef* FindAny(FName Id);

	/** 某一级里已换算的（CSV 顺序） */
	XWCORE_API void GetConverted(ESkillGrade Grade, TArray<const FNeutralSkillDef*>& Out);

	/** 数据文件名（相对 `Content/XW/Data/`） */
	XWCORE_API const TCHAR* GetFileName();
}
