// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 奈亚拉托提普（2.0 落地 B1-10，世界构造第五节「奈亚」；卡 `DevDocs/2-Systems/GODS/外神.md`）
 * ============================================================================
 *
 * 一个看不见的世界行动者：不在地图上、杀不死、没有面板（汇总第 11 条甲）。B1 只有存在与藏匿：
 *   - 自己的随机流 `EXWRandom::Nyarlathotep`（`C0-04`，加在流的末尾，不打乱别的流）；
 *   - 「藏了什么」：亚当与主角的往来、救出亚当。犹格的神谕与不满不读这些（犹格不知道）；
 *   - 附身记录：B1 是空的，附身、挑战争、阻止晋升 B8 写。
 * ============================================================================
 */

/** 藏起来的事 */
enum class ENyarHidden : uint8
{
	AdamLink = 0,   // 亚当与主角的往来：借权能、透神性、救命（Who = 主角）
	AdamFreed,      // 亚当被救出来了（Who = 亚当）
	Possession,     // 奈亚附身在这个人身上（Who = 宿主；2.0 落地 B8-12）
	Num
};

XWCORE_API const TCHAR* GetNyarHiddenId(ENyarHidden Kind);

struct FNyarHiddenEntry
{
	ENyarHidden Kind = ENyarHidden::Num;
	/** 第一次藏的回合、最近一次的回合、藏了几次 */
	int32 FirstTurn = INDEX_NONE;
	int32 LastTurn = INDEX_NONE;
	int32 Count = 0;
	FPersonHandle Who;

	friend FArchive& operator<<(FArchive& Ar, FNyarHiddenEntry& E)
	{
		uint8 K = (uint8)E.Kind;
		Ar << K;
		E.Kind = (ENyarHidden)K;
		Ar << E.FirstTurn << E.LastTurn << E.Count << E.Who;
		return Ar;
	}
};

/** 附身（2.0 落地 B8-12）：宿主、从哪年到哪年、想打的那一国 */
struct FNyarPossession
{
	FPersonHandle Host;
	int32 StartTurn = INDEX_NONE;
	int32 EndTurn = INDEX_NONE;
	FCivilizationHandle TargetCiv;

	friend FArchive& operator<<(FArchive& Ar, FNyarPossession& P)
	{
		Ar << P.Host << P.StartTurn << P.EndTurn << P.TargetCiv;
		return Ar;
	}
};

/**
 * 奈亚附身的数（`Params.csv` 的 Nyar 段；2.0 落地 B8-12，世界构造第十二节 7、第十三节；数是占位，同 model_world.py 的 NYAR_GAP）
 */
struct FNyarParams
{
	/** 第几年起附身 */
	int32 FirstYear = 50;
	/** 两次附身之间隔几年（在这两个数之间掷） */
	int32 GapMin = 15;
	int32 GapMax = 30;
	/** 附身几年 */
	int32 StayMin = 3;
	int32 StayMax = 5;
	/** 挑宿主：两国之间的怨到这么多才算关系紧张 */
	float TenseGrievance = 40.0f;
	/** 附身那年宿主的国对那一国记的怨（走开战理由「恨」） */
	float HatredAdd = 60.0f;
};

/** 存档一段 `Nyarlathotep` */
struct FNyarlathotepState
{
	TArray<FNyarHiddenEntry> Hidden;
	TArray<FNyarPossession> Possessions;
	/** 下一次附身最早哪一年（-1 = 还没定） */
	int32 NextYear = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FNyarlathotepState& S)
	{
		Ar << S.Hidden << S.Possessions << S.NextYear;
		return Ar;
	}
};

namespace XWNyarlathotep
{
	/**
	 * 每年一次（2.0 落地 B8-12）：到了年份就挑一个关系紧张的国的王附身几年——他真心想对那一国开战，
	 * 附身那年他的国对那一国记一笔大怨（开战理由「恨」），心声照实；附身期间不直接让任何晋升判定失败。
	 * 附身照满年数才走（用户 11-08 照甲：不能被提前救出）。快成准神的天使身边的人那一支等 B6 的晋升链
	 */
	XWCORE_API void TickYear(FXWWorld& World);
	// 保留：B6 奈亚对快成准神的天使那一支、C 段心声读附身
	/** 这个人现在是不是被附身 */
	XWCORE_API bool IsPossessed(const FXWWorld& World, FPersonHandle Person);

	/** 藏一件事（同一种同一个人只记一条，次数累加） */
	XWCORE_API void Hide(FXWWorld& World, ENyarHidden Kind, FPersonHandle Who);
	/** 藏过这件事没有（开发命令、解封时读） */
	XWCORE_API bool IsHidden(const FXWWorld& World, ENyarHidden Kind);
	XWCORE_API const FNyarHiddenEntry* FindHidden(const FXWWorld& World, ENyarHidden Kind);
}
