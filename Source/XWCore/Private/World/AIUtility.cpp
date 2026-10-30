// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AIUtility.h"

#include "Core/XWData.h"
#include "Core/XWDiag.h"
#include "Core/XWRandom.h"
#include "Entity/Personality.h"
#include "World/AIRules.h"
#include "World/Dialogue.h"
#include "World/Aging.h"
#include "World/Modifiers.h"
#include "World/Tastes.h"
#include "World/XWWorld.h"

const TCHAR* GetTendencyId(ETendency Tendency)
{
	switch (Tendency)
	{
	case ETendency::Extraversion: return TEXT("Extraversion");
	case ETendency::Boldness:     return TEXT("Boldness");
	case ETendency::Compassion:   return TEXT("Compassion");
	case ETendency::Greed:        return TEXT("Greed");
	case ETendency::Honor:        return TEXT("Honor");
	case ETendency::Rationality:  return TEXT("Rationality");
	case ETendency::Vengeance:    return TEXT("Vengeance");
	case ETendency::Curiosity:    return TEXT("Curiosity");
	case ETendency::Ambition:     return TEXT("Ambition");
	case ETendency::Deference:    return TEXT("Deference");
	case ETendency::Warmth:       return TEXT("Warmth");
	default: return TEXT("?");
	}
}

const TCHAR* GetAICurveId(EAICurve Curve)
{
	switch (Curve)
	{
	case EAICurve::Linear:   return TEXT("Linear");
	case EAICurve::Inverse:  return TEXT("Inverse");
	case EAICurve::Step:     return TEXT("Step");
	case EAICurve::Logistic: return TEXT("Logistic");
	default: return TEXT("?");
	}
}

const TCHAR* GetAICadenceId(EAICadence Cadence)
{
	switch (Cadence)
	{
	case EAICadence::Turn:  return TEXT("Turn");
	case EAICadence::Every: return TEXT("Every");
	case EAICadence::Year:  return TEXT("Year");
	case EAICadence::Event: return TEXT("Event");
	default: return TEXT("?");
	}
}

FArchive& operator<<(FArchive& Ar, FAIRecordEntry& E)
{
	Ar << E.Option << E.Target << E.Id << E.Rank << E.Weight;
	int32 N = E.Parts.Num();
	Ar << N;
	if (Ar.IsLoading()) { E.Parts.SetNum(N); }
	for (TPair<FName, float>& P : E.Parts) { Ar << P.Key << P.Value; }
	return Ar;
}

FArchive& operator<<(FArchive& Ar, FAIRecord& R)
{
	Ar << R.Turn << R.Decision << R.Top << R.Chosen;
	Ar << R.bModel;   // 第一版落地 L8b-2 —— SaveStateVersion 163 → 164
	return Ar;
}

namespace
{
	// --- 表 -----------------------------------------------------------------

	struct FTendencyRow
	{
		float Weights[(int32)ECognitiveFunction::Num] = {};
		/** 类型字母是 E / I 时加减（只有外向那一行写） */
		float LetterE = 0.0f;
		float LetterI = 0.0f;
	};

	struct FConsiderationDef
	{
		FName Id;
		FString Input;
		float Min = 0.0f;
		float Max = 100.0f;
		EAICurve Curve = EAICurve::Linear;
		float Param = 0.0f;
	};

	struct FOptionDef
	{
		FName Decision;
		FName Id;
		int32 Rank = 0;
		float Weight = 1.0f;
		TArray<FName> Considers;
		EAICadence Cadence = EAICadence::Turn;
		int32 Every = 1;
		bool bSocial = false;
		bool bAskModel = false;
		/** 考量连乘加补偿（IAUS，L9c 相遇与打仗）：每项按 v + (1 − v) × (1 − 1/n) × v 抬，n 项连乘不再一项小就整体归零 */
		bool bCompensate = false;
	};

	struct FTables
	{
		FTendencyRow Tendencies[(int32)ETendency::Num];
		TMap<FName, FConsiderationDef> Considerations;
		/** 决策点 → 做法（表序） */
		TMap<FName, TArray<FOptionDef>> Decisions;
		bool bLoaded = false;
	};

	FTables& Tables() { static FTables T; return T; }

	TMap<FName, TMap<FName, FAIOptionGenerator>>& Generators() { static TMap<FName, TMap<FName, FAIOptionGenerator>> M; return M; }

