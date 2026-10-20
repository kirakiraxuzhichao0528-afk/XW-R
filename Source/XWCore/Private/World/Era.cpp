// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Era.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Chronicle.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

const TCHAR* GetEraId(EEra Era)
{
	switch (Era)
	{
	case EEra::Ancient:   return TEXT("Ancient");
	case EEra::Classical: return TEXT("Classical");
	case EEra::Steam:     return TEXT("Steam");
	case EEra::Gods:      return TEXT("Gods");
	default:              return TEXT("Unknown");
	}
}

const TCHAR* GetEraName(EEra Era)
{
	switch (Era)
	{
	case EEra::Ancient:   return XWText::Ptr(TEXT("Enum.EEra.Ancient"));
	case EEra::Classical: return XWText::Ptr(TEXT("Enum.EEra.Classical"));
	case EEra::Steam:     return XWText::Ptr(TEXT("Enum.EEra.Steam"));
	case EEra::Gods:      return XWText::Ptr(TEXT("Enum.EEra.Gods"));
	default:              return XWText::Ptr(TEXT("Enum.EEra.Default"));
	}
}

namespace XWEra
{

namespace
{
	const TCHAR* EraFile = TEXT("Eras.csv");

	TArray<FEraRow>& EraRows() { static TArray<FEraRow> Rows; return Rows; }
	bool& EraLoaded() { static bool b = false; return b; }

	void EraLoad(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Era"), TEXT("EntryRank"), TEXT("DefendersExtraordinaryOnly"), TEXT("RoadCost"), TEXT("RoadRiverCrossingCost"),
			TEXT("ClearYieldBonus"), TEXT("BarrierFalls"), TEXT("ResearchGrades"), TEXT("OpenTags"), TEXT("AppeasementTierWeights"), TEXT("MonsterTierWeights") };
		FXWCsvTable T;
		XWData::LoadCsv(EraFile, Required, T, OutErrors);
		// 「A | B | C」读成权重数组，个数要对、不能为负、不能全是 0（第 4 步 4d-3）
		auto ParseWeights = [&T, &OutErrors](int32 Row, const TCHAR* Column, int32 Count, TArray<float>& Out)
		{
			TArray<FString> Items;
			XWData::SplitList(T.Get(Row, T.FindColumn(Column)), Items);
			float Sum = 0.0f;
			for (const FString& Item : Items)
			{
				const float V = Item.IsNumeric() ? FCString::Atof(*Item) : -1.0f;
				if (V < 0.0f) { OutErrors.Add(T.Where(Row, Column) + TEXT(" weights must be numbers >= 0")); return; }
				Out.Add(V); Sum += V;
			}
			if (Out.Num() != Count || Sum <= 0.0f) { OutErrors.Add(FString::Printf(TEXT("%s needs %d weights, not all zero"), *T.Where(Row, Column), Count)); }
		};
		TArray<FEraRow> Out;
		Out.SetNum((int32)EEra::Num);
		TArray<bool> Seen;
		Seen.Init(false, (int32)EEra::Num);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FEraRow R;
			XWData::ParseEnumCell(T, Row, TEXT("Era"), &GetEraId, R.Era, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("EntryRank"), &GetSequenceRankId, R.EntryRank, OutErrors, true, ESequenceRank::Num);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("DefendersExtraordinaryOnly")), R.bDefendersExtraordinaryOnly, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("RoadCost")), R.RoadCost, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("RoadRiverCrossingCost")), R.RoadRiverCrossingCost, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("ClearYieldBonus")), R.ClearYieldBonus, OutErrors);
			XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("BarrierFalls")), R.bBarrierFalls, OutErrors);
			XWData::ParseIdList(T, Row, TEXT("ResearchGrades"), R.ResearchGrades);   // 品级名由术式研究校验（时代不调术式）
			XWData::ParseIdList(T, Row, TEXT("OpenTags"), R.OpenTags);
			ParseWeights(Row, TEXT("AppeasementTierWeights"), 6, R.AppeasementTierWeights);
			ParseWeights(Row, TEXT("MonsterTierWeights"), 3, R.MonsterTierWeights);
			if (OutErrors.Num() != Before) { continue; }
			if (Seen[(int32)R.Era]) { OutErrors.Add(T.Where(Row, TEXT("Era")) + TEXT(" duplicated")); continue; }
			if ((R.Era == EEra::Ancient) != (R.EntryRank == ESequenceRank::Num)) { OutErrors.Add(T.Where(Row, TEXT("EntryRank")) + TEXT(" must be empty for Ancient only")); continue; }
			Seen[(int32)R.Era] = true;
			Out[(int32)R.Era] = R;
		}
		for (int32 E = 0; E < (int32)EEra::Num; ++E)
		{
			if (!Seen[E]) { OutErrors.Add(FString(EraFile) + TEXT(": missing era ") + GetEraId((EEra)E)); }
			else if (E > 0 && Seen[E - 1] && Out[E].EntryRank <= Out[E - 1].EntryRank && E > 1) { OutErrors.Add(FString(EraFile) + TEXT(": EntryRank must rise era by era at ") + GetEraId((EEra)E)); }
		}
		EraRows() = MoveTemp(Out);
		EraLoaded() = true;
	}

	FXWDataTableRegistrar GEraTable(TEXT("Eras"), [](TArray<FString>& OutErrors) { EraLoad(OutErrors); });

	/** 有人晋升：升到的那一阶够进哪个时代就进（一次可以跨好几个，按顺序进） */
	void EraOnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Promoted) { return; }
		const ESequenceRank Rank = (ESequenceRank)Event.Count;
		for (int32 E = (int32)World.Era.Current + 1; E < (int32)EEra::Num; ++E)
		{
			if (Rank < GetRow((EEra)E).EntryRank) { break; }
			Enter(World, (EEra)E, Event.Person);
		}
	}

	FXWEventListenerRegistrar GEraListener(&EraOnEvent, nullptr);
}

