// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "World/Rules.h"

class FXWWorld;

/**
 * 一回合的大模型调度（AI 第 g2 步起，g5c 接上真问）。
 *
 * 回合开始停在规则兜底之前（`FXWWorld::bHoldRuleAI`）以后：
 *   挑出每个文明这回合「有选择」的决策点 → 每个文明一个请求（`XWModelPrompt`）→ 每回合限量 → 全部回来或失败 →
 *   答案合并成 `FRuleSkip::Answers` 回调，调用方补跑规则（`FXWWorld::RunHeldRules`）。
 *
 * | 项 | 做法（g5c 补，用户 2026-10-06 定） |
 * | --- | --- |
 * | 有选择才问 | 按决策表「什么时候问」：不问（交给规则）；有候选就问（研究只列空着的那棵树、信条有新一层才有候选）；外交大事或定期（文明 i 在 (t + i) % 外交定期回合 == 0，或上回合以来牵涉本国的「外交大事」，或厌战过线）；定期（g5d 方针：(t + i) % 方针定期回合 == 方针错开回合）；队列空或城出事（生产队列空了，或上回合以来这座城的「城出事」）。一个请求里最多问几个城主，最久没问过的城先 |
 * | 战术（g6a） | 本国有人在里面、又有敌人的交战区域：和上次问过的战场（在场的人和城、倒没倒下）一模一样就沿用上次的意图不问，否则问（每个请求最多「每次最多问几个战场」个）。记忆不进存档，读档、关掉大模型就清空 |
 * | 剧情（玩家介入 A-3i） | 上回合发生、等大模型选的剧情（`XWStoryEngine::GetAwaitingModel`）：每个文明一回合最多问「每次最多问几段剧情」段，由主角色本人答；答案补跑规则时生效，没答上的结算时替选第一项 |
 * | 精英（g6b） | 每座城的精英（`XWRules::GetElites`）闲着（`IsEliteIdle`）时：从没问过、上回合还在做事这回合闲了、或离上次问满「精英闲着几回合再问」就问；每个请求最多「每次最多问几个精英」个，最久没问过的先。选了「留在城里」的记下来，到下次问他之前每回合放进 `FRuleSkip::Reserved`。记忆不进存档 |
 * | 每回合限量 | 发几个 = 「每回合等待预算秒」× 并发 ÷ 最近实测的平均每次秒数（不超过「每回合最多请求」）；超了按 有交战要问的 > 有方针的 > 最久没问过的 排，其余这回合由规则决定。到了预算还没回来的请求这回合交给规则 |
 * | 设置 | `LLM.csv`：每回合最多请求、每次最多问几个城主、外交定期回合、外交大事、城出事、方针定期回合、方针错开回合 |
 * | 失败 | 超时、出错、没调用工具：这个文明的决策点全走规则，记进统计 |
 * | 作废 | `Cancel`（读档、重开）：路上的回复回来了直接丢掉 |
 * | 记录 | 统计记进 `FXWWorld::RuleStats`（大模型那几项）；心理活动留最近若干条（`XW.LLM.Mind`）；每次调用一行摘要写进调用日志（jsonl） |
 */
class FXWModelTurn
{
public:
	~FXWModelTurn();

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

	/** 正在等的这回合：发了几个请求、回来了几个（等别的文明时的进度，A-5）；没在等返回 false */
	bool GetProgress(int32& OutDone, int32& OutTotal) const;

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
	/** 每座城、每个文明上次被问的回合（轮流用；不进存档，读档后从头轮） */
	TMap<FCityHandle, int32> LastAsked;
	TMap<FCivilizationHandle, int32> LastAskedCiv;
	/** 每座城「隔回合问」那几项（打造、项目、开商路）上次被问的回合（2026-10-07） */
	TMap<FCityHandle, int32> LastAskedPeriodic;
	/** 每个文明上次问政令时的政体、槽、解锁的卡（2026-10-07：变了才再问） */
	TMap<FCivilizationHandle, uint32> LastPolicySignature;
	/** 问过的战场（g6a）：在场名单一样就沿用意图 */
	struct FBattleMemory
	{
		FString Signature;
		FBattleIntent Intent;
	};
	TMap<FCivilizationHandle, TArray<FBattleMemory>> BattleMemory;
	/** 精英（g6b）：上次问的回合、上回合在不在做事、是不是选了留在城里 */
	struct FEliteMemory
	{
		int32 LastAsked = MIN_int32;
		bool bWasBusy = false;
		bool bStay = false;
	};
	TMap<FPersonHandle, FEliteMemory> EliteMemory;
	/** 最近实测的平均每次秒数（0 = 还没测过） */
	double AvgSeconds = 0.0;
	/** 等待预算到点就收尾 */
	FTSTicker::FDelegateHandle DeadlineTicker;
	TArray<FMindEntry> Mind;
	FString LogPath;
};
