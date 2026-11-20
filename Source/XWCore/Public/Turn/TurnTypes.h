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

XWCORE_API const TCHAR* GetTurnPhaseId(ETurnPhase Phase);   // 英文 Id（日志用，日语版 T-5d）


