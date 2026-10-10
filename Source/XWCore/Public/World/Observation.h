// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/SequenceTable.h"
#include "Progress/PolicyTypes.h"
#include "Vision/VisionTypes.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/ProductionItem.h"
#include "World/ProjectTypes.h"
#include "World/TileTypes.h"
#include "World/WorldEvents.h"
#include "World/YieldTypes.h"

class FXWWorld;

/**
 * 观察层（AI 第 b 步，2026-10-03，计划 `docs/基地/3-计划/AI.md`，规格 `14-AI与指令`）。
 *
 * 给每种身份生成「他知道些什么」——规则兜底和大模型都只看这个，不读真相（不作弊、同样的视野）。
 * 关于地图与别人的一切只来自本文明的认知层：见过的格是上次看到的样子，正看着的格才有现在的人；
 * 别国的内情按情报层裁剪（`XWDiplomacy::GetIntelLevel`：序列要 L2，神性、人口要 L3）。
 * b1：普通人的局面。b2：「能做的事」——每个候选都过了 `XWCommand::Check`，原样下令就行；
 *     晋升、装术式、闯关的组合只给部件，决策方挑好再下令（下令时还会再查）。
 * b3：城主的局面与能做的事（排区域、排构筑神迹、打造只给部件）。
 * b4：王的局面与能做的事（插政令、提交易只给部件；别国只列认识的，按情报层裁剪）。
 * b5：三种局面都带「最近发生的事」（按身份过滤），城主局面带「王这回合下了什么」。
 */

/** 观察层的范围参数（`Params.csv` 的 AI 段） */
struct FAIParams
{
	/** 普通人看周围几格（只列见过的格） */
	int32 ObsRadius = 4;
	/** 「能做的事」里移动候选最多列几格（近的先列） */
	int32 MaxMoveCandidates = 40;
	/** 城主看城中心周围几格（领土最多 5 环，再往外看 1 圈；威胁也按这个范围） */
	int32 CityObsRadius = 6;
	/** 最近发生的事留几回合（含这一回合） */
	int32 EventKeepTurns = 2;
	/** 规则兜底开不开（场景默认关，写 "RuleAI": true 才开） */
	bool bRuleAI = true;
};

/** 自己 */
struct FObservedSelf
{
	FPersonHandle Handle;
	FString Name;
	FCivilizationHandle Civilization;
	ESequenceRank Rank = ESequenceRank::Mortal;
	float Divinity = 0.0f;
	float DivinityCeiling = 0.0f;
	/** 有效四维（含装备、被动术式），按 EAttribute 下标 */
	float Attributes[4] = {};
	FItemHandle Equipment[3];
	FName Skills[4];
	float MovementLeft = 0.0f;
	float MaxMovement = 0.0f;
	int32 AttacksLeft = 0;
	bool bIncapacitated = false;
	/** 在地图上的格；在城里是 INDEX_NONE */
	int32 Tile = INDEX_NONE;
	/** 在哪座城里（在地图上就是无效句柄） */
	FCityHandle City;
	/** 正在做的事 */
	FCityHandle PreachCity;
	int32 PreachTurns = 0;
	int32 ExploreTile = INDEX_NONE;
	FCityHandle TradeTarget;
	/** 交战 */
	bool bInBattle = false;
	bool bMyTurn = false;
	TArray<FPersonHandle> BattleOrder;
};

/** 周围见过的一格 */
struct FObservedTile
{
	int32 Tile = INDEX_NONE;
	/** true = 正看着；false = 记忆中（地形等是上次看到的样子） */
	bool bVisible = false;
	/** 认知地图里这一格（上次看到的样子） */
	FTile Seen;
	/** 高度层与坡（地形不会变，见过就知道） */
	FTileTerrace Terrace;
	/** 认得出的资源（没学会认的不列） */
	FName Resource;
	/** 领土属于哪个文明：只有正看着才给 */
	FCivilizationHandle Owner;
	/** 记忆中的格：上次看到时有几个人、属于哪个文明 */
	int32 RememberedCount = 0;
	FCivilizationHandle RememberedCivilization;
};

