// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

struct FXWDealTableData;

/**
 * 谈判桌的话题 `deal`（第一版落地 L9a-9 补，用户定「现在做」；界面卡 UI.DealTable，数据桥见 `UI/XWWebUI.h`）。
 * 桌上的状态在控制器手里（`DealState`），由控制器登记成本局话题：照 `XWDealTable::Build` 算好的（`Data`）拼 JSON。
 * 网页点了回 `deal.act 代码 序号`，和 Slate 谈判桌同一套代码：0 / 1 从我方 / 对方的池里放、2 / 3 从桌上拿下、10 提出、11 让它更公平、12 清空、20 / 21 答应 / 拒绝对方提来的、22 改一改再提。
 */
namespace XWWebDealTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWDealTableData& Data, bool bOpen);
}
