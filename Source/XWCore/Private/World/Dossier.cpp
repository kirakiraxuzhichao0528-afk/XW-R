// Copyright Epic Games, Inc. All Rights Reserved.

// 角色档案（规则见 Dossier.h）

#include "World/Dossier.h"

#include "Algo/StableSort.h"
#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Dom/JsonObject.h"
#include "Entity/EntityRegistry.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "World/Experience.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	const FDossierParams& DossierParams() { return XWParams::Get<FDossierParams>(); }

	/** `DossierEvents.csv`：哪些世界事件进档案、多重要、两个人的事对方也记不记 */
	struct FDossierEventDef { float Importance = 0.0f; bool bBoth = false; };
	TMap<FName, FDossierEventDef>& DossierDefs() { static TMap<FName, FDossierEventDef> M; return M; }
	bool& DossierLoaded() { static bool b = false; return b; }

	void LoadDossierEvents(TArray<FString>& OutErrors)
	{
		TMap<FName, FDossierEventDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("DossierEvents.csv"), { TEXT("Kind"), TEXT("Importance"), TEXT("Both") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FDossierEventDef D;
				XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Importance")), D.Importance, OutErrors);
				D.bBoth = T.Get(Row, T.FindColumn(TEXT("Both"))) == TEXT("Yes");
				Out.Add(FName(T.Get(Row, T.FindColumn(TEXT("Kind")))), D);
			}
		}
		DossierDefs() = MoveTemp(Out);
		DossierLoaded() = true;
	}

	FXWDataTableRegistrar GDossierTable(TEXT("DossierEvents"), [](TArray<FString>& OutErrors) { LoadDossierEvents(OutErrors); });

	const FDossierEventDef* FindDossierDef(FName Kind)
	{
		if (!DossierLoaded()) { TArray<FString> E; LoadDossierEvents(E); XWData::LogErrors(TEXT("DossierEvents"), E); }
		return DossierDefs().Find(Kind);
	}

	float DossierRecency(const FXWWorld& World, const FDossierEntry& E) { return FMath::Pow(DossierParams().RecencyDecay, static_cast<float>(FMath::Max(0, World.GetCurrentTurn() - E.Turn))); }

	FString DossierNameOf(const FXWWorld& World, FPersonHandle H) { const FPerson* P = World.GetEntities().FindPerson(H); return P ? P->Name : FString(); }
	FString DossierCityOf(const FXWWorld& World, FCityHandle H) { const FCity* C = World.GetCities().Find(H); return C ? C->Name : FString(); }

	const FString ExperiencePrefix(TEXT("Experience."));

	void OnDossierEvent(FXWWorld& World, const FWorldEvent& E)
	{
		const FName Kind(GetWorldEventKindId(E.Kind));
		const FDossierEventDef* Def = FindDossierDef(Kind);
		if (!Def) { return; }
		const FString City = DossierCityOf(World, E.City);
		if (World.GetEntities().FindPerson(E.Person)) { XWDossier::Add(World, E.Person, Kind, false, DossierNameOf(World, E.Other), City, Def->Importance); }
		if (Def->bBoth && World.GetEntities().FindPerson(E.Other)) { XWDossier::Add(World, E.Other, Kind, true, DossierNameOf(World, E.Person), City, Def->Importance); }
	}

	FXWEventListenerRegistrar GDossierListen(&OnDossierEvent, nullptr);

}

namespace XWDossier
{

void Add(FXWWorld& World, FPersonHandle Person, FName Kind, bool bOtherSide, const FString& Other, const FString& City, float Importance)
{
	FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || Kind.IsNone()) { return; }
	TArray<FDossierEntry>& List = P->Experiences.Notes;   // 一生记录
	FDossierEntry& E = List.AddDefaulted_GetRef();
	E.Turn = World.GetCurrentTurn();
	E.Kind = Kind;
	E.bOtherSide = bOtherSide;
	E.Other = Other;
	E.City = City;
	E.Importance = FMath::Clamp(Importance, 0.0f, 1.0f);
	while (List.Num() > FMath::Max(1, DossierParams().MaxEntries))   // 满了：丢 重要 × 最近 最低的（同分丢旧的）
	{
		int32 Worst = 0;
		float WorstScore = TNumericLimits<float>::Max();
		for (int32 I = 0; I < List.Num(); ++I)
		{
			const float S = List[I].Importance * DossierRecency(World, List[I]);
			if (S < WorstScore) { WorstScore = S; Worst = I; }
		}
		List.RemoveAt(Worst);
	}
}

