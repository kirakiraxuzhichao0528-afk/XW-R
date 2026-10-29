// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "World/Rules.h"

class FXWWorld;

/**
 * 决策框架的大模型调度（第一版落地 L8b-2；出题与读答案在 XWCore `World/ModelDesk`）。
 *
 * | 项 | 做法 |
 * | --- | --- |
 * | 提前问 | 玩家这一回合开始时（`AskAhead`）：每个别国的王一个请求（联网、插队），年头前一回合另问各国成年人的个人目标（本地，`PeoplePerAsk` 人一个请求）；答案记给「下一次规则兜底」（现在 + 1 回合） |
 * | 点下一回合 | 只等已经在路上的（`WhenIdle`，最多等 `WaitBudgetSeconds`），不开新的；没回来的这回合照规则兜底 |
 * | 用 | 规则跑之前 `Fill` 把这一回合的答案放进 `FRuleSkip::Picks`（回放日志照记，重放时照用、不再问） |
 * | 作废 | 换世界（读档、重开）`Cancel`：路上的回答回来了丢掉 |
 * | 日志 | 一次调用一行写进调用日志（jsonl，放在指令日志旁边） |
 */
class FXWModelDesk
{
public:
	~FXWModelDesk();

	/** 玩家这一回合开始：给下一次规则兜底提前问（大模型关着时什么都不做） */
	void AskAhead(const FXWWorld& World);
	/** 犹格文明这回合收的奏章（L8b-4）：本地模型按上奏的人的口吻重写两层话，回来直接填进文书（大模型关着时什么都不做） */
	void WriteMemorials(FXWWorld& World);
	/** 对话（L8b-5）：在等回答的交本地模型演，回来下「回答」（来源大模型；模型失败照规则那一档） */
	void ReplyDialogues(FXWWorld& World);
	/** 角色档案（L8b-6）：还没算的条目与「这次问什么」交嵌入模型算向量，回来填回去（不等；关着大模型、本地口不在时什么都不做） */
	void EmbedDossiers(FXWWorld& World);
	/** 这一回合的答案放进 Skip（`Turn` = 规则这次跑的回合） */
	void Fill(FRuleSkip& Skip, int32 Turn) const;
	/** 路上还有没回来的 */
	bool HasPending() const { return Pending > 0; }
	/** 等路上的回来（最多等 `MaxSeconds`）再回调；没有在路上的当场回调 */
	void WhenIdle(double MaxSeconds, TFunction<void()> Then);
	/** 无头：当场推 HTTP 等路上的回来 */
	void WaitBlocking(double MaxSeconds);
	void Cancel();
	void SetLogPath(const FString& Path) { LogPath = Path; }
	/** 最近第 Back 次（0 = 最近一次）请求的提示与回答（开发命令 `XW.LLM.Last`，L8b-8）；没有返回空 */
	FString DescribeTrace(int32 Back) const;
	int32 NumTraces() const { return Traces.Num(); }

private:
	struct FEntry
	{
		int32 TurnFor = 0;
		TArray<FString> Keys;
		/** 那一请求里模型写的一句话（剧情的抉择当理由记下） */
		FString Thought;
	};
	void Send(const struct FDeskAsk& Ask);
	/**
	 * 发一次挑选的请求。回答不合格式时：联网的把回答和哪里不合（`XWModelDesk::GetFixMessage`）发回去改一次（`Attempt` 1），
	 * 改完还读不出就用第一次读到的部分（`Earlier`）；本地已照格式约束生成，不再问
	 */
	void SendPick(const TSharedRef<struct FDeskAsk>& Ask, const TArray<TSharedPtr<class FJsonValue>>& Messages, int32 Attempt, const struct FDeskAnswer& Earlier);
	/** 一次请求的记录（只在内存里留最近 20 次，不进存档） */
	struct FTrace
	{
		FString Kind;
		int32 Turn = 0;
		FString System;
		FString User;
		FString Answer;
		FString Error;
		FString Backend;
		double Seconds = 0.0;
	};
	void Trace(const TCHAR* Kind, int32 Turn, const FString& System, const FString& User, const struct FXWLLMReply& Reply, const FString& Answer);
	TArray<FTrace> Traces;

	TMap<FString, FEntry> Book;
	int32 Pending = 0;
	int32 Generation = 0;
	FString LogPath;
	FTSTicker::FDelegateHandle IdleTicker;
};
