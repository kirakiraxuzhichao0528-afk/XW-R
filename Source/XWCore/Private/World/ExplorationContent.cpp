// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ExplorationContent.h"
#include "Core/XWData.h"
#include "Entity/Personality.h"
#include "World/LandmarkTypes.h"
#include "World/Monsters.h"

const TCHAR* GetExploreConditionId(EExploreCondition Condition)
{
	switch (Condition)
	{
	case EExploreCondition::None:    return TEXT("None");
	case EExploreCondition::Pathway: return TEXT("Pathway");
	case EExploreCondition::Faith:   return TEXT("Faith");
	case EExploreCondition::Gazed:   return TEXT("Gazed");
	case EExploreCondition::Rank:    return TEXT("Rank");
	case EExploreCondition::Axis:    return TEXT("Axis");
	default:                         return TEXT("?");
	}
}

namespace
{
	struct FExploreTables
	{
		TArray<FExploreTemplateDef> Templates;
		TArray<FExploreChapterDef> Chapters;
		TArray<FExploreChoiceDef> Choices;
		bool bLoaded = false;
	};

	FExploreTables& Tables() { static FExploreTables T; return T; }

	FString ChapterKey(FName Template, int32 Chapter) { return FString::Printf(TEXT("%s.%d"), *Template.ToString(), Chapter); }

	/** 性格倾向的键：四根轴或性格特质的英文 Id */
	bool IsLeanKey(const FString& Key)
	{
		for (int32 I = 0; I < (int32)EPersonalityTrait::Num; ++I) { if (Key == GetPersonalityTraitId((EPersonalityTrait)I)) { return true; } }
		static const TCHAR* Axes[] = { TEXT("ExtraversionIntroversion"), TEXT("SensingIntuition"), TEXT("ThinkingFeeling"), TEXT("JudgingPerceiving") };
		for (const TCHAR* A : Axes) { if (Key == A) { return true; } }
		return false;
	}

