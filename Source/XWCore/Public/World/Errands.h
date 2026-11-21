// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "Entity/EntityHandles.h"
#include "World/Holdings.h"
#include "World/Network.h"

class FXWWorld;

/** 差事的数值（`Params.csv` 的 Errands 段；第一版落地 L1b，2026-10-24 用户定，全部占位） */
struct FErrandParams
{
	/** 一个人四维（种类表 Attributes 那几项的平均）等于这个数时，独自去刚好用默认期限办完；约等于凡人四维的平均 */
	float ReferencePower = 22.0f;
	/** 队长以外的人，每人按自己四维的这么多算进小队的力量 */
	float MemberShare = 0.5f;
	/** 暗中的差事每回合败露的基础几率（百分数） */
	float ExposureBase = 5.0f;
	/** 每多一个知情的队员，败露几率 ×（1 + 这个数） */
	float ExposurePerMember = 0.5f;
	/** 败露满这么多次就失败 */
	int32 ExposureLimit = 3;
	/** 剩下的期限占总期限至少这么多，评价才加这一档 */
	float EvalTurnsLeftShare = 0.3f;
	/** 拨动命运（第一版落地 L5f）：下一次判定往好的一边推一档——进度 × 它一回合；这一回合不判败露 */
	float NudgeProgress = 1.5f;
	/** 差事：每过这么多进度进下一个子目标（规划网）（第一版落地 L9c-E1 从代码挪来） */
	float StageProgress = 25.0f;
};

/** 差事的状态 */
enum class EErrandStatus : uint8
{
	Active = 0,
	Succeeded,
	Failed,
	Abandoned,
	Num
};

XWCORE_API const TCHAR* GetErrandStatusId(EErrandStatus Status);

/** 评价：普通、中等、上等、完美（神谕卡 5f-2；没办成的没有评价） */
enum class EErrandGrade : uint8
{
	Common = 0,
	Medium,
	High,
	Perfect,
	Num
};

XWCORE_API const TCHAR* GetErrandGradeId(EErrandGrade Grade);

/** 一种差事（`ErrandKinds.csv` 一行）：各种差事共用一套流程，只是参数不同 */
struct FErrandKindDef
{
	FName Id;
	FString DisplayName;
	/** 暗中（密谕、神谕）：每回合判一次败露 */
	bool bSecret = false;
	/** 默认期限（回合） */
	int32 DefaultTurns = 6;
	/** 进度看哪几项四维（取平均） */
	TArray<EAttribute> Attributes;
	/** 保密度 0~100：败露几率 × (1 − 保密度 / 100) */
	float Secrecy = 0.0f;
	/** 奖池标签：办成后从奖池里抽带这些标签之一的条目（`C0-12`） */
	TArray<FName> RewardTags;
	/** 要走路的（传教、出征，第一版落地 L3b-6）：规则兜底按外派工作带着走，进度不自己涨，办没办成由使用方 `Finish` */
	bool bWalks = false;
	/** 占人手（历练，2026-10-26 用户定：人不能分身）：在办的人不耕地、不当专家，开始时从地块和专家位上撤下来 */
	bool bOccupies = false;
	/** 一直做的（L9c 派遣树：耕地、专家岗、驻守、自动探索）：没有期限、不涨进度、不算在忙，换岗、撤回或派了别的事就结束 */
	bool bOngoing = false;
};

