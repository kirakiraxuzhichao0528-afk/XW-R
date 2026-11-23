// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/Personality.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Core/XWText.h"

namespace
{
	constexpr int32 NumFunctions = static_cast<int32>(ECognitiveFunction::Num);

	const TCHAR* FunctionIds[NumFunctions] = { TEXT("Ni"), TEXT("Ne"), TEXT("Si"), TEXT("Se"), TEXT("Ti"), TEXT("Te"), TEXT("Fi"), TEXT("Fe") };
	const TCHAR* TierIds[static_cast<int32>(EPersonalityTier::Num)] = { TEXT("Quick"), TEXT("Standard"), TEXT("Full") };

	bool ParseFunction(const FString& Text, ECognitiveFunction& Out)
	{
		for (int32 F = 0; F < NumFunctions; ++F)
		{
			if (Text == FunctionIds[F]) { Out = static_cast<ECognitiveFunction>(F); return true; }
		}
		return false;
	}

	/** 内倾的功能（Ni Si Ti Fi）；打平时按内外向挑类型要用 */
	bool IsIntroverted(ECognitiveFunction F) { return (static_cast<int32>(F) % 2) == 0; }

	TArray<FPersonalityTypeDef>& Types() { static TArray<FPersonalityTypeDef> T; return T; }
	TArray<FPersonalityQuestion>& Questions() { static TArray<FPersonalityQuestion> T; return T; }
	bool& TypesLoaded() { static bool b = false; return b; }

	/** 倾向表的一行（`AI/Tendencies.csv`） */
	struct FTendencyRow
	{
		float Weights[NumFunctions] = {};
		/** 类型字母是 E / I 时加减（只有外向那一行写） */
		float LetterE = 0.0f;
		float LetterI = 0.0f;
	};
	FTendencyRow (&Tendencies())[static_cast<int32>(ETendency::Num)] { static FTendencyRow T[static_cast<int32>(ETendency::Num)]; return T; }
	bool& TendenciesLoaded() { static bool b = false; return b; }
	bool& QuestionsLoaded() { static bool b = false; return b; }

	void LoadTypes(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Stack"), TEXT("Weight") };
		FXWCsvTable T;
		TArray<FPersonalityTypeDef> Out;
		TypesLoaded() = true;
		if (!XWData::LoadCsv(TEXT("PersonalityTypes.csv"), Required, T, OutErrors)) { Types().Reset(); return; }
		const int32 IdCol = T.FindColumn(TEXT("Id")), StackCol = T.FindColumn(TEXT("Stack")), WeightCol = T.FindColumn(TEXT("Weight"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FPersonalityTypeDef Def;
			const FString Id = T.Get(Row, IdCol).TrimStartAndEnd();
			if (Id.Len() != 4) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" must be four letters like INTJ: ") + Id); continue; }
			Def.Id = FName(*Id);
			TArray<FString> Parts;
			T.Get(Row, StackCol).TrimStartAndEnd().ParseIntoArrayWS(Parts);
			bool bOk = Parts.Num() == 4;
			for (int32 I = 0; bOk && I < 4; ++I) { bOk = ParseFunction(Parts[I], Def.Stack[I]); }
			for (int32 I = 0; bOk && I < 4; ++I) { for (int32 J = I + 1; J < 4; ++J) { bOk &= Def.Stack[I] != Def.Stack[J]; } }
			if (!bOk) { OutErrors.Add(T.Where(Row, TEXT("Stack")) + TEXT(" needs four different functions (Ni Ne Si Se Ti Te Fi Fe)")); continue; }
			if (!XWData::ParseFloat(T, Row, WeightCol, Def.Weight, OutErrors)) { continue; }
			if (Def.Weight < 0.0f) { OutErrors.Add(T.Where(Row, TEXT("Weight")) + TEXT(" must not be negative")); continue; }
			if (Out.ContainsByPredicate([&Def](const FPersonalityTypeDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate Id: ") + Id); continue; }
			Out.Add(Def);
		}
		if (Out.Num() == 0) { OutErrors.Add(TEXT("PersonalityTypes.csv has no usable rows")); }
		Types() = MoveTemp(Out);
	}

	void LoadQuestions(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Target"), TEXT("Kind"), TEXT("Tiers") };
		FXWCsvTable T;
		TArray<FPersonalityQuestion> Out;
		QuestionsLoaded() = true;
		if (!XWData::LoadCsv(TEXT("PersonalityQuestions.csv"), Required, T, OutErrors)) { Questions().Reset(); return; }
		const int32 IdCol = T.FindColumn(TEXT("Id")), TargetCol = T.FindColumn(TEXT("Target")), KindCol = T.FindColumn(TEXT("Kind")), TiersCol = T.FindColumn(TEXT("Tiers"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FPersonalityQuestion Q;
			Q.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			if (Q.Id.IsNone()) { OutErrors.Add(T.Where(Row) + TEXT(" needs Id")); continue; }
			if (Out.ContainsByPredicate([&Q](const FPersonalityQuestion& X) { return X.Id == Q.Id; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate Id: ") + Q.Id.ToString()); continue; }

			const FString Kind = T.Get(Row, KindCol).TrimStartAndEnd();
			if (Kind == TEXT("Normal")) { Q.Kind = EPersonalityQuestionKind::Normal; }
			else if (Kind == TEXT("Grip")) { Q.Kind = EPersonalityQuestionKind::Grip; }
			else if (Kind == TEXT("Attitude")) { Q.Kind = EPersonalityQuestionKind::Attitude; }
			else { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" must be Normal / Grip / Attitude: ") + Kind); continue; }

			const FString Target = T.Get(Row, TargetCol).TrimStartAndEnd();
			if (Q.Kind == EPersonalityQuestionKind::Attitude)
			{
				if (Target == TEXT("E")) { Q.bExtravert = true; }
				else if (Target != TEXT("I")) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" must be E / I for Attitude: ") + Target); continue; }
			}
			else if (!ParseFunction(Target, Q.Function))
			{
				OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" must be one of Ni Ne Si Se Ti Te Fi Fe: ") + Target);
				continue;
			}

