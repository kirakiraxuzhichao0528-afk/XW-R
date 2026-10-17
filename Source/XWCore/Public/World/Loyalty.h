// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 忠诚度（设计文档 L2-7，M5.4）
 * ============================================================================
 *
 * 【⭐⭐ 这是整个玩家玩法的主干道】
 *
 *   > 玩家单城、产能被碾压、军队因"每个单位都是人"而必然很小。
 *   > **玩家不可能靠打仗颠覆一个文明**——只能让他们自己散架。（L2-7）
 *
 *   忠诚度就是"散架"这件事的数值载体。
 *
 * 【⚠️ 八条压力源里只有五条现在做得了】
 *
 *   ⭐ 照 M4.4 尤里卡条件的老办法：**八条全部写进表**，
 *      做不了的**标记为"尚无系统支撑"、贡献恒为 0**，面板上标出来 ——
 *      免得玩家以为是自己没做到。
 *
 *   ⚠️ 而且有一条测试专门断言"做不了的那几条确实贡献 0" ——
 *      不能因为判不了就当成 0 顺手蒙混过去。
 *
 * 【⭐⭐ 叛离后直接易主】（2026-09-01 用户修订，取消了"自由城市"）
 *
 *       有邻国在施压 → ⭐ 直接归属**施压最大的那个邻国**，改信对方的神
 *       ⚠️ 没有邻国  → **这座城崩解**
 *
 *   ⭐ 后一条很要紧：疯狂 / 理性匮乏 / 魅力度这三条压力源与"旁边有没有别国"
 *      无关，所以它们**真的能毁掉一座城**，而不只是换个主人。
 *      **这正是玩家那条主干道要的东西** —— 玩家不动兵，靠的就是疯狂与匮乏。
 *
 *   ⚠️ 崩解时城里的人要走**与死亡相同的路径**把理性还给犹格，
 *      否则守恒审计当场就破。
 * ============================================================================
 */

/**
 * ⭐ 压力源（2026-09-21 按文明6 重做）。
 *
 * ⚠️⚠️ 原先那八条（疯狂 / 理性匮乏 / 魅力 / 神学分歧 / 煽动 / 献祭污染 /
 *    响动 / 驻军）**已全部删除** —— 用户 2026-09-21：「现在的都删了，用文明的」。
 *
 * ⭐ 文明6 的忠诚度只有一个主来源：**本城与附近城市的公民压力**。
 *    ⏳ 其余因素（幸福度、总督、武力攻占减益、宗教）**待讨论后再加**。
 */
enum class ELoyaltyPressure : uint8
{
	/**
	 * ⭐⭐ 公民压力 —— 本国公民为正、外国公民为负。
	 *
	 * ⚠️ 文明6 原值：每位公民基数 1，首都公民额外 +1，影响 9 格、
	 *    每远 1 格衰减 10%，每回合净变化钳在 ±20。
	 *    ⏳ 本作目前是 `人口 ÷ 距离 × 系数`，**尚未对齐文明6 的衰减曲线**。
	 */
	CitizenPressure = 0,

	/**
	 * ⭐⭐ **安宁度**（= 文明6 的「幸福度」压力，🔗 旧 H-98）。
	 *
	 * ⭐ 文明6 原值（风云变幻）：太平 +6 · 安宁 +3 · 平静 0 · 不安 −3 · 惶惑及更差 −6。
	 * ⚠️ 只有**五档**有值 —— ⭐ 骚动与疯乱并不比惶惑扣得更多
	 *    （那两档的惩罚在产出和失控者上）。
	 */
	Serenity,

	/**
	 * ⭐⭐ **城主**（= 文明6 的「总督」压力，🔗 Q-064）。
	 *
	 * ⭐ 文明6 原值：有总督 **+8**。
	 * ⚠️⚠️ 但本作**每座城都有城主**，⭐ 所以这 +8 不是稀缺资源 ——
	 *    ⏳ 数值多半要重标（文明6 那边它贵在"总督只有几个"）。
	 * ⭐ 空缺时为 0，⏳ 用户还定了空缺要有**额外惩罚**（数值未定）。
	 */
	Governor,

	/**
	 * ⭐⭐ **信仰压力：城里信别的神的人**（本作独有，🔗 旧 H-97）。
	 *
	 * ⚠️ 2026-09-23：文明级次信仰已删，⭐ 但这一条只读 `FPerson::MainGod`，不受影响。
	 *
	 * ⚠️ 文明6 那条是「城市宗教 ≠ 国教 → −3」，⭐ 而本作**城市信仰跟着文明走**，
	 *    ⭐⭐ 照搬会恒为 +3（白送）。用户 2026-09-21 改成：
	 *    **本文明神的信众得比别的神多，失衡就降低，多了就加**。
	 *
	 * ⚠️⚠️ 比的是**单个**别的神，**不是它们的总和** ——
	 *    ⭐ 用户的例子：11 人里 5 主 / 4 次 / 2 次，虽然副加起来 6 > 5，
	 *       但**单个都小于 5**，所以**不算失衡**。
	 */
	FaithBalance,

	/** 建筑给的忠诚度（2026-09-26，旧日方尖碑 +1 / 回合） */
	Buildings,

	/** 政体与政令给的忠诚度（2026-09-26）：头人的城主加成、驻军守城 */
	Governance,

