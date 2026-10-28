// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/ModelMemory.h"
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
	/**
	 * 大模型（g5c）：问了几次、失败几次（超时、出错、没调用工具）、问了几个决策点、答了几个、下了几条令、成了几条、总耗时。
	 * 下令、成没成在规则补跑时按指令来源数；其余由 XW 那边的调度记
	 */
	int32 ModelAsked = 0;
	int32 ModelFailed = 0;
	int32 ModelQuestions = 0;
	int32 ModelAnswered = 0;
	int32 ModelIssued = 0;
	int32 ModelSucceeded = 0;
	double ModelSeconds = 0.0;
	/** 精英照大模型的选择派出去 / 晋升了几次（g6b） */
	int32 EliteSent = 0;
	/** 交战中照大模型的战术意图下成的令（g6a） */
	int32 TacticOrders = 0;
	/** 工作为什么结束：原因 → 次数 */
	TMap<FString, int32> JobEnds;
	/** 按动词数下了几条（下标 = ECommandVerb） */
	TArray<int32> ByVerb;
};

/** 大模型在一个决策点的答案（g5） */
/** 精英能选的一件事（g6b，`XWRules::ListEliteOptions`） */
struct FEliteOption
{
	enum class EKind : uint8
	{
		Job,       // 出去做一份工作（`Job`；闯神迹、新开出征时队友由规则配）
		Promote,   // 在城里晋升（安抚物、神赐术式照规则配）
		Stay       // 留在城里：到下次问他之前规则不派他出去
	};
	EKind Kind = EKind::Stay;
	FPersonJob Job;
	/** 给大模型看的一行 */
	FString Text;
};

struct FModelAnswer
{
	/** 要下的令（从候选里取出来的） */
	TArray<FXWCommand> Commands;
	/** 为什么这么做（写进每条令的理由） */
	FString Reason;
	/** 心理活动（符合人设、世界观；写日志） */
	FString Monologue;
	/** 交战的战术意图（g6a）：姿态（`AI/Tactics.csv` 的 Id，空 = 不是战术答案）、集火目标（可空） */
	FName Tactic;
	FPersonHandle Focus;
	/** 精英接下来做什么（g6b）：`bElite` 时有效，派人树的「精英」叶子照它派 */
	bool bElite = false;
	FPersonHandle Elite;
	FEliteOption EliteChoice;
	/** 剧情选了哪条路线（玩家介入 A-3i）：`bStory` 时有效，补跑规则时由 `XWStoryEngine::ApplyModelAnswers` 生效 */
	bool bStory = false;
	FString StoryId;
	TArray<int32> StoryPath;
};

/**
 * 一个战场上本国这回合怎么打（AI g6a）：大模型给的战术意图，交战树的「打」「撤」照它改；
 * 轮到某人时按 `Members` 找他所在的那条。不进存档（交战区域每回合重排）
 */
struct FBattleIntent
{
	FCivilizationHandle Civ;
	/** 这个战场上本国站着的人 */
	TArray<FPersonHandle> Members;
	/** 姿态（`AI/Tactics.csv` 的 Id） */
	FName Tactic;
	/** 集火目标（可空） */
	FPersonHandle Focus;
	/** 理由（写进下的令） */
	FString Reason;
};

/**
 * 这回合大模型已经管了的身份（AI 第 g2 步）：规则兜底跳过它们，只补其余的。
 * 王按文明、城主按城、普通人按人（只跳过「地图上的人这回合做什么」，派工作、城里的人那几样照旧）
 */
struct FRuleSkip
{
	TSet<FCivilizationHandle> Kings;
	TSet<FCityHandle> Governors;
	TSet<FPersonHandle> People;

	/**
	 * 大模型在决策点给的答案（g5）：键 = `XWRules::ModelAnswerKey`（树种类 + 身份 + 决策点）。
	 * 树跑到决策点时有答案就照答案下令（来源「大模型」），不跑决策点下面的规则；答案里一条令都没有 = 这回合这件事不做
	 */
	TMap<FString, FModelAnswer> Answers;

	/** 交战的战术意图（g6a；没有 = 照规则打） */
	TArray<FBattleIntent> BattleIntents;

