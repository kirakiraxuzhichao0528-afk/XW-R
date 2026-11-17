// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FCommandResult;

/**
 * ============================================================================
 * 供需涨落与拍卖会（第一版落地 L9c T2、T5，2026-10-30 用户定；步骤总表 DevDocs/5-Flow/Plans/L9c-交易与拍卖.md）
 * ============================================================================
 *
 * 【供需涨落】每座城每类货一个系数，基准 1（骑砍 2 的城镇集市）：
 *     货的类：安抚物按品级 × 主属性 · 装备按品级 · 每种奇珍 · 图纸抄本按级 · 宝图一类
 *     在这座城的集市买走 × `BuyFactor`（1.1）、卖进 × `SellFactor`（0.9），夹在 [`FactorMin`, `FactorMax`]
 *     每年年头往 1 回落一半（`YearlyReturn`），离 1 不到 0.01 的删掉
 *     集市卖价 = 估价 × 系数 ×（1 + 加价），卖给城 = 估价 × 系数 × `Market.Buyback`（`XWMarket` 读它）
 *
 * 【拍卖会】全世界一场，`AuctionYears`（3）年一次，在年头那一回合的结算里开拍；不用派人去，「在哪」只是个名字
 *     （第一场开拍时，商路最多的那座城；一样多按城登记序；之后一直用这个名字）。
 *     只有王与城主能参加（城主才能调用城的钱）。拿什么付、拿什么卖：
 *         自己的 `Own`：个人的金币；卖身上带着的
 *         城的 `City`：他管的那座城的库（王管首都 = 国库）；卖城库里的；奇珍按份卖只有王（奇珍只在国库），
 *                     全局唯一那几级的图纸原件也只有王卖（交了本国就没了）；城主买的奇珍进国库
 *     拍品三年里随时交（每人最多 `AuctionLotsPerSeller` 件），开拍时照当时的样子算（东西不在了、卖方不管那座城了，那件作废）；
 *     挂着的不上集市。出价也随时能交、能改（0 = 撤回），开拍时一次算完：
 *         第二高价：出价最高的得，付「第二高的价 + 一档」（一档 = 估价 × `AuctionStep`，至少 1），不超过他自己的出价；
 *         只有一个人出价付起拍价（估价 × `AuctionReserve`）；出价低于起拍价、开拍时钱不够的不算；本国的人不能买本国的
 *         卖方拿 `AuctionSellerShare`（90%），其余 10% 给拍卖会所在城的城主（L9c 交易第二轮；城没了、没城主就消失）
 *     一场记一条编年史（`EChronicleKind::Auction`）；每件成交记一条世界事件 `ItemAuctioned`
 * 只换道具的位置与主人、金币与奇珍的持有方，理性不进不出（抄本、装备不凝固理性；安抚物照搬）。
 * ============================================================================
 */

struct FCommerceParams
{
	float BuyFactor = 1.1f;
	float SellFactor = 0.9f;
	float YearlyReturn = 0.5f;
	float FactorMin = 0.25f;
	float FactorMax = 4.0f;
	int32 AuctionYears = 3;
	float AuctionSellerShare = 0.9f;
	float AuctionReserve = 0.5f;
	float AuctionStep = 0.05f;
	int32 AuctionLotsPerSeller = 3;
};

/** 拍卖会：拿什么付、拿什么卖 */
enum class EAuctionPurse : uint8
{
	Own = 0,   // 自己的钱、身上带着的
	City,      // 他管的那座城（王管首都 = 国库）

	Num
};

/** 拍品是什么 */
enum class EAuctionLotKind : uint8
{
	Item = 0,    // 一件道具（安抚物、装备、图纸抄本、宝图）
	Luxury,      // 几份奇珍（只有王，从国库）

	Num
};

