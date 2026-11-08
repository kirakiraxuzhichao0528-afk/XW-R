// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 武将自带池（2026-09-26，ER-6-10）—— 第一张数据驱动的内容表（旧 H-13）。
 *
 * 数据：`Content/XW/Data/SignatureSkills.csv`（一行一条，能拿 Excel 改，存成「CSV UTF-8」）。
 * 规则：`docs/基地/1-规格/附表/自带术式.md`（换算规则、状态名、栏的含义）。
 *
 * 率土「自带」战法里 S / A 共 158 条换算成本作术式，起新名（等级越高越中二）。用途：
 *   - `Pathway` 填了的 → 那个途径的**神赐术式 / 神赐领域**（81 条：9 条途径 × 3 种打法 × (2 术式 + 1 领域)，`Playstyle` 写打法；第 4 步 4e-3）
 *   - 其余 → 神迹奖励与挖宝名单（建图时分，一条只出现一处）
 *
 * ⚠️ 这里只到「名单 + 文字」：效果写在 `Effect` 栏里给人看，执行归效果系统（旧 H-58）。
 */

enum class ESkillGrade : uint8 { D = 0, C, B, A, S, Num };
enum class ESkillKind : uint8 { Active = 0, Passive, Pursuit, Domain, Num };     // 主动 · 被动 · 追击 · 领域（率土「指挥」）

XWCORE_API const TCHAR* GetSkillGradeName(ESkillGrade Grade);
XWCORE_API const TCHAR* GetSkillGradeId(ESkillGrade Grade);   // 英文 Id（日语版 T-1a）
XWCORE_API const TCHAR* GetSkillKindName(ESkillKind Kind);
XWCORE_API const TCHAR* GetSkillKindId(ESkillKind Kind);   // 英文 Id（日语版 T-1a）

/** 一条自带术式（CSV 一行） */
struct FSignatureSkillDef
{
	/** `Skill.<率土战法编号>` —— 只用来追溯来源 */
	FName Id;
	FString Name;
	/** 流派（2.0 落地 B6-18）：Assault 猛攻 · Bulwark 坚守 · Swift 迅击 · Stratagem 谋略 · General 通用；配装时和武器的流派比（B6-20） */
	FName School;
	/** 联动（B6-18）：ApplyBleed / ApplyBurn / ApplyControl / ReadBleed / ReadBurn / ReadControl / Stack；空 = 没有。现在只给面板和规则兜底挑术式用，执行仍看 Ops */
	FName Link;
	ESkillGrade Grade = ESkillGrade::A;
	ESkillKind Kind = ESkillKind::Active;
	/** 六边形格距；主动 = 施放距离，领域 = 半径；追击 / 自身被动没有（INDEX_NONE） */
	int32 Range = INDEX_NONE;
	/**
	 * 只给领域：每次展开维持几回合；INDEX_NONE = 一直到收起。
	 * 领域进入交战自动展开，脱离交战（连续三回合没交手）收起；再进入交战重新展开、重新计数（用户 2026-09-26 定）
	 */
	int32 Duration = INDEX_NONE;
	FString Target;
	FString Chance;
	FString Effect;
	FString Scaling;
	/** 填了 = 那个途径的神赐术式 / 神赐领域，不进奖励 */
	FName Pathway;
	/** 神赐属于哪种打法（`Playstyles.csv` 的 Id；第 4 步 4e-3）；只有填了 Pathway 的才有 */
	FName Playstyle;
	FString Notes;

	bool IsReservedForPathway() const { return !Pathway.IsNone(); }
};

struct FNeutralSkillDef;

namespace XWSignatureSkills
{
	/** 全部（CSV 顺序）；第一次调用时读表，`XW.Data.Reload` 重读 */
	XWCORE_API const TArray<FSignatureSkillDef>& GetAll();
	XWCORE_API const FSignatureSkillDef* Find(FName Id);

	/** 数据文件名（相对 `Content/XW/Data/`） */
	XWCORE_API const TCHAR* GetFileName();

	/**
	 * 神赐术式与神赐领域（`Pathway` 填了的；领域第 4 步 4e-2a 起也收）按构筑术式的格式（ER-6-11g c1）：出手、校验、效果表和构筑术式共用。
	 * Id 或名字都认；不是神赐术式返回 nullptr。重读表后旧指针作废。
	 */
	XWCORE_API const FNeutralSkillDef* FindGodSkill(FName Id);   // 只认 Id（日语版 T-1e）

	/** 这条是哪条途径的神赐术式；不是返回 NAME_None */
	XWCORE_API FName GetGodSkillPathway(FName Id);

	/** 这条途径的神赐（9 选 1，含领域；第 4 步 4e-3）：按打法的表序，每种打法先 2 条术式、后领域 */
	XWCORE_API void GetGodSkills(FName Pathway, TArray<const FNeutralSkillDef*>& Out);

	/** 这条神赐属于哪种打法；不是神赐返回 NAME_None */
	XWCORE_API FName GetGodSkillPlaystyle(FName Id);

	/** 打法的显示名（文字表 `Playstyles.<Id>.Name`） */
	XWCORE_API FString GetPlaystyleName(FName Playstyle);
}
