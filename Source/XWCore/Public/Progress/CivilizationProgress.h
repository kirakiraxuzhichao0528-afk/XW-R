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


	/** 节点 id → 已经投进去多少燃料 */
	TMap<FName, float> Invested;

	bool HasResearched(FName NodeId) const { return Researched.Contains(NodeId); }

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
		XWArchive::SerializeSorted(Ar, P.Invested);   // 灵感、这一手、上一手 2.0 落地 B6-14 删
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

	Num
};



namespace XWProgress
{
	/** 能不能开始研究这个节点（只看前置） */
	XWCORE_API EResearchResult CanResearch(FName NodeId,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/** 把某棵树的当前研究项设成这个节点：能研的星里随便挑（2.0 落地 B6-14：抽牌删了，每条树干同时研究一颗）；换来换去进度按星存着 */
	XWCORE_API EResearchResult SetResearch(FName NodeId,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 往当前研究项里投燃料。
	 *
	 * @param Cost 这颗星的花费（`FProgressNode::Cost`；灵感、传播 2.0 落地 B6-14 删）
	 * @param OutCompleted 若研完了，写回节点 id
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
	 * ⭐ 自动挑一个（没有王下令时用，犹格之国在临世交给王之前也是它，2.0 落地 B6-16）：这条树干上按星表的顺序取第一个能研的 —— ⚠️ 确定性。
	 */
	XWCORE_API FName PickNextResearch(EProgressTree Tree,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 这一阶的果实结了没有（2.0 落地 B6-15）：果实表里这一阶的树枝全点完、要求的前一颗果实也结了。
	 * 果实表里没有这一阶 = 不用果实（凡人、神）
	 */
	XWCORE_API bool IsFruitRipe(FName Rank, const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);
}
