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
 * 武器擅长与配装（第一版落地 L9c 装备适性 G1、G2；2.0 落地 B6-20、B6-23 改）
 * ============================================================================
 *
 * 每人对武器四类（近战、长兵、远射、法器）各一档 S / A / B / C，只看四维成长（天赋，不随晋升、装备、术式变）：
 *     分 = Σ 这一类的属性标签权重 × 他这一维的成长 ÷ 他四维成长的平均（标签照装备表 `Tags`：第一个 `TagLead`、第二个 1 − 它，只有一个就 1；一类几件取平均）
 *     分档：≥ `GradeS` S · ≥ `GradeA` A · ≥ `GradeB` B · 其余 C
 * 防具不分类，倍数按 A（1）。穿着的装备四维加值 × 他那一类的档的倍数（`MultS` ~ `MultC`）；装备主属性对不上他途径主属性的再 × `PathwayMismatch`。
 * 配装（B6-20）：穿着的武器的流派和这条术式的流派一样，这条术式打出的伤害 × (1 + `SchoolMatch`)。
 * 删了（B6-20、B6-23）：甲三种、装着的术式给擅长加分、神赐定型（世界一段 `Aptitudes`）、五条武器 × 术式类别的搭配
 * ============================================================================
 */

struct FAptitudeParams
{
	float TagLead = 0.6f;
	float GradeS = 1.45f;
	float GradeA = 1.15f;
	float GradeB = 0.95f;
	float MultS = 1.15f;
	float MultA = 1.0f;
	float MultB = 0.9f;
	float MultC = 0.8f;
	float PathwayMismatch = 0.9f;
	/** 配装（B6-20）：武器流派 = 术式流派，这条术式的伤害 × (1 + 这个) */
	float SchoolMatch = 0.1f;
};

enum class EAptitudeGrade : uint8 { S = 0, A, B, C, Num };

XWCORE_API const TCHAR* GetAptitudeGradeId(EAptitudeGrade Grade);

namespace XWAptitude
{
	XWCORE_API const FAptitudeParams& GetParams();

	/** 他对这一类武器的分 */
	XWCORE_API float GetScore(const FXWWorld& World, FPersonHandle Person, EGearClass Class);
	/** 他这一类的档（防具 Num 按 A） */
	XWCORE_API EAptitudeGrade GetGrade(const FXWWorld& World, FPersonHandle Person, EGearClass Class);
	/** 这件装备穿在他身上加值乘多少（不是装备返回 1） */
	XWCORE_API float GetGearMultiplier(const FXWWorld& World, FPersonHandle Person, const FItemInstance& Item);
	/** 他最擅长的那类武器（同档按分，再按类别序） */
	XWCORE_API EGearClass GetBestWeaponClass(const FXWWorld& World, FPersonHandle Person);

	/** 他穿着的武器的流派；没穿返回 None */
	XWCORE_API FName GetWeaponSchool(const FXWWorld& World, FPersonHandle Person);
	/** 配装（B6-20）：这条术式打出去的伤害乘多少——武器流派和术式流派一样 1 + `SchoolMatch`，别的（普攻、不是术式、没武器）1 */
	XWCORE_API float GetSchoolMatch(const FXWWorld& World, FPersonHandle Person, FName SkillId);

	/** 每回合：穿着装备的人重算装备加值（途径变了，主属性打折跟着变） */
	XWCORE_API void TickTurn(FXWWorld& World);
}
