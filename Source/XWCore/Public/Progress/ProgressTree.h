// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Progress/ProgressTypes.h"

/**
 * FProgressTreeSet：星位图的节点表 + 果实 + 反向索引。
 *
 * 它是内容表，不是运行时状态：谁研完了什么由 `FCivilizationProgress` 管，这里只回答
 * 「有哪些节点、谁前置谁、研完解锁什么」。
 *
 * 反向索引是这里存在的主要理由：游戏里问得最多的是反过来的问题 ——「这座楼现在能不能建？」
 * 要查「解锁它的那颗星研完了没」。建筑排队、AI 评估每回合问几百次，必须是 O(1)。
 *
 * ⚠️ 反向索引是派生数据：从节点表重建，不进存档 —— 存两份可能不一致的数据是自找麻烦。
 */
class XWCORE_API FProgressTreeSet
{
public:
	/** 清空并重建 */
	void Reset();

	/** 加一个节点。⚠️ 会让反向索引失效，需要 RebuildIndex */
	void AddNode(const FProgressNode& Node);

	/**
	 * 重建反向索引。
	 * ⚠️ 加完所有节点之后必须调一次；读档后也要调。
	 */
	void RebuildIndex();

	const FProgressNode* FindNode(FName Id) const;

	/** 某棵树的全部节点（按加入顺序 —— 保证 UI 与 AI 每次看到的顺序相同） */
	void GetNodesOf(EProgressTree Tree, TArray<FName>& OutIds) const;

	int32 GetNodeCount() const { return Nodes.Num(); }

	/** 全部节点，按加入顺序（数据表导出 / 校验用） */
	const TArray<FProgressNode>& GetAllNodes() const { return Nodes; }
	/** 只给切语言时重填显示文字用：改名字，不改结构 */
	TArray<FProgressNode>& GetAllNodesForText() { return Nodes; }

	/**
	 * 哪个节点解锁了这个东西。找不到返回 NAME_None。
	 *
	 * ⚠️ 返回 NAME_None 只说明没有星提到它；怎么算由调用方定 ——
	 *    `XWProgress::IsUnlocked` 把没有星解锁的一律当锁着。
	 */
	FName FindUnlockingNode(EUnlockType Type, FName Id) const;

	/** 校验：前置指向了不存在的节点、同一样东西被两个节点解锁、有环 */
	bool Validate(TArray<FString>& OutErrors) const;

	/** 果实：按表里的顺序（信徒 → 准神） */
	void AddFruit(const FProgressFruit& Fruit) { Fruits.Add(Fruit); }
	const FProgressFruit* FindFruit(FName Rank) const { return Fruits.FindByPredicate([Rank](const FProgressFruit& F) { return F.Rank == Rank; }); }
	const TArray<FProgressFruit>& GetFruits() const { return Fruits; }

private:
	TArray<FProgressNode> Nodes;
	TArray<FProgressFruit> Fruits;

	/** id → 在 Nodes 里的下标 */
	TMap<FName, int32> IdToIndex;

	/**
	 * 解锁物 → 节点 id。派生数据，不进存档。
	 * 见类注释：这是热路径，必须 O(1)。
	 */
	TMap<FProgressUnlock, FName> UnlockToNode;
};


namespace XWProgress
{
	/** 星位图内容表（读 `ProgressTree.json`，第一次调用时读）。节点表是纯数据，加星不改代码 */
	XWCORE_API const FProgressTreeSet& GetPlaceholderTrees();

	/** 开局就亮的那颗星（文化树干第 1 颗「宫务大臣府」）—— 建文明时直接记为已研究，开局能用的东西挂在它上面 */
	XWCORE_API FName GetRootNodeId();

