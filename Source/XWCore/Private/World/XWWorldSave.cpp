// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Gaze.h"
#include "World/XWWorld.h"

#include "Core/XWArchive.h"
#include "Core/XWLog.h"
#include "World/BuildingPosts.h"
#include "World/Modifiers.h"

// ============================================================================
// FXWWorld 存档
// ============================================================================
//
// ⚠️ 加了新的「跨回合状态」成员，就要在 SerializeState 里补上，并考虑是否 +1 SaveStateVersion。
//    判断标准：下一回合开始时会不会被读到（而不是先被清空重写）。
// ============================================================================

uint32 FXWWorld::GetRuleParamsFingerprint()
{
	// 用各参数结构的 sizeof 组合成指纹：增删字段通常会改变大小。
	//    只改默认值不会改变指纹 —— 那正是我们要的：读档用代码当前值。
	uint32 Hash = 0;
	auto Mix = [&Hash](SIZE_T Size) { Hash = HashCombine(Hash, GetTypeHash(static_cast<uint64>(Size))); };

	Mix(sizeof(FMovementCostParams));
	Mix(sizeof(FVisionParams));
	Mix(sizeof(FCityFoundingParams));
	Mix(sizeof(FBorderParams));
	Mix(sizeof(FCityGrowthParams));
	Mix(sizeof(FDistrictParams));
	Mix(sizeof(FUnitActionParams));
	Mix(sizeof(FRegimeParams));
	Mix(sizeof(FTradeParams));
	Mix(sizeof(FPantheonParams));
	Mix(sizeof(FDivineStateParams));
	Mix(sizeof(FLoyaltyParams));
	Mix(sizeof(FSerenityParams));
	Mix(sizeof(FOuterGodParams));
	Mix(sizeof(FCivBirthParams));
	Mix(sizeof(FCombatParams));
	Mix(sizeof(FSequenceParams));
	Mix(sizeof(FFallenLeafParams));
	Mix(sizeof(FWonderParams));
	Mix(sizeof(FSkillResearchParams));
	Mix(sizeof(FEquipmentParams));
	Mix(sizeof(FCraftingParams));
	return Hash;
}

/** 存档的地图、生成结果、实体与各系统表 */
void FXWWorld::SerializeMapAndEntities(FArchive& Ar, TFunctionRef<void(const TCHAR*)> Mark)
{
	// --- 地图与生成结果 ------------------------------------------------------------
	Mark(TEXT("GenResult.Map"));
	Ar << GenResult.Map;
	Mark(TEXT("GenResult.StartPositions"));
	Ar << GenResult.StartPositions;
	Mark(TEXT("GenResult.LandmarkTiles"));
	Ar << GenResult.LandmarkTiles;
	Mark(TEXT("GenResult.Landmarks"));
	Ar << GenResult.Landmarks;
	Mark(TEXT("GenResult.TreeRoot"));
	Ar << GenResult.TreeRootTiles << GenResult.TreeCenterTile;   // 树根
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
	if (Ar.IsLoading()) { XWItems::TouchPlacement(); }   // 按城库存的缓存作废
	Mark(TEXT("Holdings"));   // 持有的账
	XWHoldings::Serialize(Ar, Holdings);
	Mark(TEXT("Errands"));   // 差事
	XWErrands::Serialize(Ar, Errands);
	Mark(TEXT("Documents"));   // 文书
	XWDocs::Serialize(Ar, Documents);
	Mark(TEXT("Exploration"));   // 探索点与落叶之地
	Ar << Exploration;
	Mark(TEXT("Occupancy"));
	Ar << Occupancy;
}

/** 存档的在途工作与账本、神性与犹格、外观、战斗 */
void FXWWorld::SerializeLedgersAndGods(FArchive& Ar, TFunctionRef<void(const TCHAR*)> Mark)
{
	// --- 在途工作与账本 ------------------------------------------------------------
	Mark(TEXT("TradeRoutes"));
	Ar << TradeRoutes;
	Mark(TEXT("PendingBargains"));   // 听令的讨价还价
	XWArchive::SerializeSorted(Ar, PendingBargains);
	Mark(TEXT("Network"));   // 关系网络
	XWNetwork::SerializeBooks(Ar, Network);
	Mark(TEXT("Organizations"));   // 组织表（家族）
	XWNetwork::SerializeOrganizations(Ar, Network);
	Mark(TEXT("Era"));   // 世界时代
	Ar << Era;
	Mark(TEXT("YogAbilities"));   // 犹格·索托斯的能力
	Ar << YogAbilities;
	Mark(TEXT("Edicts"));   // 敕令
	Ar << Edicts;
	Mark(TEXT("Memorials"));   // 奏章
	Ar << Memorials;
	Mark(TEXT("Factions"));   // 派系
	Ar << Factions;
	Mark(TEXT("Revenue"));   // 上交、俸禄
	Ar << Revenue;
	Mark(TEXT("CityPlans"));   // 建城规划
	Ar << CityPlans;
	Mark(TEXT("Disasters"));   // 灾害
	Ar << Disasters;
	Mark(TEXT("Pacts"));   // 外交的盟约
	Ar << Pacts;
	Mark(TEXT("Morale"));   // 战斗里的心气
	Ar << Morale;
	Mark(TEXT("Captives"));   // 城破处置
	Ar << Captives;

	// --- 神性、犹格 ----------------------------------------------------------
	Mark(TEXT("YogBarrier"));
	Ar << YogBarrier;
	Mark(TEXT("Adam"));
	Ar << Adam;
	Mark(TEXT("AdamState"));   // 亚当的状态
	Ar << AdamState;
	Mark(TEXT("Nyarlathotep"));   // 奈亚藏了什么
	Ar << Nyarlathotep;
	Mark(TEXT("OuterArrivals"));   // 外神排队来
	Ar << OuterArrivals;
	Mark(TEXT("GodWars"));   // 神战
	Ar << GodWars;
	Mark(TEXT("Ultimates"));   // 大招
	Ar << Ultimates;

	Mark(TEXT("Appearances"));   // 外观旁表
	XWArchive::SerializeSorted(Ar, Appearances);
	Mark(TEXT("BattleZones"));
	Ar << BattleZones;
	Mark(TEXT("Effects"));
	Ar << Effects;
	Mark(TEXT("MonsterNests"));
	Ar << MonsterNests;
	Ar << NextNestTurn;
	Mark(TEXT("LastCityFoundedTurn"));
	Ar << LastCityFoundedTurn;
}

