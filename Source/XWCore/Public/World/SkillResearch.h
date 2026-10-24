// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/SignatureSkills.h"

class FXWWorld;
struct FCivilization;

/**
 * ============================================================================
 * 术式研究：图纸 → 研究点数解开（ER-6-11a，旧 H-103）
 * ============================================================================
 *
 * 规则见 `docs/基地/1-规格/05-途径与术式.md`「构筑术式怎么来」。
 *
 *   ① 拿图纸：学院项目「术式研究」结算时抽一张，进 `FCivilization::SkillBlueprints`，按抽到先后排。
 *      能抽哪几级 = 本国点亮的星解锁了的品级（`EUnlockType::SkillGrade`，第一版落地 L2a）；只抽已换算的；本文明已有的不抽；
 *      `GlobalUniqueFrom` 那一级及以上全局唯一（任何文明有了就不抽）。均匀抽，用世界的模拟随机流
 *   ② 解开：各城建筑的每回合点数进文明的点数库 `FCivilization::Points`；
 *      按顺序找第一张没解开的，库里 SkillResearch 点够它那一级的价钱就扣掉、解开，接着看下一张（一回合可连解）；
 *      不够就停，点数留着；没图纸也照样攒
 *
 * 图纸解开后还在（以后可以卖）。「本文明会这条术式」= 有这张图纸且已解开。
 * 表里已经没有的术式：解开时跳过，不堵后面的。
 * ============================================================================
 */

/** 术式研究的可调参数（数值在 `Params.csv` 的 SkillResearch 段） */
struct FSkillResearchParams
{
	/** 解开一张图纸要几点研究点数，按 D / C / B / A / S */
	float UnlockCost[(int32)ESkillGrade::Num];

	/** 从这一级起图纸全局唯一（填等级名，如 A） */
	FName GlobalUniqueFrom;
};

namespace XWSkillResearch
{
	/** 术式研究点数在点数库里的 Id（与 `Buildings.csv` 的 Points 栏一致） */
	XWCORE_API extern const FName ResearchPointId;

	/** 项目结果 Id（`Projects.csv` 的 ResultId 栏） */
	XWCORE_API extern const FName BlueprintResultId;

	/** 这个文明在这个学院上现在能抽到哪些术式（CSV 顺序） */
	XWCORE_API void GetDrawCandidates(const FXWWorld& World, FCivilizationHandle Civ, FDistrictHandle Campus,
		TArray<FName>& Out);

	/** 抽一张进图纸表；池子空了返回 None */
	XWCORE_API FName DrawBlueprint(FXWWorld& World, FCivilizationHandle Civ, FDistrictHandle Campus);

	/**
	 * 一个文明的这一回合：各城建筑点数入库，再按顺序解开图纸。
	 * @param OutUnlocked 这一回合解开的术式（按解开顺序）
	 */
	XWCORE_API void TickCivilization(FXWWorld& World, FCivilizationHandle Civ, TArray<FName>& OutUnlocked);

	/** 加一张图纸（排在最后）；已经有这张就不加，返回 false */
	XWCORE_API bool AddBlueprint(FCivilization& Civ, FName Skill);

	/** 把一张没解开的图纸挪到「没解开的里面最前」；没有这张或已解开返回 false */
	XWCORE_API bool MoveToFront(FCivilization& Civ, FName Skill);

	XWCORE_API bool HasBlueprint(const FCivilization& Civ, FName Skill);

	/** 本文明会不会这条术式（有图纸且已解开） */
	XWCORE_API bool Knows(const FCivilization& Civ, FName Skill);
}
