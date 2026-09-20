// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * ⏳ 人格对抗（L4-4，M7.7）—— ⚠️⚠️ **刻意做成占位**
 * ============================================================================
 *
 * 【⭐ 设计意图】（L4-4 / 决策记录）
 *
 *   > 两个高层级角色相遇，进行一场**非物理的较量** —— 诱惑、辩论、意志压制。
 *   > 用**信仰 / 理性 / 神性**作为战斗数值。
 *   > ⭐⭐ **这是 LLM 角色系统最好的展示舞台。**
 *
 * 【⚠️⚠️ 这一版为什么这么薄】
 *
 *   ⭐ 2026-09-06 用户定过「**整条留到 M10**」——
 *      ⚠️ 理由是「在 M10 之前做只会是个数值壳子」。
 *   ⭐ 2026-09-07 修订为「**先做占位，目前没必要做深**」。
 *
 *   ⚠️ 所以这里**只立骨架**：
 *      ① 三个数值从哪儿来      ② 三种较量各偏向哪一项
 *      ③ ⭐⭐ **判定器可替换**   ④ 一个守恒安全的后果
 *
 * 【⭐⭐ 判定器是这一层唯一要长久的东西】
 *
 *   ⚠️ 与 `FNegotiationJudge`（M6.6 的交涉）**同一个形状** ——
 *      ⭐ M10 接 LLM 时**只换这一处**，⚠️ 对抗流程一行都不用动。
 *      ⭐ 那个模式在交涉那边已经验证过了，这里照抄，别发明新形状。
 *
 * 【⚠️⚠️ 已登记的欠账：**没有 AI 调用方**】
 *
 *   ⭐ 这一步**不接**「AI 会去找人辩论」——
 *      ⚠️ 那是行为，而行为的价值在 LLM 上线之后才兑现。
 *   ⚠️⚠️ 所以它现在**只有测试在调** —— ⭐ 与 `XWCombat::Rescue` 同一类
 *      **登记在册的空接口**：🔗 M10 接 LLM 时一起接上调用方。
 *      ⭐ 写在这里是为了让它**看得见**，而不是变成第二十次"不报错地关着"。
 * ============================================================================
 */


/** ⭐ 三种较量 —— ⚠️ 名字来自 L4-4，⏳ 权重是占位 */
enum class EPersonaContest : uint8
{
	/** ⭐ 诱惑 —— ⚠️ 偏**神性**：拿他没见过的东西勾他 */
	Temptation = 0,

	/** ⭐ 辩论 —— ⚠️ 偏**理性**：讲道理，谁的脑子更清楚 */
	Debate,

	/** ⭐ 意志压制 —— ⚠️ 偏**信仰**：我背后的神比你的大 */
	Domination,

	Num
};

XWCORE_API const TCHAR* GetPersonaContestName(EPersonaContest Kind);


/**
 * ⭐ 一个人在人格对抗里的三个数值。
 *
 * ⚠️ 三项都是**现算**的，不存 —— ⭐ 与战斗面板同一个规矩：
 *    ⚠️ 存下来就会和真值飘开，而飘开不报错。
 */
struct FPersonaStats
{
	/** ⭐ 信仰 —— ⏳ 占位：**他背后那个文明的信仰存量**（⚠️ 信仰是文明级的） */
	float Faith = 0.0f;

	/** ⭐ 理性 —— 他当前持有的理性 */
	float Reason = 0.0f;

	/** ⭐ 神性 —— 他体内承载的神性 */
	float Divinity = 0.0f;

	/** ⭐ 序列 —— ⚠️ 不是"第四个数值"，⭐ 是给三项一起乘的一个量级 */
	float RankScale = 1.0f;
};


/** ⭐ 一次对抗的结果 —— ⚠️ 把算出来的数**带出来**，别只给一个 bool */
struct FPersonaOutcome
{
	bool bResolved = false;

	/** ⭐ 挑战者赢了没有 */
	bool bChallengerWon = false;

