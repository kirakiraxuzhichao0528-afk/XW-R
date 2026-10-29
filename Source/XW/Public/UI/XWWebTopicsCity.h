// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Dom/JsonObject.h"

class FXWWorld;
struct FXWCityPanelData;

/**
 * 城市面板的话题 `city`（第一版落地 L9a-7；界面卡 UI.CityPanel，数据桥见 `UI/XWWebUI.h`）。
 * 选中的城在控制器手里，由控制器登记成本局话题（`SetLocalTopic`），这里只管拼 JSON：
 * 按钮、各页的行照 `XWCityPanel::Build` 算好的（`Data`，网页点了回 `city.entry 序号`，和 Slate 面板走同一条路），
 * 再补网页要的结构：七种产出的数、关着的人、灾害、建城规划与献策、集市挂着的、年账。
 */
namespace XWWebCityTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWCityPanelData& Data);
}