/** 一桩差事。小队成员同时记在关系网络里（差事是一个组织，人对它有「差事成员」「差事队长」，`C0-13`） */
struct FErrand
{
	int32 Id = INDEX_NONE;
	FName Kind;
	/** 谁下的令（王、神、自己）：关系网络的点 */
	FNetNode Issuer;
	/** 办成后的奖励进谁的持有（默认下令那国的国库） */
	FHolder Beneficiary;
	FPersonHandle Leader;
	TArray<FPersonHandle> Members;
	/** 目标（人、城、文明、组织……） */
	FNetNode Target;
	int32 TargetTile = INDEX_NONE;
	/** 要达成什么（各使用方自己定义的 Id） */
	FName Goal;
	/** 关系网络里代表这桩差事的组织 */
	FNetNode Organization;
	/** 授权：交给队长的钱与神性（记成国库到队长个人持有的一笔，办完剩下的退回） */
	float GrantGold = 0.0f;
	float GrantDivinity = 0.0f;
	int32 StartTurn = 0;
	int32 Deadline = 0;
	float Progress = 0.0f;
	int32 Exposures = 0;
	/** 阶段（每过 25 进度一阶，发一次上报事件） */
	int32 Stage = 0;
	/** 线索（使用方加的 Id） */
	TArray<FName> Clues;
	EErrandStatus Status = EErrandStatus::Active;
	EErrandGrade Grade = EErrandGrade::Common;
	int32 EndTurn = 0;
	/** 办成后抽到的奖池条目 */
	TArray<FName> Rewards;
	/** 规划网（第一版落地 L8b-3，`ErrandPlans.json`）：走到哪个子目标、这个子目标挑的做法（空 = 等承办人挑）、这个子目标试过败露了的做法 */
	FName PlanNode;
	FName PlanMethod;
	TArray<FName> PlanTried;
	/** 出自哪卷案（内容审核第 2 批）：禀报归回那一卷；INDEX_NONE = 平常下的 */
	int32 Case = INDEX_NONE;
	/** 从哪座城出发（搬家写，城市面板「今年迁出」读；第 94 问甲，存档 205）；别的差事空 */
	FCityHandle FromCity;
	/** 经手人（第 188 问甲，存档 208）：机构主事或被指派的人照职守派的、城主经手的改良；王亲自下的空。编年史「某某奉命」、年报「机构办了什么」读 */
	FPersonHandle Delegate;

	friend FArchive& operator<<(FArchive& Ar, FErrand& E)
	{
		uint8 Status = (uint8)E.Status, Grade = (uint8)E.Grade;
		Ar << E.Id << E.Kind << E.Issuer << E.Beneficiary << E.Leader << E.Members;
		Ar << E.Target << E.TargetTile << E.Goal << E.Organization;
		Ar << E.GrantGold << E.GrantDivinity << E.StartTurn << E.Deadline << E.Progress << E.Exposures << E.Stage << E.Clues;
		Ar << Status << Grade << E.EndTurn << E.Rewards;
		Ar << E.PlanNode << E.PlanMethod << E.PlanTried;   // 第一版落地 L8b-3（同 164）
		Ar << E.Case;   // 存档 201（内容审核第 2 批）
		Ar << E.FromCity;   // 存档 205（第 94 问甲：搬家记出发的城）
		Ar << E.Delegate;   // 存档 208（第 188 问甲：经手人）
		E.Status = (EErrandStatus)Status;
		E.Grade = (EErrandGrade)Grade;
		return Ar;
	}
};

/** 派一桩差事要的东西 */
struct FErrandOrder
{
	FName Kind;
	FNetNode Issuer;
	FHolder Beneficiary;
	FPersonHandle Leader;
	TArray<FPersonHandle> Members;
	FNetNode Target;
	int32 TargetTile = INDEX_NONE;
	FName Goal;
	/** 0 = 用种类的默认期限 */
	int32 Turns = 0;
	/** 授权从哪个持有者出（一般是国库） */
	FHolder GrantFrom;
	float GrantGold = 0.0f;
	float GrantDivinity = 0.0f;
	/** 出自哪卷案（内容审核第 2 批） */
	int32 Case = INDEX_NONE;
	/** 从哪座城出发（搬家） */
	FCityHandle FromCity;
	/** 经手人（第 188 问甲）；空时取队长这一趟外派记的经手人（`FPersonJob::Delegate`） */
	FPersonHandle Delegate;
};

/** 奖池的一行（`RewardPools.csv`）：带哪些标签、给什么、四档评价各自的权重。Item 不空的是道具类（安抚物、装备、研究，第一版落地 L5b），由使用方自己发 */
struct FRewardPoolRow
{
	FName Id;
	TArray<FName> Tags;
	EYieldType Yield = EYieldType::Gold;
	float Amount = 0.0f;
	FName Item;
	float Weights[(int32)EErrandGrade::Num] = {};
	/** 构筑图纸给哪一品级（`Grade` 列：D / C / B / A / S；Item 是 Blueprint 才要写，2.0 落地 B2-8） */
	FName Grade;
};