/** 存档的开局方式、出生池与之后追加的各段 */
void FXWWorld::SerializeLateSections(FArchive& Ar, TFunctionRef<void(const TCHAR*)> Mark)
{
	// --- 开局方式（唯一存下来的「参数」）----------------------------------------------
	Mark(TEXT("bHumanEmergence"));
	Ar << CivBirthParams.bHumanEmergence;

	// --- 出生池 ---
	//
	//   ⚠️ 必须存：读档之后池子空了的话，亚当剩下没生完的那些人
	//      **直接消失**，后面全变成随机滚的 ——
	//      而这件事不报错，只表现为"我捏的角色怎么没出现"。
	//
	//   ⚠️ 游标也要存：只存池子不存游标的话，读档后会**从头再生一遍**，
	//      同一批人在世界上出现两次。
	Mark(TEXT("BirthPool"));
	Ar << BirthPool;
	Ar << BirthPoolCursor;

	Mark(TEXT("GroundLoot"));
	Ar << GroundLoot;
	Mark(TEXT("Oracles"));   // 神谕记小阿卡纳的点数
	XWOracles::Serialize(Ar, Oracles);
	Mark(TEXT("GodGiving"));   // 神今年给出去的神性
	XWArchive::SerializeSorted(Ar, GodGiving.Given);
	Ar << GodGiving.Year;
	Mark(TEXT("AIRecords"));   // 规则兜底的决策记录
	XWArchive::SerializeSorted(Ar, AIRecords.ByPerson);
	XWArchive::SerializeSorted(Ar, AIRecords.GoalTurn);   // 个人目标
	XWArchive::SerializeSorted(Ar, AIRecords.GoalDirty);
	Mark(TEXT("Dialogues"));   // 对话
	Ar << Dialogues.List << Dialogues.NextId;
	Mark(TEXT("Commerce"));   // 供需涨落与拍卖会
	Ar << Commerce;
	Mark(TEXT("Deceased"));   // 故人
	XWArchive::SerializeSorted(Ar, Deceased);
	Mark(TEXT("Court"));   // 临世走到哪了
	Ar << Court;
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
			UE_LOG(LogXWCore, Error, TEXT("[XW.Save] World state version mismatch: save %d, current %d"), Version, SaveStateVersion);
			Ar.SetError();
			return false;
		}
		if (Fingerprint != GetRuleParamsFingerprint())
		{
			UE_LOG(LogXWCore, Error, TEXT("[XW.Save] Rule parameter layout changed (fingerprint %u != %u); refusing to load this save"),
				Fingerprint, GetRuleParamsFingerprint());
			Ar.SetError();
			return false;
		}
		Scratch = FWorldScratch();   // 缓存不进存档，读档后从空的重建
	}

	// 调试用：记下每一段在字节流里的起点，存档不一致时能定位到是哪一段
	auto Mark = [&Ar, OutSectionOffsets](const TCHAR* Name)
	{
		if (OutSectionOffsets) { OutSectionOffsets->Emplace(Name, Ar.Tell()); }
	};

	SerializeMapAndEntities(Ar, Mark);

	SerializeLedgersAndGods(Ar, Mark);

	// --- 编年史（玩家最后带走的东西）-------------------------------------------------
	Mark(TEXT("Chronicle"));
	Ar << Chronicle;

	// --- 碎片剧情 ------------------------------------------------------
	Mark(TEXT("StoryState"));
	Ar << StoryState;

	// --- 随机数流（按用途分流）---------------------------------------------------
	// 世界种子，加每条流的当前状态（存档可能在回合中间，已经掷过一些）。
	// FRandomStream 的内部种子没有 setter；用「当前种子」重新初始化，之后产出的序列一致
	Mark(TEXT("RandomStreams"));
	Ar << WorldSeed;
	int32 StreamSeeds[static_cast<int32>(EXWRandom::Num)];
	for (int32 P = 0; P < static_cast<int32>(EXWRandom::Num); ++P) { StreamSeeds[P] = RandomStreams[P].GetCurrentSeed(); }
	for (int32& Seed : StreamSeeds) { Ar << Seed; }

	SerializeLateSections(Ar, Mark);

	if (Ar.IsLoading())
	{
		if (Ar.IsError())
		{
			return false;
		}

		for (int32 P = 0; P < static_cast<int32>(EXWRandom::Num); ++P) { RandomStreams[P].Initialize(StreamSeeds[P]); }

		// 回合钩子不在存档里，要重新挂
		BindTurnHooks();
		XWGaze::RefreshBoons(*this);   // 恩赐是缓存，从关系网络重算（神注视）
		XWModifiers::RefreshAttributeBonuses(*this);   // 效果骨架给的四维加值也是缓存
		XWBuildingPosts::RefreshPostSlots(*this);   // 效果给的楼内额外工作位也是缓存
	}

	return !Ar.IsError();
}