	void LoadTendencies(FTables& Out, TArray<FString>& OutErrors)
	{
		TArray<FString> Required = { TEXT("Id"), TEXT("LetterE"), TEXT("LetterI") };
		for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F) { Required.Add(GetCognitiveFunctionId((ECognitiveFunction)F)); }
		FXWCsvTable T;
		if (!XWData::LoadCsv(TEXT("AI/Tendencies.csv"), Required, T, OutErrors)) { return; }
		TSet<int32> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			ETendency Kind = ETendency::Num;
			if (!XWData::ParseEnumCell(T, Row, TEXT("Id"), &GetTendencyId, Kind, OutErrors)) { continue; }
			FTendencyRow& R = Out.Tendencies[(int32)Kind];
			Seen.Add((int32)Kind);
			for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F) { XWData::ParseFloat(T, Row, T.FindColumn(GetCognitiveFunctionId((ECognitiveFunction)F)), R.Weights[F], OutErrors); }
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("LetterE")), R.LetterE, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("LetterI")), R.LetterI, OutErrors);
		}
		for (int32 K = 0; K < (int32)ETendency::Num; ++K) { if (!Seen.Contains(K)) { OutErrors.Add(FString::Printf(TEXT("AI/Tendencies.csv missing %s"), GetTendencyId((ETendency)K))); } }
	}

	bool ValidInput(const FString& Input)
	{
		static const TCHAR* Prefixes[] = { TEXT("Tendency."), TEXT("Function."), TEXT("Net."), TEXT("NetIn."), TEXT("Mood."), TEXT("Input.") };
		for (const TCHAR* P : Prefixes) { if (Input.StartsWith(P) && Input.Len() > FCString::Strlen(P)) { return true; } }
		return false;
	}

	void LoadConsiderations(FTables& Out, TArray<FString>& OutErrors)
	{
		FXWCsvTable T;
		if (!XWData::LoadCsv(TEXT("AI/Considerations.csv"), { TEXT("Id"), TEXT("Input"), TEXT("Min"), TEXT("Max"), TEXT("Curve"), TEXT("Param") }, T, OutErrors)) { return; }
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FConsiderationDef D;
			D.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Id"))));
			D.Input = T.Get(Row, T.FindColumn(TEXT("Input")));
			if (D.Id.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" is empty")); continue; }
			if (!ValidInput(D.Input)) { OutErrors.Add(T.Where(Row, TEXT("Input")) + TEXT(" must start with Tendency. / Function. / Net. / NetIn. / Mood. / Input.: ") + D.Input); continue; }
			if (D.Input.StartsWith(TEXT("Tendency.")))
			{
				bool bOk = false;
				for (int32 K = 0; K < (int32)ETendency::Num; ++K) { bOk |= D.Input.Mid(9) == GetTendencyId((ETendency)K); }
				if (!bOk) { OutErrors.Add(T.Where(Row, TEXT("Input")) + TEXT(" unknown tendency: ") + D.Input); continue; }
			}
			if (D.Input.StartsWith(TEXT("Function.")))
			{
				bool bOk = false;
				for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F) { bOk |= D.Input.Mid(9) == GetCognitiveFunctionId((ECognitiveFunction)F); }
				if (!bOk) { OutErrors.Add(T.Where(Row, TEXT("Input")) + TEXT(" unknown function: ") + D.Input); continue; }
			}
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Min")), D.Min, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Max")), D.Max, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Curve"), &GetAICurveId, D.Curve, OutErrors);
			if (!T.Get(Row, T.FindColumn(TEXT("Param"))).IsEmpty()) { XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Param")), D.Param, OutErrors); }
			if (D.Max <= D.Min) { OutErrors.Add(T.Where(Row, TEXT("Max")) + TEXT(" must be greater than Min")); continue; }
			if (Out.Considerations.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate: ") + D.Id.ToString()); continue; }
			Out.Considerations.Add(D.Id, D);
		}
	}

	void LoadOptions(FTables& Out, TArray<FString>& OutErrors)
	{
		FXWCsvTable T;
		if (!XWData::LoadCsv(TEXT("AI/Options.csv"), { TEXT("Decision"), TEXT("Option"), TEXT("Rank"), TEXT("Weight"), TEXT("Considers"), TEXT("Cadence"), TEXT("Social"), TEXT("AskModel") }, T, OutErrors)) { return; }
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FOptionDef D;
			D.Decision = FName(*T.Get(Row, T.FindColumn(TEXT("Decision"))));
			D.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Option"))));
			if (D.Decision.IsNone() || D.Id.IsNone()) { OutErrors.Add(T.Where(Row) + TEXT(" Decision and Option must not be empty")); continue; }
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Rank")), D.Rank, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Weight")), D.Weight, OutErrors);
			TArray<FString> Parts;
			T.Get(Row, T.FindColumn(TEXT("Considers"))).ParseIntoArray(Parts, TEXT("|"));
			for (FString& P : Parts)
			{
				const FName C(*P.TrimStartAndEnd());
				if (C.IsNone()) { continue; }
				if (!Out.Considerations.Contains(C)) { OutErrors.Add(T.Where(Row, TEXT("Considers")) + TEXT(" unknown consideration: ") + C.ToString()); continue; }
				D.Considers.Add(C);
			}
			// 频率：Turn / Every:N / Year / Event
			FString Cadence = T.Get(Row, T.FindColumn(TEXT("Cadence"))).TrimStartAndEnd(), Count;
			if (Cadence.Split(TEXT(":"), &Cadence, &Count)) { D.Every = FMath::Max(1, FCString::Atoi(*Count)); }
			if (!XWData::FindEnumByName(Cadence, &GetAICadenceId, D.Cadence)) { OutErrors.Add(T.Where(Row, TEXT("Cadence")) + TEXT(" must be Turn / Every:N / Year / Event")); continue; }
			D.bSocial = T.Get(Row, T.FindColumn(TEXT("Social"))) == TEXT("Yes");
			D.bAskModel = T.Get(Row, T.FindColumn(TEXT("AskModel"))) == TEXT("Yes");
			D.bCompensate = T.Get(Row, T.FindColumn(TEXT("Compensate"))) == TEXT("Yes");   // 可选列
			TArray<FOptionDef>& List = Out.Decisions.FindOrAdd(D.Decision);
			if (List.ContainsByPredicate([&D](const FOptionDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Option")) + TEXT(" duplicate: ") + D.Id.ToString()); continue; }
			if (List.Num() > 0 && (List[0].Cadence != D.Cadence || List[0].Every != D.Every)) { OutErrors.Add(T.Where(Row, TEXT("Cadence")) + TEXT(" must be the same for every option of a decision point")); continue; }
			List.Add(D);
		}
	}

	void LoadAll(TArray<FString>& OutErrors)
	{
		FTables Out;
		LoadTendencies(Out, OutErrors);
		LoadConsiderations(Out, OutErrors);
		LoadOptions(Out, OutErrors);
		Out.bLoaded = true;
		Tables() = MoveTemp(Out);
	}

	FXWDataTableRegistrar GTables(TEXT("AIUtility"), [](TArray<FString>& OutErrors) { LoadAll(OutErrors); });

	const FTables& Get()
	{
		if (!Tables().bLoaded)
		{
			TArray<FString> Errors;
			LoadAll(Errors);
			XWData::LogErrors(TEXT("AIUtility"), Errors);
		}
		return Tables();
	}

	float Threshold(const TCHAR* Key) { return XWAIRules::GetThreshold(Key); }

	// --- 倾向 ---------------------------------------------------------------

	float Mood(const FXWWorld& World, FPersonHandle Person, const TCHAR* Kind)
	{
		return XWNetwork::Get(World, FNetNode::Of(Person), Kind, FNetNode::MakeSelf());
	}

	ECognitiveFunction InferiorOf(const FPerson& Person)
	{
		const FPersonalityTypeDef* Type = XWPersonality::FindType(Person.Personality.Type);
		return Type ? Type->Stack[3] : ECognitiveFunction::Num;
	}

	// --- 挑法 ---------------------------------------------------------------

	float Curve(const FConsiderationDef& D, float Raw)
	{
		const float X = FMath::Clamp((Raw - D.Min) / (D.Max - D.Min), 0.0f, 1.0f);
		switch (D.Curve)
		{
		case EAICurve::Linear:   return X;
		case EAICurve::Inverse:  return 1.0f - X;
		case EAICurve::Step:     return X >= D.Param ? 1.0f : 0.0f;
		case EAICurve::Logistic: { const float K = D.Param > 0.0f ? D.Param : 10.0f; return 1.0f / (1.0f + FMath::Exp(-K * (X - 0.5f))); }
		default: return X;
		}
	}

	float RawInput(const FXWWorld& World, FPersonHandle Actor, const FAICandidate& C, const FString& Input)
	{
		if (Input.StartsWith(TEXT("Tendency.")))
		{
			for (int32 K = 0; K < (int32)ETendency::Num; ++K) { if (Input.Mid(9) == GetTendencyId((ETendency)K)) { return XWAIUtility::GetTendency(World, Actor, (ETendency)K); } }
			return 50.0f;
		}
		if (Input.StartsWith(TEXT("Function.")))
		{
			const FPerson* P = World.GetEntities().FindPerson(Actor);
			for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F) { if (P && Input.Mid(9) == GetCognitiveFunctionId((ECognitiveFunction)F)) { return P->Personality.Functions[F]; } }
			return 50.0f;
		}
		if (Input.StartsWith(TEXT("Net."))) { return C.Target.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Actor), FName(*Input.Mid(4)), C.Target) : 0.0f; }
		if (Input.StartsWith(TEXT("NetIn."))) { return C.Target.IsSet() ? XWNetwork::Get(World, C.Target, FName(*Input.Mid(6)), FNetNode::Of(Actor)) : 0.0f; }
		if (Input.StartsWith(TEXT("Mood."))) { return Mood(World, Actor, *Input.Mid(5)); }
		if (Input.StartsWith(TEXT("Input."))) { return C.Inputs.FindRef(FName(*Input.Mid(6))); }
		return 0.0f;
	}

	void ScoreAll(const FXWWorld& World, FPersonHandle Actor, FName Decision, TArray<FAIScored>& Out)
	{
		Out.Reset();
		const TArray<FOptionDef>* Options = Get().Decisions.Find(Decision);
		const TMap<FName, FAIOptionGenerator>* Gens = Generators().Find(Decision);
		if (!Options || !Gens) { return; }
		const float Inertia = Threshold(TEXT("InertiaBonus"));
		static TMap<FName, TPair<FString, FString>> ScopeNames;   // 性能取样（L9c）：每个决策点「出候选」「打分」分开计时；键对应的字串不搬家
		TPair<FString, FString>& Names = ScopeNames.FindOrAdd(Decision);
		if (Names.Key.IsEmpty()) { Names.Key = TEXT("AI generate: ") + Decision.ToString(); Names.Value = TEXT("AI consider: ") + Decision.ToString(); }
		for (const FOptionDef& O : *Options)
		{
			const FAIOptionGenerator* Gen = Gens->Find(O.Id);
			if (!Gen || !*Gen) { continue; }
			TArray<FAICandidate> Candidates;
			{
				XWDiag::FScope Scope(*Names.Key);
				(*Gen)(World, Actor, O.Id, Candidates);
			}
			XWDiag::FScope Scope(*Names.Value);
			for (FAICandidate& C : Candidates)
			{
				C.Option = O.Id;
				FAIScored S;
				S.Rank = C.Rank >= 0 ? C.Rank : O.Rank;
				S.Weight = O.Weight * C.Weight;
				const float Makeup = O.bCompensate && O.Considers.Num() > 1 ? 1.0f - 1.0f / O.Considers.Num() : 0.0f;
				for (const FName& Id : O.Considers)
				{
					float V = XWAIUtility::Consider(World, Actor, C, Id);
					V += (1.0f - V) * Makeup * V;
					S.Parts.Emplace(Id, V);
					S.Weight *= V;
				}
				if (C.bCurrent) { S.Weight *= Inertia; }
				S.Candidate = MoveTemp(C);
				Out.Add(MoveTemp(S));
			}
		}
		Out.StableSort([](const FAIScored& A, const FAIScored& B) { return A.Rank != B.Rank ? A.Rank > B.Rank : A.Weight > B.Weight; });
	}

	/** 双效用：去掉权 0 → 只留最高档 → 去掉权低于最好的 KeepRatio → 加权抽签。返回 Scored 里的下标 */
	int32 DualUtility(const TArray<FAIScored>& Scored, FRandomStream& Stream)
	{
		int32 TopRank = MIN_int32;
		for (const FAIScored& S : Scored) { if (S.Weight > 0.0f) { TopRank = FMath::Max(TopRank, S.Rank); } }
		if (TopRank == MIN_int32) { return INDEX_NONE; }
		float Best = 0.0f;
		for (const FAIScored& S : Scored) { if (S.Weight > 0.0f && S.Rank == TopRank) { Best = FMath::Max(Best, S.Weight); } }
		const float Floor = Best * Threshold(TEXT("KeepRatio"));
		TArray<int32> Pool;
		float Total = 0.0f;
		for (int32 I = 0; I < Scored.Num(); ++I)
		{
			const FAIScored& S = Scored[I];
			if (S.Weight > 0.0f && S.Rank == TopRank && S.Weight >= Floor) { Pool.Add(I); Total += S.Weight; }
		}
		float Roll = Stream.GetFraction() * Total;
		for (int32 I : Pool)
		{
			Roll -= Scored[I].Weight;
			if (Roll <= 0.0f) { return I; }
		}
		return Pool.Num() > 0 ? Pool.Last() : INDEX_NONE;
	}

	FRandomStream StreamFor(const FXWWorld& World, FPersonHandle Actor, FName Decision, uint32 SubKey = 0)
	{
		return FRandomStream(XWRandom::Seed(World.GetWorldSeed(), (uint32)World.GetCurrentTurn(), (uint32)Actor.Index, HashCombine(GetTypeHash(Decision.ToString()), SubKey)));
	}

	FAIRecordEntry ToEntry(const FAIScored& S)
	{
		FAIRecordEntry E;
		E.Option = S.Candidate.Option;
		E.Target = S.Candidate.Target;
		E.Id = S.Candidate.Id;
		E.Rank = S.Rank;
		E.Weight = S.Weight;
		E.Parts = S.Parts;
		return E;
	}
}

