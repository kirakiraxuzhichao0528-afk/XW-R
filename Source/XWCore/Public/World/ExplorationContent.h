// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Exploration.h"

/**
 * 探索的内容表（第一版落地 L5d；2.0 落地 B2-6 起只剩模板）。规则在 `World/Exploration`。
 *
 * - `ExploreTemplates.csv`：一个模板一行（种类、配哪座神迹或哪一类、难度、守卫、奖池标签）；神迹现在只有一套通用的「堕天使」
 * 奖池用差事骨架的 `RewardPools.csv`（标签 `Explore.<种类>`，按标签抽，`C0-12`）。
 * 原来的章节 `ExploreChapters.csv`、选择 `ExploreChoices.csv` 2.0 落地 B2-6 删了（神迹不再分章）
 */

struct FExploreTemplateDef
{
	FName Id;
	FString DisplayName;
	EExploreSiteKind Kind = EExploreSiteKind::Wonder;
	/** 神迹：配哪一座（神迹表 Id）或哪一类（ELandmarkClass Id）；空 = 这一种的通用模板 */
	FName Match;
	int32 Difficulty = 1;
	/** 刷哪几种守卫（怪物表 Id；按难度从里面挑档对得上的，没有就挑出没「守卫」那一档的） */
	TArray<FName> Guardians;
	/** 办成后从奖池抽带这个标签的条目 */
	FName RewardTag;
};

namespace XWExploreContent
{
	XWCORE_API const FExploreTemplateDef* FindTemplate(FName Id);
	/** 挑一个模板：先找配这一座神迹的，再找配这一类的，最后是这一种的通用模板（按 Salt 轮着挑） */
	XWCORE_API const FExploreTemplateDef* PickTemplate(EExploreSiteKind Kind, FName Landmark, FName LandmarkClass, int32 Salt);
}
