// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/XWParams.h"
#include "Entity/LifeStage.h"
#include "World/PersonaTags.h"

#include "Core/XWData.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/CityTypes.h"
#include "Entity/DistrictTypes.h"
#include "Movement/MovementRules.h"
#include "Progress/ProgressTypes.h"
#include "Vision/VisionTypes.h"
#include "World/AppeasementRoll.h"
#include "World/CityBorders.h"
#include "World/CityGrowth.h"
#include "World/CivilizationBirth.h"
#include "World/CombatStats.h"
#include "World/RegimeTypes.h"
#include "World/Crafting.h"
#include "World/Sequence.h"
#include "World/EquipmentTypes.h"
#include "World/Loyalty.h"
#include "World/Obedience.h"
#include "World/Missionary.h"
#include "World/Monsters.h"
#include "World/ProjectTypes.h"
#include "World/Serenity.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/TradeRoutes.h"
#include "World/Exploration.h"
#include "World/UnitActions.h"
#include "World/Wonders.h"
#include "World/LandmarkTypes.h"
#include "World/Diplomacy.h"
#include "Entity/SequenceTable.h"
#include "World/Observation.h"
#include "World/Experience.h"
#include "World/Aging.h"
#include "World/Era.h"
#include "World/OuterGods.h"
#include "World/GodWar.h"
#include "World/Ultimates.h"
#include "World/Authority.h"
#include "World/Edicts.h"
#include "World/Memorials.h"
#include "World/Holdings.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Captives.h"
#include "World/Market.h"
#include "World/Commerce.h"
#include "World/Relocation.h"
#include "World/Abyss.h"
#include "World/Aptitude.h"
#include "World/Dialogue.h"
#include "World/Assassination.h"
#include "World/Disasters.h"
#include "World/DivinityFlow.h"
#include "World/ReasonPool.h"
#include "World/Errands.h"
#include "World/Adam.h"
#include "World/HomeTerrain.h"
#include "World/Nyarlathotep.h"
#include "World/Documents.h"
#include "Entity/Personality.h"
#include "World/Network.h"
#include "World/Interests.h"
#include "World/Bonds.h"
#include "World/Stances.h"
#include "World/Family.h"
#include "World/Gaze.h"
#include "World/BuildingPosts.h"
#include "World/YogStart.h"
#include "Story/StoryEngine.h"
#include "World/Oracles.h"
#include "World/Dossier.h"
#include "World/Factions.h"
#include "World/YogAbilities.h"

namespace
{
	const TCHAR* ParamFile = TEXT("Params.csv");

	// --- 每个结构的字段清单：栏名就是 C++ 字段名，嵌套结构写成「外层.里层」 ---
	// ⚠️ 加字段时这里要跟着加一行，否则开局检查会报「表里多了一行不认识的」

