// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Gaze.h"
#include "World/GodKingdom.h"

#include "Core/XWData.h"
#include "Core/XWDiag.h"
#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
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
	// 原始欲望的读法：L9c 起不再算注视，只给教会算教义倾向（GetReading）
	// ------------------------------------------------------------------


	// ------------------------------------------------------------------
	// 神所爱的关系变化（L9c 神性与理性，2026-10-31 用户定：神看「他在关系网络里造成的变化」）
	// Interests.csv 的 Change 一类，Reading 写「方向:关系种类[:限定]」
	// ------------------------------------------------------------------

	enum class EChangeDir : uint8 { ToHim, ToGod, Mood, LabelOn, LabelOff, Count, Promoted };
	enum class EChangeFilter : uint8 { None, Foreign, SameGod, Rival, Self, Target };

	struct FChangeSpec
	{
		EChangeDir Dir = EChangeDir::ToHim;
		TArray<FName> Kinds;
		EChangeFilter Filter = EChangeFilter::None;
	};

	bool ParseChangeSpec(FName Reading, FChangeSpec* Out, FString* OutWhy)
	{
		TArray<FString> Parts;
		Reading.ToString().ParseIntoArray(Parts, TEXT(":"), true);
		auto Fail = [OutWhy, Reading](const TCHAR* Why) { if (OutWhy) { *OutWhy = FString(Why) + TEXT(": ") + Reading.ToString(); } return false; };
		if (Parts.Num() < 1) { return Fail(TEXT("empty")); }
		FChangeSpec S;
		const FString& D = Parts[0];
		if (D == TEXT("ToHim")) { S.Dir = EChangeDir::ToHim; }
		else if (D == TEXT("ToGod")) { S.Dir = EChangeDir::ToGod; }
		else if (D == TEXT("Mood")) { S.Dir = EChangeDir::Mood; }
		else if (D == TEXT("Label+")) { S.Dir = EChangeDir::LabelOn; }
		else if (D == TEXT("Label-")) { S.Dir = EChangeDir::LabelOff; }
		else if (D == TEXT("Count")) { S.Dir = EChangeDir::Count; }
		else if (D == TEXT("Promoted")) { S.Dir = EChangeDir::Promoted; }
		else { return Fail(TEXT("unknown direction")); }
		if (S.Dir != EChangeDir::Promoted)
		{
			if (Parts.Num() < 2) { return Fail(TEXT("needs a relation kind")); }
			TArray<FString> Kinds;
			Parts[1].ParseIntoArray(Kinds, TEXT("|"), true);
			for (const FString& K : Kinds) { S.Kinds.Add(FName(*K)); }   // 种类、计数在不在表里，建缓存时查（读表先后不定）
		}
		const FString F = Parts.Num() >= 3 ? Parts[2] : (S.Dir == EChangeDir::Promoted && Parts.Num() >= 2 ? Parts[1] : FString());
		if (F.IsEmpty()) { S.Filter = EChangeFilter::None; }
		else if (F == TEXT("Foreign")) { S.Filter = EChangeFilter::Foreign; }
		else if (F == TEXT("SameGod")) { S.Filter = EChangeFilter::SameGod; }
		else if (F == TEXT("Rival")) { S.Filter = EChangeFilter::Rival; }
		else if (F == TEXT("Self")) { S.Filter = EChangeFilter::Self; }
		else if (F == TEXT("Target")) { S.Filter = EChangeFilter::Target; }
		else { return Fail(TEXT("unknown filter")); }
		if (Out) { *Out = MoveTemp(S); }
		return true;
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
			if (Def->Category != EInterestCategory::Change) { OutErrors.Add(T.Where(Row, TEXT("Interest")) + TEXT(" gods love relation changes (category Change) only: ") + InterestId); continue; }
			FString Why;
			if (!ParseChangeSpec(Def->Reading, nullptr, &Why)) { OutErrors.Add(T.Where(Row, TEXT("Interest")) + TEXT(" bad change Reading: ") + Why); continue; }
			if (!XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Weight")), R.Weight, OutErrors)) { continue; }
			if (R.Weight <= 0.0f || R.Weight > 100.0f) { OutErrors.Add(T.Where(Row, TEXT("Weight")) + TEXT(" must be in (0, 100]")); continue; }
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
		float Weight = 0.0f;   // 每 1 点变化给多少注视
	};

	struct FGodDesires
	{
		FGodHandle God;
		TArray<FGodDesire> Desires;
	};

	/** 神所爱写进关系网络：没写过的（值为 0）按表写，已经有的不动（以后会被事件改）；值 = 权重（L9c 起不再 × 100）。
	 *  原来爱的原始欲望（L9c 以前的存档）清成 0：原始欲望退出注视 */
	void SeedDesires(FXWWorld& World)
	{
		const TArray<FGodInterestRow>& Rows = GetGodInterestRows();
		TArray<FGodHandle> Gods;
		World.GetGods().GetAllGods(Gods);
		for (FGodHandle G : Gods)
		{
			const FGod* God = World.GetGods().Find(G);
			if (!God || !God->IsAlive()) { continue; }
			if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(G)))
			{
				TArray<FNetNode> Old;
				for (const FRelationTie& Tie : Book->Ties)
				{
					const FInterestDef* Def = Tie.Target.Kind == ENetNodeKind::Interest ? XWInterests::Get(Tie.Target.AsInterest()) : nullptr;
					if (Def && Def->Category == EInterestCategory::PrimalDesire && Tie.Get(DesireKind) > 0.0f) { Old.Add(Tie.Target); }
				}
				for (const FNetNode& N : Old) { XWNetwork::SetValue(World, FNetNode::Of(G), DesireKind, N, 0.0f, TEXT("Nature")); }
			}
			for (const FGodInterestRow& R : Rows)
			{
				if (R.Pathway != God->Pathway) { continue; }
				const FNetNode Interest = FNetNode::OfInterest(R.Interest);
				if (XWNetwork::Get(World, FNetNode::Of(G), DesireKind, Interest) > 0.0f) { continue; }
				XWNetwork::SetValue(World, FNetNode::Of(G), DesireKind, Interest, R.Weight, TEXT("Nature"));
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
			if (!God || !God->IsAlive()) { continue; }
			const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(G));   // 还没有关系簿（没写过神所爱、没注视过人）就照表
			FGodDesires Entry;
			Entry.God = G;
			static const TArray<FRelationTie> NoTies;
			for (const FRelationTie& Tie : Book ? Book->Ties : NoTies)
			{
				const FInterestDef* Def = Tie.Target.Kind == ENetNodeKind::Interest ? XWInterests::Get(Tie.Target.AsInterest()) : nullptr;
				const float V = Def && Def->Category == EInterestCategory::Change ? Tie.Get(DesireKind) : 0.0f;
				if (V <= 0.0f || !ParseChangeSpec(Def->Reading, nullptr, nullptr)) { continue; }
				FGodDesire D;
				D.Interest = Tie.Target.AsInterest();
				D.Reading = Def->Reading;
				D.Weight = V;
				Entry.Desires.Add(D);
			}
			if (Entry.Desires.Num() == 0)   // 还没写进关系网络（开局第一回合、场景里还没过回合）：照表
			{
				for (const FGodInterestRow& R : GetGodInterestRows())
				{
					const FInterestDef* Def = R.Pathway == God->Pathway ? XWInterests::Get(R.Interest) : nullptr;
					if (!Def) { continue; }
					FGodDesire D;
					D.Interest = R.Interest;
					D.Reading = Def->Reading;
					D.Weight = R.Weight;
					Entry.Desires.Add(D);
				}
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
				const bool bDeadMe = Me.Kind == ENetNodeKind::Person && !World.GetEntities().FindPerson(Me.AsPerson());   // 怀念并进好感（2.0 落地 B4-6）：对死者的好感就是怀念
				for (const FNetNode& S : Subjects)
				{
					const FPerson* From = S.Kind == ENetNodeKind::Person ? World.GetEntities().FindPerson(S.AsPerson()) : nullptr;
					if (!From) { continue; }
					Local.Fear += XWNetwork::Get(World, S, TEXT("Fear"), Me);
					Local.Esteem += 0.5f * (XWNetwork::Get(World, S, TEXT("Respect"), Me) + (bDeadMe ? XWNetwork::Get(World, S, TEXT("Affection"), Me) : 0.0f)) * EsteemShare(World, *From, Person);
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

	/** 往注视度上加一笔（事由 = 变化的 Id；同一位神对同一人的来源一直合并，不堆账）；bForeign = 这笔是外国人那边的变化（万门城墙） */
	void AddGaze(FXWWorld& World, FGodHandle God, FPersonHandle Person, int32 Interest, float Delta, bool bForeign = false)
	{
		if (Delta <= 0.0f) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Person);
		const FCivilization* Civ = P ? World.GetEntities().FindCivilization(P->Civilization) : nullptr;
		const FInterestDef* Def = XWInterests::Get(Interest);
		if (Civ && Civ->PrimaryGod == God)   // 被本国主神注视（效果骨架：教义 · 天球之乐，5c）
		{
			float Pct = XWModifiers::Get(World, FModifierTarget::OfPerson(Person), TEXT("OwnGodGazePct")).Percent;
			Delta *= 1.0f + Pct / 100.0f;
		}
		else if (P)   // 越界注视（内容审核第 6 批）：不是本国主神的神注视他
		{
			const float Pct = XWModifiers::Get(World, FModifierTarget::OfPerson(Person), TEXT("OtherGodGazePct")).Percent;
			Delta *= FMath::Max(0.0f, 1.0f + Pct / 100.0f);
		}
		FRelationWriteOptions Options;
		Options.Reason = Def ? Def->Id : NAME_None;
		Options.MergeTurns = MAX_int32;
		Options.bQuiet = true;
		XWNetwork::Add(World, FNetNode::Of(God), GazeKind, FNetNode::Of(Person), Delta, Options);
		CheckLine(World, God, Person, Interest);
		RefreshBoonsFor(World, Person);
	}

	// ------------------------------------------------------------------
	// 听关系网络的变化（C1-14：低层只管通知）：变化是谁造成的，爱这种变化的神就对他 + 变化量 × 权重
	// ------------------------------------------------------------------

	struct FLoveEntry
	{
		FGodHandle God;
		FName Pathway;
		int32 Interest = INDEX_NONE;
		float Weight = 0.0f;
		FChangeSpec Spec;
	};

	/** 每回合重建一次：关系种类 / 计数 Id → 爱它的神（神所爱很少变；同一回合里变了下一回合才生效） */
	struct FLoveCache
	{
		const FXWWorld* World = nullptr;
		int32 Turn = INDEX_NONE;
		int32 Seed = 0;
		TMap<FName, TArray<FLoveEntry>> ByKind;
		TArray<FLoveEntry> Promoted;
	};

	FLoveCache& LoveCache() { static FLoveCache C; return C; }

	const FLoveCache& GetLoveCache(const FXWWorld& World)
	{
		FLoveCache& C = LoveCache();
		if (C.World == &World && C.Turn == World.GetCurrentTurn() && C.Seed == World.GetWorldSeed()) { return C; }
		C.World = &World;
		C.Turn = World.GetCurrentTurn();
		C.Seed = World.GetWorldSeed();
		C.ByKind.Reset();
		C.Promoted.Reset();
		TArray<FGodDesires> All;
		CollectDesires(World, All);
		for (const FGodDesires& G : All)
		{
			const FGod* God = World.GetGods().Find(G.God);
			for (const FGodDesire& D : G.Desires)
			{
				FLoveEntry E;
				E.God = G.God;
				E.Pathway = God ? God->Pathway : NAME_None;
				E.Interest = D.Interest;
				E.Weight = D.Weight;
				if (!ParseChangeSpec(D.Reading, &E.Spec, nullptr)) { continue; }
				if (E.Spec.Dir == EChangeDir::Promoted) { C.Promoted.Add(E); continue; }
				for (FName K : E.Spec.Kinds)
				{
					if (E.Spec.Dir == EChangeDir::Count ? !XWNetwork::FindCounter(K) : !XWNetwork::FindKind(K)) { UE_LOG(LogTemp, Warning, TEXT("[XW.Gaze] unknown relation kind or counter %s in %s"), *K.ToString(), *D.Reading.ToString()); continue; }
					C.ByKind.FindOrAdd(K).Add(E);
				}
			}
		}
		return C;
	}

	/** 神谱上刻意拉远（`PantheonRelations.csv` Near 0）的两条途径 */
	bool PathwaysFeud(FName A, FName B)
	{
		if (A.IsNone() || B.IsNone()) { return false; }
		const FString SA = A.ToString(), SB = B.ToString();
		for (const FPantheonRelation& R : XWPantheonContent::GetRelations())
		{
			if (!R.bNear && ((R.A == SA && R.B == SB) || (R.A == SB && R.B == SA))) { return true; }
		}
		return false;
	}

	/** 这一笔变化里「别人」那一方合不合限定（Foreign 外国人、SameGod 同信者、Rival 和这位神刻意拉远的神的信徒） */
	bool OtherPasses(const FXWWorld& World, const FLoveEntry& E, const FPerson& Other, const FPerson& Causer)
	{
		switch (E.Spec.Filter)
		{
		case EChangeFilter::Foreign: return Other.Civilization.IsSet() && Other.Civilization != Causer.Civilization;
		case EChangeFilter::SameGod: return Other.MainGod.IsSet() && Other.MainGod == Causer.MainGod;
		case EChangeFilter::Rival:
		{
			const FGod* Theirs = Other.MainGod.IsSet() ? World.GetGods().Find(Other.MainGod) : nullptr;
			return Theirs && PathwaysFeud(Theirs->Pathway, E.Pathway);
		}
		default: return true;
		}
	}

	// 数值统一调 A4（2026-11-12）：每人每种变化的原始量（乘权以前），一局结束时按神报国内成年人每年的分位数（DescribeStats）。
	// 只读数：不进存档、不影响结果；一个进程里几局会叠在一起，只给长跑看
	using FGazeRawKey = TTuple<FGodHandle, int32, FPersonHandle>;
	TMap<FGazeRawKey, float>& GazeRawTotals() { static TMap<FGazeRawKey, float> M; return M; }
	int32& GazeRawStartTurn() { static int32 T = INDEX_NONE; return T; }

	void OnNetChange(FXWWorld& World, const FNetChange& Change)
	{
		if (Change.Subject.Kind != ENetNodeKind::Person) { return; }   // 神写的注视、文明之间的关系不算
		const FLoveCache& Cache = GetLoveCache(World);
		const TArray<FLoveEntry>* Entries = Cache.ByKind.Find(Change.Kind);
		if (!Entries) { return; }
		const FPerson* Subject = World.GetEntities().FindPerson(Change.Subject.AsPerson());
		if (!Subject || Subject->IsMonster()) { return; }
		for (const FLoveEntry& E : *Entries)
		{
			const FGod* God = World.GetGods().Find(E.God);
			if (!God || !God->IsAlive()) { continue; }
			FPersonHandle Causer;
			const FPerson* Other = nullptr;   // 「别人」那一方（限定看他）
			switch (E.Spec.Dir)
			{
			case EChangeDir::ToHim:   // 别人对造成者的这种关系涨了
				if (Change.bLabel || Change.bCounter || Change.Delta <= 0.0f || Change.Target.Kind != ENetNodeKind::Person || Change.By != Change.Target) { continue; }
				Causer = Change.Target.AsPerson();
				Other = Subject;
				break;
			case EChangeDir::ToGod:   // 别人对这位神的这种关系涨了（他传的教）
				if (Change.bLabel || Change.bCounter || Change.Delta <= 0.0f || Change.Target != FNetNode::Of(E.God) || Change.By.Kind != ENetNodeKind::Person || Change.By == Change.Subject) { continue; }
				Causer = Change.By.AsPerson();
				Other = Subject;
				break;
			case EChangeDir::Mood:   // 心情涨了：Self 限定时是他自己的，否则是别人的
				if (Change.bLabel || Change.bCounter || Change.Delta <= 0.0f || Change.Target.Kind != ENetNodeKind::Self || Change.By.Kind != ENetNodeKind::Person) { continue; }
				if ((E.Spec.Filter == EChangeFilter::Self) != (Change.By == Change.Subject)) { continue; }
				Causer = Change.By.AsPerson();
				Other = Subject;
				break;
			case EChangeDir::LabelOn:
			case EChangeDir::LabelOff:   // 他身上的身份立起 / 断掉（Target 限定：写在别人对他的那条上，比如孩子对父母）
				if (!Change.bLabel || (E.Spec.Dir == EChangeDir::LabelOn) != (Change.Delta > 0.0f) || Change.Target.Kind != ENetNodeKind::Person) { continue; }
				Causer = E.Spec.Filter == EChangeFilter::Target ? Change.Target.AsPerson() : Change.Subject.AsPerson();
				break;
			case EChangeDir::Count:   // 他对这位神的计数（侍奉、献上的理性）
				if (!Change.bCounter || Change.Delta <= 0.0f || Change.Target != FNetNode::Of(E.God)) { continue; }
				Causer = Change.Subject.AsPerson();
				break;
			default:
				continue;
			}
			const FPerson* C = World.GetEntities().FindPerson(Causer);
			if (!C || C->IsMonster()) { continue; }
			if (Other && E.Spec.Filter != EChangeFilter::Self && E.Spec.Filter != EChangeFilter::Target && !OtherPasses(World, E, *Other, *C)) { continue; }
			const FInterestDef* Def = XWInterests::Get(E.Interest);
			XWDiag::Count(TEXT("GazeChange"), Def ? Def->Id : NAME_None, C->Civilization.IsSet() ? C->Civilization.Index : INDEX_NONE);   // 长跑的覆盖表：各种变化给了几次注视
			if (GazeRawStartTurn() == INDEX_NONE) { GazeRawStartTurn() = World.GetCurrentTurn(); }
			GazeRawTotals().FindOrAdd(FGazeRawKey(E.God, E.Interest, Causer)) += FMath::Abs(Change.Delta);
			AddGaze(World, E.God, Causer, E.Interest, FMath::Abs(Change.Delta) * E.Weight, E.Spec.Filter == EChangeFilter::Foreign);
		}
	}

	FNetChangeListenerRegistrar GGazeChangeListener(&OnNetChange);

	/** 他送过安抚物的外国人晋升了（栽培外邦；送礼时记计数「送过安抚物」） */
	void OnGazeEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Promoted) { return; }
		const FLoveCache& Cache = GetLoveCache(World);
		if (Cache.Promoted.Num() == 0) { return; }
		const FPerson* Up = World.GetEntities().FindPerson(Event.Person);
		if (!Up) { return; }
		const TArray<FNetNode>* Inbound = World.Network.Inbound.Find(FNetNode::Of(Event.Person));
		if (!Inbound) { return; }
		const TArray<FNetNode> Givers = *Inbound;
		for (const FNetNode& G : Givers)
		{
			const FPerson* Giver = G.Kind == ENetNodeKind::Person ? World.GetEntities().FindPerson(G.AsPerson()) : nullptr;
			if (!Giver || Giver->IsMonster() || XWNetwork::GetCount(World, G, FNetNode::Of(Event.Person), TEXT("GiftedAppeasement")) <= 0) { continue; }
			for (const FLoveEntry& E : Cache.Promoted)
			{
				const FGod* God = World.GetGods().Find(E.God);
				if (!God || !God->IsAlive() || !OtherPasses(World, E, *Up, *Giver)) { continue; }
				AddGaze(World, E.God, G.AsPerson(), E.Interest, E.Weight, E.Spec.Filter == EChangeFilter::Foreign);
			}
		}
	}

	FXWEventListenerRegistrar GGazeListener(&OnGazeEvent, nullptr, nullptr);
}

