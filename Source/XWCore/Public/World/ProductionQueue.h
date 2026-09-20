// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "World/ProductionItem.h"

class FCityRegistry;
class FDistrictRegistry;
class FEntityRegistry;
class FProgressTreeSet;
class FHexGrid;
class FWorldMap;

/**
 * ============================================================================
 * 生产队列与三种货币的购买（设计文档 L2-6）
 * ============================================================================
 *
 * 【⭐ 单队列】
 *   ✅ 保持单队列，产能差距靠别的方式补。
 *   ⚠️ 玩家单城、AI 无限扩城，产能中期差十倍以上 ——
 *      给玩家多队列并不能补上这个差，只会让界面变复杂。
 *
 * 【产出的归属 —— 照文明6】
 *
 *       食物 / 生产力     **城市级**    存粮推增长、生产力推队列
 *       金币 / 信仰       文明国库      跨城通用
 *       科技 / 文化       文明进度      ⏳ 科技树与市政树在 M4（进步系统）
 *       ⭐ 神性           文明国库      ⭐ 拿来造人，不是拿来堆产出的
 *
 * 【⭐ 三种货币的购买域】（L2-6）
 *
 *       金币  →  普通建筑、普通单位
 *       信仰  →  宗教建筑、**神迹工程**（→ 间接产出神性）
 *       神性  →  ⭐ **给单位用 —— 提升单位的层级**
 *
 *   ⚠️ 购买是**直接完成**，不是加速 —— 文明6 就是这样。
 *
 * 【⚠️ 没有建造者单位】
 *   > 「不应该有消耗品单位，每个单位都是独立的人」（L2-6）
 *
 *   所以队列里造的是区域/建筑/工程，而**改良地块**要派一个有建造技能的人过去。
 *   ⏳ 技能系统在 M6/M7。
 * ============================================================================
 */

/** 购买用的货币 */
enum class EPurchaseCurrency : uint8
{
	Gold = 0,
	Faith,
	Divinity,

	Num
};

XWCORE_API const TCHAR* GetPurchaseCurrencyName(EPurchaseCurrency Currency);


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

	/** ⭐ 这种货币买不了这种东西 */
	WrongCurrency,

	/** 钱不够 */
	NotEnoughCurrency,

	/**
	 * ⭐⭐ 三棵树还没解锁它（M4.6）。
	 *
	 * ⚠️ 与 ItemNotBuildable 分开报，是因为两者的处理完全不同：
	 *    "放不下"要换个格子，"没解锁"要去研东西。
	 *    混成一条的话面板上只会说"建不了"，玩家不知道该干嘛。
	 */
	NotUnlocked,

	/** ⏳ 这类东西还没实现 */
	NotImplemented,

	Num
};

XWCORE_API const TCHAR* GetProductionResultName(EProductionResult Result);


/** 一回合队列推进的结果 */
struct FProductionTickResult
{
	/** 本回合完成了几项 */
	int32 CompletedCount = 0;

	/** 完成的那些项的描述，给面板与日志 */
	TArray<FString> CompletedDescriptions;

	/** ⚠️ 完成时目标已失效（地被占了、区域被拆了）而作废的项 */
	int32 InvalidatedCount = 0;

	/**
	 * ⏳⏳ 本回合完成的**神迹轨设施**一共要占多少神性（M6.2-3，2026-09-04 用户定）。
	 *
	 * > 用户原话：「神性流向信徒的途径，应该是通过很多方式，比如**花费信仰
	 * >   建造的神迹建筑**，这个建筑获得的神性，就是**从对应的神那里来的**。」
	 *
	 * ⭐⭐ 于是「神把自己散出去」第一次有了**真实的游戏内入口** ——
	 *    不再只有测试在调 `GrantDivinityFromGod`。
	 *
	 * ⚠️ `TickProduction` 自己**不认识神**（它只拿到城和区域），
	 *    ⭐ 所以它把数字算出来放这儿，由**世界层**去扣对应那位神的神性。
	 *
	 * ⏳ 这是**占位途径**：后续会做很多神性流通的设计（用户明确说了）。
	 */
	float MiracleDivinityDrawn = 0.0f;

	/**
	 * ⭐⭐ 这一回合有几项**因为神性不够而没落成**（M6.8，用户定）。
	 *
	 * ⚠️ 它们**没有作废**，也没有退生产力 —— ⭐ 就攒在队首等着。
	 *    ⚠️ 一个读 0 的计数摆在面板上，比"队列不动了却没人说为什么"好得多。
	 */
	int32 BlockedByDivinity = 0;

