// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AppeasementRoll.h"

#include "Math/RandomStream.h"
#include "World/ResourceTypes.h"

const TCHAR* GetAppeasementTierName(EAppeasementTier Tier)
{
	switch (Tier)
	{
	case EAppeasementTier::Common:    return TEXT("普通");
	case EAppeasementTier::Fine:      return TEXT("优秀");
	case EAppeasementTier::Flawless:  return TEXT("无暇");
	case EAppeasementTier::Perfect:   return TEXT("完美");
	case EAppeasementTier::Legendary: return TEXT("传说");
	case EAppeasementTier::Mythic:    return TEXT("神话");
	default:                          return TEXT("未知品级");
	}
}

const TCHAR* GetAppeasementAffixName(EAppeasementAffix Affix)
{
	switch (Affix)
	{
	case EAppeasementAffix::Absorbing: return TEXT("承接");
	case EAppeasementAffix::Soothing:  return TEXT("抚慰");
	case EAppeasementAffix::Capacious: return TEXT("容纳");
	case EAppeasementAffix::Anchoring: return TEXT("定锚");
	case EAppeasementAffix::Dense:     return TEXT("厚重");
	default:                           return TEXT("无");
	}
}

namespace XWAppeasement
{

/**
 * ⭐ 某一档在这次掷点里的实际权重。
 *
 * ⚠️⚠️ 倍率是**按档次递进**的，不是给所有非普通档一刀切。
 *
 *   一刀切（我最初的写法）量出来只有 1.45 倍：
 *   四倍同时乘在优秀/无暇上，那两档把概率质量吃掉了，
 *   归一化之后顶端几乎没涨 —— **富矿等于白设**。
 *
 *   ⭐ 递进之后，倍率集中在顶端：
 *      普通 ×1，优秀 ×boost^0.2，…，神话 ×boost。
 *      于是"跑三十格去山里那块静默矿"图的是**神话概率翻几倍**，
 *      而不是"少掷出几件普通货"。
 *
 * ⚠️ 普通档恒为 ×1 —— 富矿不是保底，只是概率高得多。
 */
static float WeightOf(const FAppeasementRollParams& Params, int32 TierIndex,
	float RarityBoost)
{
	const float Base = FMath::Max(0.0f, Params.TierWeights[TierIndex]);

	if (TierIndex <= 0 || RarityBoost <= 1.0f)
	{
		return Base;
	}

	const float TopIndex = (float)((int32)EAppeasementTier::Num - 1);
	const float Progress = (float)TierIndex / FMath::Max(1.0f, TopIndex);

	return Base * FMath::Pow(RarityBoost, Progress);
}

EAppeasementTier RollTier(FRandomStream& Stream, const FAppeasementRollParams& Params,
	float RarityBoost)
{
	float Total = 0.0f;
	for (int32 Index = 0; Index < (int32)EAppeasementTier::Num; ++Index)
	{
		Total += WeightOf(Params, Index, RarityBoost);
	}

	if (Total <= 0.0f)
	{
		return EAppeasementTier::Common;
	}

	// ⚠️ 从低到高累加取样 —— 顺序固定，于是同种子必得同结果
	float Roll = Stream.FRandRange(0.0f, Total);
	for (int32 Index = 0; Index < (int32)EAppeasementTier::Num; ++Index)
	{
		Roll -= WeightOf(Params, Index, RarityBoost);
		if (Roll <= 0.0f)
		{
			return (EAppeasementTier)Index;
		}
	}

	// 浮点误差兜底
	return (EAppeasementTier)((int32)EAppeasementTier::Num - 1);
}

/**
 * ⭐ 词条的**稳定 id**（M7.6）—— ⚠️ 不用显示名。
 *
 * ⭐ 存档与查询靠它，⚠️ 而显示名是会改的。
 */
static FName AffixId(EAppeasementAffix Affix)
{
	switch (Affix)
	{
	case EAppeasementAffix::Absorbing: return FName(TEXT("Absorbing"));
	case EAppeasementAffix::Soothing:  return FName(TEXT("Soothing"));
	case EAppeasementAffix::Capacious: return FName(TEXT("Capacious"));
	case EAppeasementAffix::Anchoring: return FName(TEXT("Anchoring"));
	case EAppeasementAffix::Dense:     return FName(TEXT("Dense"));
	default:                           return NAME_None;
	}
}

FItemInstance Roll(FName SourceId, FRandomStream& Stream,
	const FAppeasementRollParams& Params)
{
	FItemInstance Item;
	Item.DefId = SourceId;

	// ⭐ 富矿掷得更好（挖宝玩法）。找不到定义就按基准算。
	float RarityBoost = 1.0f;
	if (const FResourceDefinition* Source = XWResources::Find(SourceId))
	{
		RarityBoost = Source->AppeasementRarityBoost;
	}

	const EAppeasementTier Tier = RollTier(Stream, Params, RarityBoost);
	Item.Tier = (uint8)Tier;

	const int32 TierIndex = (int32)Tier;

	// 品级把一切按指数抬起来
	const float Scale = FMath::Pow(FMath::Max(1.0f, Params.TierScale), (float)TierIndex);

	// --- 掷词条 ---
	//
	// ⭐ 词条数量随品级涨。⚠️ 至少一条 —— 一条词条都没有的东西没有效果，
	//    采到手会像个 bug。
	const int32 AffixCount = FMath::Max(1,
		1 + FMath::FloorToInt(TierIndex * Params.AffixesPerTier));

	// ⚠️ 从 1 开始 —— 跳过 None
	const int32 FirstAffix = 1;
	const int32 LastAffix = (int32)EAppeasementAffix::Num - 1;

	TArray<EAppeasementAffix> Rolled;
	for (int32 Index = 0; Index < AffixCount; ++Index)
	{
		const int32 Picked = Stream.RandRange(FirstAffix, LastAffix);
		Rolled.Add((EAppeasementAffix)Picked);
		Item.Affixes.Add(AffixId((EAppeasementAffix)Picked));
	}

	// --- 把词条翻译成效果 ---
	//
	// ⚠️ 底子是"品级决定的量级"，词条**乘**在对应那一项上。
	//    没被任何词条提到的那几项保持 0 —— 于是两件同品级的东西
	//    会因为词条不同而**功能不同**，不只是数值不同。
	float Absorb = 0.0f;
	float Recovery = 0.0f;
	float Capacity = 0.0f;
	float LoadCapacity = 0.0f;
	float StoredReason = Params.BaseStoredReason * Scale;

	const float Unit = Params.BaseEffect * Scale;

	for (EAppeasementAffix Affix : Rolled)
	{
		switch (Affix)
		{
		case EAppeasementAffix::Absorbing:
			Absorb = (Absorb <= 0.0f) ? Unit : Absorb * Params.AffixMultiplier;
			break;
		case EAppeasementAffix::Soothing:
			Recovery = (Recovery <= 0.0f) ? Unit : Recovery * Params.AffixMultiplier;
			break;
		case EAppeasementAffix::Capacious:
			Capacity = (Capacity <= 0.0f) ? Unit : Capacity * Params.AffixMultiplier;
			break;
		case EAppeasementAffix::Anchoring:
			LoadCapacity = (LoadCapacity <= 0.0f)
				? Unit : LoadCapacity * Params.AffixMultiplier;
			break;

		// ⚠️ 「厚重」**只加凝固的理性，不加任何效果** —— 它是纯代价。
		//    掷到它的那件东西对犹格更狠，对持有者却没有更好。
		//    ⭐ 这是刻意的：不是每一条词条都该是好事。
		case EAppeasementAffix::Dense:
			StoredReason *= Params.DenseStoredReasonMultiplier;
			break;

		default:
			break;
		}
	}

	// --- ⭐⭐ 效果写成**列表**（M7.6）---
	//
	//   ⚠️ 以前是四个具名字段 —— ⭐ 加第五种效果要改结构 + 改所有读它的地方。
	//   ⭐⭐ 现在只是往列表里塞一条，⚠️ 而读的人走 `XWItems::GetEffect`。
	auto AddEffect = [&Item](EItemEffect Type, float Magnitude)
	{
		if (Magnitude > 0.0f) { Item.Effects.Add({ Type, Magnitude, NAME_None }); }
	};

	AddEffect(EItemEffect::DivinityAbsorption, Absorb);
	AddEffect(EItemEffect::ReasonRecovery, Recovery);
	AddEffect(EItemEffect::ReasonCapacity, Capacity);
	AddEffect(EItemEffect::DivinityCapacity, LoadCapacity);

	Item.StoredReason = StoredReason;

	// ⚠️ 兜底：全掷到「厚重」的话这件东西一点效果都没有，
	//    那对采集者是纯亏。给它最低限度的吸收效果。
	if (Item.Effects.Num() == 0)
	{
		Item.Effects.Add({ EItemEffect::DivinityAbsorption, Unit, NAME_None });
	}

	return Item;
}

} // namespace XWAppeasement
