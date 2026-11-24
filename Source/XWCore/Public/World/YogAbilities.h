// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Holdings.h"
#include "Entity/SequenceTable.h"
#include "World/Authority.h"
#include "World/Network.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 主角的权能（总纲「门之钥途径的权能」，卡 `DevDocs/2-Systems/COURT/王的威望与权能.md`）
 * ============================================================================
 *
 * 主角开局就是门之钥准神，权能开局全有，用一次花本国国库（首都的库）的神性（`YogAbilities.csv` 的 `Divinity`）：
 *   无所不知  看有本国臣子的那一格：这一年那一片全开视野，那里的人面板全开、看得到心声（只是视角，不动世界）
 *   无处不在  真身瞬移到有本国臣子的那一格：有人看见（那一片主流信仰的神注视他；那里的人知道是主角，敬或怕），能被刺杀；小空间没做
 *   看这个人  （无所不知的一种）点一个人：这一年他的面板全开、看得到心声；和现身共用加价：同一回合第一次不花，之后每次加价、封顶
 *   万门归一  终极权能：这一行只是权能栏的占位（`Later`、价钱 0）；真正放走大招表的 `Ultimate.AllDoors`（`Ultimates.csv`）
 * 亚当在囚时借给主角两项（`Owner` = Adam，`XWAdam::IsCaged`；救出后不借）：
 *   万子同感  看一个人：这一年他的面板全开、看得到心声
 *   血脉牵引  一桩本国正在办的差事、神谕、探索，下一次判定往好的一边推一档
 * 千子归巢是亚当的大招，在大招表（`Ultimates.csv` 的 `Ultimate.ThousandYoung`），不在这张表里。
 * 解封：别国有一位活着的准神、亚当已救出，那一年主角的术式解封，从犹格的神赐里挑一条放进神赐槽。
 * ============================================================================
 */

/** 权能（表里写英文 Id；⚠️ 存档里冷却按下标存：只往后加） */
enum class EYogAbility : uint8
{
	Omniscience = 0,   // 无所不知
	Omnipresence,      // 无处不在
	AllGates,          // 万门归一
	KinSense,          // 万子同感（亚当的，在囚时借给主角）
	BloodPull,         // 血脉牵引（亚当的，在囚时借给主角）
	Unused5,           // 空位（冷却按下标存，这一格不能挪给别的）
	LookPerson,        // 无所不知·看这个人
	Num
};

/** 权能是谁的 */
enum class EYogAbilityOwner : uint8
{
	Hero = 0,
	Adam,
	Num
};

XWCORE_API const TCHAR* GetYogAbilityId(EYogAbility Ability);
XWCORE_API const TCHAR* GetYogAbilityName(EYogAbility Ability);
XWCORE_API const TCHAR* GetYogAbilityOwnerId(EYogAbilityOwner Owner);

/** 权能表的一行（`YogAbilities.csv`） */
struct FYogAbilityDef
{
	EYogAbility Ability = EYogAbility::Num;
	/** 主角的，还是亚当的（亚当在囚时借给主角） */
	EYogAbilityOwner Owner = EYogAbilityOwner::Hero;
	/** 冷却（年；0 = 没有） */
	int32 Cooldown = 0;
	/** 主角受损：心境「恐惧」+ */
	float Terror = 0.0f;
	/** 用一次花多少神性，从本国国库扣（世界构造第四节第三轮；占位） */
	float Divinity = 0.0f;
	/** 以后做（万门归一：大招走 `Ultimates.csv`，这一行只占位） */
	bool bLater = false;
	/** 同一回合连用加价（看这个人、现身共用一个计数） */
	bool bEscalate = false;
	FString DisplayName;
};

/** 参数（`Params.csv` 的 YogAbilities 段；占位） */
struct FYogAbilityParams
{
	/** 开局给本国国库多少神性（开局给一笔，之后靠亚当透神性；占位） */
	float StartDivinity = 300.0f;
	/** 心声：恩怨、爱慕、较劲、欲望到这个才算「心里有事」（人物面板心声一句、隐情里的欲望） */
	float InnerVoiceLine = 20.0f;
	/** 心声：几年内的显眼经历才会说出来 */
	int32 InnerVoiceExpYears = 10;
	/** 无所不知：那一片的半径（格） */
	int32 PresenceRadius = 3;
	/** 无处不在：真身落地那一片主流信仰的神（不是本国的神）对主角的注视度 + */
	float PresenceGaze = 10.0f;
	/** 加价：同一回合第一次不花，之后第 n 次花 表里的神性 × min(n, 这个) */
	int32 EscalateCap = 4;
	/** 现身被看见：那一片的人知道是主角——心里向着王的敬 +，不向着的怕 + */
	float AppearAwe = 5.0f;
	float AppearFear = 5.0f;
};

/** 状态（存档一段 `YogAbilities`） */
struct FWorldYogAbilities
{
	/** 冷却：每种权能从哪一回合起能再用（下标 = `EYogAbility`） */
	TArray<int32> ReadyTurn;
	/** 这一年用万子同感看过的人（年末清） */
	TArray<FPersonHandle> Panels;
	/** 这一年无所不知看的那一格（INDEX_NONE = 没有；年末清） */
	int32 PresenceTile = INDEX_NONE;
	/** 加价的计数：哪一回合、这一回合用了几次（看这个人、现身共用） */
	int32 EscalateTurn = INDEX_NONE;
	int32 EscalateUses = 0;
	/** 神国：每位准神上次同步时的神性（掉了多少从国库扣，靠它对账；没记过的第一次不扣） */
	TMap<FPersonHandle, float> GodSynced;