	void LoadTemplates(FExploreTables& Out, TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Match"), TEXT("Difficulty"), TEXT("Guardians"), TEXT("RewardTag") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("ExploreTemplates.csv"), Required, T, OutErrors);
		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FExploreTemplateDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetExploreSiteKindId, D.Kind, OutErrors);
			D.Match = XWData::ParseIdCell(T, Row, TEXT("Match"));
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Difficulty")), D.Difficulty, OutErrors);
			XWData::ParseIdList(T, Row, TEXT("Guardians"), D.Guardians);
			D.RewardTag = XWData::ParseIdCell(T, Row, TEXT("RewardTag"));
			D.DisplayName = XWData::Text(TEXT("ExploreTemplates"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			if (D.Difficulty < 1 || D.Difficulty > 4) { OutErrors.Add(T.Where(Row, TEXT("Difficulty")) + TEXT(" must be 1~4")); }
			for (FName G : D.Guardians) { if (!XWMonsters::Find(G)) { OutErrors.Add(FString::Printf(TEXT("%s unknown monster \"%s\""), *T.Where(Row, TEXT("Guardians")), *G.ToString())); } }
			if (!D.Match.IsNone() && D.Kind == EExploreSiteKind::Wonder && !XWLandmarks::Find(D.Match))
			{
				bool bClass = false;
				for (int32 C = 0; C < (int32)ELandmarkClass::Num; ++C) { if (D.Match.ToString() == GetLandmarkClassId((ELandmarkClass)C)) { bClass = true; } }
				if (!bClass) { OutErrors.Add(FString::Printf(TEXT("%s \"%s\" is neither a wonder nor a wonder class"), *T.Where(Row, TEXT("Match")), *D.Match.ToString())); }
			}
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Templates.Add(MoveTemp(D)); }
		}
	}

	void LoadChapters(FExploreTables& Out, TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Template"), TEXT("Chapter"), TEXT("Dread"), TEXT("Key") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("ExploreChapters.csv"), Required, T, OutErrors);
		TSet<FString> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FExploreChapterDef D;
			D.Template = XWData::ParseIdCell(T, Row, TEXT("Template"));
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Chapter")), D.Chapter, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Dread")), D.Dread, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Key")), D.bKey, OutErrors);
			const FString Key = ChapterKey(D.Template, D.Chapter);
			D.Text = XWData::Text(TEXT("ExploreChapters"), Key, TEXT("Text"), &OutErrors);
			if (!Out.Templates.ContainsByPredicate([&D](const FExploreTemplateDef& X) { return X.Id == D.Template; })) { OutErrors.Add(FString::Printf(TEXT("%s unknown template \"%s\""), *T.Where(Row, TEXT("Template")), *D.Template.ToString())); }
			if (D.Chapter < 1 || D.Chapter > 4 || Seen.Contains(Key)) { OutErrors.Add(T.Where(Row, TEXT("Chapter")) + TEXT(" must be 1~4 and unique per template")); }
			if (D.Dread < 0 || D.Dread > 3) { OutErrors.Add(T.Where(Row, TEXT("Dread")) + TEXT(" must be 0~3")); }
			if (OutErrors.Num() == Before) { Seen.Add(Key); Out.Chapters.Add(MoveTemp(D)); }
		}
		for (const FExploreTemplateDef& Tpl : Out.Templates)   // 章要从 1 连着写
		{
			int32 Count = 0;
			for (const FExploreChapterDef& C : Out.Chapters) { if (C.Template == Tpl.Id) { ++Count; } }
			if (Count == 0) { OutErrors.Add(FString::Printf(TEXT("ExploreChapters.csv: template \"%s\" has no chapter"), *Tpl.Id.ToString())); }
			for (int32 N = 1; N <= Count; ++N)
			{
				if (!Seen.Contains(ChapterKey(Tpl.Id, N))) { OutErrors.Add(FString::Printf(TEXT("ExploreChapters.csv: template \"%s\" misses chapter %d"), *Tpl.Id.ToString(), N)); }
			}
		}
	}

	void LoadChoices(FExploreTables& Out, TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Template"), TEXT("Chapter"), TEXT("Attributes"), TEXT("Modifier"), TEXT("Combat"), TEXT("Condition"), TEXT("Leans") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("ExploreChoices.csv"), Required, T, OutErrors);
		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FExploreChoiceDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.Template = XWData::ParseIdCell(T, Row, TEXT("Template"));
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Chapter")), D.Chapter, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Attributes"), &GetAttributeId, D.Attributes, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Modifier")), D.Modifier, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Combat")), D.bCombat, OutErrors);
			D.Text = XWData::Text(TEXT("ExploreChoices"), D.Id.ToString(), TEXT("Text"), &OutErrors);

			// 条件：「种类:值」，Axis 写「Axis:轴 Id>0.3」或「<-0.3」
			const FString Cond = T.Get(Row, T.FindColumn(TEXT("Condition"))).TrimStartAndEnd();
			if (!Cond.IsEmpty())
			{
				FString Kind, Value;
				if (!Cond.Split(TEXT(":"), &Kind, &Value)) { Kind = Cond; }
				if (!XWData::FindEnumByName(Kind, &GetExploreConditionId, D.Condition) || D.Condition == EExploreCondition::None) { OutErrors.Add(FString::Printf(TEXT("%s unknown condition \"%s\""), *T.Where(Row, TEXT("Condition")), *Cond)); }
				if (D.Condition == EExploreCondition::Axis)
				{
					FString Axis, Num;
					const bool bMore = Value.Split(TEXT(">"), &Axis, &Num);
					if (!bMore && !Value.Split(TEXT("<"), &Axis, &Num)) { OutErrors.Add(T.Where(Row, TEXT("Condition")) + TEXT(" Axis needs > or <")); }
					D.ConditionValue = FName(*Axis);
					D.Threshold = FCString::Atof(*Num) * (bMore ? 1.0f : -1.0f);
					if (!IsLeanKey(Axis)) { OutErrors.Add(FString::Printf(TEXT("%s unknown axis \"%s\""), *T.Where(Row, TEXT("Condition")), *Axis)); }
				}
				else { D.ConditionValue = Value.IsEmpty() ? FName(NAME_None) : FName(*Value); }
			}

			// 倾向：「键 权重 | 键 权重」
			TArray<FString> Items;
			XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("Leans"))), Items);
			for (const FString& Item : Items)
			{
				FString Key, W;
				if (!Item.Split(TEXT(" "), &Key, &W) || !IsLeanKey(Key)) { OutErrors.Add(FString::Printf(TEXT("%s bad lean \"%s\" (write <axis or trait> <weight>)"), *T.Where(Row, TEXT("Leans")), *Item)); continue; }
				D.Leans.Add({ FName(*Key), FCString::Atof(*W) });
			}

			if (!D.bCombat && D.Attributes.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Attributes")) + TEXT(" a choice without combat needs attributes")); }
			if (!Out.Chapters.ContainsByPredicate([&D](const FExploreChapterDef& C) { return C.Template == D.Template && C.Chapter == D.Chapter; }))
			{
				OutErrors.Add(FString::Printf(TEXT("%s no chapter %d in template \"%s\""), *T.Where(Row, TEXT("Chapter")), D.Chapter, *D.Template.ToString()));
			}
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Choices.Add(MoveTemp(D)); }
		}
		for (const FExploreChapterDef& C : Out.Chapters)   // 每章至少一个没有条件的选择（特殊选项都不满足也有得选）
		{
			const bool bPlain = Out.Choices.ContainsByPredicate([&C](const FExploreChoiceDef& X) { return X.Template == C.Template && X.Chapter == C.Chapter && X.Condition == EExploreCondition::None; });
			if (!bPlain) { OutErrors.Add(FString::Printf(TEXT("ExploreChoices.csv: chapter %s has no choice without a condition"), *ChapterKey(C.Template, C.Chapter))); }
		}
	}

	void LoadAll(TArray<FString>& OutErrors)
	{
		FExploreTables Fresh;
		LoadTemplates(Fresh, OutErrors);
		LoadChapters(Fresh, OutErrors);
		LoadChoices(Fresh, OutErrors);
		Fresh.bLoaded = true;
		Tables() = MoveTemp(Fresh);
	}

	const FExploreTables& Get()
	{
		if (!Tables().bLoaded) { TArray<FString> Errors; LoadAll(Errors); XWData::LogErrors(TEXT("Explore"), Errors); }
		return Tables();
	}

	// 怪物表先读（模板校验守卫）：登记名排在 Monsters 之后（按登记名排序重读）
	FXWDataTableRegistrar GExploreTables(TEXT("XExplore"), [](TArray<FString>& OutErrors) { LoadAll(OutErrors); });
	FXWTextRefreshRegistrar GExploreText([]()
	{
		FExploreTables& T = Tables();
		for (FExploreTemplateDef& D : T.Templates) { D.DisplayName = XWData::Text(TEXT("ExploreTemplates"), D.Id.ToString(), TEXT("Name")); }
		for (FExploreChapterDef& D : T.Chapters) { D.Text = XWData::Text(TEXT("ExploreChapters"), ChapterKey(D.Template, D.Chapter), TEXT("Text")); }
		for (FExploreChoiceDef& D : T.Choices) { D.Text = XWData::Text(TEXT("ExploreChoices"), D.Id.ToString(), TEXT("Text")); }
	});
}

