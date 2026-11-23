// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Progress/ProgressTree.h"

/**
 * FCivilizationProgress：一个文明在星位图上走到哪了。
 *
 * 两条树干（知识、社会）同时推进，各有各的当前研究项（照文明6 科技与市政并行研究）。
 * 时代不看星位图：全世界共用一个，见 `World/Era.h`。
 */
struct FCivilizationProgress
{
	/** 已经研完的节点 */
	TSet<FName> Researched;

	/** 每条树各自的当前研究项（并行） */
	FName CurrentResearch[static_cast<int32>(EProgressTree::Num)];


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
		return CurrentResearch[static_cast<int32>(Tree)];
	}

	/** 这棵树已研究的节点数（模块内用） */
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

	/** 把某棵树的当前研究项设成这个节点：能研的星里随便挑（每条树干同时研究一颗）；换来换去进度按星存着 */
	XWCORE_API EResearchResult SetResearch(FName NodeId,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 往当前研究项里投燃料。
	 *
	 * @param Cost 这颗星的花费（`FProgressNode::Cost`）
	 * @param OutCompleted 若研完了，写回节点 id
	 * @return 实际消耗掉的燃料（研完时会有剩余不消耗）
	 */
	XWCORE_API float InvestFuel(EProgressTree Tree, float Fuel,
		FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
		float Cost, FName& OutCompleted);

	/**
	 * 这个东西解锁了没有（一切解锁都挂星）。
	 *
	 * 按标签解锁的内容（建筑、改良等，有 `FXWUnlockTagRegistrar` 登记的）看它带的解锁标签（`Unlock.*`）：解锁那个标签的星点亮了就算；
	 * 序列的阶看果实结了没有；其余按 Id 找解锁它的星。⚠️ 没有星解锁的一律锁着 —— 开局能用的挂在开局点亮的那颗星上（`GetRootNodeId`）。
	 *
	 * ⚠️ 这是热路径：建筑排队、AI 评估每回合问几百次。
	 */
	XWCORE_API bool IsUnlocked(EUnlockType Type, FName Id,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 自动挑一个（没有王下令时用：规则兜底没开、没有王、或玩家操控的国）：这条树干上按星表的顺序取第一个能研的，保证确定。
	 */
	XWCORE_API FName PickNextResearch(EProgressTree Tree,
		const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);

	/**
	 * 这一阶的果实结了没有：果实表里这一阶的树枝全点完、要求的前一颗果实也结了。
	 * 果实表里没有这一阶 = 不用果实（凡人、神）
	 */
	XWCORE_API bool IsFruitRipe(FName Rank, const FCivilizationProgress& Progress, const FProgressTreeSet& Trees);
}
