// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Dom/JsonObject.h"

class FXWWorld;

/**
 * ============================================================================
 * 大模型在决策框架上挑（第一版落地 L8b-2，2026-10-28 用户定 2 丙、3 甲；方案 Plans/方案草稿/L8b-大模型.md 第七节）
 * ============================================================================
 *
 * 规则兜底的决策点（`AI/Options.csv` 的 `AskModel = Yes`）都有一张候选清单；大模型就在**同一张清单**里挑：
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 问谁 | 别国的王：`King.*` 六种决策点合成一个请求（联网、插队）；本国以外各国的成年人：个人目标 `Person.Goal`（本地，年头前一回合问，一个请求最多 `PeoplePerAsk` 人） |
 * | 什么时候问 | 玩家这一回合开始时提前问「下一次规则兜底」要用的（`TurnFor` = 现在 + 1）；回来的答案记成候选键 |
 * | 每个决策点给什么 | 按档、权排好的前 `CandidatesShown` 个候选：编号、做法、对象、一句说明、档与权、各条考量的分 |
 * | 回什么 | 每题挑几个编号（外交态度一国一个、下敕令按先后几个、别的一个）+ 一句心声 |
 * | 怎么用 | 规则跑之前放进 `FRuleSkip::Picks`；决策框架先照它挑（对不上这回合候选的跳过，都对不上照双效用抽），挑中的照规则兜底的路下令 |
 * | 提示的句子 | 文字表 `Prompt.csv`（中文；日文版也用中文提示、要求用日文答，用户定 4 丙） |
 * ============================================================================
 */

/** 一题：一个决策点 */
struct FDeskQuestion
{
	FName Decision;
	/** 第几个编号对应哪个候选（`XWAIUtility::CandidateKey`），从 1 数 */
	TArray<FString> Keys;
	/** 能挑几个（0 = 不限，按先后） */
	int32 MaxPicks = 1;
};

/** 一个请求：给一个人（王）或几个人（个人目标） */
struct FDeskAsk
{
	/** 一题一个人；王的几题都是他 */
	TArray<FPersonHandle> Actors;
	TArray<FDeskQuestion> Questions;
	int32 TurnFor = 0;
	/** 本地模型（个人行动）还是联网（职责决策） */
	bool bLocal = false;
	FString System;
	FString User;
};

/** 回来的答案：键 = `XWRules::ModelPickKey`，值 = 候选键按先后 */
struct FDeskAnswer
{
	TMap<FString, TArray<FString>> Picks;
	FString Thought;
};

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

	/** 别国的王这一题：`King.*` 里有两个以上候选的决策点；没有可问的返回 false */
	/**
	 * 角色档案挑哪几条（L8b-6）：按「这次问的是什么」（各用处的角色说明，键 `Prompt.Desk.KingRole` 这类）的嵌入向量算相关。
	 * 向量由调度算好填进来（不进存档，只是提示的缓存）；还没有的那一处只看重要与最近
	 */
	XWCORE_API void SetQueryVector(FName RoleKey, const TArray<float>& Vector);
	/** 还没有向量的用处与它的文字 */
	XWCORE_API void GetMissingQueries(TArray<FName>& OutKeys, TArray<FString>& OutTexts);
	XWCORE_API bool BuildKing(const FXWWorld& World, FPersonHandle King, int32 TurnFor, FDeskAsk& Out);
	/** 个人目标：这几个人各一题（候选少于两个的跳过）；一个都没有返回 false */
	XWCORE_API bool BuildGoals(const FXWWorld& World, const TArray<FPersonHandle>& People, int32 TurnFor, FDeskAsk& Out);
	/** 办敕令挑做法（L8b-3）：这几个承办人各一题 */
	XWCORE_API bool BuildMethods(const FXWWorld& World, const TArray<FPersonHandle>& Leaders, int32 TurnFor, FDeskAsk& Out);
	/**
	 * 别国剧情的抉择（2026-10-29，用户定 3 甲）：这几段等大模型选的剧情各一题，由主角色本人答（本地模型），
	 * 候选是整条路线（`XWStoryEngine::ListRoutes`，至多 `MaxStoryRoutes` 条，不到两条不问）；一个都没有返回 false
	 */
	XWCORE_API bool BuildStories(const FXWWorld& World, const TArray<FString>& StoryIds, int32 TurnFor, FDeskAsk& Out);
	/** 答案键是不是剧情的：是就取出剧情 Id 与路线（答案值是路线写成的「1.2.1」） */
	XWCORE_API bool ParseStoryPick(const FString& PickKey, const TArray<FString>& Values, FString& OutId, TArray<int32>& OutPath);

	/** 工具（`pick`）的名字、说明与参数 */
	/**
	 * 系统提示的尾巴：现在的语言不是中文时要模型用那种语言答（文字表 `Prompt.Desk.AnswerIn.<语言>`，没有这一行就不加；
	 * 提示只有中文一份，用户定补充 4 丙）。旧的一文明一请求也用它
	 */
	XWCORE_API FString AnswerLanguageLine();
	XWCORE_API const TCHAR* GetToolName();
	XWCORE_API FString GetToolDescription();
	/**
	 * 这一次请求的回答格式（L8b 手工测后标准化）：`thought` 加每题一个字段 `q1`、`q2`……，是选项编号的列表，
	 * 编号范围（1 ~ 候选数）与挑几个（至少 1，限挑的写上限）写进格式。本地照它约束生成，联网当工具参数、回来照它校验
	 */
	XWCORE_API TSharedRef<FJsonObject> GetToolParameters(const FDeskAsk& Ask);

	/**
	 * 照格式规整一个回答值（各模型写法不一时的通用一层，不按模型打补丁）：一个值当一项的列表、只有一项的列表当那个值、
	 * 数字写成字符串的当数字、数字当字符串、字段名大小写与符号不同（`Q1`、`q_1`、纯数字 `1`）认作同一个；
	 * 规整不了、越出范围、个数不对的写进 `OutErrors`（给模型看的话，文字表 `Prompt.Fix.*`），越界的项丢掉。全合格返回 true
	 */
	XWCORE_API bool Conform(const FJsonObject& Schema, TSharedPtr<FJsonValue>& Value, const FString& Field, TArray<FString>& OutErrors);
	/** 发回去让模型改的一句话（列出不合格的地方） */
	XWCORE_API FString GetFixMessage(const TArray<FString>& Errors);

	/** 读回答（工具参数的 JSON，先照 `GetToolParameters(Ask)` 规整）；越界的编号丢掉，不合格式的地方写进 `OutErrors`。一题都没读到返回 false */
	XWCORE_API bool Parse(const FDeskAsk& Ask, const FString& ArgumentsJson, FDeskAnswer& Out, TArray<FString>& OutErrors);
}
