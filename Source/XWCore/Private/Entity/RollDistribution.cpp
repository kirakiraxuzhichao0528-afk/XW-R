// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/RollDistribution.h"
#include "Core/XWText.h"

const TCHAR* GetRollShapeName(ERollShape Shape)
{
	switch (Shape)
	{
	case ERollShape::Uniform:  return XWText::Ptr(TEXT("Enum.ERollShape.Uniform"));
	case ERollShape::Normal:   return XWText::Ptr(TEXT("Enum.ERollShape.Normal"));
	case ERollShape::PowerLow: return XWText::Ptr(TEXT("Enum.ERollShape.PowerLow"));
	default:                   return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetRollShapeName */
const TCHAR* GetRollShapeId(ERollShape Value)
{
	switch (Value)
	{
	case ERollShape::Uniform: return TEXT("Uniform");
	case ERollShape::Normal: return TEXT("Normal");
	case ERollShape::PowerLow: return TEXT("PowerLow");
	default: return TEXT("?");
	}
}

namespace
{
	/**
	 * ⭐ 标准正态的一次采样（Box-Muller）。
	 *
	 * ⚠️ `FRandomStream` 没有现成的正态采样，而"集中在某个值附近"只能靠它。
	 * ⚠️ `FRand()` 可能返回 0，`FMath::Loge(0)` 是 -inf —— ⭐ 夹一下再取对数。
	 */
	float RollStandardNormal(FRandomStream& Stream)
	{
		const float U1 = FMath::Max(Stream.FRand(), KINDA_SMALL_NUMBER);
		const float U2 = Stream.FRand();
		return FMath::Sqrt(-2.0f * FMath::Loge(U1)) * FMath::Cos(2.0f * PI * U2);
	}

	/**
	 * ⭐ 截断正态：落在 [Min, Max] 之外就重抽。
	 *
	 * ⚠️⚠️ **为什么是重抽而不是夹取**：夹取会在两个端点上堆出尖峰 ——
	 *    中心 450 / 标准差 120 / 下限 300 的配置里，
	 *    ⭐ 有约 10% 的采样落在 300 以下，夹取的话这 10% 会**全部精确等于 300**。
	 *    ⚠️ 那不是"少数人天赋很差"，那是"十分之一的人天赋一模一样"。
	 *
	 * ⚠️ 重抽有上限（`MaxTries`）—— ⭐ 配置离谱时（中心离区间很远）
	 *    不能让它转到天荒地老，转够了就夹取收场。
	 */
	float RollTruncatedNormal(FRandomStream& Stream, float Min, float Max,
		float Center, float Deviation)
	{
		constexpr int32 MaxTries = 16;

		const float SafeDeviation = FMath::Max(Deviation, KINDA_SMALL_NUMBER);

		for (int32 Try = 0; Try < MaxTries; ++Try)
		{
			const float Value = Center + RollStandardNormal(Stream) * SafeDeviation;
			if (Value >= Min && Value <= Max)
			{
				return Value;
			}
		}

		// ⚠️ 转够了还没落进来 —— ⭐ 说明配置有问题，但这里不该崩，
		//    退回均匀采样：⚠️ 比夹到端点好，至少不会堆尖峰。
		return Stream.FRandRange(Min, Max);
	}
}


float FRollDistribution::Roll(FRandomStream& Stream) const
{
	if (Bands.Num() == 0)
	{
		return 0.0f;
	}

	// --- ⭐ 先按权重挑一档 ---
	const float Total = TotalWeight();
	if (Total <= KINDA_SMALL_NUMBER)
	{
		// ⚠️ 权重全是 0 —— ⭐ 退回第一档，别返回 0（那会伪装成"抽到了 0"）
		const FRollBand& First = Bands[0];
		return Stream.FRandRange(First.Min, First.Max);
	}

	float Pick = Stream.FRand() * Total;

	const FRollBand* Chosen = &Bands.Last();   // ⚠️ 浮点累加擦边时的兜底
	for (const FRollBand& Band : Bands)
	{
		const float W = FMath::Max(0.0f, Band.Weight);
		if (Pick < W)
		{
			Chosen = &Band;
			break;
		}
		Pick -= W;
	}

	// --- ⭐ 再在档内按形状抽 ---
	const float Min = FMath::Min(Chosen->Min, Chosen->Max);
	const float Max = FMath::Max(Chosen->Min, Chosen->Max);

	if (FMath::IsNearlyEqual(Min, Max))
	{
		return Min;   // ⭐ 单点档，合法（具名人物就是这么固定数值的）
	}

	switch (Chosen->Shape)
	{
	case ERollShape::Normal:
		return RollTruncatedNormal(Stream, Min, Max, Chosen->Center, Chosen->Deviation);

	case ERollShape::PowerLow:
	{
		const float Skew = FMath::Max(Chosen->Skew, KINDA_SMALL_NUMBER);
		return FMath::Lerp(Min, Max, FMath::Pow(Stream.FRand(), Skew));
	}

	case ERollShape::Uniform:
	default:
		return Stream.FRandRange(Min, Max);
	}
}


bool FRollDistribution::Validate(FString& OutWhy) const
{
	if (Bands.Num() == 0)
	{
		OutWhy = TEXT("distribution is empty: no bands");
		return false;
	}

	for (int32 Index = 0; Index < Bands.Num(); ++Index)
	{
		const FRollBand& Band = Bands[Index];

		if (Band.Min > Band.Max)
		{
			OutWhy = FString::Printf(
				TEXT("band %d min %.2f is greater than max %.2f"), Index, Band.Min, Band.Max);
			return false;
		}

		if (Band.Weight < 0.0f)
		{
			OutWhy = FString::Printf(
				TEXT("band %d weight is negative (%.2f)"), Index, Band.Weight);
			return false;
		}

		if (Band.Shape == ERollShape::Normal && Band.Deviation <= 0.0f)
		{
			OutWhy = FString::Printf(
				TEXT("band %d is Normal but deviation is %.2f (must be positive)"),
				Index, Band.Deviation);
			return false;
		}

		if (Band.Shape == ERollShape::PowerLow && Band.Skew <= 0.0f)
		{
			OutWhy = FString::Printf(
				TEXT("band %d is PowerLow but exponent is %.2f (must be positive)"), Index, Band.Skew);
			return false;
		}
	}

	if (TotalWeight() <= KINDA_SMALL_NUMBER)
	{
		OutWhy = TEXT("band weights sum to 0; nothing can be drawn");
		return false;
	}

	OutWhy.Reset();
	return true;
}


float FRollDistribution::TotalWeight() const
{
	float Total = 0.0f;
	for (const FRollBand& Band : Bands)
	{
		Total += FMath::Max(0.0f, Band.Weight);
	}
	return Total;
}


float FRollDistribution::MinPossible() const
{
	if (Bands.Num() == 0) { return 0.0f; }

	float Result = TNumericLimits<float>::Max();
	for (const FRollBand& Band : Bands)
	{
		// ⚠️ 权重为 0 的档抽不到，不该算进来
		if (Band.Weight <= 0.0f) { continue; }
		Result = FMath::Min(Result, FMath::Min(Band.Min, Band.Max));
	}
	return (Result == TNumericLimits<float>::Max()) ? 0.0f : Result;
}


float FRollDistribution::MaxPossible() const
{
	if (Bands.Num() == 0) { return 0.0f; }

	float Result = TNumericLimits<float>::Lowest();
	for (const FRollBand& Band : Bands)
	{
		if (Band.Weight <= 0.0f) { continue; }
		Result = FMath::Max(Result, FMath::Max(Band.Min, Band.Max));
	}
	return (Result == TNumericLimits<float>::Lowest()) ? 0.0f : Result;
}


namespace
{
	/**
	 * ⭐ 标准正态的累积分布函数。
	 *
	 * ⚠️ `FMath` 没有 erf，所以用 Abramowitz & Stegun 7.1.26 那个多项式近似 ——
	 *    ⭐ 绝对误差 < 1.5e-7，对"显示百分位"这件事绰绰有余。
	 */
	float StandardNormalCdf(float X)
	{
		// erf(x) 的近似
		const float Sign = (X < 0.0f) ? -1.0f : 1.0f;
		const float Z = FMath::Abs(X) / FMath::Sqrt(2.0f);

		const float T = 1.0f / (1.0f + 0.3275911f * Z);
		const float Poly = T * (0.254829592f
			+ T * (-0.284496736f
			+ T * (1.421413741f
			+ T * (-1.453152027f
			+ T * 1.061405429f))));

		const float Erf = 1.0f - Poly * FMath::Exp(-Z * Z);
		return 0.5f * (1.0f + Sign * Erf);
	}

	/** ⭐ 一个档内部：取值 ≤ Value 的概率 */
	float BandCdf(const FRollBand& Band, float Value)
	{
		const float Min = FMath::Min(Band.Min, Band.Max);
		const float Max = FMath::Max(Band.Min, Band.Max);

		if (Value <= Min) { return 0.0f; }
		if (Value >= Max) { return 1.0f; }
		if (FMath::IsNearlyEqual(Min, Max)) { return 1.0f; }

		const float T = (Value - Min) / (Max - Min);

		switch (Band.Shape)
		{
		case ERollShape::Normal:
		{
			// ⚠️ 截断正态：要按**落在 [Min, Max] 内**重新归一化 ——
			//    ⭐ 不归一化的话，区间外那部分概率会凭空算进百分位里。
			const float Dev = FMath::Max(Band.Deviation, KINDA_SMALL_NUMBER);
			const float Lo = StandardNormalCdf((Min - Band.Center) / Dev);
			const float Hi = StandardNormalCdf((Max - Band.Center) / Dev);
			const float At = StandardNormalCdf((Value - Band.Center) / Dev);

			const float Span = Hi - Lo;
			return (Span > KINDA_SMALL_NUMBER)
				? FMath::Clamp((At - Lo) / Span, 0.0f, 1.0f) : T;
		}

		case ERollShape::PowerLow:
		{
			// ⭐ 取值 = Lerp(Min, Max, U^k)，所以 U^k = T，于是 U = T^(1/k)。
			const float Skew = FMath::Max(Band.Skew, KINDA_SMALL_NUMBER);
			return FMath::Clamp(FMath::Pow(T, 1.0f / Skew), 0.0f, 1.0f);
		}

		case ERollShape::Uniform:
		default:
			return T;
		}
	}
}


float FRollDistribution::GetPercentile(float Value) const
{
	const float Total = TotalWeight();
	if (Bands.Num() == 0 || Total <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	float Below = 0.0f;
	for (const FRollBand& Band : Bands)
	{
		const float W = FMath::Max(0.0f, Band.Weight);
		if (W <= 0.0f) { continue; }
		Below += W * BandCdf(Band, Value);
	}

	return FMath::Clamp(Below / Total, 0.0f, 1.0f);
}
