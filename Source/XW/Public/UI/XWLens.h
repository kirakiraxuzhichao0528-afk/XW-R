// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "UI/XWMapHighlights.h"

class FXWWorld;

/** 透镜（玩家介入 E-1）：同一时间只开一种 */
enum class EXWLens : uint8 { None = 0, Improve, Faith, Posts, Num };   // Posts：岗位透镜（L9c 神授，谁在耕哪块、谁当专家、锁没锁）

/** 开发命令与日志用的英文 Id */
XW_API const TCHAR* GetLensId(EXWLens Lens);

/** 一圈描边（信仰透镜画外神的呓语圈） */
struct FXWLensRing
{
	FName Id;
	TArray<int32> Tiles;
	FLinearColor Color = FLinearColor::White;
};

/** 一种透镜在地图上要画的东西：格子填色、格上标字、描边圈、悬停卡的几行 */
struct FXWLensData
{
	EXWLens Lens = EXWLens::None;
	TMap<int32, FLinearColor> Fills;
	TArray<FXWHighlightMarker> Markers;
	TArray<FXWLensRing> Rings;
	TMap<int32, TArray<FString>> Hover;
};

namespace XWLens
{
	/** 按犹格文明的认知现算一种透镜（改良：本国领土；信仰：见过城中心的城 + 外神的呓语圈） */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Civ, EXWLens Lens, FXWLensData& Out);
	/** 一位神在透镜上的颜色（按句柄序号取，九位神各不相同） */
	XW_API FLinearColor GodColor(FGodHandle God, float Alpha = 1.0f);
	/** 一座城的信仰构成：「信犹格 3 · 无信仰 5 · 信哈斯塔 1」（本国的城，城市面板也用） */
	XW_API FString DescribeCityFaith(const FXWWorld& World, FCityHandle City);
}