FXWAIOptionRegistrar::FXWAIOptionRegistrar(const TCHAR* Decision, const TCHAR* Option, FAIOptionGenerator Generator)
{
	Generators().FindOrAdd(FName(Decision)).Add(FName(Option), Generator);
}

namespace XWAIUtility
{

bool IsInGrip(const FXWWorld& World, FPersonHandle Person)
{
	const float Line = Threshold(TEXT("GripMoodLine"));
	return Mood(World, Person, TEXT("Despair")) >= Line || Mood(World, Person, TEXT("Terror")) >= Line || Mood(World, Person, TEXT("Anger")) >= Line;
}

float GetTendency(const FXWWorld& World, FPersonHandle Person, ETendency Tendency)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || Tendency == ETendency::Num) { return 50.0f; }
	const FTendencyRow& Row = Get().Tendencies[(int32)Tendency];
	const ECognitiveFunction Inferior = IsInGrip(World, Person) ? InferiorOf(*P) : ECognitiveFunction::Num;   // 劣势功能失控
	float V = 50.0f;
	for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F)
	{
		float Score = P->Personality.Functions[F];
		if (F == (int32)Inferior) { Score = FMath::Min(100.0f, Score + Threshold(TEXT("GripBoost"))); }
		V += Row.Weights[F] * (Score - 50.0f);
	}
	const FString Letters = P->Personality.GetLetters();
	if (Letters.StartsWith(TEXT("E"))) { V += Row.LetterE; }
	else if (Letters.StartsWith(TEXT("I"))) { V += Row.LetterI; }
	return FMath::Clamp(V, 0.0f, 100.0f);
}

