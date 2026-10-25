// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Gaze.h"
#include "World/Church.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Chronicle.h"
#include "World/DivinityFlow.h"
#include "World/Interests.h"
#include "World/Kin.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Serenity.h"
#include "World/SkillEffects.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWGaze
{

namespace
{
	const TCHAR* GazeKind = TEXT("Gaze");
	const TCHAR* GazedKind = TEXT("Gazed");
	const TCHAR* DesireKind = TEXT("Desire");

	const FGazeParams& GazeParams() { return XWParams::Get<FGazeParams>(); }

	// ------------------------------------------------------------------
	// 读法：状态类每回合读一次，事件类只在事发时加
	// ------------------------------------------------------------------

	const FName StateReadings[] = { TEXT("Pain"), TEXT("Despair"), TEXT("Rage"), TEXT("Obsession"), TEXT("Dread"), TEXT("Worship"), TEXT("Madness"), TEXT("Lust"), TEXT("Transgression") };
	const FName EventReadings[] = { TEXT("Slaughter"), TEXT("Abandon"), TEXT("Destruction") };

	bool IsKnownReading(FName Reading)
	{
		for (FName R : StateReadings) { if (R == Reading) { return true; } }
		for (FName R : EventReadings) { if (R == Reading) { return true; } }
		return false;
	}

	// ------------------------------------------------------------------
	// 神爱什么：`GodInterests.csv`（Pathway, Interest, Weight）
	// ------------------------------------------------------------------

	struct FGodInterestRow
	{
		FName Pathway;
		int32 Interest = INDEX_NONE;
		float Weight = 0.0f;
	};

	TArray<FGodInterestRow>& GodInterestRows() { static TArray<FGodInterestRow> Rows; return Rows; }
	bool& GodInterestLoaded() { static bool b = false; return b; }

	void GodInterestLoad(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Pathway"), TEXT("Interest"), TEXT("Weight") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("GodInterests.csv"), Required, T, OutErrors);
		TArray<FGodInterestRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FGodInterestRow R;
			R.Pathway = XWData::ParseIdCell(T, Row, TEXT("Pathway"));
			if (R.Pathway.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" needs a pathway Id")); continue; }
			const FString InterestId = T.Get(Row, T.FindColumn(TEXT("Interest"))).TrimStartAndEnd();
			R.Interest = XWInterests::Find(FName(*InterestId));
			const FInterestDef* Def = XWInterests::Get(R.Interest);
			if (!Def) { OutErrors.Add(T.Where(Row, TEXT("Interest")) + TEXT(" not in Interests.csv: ") + InterestId); continue; }
			if (Def->Category != EInterestCategory::PrimalDesire) { OutErrors.Add(T.Where(Row, TEXT("Interest")) + TEXT(" gods love primal desires only: ") + InterestId); continue; }
			if (!IsKnownReading(Def->Reading)) { OutErrors.Add(T.Where(Row, TEXT("Interest")) + TEXT(" has no known Reading: ") + Def->Reading.ToString()); continue; }
			if (!XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Weight")), R.Weight, OutErrors)) { continue; }
			if (R.Weight <= 0.0f || R.Weight > 1.0f) { OutErrors.Add(T.Where(Row, TEXT("Weight")) + TEXT(" must be in (0, 1]")); continue; }
			if (Out.ContainsByPredicate([&R](const FGodInterestRow& X) { return X.Pathway == R.Pathway && X.Interest == R.Interest; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate pathway + interest")); continue; }
			Out.Add(R);
		}
		GodInterestRows() = MoveTemp(Out);
		GodInterestLoaded() = true;
	}

	FXWDataTableRegistrar GGodInterestTable(TEXT("GodInterests"), [](TArray<FString>& OutErrors) { GodInterestLoad(OutErrors); });

	const TArray<FGodInterestRow>& GetGodInterestRows()
	{
		if (!GodInterestLoaded())   // 没经过统一读表（测试）时第一次用自己读
		{
			TArray<FString> Errors;
			GodInterestLoad(Errors);
			XWData::LogErrors(TEXT("GodInterests"), Errors);
		}
		return GodInterestRows();
	}

	// ------------------------------------------------------------------
	// 恩赐：`GazeBoons.csv`（Pathway, Boon, Mark；效果写在 SkillEffects.json 的 Boon.*，3c-2b）
	// ------------------------------------------------------------------

	struct FGazeBoonRow
	{
		FName Pathway;
		FName Boon;
		FName Mark;
	};

	TArray<FGazeBoonRow>& BoonRows() { static TArray<FGazeBoonRow> Rows; return Rows; }
	bool& BoonLoaded() { static bool b = false; return b; }

	void BoonLoad(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Pathway"), TEXT("Boon"), TEXT("Mark") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("GazeBoons.csv"), Required, T, OutErrors);
		TArray<FGazeBoonRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FGazeBoonRow R;
			R.Pathway = XWData::ParseIdCell(T, Row, TEXT("Pathway"));
			R.Boon = XWData::ParseIdCell(T, Row, TEXT("Boon"));
			R.Mark = XWData::ParseIdCell(T, Row, TEXT("Mark"));
			if (R.Pathway.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" needs a pathway Id")); continue; }
			bool bBad = false;
			for (FName Id : { R.Boon, R.Mark })
			{
				if (Id.IsNone()) { continue; }
				if (!XWSkillEffects::IsBoonId(Id)) { OutErrors.Add(T.Where(Row) + TEXT(" boon Ids start with Boon.: ") + Id.ToString()); bBad = true; }
				else if (!XWSkillEffects::Find(Id)) { OutErrors.Add(T.Where(Row) + TEXT(" not in SkillEffects.json: ") + Id.ToString()); bBad = true; }
			}
			if (bBad) { continue; }
			if (Out.ContainsByPredicate([&R](const FGazeBoonRow& X) { return X.Pathway == R.Pathway; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate pathway")); continue; }
			Out.Add(R);
		}
		BoonRows() = MoveTemp(Out);
		BoonLoaded() = true;
	}

	FXWDataTableRegistrar GBoonTable(TEXT("GazeBoons"), [](TArray<FString>& OutErrors) { BoonLoad(OutErrors); });

	const FGazeBoonRow* FindBoonRow(FName Pathway)
	{
		if (!BoonLoaded())
		{
			TArray<FString> Errors;
			BoonLoad(Errors);
			XWData::LogErrors(TEXT("GazeBoons"), Errors);
		}
		return BoonRows().FindByPredicate([Pathway](const FGazeBoonRow& R) { return R.Pathway == Pathway; });
	}

	/** 一个人现在该有哪些恩赐（按神的句柄序，确定） */
	void ComputeBoons(const FXWWorld& World, FPersonHandle Person, TArray<FName>& Out)
	{
		Out.Reset();
		const FGazeParams& Params = GazeParams();
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		for (FGodHandle G : Gods)
		{
			const FGod* God = World.GetGods().Find(G);
			if (!God || !God->IsAlive()) { continue; }
			const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(G), FNetNode::Of(Person));
			if (!Tie || !Tie->HasLabel(GazedKind)) { continue; }
			const FGazeBoonRow* Row = FindBoonRow(God->Pathway);
			if (!Row) { continue; }
			const float V = Tie->Get(GazeKind);
			if (V >= Params.BoonLine && !Row->Boon.IsNone()) { Out.Add(Row->Boon); }
			if (V >= Params.Line && !Row->Mark.IsNone()) { Out.Add(Row->Mark); }
		}
	}

	void RefreshBoonsFor(FXWWorld& World, FPersonHandle Person)
	{
		FPerson* P = World.GetEntities().FindPerson(Person);
		if (!P) { return; }
		ComputeBoons(World, Person, P->Boons);
	}

	/** 一位神爱的一种欲望（从关系网络读出来的） */
	struct FGodDesire
	{
		int32 Interest = INDEX_NONE;
		FName Reading;
		float Weight = 0.0f;   // 0~1
	};

	struct FGodDesires
	{
		FGodHandle God;
		TArray<FGodDesire> Desires;
	};

	/** 神所爱写进关系网络：没写过的（值为 0）按表写，已经有的不动（以后会被事件改） */
	void SeedDesires(FXWWorld& World)
	{
		const TArray<FGodInterestRow>& Rows = GetGodInterestRows();
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		for (FGodHandle G : Gods)
		{
			const FGod* God = World.GetGods().Find(G);
			if (!God || !God->IsAlive()) { continue; }
			for (const FGodInterestRow& R : Rows)
			{
				if (R.Pathway != God->Pathway) { continue; }
				const FNetNode Interest = FNetNode::OfInterest(R.Interest);
				if (XWNetwork::Get(World, FNetNode::Of(G), DesireKind, Interest) > 0.0f) { continue; }
				XWNetwork::SetValue(World, FNetNode::Of(G), DesireKind, Interest, R.Weight * 100.0f, TEXT("Nature"));
			}
		}
	}

	/** 活着的神各爱什么（读关系网络「神 → 兴趣」） */
	void CollectDesires(const FXWWorld& World, TArray<FGodDesires>& Out)
	{
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		for (FGodHandle G : Gods)
		{
			const FGod* God = World.GetGods().Find(G);
			const FRelationBook* Book = God && God->IsAlive() ? XWNetwork::FindBook(World, FNetNode::Of(G)) : nullptr;
			if (!Book) { continue; }
			FGodDesires Entry;
			Entry.God = G;
			for (const FRelationTie& Tie : Book->Ties)
			{
				const FInterestDef* Def = Tie.Target.Kind == ENetNodeKind::Interest ? XWInterests::Get(Tie.Target.AsInterest()) : nullptr;
				const float V = Def ? Tie.Get(DesireKind) : 0.0f;
				if (V <= 0.0f) { continue; }
				FGodDesire D;
				D.Interest = Tie.Target.AsInterest();
				D.Reading = Def->Reading;
				D.Weight = V / 100.0f;
				Entry.Desires.Add(D);
			}
			if (Entry.Desires.Num() > 0) { Out.Add(MoveTemp(Entry)); }
		}
	}

	/** 别人对他的畏惧、敬重与怀念（一遍扫完所有人的关系簿；恐惧 → Dread，敬重 + 怀念的一半 → Worship） */
	struct FTowardSums
	{
		float Fear = 0.0f;
		float Esteem = 0.0f;
	};

	/** 被膜拜分内外（3c-2b）：同一个文明的人的敬重与怀念按 WorshipInside 算，外国人算满 */
	float EsteemShare(const FXWWorld& World, const FPerson& From, FPersonHandle Target)
	{
		const FPerson* T = World.GetEntities().FindPerson(Target);
		const bool bInside = T && From.Civilization.IsSet() && From.Civilization == T->Civilization;
		return bInside ? GazeParams().WorshipInside : 1.0f;
	}

	void SumToward(const FXWWorld& World, TMap<FPersonHandle, FTowardSums>& Out)
	{
		World.GetEntities().ForEachPerson([&World, &Out](FPersonHandle H, const FPerson& P)
		{
			if (P.IsMonster()) { return; }
			const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
			if (!Book) { return; }
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind != ENetNodeKind::Person) { continue; }
				const float Fear = Tie.Get(TEXT("Fear"));
				const float Esteem = 0.5f * (Tie.Get(TEXT("Respect")) + Tie.Get(TEXT("Remembrance"))) * EsteemShare(World, P, Tie.Target.AsPerson());
				if (Fear <= 0.0f && Esteem <= 0.0f) { continue; }
				FTowardSums& S = Out.FindOrAdd(Tie.Target.AsPerson());
				S.Fear += Fear;
				S.Esteem += Esteem;
			}
		});
	}

	float CrowdReading(float Sum) { return FMath::Clamp(Sum / FMath::Max(GazeParams().CrowdDivisor, 1.0f), 0.0f, 100.0f); }

	/** 状态类读数（Toward = 别人对他的合计；没有就按需现扫） */
	float ReadState(const FXWWorld& World, FPersonHandle Person, const FPerson& P, FName Reading, const FTowardSums* Toward)
	{
		const FGazeParams& Params = GazeParams();
		const FNetNode Me = FNetNode::Of(Person);
		const FNetNode Self = FNetNode::MakeSelf();
		if (Reading == TEXT("Pain")) { return XWNetwork::Get(World, Me, TEXT("Grief"), Self); }
		if (Reading == TEXT("Despair")) { return XWNetwork::Get(World, Me, TEXT("Despair"), Self); }
		if (Reading == TEXT("Rage")) { return XWNetwork::Get(World, Me, TEXT("Anger"), Self); }
		if (Reading == TEXT("Obsession") || Reading == TEXT("Lust"))   // 他心里最深的那份仇恨 / 爱慕（爱慕的是配偶按 LustInside 算，3c-2b）
		{
			const bool bLust = Reading == TEXT("Lust");
			const FName Kind = bLust ? FName(TEXT("Love")) : FName(TEXT("Hatred"));
			const FNetNode Spouse = bLust ? FNetNode::Of(XWKin::GetSpouse(World, Person)) : FNetNode();
			float Best = 0.0f;
			if (const FRelationBook* Book = XWNetwork::FindBook(World, Me))
			{
				for (const FRelationTie& Tie : Book->Ties)
				{
					const float Share = bLust && Spouse.IsSet() && Tie.Target == Spouse ? Params.LustInside : 1.0f;
					Best = FMath::Max(Best, Tie.Get(Kind) * Share);
				}
			}
			return Best;
		}
		if (Reading == TEXT("Dread") || Reading == TEXT("Worship"))
		{
			FTowardSums Local;
			if (!Toward)
			{
				TArray<FNetNode> Subjects;
				XWNetwork::GetSubjects(World, Subjects);
				for (const FNetNode& S : Subjects)
				{
					const FPerson* From = S.Kind == ENetNodeKind::Person ? World.GetEntities().FindPerson(S.AsPerson()) : nullptr;
					if (!From) { continue; }
					Local.Fear += XWNetwork::Get(World, S, TEXT("Fear"), Me);
					Local.Esteem += 0.5f * (XWNetwork::Get(World, S, TEXT("Respect"), Me) + XWNetwork::Get(World, S, TEXT("Remembrance"), Me)) * EsteemShare(World, *From, Person);
				}
				Toward = &Local;
			}
			return CrowdReading(Reading == TEXT("Dread") ? Toward->Fear : Toward->Esteem);
		}
		if (Reading == TEXT("Madness"))
		{
			const float Below = Params.MadnessMoraleBelow;
			const float Morale = XWSerenity::GetPersonMorale(World, Person);
			return Below > 0.0f && Morale < Below ? FMath::Clamp((Below - Morale) / Below * 100.0f, 0.0f, 100.0f) : 0.0f;
		}
		if (Reading == TEXT("Transgression"))   // 身在别国的领土上
		{
			if (!P.IsOnMap() || !P.Civilization.IsSet()) { return 0.0f; }
			const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(P.TileIndex));
			return Owner && Owner->Civilization.IsSet() && Owner->Civilization != P.Civilization ? Params.Transgression : 0.0f;
		}
		return 0.0f;
	}

	/** 到线了就注视：打上「被注视」（事由 = 欲望 Id）、发世界事件、记编年史 */
	void CheckLine(FXWWorld& World, FGodHandle God, FPersonHandle Person, int32 Interest)
	{
		const FNetNode G = FNetNode::Of(God);
		const FNetNode Me = FNetNode::Of(Person);
		if (XWNetwork::Get(World, G, GazeKind, Me) < GazeParams().Line || XWNetwork::HasLabel(World, G, GazedKind, Me)) { return; }
		const FInterestDef* Def = XWInterests::Get(Interest);
		const FName Id = Def ? Def->Id : NAME_None;
		if (!XWNetwork::SetLabel(World, G, GazedKind, Me, true, Id)) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Person);
		const FGod* GodData = World.GetGods().Find(God);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s gazes upon %s (%s)"), GodData ? *GodData->Name : TEXT("?"), P ? *P->Name : TEXT("?"), *Id.ToString());
		XWStances::AddFaith(World, Person, God, GazeParams().FaithOnGaze, TEXT("Gazed"));   // 代价：被拉向这位神（3c-2b）
		P = World.GetEntities().FindPerson(Person);

		FWorldEvent E;   // 谁关心谁听（3c-2b 的加成与代价、主教晋升，C1-14）
		E.Kind = EWorldEventKind::GodGazed;
		E.Person = Person;
		E.God = God;
		E.Civ = P ? P->Civilization : FCivilizationHandle();
		E.Id = Id;
		XWEvents::Note(World, MoveTemp(E));

		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::GodGazed;
		Entry.Person = Person;
		Entry.God = God;
		Entry.Civ = P ? P->Civilization : FCivilizationHandle();
		Entry.SubjectName = P ? P->Name : FString();
		Entry.OtherName = GodData ? GodData->Name : FString();
		Entry.Id = Id;
		Entry.Tile = P && P->IsOnMap() ? P->TileIndex : INDEX_NONE;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	float GazeTasteSpan() { return XWParams::Get<FTasteParams>().GazeTasteSpan; }

	/** 往注视度上加一笔（事由 = 欲望 Id；同一位神对同一人的来源一直合并，不堆账） */
	void AddGaze(FXWWorld& World, FGodHandle God, FPersonHandle Person, int32 Interest, float Delta)
	{
		if (Delta <= 0.0f) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Person);
		const FCivilization* Civ = P ? World.GetEntities().FindCivilization(P->Civilization) : nullptr;
		const FInterestDef* Def = XWInterests::Get(Interest);
		if (Civ && Civ->PrimaryGod == God)   // 被本国主神注视（效果骨架：教义 · 天球之乐，5c）
		{
			float Pct = XWModifiers::Get(World, FModifierTarget::OfPerson(Person), TEXT("OwnGodGazePct")).Percent;
			if (Def && Def->Reading == TEXT("Transgression")) { Pct += XWModifiers::Get(World, FModifierTarget::OfPerson(Person), TEXT("TransgressionGazePct")).Percent; }   // 万门城墙：从这城出发越界的人（L9b）
			Delta *= 1.0f + Pct / 100.0f;
		}
		// 他对这种欲望的好恶（补完 C3b-2）：爱神所爱的更容易被注视
		Delta *= 1.0f + FMath::Clamp(XWInterests::GetTaste(World, Person, Interest), -100.0f, 100.0f) / 100.0f * GazeTasteSpan();
		FRelationWriteOptions Options;
		Options.Reason = Def ? Def->Id : NAME_None;
		Options.MergeTurns = MAX_int32;
		Options.bQuiet = true;
		XWNetwork::Add(World, FNetNode::Of(God), GazeKind, FNetNode::Of(Person), Delta, Options);
		CheckLine(World, God, Person, Interest);
		RefreshBoonsFor(World, Person);
	}

	/** 事件类欲望：每位爱这种欲望的神，按权重加 Amount */
	void AddEventReading(FXWWorld& World, FPersonHandle Person, FName Reading, float Amount)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		if (!P || P->IsMonster() || Amount <= 0.0f) { return; }
		TArray<FGodDesires> All;
		CollectDesires(World, All);
		for (const FGodDesires& G : All)
		{
			for (const FGodDesire& D : G.Desires)
			{
				if (D.Reading == Reading) { AddGaze(World, G.God, Person, D.Interest, Amount * D.Weight); }
			}
		}
	}

	// ------------------------------------------------------------------
	// 事件监听（C1-14：低层只管通知）
	// ------------------------------------------------------------------

	void OnGazeEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		const FGazeParams& Params = GazeParams();
		switch (Event.Kind)
		{
		case EWorldEventKind::Married:
			AddEventReading(World, Event.Person, TEXT("Lust"), Params.Marry * Params.LustInside);   // 结婚是婚内（3c-2b）
			AddEventReading(World, Event.Other, TEXT("Lust"), Params.Marry * Params.LustInside);
			break;
		case EWorldEventKind::Divorced:
			AddEventReading(World, Event.Person, TEXT("Abandon"), Params.Divorce);
			AddEventReading(World, Event.Other, TEXT("Abandon"), Params.Divorce);
			break;
		case EWorldEventKind::ImprovementPillaged:
			AddEventReading(World, Event.Other, TEXT("Destruction"), Params.Pillage);
			break;
		case EWorldEventKind::CityAttacked:
			AddEventReading(World, Event.Other, TEXT("Destruction"), Params.CityAttack);
			break;
		default:
			break;
		}
	}

	void OnGazeSignal(FXWWorld& World, const FString& Signal, FPersonHandle Subject)
	{
		if (Signal != TEXT("Born")) { return; }
		const FGazeParams& Params = GazeParams();
		const FPersonHandle Father = XWKin::GetFather(World, Subject), Mother = XWKin::GetMother(World, Subject);
		const float Share = Father.IsSet() && XWKin::GetSpouse(World, Father) == Mother ? Params.LustInside : 1.0f;   // 婚内生子按 LustInside，婚外算满（3c-2b）
		AddEventReading(World, Father, TEXT("Lust"), Params.Child * Share);
		AddEventReading(World, Mother, TEXT("Lust"), Params.Child * Share);
	}

	void OnGazeDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
	{
		if (!Slayer.IsSet() || Slayer == Dead) { return; }
		const FGazeParams& Params = GazeParams();
		const bool bKin = XWKin::IsCloseKin(World, Slayer, Dead);
		AddEventReading(World, Slayer, TEXT("Slaughter"), Params.Kill + (bKin ? Params.KinKill : 0.0f));
		if (bKin) { AddEventReading(World, Slayer, TEXT("Abandon"), Params.KinKill); }
	}

	FXWEventListenerRegistrar GGazeListener(&OnGazeEvent, &OnGazeSignal, &OnGazeDeath);
}

