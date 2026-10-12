// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/**
 * 报纸（玩家介入 E-10，规格 12「报纸」，玩法流程第 17 章）。
 *
 * 每 `PeriodTurns` 回合一期大事记：这一段回合里的编年史大事（全部文明）和碎片剧情记录，
 * 按重要度挑最多 `MaxItems` 条。只读世界、不改世界，也不存档——编年史和剧情记录都进存档，打开时现算，读档后每期一样。
 * 大模型复述以后和 E-4b 一起做；现在是规则版：逐条列出现成的句子。
 */

/** 报纸的可调参数（`Params.csv` 的 Newspaper 段，占位） */
struct FNewspaperParams
{
	/** 几回合一期 */
	int32 PeriodTurns = 20;
	/** 每期最多几条 */
	int32 MaxItems = 12;
};

/** 一期里的一条 */
struct FNewspaperItem
{
	int32 Turn = 0;
	/** 编年史按种类表的重要度（1~3），碎片剧情一律 1 */
	int32 Importance = 1;
	/** 编年史的句子 / 「第 n 回合，『文明』：剧情摘要」 */
	FString Text;
	bool bStory = false;
};

/** 一期 */
struct FNewspaperIssue
{
	int32 Number = 0;
	int32 FirstTurn = 0;
	int32 LastTurn = 0;
	TArray<FNewspaperItem> Items;
	/** 这一段一共有几条素材（挑之前） */
	int32 Candidates = 0;
};

namespace XWNewspaper
{
	/** 出过几期：回合走过 PeriodTurns 的倍数才算一期（第 n 期管第 (n−1)×P+1 ~ n×P 回合） */
	XWCORE_API int32 GetPublishedCount(const FXWWorld& World);

	/** 算第 Number 期（从 1 数）；还没出刊或期号不对返回 false。重要度高的在前，同重要度先排旧的，取前 MaxItems 条 */
	XWCORE_API bool BuildIssue(const FXWWorld& World, int32 Number, FNewspaperIssue& Out);
}
