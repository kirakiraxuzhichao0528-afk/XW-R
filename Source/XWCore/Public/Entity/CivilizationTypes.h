// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/PersonTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 文明
 * ============================================================================
 *
 * 【文明本身没有任何差异】（设计文档架构原则 2）
 *
 *     文明 = 通用容器（无任何独特性）
 *       ├── 信奉的神        ← 全部差异化来源
 *       ├── 非凡单位们      ← 行为与性格差异
 *       └── LLM 人格向量
 *
 *   所以这里**没有"文明特性"字段** —— 那一整块被删掉了。
 *   需要的是神明特性系统，而神是会转变的（旧日 → 古神），
 *   所以文明的特性也是会变的。
 *
 * 【神与文明的关系】（设计文档 L1-0）
 *   神是持久实体，独立于文明存在。任一时刻 1:1 绑定，
 *   但神可以「无主」一段时间，之后被新诞生的文明重新信奉。
 * ============================================================================
 */

// ⚠️ FXWGodTag / FGodHandle 已挪到 Entity/EntityHandles.h（M6.1）——
//    神是一等实体，会被多个头文件引用，留在这里会长出循环。


struct FCivilization
{
	/** 文明名。⚠️ 当前是占位生成器产出的 */
	FString Name;

	/**
	 * 信奉的神。
	 * ⏳ 神的实体系统在 M4 建，现在只是个句柄占位。
	 */
	FGodHandle God;

	/** 起始格（M2 有城市之后，这里会变成首都引用） */
	int32 StartTile = INDEX_NONE;

	/**
	 * ⭐⭐⭐ **它曾经有过城吗**（M8.6-5，2026-09-09）。
	 *
	 * 【⚠️ 为什么需要这一位】
	 *
	 *   ⭐ 用户定：「有了城才称得上文明」—— 反面是「**丢光城就不再是文明**」。
	 *   ⚠️⚠️ 而「城数 == 0」有**两种含义**，两种长得一模一样：
	 *
	 *     ⭐ **战败**    —— 曾经有城，被打没了   → 解散，人变回个人信徒
	 *     ⏳ **还没建**  —— 直开局造出来的过渡态 → ⚠️ 不该解散
	 *
	 *   ⭐⭐ 「战败」的定义本来就是「**曾经有、现在没了**」。
	 *
	 * ⚠️ 一旦置 true 就**不再变回 false** —— 它记的是历史，不是状态。
	 */
	bool bEverHadCity = false;

	/**
	 * ⏳ 它现在欠着债吗（M8.7-R）—— ⚠️ 只为**日志去重**，不参与任何判定。
	 *
	 * ⭐ 强拆关掉之后国库会一直往负数走，⚠️ 每回合都喊一遍就成了刷屏。
	 */
	bool bInGoldDebt = false;

	/** 这个文明的所有人 */
	TArray<FPersonHandle> People;

	// --- ⭐ 途径（设计文档 L5-1；神 : 途径 : 文明 = 1 : 1 : 1）-----------
	//
	// ⚠️ 用 FName 而不是枚举：神与途径的内容要到 M6 才定。
	//    用枚举的话每加一个神都得改 XWCore 的头文件，
	//    而且存档里存的是数值，中间插一个就全错位。
	//    FName 让"有哪些途径"成为纯数据。

	/** 本文明那位神的途径。⏳ M4 才会真正填上内容 */
	FName Pathway;

	/**
	 * ⭐⭐ 已解锁的途径 —— 决定这个文明能建哪些**特色区域**。
	 *
	 * AI 文明**永远只有自己那一条**（单途径角色）。
	 * 玩家可以用犹格的权柄学会别神的途径，于是能在自己城里
	 * 建那个神的特色区域 —— ⭐ 造哪几个特色区域 = 能培养出什么角色。
	 *
	 * ⚠️ 而单城玩家的区域名额极紧，每多要一条途径就要挤掉一个产出区域。
	 *    这正是 BD 玩法的取舍所在。
	 */
	TArray<FName> UnlockedPathways;

	/** ⭐ 三棵树的进度（M4） */
	FCivilizationProgress Progress;

	/** ⭐ 政体与插着的政策卡（M4.5） */
	FCivilizationPolicies Policies;

	/**
	 * ⭐ 战略资源存量（L0-4 定的**存量积累制**，M5.1）。
	 *
	 * 已接入的战略资源地块每回合往这里加。
	 * ⭐ 天然支持「攒够资源办一场大献祭」的节奏 —— 那正是献祭玩法要的。
	 *
	 * ⏳ 花在哪里（装备、高阶献祭）在 M6/M11。这一步只累积。
	 */
	TMap<FName, float> StrategicStockpile;

	float GetStockpile(FName ResourceId) const
	{
		const float* Found = StrategicStockpile.Find(ResourceId);
		return Found ? *Found : 0.0f;
	}

	// --- ⭐ 国库（照文明6：金币/信仰/科技/文化跨城通用）------------------
	//
	// ⚠️ 食物与生产力**不在这里** —— 它们是城市级的
	//    （存粮推增长、生产力推队列），跨城不通用。
	//    把它们也塞进国库会得到"一座城的粮食喂另一座城"这种错误行为。

	/**
	 * 累积的国库/进度。只有 金币/科技/文化/信仰/神性 这几轴会累积。
	 *
	 * ⭐ 神性在这里 —— 但它是**拿来造人的**，不是拿来堆产出的（L2-6）。
	 */
	FYields Treasury;

	float GetTreasury(EYieldType Yield) const { return Treasury.Get(Yield); }

	bool HasPathway(FName InPathway) const
	{
		return !InPathway.IsNone() && UnlockedPathways.Contains(InPathway);
	}

	friend FArchive& operator<<(FArchive& Ar, FCivilization& Civ)
	{
		Ar << Civ.Name;
		Ar << Civ.God;
		Ar << Civ.StartTile;
		Ar << Civ.bEverHadCity;   // ⭐ M8.6-5 —— ⚠️ 记的是历史，不是状态
		Ar << Civ.People;
		Ar << Civ.Treasury;
		Ar << Civ.Pathway;
		Ar << Civ.UnlockedPathways;
		Ar << Civ.Progress;
		Ar << Civ.Policies;
		XWArchive::SerializeSorted(Ar, Civ.StrategicStockpile);
		return Ar;
	}
};
