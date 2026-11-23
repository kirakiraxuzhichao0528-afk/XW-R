// Copyright Epic Games, Inc. All Rights Reserved.

// 城主的决定：排产、营建献策、项目、商路、集市留货、打造、城出手、城主树。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
namespace
{
	/** 产出按本国的产出权重折算 */
	float YieldValue(const FYields& Y, const FCivilization* Civ) { return XWAIRules::WeightedYield(Y, Civ); }

	/** 排产：队列空了才排一项。修复固定高分；建筑、区域、神迹按价值 ÷ 生产力花费 */
	/** 排产的候选与估分（城主排产、营建献策共用）：按先后交给 Consider */
	void ForEachProductionOption(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, bool bThreat, TFunctionRef<void(const FXWCommand&, float, const FString&)> Consider)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization);

		const bool bHousingTight = Obs.Population >= Obs.Housing - 1.0f;
		const float HousingWeight = XWAIRules::GetThreshold(bHousingTight ? TEXT("HousingTightWeight") : TEXT("HousingLooseWeight"));
		const FCityMorale Morale = XWSerenity::ComputeCityMorale(Obs.City, World);
		const bool bUneasy = Morale.Level >= ESerenityLevel::Uneasy;   // 城不安（缺安宁）：安宁、娱乐类的楼加分
		const bool bFloodRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Flood);   // 这城会闹洪水 / 旱灾：减灾的楼加分
		const bool bDroughtRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Drought);
		const bool bVolcanoRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Volcano);   // 会喷、会震的城：火山瞭望塔、测震塔加分
		const bool bQuakeRisk = XWDisasters::IsEligible(World, Obs.City, EDisasterKind::Quake);
		// 一栋楼值多少：自己的产出（按产出权重）+ 住房 + 这条线的基础分（`LinePriority`）+ 急需时城墙、安宁另加（楼一格一栋）
		auto Score = [&](const FBuildingDef& Def, FString& Why) -> float
		{
			const float Line = XWAIRules::GetWeight(TEXT("LinePriority"), Def.Line, 0.0f, Civ);
			float Value = YieldValue(XWBuildingModifiers::GetOwnYields(Def.Id), Civ) + XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("Housing")) * HousingWeight + Line;
			Why = XWText::Fmt(TEXT("Rule.Why.BuildingValue"), TEXT("Building"), FText::FromString(Def.DisplayName), TEXT("Value"), XWText::Num(Value, 1));
			if (bHousingTight && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("Housing")) > 0.0f) { Why += XWText::Fmt(TEXT("Rule.Why.HousingTight"), TEXT("Population"), XWText::Int(Obs.Population), TEXT("Housing"), XWText::Num(Obs.Housing)); }
			if ((bFloodRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("FloodFoodLossPct")) < 0.0f) || (bDroughtRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("DroughtFoodLossPct")) < 0.0f)
				|| (bVolcanoRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("VolcanoDeathPct")) < 0.0f) || (bQuakeRisk && XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("QuakeDeathPct")) < 0.0f))
			{
				Value += XWAIRules::GetThreshold(TEXT("MitigationBonus"), Civ);   // 减灾：这城会闹洪水 / 旱灾，粮仓线另加
				Why += XWText::Str(TEXT("Rule.Why.DisasterRisk"));
			}
			if (const float Calm = XWBuildingModifiers::GetOwnValue(Def.Id, TEXT("Serenity")); bUneasy && Calm > 0.0f)
			{
				Value += Calm * XWAIRules::GetThreshold(TEXT("UnrestSerenityWeight"), Civ);
				Why += XWText::Fmt(TEXT("Rule.Why.CityUneasy"), TEXT("Level"), FText::FromString(GetSerenityLevelName(Morale.Level)));
			}
			return Value;
		};

		// 升级：本城每格楼的下一级（观察层已经试过能排）
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::EnqueueBuilding) { continue; }
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			if (!Def || Def->ProductionCost <= 0.0f) { continue; }
			FString Why;
			const float Value = Score(*Def, Why);
			if (Value > 0.0f) { Consider(C, Value / Def->ProductionCost, Why); }
		}

		// 新楼：这座城还没有的线，格挑放弃得最少的（那一格原来的产出按产出权重最低），同分取格号小的
		for (const FPlacementParts& Parts : Obs.DistrictSites)
		{
			const FBuildingDef* Def = XWBuilding::Find(Parts.Building);
			if (!Def || Def->ProductionCost <= 0.0f || Parts.Tiles.Num() == 0 || !Civ) { continue; }
			FString Why;
			const float Value = Score(*Def, Why);
			if (Value <= 0.0f) { continue; }
			TArray<int32> Tiles = Parts.Tiles;
			Tiles.Sort();
			int32 BestTile = INDEX_NONE;
			float BestLoss = TNumericLimits<float>::Max();
			for (int32 Tile : Tiles)
			{
				const float Loss = TileValue(World, Tile, *Civ);
				if (Loss < BestLoss) { BestLoss = Loss; BestTile = Tile; }
			}
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueBuilding;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Def->Id;
			C.Tile = BestTile;
			Consider(C, Value / Def->ProductionCost, Why);
		}

		const float WonderBase = XWAIRules::GetThreshold(TEXT("WonderScore"), Civ);
		for (const FPlacementParts& Parts : Obs.WonderSites)
		{
			const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
			if (!Def || Parts.Tiles.Num() == 0) { continue; }
			TArray<int32> Tiles = Parts.Tiles;
			Tiles.Sort();
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueWonder;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Parts.Wonder;
			C.Tile = Tiles[0];
			Consider(C, WonderBase / FMath::Max(1.0f, Def->ProductionCost), XWText::Fmt(TEXT("Rule.Why.Wonder"), TEXT("Wonder"), FText::FromString(Def->DisplayName)));
		}
	}

	/** 城主照不照建城规划：按意愿（含集权项）——照做档照；讨价还价档这一年拨过款才照；推脱、抗旨档不照 */
	bool FollowsPlan(const FXWWorld& World, FCityHandle CityHandle, const FCity& City)
	{
		const FPersonHandle Governor = XWGovernor::GetGovernor(World, City);
		if (!Governor.IsSet() || Governor == World.GetRulerOf(City.Civilization)) { return true; }
		const FObedienceParams& Pa = XWParams::Get<FObedienceParams>();
		const float Will = XWAuthority::GetWill(World, Governor, City.Civilization) + Pa.CentralizationWill * (XWRegime::GetCentralization(World, City.Civilization) - 0.5f);
		if (Will >= Pa.ObeyLine) { return true; }
		if (Will < Pa.BargainLine) { return false; }
		const FCityRevenue* R = XWRevenue::Find(World, CityHandle);
		return R && R->LastSubsidyTurn != INDEX_NONE && World.GetCurrentTurn() - R->LastSubsidyTurn <= FMath::Max(1, World.AgingParams.TurnsPerYear);   // 一年之内：一回合一年以后含去年
	}

	/** 规划里第一项现在能排的（区域、神迹要那一格还能放）；排上了返回 true */
	bool OrderFromPlan(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, TArray<FXWCommand>& Out)
	{
		const FCityPlan* Plan = XWCityPlans::Find(World, Obs.City);
		if (!Plan || Plan->Items.Num() == 0 || !FollowsPlan(World, Obs.City, City)) { return false; }
		for (const FCityPlanItem& I : Plan->Items)
		{
			FXWCommand C;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = I.Id;
			C.Tile = I.Tile;
			bool bCan = false;
			if (I.Kind == ECityPlanKind::Building)
			{
				const FXWCommand* A = Obs.Actions.FindByPredicate([&I](const FXWCommand& X) { return X.Verb == ECommandVerb::EnqueueBuilding && X.Id == I.Id; });
				if (A) { C = *A; bCan = true; }
			}
			else if (I.Kind == ECityPlanKind::District)   // 规划里写了格的新楼
			{
				C.Verb = ECommandVerb::EnqueueBuilding;
				bCan = Obs.DistrictSites.ContainsByPredicate([&I](const FPlacementParts& P) { return P.Building == I.Id && P.Tiles.Contains(I.Tile); });
			}
			else if (I.Kind == ECityPlanKind::Wonder)
			{
				C.Verb = ECommandVerb::EnqueueWonder;
				bCan = Obs.WonderSites.ContainsByPredicate([&I](const FPlacementParts& P) { return P.Wonder == I.Id && P.Tiles.Contains(I.Tile); });
			}
			if (bCan)
			{
				Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Plan"), TEXT("Item"), FText::FromString(XWCityPlans::Describe(I))));
				return true;
			}
		}
		return false;
	}

	/**
	 * 有天使要晋升就去造神迹：这座城里有主教只差构筑神迹就能升天使
	 * （本国结了天使的果实、途径名额没满，城里没有本途径没人绑的神迹），挑他那条途径在这座城能放的、最便宜的一座；
	 * 有就排上返回 true。神性、理性不看（神迹要造几年，神性边等边凝；理性晋升时吃的叶子会补），安抚物不看（升的时候再买）。
	 * 要求持有的神性到天使门槛的话，主教卡在神迹上也一座都排不上
	 */
	bool OrderWonderForAngel(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, TArray<FXWCommand>& Out)
	{
		if (Obs.WonderSites.Num() == 0) { return false; }
		TArray<FCityHandle> OwnCities;   // 本国别的城里有这条途径没人绑的神迹就不另造：本国有一座就能升
		World.GetCities().GetCitiesOf(City.Civilization, OwnCities);
		for (FPersonHandle P : City.Citizens)   // 市民表序：确定
		{
			const FPerson* Who = World.GetEntities().FindPerson(P);
			if (!Who || Who->Rank != ESequenceRank::Bishop) { continue; }
			if (XWSequence::CanPromote(World, P, Obs.City, NAME_None, TArray<FItemHandle>()) != EBreakthroughResult::NoWonder) { continue; }
			if (!XWSequence::HasQuotaOnPathway(World, XWSequence::GetPathwayOf(World, P), ESequenceRank::Angel)) { XWDiag::Count(TEXT("AngelWonder"), TEXT("QuotaFull"), City.Civilization.Index); continue; }
			if (OwnCities.ContainsByPredicate([&World, P](FCityHandle C) { return !XWSequence::FreeWonderIn(World, C, XWSequence::GetPathwayOf(World, P)).IsNone(); })) { continue; }   // 本国有，不另造
			const FName Pathway = XWSequence::GetPathwayOf(World, P);
			const FPlacementParts* Best = nullptr;
			const FWonderDef* BestDef = nullptr;
			for (const FPlacementParts& Parts : Obs.WonderSites)
			{
				const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
				if (!Def || Def->Pathway != Pathway || Parts.Tiles.Num() == 0) { continue; }
				if (!BestDef || Def->ProductionCost < BestDef->ProductionCost) { Best = &Parts; BestDef = Def; }
			}
			if (!Best) { XWDiag::Count(TEXT("AngelWonder"), TEXT("NoSite"), City.Civilization.Index); continue; }   // 这座城放不下他那条途径的神迹（都造了、没解锁、没地方）
			XWDiag::Count(TEXT("AngelWonder"), TEXT("Ordered"), City.Civilization.Index);
			TArray<int32> Tiles = Best->Tiles;
			Tiles.Sort();
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueWonder;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Best->Wonder;
			C.Tile = Tiles[0];
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.WonderForAngel"), TEXT("Wonder"), FText::FromString(BestDef->DisplayName), TEXT("Person"), FText::FromString(Who->Name)));
			return true;
		}
		// 本国别的城有只差神迹的主教、本国哪座城都没有本途径没人绑的神迹、也没有哪座城正在造本途径的：这座城放得下就造（本国有一座就能升）
		// （不只在主教住的城造：那座城常放不下剩下那座）
		const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization);
		if (!Civ) { return false; }
		for (FPersonHandle P : Civ->People)   // 名单序：确定
		{
			const FPerson* Who = World.GetEntities().FindPerson(P);
			const FCityHandle Home = World.GetCities().GetCityOf(P);
			if (!Who || Who->Rank != ESequenceRank::Bishop || !Home.IsSet() || Home == Obs.City) { continue; }
			const FName Pathway = XWSequence::GetPathwayOf(World, P);
			if (XWSequence::CanPromote(World, P, Home, NAME_None, TArray<FItemHandle>()) != EBreakthroughResult::NoWonder || !XWSequence::HasQuotaOnPathway(World, Pathway, ESequenceRank::Angel)) { continue; }
			if (OwnCities.ContainsByPredicate([&World, Pathway](FCityHandle C) { return !XWSequence::FreeWonderIn(World, C, Pathway).IsNone(); })) { continue; }
			const bool bQueued = OwnCities.ContainsByPredicate([&World, Pathway](FCityHandle C)
			{
				const FCity* X = World.GetCities().Find(C);
				return X && X->ProductionQueue.ContainsByPredicate([Pathway](const FProductionItem& I) { const FWonderDef* D = I.Type == EProductionItemType::Wonder ? XWWonder::Find(I.BuildingId) : nullptr; return D && D->Pathway == Pathway; });
			});
			if (bQueued) { continue; }
			const FPlacementParts* Best = nullptr;
			const FWonderDef* BestDef = nullptr;
			for (const FPlacementParts& Parts : Obs.WonderSites)
			{
				const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
				if (!Def || Def->Pathway != Pathway || Parts.Tiles.Num() == 0) { continue; }
				if (!BestDef || Def->ProductionCost < BestDef->ProductionCost) { Best = &Parts; BestDef = Def; }
			}
			if (!Best) { continue; }
			TArray<int32> Tiles = Best->Tiles;
			Tiles.Sort();
			FXWCommand C;
			C.Verb = ECommandVerb::EnqueueWonder;
			C.Issuer = Obs.Issuer;
			C.City = Obs.City;
			C.Id = Best->Wonder;
			C.Tile = Tiles[0];
			XWDiag::Count(TEXT("AngelWonder"), TEXT("OrderedElsewhere"), City.Civilization.Index);
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.WonderForAngel"), TEXT("Wonder"), FText::FromString(BestDef->DisplayName), TEXT("Person"), FText::FromString(Who->Name)));
			return true;
		}
		return false;
	}

	void DecideProduction(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, bool bThreat, TArray<FXWCommand>& Out)
	{
		if (Obs.Queue.Num() > 0) { return; }
		if (!World.IsPlayerControlled(City.Civilization) && OrderWonderForAngel(World, Obs, City, Out)) { return; }   // 有天使要晋升就去造神迹：排在建城规划前面；玩家的国由玩家定
		if (City.bIsCapital && World.IsPlayerControlled(City.Civilization) && !XWInstitutions::HasDutyDoer(World, City.Civilization, TEXT("Duty.CapitalBuild"))) { return; }   // 首都营建没人负责：不排新的，已经在建的照建
		if (OrderFromPlan(World, Obs, City, Out)) { return; }   // 王定的建城规划先排
		FXWCommand Best;
		float BestScore = -1.0f;
		FString BestWhy;
		ForEachProductionOption(World, Obs, City, bThreat, [&](const FXWCommand& C, float Score, const FString& Why)
		{
			if (Score > BestScore) { Best = C; BestScore = Score; BestWhy = Why; }
		});
		if (BestScore >= 0.0f) { Order(Out, Best, BestWhy); }
	}

	/** 营建献策：城主按自己的估分排一份规划（区域、建筑、神迹，高的先，同分按先后） */
	void SuggestPlan(const FXWWorld& World, FCityHandle CityHandle, TArray<FCityPlanItem>& Out)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FCityObservation Obs = XWObserve::ObserveCity(World, CityHandle);
		TArray<TPair<FCityPlanItem, float>> All;
		ForEachProductionOption(World, Obs, *City, false, [&All](const FXWCommand& C, float Score, const FString&)
		{
			FCityPlanItem I;
			I.Id = C.Id;
			I.Tile = C.Tile;
			if (C.Verb == ECommandVerb::EnqueueBuilding)   // 有格的是新楼（规划写格），升级只写哪一栋
			{
				const FBuildingDef* Def = XWBuilding::Find(C.Id);
				if (Def && Def->Level == 1) { I.Kind = ECityPlanKind::District; }
				else { I.Kind = ECityPlanKind::Building; I.Tile = INDEX_NONE; }
			}
			else if (C.Verb == ECommandVerb::EnqueueWonder) { I.Kind = ECityPlanKind::Wonder; }
			else { return; }   // 修复不进规划
			All.Add({ I, Score });
		});
		Algo::StableSortBy(All, [](const TPair<FCityPlanItem, float>& X) { return -X.Value; });
		const int32 Max = FMath::Max(1, FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("PlanSuggestItems"))));
		for (int32 I = 0; I < All.Num() && Out.Num() < Max; ++I) { Out.Add(All[I].Key); }
	}
	struct FPlanSuggesterHook { FPlanSuggesterHook() { XWCityPlans::SetSuggester(&SuggestPlan); } } GPlanSuggesterHook;
}

