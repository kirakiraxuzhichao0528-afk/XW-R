// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "World/Rules.h"

class FXWWorld;

/**
 * ============================================================================
 * 给大模型出题、读答案（AI 第 g5b 步，2026-10-06）
 * ============================================================================
 *
 * 纯逻辑，不联网：一个文明一个请求（系统提示 + 用户消息 + 带编号的候选），回答读回来变成 g5a 的答案（`FRuleSkip::Answers`）。
 * 发请求在 `XW` 模块（`XWLLM`）。
 *
 * | 项 | 定案 |
 * | --- | --- |
 * | 系统提示 | `AI/Prompt_System.md` 模板：世界观（`AI/Prompt_World.md`）、主神和呓语（`AI/Gods.csv`）、回答规矩 |
 * | 用户消息 | Markdown：本国局面摘要 → 每个要问的人（人设 + 每个决策点的候选编号） |
 * | 问哪些 | 调度（`XW` 的 `FXWModelTurn`）：交战战术（g6a）、闲下来的精英（g6b）、等大模型选的剧情（A-3i）。王与城主的决策点第一版落地 L8b-9 删了，王的事改由决策框架问（`XWModelDesk`，用户定 3 甲） |
 * | 回答 | 只有一个工具 `issue_orders`：每个人一条「谁、心理活动、各决策点（编号、理由）」（g5c 补：心理活动按人写一段）；编号对不上的丢掉并记下 |
 * | 人设 | 名字、性别、年龄、序列、信奉；性格先给由四根轴推出的四个字母（临时，人格模拟等用户按荣格八维重定） |
 * | 剧情（玩家介入 A-3i） | 上回合发生、等大模型选的剧情由主角色本人答（称呼「剧情·人名」）：摘要、各页文字，候选是整条路线（沿跳页展开的每次抉择的组合） |
 * ============================================================================
 */

/** 一个候选（g5b） */
struct FModelCandidate
{
	/** 部件种类：整条指令，或战术 / 精英 / 剧情的一个部件 */
	enum class EPart : uint8
	{
		Whole,
		/** 交战的姿态（g6a，`PartId` = 姿态 Id） */
		Tactic,
		/** 交战的集火目标（g6a，`PartPerson`） */
		Focus,
		/** 精英能选的一件事（g6b，`PartElite`，`PartPerson` = 精英） */
		Elite,
		/** 剧情的一条路线（玩家介入 A-3i，`PartStory` = 剧情 Id，`PartPath` = 每次抉择选第几项） */
		StoryRoute
	};

	/** 编号（一个请求里唯一：A1、A2……） */
	FString Id;
	/** 谁（「领头·人名」「精英·人名」「剧情·人名」） */
	FString Who;
	FString Decision;
	EPart Part = EPart::Whole;
	/** 整条：完整指令；部件：拼指令的模板（下令人、城、项目、对象国） */
	FXWCommand Command;
	FName PartId;
	FPersonHandle PartPerson;
	FEliteOption PartElite;
	FString PartStory;
	TArray<int32> PartPath;
	/** 给大模型看的一行（不含编号） */
	FString Text;
};

/** 一个战场（交战区域）上本国要不要问战术（g6a） */
struct FModelBattleAsk
{
	/** 交战区域下标（这回合的 `FXWWorld::BattleZones`） */
	int32 Zone = INDEX_NONE;
	/** 领头的：本国在场神性上限最高的人，由他回答 */
	FPersonHandle Leader;
	/** 本国在场站着的人 */
	TArray<FPersonHandle> Members;
	/** 在场的人和城、各自倒没倒下（排好序拼成一串）：和上次问的一样就沿用上次的意图 */
	FString Signature;
};

