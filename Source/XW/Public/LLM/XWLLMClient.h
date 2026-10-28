// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonValue.h"

/**
 * ============================================================================
 * 大模型接入底座（AI 第 g1 步，2026-10-05）
 * ============================================================================
 *
 * | 项 | 定案 |
 * | --- | --- |
 * | 接口 | OpenAI 兼容：POST `{地址}/chat/completions`，`Authorization: Bearer <密钥>`（用户定：智谱为主） |
 * | 配置 | `Content/XW/Data/LLM.csv`（地址、模型、超时秒、最多并发）；采样参数不设，用平台默认值 |
 * | 密钥 | 先看环境变量 `XW_LLM_API_KEY`，没有再读 `Saved/XW/LLM.ini` 里的一行 `ApiKey=…`；**不写进任何日志** |
 * | 模块 | 放 `XW`：网络要 HTTP 模块，`XWCore` 不依赖 `Engine` |
 * | 并发 | 同时在路上的请求不超过「最多并发」，多出来的排队 |
 * | 回调 | 在游戏线程；成功失败都回调一次（超时、连不上、HTTP 不是 200、回复解析不了都算失败） |
 * | 两种后端（第一版落地 L8b-1，用户定 N8 乙） | 联网（`Endpoint` / `Model`，要密钥）与本地（`LocalEndpoint` / `LocalModel`，本机 Ollama / llama.cpp 的 OpenAI 兼容口，不要密钥）各一条队；调用方说想走哪边，一边排队到 `OverflowQueue` 而另一边更空就挪过去；联网没配密钥、或连不上（没有回复）就交给本地（本地也连不上就失败，调用方落规则兜底） |
 * | 插队 | 职责决策（城主、王）`bUrgent` 排到这条队的最前面 |
 * | 嵌入向量 | `Embed`：本地口 `/embeddings`（`EmbedModel`），给角色档案算相关（L8b-6，用户定 4 乙） |
 * ============================================================================
 */

/** 走哪种模型（L8b-1） */
enum class EXWModelBackend : uint8 { Online = 0, Local, Num };

/** 用哪边（L8b-8，玩家设置）：两边都用（默认）/ 只用联网 / 只用本地 */
enum class EXWModelUse : uint8 { Both = 0, OnlineOnly, LocalOnly, Num };

/** 玩家设置里关于大模型的几项（L8b-8；存在 `UXWGameUserSettings`，进关卡、点「应用」时交给这里） */
struct FXWLLMUserOptions
{
	EXWModelUse Use = EXWModelUse::Both;
	/** 没有本地模型时，本该交本地的（个人目标、差事做法、奏章、对话）改走联网；默认不（交给规则兜底，用户定） */
	bool bLocalToOnline = false;
	/** 地址（空 = 照 `LLM.csv`） */
	FString OnlineEndpoint;
	FString LocalEndpoint;
};

/** `LLM.csv` 读出来的设置 */
struct FXWLLMConfig
{
	FString Endpoint;
	FString Model;
	float TimeoutSeconds = 60.0f;
	int32 MaxConcurrent = 10;
	/** 每回合全世界最多发几个请求（一个文明一个）的硬上限；实际按等待预算算（g6a） */
	int32 RequestsPerTurn = 8;
	/** 一回合最多等多久（秒）：请求数 = 预算 × 并发 ÷ 平均每次秒数；到了预算还没回来的交给规则（g6a，用户 2026-10-06 定 30） */
	float WaitBudgetSeconds = 30.0f;
	/** 还没实测过时按每次多少秒估 */
	float EstimatedSeconds = 6.0f;
	/** 一个请求里最多问几个战场的战术（g6a） */
	int32 BattlesPerRequest = 3;
	/** 精英（g6b）：一直闲着时离上次问满几回合再问 */
	int32 EliteIdlePeriod = 10;
	/** 一个请求里最多问几个精英 */
	int32 ElitesPerRequest = 4;
	/** 一个文明一回合最多问几段剧情（玩家介入 A-3i；多出来的结算时替选第一项） */
	int32 StoriesPerRequest = 2;
	/** 一个请求里最多带几个城主：只算这回合真有题目的城，最久没问过的城先 */
	int32 GovernorsPerRequest = 10;
	/** 决策表「隔回合问」的那几项：同一座城隔几回合问一次 */
	int32 GovernorInterval = 3;
	/** 一个请求最多几个决策点（王那一段不拆）；超出的拆进同一文明的下一个请求（2026-10-07：大请求更容易被服务器回空） */
	int32 QuestionsPerRequest = 5;
	/** 一个文明一回合最多拆成几个请求 */
	int32 RequestsPerCiv = 3;
	/** 服务器回空（没调用工具、正文也取不到答案）时，预算里还够等就重问一次（2026-10-07） */
	bool bRetryEmpty = true;
	/** 外交定期：文明 i 在 (回合 + i) % 这个数 == 0 时问一次 */
	int32 DiplomacyPeriod = 10;
	/** 上回合以来牵涉本国的这些事 → 问王的外交（事件种类的中文名） */
	TArray<FString> DiplomacyEvents;
	/** 上回合以来这座城的这些事 → 问城主的排产（即使队列没空） */
	TArray<FString> CityEvents;
	/** 王的方针（g5d）定期问：文明 i 在 (回合 + i) % 这个数 == 「方针错开回合」时问 */
	int32 DirectionPeriod = 20;
	int32 DirectionOffset = 5;
	/** 本地模型（L8b-1）：OpenAI 兼容口（Ollama 是 http://localhost:11434/v1）、模型名、同时几个、超时；地址空 = 没有本地模型 */
	FString LocalEndpoint;
	FString LocalModel;
	int32 LocalMaxConcurrent = 1;
	float LocalTimeoutSeconds = 120.0f;
	/** 嵌入模型（L8b-6）：走本地口；空 = 不算向量 */
	FString EmbedModel;
	/** 一边排队到这么多、另一边更空就挪过去（N8 乙） */
	int32 OverflowQueue = 4;
	/** 读表时有没有出错（出错就不发请求） */
	bool bValid = false;
};

