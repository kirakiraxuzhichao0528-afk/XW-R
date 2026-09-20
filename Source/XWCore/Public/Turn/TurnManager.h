// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Turn/TurnTypes.h"

/** 阶段通知。订阅者按自己关心的阶段绑定。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnTurnPhase, int32 /*Turn*/, ETurnPhase /*Phase*/);

/** 延迟效果的处理器 */
DECLARE_DELEGATE_OneParam(FDelayedEffectHandler, const FDelayedEffect& /*Effect*/);


/**
 * ============================================================================
 * FTurnManager —— 回合与阶段的推进
 * ============================================================================
 *
 * 【推进模型】
 *   六个阶段算完就走，只有 ⑤ 玩家操作会停下来等。
 *
 *       AdvancePhase()        推进一个阶段。停在 ⑤ 时返回 false
 *       SubmitPlayerActions() 玩家点"结束回合"，解除阻塞
 *       RunUntilBlocked()     一路推到阻塞处（或推完若干回合）
 *
 * 【为什么阻塞点要显式建模，而不是让上层自己控制节奏】
 *   因为"何时算产出、何时触发事件、何时让 AI 动"是**规则**，不是表现。
 *   若交给 UI 层驱动，无头模拟（观察者模式、批量验证、AI 训练）就跑不起来。
 *
 * 【确定性】
 *   同样的初始状态 + 同样的操作序列，跑 N 回合必得同样结果。
 *   延迟效果按 (回合, 阶段, 入队序号) 全序执行，不受哈希与地址影响。
 * ============================================================================
 */
class XWCORE_API FTurnManager
{
public:
	FTurnManager();

	/** 重置到未开局状态 */
	void Reset();

	/** 开局：进入第 1 回合的阶段 ① */
	void StartGame();

	bool IsGameStarted() const { return bGameStarted; }
	int32 GetCurrentTurn() const { return CurrentTurn; }
	ETurnPhase GetCurrentPhase() const { return CurrentPhase; }

	// --- 推进 ---------------------------------------------------------

	/** 当前是否卡在等玩家操作 */
	bool IsWaitingForPlayer() const;

	/**
	 * 推进一个阶段。
	 * @return 是否真的推进了。停在玩家操作阶段且未提交时返回 false
	 */
	bool AdvancePhase();

	/** 玩家点"结束回合" */
	void SubmitPlayerActions();

	/**
	 * 一路推进直到卡住，或推满 MaxPhases 个阶段（防死循环）。
	 * @return 实际推进了几个阶段
	 */
	int32 RunUntilBlocked(int32 MaxPhases = 1024);

	/**
	 * 无人值守地跑若干回合。
	 * 需要 bAutoAdvancePlayerPhase 为 true，否则会卡在玩家操作阶段。
	 *
	 * ⚠️ **语义：把回合数推进 N，停在第 (起始+N) 回合的阶段 ①（该阶段已执行）。**
	 *
	 *   也就是"走完当前这 N 个回合"，对应玩家点 N 次"结束回合"。
	 *   由于阶段是**进入时执行**的，离开上一回合必然要进入下一回合的阶段 ①，
	 *   所以落点那一回合的阶段 ① 也跑过了，但阶段 ②~⑦ 还没有。
	 *
	 *   排在第 T 回合阶段 ② 的效果，需要 RunTurns 推进到**超过** T 才会触发。
	 *
	 * @return 实际推进的回合数
	 */
	int32 RunTurns(int32 TurnCount);

	/**
	 * 玩家操作阶段是否自动放行。
	 *
	 * ⭐ 置 true 时整局可无人值守跑完 —— 这正是「观察者模式」demo 需要的：
	 *    纯 AI 模拟，玩家什么都不做，只看着世界自己跑三百回合。
	 *    也是批量验证与将来 AI 调参的前提。
	 */
	bool bAutoAdvancePlayerPhase = false;

	// --- 阶段挂载点 ---------------------------------------------------

	/**
	 * 订阅某个阶段。
	 * 每个阶段一个独立的委托，订阅者不用自己过滤。
	 */
	FOnTurnPhase& OnPhase(ETurnPhase Phase);

	// --- 延迟效果 -----------------------------------------------------

	/** 注册某类效果的处理器。处理器是代码，不进存档。 */
	void RegisterEffectHandler(FName EffectType, FDelayedEffectHandler Handler);

	/**
	 * 排一个延迟效果。
	 * @param DelayTurns 几个回合之后触发。0 表示本回合稍后的阶段
	 */
	void ScheduleEffect(FDelayedEffect Effect, int32 DelayTurns, ETurnPhase TriggerPhase);

	int32 GetPendingEffectCount() const { return PendingEffects.Num(); }

	/** 供调试与存档查看 */
	TConstArrayView<FDelayedEffect> GetPendingEffects() const { return PendingEffects; }

	// --- 序列化 -------------------------------------------------------

	/**
	 * ⚠️ 只序列化**状态**（回合数、阶段、待触发的效果），
	 *    不序列化委托与处理器 —— 那些是代码，由启动时重新注册。
	 */
	friend FArchive& operator<<(FArchive& Ar, FTurnManager& Manager);

private:
	void ExecutePhase(ETurnPhase Phase);
	void RunDueEffects(ETurnPhase Phase);

	int32 CurrentTurn = 0;
	ETurnPhase CurrentPhase = ETurnPhase::TurnBegin;
	bool bGameStarted = false;
	bool bPlayerActionsSubmitted = false;

	/** 每个阶段一个委托 */
	FOnTurnPhase PhaseDelegates[(int32)ETurnPhase::Num];

	TMap<FName, FDelayedEffectHandler> EffectHandlers;

	TArray<FDelayedEffect> PendingEffects;

	/** 单调递增，用于给同回合同阶段的效果定序 */
	int64 NextSequenceNumber = 0;
};
