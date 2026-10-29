// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

struct FXWPromoteData;
struct FXWCraftData;

/**
 * 晋升弹窗与打造弹窗的话题 `promote` / `craft`（第一版落地 L9a-15 O4；界面卡 UI.PromotePanel、UI.CraftPanel，数据桥见 `UI/XWWebUI.h`）。
 * 弹窗的状态在控制器手里（`PromoteState` / `CraftState`），由控制器登记成本局话题：照 `XWPromotePanel::Build` / `XWCraftPanel::Build` 算好的拼 JSON。
 * 网页点了回 `promote.act 代码 序号` / `craft.act 代码 序号`，和 Slate 弹窗同一套代码（见 `FOnXWPromoteAction`、`FOnXWCraftAction`）；关 = `promote.close` / `craft.close`。
 */
namespace XWWebPromoteTopic
{
	XW_API TSharedPtr<FJsonObject> BuildPromote(const FXWPromoteData& Data, bool bOpen);
	XW_API TSharedPtr<FJsonObject> BuildCraft(const FXWCraftData& Data, bool bOpen);
}