/** 外派的人身上挂的工作（AI 第 d 步；2.0 落地 B8c 起是差事账的一段「走路的记账」`FXWErrands::Walks`，进存档——工作决定下一步做什么，读档后接着跑要一样） */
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
	/** 经手人（第 188 问甲，存档 208）：这一趟是机构主事、被指派的人或城主经手派的；这一趟先后挂的差事都记他 */
	FPersonHandle Delegate;

	friend FArchive& operator<<(FArchive& Ar, FPersonJob& Job)
	{
		uint8 Kind = (uint8)Job.Kind;
		Ar << Kind;
		Job.Kind = (EPersonJobKind)Kind;
		Ar << Job.Home << Job.TargetTile << Job.TargetCity << Job.Id << Job.SinceTurn;
		Ar << Job.Misses;   // 2026-10-04（AI d7）—— 65 → 66
		Ar << Job.Delegate;   // 存档 208（第 188 问甲）
		return Ar;
	}
};

/** 全部差事（进存档）。结束的留着，记录办过什么 */
struct FXWErrands
{
	TArray<FErrand> List;
	int32 NextId = 0;
	/** 命运被拨过、还没判的差事（拨动命运，L5f；下一次判定用掉） */
	TArray<int32> Nudged;
	/** 走路的记账（2.0 落地 B8c，原 `FXWWorld::PersonJobs`）：外派的人一人一条——去哪、从哪座城出、哪一队、几回合；
	 *  一趟外派先后挂的几桩差事（在路上、正式那一桩）都跟着这一条走，规则兜底每回合对一遍（`XWRules::TickJobErrands`） */
	TMap<FPersonHandle, FPersonJob> Walks;
};

/**
 * 差事（第一版落地 L1b，骨架「差事」）：一个承办人或一支小队、一个目标、授权、期限、公开还是暗中；
 * 每回合往前推一截（进度、败露），到期或办成时结算（评价、按标签抽奖），每一步发世界事件给奏章读。
 * 敕令（差遣、密谕、对外）、神谕、探索、战斗的小队都用这一套（L3b 起接上）。
 */
namespace XWErrands
{
	XWCORE_API const FErrandKindDef* FindKind(FName Id);

	/** 派出去：建组织、记小队、转授权、发「差事开始」。失败返回 INDEX_NONE，OutWhy 写原因 */
	XWCORE_API int32 Start(FXWWorld& World, const FErrandOrder& Order, FString* OutWhy = nullptr);
	XWCORE_API const FErrand* Find(const FXWWorld& World, int32 Id);
	/** 这个人在不在办一桩还没结束的差事（队长或队员）：办着的不能再派，规则兜底也不调走他。城里的岗位（耕地、楼里工作）不算，派别的事时自动放下（一人一事，2.0 落地 B5-5） */
	XWCORE_API bool IsBusy(const FXWWorld& World, FPersonHandle Person);
	/** 这个人在办一桩「占人手」的差事（历练）：不耕地、不当专家 */
	XWCORE_API bool IsOccupied(const FXWWorld& World, FPersonHandle Person);
	/** 在办「占人手」差事的所有人（城的自动派工跳过他们） */
	XWCORE_API void GetOccupied(const FXWWorld& World, TSet<FPersonHandle>& Out);

