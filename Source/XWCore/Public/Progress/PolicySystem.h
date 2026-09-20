// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Progress/PolicyTypes.h"
#include "World/YieldTypes.h"

struct FCivilizationProgress;
class FProgressTreeSet;

/**
 * ============================================================================
 * 政体与政策卡的规则
 * ============================================================================
 *
 * 【⭐ 插槽从哪来】
 *
 *     世俗插槽 = 当前政体的配比表
 *     神学插槽 = ⌊已研神学节点数 / TheologyNodesPerSlot⌋，封顶 MaxTheologySlots
 *
 *   ⚠️ 两条路互不相干 —— 这正是"两套插槽独立"的落地方式。
 *
 * 【⭐ 什么时候要花钱】
 *
 *     填**空位**        免费
 *     **换掉**已有的卡  花钱（世俗→金币，神学→信仰）
 *     手里有免费次数    先扣免费次数
 *
 *   ⚠️ "填空位免费"是我们对文明6 的一处简化：文明6 里免费窗口之外
 *      任何改动都收费。但空位实际上只在刚换完政体时出现，
 *      而换政体本来就送一次免费改动 —— 两者近乎等价。
 *
 *   ⚠️ 而且**不提供单独的「拔卡」接口**：有了它，
 *      "拔掉再插"就成了绕开换卡费的免费路径。
 *
 * 【⭐ 免费次数怎么攒】（文明6 的规则）
 *   研完一个**市政**节点 → 世俗免费次数 +1
 *   研完一个**神学**节点 → 神学免费次数 +1
 *   ⚠️ 研科技不送 —— 文明6 里科技不开免费换卡窗口。
 *
 * 【⭐⭐ 这里没有「玩家指定插哪张卡」的函数】（架构原则 7）
 *   玩家改 FPolicyInfluence 的权重，AutoFillSlots 里 AI 自己挑。
 * ============================================================================
 */

namespace XWPolicy
{
	/** 神学树进度换算出几个信条位 */
	XWCORE_API int32 ComputeTheologySlotCount(const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, const FPolicyParams& Params);

	/**
	 * 按当前政体与神学进度重建插槽。
	 * ⭐ 已插的卡**能留则留** —— 换政体不该把攒的卡全打掉。
	 */
	XWCORE_API void RebuildSlots(FCivilizationPolicies& Policies,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
		const FPolicyParams& Params);

	/** 能不能改用这个政体 */
	XWCORE_API EPolicyChangeResult CanAdoptGovernment(FName GovernmentId,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** ⚠️ 换政体本身不收费（文明6 也不收），收费的是卡 */
	XWCORE_API EPolicyChangeResult AdoptGovernment(FName GovernmentId,
		FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, const FPolicyParams& Params);

	/** 这次换卡要花多少。⚠️ 有免费次数时返回 0 */
	XWCORE_API float GetSwapCost(EPolicyDomain Domain,
		const FCivilizationPolicies& Policies, const FCivilizationProgress& Progress,
		const FPolicyParams& Params, bool bSlotIsEmpty);

	/** 能不能把这张卡插进去 —— ⭐ 失败时说得出**具体**哪一条不满足 */
	XWCORE_API EPolicyChangeResult CanSlotCard(FName CardId, EPolicyDomain Domain,
		int32 SlotIndex, const FCivilizationPolicies& Policies,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
		const FYields& Treasury, const FPolicyParams& Params);

	/** 插卡。⚠️ 成功时会从 Treasury 里扣钱 / 扣信仰 */
	XWCORE_API EPolicyChangeResult SlotCard(FName CardId, EPolicyDomain Domain,
		int32 SlotIndex, FCivilizationPolicies& Policies,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
		FYields& Treasury, const FPolicyParams& Params);

	/**
	 * ⭐⭐ AI 自己把**空位**填上（免费，所以不会因为没钱而瘫着）。
	 *
	 * 挑卡的分数 = 卡的基础权重 × 玩家施加的权重修正。
	 * ⚠️ 同分时按表里的顺序取 —— 确定性，不按哈希。
	 */
	XWCORE_API int32 AutoFillSlots(FCivilizationPolicies& Policies,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** 研完一个节点 → 攒一次免费改动（⚠️ 只有市政树与神学树给） */
	XWCORE_API void GrantFreeSwapForCompletedNode(EProgressTree Tree,
		FCivilizationPolicies& Policies);

	/** AI 该换哪个政体 —— ⏳ 占位：取插槽最多的那个 */
	XWCORE_API FName PickBestGovernment(const FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees);

	/**
	 * ⭐⭐ **这个文明现在吃到多少这种效果**（2026-09-11）—— 政策层唯一的出口。
	 *
	 * 把**政体自带的**与**所有插着的卡**的同类效果加起来。
	 *
	 * ⚠️ 每一个消费点都走这个函数，⭐ 于是"某张卡到底生不生效"这件事
	 *    只有一个答案，而不是每个系统各查各的。
	 *
	 * @param Yield 只对 `CapitalYield` 有意义；其余类型传 `Num` 表示不筛
	 */
	XWCORE_API float SumEffect(const FCivilizationPolicies& Policies,
		EPolicyEffectType Type, EYieldType Yield = EYieldType::Num);
}
