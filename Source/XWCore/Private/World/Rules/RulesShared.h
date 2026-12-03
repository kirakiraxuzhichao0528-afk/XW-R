// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 规则兜底（`World/Rules.h`）拆成 `World/Rules/` 下几个文件后，跨文件用到的内部类型与函数。
// 只给 `World/Rules/*.cpp` 用；各函数的说明在定义处。

#include "CoreMinimal.h"
#include "World/Relocation.h"
#include "World/HomeTerrain.h"
#include "World/AIDecisions.h"
#include "World/Edicts.h"
#include "World/ErrandPlans.h"
#include "World/Disasters.h"
#include "World/Assassination.h"
#include "World/Market.h"
#include "World/Modifiers.h"
#include "World/Commerce.h"
#include "World/Aptitude.h"
#include "World/Interests.h"
#include "Core/XWDiag.h"
#include "World/Governor.h"
#include "World/Era.h"
#include "Entity/LifeStage.h"
#include "World/BattleState.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "HAL/PlatformTime.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Entity/BuildingTypes.h"
#include "World/BuildingModifiers.h"
#include "World/BuildingTiles.h"
#include "Entity/DistrictRegistry.h"
#include "World/CityYields.h"
#include "Algo/BinarySearch.h"
#include "Algo/StableSort.h"
#include "Vision/CivilizationKnowledge.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MovementRules.h"
#include "Movement/MapOccupancy.h"
#include "World/AIRules.h"
#include "World/Network.h"
#include "World/Bonds.h"
#include "World/Loyalty.h"
#include "Entity/SequenceTable.h"
#include "World/BehaviorTree.h"
#include "World/BattleZones.h"
#include "World/CivilizationBirth.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Errands.h"
#include "World/Institutions.h"
#include "World/Memorials.h"
#include "World/MoveOrders.h"
#include "World/Combat.h"
#include "World/ProductionQueue.h"
#include "World/Projects.h"
#include "World/ProjectTypes.h"
#include "World/Exploration.h"
#include "World/Missionary.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Offices.h"
#include "World/Aging.h"
#include "World/Tastes.h"
#include "World/Monsters.h"
#include "World/Equipping.h"
#include "World/ResourceTypes.h"
#include "World/AppeasementKinds.h"
#include "World/EquipmentTypes.h"
#include "World/AppeasementTypes.h"
#include "World/Crafting.h"
#include "World/SequencePromotion.h"
#include "World/AppeasementRoll.h"
#include "World/SignatureSkills.h"
#include "World/NeutralSkillPool.h"
#include "World/Sequence.h"
#include "World/SkillSlots.h"
#include "World/SkillResearch.h"
#include "World/LandmarkTypes.h"
#include "World/Items.h"
#include "World/WorldEvents.h"
#include "World/TradeRoutes.h"
#include "World/Wonders.h"
#include "World/YieldTypes.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/BuildingPosts.h"
#include "World/Spatial.h"
#include "World/Serenity.h"
#include "World/Observation.h"
#include "World/Authority.h"
#include "World/CityPlans.h"
#include "World/Obedience.h"
#include "World/Revenue.h"
#include "World/XWWorld.h"
#include "World/CityDefense.h"
#include "World/WorldMovement.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"
#include "World/Rules.h"

namespace XWRules
{
	/**
	 * 收工原因：Code 是英文，进长跑读数「jobs ended」和日志；Text 是给人看的句子（文字表 `Rule.JobEnd.<Code>`），
	 * 跟着回城那条指令的理由进指令日志（主角「读心」看得见）。带内层原因的，Code 写成 `外层(内层)`
	 */
	struct FJobEnd
	{
		FString Code;
		FString Text;

		void Set(const TCHAR* InCode)
		{
			Code = InCode;
			Text = XWText::Str(*(FString(TEXT("Rule.JobEnd.")) + InCode));
		}
		void SetWith(const TCHAR* InCode, const FJobEnd& Inner)
		{
			Code = FString::Printf(TEXT("%s(%s)"), InCode, *Inner.Code);
			Text = XWText::Fmt(*(FString(TEXT("Rule.JobEnd.")) + InCode), TEXT("Why"), FText::FromString(Inner.Text));
		}
		void SetCount(const TCHAR* InCode, int32 Count)
		{
			Code = FString::Printf(TEXT("%s(%d)"), InCode, Count);
			Text = XWText::Fmt(*(FString(TEXT("Rule.JobEnd.")) + InCode), TEXT("Count"), XWText::Int(Count));
		}
	};

	/** 派人的上下文：经手的主事、只列候选不派（谕令单、单独一格先数一遍）、这一趟最多派几队、派成了几队 */
	struct FSendContext
	{
		FPersonHandle Delegate;
		TArray<XWRules::FExpandCandidate>* Collect = nullptr;
		int32 Budget = -1;
		int32 Sent = 0;
		/** 给玩家列候选（谕令单）：只看硬条件，跳过 AI 的节奏门槛（人口线、同时几队、胜率线、本国还有空先搬家） */
		bool bPlayer = false;
		/** 列候选时第一道拦下的原因（文字表 `Rule.Block.<Id>`） */
		FName Block;
	};

