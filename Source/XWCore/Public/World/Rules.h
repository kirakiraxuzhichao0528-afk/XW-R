// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Commands.h"
#include "World/BehaviorTree.h"

class FXWWorld;
struct FCivObservation;
struct FCityObservation;
struct FDealValuation;

/**
 * 规则兜底（AI 第 c 步起，计划 `docs/基地/3-计划/AI.md`，规格 `14-AI与指令`「规则兜底」）。
 *
 * 大模型没覆盖到的身份、大模型超时或出错、长跑与场景测试，都由它下令。
 * 每回合在「回合开始」的结尾跑一次（和玩家行动同一个窗口）：每个文明先王、再各城主。
 * 只看观察层给的局面与候选，下令走 `XWCommand::Issue`（来源「规则」），随机只用模拟随机流。
 * c2 王：研究、外交；c3 城主：排产、购买、项目、买地、动荡下令、开商路。
 * d 普通人：按城派工作（外派上限），地图上的人按工作行动，没工作就回城；遇敌回撤。
 */

/** 外派的人身上挂的工作（AI 第 d 步；进存档——工作决定下一步做什么，读档后接着跑要一样） */
enum class EPersonJobKind : uint8
{
	Improve = 0,   // 建改良
	FoundCity,     // 建城
	Explore,       // 探查藏宝点
	Preach,        // 传教
	Trial,         // 闯神迹
	Rescue,        // 救助倒下的本国人（f2；目标 = 倒下的人那一格）
	Expedition,    // 出征（f4；Id = 这一队的名字，目标 = 那个敌人现在站的格，每回合更新；Misses = 走到集合距离内的回合）

	Scout,         // 自动探索（玩家托管，A-7d1）：朝没探索过的地方走，没地方可探就停；只有玩家的人有（加在最后，存档里按编号存）
	Garrison,      // 驻守（重做落地 1e-2c-3；目标城 = 要驻守的城）：往城走，到城边就进城；城不缺驻军了就收工
	Oracle,        // 办神谕（L9c 神谕过期）：办神谕的小队、神选按神谕这一阶走（探索、寻人、越界、出战、剿怪、开拓），去处每回合问神谕
	Return,        // 召回（L9c 第 11 行界面，只给玩家）：回最近的本国城，路上与交战里都不打、先撤；进了城就结束

	Num
};

XWCORE_API const TCHAR* GetPersonJobKindName(EPersonJobKind Kind);
XWCORE_API const TCHAR* GetPersonJobKindId(EPersonJobKind Kind);   // 英文 Id（日语版 T-1a）

struct FPersonJob
{
	EPersonJobKind Kind = EPersonJobKind::Num;
	/** 从哪座城派出（外派上限按它算） */
	FCityHandle Home;
	int32 TargetTile = INDEX_NONE;
	FCityHandle TargetCity;
	FName Id;
	int32 SinceTurn = 0;
	/** 闯神迹：领队记这一队连续没过几次（d7） */
	int32 Misses = 0;

	friend FArchive& operator<<(FArchive& Ar, FPersonJob& Job)
	{
		uint8 Kind = (uint8)Job.Kind;
		Ar << Kind;
		Job.Kind = (EPersonJobKind)Kind;
		Ar << Job.Home << Job.TargetTile << Job.TargetCity << Job.Id << Job.SinceTurn;
		Ar << Job.Misses;   // 2026-10-04（AI d7）—— 65 → 66
		return Ar;
	}
};

