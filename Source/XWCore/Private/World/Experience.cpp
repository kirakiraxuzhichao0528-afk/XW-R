// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Experience.h"
#include "World/Aging.h"
#include "Entity/SequenceTable.h"
#include "World/Network.h"
#include "World/Chronicle.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "World/Dossier.h"

namespace XWExperience
{
namespace
{
	/** 经历的种类写在人际事件表里（N18，第一版落地 L8a）：Kind 是 `Experience.<Id>` 的行 */
	const TCHAR* DefFile = TEXT("RelationEvents.csv");
	const TCHAR* KindPrefix = TEXT("Experience.");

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

	/** 种类按表里第一次出现的先后；同一种出现在几行（几件事都记它）时合并回合取第一行的 */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("MergeTurns") };
		FXWCsvTable T;
		TArray<FExperienceDef> Out;
		if (!XWData::LoadCsv(DefFile, Required, T, OutErrors)) { Table().Reset(); Loaded() = true; return; }
		const int32 KindCol = T.FindColumn(TEXT("Kind")), MergeCol = T.FindColumn(TEXT("MergeTurns"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Kind = T.Get(Row, KindCol).TrimStartAndEnd();
			if (!Kind.StartsWith(KindPrefix)) { continue; }
			FExperienceDef Def;
			Def.Id = FName(*Kind.RightChop(FCString::Strlen(KindPrefix)));
			if (Def.Id.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" needs an experience Id after Experience.")); continue; }
			if (Out.ContainsByPredicate([&Def](const FExperienceDef& X) { return X.Id == Def.Id; })) { continue; }
			Def.Name = XWData::Text(TEXT("Experiences"), Def.Id.ToString(), TEXT("Name"), &OutErrors);
			if (!T.Get(Row, MergeCol).TrimStartAndEnd().IsEmpty() && !XWData::ParseInt(T, Row, MergeCol, Def.MergeTurns, OutErrors)) { continue; }
			if (Def.MergeTurns < 0) { OutErrors.Add(T.Where(Row, TEXT("MergeTurns")) + TEXT(" must not be negative")); continue; }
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
	FXWTextRefreshRegistrar GExperienceText([]() { for (FExperienceDef& D : Table()) { D.Name = XWData::Text(TEXT("Experiences"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）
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
		if (Def.MergeTurns > 0 && Turn - Last.LastTurn <= Def.MergeTurns)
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
	XWDossier::OnExperience(World, PersonHandle, Def, Other, City);   // 新的一段也进角色档案（L8b-6）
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

bool IsNotable(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster()) { return false; }
	if (P->Rank >= ESequenceRank::Bishop) { return true; }
	if (P->Civilization.IsSet() && XWGovernor::GetMonarch(World, P->Civilization) == Person) { return true; }
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))   // 职守类身份：城主、官职（都记在关系网络里，不调官职模块）
	{
		for (const FRelationTie& Tie : Book->Ties)
		{
			for (const FName& Label : Tie.Labels)
			{
				const FRelationKindDef* Def = XWNetwork::FindKind(Label);
				if (Def && Def->Module == ERelationModule::Office) { return true; }
				if (Label.ToString().StartsWith(TEXT("Office."))) { return true; }   // 圣职（`Office.*` 的模块是 Organization、组 Office；用户 11-18 第 121 问甲：有圣职的神官死后也留故人档案）
			}
		}
	}
	for (const FChronicleEntry& E : World.GetChronicle().GetEntries()) { if (E.Person == Person) { return true; } }
	return false;
}

void OnDying(FXWWorld& World, FPersonHandle Person, FName Cause)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !IsNotable(World, Person)) { return; }
	FDeceasedRecord& R = World.Deceased.FindOrAdd(Person);
	R.Name = P->Name;
	R.Rank = (uint8)P->Rank;
	R.Civ = P->Civilization;
	R.BornTurn = World.GetCurrentTurn() - P->Age * FMath::Max(1, World.AgingParams.TurnsPerYear);
	R.DiedTurn = World.GetCurrentTurn();
	R.Cause = Cause;
	R.Life = P->Experiences;
}

const FDeceasedRecord* FindDeceased(const FXWWorld& World, FPersonHandle Person)
{
	return World.Deceased.Find(Person);
}

} // namespace XWExperience
