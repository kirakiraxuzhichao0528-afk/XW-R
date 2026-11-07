// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ExplorationContent.h"
#include "Core/XWData.h"
#include "World/LandmarkTypes.h"
#include "World/Monsters.h"

namespace
{
	struct FExploreTables
	{
		TArray<FExploreTemplateDef> Templates;
		bool bLoaded = false;
	};

	FExploreTables& Tables() { static FExploreTables T; return T; }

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
			if (D.Difficulty < 1 || D.Difficulty > 5) { OutErrors.Add(T.Where(Row, TEXT("Difficulty")) + TEXT(" must be 1~5")); }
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

	void LoadAll(TArray<FString>& OutErrors)
	{
		FExploreTables Fresh;
		LoadTemplates(Fresh, OutErrors);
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
		for (FExploreTemplateDef& D : Tables().Templates) { D.DisplayName = XWData::Text(TEXT("ExploreTemplates"), D.Id.ToString(), TEXT("Name")); }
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
	TArray<const FExploreTemplateDef*> Generic;   // 通用的（Match 空）按 Salt 轮着挑；2.0 落地 B2-6 起神迹只有一套通用的「堕天使」
	for (const FExploreTemplateDef& X : All) { if (X.Kind == Kind && X.Match.IsNone()) { Generic.Add(&X); } }
	return Generic.Num() > 0 ? Generic[FMath::Abs(Salt) % Generic.Num()] : nullptr;
}
}
