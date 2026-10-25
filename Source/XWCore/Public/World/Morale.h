// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;
struct FPerson;

/**
 * ============================================================================
 * 战斗里的心气、小队与谁指挥（第一版落地 L7b，卡片 LAND.Combat「补战斗」；方案 `Plans/方案草稿/L7b-战斗补充.md`，用户定 1 丙 · 2 丙 · 3 甲）
 * ============================================================================
 *
 * 心气就是民心里每个人的心气（`XWSerenity::GetPersonMorale`，0~100，按认同、忠诚与心境现算）；这里加的是战斗里怎么掉、掉到底会怎样：
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 怎么掉 | 同一战斗区域里本方有人倒下：恐惧 +（在乎的人倒下更多，再加愤怒）；被高一阶以上的人打中 +；本方一半以上倒下 +；脱离交战后战斗里加的恐惧每回合退一截 |
 * | 到底 | 心气 ≤ 线时判一次（每场仗每人最多一次）：振奋几率 = 底数 + (本国对王的恩 − 支点) × 每点，夹在上下限（用户定 2 丙） |
 * | 崩溃 | 四种按劣势功能（压力下失控的那一面）挑：逃离 · 发狂（打最近的人，不分敌我）· 呆住 · 投降（站着不动，可被俘获；用户定 1 丙）；同队、同区域本方的人恐惧 +（连累），同队的人怨他 |
 * | 振奋 | 自己恐惧清零；周围本方的人（含自己）伤害 + 几回合、恐惧 − |
 * | 小队 | 差事的队长 + 队员：队员每回合开头跟到队长身边；队长倒下由序列最高的队员接（`XWErrands::SetLeader`）；队员优先打队长打的那个（集火） |
 * | 谁指挥 | 犹格的人里，主角、家（在城里 = 那座城，在地图上 = 出发的城）和主角同一座的人、和主角同一桩差事的人由玩家指挥；其余的人战斗里由规则兜底的战术打（用户定 3 甲） |
 *
 * 战斗区域轮到崩溃的人时由这里替他行动（`FXWBattleAutoActRegistrar`），不等命令也不交给规则兜底。
 * ============================================================================
 */

/** 心气与小队的数值（`Params.csv` 的 Morale 段，数都是占位） */
struct FMoraleParams
{
	/** 心气 ≤ 这个判一次 */
	float BreakLine = 20.0f;
	/** 振奋几率（百分数）= 底数 + (本国对王的恩的平均 − 支点) × 每点，夹在 [下限, 上限] */
	float InspireBase = 25.0f;
	float InspireGracePivot = 20.0f;
	float InspirePerGrace = 1.0f;
	float InspireMin = 5.0f;
	float InspireMax = 75.0f;
	/** 同一区域本方有人倒下：恐惧 +；他在乎（好感 ≥ 线）的人倒下改加这么多，再加愤怒 */
	float AllyDownTerror = 10.0f;
	float CherishedDownTerror = 25.0f;
	float CherishedDownAnger = 20.0f;
	float CherishedLine = 40.0f;
	/** 被高一阶以上的人打中：恐惧 + */
	float HitByHigherTerror = 5.0f;
	/** 本方一半以上倒下的那一下：站着的本方的人恐惧 + */
	float HalfDownTerror = 20.0f;
	/** 脱离交战后，战斗里加的恐惧每回合退这么多（退完为止） */
	float DisengagedTerrorDecay = 10.0f;
	/** 崩溃连累：同队、同区域本方的人恐惧 +；同队的人对他怨恨 + */
	float ContagionTerror = 10.0f;
	float ContagionResentment = 5.0f;
	/** 振奋：几格内本方的人（含自己）伤害 + 百分之几、几回合，恐惧 − */
	int32 InspireRadius = 2;
	float InspireDamagePct = 10.0f;
	int32 InspireTurns = 2;
	float InspireTerrorRelief = 10.0f;
	/** 呆住空过几回合；发狂打几回合 */
	int32 FreezeTurns = 2;
	int32 BerserkTurns = 1;
	/** 逃离：往离最近的敌人最远的方向找几格内的落脚点 */
	int32 FleeSearchRadius = 4;
};

/** 崩溃的四种（用户定 1 丙） */
enum class EMoraleBreak : uint8
{
	None = 0,
	Flee,        // 逃离：这场仗剩下的回合往离敌最远的方向走，不出手
	Berserk,     // 发狂：打最近的人，不分敌我
	Freeze,      // 呆住：空过几回合
	Surrender,   // 投降：站着不动，可被俘获
	Num
};
XWCORE_API const TCHAR* GetMoraleBreakId(EMoraleBreak Kind);

