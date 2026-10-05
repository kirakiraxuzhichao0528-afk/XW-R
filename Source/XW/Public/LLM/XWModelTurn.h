// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Rules.h"

class FXWWorld;

/**
 * 一回合的大模型调度（AI 第 g2 步起）。
 *
 * 回合开始停在规则兜底之前（`FXWWorld::bHoldRuleAI`）以后，分三批问大模型——王 → 城主 → 精英，每批并发、异步等——
 * 下完令，回调「这回合大模型管了谁」，调用方再补跑规则（`FXWWorld::RunHeldRules`）补其余的人。
 *
 * | 步 | 做到哪 |
 * | --- | --- |
 * | g2 | 还不发请求、谁都不管，当场回调：只把「先停、再补」的流程打通 |
 * | g3 | 王与城主真的去问 |
 * | g4 | 精英与交战出手、每回合预算 |
 */
class FXWModelTurn
{
public:
	/** 开始这一回合的调度。没有要等的东西时当场回调（回调之前 `IsRunning` 已经是 false） */
	void Begin(FXWWorld& World, TFunction<void(const FRuleSkip&)> OnDone);

	/** 有没有一回合正在等大模型 */
	bool IsRunning() const { return bRunning; }

private:
	bool bRunning = false;
};