/** 这卷图在不在这个文明的城里（探查要求图在本文明城里） */
bool IsMapOf(const FXWWorld& World, FItemHandle Map, FCivilizationHandle Civ)
{
	const FItemInstance* Item = World.Items.Find(Map);
	if (!Item || Item->Where.Place != EItemPlace::City) { return false; }
	const FCity* City = World.GetCities().Find(Item->Where.City);
	return City && City->Civilization == Civ;
}

/** 本文明手里没探的图 + 各城正在做的「秘藏神启」项目（d5：城主挂这个项目的限量） */
int32 HeldMapCount(const FXWWorld& World, FCivilizationHandle Civ)
{
	int32 Count = 0;
	for (const FLeafSite& Site : World.Exploration.Leaves) { if (Site.Map.IsSet() && IsMapOf(World, Site.Map, Civ)) { ++Count; } }
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle H : Cities)
	{
		if (const FCity* C = World.GetCities().Find(H))
		{
			for (const FActiveProject& P : C->Projects) { if (P.ProjectId == TEXT("HiddenOracle")) { ++Count; } }
		}
	}
	return Count;
}

namespace
{
	/** 本国首都库里的安抚物 + 各城正在做的「凝固理性」（城主挂这个项目的限量） */
	int32 AppeasementStockCount(const FXWWorld& World, FCivilizationHandle Civ)
	{
		int32 Count = 0;
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(Civ), Stock);
		for (FItemHandle H : Stock)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (Def && Def->Category == XWItems::GetAppeasementCategory()) { ++Count; }
		}
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		for (FCityHandle H : Cities)
		{
			if (const FCity* C = World.GetCities().Find(H))
			{
				for (const FActiveProject& P : C->Projects) { if (P.ProjectId == TEXT("CondenseReason")) { ++Count; } }
			}
		}
		return Count;
	}

	/** 本国有没有信徒及以上的人一件装备都没穿（凝固理性也给打造备料） */
	bool WantsGear(const FXWWorld& World, FCivilizationHandle CivHandle)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return false; }
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->Rank == ESequenceRank::Mortal || !XWLifeStage::IsAdult(*P)) { continue; }
			bool bWorn = false;
			for (const FItemHandle& Slot : P->EquipSlots) { bWorn |= Slot.IsSet(); }
			if (!bWorn) { return true; }
		}
		return false;
	}

	/**
	 * 抄录图纸：本国库里的抄本少于「抄本存几张」、城库的金币 ≥ 花费 × 留钱倍数，挑一张抄——
	 * 分 = 没有这张图纸的别国数 ×（品级序号 + 1），库里已有这张抄本的不抄、没有别国缺的不抄；同分照候选顺序（图纸表序）
	 */
	const FXWCommand* PickCopy(const FXWWorld& World, const FCityObservation& Obs, float Times, float& OutCost)
	{
		const FCivilizationHandle CivHandle = Obs_Civ(World, Obs);
		TArray<FItemHandle> Copies;
		XWSkillResearch::GetStoredCopies(World, CivHandle, Copies);
		if (Copies.Num() >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("BlueprintCopyStock")))) { return nullptr; }
		TSet<FName> InStock;
		for (FItemHandle H : Copies) { FName S; if (XWSkillResearch::IsCopy(World, H, &S)) { InStock.Add(S); } }
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		const float Gold = XWHoldings::Get(World, FHolder::OfCity(Obs.City), EYieldType::Gold);
		const FXWCommand* Best = nullptr;
		int32 BestScore = 0;
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::StartProject || C.Id != TEXT("CopyBlueprint") || !C.Ids.IsValidIndex(0) || InStock.Contains(C.Ids[0])) { continue; }
			const FName Skill = C.Ids[0];
			const float Cost = XWSkillResearch::GetCopyCost(World, Skill);
			if (Gold < Cost * Times) { continue; }
			int32 Missing = 0;
			for (FCivilizationHandle H : Civs)
			{
				const FCivilization* Other = World.GetEntities().FindCivilization(H);
				if (H != CivHandle && Other && !XWSkillResearch::HasBlueprint(*Other, Skill)) { ++Missing; }
			}
			const int32 Score = Missing * (XWSkillResearch::GetGradeIndex(Skill) + 1);
			if (Score > BestScore) { Best = &C; BestScore = Score; OutCost = Cost; }
		}
		return Best;
	}

	void DecideProjects(const FXWWorld& World, const FCityObservation& Obs, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		const float Times = XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));
		float CopyCost = 0.0f;
		const FXWCommand* Copy = PickCopy(World, Obs, Times, CopyCost);
		if (Copy)   // 抄录图纸（术式研究不挂项目，攒满点直接得）
		{
			const FNeutralSkillDef* Skill = XWNeutralSkills::Find(Copy->Ids[0]);
			Order(Out, *Copy, XWText::Fmt(TEXT("Rule.Why.CopyBlueprint"), TEXT("Skill"), FText::FromString(Skill ? Skill->Name : Copy->Ids[0].ToString()), TEXT("Cost"), XWText::Num(CopyCost)));
		}
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::StartProject) { continue; }
			if (C.Id == TEXT("CopyBlueprint")) { continue; }
			const FProjectDef* Def = XWProject::Find(C.Id);
			if (!ensureMsgf(Def, TEXT("[XW.Rules] Unknown project %s"), *C.Id.ToString())) { continue; }
			if (C.Id == TEXT("HiddenOracle") && HeldMapCount(World, Obs_Civ(World, Obs)) >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("TreasureMapStockCap")))   // 图够了先探
				&& (HeldMapCount(World, Obs_Civ(World, Obs)) >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("TreasureMapStockCap")) + XWAIRules::GetThreshold(TEXT("PromoteNeedExtraMaps"))) || !WantsAppeasement(World, Obs_Civ(World, Obs)))) { continue; }   // 有人晋升差安抚物：多挂几张
			if (C.Id == TEXT("CondenseReason"))
			{
				const int32 Stock = AppeasementStockCount(World, Obs_Civ(World, Obs));
				if (Stock >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("AppeasementStockCap"))) && !WantsAppeasement(World, Obs_Civ(World, Obs))
					&& (Stock >= static_cast<int32>(XWAIRules::GetThreshold(TEXT("AppeasementGearCap"))) || !WantsGear(World, Obs_Civ(World, Obs)))) { continue; }   // 首都库够了、没人只差安抚物、也没人缺装备：不凝
			}
			if (C.Id == TEXT("CondenseReason") && Out.ContainsByPredicate([&C](const FXWCommand& O) { return O.Verb == ECommandVerb::StartProject && O.City == C.City && O.Id == TEXT("HiddenOracle"); })) { continue; }   // 圣地一次只挂一个：这回合挂了秘藏神启就不凝
			const float Cost = Def->CostYield == EYieldType::Num ? 0.0f : XWProject::GetCostAmount(World, Obs_Civ(World, Obs), *Def);
			const float Have = Def->CostYield == EYieldType::Num ? 0.0f : XWHoldings::Get(World, FHolder::OfCity(Obs.City), Def->CostYield);   // 本城的库
			if (Def->CostYield != EYieldType::Num && Have < Cost * Times) { continue; }
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Project"), TEXT("Project"), FText::FromString(Def->DisplayName),
				TEXT("Yield"), FText::FromString(Def->CostYield == EYieldType::Num ? XWText::Str(TEXT("Rule.Why.Free")) : FString(GetYieldName(Def->CostYield))), TEXT("Have"), XWText::Num(Have), TEXT("Cost"), XWText::Num(Cost), TEXT("Times"), XWText::Num(Times)));
		}
	}

	/** 开商路：自动规划——人口够才派；国际优先。只从认识的城里挑 */
	void DecideTradeRoute(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, FRandomStream& Rand, TArray<FXWCommand>& Out)
	{
		if (City.GetPopulation() < World.TradeParams.MinPopulationToSend) { return; }
		const FXWCommand* Best = nullptr;
		bool bBestInternational = false;
		for (const FXWCommand& C : Obs.Actions)
		{
			if (C.Verb != ECommandVerb::OpenTradeRoute) { continue; }
			const FCity* To = World.GetCities().Find(C.TargetCity);
			const bool bInternational = To && To->Civilization != City.Civilization;
			if (!Best || (bInternational && !bBestInternational)) { Best = &C; bBestInternational = bInternational; }
		}
		if (!Best) { return; }
		FXWCommand C = *Best;
		if (bBestInternational) { Rand.FRand(); }   // 空掷一次骰（结果不用）：规则随机流宣战扣使节也在用，删了会错位、长跑分叉；下次重记基线时一起删
		Order(Out, C, XWText::Str(bBestInternational ? TEXT("Rule.Why.RouteInternational") : TEXT("Rule.Why.RouteDomestic")));
	}

	/** 集市不挂给晋升留的安抚物（三级交易） */
	void HoldBackForPromotion(const FXWWorld& World, FCityHandle CityHandle, TArray<FItemHandle>& InOut)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const TSet<FItemHandle> Reserved = ReservedForPromotion(World, City->Civilization, InOut);
		InOut.RemoveAll([&Reserved](FItemHandle H) { return Reserved.Contains(H); });
		// 首都库里合本国途径的完美、神话叶子留着不挂（本国的天使晋升、准神容纳从首都库直接拿；不合本途径的挂出来，任何一国都能买）
		const FCivilization* Civ = City->bIsCapital ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		if (!Civ || Civ->Pathway.IsNone()) { return; }
		const FName Pathway = Civ->Pathway;
		InOut.RemoveAll([&World, &Pathway](FItemHandle H)
		{
			const FItemInstance* It = World.Items.Find(H);
			return It && XWMarket::IsOpenGoods(World, H) && XWSequence::FitsPathway(Pathway, It->DefId);
		});
	}
	struct FMarketHoldBackHook { FMarketHoldBackHook() { XWMarket::SetHoldBack(&HoldBackForPromotion); } } GMarketHoldBackHook;

	/** 拍卖会买来送人照送礼算：规则兜底同时管交易与送礼，在这里登记，交易不回头调爱好与需求 */
	void AuctionGift(FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FItemHandle Item) { XWTastes::Give(World, Giver, Recipient, NAME_None, Item); }
	struct FAuctionGiftHook { FAuctionGiftHook() { XWCommerce::SetGiftHook(&AuctionGift); } } GAuctionGiftHook;
}

