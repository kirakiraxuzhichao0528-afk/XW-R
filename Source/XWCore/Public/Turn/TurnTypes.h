// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 回合阶段
 * ============================================================================
 *
 * 设计文档 L1-1 定的七个阶段。
 *
 * 【关键是每个阶段都是明确的挂载点】
 *   事件系统、AI 决策、产出结算以后都往这些点上挂。
 *   顺序一旦定死就不要改 —— 改了会让所有依赖"在某某之后发生"的逻辑错位。
 *
 * 【⑤ 是唯一会阻塞的阶段】
 *   其余六个都是算完就走。玩家操作阶段要等玩家点"结束回合"。
 *   但它可以被配置成不阻塞（见 FTurnManager::bAutoAdvancePlayerPhase），
 *   那样整局就能无人值守地跑完 —— 这正是「观察者模式」demo 需要的。
 * ============================================================================
 */
enum class ETurnPhase : uint8
{
	/** ① 回合开始 */
	TurnBegin = 0,

	/** ② 全局结算：响动累积 → 灾害判定 → 外神逼近 */
	GlobalResolution,

	/** ③ 各文明结算：产出 → 增长 → 建造完成 → 神性/理性变化 */
	CivilizationResolution,

	/** ④ 事件判定：检查触发条件 → 触发剧情事件 */
	EventCheck,

	/** ⑤ 玩家操作（会阻塞；后台同时跑 AI 的 LLM 预推理） */
	PlayerAction,

	/** ⑥ AI 行动：消费上一回合的 LLM 决策 → 效用 AI 执行 */
	AIAction,

	/** ⑦ 回合结束：结算收尾 → 检查结局条件 */
	TurnEnd,

	Num
};

XWCORE_API const TCHAR* GetTurnPhaseName(ETurnPhase Phase);
XWCORE_API const TCHAR* GetTurnPhaseId(ETurnPhase Phase);   // 英文 Id（日志用，日语版 T-5d）


/**
 * ============================================================================
 * 延迟效果
 * ============================================================================
 *
 * "持续数回合的仪式"、"下回合才生效的效果"靠它。
 * 设计文档 L1-1 明确了不为这类效果单开阶段，而是用队列处理。
 *
 * 【⚠️ 为什么效果必须是「数据」而不是 lambda】
 *   存档是硬需求。若队列里存的是 TFunction，它**序列化不了** ——
 *   读档后所有"进行到一半的仪式"会凭空消失，而且不报任何错。
 *
 *   所以效果 = 类型标识 + 参数包，配一张运行时注册的处理器表。
 *   处理器本身是代码（不序列化），排队的效果是数据（序列化）。
 *
 *   这个如果事后再改会很痛，所以一开始就这么做。
 * ============================================================================
 */
struct FDelayedEffect
{
	/** 在哪个回合的哪个阶段触发 */
	int32 TriggerTurn = 0;
	ETurnPhase TriggerPhase = ETurnPhase::TurnBegin;

	/** 效果类型。处理器按它分派 */
	FName EffectType;

	/** 参数包。具体含义由各效果类型自己解释 */
	TArray<int32> IntParams;
	TArray<float> FloatParams;

	/**
	 * 入队序号。同一回合同一阶段的效果按它排序，
	 * 保证执行顺序**完全确定**，不受插入时的哈希或指针地址影响。
	 */
	int64 SequenceNumber = 0;

	friend FArchive& operator<<(FArchive& Ar, FDelayedEffect& Effect)
	{
		Ar << Effect.TriggerTurn;

		uint8 PhaseRaw = static_cast<uint8>(Effect.TriggerPhase);
		Ar << PhaseRaw;
		if (Ar.IsLoading()) { Effect.TriggerPhase = static_cast<ETurnPhase>(PhaseRaw); }

		Ar << Effect.EffectType;
		Ar << Effect.IntParams;
		Ar << Effect.FloatParams;
		Ar << Effect.SequenceNumber;
		return Ar;
	}
};
