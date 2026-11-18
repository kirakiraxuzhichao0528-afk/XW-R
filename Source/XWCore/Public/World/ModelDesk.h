// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Dom/JsonObject.h"

class FXWWorld;

/**
 * ============================================================================
 * 大模型写文书（第一版落地 L8b-4 奏章、L8b-5 对话；提示的句子在文字表 `Prompt.csv`）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 写什么 | 规则定的事实与模板句照给，模型按说话的人的口吻重写两层话（说出口的、心声）；对话另挑一档（规则那一档上下一档内） |
 * | 回什么 | 工具 `write` 的参数：said、inner（对话再加 tier），先照格式规整（`Conform`）再读 |
 * | 给方案（第 117 问甲） | 群聊「问大家怎么办」排出的提办法：模型以那个人的身份从规则给的候选里挑一种（工具 `propose`：pick、said、inner），只改玩家看到的提议 |
 * | 提示的句子 | 文字表 `Prompt.csv`（中文；日文版也用中文提示、要求用日文答，用户定 4 丙） |
 *
 * 第 116 问甲（2026-11-18）：大模型不再挑决策——原 L8b-2「在决策框架上挑」的出题与读答案（FDeskQuestion、FDeskAsk、FDeskAnswer、
 * BuildKing、BuildGoals、BuildMethods、BuildStories、ParseStoryPick、GetToolName、GetToolParameters、GetFixMessage、Parse）删了，
 * 决策一律由规则兜底照双效用抽
 * ============================================================================
 */

/** 一份要大模型写的文书（L8b-4）：规则定的事实与模板句照给，模型按上奏的人的口吻重写两层话 */
struct FDeskWrite
{
	int32 Document = INDEX_NONE;
	FString System;
	FString User;
};

namespace XWModelDesk
{
	/** 奏章（L8b-4）：这本奏章的文书还是模板句才写；不写返回 false */
	XWCORE_API bool BuildMemorial(const FXWWorld& World, int32 MemorialId, FDeskWrite& Out);
	/** 对话的回答（L8b-5）：这场对话在等的那个人；不在等返回 false。`OutLow` / `OutHigh` 是模型能挑的档 */
	XWCORE_API bool BuildDialogueReply(const FXWWorld& World, int32 DialogueId, FDeskWrite& Out, int32& OutLow, int32& OutHigh);
	/** 写的工具（`write`：said 说出口的话、inner 心声；对话再加 tier 档，`Low` ~ `High`；`Low` < 0 不要档） */
	XWCORE_API const TCHAR* GetWriteToolName();
	XWCORE_API TSharedRef<FJsonObject> GetWriteToolParameters(int32 Low = -1, int32 High = -1);
	/** 读回答（先照 `Schema` 规整）：两段都不空才算；档没写或不在范围 = −1。不合格式的地方写进 `OutErrors` */
	XWCORE_API bool ParseWrite(const FString& ArgumentsJson, const TSharedRef<FJsonObject>& Schema, FString& OutSaid, FString& OutInner, int32& OutTier, TArray<FString>& OutErrors);

	/**
	 * 给方案（第 117 问甲）：群聊里「问大家怎么办」排出的第 `LineIndex` 句提办法（Act 是 `Propose`、还是模板句、说的人在场没被禁言）。
	 * 模型以他的身份从 `OutCandidates`（`XWDialogue::GetProposalCandidates`，表序）里挑一种、写出口的理由与心声；不能问返回 false
	 */
	XWCORE_API bool BuildProposal(const FXWWorld& World, int32 DialogueId, int32 LineIndex, FDeskWrite& Out, TArray<FName>& OutCandidates);
	/** 给方案的工具（`propose`：pick 挑第几种 1 ~ `NumCandidates`、said 出口的理由、inner 心声，都要写） */
	XWCORE_API const TCHAR* GetProposeToolName();
	XWCORE_API FString GetProposeToolDescription();
	XWCORE_API TSharedRef<FJsonObject> GetProposeToolParameters(int32 NumCandidates);
	/** 读给方案的回答（先照 `Schema` 规整）：pick 在范围里（1 起）且两段都不空才算；不合格式的地方写进 `OutErrors` */
	XWCORE_API bool ParseProposal(const FString& ArgumentsJson, const TSharedRef<FJsonObject>& Schema, int32& OutPick, FString& OutSaid, FString& OutInner, TArray<FString>& OutErrors);

	/**
	 * 系统提示的尾巴：要模型用设置的回答语言答（没设就跟界面语言；文字表 `Prompt.Desk.AnswerIn.<语言>`，没有这一行就不加；
	 * 提示只有中文一份，用户定补充 4 丙）
	 */
	XWCORE_API FString AnswerLanguageLine();
	/** 设置里「大模型说话用」（L9a-15 设置 3b 乙）：zh-Hans / ja；空 = 跟界面语言（XWText::GetLanguage）。外壳点「应用」时设 */
	XWCORE_API void SetAnswerLanguage(const FString& Language);
	/** 工具的说明（写文书的工具 `write` 用） */
	XWCORE_API FString GetToolDescription();

	/**
	 * 照格式规整一个回答值（各模型写法不一时的通用一层，不按模型打补丁）：一个值当一项的列表、只有一项的列表当那个值、
	 * 数字写成字符串的当数字、数字当字符串、字段名大小写与符号不同（`Q1`、`q_1`、纯数字 `1`）认作同一个；
	 * 规整不了、越出范围、个数不对的写进 `OutErrors`（文字表 `Prompt.Fix.*`），越界的项丢掉。全合格返回 true
	 */
	XWCORE_API bool Conform(const FJsonObject& Schema, TSharedPtr<FJsonValue>& Value, const FString& Field, TArray<FString>& OutErrors);
}
