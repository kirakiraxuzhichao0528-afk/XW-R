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

private:
	TArray<FProgressNode> Nodes;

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

	/** 星位图的根「原始崇拜」的 id —— 建文明时直接记为已研究 */
	XWCORE_API FName GetRootNodeId();

	/**
	 * 跨表校验用：这种解锁物的 id 在它自己的表里有没有（解耦 J5）。
	 * 改良、政体、区域项目、构筑神迹、装备、神令各自用 `FXWUnlockTargetRegistrar` 登记，星位图不回头调它们。
	 * 一种类型只认一个判定；没人登记的类型不查。
	 */
	using FUnlockTargetExists = bool (*)(FName Id);
	XWCORE_API void AddUnlockTargetCheck(EUnlockType Type, FUnlockTargetExists Exists);

	/**
	 * 临时（3d-6，用户 2026-10-20 定；星位图重做时删）：星位图还没有古典以后的节点，
	 * 内容属于远古之后的级别（级别标签不是 Tier.I）又没有节点解锁它时，算解锁了，只剩时代表管开不开。
	 * 内容各自登记「这个 id 是不是远古之后的级别」，星位图不回头调它们。
	 */
	using FIsLaterTier = bool (*)(FName Id);
	XWCORE_API void AddLaterTierCheck(EUnlockType Type, FIsLaterTier Check);
	XWCORE_API bool IsLaterTier(EUnlockType Type, FName Id);

	/**
	 * 神的特色（3d-7）：特色内容替换同类通用的一种，跟着被替换的那种一起解锁。
	 * 内容各自登记「这个 id 替换谁」（空 = 不替换），星位图不回头调它们。
	 */
	using FGetReplaced = FName (*)(FName Id);
	XWCORE_API void AddReplacedLookup(EUnlockType Type, FGetReplaced Lookup);
	XWCORE_API FName GetReplaced(EUnlockType Type, FName Id);
}

/** 在 .cpp 里用：`static FXWLaterTierRegistrar GReg(EUnlockType::Building, &IsLater);`（临时，3d-6） */
struct XWCORE_API FXWLaterTierRegistrar
{
	FXWLaterTierRegistrar(EUnlockType Type, XWProgress::FIsLaterTier Check) { XWProgress::AddLaterTierCheck(Type, Check); }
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
