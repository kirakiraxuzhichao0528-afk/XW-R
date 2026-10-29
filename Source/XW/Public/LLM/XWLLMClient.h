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
 * | 只有联网（2026-10-29 用户定） | 本地模型去掉了（6 GB 显存的开发机上慢、常超时，还和游戏抢显卡）；没密钥、连不上一律失败，调用方落规则兜底 |
 * | 插队 | 王的决策 `bUrgent` 排到队的最前面 |
 * ============================================================================
 */

/** 玩家设置里关于大模型的几项（L8b-8；存在 `UXWGameUserSettings`，进关卡、点「应用」时交给这里） */
struct FXWLLMUserOptions
{
	/** 地址（空 = 照 `LLM.csv`） */
	FString Endpoint;
};

/** `LLM.csv` 读出来的设置 */
struct FXWLLMConfig
{
	FString Endpoint;
	FString Model;
	float TimeoutSeconds = 60.0f;
	int32 MaxConcurrent = 10;
	/** 玩家点下一回合时最多等还在路上的回答多久（秒）；到了还没回来的交给规则兜底（g6a，用户 2026-10-06 定 30） */
	float WaitBudgetSeconds = 30.0f;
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
	 * 发一次对话。`Tools` 空就不带 `tools`；`bUrgent` 排到队的最前面。回调在游戏线程，成功失败都回一次；
	 * 设置有错或没密钥时不发请求，当场回调失败
	 */
	void SendChat(const TArray<TSharedPtr<FJsonValue>>& Messages, const TArray<TSharedPtr<FJsonValue>>& Tools, TFunction<void(const FXWLLMReply&)> OnDone, bool bUrgent = false);

	/** 能不能用：设置没错、有地址、有密钥 */
	bool IsAvailable();

	/**
	 * 取工具 `ToolName` 的参数（JSON 字符串）。模型没调用工具、而是把 JSON 写进正文（常包着 ```json 代码块）时，
	 * 从正文里取第一个 `{` 到最后一个 `}`，能解析、且含 `RequiredField`（空 = 不查，交给调用方的规整层）才算。都取不到时返回空串
	 */
	FString FindToolArguments(const FXWLLMReply& Reply, const FString& ToolName, const FString& RequiredField);

	/** 大模型开没开（AI 第 g2 步）：默认关，不进存档，每次开游戏都是关的；`XW.LLM.On 1/0` 切换。长跑和场景永远只走规则 */
	bool IsEnabled();
	void SetEnabled(bool bEnabled);

	/** 玩家设置（L8b-8）：当场生效（地址换了的，排着的照旧发到新地址） */
	void SetUserOptions(const FXWLLMUserOptions& Options);
	const FXWLLMUserOptions& GetUserOptions();

	/** 正在路上的请求数 */
	int32 NumInFlight();

	/** 排队等发的请求数 */
	int32 NumQueued();
}
