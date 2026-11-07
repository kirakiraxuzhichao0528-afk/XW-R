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

/** 附身（B8 写；B1 只留位子） */
struct FNyarPossession
{
	FPersonHandle Host;
	int32 StartTurn = INDEX_NONE;
	int32 EndTurn = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FNyarPossession& P)
	{
		Ar << P.Host << P.StartTurn << P.EndTurn;
		return Ar;
	}
};

/** 存档一段 `Nyarlathotep` */
struct FNyarlathotepState
{
	TArray<FNyarHiddenEntry> Hidden;
	TArray<FNyarPossession> Possessions;

	friend FArchive& operator<<(FArchive& Ar, FNyarlathotepState& S)
	{
		Ar << S.Hidden << S.Possessions;
		return Ar;
	}
};

namespace XWNyarlathotep
{
	/** 藏一件事（同一种同一个人只记一条，次数累加） */
	XWCORE_API void Hide(FXWWorld& World, ENyarHidden Kind, FPersonHandle Who);
	/** 藏过这件事没有（开发命令、解封时读） */
	XWCORE_API bool IsHidden(const FXWWorld& World, ENyarHidden Kind);
	XWCORE_API const FNyarHiddenEntry* FindHidden(const FXWWorld& World, ENyarHidden Kind);
}
