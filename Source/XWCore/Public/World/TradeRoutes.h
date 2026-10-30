// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/YieldTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 贸易路线与道路（设计文档 L3-1，M5.3）
 * ============================================================================
 *
 * 【⭐⭐ 商队是一个有名有姓的人，不是一个单位图标】
 *
 *   因为「每个单位都是独立的人」，派出商人 = 从二十来人的城里
 *   **抽走一个具体的人**。他有名字，走很远，在别人城里待很久。
 *
 *   于是商队天然同时是四样东西：
 *
 *       信仰渗透的管道   打击对方的忠诚度（M5.4）
 *       情报来源         ⭐ 他看到的东西直接进我方的认知快照
 *       煽动的载体       对应八条压力源里的「非凡单位煽动」
 *       ⚠️ 人质          他在别人地盘上，随时可能死
 *
 *   ⭐ 最后一条是设计上最要紧的：**贸易是有风险的**，
 *      而风险的具体形态是"那个叫某某的人回不来了"。
 *
 * 【⭐ 对玩家尤其重要】（L3-1）
 *   玩家单城、军队极小 —— 贸易路线可能是玩家**最主要的对外触手**。
 *
 * 【⭐ 道路是贸易的副产品】（L3-1）
 *   商人走过的格子留下道路，不是单独去修的。
 *
 * 【⭐⭐ 信仰渗透是主动选的】（2026-09-01 用户修订，推翻了"自动发生"）
 *
 *   ⚠️ 这个改动比看起来大 —— 它把商队从"一条会顺带传教的产出线"
 *      变成了**一个要下决心去用的介入手段**：
 *      派谁去、什么时候动手、动手之后他还回不回得来，每一条都是选择。
 *
 *   ⚠️ 而玩家表达这个选择的方式仍然是**权重**（架构原则 7）——
 *      玩家调高「渗透倾向」，具体哪一趟动手由 AI 定。
 *      与 M4.5 的政策卡同一套。
 * ============================================================================
 */

/** 商人此刻在干什么 */
enum class ETradeLegState : uint8
{
	Outbound = 0,   // 往目的城走
	Staying,        // ⭐ 在目的城停留（产出、情报、渗透都在这个阶段）
	Returning,      // 往回走

	Num
};



/** 建立路线失败的原因 —— ⭐ 每一条都要说得出人话 */
enum class ETradeResult : uint8
{
	Ok = 0,
	InvalidCity,
	NotUnlocked,        // ⚠️ 这个**文明**还没研出「对外贸易」
	SameCity,           // 起点终点是同一座城
	AlreadyHasRoute,    // 这两座城之间已经有路线了
	TooManyRoutes,      // 起点城的商路名额满了
	NoCitizenToSend,    // 城里没人可派
	Unreachable,        // ⚠️ 走不到
	Guarded,            // 目标国对本国戒备，商队进不去（旧 H-159）
	Closed,             // 起点或终点闭城（灾害，第一版落地 L7c）
	Embargoed,          // 两国之间禁运（外交，第一版落地 L7a）

	Num
};

XWCORE_API const TCHAR* GetTradeResultName(ETradeResult Result);


/** 一条正在跑的贸易路线 */
struct FTradeRoute
{
	/** ⭐ 跑这条路线的那个**人**。⚠️ 他会死 */
	FPersonHandle Merchant;

	FCityHandle HomeCity;
	FCityHandle TargetCity;

	ETradeLegState State = ETradeLegState::Outbound;

	/** 已经在目的城待了几回合 */
	int32 TurnsStayed = 0;

	/** ⚠️ 这一段走了几回合了 —— 走不到时要放弃 */
	int32 TurnsTraveling = 0;

	/**
	 * ⭐⭐ 这一趟要不要做信仰渗透（2026-09-01 用户定：主动选）。
	 *
	 * ⚠️ 不是自动发生的副作用，是**出发前就定下的决心**。
	 */
	bool bPenetrate = false;

	/** ⭐ 累计给起点城带回了多少产出 —— 面板与调试用 */
	FYields TotalYielded;

	friend FArchive& operator<<(FArchive& Ar, FTradeRoute& Route)
	{
		Ar << Route.Merchant;
		Ar << Route.HomeCity;
		Ar << Route.TargetCity;

		uint8 StateRaw = (uint8)Route.State;
		Ar << StateRaw;
		if (Ar.IsLoading()) { Route.State = (ETradeLegState)StateRaw; }

		Ar << Route.TurnsStayed;
		Ar << Route.TurnsTraveling;
		Ar << Route.bPenetrate;
		Ar << Route.TotalYielded;
		return Ar;
	}
};