	friend FArchive& operator<<(FArchive& Ar, FWorldYogAbilities& S)
	{
		Ar << S.ReadyTurn << S.Panels << S.PresenceTile;
		Ar << S.EscalateTurn << S.EscalateUses;   // 存档 196
		XWArchive::SerializeSorted(Ar, S.GodSynced);   // 存档 196（神国）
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
	/** 情欲最强的一个（配偶、恋人不算）：对谁、多少 */
	FPersonHandle Lust;
	float LustValue = 0.0f;
	/** 主信的神、信仰度 */
	FGodHandle Belief;
	float Faith = 0.0f;
};

/** 心声里的一条隐情（人物面板；只在看过心声时给） */
struct FInnerSecret
{
	FName Kind;              // Skim 私吞 · Grudge 恩怨 · Love 爱慕 · Envy 较劲 · Lust 欲望 · Fear 畏惧
	FPersonHandle Person;    // 对谁（私吞没有）
	FCityHandle City;        // 私吞从哪座城流走
	float Amount = 0.0f;     // 私吞的金币；其余是关系网络的数
	bool bDanger = false;    // 会出事（置顶、红边）
};

namespace XWYogAbilities
{
	XWCORE_API const TArray<FYogAbilityDef>& GetAll();
	XWCORE_API const FYogAbilityDef* Find(EYogAbility Ability);

	// --- 开放与冷却 ---
	/** 主角现在能用：主角的权能开局就有；亚当的要亚当在囚；以后做的永远不开 */
	XWCORE_API bool IsUnlocked(const FXWWorld& World, EYogAbility Ability);
	/** 还要等几回合（0 = 能用） */
	XWCORE_API int32 GetCooldownLeft(const FXWWorld& World, EYogAbility Ability);
	/** 主角用了一种权能时通知（神谕牌登记：Power: 那几项）：权能 Id 照神谕项表写的（LookPerson、Appear） */
	using FPowerListener = void (*)(FXWWorld& World, FName Power);
	XWCORE_API void SetPowerListener(FPowerListener Listener);
	/** 权能从哪付：本国国库 */
	XWCORE_API FHolder PurseOf(const FXWWorld& World, FPersonHandle Person);
	/** 现在用一次要花多少神性（加价的算上这一回合用过几次） */
	XWCORE_API float GetCost(const FXWWorld& World, EYogAbility Ability);

	// --- 指令（`YogPresence` 无所不知、`YogOmnipresence` 无处不在、`YogPanel` 万子同感、`YogFate` 血脉牵引，只有主角下）---
	XWCORE_API FCommandResult Check(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API FCommandResult Execute(FXWWorld& World, const FXWCommand& Command);

	// --- 心声：只看得到这一年无所不知、万子同感看过的人（总纲：心声不是免费的全局开关） ---
	/** 这一年用过能看心声的权能（界面判断要不要画心声） */
	XWCORE_API bool IsInnerVoiceOn(const FXWWorld& World);
	/** 他心里（人物面板「他心里」一栏）：这一年没看过他返回 false */
	XWCORE_API bool GetInnerView(const FXWWorld& World, FPersonHandle Person, FInnerView& Out);
	/** 隐情清单：没败露的私吞、最强的恩怨、藏着的爱慕、较劲、最强的畏惧，最多 5 条，会出事的置顶；没看过心声给空 */
	XWCORE_API void GetSecrets(const FXWWorld& World, FPersonHandle Person, TArray<FInnerSecret>& Out);

	// --- 看到的：不受情报层限制 ---
	XWCORE_API bool IsPanelOpen(const FXWWorld& World, FPersonHandle Person);
	/** 这一年这个人的一切玩家都看得到（万子同感看过，或在无所不知的那一片里） */
	XWCORE_API bool IsRevealed(const FXWWorld& World, FPersonHandle Person);
	/** 主角真身在这一格旁边（无处不在落地后就在那里；探索时由玩家亲自选读它） */
	XWCORE_API bool IsPresentAt(const FXWWorld& World, int32 Tile);
	/** 主角现身在外（不在本国首都里），这个人在他那一片（`PresenceRadius`）里：能当面召见（C2-6） */
	XWCORE_API bool IsInAppearance(const FXWWorld& World, FPersonHandle Person);
	/** 无所不知给这个文明加的视野（视野刷新时并进去；不是主角的文明不加） */
	XWCORE_API void AddPresenceSight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& InOutTiles);

	/** 这一格有没有本国臣子（本国的城、或站着本国的人）：无所不知、无处不在只能对这样的格用 */
	XWCORE_API bool HasSubjectAt(const FXWWorld& World, int32 Tile);

	/** 解封：主角的术式还封着、亚当已救出、别国有一位活着的准神 → 解封并给一条犹格的神赐。@return 这一次解封了 */
	XWCORE_API bool TickUnseal(FXWWorld& World);

	/** 年末：清这一年的看过的人、无所不知的那一格 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
