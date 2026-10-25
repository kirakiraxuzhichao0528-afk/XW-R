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
 * 【燃料 —— 三条树都不存储】
 *
 *       知识 → 科技值 · 社会 → 文化值 · 非凡 → 神性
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

	/** 社会（原市政树）—— 燃料：文化值 */
	Civic,

	/** 非凡 —— 燃料：神性（感受不消耗）。管序列晋升与和神的沟通 */
	Extraordinary,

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
	District = 0,      // 区域
	Building,          // 建筑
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
// 尤里卡 / 鼓舞
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ **必须是结构化数据，不能是 lambda。**
 *
 * 它同时喂两个消费者：
 *   · 规则层 —— 判定条件达成没有
 *   · ⭐ LLM 层 —— 把条件**翻译成一句话**，作为文明行为的可解释动机
 *
 * lambda 只能满足前者。
 */
enum class EBoostConditionType : uint8
{
	/** 没有灵感 */
	None = 0,

	/**
	 * 本国第一次发生某件事（第一版落地 L2a-4，用户定「都改成故事流」）：TargetId 是故事的键 ——
	 * 世界事件的 Id（`Married`、`CivMet`……）或 `Chronicle.<编年史种类>`；哪一国算「发生了」由 `XWBoost` 判。
	 * 原来按世界状态数数的条件（建几座区域、改良几块地……）删了
	 */
	FirstEvent,

	Num
};

/** 鼓舞条件的短名（数据表里填这个，2026-09-26 ER-6-10D） */
XWCORE_API const TCHAR* GetBoostConditionName(EBoostConditionType Type);
XWCORE_API const TCHAR* GetBoostConditionId(EBoostConditionType Type);   // 英文 Id（日语版 T-1a）



struct FBoostTrigger
{
	EBoostConditionType Type = EBoostConditionType::None;

	/** 故事的键（世界事件 Id 或 `Chronicle.<编年史种类>`） */
	FName TargetId;

	bool IsSet() const { return Type != EBoostConditionType::None; }

	/**
	 * ⭐ 人话描述 —— 给 UI 与 **LLM 的行为提示**用。
	 * ⚠️ 从结构化字段生成，不是手写的字符串，所以改数值时它会自动跟着变。
	 */
	XWCORE_API FString Describe() const;
};


// ---------------------------------------------------------------------------
// 星座（第一版落地 L2a）
// ---------------------------------------------------------------------------
/** 一个星座：一个主题，属于一片星河（贤者 = Technology、王冠 = Civic、秘仪 = Extraordinary） */
struct FProgressConstellation
{
	FName Id;
	FString DisplayName;
	EProgressTree Tree = EProgressTree::Technology;
};


// ---------------------------------------------------------------------------
// 节点
// ---------------------------------------------------------------------------
struct FProgressNode
{
	FName Id;
	FString DisplayName;
	EProgressTree Tree = EProgressTree::Technology;

	/** ⚠️ 前置可以有多个，且是 **AND** —— 全部研完才能开始 */
	TArray<FName> Prerequisites;

	/** 花多少燃料 */
	float Cost = 0.0f;

	/** 属于哪个星座（第一颗星没有）；星座属于哪片星河看 Tree（第一版落地 L2a） */
	FName Constellation;

	/** 星座里的第几层（1~6：远古 1~3、古典 4~6；第一颗星 0）。花费按层定 */
	int32 Layer = 0;

	/** 研完之后解锁了什么 */
	TArray<FProgressUnlock> Unlocks;

	/** 点亮之后给本国的效果（效果骨架条目，`C0-14`；第一版落地 L2a-3：原时代表里按时代变的数、改良的追加产出） */
	TArray<FModifierEntry> Effects;
	/** 效果的原文（界面显示用） */
	FString EffectsText;

	/** 尤里卡 / 鼓舞 */
	FBoostTrigger Boost;
};


/** 进步系统的规则参数 */
struct FProgressParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Progress 段（ER-6-10D D-6），这里只有字段与说明

	/**
	 * 达成尤里卡/鼓舞后花费打几折。
	 * ⚠️ 文明6 是 −40%，即 0.6。
	 */
	float BoostDiscount;

	// ---- 选法（第一版落地 L2a-4）----
	/** 每片星河一手抽几颗 */
	int32 OfferSize;
	/** 上一手出现过、没被选的，下一手抽到它的权重乘这个（Stellaris 减半） */
	float NotChosenWeight;
	/** 志向那个星座的星，抽到的权重乘这个 */
	float DirectionWeight;
	/** 学者专长：本国有哪种区域的专家，那个区域对应星座（区域表的 Constellation 列）的星抽到的权重乘这个（2026-10-26） */
	float ScholarWeight;
	/** 传播：已经认识、关系值到这个数的国家算「关系好」 */
	float SpreadOpinionLine;
	/** 传播：关系好的国家每有一个点亮了这颗星，花费减几个百分点；最多减多少 */
	float SpreadDiscountPerCiv;
	float SpreadDiscountMax;
	/** 传播：每有一个，抽到的权重加多少（1 + 这个 × 国数）；最多乘多少 */
	float SpreadWeightPerCiv;
	float SpreadWeightMax;

	// 世界时代的价格修正 2026-10-24 删（第一版落地 L2a）：花费只按星的层


};
