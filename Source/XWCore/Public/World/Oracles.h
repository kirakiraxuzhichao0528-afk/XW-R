// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Rituals.h"

class FXWWorld;

/**
 * 神谕（玩家介入 D-3b）：神主动下给自己文明的任务，像《苏丹的游戏》的苏丹牌。
 * 每个文明手上最多一张，不能拒绝，只能完成或到期；完成靠献祭（`XWRituals` 完成时对照）。
 * 牌在 `Content/XW/Data/Oracles.csv`，神的性格系数在 `OracleGods.csv`，节奏在 `Params.csv` 的 Oracle 段。
 * 设计见 `docs/基地/3-计划/玩法流程.md` 第 14 章「神谕」；规则见规格 04「神谕」
 */

/** 主题（引导只发给犹格文明，按顺序发） */
enum class EOracleTheme : uint8 { Tutorial = 0, Door, Restraint, Crusade, Purge, Num };

/** 要求：完成一场什么样的献祭 */
enum class EOracleRequirement : uint8
{
	OfferAppeasement = 0,   // 供奉一件安抚物
	SacrificeMonster,       // 献一只倒下的怪物
	FarSacrifice,           // 在离本国最近的城 ≥ Distance 格的地方献祭
	SacrificeOwn,           // 献一个本国的人
	SacrificeNestMother,    // 献一只倒下的巢母
	SacrificeHeretic,       // 献一个信别的神的人
	Num
};

/** 奖励 */
enum class EOracleReward : uint8
{
	TreasuryDivinity = 0,   // 国库神性 + 数
	ResearchPush,           // 每个在研节点推进 数（占实际花费的比例）
	AdamChild,              // 亚当多孕育 数 次（只给犹格文明）
	ProtagonistCooldowns,   // 主角能力冷却清零（只给犹格文明）
	Num
};

XWCORE_API const TCHAR* GetOracleThemeName(EOracleTheme Theme);
XWCORE_API const TCHAR* GetOracleRequirementName(EOracleRequirement Requirement);
XWCORE_API const TCHAR* GetOracleRewardName(EOracleReward Reward);

struct FOracleRewardLine
{
	EOracleReward Kind = EOracleReward::TreasuryDivinity;
	float Amount = 0.0f;
};

/** 神谕表的一行（一张牌） */
struct FOracleDef
{
	FName Id;
	FString Name;
	EOracleTheme Theme = EOracleTheme::Door;
	EOracleRequirement Requirement = EOracleRequirement::SacrificeMonster;
	/** 限定哪种仪式（空 = 任意） */
	FName Ritual;
	int32 Count = 1;
	/** 远处献祭：离本国最近的城至少几格（只看格距，不管高低） */
	int32 Distance = 0;
	/** 期限：发下来那回合起几回合 */
	int32 Deadline = 20;
	TArray<FOracleRewardLine> Rewards;
	float Weight = 1.0f;
	/** 哪些神会发（途径 Id；空 = 全部） */
	TArray<FName> Gods;
	/** 引导的第几张（1 起；0 = 不是引导） */
	int32 TutorialOrder = 0;
	/** 神的话：原始 / 收敛 / 权衡（`EOracleDisposition` 顺序） */
	FString Words[3];
};

/** 一个文明手上的神谕（进存档） */
struct FOracleHand
{
	/** 手上的牌（空 = 没有） */
	FName Card;
	int32 DealtTurn = INDEX_NONE;
	/** 到哪一回合（含）还没完成就到期 */
	int32 Deadline = INDEX_NONE;
	int32 Progress = 0;
	/** 下一张最早哪一回合发 */
	int32 NextDealTurn = INDEX_NONE;
	/** 引导发到第几张（犹格文明） */
	int32 TutorialStep = 0;
	/** 各主题上次抽到的回合（`EOracleTheme` 下标；INDEX_NONE = 没抽到过） */
	TArray<int32> LastDrawn;
	/** 背离次数（D-3c）：到期没完成 +1（引导不算），完成一张 −1，最低 0 */
	int32 Defiance = 0;

