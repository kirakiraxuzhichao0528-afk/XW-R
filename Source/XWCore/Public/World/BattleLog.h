// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Morale.h"

class FXWWorld;

/**
 * 观战记录：每一年每场仗按轮记下来，给观战页回放。
 * 只记录、不改行为、不碰随机流：记的点是两个订阅口——世界事件逐条（`XWEvents::AddRawListener`，挨打合并之前）与
 * 每轮排好队列之后（`XWBattle::AddRoundListener`）。只在内存、不进存档，只留最近两年（这一年与上一年；读档后看不了读档前的）。
 *
 * 一场仗：同一年里同一对交战方（两国，或一国对怪物 / 神）的区域并成一场；地点取区域里的城，没有城取第一个人的格。
 * 神战、远征：区域里有 `FGodWar::Unit` 的那场标成神战（`God`）或远征（`bShub`）。
 * 轮：一年第一次排队列算第 1 轮；之后每次重排、且上一次排完以后有过出手的，算下一轮（一年 `Combat.BattleRoundsPerYear` 轮）。
 */
enum class EBattleActKind : uint8
{
	Hit,        // Actor 打 Target，Amount 掉的神性（一下一条，不合并）；City = 挨打的是这座城的守军
	Evade,      // Target 规避了 Actor 的一下
	Downed,     // Target 倒下，Actor 打倒他
	Broke,      // Target 心气见底崩溃，Id = 哪一种（Flee / Berserk / Freeze / Surrender）
	Inspired,   // Target 振奋
	Captured,   // Target 成了囚，Actor 俘获他的人，City 关在哪
};

/** 一个人（或一座城的出手守军）在这一轮开头的样子 */
struct FBattleUnit
{
	FPersonHandle Person;
	/** 是城的出手守军：这一格写城 */
	FCityHandle City;
	FCivilizationHandle Civ;
	FString Name;
	float Health = 0.0f;
	float MaxHealth = 0.0f;
	/** 心气 0 ~ 100 */
	float Morale = 0.0f;
	bool bStanding = true;
	bool bInspired = false;
	bool bMonster = false;
	EMoraleBreak Break = EMoraleBreak::None;
	int32 Tile = INDEX_NONE;
};

struct FBattleRound
{
	int32 Round = 1;
	/** 出手队列（同 `FBattleZone::Order`，几个区域并成一场时按区域先后接起来） */
	TArray<FPersonHandle> Order;
	TArray<FBattleUnit> Units;
};

struct FBattleAct
{
	int32 Round = 1;
	EBattleActKind Kind = EBattleActKind::Hit;
	FPersonHandle Actor;
	FPersonHandle Target;
	FCityHandle City;
	float Amount = 0.0f;
	FName Id;
};

struct FBattleRecord
{
	int32 Turn = 0;
	/** 一方（区域里第一个国）；另一方（第二个国，没有 = 怪物或神） */
	FCivilizationHandle CivA;
	FCivilizationHandle CivB;
	/** 神战打的神；远征莎布 bShub */
	FGodHandle God;
	bool bGodWar = false;
	bool bShub = false;
	FCityHandle City;
	int32 Tile = INDEX_NONE;
	/** 年初（这一场第一次记的时候）两国的战果分：A 对 B、B 对 A；两国不在交战就没有 */
	float ScoreA = 0.0f;
	float ScoreB = 0.0f;
	bool bScore = false;
	TArray<FBattleRound> Rounds;
	TArray<FBattleAct> Acts;
};

namespace XWBattleLog
{
	/** 全部（最近两年） */
	XWCORE_API const TArray<FBattleRecord>& GetAll(const FXWWorld& World);
	/** 有记录的最近一年（没有 INDEX_NONE） */
	XWCORE_API int32 GetLatestTurn(const FXWWorld& World);
	/** Viewer 看得到的那一年的仗（Turn = INDEX_NONE 取最近一年）：本国在打的，或两方本国都接触过的；本国的排前面 */
	XWCORE_API void GetVisible(const FXWWorld& World, FCivilizationHandle Viewer, int32 Turn, TArray<const FBattleRecord*>& Out);
	/** 开发命令：记一场样例仗（Ours 对 Foe 两轮，第二轮 Foe 倒下），只进观战记录、不改人不碰随机流；截图核界面用 */
	XWCORE_API void AddSample(FXWWorld& World, FPersonHandle Ours, FPersonHandle Foe);
}
