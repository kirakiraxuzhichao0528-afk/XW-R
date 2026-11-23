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
#include "Core/XWLog.h"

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
	// 时代没有自己的表：进入条件在序列表 OpensEra

	/** 跨表校验：序列表的 OpensEra 是时代 Id；古典、蒸汽各正好一阶打开，越往后的时代阶越高；众神时代没有阶开（看同时几位准神） */
	struct FEraOpensCheckRegistrar
	{
		FEraOpensCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("Sequences OpensEra"), [](TArray<FString>& OutErrors)
			{
				int32 Count[static_cast<int32>(EEra::Num)] = {};
				for (int32 R = 0; R < static_cast<int32>(ESequenceRank::Num); ++R)
				{
					const FName Id = GetSequenceOpensEra(static_cast<ESequenceRank>(R));
					if (Id.IsNone()) { continue; }
					int32 Found = INDEX_NONE;
					for (int32 E = 0; E < static_cast<int32>(EEra::Num); ++E) { if (Id == FName(GetEraId(static_cast<EEra>(E)))) { Found = E; } }
					if (Found <= 0) { OutErrors.Add(FString::Printf(TEXT("Sequences.csv %s OpensEra \"%s\" is not an era after Ancient"), GetSequenceRankId(static_cast<ESequenceRank>(R)), *Id.ToString())); continue; }
					++Count[Found];
				}
				ESequenceRank Last = ESequenceRank::Mortal;
				if (Count[static_cast<int32>(EEra::Gods)] != 0) { OutErrors.Add(TEXT("Sequences.csv: no rank opens the Gods era (it opens on live quasi-gods, Era.GodsQuasiCount)")); }
				for (int32 E = 1; E < static_cast<int32>(EEra::Gods); ++E)
				{
					if (Count[E] != 1) { OutErrors.Add(FString::Printf(TEXT("Sequences.csv: era %s must be opened by exactly one rank (OpensEra), got %d"), GetEraId(static_cast<EEra>(E)), Count[E])); continue; }
					const ESequenceRank Rank = GetEntryRank(static_cast<EEra>(E));
					if (Rank <= Last) { OutErrors.Add(FString::Printf(TEXT("Sequences.csv: the rank opening %s must be higher than the one opening the era before"), GetEraId(static_cast<EEra>(E)))); }
					Last = Rank;
				}
			});
		}
	} GEraOpensCheck;

	/**
	 * 有人晋升：升到的阶够哪几个时代，就把他记进那几个时代「已经升到的人」（累计，死了也算）；
	 * 下一个时代凑满 `Era.EntryCount` 个就进入，一次可以跨好几个，按顺序进；带进来的是凑满的那个人
	 */
	void EraOnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Promoted || !Event.Person.IsSet()) { return; }
		const ESequenceRank Rank = static_cast<ESequenceRank>(Event.Count);
		for (int32 E = static_cast<int32>(World.Era.Current) + 1; E < static_cast<int32>(EEra::Gods); ++E)
		{
			const ESequenceRank Need = GetEntryRank(static_cast<EEra>(E));
			if (Need == ESequenceRank::Num || Rank < Need) { continue; }
			World.Era.Reached[E].AddUnique(Event.Person);
		}
		const int32 Enough = FMath::Max(1, XWParams::Get<FEraParams>().EntryCount);
		for (int32 E = static_cast<int32>(World.Era.Current) + 1; E < static_cast<int32>(EEra::Gods); ++E)
		{
			if (World.Era.Reached[E].Num() < Enough) { break; }
			Enter(World, static_cast<EEra>(E), Event.Person);
		}
	}

	FXWEventListenerRegistrar GEraListener(&EraOnEvent, nullptr);
}

int32 CountLiveQuasiGods(const FXWWorld& World, TArray<FPersonHandle>* OutWho)
{
	int32 N = 0;
	World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
	{
		if (P.Rank != ESequenceRank::QuasiGod) { return; }   // 死了的人不在登记里
		if (P.bProtagonist && P.bSkillsSealed) { return; }   // 主角：禁制解开后算
		if (H == World.Adam && !World.AdamState.bFreed) { return; }   // 亚当：救出后算（读亚当的状态，不调亚当模块）
		++N;
		if (OutWho) { OutWho->Add(H); }
	});
	return N;
}

