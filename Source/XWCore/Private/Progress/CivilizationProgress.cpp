// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/CivilizationProgress.h"
#include "Core/XWText.h"

const TCHAR* GetEraName(EEra Era)
{
	switch (Era)
	{
	case EEra::Ancient:     return XWText::Ptr(TEXT("Enum.EEra.Ancient"));
	case EEra::Classical:   return XWText::Ptr(TEXT("Enum.EEra.Classical"));
	case EEra::Medieval:    return XWText::Ptr(TEXT("Enum.EEra.Medieval"));
	case EEra::Renaissance: return XWText::Ptr(TEXT("Enum.EEra.Renaissance"));
	case EEra::Industrial:  return XWText::Ptr(TEXT("Enum.EEra.Industrial"));
	case EEra::Modern:      return XWText::Ptr(TEXT("Enum.EEra.Modern"));
	case EEra::Atomic:      return XWText::Ptr(TEXT("Enum.EEra.Atomic"));
	case EEra::Information: return XWText::Ptr(TEXT("Enum.EEra.Information"));
	case EEra::Future:      return XWText::Ptr(TEXT("Enum.EEra.Future"));
	default:                return XWText::Ptr(TEXT("Enum.EEra.Default"));
	}
}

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
	//   ⭐ 世界时代是**所有文明个体时代的中位数**，不是某一家的进度。
	//   ⚠️⚠️ 这是本作第一条真的用上时代的规则 ——
	//      在此之前 `Progress.Era` 每回合照常重算，⭐ 而全库只有「外神逼近」读它。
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
	const FName Node = Trees.FindUnlockingNode(Type, Id);

	// ⚠️ 没有任何节点提到它 = **锁着**，除非它在开局清单上（2026-09-26 反转）。
	//
	//    旧规则是「没节点 = 不需要解锁」，为的是让农场开局就能用。
	//    ⚠️ 但星位图只写到远古，后面时代的东西一旦没有节点挂着，
	//    按旧规则就会开局白送（港口、市场、剧院……）。
	//    所以反过来：开局能用的东西列成清单，其余一律要节点。
	if (Node.IsNone())
	{
		return IsAvailableFromStart(Type, Id);
	}

	return Progress.HasResearched(Node);
}

bool RecomputeEra(FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
	const FProgressParams& Params)
{
	// ⚠️⚠️ **2026-09-04 改真**（M6.2-1）。
	//
	//   旧实现是自己编的：
	//       ~~时代 = 已研究节点总数 ÷ NodesPerEra~~
	//
	//   ⚠️ 而每个节点上**早就带着 `Era` 标签**，那段代码完全没看它 ——
	//      ⭐ 真文明6 规则要的数据现成就有，只是没被用。
	//
	// 【⭐ 真文明6 的推进规则】（已核实）
	//
	//     进入新时代 = **拥有任一属于新时代的科技或市政**
	//                  **或** 拥有当前时代的**全部**科技或市政
	//
	//   ⚠️ 时代得分 / 黄金时代是 R&F 的另一套系统，不掺进来。
	//
	// 【本作的两处扩展】
	//   ⭐ 第三棵树（神学）；⭐ 时代**可逆**（文明6 不可逆）。

	// --- ① 「拥有任一属于新时代的节点」---
	int32 HighestOwned = 0;
	for (FName Id : Progress.Researched)
	{
		if (const FProgressNode* Node = Trees.FindNode(Id))
		{
			HighestOwned = FMath::Max(HighestOwned, Node->Era);
		}
	}

	// --- ② 「拥有当前时代的全部节点」---
	//
	//   ⚠️ 文明6 里这个"全部"是**按树**算的（全部科技 **或** 全部市政），
	//      不是三棵树加起来一锅算。
	//      ⭐ 一锅算的话，任何一棵树没点完就会把另外两棵拖住 ——
	//         那等于把三棵树焊成了一棵。
	int32 CompletedThrough = -1;
	for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
	{
		TArray<FName> Ids;
		Trees.GetNodesOf((EProgressTree)TreeIndex, Ids);

		// 这棵树里，从第 0 个时代往上，连续点满到哪一档
		for (int32 Era = 0; Era < GetEraCount(); ++Era)
		{
			int32 Count = 0;
			bool bAll = true;
			for (FName Id : Ids)
			{
				const FProgressNode* Node = Trees.FindNode(Id);
				if (!Node || Node->Era != Era) { continue; }

				++Count;
				if (!Progress.HasResearched(Id)) { bAll = false; break; }
			}

			// ⚠️ 一个**没有任何节点**的时代不算"点满了" ——
			//    ⭐ 否则内容还没填的时代会白送一档，
			//       而且是那种"数值自己往上跳、谁也没做错什么"的白送。
			if (Count == 0 || !bAll) { break; }

			CompletedThrough = FMath::Max(CompletedThrough, Era);
		}
	}

	const int32 NewEra = FMath::Clamp(
		FMath::Max(HighestOwned, CompletedThrough + 1), 0, GetEraCount() - 1);

	// ⚠️ **可逆** —— 节点被剥夺时时代会退（L1-2，本作独有）。
	//    ⭐ 这条现在是**自动成立**的：时代每次都从"已研究集合"重算，
	//       集合变小，算出来的时代自然就小了。
	//    而时代是神迹轨的解锁门槛（M3.5），
	//    所以一个崩坏中的文明会**失去建神迹的资格**。
	if (NewEra == Progress.Era)
	{
		return false;
	}

	Progress.Era = NewEra;
	return true;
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
