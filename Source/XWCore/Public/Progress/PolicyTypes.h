// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/AttributeTypes.h"
#include "Progress/ProgressTypes.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 政体与政令（2026-09-26 换成新逻辑，ER-6-4；规格 11）
 * ============================================================================
 *
 * 【政体 = 城主与王的称谓 + 加成 + 继承 + 政令槽】
 *   不再是文明6 那套「军事 / 经济 / 外交 / 通配」分槽的政体。
 *   首都城主与其他城城主各有称谓、各拿各的加成，加成按城主的四维缩放。
 *
 * 【两种政令槽】
 *     王令   全国生效，按**首都城主**的四维缩放
 *     城令   每座城各自生效，按**那座城自己的城主**缩放
 *   城主空缺的城拿不到城令与城主加成；首都城主空缺时王令全部无效（用户定）。
 *
 * 【开局】没有政体。社会树「律令」解锁第一个政体「部族」（等级 0）。
 *
 * 【⚠️ 换卡能随时换，是这个系统的灵魂】研完一个**社会**节点攒一次免费换卡。
 *
 * 【⭐⭐ 玩家只能施加影响，不能直接指定】（架构原则 7）
 *   玩家能做的只有调高某类卡的权重，具体插什么仍由 AI 定。
 * ============================================================================
 */

/** 政令槽 */
enum class EPolicySlotType : uint8
{
	Royal = 0,   // 王令 —— 全国生效，按首都城主缩放
	City,        // 城令 —— 每座城各自生效，按该城城主缩放
	// --- 神令（犹格文明的神权政体专用，玩家介入 E-3a）：按主角四维缩放 ---
	Agrarian,    // 工农 —— 粮食、生产力、人口、营造
	Learning,    // 科文 —— 科技、文化、研究、城界
	Mystic,      // 秘仪 —— 信仰、神性、献祭、神谕、主角

	Num
};

XWCORE_API const TCHAR* GetPolicySlotTypeName(EPolicySlotType Type);
XWCORE_API const TCHAR* GetPolicySlotTypeId(EPolicySlotType Type);   // 英文 Id（日语版 T-1a）

/** 是神令槽（工农 / 科文 / 秘仪）吗 */
inline bool IsDecreeSlot(EPolicySlotType Type) { return Type >= EPolicySlotType::Agrarian && Type < EPolicySlotType::Num; }


/**
 * 政令 / 政体加成的效果**类型**。
 *
 * ⚠️ 必须是结构化数据；每加一种类型都要有一个**真的去读它**的消费点。
 *    「对应系统还没有」的政令不在这里加类型，只在卡上标 `bAwaitingSystem`。
 */
enum class EPolicyEffectType : uint8
{
	None = 0,

	/** 首都的某一轴产出 +N（天赋王权）。用 `Yield` 指定哪一轴 */
	CapitalYield,

	/** 本城某一轴产出 +N（城镇建设、城主加成）。用 `Yield` 指定哪一轴 */
	CityYield,

	/** 本城的人对本国的认同每年 +N（部族：头人；重做落地 1e-2b 由每回合忠诚度改来） */
	CityIdentity,

	/** 城里有守军时，本城的人对本国的认同每年 +N（驻军守城） */
	GarrisonIdentity,

	/** 每条从本城出发的商路额外 +N 金币（商队驿站） */
	TradeRouteGold,

	/** 本城领土上每处改良（没被破坏的）+N 产出（徭役：生产力；2026-10-04 改良瞬间建好后换成这个，旧 H-158） */
	ImprovementYield,

	/** 每个人的维护费 −N 金币/回合（征兵制） */
	UnitUpkeepReduction,

	/** 本城买地块便宜 N%（丈量土地） */
	TilePurchaseDiscountPercent,

	/** 新城建成后前 N 回合，该城的城主加成翻倍（扶持新城；N = Value） */
	NewCityLordBonusDouble,

	Num
};

/** 政令效果种类的短名（数据表里填这个，2026-09-26 ER-6-10D） */
XWCORE_API const TCHAR* GetPolicyEffectTypeName(EPolicyEffectType Type);
XWCORE_API const TCHAR* GetPolicyEffectTypeId(EPolicyEffectType Type);   // 英文 Id（日语版 T-1a）