void TickTurn(FXWWorld& World)
{
	SeedDesires(World);
	TArray<FGodDesires> All;
	CollectDesires(World, All);
	if (All.Num() == 0) { return; }

	bool bNeedToward = false;
	for (const FGodDesires& G : All)
	{
		for (const FGodDesire& D : G.Desires) { bNeedToward |= D.Reading == TEXT("Dread") || D.Reading == TEXT("Worship"); }
	}
	TMap<FPersonHandle, FTowardSums> Toward;
	if (bNeedToward) { SumToward(World, Toward); }

	const float Rate = GazeParams().Rate;
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster()) { continue; }
		const FTowardSums* MyToward = Toward.Find(H);
		static const FTowardSums None;
		TMap<FName, float> Cache;   // 同一个人一回合每种读法只读一次
		for (const FGodDesires& G : All)
		{
			for (const FGodDesire& D : G.Desires)
			{
				bool bState = false;
				for (FName R : StateReadings) { bState |= R == D.Reading; }
				if (!bState) { continue; }
				const float* Hit = Cache.Find(D.Reading);
				const float Reading = Hit ? *Hit : Cache.Add(D.Reading, ReadState(World, H, *P, D.Reading, MyToward ? MyToward : &None));
				const float Delta = Reading * D.Weight * Rate;
				if (Delta >= GazeParams().MinStep) { AddGaze(World, G.God, H, D.Interest, Delta); }
			}
		}
	}
	RefreshBoons(World);   // 每年淡忘让注视度掉下去的，这里收回恩赐
}

