// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Era.h"
#include "Entity/EntityHandles.h"
#include "Entity/AttributeTypes.h"

class FXWWorld;

/**
 * 神迹闯关（ER-4-5b 粗做版，远古收尾盘点 R2，2026-10-02 用户定）。
 *
 * 同一文明 1~3 人站在神迹格上或挨着，下令闯一关：一关 = 一次四维判定（复用挖宝的公式），
 * 过了记进度、没过每人掉神性进伤兵池（不倒下）、下回合再试；闯关的人这回合行动用完。
 * 进度按「文明 × 神迹」记（`FCivilization::LandmarkTrials`），通关后奖励进首都库，每个文明每个神迹只通一次。
 * 档位按神迹的类：丰饶 / 余辉 1 档、庇护 / 启示 2 档、灾厄 3 档；关数 = 档 + 1。
 * 奖励按「当前时代 × 档」查 `LandmarkTrialRewards.csv`；建图时分给神迹的 S / A 术式发给先通关的文明，之后神迹关闭（玩家介入 B-c）。
 * 数值在 `Params.csv` 的 `LandmarkTrial` 段。规则兜底派队去闯见 `World/Rules.cpp`（AI d7）。
 */

/** 闯关的可调参数 */
struct FLandmarkTrialParams
{
	/** 档每高一档，判定时属性先扣几（档 1 不扣） */
	float ThresholdPerTier = 4.0f;
	/** 每多一个同伴，成功率加几个百分点（封顶 95%） */
	float CompanionBonus = 10.0f;
	/** 没过：每人每档掉多少神性（进伤兵池，最少留 1） */
	float FailDivinityPerTier = 10.0f;
};

enum class ELandmarkTrialResult : uint8
{
	Ok = 0,
	NoLandmark,          // 没有这个神迹
	NoPeople,            // 没人，或超过 3 人
	InvalidPerson,       // 有人不在地图上、倒下了或不存在
	NotSameCivilization, // 不是同一个文明的人，或没有文明
	NotNear,             // 有人没站在这个神迹格上或挨着
	NoActionLeft,        // 有人这回合已经出过手 / 闯过关
	AlreadyCleared,      // 本文明已经通关过这个神迹
	ClaimedByOther,      // 别的文明先通关拿走了，神迹关闭（玩家介入 B-c）

	Num
};

XWCORE_API const TCHAR* GetLandmarkTrialResultName(ELandmarkTrialResult Result);

/** 一次闯关的结果 */
struct FLandmarkTrialOutcome
{
	ELandmarkTrialResult Result = ELandmarkTrialResult::Ok;
	int32 Tier = 0;
	int32 Stage = 0;          // 这一关是第几关（从 0 起）
	int32 StageCount = 0;
	EAttribute Attribute = EAttribute::Strength;
	float Chance = 0.0f;
	bool bPassed = false;
	bool bCleared = false;    // 这一关过了且是最后一关
};

/** 远古等各时代的通关奖励（`LandmarkTrialRewards.csv` 一行） */
struct FLandmarkTrialReward
{
	EEra Era = EEra::Ancient;
	int32 Tier = 1;
	int32 Appeasements = 0;
	float FineChance = 0.0f;   // 每件是优秀的几率（百分数）
	int32 Blueprints = 0;      // 给几张本国还没有的 D 级构筑术式图纸
};

namespace XWLandmarkTrials
{
	/** 神迹的档（1~3）；没有这个神迹 → 0 */
	XWCORE_API int32 GetTier(FName LandmarkId);

	/** 第几关判哪项四维 */
	XWCORE_API EAttribute GetStageAttribute(FName LandmarkId, int32 Stage);

	/** 本文明在这个神迹过了几关 */
	XWCORE_API int32 GetProgress(const FXWWorld& World, FCivilizationHandle Civ, FName LandmarkId);

	/** 这个神迹对本文明已经结束：本文明通关了，或别的文明先通关拿走了（B-c） */
	XWCORE_API bool IsDoneFor(const FXWWorld& World, FCivilizationHandle Civ, FName LandmarkId);

	/** 成功率（不掷）：队里这一项最高的人减档门槛，按挖宝公式，再加同伴加成，封顶 95% */
	XWCORE_API float GetChance(const FXWWorld& World, const TArray<FPersonHandle>& Team, FName LandmarkId, int32 Stage);

	/** 能不能闯（不掷、不改世界） */
	XWCORE_API ELandmarkTrialResult CanAttempt(const FXWWorld& World, const TArray<FPersonHandle>& Team, FName LandmarkId);

	/** 闯一关（掷骰走 `FXWWorld::DebugTreasureRoll`，场景可固定） */
	XWCORE_API FLandmarkTrialOutcome Attempt(FXWWorld& World, const TArray<FPersonHandle>& Team, FName LandmarkId);

	XWCORE_API const FLandmarkTrialReward* FindReward(EEra Era, int32 Tier);
}
