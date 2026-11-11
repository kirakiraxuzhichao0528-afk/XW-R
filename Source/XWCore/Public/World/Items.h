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
	XWCORE_API FName GetTraitCategory();
	/** 装备（ER-6-11c）—— 从装备表生成 */
	XWCORE_API FName GetEquipmentCategory();

	/**
	 * 内容登记（解耦 J4）：别的系统的道具种类在自己的 cpp 里用 `FXWItemKindRegistrar` 登记，道具不回头调它们。
	 * 建表时按 Order 从小到大接上，同号按登记顺序。Order 就是内容表的顺序（`GetDefsByTag` 跨类别遍历会用到），别随便改。
	 * 现有：0 通用安抚物 · 1 安抚物种类（安抚物） · 2 装备（装备） · 3 特质 · 4 藏宝图 · 5 图纸抄本（术式研究，L9c T1）
	 */
	using FItemDefsAppender = void (*)(TArray<FItemDef>& Out);
	/** 这一件归你描述就写进 Out 并返回 true；都不认领就走通用写法 */
	using FItemDescriber = bool (*)(const FXWWorld& World, const FItemInstance& Item, const FItemDef& Def, FString& Out);

	XWCORE_API void AddKind(int32 Order, FItemDefsAppender Append);
	XWCORE_API void AddDescriber(FItemDescriber Describe);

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

	// ⚠️⚠️ 2026-09-22：`GetCarriedBy` / `CountCarriedBy` 随背包删除。

	/** ⭐⭐ 长在他身上的（⚠️ 与"揣在兜里"是两回事） */
	XWCORE_API void GetContainedBy(const FXWWorld& World, FPersonHandle Who,
		TArray<FItemHandle>& Out);

	XWCORE_API void GetStoredIn(const FXWWorld& World, FCityHandle City,
		TArray<FItemHandle>& Out);

	/**
	 * 道具摆放的版本（2.0 落地 B10 性能）：造、毁、挪、世界重置、读档都 +1。按城的库存（`GetStoredIn`）按它缓存，
	 * 叶子溢出以后首都库存上千件、每次逐件扫全世界的道具太慢；结果和现扫一样（注册表槽位序）
	 */
	XWCORE_API uint32 GetPlacementVersion();
	XWCORE_API void TouchPlacement();

	/** 带在他身上的（个人持有，补完 C3b-0） */
	XWCORE_API void GetHeldBy(const FXWWorld& World, FPersonHandle Who,
		TArray<FItemHandle>& Out);

	/** 他能用的：自己身上带的（晋升、穿装备、需求都按这个；补完 C3b-0。L9c 交易第二轮起不含首都国库：国库的要王赐或在集市买） */
	XWCORE_API void GetAvailableTo(const FXWWorld& World, FPersonHandle Who,
		TArray<FItemHandle>& Out);

	/** 这件他能不能用：带在他身上的 */
	XWCORE_API bool IsAvailableTo(const FXWWorld& World, FItemHandle Item, FPersonHandle Who);



	/** ⭐ 这件东西是特质吗（⚠️ 看 def 的类别，不看结构类型） */
	XWCORE_API bool IsTrait(const FXWWorld& World, FItemHandle Item);

	/** ⭐ 他**容纳**着的特质（⚠️ 背包已删，"揣着"这一路没有了） */
	XWCORE_API void GetTraitsOf(const FXWWorld& World, FPersonHandle Who,
		TArray<FItemHandle>& Out);

	/** ⭐ 世上**可抢**的特质 —— ⚠️ 没人容纳、没人拿着、也不在任何城里 */
	XWCORE_API void GetLooseTraits(const FXWWorld& World, TArray<FItemHandle>& Out);



	// ⚠️⚠️ 2026-09-22：`GetEffect` / `SumEffectOn` 随整套道具效果删除。
	//    ⭐ 它们本来就**零调用方**（`GetEffect` 只在注释里被提到）。

	// --- ⭐ 容量（⚠️ 2026-09-22 起只剩城市一种）--------------------------
	//
	//   ⭐⭐ 城市储物 = **城市基础格** + **建筑给的储物格**（王庭的秘藏储物室）。
	//   ⚠️ 原先的「仓库容量 / 宫殿格子」两个数合回一个（用户 2026-09-22 定）——
	//      ⭐ 拆开的理由（采集队同时卸货会挤爆仓库）随采集一起没了。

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

/** 在 .cpp 里用：`static FXWItemKindRegistrar GItems(2, &AppendDefs, &Describe);`（不描述的传 nullptr） */
struct XWCORE_API FXWItemKindRegistrar
{
	FXWItemKindRegistrar(int32 Order, XWItems::FItemDefsAppender Append, XWItems::FItemDescriber Describe = nullptr);
};