void TickGifts(FXWWorld& World)
{
	const float Gift = XWDivinityFlow::GetParams().GazeGiftPerYear;
	if (Gift <= 0.0f) { return; }
	const FGazeParams& Params = GazeParams();
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);
	for (FGodHandle G : Gods)   // 神的注册表序：确定
	{
		FGod* God = World.GetGods().Find(G);
		if (!God || !God->IsAlive()) { continue; }
		TArray<TPair<FPersonHandle, float>> Due;   // 到恩赐线的人、这一次最多能给多少
		float Want = 0.0f;
		for (FPersonHandle H : People)   // 人的注册表序：确定
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster()) { continue; }
			const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(G), FNetNode::Of(H));
			if (!Tie || !Tie->HasLabel(GazedKind) || Tie->Get(GazeKind) < Params.BoonLine) { continue; }
			const float Room = FMath::Min(Gift, FMath::Max(0.0f, P->GetCondenseLimit() - P->DivinityCap));
			if (Room <= 0.0f) { continue; }
			Due.Emplace(H, Room);
			Want += Room;
		}
		if (Due.Num() == 0) { continue; }
		// 和神谕奖励共用一份年度额度（一年的恢复量，2026-10-26 用户定甲）：够就各给满，不够就平分
		const float Budget = XWDivinityFlow::GetGiftBudget(World, G);
		const float Share = Want <= Budget ? MAX_flt : Budget / Due.Num();
		for (const TPair<FPersonHandle, float>& D : Due)
		{
			FPerson* P = World.GetEntities().FindPerson(D.Key);
			const float Given = FMath::Min3(D.Value, Share, FMath::Max(0.0f, God->Divinity - 1.0f));
			if (!P || Given <= 0.0f) { continue; }
			God->Divinity -= Given;
			P->DivinityCap += Given;
			XWDivinityFlow::NoteGiven(World, G, Given);
		}
	}
}