/** 贸易的可调参数。⏳ 全是占位数值 */
struct FTradeParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Trade 段（ER-6-10D D-6），这里只有字段与说明

	/** ⚠️ 「对外贸易」的解锁 id（市政树） */
	FName TradeUnlock;

	/** 每座城最多同时有几条**发出去的**路线 */
	int32 MaxRoutesPerCity;

	/** ⚠️ 人口低于这个数就不派商人 —— 与派工人同一个理由 */
	int32 MinPopulationToSend;

	/** 在目的城停留几回合 */
	int32 StayTurns;

	/** 停留期间每回合给起点城的产出 */
	float GoldPerTurn;
	float FaithPerTurn;

	/** ⭐ 国际路线（去别人的城）的倍率 —— 照文明6，国际更赚 */
	float InternationalMultiplier;

	/** ⚠️ 走了这么多回合还没到就放弃 —— 与派工人同一个坑 */
	int32 MaxTravelTurns;

	/**
	 * ⭐⭐ 信仰渗透每回合削多少对方城市的忠诚度。
	 * ⏳ 忠诚度系统在 M5.4 —— 现在只**记账**，等它上线再真的扣。
	 */
	float PenetrationPerTurn;

	/** 商路给起点城的金币，这么多分给跑这条路的人（个人持有；L9c 交易第二轮，用户定 5，骑砍 2 的商队） */
	float MerchantShare = 0.2f;

	/**
	 * ⭐ AI 有多大倾向去做渗透（0~1）。
	 * ⚠️ 玩家能改的就是这个数（架构原则 7）—— **不是**"这一趟给我渗透"。
	 */
	float PenetrationTendency;
};


namespace XWTrade
{
	/** 能不能从这座城往那座城开一条路线 */
	XWCORE_API ETradeResult CanEstablish(FCityHandle From, FCityHandle To,
		const FXWWorld& World);

	/**
	 * ⭐ 开一条路线：从起点城抽一个人出来当商人。
	 *
	 * @param bPenetrate ⭐ 这一趟要不要渗透（用户定：主动选，不是自动）
	 */
	XWCORE_API ETradeResult Establish(FCityHandle From, FCityHandle To,
		bool bPenetrate, FXWWorld& World);

	/**
	 * ⭐⭐ 每回合推进所有路线：走路、停留产出、踩出道路、渗透、回家。
	 * @return 这一回合有几条路线在产出
	 */
	XWCORE_API int32 TickTradeRoutes(FXWWorld& World);

	/** 一条商路在目的城待着时每回合给起点文明的金币：基础 × 国际倍率 + 政令（商队驿站）+ 信条（顺风） */
	XWCORE_API float GetRouteGold(const FXWWorld& World, FCityHandle HomeCity, FCityHandle TargetCity);

	/** ⏳ 占位 AI：替所有城市开路线 */
	XWCORE_API int32 TickTradePlanning(FXWWorld& World);

	/** 这座城的商路停不停（闭城；灾害登记，商路不回头调它，第一版落地 L7c）：两头有一头停就不开新的、在跑的原地等 */
	using FRouteBlock = bool (*)(const FXWWorld& World, FCityHandle City);
	XWCORE_API void SetRouteBlock(FRouteBlock Block);

	/** 两国之间的商路（外交的盟约登记，商路不回头调它，第一版落地 L7a）：互市每条加金币；禁运开不了、在跑的断 */
	using FRoutePairGold = float (*)(const FXWWorld& World, FCityHandle Home, FCityHandle Target);
	using FRoutePairBlock = bool (*)(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B);
	XWCORE_API void SetRoutePairHooks(FRoutePairGold Gold, FRoutePairBlock Block);
}

/** 在 .cpp 里用：`static FXWRoutePairRegistrar GHooks(&Gold, &Block);`（商路不回头调登记的一方） */
struct XWCORE_API FXWRoutePairRegistrar
{
	FXWRoutePairRegistrar(XWTrade::FRoutePairGold Gold, XWTrade::FRoutePairBlock Block) { XWTrade::SetRoutePairHooks(Gold, Block); }
};