/** 一件拍品 */
struct FAuctionLot
{
	int32 Id = 0;
	EAuctionLotKind Kind = EAuctionLotKind::Item;
	FItemHandle Item;
	/** 奇珍的资源 Id，或原件的术式 Id */
	FName Thing;
	/** 奇珍几份 */
	int32 Units = 0;
	FPersonHandle Seller;
	EAuctionPurse Purse = EAuctionPurse::Own;
	/** 城的：哪座城（交的时候他管的那座） */
	FCityHandle City;
	FCivilizationHandle Civ;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FAuctionLot& L)
	{
		uint8 Kind = (uint8)L.Kind, Purse = (uint8)L.Purse;
		Ar << L.Id << Kind << L.Item << L.Thing << L.Units << L.Seller << Purse << L.City << L.Civ << L.Turn;
		if (Ar.IsLoading()) { L.Kind = (EAuctionLotKind)Kind; L.Purse = (EAuctionPurse)Purse; }
		return Ar;
	}
};

/** 一个出价 */
struct FAuctionBid
{
	int32 Lot = 0;
	FPersonHandle Bidder;
	EAuctionPurse Purse = EAuctionPurse::Own;
	FCityHandle City;
	float Amount = 0.0f;
	/** 自己的钱买来送人（在乎的人晋升用得上）：拍到了交给他；空 = 自己留着 */
	FPersonHandle Recipient;

	friend FArchive& operator<<(FArchive& Ar, FAuctionBid& B)
	{
		uint8 Purse = (uint8)B.Purse;
		Ar << B.Lot << B.Bidder << Purse << B.City << B.Amount << B.Recipient;
		if (Ar.IsLoading()) { B.Purse = (EAuctionPurse)Purse; }
		return Ar;
	}
};

/** 一座城的一类货的供需系数 */
struct FCommerceFactor
{
	FCityHandle City;
	FName Key;
	float Value = 1.0f;

	friend FArchive& operator<<(FArchive& Ar, FCommerceFactor& F) { Ar << F.City << F.Key << F.Value; return Ar; }
};

/** 寄卖（L9c 交易第二轮，用户定 A）：人把身上带的挂到本国一座城的集市；东西还在他身上，卖出时才交给买方 */
struct FConsignment
{
	FItemHandle Item;
	FPersonHandle Seller;
	FCityHandle City;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FConsignment& C) { Ar << C.Item << C.Seller << C.City << C.Turn; return Ar; }
};

/** 世界上交易这一块的状态（进存档） */
struct FWorldCommerce
{
	/** 城登记序、再按货的类登记的先后 */
	TArray<FCommerceFactor> Factors;
	TArray<FAuctionLot> Lots;
	TArray<FAuctionBid> Bids;
	int32 NextLot = 1;
	/** 下一场在哪一回合开拍（0 = 还没定，第一次结算时定） */
	int32 AuctionTurn = 0;
	/** 拍卖会的名字（第一场开拍时定下的那座城的名字）与第几场 */
	FString Venue;
	int32 Held = 0;
	/** 拍卖会所在的那座城（抽成给它的城主，L9c 交易第二轮；城没了抽成照旧消失） */
	FCityHandle VenueCity;
	/** 寄卖（挂的先后，L9c 交易第二轮；个人身上的奇珍在持有的账里，`XWHoldings::GetOwnLuxury`） */
	TArray<FConsignment> Consignments;

	friend FArchive& operator<<(FArchive& Ar, FWorldCommerce& T)
	{
		Ar << T.Factors << T.Lots << T.Bids << T.NextLot << T.AuctionTurn << T.Venue << T.Held;
		Ar << T.VenueCity << T.Consignments;   // 170（L9c 交易第二轮）
		return Ar;
	}
};

namespace XWCommerce
{
	XWCORE_API const FCommerceParams& GetParams();

	// --- 供需涨落（T2）---

	/** 这件道具是哪一类货（空 = 不涨落） */
	XWCORE_API FName GetGoodsKey(const FXWWorld& World, FItemHandle Item);
	/** 奇珍那一类 */
	XWCORE_API FName GetLuxuryKey(FName Resource);
	/** 这座城这一类货现在的系数（没有记录 = 1） */
	XWCORE_API float GetFactor(const FXWWorld& World, FCityHandle City, FName Key);
	/** 在这座城买走一份（× BuyFactor）/ 卖进一份（× SellFactor） */
	XWCORE_API void NoteBought(FXWWorld& World, FCityHandle City, FName Key);
	XWCORE_API void NoteSold(FXWWorld& World, FCityHandle City, FName Key);