/** 一个文明的规则兜底统计（不进存档；长跑末尾打印） */
struct FRuleStats
{
	int32 Issued = 0;
	int32 Succeeded = 0;
	/** 普通人：派出去几次工作、几次回城（进城成功）、几次遇敌放下工作 */
	int32 Dispatched = 0;
	int32 Returned = 0;
	int32 Retreated = 0;
	/** 探查藏宝点：结算了几处、拿到几件（d5） */
	int32 Explored = 0;
	int32 ExploreGot = 0;
	/** 传教：判定了几次、一共转了几个人（d6） */
	int32 Preached = 0;
	int32 Converted = 0;
	/** 闯神迹：闯了几关、过了几关、通关几个（d7） */
	int32 TrialTries = 0;
	int32 TrialPassed = 0;
	int32 TrialCleared = 0;
	/** 交战（f1）：轮到时出手、空过、撤退各几次；外派的人遇敌人多不撤、直接打几次 */
	int32 BattleAttacks = 0;
	int32 BattlePasses = 0;
	int32 BattleRetreats = 0;
	int32 StoodGround = 0;
	/** 出征（f4）：派出几队、目标没了几次（打掉或走掉）、收队几次（人不够 / 超时） */
	int32 Expeditions = 0;
	int32 ExpeditionDone = 0;
	int32 ExpeditionAborts = 0;
	/** 占城（f5）：进城占下交战国城防空了的城几次 */
	int32 Captures = 0;
	/** 来源大模型的令（g5c）：下了几条、成了几条（规则补跑时按指令来源数） */
	int32 ModelIssued = 0;
	int32 ModelSucceeded = 0;
	/** 工作为什么结束：原因 → 次数 */
	TMap<FString, int32> JobEnds;
	/** 按动词数下了几条（下标 = ECommandVerb） */
	TArray<int32> ByVerb;
};

/** 大模型这回合给规则兜底的答案（不进存档；回放日志照它记，`XWReplay`） */
struct FRuleSkip
{
	/** 这回合开着大模型（玩家介入 A-3i）：这一轮新发生的剧情等它下回合选。「先停再补」不问时为 false，长跑不变 */
	bool bModelStories = false;

	/** 大模型给别国剧情挑的路线（2026-10-29 并进决策框架）：剧情 Id → 每次抉择选第几项（从 1 数）与它的一句话 */
	struct FStoryPick
	{
		TArray<int32> Path;
		FString Reason;
	};
	TMap<FString, FStoryPick> StoryPicks;

	/**
	 * 大模型在决策框架的决策点上挑的（第一版落地 L8b-2）：键 = `XWRules::ModelPickKey`（人 + 决策点），值 = 候选键（`XWAIUtility::CandidateKey`）按先后。
	 * 一个决策点一回合挑几次的（下敕令）按顺序一个一个用；用完了挑「不下了」（有的话）。对不上这回合候选的跳过；都对不上照规则兜底抽
	 */
	TMap<FString, TArray<FString>> Picks;
};


namespace XWRules
{
	/**
	 * 玩家提的交易当场由对方的王按估价答（玩家介入 E-4a，规则兜底；开着大模型时由 E-4b 接管）：
	 * 找 Proposer 挂给 Answerer 的那份，`XWDiplomacy::EvaluateDeal` 够门槛就下「同意」（同意过不了检查就改下「拒绝」），否则「拒绝」。
	 * OutValuation = 估价明细；没有这份提议返回 NoOffer
	 */
	XWCORE_API FCommandResult AnswerDealNow(FXWWorld& World, FCivilizationHandle Answerer, FCivilizationHandle Proposer, FDealValuation& OutValuation);

	/** 大模型在决策框架上挑的答案的键（L8b-2）：人 + 决策点 */
	inline FString ModelPickKey(FPersonHandle Who, FName Decision) { return FString::Printf(TEXT("%d.%d|%s"), Who.Index, Who.Generation, *Decision.ToString()); }

	/** 回合开始的结尾调：开关关着什么都不做 */
	XWCORE_API void RunTurn(FXWWorld& World);
	/** 传教、出征的差事与外派工作对一遍（第一版落地 L3b-6）：敕令派的传教排上工作；工作放下了就结束差事（办没办成）；回合结束、差事推进之后调 */
	XWCORE_API void TickJobErrands(FXWWorld& World);
	/** 代批（第一版落地 L3c-7）：交给别人的那几组奏章按他的心思批，准了的以王的名义下（不花王的精力）；回合结束调 */
	XWCORE_API void TickDelegatedRescripts(FXWWorld& World);

