// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"

class FXWWorld;

/**
 * ============================================================================
 * 听令（重做落地 1e-3，Q-071；卡片 AGENT.Obedience）
 * ============================================================================
 *
 * 玩家给犹格文明的人（主角除外）下「大事」指令时，他听不听：
 *
 *   服从度 =（对这国的头的忠诚 × 权重 + 对主角的信任 × 权重 + 对犹格的信仰度 × 权重）× 性格「顺从」− 这种指令的危险度
 *   ≥ ObeyLine 照做 · ≥ BargainLine 讨价还价（1e-3b 之前按拖延）· ≥ DelayLine 拖延 · 更低拒绝
 *
 * 数据全从关系网络来（`C0-13`）；危险度在 `Obedience.csv`，不在表里的指令不管。
 * 指令层 `XWCommand::Issue` 在检查通过后、执行前问 `Judge`。
 * ============================================================================
 */

/** 听令的数值（`Params.csv` 的 Obedience 段） */
struct FObedienceParams
{
	float LoyaltyWeight;
	float TrustWeight;
	float FaithWeight;
	float ObeyLine;
	float BargainLine;
	float DelayLine;
	/** 拖延、拒绝时主角对他的信任降多少 */
	float TrustLossOnDelay;
	float TrustLossOnRefuse;
};

enum class EObedience : uint8
{
	Obey = 0,
	Bargain,   // 1e-3b 之前按拖延处理
	Delay,
	Refuse,
};

/** 一次判定的结果 */
struct FObedienceVerdict
{
	EObedience Answer = EObedience::Obey;
	/** 服从度（已减危险度） */
	float Score = 0.0f;
	float Danger = 0.0f;
	/** 理由的 Id：Disloyal / Distrust / NoFaith / TooDangerous */
	FName Reason;
	/** 给人看的一句话（文字表 Obedience.*） */
	FString Text;
};

namespace XWObedience
{
	/** 这种指令的危险度；不在 `Obedience.csv` 里的返回负数（不管） */
	XWCORE_API float GetDanger(ECommandVerb Verb);

	/** 他听不听这道指令（只读） */
	XWCORE_API FObedienceVerdict Judge(const FXWWorld& World, FPersonHandle Actor, ECommandVerb Verb);

	/** 没照做的后果：主角对他的信任下降（事由 Disobeyed） */
	XWCORE_API void NoteDisobeyed(FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict);
}