void OnExperience(FXWWorld& World, FPersonHandle Person, const FExperienceDef& Def, FPersonHandle Other, FCityHandle City)
{
	const FName Kind(*(ExperiencePrefix + Def.Id.ToString()));
	const FDossierEventDef* D = FindDossierDef(Kind);
	Add(World, Person, Kind, false, DossierNameOf(World, Other), DossierCityOf(World, City), D ? D->Importance : DossierParams().DefaultImportance);
}

FString Describe(const FDossierEntry& Entry, EUse Use)
{
	const FString Culture = Use == EUse::Prompt ? FString(XWText::SourceLanguage) : XWText::GetLanguage();
	const FText Other = FText::FromString(Entry.Other);
	FString Out = Use == EUse::Prompt ? XWText::StrFIn(Culture, TEXT("Dossier.Turn"), FFormatNamedArguments{ { TEXT("Turn"), XWText::Int(Entry.Turn) } }) : FString();
	const FString Kind = Entry.Kind.ToString();
	if (Kind.StartsWith(ExperiencePrefix))   // 经历：经历名 +（和谁）
	{
		const FString NameKey = TEXT("Experiences.") + Kind.RightChop(ExperiencePrefix.Len()) + TEXT(".Name");
		Out += XWText::StrFIn(Culture, TEXT("Dossier.Experience"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(XWText::StrIn(Culture, *NameKey)) } });
		if (!Entry.Other.IsEmpty()) { Out += XWText::StrFIn(Culture, TEXT("Dossier.With"), FFormatNamedArguments{ { TEXT("Other"), Other } }); }
	}
	else   // 世界事件：对方名字在句子里
	{
		const FString Key = TEXT("Dossier.") + Kind + (Entry.bOtherSide ? TEXT(".Other") : TEXT(""));
		Out += XWText::StrFIn(Culture, *Key, FFormatNamedArguments{ { TEXT("Other"), Other } });
	}
	if (!Entry.City.IsEmpty()) { Out += XWText::StrFIn(Culture, TEXT("Dossier.At"), FFormatNamedArguments{ { TEXT("City"), FText::FromString(Entry.City) } }); }
	return Out;
}

void Select(const FXWWorld& World, FPersonHandle Person, TArray<const FDossierEntry*>& Out)
{
	Out.Reset();
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const TArray<FDossierEntry>* List = P ? &P->Experiences.Notes : nullptr;
	if (!List) { return; }
	TArray<TPair<float, const FDossierEntry*>> Scored;
	for (const FDossierEntry& E : *List)
	{
		const float S = DossierParams().ImportanceWeight * E.Importance + DossierParams().RecencyWeight * DossierRecency(World, E);
		Scored.Add({ S, &E });
	}
	Algo::StableSortBy(Scored, [](const TPair<float, const FDossierEntry*>& X) { return -X.Key; });
	for (int32 I = 0; I < FMath::Min(Scored.Num(), FMath::Max(1, DossierParams().Shown)); ++I) { Out.Add(Scored[I].Value); }
}

FString ExportJson(const FXWWorld& World)
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->Experiences.Notes.Num() == 0) { continue; }
		TArray<TSharedPtr<FJsonValue>> Entries;
		for (const FDossierEntry& E : P->Experiences.Notes)
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("turn"), E.Turn);
			O->SetStringField(TEXT("kind"), E.Kind.ToString());
			O->SetStringField(TEXT("text"), Describe(E, EUse::Prompt));
			O->SetNumberField(TEXT("importance"), E.Importance);
			Entries.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(FString::Printf(TEXT("%s#%d.%d"), *DossierNameOf(World, H), H.Index, H.Generation), Entries);
	}
	FString Out;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Out));
	return Out;
}

} // namespace XWDossier