/** 回复里的一次工具调用 */
struct FXWLLMToolCall
{
	FString Id;
	FString Name;
	/** 参数：模型给的 JSON 字符串，原样 */
	FString Arguments;
};

/** 一次调用的结果 */
struct FXWLLMReply
{
	bool bOk = false;
	/** 失败原因（中文）；成功时空 */
	FString Error;
	int32 HttpCode = 0;
	FString Content;
	/** 思考内容（有的模型在 `reasoning_content` 里给） */
	FString Reasoning;
	TArray<FXWLLMToolCall> ToolCalls;
	FString FinishReason;
	/** 200 时的原始回复体（排查用） */
	FString RawBody;
	int32 PromptTokens = 0;
	int32 CompletionTokens = 0;
	/** 实际走的是哪边（挪过、退过的照实写） */
	EXWModelBackend Backend = EXWModelBackend::Online;
	/** 从真正发出到收完 */
	double Seconds = 0.0;
	/** 在队列里等了多久 */
	double QueuedSeconds = 0.0;
};

namespace XWLLM
{
	/** 当前设置（第一次用时读表，`XW.Data.Reload` 重读） */
	const FXWLLMConfig& GetConfig();

	/** 找密钥：空串表示没配置。`OutWhere` 写来源（环境变量名 `XW_LLM_API_KEY` 或文件路径），不含密钥本身 */
	FString FindApiKey(FString& OutWhere);
	/** `FindApiKey` 给的来源是不是环境变量 */
	bool IsEnvKeySource(const FString& Where);

	/** `Saved/XW/LLM.ini` 的绝对路径 */
	FString GetKeyFilePath();

	/**
	 * 把密钥写进 `LLM.ini`（玩家介入 E-8a，设置面板「保存密钥」）：只改 `ApiKey=` 那一行（没有就加一行，多出来的同名行清空），
	 * 别的行原样留着。密钥本身不进日志、不回显。@return 不成功的原因；空 = 成了
	 */
	FString SaveApiKey(const FString& Key);

	/** 一条消息 `{"role": …, "content": …}` */
	TSharedPtr<FJsonValue> MakeMessage(const FString& Role, const FString& Content);

	/**
	 * 一个函数工具 `{"type": "function", "function": {"name", "description", "parameters"}}`；
	 * `Parameters` 是 JSON Schema 对象
	 */
	TSharedPtr<FJsonValue> MakeTool(const FString& Name, const FString& Description, const TSharedRef<FJsonObject>& Parameters);

	/**
	 * 发一次对话。`Tools` 空就不带 `tools`。回调在游戏线程，成功失败都回一次；
	 * 设置有错或没密钥时不发请求，当场回调失败
	 */
	void SendChat(const TArray<TSharedPtr<FJsonValue>>& Messages, const TArray<TSharedPtr<FJsonValue>>& Tools, TFunction<void(const FXWLLMReply&)> OnDone);

	/** 同上，说想走哪边、插不插队（L8b-1）；排队长了、联网不通时会挪到另一边（回复里 `Backend` 写实际走的） */
	void SendChatVia(EXWModelBackend Preferred, bool bUrgent, const TArray<TSharedPtr<FJsonValue>>& Messages, const TArray<TSharedPtr<FJsonValue>>& Tools, TFunction<void(const FXWLLMReply&)> OnDone);

	/** 这边能不能用：联网要设置没错、有密钥；本地要配了地址 */
	bool IsBackendAvailable(EXWModelBackend Backend);

	/** 嵌入向量（L8b-6）：一次算几段话，回调里按顺序给向量；没配嵌入模型、连不上都回 bOk = false */
	void Embed(const TArray<FString>& Texts, TFunction<void(bool bOk, const TArray<TArray<float>>& Vectors)> OnDone);

	/**
	 * 取工具 `ToolName` 的参数（JSON 字符串）。模型没调用工具、而是把 JSON 写进正文（常包着 ```json 代码块）时，
	 * 从正文里取第一个 `{` 到最后一个 `}`，能解析、且含 `RequiredField` 才算。都取不到时返回空串
	 */
	FString FindToolArguments(const FXWLLMReply& Reply, const FString& ToolName, const FString& RequiredField);

	/** 大模型开没开（AI 第 g2 步）：默认关，不进存档，每次开游戏都是关的；`XW.LLM.On 1/0` 切换。长跑和场景永远只走规则 */
	bool IsEnabled();
	void SetEnabled(bool bEnabled);

	/** 玩家设置（L8b-8）：当场生效（地址换了的，排着的照旧发到新地址） */
	void SetUserOptions(const FXWLLMUserOptions& Options);
	const FXWLLMUserOptions& GetUserOptions();

	/** 正在路上的请求数（两边合计） */
	int32 NumInFlight();

	/** 排队等发的请求数（两边合计） */
	int32 NumQueued();

	/** 一边的（L8b-1） */
	int32 NumInFlightOf(EXWModelBackend Backend);
	int32 NumQueuedOf(EXWModelBackend Backend);
}