			TArray<FString> Tiers;
			T.Get(Row, TiersCol).ParseIntoArray(Tiers, TEXT("|"), true);
			bool bTiersOk = Tiers.Num() > 0;
			for (FString& Tier : Tiers)
			{
				Tier.TrimStartAndEndInline();
				int32 Index = INDEX_NONE;
				for (int32 I = 0; I < static_cast<int32>(EPersonalityTier::Num); ++I) { if (Tier == TierIds[I]) { Index = I; } }
				if (Index == INDEX_NONE) { bTiersOk = false; break; }
				Q.TierMask |= static_cast<uint8>(1u << Index);
			}
			if (!bTiersOk) { OutErrors.Add(T.Where(Row, TEXT("Tiers")) + TEXT(" must list Quick / Standard / Full separated by |")); continue; }

			Q.Prompt = XWData::Text(TEXT("PersonalityQuestions"), Q.Id.ToString(), TEXT("Prompt"), &OutErrors);
			Out.Add(MoveTemp(Q));
		}
		Questions() = MoveTemp(Out);
	}

	void LoadTendencies(TArray<FString>& OutErrors)
	{
		TendenciesLoaded() = true;
		TArray<FString> Required = { TEXT("Id"), TEXT("LetterE"), TEXT("LetterI") };
		for (int32 F = 0; F < NumFunctions; ++F) { Required.Add(FunctionIds[F]); }
		FXWCsvTable T;
		FTendencyRow Out[static_cast<int32>(ETendency::Num)];
		if (!XWData::LoadCsv(TEXT("AI/Tendencies.csv"), Required, T, OutErrors)) { return; }
		TSet<int32> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			ETendency Kind = ETendency::Num;
			if (!XWData::ParseEnumCell(T, Row, TEXT("Id"), &GetTendencyId, Kind, OutErrors)) { continue; }
			FTendencyRow& R = Out[static_cast<int32>(Kind)];
			Seen.Add(static_cast<int32>(Kind));
			for (int32 F = 0; F < NumFunctions; ++F) { XWData::ParseFloat(T, Row, T.FindColumn(FunctionIds[F]), R.Weights[F], OutErrors); }
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("LetterE")), R.LetterE, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("LetterI")), R.LetterI, OutErrors);
		}
		for (int32 K = 0; K < static_cast<int32>(ETendency::Num); ++K) { if (!Seen.Contains(K)) { OutErrors.Add(FString::Printf(TEXT("AI/Tendencies.csv missing %s"), GetTendencyId(static_cast<ETendency>(K)))); } }
		for (int32 K = 0; K < static_cast<int32>(ETendency::Num); ++K) { Tendencies()[K] = Out[K]; }
	}

	void EnsureTendencies()
	{
		if (TendenciesLoaded()) { return; }
		TArray<FString> Errors;
		LoadTendencies(Errors);
		XWData::LogErrors(TEXT("Tendencies"), Errors);
	}

	void EnsureTypes()
	{
		if (TypesLoaded()) { return; }
		TArray<FString> Errors;
		LoadTypes(Errors);
		XWData::LogErrors(TEXT("PersonalityTypes"), Errors);
	}

	void EnsureQuestions()
	{
		if (QuestionsLoaded()) { return; }
		TArray<FString> Errors;
		LoadQuestions(Errors);
		XWData::LogErrors(TEXT("PersonalityQuestions"), Errors);
	}

	FXWDataTableRegistrar GPersonalityTypes(TEXT("PersonalityTypes"), [](TArray<FString>& OutErrors) { LoadTypes(OutErrors); });
	FXWDataTableRegistrar GTendencies(TEXT("Tendencies"), [](TArray<FString>& OutErrors) { LoadTendencies(OutErrors); });
	FXWDataTableRegistrar GPersonalityQuestions(TEXT("PersonalityQuestions"), [](TArray<FString>& OutErrors) { LoadQuestions(OutErrors); });
	FXWTextRefreshRegistrar GPersonalityText([]()   // 切语言时重填题目文字
	{
		for (FPersonalityQuestion& Q : Questions()) { Q.Prompt = XWData::Text(TEXT("PersonalityQuestions"), Q.Id.ToString(), TEXT("Prompt")); }
	});

	/** Pearson 相关：拿形状比，不管整体偏高还是偏低（有人作答时整体偏高或偏低，不该影响是哪一型） */
	float Correlate(const float (&A)[NumFunctions], const float (&B)[NumFunctions])
	{
		float MeanA = 0.0f, MeanB = 0.0f;
		for (int32 I = 0; I < NumFunctions; ++I) { MeanA += A[I]; MeanB += B[I]; }
		MeanA /= NumFunctions;
		MeanB /= NumFunctions;
		float Cov = 0.0f, VarA = 0.0f, VarB = 0.0f;
		for (int32 I = 0; I < NumFunctions; ++I)
		{
			Cov += (A[I] - MeanA) * (B[I] - MeanB);
			VarA += FMath::Square(A[I] - MeanA);
			VarB += FMath::Square(B[I] - MeanB);
		}
		return (VarA > KINDA_SMALL_NUMBER && VarB > KINDA_SMALL_NUMBER) ? Cov / FMath::Sqrt(VarA * VarB) : 0.0f;
	}
}