	/** ⭐ 算出来的成功率 —— ⚠️ 面板要看得见"为什么输" */
	float Chance = 0.0f;

	/** ⭐ 这一次掷出来的数 */
	float Roll = 0.0f;

	/** ⭐ 双方在这一项上的分数（⏳ 观测用） */
	float ChallengerScore = 0.0f;
	float DefenderScore = 0.0f;

	/** ⭐ 输家被削掉多少理性 */
	float ReasonLost = 0.0f;

	/** ⏳ 一句话说明 —— ⭐ M10 接 LLM 之后这里是**他自己的话** */
	FString Note;
};


/**
 * ⭐⭐ 对抗的**判定器** —— ⚠️ 与 `FNegotiationJudge` 同一个形状。
 *
 * ⏳ 默认是下面那套加权掷骰；⭐ **M10 接 LLM 时只换这一处**。
 */
using FPersonaJudge = TFunction<FPersonaOutcome(
	FPersonHandle /*Challenger*/, FPersonHandle /*Defender*/,
	EPersonaContest, FXWWorld&)>;


/** ⏳ 人格对抗的可调参数 —— 全是占位数值 */
struct FPersonaParams
{
	/**
	 * ⏳ 三种较量各自的权重（⚠️ 顺序：信仰 / 理性 / 神性）。
	 *
	 * ⭐ 每一行都**偏向一项但不排他** —— ⚠️ 三项全归零的人应该必输，
	 *    ⭐ 而不是"这一项为 0 就免疫"。
	 */
	float Weights[(int32)EPersonaContest::Num][3] = {
		{ 0.20f, 0.20f, 0.60f },   // ⭐ 诱惑 —— 偏神性
		{ 0.20f, 0.60f, 0.20f },   // ⭐ 辩论 —— 偏理性
		{ 0.60f, 0.20f, 0.20f },   // ⭐ 意志压制 —— 偏信仰
	};

	/** ⏳ 序列每高一级，三项一起乘多少（占位） */
	float RankScalePerRank = 1.6f;

	/** ⏳ 信仰存量按多少折算进分数（⚠️ 它是文明级的，量级和另两项差很远） */
	float FaithScale = 0.05f;

	/**
	 * ⏳ 输家被削掉多少理性（占最大值的比例）。
	 *
	 * ⚠️⚠️ **这笔理性回犹格的池子**，不是凭空消失 ——
	 *    ⭐ 与「听神说话」同一条规矩（M6.4）：
	 *       ⭐⭐ 一场辩论输了，你的一部分清醒**回到了那个正在发疯的池子里**。
	 */
	float LoserReasonLoss = 0.10f;

	/** ⚠️ 兜底成功率 —— ⭐ 再悬殊也不是零，与战斗的 `MinDamageRatio` 同理 */
	float MinChance = 0.05f;
};


namespace XWPersona
{
	/** ⭐ 这个人此刻的三个数值（⚠️ 现算，不存） */
	XWCORE_API FPersonaStats GetStats(const FXWWorld& World, FPersonHandle Who);

	/** ⭐ 这一项较量里他得几分 */
	XWCORE_API float Score(const FPersonaStats& Stats, EPersonaContest Kind,
		const FPersonaParams& Params);

	/**
	 * ⭐⭐ 打一场人格对抗。
	 *
	 * ⚠️ 双方都得**站得起来**（⭐ 重伤的人不参加辩论）。
	 * ⚠️ 输家掉一点理性 —— ⭐ 那笔理性**回犹格的池子**，守恒不破。
	 */
	XWCORE_API FPersonaOutcome Contest(FPersonHandle Challenger,
		FPersonHandle Defender, EPersonaContest Kind, FXWWorld& World);

	/**
	 * ⭐ 换掉判定器。⚠️ 传空的 `TFunction` 恢复占位判定。
	 *
	 * ⏳ **M10 接 LLM 就是调这一个函数** —— ⭐ 与交涉那边一模一样。
	 */
	XWCORE_API void SetJudge(FPersonaJudge Judge);
}