	void Visit(FCityFoundingParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("RequiredFounders"), P.RequiredFounders);
		V.Field(TEXT("MinDistanceBetweenCities"), P.MinDistanceBetweenCities);
		V.Field(TEXT("InitialOwnedRadius"), P.InitialOwnedRadius);
		V.Field(TEXT("WorkRadius"), P.WorkRadius);
		V.Field(TEXT("BaseHousing"), P.BaseHousing);
		V.Field(TEXT("FreshWaterHousingBonus"), P.FreshWaterHousingBonus);
		V.Field(TEXT("CoastalHousingBonus"), P.CoastalHousingBonus);
		V.Field(TEXT("BaseCityStorage"), P.BaseCityStorage);
	}

	void Visit(FDistrictParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("MaxDistanceFromCenter"), P.MaxDistanceFromCenter);
		V.Field(TEXT("ImprovementGold"), P.ImprovementGold);
		V.Field(TEXT("TileWorkDeadlineFactor"), P.TileWorkDeadlineFactor);
		V.Field(TEXT("PurchaseGoldPerProduction"), P.PurchaseGoldPerProduction);
		V.Field(TEXT("CityCenterGold"), P.CityCenterGold);
		V.Field(TEXT("WithinFeatureRadius"), P.WithinFeatureRadius);
	}

	void Visit(FMovementCostParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("FlatCost"), P.FlatCost);
		V.Field(TEXT("HillsCost"), P.HillsCost);
		V.Field(TEXT("ForestCost"), P.ForestCost);
		V.Field(TEXT("RainforestCost"), P.RainforestCost);
		V.Field(TEXT("MarshCost"), P.MarshCost);
		V.Field(TEXT("RiverCrossingExtraCost"), P.RiverCrossingExtraCost);
		V.Field(TEXT("RoadCostByEra"), P.RoadCostByEra);   // 路随时代升级（内容审核第 9 批）
		V.Field(TEXT("RoadBridgeCostByEra"), P.RoadBridgeCostByEra);
	}

	void Visit(FRegimeParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("InheritDropHatred"), P.InheritDropHatred);   // 内容审核第 5 批
		V.Field(TEXT("NewCityYears"), P.NewCityYears);
		V.Field(TEXT("AbdicateAge"), P.AbdicateAge);
		V.Field(TEXT("AbdicateHeirYears"), P.AbdicateHeirYears);
		V.Field(TEXT("ConsulTermYears"), P.ConsulTermYears);
		V.Field(TEXT("ConfidenceLegitimacy"), P.ConfidenceLegitimacy);
		V.Field(TEXT("PartitionGratitude"), P.PartitionGratitude);
		V.Field(TEXT("LostCityContempt"), P.LostCityContempt);
		V.Field(TEXT("LostCityKingContempt"), P.LostCityKingContempt);
		V.Field(TEXT("KingGradeLine"), P.KingGradeLine);
		V.Field(TEXT("RetireLifeShare"), P.RetireLifeShare);
		V.Field(TEXT("BaseCentralization"), P.BaseCentralization);
		V.Field(TEXT("PolicyBaseSlots"), P.PolicyBaseSlots);
		V.Field(TEXT("OfficialShare"), P.OfficialShare);
		V.Field(TEXT("PolicyGainerAffection"), P.PolicyGainerAffection);
		V.Field(TEXT("PolicyLoserHatred"), P.PolicyLoserHatred);
	}

	void Visit(FVisionParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("BaseSightRadius"), P.BaseSightRadius);
		V.Field(TEXT("HillsSightBonus"), P.HillsSightBonus);
		V.Field(TEXT("MountainSightBonus"), P.MountainSightBonus);
	}

	void Visit(FBorderParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("CultureBase"), P.CultureBase);
		V.Field(TEXT("CultureCoefficient"), P.CultureCoefficient);
		V.Field(TEXT("CultureExponent"), P.CultureExponent);
		V.Field(TEXT("CultureMaxRadius"), P.CultureMaxRadius);
	}

	void Visit(FCityGrowthParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("BaseFoodToGrow"), P.BaseFoodToGrow);
		V.Field(TEXT("FoodPerPopStep"), P.FoodPerPopStep);
		V.Field(TEXT("FoodGrowthExponent"), P.FoodGrowthExponent);
		V.Field(TEXT("CityCenterFoodFloor"), P.CityCenterFoodFloor);
		V.Field(TEXT("CityCenterProductionFloor"), P.CityCenterProductionFloor);
		V.Field(TEXT("GrowthAtOneHeadroom"), P.GrowthAtOneHeadroom);
		V.Field(TEXT("GrowthAtHousingCap"), P.GrowthAtHousingCap);
		V.Field(TEXT("bHardStopAtHousing"), P.bHardStopAtHousing);
		V.Field(TEXT("FoodPerCitizen"), P.FoodPerCitizen);
		V.Field(TEXT("AssignFoodSurplus"), P.AssignFoodSurplus);
	}

	void Visit(FCivBirthParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("bAllowWildlandBirth"), P.bAllowWildlandBirth);
		V.Field(TEXT("FounderSearchRadius"), P.FounderSearchRadius);
		V.Field(TEXT("FounderSpreadCap"), P.FounderSpreadCap);
		V.Field(TEXT("FounderTerrainBonus"), P.FounderTerrainBonus);
		V.Field(TEXT("FounderWaitTurns"), P.FounderWaitTurns);
		V.Field(TEXT("SiteWeights.RegionalProduction"), P.SiteWeights.RegionalProduction);
		V.Field(TEXT("SiteWeights.RegionalFood"), P.SiteWeights.RegionalFood);
		V.Field(TEXT("SiteWeights.RegionalScience"), P.SiteWeights.RegionalScience);
		V.Field(TEXT("SiteWeights.RegionalCulture"), P.SiteWeights.RegionalCulture);
		V.Field(TEXT("SiteWeights.InnerFood"), P.SiteWeights.InnerFood);
		V.Field(TEXT("SiteWeights.InnerProduction"), P.SiteWeights.InnerProduction);
		V.Field(TEXT("SiteWeights.InnerScience"), P.SiteWeights.InnerScience);
		V.Field(TEXT("SiteWeights.InnerCulture"), P.SiteWeights.InnerCulture);
		V.Field(TEXT("SiteWeights.FreshWater"), P.SiteWeights.FreshWater);
		V.Field(TEXT("SiteWeights.Coastal"), P.SiteWeights.Coastal);
		V.Field(TEXT("SiteWeights.NewResource"), P.SiteWeights.NewResource);
		V.Field(TEXT("SiteWeights.StrategicResource"), P.SiteWeights.StrategicResource);
		V.Field(TEXT("SiteWeights.Ice"), P.SiteWeights.Ice);
		V.Field(TEXT("SiteWeights.RegionalRadius"), P.SiteWeights.RegionalRadius);
		V.Field(TEXT("SiteWeights.InnerRadius"), P.SiteWeights.InnerRadius);
		V.Field(TEXT("AdamPathway"), P.AdamPathway);
		V.Field(TEXT("ShelterAttitude"), P.ShelterAttitude);
		V.Field(TEXT("ShelterIdentity"), P.ShelterIdentity);
	}

	void Visit(FCombatParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("TroopBaseDamageRate"), P.TroopBaseDamageRate);
		V.Field(TEXT("DefenseCoefficient"), P.DefenseCoefficient);
		V.Field(TEXT("MainDamageScale"), P.MainDamageScale);
		V.Field(TEXT("TroopBandEdges"), P.TroopBandEdges);
		V.Field(TEXT("TroopBandCoefficients"), P.TroopBandCoefficients);
		V.Field(TEXT("BaseDamageRollMin"), P.BaseDamageRollMin);
		V.Field(TEXT("BaseDamageRollMax"), P.BaseDamageRollMax);
		V.Field(TEXT("BaseDamageRollSteps"), P.BaseDamageRollSteps);
		V.Field(TEXT("TileStackLimit"), P.TileStackLimit);
		V.Field(TEXT("WoundedRatio"), P.WoundedRatio);
		V.Field(TEXT("WoundedDecayPerTurn"), P.WoundedDecayPerTurn);
		V.Field(TEXT("DisengageTurns"), P.DisengageTurns);
		V.Field(TEXT("AttacksPerTurn"), P.AttacksPerTurn);
		V.Field(TEXT("BattleRoundsPerYear"), P.BattleRoundsPerYear);
		V.Field(TEXT("DownedDeathTurns"), P.DownedDeathTurns);
		V.Field(TEXT("MonsterChaseRadius"), P.MonsterChaseRadius);
		V.Field(TEXT("ZoneRadius"), P.ZoneRadius);
		V.Field(TEXT("GuardDistance"), P.GuardDistance);
		V.Field(TEXT("DomainMaxRounds"), P.DomainMaxRounds);
		V.Field(TEXT("SiegeIgnorePercent"), P.SiegeIgnorePercent);
		V.Field(TEXT("CityEngagedRecoveryPct"), P.CityEngagedRecoveryPct);
		V.Field(TEXT("RecoveryBasePct"), P.RecoveryBasePct);
		V.Field(TEXT("FieldRecoveryPct"), P.FieldRecoveryPct);
		V.Field(TEXT("FieldRecoveryGold"), P.FieldRecoveryGold);
		V.Field(TEXT("MilitiaReductionPerMortal"), P.MilitiaReductionPerMortal);
		V.Field(TEXT("MilitiaReductionMax"), P.MilitiaReductionMax);
		V.Field(TEXT("MonsterRecoverPercent"), P.MonsterRecoverPercent);
		V.Field(TEXT("StandUpRatio"), P.StandUpRatio);
		V.Field(TEXT("AttributeScaleBaseline"), P.AttributeScaleBaseline);
		V.Field(TEXT("AttributeScaleRate"), P.AttributeScaleRate);
		V.Field(TEXT("AttributeScaleMin"), P.AttributeScaleMin);
		V.Field(TEXT("AttributeScaleMax"), P.AttributeScaleMax);
		V.Field(TEXT("ContestedScaleMin"), P.ContestedScaleMin);
		V.Field(TEXT("ContestedScaleMax"), P.ContestedScaleMax);
		V.Field(TEXT("HealBaseRatio"), P.HealBaseRatio);
		V.Field(TEXT("MythicFormMultiplier"), P.MythicFormMultiplier);
	}

	void Visit(FLoyaltyParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("CitizenPressureScale"), P.CitizenPressureScale);
		V.Field(TEXT("DefectLineByMorale"), P.DefectLineByMorale);
		V.Field(TEXT("DisbandLineByMorale"), P.DisbandLineByMorale);
		V.Field(TEXT("CitizenPressureRange"), P.CitizenPressureRange);
		V.Field(TEXT("PullMaxPerYear"), P.PullMaxPerYear);
		V.Field(TEXT("GovernorShare"), P.GovernorShare);
		V.Field(TEXT("DefectThreshold"), P.DefectThreshold);
		V.Field(TEXT("LeanLoyaltyBelow"), P.LeanLoyaltyBelow);
		V.Field(TEXT("DisbandIdentityBelow"), P.DisbandIdentityBelow);
		V.Field(TEXT("DisbandShare"), P.DisbandShare);
		V.Field(TEXT("GarrisonFearPerStrength"), P.GarrisonFearPerStrength);
		V.Field(TEXT("GarrisonFearMax"), P.GarrisonFearMax);
		V.Field(TEXT("GarrisonTerrorPerYear"), P.GarrisonTerrorPerYear);
		V.Field(TEXT("CowedFear"), P.CowedFear);
		V.Field(TEXT("PacifyWindowYears"), P.PacifyWindowYears);
		V.Field(TEXT("PacifyYears"), P.PacifyYears);
		V.Field(TEXT("ConciliateYieldPct"), P.ConciliateYieldPct);
		V.Field(TEXT("ConciliateAffection"), P.ConciliateAffection);
		V.Field(TEXT("ConciliateTrust"), P.ConciliateTrust);
		V.Field(TEXT("SuppressCount"), P.SuppressCount);
		V.Field(TEXT("SuppressFear"), P.SuppressFear);
		V.Field(TEXT("SuppressTerror"), P.SuppressTerror);
		V.Field(TEXT("SuppressHatred"), P.SuppressHatred);
		V.Field(TEXT("EdifyFaith"), P.EdifyFaith);
		V.Field(TEXT("ResistYieldPenalty"), P.ResistYieldPenalty);
		V.Field(TEXT("EdifyPickBase"), P.EdifyPickBase);
		V.Field(TEXT("EdifyPickFaith"), P.EdifyPickFaith);
	}

	void Visit(FSerenityParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("bEffectsEnabled"), P.bEffectsEnabled);
		V.Field(TEXT("MoraleBase"), P.MoraleBase);
		V.Field(TEXT("MoraleIdentity"), P.MoraleIdentity);
		V.Field(TEXT("MoraleIdentityPivot"), P.MoraleIdentityPivot);
		V.Field(TEXT("MoraleLoyaltyKing"), P.MoraleLoyaltyKing);
		V.Field(TEXT("MoraleLoyaltyGovernor"), P.MoraleLoyaltyGovernor);
		V.Field(TEXT("MoraleLoyaltyPivot"), P.MoraleLoyaltyPivot);
		V.Field(TEXT("MoraleJoy"), P.MoraleJoy);
		V.Field(TEXT("MoraleGrief"), P.MoraleGrief);
		V.Field(TEXT("MoraleAnger"), P.MoraleAnger);
		V.Field(TEXT("MoraleTerror"), P.MoraleTerror);
		V.Field(TEXT("MoraleDespair"), P.MoraleDespair);
		V.Field(TEXT("JoyPerAmenityShare"), P.JoyPerAmenityShare);
	}

	void Visit(FTradeParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("TradeUnlock"), P.TradeUnlock);
		V.Field(TEXT("MaxRoutesPerCity"), P.MaxRoutesPerCity);
		V.Field(TEXT("MinPopulationToSend"), P.MinPopulationToSend);
		V.Field(TEXT("StayTurns"), P.StayTurns);
		V.Field(TEXT("GoldPerTurn"), P.GoldPerTurn);
		V.Field(TEXT("FaithPerTurn"), P.FaithPerTurn);
		V.Field(TEXT("InternationalMultiplier"), P.InternationalMultiplier);
		V.Field(TEXT("MaxTravelTurns"), P.MaxTravelTurns);
		V.Field(TEXT("PenetrationPerTurn"), P.PenetrationPerTurn);
		V.Field(TEXT("PenetrationTendency"), P.PenetrationTendency);
		V.Field(TEXT("MerchantShare"), P.MerchantShare);   // L9c 交易第二轮
	}

	void Visit(FUnitActionParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("ClearBaseYield"), P.ClearBaseYield);
		V.Field(TEXT("RainforestFoodShare"), P.RainforestFoodShare);
		V.Field(TEXT("MarshFoodScale"), P.MarshFoodScale);
	}


	void Visit(FFallenLeafParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("SearchRadius"), P.SearchRadius);
		V.Field(TEXT("OmenRadius"), P.OmenRadius);
		V.Field(TEXT("OmenSeeShare"), P.OmenSeeShare);
		V.Field(TEXT("ThresholdPerDifficulty"), P.ThresholdPerDifficulty);
		V.Field(TEXT("AppeasementsPerSite"), P.AppeasementsPerSite);
	}

	void Visit(FMythicGiftParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("WaitYears"), P.WaitYears);
		V.Field(TEXT("Difficulty"), P.Difficulty);
		V.Field(TEXT("Radius"), P.Radius);
	}

	void Visit(FWonderParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("LostRaceGoldShare"), P.LostRaceGoldShare);
	}

	void Visit(FSkillResearchParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("UnlockCost"), P.UnlockCost);
		V.Field(TEXT("GlobalUniqueFrom"), P.GlobalUniqueFrom);
		V.Field(TEXT("CopyGoldPerGrade"), P.CopyGoldPerGrade);   // 抄录图纸（L9c T1）
	}

	void Visit(FEquipmentParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("TierMultiplier"), P.TierMultiplier);
	}

	void Visit(FCraftingParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("AdeptSmithBonus"), P.AdeptSmithBonus);
		V.Field(TEXT("CommonAppeasements"), P.CommonAppeasements);
		V.Field(TEXT("CommonStrategicUnits"), P.CommonStrategicUnits);
		V.Field(TEXT("CommonLuxuryUnits"), P.CommonLuxuryUnits);
	}

	void Visit(FObedienceParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("ObeyLine"), P.ObeyLine);
		V.Field(TEXT("BargainLine"), P.BargainLine);
		V.Field(TEXT("DelayLine"), P.DelayLine);
		V.Field(TEXT("CherishedPenalty"), P.CherishedPenalty);
		V.Field(TEXT("CherishedAffection"), P.CherishedAffection);
		V.Field(TEXT("CentralizationWill"), P.CentralizationWill);
		V.Field(TEXT("GoalRiseWill"), P.GoalRiseWill);   // L8c6-7
		V.Field(TEXT("GoalFamilyDanger"), P.GoalFamilyDanger);
		V.Field(TEXT("DefianceTurns"), P.DefianceTurns);
		V.Field(TEXT("DefianceFear"), P.DefianceFear);
		V.Field(TEXT("SpareYears"), P.SpareYears);
		V.Field(TEXT("TrustLossOnDelay"), P.TrustLossOnDelay);
		V.Field(TEXT("TrustLossOnRefuse"), P.TrustLossOnRefuse);
		V.Field(TEXT("RewardDivinityPerPoint"), P.RewardDivinityPerPoint);
		V.Field(TEXT("CompanionDangerShare"), P.CompanionDangerShare);
		V.Field(TEXT("CompanionAffection"), P.CompanionAffection);
		V.Field(TEXT("FavorCovers"), P.FavorCovers);
		V.Field(TEXT("PromiseCovers"), P.PromiseCovers);
		V.Field(TEXT("GiftLoveCovers"), P.GiftLoveCovers);
		V.Field(TEXT("GiftLikeCovers"), P.GiftLikeCovers);
	}


	void Visit(FPromotionParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("TierCoverage"), P.TierCoverage);
		V.Field(TEXT("TierStoredReason"), P.TierStoredReason);
		V.Field(TEXT("TierHeadBonus"), P.TierHeadBonus);
		V.Field(TEXT("TierOtherBonus"), P.TierOtherBonus);
		V.Field(TEXT("OvertierFailPerPiece"), P.OvertierFailPerPiece);
		V.Field(TEXT("OvertierBonusPerPiece"), P.OvertierBonusPerPiece);
		V.Field(TEXT("OvertierMaxPieces"), P.OvertierMaxPieces);
	}

	void Visit(FLandmarkParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("DefensePercentPerPoint"), P.DefensePercentPerPoint);
		V.Field(TEXT("VisitRecoveryPerTurn"), P.VisitRecoveryPerTurn);
		V.Field(TEXT("AdjacentDistrictProductionPercent"), P.AdjacentDistrictProductionPercent);
	}

	void Visit(FExplorationParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("CondensePieces"), P.CondensePieces);
		V.Field(TEXT("LeafCallBonusSites"), P.LeafCallBonusSites);
		V.Field(TEXT("LeafCallBonusTier"), P.LeafCallBonusTier);
		V.Field(TEXT("Deadline"), P.Deadline);
		V.Field(TEXT("MaxTeam"), P.MaxTeam);
		V.Field(TEXT("BadDivinityPerDifficulty"), P.BadDivinityPerDifficulty);
		V.Field(TEXT("FightTurnsMax"), P.FightTurnsMax);
		V.Field(TEXT("ArenaReturnRadius"), P.ArenaReturnRadius);
		V.Field(TEXT("SeeRadius"), P.SeeRadius);
		V.Field(TEXT("DreamReveal"), P.DreamReveal);
		V.Field(TEXT("LeafPerYear"), P.LeafPerYear);
		V.Field(TEXT("LeafFirstYear"), P.LeafFirstYear);
		V.Field(TEXT("LeafMaxOnMap"), P.LeafMaxOnMap);
		V.Field(TEXT("LeafMinSpacing"), P.LeafMinSpacing);
		V.Field(TEXT("BondAffection"), P.BondAffection);
		V.Field(TEXT("BondTrust"), P.BondTrust);
		V.Field(TEXT("BondFought"), P.BondFought);
		V.Field(TEXT("DeathResentment"), P.DeathResentment);
		V.Field(TEXT("CareAffection"), P.CareAffection);
		V.Field(TEXT("FeudLine"), P.FeudLine);
		V.Field(TEXT("FeudDanger"), P.FeudDanger);
		V.Field(TEXT("EmbezzleScale"), P.EmbezzleScale);
		V.Field(TEXT("CheckAttrBase"), P.CheckAttrBase);
		V.Field(TEXT("CheckAttrSpan"), P.CheckAttrSpan);
		V.Field(TEXT("CheckChanceMin"), P.CheckChanceMin);
		V.Field(TEXT("CheckChanceMax"), P.CheckChanceMax);
	}

	void Visit(FDossierParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("MaxEntries"), P.MaxEntries);
		V.Field(TEXT("Shown"), P.Shown);
		V.Field(TEXT("ImportanceWeight"), P.ImportanceWeight);
		V.Field(TEXT("RecencyWeight"), P.RecencyWeight);
		V.Field(TEXT("RecencyDecay"), P.RecencyDecay);
		V.Field(TEXT("DefaultImportance"), P.DefaultImportance);
	}

	void Visit(FYogAbilityParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("EscalateCap"), P.EscalateCap);
		V.Field(TEXT("AppearAwe"), P.AppearAwe);
		V.Field(TEXT("AppearFear"), P.AppearFear);
		V.Field(TEXT("StartDivinity"), P.StartDivinity);
		V.Field(TEXT("PresenceRadius"), P.PresenceRadius);
		V.Field(TEXT("PresenceGaze"), P.PresenceGaze);
	}

	void Visit(FWarScoreParams& P, FXWParamVisitor& V)   // 战果（2.0 落地 B8-8）
	{
		V.Field(TEXT("ScorePerCity"), P.ScorePerCity);
		V.Field(TEXT("ScorePerDeathPct"), P.ScorePerDeathPct);
		V.Field(TEXT("ScoreGoalTaken"), P.ScoreGoalTaken);
		V.Field(TEXT("ScoreMax"), P.ScoreMax);
	}

	void Visit(FNyarParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("FirstYear"), P.FirstYear);
		V.Field(TEXT("GapMin"), P.GapMin);
		V.Field(TEXT("GapMax"), P.GapMax);
		V.Field(TEXT("StayMin"), P.StayMin);
		V.Field(TEXT("StayMax"), P.StayMax);
		V.Field(TEXT("TenseGrievance"), P.TenseGrievance);
		V.Field(TEXT("HatredAdd"), P.HatredAdd);
	}

	void Visit(FPathwayHomeParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("HomeYieldBonus"), P.HomeYieldBonus);
		V.Field(TEXT("HomeDisasterDamagePct"), P.HomeDisasterDamagePct);
	}

	void Visit(FAdamParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("LeakDivinity"), P.LeakDivinity);
		V.Field(TEXT("RescueShare"), P.RescueShare);
		V.Field(TEXT("RescueCooldown"), P.RescueCooldown);
		V.Field(TEXT("GuardianCount"), P.GuardianCount);
		V.Field(TEXT("BornMinAge"), P.BornMinAge);
		V.Field(TEXT("BornMaxAge"), P.BornMaxAge);
		V.Field(TEXT("BornTrust"), P.BornTrust);
		V.Field(TEXT("BornLoyalty"), P.BornLoyalty);
		V.Field(TEXT("StopAtPeople"), P.StopAtPeople);
	}

	void Visit(FOracleParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("GrowthGift"), P.GrowthGift);   // 内容审核第 3 批
		V.Field(TEXT("BlightPercentPerLevel"), P.BlightPercentPerLevel);
		V.Field(TEXT("DispleasureDecayPerYear"), P.DispleasureDecayPerYear);
		V.Field(TEXT("DispleasureFull"), P.DispleasureFull);
		V.Field(TEXT("WillingFaith"), P.WillingFaith);
		V.Field(TEXT("OfferCityFear"), P.OfferCityFear);
		V.Field(TEXT("OfferBelieverRespect"), P.OfferBelieverRespect);
		V.Field(TEXT("OfferOtherResentment"), P.OfferOtherResentment);
		V.Field(TEXT("OfferWillingResentment"), P.OfferWillingResentment);
		V.Field(TEXT("CareLine"), P.CareLine);
		V.Field(TEXT("SuitWeight1"), P.SuitWeight1);
		V.Field(TEXT("SuitWeight2"), P.SuitWeight2);
		V.Field(TEXT("SuitWeight3"), P.SuitWeight3);
		V.Field(TEXT("SuitWeight4"), P.SuitWeight4);
		V.Field(TEXT("RespectDone"), P.RespectDone);
		V.Field(TEXT("RespectExpired"), P.RespectExpired);
		V.Field(TEXT("DispleasureExpired"), P.DispleasureExpired);
		V.Field(TEXT("DivinityPerTier"), P.DivinityPerTier);
		V.Field(TEXT("AutopilotEdictBoost"), P.AutopilotEdictBoost);
	}

	void Visit(FYogStartParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("GraceTurns"), P.GraceTurns);
		V.Field(TEXT("RecommendedSpacing"), P.RecommendedSpacing);
		V.Field(TEXT("CandidateSight"), P.CandidateSight);
		V.Field(TEXT("RecommendedSites"), P.RecommendedSites);
	}

	void Visit(FDocumentParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("KeepYears"), P.KeepYears);
	}

	void Visit(FErrandParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("ReferencePower"), P.ReferencePower);
		V.Field(TEXT("MemberShare"), P.MemberShare);
		V.Field(TEXT("ExposureBase"), P.ExposureBase);
		V.Field(TEXT("ExposurePerMember"), P.ExposurePerMember);
		V.Field(TEXT("ExposureLimit"), P.ExposureLimit);
		V.Field(TEXT("EvalTurnsLeftShare"), P.EvalTurnsLeftShare);
		V.Field(TEXT("NudgeProgress"), P.NudgeProgress);
		V.Field(TEXT("StageProgress"), P.StageProgress);
	}

	void Visit(FHoldingsParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("DetailYears"), P.DetailYears);
	}

	void Visit(FReasonPoolParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("Total"), P.Total);
		V.Field(TEXT("SoulToGodShare"), P.SoulToGodShare);
		V.Field(TEXT("SanityLine"), P.SanityLine);
		V.Field(TEXT("InnerBarrierLiftYear"), P.InnerBarrierLiftYear);
		V.Field(TEXT("WakeCount"), P.WakeCount);
	}

	void Visit(FDivinityFlowParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("GodReasonToCap"), P.GodReasonToCap);
		V.Field(TEXT("GodRegenPct"), P.GodRegenPct);
		V.Field(TEXT("GodOfferingPerBeliever"), P.GodOfferingPerBeliever);
		V.Field(TEXT("PrayCondense"), P.PrayCondense);
		V.Field(TEXT("ServeCondense"), P.ServeCondense);
		V.Field(TEXT("CultivateCondense"), P.CultivateCondense);
		V.Field(TEXT("CityAuraCondense"), P.CityAuraCondense);
		V.Field(TEXT("CityAuraCondenseMax"), P.CityAuraCondenseMax);
		V.Field(TEXT("CondenseCost"), P.CondenseCost);
		V.Field(TEXT("GazeGiftPerYear"), P.GazeGiftPerYear);
	}

	void Visit(FRevenueParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("TaxLight"), P.TaxLight);
		V.Field(TEXT("TaxMedium"), P.TaxMedium);
		V.Field(TEXT("TaxHeavy"), P.TaxHeavy);
		V.Field(TEXT("HeavyGovernorAffection"), P.HeavyGovernorAffection);
		V.Field(TEXT("HeavyPeopleAffection"), P.HeavyPeopleAffection);
		V.Field(TEXT("LightGovernorAffection"), P.LightGovernorAffection);
		V.Field(TEXT("LightPeopleAffection"), P.LightPeopleAffection);
		V.Field(TEXT("RemissionNegativeTurns"), P.RemissionNegativeTurns);
		V.Field(TEXT("RemissionYears"), P.RemissionYears);
		V.Field(TEXT("WithholdDivisor"), P.WithholdDivisor);
		V.Field(TEXT("GoalWealthWill"), P.GoalWealthWill);   // L8c6-7
		V.Field(TEXT("GoalWealthGreed"), P.GoalWealthGreed);
		V.Field(TEXT("WithholdMax"), P.WithholdMax);
		V.Field(TEXT("GraftBase"), P.GraftBase);
		V.Field(TEXT("GraftMax"), P.GraftMax);
		V.Field(TEXT("GraftCensor"), P.GraftCensor);
		V.Field(TEXT("GraftLeverage"), P.GraftLeverage);
		V.Field(TEXT("GraftDependents"), P.GraftDependents);
		V.Field(TEXT("SalaryOfficial"), P.SalaryOfficial);
		V.Field(TEXT("SalaryRetainer"), P.SalaryRetainer);
		V.Field(TEXT("CitizenWage"), P.CitizenWage);   // L9c 交易第二轮
		V.Field(TEXT("ErrandWage"), P.ErrandWage);
		V.Field(TEXT("GoldYieldScale"), P.GoldYieldScale);
		V.Field(TEXT("ArrearsResentment"), P.ArrearsResentment);
		V.Field(TEXT("ArrearsResentmentTurns"), P.ArrearsResentmentTurns);
		V.Field(TEXT("ArrearsUpkeepMin"), P.ArrearsUpkeepMin);
		V.Field(TEXT("LootTreasuryShare"), P.LootTreasuryShare);
		V.Field(TEXT("CapitalLootShare"), P.CapitalLootShare);
		V.Field(TEXT("LootGiftShare"), P.LootGiftShare);
		V.Field(TEXT("ArrearsAnger"), P.ArrearsAnger);
		V.Field(TEXT("InheritSpouseShare"), P.InheritSpouseShare);
		V.Field(TEXT("DockPayYears"), P.DockPayYears);
		V.Field(TEXT("DockPayResentment"), P.DockPayResentment);
		V.Field(TEXT("RecoverResentment"), P.RecoverResentment);
		V.Field(TEXT("GraftContempt"), P.GraftContempt);
		V.Field(TEXT("GraftCentralizationBase"), P.GraftCentralizationBase);
	}

	void Visit(FDisasterParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("FloodPillageChance"), P.FloodPillageChance);
		V.Field(TEXT("FloodFoodKeep"), P.FloodFoodKeep);
		V.Field(TEXT("FertileYears"), P.FertileYears);
		V.Field(TEXT("FertileFood"), P.FertileFood);
		V.Field(TEXT("DroughtFood"), P.DroughtFood);
		V.Field(TEXT("ReliefRepairGold"), P.ReliefRepairGold);
		V.Field(TEXT("ReliefFoodGold"), P.ReliefFoodGold);
		V.Field(TEXT("ReliefDroughtGold"), P.ReliefDroughtGold);
		// 2.0 落地 B8b
		V.Field(TEXT("MajorChance"), P.MajorChance);
		V.Field(TEXT("FloodPillageChanceMajor"), P.FloodPillageChanceMajor);
		V.Field(TEXT("FloodDeathsMajor"), P.FloodDeathsMajor);
		V.Field(TEXT("FertileFoodMajor"), P.FertileFoodMajor);
		V.Field(TEXT("FertileYearsMajor"), P.FertileYearsMajor);
		V.Field(TEXT("VolcanoEruptChance"), P.VolcanoEruptChance);
		V.Field(TEXT("VolcanoPillageChance"), P.VolcanoPillageChance);
		V.Field(TEXT("VolcanoBuildingChance"), P.VolcanoBuildingChance);
		V.Field(TEXT("VolcanoDeaths"), P.VolcanoDeaths);
		V.Field(TEXT("VolcanoDeathsMajor"), P.VolcanoDeathsMajor);
		V.Field(TEXT("VolcanicSoilChance"), P.VolcanicSoilChance);
		V.Field(TEXT("QuakeMinProximity"), P.QuakeMinProximity);
		V.Field(TEXT("QuakePillageChance"), P.QuakePillageChance);
		V.Field(TEXT("QuakeBuildingChance"), P.QuakeBuildingChance);
		V.Field(TEXT("QuakeBuildingChanceMajor"), P.QuakeBuildingChanceMajor);
		V.Field(TEXT("QuakeDeaths"), P.QuakeDeaths);
		V.Field(TEXT("QuakeDeathsMajor"), P.QuakeDeathsMajor);
		V.Field(TEXT("QuakeOreYears"), P.QuakeOreYears);
		V.Field(TEXT("QuakeOreProduction"), P.QuakeOreProduction);
		V.Field(TEXT("FireDeaths"), P.FireDeaths);
		V.Field(TEXT("FireDeathsMajor"), P.FireDeathsMajor);
		V.Field(TEXT("BurntYears"), P.BurntYears);
		V.Field(TEXT("BurntFood"), P.BurntFood);
		V.Field(TEXT("FireGuardRadius"), P.FireGuardRadius);
		V.Field(TEXT("GeothermalFissureChance"), P.GeothermalFissureChance);
		V.Field(TEXT("TerrorPerDeath"), P.TerrorPerDeath);
		V.Field(TEXT("ReliefBuildingGold"), P.ReliefBuildingGold);
		V.Field(TEXT("ReliefDeathGold"), P.ReliefDeathGold);
	}

	void Visit(FFactionParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("HateLine"), P.HateLine);
		V.Field(TEXT("WillLine"), P.WillLine);
		V.Field(TEXT("GlueHate"), P.GlueHate);
		V.Field(TEXT("CourageBase"), P.CourageBase);
		V.Field(TEXT("PowerLine"), P.PowerLine);
		V.Field(TEXT("DiscontentStep"), P.DiscontentStep);
		V.Field(TEXT("AIGrantPower"), P.AIGrantPower);
		V.Field(TEXT("GrantGratitude"), P.GrantGratitude);
		V.Field(TEXT("ConcessionFear"), P.ConcessionFear);
		V.Field(TEXT("BacklashYears"), P.BacklashYears);
		V.Field(TEXT("PetitionWaitTurns"), P.PetitionWaitTurns);
		V.Field(TEXT("ProxyGratitude"), P.ProxyGratitude);
		V.Field(TEXT("CentralizationBase"), P.CentralizationBase);
		V.Field(TEXT("JoinAffection"), P.JoinAffection);
		V.Field(TEXT("MinMembers"), P.MinMembers);
	}

	void Visit(FMemorialParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("ConcealLine"), P.ConcealLine);
		V.Field(TEXT("FlatteryStep"), P.FlatteryStep);
		V.Field(TEXT("FlatteryMax"), P.FlatteryMax);
		V.Field(TEXT("ConcealLeverage"), P.ConcealLeverage);
		V.Field(TEXT("ConcealShare"), P.ConcealShare);
		V.Field(TEXT("FlatteryTurns"), P.FlatteryTurns);
		V.Field(TEXT("ApproveGratitude"), P.ApproveGratitude);
		V.Field(TEXT("RejectAffection"), P.RejectAffection);
		V.Field(TEXT("RejectRespect"), P.RejectRespect);
		V.Field(TEXT("AmendAffection"), P.AmendAffection);
		V.Field(TEXT("ReadAffection"), P.ReadAffection);
		V.Field(TEXT("HoldTurns"), P.HoldTurns);
		V.Field(TEXT("HoldAffection"), P.HoldAffection);
		V.Field(TEXT("EyesMax"), P.EyesMax);
		V.Field(TEXT("EyesLeakPct"), P.EyesLeakPct);
		V.Field(TEXT("EyesLeakResentment"), P.EyesLeakResentment);
		V.Field(TEXT("SwayRespect"), P.SwayRespect);
		V.Field(TEXT("SwayPerYear"), P.SwayPerYear);
		V.Field(TEXT("YearChangeShare"), P.YearChangeShare);
		V.Field(TEXT("ImpeachGrudge"), P.ImpeachGrudge);
		V.Field(TEXT("GoalRevengeImpeach"), P.GoalRevengeImpeach);   // L8c6-7
		V.Field(TEXT("GreetingGraceBelow"), P.GreetingGraceBelow);
		V.Field(TEXT("WillDreadWeight"), P.WillDreadWeight);
		V.Field(TEXT("WillLegitimacyWeight"), P.WillLegitimacyWeight);
		V.Field(TEXT("WillLegitimacyMid"), P.WillLegitimacyMid);
		V.Field(TEXT("DelegateCloseAffection"), P.DelegateCloseAffection);
		V.Field(TEXT("CaseMergeCourts"), P.CaseMergeCourts);
		V.Field(TEXT("CaseIgnoreGraceDown"), P.CaseIgnoreGraceDown);
		V.Field(TEXT("CaseIgnoreResent"), P.CaseIgnoreResent);
		V.Field(TEXT("DraftMax"), P.DraftMax);
		V.Field(TEXT("DraftCareLine"), P.DraftCareLine);
		V.Field(TEXT("DraftHateLine"), P.DraftHateLine);
		V.Field(TEXT("DraftFriendScale"), P.DraftFriendScale);
		V.Field(TEXT("DraftFoeScale"), P.DraftFoeScale);
		V.Field(TEXT("SentenceDockRatio"), P.SentenceDockRatio);
		V.Field(TEXT("SentenceDemoteRatio"), P.SentenceDemoteRatio);
		V.Field(TEXT("PromoteRivalLine"), P.PromoteRivalLine);
		V.Field(TEXT("InnocenceLine"), P.InnocenceLine);
		V.Field(TEXT("WarPleaGrievance"), P.WarPleaGrievance);
		V.Field(TEXT("WarPleaHate"), P.WarPleaHate);
		V.Field(TEXT("TreasuryLowYears"), P.TreasuryLowYears);
		V.Field(TEXT("EnvoyShift"), P.EnvoyShift);
		V.Field(TEXT("EnvoySnub"), P.EnvoySnub);
		V.Field(TEXT("HeirPleaAge"), P.HeirPleaAge);
		V.Field(TEXT("CultShare"), P.CultShare);
		V.Field(TEXT("SwayLine"), P.SwayLine);
		V.Field(TEXT("UnrestReliefPerPop"), P.UnrestReliefPerPop);
		V.Field(TEXT("AdmirerLine"), P.AdmirerLine);
		V.Field(TEXT("AdmirerYears"), P.AdmirerYears);
		V.Field(TEXT("MarriageSnub"), P.MarriageSnub);
		V.Field(TEXT("HeirGapLine"), P.HeirGapLine);
		V.Field(TEXT("ArrearsGrudgeLine"), P.ArrearsGrudgeLine);
		V.Field(TEXT("SitBigTop"), P.SitBigTop);
		V.Field(TEXT("SitBigGraceLine"), P.SitBigGraceLine);
		V.Field(TEXT("DramaLean"), P.DramaLean);
	}

	void Visit(FEdictParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("CourtUses"), P.CourtUses);
		V.Field(TEXT("CelebrateRespect"), P.CelebrateRespect);
		V.Field(TEXT("SummonsPerCourt"), P.SummonsPerCourt);
		V.Field(TEXT("SummonsPerYear"), P.SummonsPerYear);
		V.Field(TEXT("SelfStake"), P.SelfStake);
		V.Field(TEXT("WillPromise"), P.WillPromise);
		V.Field(TEXT("PromiseGold"), P.PromiseGold);
		V.Field(TEXT("PromiseTurns"), P.PromiseTurns);
		V.Field(TEXT("WillPressure"), P.WillPressure);
		V.Field(TEXT("PressureRespect"), P.PressureRespect);
		V.Field(TEXT("PressureResentment"), P.PressureResentment);
		V.Field(TEXT("SealStakeLine"), P.SealStakeLine);
		V.Field(TEXT("ForceRespect"), P.ForceRespect);
		V.Field(TEXT("ForceResentment"), P.ForceResentment);
		V.Field(TEXT("BrokenTrust"), P.BrokenTrust);
		V.Field(TEXT("BrokenResentment"), P.BrokenResentment);
		V.Field(TEXT("BrokenLegitimacy"), P.BrokenLegitimacy);
		V.Field(TEXT("KeptGratitude"), P.KeptGratitude);
		V.Field(TEXT("BargainRestTurns"), P.BargainRestTurns);
		V.Field(TEXT("EagerDivisor"), P.EagerDivisor);
		V.Field(TEXT("EagerMin"), P.EagerMin);
		V.Field(TEXT("EagerMax"), P.EagerMax);
		V.Field(TEXT("RewardSmall"), P.RewardSmall);
		V.Field(TEXT("RewardLarge"), P.RewardLarge);
		V.Field(TEXT("FavoriteMax"), P.FavoriteMax);
		V.Field(TEXT("FavoriteProgressPct"), P.FavoriteProgressPct);
		V.Field(TEXT("CensorProgressPct"), P.CensorProgressPct);
		V.Field(TEXT("RewardEnvy"), P.RewardEnvy);
		V.Field(TEXT("FavorEnvy"), P.FavorEnvy);
		V.Field(TEXT("DemoteFear"), P.DemoteFear);
		V.Field(TEXT("DisgraceContempt"), P.DisgraceContempt);
		V.Field(TEXT("ExposedLieContempt"), P.ExposedLieContempt);
		V.Field(TEXT("ExecuteFear"), P.ExecuteFear);
		V.Field(TEXT("ChangeEraLegitimacy"), P.ChangeEraLegitimacy);
		V.Field(TEXT("SchemesBishopBonus"), P.SchemesBishopBonus);
		V.Field(TEXT("ExposedHatred"), P.ExposedHatred);
		V.Field(TEXT("ExposedRelation"), P.ExposedRelation);
		V.Field(TEXT("ExposedRespect"), P.ExposedRespect);
		V.Field(TEXT("BribeMinGold"), P.BribeMinGold);
		V.Field(TEXT("TrainingDivinityStep"), P.TrainingDivinityStep);
		V.Field(TEXT("PagePips"), P.PagePips);
		V.Field(TEXT("KnightPips"), P.KnightPips);
		V.Field(TEXT("QueenPips"), P.QueenPips);
		V.Field(TEXT("KingPips"), P.KingPips);
		V.Field(TEXT("MediateFeud"), P.MediateFeud);
		V.Field(TEXT("MediateRelief"), P.MediateRelief);
		V.Field(TEXT("MediateGratitude"), P.MediateGratitude);
		V.Field(TEXT("TeamRefuseLine"), P.TeamRefuseLine);
		V.Field(TEXT("BefriendOpinionLine"), P.BefriendOpinionLine);
		V.Field(TEXT("PromoteFirstMax"), P.PromoteFirstMax);   // 内容审核第 1 批
		V.Field(TEXT("MoveFiefScale"), P.MoveFiefScale);
		V.Field(TEXT("MoveFiefCap"), P.MoveFiefCap);
		V.Field(TEXT("EvaluateYears"), P.EvaluateYears);
		V.Field(TEXT("EvaluateUpScore"), P.EvaluateUpScore);
		V.Field(TEXT("EvaluateFailPenalty"), P.EvaluateFailPenalty);
		V.Field(TEXT("GuiltFear"), P.GuiltFear);   // 内容审核第 5 批
		V.Field(TEXT("GuiltHatred"), P.GuiltHatred);
		V.Field(TEXT("EvaluateDemoteHatred"), P.EvaluateDemoteHatred);
		V.Field(TEXT("TrialGrudgeLine"), P.TrialGrudgeLine);
		V.Field(TEXT("ReliefYears"), P.ReliefYears);
		V.Field(TEXT("ReliefSerenity"), P.ReliefSerenity);
		V.Field(TEXT("AmnestyYears"), P.AmnestyYears);
		V.Field(TEXT("AmnestySerenity"), P.AmnestySerenity);
	}

	void Visit(FAuthorityParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("GraceRespect"), P.GraceRespect);
		V.Field(TEXT("GraceAffection"), P.GraceAffection);
		V.Field(TEXT("GraceGratitude"), P.GraceGratitude);
		V.Field(TEXT("DreadContempt"), P.DreadContempt);
		V.Field(TEXT("LegitimacyOraclePerTier"), P.LegitimacyOraclePerTier);
		V.Field(TEXT("LegitimacyOmen"), P.LegitimacyOmen);
		V.Field(TEXT("LegitimacyDeceitExposed"), P.LegitimacyDeceitExposed);
		V.Field(TEXT("WillDread"), P.WillDread);
		V.Field(TEXT("WillLegitimacy"), P.WillLegitimacy);
		V.Field(TEXT("WillLoyalty"), P.WillLoyalty);
		V.Field(TEXT("WillLoyaltyBase"), P.WillLoyaltyBase);
		V.Field(TEXT("WillFaith"), P.WillFaith);
		V.Field(TEXT("WillFaithBase"), P.WillFaithBase);
		V.Field(TEXT("WillLeverage"), P.WillLeverage);
		V.Field(TEXT("WillFavorOwed"), P.WillFavorOwed);
		V.Field(TEXT("WillArrears"), P.WillArrears);
		V.Field(TEXT("WillArrearsMax"), P.WillArrearsMax);
		V.Field(TEXT("WillHostage"), P.WillHostage);   // L6
	}

	void Visit(FEraParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("EntryCount"), P.EntryCount);
		V.Field(TEXT("GodsQuasiCount"), P.GodsQuasiCount);
	}

	void Visit(FOuterArrivalParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("DivinityPerStrength"), P.DivinityPerStrength);
		V.Field(TEXT("ArriveEveryYears"), P.ArriveEveryYears);
		V.Field(TEXT("OmenYearsDefault"), P.OmenYearsDefault);
		V.Field(TEXT("LandMinCapitalDistance"), P.LandMinCapitalDistance);
		V.Field(TEXT("LandMinTreeDistance"), P.LandMinTreeDistance);
		V.Field(TEXT("RoundStrengthPct"), P.RoundStrengthPct);
		V.Field(TEXT("BurnBuildingsPerYear"), P.BurnBuildingsPerYear);
		V.Field(TEXT("BurnDeathPct"), P.BurnDeathPct);
		V.Field(TEXT("MadnessTerror"), P.MadnessTerror);
		V.Field(TEXT("OldOneDescendNearCapital"), P.OldOneDescendNearCapital);
		V.Field(TEXT("OldOneHarmRadius"), P.OldOneHarmRadius);
		V.Field(TEXT("OldOneHarmPerYear"), P.OldOneHarmPerYear);
		V.Field(TEXT("CorpseBecomesWonder"), P.CorpseBecomesWonder);
	}

	void Visit(FStarBattleParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("MaxTeam"), P.MaxTeam);
		V.Field(TEXT("FightYearsMax"), P.FightYearsMax);
		V.Field(TEXT("AIJoinRadius"), P.AIJoinRadius);
		V.Field(TEXT("AIPowerRatio"), P.AIPowerRatio);
		V.Field(TEXT("ReturnRadius"), P.ReturnRadius);
	}

	void Visit(FExpeditionParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("ShubCost"), P.ShubCost);
		V.Field(TEXT("MaxTeam"), P.MaxTeam);
		V.Field(TEXT("RequireAdamAndYog"), P.RequireAdamAndYog);
	}

	void Visit(FUltimateParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("MaddenDeathPct"), P.MaddenDeathPct);
		V.Field(TEXT("AmbitionLine"), P.AmbitionLine);
		V.Field(TEXT("BesiegeRadius"), P.BesiegeRadius);
		V.Field(TEXT("FrenzyMoodLine"), P.FrenzyMoodLine);
	}

	void Visit(FAgingParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("TurnsPerYear"), P.TurnsPerYear);
		V.Field(TEXT("TurnsPerCourt"), P.TurnsPerCourt);
		V.Field(TEXT("MortalVariance"), P.MortalVariance);
		V.Field(TEXT("DeathChancePerYear"), P.DeathChancePerYear);
		V.Field(TEXT("DeclineStartShare"), P.DeclineStartShare);
		V.Field(TEXT("DeclinePerYear"), P.DeclinePerYear);
		V.Field(TEXT("DeclineLateShare"), P.DeclineLateShare);
		V.Field(TEXT("DeclineLatePerYear"), P.DeclineLatePerYear);
	}

	void Visit(FPersonalityParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("DominantBase"), P.DominantBase);
		V.Field(TEXT("AuxiliaryBase"), P.AuxiliaryBase);
		V.Field(TEXT("TertiaryBase"), P.TertiaryBase);
		V.Field(TEXT("InferiorBase"), P.InferiorBase);
		V.Field(TEXT("ShadowBase"), P.ShadowBase);
		V.Field(TEXT("Noise"), P.Noise);
		V.Field(TEXT("TraitBase"), P.TraitBase);
		V.Field(TEXT("TraitSpan"), P.TraitSpan);
	}

	void Visit(FNetworkParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("RecentSources"), P.RecentSources);
		V.Field(TEXT("AdeptTurns"), P.AdeptTurns);
		V.Field(TEXT("AcquaintanceCap"), P.AcquaintanceCap);
	}

	void Visit(FTasteParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("ParentShare"), P.ParentShare);
		V.Field(TEXT("LuxuryLike"), P.LuxuryLike);
		V.Field(TEXT("LuxuryLikeCount"), P.LuxuryLikeCount);
		V.Field(TEXT("LuxuryDislike"), P.LuxuryDislike);
		V.Field(TEXT("LuxuryDislikeCount"), P.LuxuryDislikeCount);
		V.Field(TEXT("LoveLine"), P.LoveLine);
		V.Field(TEXT("LikeLine"), P.LikeLine);
		V.Field(TEXT("NeedLuxuryMax"), P.NeedLuxuryMax);
		V.Field(TEXT("GiftLove"), P.GiftLove);
		V.Field(TEXT("GiftLike"), P.GiftLike);
		V.Field(TEXT("GiftNeutral"), P.GiftNeutral);
		V.Field(TEXT("GiftDislike"), P.GiftDislike);
		V.Field(TEXT("GiftHate"), P.GiftHate);
		V.Field(TEXT("GiftNeedGratitude"), P.GiftNeedGratitude);
		V.Field(TEXT("GiftDecayTurns"), P.GiftDecayTurns);
		V.Field(TEXT("GiftTasteGain"), P.GiftTasteGain);
		V.Field(TEXT("GiftOpinionScale"), P.GiftOpinionScale);
		V.Field(TEXT("AiGiftLoyaltyBelow"), P.AiGiftLoyaltyBelow);
		V.Field(TEXT("AiGiftLuxuryKeep"), P.AiGiftLuxuryKeep);
		V.Field(TEXT("LuxuryJoyBase"), P.LuxuryJoyBase);
		V.Field(TEXT("LuxuryJoyLike"), P.LuxuryJoyLike);
		V.Field(TEXT("LuxuryJoyLove"), P.LuxuryJoyLove);
		V.Field(TEXT("LuxuryJoyMax"), P.LuxuryJoyMax);
		V.Field(TEXT("DealTasteSpan"), P.DealTasteSpan);
	}

	void Visit(FMoraleParams& P, FXWParamVisitor& V)   // 战斗里的心气与小队（第一版落地 L7b）
	{
		V.Field(TEXT("BreakLine"), P.BreakLine);
		V.Field(TEXT("InspireBase"), P.InspireBase);
		V.Field(TEXT("InspireGracePivot"), P.InspireGracePivot);
		V.Field(TEXT("InspirePerGrace"), P.InspirePerGrace);
		V.Field(TEXT("InspireMin"), P.InspireMin);
		V.Field(TEXT("InspireMax"), P.InspireMax);
		V.Field(TEXT("AllyDownTerror"), P.AllyDownTerror);
		V.Field(TEXT("CherishedDownTerror"), P.CherishedDownTerror);
		V.Field(TEXT("CherishedDownAnger"), P.CherishedDownAnger);
		V.Field(TEXT("CherishedLine"), P.CherishedLine);
		V.Field(TEXT("HitByHigherTerror"), P.HitByHigherTerror);
		V.Field(TEXT("HalfDownTerror"), P.HalfDownTerror);
		V.Field(TEXT("DisengagedTerrorDecay"), P.DisengagedTerrorDecay);
		V.Field(TEXT("ContagionTerror"), P.ContagionTerror);
		V.Field(TEXT("ContagionResentment"), P.ContagionResentment);
		V.Field(TEXT("InspireRadius"), P.InspireRadius);
		V.Field(TEXT("InspireDamagePct"), P.InspireDamagePct);
		V.Field(TEXT("InspireTurns"), P.InspireTurns);
		V.Field(TEXT("InspireTerrorRelief"), P.InspireTerrorRelief);
		V.Field(TEXT("FreezeTurns"), P.FreezeTurns);
		V.Field(TEXT("BerserkTurns"), P.BerserkTurns);
		V.Field(TEXT("FleeSearchRadius"), P.FleeSearchRadius);
	}

	void Visit(FCaptiveParams& P, FXWParamVisitor& V)   // 俘获、下狱与城破处置（L7b）
	{
		V.Field(TEXT("ReleaseGratitude"), P.ReleaseGratitude);
		V.Field(TEXT("RecruitIdentity"), P.RecruitIdentity);
		V.Field(TEXT("RecruitLoyalty"), P.RecruitLoyalty);
		V.Field(TEXT("RansomBase"), P.RansomBase);
		V.Field(TEXT("RansomPerRank"), P.RansomPerRank);
		V.Field(TEXT("RansomOpinionLine"), P.RansomOpinionLine);
		V.Field(TEXT("ImprisonResentment"), P.ImprisonResentment);
		V.Field(TEXT("ImprisonReleaseResentment"), P.ImprisonReleaseResentment);
		V.Field(TEXT("CherishedLine"), P.CherishedLine);
		V.Field(TEXT("HeldOpinionPerYear"), P.HeldOpinionPerYear);
		V.Field(TEXT("FleeChance"), P.FleeChance);
		V.Field(TEXT("PillagePersonalShare"), P.PillagePersonalShare);
		V.Field(TEXT("PillageAnger"), P.PillageAnger);
		V.Field(TEXT("PillageOpinion"), P.PillageOpinion);
		V.Field(TEXT("PillageImprovementChance"), P.PillageImprovementChance);
		V.Field(TEXT("MassacreShare"), P.MassacreShare);
		V.Field(TEXT("MassacreTerror"), P.MassacreTerror);
		V.Field(TEXT("MassacreIdentity"), P.MassacreIdentity);
		V.Field(TEXT("MassacreOpinion"), P.MassacreOpinion);
		V.Field(TEXT("MassacreWitnessOpinion"), P.MassacreWitnessOpinion);
		V.Field(TEXT("AIMassacreGrudge"), P.AIMassacreGrudge);
		V.Field(TEXT("AIPillageGreed"), P.AIPillageGreed);
	}

	void Visit(FDialogueParams& P, FXWParamVisitor& V)   // 群聊工作台（C1-7；原对话与说服 L8b-5）
	{
		V.Field(TEXT("GoodLine"), P.GoodLine);
		V.Field(TEXT("BadLine"), P.BadLine);
		V.Field(TEXT("TendencyWeight"), P.TendencyWeight);
		V.Field(TEXT("KeepClosed"), P.KeepClosed);
		V.Field(TEXT("FollowUps"), P.FollowUps);
		V.Field(TEXT("TopicLines"), P.TopicLines);
		V.Field(TEXT("StanceLine"), P.StanceLine);
		V.Field(TEXT("FactionLean"), P.FactionLean);
		V.Field(TEXT("FollowLine"), P.FollowLine);
		V.Field(TEXT("ExposeLine"), P.ExposeLine);
		V.Field(TEXT("QuibbleLine"), P.QuibbleLine);
		V.Field(TEXT("PleadLine"), P.PleadLine);
		V.Field(TEXT("SecretKind"), P.SecretKind);
	}

	void Visit(FMarketParams& P, FXWParamVisitor& V)   // 集市与私下买卖（L8c6b）
	{
		V.Field(TEXT("Markup"), P.Markup);
		V.Field(TEXT("Buyback"), P.Buyback);
		V.Field(TEXT("ForeignMarkup"), P.ForeignMarkup);
		V.Field(TEXT("ForeignMarkupPer50"), P.ForeignMarkupPer50);
		V.Field(TEXT("ConsignSellerShare"), P.ConsignSellerShare);   // L9c 交易第二轮
		V.Field(TEXT("LuxuryKeep"), P.LuxuryKeep);
		V.Field(TEXT("StrategicKeep"), P.StrategicKeep);
	}

	void Visit(FAptitudeParams& P, FXWParamVisitor& V)   // 装备适性（L9c 装备适性 G1）
	{
		V.Field(TEXT("TagLead"), P.TagLead);
		V.Field(TEXT("GradeS"), P.GradeS);
		V.Field(TEXT("GradeA"), P.GradeA);
		V.Field(TEXT("GradeB"), P.GradeB);
		V.Field(TEXT("MultS"), P.MultS);
		V.Field(TEXT("MultA"), P.MultA);
		V.Field(TEXT("MultB"), P.MultB);
		V.Field(TEXT("MultC"), P.MultC);
		V.Field(TEXT("PathwayMismatch"), P.PathwayMismatch);
		V.Field(TEXT("SchoolMatch"), P.SchoolMatch);   // 配装（2.0 落地 B6-20）
	}

	void Visit(FRelocationParams& P, FXWParamVisitor& V)   // 搬家（2.0 落地 B5-7）
	{
		V.Field(TEXT("MaxPerCityPerYear"), P.MaxPerCityPerYear);
		V.Field(TEXT("SearchRadius"), P.SearchRadius);
	}

	void Visit(FAbyssParams& P, FXWParamVisitor& V)   // 吞舟渊与漂流（内容审核第 9 批）
	{
		V.Field(TEXT("SweepMinDistance"), P.SweepMinDistance);
		V.Field(TEXT("DriftPerYear"), P.DriftPerYear);
		V.Field(TEXT("AdriftTerror"), P.AdriftTerror);
	}

	void Visit(FCommerceParams& P, FXWParamVisitor& V)   // 供需涨落与拍卖会（L9c T2、T5）
	{
		V.Field(TEXT("BuyFactor"), P.BuyFactor);
		V.Field(TEXT("SellFactor"), P.SellFactor);
		V.Field(TEXT("YearlyReturn"), P.YearlyReturn);
		V.Field(TEXT("FactorMin"), P.FactorMin);
		V.Field(TEXT("FactorMax"), P.FactorMax);
		V.Field(TEXT("AuctionYears"), P.AuctionYears);
		V.Field(TEXT("AuctionSellerShare"), P.AuctionSellerShare);
		V.Field(TEXT("AuctionReserve"), P.AuctionReserve);
		V.Field(TEXT("AuctionStep"), P.AuctionStep);
		V.Field(TEXT("AuctionLotsPerSeller"), P.AuctionLotsPerSeller);
	}

	void Visit(FAssassinParams& P, FXWParamVisitor& V)   // 刺杀（L7b）
	{
		V.Field(TEXT("MaxGuards"), P.MaxGuards);
		V.Field(TEXT("Rounds"), P.Rounds);
		V.Field(TEXT("FactionPlotStrength"), P.FactionPlotStrength);
		V.Field(TEXT("PrivatePlotHatred"), P.PrivatePlotHatred);   // L8c6-8
		V.Field(TEXT("PrivatePlotGold"), P.PrivatePlotGold);
		V.Field(TEXT("PrivatePlotExposedHatred"), P.PrivatePlotExposedHatred);
		V.Field(TEXT("PrivatePlotExposedTrust"), P.PrivatePlotExposedTrust);
	}

	void Visit(FPactParams& P, FXWParamVisitor& V)   // 外交的盟约（第一版落地 L7a）
	{
		V.Field(TEXT("MarriageDeathGoodwillLoss"), P.MarriageDeathGoodwillLoss);
		V.Field(TEXT("AllianceOpinion"), P.AllianceOpinion);
		V.Field(TEXT("AllianceCommonEnemy"), P.AllianceCommonEnemy);
		V.Field(TEXT("AlliancePowerWeight"), P.AlliancePowerWeight);
		V.Field(TEXT("AllyCallOpinion"), P.AllyCallOpinion);
		V.Field(TEXT("VassalFollowWar"), P.VassalFollowWar);
		V.Field(TEXT("AllyCallTurns"), P.AllyCallTurns);
		V.Field(TEXT("AllianceOfferTurns"), P.AllianceOfferTurns);   // L8c7-2
		V.Field(TEXT("VassalPowerShare"), P.VassalPowerShare);
		V.Field(TEXT("VassalOpinion"), P.VassalOpinion);
		V.Field(TEXT("VassalPowerWeight"), P.VassalPowerWeight);
		V.Field(TEXT("TributeShare"), P.TributeShare);
		V.Field(TEXT("IndependencePowerShare"), P.IndependencePowerShare);
		V.Field(TEXT("VassalIdentification"), P.VassalIdentification);
		V.Field(TEXT("ReleaseOpinion"), P.ReleaseOpinion);
		V.Field(TEXT("MarriageOpinionLine"), P.MarriageOpinionLine);
		V.Field(TEXT("MarriageOpinion"), P.MarriageOpinion);
		V.Field(TEXT("MarriageLoverResentment"), P.MarriageLoverResentment);
		V.Field(TEXT("MarketRouteGold"), P.MarketRouteGold);
		V.Field(TEXT("MarketTurns"), P.MarketTurns);
		V.Field(TEXT("LoanRepayShare"), P.LoanRepayShare);
		V.Field(TEXT("LoanInterest"), P.LoanInterest);
		V.Field(TEXT("AidDivisor"), P.AidDivisor);
		V.Field(TEXT("AidMax"), P.AidMax);
		V.Field(TEXT("TeachOpinion"), P.TeachOpinion);
		V.Field(TEXT("GoalYieldRatio"), P.GoalYieldRatio);
		V.Field(TEXT("PowerPerCity"), P.PowerPerCity);
	}

	void Visit(FRomanceParams& P, FXWParamVisitor& V)   // 情爱与羁绊（第一版落地 L6）
	{
		V.Field(TEXT("LustPerYear"), P.LustPerYear);
		V.Field(TEXT("LustNeedAffinity"), P.LustNeedAffinity);
		V.Field(TEXT("ChildLustLine"), P.ChildLustLine);
		V.Field(TEXT("ChildAvoidLine"), P.ChildAvoidLine);
		V.Field(TEXT("FlingLine"), P.FlingLine);
		V.Field(TEXT("FlingAffection"), P.FlingAffection);
		V.Field(TEXT("CrushLine"), P.CrushLine);
		V.Field(TEXT("AdmireRespect"), P.AdmireRespect);
		V.Field(TEXT("AdmireLovePerYear"), P.AdmireLovePerYear);
		V.Field(TEXT("AdmirerLine"), P.AdmirerLine);
		V.Field(TEXT("AdmirerEnvyPerYear"), P.AdmirerEnvyPerYear);
		V.Field(TEXT("NeglectYears"), P.NeglectYears);
		V.Field(TEXT("NeglectLove"), P.NeglectLove);
		V.Field(TEXT("NeglectResentment"), P.NeglectResentment);
		V.Field(TEXT("SwornComradeYears"), P.SwornComradeYears);
		V.Field(TEXT("SwornBattles"), P.SwornBattles);
		V.Field(TEXT("SwornTrust"), P.SwornTrust);
		V.Field(TEXT("OathBrokenResentment"), P.OathBrokenResentment);
		V.Field(TEXT("GriefDeathChance"), P.GriefDeathChance);
		V.Field(TEXT("VengeanceYears"), P.VengeanceYears);
		V.Field(TEXT("JealousyPerYear"), P.JealousyPerYear);
		V.Field(TEXT("JealousyLoveLine"), P.JealousyLoveLine);
		V.Field(TEXT("JealousyImpeachLine"), P.JealousyImpeachLine);
		V.Field(TEXT("PurgeFavoriteChance"), P.PurgeFavoriteChance);
		V.Field(TEXT("ForbiddenContempt"), P.ForbiddenContempt);
		V.Field(TEXT("PermitContempt"), P.PermitContempt);
		V.Field(TEXT("ForbiddenFaithLine"), P.ForbiddenFaithLine);
		V.Field(TEXT("AdoptChance"), P.AdoptChance);
		V.Field(TEXT("AdoptAffection"), P.AdoptAffection);
		V.Field(TEXT("QuarrelAffectionBelow"), P.QuarrelAffectionBelow);
		V.Field(TEXT("QuarrelResentment"), P.QuarrelResentment);
		V.Field(TEXT("HoneytrapLove"), P.HoneytrapLove);
		V.Field(TEXT("SeducedChance"), P.SeducedChance);
		V.Field(TEXT("SeducedLove"), P.SeducedLove);
		V.Field(TEXT("SeducedDefectLine"), P.SeducedDefectLine);
		V.Field(TEXT("HostageFear"), P.HostageFear);
	}

	void Visit(FBondsParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("OrientHetero"), P.OrientHetero);   // 性向（第一版落地 L6）
		V.Field(TEXT("OrientBi"), P.OrientBi);
		V.Field(TEXT("OrientHomo"), P.OrientHomo);
		V.Field(TEXT("OrientAce"), P.OrientAce);
		V.Field(TEXT("OrientHighLine"), P.OrientHighLine);
		V.Field(TEXT("OrientExtravertPerceiving"), P.OrientExtravertPerceiving);
		V.Field(TEXT("OrientIntrovertSensing"), P.OrientIntrovertSensing);
		V.Field(TEXT("OrientAllowed"), P.OrientAllowed);
		V.Field(TEXT("OrientForbidden"), P.OrientForbidden);
		V.Field(TEXT("OrientSameSexParents"), P.OrientSameSexParents);
		V.Field(TEXT("FallOutResentment"), P.FallOutResentment);
		V.Field(TEXT("FallOutRivalry"), P.FallOutRivalry);
		V.Field(TEXT("TogetherPerYear"), P.TogetherPerYear);
		V.Field(TEXT("CareCloseBonus"), P.CareCloseBonus);
		V.Field(TEXT("CareFriendBonus"), P.CareFriendBonus);
		V.Field(TEXT("GrudgeFeudBonus"), P.GrudgeFeudBonus);
		V.Field(TEXT("NemesisHatred"), P.NemesisHatred);
		V.Field(TEXT("TogetherTrustPerYear"), P.TogetherTrustPerYear);
		V.Field(TEXT("TogetherDistrustShare"), P.TogetherDistrustShare);
		V.Field(TEXT("InheritHateLine"), P.InheritHateLine);
		V.Field(TEXT("InheritHateShare"), P.InheritHateShare);
		V.Field(TEXT("TogetherCap"), P.TogetherCap);
		V.Field(TEXT("TogetherWorkBonus"), P.TogetherWorkBonus);
		V.Field(TEXT("TogetherHomeBonus"), P.TogetherHomeBonus);
		V.Field(TEXT("TogetherCloseCap"), P.TogetherCloseCap);
		V.Field(TEXT("LoveNeedAffection"), P.LoveNeedAffection);
		V.Field(TEXT("LoveNeedAffinity"), P.LoveNeedAffinity);
		V.Field(TEXT("LovePerYear"), P.LovePerYear);
		V.Field(TEXT("SpreadShare"), P.SpreadShare);
		V.Field(TEXT("MournAffection"), P.MournAffection);
		V.Field(TEXT("ComradeRadius"), P.ComradeRadius);
	}

	void Visit(FLifeStageParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("AdultAge"), P.AdultAge);
		V.Field(TEXT("RomanceAge"), P.RomanceAge);
	}

	void Visit(FFamilyParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("FertileMotherMax"), P.FertileMotherMax);
		V.Field(TEXT("FertileFatherMax"), P.FertileFatherMax);
		V.Field(TEXT("ChildAttributeSpread"), P.ChildAttributeSpread);
		V.Field(TEXT("ChildFaithShare"), P.ChildFaithShare);
		V.Field(TEXT("MarryAffectionLine"), P.MarryAffectionLine);
		V.Field(TEXT("LoverMarryTrust"), P.LoverMarryTrust);
		V.Field(TEXT("DivorceAffectionBelow"), P.DivorceAffectionBelow);
		V.Field(TEXT("DivorceDislikeLine"), P.DivorceDislikeLine);
		V.Field(TEXT("DivorceHatredLine"), P.DivorceHatredLine);
		V.Field(TEXT("ChildFaithMin"), P.ChildFaithMin);
	}

	void Visit(FPersonaTagParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("WeightCommon"), P.WeightCommon);
		V.Field(TEXT("WeightUncommon"), P.WeightUncommon);
		V.Field(TEXT("WeightRare"), P.WeightRare);
		V.Field(TEXT("RandomCount"), P.RandomCount);
		V.Field(TEXT("RichGold"), P.RichGold);
	}

	void Visit(FPostsParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("GuardAdeptWallBonus"), P.GuardAdeptWallBonus);
		V.Field(TEXT("ScholarIntelligenceDivisor"), P.ScholarIntelligenceDivisor);
		V.Field(TEXT("AdeptScale"), P.AdeptScale);
		V.Field(TEXT("ApprenticeRate"), P.ApprenticeRate);
		V.Field(TEXT("MentorAffectionApprentice"), P.MentorAffectionApprentice);
		V.Field(TEXT("MentorAffectionMentor"), P.MentorAffectionMentor);
		V.Field(TEXT("HermitFaithPerTurn"), P.HermitFaithPerTurn);
		V.Field(TEXT("HermitJoyPerTurn"), P.HermitJoyPerTurn);
		V.Field(TEXT("AudienceLoyalty"), P.AudienceLoyalty);
		V.Field(TEXT("AudienceAffection"), P.AudienceAffection);
		V.Field(TEXT("MonumentFaithPerYear"), P.MonumentFaithPerYear);
		V.Field(TEXT("ArenaRivalry"), P.ArenaRivalry);
		V.Field(TEXT("ArenaRespect"), P.ArenaRespect);
		V.Field(TEXT("ArenaEveryYears"), P.ArenaEveryYears);
		V.Field(TEXT("ProjectTurnsPerAdept"), P.ProjectTurnsPerAdept);
		V.Field(TEXT("ProjectMinTurns"), P.ProjectMinTurns);
		V.Field(TEXT("SageAdeptPoints"), P.SageAdeptPoints);
		V.Field(TEXT("GuildHallGoodwill"), P.GuildHallGoodwill);
		V.Field(TEXT("TradeGoodwillCap"), P.TradeGoodwillCap);
		V.Field(TEXT("TraderAdeptGold"), P.TraderAdeptGold);
		V.Field(TEXT("DrillAdeptFirstBattlePct"), P.DrillAdeptFirstBattlePct);
	}

	void Visit(FGazeParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("Line"), P.Line);
		V.Field(TEXT("MadnessMoraleBelow"), P.MadnessMoraleBelow);
		V.Field(TEXT("Transgression"), P.Transgression);
		V.Field(TEXT("CrowdDivisor"), P.CrowdDivisor);
		V.Field(TEXT("LustInside"), P.LustInside);
		V.Field(TEXT("WorshipInside"), P.WorshipInside);
		V.Field(TEXT("BoonLine"), P.BoonLine);
		V.Field(TEXT("FaithOnGaze"), P.FaithOnGaze);
	}

	void Visit(FStancesParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("FaithOnConvert"), P.FaithOnConvert);
		V.Field(TEXT("FaithDevotionPerYear"), P.FaithDevotionPerYear);
		V.Field(TEXT("FaithMax"), P.FaithMax);
		V.Field(TEXT("FaithCoolingPercent"), P.FaithCoolingPercent);
		V.Field(TEXT("IdentityStart"), P.IdentityStart);
		V.Field(TEXT("IdentityPerYear"), P.IdentityPerYear);
		V.Field(TEXT("IdentityMax"), P.IdentityMax);
		V.Field(TEXT("IdentitySharedFaithPerYear"), P.IdentitySharedFaithPerYear);
		V.Field(TEXT("IdentityOtherFaithPerYear"), P.IdentityOtherFaithPerYear);
		V.Field(TEXT("IdentityCoolingPerYear"), P.IdentityCoolingPerYear);
		V.Field(TEXT("LoyaltyBase"), P.LoyaltyBase);
		V.Field(TEXT("LoyaltyRespect"), P.LoyaltyRespect);
		V.Field(TEXT("LoyaltyAffection"), P.LoyaltyAffection);
		V.Field(TEXT("LoyaltyTrust"), P.LoyaltyTrust);
		V.Field(TEXT("LoyaltyFear"), P.LoyaltyFear);
		V.Field(TEXT("LoyaltyHatred"), P.LoyaltyHatred);
		V.Field(TEXT("LoyaltyApproach"), P.LoyaltyApproach);
		V.Field(TEXT("FaithLine"), P.FaithLine);
		V.Field(TEXT("FaithDropTo"), P.FaithDropTo);
	}

	void Visit(FStoryParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("MaxFragmentsPerTurn"), P.MaxFragmentsPerTurn);
		V.Field(TEXT("TensionWindow"), P.TensionWindow);
		V.Field(TEXT("Period"), P.Period);
		V.Field(TEXT("AmplitudeBase"), P.AmplitudeBase);
		V.Field(TEXT("AmplitudePerCity"), P.AmplitudePerCity);
		V.Field(TEXT("AmplitudeMax"), P.AmplitudeMax);
		V.Field(TEXT("Deadband"), P.Deadband);
		V.Field(TEXT("DeathTension"), P.DeathTension);
		V.Field(TEXT("DeathTensionMax"), P.DeathTensionMax);
		V.Field(TEXT("LostCityTension"), P.LostCityTension);
		V.Field(TEXT("WarTension"), P.WarTension);
		V.Field(TEXT("CalmTension"), P.CalmTension);
		V.Field(TEXT("CategoryCooldown"), P.CategoryCooldown);
		V.Field(TEXT("HistoryLinesPerEra"), P.HistoryLinesPerEra);
		V.Field(TEXT("HistoryClosePeople"), P.HistoryClosePeople);
		V.Field(TEXT("CherishedCareLine"), P.CherishedCareLine);
		V.Field(TEXT("CherishedCount"), P.CherishedCount);
		V.Field(TEXT("CountCareLine"), P.CountCareLine);
		V.Field(TEXT("CountGrudgeLine"), P.CountGrudgeLine);
	}

	void Visit(FExperienceParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("MaxSegmentsPerKind"), P.MaxSegmentsPerKind);
	}

	void Visit(FAIParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("ObsRadius"), P.ObsRadius);
		V.Field(TEXT("MaxMoveCandidates"), P.MaxMoveCandidates);
		V.Field(TEXT("CityObsRadius"), P.CityObsRadius);
		V.Field(TEXT("EventKeepTurns"), P.EventKeepTurns);
		V.Field(TEXT("RuleAI"), P.bRuleAI);
		V.Field(TEXT("ResearchIdleYears"), P.ResearchIdleYears);
	}

	void Visit(FPersonMovementParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("AgilityThresholds"), P.AgilityThresholds);
		V.Field(TEXT("FlyingBonus"), P.FlyingBonus);
		V.Field(TEXT("YearlyBase"), P.YearlyBase);
		V.Field(TEXT("YearlyAgilityThresholds"), P.YearlyAgilityThresholds);
		V.Field(TEXT("YearlyStep"), P.YearlyStep);
	}

	void Visit(FDiplomacyParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("GuardTurnsBeforeWar"), P.GuardTurnsBeforeWar);
		V.Field(TEXT("PeaceOfferTurns"), P.PeaceOfferTurns);
		V.Field(TEXT("TruceTurns"), P.TruceTurns);
		V.Field(TEXT("PeaceMinTurns"), P.PeaceMinTurns);
		V.Field(TEXT("HearsayYears"), P.HearsayYears);
		V.Field(TEXT("WearinessDespairFormalWar"), P.WearinessDespairFormalWar);
		V.Field(TEXT("WearinessDespairSurpriseWar"), P.WearinessDespairSurpriseWar);
		V.Field(TEXT("WearinessDespairPerWarTurn"), P.WearinessDespairPerWarTurn);
		V.Field(TEXT("FrictionShareWeight"), P.FrictionShareWeight);
		V.Field(TEXT("FrictionPerPreacher"), P.FrictionPerPreacher);
		V.Field(TEXT("FrictionGodFeud"), P.FrictionGodFeud);
		V.Field(TEXT("SeekNeighborDistance"), P.SeekNeighborDistance);
		V.Field(TEXT("FrictionGuardLine"), P.FrictionGuardLine);
		V.Field(TEXT("FrictionHolyWarLine"), P.FrictionHolyWarLine);
		V.Field(TEXT("HolyWarWearinessScale"), P.HolyWarWearinessScale);
		V.Field(TEXT("OpinionWarOnUsFormal"), P.OpinionWarOnUsFormal);
		V.Field(TEXT("OpinionWarOnUsSurprise"), P.OpinionWarOnUsSurprise);
		V.Field(TEXT("OpinionWarOnUsHoly"), P.OpinionWarOnUsHoly);
		V.Field(TEXT("OpinionWarOnOthersFormal"), P.OpinionWarOnOthersFormal);
		V.Field(TEXT("OpinionWarOnOthersSurprise"), P.OpinionWarOnOthersSurprise);
		V.Field(TEXT("OpinionWarOnOthersHoly"), P.OpinionWarOnOthersHoly);
		V.Field(TEXT("OpinionCityTaken"), P.OpinionCityTaken);
		V.Field(TEXT("OpinionGoalYielded"), P.OpinionGoalYielded);
		V.Field(TEXT("OpinionCityLiberated"), P.OpinionCityLiberated);
		V.Field(TEXT("OpinionPeaceMade"), P.OpinionPeaceMade);
		V.Field(TEXT("OpinionRetain"), P.OpinionRetain);
		V.Field(TEXT("OpinionAtWar"), P.OpinionAtWar);
		V.Field(TEXT("OpinionEnvoy"), P.OpinionEnvoy);
		V.Field(TEXT("OpinionPerTradeRoute"), P.OpinionPerTradeRoute);
		V.Field(TEXT("OpinionTradeRouteMax"), P.OpinionTradeRouteMax);
		V.Field(TEXT("OpinionPerFriction"), P.OpinionPerFriction);
		V.Field(TEXT("OpinionSameFront"), P.OpinionSameFront);
		V.Field(TEXT("OpinionBorderTiles"), P.OpinionBorderTiles);
		V.Field(TEXT("OpinionBorderPerPair"), P.OpinionBorderPerPair);
		V.Field(TEXT("OpinionBorderMax"), P.OpinionBorderMax);
		V.Field(TEXT("OpinionGodFeud"), P.OpinionGodFeud);
		V.Field(TEXT("SameFrontIdentityPerYear"), P.SameFrontIdentityPerYear);
		V.Field(TEXT("OpinionLimit"), P.OpinionLimit);
		V.Field(TEXT("OpinionFriendlyLine"), P.OpinionFriendlyLine);
		V.Field(TEXT("OpinionHostileLine"), P.OpinionHostileLine);
		V.Field(TEXT("EnvoySightRadius"), P.EnvoySightRadius);
		V.Field(TEXT("EnvoySeizeChance"), P.EnvoySeizeChance);
		V.Field(TEXT("EnvoyKillChance"), P.EnvoyKillChance);
		V.Field(TEXT("GrievanceEnvoyHeld"), P.GrievanceEnvoyHeld);
		V.Field(TEXT("GrievanceEnvoyKilled"), P.GrievanceEnvoyKilled);
		V.Field(TEXT("DealTurns"), P.DealTurns);
		V.Field(TEXT("DealOfferTurns"), P.DealOfferTurns);
		V.Field(TEXT("OpinionTraded"), P.OpinionTraded);
		V.Field(TEXT("OpinionBrokeDeal"), P.OpinionBrokeDeal);
		V.Field(TEXT("OpinionDemanded"), P.OpinionDemanded);
		V.Field(TEXT("OpinionDemandRejected"), P.OpinionDemandRejected);
		V.Field(TEXT("DealPerTurnDiscount"), P.DealPerTurnDiscount);   // 交易估价（玩家介入 E-4a）
		V.Field(TEXT("DealLuxuryNewValue"), P.DealLuxuryNewValue);
		V.Field(TEXT("DealLuxuryOwnedValue"), P.DealLuxuryOwnedValue);
		V.Field(TEXT("DealStrategicValue"), P.DealStrategicValue);
		V.Field(TEXT("DealItemBaseValue"), P.DealItemBaseValue);
		V.Field(TEXT("DealItemReasonValue"), P.DealItemReasonValue);
		V.Field(TEXT("DealNeedScale"), P.DealNeedScale);
		V.Field(TEXT("DealBlueprintValues"), P.DealBlueprintValues);
		V.Field(TEXT("DealCityBase"), P.DealCityBase);
		V.Field(TEXT("DealCityPerPop"), P.DealCityPerPop);
		V.Field(TEXT("DealOpenBordersGain"), P.DealOpenBordersGain);
		V.Field(TEXT("DealOpenBordersCost"), P.DealOpenBordersCost);
		V.Field(TEXT("DealNoPreachGain"), P.DealNoPreachGain);
		V.Field(TEXT("DealNoPreachCost"), P.DealNoPreachCost);
		V.Field(TEXT("DealNoPreachCostPreaching"), P.DealNoPreachCostPreaching);
		V.Field(TEXT("DealMarginNeutralPercent"), P.DealMarginNeutralPercent);
		V.Field(TEXT("DealMarginNeutralFlat"), P.DealMarginNeutralFlat);
		V.Field(TEXT("DealMarginHostilePercent"), P.DealMarginHostilePercent);
		V.Field(TEXT("DealMarginHostileFlat"), P.DealMarginHostileFlat);
	}

	void Visit(FAppearanceParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("EmptyChance"), P.EmptyChance);
		V.Field(TEXT("LeftHandEmptyChance"), P.LeftHandEmptyChance);
	}

	void Visit(FFaithParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("GovernorResist"), P.GovernorResist);
		V.Field(TEXT("PreachMultiplier"), P.PreachMultiplier);
		V.Field(TEXT("PreachOpenPct"), P.PreachOpenPct);
		V.Field(TEXT("PreachOpenDislike"), P.PreachOpenDislike);
		V.Field(TEXT("PreachFriendsPct"), P.PreachFriendsPct);
		V.Field(TEXT("PreachFriendsLine"), P.PreachFriendsLine);
		V.Field(TEXT("PreachAlmsPct"), P.PreachAlmsPct);
		V.Field(TEXT("PreachAlmsPoorPct"), P.PreachAlmsPoorPct);
		V.Field(TEXT("MissionYears"), P.MissionYears);
		V.Field(TEXT("KinFaithPerYear"), P.KinFaithPerYear);
		V.Field(TEXT("KinLoverMultiplier"), P.KinLoverMultiplier);
		V.Field(TEXT("OwnFaithShield"), P.OwnFaithShield);
		V.Field(TEXT("OracleDoneFaith"), P.OracleDoneFaith);
		V.Field(TEXT("OracleDoneDread"), P.OracleDoneDread);
		V.Field(TEXT("BacklashDread"), P.BacklashDread);
		V.Field(TEXT("OfferDread"), P.OfferDread);
	}

	void Visit(FMonsterParams& P, FXWParamVisitor& V)
	{
		V.Field(TEXT("InitialNests"), P.InitialNests);
		V.Field(TEXT("NestInterval"), P.NestInterval);
		V.Field(TEXT("MaxNests"), P.MaxNests);
		V.Field(TEXT("NestMinCityDistance"), P.NestMinCityDistance);
		V.Field(TEXT("NestMinPersonDistance"), P.NestMinPersonDistance);
		V.Field(TEXT("FirstNestTurn"), P.FirstNestTurn);
		V.Field(TEXT("NestMinSpacing"), P.NestMinSpacing);
		V.Field(TEXT("NestMaxMembers"), P.NestMaxMembers);
		V.Field(TEXT("RaidSpawnInterval"), P.RaidSpawnInterval);
		V.Field(TEXT("ClearGold"), P.ClearGold);
		V.Field(TEXT("ClearDropMultiplier"), P.ClearDropMultiplier);
		V.Field(TEXT("ScoutSight"), P.ScoutSight);
		V.Field(TEXT("ScoutWanderRadius"), P.ScoutWanderRadius);
		V.Field(TEXT("HorseRadius"), P.HorseRadius);
		V.Field(TEXT("MotherSpecies"), P.MotherSpecies);
	}

	template <typename T>
	T& Slot()
	{
		static T Value{};
		return Value;
	}

	struct FSystemEntry
	{
		const TCHAR* Name;
		TFunction<void(FXWParamVisitor&)> VisitSlot;
		TFunction<void()> ResetSlot;
	};

	template <typename T>
	FSystemEntry MakeEntry(const TCHAR* Name)
	{
		return { Name,
			[](FXWParamVisitor& V) { Visit(Slot<T>(), V); },
			[]() { Slot<T>() = T{}; } };
	}

	const TArray<FSystemEntry>& Systems()
	{
		static const TArray<FSystemEntry> List =
		{
			MakeEntry<FCityFoundingParams>(TEXT("CityFounding")),
			MakeEntry<FDistrictParams>(TEXT("District")),
				MakeEntry<FMovementCostParams>(TEXT("Movement")),
			MakeEntry<FRegimeParams>(TEXT("Regime")),
			MakeEntry<FVisionParams>(TEXT("Vision")),
			MakeEntry<FBorderParams>(TEXT("Border")),
			MakeEntry<FCityGrowthParams>(TEXT("CityGrowth")),
			MakeEntry<FCivBirthParams>(TEXT("CivBirth")),
			MakeEntry<FCombatParams>(TEXT("Combat")),
			MakeEntry<FLoyaltyParams>(TEXT("Loyalty")),
			MakeEntry<FSerenityParams>(TEXT("Serenity")),
			MakeEntry<FTradeParams>(TEXT("Trade")),
			MakeEntry<FUnitActionParams>(TEXT("UnitAction")),
			MakeEntry<FFallenLeafParams>(TEXT("FallenLeaf")),
			MakeEntry<FMythicGiftParams>(TEXT("MythicGift")),
			MakeEntry<FWonderParams>(TEXT("Wonder")),
			MakeEntry<FSkillResearchParams>(TEXT("SkillResearch")),
			MakeEntry<FEquipmentParams>(TEXT("Equipment")),
			MakeEntry<FCraftingParams>(TEXT("Crafting")),
			MakeEntry<FAppearanceParams>(TEXT("Appearance")),
			MakeEntry<FMonsterParams>(TEXT("Monster")),
			MakeEntry<FFaithParams>(TEXT("Faith")),
			MakeEntry<FPromotionParams>(TEXT("Promotion")),
			MakeEntry<FObedienceParams>(TEXT("Obedience")),
			MakeEntry<FLandmarkParams>(TEXT("Landmark")),
			MakeEntry<FExplorationParams>(TEXT("Exploration")),
			MakeEntry<FDiplomacyParams>(TEXT("Diplomacy")),
			MakeEntry<FPersonMovementParams>(TEXT("PersonMovement")),
			MakeEntry<FAIParams>(TEXT("AI")),
			MakeEntry<FExperienceParams>(TEXT("Experience")),
			MakeEntry<FAgingParams>(TEXT("Aging")),
			MakeEntry<FEraParams>(TEXT("Era")),
			MakeEntry<FOuterArrivalParams>(TEXT("OuterGods")),
			MakeEntry<FStarBattleParams>(TEXT("StarBattle")),
			MakeEntry<FExpeditionParams>(TEXT("Expedition")),
			MakeEntry<FUltimateParams>(TEXT("Ultimate")),
			MakeEntry<FAuthorityParams>(TEXT("Authority")),
			MakeEntry<FEdictParams>(TEXT("Edicts")),
			MakeEntry<FMemorialParams>(TEXT("Memorials")),
			MakeEntry<FFactionParams>(TEXT("Factions")),
			MakeEntry<FRevenueParams>(TEXT("Revenue")),
			MakeEntry<FDisasterParams>(TEXT("Disaster")),
			MakeEntry<FDivinityFlowParams>(TEXT("DivinityFlow")),
			MakeEntry<FReasonPoolParams>(TEXT("Reason")),
			MakeEntry<FHoldingsParams>(TEXT("Holdings")),
			MakeEntry<FErrandParams>(TEXT("Errands")),
			MakeEntry<FDocumentParams>(TEXT("Documents")),
			MakeEntry<FPersonalityParams>(TEXT("Personality")),
			MakeEntry<FNetworkParams>(TEXT("Network")),
			MakeEntry<FTasteParams>(TEXT("Tastes")),
			MakeEntry<FBondsParams>(TEXT("Bonds")),
			MakeEntry<FRomanceParams>(TEXT("Romance")),
			MakeEntry<FPactParams>(TEXT("Pacts")),
			MakeEntry<FMoraleParams>(TEXT("Morale")),
			MakeEntry<FCaptiveParams>(TEXT("Captives")),
			MakeEntry<FAssassinParams>(TEXT("Assassins")),
			MakeEntry<FMarketParams>(TEXT("Market")),
			MakeEntry<FCommerceParams>(TEXT("Commerce")),
			MakeEntry<FRelocationParams>(TEXT("Relocation")),
			MakeEntry<FAbyssParams>(TEXT("Abyss")),
			MakeEntry<FAptitudeParams>(TEXT("Aptitude")),
			MakeEntry<FDialogueParams>(TEXT("Dialogue")),
			MakeEntry<FStancesParams>(TEXT("Stances")),
			MakeEntry<FFamilyParams>(TEXT("Family")),
			MakeEntry<FGazeParams>(TEXT("Gaze")),
			MakeEntry<FPostsParams>(TEXT("Posts")),
			MakeEntry<FPersonaTagParams>(TEXT("PersonaTags")),
			MakeEntry<FLifeStageParams>(TEXT("LifeStage")),
			MakeEntry<FYogStartParams>(TEXT("YogStart")),
			MakeEntry<FStoryParams>(TEXT("Story")),
			MakeEntry<FOracleParams>(TEXT("Oracle")),
			MakeEntry<FYogAbilityParams>(TEXT("YogAbilities")),
			MakeEntry<FAdamParams>(TEXT("Adam")),
			MakeEntry<FPathwayHomeParams>(TEXT("Pathway")),
			MakeEntry<FNyarParams>(TEXT("Nyar")),
			MakeEntry<FWarScoreParams>(TEXT("War")),
			MakeEntry<FDossierParams>(TEXT("Dossier")),
		};
		return List;
	}

	bool& ParamsLoaded() { static bool b = false; return b; }

	/** 读表：按「System.Field」找行，填进对应结构 */
	class FReadVisitor final : public FXWParamVisitor
	{
	public:
		FReadVisitor(const FXWCsvTable& InTable, const TMap<FString, int32>& InRows, const TCHAR* InSystem,
			TSet<FString>& InUsed, TArray<FString>& InErrors)
			: Table(InTable), Rows(InRows), System(InSystem), Used(InUsed), Errors(InErrors)
			, ValueColumn(InTable.FindColumn(TEXT("Value")))
		{
		}

		virtual void Field(const TCHAR* Name, float& Value) override
		{
			const int32 Row = FindRow(Name);
			if (Row != INDEX_NONE) { XWData::ParseFloat(Table, Row, ValueColumn, Value, Errors); }
		}

		virtual void Field(const TCHAR* Name, int32& Value) override
		{
			const int32 Row = FindRow(Name);
			if (Row != INDEX_NONE) { XWData::ParseInt(Table, Row, ValueColumn, Value, Errors); }
		}

		virtual void Field(const TCHAR* Name, bool& Value) override
		{
			const int32 Row = FindRow(Name);
			if (Row == INDEX_NONE) { return; }
			const FString& Text = Table.Get(Row, ValueColumn);
			if (Text == TEXT("Yes")) { Value = true; }
			else if (Text == TEXT("No")) { Value = false; }
			else { Errors.Add(FString::Printf(TEXT("%s must be Yes / No, got \"%s\""), *Table.Where(Row, TEXT("Value")), *Text)); }
		}

		virtual void Field(const TCHAR* Name, FName& Value) override
		{
			const int32 Row = FindRow(Name);
			if (Row == INDEX_NONE) { return; }
			const FString& Text = Table.Get(Row, ValueColumn);
			if (Text.IsEmpty()) { Errors.Add(Table.Where(Row, TEXT("Value")) + TEXT(" is empty")); return; }
			Value = FName(*Text);
		}

		virtual void FloatArray(const TCHAR* Name, float* Values, int32 Count) override
		{
			const int32 Row = FindRow(Name);
			if (Row == INDEX_NONE) { return; }
			TArray<FString> Items;
			XWData::SplitList(Table.Get(Row, ValueColumn), Items);
			if (Items.Num() != Count)
			{
				Errors.Add(FString::Printf(TEXT("%s needs %d numbers (separated by |), got %d"), *Table.Where(Row, TEXT("Value")), Count, Items.Num()));
				return;
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (!Items[Index].IsNumeric())
				{
					Errors.Add(FString::Printf(TEXT("%s item %d is not a number: \"%s\""), *Table.Where(Row, TEXT("Value")), Index + 1, *Items[Index]));
					return;
				}
				Values[Index] = FCString::Atof(*Items[Index]);
			}
		}

	private:
		int32 FindRow(const TCHAR* Name)
		{
			const FString Key = FString::Printf(TEXT("%s.%s"), System, Name);
			const int32* Row = Rows.Find(Key);
			if (!Row)
			{
				Errors.Add(FString::Printf(TEXT("%s missing parameter \"%s\" (System = %s, Field = %s)"), ParamFile, *Key, System, Name));
				return INDEX_NONE;
			}
			Used.Add(Key);
			return *Row;
		}

		const FXWCsvTable& Table;
		const TMap<FString, int32>& Rows;
		const TCHAR* System;
		TSet<FString>& Used;
		TArray<FString>& Errors;
		int32 ValueColumn;
	};

	/** 读 `Params.csv`（2026-09-27 起数据驱动，ER-6-10D D-6；原来写在各结构的默认值里，靠 Git 兜底） */
	void LoadParams(TArray<FString>& OutErrors, const TMap<FString, FString>* Overrides = nullptr)
	{
		static const TArray<FString> Required = { TEXT("System"), TEXT("Field"), TEXT("Value"), TEXT("Note") };
		FXWCsvTable T;
		XWData::LoadCsv(ParamFile, Required, T, OutErrors);

		const int32 SystemColumn = T.FindColumn(TEXT("System"));
		const int32 FieldColumn = T.FindColumn(TEXT("Field"));
		TMap<FString, int32> Rows;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Key = T.Get(Row, SystemColumn) + TEXT(".") + T.Get(Row, FieldColumn);
			if (Rows.Contains(Key)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate \"%s\""), *T.Where(Row), *Key)); continue; }
			Rows.Add(Key, Row);
		}
		if (Overrides)   // 沙盘盖数（数值统一调 T2）：只改读进来的这一份，不写回表
		{
			const int32 ValueColumn = T.FindColumn(TEXT("Value"));
			for (const TPair<FString, FString>& O : *Overrides)
			{
				const int32* Row = Rows.Find(O.Key);
				if (!Row || !T.Rows[*Row].IsValidIndex(ValueColumn)) { OutErrors.Add(FString::Printf(TEXT("override: no parameter \"%s\" in %s"), *O.Key, ParamFile)); continue; }
				T.Rows[*Row][ValueColumn] = O.Value;
			}
		}

		TSet<FString> Used;
		for (const FSystemEntry& Entry : Systems())
		{
			Entry.ResetSlot();
			FReadVisitor Reader(T, Rows, Entry.Name, Used, OutErrors);
			Entry.VisitSlot(Reader);
		}

		for (const TPair<FString, int32>& Pair : Rows)
		{
			if (!Used.Contains(Pair.Key))
			{
				OutErrors.Add(FString::Printf(TEXT("%s unknown \"%s\" (no such parameter in code)"), *T.Where(Pair.Value), *Pair.Key));
			}
		}
		ParamsLoaded() = true;
	}

	FXWDataTableRegistrar GParamTable(TEXT("Params"), [](TArray<FString>& OutErrors) { LoadParams(OutErrors); });

	void EnsureParams()
	{
		if (ParamsLoaded()) { return; }
		TArray<FString> Errors;
		LoadParams(Errors);
		XWData::LogErrors(TEXT("Params"), Errors);
	}
}

