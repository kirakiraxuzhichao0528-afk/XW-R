// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Gaze.h"
#include "World/XWWorld.h"

#include "Core/XWArchive.h"

// ============================================================================
// FXWWorld 存档（MF.7）
// ============================================================================
//
// ⚠️ 加了新的「跨回合状态」成员，就要在 SerializeState 里补上，并考虑是否 +1 SaveStateVersion。
//    判断标准：下一回合开始时会不会被读到（而不是先被清空重写）。
// ============================================================================

uint32 FXWWorld::GetRuleParamsFingerprint()
{
	// ⭐ 用各参数结构的 sizeof 组合成指纹：增删字段通常会改变大小。
	//    ⚠️ 只改默认值不会改变指纹 —— 那正是我们要的：读档用代码当前值（用户定 B）。
	uint32 Hash = 0;
	auto Mix = [&Hash](SIZE_T Size) { Hash = HashCombine(Hash, GetTypeHash((uint64)Size)); };

	Mix(sizeof(FMovementCostParams));
	Mix(sizeof(FVisionParams));
	Mix(sizeof(FCityFoundingParams));
	Mix(sizeof(FBorderParams));
	Mix(sizeof(FCityGrowthParams));
	Mix(sizeof(FDistrictParams));
	Mix(sizeof(FUnitActionParams));
	Mix(sizeof(FReasonTraitParams));
	Mix(sizeof(FProgressParams));
	Mix(sizeof(FRegimeParams));
	Mix(sizeof(FTradeParams));
	Mix(sizeof(FPantheonParams));
	Mix(sizeof(FDivineStateParams));
	Mix(sizeof(FLoyaltyParams));
	Mix(sizeof(FSerenityParams));
	Mix(sizeof(FSpecialistParams));
	// ⭐ 2026-09-21：`FPathwayTrainingParams` 随养成废除删除，这一行一并去掉。
	Mix(sizeof(FClamorParams));
	Mix(sizeof(FOuterGodParams));
	Mix(sizeof(FCivBirthParams));
	Mix(sizeof(FCombatParams));
	Mix(sizeof(FSequenceParams));
	Mix(sizeof(FFallenLeafParams));   // ⭐ 2026-09-27（ER-6-10D D-6）新增三个；FSpecialistParams 加了 MaxPerDistrict —— 指纹变了，旧档读不了（L5d 挖宝那份并进落叶之地）
	Mix(sizeof(FWonderParams));
	Mix(sizeof(FSkillResearchParams));   // ⭐ 2026-09-27（ER-6-11a）
	Mix(sizeof(FEquipmentParams));   // ⭐ 2026-09-27（ER-6-11c）
	Mix(sizeof(FCraftingParams));
	return Hash;
}