const TCHAR* GetCognitiveFunctionId(ECognitiveFunction Function)
{
	return static_cast<int32>(Function) < NumFunctions ? FunctionIds[static_cast<int32>(Function)] : TEXT("None");
}

const TCHAR* GetCognitiveFunctionName(ECognitiveFunction Function)
{
	if (static_cast<int32>(Function) >= NumFunctions) { return XWText::Ptr(TEXT("Enum.EPersonalityAxis.Default")); }
	return XWText::Ptr(*(FString(TEXT("Enum.ECognitiveFunction.")) + FunctionIds[static_cast<int32>(Function)]));
}

const TCHAR* GetTendencyId(ETendency Tendency)
{
	static const TCHAR* Ids[static_cast<int32>(ETendency::Num)] = { TEXT("Extraversion"), TEXT("Boldness"), TEXT("Compassion"), TEXT("Greed"), TEXT("Honor"),
		TEXT("Rationality"), TEXT("Vengeance"), TEXT("Curiosity"), TEXT("Ambition"), TEXT("Deference"), TEXT("Warmth") };
	return static_cast<int32>(Tendency) < static_cast<int32>(ETendency::Num) ? Ids[static_cast<int32>(Tendency)] : TEXT("None");
}

const TCHAR* GetPersonalityTierId(EPersonalityTier Tier)
{
	return static_cast<int32>(Tier) < static_cast<int32>(EPersonalityTier::Num) ? TierIds[static_cast<int32>(Tier)] : TEXT("None");
}

FString FPersonality::GetLetters() const
{
	return Type.IsNone() ? FString(TEXT("????")) : Type.ToString();
}

float FPersonality::Get(EPersonalityAxis Axis) const
{
	const FString Letters = Type.IsNone() ? FString() : Type.ToString();
	if (Letters.Len() != 4) { return 0.0f; }
	// 正的一端：E、N、F、P（照 EPersonalityAxis 的注释）
	static const TCHAR Positive[] = { TEXT('E'), TEXT('N'), TEXT('F'), TEXT('P') };
	const int32 Index = static_cast<int32>(Axis);
	if (Index < 0 || Index >= 4) { return 0.0f; }
	return Letters[Index] == Positive[Index] ? 1.0f : -1.0f;
}