void TickTurn(FXWWorld& World)
{
	SeedDesires(World);   // 注视的积累在关系网络变化的当场（OnNetChange），这里只写神所爱、按淡忘后的注视度收回恩赐
	LoveCache().World = nullptr;   // 神所爱可能刚写进去：下一笔变化重建
	RefreshBoons(World);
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
			if (XWGodKingdom::IsKingdomGod(World, H)) { continue; }   // 准神不吃神的恩赐（神国，用户 11-11）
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

		// 数值统一调 A4：这位神主信的国里，成年人（18 岁起）与司祭每人每年各种变化的原始量（乘权以前）：p50 / p90 / 平均 / 有过的比例
		if (!God || GazeRawStartTurn() == INDEX_NONE) { continue; }
		TSet<int32> Loves;
		for (const TPair<FGazeRawKey, float>& KV : GazeRawTotals()) { if (KV.Key.Get<0>() == G) { Loves.Add(KV.Key.Get<1>()); } }
		const int32 Span = FMath::Max(1, World.GetCurrentTurn() - GazeRawStartTurn());
		for (const int32 Interest : Loves)
		{
			TArray<float> Adults, Priests;
			TArray<FString> Rows;
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
			{
				if (P.IsMonster() || P.Age < 18 || !P.Civilization.IsSet()) { return; }
				const FCivilization* Civ = World.GetEntities().FindCivilization(P.Civilization);
				if (!Civ || Civ->PrimaryGod != G) { return; }
				const float* Sum = GazeRawTotals().Find(FGazeRawKey(G, Interest, H));
				const float PerYear = (Sum ? *Sum : 0.0f) / (float)FMath::Max(1, FMath::Min(Span, P.Age - 17));
				Adults.Add(PerYear);
				if (P.Rank == ESequenceRank::Priest) { Priests.Add(PerYear); }
				if (PerYear > 0.0f) { Rows.Add(FString::Printf(TEXT("raw row %s %d %d %d %d %.3f"), *God->Pathway.ToString(), Interest, H.Index, P.Age, (int32)P.Rank, PerYear)); }   // 一人一行：神 兴趣 人 年龄 阶 每年
			});
			auto Describe = [](TArray<float>& V)
			{
				if (V.Num() == 0) { return FString(TEXT("n 0")); }
				V.Sort();
				float Mean = 0.0f; int32 Any = 0;
				for (float X : V) { Mean += X; Any += X > 0.0f ? 1 : 0; }
				return FString::Printf(TEXT("n %d p50 %.2f p90 %.2f mean %.2f any %.0f%%"), V.Num(), V[V.Num() / 2], V[FMath::Min(V.Num() - 1, V.Num() * 9 / 10)], Mean / V.Num(), 100.0f * Any / V.Num());
			};
			const FInterestDef* Def = XWInterests::Get(Interest);
			OutLines.Add(FString::Printf(TEXT("%s raw per year since turn %d %s | adults %s | priests %s"), *God->Pathway.ToString(), GazeRawStartTurn(), Def ? *Def->Id.ToString() : TEXT("?"), *Describe(Adults), *Describe(Priests)));
			OutLines.Append(Rows);
		}
	}
}

} // namespace XWGaze