void RefreshBoons(FXWWorld& World)
{
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);
	for (FPersonHandle H : People) { RefreshBoonsFor(World, H); }
}

void AddFor(FXWWorld& World, FGodHandle God, FPersonHandle Person, FName Reading, float Amount)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FGod* GodData = World.GetGods().Find(God);
	if (!P || P->IsMonster() || !GodData || !GodData->IsAlive() || Amount <= 0.0f) { return; }
	const TArray<FInterestDef>& All = XWInterests::GetAll();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		if (All[I].Category == EInterestCategory::PrimalDesire && All[I].Reading == Reading) { AddGaze(World, God, Person, I, Amount); return; }
	}
}

bool ForceGaze(FXWWorld& World, FGodHandle God, FPersonHandle Person)
{
	if (!World.GetGods().Find(God) || !World.GetEntities().FindPerson(Person) || IsGazedBy(World, God, Person)) { return false; }
	SeedDesires(World);
	const float Now = XWNetwork::Get(World, FNetNode::Of(God), GazeKind, FNetNode::Of(Person));
	int32 Interest = INDEX_NONE;   // 事由记这位神的主欲
	float Top = 0.0f;
	if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(God)))
	{
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind == ENetNodeKind::Interest && Tie.Get(DesireKind) > Top) { Top = Tie.Get(DesireKind); Interest = Tie.Target.AsInterest(); }
		}
	}
	FRelationWriteOptions Options;
	Options.Reason = TEXT("Dev");
	Options.bQuiet = true;
	XWNetwork::Add(World, FNetNode::Of(God), GazeKind, FNetNode::Of(Person), FMath::Max(0.0f, GazeParams().Line - Now), Options);
	CheckLine(World, God, Person, Interest);
	RefreshBoonsFor(World, Person);
	return IsGazedBy(World, God, Person);
}

