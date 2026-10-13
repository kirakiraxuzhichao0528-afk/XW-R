// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Experience.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"

namespace XWExperience
{
namespace
{
	const TCHAR* DefFile = TEXT("Experiences.csv");
	const TCHAR* ChroniclePrefix = TEXT("Chronicle.");
	const TCHAR* MonsterSlain = TEXT("MonsterSlain");

	TArray<FExperienceDef>& Table()
	{
		static TArray<FExperienceDef> List;
		return List;
	}

	bool& Loaded()
	{
		static bool b = false;
		return b;
	}

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("Event"), TEXT("Who"), TEXT("Count"), TEXT("MergeTurns"), TEXT("MergeByOther"), TEXT("Note") };
		FXWCsvTable T;
		TArray<FExperienceDef> Out;
		if (!XWData::LoadCsv(DefFile, Required, T, OutErrors)) { Table().Reset(); Loaded() = true; return; }
		const int32 IdCol = T.FindColumn(TEXT("Id")), NameCol = T.FindColumn(TEXT("Name")), EventCol = T.FindColumn(TEXT("Event")), WhoCol = T.FindColumn(TEXT("Who"));
		const int32 CountCol = T.FindColumn(TEXT("Count")), MergeCol = T.FindColumn(TEXT("MergeTurns")), ByOtherCol = T.FindColumn(TEXT("MergeByOther")), NoteCol = T.FindColumn(TEXT("Note"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FExperienceDef Def;
			Def.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			Def.Name = T.Get(Row, NameCol).TrimStartAndEnd();
			Def.Note = T.Get(Row, NoteCol).TrimStartAndEnd();
			if (Def.Id.IsNone() || Def.Name.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" needs Id and Name")); continue; }
			if (Def.Name.Contains(TEXT(".")) || Def.Name.Contains(TEXT(" "))) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" must not contain dots or spaces: ") + Def.Name); continue; }
			if (Out.ContainsByPredicate([&Def](const FExperienceDef& X) { return X.Id == Def.Id || X.Name == Def.Name; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate Id or Name: ") + Def.Name); continue; }

			// 来源：世界事件 Id / Chronicle.<种类 Id> / MonsterSlain
			const FString Event = T.Get(Row, EventCol).TrimStartAndEnd();
			if (Event == MonsterSlain) { Def.bMonsterSlain = true; }
			else if (Event.StartsWith(ChroniclePrefix))
			{
				EChronicleKind Kind;
				if (!XWData::FindEnumByName(Event.RightChop(FCString::Strlen(ChroniclePrefix)), &GetChronicleKindId, Kind)) { OutErrors.Add(T.Where(Row, TEXT("Event")) + TEXT(" unknown chronicle kind: ") + Event); continue; }
				Def.bChronicle = true;
				Def.ChronicleKind = (uint8)Kind;
				Def.Event = EWorldEventKind::Chronicle;
			}
			else if (!XWData::FindEnumByName(Event, &GetWorldEventKindId, Def.Event) || Def.Event == EWorldEventKind::Chronicle)
			{
				OutErrors.Add(T.Where(Row, TEXT("Event")) + TEXT(" unknown source (world event Id, Chronicle.<kind Id>, MonsterSlain): ") + Event);
				continue;
			}

			const FString Who = T.Get(Row, WhoCol).TrimStartAndEnd();
			if (Who == TEXT("Subject")) { Def.Who = EExperienceWho::Subject; }
			else if (Who == TEXT("Other")) { Def.Who = EExperienceWho::Other; }
			else if (Who == TEXT("CityPeople")) { Def.Who = EExperienceWho::CityPeople; }
			else { OutErrors.Add(T.Where(Row, TEXT("Who")) + TEXT(" must be Subject / Other / CityPeople: ") + Who); continue; }

			// 事件 Count 的比较：空 / =N / >=N / <=N / >N / <N
			const FString Count = T.Get(Row, CountCol).TrimStartAndEnd();
			if (!Count.IsEmpty())
			{
				static const TCHAR* Ops[] = { TEXT(">="), TEXT("<="), TEXT("="), TEXT(">"), TEXT("<") };
				for (const TCHAR* Op : Ops) { if (Count.StartsWith(Op)) { Def.CountOp = Op; break; } }
				const FString Number = Count.RightChop(Def.CountOp.Len()).TrimStartAndEnd();
				if (Def.CountOp.IsEmpty() || !Number.IsNumeric()) { OutErrors.Add(T.Where(Row, TEXT("Count")) + TEXT(" must be written like =2 or >=1: ") + Count); continue; }
				Def.CountValue = FCString::Atoi(*Number);
			}
			if (!XWData::ParseInt(T, Row, MergeCol, Def.MergeTurns, OutErrors)) { continue; }
			if (Def.MergeTurns < 0) { OutErrors.Add(T.Where(Row, TEXT("MergeTurns")) + TEXT(" must not be negative")); continue; }
			const FString ByOther = T.Get(Row, ByOtherCol).TrimStartAndEnd();
			if (ByOther == TEXT("Yes")) { Def.bMergeByOther = true; }
			else if (ByOther != TEXT("No")) { OutErrors.Add(T.Where(Row, TEXT("MergeByOther")) + TEXT(" must be Yes / No: ") + ByOther); continue; }
			Out.Add(MoveTemp(Def));
		}
		Table() = MoveTemp(Out);
		Loaded() = true;
	}

	void EnsureLoaded()
	{
		if (Loaded()) { return; }
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Experiences"), Errors);
	}

	FXWDataTableRegistrar GExperienceTable(TEXT("Experiences"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	bool CountMatches(const FExperienceDef& Def, int32 Count)
	{
		if (Def.CountOp.IsEmpty()) { return true; }
		if (Def.CountOp == TEXT("=")) { return Count == Def.CountValue; }
		if (Def.CountOp == TEXT(">=")) { return Count >= Def.CountValue; }
		if (Def.CountOp == TEXT("<=")) { return Count <= Def.CountValue; }
		if (Def.CountOp == TEXT(">")) { return Count > Def.CountValue; }
		return Count < Def.CountValue;
	}

	/** 按表给这件事相关的人记 */
	void Dispatch(FXWWorld& World, const FExperienceDef& Def, FPersonHandle Subject, FPersonHandle Other, FCityHandle City, FCivilizationHandle Civ)
	{
		switch (Def.Who)
		{
		case EExperienceWho::Subject:
			if (Subject.IsSet()) { Record(World, Subject, Def, Other, City, Civ); }
			break;
		case EExperienceWho::Other:
			if (Other.IsSet()) { Record(World, Other, Def, Subject, City, Civ); }
			break;
		case EExperienceWho::CityPeople:
			if (const FCity* C = World.GetCities().Find(City))
			{
				const TArray<FPersonHandle> Citizens = C->Citizens;   // 先拷：记账不改名单，但别依赖这一点
				for (FPersonHandle H : Citizens) { Record(World, H, Def, FPersonHandle(), City, Civ); }
			}
			break;
		}
	}
}

const TArray<FExperienceDef>& GetDefs()
{
	EnsureLoaded();
	return Table();
}

const FExperienceDef* FindById(FName Id)
{
	return GetDefs().FindByPredicate([Id](const FExperienceDef& D) { return D.Id == Id; });
}

const FExperienceDef* FindByName(const FString& Name)
{
	return GetDefs().FindByPredicate([&Name](const FExperienceDef& D) { return D.Name == Name; });
}

void OnEvent(FXWWorld& World, const FWorldEvent& Event)
{
	for (const FExperienceDef& Def : GetDefs())
	{
		if (Def.bMonsterSlain || Def.Event != Event.Kind) { continue; }
		if (Def.bChronicle && Def.ChronicleKind != Event.ChronicleKind) { continue; }
		if (!CountMatches(Def, Event.Count)) { continue; }
		Dispatch(World, Def, Event.Person, Event.Other, Event.City, Event.Civ);
	}
}

void OnMonsterSlain(FXWWorld& World, FPersonHandle Monster, FPersonHandle Killer)
{
	for (const FExperienceDef& Def : GetDefs())
	{
		if (Def.bMonsterSlain) { Dispatch(World, Def, Monster, Killer, FCityHandle(), FCivilizationHandle()); }
	}
}

void Record(FXWWorld& World, FPersonHandle PersonHandle, const FExperienceDef& Def, FPersonHandle Other, FCityHandle City, FCivilizationHandle Civ)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || Person->IsMonster()) { return; }   // 怪物不记
	FExperienceLog& Log = Person->Experiences;
	const int32 Turn = World.GetCurrentTurn();

	FExperienceTotal* Total = Log.Totals.FindByPredicate([&Def](const FExperienceTotal& T) { return T.Kind == Def.Id; });
	if (!Total) { Total = &Log.Totals.AddDefaulted_GetRef(); Total->Kind = Def.Id; }
	++Total->Count;

	// 短时间内反复发生的同一种事：并进最后一段
	for (int32 I = Log.Segments.Num() - 1; I >= 0; --I)
	{
		FExperienceSegment& Last = Log.Segments[I];
		if (Last.Kind != Def.Id) { continue; }
		if (Def.MergeTurns > 0 && Turn - Last.LastTurn <= Def.MergeTurns && (!Def.bMergeByOther || Last.Other == Other))
		{
			++Last.Count;
			Last.LastTurn = Turn;
			return;
		}
		break;
	}

	FExperienceSegment& Segment = Log.Segments.AddDefaulted_GetRef();
	Segment.Kind = Def.Id;
	Segment.FirstTurn = Turn;
	Segment.LastTurn = Turn;
	Segment.Count = 1;
	Segment.Other = Other;
	Segment.City = City;
	Segment.Civ = Civ;
	++Total->Segments;

	// 保险上限：这一种满了就丢最旧的，第一段永远留
	const int32 Max = FMath::Max(2, World.ExperienceParams.MaxSegmentsPerKind);
	int32 Kept = 0;
	int32 SecondOldest = INDEX_NONE;
	for (int32 I = 0; I < Log.Segments.Num(); ++I)
	{
		if (Log.Segments[I].Kind != Def.Id) { continue; }
		if (++Kept == 2) { SecondOldest = I; }
	}
	if (Kept > Max && SecondOldest != INDEX_NONE) { Log.Segments.RemoveAt(SecondOldest); }
}

