// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Progress/ProgressTypes.h"

/**
 * ============================================================================
 * FProgressTreeSet —— 三棵树的节点表 + 反向索引
 * ============================================================================
 *
 * 【它是内容表，不是运行时状态】
 *   谁研完了什么由 `FCivilizationProgress` 管。这里只回答
 *   "有哪些节点、谁前置谁、研完解锁什么"。
 *
 * 【⭐⭐ 反向索引是这里存在的主要理由】
 *   游戏里问得最多的其实是**反过来的**问题：
 *
 *       「学院区域现在能不能建？」 → 要查"解锁学院的那个节点研完了没"
 *
 *   区域放置、建筑排队、AI 评估每回合都会问几百次，
 *   到 M8 有八个文明之后还要再放大几十倍。**必须是 O(1)。**
 *
 *   ⚠️ 反向索引是**派生数据**：从节点表重建，不进存档。
 *      与 FMapOccupancy、FDistrictRegistry::TileToDistrict 同一个道理 ——
 *      存两份可能不一致的数据是自找麻烦。
 *
 * 【⭐ 神学树的"共享节点池"就靠这个结构成立】
 *   神学节点**定义**是全局共享的一份；
 *   **哪个神取哪些节点、前置怎么连**是另一份配置。
 *   于是"玩起来是彻底不同的树，做起来是配置而非重写"（L4-1）。
 * ============================================================================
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

	/** 某棵树的全部节点（按加入顺序 —— ⚠️ 保证 UI 与 AI 每次看到的顺序相同） */
	void GetNodesOf(EProgressTree Tree, TArray<FName>& OutIds) const;

	int32 GetNodeCount() const { return Nodes.Num(); }

	/** 全部节点，按加入顺序（数据表导出 / 校验用，2026-09-26） */
	const TArray<FProgressNode>& GetAllNodes() const { return Nodes; }
	/** 只给切语言时重填显示文字用（日语版 T-7）：改名字，不改结构 */
	TArray<FProgressNode>& GetAllNodesForText() { return Nodes; }

	/**
	 * ⭐⭐ 哪个节点解锁了这个东西。找不到返回 NAME_None。
	 *
	 * ⚠️ **返回 NAME_None 意味着"不需要解锁"**，不是"永远锁着"。
	 *    没有任何节点提到的东西（比如城市中心）从一开始就能用。
	 *    把这两种情况搞混会让整个游戏从第一回合就瘫痪。
	 */
	FName FindUnlockingNode(EUnlockType Type, FName Id) const;

	/** ⚠️ 校验：前置指向了不存在的节点、或者有环 */
	bool Validate(TArray<FString>& OutErrors) const;

	/** 星座（第一版落地 L2a）：按表里的顺序 */
	void AddConstellation(const FProgressConstellation& Constellation) { Constellations.Add(Constellation); }
	const FProgressConstellation* FindConstellation(FName Id) const { return Constellations.FindByPredicate([Id](const FProgressConstellation& C) { return C.Id == Id; }); }
	const TArray<FProgressConstellation>& GetConstellations() const { return Constellations; }
	/** 只给切语言时重填显示文字用 */
	TArray<FProgressConstellation>& GetConstellationsForText() { return Constellations; }

private:
	TArray<FProgressNode> Nodes;
	TArray<FProgressConstellation> Constellations;

	/** id → 在 Nodes 里的下标 */
	TMap<FName, int32> IdToIndex;

	/**
	 * ⭐ 解锁物 → 节点 id。**派生数据，不进存档。**
	 * 见类注释：这是热路径，必须 O(1)。
	 */
	TMap<FProgressUnlock, FName> UnlockToNode;
};


namespace XWProgress
{
	/**
	 * ⚠️⚠️ 占位内容表：三棵树各 9 个节点。
	 *
	 * 2026-08-31 用户定：「先做每棵 8~10 个占位节点」。
	 * ⭐ 节点表是纯数据，后期扩到文明6 的 70 个不改一行代码。
	 */
	XWCORE_API const FProgressTreeSet& GetPlaceholderTrees();

	/** 第一颗星的 id —— 建文明时直接记为已研究（L2a 起开局能用的东西都挂在它上面） */
	XWCORE_API FName GetRootNodeId();

	/**
	 * 跨表校验用：这种解锁物的 id 在它自己的表里有没有（解耦 J5）。
	 * 改良、政体、区域项目、构筑神迹、装备、神令各自用 `FXWUnlockTargetRegistrar` 登记，星位图不回头调它们。
	 * 一种类型只认一个判定；没人登记的类型不查。
	 */
	using FUnlockTargetExists = bool (*)(FName Id);
	XWCORE_API void AddUnlockTargetCheck(EUnlockType Type, FUnlockTargetExists Exists);

	/**
	 * 解锁标签（第一版落地 L2a，`C0-12`）：区域、建筑、改良不被星点名，而是在自己的表里写带哪个 `Unlock.*` 标签，
	 * 星解锁那个标签（`EUnlockType::Tag`）。内容各自登记「这个 id 带哪些标签」与「全部 id」，星位图不回头调它们。
	 * 带了好几个解锁标签的，点亮其中任一颗就算解锁；一个解锁标签都不带的，还没有星解锁它（后面时代的内容）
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
	 * 神的特色（3d-7）：特色内容替换同类通用的一种，跟着被替换的那种一起解锁。
	 * 内容各自登记「这个 id 替换谁」（空 = 不替换），星位图不回头调它们。
	 */
	using FGetReplaced = FName (*)(FName Id);
	XWCORE_API void AddReplacedLookup(EUnlockType Type, FGetReplaced Lookup);
	XWCORE_API FName GetReplaced(EUnlockType Type, FName Id);
}

/** 在 .cpp 里用：`static FXWUnlockTagRegistrar GReg(EUnlockType::Building, &GetTags, &ListIds);`（L2a） */
struct XWCORE_API FXWUnlockTagRegistrar
{
	FXWUnlockTagRegistrar(EUnlockType Type, XWProgress::FGetContentTags GetTags, XWProgress::FListContentIds ListIds) { XWProgress::AddUnlockTagSource(Type, GetTags, ListIds); }
};

/** 在 .cpp 里用：`static FXWReplacedRegistrar GReg(EUnlockType::Building, &GetReplaced);`（3d-7） */
struct XWCORE_API FXWReplacedRegistrar
{
	FXWReplacedRegistrar(EUnlockType Type, XWProgress::FGetReplaced Lookup) { XWProgress::AddReplacedLookup(Type, Lookup); }
};

/** 在 .cpp 里用：`static FXWUnlockTargetRegistrar GReg(EUnlockType::Wonder, &WonderExists);` */
struct XWCORE_API FXWUnlockTargetRegistrar
{
	FXWUnlockTargetRegistrar(EUnlockType Type, XWProgress::FUnlockTargetExists Exists) { XWProgress::AddUnlockTargetCheck(Type, Exists); }
};
