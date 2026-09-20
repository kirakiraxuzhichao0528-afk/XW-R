// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonFactory.h"

namespace XWPersonFactory
{
namespace
{
	// ⚠️ 全部为占位内容。真实命名风格与世界观强相关，待设计。
	const TCHAR* NamePrefixes[] =
	{
		TEXT("卡"), TEXT("瓦"), TEXT("塞"), TEXT("莱"), TEXT("多"),
		TEXT("希"), TEXT("诺"), TEXT("兰"), TEXT("德"), TEXT("赫"),
		TEXT("伊"), TEXT("欧"),
	};

	const TCHAR* NameSuffixes[] =
	{
		TEXT("尔"), TEXT("恩"), TEXT("特"), TEXT("斯"), TEXT("拉"),
		TEXT("温"), TEXT("森"), TEXT("因"), TEXT("洛"), TEXT("图"),
	};

	const TCHAR* Origins[] =
	{
		TEXT("农户"), TEXT("匠人"), TEXT("渔民"), TEXT("牧人"), TEXT("商贩"),
		TEXT("守卫"), TEXT("书吏"), TEXT("流浪者"), TEXT("矿工"), TEXT("祭祀助手"),
	};
}

const TArray<FQuestionnaireItem>& GetQuestionnaire()
{
	// ⚠️ 占位题库。每条人格轴两道题，凑出一份最小可用的问卷。
	//    真实题目要能引出与世界观相关的倾向（对神的态度、对献祭的看法…）。
	static const TArray<FQuestionnaireItem> Items = []()
	{
		TArray<FQuestionnaireItem> Result;

		auto Add = [&Result](const TCHAR* Prompt, EPersonalityAxis Axis, float Weight)
		{
			Result.Add({ FString(Prompt), Axis, Weight });
		};

		Add(TEXT("[占位] 人多的场合让你精神振奋"),
			EPersonalityAxis::ExtraversionIntroversion, 1.0f);
		Add(TEXT("[占位] 独处时你才觉得踏实"),
			EPersonalityAxis::ExtraversionIntroversion, -1.0f);

		Add(TEXT("[占位] 你更相信自己亲眼看到的"),
			EPersonalityAxis::SensingIntuition, -1.0f);
		Add(TEXT("[占位] 你常凭直觉察觉到还没发生的事"),
			EPersonalityAxis::SensingIntuition, 1.0f);

		Add(TEXT("[占位] 做决定时你先算利害"),
			EPersonalityAxis::ThinkingFeeling, -1.0f);
		Add(TEXT("[占位] 别人的处境会左右你的判断"),
			EPersonalityAxis::ThinkingFeeling, 1.0f);

		Add(TEXT("[占位] 你习惯把事情提前安排妥当"),
			EPersonalityAxis::JudgingPerceiving, -1.0f);
		Add(TEXT("[占位] 计划赶不上变化，随机应变更好"),
			EPersonalityAxis::JudgingPerceiving, 1.0f);

		return Result;
	}();

	return Items;
}

FPersonality BuildPersonalityFromAnswers(const TArray<float>& Answers)
{
	const TArray<FQuestionnaireItem>& Items = GetQuestionnaire();

	// 逐轴累加，再按该轴的题目总权重归一化 ——
	// 否则题目多的轴会天然比题目少的轴更极端。
	float Sums[(int32)EPersonalityAxis::Num] = {};
	float WeightTotals[(int32)EPersonalityAxis::Num] = {};

	const int32 Count = FMath::Min(Answers.Num(), Items.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FQuestionnaireItem& Item = Items[Index];
		const int32 AxisIndex = (int32)Item.Axis;

		Sums[AxisIndex] += FMath::Clamp(Answers[Index], -1.0f, 1.0f) * Item.Weight;
		WeightTotals[AxisIndex] += FMath::Abs(Item.Weight);
	}

	FPersonality Personality;
	for (int32 AxisIndex = 0; AxisIndex < (int32)EPersonalityAxis::Num; ++AxisIndex)
	{
		if (WeightTotals[AxisIndex] > KINDA_SMALL_NUMBER)
		{
			Personality.Set(static_cast<EPersonalityAxis>(AxisIndex),
				Sums[AxisIndex] / WeightTotals[AxisIndex]);
		}
	}

	return Personality;
}

FPersonality RollPersonality(FRandomStream& Stream)
{
	// ⚠️ 关键：走**与问卷相同的路径**（随机生成答案再套用），
	//    而不是直接给各轴随机数。
	//
	//    这样程序生成的人与玩家捏的人分布一致，
	//    不会出现"AI 的人格明显比玩家捏的更极端"这类问题。
	const TArray<FQuestionnaireItem>& Items = GetQuestionnaire();

	TArray<float> Answers;
	Answers.Reserve(Items.Num());
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		Answers.Add(Stream.FRandRange(-1.0f, 1.0f));
	}

	return BuildPersonalityFromAnswers(Answers);
}

FString RollName(FRandomStream& Stream)
{
	const FString Prefix = NamePrefixes[Stream.RandRange(0, UE_ARRAY_COUNT(NamePrefixes) - 1)];
	const FString Suffix = NameSuffixes[Stream.RandRange(0, UE_ARRAY_COUNT(NameSuffixes) - 1)];

	// 三分之一的概率插一个中缀，让长度有变化
	if (Stream.FRand() < 0.34f)
	{
		const FString Middle =
			NamePrefixes[Stream.RandRange(0, UE_ARRAY_COUNT(NamePrefixes) - 1)];
		return Prefix + Middle + Suffix;
	}

	return Prefix + Suffix;
}

FString RollOrigin(FRandomStream& Stream)
{
	return Origins[Stream.RandRange(0, UE_ARRAY_COUNT(Origins) - 1)];
}

// 🗑️ 待删（2026-09-19 重构）—— 造人已收到
//    `XWPersonTemplates::Roll`（唯一入口）。
//    ⚠️ 它不滓理性容量、不滓四维，谁还调它谁就出一个半成品。
FPerson RollMortal(FRandomStream& Stream)
{
	FPerson Person;
	Person.Name = RollName(Stream);
	Person.Origin = RollOrigin(Stream);
	Person.Personality = RollPersonality(Stream);
	Person.Rank = ESequenceRank::Mortal;
	Person.State = EPersonState::InCity;
	return Person;
}

} // namespace XWPersonFactory
