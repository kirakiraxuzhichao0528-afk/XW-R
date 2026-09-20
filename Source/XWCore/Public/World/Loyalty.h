// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 信仰坚定度（设计文档 L2-7，M5.4）
 * ============================================================================
 *
 * 【⭐⭐ 这是整个玩家玩法的主干道】
 *
 *   > 玩家单城、产能被碾压、军队因"每个单位都是人"而必然很小。
 *   > **玩家不可能靠打仗颠覆一个文明**——只能让他们自己散架。（L2-7）
 *
 *   信仰坚定度就是"散架"这件事的数值载体。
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

/** 八条压力源（L2-7） */
enum class ELoyaltyPressure : uint8
{
	/** 地理压力：邻近城市的人口与距离。本国为正、外国为负 */
	Geography = 0,

	/** ⭐ 疯狂 / 失控风险：神性超载的城市人心惶惶 */
	Madness,

	/** ⭐ 理性匮乏：分不到理性的城市，人们无法维持神智 */
	ReasonScarcity,

	/** ⭐ 魅力度：环境美好的城市人心更稳（L0-2「人类需要美好」） */
	Appeal,

	/** ⏳ 神学分歧：城里的人和他们该信的神之间出了裂痕 */
	TheologicalRift,

	/** ⭐ 非凡单位煽动：某个有名有姓的人在城里搞事 */
	Agitation,

	/** ⏳ 献祭污染：被反复献祭过的城市，活人会记恨（M11） */
	SacrificeTaint,

	/**
	 * ⭐⭐ 响动：末日的低语让所有人都不安（M6.4 已接上）。
	 *
	 * ⚠️ 它与其他压力源**本质不同**：别的都是这座城自己的处境
	 *    （距离、魅力、渗透…），⭐ 而响动是**全局的、所有城一样的** ——
	 *    ⚠️ 搬家躲不开它，只能把水位压下去。
	 */
	Stir,

	/**
	 * ⭐ 驻军（M4.5 政策卡「边防军」，2026-09-11）。
	 *
	 * ⚠️ 这一条与别的压力源不同：它**只有插了那张卡才存在** ——
	 *    ⭐ 所以它是政策层第一次真的伸进模拟里的地方。
	 */
	Garrison,

	Num
};

XWCORE_API const TCHAR* GetLoyaltyPressureName(ELoyaltyPressure Pressure);

/**
 * ⏳ 这条压力源现在有系统支撑吗。
 *
 * ⚠️ false 的**贡献恒为 0**，且面板上要标注 ——
 *    与 M4.4 的尤里卡条件同一套处理。
 */
XWCORE_API bool IsPressureImplemented(ELoyaltyPressure Pressure);


/** 一座城这一回合的坚定度账 —— ⭐ 逐条可见，给面板与调试 */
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


/** 坚定度的可调参数。⏳ 全是占位数值 */
struct FLoyaltyParams
{
	float MaxLoyalty = 100.0f;

	/** 地理压力：每个邻近城市贡献 人口 ÷ 距离 × 这个系数 */
	float GeographyScale = 1.0f;

	/** ⚠️ 超过这个距离的城市不再施压 */
	int32 GeographyRange = 9;

	/** 每个失控者扣多少 */
	float MadnessPerRogue = -2.0f;

	/** 神性溢出每点扣多少 */
	float MadnessPerOverflow = -0.2f;

	/** ⭐ 犹格池枯竭比例每 10% 扣多少 —— 全局的，所有城一起承受 */
	float ReasonScarcityScale = -5.0f;

	/** 平均魅力每点给多少 */
	float AppealScale = 0.5f;

	/**
	 * ⭐ **此刻正在渗透这座城的每一条商路**扣多少（2026-09-12 按文明6 改）。
	 *
	 * ⚠️⚠️ 原先扣的是一个**只增不减的累计值** —— 商路断了那笔账还在。
	 *    ⭐ 文明6 的忠诚度是存量、压力是**每回合按当前局面重算的流量**，
	 *    ⭐⭐ 本作其余压力源本来就是这么算的，只有渗透是异类。
	 *
	 * ⚠️ 于是「掐断运输线」立刻见效，而不是留下一道永久的伤。
	 */
	float AgitationScale = -3.0f;

	/** ⚠️ 每回合最多变动多少 —— 防止一回合从满到零 */
	float MaxChangePerTurn = 5.0f;
};


namespace XWLoyalty
{
	/** ⭐ 算一座城这一回合的坚定度账（逐条） */
	XWCORE_API FLoyaltyBreakdown Compute(FCityHandle City, const FXWWorld& World);

	/**
	 * ⭐⭐ 每回合结算所有城市的坚定度，并处理叛离。
	 * @return 这一回合叛离了几座城
	 */
	XWCORE_API int32 TickLoyalty(FXWWorld& World);

	/**
	 * ⭐ 让一座城叛离。
	 *
	 * @param NewOwner 有效时**直接易主**；无效时这座城**崩解**
	 * @return 是否真的发生了
	 */
	XWCORE_API bool Defect(FCityHandle City, FCivilizationHandle NewOwner,
		FXWWorld& World);
}