	struct FImproveTarget
	{
		int32 Tile = INDEX_NONE;
		FName Id;
		float Score = -1.0f;
		float Gain = 0.0f;
		bool bWorked = false;
	};

	struct FSiteChoice
	{
		int32 Tile = INDEX_NONE;
		float Score = -1.0f;
		float Raw = 0.0f;
		int32 Distance = 0;
	};

	struct FExploreChoice
	{
		int32 Tile = INDEX_NONE;
		FItemHandle Map;
		int32 Distance = 0;
		/** 神话叶子保底投的那一处：先去挖（大国压着十几张图，按远近排会一等几十年） */
		bool bGift = false;
	};

	struct FPreachChoice
	{
		FCityHandle City;
		int32 Spot = INDEX_NONE;   // 站在城周围哪一格
		int32 Distance = 0;
	};

	/** 一个看见过的神迹：种类与它在认知地图上的格 */
	struct FSeenLandmark
	{
		FName Id;
		TArray<int32> Tiles;
	};

	extern const FName SeekNeighborJobId;
	extern const FName TravelKind;

	// RulesTurn.cpp
	FPersonHandle CityStandIn(const FXWWorld& World, FCivilizationHandle Civ);
	void Issue(FXWWorld& World, FCivilizationHandle Civ, const TArray<FXWCommand>& Orders);
	const FXWCommand* FindAction(const TArray<FXWCommand>& Actions, ECommandVerb Verb, FCivilizationHandle Target);
	void Order(TArray<FXWCommand>& Out, const FXWCommand& Candidate, const FString& Reason);

	// RulesKing.cpp
	FCivilizationHandle Obs_Civ(const FXWWorld& World, const FCityObservation& Obs);

	// RulesGovernor.cpp
	bool IsMapOf(const FXWWorld& World, FItemHandle Map, FCivilizationHandle Civ);
	int32 HeldMapCount(const FXWWorld& World, FCivilizationHandle Civ);
	TArray<FItemHandle> LowestTierFirst(const FXWWorld& World, const TArray<FItemHandle>& Stock);
	TSet<FItemHandle> ReservedForPromotion(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FItemHandle>& Stock, int32 MaxPeople = MAX_int32, TMap<FItemHandle, FPersonHandle>* OutWho = nullptr);
	FItemHandle BestBuyable(const FXWWorld& World, FPersonHandle H, EEquipSlot Slot, float* OutPrice = nullptr, float TimesOverride = -1.0f);
	const FXWCommand* PickCityAttack(const FXWWorld& World, const FCityObservation& Obs);

	// RulesPeople.cpp
	bool IsTradeMerchant(const FXWWorld& World, FPersonHandle Person);
	bool MoveToward(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, int32 Goal, const FString& Why, TArray<FXWCommand>& Out, FJobEnd* OutFail = nullptr);
	void ReturnHome(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, const FString& Why, TArray<FXWCommand>& Out);
	bool IsScoutFrontier(const FXWWorld& World, const FCivilizationKnowledge& Known, int32 Tile);
	void RunDelegated(FXWWorld& World, FPersonHandle Handle, const FPerson& P, FRuleStats& Stats, TArray<FXWCommand>& Out);
	void DecidePerson(FXWWorld& World, FPersonHandle Handle, const FPerson& P, FRuleStats& Stats, TArray<FXWCommand>& Out);
	bool IssueOne(FXWWorld& World, FRuleStats& Stats, FXWCommand Order);
	TSet<int32> TakenTargets(const FXWWorld& World, FPersonHandle Except);

	// RulesDispatch.cpp
	void EnsureTravelErrand(FXWWorld& World, FPersonHandle Who, const FPersonJob& Job);
	FSendContext& SendContext();
	/** 列候选时记下第一道拦下的原因（只记第一道） */
	inline void NoteBlock(const TCHAR* Id) { FSendContext& C = SendContext(); if (C.Collect && C.Block.IsNone()) { C.Block = Id; } }
	bool& DutyRunning();
	bool& SlotRunning();
	bool LeftToDuty(const FXWWorld& World, FCivilizationHandle Civ);
	bool SendTeam(FXWWorld& World, FRuleStats& Stats, const TArray<FPersonHandle>& Team, const TArray<FPersonJob>& Jobs, const FString& Why);
	bool SendOut(FXWWorld& World, FRuleStats& Stats, FPersonHandle Who, const FPersonJob& Job, const FString& Why);
	bool PathExists(const FXWWorld& World, const FCivilizationKnowledge& Knowledge, const FMovementCostParams& Params, int32 From, int32 To, FPersonHandle Walker = FPersonHandle());
	FMovementCostParams CivWalkParams(const FXWWorld& World, FCivilizationHandle CivHandle);
	bool IsHostileTo(const FXWWorld& World, FCivilizationHandle CivHandle, const FPerson& O);
	TArray<TPair<FPersonHandle, int32>> VisibleThreats(const FXWWorld& World, FCivilizationHandle CivHandle);
	TArray<int32> VisibleThreatTiles(const FXWWorld& World, FCivilizationHandle CivHandle);
	FImproveTarget FindImproveTarget(const FXWWorld& World, FCivilizationHandle CivHandle, const FCity& City, const TSet<int32>& Taken);
	FString ImproveWhy(const FXWWorld& World, const FImproveTarget& T, bool bShowGain = true);
	bool GazeGodLoves(const FXWWorld& World, FPersonHandle H, const TCHAR* Change);
	bool IsBishopCandidate(const FXWWorld& World, FPersonHandle H);
	float JobLean(const FXWWorld& World, FPersonHandle H, EPersonJobKind Kind);
	bool IsSendable(const FXWWorld& World, FPersonHandle H, const FPerson& P);
	bool IsStuckOnErrand(const FXWWorld& World, FPersonHandle H);
	FPersonHandle PickWorker(const FXWWorld& World, const FCity& City, const FCivilization& Civ, FPersonHandle King, EPersonJobKind Kind);
	int32 DispatchRoom(const FXWWorld& World, FCityHandle CityHandle, const FCity& City);

