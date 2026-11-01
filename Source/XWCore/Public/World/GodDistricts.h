// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/DistrictTypes.h"
#include "World/Modifiers.h"
#include "World/YieldTypes.h"

/**
 * 神的专属区域（2026-11-01 用户定；卡片 LAND.GodSpecials、LAND.Districts）。
 *
 * 一位神一种，替换一种通用区域：主神是这条途径的文明建那种通用区域时，建成就盖上途径（`FDistrict::Pathway`，
 * `FXWWorld::StampUniqueDistricts`），从此它就是专属区域——类型不变（别的系统照旧当它是圣堂、学院……），
 * 名字、半价、多出来的相邻加成（`DistrictAdjacency.csv` 的 `Pathway` 列）与效果（`GodDistricts.csv` 的 `Effects`）按途径读。
 * 效果按城、人交给效果骨架（来源种类 `GodDistrict`），按区域结算的几项（专家、附近的人）由神的特色读 `GetOwnValue`。
 */
struct FGodDistrictDef
{
	FName Id;
	FName Pathway;
	EDistrictType Replaces = EDistrictType::HolySite;
	/** 造价是通用区域的百分之几（文明6 特色区域半价） */
	float CostPct = 50.0f;
	/** 这里每位专家多产的（`SpecialistYields` 列，叠在被替换那种的专家产出上） */
	FYields SpecialistYields;
	/** 解析好的效果条目（`Effects` 列） */
	TArray<FModifierEntry> Entries;
	/** 文字表 `GodDistricts.<Id>.Name` */
	FString DisplayName;
};

namespace XWGodDistricts
{
	XWCORE_API const TArray<FGodDistrictDef>& GetAll();

	/** 这条途径的专属区域（没有返回空） */
	XWCORE_API const FGodDistrictDef* FindByPathway(FName Pathway);

	/** 这个区域是哪种专属区域（没盖途径、或途径的专属区域不替换这种，返回空） */
	XWCORE_API const FGodDistrictDef* FindFor(const FDistrict& District);

	/** 这个区域的专属区域无条件给的某个效果（按区域结算的几项读它；不是专属区域返回 0） */
	XWCORE_API float GetOwnValue(const FDistrict& District, FName Effect);
}
