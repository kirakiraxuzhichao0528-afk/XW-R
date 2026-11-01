// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FXWStarChartData;

/**
 * 三维星位图的话题 `stars`（L9c 界面统一更新 U7，样张 `RawAssets/UIProto/starchart.html`，草稿 `L9a-星位图三维.md`，界面卡 UI.StarChart）。
 * 照 Slate 星位图那份数据（`XWStarChart::Build`）给每颗星：星河、星座、层、花费（含灵感与传播）、投入、还要几回合、前置、状态、解锁、效果、灵感；
 * 每片星河：这一手、在研、志向、每回合产出；星座表。星的位置不进数据，网页按星河 / 星座 / 层算。
 * 页开着（`bOpen`）才给星，关着只给 `valid: false`。指令：`SetResearch`（Id）、`SetStarDirection`（Id 星座、Slot 星河）。
 */
namespace XWWebStarsTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWStarChartData& Data, bool bOpen);
}