bool FXWWorld::SerializeState(FArchive& Ar, TArray<TPair<FString, int64>>* OutSectionOffsets)
{
	// --- 头：版本 + 规则参数指纹 --------------------------------------------------
	int32 Version = SaveStateVersion;
	uint32 Fingerprint = GetRuleParamsFingerprint();
	Ar << Version << Fingerprint;

	if (Ar.IsLoading())
	{
		if (Version != SaveStateVersion)
		{
			UE_LOG(LogTemp, Error, TEXT("[XWSave] World state version mismatch: save %d, current %d"), Version, SaveStateVersion);
			Ar.SetError();
			return false;
		}
		if (Fingerprint != GetRuleParamsFingerprint())
		{
			UE_LOG(LogTemp, Error, TEXT("[XWSave] Rule parameter layout changed (fingerprint %u != %u); refusing to load this save"),
				Fingerprint, GetRuleParamsFingerprint());
			Ar.SetError();
			return false;
		}
	}

	// 调试用：记下每一段在字节流里的起点，存档不一致时能定位到是哪一段
	auto Mark = [&Ar, OutSectionOffsets](const TCHAR* Name)
	{
		if (OutSectionOffsets) { OutSectionOffsets->Emplace(Name, Ar.Tell()); }
	};

	// --- 地图与生成结果 ------------------------------------------------------------
	Mark(TEXT("GenResult.Map"));
	Ar << GenResult.Map;
	Mark(TEXT("GenResult.StartPositions"));
	Ar << GenResult.StartPositions;
	Mark(TEXT("GenResult.LandmarkTiles"));
	Ar << GenResult.LandmarkTiles;
	Mark(TEXT("GenResult.Landmarks"));
	Ar << GenResult.Landmarks;   // ⭐ 2026-09-25（ER-4-4）—— SaveStateVersion 18 → 19
	Mark(TEXT("GenResult.SemanticTags"));
	Ar << GenResult.SemanticTags;
	Mark(TEXT("GenResult.ContinentIds"));
	Ar << GenResult.ContinentIds;
	Mark(TEXT("GenResult.ContinentSizes"));
	Ar << GenResult.ContinentSizes;
	Mark(TEXT("GenResult.ExpectedCivilizationCount"));
	Ar << GenResult.ExpectedCivilizationCount;

	// --- 实体与系统 ----------------------------------------------------------------
	Mark(TEXT("Entities"));
	Ar << Entities;
	Mark(TEXT("Cities"));
	Ar << Cities;
	Mark(TEXT("Districts"));
	Ar << Districts;
	Mark(TEXT("Gods"));
	Ar << Gods;
	Mark(TEXT("TurnManager"));
	Ar << TurnManager;
	Mark(TEXT("Knowledge"));
	Ar << Knowledge;
	Mark(TEXT("ReasonPool"));
	Ar << ReasonPool;
	Mark(TEXT("Items"));
	Ar << Items;
	Mark(TEXT("Holdings"));   // 持有的账（第一版落地 L1a）—— 135 → 136
	XWHoldings::Serialize(Ar, Holdings);
	Mark(TEXT("Errands"));   // 差事（第一版落地 L1b）—— 136 → 137
	XWErrands::Serialize(Ar, Errands);
	Mark(TEXT("Documents"));   // 文书（第一版落地 L1c）—— 137 → 138
	XWDocs::Serialize(Ar, Documents);
	Mark(TEXT("Exploration"));   // 探索点与落叶之地（第一版落地 L5d，取代藏宝点）
	Ar << Exploration;
	Mark(TEXT("Occupancy"));
	Ar << Occupancy;

	// --- 在途工作与账本 ------------------------------------------------------------
	Mark(TEXT("TradeRoutes"));
	Ar << TradeRoutes;
	Mark(TEXT("PersonJobs"));
	XWArchive::SerializeSorted(Ar, PersonJobs);
	Mark(TEXT("PendingBargains"));   // 听令的讨价还价（重做落地 1e-3b）—— 105 → 106
	XWArchive::SerializeSorted(Ar, PendingBargains);
	Mark(TEXT("Network"));   // 关系网络（重做落地 1a）—— 102 → 103
	XWNetwork::SerializeBooks(Ar, Network);
	Mark(TEXT("NetworkArchive"));   // 旧账单独一段（用户定）
	XWNetwork::SerializeArchive(Ar, Network);
	Mark(TEXT("Organizations"));   // 组织表（重做落地 2d：家族）—— 108 → 109
	XWNetwork::SerializeOrganizations(Ar, Network);
	Mark(TEXT("Era"));   // 世界时代（重做落地 3a）—— 110 → 111
	Ar << Era;
	Mark(TEXT("Authority"));   // 王的精力、传颂点数（第一版落地 L3a）—— 142 → 143；别国的王的精力（L8c5）—— 160 → 161
	Ar << Authority;
	Mark(TEXT("YogAbilities"));   // 犹格·索托斯的能力（第一版落地 L5f）
	Ar << YogAbilities;
	Mark(TEXT("Edicts"));   // 敕令（第一版落地 L3b）—— 143 → 144
	Ar << Edicts;
	Mark(TEXT("Memorials"));   // 奏章（第一版落地 L3c）—— 144 → 145
	Ar << Memorials;
	Mark(TEXT("Factions"));   // 派系（第一版落地 L3d-5）—— 145 → 146
	Ar << Factions;
	Mark(TEXT("Revenue"));   // 上交、俸禄（第一版落地 L4）—— 146 → 147
	Ar << Revenue;
	Mark(TEXT("CityPlans"));   // 建城规划（第一版落地 L4-8）—— 146 → 147
	Ar << CityPlans;
	Mark(TEXT("Disasters"));   // 灾害（第一版落地 L7c）—— 148 → 149
	Ar << Disasters;
	Mark(TEXT("Pacts"));   // 外交的盟约（第一版落地 L7a）—— 149 → 150
	Ar << Pacts;
	Mark(TEXT("Morale"));   // 战斗里的心气（第一版落地 L7b）
	Ar << Morale;
	Mark(TEXT("Captives"));   // 城破处置（L7b）
	Ar << Captives;
	Mark(TEXT("PenetrationLedger"));
	XWArchive::SerializeSorted(Ar, PenetrationLedger);

	// --- 神性、响动、犹格 ----------------------------------------------------------
	Mark(TEXT("Clamor"));
	Ar << Clamor;
	Mark(TEXT("YogBarrier"));
	Ar << YogBarrier;
	Mark(TEXT("Adam"));
	Ar << Adam;

	Mark(TEXT("Appearances"));   // ⭐ 外观旁表（2026-09-19）
	XWArchive::SerializeSorted(Ar, Appearances);
	Mark(TEXT("PendingCombatClamor"));
	Ar << PendingCombatClamor;
	Ar << PendingStoryClamor;   // 玩家介入 A-3g —— 74 → 75
	Mark(TEXT("BattleZones"));   // ER-6-11d d2-a
	Ar << BattleZones;
	Mark(TEXT("Effects"));   // ER-6-11d d2-c
	Ar << Effects;
	Mark(TEXT("MonsterNests"));   // ER-6-11d d4-d
	Ar << MonsterNests;
	Ar << NextNestTurn;
	Mark(TEXT("LastCityFoundedTurn"));
	Ar << LastCityFoundedTurn;

	// --- 上一回合报告 -------------------------------------------------
	Mark(TEXT("LastCombatReport"));
	Ar << LastCombatReport;

	// --- 编年史（玩家最后带走的东西）-------------------------------------------------
	Mark(TEXT("Chronicle"));
	Ar << Chronicle;

	// --- 碎片剧情（玩家介入 A-3f1）------------------------------------------------------
	Mark(TEXT("StoryState"));
	Ar << StoryState;

	// --- 随机数流（2026-10-17 按用途分流）---------------------------------------------------
	// 世界种子，加每条流的当前状态（存档可能在回合中间，已经掷过一些）。
	// ⚠️ FRandomStream 的内部种子没有 setter；用「当前种子」重新初始化，之后产出的序列一致
	Mark(TEXT("RandomStreams"));
	Ar << WorldSeed;
	int32 StreamSeeds[(int32)EXWRandom::Num];
	for (int32 P = 0; P < (int32)EXWRandom::Num; ++P) { StreamSeeds[P] = RandomStreams[P].GetCurrentSeed(); }
	for (int32& Seed : StreamSeeds) { Ar << Seed; }

	// --- 开局方式（唯一存下来的「参数」）----------------------------------------------
	Mark(TEXT("bHumanEmergence"));
	Ar << CivBirthParams.bHumanEmergence;

	// --- ⭐⭐ 出生池（S5，2026-09-20）---
	//
	//   ⚠️⚠️ 必须存：读档之后池子空了的话，亚当剩下没生完的那些人
	//      **直接消失**，后面全变成随机滚的 ——
	//      ⭐ 而这件事不报错，只表现为"我捏的角色怎么没出现"。
	//
	//   ⭐ 游标也要存：⚠️ 只存池子不存游标的话，读档后会**从头再生一遍**，
	//      同一批人在世界上出现两次。
	Mark(TEXT("BirthPool"));
	Ar << BirthPool;
	Ar << BirthPoolCursor;

	// ⚠️⚠️ 亚当投放过没有 —— ⭐ 不存的话读档后他会**再投一批 20 个**，
	//    ⭐⭐ 而那不报错，只表现为"读了个档怎么突然多出一堆人"。
	Mark(TEXT("bAdamSeeded"));
	Ar << bAdamSeeded;

	Mark(TEXT("AdamOffers"));   // 玩家介入 C-4
	Ar << AdamOffers;
	Ar << AdamOfferEras;
	Ar << AdamChildrenBorn;
	Mark(TEXT("GroundLoot"));   // 玩家介入 D-2a
	Ar << GroundLoot;
	Mark(TEXT("Oracles"));   // 第一版落地 L5b；L8c5t 神谕记小阿卡纳的点数 —— 161 → 162
	XWOracles::Serialize(Ar, Oracles);
	Mark(TEXT("GodGiving"));   // 神今年给出去的神性（2026-10-26）
	XWArchive::SerializeSorted(Ar, GodGiving.Given);
	Ar << GodGiving.Year;
	Mark(TEXT("AIRecords"));   // 规则兜底的决策记录（第一版落地 L8c3）
	XWArchive::SerializeSorted(Ar, AIRecords.ByPerson);
	XWArchive::SerializeSorted(Ar, AIRecords.GoalTurn);   // 个人目标（L8c4）
	XWArchive::SerializeSorted(Ar, AIRecords.GoalDirty);
	Mark(TEXT("Dialogues"));   // 对话（第一版落地 L8b-5）
	Ar << Dialogues.List << Dialogues.NextId;
	Mark(TEXT("Dossiers"));   // 角色档案（第一版落地 L8b-6）
	XWArchive::SerializeSorted(Ar, Dossiers.ByPerson);
	Mark(TEXT("Commerce"));   // 供需涨落与拍卖会（第一版落地 L9c）
	Ar << Commerce;
	Mark(TEXT("Aptitudes"));   // 装备适性（L9c）
	Ar << Aptitudes;

	if (Ar.IsLoading())
	{
		if (Ar.IsError())
		{
			return false;
		}

		for (int32 P = 0; P < (int32)EXWRandom::Num; ++P) { RandomStreams[P].Initialize(StreamSeeds[P]); }

		// 回合钩子与地块变更委托不在存档里，要重新挂
		BindTurnHooks();
		GenResult.Map.OnTileChanged().AddRaw(this, &FXWWorld::OnTileChangedForAdjacency);
		XWGaze::RefreshBoons(*this);   // 恩赐是缓存，从关系网络重算（神注视 3c-2b）
		RefreshAttributeBonuses();   // 效果骨架给的四维加值也是缓存（5d-1）
	}

	return !Ar.IsError();
}