	/** 使用方推进度（种类以外的来源：一场仗打赢、找到线索……）；到 100 当场办成 */
	XWCORE_API void AddProgress(FXWWorld& World, int32 Id, float Delta);
	/** 记一条抽到的奖励（道具类由使用方发，L5d 探索） */
	XWCORE_API void AddReward(FXWWorld& World, int32 Id, FName Reward);
	/** 改期限（探索按剩下的章数定，敕令派的差事接到探索点时改，L5d） */
	XWCORE_API void SetDeadline(FXWWorld& World, int32 Id, int32 Deadline);
	/** 放弃：剩下的授权退回 */
	XWCORE_API void Abandon(FXWWorld& World, int32 Id);
	/** 使用方结束（要走路的差事办没办成由使用方判，L3b-6）：bSucceeded 照常定评价、抽奖；否则算失败 */
	XWCORE_API void Finish(FXWWorld& World, int32 Id, bool bSucceeded);
	/** 换队长（队长倒下时由序列最高的队员接，第一版落地 L7b）：新队长要是队员，原来的队长留在队里；进度不变 */
	XWCORE_API void SetLeader(FXWWorld& World, int32 Id, FPersonHandle NewLeader);
	/** 记一次败露（刺杀失手，L7b）：结束时按败露结算（密谕泄露） */
	XWCORE_API void Expose(FXWWorld& World, int32 Id);
	/** 收一个队员（剧情里讨价还价答应「带上恋人」，用户 2026-10-26 定）：差事还在办、他手上没别的差事才收。返回收了没有 */
	XWCORE_API bool AddMember(FXWWorld& World, int32 Id, FPersonHandle Person);
	/** 这个人正在办的那桩差事（队长或队员；没有返回空） */
	XWCORE_API const FErrand* FindActiveOf(const FXWWorld& World, FPersonHandle Person);
	/** 他手上这件事的经手人（第 188 问甲）：在办那桩差事记的，没有就取这一趟外派记的；王亲自下的返回空 */
	XWCORE_API FPersonHandle GetDelegateOf(const FXWWorld& World, FPersonHandle Person);
	/** 他手上在办几件差事（带队或随行、还开着的；界面「在办差事 N 件」，C3 第 4 步，只读） */
	XWCORE_API int32 CountActiveOf(const FXWWorld& World, FPersonHandle Person);
	/** 他承办或协办的在办差事，期限近的在前（C3 第 12 步人物面板「今年」） */
	XWCORE_API void GetActiveOf(const FXWWorld& World, FPersonHandle Person, TArray<const FErrand*>& Out);
	/** 他手上一直做的那一桩（耕地、专家岗、驻守、自动探索；L9c 派遣树）；FindActiveOf 不认这几种 */
	XWCORE_API const FErrand* FindOngoingOf(const FXWWorld& World, FPersonHandle Person);
	/** 规划网（L8b-3）：这桩差事在等承办人挑做法 */
	XWCORE_API bool NeedsMethod(const FXWWorld& World, int32 Id);
	/** 挑做法：这个子目标里有、没败露过、金币够（队长的个人持有，授权就记在那里）；成了扣钱返回 true */
	XWCORE_API bool CanUseMethod(const FXWWorld& World, int32 Id, FName Method);
	XWCORE_API bool SetMethod(FXWWorld& World, int32 Id, FName Method);

	/** 每回合（各文明结算那一段）：进度、败露、到期 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 这一回合小队每回合的进度（不含使用方加的） */
	XWCORE_API float GetProgressPerTurn(const FXWWorld& World, const FErrand& Errand);
	/** 这一回合暗中差事的败露几率（百分数） */
	XWCORE_API float GetExposureChance(const FXWWorld& World, const FErrand& Errand);

	/**
	 * 拨动命运（第一版落地 L5f）：这一桩的下一次判定往好的一边推一档——自己涨进度的这一回合进度 × `NudgeProgress`、
	 * 暗中的这一回合不判败露（差事每回合推进时用掉）
	 */
	/** 有没有能拨的判定（还在办、自己涨进度或暗中或探索） */
	XWCORE_API bool CanNudge(const FXWWorld& World, int32 Id);
	XWCORE_API void Nudge(FXWWorld& World, int32 Id);
	XWCORE_API bool IsNudged(const FXWWorld& World, int32 Id);

	XWCORE_API void Serialize(FArchive& Ar, FXWErrands& Errands);


	/** 队长退回授权时扣下几成（私吞，第一版落地 L4-4）：由上交那边登记（`XWRevenue` 按贪率），没登记 = 0 */
	using FSkimRate = float (*)(const FXWWorld& World, FPersonHandle Leader);
	XWCORE_API void SetSkimRate(FSkimRate Rate);
}
