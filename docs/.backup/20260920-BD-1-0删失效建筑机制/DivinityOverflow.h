// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FCityRegistry;
class FDistrictRegistry;
class FXWWorld;
class FEntityRegistry;

/**
 * ============================================================================
 * 系统 A —— 神性载量与溢出外泄
 * ============================================================================
 *
 * 【⭐⭐ 溢出模型，不是压力模型】（2026-08-31 用户修订）
 *
 *   > 「只有神性仓库溢出了才会外泄，而且**只外泄溢出的那一部分**」
 *
 *   ⚠️ 早先写的「越满越泄」和「神性稳定度 = 阈值累积器」**都已作废**。
 *      这里没有"压力慢慢涨"那一层，只有一条清清楚楚的水位线：
 *      水没过堤坝才有水出去，出去的就是没过的那一截。
 *
 * 【两条溢出通道】
 *
 *       ① 神性存量  >  仓储容量        →  泄【超出的那部分】
 *       ② 神迹设施占用 > 安抚物提供的容量 →  泄【超出的那部分】
 *                                        →  超出的设施【失效】
 *
 * 【⭐⭐ 安抚物是神迹路线的准入门槛】
 *
 *   > 「神性载量用安抚物来提升，也就是说**有安抚物才可以开始建造神迹建筑**，
 *   >   强行建会直接开始外泄，并且泄完建筑会失效，除非再花信仰给建筑激活」
 *
 *   于是走神迹路线的完整代价链是：
 *
 *       冻结犹格的理性（安抚物）→ 换来神性载量 → 才敢建神迹设施 → 强大 + 响动
 *
 * 【⭐⭐ 失效 = 彻底停摆，容量够了自己回来】（2026-09-11 用户改定）
 *
 *       不产出 / 不给专家槽位 / **不收维护费** / **不占神性载量**
 *       容量够了**自动复活**，⚠️ 不花信仰
 *
 *   ⚠️⚠️ 原先的规则是"失效照收维护费、照占载量，拆掉才是止损，
 *      或者花信仰把它激活" —— ⭐ 而那两条出口**双双堵死**：
 *      强拆 2026-09-09 已关闭，花信仰激活那个函数**零调用**。
 *      ⭐⭐ 于是一旦超编，城市会一栋接一栋地废下去，而且永远回不来。
 *
 *   ⭐ 改成停摆之后，超编变成一个**可自愈**的状态：
 *      安抚物一补上，设施自己回来。⚠️ 而且不会来回抖 ——
 *      失效的那一栋已经不占载量，所以"刚废掉就又装得下"不会发生。
 *
 * 【复用】
 *   外泄事件直接走 M2.4b 的 `FDivinityLeak` 传播管线 ——
 *   当初把半径做成"由源决定"就是为了这一刻，传播代码一行不用改。
 * ============================================================================
 */

/** 一座城的神性水位 */
struct FCityDivinityStatus
{
	/** 存的神性 */
	float StoredDivinity = 0.0f;

	/** 仓储容量（回廊自带 + 仓库建筑） */
	float StorageCapacity = 0.0f;

	/** 神迹设施占用的载量 */
	float FacilityLoad = 0.0f;

	/** 安抚物等提供的载量容量 */
	float LoadCapacity = 0.0f;

	/** ⭐ 存量溢出 = max(0, 存量 − 仓储容量) */
	float GetStorageOverflow() const
	{
		return FMath::Max(0.0f, StoredDivinity - StorageCapacity);
	}

	/** ⭐ 载量溢出 = max(0, 占用 − 容量) */
	float GetLoadOverflow() const
	{
		return FMath::Max(0.0f, FacilityLoad - LoadCapacity);
	}

	/** 这一回合总共要泄多少 */
	float GetTotalOverflow() const
	{
		return GetStorageOverflow() + GetLoadOverflow();
	}

	bool IsOverflowing() const { return GetTotalOverflow() > 0.0f; }
};


/** 一座城这一回合的溢出结算 */
struct FDivinityOverflowResult
{
	FCityDivinityStatus Status;

	/** 实际泄出去的量 */
	float LeakedAmount = 0.0f;

	/** ⭐ 本回合因载量溢出而**失效**的建筑 */
	TArray<FName> DeactivatedBuildings;
};


/** 系统 A 的规则参数 */
struct FDivinityOverflowParams
{
	/**
	 * 设施外泄的半径。
	 * ⚠️ 与失控者的半径分开配 —— 一座漏了的神迹设施波及的范围
	 *    和一个失控的人不是一回事。占位同为 2 环。
	 */
	int32 FacilityLeakRadius = 2;
};


namespace XWDivinityOverflow
{
	/** 量一量这座城的神性水位 */
	XWCORE_API FCityDivinityStatus GetStatus(FCityHandle City,
		const FCityRegistry& Cities, const FDistrictRegistry& Districts,
		const FXWWorld* World = nullptr);

	/**
	 * ⭐ 建神迹设施前：载量还够不够。
	 *
	 * ⚠️ 返回 false **不等于不能建** —— 用户定的是「强行建会直接开始外泄」。
	 *    所以这是给 UI 的一个警告，不是一道禁令。
	 */
	XWCORE_API bool HasCapacityFor(FCityHandle City, float ExtraLoad,
		const FCityRegistry& Cities, const FDistrictRegistry& Districts,
		const FXWWorld* World = nullptr);

	/**
	 * ⭐⭐ 每回合结算超编：**该废的废，能回的回**（2026-09-11 用户改定）。
	 *
	 * ⚠️ 从**最后建的**开始失效 —— 后建的那栋才是压垮骆驼的那根稻草，
	 *    让先建的先失效会很反直觉。⭐ 一回合只动一栋，给人反应的时间。
	 *
	 * ⭐ 复活不要钱：容量够了它自己回来。⚠️ 也**不会抖** ——
	 *    失效的那一栋已经不占载量，所以"废掉之后立刻又装得下"这件事不会发生：
	 *    要它回来，得先有**新的**容量（补安抚物）或**别的**设施腾出位置。
	 *
	 * @param OutDeactivated 本回合新失效的建筑 id
	 * @param OutReactivated ⭐ 本回合自己回来的建筑 id
	 */
	XWCORE_API void DeactivateOverloadedFacilities(FCityHandle City,
		const FCityRegistry& Cities, FDistrictRegistry& Districts,
		TArray<FName>& OutDeactivated, const FXWWorld* World = nullptr,
		TArray<FName>* OutReactivated = nullptr);
}