/** 按品级从低到高排（同档保持原来的先后） */
TArray<FItemHandle> LowestTierFirst(const FXWWorld& World, const TArray<FItemHandle>& Stock)
{
	TArray<FItemHandle> Sorted = Stock;
	Algo::StableSortBy(Sorted, [&World](FItemHandle H) { const FItemInstance* It = World.Items.Find(H); return It ? static_cast<int32>(It->Tier) : 99; });
	return Sorted;
}

TSet<FItemHandle> ReservedForPromotion(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FItemHandle>& Stock, int32 MaxPeople, TMap<FItemHandle, FPersonHandle>* OutWho)
{
	TSet<FItemHandle> Out;
	int32 People = 0;
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return Out; }
	for (FItemHandle I : ReservedForContain(World, Civ)) { if (Stock.Contains(I)) { Out.Add(I); } }   // 先给被挑中的天使留容纳的那几件
	TArray<FItemHandle> Left = Stock;   // 前一个人留下的，后面的人不再算
	Left.RemoveAll([&Out](FItemHandle I) { return Out.Contains(I); });
	for (FPersonHandle H : C->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FCityHandle City = World.GetCities().GetCityOf(H);
		if (!P || P->IsMonster() || !City.IsSet() || XWSequence::GetPathwayOf(World, H).IsNone()) { continue; }
		if (XWSequence::CanPromote(World, H, City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }   // 安抚物之前的几关还没过
		const TArray<FItemHandle> Items = PickPromotionItems(World, H, *P, Left);
		if (Items.Num() == 0 || XWSequence::CanPromote(World, H, City, NAME_None, Items) != EBreakthroughResult::Ok) { continue; }   // 神性、理性还不够也不留
		for (FItemHandle I : Items)
		{
			if (Stock.Contains(I)) { Out.Add(I); if (OutWho) { OutWho->Add(I, H); } }
			Left.Remove(I);
		}
		if (++People >= MaxPeople) { break; }
	}
	return Out;
}

