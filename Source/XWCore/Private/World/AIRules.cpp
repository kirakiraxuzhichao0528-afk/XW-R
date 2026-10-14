// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AIRules.h"

#include "Core/XWData.h"
#include "Entity/CivilizationTypes.h"
#include "Misc/DefaultValueHelper.h"
#include "Entity/DistrictTypes.h"
#include "Progress/ProgressTypes.h"
#include "World/Creeds.h"
#include "World/YieldTypes.h"
#include "Core/XWText.h"

namespace XWAIRules
{

namespace
{
	const TCHAR* File = TEXT("AIRules.csv");

	/** 类别 → 键 → 值 */
	TMap<FString, TMap<FName, float>>& Storage() { static TMap<FString, TMap<FName, float>> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	const TCHAR* const Kinds[] = { TEXT("ResearchUnlock"), TEXT("ResearchBonus"), TEXT("YieldWeight"), TEXT("DistrictPriority"), TEXT("CreedDirection"), TEXT("Threshold") };
	const TCHAR* const Thresholds[] = { TEXT("PeaceWarWeariness"), TEXT("DelegationGoldReserve"), TEXT("RepairScore"), TEXT("WonderScore"), TEXT("HousingTightWeight"),
		TEXT("HousingLooseWeight"), TEXT("WallBonus"), TEXT("ProjectReserveMultiple"), TEXT("BuyTileGoldReserve"), TEXT("BuyTileMinScore"), TEXT("ResourceBonus"), TEXT("PurgeMaxRatio"),
		TEXT("OutworkPopulationRatio"), TEXT("MinStayInCity"), TEXT("RetreatEnemyDistance"), TEXT("ImproveMinGain"), TEXT("WorkedTileBonus"), TEXT("BuildersPerCity"), TEXT("JobMaxWait"),
		TEXT("SettleMinPopulation"), TEXT("SettleMaxDistance"), TEXT("SettleDistanceDiscount"), TEXT("SettleMinScore"), TEXT("MaxSettlers"), TEXT("SpecialistMinNetGain"),
		TEXT("MaxExplorers"), TEXT("ExploreMaxDistance"), TEXT("TreasureMapStockCap"), TEXT("HillExploreMinDivinity"),
		TEXT("MaxPreachers"), TEXT("PreachMaxDistance"),
		TEXT("MaxTrialTeams"), TEXT("TrialMaxDistance"), TEXT("TrialMinSuccessRate"), TEXT("TrialMaxLossStreak"), TEXT("EquipmentStockCap"),
		TEXT("ExpeditionSizeTier1"), TEXT("ExpeditionSizeTier2"), TEXT("ExpeditionSizeTier3"), TEXT("EnemyGroupRange"),
		TEXT("MaxRescuers"), TEXT("RescueMaxDistance"),
		TEXT("MaxExpeditions"), TEXT("ExpeditionMaxDistance"), TEXT("CityMonsterRange"), TEXT("ExpeditionMaxTurns"), TEXT("ExpeditionGatherDistance"), TEXT("ExpeditionHuntNestMothers"),
		TEXT("ThoughtMaxChars"), TEXT("CandidateTileCap"), TEXT("MaxDirections"), TEXT("ElitesPerCity"), TEXT("EliteCandidatesPerKind"), TEXT("MemoriesPerPerson"), TEXT("DigestEntries"), TEXT("MemoryMaxChars"), TEXT("MaxStoryRoutes"), TEXT("PrayerReserveMultiple") };

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Key"), TEXT("Value") };
		TMap<FString, TMap<FName, float>> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		const int32 KindCol = T.FindColumn(TEXT("Kind"));
		const int32 KeyCol = T.FindColumn(TEXT("Key"));
		const int32 ValueCol = T.FindColumn(TEXT("Value"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Kind = T.Get(Row, KindCol);
			const FString Key = T.Get(Row, KeyCol);
			float Value = 0.0f;
			if (!XWData::ParseFloat(T, Row, ValueCol, Value, OutErrors)) { continue; }
			bool bKnownKind = false;
			for (const TCHAR* K : Kinds) { if (Kind == K) { bKnownKind = true; } }
			if (!bKnownKind) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" unknown kind: ") + Kind); continue; }
			if (Kind == TEXT("ResearchUnlock"))
			{
				bool bType = false;
				for (int32 U = 0; U < (int32)EUnlockType::Num; ++U) { if (Key == GetUnlockTypeId((EUnlockType)U)) { bType = true; } }
				if (!bType) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" is not an unlock type Id: ") + Key); continue; }
			}
			if (Kind == TEXT("YieldWeight"))
			{
				bool bYield = false;
				for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { if (Key == GetYieldId((EYieldType)Y)) { bYield = true; } }
				if (!bYield) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" is not a yield Id: ") + Key); continue; }
			}
			if (Kind == TEXT("DistrictPriority"))
			{
				bool bDistrict = false;
				for (int32 D = 0; D < (int32)EDistrictType::Num; ++D) { if (Key == GetDistrictTypeId((EDistrictType)D)) { bDistrict = true; } }
				if (!bDistrict) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" is not a district Id: ") + Key); continue; }
			}
			if (Kind == TEXT("CreedDirection"))
			{
				bool bDirection = false;
				for (int32 D = 0; D < (int32)ECreedDirection::Num; ++D) { if (Key == GetCreedDirectionId((ECreedDirection)D)) { bDirection = true; } }
				if (!bDirection) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" is not a creed direction (Output / City / Faith): ") + Key); continue; }
			}
			if (Key.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" is empty")); continue; }
			TMap<FName, float>& Section = Out.FindOrAdd(Kind);
			if (Section.Contains(FName(*Key))) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" duplicate: ") + Key); continue; }
			Section.Add(FName(*Key), Value);
		}
		for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)   // 产出权重七项一行不能少（市民分配、扩边、城主都靠它，H-20）
		{
			const TMap<FName, float>* Section = Out.Find(TEXT("YieldWeight"));
			if (!Section || !Section->Contains(FName(GetYieldId((EYieldType)Y)))) { OutErrors.Add(FString::Printf(TEXT("%s missing YieldWeight %s"), File, GetYieldId((EYieldType)Y))); }
		}
		for (const TCHAR* Key : Thresholds)
		{
			const TMap<FName, float>* Section = Out.Find(TEXT("Threshold"));
			if (!Section || !Section->Contains(FName(Key))) { OutErrors.Add(FString::Printf(TEXT("%s missing Threshold %s"), File, Key)); }
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("AIRules"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const TMap<FString, TMap<FName, float>>& Get()
	{
		if (!Loaded())
		{
			TArray<FString> Errors;
			Load(Errors);
			XWData::LogErrors(TEXT("AIRules"), Errors);
		}
		return Storage();
	}

	// ---- 方针表（AI/Directions.csv，g5d） ----

	const TCHAR* DirectionFile = TEXT("AI/Directions.csv");

	TArray<FDirectionDef>& DirectionStorage() { static TArray<FDirectionDef> Table; return Table; }
	bool& DirectionsLoaded() { static bool b = false; return b; }

	/** 「产出权重 食物 ×1.3」→ 一项调整；不对返回 false 并写原因 */
	bool ParseAdjust(const FString& Text, FDirectionAdjust& Out, FString& OutWhy)
	{
		TArray<FString> Parts;
		Text.ParseIntoArrayWS(Parts);
		if (Parts.Num() != 3) { OutWhy = TEXT("write it as \"Kind Key ×1.3\" or \"Threshold Key +1\", three parts separated by spaces"); return false; }
		Out.Kind = Parts[0];
		Out.Key = FName(*Parts[1]);
		FString Number = Parts[2];
		if (Number.StartsWith(TEXT("×")) || Number.StartsWith(TEXT("*"))) { Out.bMultiply = true; Number.RightChopInline(1); }
		else if (Number.StartsWith(TEXT("+"))) { Out.bMultiply = false; Number.RightChopInline(1); }
		else if (Number.StartsWith(TEXT("-"))) { Out.bMultiply = false; }
		else { OutWhy = TEXT("the third part must start with × / * / + / -"); return false; }
		if (!FDefaultValueHelper::ParseFloat(Number, Out.Value)) { OutWhy = TEXT("not a number: ") + Parts[2]; return false; }

		bool bKnownKind = false;
		for (const TCHAR* K : Kinds) { if (Out.Kind == K) { bKnownKind = true; } }
		if (!bKnownKind) { OutWhy = TEXT("unknown kind: ") + Out.Kind; return false; }
		if (Out.Kind == TEXT("Threshold") && !GetDirectionThresholds().Contains(Parts[1]))
		{
			OutWhy = TEXT("this threshold cannot be adjusted by a direction: ") + Parts[1] + TEXT(" (allowed: ") + FString::Join(GetDirectionThresholds(), TEXT(" / ")) + TEXT(")");
			return false;
		}
		const TMap<FName, float>* Section = Get().Find(Out.Kind);
		if (!Section || !Section->Contains(Out.Key)) { OutWhy = FString::Printf(TEXT("AIRules.csv has no %s %s"), *Out.Kind, *Parts[1]); return false; }
		return true;
	}

	void LoadDirections(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Note"), TEXT("Adjust") };
		TArray<FDirectionDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(DirectionFile, Required, T, OutErrors);
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 NoteCol = T.FindColumn(TEXT("Note"));
		const int32 AdjustCol = T.FindColumn(TEXT("Adjust"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FDirectionDef Def;
			Def.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			Def.Name = XWData::Text(TEXT("Directions"), Def.Id.ToString(), TEXT("Name"), &OutErrors);
			Def.Note = T.Get(Row, NoteCol);
			if (Def.Id.IsNone() || Def.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" Id and Name must not be empty")); continue; }
			if (Out.ContainsByPredicate([&Def](const FDirectionDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate: ") + Def.Id.ToString()); continue; }
			TArray<FString> Items;
			XWData::SplitList(T.Get(Row, AdjustCol), Items);
			bool bOk = Items.Num() > 0;
			if (!bOk) { OutErrors.Add(T.Where(Row, TEXT("Adjust")) + TEXT(" needs at least one item")); }
			for (const FString& Item : Items)
			{
				FDirectionAdjust A;
				FString Why;
				if (!ParseAdjust(Item, A, Why)) { OutErrors.Add(T.Where(Row, TEXT("Adjust")) + TEXT(" \"") + Item + TEXT("\" ") + Why); bOk = false; continue; }
				Def.Adjusts.Add(A);
			}
			if (!bOk) { continue; }
			Def.AdjustText = FString::Join(Items, *XWText::Str(TEXT("Common.ListSep")));
			Out.Add(MoveTemp(Def));
		}
		DirectionStorage() = MoveTemp(Out);
		DirectionsLoaded() = true;
	}

	FXWDataTableRegistrar GDirectionTable(TEXT("AIDirections"), [](TArray<FString>& OutErrors) { LoadDirections(OutErrors); });
	FXWTextRefreshRegistrar GDirectionText([]() { for (FDirectionDef& D : DirectionStorage()) { D.Name = XWData::Text(TEXT("Directions"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

	/** 按文明的方针调一个值：没定方针、或方针里没有这一项，原样返回（长跑不开大模型时一个字都不变） */
	float Adjust(const TCHAR* Kind, FName Key, float Base, const FCivilization* Civ)
	{
		if (!Civ || Civ->Directions.Num() == 0) { return Base; }
		float Mul = 1.0f, Add = 0.0f;
		bool bAny = false;
		for (FName Id : Civ->Directions)
		{
			const FDirectionDef* Def = FindDirection(Id);
			if (!Def) { continue; }
			for (const FDirectionAdjust& A : Def->Adjusts)
			{
				if (A.Key != Key || A.Kind != Kind) { continue; }
				bAny = true;
				if (A.bMultiply) { Mul *= A.Value; } else { Add += A.Value; }
			}
		}
		return bAny ? Base * Mul + Add : Base;
	}
}

float GetWeight(const TCHAR* Kind, FName Key, float Default, const FCivilization* Civ)
{
	const TMap<FName, float>* Section = Get().Find(Kind);
	const float* Value = Section ? Section->Find(Key) : nullptr;
	return Adjust(Kind, Key, Value ? *Value : Default, Civ);
}

float WeightedYield(const FYields& Yields, const FCivilization* Civ)
{
	float V = 0.0f;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { V += Yields.Get((EYieldType)Y) * GetWeight(TEXT("YieldWeight"), FName(GetYieldId((EYieldType)Y)), 0.0f, Civ); }
	return V;
}

float GetThreshold(const TCHAR* Key, const FCivilization* Civ)
{
	return GetWeight(TEXT("Threshold"), FName(Key), 0.0f, Civ);   // 缺了加载时已报错
}

const TArray<FDirectionDef>& GetDirections()
{
	if (!DirectionsLoaded())
	{
		TArray<FString> Errors;
		LoadDirections(Errors);
		XWData::LogErrors(TEXT("AIDirections"), Errors);
	}
	return DirectionStorage();
}

const FDirectionDef* FindDirection(FName Id)
{
	return GetDirections().FindByPredicate([Id](const FDirectionDef& D) { return D.Id == Id; });
}

namespace
{
	// ---- 交战姿态表（AI/Tactics.csv，g6a） ----

	const TCHAR* TacticFile = TEXT("AI/Tactics.csv");

	TArray<FTacticDef>& TacticStorage() { static TArray<FTacticDef> Table; return Table; }
	bool& TacticsLoaded() { static bool b = false; return b; }

	void LoadTactics(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Note"), TEXT("Fight"), TEXT("Retreat"), TEXT("CityRange") };
		TArray<FTacticDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TacticFile, Required, T, OutErrors);
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 NoteCol = T.FindColumn(TEXT("Note"));
		const int32 FightCol = T.FindColumn(TEXT("Fight"));
		const int32 RetreatCol = T.FindColumn(TEXT("Retreat"));
		const int32 RangeCol = T.FindColumn(TEXT("CityRange"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FTacticDef Def;
			Def.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			Def.Name = XWData::Text(TEXT("Tactics"), Def.Id.ToString(), TEXT("Name"), &OutErrors);
			Def.Note = T.Get(Row, NoteCol);
			if (Def.Id.IsNone() || Def.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" Id and Name must not be empty")); continue; }
			if (Out.ContainsByPredicate([&Def](const FTacticDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate: ") + Def.Id.ToString()); continue; }
			const FString Fight = T.Get(Row, FightCol).TrimStartAndEnd();
			if (Fight == TEXT("Yes")) { Def.bFight = true; }
			else if (Fight == TEXT("No")) { Def.bFight = false; }
			else { OutErrors.Add(T.Where(Row, TEXT("Fight")) + TEXT(" must be Yes / No: ") + Fight); continue; }
			const FString Retreat = T.Get(Row, RetreatCol).TrimStartAndEnd();
			if (Retreat == TEXT("Rule")) { Def.Retreat = ETacticRetreat::Rule; }
			else if (Retreat == TEXT("Never")) { Def.Retreat = ETacticRetreat::Never; }
			else if (Retreat == TEXT("Always")) { Def.Retreat = ETacticRetreat::Always; }
			else { OutErrors.Add(T.Where(Row, TEXT("Retreat")) + TEXT(" must be Rule / Never / Always: ") + Retreat); continue; }
			if (!T.Get(Row, RangeCol).TrimStartAndEnd().IsEmpty() && !XWData::ParseInt(T, Row, RangeCol, Def.CityRange, OutErrors)) { continue; }
			Out.Add(MoveTemp(Def));
		}
		if (!Out.ContainsByPredicate([](const FTacticDef& D) { return D.Id == FName(TEXT("Rule")); })) { OutErrors.Add(FString::Printf(TEXT("%s missing the Rule row: used when only a focus target is chosen"), TacticFile)); }
		TacticStorage() = MoveTemp(Out);
		TacticsLoaded() = true;
	}

	FXWDataTableRegistrar GTacticTable(TEXT("AITactics"), [](TArray<FString>& OutErrors) { LoadTactics(OutErrors); });
	FXWTextRefreshRegistrar GTacticText([]() { for (FTacticDef& D : TacticStorage()) { D.Name = XWData::Text(TEXT("Tactics"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FTacticDef>& GetTactics()
{
	if (!TacticsLoaded())
	{
		TArray<FString> Errors;
		LoadTactics(Errors);
		XWData::LogErrors(TEXT("AITactics"), Errors);
	}
	return TacticStorage();
}

const FTacticDef* FindTactic(FName Id)
{
	return GetTactics().FindByPredicate([Id](const FTacticDef& D) { return D.Id == Id; });
}

const TArray<FString>& GetDirectionThresholds()
{
	// 调用点传了文明的那几条（Rules.cpp）；要加先去调用点传文明
	static const TArray<FString> Keys = { TEXT("SettleMinPopulation"), TEXT("MaxSettlers"), TEXT("MaxPreachers"), TEXT("BuyTileGoldReserve"),
		TEXT("MaxExpeditions"), TEXT("EquipmentStockCap"), TEXT("WallBonus") };
	return Keys;
}

} // namespace XWAIRules