	/** ⭐ 卡住的是哪一项、差多少 —— ⚠️ 只给一个计数说明不了任何事 */
	TArray<FString> BlockedDescriptions;

	/**
	 * ⭐⭐ 这一回合的锤子**投给了谁**（M8.3-8）。
	 *
	 * ⚠️⚠️ `TickProduction` **拿不到 World**（它只拿 registry）——
	 *    ⭐ 所以投向算出来放这儿，由**世界层**去记进产能总账。
	 *    ⭐⭐ 与 `MiracleDivinityDrawn` 是同一个套路：
	 *       ⚠️ 底层不认识上层的东西，就把数字**带回去**，
	 *       ⚠️⚠️ 而不是在底层偷偷写一个全局。
	 */
	struct FInvestment
	{
		/** ⭐ 建造项 id —— ⚠️ 口径同 `FProductionItem::GetLedgerId()` */
		FName Id;

		/** ⭐ 这一回合投进去多少生产力 */
		float Invested = 0.0f;

		/** ⭐ 这一回合完成了吗 */
		bool bCompleted = false;

		/** ⭐ 下单的那一回合 —— ⚠️ `INDEX_NONE` = 没盖过戳 */
		int32 EnqueuedTurn = INDEX_NONE;

		/** ⚠️⚠️ 锤子够了却**卡在等神性** */
		bool bStalledByDivinity = false;
	};

	TArray<FInvestment> Investments;
};


namespace XWProduction
{
	/** 造一个「建区域」的队列项，成本从表里查 */
	XWCORE_API FProductionItem MakeDistrictItem(EDistrictType Type, int32 TargetTile,
		EBuildTrack Track);

	/** 造一个「盖建筑」的队列项，成本从表里查 */
	XWCORE_API FProductionItem MakeBuildingItem(FName BuildingId,
		FDistrictHandle TargetDistrict);

	/**
	 * 能不能把这一项排进队列。
	 * ⚠️ 会真的去问放置规则 —— 排一个根本建不了的东西没有意义。
	 */
	XWCORE_API EProductionResult CanEnqueue(FCityHandle City, const FProductionItem& Item,
		const FCityRegistry& Cities, const FDistrictRegistry& Districts,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		const FEntityRegistry& Entities, const FProgressTreeSet& Trees);

	/** 排队。⚠️ 单队列 —— 加在末尾 */
	XWCORE_API EProductionResult Enqueue(FCityHandle City, const FProductionItem& Item,
		FCityRegistry& Cities, const FDistrictRegistry& Districts,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		const FEntityRegistry& Entities, const FProgressTreeSet& Trees);

	/**
	 * 一回合的队列推进。
	 *
	 * ⚠️ 生产力**只投给队首**一项 —— 单队列的含义就在这里。
	 *    溢出的生产力会滚到下一项，与文明6 一致。
	 */
	/**
	 *  AvailableDivinity ⭐⭐ 这座城现在**动得了多少神性**（M6.8）——
	 *        神迹落成要先看这个够不够。⚠️ 传 0 就是"一栋神迹也建不成"。
	 */
	XWCORE_API FProductionTickResult TickProduction(FCityHandle City, float Production,
		FCityRegistry& Cities, FDistrictRegistry& Districts,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		float AvailableDivinity = 0.0f);

	/**
	 * ⭐ 这种货币能不能买这种东西（L2-6 的购买域）。
	 *
	 *     金币  →  普通建筑、普通单位
	 *     信仰  →  宗教建筑、神迹工程
	 *     神性  →  ⭐ 只给单位提升层级用
	 */
	XWCORE_API bool IsPurchasableWith(const FProductionItem& Item,
		EPurchaseCurrency Currency);

	/** 买多少钱。⚠️ 占位公式：按剩余生产力折算 */
	XWCORE_API float GetPurchasePrice(const FProductionItem& Item,
		EPurchaseCurrency Currency);

	/**
	 * 直接买下一项 —— **立刻完成**，不是加速（文明6 的规则）。
	 *
	 * ⚠️ 会从文明国库扣钱。
	 */
	XWCORE_API EProductionResult Purchase(FCityHandle City, const FProductionItem& Item,
		EPurchaseCurrency Currency,
		FCityRegistry& Cities, FDistrictRegistry& Districts, FEntityRegistry& Entities,
		const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
		const FProgressTreeSet& Trees);
}
