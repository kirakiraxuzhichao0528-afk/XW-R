// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AIRules.h"

#include "Core/XWData.h"
#include "Entity/CivilizationTypes.h"
#include "Misc/DefaultValueHelper.h"
#include "Entity/DistrictTypes.h"
#include "Progress/ProgressTypes.h"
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

	const TCHAR* const Kinds[] = { TEXT("ResearchUnlock"), TEXT("ResearchBonus"), TEXT("ResearchEffect"), TEXT("YieldWeight"), TEXT("DistrictPriority"), TEXT("Threshold"), TEXT("RegimeLean") };
	const TCHAR* const Thresholds[] = { TEXT("AimFewCitiesTwo"), TEXT("AimFewCitiesUpTo"), TEXT("AimFewCitiesSome"), TEXT("AimScienceShareScale"), TEXT("AimTreasuryLowGold"), TEXT("AimThreatPerWar"), TEXT("AimThreatPerNest"), TEXT("BargainGiftCost"), TEXT("BargainPromiseCost"), TEXT("BargainOtherCost"), TEXT("RescriptDistrustWeight"), TEXT("RescriptJealousLine"), TEXT("RescriptMarriageBase"), TEXT("RescriptMarriageWarmth"), TEXT("ReliefRichShare"), TEXT("ReliefPoorWill"), TEXT("RescriptPlanBase"), TEXT("RescriptPlanRationality"), TEXT("RescriptForeignNoWill"), TEXT("SchemeConvertShare"), TEXT("RescriptDefaultWill"), TEXT("DefiedBadness"), TEXT("RewardFondLine"), TEXT("RewardLargeFondLine"), TEXT("WorthyOfficialValue"), TEXT("WorthyColdGraceLine"), TEXT("WorthyColdValue"), TEXT("FavorFondLine"), TEXT("UnfavorGrudgeLine"), TEXT("UnfavorDistrustLine"), TEXT("SummonFondLine"), TEXT("SummonDesireLine"), TEXT("DemoteHateLine"), TEXT("DemoteGrudgeLine"), TEXT("ExecuteGrudgeLine"), TEXT("ExecuteDefiedGrudgeLine"), TEXT("ImprisonGrudgeLine"), TEXT("DockPayHateLine"), TEXT("SecretMemorialGraceLine"), TEXT("PermitJealousLine"), TEXT("ForbidGrudgeLine"), TEXT("ForbidJealousLine"), TEXT("SeparateJealousLine"), TEXT("ArrangeAffectionLine"), TEXT("ReplaceHateLine"), TEXT("ReplaceGrudgeLine"), TEXT("EnfeoffFondLine"), TEXT("PrivyGrantShare"), TEXT("InspectDistrustLine"), TEXT("InspectHateLine"), TEXT("TrainingDivinityShare"), TEXT("TrainingDivinityMax"), TEXT("WatchDistrustLine"), TEXT("BribeGoldMargin"), TEXT("DeceiveTurnsLeft"), TEXT("DeceiveProgressLine"), TEXT("DeceiveHonorLine"), TEXT("LoanGoldShare"), TEXT("AidGoldShare"), TEXT("ForeignGoldMin"), TEXT("PressureGoldShare"), TEXT("MarriageAllianceDesireLine"), TEXT("RansomGoldMargin"), TEXT("RegimeFewCities"), TEXT("RegimeManyCitiesFactor"), TEXT("PeaceWarWeariness"), TEXT("DelegationGoldReserve"), TEXT("RepairScore"), TEXT("WonderScore"), TEXT("HousingTightWeight"), TEXT("UnrestSerenityWeight"), TEXT("ExploreSiteMaxDistance"), TEXT("ExploreSiteMinChance"), TEXT("ExploreClueWeight"), TEXT("MaxExploreTeams"), TEXT("PromoteNeedExtraExplorers"), TEXT("PromoteNeedExtraMaps"), TEXT("NestClearCityDistance"), TEXT("GoalJobLean"), TEXT("GoalRisePromoteWish"), TEXT("PromotePairLook"), TEXT("EquipmentStockFloor"), TEXT("ImproveStrategicBonus"), TEXT("ImproveLuxuryBonus"), TEXT("GearEmptySlotReserve"), TEXT("CherishedStayDistance"), TEXT("ModelCandidatesShown"), TEXT("ModelPeoplePerAsk"),
		TEXT("HousingLooseWeight"), TEXT("WallBonus"), TEXT("ProjectReserveMultiple"), TEXT("BuyTileGoldReserve"), TEXT("BuyTileMinScore"), TEXT("ResourceBonus"), TEXT("PurgeMaxRatio"),
		TEXT("OutworkPopulationRatio"), TEXT("MinStayInCity"), TEXT("RetreatEnemyDistance"), TEXT("ImproveMinGain"), TEXT("WorkedTileBonus"), TEXT("BuildersPerCity"), TEXT("JobMaxWait"),
		TEXT("SettleMinPopulation"), TEXT("SettleMaxDistance"), TEXT("SettleDistanceDiscount"), TEXT("SettleMinScore"), TEXT("MaxSettlers"), TEXT("SpecialistMinNetGain"),
		TEXT("MaxExplorers"), TEXT("ExploreMaxDistance"), TEXT("TreasureMapStockCap"), TEXT("AppeasementStockCap"), TEXT("AppeasementGearCap"), TEXT("CraftPromoteReserve"), TEXT("HillExploreMinDivinity"), TEXT("BlueprintCopyStock"),
		TEXT("TradeNeedSelfPromote"), TEXT("TradeNeedCarePerPoint"), TEXT("TradeCareLine"), TEXT("TradeNeedCivPromote"), TEXT("TradeNeedGearMax"), TEXT("TradeNeedCraftLack"), TEXT("TradeNeedLuxuryPerSerenity"), TEXT("TradeNeedLikerShare"), TEXT("TradeNeedBlueprintPerGrade"), TEXT("TradeNeedHoard"), TEXT("TradeLuxuryKeep"), TEXT("TradeBidGoldShare"),   // 交易与拍卖（L9c）
		TEXT("MaxPreachers"), TEXT("PreachMaxDistance"),
		TEXT("MaxTrialTeams"), TEXT("TrialMaxDistance"), TEXT("TrialMinSuccessRate"), TEXT("TrialMaxLossStreak"), TEXT("EquipmentStockSurplus"),
		TEXT("ExpeditionSizeTier1"), TEXT("ExpeditionSizeTier2"), TEXT("ExpeditionSizeTier3"), TEXT("EnemyGroupRange"),
		TEXT("MaxRescuers"), TEXT("RescueMaxDistance"),
		TEXT("MaxExpeditions"), TEXT("ExpeditionMaxDistance"), TEXT("CityMonsterRange"), TEXT("ExpeditionMaxTurns"), TEXT("ExpeditionGatherDistance"), TEXT("ExpeditionHuntNestMothers"),
		TEXT("MaxStoryRoutes"),
		TEXT("KeepRatio"), TEXT("InertiaBonus"), TEXT("TendencyFactorSpan"), TEXT("GripMoodLine"), TEXT("GripBoost"), TEXT("AIRecordsPerPerson"),   // 决策框架（L8c3）
		TEXT("DirectionMinYears"), TEXT("DirectionRivalCut"), TEXT("GoalMinYears"),   // 方针、个人目标（L8c4）
		TEXT("ThreatPowerRatio"), TEXT("ApproachWarBoost"), TEXT("ApproachAllyBoost"), TEXT("EdictRichGold"), TEXT("EdictBribeGold"), TEXT("OracleUrgentTurns"),
		TEXT("WarPowerRatio"), TEXT("WarKingGrudge"), TEXT("VassalAskRatio"), TEXT("EdictRepeatTurns"), TEXT("EdictsPerTurnMax"), TEXT("EdictForceBoldness"), TEXT("GoalCourtBoost"), TEXT("GoalRiseAppoint"), TEXT("RegimeNoNewCityPenalty"), TEXT("SubsidyReserve"), TEXT("OracleSuitBoost"), TEXT("OracleTargetBoost"), TEXT("AutoReadInnerDistrust") };   // 王（L8c5、L8c5t）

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
			if (Key.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" is empty")); continue; }
			TMap<FName, float>& Section = Out.FindOrAdd(Kind);
			if (Section.Contains(FName(*Key))) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" duplicate: ") + Key); continue; }
			Section.Add(FName(*Key), Value);
		}
		for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)   // 产出权重七项一行不能少（市民分配、扩边、城主都靠它，旧 H-20）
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

	// ---- 国策的倾向（L3d-2：表在 World/Policies，这里只认登记来的） ----

	FLeanSource& LeanSource() { static FLeanSource S = nullptr; return S; }
	FDirectionSource& DirectionSource() { static FDirectionSource S = nullptr; return S; }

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

	/** 按文明立着的国策（方针、原方略，L3d-2）调一个值：都没有这一项就原样返回 */
	float Adjust(const TCHAR* Kind, FName Key, float Base, const FCivilization* Civ)
	{
		if (!Civ || Civ->Regimes.Policies.Num() == 0 || !LeanSource()) { return Base; }
		float Mul = 1.0f, Add = 0.0f;
		bool bAny = false;
		TArray<const FDirectionDef*> Defs;
		LeanSource()(*Civ, Defs);
		for (const FDirectionDef* Def : Defs)
		{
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

void GetKeys(const TCHAR* Kind, TArray<FName>& Out)
{
	Out.Reset();
	if (const TMap<FName, float>* Section = Get().Find(Kind)) { Section->GetKeys(Out); }
	Out.Sort(FNameLexicalLess());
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
	static const TArray<FDirectionDef> None;
	return DirectionSource() ? DirectionSource()() : None;
}

bool ParseAdjustList(const FString& Text, TArray<FDirectionAdjust>& Out, FString& OutWhy)
{
	TArray<FString> Items;
	XWData::SplitList(Text, Items);
	for (const FString& Item : Items)
	{
		FDirectionAdjust A;
		FString Why;
		if (!ParseAdjust(Item, A, Why)) { OutWhy = TEXT("\"") + Item + TEXT("\" ") + Why; return false; }
		Out.Add(A);
	}
	return true;
}

void SetPolicySources(FLeanSource Leans, FDirectionSource Directions)
{
	LeanSource() = Leans;
	DirectionSource() = Directions;
}

const FDirectionDef* FindDirection(FName Id)
{
	return GetDirections().FindByPredicate([Id](const FDirectionDef& D) { return D.Id == Id; });
}

const TArray<FString>& GetDirectionThresholds()
{
	// 调用点传了文明的那几条（Rules.cpp）；要加先去调用点传文明
	static const TArray<FString> Keys = { TEXT("SettleMinPopulation"), TEXT("MaxSettlers"), TEXT("MaxPreachers"), TEXT("BuyTileGoldReserve"),
		TEXT("MaxExpeditions"), TEXT("EquipmentStockSurplus"), TEXT("WallBonus"), TEXT("WonderScore"), TEXT("MaxTrialTeams"), TEXT("TrialMaxDistance") };
	return Keys;
}

} // namespace XWAIRules