namespace
{
	/** 本国有没有人下一次晋升要这一档的安抚物（打造挑安抚物） */
	bool TierWantedForPromotion(const FXWWorld& World, const FCivilization& Civ, EAppeasementTier Tier)
	{
		for (FPersonHandle H : Civ.People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || XWSequence::GetPathwayOf(World, H).IsNone() || P->Rank >= ESequenceRank::QuasiGod) { continue; }
			const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P->Rank);
			if (Cost && Cost->Tier == Tier) { return true; }
		}
		return false;
	}

	/**
	 * 他在集市上买得起的、这一格最好的那件（三级交易）：金币 ≥ 价钱 ×「项目留钱倍数」；没有返回空。
	 * 性能：适性倍数按装备种类每人只算一次（同一种装备倍数一样），先按「加值 × 倍数」从高往低排，
	 * 价钱与买得成买不成只从最好的往下查到第一件成的——挑出来的和逐件比一样（同值取先挂的）
	 */
	/** 一座城挂着的某一格装备：句柄、种类、底子值（不看人）。挂单缓存开着时按它的版本缓存，作废就重算（性能：不缓存时第 750 回合 BestBuyable 每次 0.43 毫秒） */
	struct FListedGear { FItemHandle Item; FName DefId; float Base = 0.0f; };
	const TArray<FListedGear>& ListedGearOf(const FXWWorld& World, FCityHandle City, EEquipSlot Slot)
	{
		struct FGearCache { const FXWWorld* World = nullptr; int32 Stamp = INDEX_NONE; TMap<TTuple<FCityHandle, uint8>, TArray<FListedGear>> Lists; };
		static FGearCache Cache;
		static TArray<FListedGear> Scratch;
		auto Build = [&World, City, Slot](TArray<FListedGear>& Out)
		{
			Out.Reset();
			TArray<FItemHandle> Listed;
			XWMarket::GetListedIgnoringHoldBack(World, City, Listed);   // 只要装备：「给晋升留的」只挪安抚物，不过那一道，装备一件不差（性能）
			for (FItemHandle Item : Listed)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
				if (!Def || Def->Slot != Slot) { continue; }
				Out.Add({ Item, It->DefId, EquipValue(World, Item) });
			}
		};
		const int32 Stamp = XWMarket::GetListedCacheStamp();
		if (Stamp == INDEX_NONE) { Build(Scratch); return Scratch; }   // 没开挂单缓存：每次现算
		if (Cache.World != &World || Cache.Stamp != Stamp) { Cache.Lists.Reset(); Cache.World = &World; Cache.Stamp = Stamp; }   // 换了世界或挂单版本就作废
		const TTuple<FCityHandle, uint8> Key(City, static_cast<uint8>(Slot));
		if (const TArray<FListedGear>* Got = Cache.Lists.Find(Key)) { return *Got; }
		TArray<FListedGear>& Out = Cache.Lists.Add(Key);
		Build(Out);
		return Out;
	}
}

