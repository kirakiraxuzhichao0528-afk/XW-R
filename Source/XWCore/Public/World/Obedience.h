// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
enum class ECommandVerb : uint8;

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
	/** 讨价还价（1e-3b）：报酬每补 1 点服从度要几点神性 */
	float RewardDivinityPerPoint;
	/** 同伴一起去，危险度减掉这个比例 */
	float CompanionDangerShare;
	/** 同伴：对他的好感到这个、或是恋人 / 挚友 / 朋友 */
	float CompanionAffection;
	/** 人情、承诺各补几点 */
	float FavorCovers;
	float PromiseCovers;
};

/** 讨价还价的条件（`BargainTerms.csv` 一行一种，排序看性格） */
enum class EBargainTerm : uint8
{
	Reward = 0,   // 报酬：神性，犹格国库出
	Companion,    // 同伴：他在乎的人一起去，危险度降
	Favor,        // 人情：代行者欠他一次（关系网络计数 FavorOwed）
	Promise,      // 承诺：事后让他回城休养（关系网络计数 PromiseRest）
	Num
};

XWCORE_API const TCHAR* GetBargainTermId(EBargainTerm Term);

struct FBargainTerm
{
	EBargainTerm Kind = EBargainTerm::Num;
	/** 补了几点服从度 */
	float Covers = 0.0f;
	/** 报酬要的神性 */
	float Divinity = 0.0f;
	/** 同伴是谁 */
	FPersonHandle Companion;

	friend FArchive& operator<<(FArchive& Ar, FBargainTerm& T)
	{
		uint8 Kind = (uint8)T.Kind;
		Ar << Kind << T.Covers << T.Divinity << T.Companion;
		T.Kind = (EBargainTerm)Kind;
		return Ar;
	}
};

/** 待答复的条件：这一回合内有效（`FXWWorld::PendingBargains`，进存档） */
struct FPendingBargain
{
	int32 Turn = 0;
	/** 原指令（`XWCommand::ToJson`） */
	FString Command;
	TArray<FBargainTerm> Terms;
	/** 他开条件的那句话 */
	FString Text;

	friend FArchive& operator<<(FArchive& Ar, FPendingBargain& B)
	{
		Ar << B.Turn << B.Command << B.Terms << B.Text;
		return Ar;
	}
};

enum class EObedience : uint8
{
	Obey = 0,
	Bargain,   // 讨价还价：开条件，等玩家「答复条件」（1e-3b）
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

	/**
	 * 讨价还价（1e-3b，照外交「估价与还价」）：差 ObeyLine − 服从度，按性格排好的条件依次补，补够了返回 true 与开价那句话；
	 * 补不够（国库不够、没有同伴可带）返回 false，按拖延处理
	 */
	XWCORE_API bool MakeBargain(const FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict, TArray<FBargainTerm>& OutTerms, FString& OutText);

	/** 条件付得起吗（报酬的神性够不够） */
	XWCORE_API bool CanPay(const FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms);

	/** 答应了：付出（神性）或记下（人情、承诺、同伴同行的计数，都在关系网络） */
	XWCORE_API void ApplyTerms(FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms);
}
