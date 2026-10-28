// Copyright Epic Games, Inc. All Rights Reserved.

// 角色档案（第一版落地 L8b-6；规则见 Dossier.h）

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
	const FDossierParams& AP() { return XWParams::Get<FDossierParams>(); }

	/** `DossierEvents.csv`：哪些世界事件进档案、多重要、两个人的事对方也记不记 */
	struct FDossierEventDef { float Importance = 0.0f; bool bBoth = false; };
	TMap<FName, FDossierEventDef>& Defs() { static TMap<FName, FDossierEventDef> M; return M; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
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
		Defs() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("DossierEvents"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const FDossierEventDef* FindDef(FName Kind)
	{
		if (!Loaded()) { TArray<FString> E; Load(E); XWData::LogErrors(TEXT("DossierEvents"), E); }
		return Defs().Find(Kind);
	}

	float Recency(const FXWWorld& World, const FDossierEntry& E) { return FMath::Pow(AP().RecencyDecay, (float)FMath::Max(0, World.GetCurrentTurn() - E.Turn)); }

	FString NameOf(const FXWWorld& World, FPersonHandle H) { const FPerson* P = World.GetEntities().FindPerson(H); return P ? P->Name : FString(); }

	/** 「和谁」「在哪座城」的尾巴（空的那一项不写） */
	FString Tail(const FXWWorld& World, FPersonHandle Other, FCityHandle CityHandle)
	{
		FString Out;
		const FString OtherName = NameOf(World, Other);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!OtherName.IsEmpty()) { Out += XWText::StrF(TEXT("Prompt.Dossier.With"), FFormatNamedArguments{ { TEXT("Other"), FText::FromString(OtherName) } }); }
		if (City) { Out += XWText::StrF(TEXT("Prompt.Dossier.At"), FFormatNamedArguments{ { TEXT("City"), FText::FromString(City->Name) } }); }
		return Out;
	}

	/** 一件世界事件的一句话（文字表 `Prompt.Dossier.<种类>`，对方那一边 `.Other`；Other = 另一个人） */
	FString EventText(const FXWWorld& World, const FWorldEvent& E, FPersonHandle Other, bool bOtherSide)
	{
		const FString Key = FString(TEXT("Prompt.Dossier.")) + GetWorldEventKindId(E.Kind) + (bOtherSide ? TEXT(".Other") : TEXT(""));
		return XWText::StrF(TEXT("Prompt.Dossier.Turn"), FFormatNamedArguments{ { TEXT("Turn"), XWText::Int(World.GetCurrentTurn()) } })
			+ XWText::StrF(*Key, FFormatNamedArguments{ { TEXT("Other"), FText::FromString(NameOf(World, Other)) } })
			+ Tail(World, FPersonHandle(), E.City);
	}

	void OnEvent(FXWWorld& World, const FWorldEvent& E)
	{
		const FName Kind(GetWorldEventKindId(E.Kind));
		const FDossierEventDef* Def = FindDef(Kind);
		if (!Def) { return; }
		if (World.GetEntities().FindPerson(E.Person)) { XWDossier::Add(World, E.Person, Kind, EventText(World, E, E.Other, false), Def->Importance); }
		if (Def->bBoth && World.GetEntities().FindPerson(E.Other)) { XWDossier::Add(World, E.Other, Kind, EventText(World, E, E.Person, true), Def->Importance); }
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr);

	float Cosine(const TArray<float>& A, const TArray<float>& B)
	{
		if (A.Num() == 0 || A.Num() != B.Num()) { return 0.0f; }
		double Dot = 0.0, NA = 0.0, NB = 0.0;
		for (int32 I = 0; I < A.Num(); ++I) { Dot += A[I] * B[I]; NA += A[I] * A[I]; NB += B[I] * B[I]; }
		return NA > 0.0 && NB > 0.0 ? (float)(Dot / FMath::Sqrt(NA * NB)) : 0.0f;
	}
}

