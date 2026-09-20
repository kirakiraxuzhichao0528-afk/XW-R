// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/DivinityTypes.h"

class FCityRegistry;
class FEntityRegistry;
class FHexGrid;
class FReasonPool;

/**
 * ============================================================================
 * 神性外泄的空间传播（系统 B 的下半截）
 * ============================================================================
 *
 * 【一次外泄是一个事件，不是一个常驻的场】
 *   地图上**没有**"神性浓度"这样的持久字段。
 *   外泄发生 → 当场结算 → 事件消失。
 *
 *   理由是存档与可复现：常驻的场意味着每格都要存一个浮点数，
 *   而且任何读写顺序的差异都会让两次模拟分岔。
 *   事件式则只需要"这一回合有哪些外泄"，天然是确定的。
 *
 * 【⭐ 总量守恒平摊】（2026-08-31 由用户拍板）
 *
 *       一次泄 N 点  →  范围内的人按距离加权瓜分，总和恒为 N
 *
 *   与"辐射式衰减"（每人各自承受递减的量、总量放大）的区别很实在：
 *   守恒之下**人多则每人分得少**，所以连锁需要单次外泄量足够大才点得着。
 *   这让"外泄量"成为一个比半径敏感得多的参数。
 *
 *   守恒也与神性的"存量积累制"是自洽的 —— 神性是资源，不该凭空增殖。
 *
 * 【⭐ 半径由**源**决定，不是全局常数】（用户原话："根据外泄单位的不同"）
 *   所以半径是 FDivinityLeak 自带的字段。
 *   失控的人默认 2 环；M3 的神性设施、M6 的神性地标会有各自的半径，
 *   届时不需要动这里一行代码。
 *
 * 【⭐ 城里的人站在哪一格】
 *   市民的 TileIndex 是 INDEX_NONE（他不在地图上），但外泄是空间的，
 *   所以必须回答这个问题。规则：
 *
 *       有工作分配的市民  →  站在他工作的那一格
 *       闲置 / 专家       →  站在城市中心格
 *
 *   这让城市成为一个**摊开的**目标而不是一个点。
 *   若把全城人都算在中心格，一次外泄会同时命中所有市民，
 *   而守恒平摊下每人只分到一丁点 —— 结果是城市反而永远不会发生连锁，
 *   与直觉完全相反。
 * ============================================================================
 */

/** 一次外泄事件 */
struct FDivinityLeak
{
	/** 从哪一格泄出来 */
	int32 SourceTile = INDEX_NONE;

	/** 泄出多少神性 */
	float Amount = 0.0f;

	/**
	 * 影响半径（环数）。
	 * ⚠️ **由源决定**，不是全局参数。失控的人默认 2 环。
	 */
	int32 Radius = 2;

	/**
	 * 泄的是谁。可以无效 —— M3 的设施、M6 的地标也会外泄，它们不是人。
	 * 有效时会被排除在接收者之外（自己泄的不会再砸回自己身上）。
	 */
	FPersonHandle Source;

	/** MF.7 存档：排队等下一回合结算的外泄 */
	friend FArchive& operator<<(FArchive& Ar, FDivinityLeak& L)
	{
		Ar << L.SourceTile << L.Amount << L.Radius << L.Source;
		return Ar;
	}
};


/** 一个接收者分到的那一份 */
struct FDivinityLeakShare
{
	FPersonHandle Person;
	int32 TileIndex = INDEX_NONE;
	int32 Distance = 0;
	float Weight = 0.0f;
	float Share = 0.0f;
};


/** 一次外泄结算完的账 */
struct FDivinityLeakResult
{
	/** 实际被身体接住的总量 */
	float Delivered = 0.0f;

	/**
	 * 散逸掉的总量。两种来源：
	 *   1. 范围内没人（或没有还能当容器的人）
	 *   2. 有人接不住 —— 他那一份不会再分给别人，见文件头
	 */
	float Dissipated = 0.0f;

	/** ⭐ 本次外泄**新点着**的人。连锁就是靠它一层层传下去的 */
	TArray<FPersonHandle> NewlyRogue;

	int32 ReceiverCount = 0;
};


namespace XWDivinityLeak
{
	/**
	 * 这个人在空间上"站"在哪一格。
	 *
	 * 在地图上  →  他自己的格
	 * 在城里    →  他工作的地块；没有工作分配则是城市中心
	 *
	 * @return INDEX_NONE 表示他在空间上无处安放（不该发生，但不崩）
	 */
	XWCORE_API int32 GetPersonEffectiveTile(FPersonHandle Person,
		const FEntityRegistry& Entities, const FCityRegistry& Cities);

	/**
	 * 找出这次外泄能砸到谁，并算好各自的份额。
	 *
	 * ⚠️ **已失控的人不参与分摊** —— 他们不是容器，神性会直接穿过去。
	 *    让他们占一份等于凭空销毁那一份。
	 *
	 * 输出按 (距离, 格号, 句柄槽位) 排序，保证可复现。
	 */
	XWCORE_API void GatherShares(const FDivinityLeak& Leak,
		const FEntityRegistry& Entities, const FCityRegistry& Cities,
		const FHexGrid& Grid, TArray<FDivinityLeakShare>& OutShares);

	/**
	 * 结算一次外泄。
	 *
	 * 接不住的人当场失控，他那一份散逸 —— 不会再分给别人。
	 * 所以连锁有**一回合延迟**：他要到下一回合才开始往外泄。
	 */
	XWCORE_API FDivinityLeakResult ApplyLeak(const FDivinityLeak& Leak,
		FEntityRegistry& Entities, const FCityRegistry& Cities,
		const FHexGrid& Grid, const FDivinityStrainParams& Params);
}
