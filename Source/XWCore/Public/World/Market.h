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
 * | 全国集市（L9c 交易第二轮，用户定 3） | 本国的人在哪都能买本国任何一座城集市上的东西（东西当场到他身上）；同盟、对方给我们开放了边界的外国人也一样；别的外国人买不了（L9c 货物流通收拢 G3，用户定：国与国看同盟与开放边界）；没有国籍的人要站在城里或城边一格 |
 * | 寄卖（用户定 A） | 人把身上带的安抚物、装备、图纸抄本挂到本国一座城的集市，价同上，卖出后他拿 `ConsignSellerShare`，其余进城库；挂着随时能撤，东西离开他身上就作废 |
 * | 奇珍（用户定 4 乙） | 首都集市挂国库每种超过 `LuxuryKeep` 份的份数；人按份买，存在他身上（`XWHoldings::GetOwnLuxury`） |
 * | 战略资源（L9c 货物流通收拢 G3，用户定） | 首都集市挂国库每种超过 `StrategicKeep` 份的份数；按份买，进买家本国的库存（替本国打造用，不进个人）；没有国籍的人不能买 |
 * 只换道具的位置与主人、金币与奇珍的持有方，理性不进不出。
 * ============================================================================
 */

struct FMarketParams
{
	float Markup = 0.2f;
	float Buyback = 0.5f;
	float ForeignMarkup = 0.3f;
	float ForeignMarkupPer50 = 0.3f;
	/** 寄卖：卖出后卖方拿这么多，其余进那座城的库（L9c 交易第二轮，用户定 A） */
	float ConsignSellerShare = 0.9f;
	/** 首都集市上挂的奇珍：每种留这么多份不卖（L9c 交易第二轮，同拍卖会的留几份） */
	int32 LuxuryKeep = 2;
	/** 首都集市挂战略资源：国库每种留这么多份不卖（够本国两次打造，一件 6 份；L9c 货物流通收拢 G3） */
	int32 StrategicKeep = 12;
};

namespace XWMarket
{
	XWCORE_API const FMarketParams& GetParams();

	/** 别的系统登记「这些不挂集市」（规则兜底：给晋升留的安抚物）：从城库的单子里删掉；集市不回头调它们 */
	using FHoldBack = void (*)(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& InOut);
	XWCORE_API void SetHoldBack(FHoldBack Fn);

	/** 这个人在哪座城的集市上：在城里就是那座，站在城中心一格内就是那座；都不是返回空 */
	XWCORE_API FCityHandle GetMarketOf(const FXWWorld& World, FPersonHandle Person);
	/** 他能不能在这座城的集市买（全国集市：本国、同盟、对方开放了边界的不用走过去；别的外国人要站在那里） */
	XWCORE_API bool CanReach(const FXWWorld& World, FPersonHandle Buyer, FCityHandle City);
	/** 这件货单独对所有国开放（完美、神话两档理性之叶；不看边界与同盟，外国人照常加价，交战、禁运照旧买不了；用户 11-15 第 58 问乙） */
	XWCORE_API bool IsOpenGoods(const FXWWorld& World, FItemHandle Item);
	/** 他能买的集市（城登记序：本国的、同盟与开放边界那几国的、他站着的那一座） */
	XWCORE_API void GetMarketsFor(const FXWWorld& World, FPersonHandle Buyer, TArray<FCityHandle>& Out);
	/** 这件挂在哪座城的集市（城库里的就是那座；寄卖的是寄卖的那座）；没挂返回空 */
	XWCORE_API FCityHandle GetListingCity(const FXWWorld& World, FItemHandle Item);
	/** 是不是寄卖着（还有效：东西还在卖方身上） */
	XWCORE_API bool IsConsigned(const FXWWorld& World, FItemHandle Item);

	/** 寄卖 `MarketConsign`（Issuer、Item、City；bFlag = 撤回）的检查与执行 */
	XWCORE_API FCommandResult CheckConsign(const FXWWorld& World, FPersonHandle Seller, FItemHandle Item, FCityHandle City, bool bWithdraw);
	XWCORE_API FCommandResult Consign(FXWWorld& World, FPersonHandle Seller, FItemHandle Item, FCityHandle City, bool bWithdraw);