/** 正看着的格上的一个人 */
struct FObservedPerson
{
	FPersonHandle Handle;
	FString Name;
	FCivilizationHandle Civilization;
	int32 Tile = INDEX_NONE;
	bool bHostile = false;
	bool bDowned = false;
	bool bMonster = false;
	/** 序列：本文明或情报 L2 以上才知道 */
	bool bRankKnown = false;
	ESequenceRank Rank = ESequenceRank::Mortal;
	/** 神性：本文明或情报 L3 以上才知道 */
	bool bDivinityKnown = false;
	float Divinity = 0.0f;
};

/** 周围见过的城 */
struct FObservedCity
{
	FCityHandle Handle;
	FString Name;
	FCivilizationHandle Civilization;
	int32 Tile = INDEX_NONE;
	/** 人口：本文明或情报 L3 以上才知道 */
	bool bPopulationKnown = false;
	int32 Population = 0;
};

/** 现在做不了的一类事（明显无关的不列：不在交战不列空过、没在传教不列中止…） */
struct FObservedUnavailable
{
	/** Num = 全部（倒下了） */
	ECommandVerb Verb = ECommandVerb::Num;
	FString Code;
	FString Text;
};

/** 晋升的部件：在哪座城 + 选哪条神赐术式 + 吃哪几件安抚物，决策方组合 */
struct FPromoteParts
{
	bool bListed = false;
	/** 能在这里晋升的城（有祭坛、人在城里或站在祭坛格上） */
	TArray<FCityHandle> Cities;
	/** 本途径的神赐术式，选一条 */
	TArray<FName> GodSkills;
	/** 首都库里的安抚物 */
	TArray<FItemHandle> Appeasements;
	/** 要吃几件 */
	int32 AppeasementCount = 0;
};

/** 装术式的部件：这个槽能装哪些 */
struct FSlotSkillParts
{
	int32 Slot = INDEX_NONE;
	TArray<FName> Skills;
};

/** 闯关的部件：候选指令只带自己；能一起闯的本文明的人在这里 */
struct FTrialParts
{
	FName Landmark;
	TArray<FPersonHandle> Partners;
};

/** 一个普通人这回合的局面 */
struct FPersonObservation
{
	int32 Turn = 0;
	FObservedSelf Self;
	TArray<FObservedTile> Tiles;
	TArray<FObservedPerson> People;
	TArray<FObservedCity> Cities;

	/** 能做的事：每条都过了 `XWCommand::Check` */
	TArray<FXWCommand> Actions;
	/** 现在做不了的事和原因 */
	TArray<FObservedUnavailable> Unavailable;
	FPromoteParts Promote;
	TArray<FSlotSkillParts> SlotSkills;
	TArray<FTrialParts> Trials;

	/** 最近发生的事：跟自己有关的、现在正看着的格上发生的打斗与破坏、全世界都知道的大事 */
	TArray<FWorldEvent> Events;
};

/** 城里的一个市民（本文明的人，全给） */
struct FObservedCitizen
{
	FPersonHandle Handle;
	FString Name;
	ESequenceRank Rank = ESequenceRank::Mortal;
	float Divinity = 0.0f;
	/** 在种哪一格；INDEX_NONE = 没种地 */
	int32 WorkTile = INDEX_NONE;
	/** 在哪个区域当专家；无效 = 不是专家 */
	FDistrictHandle SpecialistAt;
};

/** 排区域 / 排构筑神迹的部件：这一种能放在哪些格 */
struct FPlacementParts
{
	/** 排区域用 */
	EDistrictType DistrictType = EDistrictType::CityCenter;
	/** 排构筑神迹用 */
	FName Wonder;
	TArray<int32> Tiles;
};

/** 打造的部件：决策方配单子（装备 + 首都库的安抚物 + 奇珍 + 战略资源），下令时再查 */
struct FCraftParts
{
	bool bListed = false;
	FName Project;
	/** 这栋楼的保底品级（安抚物最多高一档） */
	int32 BaseTier = INDEX_NONE;
	/** 已解锁的装备 */
	TArray<FName> Equipment;
	/** 首都库里的安抚物 */
	TArray<FItemHandle> Appeasements;
	/** 有存量、成套的奇珍 */
	TArray<FName> Luxuries;
	/** 有存量的战略资源 */
	TArray<FName> Strategics;
};

/** 一座城这回合的局面（城主看的；城主空缺时王看） */
struct FCityObservation
{
	int32 Turn = 0;
	FCityHandle City;
	/** 下令的人：城主，空缺时是王（同指令层的权限）；都没有就不列能做的事 */
	FPersonHandle Issuer;
	bool bIssuerIsKing = false;

