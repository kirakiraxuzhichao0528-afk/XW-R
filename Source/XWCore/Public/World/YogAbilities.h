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
 *   开局   心声（全局开关，免费）· 存档读档（回溯，不限次数，只记次数）
 *   信徒   看面板（这一回合那个人的面板全开）· 预兆（下敕令前看办成的把握）
 *   司祭   回望（编年史里一件事的真相）· 亲临（这一回合一片地方全开视野）
 *   主教   拨动命运（一桩差事、神谕、探索的下一次判定往好的一边推一档）
 *   天使   开门（第一版不做）
 * 花神事精力走指令层的关卡（`XWAuthority` 的花费查询）；冷却、主角受损由这里写。
 * ============================================================================
 */

/** 能力（表里写英文 Id；⚠️ 存档里冷却按下标存：只往后加） */
enum class EYogAbility : uint8
{
	InnerVoice = 0,   // 心声
	Rewind,           // 存档读档（回溯）
	Panel,            // 看面板
	Omen,             // 预兆
	Retrospect,       // 回望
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
	/** 回望：事发那一格几格内的暗中差事算「在场」 */
	int32 RetrospectRadius = 2;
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
	/** 这一回合看过预兆的敕令、看的那条指令的序号（同一道再看不花：看的那条照扣，之后的不扣；回合结束清） */
	TArray<FName> Omens;
	TArray<int32> OmenSeqs;
	/** 这一回合亲临的那一格（INDEX_NONE = 没有；回合结束清） */
	int32 PresenceTile = INDEX_NONE;
	/** 回望过的编年史条目（下标；线索，探索与剧情读） */
	TArray<int32> LookedBack;

	friend FArchive& operator<<(FArchive& Ar, FWorldYogAbilities& S)
	{
		Ar << S.bInnerVoice << S.ReadyTurn << S.Panels << S.Omens << S.OmenSeqs << S.PresenceTile << S.LookedBack;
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

/** 回望看到的真相 */
struct FRetrospectView
{
	/** 编年史条目下标 */
	int32 Entry = INDEX_NONE;
	/** 暗中办这件事的人（那几回合里对着事主或那一片的暗中差事的小队，队长在前） */
	TArray<FPersonHandle> Hands;
	/** 下令的人（那几桩暗中差事的下令者） */
	TArray<FNetNode> Issuers;
	/** 那一回合说到事主的文书（说出口的话与心声都在里面） */
	TArray<int32> Documents;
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
	/** 能力指令花哪一类、几点（王的精力的花费查询登记它；不是能力指令、不花、这一回合再看同一个的返回 false） */
	XWCORE_API bool GetCost(const FXWWorld& World, const FXWCommand& Command, EEnergyKind& OutKind, int32& OutAmount);

	// --- 指令（`SetInnerVoice`、`YogPanel`、`YogOmen`、`YogRetrospect`、`YogPresence`、`YogFate`，只有主角下）---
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

	// --- 预兆 ---
	/**
	 * 一道敕令（`IssueEdict` 的参数，动词可以不填）办成的把握 0 ~ 1：过不了审、承办人推脱或抗旨 = 0；
	 * 差事结算的再乘「期限内办得完」与「败露不到失败的次数」。OutWhy 写最拖后腿的那一环
	 */
	XWCORE_API float GetOmenChance(const FXWWorld& World, const FXWCommand& EdictDraft, FString* OutWhy = nullptr);
	/** 这一回合看过这道敕令的预兆了 */
	XWCORE_API bool HasOmen(const FXWWorld& World, FName EdictId);

	// --- 回望 ---
	XWCORE_API bool HasLookedBack(const FXWWorld& World, int32 ChronicleEntry);
	/** 一件事的真相（回望过才有；没回望过返回 false） */
	XWCORE_API bool GetRetrospect(const FXWWorld& World, int32 ChronicleEntry, FRetrospectView& Out);

	// --- 回溯（存档读档）---
	/**
	 * 读了一次档（游戏层在一局进行中读档时调；开局继续、重放不调）：这一局的回溯次数 +1，记在 `Saved/XW/Rewinds.json`
	 * （不进世界状态：世界是读回来的那一刻，不能知道「以后」）。第一次回溯时调登记的钩子（剧情独白 L8a）。返回这一局的回溯次数
	 */
	XWCORE_API int32 NoteRewind(FXWWorld& World, const FString& GameKey);
	using FFirstRewindHook = void (*)(FXWWorld& World);
	// 保留：L8a 起用（第一次回溯时主角的独白）
	XWCORE_API void AddFirstRewindHook(FFirstRewindHook Hook);

	/** 回合结束：清这一回合的面板、预兆、亲临 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
