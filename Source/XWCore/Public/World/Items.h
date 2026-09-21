// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/XWHandle.h"
#include "World/ItemTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * ⭐⭐⭐ 全局道具系统 —— 注册表与 API（M7.6）
 * ============================================================================
 *
 * 【⭐⭐ 一个搬运入口，一次审计遍历】
 *
 *   ```cpp
 *   // ⚠️ 之前（ReasonPool.cpp）—— 硬编码枚举容器
 *   ForEachPerson → Person.CarriedAppeasements
 *   Cities        → City->StoredAppeasements
 *
 *   // ⭐ 之后 —— 无论东西在人身上、城里、地上、还是长在谁身上
 *   XWItems::ForEach(World, [&](FItemHandle, const FItemInstance& It)
 *   {
 *       Held += It.StoredReason;
 *   });
 *   ```
 *
 *   ⭐⭐ **这一行就是整个 M7.6 的目的。**
 *
 * 【⚠️ 遍历顺序】
 *   一律按**注册表槽位序** —— ⭐ 与人、城、区域同一个规矩，
 *   ⚠️ 因为可复现是这个项目的底线。
 * ============================================================================
 */

/** ⭐ 世界上所有道具 —— ⚠️ 槽位复用 + 世代号，与人/城/区域同一套 */
class XWCORE_API FItemRegistry : public TXWRegistry<FItemInstance, FXWItemTag>
{
};


namespace XWItems
{
	// --- ⭐ 内容表 -------------------------------------------------------

	/** ⚠️ 找不到返回 nullptr —— ⭐ 那意味着内容表缺了一行，不是"没有限制" */
	XWCORE_API const FItemDef* FindDef(FName DefId);

	XWCORE_API const TArray<FItemDef>& GetAllDefs();

	XWCORE_API void GetDefsByCategory(FName Category, TArray<FName>& Out);
	XWCORE_API void GetDefsByTag(FName Tag, TArray<FName>& Out);

	/** ⭐ 内容表里的类别名（⏳ 现在只有两个） */
	XWCORE_API FName GetAppeasementCategory();
	/** ⭐ 奢侈品（2026-09-21）—— ⚠️ 与安抚物**是两类**：那个压制疯狂，这个给安宁度 */
	XWCORE_API FName GetLuxuryCategory();
	XWCORE_API FName GetTraitCategory();

	// --- ⭐ 造与毁 -------------------------------------------------------

	/** ⭐ 造一件。⚠️ `DefId` 不在内容表里会失败 */
	/**
	 * ⭐ 把一个**已经造好的实例**放进世界（M7.6）。
	 *
	 * ⚠️ 采集掷出来的、占位构造出来的，都走这条 ——
	 *    ⭐ `Create` 是"按 def 造一件新的"，这条是"把这一件放进去"。
	 */
	XWCORE_API FItemHandle PlaceInstance(FXWWorld& World, FItemInstance&& Instance,
		const FItemLocation& Where);

	XWCORE_API FItemHandle Create(FXWWorld& World, FName DefId,
		const FItemLocation& Where);

	/**
	 * ⚠️⚠️ 销毁会**把凝固的理性还给犹格** —— ⭐ 这是**唯一正确**的销毁路径。
	 *
	 * ⚠️ 直接从注册表里抹掉 = 凭空毁理性，⭐ 守恒审计会当场抓到。
	 */
	XWCORE_API bool Destroy(FXWWorld& World, FItemHandle Item);

	// --- ⭐⭐ 搬运：拿起 / 放下 / 转移 / 掉落，全是这一个 ----------------

	/** ⚠️ 会查 def 的能力位与目标容量 —— ⭐ 放不下就返回 false */
	XWCORE_API bool CanMoveTo(const FXWWorld& World, FItemHandle Item,
		const FItemLocation& To);

	XWCORE_API bool MoveTo(FXWWorld& World, FItemHandle Item,
		const FItemLocation& To);

	// --- ⭐ 查询（⚠️ 一律按注册表槽位序）--------------------------------

	XWCORE_API void ForEach(const FXWWorld& World,
		TFunctionRef<void(FItemHandle, const FItemInstance&)> Fn);

