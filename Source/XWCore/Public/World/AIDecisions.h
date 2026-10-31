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
struct FOracleSeat;
struct FAIScored;

/** 外交态度（第一版落地 L8c5，文明 5 式；关系网络 国 → 国 的身份「态度」，一年一定） */
enum class EAIApproach : uint8 { Neutral = 0, Friendly, Guarded, Hostile, Afraid, Num };

/**
 * ============================================================================
 * 规则兜底按游戏设计总纲重做的决策点（第一版落地 L8c4 起；框架在 `World/AIUtility`）
 * ============================================================================
 *
 * L8c4（2026-10-26 用户定）：
 *   · `King.Direction` 王立方针：6 条方针各一个做法，分 = 风味（`AI/DirectionFlavors.csv`：王的倾向 + 主神所爱 + 局面）
 *     × 别国做得好的折扣，现任 × 惯性；每年年头想，立了至少 `DirectionMinYears` 年才重想（王换人当场重想）。
 *   · `King.Research` 研究：每片星河先按现在的权重定星座志向（这个星座里没研的星分加起来最高的，现任 × 惯性），
 *     再在「这一手」里按分抽签（分照原来的算法：解锁物分 ÷ 实际花费，方针的倾向已经乘在权重里）。
 *   · `Person.Goal` 个人目标：本国成年人每年年头想，至少保持 `GoalMinYears` 年；结仇、丧偶、被注视、恋爱当场重想；
 *     写进关系网络（模块 Aim 的身份：求爱、复仇、往上爬、敛财、护家、敬神、求知）。L8c6 起别的决策点读它。
 *
 * L8c5（2026-10-26 用户定，`World/AICourt`）：别国的王用主角那一套（奏章、听令、敕令、精力）：
 *   · `King.Approach` 外交态度：每年对每个认识的国定一种（友好 · 中立 · 戒备 · 敌对 · 畏惧），取最高，写进关系网络。
 *   · `King.Rescript` 朱批：精力够自己批（准 · 驳 · 留中），不够交最信任的近臣代批。
 *   · `King.Bargain` 答讨价还价：听令开出的条件当场答应或不答应。
 *   · `King.Edict` 下敕令：一道一道挑，直到精力用完或挑中「不下了」；被驳就施压再审，大胆的王强行颁布。
 *   · `King.Oracle` 神谕三选一：看办得成的把握与档位合不合王的野心。
 * ============================================================================
 */
namespace XWAIDecisions
{
	/** 王树的「效用选择」节点交到这里（`King.Direction`、`King.Research`）；下了令返回 true */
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
	/** 神谕三选一照 `King.Oracle` 挑哪一条（Choices 的下标） */
	XWCORE_API int32 PickOracle(const FXWWorld& World, const FOracleSeat& Seat);

	/**
	 * 预看一个决策点的候选（第一版落地 L8b-2：大模型调度提前问用）：王的决策点（`King.*`）先建朝廷再收；别的（个人目标）直接收。
	 * 不改世界、不记录；`Out` 按档与权排好
	 */
	XWCORE_API void PreviewDecision(const FXWWorld& World, FPersonHandle Actor, FName Decision, TArray<FAIScored>& Out);
	/** From 对 To 的外交态度（没定过 = 中立） */
	XWCORE_API EAIApproach GetApproach(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To);

	/** 进攻倾向（第一版落地 L8c8-3）：1 + 政体 + 国教的教义（AI/AttackLeans.csv）+ 王的性格（胆量、记仇、野心减理智、慈悲），夹在 AggressionMin ~ AggressionMax */
	XWCORE_API float GetAggression(const FXWWorld& World, FCivilizationHandle Civ);
	/** 王下令：被过审驳了就施压再审，还不过、王又大胆（`EdictForceBoldness`）就强行颁布 */
	XWCORE_API FCommandResult IssueAsKing(FXWWorld& World, const FXWCommand& Command);
}
