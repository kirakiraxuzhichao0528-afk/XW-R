// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 对话与说服（第一版落地 L8b-5，Q-075；方案 Plans/方案草稿/L8b-大模型.md 第七节）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 怎么开 | 主角下敕令「召见」：对象 + People 至多 `MaxGuests - 1` 个（一共至多 4 人，用户定 3 甲，群聊）；一场一条文书线（文书的 Thread） |
 * | 玩家说 | 指令「说」`Speak`：对一个在场的人，挑意图（`DialogueIntents.csv`：劝、许诺、威胁、试探、安抚），可以补一句自己的话（命令的 Reason）；一场最多 `Rounds` 句 |
 * | 规则给范围 | 他对王的 恩 − 恨 + 倾向（表里写哪一项）× `TendencyWeight` 算出一档（好 ≥ `GoodLine`、坏 ≤ `BadLine`、别的中）；这一档的效果写进关系网络（他 → 王）。许诺的好、中两档记一笔人情 `FavorOwed` |
 * | 大模型演 | 开着大模型（`Speak` 的 bFlag）：等模型回「回答」`DialogueReply`（Amount 档、Reason 说出口的话与心声，用 `\n---\n` 隔开），模型挑的档只能在规则那一档上下一档以内（管住不管死）；没开或模型失败：当场照规则那一档、模板句 |
 * | 文书 | 每句一份文书（Thread = 对话 Id）：玩家那句、他的回答（说出口的话 + 心声） |
 * | 结束 | 这一回合结束时关掉；还在等回答的照规则那一档 |
 * ============================================================================
 */

struct FDialogueParams
{
	/** 一场至多几人（含主角，用户定 3 甲） */
	int32 MaxGuests = 4;
	/** 一场主角最多说几句 */
	int32 Rounds = 6;
	/** 恩 − 恨 + 倾向 × TendencyWeight 到这么多是好的一档、不到 BadLine 是坏的一档 */
	float GoodLine = 20.0f;
	float BadLine = -20.0f;
	float TendencyWeight = 0.4f;
	/** 关了的对话留最近几场 */
	int32 KeepClosed = 20;
};

struct FDialogueLine
{
	FPersonHandle Speaker;
	int32 Document = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FDialogueLine& L) { Ar << L.Speaker << L.Document; return Ar; }
};

struct FDialogue
{
	int32 Id = INDEX_NONE;
	FPersonHandle Host;
	TArray<FPersonHandle> Guests;
	TArray<FDialogueLine> Lines;
	int32 Turn = 0;
	int32 Spoken = 0;
	bool bOpen = true;
	/** 在等谁回答（玩家说了、开着大模型）；空 = 没在等 */
	FPersonHandle Waiting;
	FName WaitingIntent;
	/** 规则算的那一档（0 坏 · 1 中 · 2 好） */
	int32 RuleTier = 1;

	friend FArchive& operator<<(FArchive& Ar, FDialogue& D)
	{
		Ar << D.Id << D.Host << D.Guests << D.Lines << D.Turn << D.Spoken << D.bOpen << D.Waiting << D.WaitingIntent << D.RuleTier;
		return Ar;
	}
};

struct FWorldDialogues
{
	TArray<FDialogue> List;
	int32 NextId = 1;
};

enum class ETendency : uint8;

namespace XWDialogue
{
	/** 倾向怎么读：规则兜底（L5）登记它的八维倾向，对话（L3）不往上层调（C1-07）；没登记时一律 50 */
	using FTendencyReader = float (*)(const FXWWorld& World, FPersonHandle Person, ETendency Tendency);
	XWCORE_API void SetTendencyReader(FTendencyReader Reader);

	XWCORE_API const FDialogue* Find(const FXWWorld& World, int32 Id);
	// 保留：L9a 召见对话框用（打开时找主角开着的那一场）
	/** 主角现在开着的对话（最新的一场）；没有返回空 */
	XWCORE_API const FDialogue* FindOpenOf(const FXWWorld& World, FPersonHandle Host);
	/** 规则算的那一档（0 坏 · 1 中 · 2 好）：他对王的恩 − 恨 + 意图看的倾向 */
	XWCORE_API int32 GetRuleTier(const FXWWorld& World, FPersonHandle Guest, FPersonHandle Host, FName Intent);
	XWCORE_API bool IsIntent(FName Intent);

	/** 指令「说」「回答」的检查与执行（指令层调） */
	XWCORE_API FCommandResult CheckSpeak(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Speak(FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult CheckReply(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Reply(FXWWorld& World, const FXWCommand& C);

	/** 回合结束：关掉这回合开的对话，还在等回答的照规则那一档 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
