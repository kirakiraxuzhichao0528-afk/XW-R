// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTree.h"

void FProgressTreeSet::Reset()
{
	Nodes.Reset();
	Fruits.Reset();
	IdToIndex.Reset();
	UnlockToNode.Reset();
}

void FProgressTreeSet::AddNode(const FProgressNode& Node)
{
	if (Node.Id.IsNone() || IdToIndex.Contains(Node.Id))
	{
		return;
	}

	IdToIndex.Add(Node.Id, Nodes.Num());
	Nodes.Add(Node);
}

void FProgressTreeSet::RebuildIndex()
{
	IdToIndex.Reset();
	UnlockToNode.Reset();

	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		IdToIndex.Add(Nodes[Index].Id, Index);

		for (const FProgressUnlock& Unlock : Nodes[Index].Unlocks)
		{
			// ⚠️ 一样东西只能被一个节点解锁。
			//    两个节点都声称解锁同一样东西的话，「解锁了吗」就有两个答案，
			//    而先遇到哪个取决于表的顺序 —— 那是最难查的一类不确定性。
			//    Validate() 会把这种情况报出来。
			UnlockToNode.Add(Unlock, Nodes[Index].Id);
		}
	}
}

const FProgressNode* FProgressTreeSet::FindNode(FName Id) const
{
	const int32* Index = IdToIndex.Find(Id);
	return Index ? &Nodes[*Index] : nullptr;
}

void FProgressTreeSet::GetNodesOf(EProgressTree Tree, TArray<FName>& OutIds) const
{
	OutIds.Reset();

	// ⚠️ 按加入顺序遍历，不按哈希 —— UI 与 AI 每次看到的顺序必须相同
	for (const FProgressNode& Node : Nodes)
	{
		if (Node.Tree == Tree)
		{
			OutIds.Add(Node.Id);
		}
	}
}

FName FProgressTreeSet::FindUnlockingNode(EUnlockType Type, FName Id) const
{
	const FName* Found = UnlockToNode.Find(FProgressUnlock(Type, Id));
	return Found ? *Found : NAME_None;
}

namespace
{
	/** 前置必须存在：每颗星的前置都要在节点表里 */
	void ValidatePrerequisitesExist(const TArray<FProgressNode>& Nodes, const TMap<FName, int32>& IdToIndex, TArray<FString>& OutErrors)
	{
		for (const FProgressNode& Node : Nodes)
		{
			for (FName Prereq : Node.Prerequisites)
			{
				if (!IdToIndex.Contains(Prereq))
				{
					OutErrors.Add(FString::Printf(
						TEXT("node \"%s\" prerequisite \"%s\" does not exist"),
						*Node.Id.ToString(), *Prereq.ToString()));
				}
			}

			// 星位图允许串树：前置可以在别的树上
		}
	}

	/** 一样东西只能被一个节点解锁 */
	void ValidateUniqueUnlocks(const TArray<FProgressNode>& Nodes, TArray<FString>& OutErrors)
	{
		TMap<FProgressUnlock, FName> Seen;
		for (const FProgressNode& Node : Nodes)
		{
			for (const FProgressUnlock& Unlock : Node.Unlocks)
			{
				if (const FName* Other = Seen.Find(Unlock))
				{
					OutErrors.Add(FString::Printf(
						TEXT("\"%s %s\" is unlocked by two nodes: \"%s\" and \"%s\""),
						GetUnlockTypeName(Unlock.Type), *Unlock.Id.ToString(),
						*Other->ToString(), *Node.Id.ToString()));
				}
				else
				{
					Seen.Add(Unlock, Node.Id);
				}
			}
		}
	}

	/**
	 * 前置有没有环（报第一条就停）。
	 *
	 * 环不会崩溃，只会让那几个节点永远研不了 —— 症状是「这个科技点不动」，而且只在特定的树配置下出现。
	 */
	void ValidateNoPrerequisiteCycle(const FProgressTreeSet& Set, const TArray<FProgressNode>& Nodes, TArray<FString>& OutErrors)
	{
		enum class EMark : uint8 { White, Grey, Black };
		TMap<FName, EMark> Marks;
		for (const FProgressNode& Node : Nodes)
		{
			Marks.Add(Node.Id, EMark::White);
		}

		TFunction<bool(FName, TArray<FName>&)> Visit =
			[&](FName Id, TArray<FName>& Path) -> bool
		{
			EMark* Mark = Marks.Find(Id);
			if (!Mark) { return false; }

			if (*Mark == EMark::Black) { return false; }
			if (*Mark == EMark::Grey)
			{
				Path.Add(Id);
				return true;   // 撞回灰色 = 有环
			}

			*Mark = EMark::Grey;
			Path.Add(Id);

			if (const FProgressNode* Node = Set.FindNode(Id))
			{
				for (FName Prereq : Node->Prerequisites)
				{
					if (Visit(Prereq, Path))
					{
						return true;
					}
				}
			}

			Path.Pop();
			Marks[Id] = EMark::Black;
			return false;
		};

		for (const FProgressNode& Node : Nodes)
		{
			TArray<FName> Path;
			if (Visit(Node.Id, Path))
			{
				FString Chain;
				for (FName Step : Path)
				{
					Chain += Step.ToString() + TEXT(" → ");
				}
				OutErrors.Add(FString::Printf(TEXT("prerequisite cycle: %s"), *Chain));
				break;
			}
		}
	}
}

bool FProgressTreeSet::Validate(TArray<FString>& OutErrors) const
{
	OutErrors.Reset();

	ValidatePrerequisitesExist(Nodes, IdToIndex, OutErrors);
	ValidateUniqueUnlocks(Nodes, OutErrors);
	ValidateNoPrerequisiteCycle(*this, Nodes, OutErrors);

	return OutErrors.Num() == 0;
}