float GetTendencyFactor(const FXWWorld& World, FPersonHandle Person, ETendency Tendency)
{
	return 1.0f + (GetTendency(World, Person, Tendency) / 100.0f - 0.5f) * 2.0f * Threshold(TEXT("TendencyFactorSpan"));
}

float Consider(const FXWWorld& World, FPersonHandle Actor, const FAICandidate& Candidate, FName Consideration)
{
	const FConsiderationDef* D = Get().Considerations.Find(Consideration);
	return D ? Curve(*D, RawInput(World, Actor, Candidate, D->Input)) : 1.0f;
}

bool HasDecision(FName Decision)
{
	return Get().Decisions.Contains(Decision);
}

bool IsDue(const FXWWorld& World, FPersonHandle Actor, FName Decision, bool bEvent)
{
	const TArray<FOptionDef>* Options = Get().Decisions.Find(Decision);
	if (!Options || Options->Num() == 0) { return false; }
	const FOptionDef& O = (*Options)[0];
	switch (O.Cadence)
	{
	case EAICadence::Turn: return true;
	case EAICadence::Year: return XWAging::IsNewYear(World);
	case EAICadence::Event: return bEvent;
	case EAICadence::Every:
	{
		int32 N = O.Every;
		if (O.bSocial) { N = FMath::Max(1, FMath::RoundToInt(N / GetTendencyFactor(World, Actor, ETendency::Extraversion))); }   // 外向的想得勤
		return bEvent || (World.GetCurrentTurn() + FMath::Max(0, Actor.Index)) % N == 0;   // 按人的编号错开
	}
	default: return false;
	}
}

