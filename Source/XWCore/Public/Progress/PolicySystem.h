// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Progress/PolicyTypes.h"
#include "World/YieldTypes.h"

struct FCivilizationProgress;
class FProgressTreeSet;

/**
 * ============================================================================
 * 政体与政令的规则（2026-09-26 换成新逻辑，ER-6-4）
 * ============================================================================
 *
 * 【插槽从哪来】政体给多少王令槽、多少城令槽。没有政体 = 一个槽都没有。
 *
 * 【什么时候要花钱】
 *     填**空位**        免费
 *     **换掉**已有的卡  花金币；手里有免费次数先扣免费次数
 *   ⚠️ 不提供单独的「拔卡」接口：有了它，"拔掉再插"就绕开了换卡费。
 *
 * 【免费次数】研完一个**社会**节点 +1。研知识、非凡不送。
 *
 * 【效果怎么算】这里只管「插了什么」。**效果随城主四维缩放**，要读世界（城主是谁），
 *    所以求和在 `World/Governance.h`，不在这里。
 *
 * 【⭐⭐ 这里没有「玩家指定插哪张卡」的函数】（架构原则 7）
 * ============================================================================
 */

namespace XWPolicy
{
	/** 按当前政体重建插槽。⭐ 已插的卡**能留则留** */
	XWCORE_API void RebuildSlots(FCivilizationPolicies& Policies);

	/** 能不能改用这个政体。bTheocracy = 犹格文明（只能用神权政体，E-3a），AI 传 false（只能用 AI 政体） */
	XWCORE_API EPolicyChangeResult CanAdoptGovernment(FName GovernmentId,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees, bool bTheocracy);

	/** ⚠️ 这里不收费：AI 由系统自动换政体；玩家换政体走指令「换政体」，窗口外按换卡价收（B-e） */
	XWCORE_API EPolicyChangeResult AdoptGovernment(FName GovernmentId,
		FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, bool bTheocracy);

	/** 这次换卡（或玩家换政体）要花多少金币。⚠️ 填空位或免费窗口开着时返回 0 */
	XWCORE_API float GetSwapCost(const FCivilizationPolicies& Policies,
		const FCivilizationProgress& Progress, const FPolicyParams& Params,
		bool bSlotIsEmpty);

	/** 能不能把这张卡插进去 —— 失败时说得出具体哪一条不满足。卡可以是政令，也可以是神令（`XWDecrees`，只进神令槽，E-3a） */
	XWCORE_API EPolicyChangeResult CanSlotCard(FName CardId, int32 SlotIndex,
		const FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, const FYields& Treasury, const FPolicyParams& Params);

	/** 插卡。⚠️ 成功时会从 Treasury 里扣金币 */
	XWCORE_API EPolicyChangeResult SlotCard(FName CardId, int32 SlotIndex,
		FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, FYields& Treasury, const FPolicyParams& Params);

	/**
	 * AI 自己把**空位**填上（免费）。分数 = 基础权重 × 玩家施加的权重修正。
	 * ⚠️ 「对应系统还没有」的政令（`bAwaitingSystem`）跳过。同分按表序取。
	 */
	XWCORE_API int32 AutoFillSlots(FCivilizationPolicies& Policies,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** 研完的节点解锁了政体或政令 → 打开免费换卡窗口（文明6 govt_3；B-e） */
	XWCORE_API void GrantFreeSwapForCompletedNode(const struct FProgressNode& Node,
		FCivilizationPolicies& Policies, bool bTheocracy);

	/** AI 该换哪个政体 —— ⏳ 占位：等级最高的，同级取槽最多的，再同取表序 */
	XWCORE_API FName PickBestGovernment(const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, bool bTheocracy);
}
