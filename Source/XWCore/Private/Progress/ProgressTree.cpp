// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTree.h"

void FProgressTreeSet::Reset()
{
	Nodes.Reset();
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
			// ⚠️ 一样东西**只能被一个节点解锁**。
			//    两个节点都声称解锁学院的话，"学院解锁了吗"就有两个答案，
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

bool FProgressTreeSet::Validate(TArray<FString>& OutErrors) const
{
	OutErrors.Reset();

	// --- 前置必须存在 ---
	for (const FProgressNode& Node : Nodes)
	{
		for (FName Prereq : Node.Prerequisites)
		{
			if (!IdToIndex.Contains(Prereq))
			{
				OutErrors.Add(FString::Printf(
					TEXT("节点「%s」的前置「%s」不存在"),
					*Node.Id.ToString(), *Prereq.ToString()));
			}
		}

		// ⚠️ 前置必须在**同一棵树**上。跨树前置会让"这棵树能不能推"
		//    取决于另一棵树，那是设计上的耦合，不该悄悄发生。
		for (FName Prereq : Node.Prerequisites)
		{
			if (const FProgressNode* PrereqNode = FindNode(Prereq))
			{
				if (PrereqNode->Tree != Node.Tree)
				{
					OutErrors.Add(FString::Printf(
						TEXT("节点「%s」（%s）的前置「%s」在另一棵树（%s）上"),
						*Node.Id.ToString(), GetProgressTreeName(Node.Tree),
						*Prereq.ToString(), GetProgressTreeName(PrereqNode->Tree)));
				}
			}
		}
	}

	// --- ⭐ 一样东西只能被一个节点解锁 ---
	{
		TMap<FProgressUnlock, FName> Seen;
		for (const FProgressNode& Node : Nodes)
		{
			for (const FProgressUnlock& Unlock : Node.Unlocks)
			{
				if (const FName* Other = Seen.Find(Unlock))
				{
					OutErrors.Add(FString::Printf(
						TEXT("「%s %s」被两个节点解锁：「%s」与「%s」"),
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

	// --- ⭐ 有没有环 ---
	//
	// ⚠️ 环不会崩溃，只会让那几个节点**永远研不了** ——
	//    症状是"这个科技点不动"，而且只在特定的树配置下出现。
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

			if (const FProgressNode* Node = FindNode(Id))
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
				OutErrors.Add(FString::Printf(TEXT("前置里有环：%s"), *Chain));
				break;
			}
		}
	}

	return OutErrors.Num() == 0;
}