	/** 奇珍：这座城的集市上这种挂着几份（只有首都：国库超过留几份的，去掉挂在拍卖会上的）；一份卖他多少 */
	XWCORE_API int32 GetLuxuryOnSale(const FXWWorld& World, FCityHandle City, FName Resource);
	XWCORE_API float GetLuxuryPrice(const FXWWorld& World, FCityHandle City, FName Resource, FPersonHandle Buyer);
	/** 战略资源一份的价（个人打造照这个付给城库） */
	XWCORE_API float GetStrategicPrice(const FXWWorld& World, FCityHandle City, FName Resource, FPersonHandle Buyer);
	/** 买奇珍（指令 `MarketBuy` 带 Id = 奇珍、City、Amount = 份数） */
	/** bCityFunds（指令 `MarketBuy` 的 Slot = 1）：拿他管的那座城的库付（王 = 国库），只有王与城主；战略资源进本国库存，奇珍进国库（L9c 货物流通收拢 G4，打造缺料去集市买） */
	XWCORE_API FCommandResult CheckBuyLuxury(const FXWWorld& World, FPersonHandle Buyer, FCityHandle City, FName Resource, int32 Units, bool bCityFunds = false);
	XWCORE_API FCommandResult BuyLuxury(FXWWorld& World, FPersonHandle Buyer, FCityHandle City, FName Resource, int32 Units, bool bCityFunds = false);
	/** 当场从集市买来用（个人打造：安抚物、奇珍、战略资源），钱进那座城的库、动供需系数；不检查，调用方先算好钱 */
	XWCORE_API void PayCity(FXWWorld& World, FPersonHandle Buyer, FCityHandle City, float Gold, FName GoodsKey, FName Reason);
	/** 这座城集市上挂着的（城库里的道具，句柄序） */
	XWCORE_API void GetListed(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out);
	/** 同 GetListed，但不过「给晋升留的」那一道（`SetHoldBack`，它只挪安抚物）：只看装备的地方用，装备一件不差、先后一样（性能，数值统一调 11-13：每城每次都要把全国能升的人试一遍）；不进缓存 */
	XWCORE_API void GetListedIgnoringHoldBack(const FXWWorld& World, FCityHandle City, TArray<FItemHandle>& Out);
	/**
	 * 在这个作用域里 GetListed 每座城只算一次（L9c 地图 M4：派人树「交易」「装备」每人每城都重算一遍，城库要扫全部道具、给晋升留件要扫全国的人）。
	 * 任何一条令执行完（XWCommand::Issue）就作废重算，所以结果和不缓存逐条一致；只在只靠下令改世界的地方开
	 */
	struct XWCORE_API FListedCacheScope
	{
		FListedCacheScope();
		~FListedCacheScope();
		FListedCacheScope(const FListedCacheScope&) = delete;
		FListedCacheScope& operator=(const FListedCacheScope&) = delete;
	private:
		TMap<FCityHandle, TArray<FItemHandle>> Cache;
		bool bOwner = false;
	};
	XWCORE_API void InvalidateListedCache();
	/** 只作废这一城的（在集市买只动挂着那件的城与买家本国的首都：首都库的件、给晋升留件看买家身上带的；L9c 货物流通收拢的性能修） */
	XWCORE_API void InvalidateListedCacheOf(FCityHandle City);
	/** 挂单缓存的版本：开了缓存作用域时每次作废（全部或一城）都变；没开返回 INDEX_NONE（调用方别缓存）。别处按它缓存挂单算出来的东西（2.0 落地 B10 性能） */
	XWCORE_API int32 GetListedCacheStamp();
	/** 这件在这座城的集市卖给他多少金币（不能卖返回 −1） */
	XWCORE_API float GetPrice(const FXWWorld& World, FCityHandle City, FItemHandle Item, FPersonHandle Buyer);
	/** 他身上这件卖给这座城得多少金币 */
	XWCORE_API float GetBuyback(const FXWWorld& World, FCityHandle City, FItemHandle Item);
	/** 估价（这座城那一国估的，卖价、收购价的底；C3 第 20 步集市卖价悬停，只读） */
	XWCORE_API float GetValue(const FXWWorld& World, FCityHandle City, FItemHandle Item);

	/** 指令「买」`MarketBuy`（Issuer 买、Item）、「卖」`MarketSell`（Issuer 卖、Item）的检查与执行（私下买卖 L9c 货物流通收拢 G2 删了，寄卖接替） */
	/** bCityFunds：同 CheckBuyLuxury，买到的进首都的库（国库，全国打造从这里挑料） */
	XWCORE_API FCommandResult CheckBuy(const FXWWorld& World, FPersonHandle Buyer, FItemHandle Item, bool bCityFunds = false);
	XWCORE_API FCommandResult Buy(FXWWorld& World, FPersonHandle Buyer, FItemHandle Item, bool bCityFunds = false);
	XWCORE_API FCommandResult CheckSell(const FXWWorld& World, FPersonHandle Seller, FItemHandle Item);
	/**
	 * 采买（内容审核第 1 批）：王用国库在这座城买，花到预算为止。Goods 是道具种类（Appeasement / Equipment）或奇珍、战略资源的 Id；
	 * 集市上挂着的按价从便宜的买起，这座城开着拍卖会的照预算代出价（拍到的照拍卖会进库）。返回买到、出了价的件数
	 */
	XWCORE_API int32 BuyFor(FXWWorld& World, FPersonHandle King, FCityHandle City, FName Goods, float Budget);
	XWCORE_API FCommandResult Sell(FXWWorld& World, FPersonHandle Seller, FItemHandle Item);
}
