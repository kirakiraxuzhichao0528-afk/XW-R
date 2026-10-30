// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/ItemTypes.h"

class FXWWorld;
struct FCommandResult;

/**
 * ============================================================================
 * 三级交易的城与人两级（第一版落地 L8c6b，2026-10-28 用户定；方案 Plans/方案草稿/L8c-规则兜底-完整版.md 第二十节）
 * ============================================================================
 *
 * 持有分三级（人、城、国库），交易也分三级：国与国是外交交易（`XWDiplomacy`，不在这里）；
 * 城一级是每座城的「集市」：城库里的道具（装备、安抚物、宝图）挂出来，人用自己的金币买，人身上带的卖给城；
 * 人一级是私下买卖：身上带的道具换金币，卖方当场按估价与好感答。
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 估价 | 外交交易的物价（`XWDiplomacy::ValueDealItem`，按卖方那一国估） |
 * | 集市卖价 | 估价 × 供需系数（`XWCommerce::GetFactor`，L9c T2）×（1 + `Markup`）；外国人再 +（`ForeignMarkup` + `ForeignMarkupPer50` × −关系值 ÷ 50，不低于 `ForeignMarkup`）；买走一份系数 × 1.1 |
 * | 谁能买 | 在城里或站在城边一格的人；外国人：交战、禁运不卖；闭着的城只卖城里的人；给晋升留的不挂（规则兜底登记） |
 * | 卖给城 | 本国的城，按估价 × 供需系数 × `Buyback`，城库不够不收；卖进一份系数 × 0.9 |
 * | 拍卖会 | 挂在拍卖会上的（`XWCommerce::IsOnAuction`）不上集市、不能卖给城 |
 * | 私下买卖 | 同一座城里或地图上相邻；卖方开价 = 估价 ×（1 − 他对买方的好感 ÷ `PrivateAffectionDivisor`，最多让一半）；他恨买方到 `PrivateHateLimit` 不卖；两国的王之间走外交 |
 * 只换道具的位置与主人、金币的持有方，理性不进不出。
 * ============================================================================
 */

struct FMarketParams
{
	float Markup = 0.2f;
	float Buyback = 0.5f;
	float ForeignMarkup = 0.3f;
	float ForeignMarkupPer50 = 0.3f;
	float PrivateAffectionDivisor = 200.0f;
	float PrivateHateLimit = 40.0f;
};

namespace XWMarket
{
	XWCORE_API const FMarketParams& GetParams();

	/** 别的系统登记「这些不挂集市」（规则兜底：给晋升留的安抚物）：从城库的单子里删掉；集市不回头调它们 */
	using FHoldBack = void (*)(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& InOut);
	XWCORE_API void SetHoldBack(FHoldBack Fn);

	/** 这个人在哪座城的集市上：在城里就是那座，站在城中心一格内就是那座；都不是返回空 */
	XWCORE_API FCityHandle GetMarketOf(const FXWWorld& World, FPersonHandle Person);
	/** 这座城集市上挂着的（城库里的道具，句柄序） */
	XWCORE_API void GetListed(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out);
	/** 这件在这座城的集市卖给他多少金币（不能卖返回 −1） */
	XWCORE_API float GetPrice(const FXWWorld& World, FCityHandle City, FItemHandle Item, FPersonHandle Buyer);
	/** 他身上这件卖给这座城得多少金币 */
	XWCORE_API float GetBuyback(const FXWWorld& World, FCityHandle City, FItemHandle Item);
	/** 私下买卖：卖方开价 */
	XWCORE_API float GetAsk(const FXWWorld& World, FPersonHandle Seller, FPersonHandle Buyer, FItemHandle Item);

	/** 指令「买」`MarketBuy`（Issuer 买、Item）、「卖」`MarketSell`（Issuer 卖、Item）、「私下买卖」`TradeItem`（Issuer 买、Target 卖方、Item、Amount 出价，0 = 照开价）的检查与执行 */
	XWCORE_API FCommandResult CheckBuy(const FXWWorld& World, FPersonHandle Buyer, FItemHandle Item);
	XWCORE_API FCommandResult Buy(FXWWorld& World, FPersonHandle Buyer, FItemHandle Item);
	XWCORE_API FCommandResult CheckSell(const FXWWorld& World, FPersonHandle Seller, FItemHandle Item);
	XWCORE_API FCommandResult Sell(FXWWorld& World, FPersonHandle Seller, FItemHandle Item);
	XWCORE_API FCommandResult CheckTrade(const FXWWorld& World, FPersonHandle Buyer, FPersonHandle Seller, FItemHandle Item, float Offer);
	XWCORE_API FCommandResult Trade(FXWWorld& World, FPersonHandle Buyer, FPersonHandle Seller, FItemHandle Item, float Offer);
}