EEra GetEra(const FXWWorld& World)
{
	return World.Era.Current;
}

bool IsTagOpen(const FXWWorld& World, FName Tag)
{
	for (int32 E = 0; E <= (int32)World.Era.Current; ++E)
	{
		if (GetRow((EEra)E).OpenTags.Contains(Tag)) { return true; }
	}
	return false;
}

bool AreTiersOpen(const FXWWorld& World, const TArray<FName>& Tags)
{
	for (FName Tag : Tags)
	{
		if (Tag.ToString().StartsWith(TEXT("Tier.")) && !IsTagOpen(World, Tag)) { return false; }
	}
	return true;
}

bool IsKnownOpenTag(FName Tag)
{
	for (int32 E = 0; E < (int32)EEra::Num; ++E)
	{
		if (GetRow((EEra)E).OpenTags.Contains(Tag)) { return true; }
	}
	return false;
}

void GetOpenResearchGrades(const FXWWorld& World, TArray<FName>& Out)
{
	Out.Reset();
	for (int32 E = 0; E <= (int32)World.Era.Current; ++E)
	{
		for (FName G : GetRow((EEra)E).ResearchGrades) { Out.AddUnique(G); }
	}
}

const FEraRow& GetRow(EEra Era)
{
	static const FEraRow Fallback;
	if (!EraLoaded())   // 没经过统一读表（测试）时第一次用自己读
	{
		TArray<FString> Errors;
		EraLoad(Errors);
		XWData::LogErrors(TEXT("Eras"), Errors);
	}
	const TArray<FEraRow>& Rows = EraRows();
	return Rows.IsValidIndex((int32)Era) ? Rows[(int32)Era] : Fallback;
}

const FEraRow& GetCurrentRow(const FXWWorld& World)
{
	return GetRow(GetEra(World));
}

bool Enter(FXWWorld& World, EEra Era, FPersonHandle By)
{
	if (Era <= World.Era.Current || Era >= EEra::Num) { return false; }
	const EEra Before = World.Era.Current;
	const FPerson* P = World.GetEntities().FindPerson(By);
	World.Era.Current = Era;
	World.Era.EnteredTurn[(int32)Era] = World.GetCurrentTurn();
	World.Era.EnteredBy[(int32)Era] = By;
	World.Era.EnteredByName[(int32)Era] = P ? P->Name : FString();
	UE_LOG(LogTemp, Log, TEXT("[XW] The world enters the %s era (by %s)"), GetEraId(Era), P ? *P->Name : TEXT("-"));

	FChronicleEntry Entry;   // 编年史：时代更替（全世界一条，写是谁的晋升带来的）
	Entry.Kind = EChronicleKind::EraChanged;
	Entry.Person = By;
	Entry.Civ = P ? P->Civilization : FCivilizationHandle();
	Entry.Count = (int32)Era;
	Entry.Amount = (float)(int32)Before;
	XWChronicle::Note(World, MoveTemp(Entry));

	FWorldEvent E;   // 谁关心谁听（亚当之子……，C1-14）
	E.Kind = EWorldEventKind::EraChanged;
	E.Person = By;
	E.Count = (int32)Era;
	XWEvents::Note(World, MoveTemp(E));
	return true;
}

} // namespace XWEra