namespace XWPersonality
{
const TArray<FPersonalityTypeDef>& GetTypes()
{
	EnsureTypes();
	return Types();
}

const FPersonalityTypeDef* FindType(FName Id)
{
	return GetTypes().FindByPredicate([Id](const FPersonalityTypeDef& T) { return T.Id == Id; });
}

void GetQuestions(EPersonalityTier Tier, TArray<const FPersonalityQuestion*>& Out)
{
	EnsureQuestions();
	Out.Reset();
	const uint8 Bit = static_cast<uint8>(1u << static_cast<int32>(Tier));
	TArray<const FPersonalityQuestion*> Groups[NumFunctions + 1];   // 八个功能 + 内外向
	for (const FPersonalityQuestion& Q : Questions())
	{
		if (Q.TierMask & Bit) { Groups[Q.Kind == EPersonalityQuestionKind::Attitude ? NumFunctions : static_cast<int32>(Q.Function)].Add(&Q); }
	}
	for (int32 Round = 0; ; ++Round)
	{
		bool bAny = false;
		for (const TArray<const FPersonalityQuestion*>& Group : Groups)
		{
			if (Round < Group.Num()) { Out.Add(Group[Round]); bAny = true; }
		}
		if (!bAny) { break; }
	}
}

float GetTendencyScore(const FPersonality& P, ETendency Tendency, ECognitiveFunction Gripped, float GripBoost, bool bLetters)
{
	if (Tendency == ETendency::Num) { return 50.0f; }
	EnsureTendencies();
	const FTendencyRow& Row = Tendencies()[static_cast<int32>(Tendency)];
	float V = 50.0f;
	for (int32 F = 0; F < NumFunctions; ++F)
	{
		float Score = P.Functions[F];
		if (F == static_cast<int32>(Gripped)) { Score = FMath::Min(100.0f, Score + GripBoost); }
		V += Row.Weights[F] * (Score - 50.0f);
	}
	if (bLetters)
	{
		const FString Letters = P.GetLetters();
		if (Letters.StartsWith(TEXT("E"))) { V += Row.LetterE; }
		else if (Letters.StartsWith(TEXT("I"))) { V += Row.LetterI; }
	}
	return FMath::Clamp(V, 0.0f, 100.0f);
}

float GetTrait(const FPersonality& P, ETendency Tendency)
{
	const FPersonalityParams& Params = XWParams::Get<FPersonalityParams>();
	return Params.TraitBase + Params.TraitSpan * GetTendencyScore(P, Tendency, ECognitiveFunction::Num, 0.0f, false) / 100.0f;
}

FString DescribeStack(const FPersonality& Personality)
{
	const FPersonalityTypeDef* Type = FindType(Personality.Type);
	if (!Type) { return FString(); }
	FString Out;
	for (int32 I = 0; I < 4; ++I)
	{
		if (I > 0) { Out += TEXT(" › "); }
		Out += GetCognitiveFunctionName(Type->Stack[I]);
	}
	return Out;
}

FString DescribeDominant(const FPersonality& Personality, bool bStress)
{
	const FPersonalityTypeDef* Type = FindType(Personality.Type);
	if (!Type) { return FString(); }
	return XWText::Str(*FString::Printf(TEXT("Personality.Function.%s.%s"), GetCognitiveFunctionId(Type->Stack[0]), bStress ? TEXT("Stress") : TEXT("Trait")));
}

void GetTemplate(const FPersonalityTypeDef& Type, float (&Out)[NumFunctions])
{
	const FPersonalityParams& P = XWParams::Get<FPersonalityParams>();
	for (float& V : Out) { V = P.ShadowBase; }
	const float Base[4] = { P.DominantBase, P.AuxiliaryBase, P.TertiaryBase, P.InferiorBase };
	for (int32 I = 0; I < 4; ++I) { Out[static_cast<int32>(Type.Stack[I])] = Base[I]; }
}

FString DescribeForPrompt(const FPersonality& Personality)
{
	const FPersonalityTypeDef* Type = FindType(Personality.Type);
	if (!Type) { return Personality.GetLetters(); }
	FString Stack;
	for (int32 I = 0; I < 4; ++I)
	{
		if (I > 0) { Stack += TEXT(" -> "); }
		Stack += GetCognitiveFunctionName(Type->Stack[I]);
	}
	const FString Dominant = GetCognitiveFunctionId(Type->Stack[0]);
	FFormatNamedArguments Args;
	Args.Add(TEXT("Type"), FText::FromName(Type->Id));
	Args.Add(TEXT("Stack"), FText::FromString(Stack));
	Args.Add(TEXT("Trait"), XWText::Get(*FString::Printf(TEXT("Personality.Function.%s.Trait"), *Dominant)));
	Args.Add(TEXT("Stress"), XWText::Get(*FString::Printf(TEXT("Personality.Function.%s.Stress"), *Dominant)));
	return XWText::StrF(TEXT("Prompt.Personality"), Args);
}

FName MatchType(const float (&Functions)[NumFunctions], float AttitudeLean)
{
	const TArray<FPersonalityTypeDef>& All = GetTypes();
	FName Best;
	float BestScore = -2.0f;
	for (const FPersonalityTypeDef& Type : All)
	{
		float Template[NumFunctions];
		GetTemplate(Type, Template);
		float Fit = Correlate(Functions, Template);
		// 打平时按内外向：主导功能是外倾的型配偏外向的人（只够分开打平，不压过八维本身）
		const bool bExtraverted = !IsIntroverted(Type.Stack[0]);
		Fit += (bExtraverted ? AttitudeLean : -AttitudeLean) * 1e-4f;
		if (Fit > BestScore + 1e-6f) { BestScore = Fit; Best = Type.Id; }
	}
	return Best;
}

FPersonality Score(EPersonalityTier Tier, const TArray<int32>& Answers)
{
	TArray<const FPersonalityQuestion*> Qs;
	GetQuestions(Tier, Qs);

	// 照 TypeJung：平时题 0~4 求平均；压力题反向（4 − 答）求平均；有压力题时七成平时、三成压力
	float NormalSum[NumFunctions] = {}, GripSum[NumFunctions] = {};
	int32 NormalCount[NumFunctions] = {}, GripCount[NumFunctions] = {};
	float Lean = 0.0f;
	for (int32 I = 0; I < Qs.Num() && I < Answers.Num(); ++I)
	{
		const int32 A = Answers[I];
		if (A < 0) { continue; }
		const float V = static_cast<float>(FMath::Clamp(A, 0, 4));
		const FPersonalityQuestion& Q = *Qs[I];
		switch (Q.Kind)
		{
		case EPersonalityQuestionKind::Normal: NormalSum[static_cast<int32>(Q.Function)] += V; ++NormalCount[static_cast<int32>(Q.Function)]; break;
		case EPersonalityQuestionKind::Grip: GripSum[static_cast<int32>(Q.Function)] += 4.0f - V; ++GripCount[static_cast<int32>(Q.Function)]; break;
		case EPersonalityQuestionKind::Attitude: Lean += Q.bExtravert ? (V - 2.0f) : (2.0f - V); break;
		}
	}

	FPersonality Out;
	for (int32 F = 0; F < NumFunctions; ++F)
	{
		const float Normal = NormalCount[F] > 0 ? NormalSum[F] / NormalCount[F] : 2.0f;
		const float Value = GripCount[F] > 0 ? Normal * 0.7f + (GripSum[F] / GripCount[F]) * 0.3f : Normal;
		Out.Functions[F] = FMath::Clamp(Value / 4.0f * 100.0f, 0.0f, 100.0f);
	}
	Out.Type = MatchType(Out.Functions, Lean);
	return Out;
}

FPersonality Roll(FRandomStream& Parent)
{
	// 子流：从外面的流只取 1 个数，里面掷多少次都不影响外面（`Core/XWRandom.h`）
	FRandomStream Stream = XWRandom::Child(Parent);
	const TArray<FPersonalityTypeDef>& All = GetTypes();
	FPersonality Out;
	if (All.Num() == 0) { return Out; }

	float Total = 0.0f;
	for (const FPersonalityTypeDef& T : All) { Total += T.Weight; }
	const float Pick = Stream.FRandRange(0.0f, FMath::Max(Total, KINDA_SMALL_NUMBER));
	const FPersonalityTypeDef* Chosen = &All.Last();
	float Acc = 0.0f;
	for (const FPersonalityTypeDef& T : All)
	{
		Acc += T.Weight;
		if (Pick < Acc) { Chosen = &T; break; }
	}

	const float Noise = XWParams::Get<FPersonalityParams>().Noise;
	GetTemplate(*Chosen, Out.Functions);
	for (float& V : Out.Functions)
	{
		V = FMath::Clamp(V + Stream.FRandRange(-Noise, Noise), 0.0f, 100.0f);
	}
	Out.Type = Chosen->Id;

	return Out;
}
}

FArchive& operator<<(FArchive& Ar, FPersonality& P)
{
	for (float& Value : P.Functions)
	{
		Ar << Value;
	}
	Ar << P.Type;
	return Ar;
}
