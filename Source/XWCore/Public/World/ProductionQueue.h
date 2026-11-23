// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "World/ProductionItem.h"

class FCityRegistry;
struct FCity;
class FDistrictRegistry;
class FEntityRegistry;
class FProgressTreeSet;
class FHexGrid;
class FWorldMap;

/**
 * ============================================================================
 * 生产队列与金币购买
 * ============================================================================
 *
 * 【单队列】
 *   保持单队列，产能差距靠别的方式补。
 *   玩家单城、AI 无限扩城，产能中期差十倍以上 ——
 *   给玩家多队列并不能补上这个差，只会让界面变复杂。
 *
 * 【产出的归属 —— 照文明6】
 *
 *       食物 / 生产力     **城市级**    存粮推增长、生产力推队列
 *       金币              文明国库      跨城通用
 *       科技 / 文化       文明进度
 *       神性              文明国库      拿来造人，不是拿来堆产出的
 *
 * 【购买域】
 *
 *       金币  →  楼（`bNoGoldPurchase` 的除外）、排进队列的构筑神迹；别的货币都不能买
 *
 *   购买是**直接完成**，不是加速 —— 文明6 就是这样。
 *
 * 【没有建造者单位】
 *   > 「不应该有消耗品单位，每个单位都是独立的人」
 *
 *   所以队列里造的是区域/建筑/工程，而**改良地块**要派一个有建造技能的人过去。
 * ============================================================================
 */

/** 购买用的货币 */
enum class EPurchaseCurrency : uint8
{
	Gold = 0,   // 只有金币能买

	Num
};



/** 排队 / 购买失败的原因 */
enum class EProductionResult : uint8
{
	Ok = 0,
	InvalidCity,
	InvalidItem,

	/** 这一项本身就建不了（区域放不下 / 建筑缺前置…） */
	ItemNotBuildable,

	/** 队列里已经有同一项了 */
	AlreadyQueued,

	/** 这种货币买不了这种东西 */
	WrongCurrency,

	/** 钱不够 */
	NotEnoughCurrency,

	/**
	 * 三棵树还没解锁它。
	 *
	 * 与 ItemNotBuildable 分开报，是因为两者的处理完全不同：
	 *    "放不下"要换个格子，"没解锁"要去研东西。
	 *    混成一条的话面板上只会说"建不了"，玩家不知道该干嘛。
	 */
	NotUnlocked,

	/** 这一格已经排给别的区域或构筑神迹了（哪座城排的都算；在建占格） */
	TileReserved,

	Num
};

XWCORE_API const TCHAR* GetProductionResultName(EProductionResult Result);


/** 一回合队列推进的结果 */
struct FProductionTickResult
{
	/** 完成的楼：世界层落地（`XWBuildingTiles::Build`） */
	TArray<FProductionItem> FinishedBuildings;

	/** 投满了的构筑神迹 —— 生产队列拿不到世界，交回世界层落地 */
	TArray<FProductionItem> FinishedWonders;


	/**
	 * 这一回合投产的项（完成的由世界层记进「最近发生的事」）。
	 * `TickProduction` 拿不到 World（只拿 registry），所以把结果带回去，不在底层写全局。
	 */
	struct FInvestment
	{
		/** 建造项 id —— ⚠️ 口径同 `FProductionItem::GetLedgerId()` */
		FName Id;

		/** 这一回合完成了吗 */
		bool bCompleted = false;

		/** 下单的那一回合 —— `INDEX_NONE` = 没盖过戳 */
		int32 EnqueuedTurn = INDEX_NONE;
	};

	TArray<FInvestment> Investments;
};


namespace XWProduction
{

	/** 造一个「建楼 / 升级」的队列项（哪一格），成本从表里查 */
	XWCORE_API FProductionItem MakeBuildingItem(FName BuildingId, int32 TargetTile);

	/**
	 * 能不能把这一项排进队列。
	 * 会真的去问放置规则 —— 排一个根本建不了的东西没有意义。
	 */
	// 在建占格的查询是城市注册表的 `FCityRegistry::IsTileReserved`

	/** 所有被占的格（规则同 `FCityRegistry::IsTileReserved`） */
	XWCORE_API void GetReservedTiles(const FCityRegistry& Cities, TSet<int32>& Out);

	XWCORE_API EProductionResult CanEnqueue(FCityHandle City, const FProductionItem& Item,
		const FCityRegistry& Cities, const FDistrictRegistry& Districts,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		const FEntityRegistry& Entities, const FProgressTreeSet& Trees);

	/** 排队。单队列 —— 加在末尾 */
	XWCORE_API EProductionResult Enqueue(FCityHandle City, const FProductionItem& Item,
		FCityRegistry& Cities, const FDistrictRegistry& Districts,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		const FEntityRegistry& Entities, const FProgressTreeSet& Trees);

	/**
	 * 一回合的队列推进。
	 *
	 * 生产力**只投给队首**一项 —— 单队列的含义就在这里。
	 *    溢出的生产力会滚到下一项，与文明6 一致。
	 */
	XWCORE_API FProductionTickResult TickProduction(FCityHandle City, float Production,
		FCityRegistry& Cities, FDistrictRegistry& Districts,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params);

	/**
	 * 这种货币能不能买这种东西（购买域）。
	 *
	 *     金币  →  楼（`bNoGoldPurchase` 的除外）、排进队列的构筑神迹；别的货币都不能买
	 */
	XWCORE_API bool IsPurchasableWith(const FProductionItem& Item,
		EPurchaseCurrency Currency);

	/** 买多少钱：剩余生产力 × `District.PurchaseGoldPerProduction`（只能用金币买，倍率 4 照 civilopedia） */
	XWCORE_API float GetPurchasePrice(const FProductionItem& Item,
		EPurchaseCurrency Currency, const FDistrictParams& Params);

	/**
	 * 直接买下一项 —— **立刻完成**，不是加速（文明6 的规则）。
	 *
	 * 不扣钱：Funds 是付钱的那一方现在有多少，成功后由调用方从持有的账里扣（`XWHoldings`）。
	 */
	XWCORE_API EProductionResult Purchase(FCityHandle City, const FProductionItem& Item,
		EPurchaseCurrency Currency,
		FCityRegistry& Cities, FDistrictRegistry& Districts, FEntityRegistry& Entities,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		const FProgressTreeSet& Trees, float Funds);

	/** 购买的检查（不改世界；`Purchase` 先调它）：购买域、现在建不建得了、钱够不够（Funds = 付钱的那一方现在有多少） */
	XWCORE_API EProductionResult CanPurchase(FCityHandle City, const FProductionItem& Item,
		EPurchaseCurrency Currency,
		const FCityRegistry& Cities, const FDistrictRegistry& Districts, const FEntityRegistry& Entities,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		const FProgressTreeSet& Trees, float Funds);

	/** 生产队列里一项的显示（同 `FProductionItem::Describe`） */
	XWCORE_API FString DescribeProduction(FCityHandle City, const FProductionItem& Item);
}
