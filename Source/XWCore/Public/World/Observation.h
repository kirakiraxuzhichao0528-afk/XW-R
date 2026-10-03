// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SequenceTable.h"
#include "World/TileTypes.h"

class FXWWorld;

/**
 * 观察层（AI 第 b 步，2026-10-03，计划 `docs/基地/3-计划/AI.md`，规格 `14-AI与指令`）。
 *
 * 给每种身份生成「他知道些什么」——规则兜底和大模型都只看这个，不读真相（不作弊、同样的视野）。
 * 关于地图与别人的一切只来自本文明的认知层：见过的格是上次看到的样子，正看着的格才有现在的人；
 * 别国的内情按情报层裁剪（`XWDiplomacy::GetIntelLevel`：序列要 L2，神性、人口要 L3）。
 * b1：普通人的局面。b2 起加「能做的事」，b3 / b4 加城主与王。
 */

/** 观察层的范围参数（`Params.csv` 的 AI 段） */
struct FAIParams
{
	/** 普通人看周围几格（只列见过的格） */
	int32 ObsRadius = 4;
};

/** 自己 */
struct FObservedSelf
{
	FPersonHandle Handle;
	FString Name;
	FCivilizationHandle Civilization;
	ESequenceRank Rank = ESequenceRank::Mortal;
	float Divinity = 0.0f;
	float DivinityCeiling = 0.0f;
	/** 有效四维（含装备、被动术式），按 EAttribute 下标 */
	float Attributes[4] = {};
	FItemHandle Equipment[3];
	FName Skills[4];
	float MovementLeft = 0.0f;
	float MaxMovement = 0.0f;
	int32 AttacksLeft = 0;
	bool bIncapacitated = false;
	/** 在地图上的格；在城里是 INDEX_NONE */
	int32 Tile = INDEX_NONE;
	/** 在哪座城里（在地图上就是无效句柄） */
	FCityHandle City;
	/** 正在做的事 */
	FCityHandle PreachCity;
	int32 PreachTurns = 0;
	int32 ExploreTile = INDEX_NONE;
	FCityHandle TradeTarget;
	/** 交战 */
	bool bInBattle = false;
	bool bMyTurn = false;
	TArray<FPersonHandle> BattleOrder;
};

/** 周围见过的一格 */
struct FObservedTile
{
	int32 Tile = INDEX_NONE;
	/** true = 正看着；false = 记忆中（地形等是上次看到的样子） */
	bool bVisible = false;
	/** 认知地图里这一格（上次看到的样子） */
	FTile Seen;
	/** 高度层与坡（地形不会变，见过就知道） */
	FTileTerrace Terrace;
	/** 认得出的资源（没学会认的不列） */
	FName Resource;
	/** 领土属于哪个文明：只有正看着才给 */
	FCivilizationHandle Owner;
	/** 记忆中的格：上次看到时有几个人、属于哪个文明 */
	int32 RememberedCount = 0;
	FCivilizationHandle RememberedCivilization;
};

/** 正看着的格上的一个人 */
struct FObservedPerson
{
	FPersonHandle Handle;
	FString Name;
	FCivilizationHandle Civilization;
	int32 Tile = INDEX_NONE;
	bool bHostile = false;
	bool bDowned = false;
	bool bMonster = false;
	/** 序列：本文明或情报 L2 以上才知道 */
	bool bRankKnown = false;
	ESequenceRank Rank = ESequenceRank::Mortal;
	/** 神性：本文明或情报 L3 以上才知道 */
	bool bDivinityKnown = false;
	float Divinity = 0.0f;
};

/** 周围见过的城 */
struct FObservedCity
{
	FCityHandle Handle;
	FString Name;
	FCivilizationHandle Civilization;
	int32 Tile = INDEX_NONE;
	/** 人口：本文明或情报 L3 以上才知道 */
	bool bPopulationKnown = false;
	int32 Population = 0;
};

/** 一个普通人这回合的局面 */
struct FPersonObservation
{
	int32 Turn = 0;
	FObservedSelf Self;
	TArray<FObservedTile> Tiles;
	TArray<FObservedPerson> People;
	TArray<FObservedCity> Cities;
};

namespace XWObserve
{
	/** 普通人的局面（以自己为圆心；在城里就以城中心为圆心）。人不存在返回空的 */
	XWCORE_API FPersonObservation ObservePerson(const FXWWorld& World, FPersonHandle Person);

	/** 局面 → JSON（字段名英文，内容中文名；格子写 [列, 行]）。bPretty = 换行缩进（开发命令用） */
	XWCORE_API FString ToJson(const FXWWorld& World, const FPersonObservation& Observation, bool bPretty = false);
}
