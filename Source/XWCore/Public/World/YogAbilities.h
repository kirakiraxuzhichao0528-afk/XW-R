// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Network.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;
struct FOracleSeat;
struct FOracleTask;

/**
 * ============================================================================
 * 主角的犹格·索托斯的能力（第一版落地 L5f，卡 `DevDocs/2-Systems/COURT/王的精力与威望.md`「主角的特殊能力」）
 * ============================================================================
 *
 * 能力只换来「知道」，不体现在战斗力上；按主角的序列开放，代价写在能力表 `YogAbilities.csv`（序列表骨架登记的小表）：
 *   开局   心声（全局开关，免费）；存档读档是普通的存档读档，不算能力（回溯、回望、预兆 2026-10-26 用户定删了）
 *   信徒   看面板（这一回合那个人的面板全开）
 *   司祭   亲临（这一回合一片地方全开视野）
 *   主教   拨动命运（一桩差事、神谕、探索的下一次判定往好的一边推一档）
 *   天使   开门（第一版不做）
 * 花神事精力走指令层的关卡（`XWAuthority` 的花费查询）；冷却、主角受损由这里写。
 * ============================================================================
 */

/** 能力（表里写英文 Id；⚠️ 存档里冷却按下标存：只往后加） */
enum class EYogAbility : uint8
{
	InnerVoice = 0,   // 心声
	Panel,            // 看面板
	Presence,         // 亲临
	Fate,             // 拨动命运
	Door,             // 开门（第一版不做）
	Num
};

XWCORE_API const TCHAR* GetYogAbilityId(EYogAbility Ability);
XWCORE_API const TCHAR* GetYogAbilityName(EYogAbility Ability);

/** 能力表的一行（`YogAbilities.csv`） */
struct FYogAbilityDef
{
	EYogAbility Ability = EYogAbility::Num;
	/** 主角到这一阶才开放 */
	ESequenceRank Rank = ESequenceRank::Mortal;
	/** 花哪一类精力、几点（0 = 不花） */
	EEnergyKind Kind = EEnergyKind::Divine;
	int32 Energy = 0;
	/** 冷却（回合；0 = 没有） */
	int32 Cooldown = 0;
	/** 主角受损：心境「恐惧」+、劳累 +、折寿（年） */
	float Terror = 0.0f;
	float Strain = 0.0f;
	float Lifespan = 0.0f;
	/** 第一版不做（开门） */
	bool bLater = false;
	FString DisplayName;
};

/** 参数（`Params.csv` 的 YogAbilities 段；第一版落地 L5f，占位） */
struct FYogAbilityParams
{
	/** 亲临：那一片的半径（格） */
	int32 PresenceRadius = 3;
	/** 亲临：那一片主流信仰的神（不是本国的神）对主角的注视度 + */
	float PresenceGaze = 10.0f;
};

/** 状态（存档一段 `YogAbilities`） */
struct FWorldYogAbilities
{
	/** 心声开着（顶栏开关 / 快捷键 V；指令 `SetInnerVoice`，进指令日志） */
	bool bInnerVoice = false;
	/** 冷却：每种能力从哪一回合起能再用（下标 = `EYogAbility`） */
	TArray<int32> ReadyTurn;
	/** 这一回合开了面板的人（回合结束清） */
	TArray<FPersonHandle> Panels;
	/** 这一回合亲临的那一格（INDEX_NONE = 没有；回合结束清） */
	int32 PresenceTile = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FWorldYogAbilities& S)
	{
		Ar << S.bInnerVoice << S.ReadyTurn << S.Panels << S.PresenceTile;
		return Ar;
	}
};

/** 心声里看到的「他心里」（人物面板一栏；全是关系网络的读数，`C0-13`） */
struct FInnerView
{
	/** 对王的真实好感，和恩、威、恨 */
	float KingAffection = 0.0f;
	FKingRegard Regard;
	/** 恩怨里最强的一项：对谁、多少（仇恨与怨恨取大） */
	FPersonHandle Grudge;
	float GrudgeValue = 0.0f;
	/** 藏着的爱慕、嫉妒（情敌之间的「较劲」）：对谁、多少 */
	FPersonHandle Love;
	float LoveValue = 0.0f;
	FPersonHandle Envy;
	float EnvyValue = 0.0f;
	/** 主信的神、信仰度、比第二位领先多少（信仰的把握） */
	FGodHandle Belief;
	float Faith = 0.0f;
	float FaithLead = 0.0f;
	/** 是哪位神的神选（没有 = 空） */
	FGodHandle Chosen;
};

namespace XWYogAbilities
{
	XWCORE_API const TArray<FYogAbilityDef>& GetAll();
	XWCORE_API const FYogAbilityDef* Find(EYogAbility Ability);

	// --- 开放与冷却 ---
	/** 主角的序列到了这一阶（开门第一版永远不开） */
	XWCORE_API bool IsUnlocked(const FXWWorld& World, EYogAbility Ability);
	/** 还要等几回合（0 = 能用） */
	XWCORE_API int32 GetCooldownLeft(const FXWWorld& World, EYogAbility Ability);
	/** 能力指令花哪一类、几点（王的精力的花费查询登记它；不是能力指令、不花的返回 false） */
	XWCORE_API bool GetCost(const FXWWorld& World, const FXWCommand& Command, EEnergyKind& OutKind, int32& OutAmount);

	// --- 指令（`SetInnerVoice`、`YogPanel`、`YogPresence`、`YogFate`，只有主角下）---
	XWCORE_API FCommandResult Check(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API FCommandResult Execute(FXWWorld& World, const FXWCommand& Command);

	// --- 心声 ---
	XWCORE_API bool IsInnerVoiceOn(const FXWWorld& World);
	/** 他心里（人物面板「他心里」一栏）：心声关着返回 false */
	XWCORE_API bool GetInnerView(const FXWWorld& World, FPersonHandle Person, FInnerView& Out);
	/** 神谕那句话旁边的心声：真神谕是那位神的口吻，奈亚的假神谕写一句不对劲的；心声关着返回空 */
	XWCORE_API FString GetOracleInner(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task);

	// --- 看面板、亲临：不受情报层限制 ---
	XWCORE_API bool IsPanelOpen(const FXWWorld& World, FPersonHandle Person);
	/** 这一回合这个人的一切玩家都看得到（开了面板，或在亲临的那一片里） */
	XWCORE_API bool IsRevealed(const FXWWorld& World, FPersonHandle Person);
	/** 这一格在亲临的那一片里 */
	XWCORE_API bool IsPresentAt(const FXWWorld& World, int32 Tile);
	/** 亲临给这个文明加的视野（视野刷新时并进去；不是主角的文明不加） */
	XWCORE_API void AddPresenceSight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& InOutTiles);

	/** 回合结束：清这一回合的面板、亲临 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
