// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"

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
XWCORE_API const TCHAR* GetAbilityDomainId(EAbilityDomain Domain);   // 英文 Id（日语版 T-1a）
XWCORE_API const TCHAR* GetAbilityKindName(EAbilityKind Kind);
XWCORE_API const TCHAR* GetAbilityKindId(EAbilityKind Kind);   // 英文 Id（日语版 T-1a）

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
	/** 范围（格）；不用填 0 */
	int32 Radius = 0;
	/** 持续几回合（用的这一回合算第 1 回合）；不用填 0 */
	int32 Turns = 0;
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

	/**
	 * 门·门后归来·不灭之钥（C-1c）：主角要死的那一刻（`FXWWorld::KillPerson` 开头）拦下，送回首都城里：
	 * 从地图、交战撤下，清掉倒下 / 前往 / 待命 / 托管 / 传教 / 身上的术式状态，神性回满、伤兵清零，装备、术式、序列、理性都不动，不换王。
	 * 第 n 次加「门后归来」那一行的响动 × n（响动来源「主角」），记编年史「门后归来」。
	 * 不是主角、犹格文明没有首都（开局建城失败、文明已覆灭）时返回 false，照常死
	 */
	XWCORE_API bool TryReturn(FXWWorld& World, FPersonHandle Person);

	/** 下一次归来要加多少响动 */
	XWCORE_API float GetNextReturnClamor(const FXWWorld& World);

	/** 主动能力现在能不能用（不看目标）：能用返回空，否则是原因（面板按钮灰着时写这句） */
	XWCORE_API FString GetNotReadyReason(const FXWWorld& World, FName AbilityId);

	/** 指令「用能力」（`ECommandVerb::UseAbility`，C-1d）的检查与执行；执行成功时 `Text` 是结果卡的正文 */
	XWCORE_API FCommandResult CheckUse(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API FCommandResult Use(FXWWorld& World, const FXWCommand& Command);

	/**
	 * 选目标时能点的格（界面用）：看人 = 看得见的人、本国在地图上的人、认识的别国城的市中心；看文明 = 认识的别国城的市中心；
	 * bOutAnyTile = 全图任意一格（天穹之瞳、有问必答「那片土地」）。Question = 有问必答问哪一问（C-1e）。两样都空 = 不用选目标
	 */
	XWCORE_API void GetTargetTiles(const FXWWorld& World, FName AbilityId, FName Question, TArray<int32>& OutTiles, bool& bOutAnyTile);

	/** 回合结算：到期的情报授予收回（心渊洞照对文明，C-1d）；记主角现在这一格；关满的人放出来（逐出此界，C-1g） */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 咫尺天涯：这个人能传到哪些格（主角去过或看得见的、他能站的格；本国的人另加本国的市中心 = 进城，C-1g） */
	XWCORE_API void GetGateDestinations(const FXWWorld& World, FPersonHandle Person, TArray<int32>& OutTiles);

	/** 咫尺天涯能不能传这个人（看得见的人，或本国城里的人） */
	XWCORE_API bool CanGateTarget(const FXWWorld& World, FPersonHandle Person);

	/**
	 * 逆流之门·此刻重来（C-1h）：整个世界换回本回合开头的快照由游戏层做（`AXWDemoGameMode::RewindTurn`），这里只算代价、记次数。
	 * 代价 = 表里的 Divinity ×（1 + 最近 Turns 回合里用过几次）
	 */
	XWCORE_API float GetRewindCost(const FXWWorld& World);

	/** 回溯换回快照之后调用：记下这一回合用过一次，扣主角神性（HeldBefore = 换回之前他的神性，花掉的不退） */
	XWCORE_API void RecordRewind(FXWWorld& World, float HeldBefore, float Cost);
}
