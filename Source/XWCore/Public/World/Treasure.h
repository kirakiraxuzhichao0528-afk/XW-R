// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 挖宝：秘藏神谕与藏宝点（2026-09-26，ER-6-7）。规格见 `附表/安抚物.md`「挖宝」。
 *
 * ```
 * 圣地项目「秘藏神谕」挂满 5 回合 → 首都的库里多一卷秘藏神谕（道具）
 *   → 图上只有坐标：项目那座城 12 格内、走得到的陆地
 *   → 派本文明的人站到那一格，探查 2 回合
 *   → 揭晓类型、做判定 → 开出一件安抚物（普通 / 优秀），图用掉
 * ```
 *
 * 远古只有前三种（土穴 / 弃村 / 浅窟），都不用打仗。
 */

/** 藏宝点类型（远古三种） */
enum class ETreasureKind : uint8
{
	Pit = 0,    // 土穴：不判定，必得，只出普通
	Village,    // 弃村：力量、敏捷取高判一次 → 过了才拿得到，没过什么都没有
	Grotto,     // 浅窟：耐力、敏捷各判一次 → 都过才拿得到；没过什么都没有，并掉 10 神性进伤兵池
	Wreck,      // 沉船（ER-6-11g pre-2）：只在水格；耐力、智力取高判一次 → 过了才拿得到
	Barrow,     // 古冢（远古收尾盘点 R4）：任意陆地；第一次探查揭晓 → 刷守墓者；守墓者死后再探查必得，不判定

	Num
};

XWCORE_API const TCHAR* GetTreasureKindName(ETreasureKind Kind);
XWCORE_API const TCHAR* GetTreasureKindId(ETreasureKind Kind);   // 英文 Id（日语版 T-1a）

/** 一处藏宝点。一卷图对一处；图用掉，这一处就没了 */
struct FTreasureSite
{
	int32 Tile = INDEX_NONE;
	ETreasureKind Kind = ETreasureKind::Pit;

	/** 指向它的那卷秘藏神谕 */
	FItemHandle Map;

	/** 正在探查的人；没人在探就是空 */
	FPersonHandle Explorer;
	int32 ExploreTurns = 0;

	/** 古冢：第一次探查揭晓过了（守墓者已经刷出来） */
	bool bRevealed = false;

	/** 古冢的守墓者（死了句柄就找不到人） */
	FPersonHandle Guardian;

	friend FArchive& operator<<(FArchive& Ar, FTreasureSite& Site)
	{
		uint8 RawKind = (uint8)Site.Kind;
		Ar << Site.Tile;
		Ar << RawKind;
		if (Ar.IsLoading()) { Site.Kind = (ETreasureKind)RawKind; }
		Ar << Site.Map;
		Ar << Site.Explorer;
		Ar << Site.ExploreTurns;
		Ar << Site.bRevealed;   // ⭐ 2026-10-02（R4 古冢）—— 58 → 59
		Ar << Site.Guardian;
		return Ar;
	}
};

enum class EExploreResult : uint8
{
	Ok = 0,
	NoPerson,        // 人不存在或已倒下
	NotAMap,         // 这件道具不是秘藏神谕，或找不到它指的藏宝点
	NotYourMap,      // 图不在这个人所属文明的城里
	NotOnSite,       // 人没站在藏宝点上
	AlreadyExploring,
	GuardianAlive,   // 古冢的守墓者还活着

	Num
};

/** 挖宝的可调参数（数值在 `Params.csv` 的 Treasure 段） */
struct FTreasureParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Treasure 段（ER-6-10D D-6），这里只有字段与说明

	/** 藏宝点离挂项目那座城最远几格（远古限制，以后放开到全世界） */
	int32 SearchRadius;

	/** 探查要站满几回合 */
	int32 ExploreTurnsNeeded;

	/** 浅窟判定没过掉多少神性（全部进伤兵池） */
	float GrottoFailDivinityLoss;

	/** 拿到之后是优秀的几率（百分数；否则普通。土穴只出普通）（ER-6-11g pre-2，用户定 20，占位） */
	float FineChance;

	/** 陆地开类型时古冢的权重（其他各 1；用户定 0.5） */
	float BarrowWeight;

	/** 守墓者的物种 Id（Monsters.csv） */
	FName BarrowGuardian;

	/** 古冢从第几个时代起有几率出无暇（之前只出优秀；0 = 远古） */
	int32 BarrowFlawlessFromEra;

	/** 到了那个时代，古冢出无暇的几率（百分数，否则优秀） */
	float BarrowFlawlessChance;
};

namespace XWTreasure
{
	/** 藏宝图的道具 Id */
	XWCORE_API FName GetMapDefId();

	/** 判定成功率 = (属性 − 8) ÷ 10，夹在 10%~95% */
	XWCORE_API float GetCheckChance(float Attribute);

	/**
	 * 给这座城出一卷秘藏神谕：在城 `SearchRadius` 格内挑一处走得到的陆地当藏宝点，图放进本文明首都的库。
	 * @return 图的句柄；没有候选格、没有首都或首都库满了返回空（调用方可以下回合再试）
	 */
	XWCORE_API FItemHandle CreateMap(FXWWorld& World, FCityHandle City);

	/**
	 * 这座城能放藏宝点的格（ER-6-11g pre-2）：`SearchRadius` 格内、从市中心走得到的格；文明点亮了近海涉水，
	 * 能涉水的水格也算、也能穿过；大洋这类对不上安抚物种类的格不算；已有藏宝点的格不算
	 */
	XWCORE_API void GetCandidateTiles(const FXWWorld& World, FCityHandle City, TArray<int32>& Out);

	/** 在指定格放一处藏宝点（场景与命令用）；Kind = Num 表示按那一格随机挑。图进首都库，返回图 */
	XWCORE_API FItemHandle CreateMapAt(FXWWorld& World, FCityHandle City, int32 Tile, ETreasureKind Kind = ETreasureKind::Num);

	/** 这卷图指的藏宝点；不是图或找不到返回 nullptr */
	XWCORE_API const FTreasureSite* FindSiteOfMap(const FXWWorld& World, FItemHandle Map);

	XWCORE_API const TCHAR* GetExploreResultName(EExploreResult Result);

	/** 让这个人开始探查这卷图指的藏宝点：他要站在那一格上，图要在他文明的城里 */
	XWCORE_API EExploreResult StartExplore(FXWWorld& World, FPersonHandle Person, FItemHandle Map);

	/** 探查的检查（不改世界；AI 第 b2 步抽出来，`StartExplore` 先调它） */
	XWCORE_API EExploreResult CanStartExplore(const FXWWorld& World, FPersonHandle Person, FItemHandle Map);

	/** 每回合：站着的人探查 +1，满了结算；人走开 / 倒下，这次探查作废 */
	XWCORE_API void TickExplore(FXWWorld& World);
}