void TickGods(FXWWorld& World)
{
	if (World.Era.Current >= EEra::Gods) { return; }
	TArray<FPersonHandle> Who;
	if (CountLiveQuasiGods(World, &Who) < FMath::Max(1, XWParams::Get<FEraParams>().GodsQuasiCount)) { return; }
	World.Era.Reached[static_cast<int32>(EEra::Gods)] = Who;   // 布告的「带来众神时代的人」：这时活着的几位准神
	Enter(World, EEra::Gods, Who.Last());
}

EEra GetEra(const FXWWorld& World)
{
	return World.Era.Current;
}

ESequenceRank GetEntryRank(EEra Era)
{
	if (Era == EEra::Ancient || Era >= EEra::Num) { return ESequenceRank::Num; }
	if (Era == EEra::Gods) { return ESequenceRank::QuasiGod; }   // 众神时代看同时活着的准神，序列表不写 OpensEra
	const FName Id(GetEraId(Era));
	for (int32 R = 0; R < static_cast<int32>(ESequenceRank::Num); ++R)
	{
		if (GetSequenceOpensEra(static_cast<ESequenceRank>(R)) == Id) { return static_cast<ESequenceRank>(R); }
	}
	return ESequenceRank::Num;
}

bool Enter(FXWWorld& World, EEra Era, FPersonHandle By)
{
	if (Era <= World.Era.Current || Era >= EEra::Num) { return false; }
	const EEra Before = World.Era.Current;
	const FPerson* P = World.GetEntities().FindPerson(By);
	World.Era.Current = Era;
	World.Era.EnteredTurn[static_cast<int32>(Era)] = World.GetCurrentTurn();
	World.Era.EnteredBy[static_cast<int32>(Era)] = By;
	World.Era.EnteredByName[static_cast<int32>(Era)] = P ? P->Name : FString();
	UE_LOG(LogXWCore, Log, TEXT("[XW.Era] The world enters the %s era (by %s)"), GetEraId(Era), P ? *P->Name : TEXT("-"));

	FChronicleEntry Entry;   // 编年史：时代更替（全世界一条，写是谁的晋升带来的）
	Entry.Kind = EChronicleKind::EraChanged;
	Entry.Person = By;
	Entry.Civ = P ? P->Civilization : FCivilizationHandle();
	Entry.Count = static_cast<int32>(Era);
	Entry.Amount = static_cast<float>(static_cast<int32>(Before));
	Entry.OtherName = GetEraName(Era);   // 布告的标题用（剧情表 Notice.EraChanged 的 {Other}）
	XWChronicle::Note(World, MoveTemp(Entry));

	FWorldEvent E;   // 谁关心谁听（C1-14）
	E.Kind = EWorldEventKind::EraChanged;
	E.Person = By;
	E.Count = static_cast<int32>(Era);
	XWEvents::Note(World, MoveTemp(E));
	return true;
}

bool GetArrival(const FXWWorld& World, EEra Era, FEraArrival& Out)
{
	Out = FEraArrival();
	if (Era >= EEra::Num || Era > World.Era.Current) { return false; }
	Out.Era = Era;
	Out.Turn = World.Era.EnteredTurn[static_cast<int32>(Era)];
	Out.Rank = GetEntryRank(Era);
	if (static_cast<int32>(Era) + 1 < static_cast<int32>(EEra::Num)) { Out.NextRank = GetEntryRank(static_cast<EEra>(static_cast<int32>(Era) + 1)); }
	const int32 Enough = FMath::Max(1, XWParams::Get<FEraParams>().EntryCount);
	const TArray<FPersonHandle>& Reached = World.Era.Reached[static_cast<int32>(Era)];
	for (int32 I = 0; I < Reached.Num() && I < Enough; ++I)
	{
		const FPersonHandle H = Reached[I];
		FString Name;
		if (const FPerson* P = World.GetEntities().FindPerson(H)) { Name = P->Name; }
		else if (H == World.Era.EnteredBy[static_cast<int32>(Era)]) { Name = World.Era.EnteredByName[static_cast<int32>(Era)]; }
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
	const int32 Next = static_cast<int32>(World.Era.Current) + 1;
	if (Next >= static_cast<int32>(EEra::Num)) { return false; }
	OutNext = static_cast<EEra>(Next);
	if (OutNext == EEra::Gods)
	{
		OutNeed = FMath::Max(1, XWParams::Get<FEraParams>().GodsQuasiCount);
		OutHave = FMath::Min(CountLiveQuasiGods(World), OutNeed);
		return true;
	}
	OutNeed = FMath::Max(1, XWParams::Get<FEraParams>().EntryCount);
	OutHave = FMath::Min(World.Era.Reached[Next].Num(), OutNeed);
	return true;
}

} // namespace XWEra
