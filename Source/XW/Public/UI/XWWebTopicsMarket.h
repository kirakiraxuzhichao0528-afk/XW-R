// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 集市页的话题 `market`（L9c 界面统一更新 U6，用户定 11-01：买卖合成一个「集市」页，三页签 买 / 卖·寄卖 / 拍卖会）。
 * 谁来买卖：王与主角、神授的人（玩家能直接下令的人），控制器记着挑的是谁（动作 `market.buyer`）。
 * 页开着（`bOpen`）才列货：他够得着的集市（本国、同盟、开放边界）挂着的件与奇珍、他身上带的（卖给城 / 寄卖）、拍卖会的拍品与他的出价。
 * 不管开没开都给 `result`：最近一场拍卖会（开拍那回合与下一回合），网页弹结果卡。
 */
namespace XWWebMarketTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Buyer, bool bOpen);
}