/** 一条效果 —— 类型 + 数值 + 产出轴 + 按城主哪一维缩放 */
struct FPolicyEffect
{
	EPolicyEffectType Type = EPolicyEffectType::None;
	float Value = 0.0f;

	/** 只有 `CapitalYield` / `CityYield` 用 */
	EYieldType Yield = EYieldType::Num;

	/**
	 * 按城主的哪一维缩放（`XWCombatStats::GetAttributeScale`，四维 12 = ×1.0，封顶 ×3.0）。
	 * `None` = 不缩放。分工：智力管产出与安宁度，力量管军事与忠诚度。
	 */
	EScalingAttribute ScaleBy = EScalingAttribute::None;
};

/** 城主空缺时谁来接 */
enum class ESuccessionRule : uint8
{
	/** 城里智力 + 力量（实际值）最高的人，同分取先入城的（部族） */
	HighestIntellectPlusStrength = 0,

	/** 城里信本国主神、持有神性最高的人；没人信就看全城神性最高的，同分取先入城的（巫祝部族「神选」，E-3a） */
	DivineChoice,

	Num
};

/** 城主继承规则的短名（数据表里填这个） */
XWCORE_API const TCHAR* GetSuccessionRuleName(ESuccessionRule Rule);
XWCORE_API const TCHAR* GetSuccessionRuleId(ESuccessionRule Rule);   // 英文 Id（日语版 T-1a）

/** 一种政体 */
struct FGovernmentDef
{
	FName Id;
	FString DisplayName;

	/** 政体等级 0~3。政府广场第 N 层要求政体到第 N 级 */
	int32 Tier = 0;

	/** 首都城主 / 其他城城主的称谓（部族：族长 / 头人） */
	FString CapitalLordTitle;
	FString OtherLordTitle;

	/** 首都城主 / 其他城城主的加成（作用于他所在的那座城） */
	TArray<FPolicyEffect> CapitalLordEffects;
	TArray<FPolicyEffect> OtherLordEffects;

	ESuccessionRule Succession = ESuccessionRule::HighestIntellectPlusStrength;

	/** 王令槽 / 城令槽各几个 */
	int32 SlotCounts[(int32)EPolicySlotType::Num] = {};

	/** 给人看的一句话。⚠️ **不是**规则 —— 规则在上面几项 */
	FString Legacy;

	/**
	 * 神权政体（玩家介入 E-3a）：只给玩家操控的犹格文明，槽全是神令槽（工农 / 科文 / 秘仪），
	 * 和 `Counterpart` 那个 AI 政体由同一个节点解锁、等级相同；首都城主加成只在主角人在首都时生效。AI 用不了神权政体，犹格文明也用不了 AI 政体
	 */
	bool bTheocracy = false;
	FName Counterpart;

	int32 GetTotalSlots() const
	{
		int32 Total = 0;
		for (int32 Count : SlotCounts)
		{
			Total += Count;
		}
		return Total;
	}
};

/** 一张政令（原来的政策卡） */
struct FPolicyCardDef
{
	FName Id;
	FString DisplayName;

	/** 插进王令槽还是城令槽 */
	EPolicySlotType Slot = EPolicySlotType::Royal;

	/** 给人看的一句话。⚠️ **不是**规则 —— 规则在 `Effects` 里 */
	FString Effect;

	/** 真正生效的那一份（每条自带缩放维度） */
	TArray<FPolicyEffect> Effects;

	/**
	 * 对应系统还没有（中立单位、挖宝、新战斗、涉水、装备、构筑神迹……）。
	 * 可以插，但不生效；AI 自动填槽时跳过它（用户 2026-09-26 定）。
	 */
	bool bAwaitingSystem = false;

	/** AI 选卡时的基础权重。⚠️ 玩家的介入是乘在这上面的修正 */
	float BaseWeight = 1.0f;
};


