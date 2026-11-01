// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SEditableTextBox;

/**
 * 选首都界面（玩家介入 A-4c）的三块：顶部横幅、跟着鼠标的悬停卡片、确认卡。
 * 文字都是界面上的固定说明；犹格说的话在剧情表（顾问「顾问.选首都」）。
 */

/** 一格的信息（悬停卡片、确认卡共用；由 PlayerController 从世界里取好） */
struct FXWTileInfo
{
	int32 Tile = INDEX_NONE;
	/** 「平原 · 丘陵 · 森林」这样的一行 */
	FString Terrain;
	/** 产出（看不见的资源不算） */
	FString Yields;
	/** 看得见的资源；没有为空 */
	FString Resource;
	/** 临淡水 / 临海 */
	FString Water;
	float Score = 0.0f;
	/** 推荐城址的名次（1 起；不是推荐为 0） */
	int32 Rank = 0;
	/** 不能建的原因；能建为空 */
	FString WhyNot;
};