FItemHandle BestBuyable(const FXWWorld& World, FPersonHandle H, EEquipSlot Slot, float* OutPrice, float TimesOverride)
{
	XW_DIAG_SCOPE("BestBuyable");   // 性能取样
	const XWModifiers::FGetCacheScope ModifierCache;   // 只挑不改世界（性能）
	const float Gold = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
	if (Gold <= 0.0f) { return FItemHandle(); }   // 没钱的不看集市
	TArray<FCityHandle> Markets;   // 全国集市：本国、同盟、开放边界的都看
	XWMarket::GetMarketsFor(World, H, Markets);
	const float Times = TimesOverride >= 0.0f ? TimesOverride : XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));
	struct FCand { FItemHandle Item; FCityHandle City; float Value; };
	TArray<FCand> Cands;
	TMap<FName, float> MultByDef;
	for (FCityHandle City : Markets)
	{
		for (const FListedGear& G : ListedGearOf(World, City, Slot))   // 这座城挂着的这一格装备与底子值（随挂单缓存一起作废，性能）
		{
			float* M = MultByDef.Find(G.DefId);
			if (!M) { M = &MultByDef.Add(G.DefId, XWAptitude::GetGearMultiplier(World, H, *World.Items.Find(G.Item))); }
			const float Value = G.Base * *M;
			if (Value > 0.0f) { Cands.Add({ G.Item, City, Value }); }
		}
	}
	Cands.StableSort([](const FCand& A, const FCand& B) { return A.Value > B.Value; });
	for (const FCand& C : Cands)
	{
		const float Price = XWMarket::GetPrice(World, C.City, C.Item, H);
		if (Price < 0.0f || Gold < Price * Times || !XWMarket::CheckBuy(World, H, C.Item).bOk) { continue; }
		if (OutPrice) { *OutPrice = Price; }
		return C.Item;
	}
	return FItemHandle();
}