void XWParams::ReloadWithOverrides(const TMap<FString, FString>& Overrides, TArray<FString>& OutErrors)
{
	LoadParams(OutErrors, &Overrides);
}

#define XW_DEFINE_PARAMS(Type) 	template <> const Type& XWParams::Get<Type>() { EnsureParams(); return Slot<Type>(); }

XW_DEFINE_PARAMS(FCityFoundingParams)
XW_DEFINE_PARAMS(FDistrictParams)
XW_DEFINE_PARAMS(FMovementCostParams)
XW_DEFINE_PARAMS(FRegimeParams)
XW_DEFINE_PARAMS(FVisionParams)
XW_DEFINE_PARAMS(FBorderParams)
XW_DEFINE_PARAMS(FCityGrowthParams)
XW_DEFINE_PARAMS(FCivBirthParams)
XW_DEFINE_PARAMS(FCombatParams)
XW_DEFINE_PARAMS(FLoyaltyParams)
XW_DEFINE_PARAMS(FSerenityParams)
XW_DEFINE_PARAMS(FTradeParams)
XW_DEFINE_PARAMS(FUnitActionParams)
XW_DEFINE_PARAMS(FFallenLeafParams)
XW_DEFINE_PARAMS(FMythicGiftParams)
XW_DEFINE_PARAMS(FWonderParams)
XW_DEFINE_PARAMS(FSkillResearchParams)
XW_DEFINE_PARAMS(FEquipmentParams)
XW_DEFINE_PARAMS(FCraftingParams)
XW_DEFINE_PARAMS(FAppearanceParams)
XW_DEFINE_PARAMS(FMonsterParams)
XW_DEFINE_PARAMS(FFaithParams)
XW_DEFINE_PARAMS(FPromotionParams)
XW_DEFINE_PARAMS(FObedienceParams)
XW_DEFINE_PARAMS(FLandmarkParams)
XW_DEFINE_PARAMS(FExplorationParams)
XW_DEFINE_PARAMS(FDiplomacyParams)
XW_DEFINE_PARAMS(FPersonMovementParams)
XW_DEFINE_PARAMS(FAIParams)
XW_DEFINE_PARAMS(FExperienceParams)
XW_DEFINE_PARAMS(FAgingParams)
XW_DEFINE_PARAMS(FEraParams)
XW_DEFINE_PARAMS(FOuterArrivalParams)
XW_DEFINE_PARAMS(FStarBattleParams)
XW_DEFINE_PARAMS(FExpeditionParams)
XW_DEFINE_PARAMS(FUltimateParams)
XW_DEFINE_PARAMS(FAuthorityParams)
XW_DEFINE_PARAMS(FEdictParams)
XW_DEFINE_PARAMS(FMemorialParams)
XW_DEFINE_PARAMS(FFactionParams)
XW_DEFINE_PARAMS(FRevenueParams)
XW_DEFINE_PARAMS(FDisasterParams)
XW_DEFINE_PARAMS(FDivinityFlowParams)
XW_DEFINE_PARAMS(FReasonPoolParams)
XW_DEFINE_PARAMS(FHoldingsParams)
XW_DEFINE_PARAMS(FErrandParams)
XW_DEFINE_PARAMS(FDocumentParams)
XW_DEFINE_PARAMS(FPersonalityParams)
XW_DEFINE_PARAMS(FNetworkParams)
XW_DEFINE_PARAMS(FTasteParams)
XW_DEFINE_PARAMS(FBondsParams)
XW_DEFINE_PARAMS(FRomanceParams)
XW_DEFINE_PARAMS(FPactParams)
XW_DEFINE_PARAMS(FMoraleParams)
XW_DEFINE_PARAMS(FCaptiveParams)
XW_DEFINE_PARAMS(FAssassinParams)
XW_DEFINE_PARAMS(FMarketParams)
XW_DEFINE_PARAMS(FCommerceParams)
XW_DEFINE_PARAMS(FRelocationParams)
XW_DEFINE_PARAMS(FAbyssParams)
XW_DEFINE_PARAMS(FAptitudeParams)
XW_DEFINE_PARAMS(FDialogueParams)
XW_DEFINE_PARAMS(FStancesParams)
XW_DEFINE_PARAMS(FFamilyParams)
XW_DEFINE_PARAMS(FGazeParams)
XW_DEFINE_PARAMS(FPostsParams)
XW_DEFINE_PARAMS(FPersonaTagParams)
XW_DEFINE_PARAMS(FLifeStageParams)
XW_DEFINE_PARAMS(FYogStartParams)
XW_DEFINE_PARAMS(FStoryParams)
XW_DEFINE_PARAMS(FOracleParams)
XW_DEFINE_PARAMS(FYogAbilityParams)
XW_DEFINE_PARAMS(FAdamParams)
XW_DEFINE_PARAMS(FPathwayHomeParams)
XW_DEFINE_PARAMS(FNyarParams)
XW_DEFINE_PARAMS(FWarScoreParams)
XW_DEFINE_PARAMS(FDossierParams)
