// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FCivilization;
struct FCivObservation;
struct FXWCommand;
struct FNetNode;
struct FCommandResult;
struct FAIScored;

/** 外交态度（第一版落地 L8c5，文明 5 式；关系网络 国 → 国 的身份「态度」，一年一定） */
enum class EAIApproach : uint8 { Neutral = 0, Friendly, Guarded, Hostile, Afraid, Num };

/**
 * ============================================================================
 * 规则兜底按游戏设计总纲重做的决策点（第一版落地 L8c4 起；框架在 `World/AIUtility`）
 * ============================================================================
 *
 * 王树的效用选择节点：
 *   · `King.Research` 研究：每片星河按星的分抽签（分 = 解锁物分 ÷ 实际花费，再乘王的倾向与个人目标；第 128 问甲）。
 *     王立方针 `King.Direction`（D2-2）、星座志向与「这一手」（D2-3、B6-14）都删了。
 *   · `Person.Goal` 个人目标：本国成年人每年年头想，至少保持 `GoalMinYears` 年；结仇、丧偶、被注视、恋爱当场重想；
 *     写进关系网络（模块 Aim 的身份：求爱、复仇、往上爬、敛财、护家、敬神、求知）。别的决策点读它。
 *
 * 朝廷（`World/AICourt`，别国的王用主角那一套：奏章、听令、敕令；精力 D1-4 删了）：
 *   · `King.Approach` 外交态度：每年对每个认识的国定一种（友好 · 中立 · 戒备 · 敌对 · 畏惧），取最高，写进关系网络。
 *   · `King.Rescript` 朱批：准 · 驳 · 留中。
 *   · `King.Bargain` 答讨价还价：听令开出的条件当场答应或不答应。
 *   · `King.EdictBundle` 敕令组合：一回合挑一组、一次下完（`AI/EdictBundles.csv`）；被驳就施压再审，大胆的王强行颁布。
 * ============================================================================
 */
namespace XWAIDecisions
{
	/** 王树的「效用选择」节点交到这里（`King.Research`）；下了令返回 true */
	XWCORE_API bool RunKing(const FXWWorld& World, const FCivObservation& Obs, const FCivilization& Civ, const FString& Decision, TArray<FXWCommand>& Out);

	/** 个人目标：这一国该想的人想一遍，写进关系网络（规则兜底每回合跑，按频率与「出了大事」决定谁想） */
	XWCORE_API void RunGoals(FXWWorld& World, FCivilizationHandle Civ);

	/** 这个人现在的个人目标（模块 Aim 的身份种类，没有返回 NAME_None）；对象写进 `OutTarget` */
	XWCORE_API FName GetGoal(const FXWWorld& World, FPersonHandle Person, FNetNode* OutTarget = nullptr);

	/** 别国的王这一回合：定外交态度（年头）、批奏章、下敕令（规则兜底每回合跑，玩家的国不跑）；bAsPlayer = 主角托管长跑里替主角跑（来源玩家，L8c5b） */
	XWCORE_API void RunCourt(FXWWorld& World, FCivilizationHandle Civ, bool bAsPlayer = false);
	/** 谋划的献策（2026-11-01 用户定）：玩家文明年头，开着的谋划各由一位臣子递一本献策（一组对得上谋划对象的敕令） */
	XWCORE_API void RunSchemeAdvice(FXWWorld& World, FCivilizationHandle Civ);
	/** 主角托管长跑（L8c5b）：这回合玩家这边开出的讨价还价条件（待答复的）照 `King.Bargain` 答 */
	XWCORE_API void AnswerBargainsAsPlayer(FXWWorld& World);

	/** From 对 To 的外交态度（没定过 = 中立） */
	XWCORE_API EAIApproach GetApproach(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To);

	/** 进攻倾向（第一版落地 L8c8-3）：1 + 王的性格（胆量、记仇、野心减理智、慈悲），夹在 AggressionMin ~ AggressionMax（政体与教义两项 D2-5、D2-7 删了） */
	XWCORE_API float GetAggression(const FXWWorld& World, FCivilizationHandle Civ);
	/** 王下令：被过审驳了就施压再审，还不过、王又大胆（`EdictForceBoldness`）就强行颁布 */
	XWCORE_API FCommandResult IssueAsKing(FXWWorld& World, const FXWCommand& Command);
}