void Describe(const FXWWorld& World, FPersonHandle PersonHandle, TArray<FString>& OutLines)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { OutLines.Add(TEXT("(no such person)")); return; }
	OutLines.Add(FString::Printf(TEXT("%s experiences: %d kinds"), *Person->Name, Person->Experiences.Totals.Num()));
	for (const FExperienceTotal& Total : Person->Experiences.Totals)
	{
		const FExperienceDef* Def = FindById(Total.Kind);
		OutLines.Add(FString::Printf(TEXT("  %s: %d times, %d segments"), Def ? *Def->Name : *Total.Kind.ToString(), Total.Count, Total.Segments));
		for (const FExperienceSegment& S : Person->Experiences.Segments)
		{
			if (S.Kind != Total.Kind) { continue; }
			const FPerson* Other = World.GetEntities().FindPerson(S.Other);
			const FCity* City = World.GetCities().Find(S.City);
			OutLines.Add(FString::Printf(TEXT("    turn %d%s x %d%s%s"), S.FirstTurn, S.LastTurn != S.FirstTurn ? *FString::Printf(TEXT(" ~ %d"), S.LastTurn) : TEXT(""), S.Count,
				Other ? *FString::Printf(TEXT(", other %s"), *Other->Name) : (S.Other.IsSet() ? TEXT(", other (gone)") : TEXT("")),
				City ? *FString::Printf(TEXT(", at %s"), *City->Name) : TEXT("")));
		}
	}
}

void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines)
{
	for (const FExperienceDef& Def : GetDefs())
	{
		int32 Count = 0, Segments = 0, People = 0, MaxSegments = 0;
		World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
		{
			const FExperienceTotal* T = P.Experiences.FindTotal(Def.Id);
			if (!T) { return; }
			Count += T->Count;
			Segments += T->Segments;
			++People;
			int32 Kept = 0;
			for (const FExperienceSegment& S : P.Experiences.Segments) { if (S.Kind == Def.Id) { ++Kept; } }
			MaxSegments = FMath::Max(MaxSegments, Kept);
		});
		OutLines.Add(FString::Printf(TEXT("experience %s: %d living people had it, %d times, %d segments (at most %d segments kept per person)"), *Def.Name, People, Count, Segments, MaxSegments));
	}
}

} // namespace XWExperience
