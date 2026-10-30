// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/EquipmentTypes.h"
#include "World/SignatureSkills.h"

class FXWWorld;
struct FItemInstance;

/**
 * ============================================================================
 * 装备适性（第一版落地 L9c 装备适性与术式搭配 G1、G2，2026-10-30 用户定五问全甲；方案 DevDocs/5-Flow/Plans/方案草稿/L9c-装备适性与术式搭配.md 第四节）
 * ============================================================================
 *
 * 每人对五类武器（刀剑、盾、长兵、弓弩、法器）、三种甲（重、中、轻）各一档 S / A / B / C：
 *     分 = Σ 这一类的属性标签权重 × 他这一维的成长 ÷ 他四维成长的平均（标签照装备表 `Tags`：第一个 `TagLead`、第二个 1 − 它，只有一个就 1；一类几件取平均）
 *        + 装着的每条构筑术式按类别对上的武器类 `SkillBonus`（追击 → 刀剑、弓弩；主动 → 法器、长兵；被动 → 盾、重甲；领域 → 法器、中甲）
 *     分档：≥ `GradeS` S · ≥ `GradeA` A · ≥ `GradeB` B · 其余 C
 *     定型：升到主教（有了神赐术式）以后第一次结算，神赐术式的类别对上的那一类（两类时挑途径主属性权重大的那类）+ `GodBonus`，
 *          这一刻的八个档存下来，之后不再随术式变（火焰纹章：武器等级只在转职时变）
 * 穿着的装备四维加值 × 他那一类的档的倍数（`MultS` ~ `MultC`）；装备主属性对不上他途径主属性的再 × `PathwayMismatch`。
 * 用的是四维「成长」（天赋），不随晋升加值、装备变（用户定 1 甲）。
 * ============================================================================
 */

struct FAptitudeParams
{
	float TagLead = 0.6f;
	float SkillBonus = 0.05f;
	float GodBonus = 0.25f;
	float GradeS = 1.45f;
	float GradeA = 1.15f;
	float GradeB = 0.95f;
	float MultS = 1.15f;
	float MultA = 1.0f;
	float MultB = 0.9f;
	float MultC = 0.8f;
	float PathwayMismatch = 0.9f;
	/** 武器 × 术式类别（L9c 配装，用户定 4 甲；只在这把武器的适性 ≥ A 时）：弓弩 × 追击伤害、法器 × 主动伤害、刀剑 × 追击发动率、长兵 × 主动发动率、盾 × 被动受到的伤害 */
	float SynergyBowPursuit = 0.1f;
	float SynergyFocusActive = 0.1f;
	float SynergyBladeChance = 0.05f;
	float SynergyPolearmChance = 0.05f;
	float SynergyShieldTaken = 0.05f;
};

enum class EAptitudeGrade : uint8 { S = 0, A, B, C, Num };

XWCORE_API const TCHAR* GetAptitudeGradeId(EAptitudeGrade Grade);

/** 定型了的人（神赐那一刻存下的八个档） */
struct FFrozenAptitude
{
	FPersonHandle Person;
	uint8 Grades[(int32)EGearClass::Num] = {};

	friend FArchive& operator<<(FArchive& Ar, FFrozenAptitude& F)
	{
		Ar << F.Person;
		for (uint8& G : F.Grades) { Ar << G; }
		return Ar;
	}
};

struct FWorldAptitudes
{
	TArray<FFrozenAptitude> Frozen;

	friend FArchive& operator<<(FArchive& Ar, FWorldAptitudes& A) { Ar << A.Frozen; return Ar; }
};

namespace XWAptitude
{
	XWCORE_API const FAptitudeParams& GetParams();

	/** 他对这一类的分（没定型的现算；定型了的照算底分，只给面板看） */
	XWCORE_API float GetScore(const FXWWorld& World, FPersonHandle Person, EGearClass Class);
	/** 他这一类的档（定型了用存下的） */
	XWCORE_API EAptitudeGrade GetGrade(const FXWWorld& World, FPersonHandle Person, EGearClass Class);
	XWCORE_API bool IsFrozen(const FXWWorld& World, FPersonHandle Person);
	/** 这件装备穿在他身上加值乘多少（不是装备返回 1） */
	XWCORE_API float GetGearMultiplier(const FXWWorld& World, FPersonHandle Person, const FItemInstance& Item);
	/** 他最合身的那类武器 / 甲（同分按类别序） */
	XWCORE_API EGearClass GetBestClass(const FXWWorld& World, FPersonHandle Person, EEquipSlot Slot);

	/** 武器 × 术式类别（L9c 配装）：他打出去的这一下伤害乘多少（Pursuit = 追击术式、Active = 主动术式，别的 1） */
	XWCORE_API float GetSynergyDealt(const FXWWorld& World, FPersonHandle Person, bool bPursuit, bool bActive);
	/** 他发动这一类术式的发动率加多少 */
	XWCORE_API float GetSynergyChance(const FXWWorld& World, FPersonHandle Person, ESkillKind Kind);
	/** 他受到的伤害乘多少（盾 × 被动） */
	XWCORE_API float GetSynergyTaken(const FXWWorld& World, FPersonHandle Person);

	/** 每回合：升到主教还没定型的定型；穿着装备的人重算装备加值（适性随术式变） */
	XWCORE_API void TickTurn(FXWWorld& World);
}