namespace XWDossier
{

void Add(FXWWorld& World, FPersonHandle Person, FName Kind, const FString& Text, float Importance)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || Text.IsEmpty()) { return; }
	TArray<FDossierEntry>& List = World.Dossiers.ByPerson.FindOrAdd(Person);
	FDossierEntry& E = List.AddDefaulted_GetRef();
	E.Turn = World.GetCurrentTurn();
	E.Kind = Kind;
	E.Text = Text;
	E.Importance = FMath::Clamp(Importance, 0.0f, 1.0f);
	while (List.Num() > FMath::Max(1, AP().MaxEntries))   // 满了：丢 重要 × 最近 最低的（同分丢旧的）
	{
		int32 Worst = 0;
		float WorstScore = TNumericLimits<float>::Max();
		for (int32 I = 0; I < List.Num(); ++I)
		{
			const float S = List[I].Importance * Recency(World, List[I]);
			if (S < WorstScore) { WorstScore = S; Worst = I; }
		}
		List.RemoveAt(Worst);
	}
}

void OnExperience(FXWWorld& World, FPersonHandle Person, const FExperienceDef& Def, FPersonHandle Other, FCityHandle City)
{
	const FName Kind(*(FString(TEXT("Experience.")) + Def.Id.ToString()));
	const FDossierEventDef* D = FindDef(Kind);
	const FString Text = XWText::StrF(TEXT("Prompt.Dossier.Turn"), FFormatNamedArguments{ { TEXT("Turn"), XWText::Int(World.GetCurrentTurn()) } })
		+ XWText::StrF(TEXT("Prompt.Dossier.Experience"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(Def.Name) } })
		+ Tail(World, Other, City);
	Add(World, Person, Kind, Text, D ? D->Importance : AP().DefaultImportance);
}

void SetVector(FXWWorld& World, FPersonHandle Person, int32 Index, const FString& Text, const TArray<float>& Vector)
{
	TArray<FDossierEntry>* List = World.Dossiers.ByPerson.Find(Person);
	if (List && List->IsValidIndex(Index) && (*List)[Index].Text == Text) { (*List)[Index].Vector = Vector; }
}

void GetUnembedded(const FXWWorld& World, int32 Max, TArray<FPersonHandle>& OutPeople, TArray<int32>& OutIndices, TArray<FString>& OutTexts)
{
	TArray<FPersonHandle> People;
	World.Dossiers.ByPerson.GetKeys(People);
	People.Sort();
	for (FPersonHandle H : People)
	{
		const TArray<FDossierEntry>& List = World.Dossiers.ByPerson[H];
		for (int32 I = 0; I < List.Num() && OutTexts.Num() < Max; ++I)
		{
			if (List[I].Vector.Num() > 0) { continue; }
			OutPeople.Add(H);
			OutIndices.Add(I);
			OutTexts.Add(List[I].Text);
		}
	}
}

void Select(const FXWWorld& World, FPersonHandle Person, const TArray<float>& Query, TArray<const FDossierEntry*>& Out)
{
	Out.Reset();
	const TArray<FDossierEntry>* List = World.Dossiers.ByPerson.Find(Person);
	if (!List) { return; }
	TArray<TPair<float, const FDossierEntry*>> Scored;
	for (const FDossierEntry& E : *List)
	{
		const float S = AP().RelevanceWeight * Cosine(E.Vector, Query) + AP().ImportanceWeight * E.Importance + AP().RecencyWeight * Recency(World, E);
		Scored.Add({ S, &E });
	}
	Algo::StableSortBy(Scored, [](const TPair<float, const FDossierEntry*>& X) { return -X.Key; });
	for (int32 I = 0; I < FMath::Min(Scored.Num(), FMath::Max(1, AP().Shown)); ++I) { Out.Add(Scored[I].Value); }
}

FString ExportJson(const FXWWorld& World)
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TArray<FPersonHandle> People;
	World.Dossiers.ByPerson.GetKeys(People);
	People.Sort();
	for (FPersonHandle H : People)
	{
		TArray<TSharedPtr<FJsonValue>> Entries;
		for (const FDossierEntry& E : World.Dossiers.ByPerson[H])
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("turn"), E.Turn);
			O->SetStringField(TEXT("kind"), E.Kind.ToString());
			O->SetStringField(TEXT("text"), E.Text);
			O->SetNumberField(TEXT("importance"), E.Importance);
			O->SetBoolField(TEXT("embedded"), E.Vector.Num() > 0);
			Entries.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(FString::Printf(TEXT("%s#%d.%d"), *NameOf(World, H), H.Index, H.Generation), Entries);
	}
	FString Out;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Out));
	return Out;
}

} // namespace XWDossier
