// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Core/XWText.h"

int32 FCivilizationProgress::CountResearched(EProgressTree Tree,
	const FProgressTreeSet& Trees) const
{
	int32 Count = 0;

	TArray<FName> Ids;
	Trees.GetNodesOf(Tree, Ids);
	for (FName Id : Ids)
	{
		if (Researched.Contains(Id))
		{
			++Count;
		}
	}
	return Count;
}

namespace XWProgress
{

float GetEffectiveCost(const FProgressNode& Node, const FCivilizationProgress& Progress,
	const FProgressParams& Params, int32 WorldEra)
{
	// ⭐ 达成尤里卡/鼓舞就打折（文明6 是 −40%）
	float Cost = Progress.HasBoost(Node.Id)
		? Node.Cost * FMath::Clamp(Params.BoostDiscount, 0.0f, 1.0f)
		: Node.Cost;

	// --- ⭐⭐ **世界时代**的价格修正（2026-09-11，文明6 真规则）---
	//
	//   ```
	//   节点时代 < 世界时代   →  便宜 20%   ⭐ 落后的追得快
	//   节点时代 > 世界时代   →  贵   20%   ⚠️ 领先的越往前越吃力
	//   ```
	//
	//   ⭐ 世界时代 = 全世界共用的时代（重做落地 3a，`XWEra::GetEra`）；星位图重做时再定这条还要不要。
	//
	//   ⚠️ `WorldEra < 0` = 不修正（测试与不关心时代的调用点走这条）。
	if (WorldEra >= 0)
	{
		const float Modifier = FMath::Max(0.0f, Params.EraCostModifier);

		if (Node.Era < WorldEra)      { Cost *= (1.0f - Modifier); }
		else if (Node.Era > WorldEra) { Cost *= (1.0f + Modifier); }
	}

	return Cost;
}

EResearchResult CanResearch(FName NodeId, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	const FProgressNode* Node = Trees.FindNode(NodeId);
	if (!Node)
	{
		return EResearchResult::UnknownNode;
	}

	if (Progress.HasResearched(NodeId))
	{
		return EResearchResult::AlreadyResearched;
	}

	// ⚠️ 2026-09-26：旧神学树「要先研出神秘主义才开放」的锁删除——
	//    非凡树从根节点「原始崇拜」起就开放。

	// ⚠️ 前置是 **AND** —— 全部研完才行
	for (FName Prereq : Node->Prerequisites)
	{
		if (!Progress.HasResearched(Prereq))
		{
			return EResearchResult::MissingPrerequisite;
		}
	}

	return EResearchResult::Ok;
}

int32 PlanResearchPath(FName Target, FCivilizationProgress& Progress, const FProgressTreeSet& Trees)
{
	const FProgressNode* Goal = Trees.FindNode(Target);
	if (!Goal || Progress.HasResearched(Target)) { return 0; }
	// 深度优先、前置先放：得到「前置在前」的次序（前置按表里写的先后，确定）
	TArray<FName> Order;
	TSet<FName> Seen;
	TFunction<void(FName)> Visit = [&](FName Id)
	{
		if (Seen.Contains(Id) || Progress.HasResearched(Id)) { return; }
		Seen.Add(Id);
		const FProgressNode* Node = Trees.FindNode(Id);
		if (!Node) { return; }
		for (const FName& Pre : Node->Prerequisites) { Visit(Pre); }
		Order.Add(Id);
	};
	Visit(Target);
	bool bTouched[(int32)EProgressTree::Num] = {};
	for (const FName& Id : Order)
	{
		const int32 T = (int32)Trees.FindNode(Id)->Tree;
		if (!bTouched[T]) { Progress.ResearchQueue[T].Reset(); bTouched[T] = true; }   // 涉及的树：队列换成这条路
		Progress.ResearchQueue[T].Add(Id);
	}
	for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
	{
		if (!bTouched[T] || Progress.ResearchQueue[T].Num() == 0) { continue; }
		const FName Front = Progress.ResearchQueue[T][0];
		if (CanResearch(Front, Progress, Trees) == EResearchResult::Ok)   // 队首现在能研：换成它（同文明6 换研究路线）
		{
			SetResearch(Front, Progress, Trees);
			Progress.ResearchQueue[T].RemoveAt(0);
		}
	}
	return Order.Num();
}

void PullQueuedResearch(EProgressTree Tree, FCivilizationProgress& Progress, const FProgressTreeSet& Trees)
{
	TArray<FName>& Queue = Progress.ResearchQueue[(int32)Tree];
	if (!Progress.GetCurrentResearch(Tree).IsNone()) { return; }
	while (Queue.Num() > 0 && Progress.HasResearched(Queue[0])) { Queue.RemoveAt(0); }
	if (Queue.Num() > 0 && CanResearch(Queue[0], Progress, Trees) == EResearchResult::Ok)
	{
		SetResearch(Queue[0], Progress, Trees);
		Queue.RemoveAt(0);
	}
}

EResearchResult SetResearch(FName NodeId, FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	const EResearchResult Result = CanResearch(NodeId, Progress, Trees);
	if (Result != EResearchResult::Ok)
	{
		return Result;
	}

	const FProgressNode* Node = Trees.FindNode(NodeId);
	Progress.CurrentResearch[(int32)Node->Tree] = NodeId;

	// ⚠️ 不清空已投入的燃料 —— 文明6 里换研究方向不会丢进度，
	//    换回来时接着算。这让"临时插一个急需的科技"成为可行的操作。
	return EResearchResult::Ok;
}

float InvestFuel(EProgressTree Tree, float Fuel, FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, const FProgressParams& Params, FName& OutCompleted,
	int32 WorldEra)
{
	OutCompleted = NAME_None;

	if (Fuel <= 0.0f)
	{
		return 0.0f;
	}

	const FName NodeId = Progress.CurrentResearch[(int32)Tree];
	const FProgressNode* Node = Trees.FindNode(NodeId);
	if (!Node)
	{
		return 0.0f;   // 没在研究任何东西
	}

	if (Progress.HasResearched(NodeId))
	{
		Progress.CurrentResearch[(int32)Tree] = NAME_None;
		return 0.0f;
	}

	const float Cost = GetEffectiveCost(*Node, Progress, Params, WorldEra);
	float& Invested = Progress.Invested.FindOrAdd(NodeId);

	const float Needed = FMath::Max(0.0f, Cost - Invested);
	const float Spent = FMath::Min(Fuel, Needed);
	Invested += Spent;

	if (Invested + KINDA_SMALL_NUMBER >= Cost)
	{
		Progress.Researched.Add(NodeId);
		Progress.CurrentResearch[(int32)Tree] = NAME_None;
		OutCompleted = NodeId;

		// ⚠️ 研完之后把投入记录清掉 —— 留着只会让存档越来越大，
		//    而"研完了"这件事已经在 Researched 里了。
		Progress.Invested.Remove(NodeId);
	}

	// ⚠️ 只消耗真正投进去的那部分。溢出的燃料由调用方决定怎么办
	//    （文明6 里科技的溢出会滚到下一项）。
	return Spent;
}

bool IsUnlocked(EUnlockType Type, FName Id, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	// 神的特色（3d-7）：跟着被替换的那种一起解锁
	if (const FName Replaced = GetReplaced(Type, Id); !Replaced.IsNone() && Replaced != Id)
	{
		return IsUnlocked(Type, Replaced, Progress, Trees);
	}

	const FName Node = Trees.FindUnlockingNode(Type, Id);

	// ⚠️ 没有任何节点提到它 = **锁着**，除非它在开局清单上（2026-09-26 反转）。
	//
	//    旧规则是「没节点 = 不需要解锁」，为的是让农场开局就能用。
	//    ⚠️ 但星位图只写到远古，后面时代的东西一旦没有节点挂着，
	//    按旧规则就会开局白送（港口、市场、剧院……）。
	//    所以反过来：开局能用的东西列成清单，其余一律要节点。
	if (Node.IsNone())
	{
		// 临时（3d-6）：远古之后级别的内容还没有节点，算解锁了，开不开由时代表管；星位图重做时删
		return IsAvailableFromStart(Type, Id) || IsLaterTier(Type, Id);
	}

	return Progress.HasResearched(Node);
}

FName PickNextResearch(EProgressTree Tree, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	TArray<FName> Ids;
	Trees.GetNodesOf(Tree, Ids);

	// ⚠️ 按树里的顺序取第一个可研的 —— 确定性，不按哈希。
	//    ⏳ AI 真正的选择逻辑在 M8（效用评估），这里只是个能跑的默认。
	for (FName Id : Ids)
	{
		if (CanResearch(Id, Progress, Trees) == EResearchResult::Ok)
		{
			return Id;
		}
	}
	return NAME_None;
}

} // namespace XWProgress