void Score(const FXWWorld& World, FPersonHandle Actor, FName Decision, TArray<FAIScored>& Out)
{
	ScoreAll(World, Actor, Decision, Out);
}

bool PickDry(const FXWWorld& World, FPersonHandle Actor, FName Decision, FAIScored& Out, TArray<FAIScored>& OutCandidates)
{
	ScoreAll(World, Actor, Decision, OutCandidates);
	FRandomStream Stream = StreamFor(World, Actor, Decision);
	const int32 I = DualUtility(OutCandidates, Stream);
	if (I == INDEX_NONE) { return false; }
	Out = OutCandidates[I];
	return true;
}

bool Pick(const FXWWorld& World, FPersonHandle Actor, FName Decision, FAIScored& Out, bool bRecord)
{
	return PickAmong(World, Actor, Decision, [](const FAICandidate&) { return true; }, 0, Out, bRecord);
}

bool PickBest(const FXWWorld& World, FPersonHandle Actor, FName Decision, FAIScored& Out, bool bRecord)
{
	return PickAmong(World, Actor, Decision, [](const FAICandidate&) { return true; }, 0, Out, bRecord, true);
}

namespace { FAIModelPicker& ModelPicker() { static FAIModelPicker P = nullptr; return P; } }

void SetModelPicker(FAIModelPicker Picker) { ModelPicker() = Picker; }