float GetReading(const FXWWorld& World, FPersonHandle Person, FName Reading)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P ? ReadState(World, Person, *P, Reading, nullptr) : 0.0f;
}

namespace
{
	struct FChurchReadingRegistrar { FChurchReadingRegistrar() { XWChurch::SetReadingSource(&GetReading); } } GChurchReading;   // 教会算教义倾向读这里（5j）
}

bool IsGazedBy(const FXWWorld& World, FGodHandle God, FPersonHandle Person)
{
	return XWNetwork::HasLabel(World, FNetNode::Of(God), GazedKind, FNetNode::Of(Person));
}

void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines)
{
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	for (FGodHandle G : Gods)
	{
		const FGod* God = World.GetGods().Find(G);
		const FRelationBook* Book = God ? XWNetwork::FindBook(World, FNetNode::Of(G)) : nullptr;
		int32 Watched = 0, Gazed = 0;
		float Top = 0.0f;
		if (Book)
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind != ENetNodeKind::Person) { continue; }
				const float V = Tie.Get(GazeKind);
				if (V > 0.0f) { ++Watched; Top = FMath::Max(Top, V); }
				if (Tie.HasLabel(GazedKind)) { ++Gazed; }
			}
		}
		int32 Boons = 0, Marks = 0;   // 现在身上有这位神恩赐的人数（3c-2b）
		if (const FGazeBoonRow* Row = God ? FindBoonRow(God->Pathway) : nullptr)
		{
			World.GetEntities().ForEachPerson([Row, &Boons, &Marks](FPersonHandle, const FPerson& P)
			{
				Boons += P.Boons.Contains(Row->Boon) ? 1 : 0;
				Marks += P.Boons.Contains(Row->Mark) ? 1 : 0;
			});
		}
		OutLines.Add(FString::Printf(TEXT("%s: watched %d, top %.1f, gazed %d, boon %d, mark %d"), God ? *God->Pathway.ToString() : TEXT("?"), Watched, Top, Gazed, Boons, Marks));
	}
}

} // namespace XWGaze
