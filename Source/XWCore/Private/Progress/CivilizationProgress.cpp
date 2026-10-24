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
	const FProgressParams& Params)
{
	// ⭐ 达成尤里卡/鼓舞就打折（文明6 是 −40%）；世界时代的价格修正 L2a 删了
	return Progress.HasBoost(Node.Id)
		? Node.Cost * FMath::Clamp(Params.BoostDiscount, 0.0f, 1.0f)
		: Node.Cost;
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

EResearchResult SetResearch(FName NodeId, FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	const EResearchResult Result = CanResearch(NodeId, Progress, Trees);
	if (Result != EResearchResult::Ok)
	{
		return Result;
	}

	const FProgressNode* Node = Trees.FindNode(NodeId);
	if (!Progress.Offer[(int32)Node->Tree].Contains(NodeId))
	{
		return EResearchResult::NotOffered;   // 只能从这一手里挑（L2a-4）
	}
	Progress.CurrentResearch[(int32)Node->Tree] = NodeId;

	// ⚠️ 不清空已投入的燃料 —— 文明6 里换研究方向不会丢进度，
	//    换回来时接着算。这让"临时插一个急需的科技"成为可行的操作。
	return EResearchResult::Ok;
}

float InvestFuel(EProgressTree Tree, float Fuel, FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees, float Cost, FName& OutCompleted)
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

	float& Invested = Progress.Invested.FindOrAdd(NodeId);

	const float Needed = FMath::Max(0.0f, Cost - Invested);
	const float Spent = FMath::Min(Fuel, Needed);
	Invested += Spent;

	if (Invested + KINDA_SMALL_NUMBER >= Cost)
	{
		Progress.Researched.Add(NodeId);
		Progress.CurrentResearch[(int32)Tree] = NAME_None;
		OutCompleted = NodeId;

		// 这一手用完了：没选的记进上一手（下一手抽到它们的权重减半），下一回合重抽（L2a-4）
		Progress.LastOffer[(int32)Tree] = Progress.Offer[(int32)Tree];
		Progress.LastOffer[(int32)Tree].Remove(NodeId);
		Progress.Offer[(int32)Tree].Reset();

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

	// 区域、建筑、改良：看带的解锁标签（L2a，`C0-12`）
	if (UsesUnlockTags(Type))
	{
		const TArray<FName>* Tags = GetContentTags(Type, Id);
		if (!Tags) { return false; }
		for (FName Tag : *Tags)
		{
			if (!IsUnlockTag(Tag)) { continue; }
			const FName Star = Trees.FindUnlockingNode(EUnlockType::Tag, Tag);
			if (!Star.IsNone() && Progress.HasResearched(Star)) { return true; }
		}
		return false;
	}

	// ⚠️ 没有任何星提到它 = **锁着**（2026-09-26 反转，L2a 起开局清单也挂到第一颗星上）
	const FName Node = Trees.FindUnlockingNode(Type, Id);
	return !Node.IsNone() && Progress.HasResearched(Node);
}

FName PickNextResearch(EProgressTree Tree, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	// 这一手里按抽到的顺序取第一个能研的 —— 确定性（L2a-4）
	for (FName Id : Progress.Offer[(int32)Tree])
	{
		if (CanResearch(Id, Progress, Trees) == EResearchResult::Ok)
		{
			return Id;
		}
	}
	return NAME_None;
}

} // namespace XWProgress
