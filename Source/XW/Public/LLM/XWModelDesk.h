// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/**
 * 大模型写文书的调度（奏章 L8b-4、对话 L8b-5；提示与读回答在 XWCore `World/ModelDesk`）。
 *
 * | 项 | 做法 |
 * | --- | --- |
 * | 奏章 | 犹格文明这回合收的奏章（`WriteMemorials`）：按上奏的人的口吻重写两层话，回来直接填进文书 |
 * | 对话 | 在等回答的交大模型演（`ReplyDialogues`，插队），回来下「回答」（来源大模型）；模型失败照规则那一档 |
 * | 给方案（第 117 问甲） | 群聊「问大家怎么办」排出的提办法，一句问一次（`ProposeDialogues`，插队）：模型以那个人的身份挑一种、写理由与心声，回来下「群聊」的 `Repropose`（来源大模型）；模型失败什么都不做，留规则那一句 |
 * | 作废 | 换世界（读档、重开）`Cancel`：路上的回答回来了丢掉 |
 * | 日志 | 一次调用一行写进调用日志（jsonl，放在指令日志旁边） |
 * | 只走联网（2026-10-29 用户定） | 连不上、没密钥、超时一律照模板句 / 规则那一档 |
 *
 * 第 116 问甲（2026-11-18）：大模型不再挑决策——提前问（AskAhead）、答案放进规则那一份（Fill）、等回答（WhenIdle、WaitBlocking）都删了
 */
class FXWModelDesk
{
public:
	/** 犹格文明这回合收的奏章（L8b-4）：大模型按上奏的人的口吻重写两层话，回来直接填进文书（大模型关着时什么都不做） */
	void WriteMemorials(FXWWorld& World);
	/** 对话（L8b-5）：在等回答的交大模型演（插队），回来下「回答」（来源大模型；模型失败照规则那一档） */
	void ReplyDialogues(FXWWorld& World);
	/** 给方案（第 117 问甲）：开着的群聊里还是模板句、这一代还没问过的提办法句，一句一个请求（插队），回来下「群聊」`Repropose`（来源大模型）；失败留规则那一句 */
	void ProposeDialogues(FXWWorld& World);
	void Cancel();
	void SetLogPath(const FString& Path) { LogPath = Path; }
	/** 最近第 Back 次（0 = 最近一次）请求的提示与回答（开发命令 `XW.LLM.Last`，L8b-8）；没有返回空 */
	FString DescribeTrace(int32 Back) const;
	int32 NumTraces() const { return Traces.Num(); }

private:
	/** 一次请求的记录（只在内存里留最近 20 次，不进存档） */
	struct FTrace
	{
		FString Kind;
		int32 Turn = 0;
		FString System;
		FString User;
		FString Answer;
		FString Error;
		double Seconds = 0.0;
	};
	void Trace(const TCHAR* Kind, int32 Turn, const FString& System, const FString& User, const struct FXWLLMReply& Reply, const FString& Answer);
	TArray<FTrace> Traces;

	int32 Generation = 0;
	FString LogPath;
	/** 这一代问过的提办法句（场的 Id 在高 32 位、第几句在低 32 位）；`Cancel` 清掉 */
	TSet<uint64> AskedProposals;
};