	// --- 拍卖会（T5）---

	/** 他能用哪种钱参加：王与城主才能；Own 谁都行（只要是王或城主），City 要他管着一座城；OutCity = 那座城 */
	XWCORE_API bool CanJoin(const FXWWorld& World, FPersonHandle Person, EAuctionPurse Purse, FCityHandle* OutCity = nullptr);
	/** 他管的那座城（王 = 首都；管几座取登记序第一座） */
	XWCORE_API FCityHandle GetGovernedCity(const FXWWorld& World, FPersonHandle Person);
	/** 这件拍品的估价（按卖方那一国估，同集市） */
	XWCORE_API float GetLotValue(const FXWWorld& World, const FAuctionLot& Lot);
	/** 起拍价 */
	XWCORE_API float GetReserve(const FXWWorld& World, const FAuctionLot& Lot);
	XWCORE_API const FAuctionLot* FindLot(const FXWWorld& World, int32 LotId);
	/** 一件拍品当前的最高出价（只给价，不给出价者；没人出价 0；C3 第 20 步） */
	XWCORE_API float GetTopBid(const FXWWorld& World, int32 LotId);
	/** 某国在这件拍品上的出价：这一国的出价人里最高的那一笔（没有 nullptr） */
	XWCORE_API const FAuctionBid* GetBidOf(const FXWWorld& World, int32 LotId, FCivilizationHandle Civ);
	/** 这件道具挂在拍卖会上没有（挂着的不上集市） */
	XWCORE_API bool IsOnAuction(const FXWWorld& World, FItemHandle Item);
	/** 下一场开拍的回合 */
	XWCORE_API int32 GetAuctionTurn(const FXWWorld& World);
	/** 拍卖会的名字（还没开过返回空） */
	XWCORE_API const FString& GetVenue(const FXWWorld& World);
	/** 这个拍品的拍品描述（「安抚物·完美·梦脂」「奇珍 丝绸 × 2」「图纸原件「…」」） */
	XWCORE_API FString DescribeLot(const FXWWorld& World, const FAuctionLot& Lot);

	/**
	 * 指令「交拍品」`AuctionSubmit`（Issuer、Slot = 拿什么卖 `EAuctionPurse`；Item = 道具，或 Id = 奇珍 + Amount 份数，或 Id = 原件的术式）、
	 * 「出价」`AuctionBid`（Issuer、Slot = 拍品 Id、Amount = 出价，0 = 撤回；Tile = 拿什么付 `EAuctionPurse`；Target = 拍到了送给谁，可空）的检查与执行
	 */
	XWCORE_API FCommandResult CheckSubmit(const FXWWorld& World, FPersonHandle Seller, EAuctionPurse Purse, FItemHandle Item, FName Thing, int32 Units);
	XWCORE_API FCommandResult Submit(FXWWorld& World, FPersonHandle Seller, EAuctionPurse Purse, FItemHandle Item, FName Thing, int32 Units);
	XWCORE_API FCommandResult CheckBid(const FXWWorld& World, FPersonHandle Bidder, int32 LotId, EAuctionPurse Purse, float Amount, FPersonHandle Recipient);
	XWCORE_API FCommandResult Bid(FXWWorld& World, FPersonHandle Bidder, int32 LotId, EAuctionPurse Purse, float Amount, FPersonHandle Recipient);

	/** 每回合结算：年头系数回落、个人奇珍的喜悦；清掉失效的寄卖；到了回合开拍，定下一场 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 拍卖会：自己的钱买来送人，拍到了照送礼算（爱好与需求登记，交易不回头调它；L9c 交易第二轮拆环） */
	using FGiftFn = void (*)(FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FItemHandle Item);
	XWCORE_API void SetGiftHook(FGiftFn Fn);
}