	/** 精英选了「留在城里」（g6b）：派人树的各个叶子这回合不派他们出去 */
	TSet<FPersonHandle> Reserved;

	/** 这回合写进的记忆（g6c；g7 重放时照原样写回，提示词才对得上）。规则不读它 */
	TArray<TPair<FPersonHandle, FModelMemory>> MemoryWrites;

	/** 这回合开着大模型（玩家介入 A-3i）：这一轮新发生的剧情等它下回合选。「先停再补」不问时为 false，长跑不变 */
	bool bModelStories = false;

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

	/** 决策点答案的键：树种类 + 身份（王 = 文明、城主 = 城、人 = 人）+ 决策点名，例如「王#2.1/研究」 */
	template <typename THandle>
	FString ModelAnswerKey(EAITreeKind Kind, THandle Who, const FString& Decision)
	{
		return FString::Printf(TEXT("%s%s/%s"), GetAITreeKindName(Kind), *Who.ToString(), *Decision);
	}

	/** 回合开始的结尾调：开关关着什么都不做 */
	XWCORE_API void RunTurn(FXWWorld& World);
	/** 传教、出征的差事与外派工作对一遍（第一版落地 L3b-6）：敕令派的传教排上工作；工作放下了就结束差事（办没办成）；回合结束、差事推进之后调 */
	XWCORE_API void TickJobErrands(FXWWorld& World);
	/** 代批（第一版落地 L3c-7）：交给别人的那几组奏章按他的心思批，准了的以王的名义下（不花王的精力）；回合结束调 */
	XWCORE_API void TickDelegatedRescripts(FXWWorld& World);

	/**
	 * 这座城的精英（AI g6b，用户 2026-10-06 定）：城里的市民和从这座城派出去做事的人里，神性上限最高的「每城精英数」个；
	 * 不含王、城主、倒下的、失控者。同分按句柄序。每回合现算
	 */
	XWCORE_API void GetElites(const FXWWorld& World, FCityHandle City, TArray<FPersonHandle>& Out);

	/** 这个文明各城的精英合在一起（玩家介入 A-2：玩家操控的犹格文明只有精英还由大模型 / 规则行动） */
	XWCORE_API void GetElitesOfCivilization(const FXWWorld& World, FCivilizationHandle Civ, TSet<FPersonHandle>& Out);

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

	/** 精英闲着：在城里当市民、没有工作、站着、没罢工 */
	XWCORE_API bool IsEliteIdle(const FXWWorld& World, FPersonHandle Person);

	/** 这个精英这回合能选的事：每种工作最多「精英每种候选数」个具体目标（近的先），加晋升（能升才有）、留在城里 */
	XWCORE_API void ListEliteOptions(const FXWWorld& World, FPersonHandle Elite, TArray<FEliteOption>& Out);

	/** 同上，但跳过大模型已经管了的身份（名单空 = 和上面一样） */
	XWCORE_API void RunTurn(FXWWorld& World, const FRuleSkip& Skip);

	/**
	 * 交战接着推（玩家介入 A-5）：玩家（犹格文明）的人在交战里下完令，AI 的人照规则接着出手，
	 * 推到下一个玩家的人（或城）或推完为止。`XWCommand::Issue` 在玩家这边的令成功后调；规则兜底关着、或这回合的规则还没补跑时不推。
	 * 用的是空的 `FRuleSkip`：这回合大模型给的战术意图不带（照规则打）
	 */
	XWCORE_API void ContinueBattles(FXWWorld& World);

	/** 王的决定：拿局面，给出要下的指令 */
	XWCORE_API void DecideKing(const FXWWorld& World, const FCivObservation& Observation, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip = nullptr);

	/** 城主的决定：拿本城局面，给出要下的指令。Rand = 模拟随机流（开商路要不要渗透） */
	XWCORE_API void DecideGovernor(const FXWWorld& World, const FCityObservation& Observation, FRandomStream& Rand, TArray<FXWCommand>& OutOrders, const FRuleSkip* Skip = nullptr);

	/** 统计汇总成几行中文（长跑末尾、开发命令用） */
	XWCORE_API void DescribeStats(const FXWWorld& World, TArray<FString>& OutLines);
}
