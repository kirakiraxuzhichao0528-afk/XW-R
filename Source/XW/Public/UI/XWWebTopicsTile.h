// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 「看这一格」小卡的话题 `tile`（第一版落地 L9a-14 补，用户定 1 甲；界面卡 UI.MapOverlay，数据桥见 `UI/XWWebUI.h`）。
 * 地图右键菜单点「看这一格」，控制器记下格与菜单的位置（视口里的比例 `At`），登记成本局话题。
 * 没探明的格只给「还没探明」；探明了给地形、产出（按本国的研究）、资源、水、改良或工地、归属的城、看得见时站着谁、本国知道的探索点。
 */
namespace XWWebTileTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FVector2f At);
}
