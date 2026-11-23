// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/YieldTypes.h"
#include "World/Modifiers.h"

/**
 * 星位图：两条树干（知识、社会）画在一张图上的通用框架。
 *
 * 两条树干的差别全在数据上，机制完全一样：
 *
 *     节点  →  前置（可多个，AND，可以跨树）→  花费（燃料）→  解锁物 / 效果
 *
 * 所以这里只定义「树是什么形状」，不写死任何一颗星的内容（数据在 `ProgressTree.json`）。
 * 开局就亮的那颗星见 `XWProgress::GetRootNodeId`。
 *
 * 燃料不存储：知识 → 科技值 · 社会 → 文化值，每回合的产出直接推进当前节点，不从国库支取。
 */

/** 星位图的三条树 */
enum class EProgressTree : uint8
{
	/** 知识（原科技树）—— 燃料：科技值 */
	Technology = 0,

	/** 社会（原市政树）—— 燃料：文化值。神性不推研究 */
	Civic,

	Num
};

XWCORE_API const TCHAR* GetProgressTreeName(EProgressTree Tree);
XWCORE_API const TCHAR* GetProgressTreeId(EProgressTree Tree);   // 英文 Id：数据表、JSON 里认这个

/** 这条树烧哪种产出（每回合的产出，不存储） */
XWCORE_API EYieldType GetTreeFuel(EProgressTree Tree);


// ---------------------------------------------------------------------------
// 解锁物
// ---------------------------------------------------------------------------
/**
 * 用 `{类型 + FName}` 的通用条目，而不是给每种解锁写一个字段 ——
 * 否则每加一类可解锁的东西都要改结构体，而这个结构体每颗星都在用。
 */
enum class EUnlockType : uint8
{
	Building = 0,      // 楼（按解锁标签解锁，星不直接点名）
	Improvement,       // 改良设施（按解锁标签解锁，星不直接点名）
	Unit,              // 单位
	Regime,            // 体制（政体或宗教体制）
	SequenceRank,      // 序列层级（看果实，不挂星）
	Other,             // 规则或能力（文明6 的单位本事也并进这里）
	Project,           // 项目
	Wonder,            // 构筑神迹 = 人造奇观
	Equipment,         // 装备图纸
	Tag,               // 解锁标签：建筑、改良在自己的表里写带哪个 `Unlock.*` 标签，星不点名具体的楼（`C0-12`）
	SkillGrade,        // 术式研究品级（D C B A S）
	Edict,             // 敕令
	Policy,            // 国策（政体专属的不挂星，跟着政体）
	Institution,       // 机构

	Num
};

XWCORE_API const TCHAR* GetUnlockTypeName(EUnlockType Type);
XWCORE_API const TCHAR* GetUnlockTypeId(EUnlockType Type);   // 英文 Id：数据表、JSON 里认这个


struct FProgressUnlock
{
	EUnlockType Type = EUnlockType::Other;
	FName Id;

	FProgressUnlock() = default;
	FProgressUnlock(EUnlockType InType, FName InId) : Type(InType), Id(InId) {}

	friend bool operator==(const FProgressUnlock& A, const FProgressUnlock& B)
	{
		return A.Type == B.Type && A.Id == B.Id;
	}

	friend uint32 GetTypeHash(const FProgressUnlock& U)
	{
		// ⚠️ 不要用 ::GetTypeHash 显式限定 —— 那会绕过 ADL，
		//    在这个 friend 函数里找不到 FName 的重载。
		return HashCombine(static_cast<uint32>(U.Type), GetTypeHash(U.Id));
	}
};


// ---------------------------------------------------------------------------
// 星的种类：树干 · 果实树枝 · 树叶树枝
// ---------------------------------------------------------------------------
enum class EProgressNodeKind : uint8
{
	Trunk = 0,   // 树干：科技 12 + 禁忌之学 5、文化 12 阶机构 + 众神 3
	Fruit,       // 果实树枝：点完一阶的那几根，这一阶的晋升仪式开放
	Leaf,        // 树叶树枝：楼、改良、装备、能力

	Num
};

XWCORE_API const TCHAR* GetProgressNodeKindId(EProgressNodeKind Kind);

/** 一颗果实：Branches 全点完、Requires 的果实都结了，就结果，开放 Rank 这一阶的晋升仪式 */
struct FProgressFruit
{
	FName Rank;
	TArray<FName> Requires;
	TArray<FName> Branches;
};


// ---------------------------------------------------------------------------
// 节点
// ---------------------------------------------------------------------------
struct FProgressNode
{
	FName Id;
	FString DisplayName;
	/** 一句说明，只写味道（文字表 `ProgressTree.<星>.Desc`；没写 = 空） */
	FString Description;
	EProgressTree Tree = EProgressTree::Technology;

	/** 前置可以有多个，且是 AND —— 全部研完才能开始 */
	TArray<FName> Prerequisites;

	/** 花多少燃料 */
	float Cost = 0.0f;

	/** 树干、果实树枝、树叶树枝 */
	EProgressNodeKind Kind = EProgressNodeKind::Trunk;

	/** 哪个时代的星（Ancient / Classical / Steam / Forbidden / Gods）：只给面板和读表校验 */
	FName Era;

	/** 果实树枝：属于哪一阶的晋升仪式（序列 Id）；别的星空 */
	FName Fruit;

	/** 研完之后解锁了什么 */
	TArray<FProgressUnlock> Unlocks;

	/** 点亮之后给本国的效果（效果骨架条目，`C0-14`：按时代变的数、改良的追加产出等） */
	TArray<FModifierEntry> Effects;

};


