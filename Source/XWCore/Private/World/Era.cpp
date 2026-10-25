// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Era.h"
#include "Core/XWParams.h"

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
		static const TArray<FString> Required = { TEXT("Era"), TEXT("AppeasementTierWeights"), TEXT("MonsterTierWeights") };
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
			ParseWeights(Row, TEXT("AppeasementTierWeights"), 6, R.AppeasementTierWeights);
			ParseWeights(Row, TEXT("MonsterTierWeights"), 3, R.MonsterTierWeights);
			if (OutErrors.Num() != Before) { continue; }
			if (Seen[(int32)R.Era]) { OutErrors.Add(T.Where(Row, TEXT("Era")) + TEXT(" duplicated")); continue; }
			Seen[(int32)R.Era] = true;
			Out[(int32)R.Era] = R;
		}
		for (int32 E = 0; E < (int32)EEra::Num; ++E)
		{
			if (!Seen[E]) { OutErrors.Add(FString(EraFile) + TEXT(": missing era ") + GetEraId((EEra)E)); }
		}
		EraRows() = MoveTemp(Out);
		EraLoaded() = true;
	}

	FXWDataTableRegistrar GEraTable(TEXT("Eras"), [](TArray<FString>& OutErrors) { EraLoad(OutErrors); });

	/** 跨表校验：序列表的 OpensEra 是时代 Id；远古以外每个时代正好一阶打开，越往后的时代阶越高（L2d） */
	struct FEraOpensCheckRegistrar
	{
		FEraOpensCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("Sequences OpensEra"), [](TArray<FString>& OutErrors)
			{
				int32 Count[(int32)EEra::Num] = {};
				for (int32 R = 0; R < (int32)ESequenceRank::Num; ++R)
				{
					const FName Id = GetSequenceOpensEra((ESequenceRank)R);
					if (Id.IsNone()) { continue; }
					int32 Found = INDEX_NONE;
					for (int32 E = 0; E < (int32)EEra::Num; ++E) { if (Id == FName(GetEraId((EEra)E))) { Found = E; } }
					if (Found <= 0) { OutErrors.Add(FString::Printf(TEXT("Sequences.csv %s OpensEra \"%s\" is not an era after Ancient"), GetSequenceRankId((ESequenceRank)R), *Id.ToString())); continue; }
					++Count[Found];
				}
				ESequenceRank Last = ESequenceRank::Mortal;
				for (int32 E = 1; E < (int32)EEra::Num; ++E)
				{
					if (Count[E] != 1) { OutErrors.Add(FString::Printf(TEXT("Sequences.csv: era %s must be opened by exactly one rank (OpensEra), got %d"), GetEraId((EEra)E), Count[E])); continue; }
					const ESequenceRank Rank = GetEntryRank((EEra)E);
					if (Rank <= Last) { OutErrors.Add(FString::Printf(TEXT("Sequences.csv: the rank opening %s must be higher than the one opening the era before"), GetEraId((EEra)E))); }
					Last = Rank;
				}
			});
		}
	} GEraOpensCheck;

	/**
	 * 有人晋升（第一版落地 L2d，用户定）：升到的阶够哪几个时代，就把他记进那几个时代「已经升到的人」（累计，死了也算）；
	 * 下一个时代凑满 `Era.EntryCount` 个就进入，一次可以跨好几个，按顺序进；带进来的是凑满的那个人
	 */
	void EraOnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Promoted || !Event.Person.IsSet()) { return; }
		const ESequenceRank Rank = (ESequenceRank)Event.Count;
		for (int32 E = (int32)World.Era.Current + 1; E < (int32)EEra::Num; ++E)
		{
			const ESequenceRank Need = GetEntryRank((EEra)E);
			if (Need == ESequenceRank::Num || Rank < Need) { continue; }
			World.Era.Reached[E].AddUnique(Event.Person);
		}
		const int32 Enough = FMath::Max(1, XWParams::Get<FEraParams>().EntryCount);
		for (int32 E = (int32)World.Era.Current + 1; E < (int32)EEra::Num; ++E)
		{
			if (World.Era.Reached[E].Num() < Enough) { break; }
			Enter(World, (EEra)E, Event.Person);
		}
	}

	FXWEventListenerRegistrar GEraListener(&EraOnEvent, nullptr);
}

EEra GetEra(const FXWWorld& World)
{
	return World.Era.Current;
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

ESequenceRank GetEntryRank(EEra Era)
{
	if (Era == EEra::Ancient || Era >= EEra::Num) { return ESequenceRank::Num; }
	const FName Id(GetEraId(Era));
	for (int32 R = 0; R < (int32)ESequenceRank::Num; ++R)
	{
		if (GetSequenceOpensEra((ESequenceRank)R) == Id) { return (ESequenceRank)R; }
	}
	return ESequenceRank::Num;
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
	Entry.OtherName = GetEraName(Era);   // 布告的标题用（剧情表 Notice.EraChanged 的 {Other}，L9b）
	XWChronicle::Note(World, MoveTemp(Entry));

	FWorldEvent E;   // 谁关心谁听（亚当之子……，C1-14）
	E.Kind = EWorldEventKind::EraChanged;
	E.Person = By;
	E.Count = (int32)Era;
	XWEvents::Note(World, MoveTemp(E));
	return true;
}

bool GetArrival(const FXWWorld& World, EEra Era, FEraArrival& Out)
{
	Out = FEraArrival();
	if (Era >= EEra::Num || Era > World.Era.Current) { return false; }
	Out.Era = Era;
	Out.Turn = World.Era.EnteredTurn[(int32)Era];
	Out.Rank = GetEntryRank(Era);
	if ((int32)Era + 1 < (int32)EEra::Num) { Out.NextRank = GetEntryRank((EEra)((int32)Era + 1)); }
	const int32 Enough = FMath::Max(1, XWParams::Get<FEraParams>().EntryCount);
	const TArray<FPersonHandle>& Reached = World.Era.Reached[(int32)Era];
	for (int32 I = 0; I < Reached.Num() && I < Enough; ++I)
	{
		const FPersonHandle H = Reached[I];
		FString Name;
		if (const FPerson* P = World.GetEntities().FindPerson(H)) { Name = P->Name; }
		else if (H == World.Era.EnteredBy[(int32)Era]) { Name = World.Era.EnteredByName[(int32)Era]; }
		else   // 人不在了：从编年史「晋升」里找当时记下的名字
		{
			for (const FChronicleEntry& E : World.GetChronicle().GetEntries()) { if (E.Kind == EChronicleKind::Promoted && E.Person == H) { Name = E.SubjectName; } }
		}
		if (!Name.IsEmpty()) { Out.Heralds.Add(Name); }
	}
	return true;
}

bool GetNextProgress(const FXWWorld& World, EEra& OutNext, int32& OutHave, int32& OutNeed)
{
	const int32 Next = (int32)World.Era.Current + 1;
	if (Next >= (int32)EEra::Num) { return false; }
	OutNext = (EEra)Next;
	OutNeed = FMath::Max(1, XWParams::Get<FEraParams>().EntryCount);
	OutHave = FMath::Min(World.Era.Reached[Next].Num(), OutNeed);
	return true;
}

} // namespace XWEra