	/**
	 * 跨表校验用：这种解锁物的 id 在它自己的表里有没有。
	 * 改良、政体、区域项目、构筑神迹、装备、神令各自用 `FXWUnlockTargetRegistrar` 登记，星位图不回头调它们。
	 * 一种类型只认一个判定；没人登记的类型不查。
	 */
	using FUnlockTargetExists = bool (*)(FName Id);
	XWCORE_API void AddUnlockTargetCheck(EUnlockType Type, FUnlockTargetExists Exists);
	/** 解锁物给玩家看的名字（星位图「点亮后」）：被解锁的系统登记；没登记或认不得返回空 */
	using FUnlockTargetName = FString (*)(FName Id);
	XWCORE_API void AddUnlockTargetName(EUnlockType Type, FUnlockTargetName Name);
	XWCORE_API FString GetUnlockTargetName(EUnlockType Type, FName Id);

	/**
	 * 解锁标签（`C0-12`）：建筑、改良不被星点名，而是在自己的表里写带哪个 `Unlock.*` 标签，
	 * 星解锁那个标签（`EUnlockType::Tag`）。内容各自登记「这个 id 带哪些标签」与「全部 id」，星位图不回头调它们。
	 * 带了好几个解锁标签的，点亮其中任一颗就算解锁；一个解锁标签都不带的，还没有星解锁它（锁着）
	 */
	using FGetContentTags = const TArray<FName>* (*)(FName Id);
	using FListContentIds = void (*)(TArray<FName>& Out);
	XWCORE_API void AddUnlockTagSource(EUnlockType Type, FGetContentTags GetTags, FListContentIds ListIds);
	/** 是不是解锁标签（`Unlock.` 开头） */
	XWCORE_API bool IsUnlockTag(FName Tag);
	/** 这种内容按标签解锁吗（有登记） */
	XWCORE_API bool UsesUnlockTags(EUnlockType Type);
	/** 这个 id 带的标签（没有这一行返回空） */
	XWCORE_API const TArray<FName>* GetContentTags(EUnlockType Type, FName Id);
	/** 带这个标签的全部内容（按类型、再按表序；规则兜底估分、界面列出来用） */
	XWCORE_API void GetTaggedContent(FName Tag, TArray<FProgressUnlock>& Out);

	/**
	 * 神的特色：特色内容替换同类通用的一种，跟着被替换的那种一起解锁。
	 * 内容各自登记「这个 id 替换谁」（空 = 不替换），星位图不回头调它们。
	 */
	using FGetReplaced = FName (*)(FName Id);
	XWCORE_API void AddReplacedLookup(EUnlockType Type, FGetReplaced Lookup);
	XWCORE_API FName GetReplaced(EUnlockType Type, FName Id);
}

/** 在 .cpp 里用：`static FXWUnlockTagRegistrar GReg(EUnlockType::Building, &GetTags, &ListIds);` */
struct XWCORE_API FXWUnlockTagRegistrar
{
	FXWUnlockTagRegistrar(EUnlockType Type, XWProgress::FGetContentTags GetTags, XWProgress::FListContentIds ListIds) { XWProgress::AddUnlockTagSource(Type, GetTags, ListIds); }
};

/** 在 .cpp 里用：`static FXWReplacedRegistrar GReg(EUnlockType::Building, &GetReplaced);` */
struct XWCORE_API FXWReplacedRegistrar
{
	FXWReplacedRegistrar(EUnlockType Type, XWProgress::FGetReplaced Lookup) { XWProgress::AddReplacedLookup(Type, Lookup); }
};

/** 在 .cpp 里用：`static FXWUnlockTargetRegistrar GReg(EUnlockType::Wonder, &WonderExists);` */
struct XWCORE_API FXWUnlockTargetRegistrar
{
	FXWUnlockTargetRegistrar(EUnlockType Type, XWProgress::FUnlockTargetExists Exists, XWProgress::FUnlockTargetName Name = nullptr)
	{
		XWProgress::AddUnlockTargetCheck(Type, Exists);
		if (Name) { XWProgress::AddUnlockTargetName(Type, Name); }
	}
};