/** 一个人现在的崩溃（到哪一回合为止；逃离、投降到脱离交战为止） */
struct FMoraleBreakState
{
	EMoraleBreak Kind = EMoraleBreak::None;
	int32 Until = 0;

	friend FArchive& operator<<(FArchive& Ar, FMoraleBreakState& S)
	{
		uint8 K = (uint8)S.Kind;
		Ar << K << S.Until;
		S.Kind = (EMoraleBreak)K;
		return Ar;
	}
};

/** 战斗心气的状态（进存档） */
struct FWorldMorale
{
	/** 崩溃中的人 */
	TMap<FPersonHandle, FMoraleBreakState> Breaks;
	/** 这场仗判过的人（判的那一回合；脱离交战后清掉，下一场仗再判） */
	TMap<FPersonHandle, int32> Checked;
	/** 战斗里加的恐惧还剩多少没退 */
	TMap<FPersonHandle, float> BattleTerror;
	/** 振奋加伤到哪一回合 */
	TMap<FPersonHandle, int32> Inspired;
	/** 队长这一仗打的人（队员集火） */
	TMap<FPersonHandle, FPersonHandle> Focus;

	friend FArchive& operator<<(FArchive& Ar, FWorldMorale& M)
	{
		XWArchive::SerializeSorted(Ar, M.Breaks);
		XWArchive::SerializeSorted(Ar, M.Checked);
		XWArchive::SerializeSorted(Ar, M.BattleTerror);
		XWArchive::SerializeSorted(Ar, M.Inspired);
		XWArchive::SerializeSorted(Ar, M.Focus);
		return Ar;
	}
};

namespace XWMorale
{
	/** 犹格的人里由玩家直接指挥的：主角、家和主角同一座城的人、和主角同一桩差事的人（别的文明一律 false） */
	XWCORE_API bool IsPlayerDirected(const FXWWorld& World, FPersonHandle Person);

	/** 他现在的崩溃（没有 = None） */
	XWCORE_API EMoraleBreak GetBreak(const FXWWorld& World, FPersonHandle Person);
	/** 投降了（站着不动，可被俘获） */
	XWCORE_API bool IsSurrendered(const FXWWorld& World, FPersonHandle Person);

	/** 他这一刻的振奋几率（百分数，夹好了的） */
	XWCORE_API float GetInspireChance(const FXWWorld& World, FPersonHandle Person);
	/** 崩溃挑哪一种：按劣势功能（Se / Fe 发狂、Ne / Fi 逃离、Si / Ti 呆住、Ni / Te 投降）；没定类型取最低的功能 */
	XWCORE_API EMoraleBreak PickBreak(const FPerson& Person);

	/**
	 * 心气到底判一次：心气 > 线、已经崩溃、这场仗判过（bInBattle）的不判，返回 None。
	 * 振奋返回 None 并把 bOutInspired 置真；崩溃返回那一种（战斗里记成状态、连累旁人；探索里只返回，由探索处置）
	 */
	XWCORE_API EMoraleBreak CheckBottom(FXWWorld& World, FPersonHandle Person, bool bInBattle, bool* bOutInspired = nullptr);

	/** 战斗里加恐惧（记下加了多少，脱离交战后按回合退）；加完判一次到底 */
	XWCORE_API void AddBattleTerror(FXWWorld& World, FPersonHandle Person, float Amount, FName Reason);

	/** 振奋给的伤害倍数（没振奋 = 1） */
	XWCORE_API float GetDamageFactor(const FXWWorld& World, FPersonHandle Attacker);

	/** 一下打中之后（战斗那边叫）：高一阶以上打中加恐惧；队长打的人记成集火目标 */
	XWCORE_API void OnHit(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target);

	/** 他该集火打谁：他所在小队的队长这一仗打的人（还站着才算；没有返回空） */
	XWCORE_API FPersonHandle GetFocus(const FXWWorld& World, FPersonHandle Person);

	/** 回合开头（移动力重置、「前往」走完之后，规则之前）：小队的队员跟到队长身边 */
	XWCORE_API void FollowLeaders(FXWWorld& World);

	/** 每回合：崩溃到期或脱离交战的解除、战斗里加的恐惧退一截、振奋到期 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
