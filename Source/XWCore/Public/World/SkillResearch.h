// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/SignatureSkills.h"

class FXWWorld;
struct FCivilization;

/**
 * ============================================================================
 * 术式研究：攒满研究点就得一条（2.0 落地 B6-19 改成一步；原 ER-6-11a 先花金币抽图纸、再用点数解开）
 * ============================================================================
 *
 *   ① 攒点：各城藏书室这条线的楼（效果 `SkillResearchPoints`）每年把点数交进文明的点数库 `FCivilization::Points`。
 *   ② 得术式：「本级」= 本国点亮的星解锁了的最高一级（`EUnlockType::SkillGrade`），那一级没有能得的就往下一级找；
 *      库里点数够那一级的价钱（`UnlockCost`）就扣掉、从那一级能得的里均匀随机一条（模拟随机流 Research），直接会；一年里够几次给几次。
 *      能得的：已换算、本国还没有、不是建图时留给神迹的；`GlobalUniqueFrom` 那一级起全局唯一（任何文明有了就不出）。
 *   「本文明会这条术式」= 图纸表里有它（`FCivilization::SkillBlueprints`，名字沿用；B6-19 起拿到就会，没有「没解开」）。
 *
 *   ③ 抄本（第一版落地 L9c T1）：学院项目「抄录图纸」把本国会的一条抄成道具「图纸抄本」
 *      （`BlueprintCopy`，`FItemInstance::Subject` = 术式、`Tier` = 品级），金币 `CopyGoldPerGrade` ×（品级序号 + 1），进那座城的库。
 *      抄本能挂集市、上拍卖、外交交易；进了没有这条的国（在它的城库里，或在它的人身上），下一次结算就用掉，那国直接会（`bFromCopy`，不能再抄）。
 *      `GlobalUniqueFrom` 那一级起不能抄，也不能交出去（B6-19 删了「原件整张交出」）
 * ============================================================================
 */

/** 术式研究的可调参数（数值在 `Params.csv` 的 SkillResearch 段） */
struct FSkillResearchParams
{
	/** 得一条要攒几点研究点数，按 D / C / B / A / S（B6-19 起攒满直接得） */
	float UnlockCost[(int32)ESkillGrade::Num];

	/** 从这一级起图纸全局唯一（填等级名，如 A） */
	FName GlobalUniqueFrom;

	/** 抄录图纸：每一级要多少金币（D × 1、C × 2、B × 3，L9c T1） */
	float CopyGoldPerGrade = 30.0f;
};

namespace XWSkillResearch
{
	/** 术式研究点数在点数库里的 Id（与 `Buildings.csv` 的 Points 栏一致） */
	XWCORE_API extern const FName ResearchPointId;

	/** 这个文明这一级现在能研究得到哪些术式（CSV 顺序） */
	XWCORE_API void GetCandidates(const FXWWorld& World, FCivilizationHandle Civ, ESkillGrade Grade, TArray<FName>& Out);

	/** 「本级」：本国解锁了的最高一级里还有能得的那一级；一条都没有返回 Num */
	XWCORE_API ESkillGrade GetResearchGrade(const FXWWorld& World, FCivilizationHandle Civ);

	/**
	 * 一个文明的这一年：各城藏书室这条线的点数入库，够本级的价钱就随机得一条（够几次给几次）。
	 * @param OutGained 这一年得到的术式（按得到的顺序）
	 */
	XWCORE_API void TickCivilization(FXWWorld& World, FCivilizationHandle Civ, TArray<FName>& OutGained);

	/** 本国会了这一条（排在最后）；已经会就不加，返回 false */
	XWCORE_API bool AddBlueprint(FCivilization& Civ, FName Skill);

	XWCORE_API bool HasBlueprint(const FCivilization& Civ, FName Skill);

	/** 本文明会不会这条术式（B6-19 起 = 有这张） */
	XWCORE_API bool Knows(const FCivilization& Civ, FName Skill);

	// --- 抄本（第一版落地 L9c T1）---

	/** 项目结果 Id「抄录图纸」，也是抄本的道具种类 Id */
	XWCORE_API extern const FName CopyResultId;

	/** 这条术式那一级是不是全局唯一（不能抄、不能交出去） */
	XWCORE_API bool IsUniqueGrade(const FXWWorld& World, FName Skill);

	/** 这条术式的品级序号（D 0 ~ S 4；表里没有返回 −1） */
	XWCORE_API int32 GetGradeIndex(FName Skill);

	/** 抄这一张要多少金币 */
	XWCORE_API float GetCopyCost(const FXWWorld& World, FName Skill);

	/** 这个文明能不能抄这一张：解开了、不是全局唯一那几级 */
	XWCORE_API bool CanCopy(const FXWWorld& World, FCivilizationHandle Civ, FName Skill);

	/** 本文明能抄的（图纸表顺序） */
	XWCORE_API void GetCopyable(const FXWWorld& World, FCivilizationHandle Civ, TArray<FName>& Out);

	/** 在这座城的库里造一份抄本 */
	XWCORE_API FItemHandle MakeCopy(FXWWorld& World, FCityHandle City, FName Skill);

	/** 是不是抄本；是就给出抄的术式 */
	XWCORE_API bool IsCopy(const FXWWorld& World, FItemHandle Item, FName* OutSkill = nullptr);

	/** 这个文明各城库里的抄本（城登记序、句柄序） */
	XWCORE_API void GetStoredCopies(const FXWWorld& World, FCivilizationHandle Civ, TArray<FItemHandle>& Out);

	/** 用掉进了「没有这张图纸的国」的抄本：城库里的、那国的人身上的；那国直接会 */
	XWCORE_API void TickCopies(FXWWorld& World);

	/** 这个国用掉这一份抄本（没有这张图纸才用：直接会、抄本销毁）；用了返回 true。外交交易交过去的当场用 */
	XWCORE_API bool UseCopy(FXWWorld& World, FCivilizationHandle Civ, FItemHandle Item);
}