	friend FArchive& operator<<(FArchive& Ar, FOracleHand& H)
	{
		Ar << H.Card << H.DealtTurn << H.Deadline << H.Progress << H.NextDealTurn << H.TutorialStep << H.LastDrawn << H.Defiance;
		return Ar;
	}
};

/** 神谕的可调参数（`Params.csv` 的 Oracle 段） */
struct FOracleParams
{
	/** 第一张最早哪一回合发 */
	int32 FirstTurn = 10;
	/** 完成或到期后隔几回合发下一张 */
	int32 Gap = 10;
	/** 冷落加成：这个主题每多少回合没抽到，权重 + 这个（从没抽到按开局算） */
	float NeglectPerTurn = 0.05f;
	/** 讨伐：巢穴离本国的城中心几格内才算「附近」 */
	int32 NestRange = 8;
	/** 反噬（D-3c）：背离次数 1 只警告，之后等级 = 背离次数 − 1，封顶这个 */
	int32 MaxLevel = 3;
	/** 门：每级抽走国库神性的百分之几；犹格文明的主角主动能力每级锁几回合 */
	float DrainPercentPerLevel = 20.0f;
	int32 LockTurnsPerLevel = 3;
	/** 节制：每级死几个人 */
	int32 RestraintDeathsPerLevel = 1;
	/** 讨伐：附近每个巢穴每级多刷几只怪 */
	int32 CrusadeRaidersPerLevel = 1;
	/** 清洗：每级几个本国神的信徒改信那位异神 */
	int32 PurgeConvertsPerLevel = 2;
};

/** 一场献祭完成时的情形（祭品死去之前记下，交给神谕对照） */
struct FOracleOffering
{
	FCivilizationHandle Civ;
	FName Ritual;
	ERitualVictim Kind = ERitualVictim::Num;
	bool bNestMother = false;
	/** 祭品信的神（人才有） */
	FGodHandle VictimGod;
	/** 在哪献的（地图上 = 主持者那格；城里 = 城中心） */
	int32 Tile = INDEX_NONE;
};

namespace XWOracles
{
	XWCORE_API const TArray<FOracleDef>& GetAll();
	XWCORE_API const FOracleDef* Find(FName Id);

	/** 神的性格系数（`OracleGods.csv`；表里没有按 1） */
	XWCORE_API float GetGodMultiplier(FName Pathway, EOracleTheme Theme);

	/** 局面权重：0 = 这回合不抽这个主题 */
	XWCORE_API float GetSituationWeight(const FXWWorld& World, FCivilizationHandle Civ, EOracleTheme Theme);

	/** 回合结算（接在献祭之后）：到期的结束、该发的发 */
	XWCORE_API void Tick(FXWWorld& World);

	/** 一场献祭完成：对照手上的牌，满数量就完成 */
	XWCORE_API void OnRitual(FXWWorld& World, const FOracleOffering& Offering);

	/** 发一张指定的牌（开发命令；手上有牌就先换掉）。成了返回 true */
	XWCORE_API bool Deal(FXWWorld& World, FCivilizationHandle Civ, FName Card);
	/** 当场完成 / 到期（开发命令） */
	XWCORE_API void Fulfill(FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API void Expire(FXWWorld& World, FCivilizationHandle Civ);

	/** 这张牌现在这位神说的话（按神的清醒度档位取口气） */
	XWCORE_API FString GetWords(const FXWWorld& World, FCivilizationHandle Civ, const FOracleDef& Def);
	/** 要求写成一句话（「献一只倒下的巢母（0 / 1）」） */
	XWCORE_API FString DescribeRequirement(const FOracleDef& Def, int32 Progress);
	/** 手上的牌写成一行（没有牌写下一张哪回合来） */
	XWCORE_API FString DescribeHand(const FXWWorld& World, FCivilizationHandle Civ);
}
