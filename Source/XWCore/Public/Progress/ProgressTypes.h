// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/YieldTypes.h"
#include "World/Modifiers.h"

/**
 * ============================================================================
 * 星位图 —— 三条树画在一张图上的通用框架（2026-09-26 由三棵树改成星位图）
 * ============================================================================
 *
 * 【一套代码跑三条树】
 *   三条树的差别**全在数据上**，机制完全一样：
 *
 *       节点  →  前置（可多个，AND，**可以跨树**）→  花费（燃料）→  解锁物
 *
 *   所以这里只定义"树是什么形状"，不写死任何一条树的内容。
 *   根节点「原始崇拜」开局点亮，三条树的第一圈都挂在它下面。
 *
 * 【燃料 —— 两条树干都不存储】（秘仪 / 非凡 2.0 落地 B6-15 并掉）
 *
 *       知识 → 科技值 · 社会 → 文化值
 *
 *   每回合的**产出**直接推进当前节点，不从国库支取。
 *   ⚠️ 非凡树对神性是「感受」不是「消耗」：这份神性产出照样进国库，
 *      给人恢复神性用。（旧神学树从国库扣信仰的做法 2026-09-26 删除。）
 *
 * 【⭐⭐ 尤里卡 / 鼓舞的条件必须是结构化数据】
 *   它不只是个折扣，更是**给 LLM 的行为提示来源**：
 *
 *       「这个文明想解锁『货币』，而尤里卡条件是『建一条贸易路线』
 *         → 所以它最近会去找人建商路」
 *
 *   LLM 那一层要能把条件**翻译成话**，所以它不能是一个 lambda。
 *   ⚠️ 与 M1 定的「延迟效果必须是数据（FName + 参数包）」同一个理由。
 * ============================================================================
 */

/** 星位图的三条树 */
enum class EProgressTree : uint8
{
	/** 知识（原科技树）—— 燃料：科技值 */
	Technology = 0,

	/** 社会（原市政树）—— 燃料：文化值。秘仪星河（燃料神性）2.0 落地 B6-15 并掉：神性不再推研究 */
	Civic,

	Num
};

XWCORE_API const TCHAR* GetProgressTreeName(EProgressTree Tree);
XWCORE_API const TCHAR* GetProgressTreeId(EProgressTree Tree);   // 英文 Id（日语版 T-1a）

/** 这条树烧哪种产出（每回合的产出，不存储） */
XWCORE_API EYieldType GetTreeFuel(EProgressTree Tree);


// ---------------------------------------------------------------------------
// 解锁物
// ---------------------------------------------------------------------------
/**
 * ⚠️ 用 `{类型 + FName}` 的**通用条目**，而不是给每种解锁写一个字段 ——
 *    否则每加一类可解锁的东西都要改结构体，而这个结构体会被三棵树共用。
 */
enum class EUnlockType : uint8
{
	Building = 0,      // 楼（2.0 落地 B5：区域删了）
	Improvement,       // 改良设施（⏳ M5.2）
	Unit,              // 单位（⏳ M7）
	Regime,            // 体制（政体或宗教体制，第 5 步 5b）
	SequenceRank,      // ⭐ 序列层级（⏳ M6）
	Other,             // 规则或能力（文明6 的单位本事也并进这里）
	Project,           // 区域项目（2026-09-26）
	Wonder,            // 构筑神迹 = 人造奇观（2026-09-26）
	Equipment,         // 装备图纸（2026-09-26）
	Tag,               // 解锁标签（第一版落地 L2a）：区域、建筑、改良在自己的表里写带哪个 `Unlock.*` 标签，星不点名具体的楼（`C0-12`）
	SkillGrade,        // 术式研究品级（D C B A S，L2a；原在时代表）
	Edict,             // 敕令（L2a 先写进数据，L3b 接上）
	Policy,            // 国策（第一版落地 L3d-2；政体专属的不挂星，跟着政体）
	Institution,       // 机构（2.0 落地 B6-15 先进数据；B7 立机构时接上）

	Num
};

XWCORE_API const TCHAR* GetUnlockTypeName(EUnlockType Type);
XWCORE_API const TCHAR* GetUnlockTypeId(EUnlockType Type);   // 英文 Id（日语版 T-1a）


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
// 星的种类（2.0 落地 B6-15）：树干 · 果实树枝 · 树叶树枝（抽牌、星座、灵感 B6-14 删）
// ---------------------------------------------------------------------------
enum class EProgressNodeKind : uint8
{
	Trunk = 0,   // 树干：科技 12 + 禁忌之学 5、文化 12 阶机构 + 众神 3
	Fruit,       // 果实树枝：点完一阶的那几根，这一阶的晋升仪式开放
	Leaf,        // 树叶树枝：楼、改良、装备、能力

	Num
};

XWCORE_API const TCHAR* GetProgressNodeKindId(EProgressNodeKind Kind);

/** 一颗果实（2.0 落地 B6-15）：Branches 全点完、Requires 的果实都结了，就结果，开放 Rank 这一阶的晋升仪式 */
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
	/** 一句说明，只写味道（文字表 `ProgressTree.<星>.Desc`；没写 = 空；内容审核第 8 批，D7-6） */
	FString Description;
	EProgressTree Tree = EProgressTree::Technology;

	/** ⚠️ 前置可以有多个，且是 **AND** —— 全部研完才能开始 */
	TArray<FName> Prerequisites;

	/** 花多少燃料 */
	float Cost = 0.0f;

	/** 树干、果实树枝、树叶树枝（2.0 落地 B6-15） */
	EProgressNodeKind Kind = EProgressNodeKind::Trunk;

	/** 哪个时代的星（Ancient / Classical / Steam / Forbidden / Gods）：只给面板和读表校验 */
	FName Era;

	/** 果实树枝：属于哪一阶的晋升仪式（序列 Id）；别的星空 */
	FName Fruit;

	/** 研完之后解锁了什么 */
	TArray<FProgressUnlock> Unlocks;

	/** 点亮之后给本国的效果（效果骨架条目，`C0-14`；第一版落地 L2a-3：原时代表里按时代变的数、改良的追加产出） */
	TArray<FModifierEntry> Effects;
	/** 效果的原文（界面显示用） */
	FString EffectsText;

};