namespace XWExploreContent
{
const FExploreTemplateDef* FindTemplate(FName Id)
{
	return Get().Templates.FindByPredicate([Id](const FExploreTemplateDef& D) { return D.Id == Id; });
}

const FExploreTemplateDef* PickTemplate(EExploreSiteKind Kind, FName Landmark, FName LandmarkClass, int32 Salt)
{
	const TArray<FExploreTemplateDef>& All = Get().Templates;
	if (!Landmark.IsNone())
	{
		if (const FExploreTemplateDef* D = All.FindByPredicate([Kind, Landmark](const FExploreTemplateDef& X) { return X.Kind == Kind && X.Match == Landmark; })) { return D; }
	}
	if (!LandmarkClass.IsNone())
	{
		if (const FExploreTemplateDef* D = All.FindByPredicate([Kind, LandmarkClass](const FExploreTemplateDef& X) { return X.Kind == Kind && X.Match == LandmarkClass; })) { return D; }
	}
	TArray<const FExploreTemplateDef*> Generic;   // 通用的几套按 Salt 轮着挑（异象之地三种模板）
	for (const FExploreTemplateDef& X : All) { if (X.Kind == Kind && X.Match.IsNone()) { Generic.Add(&X); } }
	return Generic.Num() > 0 ? Generic[FMath::Abs(Salt) % Generic.Num()] : nullptr;
}

int32 GetChapterCount(FName Template)
{
	int32 Count = 0;
	for (const FExploreChapterDef& C : Get().Chapters) { if (C.Template == Template) { ++Count; } }
	return Count;
}

const FExploreChapterDef* FindChapter(FName Template, int32 Chapter)
{
	return Get().Chapters.FindByPredicate([Template, Chapter](const FExploreChapterDef& C) { return C.Template == Template && C.Chapter == Chapter; });
}

void GetChoices(FName Template, int32 Chapter, TArray<const FExploreChoiceDef*>& Out)
{
	Out.Reset();
	for (const FExploreChoiceDef& C : Get().Choices) { if (C.Template == Template && C.Chapter == Chapter) { Out.Add(&C); } }
}

const FExploreChoiceDef* FindChoice(FName Id)
{
	return Get().Choices.FindByPredicate([Id](const FExploreChoiceDef& C) { return C.Id == Id; });
}
}
