// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Progress/EraTypes.h"
#include "Progress/ProgressTree.h"

/**
 * ============================================================================
 * FCivilizationProgress —— 一个文明在三棵树上走到哪了
 * ============================================================================
 *
 * 【三棵树**同时**推进】
 *   照文明6：科技与市政是并行研究的，各有各的当前项。
 *   我们多一棵神学树，所以是三个并行的研究槽。
 *
 * 【⭐ 时代由三棵树综合推进】（2026-08-31 用户修订）
 *
 *   > ⚠️ 这推翻了 L4-1 的「神学树即时代的进度条」。
 *   > 影响：时代重新变回**文明的整体进度**，而不是神学阶段。
 *
 *   ⚠️ 时代**可逆**（L1-2）。而时代是神迹轨的解锁门槛（M3.5）——
 *      于是**一个崩坏中的文明会失去建神迹的资格**。
 * ============================================================================
 */
struct FCivilizationProgress
{
	/** 已经研完的节点 */
	TSet<FName> Researched;

	/** ⭐ 三棵树各自的当前研究项（并行） */
	FName CurrentResearch[(int32)EProgressTree::Num];

	/**
	 * 每棵树的研究队列（玩家介入 A-9b，只有玩家的文明用）：点了还锁着的节点，缺的前置按依赖先后排进各自那棵树；
	 * 这棵树空下来时从队首取下一个能研的（`XWProgress::PullQueuedResearch`）。AI 不用，永远是空的
	 */
	TArray<FName> ResearchQueue[(int32)EProgressTree::Num];

	/** 节点 id → 已经投进去多少燃料 */
	TMap<FName, float> Invested;

	/** 已经达成的尤里卡 / 鼓舞 */
	TSet<FName> AchievedBoosts;

	/** 当前时代。⚠️ 会退 */
	int32 Era = 0;

	bool HasResearched(FName NodeId) const { return Researched.Contains(NodeId); }

	bool HasBoost(FName NodeId) const { return AchievedBoosts.Contains(NodeId); }

	float GetInvested(FName NodeId) const
	{
		const float* Found = Invested.Find(NodeId);
		return Found ? *Found : 0.0f;
	}

	FName GetCurrentResearch(EProgressTree Tree) const
	{
		return CurrentResearch[(int32)Tree];
	}

	/** 这棵树已研究的节点数（模块内用；旧 H-57 去掉了只为已删面板加的导出） */
	int32 CountResearched(EProgressTree Tree,
		const FProgressTreeSet& Trees) const;

	friend FArchive& operator<<(FArchive& Ar, FCivilizationProgress& P)
	{
		XWArchive::SerializeSorted(Ar, P.Researched);
		for (FName& Current : P.CurrentResearch)
		{
			Ar << Current;
		}
		XWArchive::SerializeSorted(Ar, P.Invested);
		XWArchive::SerializeSorted(Ar, P.AchievedBoosts);
		Ar << P.Era;
		for (TArray<FName>& Queue : P.ResearchQueue) { Ar << Queue; }   // 研究队列（玩家介入 A-9b）—— 80 → 81
		return Ar;
	}
};


/** 开始研究失败的原因 */
enum class EResearchResult : uint8
{
	Ok = 0,
	UnknownNode,
	AlreadyResearched,
	MissingPrerequisite,

	/** ⭐ 这棵树本身还没解锁（神学树要先在市政树上研出「神秘主义」） */
	TreeLocked,

	Num
};



namespace XWProgress
{
	/**
	 * 一个节点的实际花费 —— 达成尤里卡/鼓舞后打折。
	 *
	 * @param WorldEra ⭐ 世界时代（所有文明个体时代的**中位数**）——
	 *        节点早于它便宜 20%、晚于它贵 20%（文明6 真规则）。
	 *        ⚠️ 传负数 = 不做时代修正。
	 */
	XWCORE_API float GetEffectiveCost(const FProgressNode& Node,
		const FCivilizationProgress& Progress, const FProgressParams& Params,
		int32 WorldEra = -1);

	/**
	 * 点了还锁着的节点（玩家介入 A-9b）：把它和所有没研完的前置按依赖先后（前置在前）排进各自那棵树的队列（覆盖原队列），
	 * 每棵涉及的树队首现在能研就立刻换成它（已投的进度按节点存着，换来换去不丢）。返回排了几项
	 */
	XWCORE_API int32 PlanResearchPath(FName Target, FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** 这棵树空着时，从队列里取下一个能研的（研完的先丢掉；队首还缺别的树的前置就等着） */
	XWCORE_API void PullQueuedResearch(EProgressTree Tree, FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** 能不能开始研究这个节点 */
	XWCORE_API EResearchResult CanResearch(FName NodeId,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** 把某棵树的当前研究项设成这个节点 */
	XWCORE_API EResearchResult SetResearch(FName NodeId,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 往当前研究项里投燃料。
	 *
	 * @param OutCompleted 若研完了，写回节点 id
	 * @return 实际消耗掉的燃料（研完时会有剩余不消耗）
	 */
	XWCORE_API float InvestFuel(EProgressTree Tree, float Fuel,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
		const FProgressParams& Params, FName& OutCompleted, int32 WorldEra = -1);

	/**
	 * ⭐⭐ 这个东西解锁了没有。
	 *
	 * ⚠️ **没有任何节点提到的东西视为"不需要解锁"** ——
	 *    比如城市中心。把"没人解锁"当成"永远锁着"会让游戏从第一回合就瘫痪。
	 *
	 * ⚠️ 这是热路径：区域放置、建筑排队、AI 评估每回合问几百次。
	 */
	XWCORE_API bool IsUnlocked(EUnlockType Type, FName Id,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 开局清单：不挂任何节点、一开局就能用的东西。
	 * ⚠️ 不在清单上又没有节点解锁的，一律锁着。内容在 `ProgressContent.cpp`。
	 */
	XWCORE_API bool IsAvailableFromStart(EUnlockType Type, FName Id);

	/**
	 * ⭐ 按三棵树的综合进度重算时代。
	 *
	 * ⚠️ **可逆** —— 节点被剥夺时时代会退。
	 * @return 时代有没有变
	 */
	XWCORE_API bool RecomputeEra(FCivilizationProgress& Progress,
		const FProgressTreeSet& Trees, const FProgressParams& Params);

	/**
	 * ⭐ 自动挑一个能研的节点（AI 与调试用）。
	 * 按树里的顺序取第一个可研的 —— ⚠️ 确定性，不按哈希。
	 */
	XWCORE_API FName PickNextResearch(EProgressTree Tree,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);
}