/** 换政体 / 换卡失败的原因 */
enum class EPolicyChangeResult : uint8
{
	Ok = 0,
	UnknownGovernment,   // 没有这个政体
	UnknownCard,         // 没有这张政令
	GovernmentLocked,    // 政体还没解锁
	CardLocked,          // 这张政令还没解锁
	NoSuchSlot,          // 插槽下标越界
	SlotTypeMismatch,    // 王令 / 城令对不上
	AlreadySlotted,      // ⚠️ 同一张不能插两份
	NotEnoughCurrency,   // 金币不够
	WrongGovernmentKind, // 神权政体只给犹格文明、AI 政体犹格文明用不了；神令只能插神令槽（E-3a）

	Num
};

XWCORE_API const TCHAR* GetPolicyChangeResultName(EPolicyChangeResult Result);


/** 一个已经展开好的插槽 */
struct FPolicySlot
{
	EPolicySlotType Type = EPolicySlotType::Royal;

	/** 插着哪张卡。NAME_None = 空着 */
	FName Card;
};


/**
 * ⭐⭐ 玩家对 AI 选卡的**影响**（架构原则 7）—— 全是权重，没有「指定」。
 */
struct FPolicyInfluence
{
	/** 某张卡的权重乘数。缺省 = 1 */
	TMap<FName, float> CardBias;

	/** 王令 / 城令整体的权重乘数。缺省 = 1 */
	float SlotBias[(int32)EPolicySlotType::Num] = {};

	FPolicyInfluence()
	{
		for (float& Bias : SlotBias)
		{
			Bias = 1.0f;
		}
	}

	float GetBias(const FPolicyCardDef& Card) const
	{
		const float* Found = CardBias.Find(Card.Id);
		return (Found ? *Found : 1.0f) * SlotBias[(int32)Card.Slot];
	}

	friend FArchive& operator<<(FArchive& Ar, FPolicyInfluence& Influence)
	{
		XWArchive::SerializeSorted(Ar, Influence.CardBias);
		for (float& Bias : Influence.SlotBias)
		{
			Ar << Bias;
		}
		return Ar;
	}
};


/** 一个文明当前的政体与插着的政令 */
struct FCivilizationPolicies
{
	/** 当前政体。NAME_None = 还没有政体（律令之前） */
	FName Government;

	/** 由政体展开的王令槽 + 城令槽。⚠️ 换政体时会重建，能留的卡留下 */
	TArray<FPolicySlot> Slots;

	/**
	 * 免费换卡窗口（照文明6「获得政策」govt_3：解锁新政体或新政令时可免费重选政令或换政体，否则要花费；玩家介入 B-e，用户定甲）。
	 * 研完一个解锁政体 / 政令的节点时打开，到这个文明下一次研究结算开头关上——也就是玩家接下来那一回合里换卡、换政体都免费
	 */
	bool bFreeSwapWindow = false;

	/** ⭐⭐ 玩家施加的影响 */
	FPolicyInfluence Influence;

	/** 这张卡插着没有 */
	bool IsCardSlotted(FName CardId) const
	{
		for (const FPolicySlot& Slot : Slots)
		{
			if (Slot.Card == CardId) { return true; }
		}
		return false;
	}

	friend FArchive& operator<<(FArchive& Ar, FCivilizationPolicies& P)
	{
		Ar << P.Government;

		int32 Count = P.Slots.Num();
		Ar << Count;
		if (Ar.IsLoading()) { P.Slots.SetNum(Count); }
		for (FPolicySlot& Slot : P.Slots)
		{
			uint8 Type = (uint8)Slot.Type;
			Ar << Type;
			Slot.Type = (EPolicySlotType)Type;
			Ar << Slot.Card;
		}

		Ar << P.bFreeSwapWindow;   // 玩家介入 B-e（原来的免费次数）—— 83 → 84
		Ar << P.Influence;
		return Ar;
	}
};


/** 政策系统的可调参数 */
struct FPolicyParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Policy 段（ER-6-10D D-6），这里只有字段与说明

	/** 换一次卡的基础花费（金币）。⏳ 占位数值 */
	float SwapCostBase;

	/** 每往前一个时代，换卡就贵一档 */
	float SwapCostPerEra;
};
