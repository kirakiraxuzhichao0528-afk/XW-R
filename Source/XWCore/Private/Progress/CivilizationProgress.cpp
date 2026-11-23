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

	// 前置是 AND：全部研完才行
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
	Progress.CurrentResearch[static_cast<int32>(Node->Tree)] = NodeId;

	// 不清空已投入的燃料：照文明6，换研究方向不丢进度，换回来接着算，
	// 于是「临时插一个急需的科技」是可行的操作。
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

	const FName NodeId = Progress.CurrentResearch[static_cast<int32>(Tree)];
	const FProgressNode* Node = Trees.FindNode(NodeId);
	if (!Node)
	{
		return 0.0f;   // 没在研究任何东西
	}

	if (Progress.HasResearched(NodeId))
	{
		Progress.CurrentResearch[static_cast<int32>(Tree)] = NAME_None;
		return 0.0f;
	}

	float& Invested = Progress.Invested.FindOrAdd(NodeId);

	const float Needed = FMath::Max(0.0f, Cost - Invested);
	const float Spent = FMath::Min(Fuel, Needed);
	Invested += Spent;

	if (Invested + KINDA_SMALL_NUMBER >= Cost)
	{
		Progress.Researched.Add(NodeId);
		Progress.CurrentResearch[static_cast<int32>(Tree)] = NAME_None;
		OutCompleted = NodeId;

		// 研完之后把投入记录清掉：留着只会让存档越来越大，「研完了」已经记在 Researched 里。
		Progress.Invested.Remove(NodeId);
	}

	// 只消耗真正投进去的那部分；溢出的燃料由调用方决定怎么办。
	return Spent;
}

bool IsUnlocked(EUnlockType Type, FName Id, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	// 神的特色：跟着被替换的那种一起解锁
	if (const FName Replaced = GetReplaced(Type, Id); !Replaced.IsNone() && Replaced != Id)
	{
		return IsUnlocked(Type, Replaced, Progress, Trees);
	}

	// 按标签解锁的内容（建筑、改良等）：看带的解锁标签（`C0-12`）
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

	// 序列：看这一阶的果实结了没有
	if (Type == EUnlockType::SequenceRank)
	{
		return IsFruitRipe(Id, Progress, Trees);
	}

	// ⚠️ 没有任何星提到它 = 锁着（开局能用的挂在开局点亮的那颗星上）
	const FName Node = Trees.FindUnlockingNode(Type, Id);
	return !Node.IsNone() && Progress.HasResearched(Node);
}

FName PickNextResearch(EProgressTree Tree, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	// 星表的顺序取第一个能研的：保证确定
	TArray<FName> Ids;
	Trees.GetNodesOf(Tree, Ids);
	for (FName Id : Ids)
	{
		if (CanResearch(Id, Progress, Trees) == EResearchResult::Ok)
		{
			return Id;
		}
	}
	return NAME_None;
}

bool IsFruitRipe(FName Rank, const FCivilizationProgress& Progress, const FProgressTreeSet& Trees)
{
	const FProgressFruit* Fruit = Trees.FindFruit(Rank);
	if (!Fruit) { return true; }
	for (FName Branch : Fruit->Branches) { if (!Progress.HasResearched(Branch)) { return false; } }
	for (FName Before : Fruit->Requires) { if (Before != Rank && !IsFruitRipe(Before, Progress, Trees)) { return false; } }
	return true;
}

} // namespace XWProgress
