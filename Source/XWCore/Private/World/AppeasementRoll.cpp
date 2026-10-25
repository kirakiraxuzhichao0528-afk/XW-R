// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AppeasementRoll.h"
#include "Core/XWData.h"

#include "Math/RandomStream.h"
#include "World/ResourceTypes.h"
#include "Core/XWText.h"

const TCHAR* GetAppeasementTierName(EAppeasementTier Tier)
{
	switch (Tier)
	{
	case EAppeasementTier::Common:    return XWText::Ptr(TEXT("Enum.EAppeasementTier.Common"));
	case EAppeasementTier::Fine:      return XWText::Ptr(TEXT("Enum.EAppeasementTier.Fine"));
	case EAppeasementTier::Flawless:  return XWText::Ptr(TEXT("Enum.EAppeasementTier.Flawless"));
	case EAppeasementTier::Perfect:   return XWText::Ptr(TEXT("Enum.EAppeasementTier.Perfect"));
	case EAppeasementTier::Legendary: return XWText::Ptr(TEXT("Enum.EAppeasementTier.Legendary"));
	case EAppeasementTier::Mythic:    return XWText::Ptr(TEXT("Enum.EAppeasementTier.Mythic"));
	default:                          return XWText::Ptr(TEXT("Enum.EAppeasementTier.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAppeasementTierName */
const TCHAR* GetAppeasementTierId(EAppeasementTier Value)
{
	switch (Value)
	{
	case EAppeasementTier::Common: return TEXT("Common");
	case EAppeasementTier::Fine: return TEXT("Fine");
	case EAppeasementTier::Flawless: return TEXT("Flawless");
	case EAppeasementTier::Perfect: return TEXT("Perfect");
	case EAppeasementTier::Legendary: return TEXT("Legendary");
	case EAppeasementTier::Mythic: return TEXT("Mythic");
	default: return TEXT("?");
	}
}

namespace
{
	/** 掷品级的权重（`AppeasementTiers.csv` 一行一级难度；第一版落地 L5d 起取代时代表的 AppeasementTierWeights） */
	TArray<TArray<float>>& TierRows() { static TArray<TArray<float>> T; return T; }
	bool& TierRowsLoaded() { static bool b = false; return b; }

	void LoadTierRows(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Difficulty"), TEXT("Weights") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("AppeasementTiers.csv"), Required, T, OutErrors);
		TArray<TArray<float>> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			int32 Difficulty = 0;
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Difficulty")), Difficulty, OutErrors);
			TArray<FString> Items;
			XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("Weights"))), Items);
			if (Difficulty != Row + 1) { OutErrors.Add(T.Where(Row, TEXT("Difficulty")) + TEXT(" must be 1, 2, 3 ... in order")); continue; }
			if (Items.Num() != (int32)EAppeasementTier::Num) { OutErrors.Add(T.Where(Row, TEXT("Weights")) + TEXT(" needs one weight per tier (Common | Fine | Flawless | Perfect | Legendary | Mythic)")); continue; }
			TArray<float>& W = Out.AddDefaulted_GetRef();
			for (const FString& I : Items) { W.Add(FMath::Max(0.0f, FCString::Atof(*I))); }
		}
		if (Out.Num() == 0) { OutErrors.Add(TEXT("AppeasementTiers.csv: no rows")); }
		TierRows() = MoveTemp(Out);
		TierRowsLoaded() = true;
	}

	FXWDataTableRegistrar GTierTable(TEXT("AppeasementTiers"), [](TArray<FString>& OutErrors) { LoadTierRows(OutErrors); });

	const TArray<float>& WeightsOf(int32 Row)
	{
		if (!TierRowsLoaded()) { TArray<FString> Errors; LoadTierRows(Errors); XWData::LogErrors(TEXT("AppeasementTiers"), Errors); }
		static const TArray<float> Empty;
		return TierRows().Num() > 0 ? TierRows()[FMath::Clamp(Row, 1, TierRows().Num()) - 1] : Empty;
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
static float WeightOf(const TArray<float>& Weights, int32 TierIndex,
	float RarityBoost)
{
	const float Base = Weights.IsValidIndex(TierIndex) ? FMath::Max(0.0f, Weights[TierIndex]) : 0.0f;

	if (TierIndex <= 0 || RarityBoost <= 1.0f)
	{
		return Base;
	}

	const float TopIndex = (float)((int32)EAppeasementTier::Num - 1);
	const float Progress = (float)TierIndex / FMath::Max(1.0f, TopIndex);

	return Base * FMath::Pow(RarityBoost, Progress);
}

EAppeasementTier PickTier(int32 Row, float Fraction, float RarityBoost)
{
	const TArray<float>& Params = WeightsOf(Row);   // 按难度那一行（第一版落地 L5d；原按当前时代）
	float Total = 0.0f;
	for (int32 Index = 0; Index < (int32)EAppeasementTier::Num; ++Index)
	{
		Total += WeightOf(Params, Index, RarityBoost);
	}

	if (Total <= 0.0f)
	{
		return EAppeasementTier::Common;
	}

	// ⚠️ 从低到高累加取样 —— 顺序固定，于是同一个数必得同结果
	float Roll = FMath::Clamp(Fraction, 0.0f, 1.0f) * Total;
	for (int32 Index = 0; Index < (int32)EAppeasementTier::Num; ++Index)
	{
		const float W = WeightOf(Params, Index, RarityBoost);
		Roll -= W;
		if (Roll <= 0.0f && W > 0.0f)
		{
			return (EAppeasementTier)Index;
		}
	}

	// 浮点误差兜底：最高的一档有权重的
	for (int32 Index = (int32)EAppeasementTier::Num - 1; Index > 0; --Index) { if (WeightOf(Params, Index, RarityBoost) > 0.0f) { return (EAppeasementTier)Index; } }
	return EAppeasementTier::Common;
}

EAppeasementTier RollTier(int32 Row, FRandomStream& Stream, float RarityBoost)
{
	return PickTier(Row, Stream.FRand(), RarityBoost);
}

float GetTierStoredReason(EAppeasementTier Tier)
{
	return MakeAtTier(NAME_None, Tier).StoredReason;
}

FItemInstance MakeAtTier(FName SourceId, EAppeasementTier Tier)
{
	FItemInstance Item;
	Item.DefId = SourceId;
	Item.Tier = (uint8)Tier;

	// ⭐⭐ **品级 → 凝固的理性**，查表（2026-09-22 用户定）。
	//
	//   ⚠️⚠️ 这张表就是「一件安抚物能把人抬多高」—— ⭐ 吃掉时**全额转移**
	//      到 `ReasonCapacity`，⭐⭐ 而晋升门槛查的正是这个数
	//      （`Sequence.cpp` 里那道「终身判决」）。
	//
	//   ⭐ 对着门槛（初阶 100 / 中阶 300 / 高阶 600 / 圣徒 1000 /
	//      天使 1500 / 准神 2100）与天赋分布（300~2800、中位 450）标的：
	//
	//   ```
	//   资质 350（差） → 高阶 600      差 250   7 件完美 / 3 件传说
	//   中位 450       → 圣徒 1000     差 550   ⚠️ 3.4 件神话 → 基本不可能
	//   好资质 1800    → 准神 2100     差 300   2 件神话 / 4 件传说
	//   ```
	//
	//   ⭐⭐ **天赋仍然占主导** —— ⚠️ 安抚物只在边缘处帮忙，
	//      ⭐ 而门槛间距越往上越大（100→200→…→600），
	//      ⭐⭐ 于是同样几件东西在低阶抬得多、高阶抬得少，**递减是自然的**。
	//
	//   ⚠️ 神话档**唯一**（一位死去的外神对应一件），所以它不能被量产 ——
	//      ⭐ 它真正的分量在那两条独有层词条上，不在这个数上。
	static const float TierStoredReason[(int32)EAppeasementTier::Num] =
	{
		5.0f,     // 普通
		10.0f,    // 优秀
		20.0f,    // 无暇
		40.0f,    // 完美
		80.0f,    // 传说
		160.0f,   // 神话
	};

	// ⚠️⚠️ 这个数组按 `EAppeasementTier::Num` 定长 —— ⭐ 漏一行不会编译错
	Item.StoredReason = TierStoredReason[(int32)Tier];

	// ⚠️⚠️ 2026-09-22：**整个词条掷点删除**（用户定）。
	//
	//   ⭐ 原先掷 `EAppeasementAffix`（容纳 / 厚重）并填进 `Item.Affixes` ——
	//      ⚠️ 「容纳」改的那项效果随道具效果一起没了，⭐ 「厚重」用户定删掉，
	//      ⭐⭐ 剩下的掷点只会白烧随机数。
	//   ⏳ `FItemInstance::Affixes` **字段保留** —— 新品级体系的词条
	//      （基础层 / 第二层 / 独有层）要用它。

	return Item;
}

} // namespace XWAppeasement
