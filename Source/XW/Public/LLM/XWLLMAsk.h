// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/**
 * 大模型干跑（AI 第 g5b 步）：给一个文明组好请求、真问一次、把读回来的答案打印出来，**不下令**。
 * 完整的提示词、回复、读回来的答案（每条令过一遍指令检查）写进 `Saved/XW/LLMLogs/ask_<文明>_t<回合>_<时间>.md`。
 *
 * | 入口 | 用法 |
 * | --- | --- |
 * | 游戏里 | `XW.LLM.Ask <文明序号> [城主数=2]`：用当前局面，不等回复（回复回来再打印） |
 * | 无头 | `XW.Sim.AskCiv <文明序号>` 再 `XW.Sim.Run N`：长跑跑完以后问一次，等回复回来才结束 |
 */
namespace XWLLMAsk
{
	/**
	 * `CurrentWorld` 在回复回来时取「现在的世界」：和发出时不是同一个（读档、重开、长跑结束）就只打印、不做指令检查。
	 * `bBlocking` = 当场等回复（无头长跑用）
	 */
	void Run(const FXWWorld& World, int32 CivIndex, int32 GovernorCount, bool bBlocking, TFunction<const FXWWorld*()> CurrentWorld);
}
