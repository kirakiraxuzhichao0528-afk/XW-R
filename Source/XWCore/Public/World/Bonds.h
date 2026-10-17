// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FPerson;

/**
 * ============================================================================
 * 人际：情感与身份怎么来、怎么变（重做落地 1b，2026-10-17 用户定）
 * ============================================================================
 *
 * 关系网络（`World/Network.h`）只存、只查；改关系的规则在这里，写入一律走 `XWNetwork` 的入口。
 * 设计与数值见 `DevDocs/2-Systems/BASE/人际.md`。
 *
 * 【五条来源】
 *   ① 事件（照 OCC：一件事对我是好是坏、是谁造成的）：`RelationEvents.csv`。听世界事件（`XWEvents::Note`）和死亡通知（`NoteDeath`）。
 *   ② 相处：同城住一年，按型间关系的合拍度（`TypeRelations.csv`，用户定 2 乙：互补的更合得来）涨好感或厌恶，最高到 60。
 *   ③ 社会规则：前提 + 修正，不存进关系，读的时候现算（`SocialRules.csv`，`GetEffective`；借 TDRS / Neighborly）。
 *   ④ 传递：我的挚友、恋人因为一件事怨恨或感恩某人，我对那人跟着厌恶或有好感（只传一层）。
 *   ⑤ 淡忘：每年往 0 回落（`RelationKinds.csv` 的 DecayPerYear）。
 *   身份：每年按 `BondRules.csv` 的线设上、撤掉（撤销线更低，有惯性）；血仇由事件当场设上。
 *
 * 【性格】三个系数（0.8 ~ 1.25）：记仇（Fi）、合群（外倾四维比内倾四维高多少）、念旧情（Fe）。
 * 【确定性】不掷随机；每年结算按排好序的主体走，读档前后一样。
 * ============================================================================
 */

/** 人际的数值（`Params.csv` 的 Bonds 段） */
struct FBondsParams
{
	float TogetherPerYear = 6.0f;
	/** 合拍度为正时，相处每年再加的信任（× 合拍度 × 合群系数） */
	float TogetherTrustPerYear = 2.0f;
	float TogetherCap = 60.0f;
	float LoveNeedAffection = 60.0f;
	float LoveNeedAffinity = 0.3f;
	float LovePerYear = 5.0f;
	float SpreadShare = 0.3f;
	float MournAffection = 50.0f;
	float TraitBase = 0.8f;
	float TraitSpan = 0.45f;
	/** 「并肩作战」「在场的人」认几格以内 */
	int32 ComradeRadius = 3;
};

namespace XWBonds
{
	/** 我（MyType）对对方的型间关系 Id（`TypeRelations.csv`）；任一方还没定类型 = None */
	XWCORE_API FName GetTypeRelation(FName MyType, FName OtherType);
	/** 合拍度 -1 ~ 1（`TypeRelationKinds.csv`）；没有 = 0 */
	XWCORE_API float GetTypeAffinity(FName MyType, FName OtherType);

	/** 性格系数（0.8 ~ 1.25）：记仇、合群、念旧情 */
	XWCORE_API float GetGrudge(const FPerson& Person);
	XWCORE_API float GetSociability(const FPerson& Person);
	XWCORE_API float GetWarmth(const FPerson& Person);

	/** 存下的值 + 社会规则的修正，夹在 0 ~ 100（1e 的读方都走它） */
	XWCORE_API float GetEffective(const FXWWorld& World, FPersonHandle Subject, FName Kind, FPersonHandle Target);

	/** 两人之间：型间关系、合拍度、生效的社会规则（开发命令 `XW.Net.Rules`） */
	XWCORE_API void DescribePair(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target, TArray<FString>& OutLines);

	/** 每年一次（`FXWWorld` 在衰老之后调；不是年头什么都不做）：相处 → 爱慕 → 淡忘 → 身份 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 全世界的关系概况（长跑诊断 `XW.Sim.NetworkProbe`；不进基线比对） */
	XWCORE_API void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines);
}