	// --- 本城 ---
	int32 Population = 0;
	float Food = 0.0f;
	float FoodNeeded = 0.0f;
	float Housing = 0.0f;
	float Loyalty = 0.0f;
	FString LoyaltyLevel;
	float SerenitySurplus = 0.0f;
	FString SerenityLevel;
	FYields Yields;
	/** 本文明国库（买东西看） */
	FYields Treasury;
	TArray<FProductionItem> Queue;
	TArray<FActiveProject> Projects;
	TArray<FDistrictHandle> Districts;
	bool bWalls = false;
	FPersonHandle Defender;
	FPersonHandle Shooter;
	bool bCanShoot = false;
	FGodHandle UnrestGod;
	int32 UnrestTurn = INDEX_NONE;
	TArray<FItemHandle> Vault;
	TArray<FObservedCitizen> Citizens;

	// --- 周围：城中心 CityObsRadius 格内见过的格 + 本城所有的格；人与城同普通人的口径 ---
	TArray<FObservedTile> Tiles;
	/** 能买的格 → 价钱 */
	TMap<int32, float> TilePrices;
	TArray<FObservedPerson> People;
	TArray<FObservedCity> Cities;

	// --- 能做的事 ---
	TArray<FXWCommand> Actions;
	/** 要花钱的候选（购买、买地）：下标 → 价钱 */
	TMap<int32, float> ActionCosts;
	TArray<FObservedUnavailable> Unavailable;
	TArray<FPlacementParts> DistrictSites;
	TArray<FPlacementParts> WonderSites;
	FCraftParts Craft;

	/** 最近发生的事：本城的、城中心 CityObsRadius 格内看得见的打斗与破坏、全世界都知道的大事 */
	TArray<FWorldEvent> Events;
	/** 王这回合下了什么：本文明的王这回合下的文明指令，和替这座城代下的城指令（成没成都给；用户 2026-10-04 定乙） */
	TArray<FCommandLogEntry> KingOrders;
};

/** 王看的一座本国城的摘要（细节看城主局面） */
struct FCitySummary
{
	FCityHandle Handle;
	int32 Population = 0;
	FString LoyaltyLevel;
	FString SerenityLevel;
	bool bUnrest = false;
	bool bEngaged = false;
	/** 队列第一项的说明；空 = 队列是空的 */
	FString QueueHead;
};

/**
 * 王眼里的一个别国（只列认识的：见过它的城中心或人，或已有交战 / 代表团 / 商路 / 协议 / 提议）。
 * 按情报层给：L1 认识就有；L2 表层；L3 内政（用户 2026-10-04 定）。
 */
struct FObservedCiv
{
	FCivilizationHandle Handle;
	EIntelLayer Intel = EIntelLayer::Geography;

	// L1：关系与往来
	uint8 State = 0;
	int32 TruceUntil = INDEX_NONE;
	bool bTheyOfferPeace = false;
	bool bWeOfferPeace = false;
	/** 正在打的仗是不是我宣的（本国自己的事，L1 就知道） */
	bool bWeDeclared = false;
	FOpinionBreakdown MyOpinion;
	float MyFaithFriction = 0.0f;
	TArray<FCityHandle> SeenCities;
	bool bTradeRoute = false;
	bool bDelegationSent = false;
	bool bDelegationReceived = false;
	/** 对它下不了的外交指令和原因（关系不对 `WrongState`、对方没提 `NoOffer` 的不列） */
	TArray<FObservedUnavailable> Blocked;

	// L2：表层
	FPersonHandle King;
	FGodHandle God;
	FOpinionBreakdown TheirOpinion;
	int32 CityCount = 0;
	/** 它和我认识的第三国的关系档位 */
	TArray<TPair<FCivilizationHandle, uint8>> ThirdParties;

	// L3：内政
	FYields Treasury;
	TArray<FName> Research;
	TArray<TPair<FCityHandle, int32>> CityPopulations;
	TArray<TPair<FName, float>> Stockpile;
	TArray<FItemHandle> TradableItems;
};

/** 插政令的部件：这个槽能插哪些卡 */
struct FPolicySlotParts
{
	int32 Slot = INDEX_NONE;
	TArray<FName> Cards;
};

/** 提交易的部件：和一个有商路的国家，我能给的、我能要的（Amount < 0 = 数量不知道） */
struct FDealParts
{
	FCivilizationHandle Partner;
	TArray<FDealItem> CanGive;
	TArray<FDealItem> CanAsk;
};