	// RulesExpansion.cpp
	void DispatchSettler(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool DoFoundCity(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	void DispatchJobs(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool DoImprove(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	float ExplorerScore(const FPerson& P, FName Kind);
	bool ReachableFrom(const FXWWorld& World, FCivilizationHandle CivHandle, const TArray<int32>& Starts, int32 Tile, FPersonHandle Walker);
	FExploreChoice FindExploreSite(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, const TSet<int32>& Taken, FPersonHandle Walker);
	void DispatchExplorers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool DoExplore(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	bool CanPreachFor(const FXWWorld& World, FPersonHandle H, const FPerson& P, const FCivilization& Civ);
	FPreachChoice FindPreachTarget(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Origin, const TArray<int32>& Starts, FPersonHandle Walker, FCityHandle Except);
	void DispatchPreachers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool DoPreach(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	const FExploreSite* TrialSite(const FXWWorld& World, FName Landmark);
	bool TrialDoneFor(const FXWWorld& World, FCivilizationHandle Civ, FName Landmark);
	float TrialRisk(const FXWWorld& World, FName Landmark);
	TArray<FSeenLandmark> SeenLandmarks(const FXWWorld& World, FCivilizationHandle CivHandle, int32 Center, int32 Radius, FName Only = NAME_None);
	TArray<int32> TrialSpots(const FXWWorld& World, FCivilizationHandle CivHandle, const FSeenLandmark& Inst, int32 Origin, const TSet<int32>& Taken, FPersonHandle Except);
	TArray<FPersonHandle> TrialTeam(const FXWWorld& World, FCivilizationHandle CivHandle, FName Landmark);
	void DispatchTrialTeam(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool DoTrial(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	int32 ThreatTier(const FXWWorld& World, FPersonHandle H);

	// RulesCombat.cpp
	bool EnoughToFight(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Enemy, int32 EnemyTile);
	bool TryFight(FXWWorld& World, FPersonHandle H, FRuleStats& Stats, bool& bOutAttacked);
	void RunBattles(FXWWorld& World, const FRuleSkip& Skip);
	bool TryCapture(FXWWorld& World, FPersonHandle H, FRuleStats& Stats);
	bool TryExecute(FXWWorld& World, FPersonHandle H, FRuleStats& Stats);
	void DispatchRescuers(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool DoRescue(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);
	FPersonHandle FindTargetNear(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, int32* OutTile);
	void DispatchExpedition(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool DoExpedition(FXWWorld& World, FPersonHandle Handle, const FPerson& P, const FPersonObservation& Obs, FPersonJob& Job, FRuleStats& Stats, TArray<FXWCommand>& Out, FJobEnd& OutWhyEnd);

	// RulesPromotion.cpp
	float TileValue(const FXWWorld& World, int32 Tile, const FCivilization& Civ);
	void StaffSpecialists(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	bool WantsAppeasement(const FXWWorld& World, FCivilizationHandle CivHandle);
	const TSet<FItemHandle>& ReservedForContain(const FXWWorld& World, FCivilizationHandle Civ);
	TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock);
	void PromoteOne(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	void ReturnAppeasement(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	void SlotMortalSkills(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	float EquipValue(const FXWWorld& World, FItemHandle Item);
	float EquipValueFor(const FXWWorld& World, FPersonHandle H, FItemHandle Item);
	void EquipFromVault(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);
	void PickExploreTeam(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, FPersonHandle King, int32 Difficulty, TArray<FPersonHandle>& Out);

	// RulesDispatchTree.cpp
	bool PromotesIfAdded(const FXWWorld& World, FPersonHandle Person, FItemHandle Item);
	void RunPeople(FXWWorld& World, FCivilizationHandle CivHandle, const FRuleSkip& Skip);

	// RulesTrade.cpp
	void TradeTurn(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats);

} // namespace XWRules