bool IsAskModel(FName Decision)
{
	const TArray<FOptionDef>* Options = Get().Decisions.Find(Decision);
	return Options && Options->ContainsByPredicate([](const FOptionDef& D) { return D.bAskModel; });
}

FString CandidateKey(const FAICandidate& C)
{
	return FString::Printf(TEXT("%s|%d.%d.%d|%s|%d"), *C.Option.ToString(), (int32)C.Target.Kind, C.Target.Index, C.Target.Generation, *C.Id.ToString(), C.Tile);
}

bool PickAmong(const FXWWorld& World, FPersonHandle Actor, FName Decision, TFunctionRef<bool(const FAICandidate&)> Filter, uint32 SubKey, FAIScored& Out, bool bRecord, bool bBestOnly)
{
	TArray<FAIScored> All;
	{
		// 出候选、打分、筛都只读世界（世界是 const，只写决策记录）：同一对象同一项加成、「本国有没有人用得上」各只算一次；下令（XWCommand::Issue）照常作废（性能，L9c：朝廷挑令每回合 0.9 秒）
		const XWModifiers::FGetCacheScope ModifierCache;
		const XWTastes::FNeedCacheScope NeedCache;
		ScoreAll(World, Actor, Decision, All);
		XW_DIAG_SCOPE("AI: PickAmong filter");   // 性能取样（L9c）
		All.RemoveAll([&Filter](const FAIScored& S) { return !Filter(S.Candidate); });
	}
	FRandomStream Stream = StreamFor(World, Actor, Decision, SubKey);
	int32 PickedIndex = ModelPicker() && IsAskModel(Decision) ? ModelPicker()(World, Actor, Decision, All) : INDEX_NONE;   // 大模型挑过的先照它（L8b-2）
	const bool bModel = All.IsValidIndex(PickedIndex);
	if (!bModel) { PickedIndex = bBestOnly ? All.IndexOfByPredicate([](const FAIScored& S) { return S.Weight > 0.0f; }) : DualUtility(All, Stream); }   // All 已按档、权从高到低排好
	const bool bOk = PickedIndex != INDEX_NONE;
	if (bOk) { Out = All[PickedIndex]; }
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	XWDiag::Count(TEXT("AIDecision"), FName(*(Decision.ToString() + TEXT(".") + (bOk ? Out.Candidate.Option.ToString() : FString(TEXT("None"))))),
		P && P->Civilization.IsSet() ? P->Civilization.Index : INDEX_NONE);   // 长跑 [XW.AI]
	if (!bRecord) { return bOk; }
	FAIRecord R;
	R.Turn = World.GetCurrentTurn();
	R.Decision = Decision;
	R.bModel = bModel;
	if (bModel) { XWDiag::Count(TEXT("AIDecisionModel"), Decision, P && P->Civilization.IsSet() ? P->Civilization.Index : INDEX_NONE); }
	for (const FAIScored& S : All)   // All 已按档、权排好：前 3 名
	{
		if (R.Top.Num() >= 3) { break; }
		R.Top.Add(ToEntry(S));
		if (bOk && R.Chosen == INDEX_NONE && S.Candidate.Option == Out.Candidate.Option && S.Candidate.Target == Out.Candidate.Target && S.Candidate.Id == Out.Candidate.Id) { R.Chosen = R.Top.Num() - 1; }
	}
	if (bOk && R.Chosen == INDEX_NONE) { R.Top.Add(ToEntry(Out)); R.Chosen = R.Top.Num() - 1; }   // 抽到的不在前 3：也记上
	TArray<FAIRecord>& List = World.AIRecords.ByPerson.FindOrAdd(Actor);   // 记录是日志，常量世界里也写（`mutable`）
	List.Add(MoveTemp(R));
	const int32 Keep = FMath::Max(1, FMath::RoundToInt(Threshold(TEXT("AIRecordsPerPerson"))));
	if (List.Num() > Keep) { List.RemoveAt(0, List.Num() - Keep); }
	return bOk;
}