namespace
{
	/** 自己出钱打造的人（个人持有）：这座城里自己的金币够、这一格没穿或穿的比这件差的人里最有钱的；个人目标「敛财」的不出 */
	FPersonHandle PickPatron(const FXWWorld& World, const FCity& City, const FEquipmentDef& Def, float Gold, float Value)
	{
		FPersonHandle Best;
		float BestGold = Gold;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || !XWLifeStage::IsAdult(*P) || XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth")) { continue; }
			const float Have = XWHoldings::Get(World, FHolder::OfPerson(H), EYieldType::Gold);
			if (Have < BestGold) { continue; }
			const FItemHandle Worn = P->EquipSlots[static_cast<int32>(Def.Slot)];
			FItemInstance Probe;   // 打出来穿在他身上值多少（照他这一类的适性折算）
			Probe.DefId = Def.Id;
			const float Mine = Value * XWAptitude::GetGearMultiplier(World, H, Probe);
			if ((Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f) >= Mine) { continue; }
			if (XWAptitude::GetGrade(World, H, Def.GearClass) > EAptitudeGrade::A) { continue; }   // 不合身（B、C）的不自己出钱打这一类
			if (const FItemHandle Ready = BestBuyable(World, H, Def.Slot); Ready.IsSet() && EquipValueFor(World, H, Ready) >= Mine) { continue; }   // 集市上有现成的就去买，不打
			if (Have > BestGold || !Best.IsSet()) { Best = H; BestGold = Have; }
		}
		return Best;
	}

	/**
	 * 打造缺料去集市买（货一律走集市）：这座城最想打的那件卡在安抚物或战略资源上，就这一回合先买缺的，下一回合再打。
	 * 谁付：个人出钱的那个人用自己的钱；国库出钱的由城主用他管的那座城的库（`MarketBuy` Slot = 1，买到的进国库）。
	 * 安抚物：缺的那一件按主属性找普通档、最便宜的一件；战略资源：别国集市上最便宜的一种，买够差的份数（本国首都的就是本国库存，不算）。价 × 留钱倍数要付得起
	 */
	bool BuyForCraft(const FXWWorld& World, const FCityObservation& Obs, FCivilizationHandle CivHandle, const FCivilization& Civ, const FEquipmentDef& Def, FPersonHandle Patron, bool bStrategic,
		const TArray<FItemHandle>& Have, const TSet<FItemHandle>& Reserved, TArray<FXWCommand>& Out)
	{
		const FPersonHandle Buyer = Patron.IsSet() ? Patron : Obs.Issuer;
		if (!Buyer.IsSet()) { return false; }
		const bool bCityFunds = !Patron.IsSet();
		FHolder Payer = FHolder::OfPerson(Buyer);
		if (bCityFunds)
		{
			const FCityHandle Home = XWCommerce::GetGovernedCity(World, Buyer);
			if (!Home.IsSet()) { return false; }
			Payer = FHolder::OfCity(Home);
		}
		const float Funds = XWHoldings::Get(World, Payer, EYieldType::Gold);
		const float Times = FMath::Max(1.0f, XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple")));
		TArray<FCityHandle> Markets;
		XWMarket::GetMarketsFor(World, Buyer, Markets);
		FXWCommand C;
		C.Verb = ECommandVerb::MarketBuy;
		C.Issuer = Buyer;
		C.Slot = bCityFunds ? 1 : 0;
		if (bStrategic)
		{
			float Owned = 0.0f;
			for (const FResourceDefinition& Res : XWResources::GetAll()) { if (Res.Class == EResourceClass::Strategic) { Owned += Civ.GetStockpile(Res.Name); } }
			const int32 Missing = FMath::CeilToInt(XWCrafting::GetRecipe(World, Def, EGearTier::Common).StrategicUnits - Owned);   // 照凡品的料单补（多数打的是凡品）
			if (Missing <= 0) { return false; }
			float BestPrice = MAX_flt;
			for (FCityHandle Market : Markets)
			{
				const FCity* M = World.GetCities().Find(Market);
				if (!M || M->Civilization == CivHandle) { continue; }
				for (const FResourceDefinition& Res : XWResources::GetAll())
				{
					if (Res.Class != EResourceClass::Strategic || XWMarket::GetLuxuryOnSale(World, Market, Res.Name) < Missing) { continue; }
					const float Price = XWMarket::GetStrategicPrice(World, Market, Res.Name, Buyer);
					if (Price < 0.0f || Price >= BestPrice || Price * Missing * Times > Funds || !XWMarket::CheckBuyLuxury(World, Buyer, Market, Res.Name, Missing, bCityFunds).bOk) { continue; }
					BestPrice = Price;
					C.City = Market;
					C.Id = Res.Name;
					C.Amount = static_cast<float>(Missing);
				}
			}
			if (C.Id.IsNone()) { return false; }
			Order(Out, C, XWText::Fmt(TEXT("Rule.Why.CraftBuyStrategic"), TEXT("Item"), FText::FromString(Def.Name), TEXT("Units"), XWText::Int(Missing), TEXT("Gold"), XWText::Int(FMath::RoundToInt(BestPrice * Missing))));
			return true;
		}
		// 安抚物：缺的第一件（照打造挑料的顺序，普通档）
		EAttribute Want = EAttribute::Num;
		TArray<FItemHandle> Used;
		for (int32 Piece = 0; Piece < XWCrafting::GetRecipe(World, Def, EGearTier::Common).Appeasements; ++Piece)
		{
			const EAttribute A = XWEquipment::GetPieceAttribute(Def, Piece);
			bool bFound = false;
			for (FItemHandle H : Have)
			{
				if (Reserved.Contains(H) || Used.Contains(H)) { continue; }
				const FItemInstance* It = World.Items.Find(H);
				if (It && XWEquipment::GetLeadAttribute(It->DefId) == A && static_cast<int32>(It->Tier) == static_cast<int32>(EAppeasementTier::Common)) { Used.Add(H); bFound = true; break; }
			}
			if (!bFound) { Want = A; break; }
		}
		if (Want == EAttribute::Num) { return false; }
		float BestPrice = MAX_flt;
		for (FCityHandle Market : Markets)
		{
			TArray<FItemHandle> Listed;
			XWMarket::GetListed(World, Market, Listed);
			for (FItemHandle H : Listed)
			{
				const FItemInstance* It = World.Items.Find(H);
				const FItemDef* ItemDef = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (!ItemDef || ItemDef->Category != XWItems::GetAppeasementCategory() || static_cast<int32>(It->Tier) != static_cast<int32>(EAppeasementTier::Common) || XWEquipment::GetLeadAttribute(It->DefId) != Want) { continue; }
				if (Have.Contains(H)) { continue; }   // 本来就在国库里的
				const float Price = XWMarket::GetPrice(World, Market, H, Buyer);
				if (Price < 0.0f || Price >= BestPrice || Price * Times > Funds || !XWMarket::CheckBuy(World, Buyer, H, bCityFunds).bOk) { continue; }
				BestPrice = Price;
				C.Item = H;
			}
		}
		if (!C.Item.IsSet()) { return false; }
		Order(Out, C, XWText::Fmt(TEXT("Rule.Why.CraftBuyAppeasement"), TEXT("Item"), FText::FromString(Def.Name), TEXT("Piece"), FText::FromString(XWItems::Describe(World, C.Item)), TEXT("Gold"), XWText::Int(FMath::RoundToInt(BestPrice))));
		return true;
	}

	/** 打造检查（ECraftCheck）的英文 Id：长跑诊断 CraftSkipped 用 */
	const TCHAR* const CheckIds[] = { TEXT("Ok"), TEXT("UnknownEquipment"), TEXT("NotUnlocked"), TEXT("NoCraftBuilding"), TEXT("WrongAppeasementCount"), TEXT("BadAppeasement"), TEXT("MixedTiers"),
		TEXT("WrongAppeasementKind"), TEXT("BadLuxury"), TEXT("NotEnoughLuxury"), TEXT("BadStrategic"), TEXT("NotEnoughStrategic"), TEXT("NoSmith") };
	static_assert(UE_ARRAY_COUNT(CheckIds) == static_cast<int32>(ECraftCheck::Num), "ECraftCheck id table must change together with the enum");

	/** 首都库里没人穿的装备到了上限（信徒及以上的空槽 + 人数 × 盈余比例）：记一笔 CraftSkipped，返回 true 就不打 */
	bool CraftStockFull(const FXWWorld& World, const FCity& City, const FCivilization& Civ, const TArray<FItemHandle>& Stock)
	{
		int32 Unworn = 0;
		for (FItemHandle H : Stock)
		{
			const FItemInstance* It = World.Items.Find(H);
			if (It && XWEquipment::Find(It->DefId)) { ++Unworn; }
	}
	// 库存上限按信徒数：本国信徒及以上的空槽（武器、防具）+ 信徒及以上人数 × 盈余比例；首都库没人穿的装备到这么多才不打
	{
		int32 Ranked = 0, Empty = 0;
		for (FPersonHandle H : Civ.People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->Rank < ESequenceRank::Believer) { continue; }
			++Ranked;
			Empty += (P->EquipSlots[static_cast<int32>(EEquipSlot::Weapon)].IsSet() ? 0 : 1) + (P->EquipSlots[static_cast<int32>(EEquipSlot::Armor)].IsSet() ? 0 : 1);
		}
		const int32 Cap = FMath::Max(static_cast<int32>(XWAIRules::GetThreshold(TEXT("EquipmentStockFloor"))), Empty + FMath::CeilToInt(Ranked * XWAIRules::GetThreshold(TEXT("EquipmentStockSurplus"), &Civ)));   // 还没信徒时也留几件（凡人打仗也穿）
		if (Unworn >= Cap) { XWDiag::Count(TEXT("CraftSkipped"), TEXT("GearStockFull"), City.Civilization.Index); return true; }
	}
		return false;
	}

	/** 这座城有闲着的打造楼却没打成：记卡在哪一关；最想打的那件卡在安抚物或战略资源上，就去集市买缺的 */
	void ReportCraftBlocked(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, const FCivilization& Civ, FName SkipWhy, const FEquipmentDef* BlockedDef, FPersonHandle BlockedPatron, bool bBlockedStrategic, const FCraftParts& Parts, const TSet<FItemHandle>& Reserved, TArray<FXWCommand>& Out)
	{
		XWDiag::Count(TEXT("CraftSkipped"), SkipWhy, City.Civilization.Index);
		if (BlockedDef && BuyForCraft(World, Obs, City.Civilization, Civ, *BlockedDef, BlockedPatron, bBlockedStrategic, Parts.Appeasements, Reserved, Out))
		{
			XWDiag::Count(TEXT("CraftBuy"), bBlockedStrategic ? TEXT("Strategic") : TEXT("Appeasement"), City.Civilization.Index);
		}
	}

	/** 下打造的令：挑中的那件、出钱的人、用的安抚物与奇珍 */
	void OrderCraft(const FXWWorld& World, const FCityObservation& Obs, const FCraftParts& Parts, const FEquipmentDef* BestDef, const FCraftOrder& BestOrder, float BestValue, TArray<FXWCommand>& Out)
	{
		FXWCommand C;
		C.Verb = ECommandVerb::StartProject;
		C.Issuer = Obs.Issuer;
		C.City = Obs.City;
		C.Id = Parts.Project;
		C.Ids = { BestOrder.Equipment, BestOrder.Luxury };
		C.Items = BestOrder.Appeasements;
		C.Target = BestOrder.Patron;
		const FPerson* Patron = World.GetEntities().FindPerson(BestOrder.Patron);
		Order(Out, C, XWText::Fmt(TEXT("Rule.Why.Craft"), TEXT("Item"), FText::FromString(BestDef->Name), TEXT("Value"), XWText::Num(BestValue, 1),
			TEXT("Tier"), FText::FromString(GetGearTierName(XWCrafting::GetGearTier(World, BestOrder))))
			+ (Patron ? XWText::Fmt(TEXT("Rule.Why.CraftPatron"), TEXT("Name"), FText::FromString(Patron->Name)) : FString()));
	}

	/**
	 * 打造：观察层给了打造部件（有闲着的打造楼）才考虑；首都库没人穿的装备 ≥「装备存量上限」就不打。
	 * 解锁的装备里材料凑得齐（安抚物先扣掉给晋升留的；几件同一档、从高往低挑，无暇以上本国有人晋升要的留着）、
	 * 出钱的人（城里自己出得起的人，否则国库）金币 ≥ 装备价 ×「项目留钱倍数」、过打造检查的，挑底值四维加值总和最高的（同分按装备表顺序）。奇珍：存量最多的
	 */
	void DecideCraft(const FXWWorld& World, const FCityObservation& Obs, const FCity& City, const FCivilization& Civ, TArray<FXWCommand>& Out)
	{
		XW_DIAG_SCOPE("DecideCraft");   // 性能取样
		const XWModifiers::FGetCacheScope ModifierCache;   // 只出单子不改世界（性能）
		const FCraftParts& Parts = Obs.Craft;
		if (!Parts.bListed) { return; }
		const XWMarket::FListedCacheScope ListedCache;   // 这里只出单子、不改世界：挑出钱的人时每人每种装备都看集市，清单每城只算一次（性能）
		const XWTastes::FNeedCacheScope NeedCache;
		const FCityHandle Capital = World.GetCities().GetCapitalOf(City.Civilization);
		TArray<FItemHandle> Stock;
		if (Capital.IsSet()) { XWItems::GetStoredIn(World, Capital, Stock); }
		Stock.Sort();
		if (CraftStockFull(World, City, Civ, Stock)) { return; }
		const TSet<FItemHandle> Reserved = ReservedForPromotion(World, City.Civilization, Stock, static_cast<int32>(XWAIRules::GetThreshold(TEXT("CraftPromoteReserve"))));   // 只给接下来要升的几个人留
		FDistrictHandle District;
		XWProject::CanStart(World, Obs.City, Parts.Project, &District);
		const float Times = XWAIRules::GetThreshold(TEXT("ProjectReserveMultiple"));

		const FEquipmentDef* BestDef = nullptr;
		FCraftOrder BestOrder;
		float BestValue = -1.0f;
		// 长跑诊断 CraftSkipped：这座城有闲着的打造楼却没打成时，记各件装备里走得最远的那一关卡在哪
		int32 Deepest = 0;
		FName SkipWhy = TEXT("NoEquipment");
		auto Skip = [&Deepest, &SkipWhy](int32 Stage, FName Why) { if (Stage > Deepest) { Deepest = Stage; SkipWhy = Why; } };
		const FEquipmentDef* BlockedDef = nullptr;   // 最想打、卡在安抚物或战略资源上的那件：没打成就去集市买缺的
		FPersonHandle BlockedPatron;
		bool bBlockedStrategic = false;
		for (FName Id : Parts.Equipment)   // 装备表顺序
		{
			const FEquipmentDef* Def = XWEquipment::Find(Id);
			if (!ensureMsgf(Def, TEXT("[XW.Rules] Unknown equipment %s"), *Id.ToString())) { continue; }
			float Value = 0.0f;
			for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Value += Def->Bonus[A]; }
			if (Value <= BestValue) { continue; }
			// 谁出钱：城里有人自己出得起就他出（个人持有），否则国库
			const FPersonHandle Patron = PickPatron(World, City, *Def, XWCrafting::GetGoldCost(Id), Value);   // 个人出钱的门槛是装备价，当场要买的料下面再加
			if (!Patron.IsSet() && XWHoldings::Get(World, FHolder::Treasury(Obs_Civ(World, Obs)), EYieldType::Gold) < XWCrafting::GetGoldCost(Id) * Times) { Skip(1, TEXT("NoMoney")); continue; }

			// 安抚物：按标签，几件同一档，从高档往低挑；无暇以上本国有人晋升要这一档的留给晋升；给晋升留的那几件不动
			FCraftOrder Craft;
			Craft.Equipment = Id;
			Craft.Patron = Patron;
			bool bOk = false;
			for (int32 Tier = static_cast<int32>(EAppeasementTier::Num) - 1; Tier >= static_cast<int32>(EAppeasementTier::Common) && !bOk; --Tier)
			{
				if (Tier >= static_cast<int32>(EAppeasementTier::Flawless) && TierWantedForPromotion(World, Civ, static_cast<EAppeasementTier>(Tier))) { continue; }
				Craft.Appeasements.Reset();
				bOk = true;
				const int32 Pieces = XWCrafting::GetRecipe(World, *Def, GetGearTierOf(static_cast<EAppeasementTier>(Tier))).Appeasements;   // 凡品减料
				for (int32 Piece = 0; Piece < Pieces && bOk; ++Piece)
				{
					const EAttribute Want = XWEquipment::GetPieceAttribute(*Def, Piece);
					FItemHandle Pick;
					for (FItemHandle H : Parts.Appeasements)
					{
						if (Reserved.Contains(H) || Craft.Appeasements.Contains(H)) { continue; }
						const FItemInstance* It = World.Items.Find(H);
						if (It && XWEquipment::GetLeadAttribute(It->DefId) == Want && static_cast<int32>(It->Tier) == Tier) { Pick = H; break; }
					}
					if (Pick.IsSet()) { Craft.Appeasements.Add(Pick); } else { bOk = false; }
				}
			}
			if (!bOk) { Skip(2, TEXT("NoAppeasement")); if (!BlockedDef) { BlockedDef = Def; BlockedPatron = Patron; bBlockedStrategic = false; } continue; }

			// 奇珍：存量最多的（同量按部件顺序）
			FName Lux;
			float LuxStock = -1.0f;
			for (FName L : Parts.Luxuries)
			{
				const float Have = Civ.GetStockpile(L);
				if (Have < XWCrafting::GetRecipe(World, *Def, XWCrafting::GetGearTier(World, Craft)).LuxuryUnits) { continue; }
				if (Lux.IsNone() || Have > LuxStock) { Lux = L; LuxStock = Have; }
			}
			if (Lux.IsNone()) { Skip(3, TEXT("NoLuxury")); continue; }
			Craft.Luxury = Lux;
			if (Craft.Patron.IsSet() && XWHoldings::Get(World, FHolder::OfPerson(Craft.Patron), EYieldType::Gold) < XWCrafting::GetGoldCost(Id) + XWCrafting::GetPatronPurchaseCost(World, Obs.City, Craft))   // 料要照集市价买：买不起就国库出
			{
				Craft.Patron = FPersonHandle();
				if (XWHoldings::Get(World, FHolder::Treasury(Obs_Civ(World, Obs)), EYieldType::Gold) < XWCrafting::GetGoldCost(Id) * Times) { Skip(4, TEXT("NoMoneyForMaterials")); continue; }
			}
			if (const ECraftCheck R = XWCrafting::Check(World, Obs.City, District, Craft); R != ECraftCheck::Ok)
			{
				Skip(5, FName(*(FString(TEXT("Check.")) + CheckIds[static_cast<int32>(R)])));
				if (R == ECraftCheck::NotEnoughStrategic && (!BlockedDef || !bBlockedStrategic)) { BlockedDef = Def; BlockedPatron = Craft.Patron; bBlockedStrategic = true; }
				continue;
			}
			BestDef = Def;
			BestOrder = Craft;
			BestValue = Value;
		}
		if (!BestDef)
		{
			ReportCraftBlocked(World, Obs, City, Civ, SkipWhy, BlockedDef, BlockedPatron, bBlockedStrategic, Parts, Reserved, Out);
			return;
		}
		OrderCraft(World, Obs, Parts, BestDef, BestOrder, BestValue, Out);
	}
}
/** 城出手打谁：候选里目标格上站着的敌人，看得到血的少的先，否则离市中心近的先，再按格号 */
const FXWCommand* PickCityAttack(const FXWWorld& World, const FCityObservation& Obs)
{
	const FCity* City = World.GetCities().Find(Obs.City);
	if (!City) { return nullptr; }
	const FXWCommand* Best = nullptr;
	float BestBlood = TNumericLimits<float>::Max();
	int32 BestDist = MAX_int32;
	for (const FXWCommand& C : Obs.Actions)
	{
		if (C.Verb != ECommandVerb::CityAttack || C.Tile == INDEX_NONE) { continue; }
		const FObservedPerson* Target = Obs.People.FindByPredicate([&C](const FObservedPerson& O) { return O.Tile == C.Tile && O.bHostile && !O.bDowned; });
		if (!Target) { continue; }
		const float Blood = Target->bDivinityKnown ? Target->Divinity : TNumericLimits<float>::Max();
		const int32 Dist = World.GetGrid().GetDistance(City->CenterTile, C.Tile);
		if (Blood < BestBlood || (Blood == BestBlood && Dist < BestDist)) { Best = &C; BestBlood = Blood; BestDist = Dist; }
	}
	return Best;
}

