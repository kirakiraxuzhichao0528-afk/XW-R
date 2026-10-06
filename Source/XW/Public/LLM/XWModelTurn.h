// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Rules.h"

class FXWWorld;

/**
 * 一回合的大模型调度（AI 第 g2 步起，g5c 接上真问）。
 *
 * 回合开始停在规则兜底之前（`FXWWorld::bHoldRuleAI`）以后：
 *   选人（错峰轮流 + 急事插队）→ 每个文明一个请求（`XWModelPrompt`）→ 全部回来或失败 →
 *   答案合并成 `FRuleSkip::Answers` 回调，调用方补跑规则（`FXWWorld::RunHeldRules`）。
 *
 * | 项 | 做法 |
 * | --- | --- |
 * | 错峰 | 文明 i 在第 t 回合：(t + i) % 一轮 == 0 问王，== 1 问城主（每次最多几个，最久没问过的城先），== 2 留给精英（g6 之前空着） |
 * | 插队 | 上回合以来牵涉本国的「插队问王」事件 → 问王；这座城的「插队问城主」事件 → 问它的城主；每回合每文明最多插几个 |
 * | 设置 | `LLM.csv`：一轮几回合、每回合问几个城主、插队上限、插队问王、插队问城主 |
 * | 失败 | 超时、出错、没调用工具：这个文明的决策点全走规则，记进统计 |
 * | 作废 | `Cancel`（读档、重开）：路上的回复回来了直接丢掉 |
 * | 记录 | 统计记进 `FXWWorld::RuleStats`（大模型那几项）；心理活动留最近若干条（`XW.LLM.Mind`）；每次调用一行摘要写进调用日志（jsonl） |
 */
class FXWModelTurn
{
public:
	/** 最近的一条心理活动（`XW.LLM.Mind` 看） */
	struct FMindEntry
	{
		int32 Turn = 0;
		FString Civ;
		FString Who;
		FString Decision;
		TArray<FString> Choices;
		FString Reason;
		FString Monologue;
		/** 要下的令（中文描述） */
		TArray<FString> Commands;
	};

	/**
	 * 开始这一回合的调度。`bAsk` = 真问大模型（关着时谁都不问，当场回调，g2 的「先停再补」）。
	 * 没有要问的也当场回调（回调之前 `IsRunning` 已经是 false）
	 */
	void Begin(FXWWorld& World, bool bAsk, TFunction<void(const FRuleSkip&)> OnDone);

	/** 当场等这回合的回复（无头长跑用：自己推 HTTP 管理器） */
	void WaitBlocking();

	/** 作废这回合：路上的回复回来了直接丢掉，不回调 */
	void Cancel();

	/** 有没有一回合正在等大模型 */
	bool IsRunning() const { return Current.IsValid(); }

	/** 调用日志（jsonl，一次调用一行）；空 = 不写 */
	void SetLogPath(const FString& Path) { LogPath = Path; }

	/** 最近的心理活动（新的在后，最多留 200 条） */
	const TArray<FMindEntry>& GetMind() const { return Mind; }

private:
	struct FTurnState;

	/** 这回合收尾：清掉 `Current`，把攒下的答案交给回调 */
	static void Finish(const TSharedPtr<FTurnState>& State);

	/** 一次调用一行摘要写进调用日志 */
	void WriteLog(const FString& Line) const;

	TSharedPtr<FTurnState> Current;
	/** 每座城上次被问的回合（轮流用；不进存档，读档后从头轮） */
	TMap<FCityHandle, int32> LastAsked;
	TArray<FMindEntry> Mind;
	FString LogPath;
};
