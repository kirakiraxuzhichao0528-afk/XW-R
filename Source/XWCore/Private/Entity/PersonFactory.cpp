// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonFactory.h"

#include "Core/XWData.h"
#include "Core/XWText.h"

namespace XWPersonFactory
{
namespace
{
	// ⚠️ 全部为占位内容。真实命名风格与世界观强相关，待设计。
	// 表里是文字表的键（Content.csv），取的时候走 XWText；个数在这里定，抽签结果不随语言变。
	const TCHAR* NamePrefixes[] =
	{
		TEXT("Person.NamePrefix01"), TEXT("Person.NamePrefix02"), TEXT("Person.NamePrefix03"), TEXT("Person.NamePrefix04"), TEXT("Person.NamePrefix05"),
		TEXT("Person.NamePrefix06"), TEXT("Person.NamePrefix07"), TEXT("Person.NamePrefix08"), TEXT("Person.NamePrefix09"), TEXT("Person.NamePrefix10"),
		TEXT("Person.NamePrefix11"), TEXT("Person.NamePrefix12"),
	};

	const TCHAR* NameSuffixes[] =
	{
		TEXT("Person.NameSuffix01"), TEXT("Person.NameSuffix02"), TEXT("Person.NameSuffix03"), TEXT("Person.NameSuffix04"), TEXT("Person.NameSuffix05"),
		TEXT("Person.NameSuffix06"), TEXT("Person.NameSuffix07"), TEXT("Person.NameSuffix08"), TEXT("Person.NameSuffix09"), TEXT("Person.NameSuffix10"),
	};

	const TCHAR* Origins[] =
	{
		TEXT("Person.Origin01"), TEXT("Person.Origin02"), TEXT("Person.Origin03"), TEXT("Person.Origin04"), TEXT("Person.Origin05"),
		TEXT("Person.Origin06"), TEXT("Person.Origin07"), TEXT("Person.Origin08"), TEXT("Person.Origin09"), TEXT("Person.Origin10"),
	};
}

namespace
{
	const TCHAR* QuestionFile = TEXT("Questionnaire.csv");

	TArray<FQuestionnaireItem>& QuestionStorage() { static TArray<FQuestionnaireItem> T; return T; }
	bool& QuestionsLoaded() { static bool b = false; return b; }

	/**
	 * 读 `Questionnaire.csv`（2026-09-27 起数据驱动，ER-6-10D D-7；原来写死在这个文件里，靠 Git 兜底）。
	 * ⚠️ 占位题库：每条人格轴两道题，凑出一份最小可用的问卷。
	 *    真实题目要能引出与世界观相关的倾向（对神的态度、对献祭的看法…）。
	 */
	void LoadQuestions(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Axis"), TEXT("Weight") };   // 题目在文字表 Questionnaire.<行号两位>.Prompt（日语版 T-7c）：行的顺序就是键
		TArray<FQuestionnaireItem> Out;
		FXWCsvTable T;
		XWData::LoadCsv(QuestionFile, Required, T, OutErrors);

		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FQuestionnaireItem Item;
			Item.Prompt = XWData::Text(TEXT("Questionnaire"), FString::Printf(TEXT("%02d"), Row + 1), TEXT("Prompt"), &OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Axis"), &GetPersonalityAxisId, Item.Axis, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Weight")), Item.Weight, OutErrors);
			if (OutErrors.Num() == Before) { Out.Add(MoveTemp(Item)); }
		}

		QuestionStorage() = MoveTemp(Out);
		QuestionsLoaded() = true;
	}

	FXWDataTableRegistrar GQuestionTable(TEXT("Questionnaire"), [](TArray<FString>& OutErrors) { LoadQuestions(OutErrors); });
	FXWTextRefreshRegistrar GQuestionText([]() { TArray<FQuestionnaireItem>& Q = QuestionStorage(); for (int32 I = 0; I < Q.Num(); ++I) { Q[I].Prompt = XWData::Text(TEXT("Questionnaire"), FString::Printf(TEXT("%02d"), I + 1), TEXT("Prompt")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FQuestionnaireItem>& GetQuestionnaire()
{
	if (!QuestionsLoaded())
	{
		TArray<FString> Errors;
		LoadQuestions(Errors);
		XWData::LogErrors(TEXT("Questionnaire"), Errors);
	}
	return QuestionStorage();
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
	const FString Prefix = XWText::Str(NamePrefixes[Stream.RandRange(0, UE_ARRAY_COUNT(NamePrefixes) - 1)]);
	const FString Suffix = XWText::Str(NameSuffixes[Stream.RandRange(0, UE_ARRAY_COUNT(NameSuffixes) - 1)]);

	// 三分之一的概率插一个中缀，让长度有变化
	if (Stream.FRand() < 0.34f)
	{
		const FString Middle =
			XWText::Str(NamePrefixes[Stream.RandRange(0, UE_ARRAY_COUNT(NamePrefixes) - 1)]);
		return Prefix + Middle + Suffix;
	}

	return Prefix + Suffix;
}

FString RollOrigin(FRandomStream& Stream)
{
	return XWText::Str(Origins[Stream.RandRange(0, UE_ARRAY_COUNT(Origins) - 1)]);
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
