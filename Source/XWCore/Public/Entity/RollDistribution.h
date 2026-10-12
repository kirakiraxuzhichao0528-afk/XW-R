// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

/**
 * ============================================================================
 * 分档抽样（2026-09-19）
 * ============================================================================
 *
 * 【⭐⭐ 为什么不用一条幂函数】
 *
 *   ⚠️ 造人的两处分布（理性容量、四维成长）都是这么描述的：
 *      「普通人在 300~600，最大 2800 但很少很少」
 *      「中位 1.0 左右，2 以上只有 30%」
 *
 *   ⭐ 这是**分档 + 占比**的说法，不是一条曲线的说法。
 *   ⚠️⚠️ 用单条幂函数去凑会踩两个坑：
 *     1. 压住上限的同时**把中位也压没了** —— 指数开到能让 90% 落在 1000 以下时，
 *        中位数会塌到个位数，等于「绝大多数人连一次神性都接不住」。
 *     2. 「典型值」和「天花板」被同一个指数绑在一起，调一个必然动另一个。
 *
 *   ⭐ 分档之后两者互相独立：改档位比例不影响天花板，改天花板不影响典型值。
 *      ⭐⭐ 而且表能直接读懂 —— 「1% 的人在 2000~2800」比「指数 = 9.8」有意义得多。
 *
 * 【⚠️ 确定性】
 *   全部走传入的 `FRandomStream`，不碰全局随机。
 *   ⚠️ 截断正态用的是**拒绝重采样**，会消耗不定数量的随机值 ——
 *      ⭐ 这仍然是确定的（同种子必出同一串），但意味着**改分布形状会让
 *         后续所有抽样跟着错位**。⚠️ 排查"为什么换了个参数全世界都变了"时记得这一条。
 * ============================================================================
 */

/** 档内的形状 */
enum class ERollShape : uint8
{
	/** 档内均匀 —— ⭐ 稀有档用这个就够了，反正人少 */
	Uniform = 0,

	/**
	 * ⭐ 截断正态（用 `Center` / `Deviation`）。
	 *
	 * ⚠️ 「集中在某个值附近」只能用它 —— 幂偏斜做不出"中间厚两头薄"，
	 *    它只会把人堆到区间的某一头。
	 */
	Normal,

	/** ⭐ 幂偏斜，压向下限（用 `Skew`，>1 越大越压） */
	PowerLow,

	Num
};

XWCORE_API const TCHAR* GetRollShapeName(ERollShape Shape);
XWCORE_API const TCHAR* GetRollShapeId(ERollShape Shape);   // 英文 Id（日语版 T-1a）

/** 一个档 */
struct FRollBand
{
	/** 这一档的取值范围（闭区间） */
	float Min = 0.0f;
	float Max = 1.0f;

	/**
	 * ⭐ 相对权重。⚠️ **不必凑成 100** —— 抽样时按总和归一化。
	 *
	 * ⭐ 内容表里照样可以写成 45 / 25 / 27 / 3 这种一眼能读的百分数，
	 *    ⚠️ 但代码不依赖它们加起来等于 100。
	 */
	float Weight = 1.0f;

	ERollShape Shape = ERollShape::Uniform;

	/** `Normal` 用：中心值。⚠️ 可以落在 [Min, Max] 之外（那就是个偏头的分布） */
	float Center = 0.0f;

	/** `Normal` 用：标准差。⭐ 想更集中就调小它 */
	float Deviation = 1.0f;

	/** `PowerLow` 用：指数。1 = 均匀，越大越压向 `Min` */
	float Skew = 1.0f;

	FRollBand() = default;

	/** 均匀档 */
	FRollBand(float InMin, float InMax, float InWeight)
		: Min(InMin), Max(InMax), Weight(InWeight) {}

	/** ⭐ 正态档 */
	static FRollBand MakeNormal(float InMin, float InMax, float InWeight,
		float InCenter, float InDeviation)
	{
		FRollBand Band(InMin, InMax, InWeight);
		Band.Shape = ERollShape::Normal;
		Band.Center = InCenter;
		Band.Deviation = InDeviation;
		return Band;
	}

	/** ⭐ 幂偏斜档 */
	static FRollBand MakePowerLow(float InMin, float InMax, float InWeight, float InSkew)
	{
		FRollBand Band(InMin, InMax, InWeight);
		Band.Shape = ERollShape::PowerLow;
		Band.Skew = InSkew;
		return Band;
	}
};

/**
 * 一组档构成的分布。
 *
 * ⚠️ 档之间**不检查是否相邻或重叠** —— 留空档是合法的
 *    （「600~1000 没人」这种断层是可以设计出来的），重叠也是。
 */
struct XWCORE_API FRollDistribution
{
	TArray<FRollBand> Bands;

	/** 抽一个值。⚠️ 空分布返回 0 */
	float Roll(FRandomStream& Stream) const;

	/**
	 * ⭐ 自检：档位是否合法（Min ≤ Max、权重非负、总权重 > 0）。
	 *
	 * ⚠️ 返回 false 时 `OutWhy` 说明是哪一档、错在哪 ——
	 *    ⭐ 「分布配错了」的症状是"人的数值不太对"，
	 *       不报错的话极难定位，所以内容表加载时要调它。
	 */
	bool Validate(FString& OutWhy) const;

	/** 所有档的权重之和 */
	float TotalWeight() const;

	/**
	 * ⭐⭐ 这个值在人口里的**百分位** —— 即「滚出来不超过它的概率」，[0, 1]。
	 *
	 * ⭐ 捏人界面拿它显示「理性容量 2400 —— 高于 99.2% 的人」。
	 *
	 * ⚠️⚠️ 这不是装饰，是**让稀缺性看得见**的唯一办法：
	 *    ⭐ 一个自由拖的滑块上，2800 和 800 看起来只是"右一点"，
	 *       ⚠️ 而实际上前者是百里挑一、后者遍地都是。
	 *    ⭐⭐ 不显示百分位的话，玩家第一件事就是全部拉满 ——
	 *       而那会把整套分布设计当场作废。
	 */
	float GetPercentile(float Value) const;

	/** ⭐ 理论上的最小 / 最大可能值 —— 面板与测试用 */
	float MinPossible() const;
	float MaxPossible() const;
};
