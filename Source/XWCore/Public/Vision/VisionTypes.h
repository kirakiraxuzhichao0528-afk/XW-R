// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * ============================================================================
 * 视野与情报的类型
 * ============================================================================
 */

/** 迷雾三态 */
enum class ETileVisibility : uint8
{
	/** 从未看见过。全黑 */
	Unexplored = 0,

	/** 曾经看见过，此刻看不到。显示**最后一次看到的样子** */
	Explored,

	/** 此刻正被看见 */
	Visible,

	Num
};


/**
 * 五层情报体系。
 */
enum class EIntelLayer : uint8
{
	/** L1 地理：地形、河流、资源、神迹位置 */
	Geography = 0,

	/** L2 表层：城市位置、军队、信奉哪位神、大致强弱；王是谁、对方对我的关系值 */
	Surface,

	/** L3 内政：产出、科技进度、神性载量与疯狂程度；首都国库、在研节点。外交来源最高给到这一层 */
	Domestic,

	/** L4 心智：非凡单位的性格、意图、内心独白。玩家成长的核心动机——外交给不到，只能额外授予（犹格、间谍） */
	Mind,

	/** L5 预兆：未来倾向、即将触发的剧情 */
	Omen,

	Num
};

XWCORE_API const TCHAR* GetIntelLayerName(EIntelLayer Layer);
XWCORE_API const TCHAR* GetIntelLayerId(EIntelLayer Layer);   // 英文 Id


/** 视野参数 */
struct FVisionParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Vision 段，这里只有字段与说明

	/** 基础视野半径 */
	int32 BaseSightRadius;

	/** 站在丘陵上的加成 */
	int32 HillsSightBonus;

	/** 站在山脉上的加成（虽然目前进不去山，留着给将来的飞行/神术单位） */
	int32 MountainSightBonus;

	/**
	 * 没有视线遮挡（文明6 里森林与丘陵会挡住其后的视线，要逐格做视线投射）。
	 *    只算半径 —— AI 误判的主要来源是"没去看"，而不是"被挡住"。
	 */
};


/**
 * 「我上次看到这格有谁」。
 *
 * **这是 AI 误判的主要来源。**
 *   敌人早就绕走了，但 AI 的记忆里他还在老地方 ——
 *   于是 AI 会基于过时的情报做决策，然后犯错。而 AI 犯错正是斗蛐蛐的看点。
 */
struct FLastKnownOccupant
{
	/** 有没有关于这格的记忆 */
	bool bHasKnowledge = false;

	/** 上次看到时，这格上的人属于哪个文明。无人时为无效句柄 */
	FCivilizationHandle Civilization;

	/** 上次看到时这格上有几个人 */
	int32 PersonCount = 0;

	/** 上次看到是第几回合 */
	int32 LastSeenTurn = -1;

	/** 上次看到时这格上有人吗 */
	bool WasOccupied() const { return bHasKnowledge && PersonCount > 0; }

	friend FArchive& operator<<(FArchive& Ar, FLastKnownOccupant& Occupant)
	{
		Ar << Occupant.bHasKnowledge;
		Ar << Occupant.Civilization;
		Ar << Occupant.PersonCount;
		Ar << Occupant.LastSeenTurn;
		return Ar;
	}
};