	XWCORE_API void GetAt(const FXWWorld& World, const FItemLocation& Where,
		TArray<FItemHandle>& Out);

	XWCORE_API void GetCarriedBy(const FXWWorld& World, FPersonHandle Who,
		TArray<FItemHandle>& Out);

	/** ⭐⭐ 长在他身上的（⚠️ 与"揣在兜里"是两回事） */
	XWCORE_API void GetContainedBy(const FXWWorld& World, FPersonHandle Who,
		TArray<FItemHandle>& Out);

	XWCORE_API void GetStoredIn(const FXWWorld& World, FCityHandle City,
		TArray<FItemHandle>& Out);

	XWCORE_API void GetOnTile(const FXWWorld& World, int32 Tile,
		TArray<FItemHandle>& Out);

	/** ⭐ 这座城国库里有几件 */
	XWCORE_API int32 CountStoredIn(const FXWWorld& World, FCityHandle City);

	/** ⭐ 他身上携带着几件 */
	XWCORE_API int32 CountCarriedBy(const FXWWorld& World, FPersonHandle Who);

	/** ⭐ 这件东西是特质吗（⚠️ 看 def 的类别，不看结构类型） */
	XWCORE_API bool IsTrait(const FXWWorld& World, FItemHandle Item);

	/** ⭐ 他**容纳或携带**着的特质（⚠️ 与"身上所有道具"不同） */
	XWCORE_API void GetTraitsOf(const FXWWorld& World, FPersonHandle Who,
		TArray<FItemHandle>& Out);

	/** ⭐ 世上**可抢**的特质 —— ⚠️ 没人容纳、没人拿着、也不在任何城里 */
	XWCORE_API void GetLooseTraits(const FXWWorld& World, TArray<FItemHandle>& Out);

	/** ⭐ 世上一共有几份特质 */
	XWCORE_API int32 CountTraits(const FXWWorld& World);

	/** ⭐ 全部特质（⚠️ 按槽位序） */
	XWCORE_API void GetAllTraits(const FXWWorld& World, TArray<FItemHandle>& Out);

	// --- ⭐ 效果 ---------------------------------------------------------

	/** ⭐ 这一件在这一项上有多少（⚠️ def 的 + 实例的） */
	XWCORE_API float GetEffect(const FXWWorld& World, FItemHandle Item,
		EItemEffect Effect);

	/** ⭐ 他身上**携带**的所有道具在这一项上的总和 */
	XWCORE_API float SumEffectOn(const FXWWorld& World, FPersonHandle Who,
		EItemEffect Effect);

	// --- ⭐ 容量（⚠️ 人的携带上限 / 城的宫殿格子，统一成一个问题）------

	XWCORE_API int32 GetCapacity(const FXWWorld& World, const FItemLocation& Where);
	XWCORE_API int32 GetUsedSlots(const FXWWorld& World, const FItemLocation& Where);

	// --- ⭐ 死亡 ---------------------------------------------------------

	/**
	 * ⭐⭐ 一个人死了，他身上的东西怎么办（2026-09-07 用户定：③甲）。
	 *
	 * ```
	 * 能被容纳的（特质）  →  ⭐ 转给杀死者（⚠️ 转成"携带"，不是"容纳"）
	 * 其余道具：
	 *     他在地图上      →  ⭐ 掉在他死的那一格
	 *     不在地图上      →  ⚠️ 销毁（⭐ 归还凝固的理性）
	 * ```
	 *
	 * ⚠️⚠️ **必须在移除实体之前调** —— ⭐ 人没了就找不到他持有的东西了。
	 * ⚠️ 这一步修掉那个实测 50 点的守恒漏洞。
	 *
	 * @return 处理了几件
	 */
	XWCORE_API int32 DropAllOnDeath(FXWWorld& World, FPersonHandle Who,
		FPersonHandle Slayer);

	// --- ⭐ 面板 ---------------------------------------------------------

	/** ⭐ 「传说·梦脂（承接·厚重）」这种全名 */
	XWCORE_API FString Describe(const FXWWorld& World, FItemHandle Item);
}
