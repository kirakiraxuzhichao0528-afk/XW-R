// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AITactics.h"

#include "Core/XWData.h"

namespace XWAITactics
{

namespace
{
	// ---- 交战姿态表（AI/Tactics.csv，g6a） ----

	const TCHAR* TacticFile = TEXT("AI/Tactics.csv");

	TArray<FTacticDef>& TacticStorage() { static TArray<FTacticDef> Table; return Table; }
	bool& TacticsLoaded() { static bool b = false; return b; }

	void LoadTactics(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Note"), TEXT("Fight"), TEXT("Retreat"), TEXT("CityRange") };
		TArray<FTacticDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TacticFile, Required, T, OutErrors);
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 NoteCol = T.FindColumn(TEXT("Note"));
		const int32 FightCol = T.FindColumn(TEXT("Fight"));
		const int32 RetreatCol = T.FindColumn(TEXT("Retreat"));
		const int32 RangeCol = T.FindColumn(TEXT("CityRange"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FTacticDef Def;
			Def.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			Def.Name = XWData::Text(TEXT("Tactics"), Def.Id.ToString(), TEXT("Name"), &OutErrors);
			Def.Note = T.Get(Row, NoteCol);
			if (Def.Id.IsNone() || Def.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" Id and Name must not be empty")); continue; }
			if (Out.ContainsByPredicate([&Def](const FTacticDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate: ") + Def.Id.ToString()); continue; }
			const FString Fight = T.Get(Row, FightCol).TrimStartAndEnd();
			if (Fight == TEXT("Yes")) { Def.bFight = true; }
			else if (Fight == TEXT("No")) { Def.bFight = false; }
			else { OutErrors.Add(T.Where(Row, TEXT("Fight")) + TEXT(" must be Yes / No: ") + Fight); continue; }
			const FString Retreat = T.Get(Row, RetreatCol).TrimStartAndEnd();
			if (Retreat == TEXT("Rule")) { Def.Retreat = ETacticRetreat::Rule; }
			else if (Retreat == TEXT("Never")) { Def.Retreat = ETacticRetreat::Never; }
			else if (Retreat == TEXT("Always")) { Def.Retreat = ETacticRetreat::Always; }
			else { OutErrors.Add(T.Where(Row, TEXT("Retreat")) + TEXT(" must be Rule / Never / Always: ") + Retreat); continue; }
			if (!T.Get(Row, RangeCol).TrimStartAndEnd().IsEmpty() && !XWData::ParseInt(T, Row, RangeCol, Def.CityRange, OutErrors)) { continue; }
			Out.Add(MoveTemp(Def));
		}
		if (!Out.ContainsByPredicate([](const FTacticDef& D) { return D.Id == FName(TEXT("Rule")); })) { OutErrors.Add(FString::Printf(TEXT("%s missing the Rule row: used when only a focus target is chosen"), TacticFile)); }
		TacticStorage() = MoveTemp(Out);
		TacticsLoaded() = true;
	}

	FXWDataTableRegistrar GTacticTable(TEXT("AITactics"), [](TArray<FString>& OutErrors) { LoadTactics(OutErrors); });
	FXWTextRefreshRegistrar GTacticText([]() { for (FTacticDef& D : TacticStorage()) { D.Name = XWData::Text(TEXT("Tactics"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FTacticDef>& GetTactics()
{
	if (!TacticsLoaded())
	{
		TArray<FString> Errors;
		LoadTactics(Errors);
		XWData::LogErrors(TEXT("AITactics"), Errors);
	}
	return TacticStorage();
}

const FTacticDef* FindTactic(FName Id)
{
	return GetTactics().FindByPredicate([Id](const FTacticDef& D) { return D.Id == Id; });
}

} // namespace XWAITactics
