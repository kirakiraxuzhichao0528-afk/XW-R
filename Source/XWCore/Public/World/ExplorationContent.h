// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Exploration.h"

/**
 * 探索的内容表：只有模板。规则在 `World/Exploration`。
 *
 * - `ExploreTemplates.csv`：一个模板一行（种类、配哪座神迹或哪一类、难度、守卫）；神迹现在只有一套通用的「堕天使」。
 *   神迹不分章；探完的收获看神迹表的 `Reward`（建图时分好的术式，`FLandmarkInstance::RewardSkills`）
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
};

namespace XWExploreContent
{
	XWCORE_API const FExploreTemplateDef* FindTemplate(FName Id);
	/** 挑一个模板：先找配这一座神迹的，再找配这一类的，最后是这一种的通用模板（按 Salt 轮着挑） */
	XWCORE_API const FExploreTemplateDef* PickTemplate(EExploreSiteKind Kind, FName Landmark, FName LandmarkClass, int32 Salt);
}
