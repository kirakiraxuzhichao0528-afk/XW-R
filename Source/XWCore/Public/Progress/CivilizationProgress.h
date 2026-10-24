// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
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

	/** 这一手（第一版落地 L2a-4）：每片星河抽到的几颗星，只能在这里面挑；研完一颗清空，下一回合重抽（`XWStarDraw`） */
	TArray<FName> Offer[(int32)EProgressTree::Num];
	/** 上一手里没被选的（下一手抽到它的权重减半） */
	TArray<FName> LastOffer[(int32)EProgressTree::Num];
	/** 志向：每片星河想往哪个星座走（星座 Id，空 = 没定）；这个星座的星抽到的权重加大。只定方向，不定哪颗星 */
	FName Direction[(int32)EProgressTree::Num];

	/** 节点 id → 已经投进去多少燃料 */
	TMap<FName, float> Invested;

	/** 已经达成的尤里卡 / 鼓舞 */
	TSet<FName> AchievedBoosts;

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
		for (int32 T = 0; T < (int32)EProgressTree::Num; ++T) { Ar << P.Offer[T] << P.LastOffer[T] << P.Direction[T]; }   // 这一手、上一手、志向（L2a-4，原研究队列）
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

	/** 不在这一手里（只能从这片星河这一手抽到的星里挑，L2a-4） */
	NotOffered,

	Num
};



namespace XWProgress
{
	/** 一颗星的实际花费 —— 按层定，达成灵感后打折（L2a 起不随世界时代变） */
	XWCORE_API float GetEffectiveCost(const FProgressNode& Node,
		const FCivilizationProgress& Progress, const FProgressParams& Params);

	/** 能不能开始研究这个节点（只看前置；在不在这一手由 SetResearch 查） */
	XWCORE_API EResearchResult CanResearch(FName NodeId,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** 把某棵树的当前研究项设成这个节点：要在这片星河这一手里（L2a-4）；这一手里的几颗之间可以换，进度按星存着 */
	XWCORE_API EResearchResult SetResearch(FName NodeId,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 往当前研究项里投燃料。
	 *
	 * @param Cost 这颗星现在的实际花费（灵感、传播都算进去，`XWStarDraw::GetCost`）
	 * @param OutCompleted 若研完了，写回节点 id；研完时这片星河的这一手清空（没选的记进上一手）
	 * @return 实际消耗掉的燃料（研完时会有剩余不消耗）
	 */
	XWCORE_API float InvestFuel(EProgressTree Tree, float Fuel,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
		float Cost, FName& OutCompleted);

	/**
	 * ⭐⭐ 这个东西解锁了没有（L2a 起一切解锁都挂星）。
	 *
	 * 区域、建筑、改良看它带的解锁标签（`Unlock.*`）：解锁那个标签的星点亮了就算；
	 * 其余按 Id 找解锁它的星。⚠️ 没有星解锁的一律锁着 —— 开局能用的（主堡、王座、先祖石碑、麦田、祭祀、传教）挂在第一颗星上，
	 * 第一颗星开局点亮。
	 *
	 * ⚠️ 这是热路径：区域放置、建筑排队、AI 评估每回合问几百次。
	 */
	XWCORE_API bool IsUnlocked(EUnlockType Type, FName Id,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * ⭐ 自动挑一个（没开规则兜底的文明用）：这一手里按抽到的顺序取第一个能研的 —— ⚠️ 确定性。
	 */
	XWCORE_API FName PickNextResearch(EProgressTree Tree,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);
}