namespace
{
	// ---- 城主那棵树的叶子（顺序由 Content/XW/Data/AI/Governor.json 定） ----

	/** 城主树的上下文：一座城这回合 */
	struct FGovernorTreeContext
	{
		const FXWWorld& World;
		const FCityObservation& Obs;
		const FCity& City;
		const FCivilization& Civ;
		FRandomStream& Rand;
		TArray<FXWCommand>& Out;
		/** 城的局面里看不看得见站着的敌人：第一个要用的叶子再算 */
		TOptional<bool> Threat;

		bool HasThreat()
		{
			if (!Threat.IsSet()) { Threat = Obs.People.ContainsByPredicate([](const FObservedPerson& P) { return P.bHostile && !P.bDowned; }); }
			return Threat.GetValue();
		}
	};

	/** 城主树的 8 个叶子：每个直接调用一段规则；「做成」= 这一步多出了要下的令 */
	struct FGovernorLeaves
	{
		FGovernorLeaves()
		{
			auto Add = [](const TCHAR* Name, TFunction<void(FGovernorTreeContext&)> Fn, const TCHAR* Note)
			{
				XWAITree::RegisterLeaf(EAITreeKind::Governor, Name, EAITreeNodeType::Action, [Fn = MoveTemp(Fn)](void* C)
				{
					FGovernorTreeContext& X = *static_cast<FGovernorTreeContext*>(C);
					const int32 Before = X.Out.Num();
					Fn(X);
					return X.Out.Num() > Before;
				}, Note);
			};
			Add(TEXT("Production"), [](FGovernorTreeContext& X) { DecideProduction(X.World, X.Obs, X.City, X.HasThreat(), X.Out); }, TEXT("AITree.Governor.Production"));
			Add(TEXT("Projects"), [](FGovernorTreeContext& X) { DecideProjects(X.World, X.Obs, X.Civ, X.Out); }, TEXT("AITree.Governor.Projects"));
			Add(TEXT("TradeRoute"), [](FGovernorTreeContext& X) { DecideTradeRoute(X.World, X.Obs, X.City, X.Rand, X.Out); }, TEXT("AITree.Governor.TradeRoute"));
			Add(TEXT("Craft"), [](FGovernorTreeContext& X) { DecideCraft(X.World, X.Obs, X.City, X.Civ, X.Out); }, TEXT("AITree.Governor.Craft"));
			Add(TEXT("CityAttack"), [](FGovernorTreeContext& X)
			{
				if (const FXWCommand* Shot = PickCityAttack(X.World, X.Obs)) { Order(X.Out, *Shot, XWText::Str(TEXT("Rule.Why.CityShoots"))); }
			}, TEXT("AITree.Governor.CityAttack"));
		}
	};
	FGovernorLeaves GGovernorLeaves;
}

void DecideGovernor(const FXWWorld& World, const FCityObservation& Obs, FRandomStream& Rand, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip)
{
	const FCity* City = World.GetCities().Find(Obs.City);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!City || !Civ) { return; }
	// 跑城主那棵树（Content/XW/Data/AI/Governor.json）；摧毁不在这里（规则从来不下）
	FGovernorTreeContext Context{ World, Obs, *City, *Civ, Rand, OutOrders, {} };
	XWAITree::Run(EAITreeKind::Governor, &Context);
}

} // namespace XWRules