/** 一个文明一次的请求 */
struct FModelRequest
{
	FCivilizationHandle Civ;
	int32 Turn = 0;
	FString System;
	FString User;
	TArray<FModelCandidate> Candidates;
	/** 问了哪些：「谁|决策点」→ 答案键（`XWRules::ModelAnswerKey`） */
	TMap<FString, FString> Questions;
	/** 别名 → 称呼：大模型常把 who 写成人名或城名（2026-10-06 实测），读答案时按决策点认回称呼 */
	TMap<FString, TArray<FString>> WhoAliases;
	/** 问了哪些战场（g6a）：答案键 → 这个战场（回来后由调度换成 `FBattleIntent`） */
	TMap<FString, FModelBattleAsk> Battles;
	/** 问了哪些精英（g6b）：答案键 → 精英 */
	TMap<FString, FPersonHandle> Elites;
	/** 问了哪些剧情（A-3i）：答案键 → 剧情 Id */
	TMap<FString, FString> Stories;
	/** 称呼 → 是哪个人（g6c：答完把记忆写到这个人身上） */
	TMap<FString, FPersonHandle> WhoPerson;
};

/** 读回来的一条回答（打印、写日志用） */
struct FModelParsedAnswer
{
	FString Who;
	FString Decision;
	TArray<FString> Choices;
	FString Reason;
	FString Monologue;
	/** 取出来要下的令 */
	TArray<FXWCommand> Commands;
	/** 战术意图（g6a；不是战术答案时为空） */
	FName Tactic;
	FPersonHandle Focus;
	/** 不是令的那种答案写成一句（精英要做的事，g6b；剧情的路线，A-3i） */
	FString Action;
	/** 是剧情的路线（不是精英的事） */
	bool bStory = false;
};

namespace XWModelPrompt
{
	/**
	 * 组一个文明的请求：交战（g6a）、精英（g6b）、`Stories` 是等大模型选的剧情 Id（A-3i）。
	 * 没候选的不问；什么都没得问时 `Questions` 是空的
	 */
	XWCORE_API FModelRequest Build(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FModelBattleAsk>& Battles = {}, const TArray<FPersonHandle>& Elites = {},
		int32 MaxQuestions = MAX_int32, const TArray<FString>& Stories = {});

	/** 本国有人在里面、又有敌人的交战区域（g6a；按区域顺序） */
	XWCORE_API void FindBattles(const FXWWorld& World, FCivilizationHandle Civ, TArray<FModelBattleAsk>& Out);

	/**
	 * 答完记下来（g6c，编年史重构 C3）：按称呼找到人，他这回合每个决策点选的合成一句，连同理由、心理活动截短后
	 * 记进 `FXWWorld::ModelMemory`，每人留最近几条；顺手清掉已经不在的人
	 */
	XWCORE_API void Remember(FXWWorld& World, const FModelRequest& Request, const TArray<FModelParsedAnswer>& Parsed,
		TArray<TPair<FPersonHandle, FModelMemory>>* OutWrites = nullptr);

	/** 把几条记忆写进 `FXWWorld::ModelMemory`：每人只留最近几条，再清掉已经不在的人（`Remember` 和 g7 重放共用） */
	XWCORE_API void ApplyMemory(FXWWorld& World, const TArray<TPair<FPersonHandle, FModelMemory>>& Writes);

	/** 回答工具的名字、说明、参数（JSON Schema） */
	XWCORE_API const TCHAR* GetToolName();
	XWCORE_API FString GetToolDescription();
	XWCORE_API TSharedRef<FJsonObject> GetToolParameters();

	/**
	 * 读回答：工具参数（JSON 字符串）→ 答案放进 `OutAnswers.Answers`；`OutParsed` 逐条记下（打印用）；
	 * 对不上的（没问过的人或决策点、不存在的编号、一种部件选了不止一个）记进 `OutIssues`
	 */
	XWCORE_API void Parse(const FXWWorld& World, const FModelRequest& Request, const FString& ArgumentsJson,
		FRuleSkip& OutAnswers, TArray<FModelParsedAnswer>& OutParsed, TArray<FString>& OutIssues);
}