void Describe(const FXWWorld& World, FPersonHandle Person, FName Decision, TArray<FString>& OutLines)
{
	const TArray<FAIRecord>* List = World.AIRecords.ByPerson.Find(Person);
	if (!List) { return; }
	for (const FAIRecord& R : *List)
	{
		if (!Decision.IsNone() && R.Decision != Decision) { continue; }
		OutLines.Add(FString::Printf(TEXT("turn %d %s%s:"), R.Turn, *R.Decision.ToString(), R.bModel ? TEXT(" (model)") : TEXT("")));
		for (int32 I = 0; I < R.Top.Num(); ++I)
		{
			const FAIRecordEntry& E = R.Top[I];
			FString Parts;
			for (const TPair<FName, float>& P : E.Parts) { Parts += FString::Printf(TEXT(" %s %.2f"), *P.Key.ToString(), P.Value); }
			OutLines.Add(FString::Printf(TEXT("  %s %s%s%s rank %d weight %.3f |%s"), I == R.Chosen ? TEXT("*") : TEXT(" "), *E.Option.ToString(),
				E.Target.IsSet() ? *(TEXT(" -> ") + XWNetwork::GetNodeName(World, E.Target)) : TEXT(""), E.Id.IsNone() ? TEXT("") : *(TEXT(" ") + E.Id.ToString()), E.Rank, E.Weight, *Parts));
		}
	}
}

} // namespace XWAIUtility

// 样例决策点（L8c3）：只给开发命令 XW.AI.Try 试挑用，不接进任何树。三种做法各一个没有对象的候选，分数全靠倾向的考量
namespace
{
	void SampleCandidate(const FXWWorld&, FPersonHandle, FName, TArray<FAICandidate>& Out)
	{
		Out.AddDefaulted();
	}

	FXWAIOptionRegistrar GSampleBold(TEXT("Sample"), TEXT("Bold"), &SampleCandidate);
	FXWAIOptionRegistrar GSampleCareful(TEXT("Sample"), TEXT("Careful"), &SampleCandidate);
	FXWAIOptionRegistrar GSampleSocial(TEXT("Sample"), TEXT("Social"), &SampleCandidate);

	/** 对话按意图看的那项倾向给档（L8b-5）：对话在 L3，倾向在这里算，登记给它 */
	struct FDialogueTendency { FDialogueTendency() { XWDialogue::SetTendencyReader(&XWAIUtility::GetTendency); } } GDialogueTendency;
}