	/** 万神殿信条给的忠诚度（黄衣之下，ER-6-11f b2） */
	Creeds,

	/** 厌战：本文明宣了战就扣，见 `World/Diplomacy.h`（外交 w2） */
	WarWeariness,

	Num
};

XWCORE_API const TCHAR* GetLoyaltyPressureName(ELoyaltyPressure Pressure);
XWCORE_API const TCHAR* GetLoyaltyPressureId(ELoyaltyPressure Pressure);   // 英文 Id（日语版 T-1a）


/** 一座城这一回合的忠诚度账 —— ⭐ 逐条可见，给面板与调试 */
struct FLoyaltyBreakdown
{
	float Contributions[(int32)ELoyaltyPressure::Num] = {};

	/** ⭐ 地理压力最大的那个**外国** —— 叛离时城归它 */
	FCivilizationHandle StrongestForeignPresser;
	float StrongestForeignPressure = 0.0f;

	float GetNet() const
	{
		float Sum = 0.0f;
		for (float Value : Contributions) { Sum += Value; }
		return Sum;
	}
};


/** 忠诚度的可调参数。⏳ 全是占位数值 */
struct FLoyaltyParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Loyalty 段（ER-6-10D D-6），这里只有字段与说明

	float MaxLoyalty;

	/** 公民压力：每个邻近城市贡献 人口 ÷ 距离 × 这个系数 */
	float CitizenPressureScale;

	/** ⚠️ 超过这个距离的城市不再施压。⭐ 文明6 原值 9 格 */
	int32 CitizenPressureRange;

	/**
	 * ⚠️ 每回合最多变动多少 —— 防止一回合从满到零。
	 * ⏳ 文明6 原值是 **±20**，本作目前 5，标定时再定。
	 */
	float MaxChangePerTurn;

	/**
	 * ⭐ 有城主时每回合 +多少（🔗 Q-064）。⭐ 文明6 原值：有总督 **+8**。
	 *
	 * ⚠️⚠️ 但文明6 的 +8 贵在「**总督只有几个**」——
	 *    ⭐⭐ 而本作**每座城都有城主**，⏳ 所以这个数多半要重标。
	 */
	float GovernorLoyalty;

	/** 邻国吸引：城里每人对一个外国的认同每年最多 + 这么多（1e-2a） */
	float PullMaxPerYear;

	/** 犹格文明的城忠诚度最低停在这里，不会叛离（主角坐镇；玩家介入 B-a，占位） */
	float YogFloor;
};


/** ⭐ 忠诚度的四档（⚠️ 命名由用户 2026-09-21 定）*/
enum class ELoyaltyLevel : uint8
{
	Loyal = 0,   // 忠诚 —— 76~100，无惩罚
	Wavering,    // 动摇 —— 51~75
	Disloyal,    // 离心 —— 26~50
	Unrest,      // 失序 —— 1~25

	Num
};

XWCORE_API const TCHAR* GetLoyaltyLevelName(ELoyaltyLevel Level);
XWCORE_API const TCHAR* GetLoyaltyLevelId(ELoyaltyLevel Level);   // 英文 Id（日志、长跑读数用，日语版 T-5d）

/** ⭐ 这个忠诚度值属于哪一档 */
XWCORE_API ELoyaltyLevel GetLoyaltyLevel(float Loyalty);

/**
 * ⭐⭐ 一档的后果（风云变幻口径）。
 *
 * ⚠️ 与安宁度不同：⭐ 忠诚度这四档扣的是**所有产出**，
 *    ⭐⭐ 而且 `Unrest`（失序）是 **−100%** —— 城市完全瘫痪。
 */
struct FLoyaltyEffect
{
	/** 所有产出 ×这个数 */
	float YieldMultiplier = 1.0f;

	/** 人口增长 ×这个数 */
	float GrowthMultiplier = 1.0f;
};

XWCORE_API FLoyaltyEffect GetLoyaltyEffect(ELoyaltyLevel Level);


namespace XWLoyalty
{
	/** ⭐ 算一座城这一回合的忠诚度账（逐条） */
	XWCORE_API FLoyaltyBreakdown Compute(FCityHandle City, const FXWWorld& World);

	/**
	 * ⭐⭐ 每回合结算所有城市的忠诚度，并处理叛离。
	 * @return 这一回合叛离了几座城
	 */
	XWCORE_API int32 TickLoyalty(FXWWorld& World);

	/**
	 * 每年（年头由 `FXWWorld` 判断，民心之后；重做落地 1e-2a）：城对人心的拉扯写进关系网络的认同 ——
	 * 邻国吸引（外国公民压力大过本国时，对那国 +），本国的照料（建筑、政令、信条、厌战、犹格信仰动荡，
	 * 每回合 1 点 = 每年 `TurnsPerYear` 点）。判倒戈在 1e-2b 接
	 */
	XWCORE_API void TickYear(FXWWorld& World);

	/**
	 * ⭐ 让一座城叛离。
	 *
	 * @param NewOwner 有效时**直接易主**；无效时这座城**崩解**
	 * @return 是否真的发生了
	 */
	XWCORE_API bool Defect(FCityHandle City, FCivilizationHandle NewOwner,
		FXWWorld& World);
}
