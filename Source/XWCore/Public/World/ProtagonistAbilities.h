// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 主角「门之钥」的能力（玩家介入 C-1，2026-10-10 用户定，设计见 `docs/基地/3-计划/玩法流程.md` 第 1 章「主角」）。
 *
 * 主角是犹格析出的特质「门之钥」活化而成；犹格是全知全能的时空之王，所以能力分知 · 时 · 门三类，开局全有，只靠代价限制：
 * 看的花冷却，动用时空的花响动，搬人的花主角的神性。表在 `Content/XW/Data/ProtagonistAbilities.csv`，数值占位。
 * 每个能力的效果在各自的子步骤（表里 Step 列）接上；这里只管表、主角是谁、冷却记账。
 */

/** 能力的类：知 · 时 · 门 */
enum class EAbilityDomain : uint8 { Know = 0, Time, Gate, Num };

/** 主动（下令用）· 被动（常驻）· 死亡时（复活） */
enum class EAbilityKind : uint8 { Active = 0, Passive, OnDeath, Num };

XWCORE_API const TCHAR* GetAbilityDomainName(EAbilityDomain Domain);
XWCORE_API const TCHAR* GetAbilityKindName(EAbilityKind Kind);

/** 表里的一行 */
struct FProtagonistAbilityDef
{
	FName Id;
	EAbilityDomain Domain = EAbilityDomain::Know;
	/** 「四字·四字」；完整名 = 类 · 这个 */
	FString Name;
	EAbilityKind Kind = EAbilityKind::Active;
	/** 用完几回合后才能再用；0 = 没有冷却 */
	int32 Cooldown = 0;
	/** 花主角多少神性 */
	float Divinity = 0.0f;
	/** 加多少响动 */
	float Clamor = 0.0f;
	/** 哪一步接上效果（C-1b …）；空 = 已接上 */
	FString Step;
	FString Text;

	/** 「知·心渊洞照·万念无隐」 */
	XWCORE_API FString GetFullName() const;
};

namespace XWProtagonist
{
	XWCORE_API const TArray<FProtagonistAbilityDef>& GetAbilities();
	XWCORE_API const FProtagonistAbilityDef* FindAbility(FName Id);

	/** 世界上的主角（`FPerson::bProtagonist`）；没有返回空 */
	XWCORE_API FPersonHandle FindProtagonist(const FXWWorld& World);

	/** 这个能力还要冷却几回合；0 = 现在能用 */
	XWCORE_API int32 GetCooldownLeft(const FXWWorld& World, FName AbilityId);

	/** 用了一次：按表里的冷却记下哪一回合能再用（各能力接上时调用） */
	XWCORE_API void StartCooldown(FXWWorld& World, FName AbilityId);
}
