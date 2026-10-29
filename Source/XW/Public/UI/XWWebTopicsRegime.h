// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Dom/JsonObject.h"

class FXWWorld;
struct FXWPolicySelection;

/**
 * 体制与朝廷页的话题 `regime`（第一版落地 L9a-8；界面卡 UI.PolicyPanel，数据桥见 `UI/XWWebUI.h`）。
 * 用户定 B2 甲「一页看全」：把 Slate 体制面板三页（政体与职位、方略与圣训、教会）各按 `XWPolicyPanel::Build` 算一遍并起来，
 * 换人的选择（`Sel.ReplaceHolder`）在控制器手里，所以由控制器登记成本局话题。网页点了回 `regime.* 页 序号`，控制器先切到那一页再走原来的处理。
 * 再补 Slate 没有的：国策（槽、立着的、在推的、能立的）、派系、三级持有与截留 / 贪 / 查出。
 */
namespace XWWebRegimeTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWPolicySelection& Sel);
}