/** 一个文明这回合的局面（王看的） */
struct FCivObservation
{
	int32 Turn = 0;
	FCivilizationHandle Civ;
	/** 下令的人：王；空缺就只给局面、不列能做的事 */
	FPersonHandle Issuer;

	// --- 本文明 ---
	FYields Treasury;
	FYields Yields;
	float WarWeariness = 0.0f;
	int32 Era = 0;
	/** 每棵树在研的节点与已投入 */
	TArray<FName> Research;
	TArray<float> ResearchInvested;
	FName Government;
	TArray<FPolicySlot> PolicySlots;
	/** 已选的信条（按层） */
	TArray<FName> Creeds;
	/** 王定的方针（g5d）与定下的回合 */
	TArray<FName> Directions;
	int32 DirectionTurn = 0;
	TArray<FSkillBlueprint> Blueprints;
	TArray<TPair<FName, float>> Stockpile;
	TArray<FCitySummary> Cities;
	/** 按序列数人数（下标 = ESequenceRank） */
	TArray<int32> RankCounts;
	/** 非凡者名单 */
	TArray<FPersonHandle> Elites;

	// --- 外交 ---
	TArray<FObservedCiv> Others;
	/** 生效中的协议：我给出的、给我的 */
	TArray<FDealAgreement> AgreementsGiven;
	TArray<TPair<FCivilizationHandle, FDealAgreement>> AgreementsReceived;
	/** 挂着的交易提议：别人给我的、我给别人的 */
	TArray<TPair<FCivilizationHandle, FDealOffer>> OffersToMe;
	TArray<TPair<FCivilizationHandle, FDealOffer>> OffersFromMe;

	// --- 能做的事 ---
	TArray<FXWCommand> Actions;
	TArray<FObservedUnavailable> Unavailable;
	TArray<FPolicySlotParts> PolicyParts;
	TArray<FDealParts> DealParts;

	/** 最近发生的事：本文明的文明级事件与各城的大事（建成、动荡），认识的国家之间的宣战 / 议和 / 易主（情报 L2 起），全世界都知道的大事 */
	TArray<FWorldEvent> Events;
};

namespace XWObserve
{
	/** 文明 Me 认识的别国（注册表序）：见过它的城中心或人，或已有交战 / 代表团 / 商路 / 协议 / 提议（主角能力用，C-1d） */
	XWCORE_API void GetKnownCivilizations(const FXWWorld& World, FCivilizationHandle Me, TArray<FCivilizationHandle>& Out);

	/** 普通人的局面（以自己为圆心；在城里就以城中心为圆心）。人不存在返回空的 */
	XWCORE_API FPersonObservation ObservePerson(const FXWWorld& World, FPersonHandle Person);

	/** 局面 → JSON（字段名英文，内容中文名；格子写 [列, 行]）。bPretty = 换行缩进（开发命令用） */
	XWCORE_API FString ToJson(const FXWWorld& World, const FPersonObservation& Observation, bool bPretty = false);

	/** 一座城的局面（城主看的，城主空缺时王看）。城不存在返回空的 */
	XWCORE_API FCityObservation ObserveCity(const FXWWorld& World, FCityHandle City);

	/** 城的局面 → JSON（同上的写法） */
	XWCORE_API FString ToJson(const FXWWorld& World, const FCityObservation& Observation, bool bPretty = false);

	/** 一个文明的局面（王看的）。文明不存在返回空的 */
	XWCORE_API FCivObservation ObserveCivilization(const FXWWorld& World, FCivilizationHandle Civ);

	/** 文明的局面 → JSON（同上的写法） */
	XWCORE_API FString ToJson(const FXWWorld& World, const FCivObservation& Observation, bool bPretty = false);

	/** 一条指令写成一句中文（候选行动的「desc」同一个写法；g5b 给大模型列候选用） */
	XWCORE_API FString DescribeCommand(const FXWWorld& World, const FXWCommand& Command);

	/** 一样可交易的东西写成一句中文（种类、数量、名字） */
	XWCORE_API FString DescribeDealItem(const FXWWorld& World, const FDealItem& Item);

	/** 一件物品（安抚物、装备……）写成一句中文 */
	XWCORE_API FString DescribeItem(const FXWWorld& World, FItemHandle Item);
}