	/**
	 * 托管（玩家介入 A-7d）：玩家文明的普通人交给规则做一种工作。工作照样记在 `World.PersonJobs`（玩家文明的普通人只有托管才有工作）；
	 * 每回合规则那一步由 `RunDelegated` 做；做完一件或遇险（「遇敌回撤距离」内看得见站着的敌人）就放下工作、原地停下、变回待办，不回城、不打。
	 * 接了五种：自动探索（新，没地方可探才停）· 挖宝（探完一处）· 传教（判定一次）· 闯神迹（只他一个人，闯一次；同一个神迹只托管一个人）· 救人（救回一个）。
	 * 目标在下令那一刻挑好（`CheckDelegate` 挑不到就写原因）。
	 * 探查藏宝点可以指定哪一卷宝图（`Map`，玩家介入 E-7c 库页「交给…」）：不指定照旧挑最近的一处
	 */
	XWCORE_API FString CheckDelegate(const FXWWorld& World, FPersonHandle Person, EPersonJobKind Kind, FItemHandle Map = FItemHandle());
	XWCORE_API void Delegate(FXWWorld& World, FPersonHandle Person, EPersonJobKind Kind, FItemHandle Map = FItemHandle());
	/** 刚托管时立刻做这一回合的那一段（下令那一刻，像文明6 的自动探索） */
	XWCORE_API void RunDelegatedNow(FXWWorld& World, FPersonHandle Person);

	/** 同上，但跳过大模型已经管了的身份（名单空 = 和上面一样） */
	XWCORE_API void RunTurn(FXWWorld& World, const FRuleSkip& Skip);

	/**
	 * 交战接着推（玩家介入 A-5）：玩家（犹格文明）的人在交战里下完令，AI 的人照规则接着出手，
	 * 推到下一个玩家的人（或城）或推完为止。`XWCommand::Issue` 在玩家这边的令成功后调；规则兜底关着、或这回合的规则还没补跑时不推。
	 * 用的是空的 `FRuleSkip`
	 */
	XWCORE_API void ContinueBattles(FXWWorld& World);

	/** 王的决定：拿局面，给出要下的指令 */
	XWCORE_API void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip = nullptr);

	/** 城主的决定：拿本城局面，给出要下的指令。Rand = 模拟随机流（开商路要不要渗透） */
	XWCORE_API void DecideGovernor(const FXWWorld& World, const FCityObservation& Observation, FRandomStream& Rand, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip = nullptr);

	/**
	 * 这件安抚物拿到手他能不能一升就成（L9c 第三轮 3-1，规则兜底赐安抚物用）：安抚物之前的几关都过了，
	 * 照晋升的挑法从他身上的、首都库里的挑出这一次的几件，里面有这件、拿着它们晋升检查过得去
	 */
	XWCORE_API bool PromotesWith(const FXWWorld& World, FPersonHandle Person, FItemHandle Item);
	/** 同 PromotesWith，一次给出首都库里赐了能凑齐的那几件（不在里面的件 PromotesWith 都是 false；性能：朝廷赐安抚物逐件问会每件重判一遍） */
	XWCORE_API void GetPromotionPicks(const FXWWorld& World, FPersonHandle Person, TArray<FItemHandle>& Out);
	/** 这些件里哪几件留给谁晋升（打造挑安抚物同一套：只给本国名单上前 MaxPeople 个能升的人留；界面打造弹窗灰着写「留给某某」，L9c 界面统一更新 B6） */
	XWCORE_API TMap<FItemHandle, FPersonHandle> GetPromotionReservations(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FItemHandle>& Stock, int32 MaxPeople);

	/** 统计汇总成几行中文（长跑末尾、开发命令用） */
	XWCORE_API void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines);

	/**
	 * 按人的晋升信心（长跑诊断，L9c 晋升信心 b50f 对模型后用户定加）：年头交回安抚物时，卡在理性、神性的人每一阶第一次判定记一次有没有信心；
	 * 有信心的从那一年起算「卡着」，到升成、交出件（之后某年判成没信心）、死了为止。只记不存档、不影响规则（开局重算）
	 */
	struct FConfidenceDiag
	{
		int32 Confident = 0;
		int32 Unsure = 0;
		int32 Promoted = 0;
		int32 GaveUp = 0;
		int32 Died = 0;
		/** 已经结束的那几段一共卡了几年 */
		float EndedYears = 0.0f;
		/** 还卡着的人数、到现在一共几年 */
		int32 Open = 0;
		float OpenYears = 0.0f;
		/** 按判定时在哪一阶（凡人 · 信徒 · 司祭 · 更高）分开的有信心 / 没信心人数（L9c 货不够，用户定补） */
		int32 ConfidentByRank[4] = {};
		int32 UnsureByRank[4] = {};
	};
	XWCORE_API FConfidenceDiag GetConfidenceDiag(const FXWWorld& World);
}
