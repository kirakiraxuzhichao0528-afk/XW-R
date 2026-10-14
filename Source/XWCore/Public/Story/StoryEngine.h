// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Math/RandomStream.h"
#include "Story/StoryTable.h"

class FXWWorld;
struct FWorldEvent;
struct FStoryDef;

/**
 * 碎片剧情引擎（玩家介入 A-3f1，2026-10-08 用户定；设计见 docs/基地/3-计划/玩法流程.md 第 17 章）。
 *
 * 世界在各处报触发点（`Note`），先记进「待结算」；每回合规则兜底跑完那一刻（`Resolve`）按发生的先后结算：
 * 这个触发点上还没发生过的剧情一段段试——选角（触发来的直接绑，「挑」的用剧情自己的随机流抽一个，「剧情.<Id>.<角色>」从记录里接人），
 * 角色和整段的条件都满足就发生。剧情都是唯一的：每段一局只发生一次，全世界算。
 * 谁来选：主角色是犹格文明（玩家）的等玩家选；这回合开着大模型（`FXWWorld::bModelPicksStories`）、路线有两条以上的等大模型选
 * （下回合由主角色本人答，A-3i）；其余由 AI 当场选，每次抉择选第一个能看到的选项。发生了就记一条，全留，进存档
 */

/** 一段剧情里一个角色是谁（当场快照） */
struct FStoryRoleRecord
{
	FString Role;
	FPersonHandle Person;
	FString Name;
	/** 发生时他所在的文明（「同文明换人」用） */
	FCivilizationHandle Civ;

	friend FArchive& operator<<(FArchive& Ar, FStoryRoleRecord& R)
	{
		Ar << R.Role << R.Person << R.Name << R.Civ;
		return Ar;
	}
};

/** 发生过的一段剧情 */
struct FStoryRecord
{
	FString Id;
	int32 Turn = 0;
	/** 主角色的文明（没有主角色或他没有文明时为空） */
	FCivilizationHandle Civ;
	/** 那时文明的名字（文明覆灭后也看得到；A-3f3） */
	FString CivName;
	TArray<FStoryRoleRecord> Roles;
	/** 每次抉择选的是那一页的第几个选项（从 1 数，按表里的先后） */
	TArray<int32> Choices;
	/** 摘要：`Summary`（没写用第一页的文字），发生时填好人名 */
	FString Summary;
	/** 是玩家选的（A-3f2） */
	bool bByPlayer = false;
	/** 触发的城 / 文明（A-3g；等玩家选时用它把绑定复原） */
	FCityHandle TriggerCity;
	FCivilizationHandle TriggerCiv;
	FCivilizationHandle TriggerOtherCiv;
	/** 还在等玩家选（主角色的文明由玩家操控时；A-3f2）。等的时候 `Choices` 是空的 */
	bool bAwaitingPlayer = false;
	/** 还在等大模型选（A-3i）：下回合由主角色本人答；那回合结算时还没答就替选第一项。等的时候 `Choices` 是空的 */
	bool bAwaitingModel = false;
	/** 是大模型选的（A-3i），`ModelReason` 是它给的理由 */
	bool bByModel = false;
	FString ModelReason;

	const FStoryRoleRecord* FindRole(const FString& Role) const { return Roles.FindByPredicate([&Role](const FStoryRoleRecord& R) { return R.Role == Role; }); }

	friend FArchive& operator<<(FArchive& Ar, FStoryRecord& R)
	{
		Ar << R.Id << R.Turn << R.Civ << R.CivName << R.Roles << R.Choices << R.Summary << R.bByPlayer << R.bAwaitingPlayer;
		Ar << R.TriggerCity << R.TriggerCiv << R.TriggerOtherCiv;
		Ar << R.bAwaitingModel << R.bByModel << R.ModelReason;   // A-3i（存档 76）
		return Ar;
	}
};

/** 报了还没结算的触发 */
struct FStoryPendingTrigger
{
	FString Trigger;
	FPersonHandle Subject;
	FPersonHandle Other;
	/** 有关的城 / 文明（城挨打、城易主、认识新文明；条件里的「世界.触发城」等） */
	FCityHandle City;
	FCivilizationHandle Civ;
	FCivilizationHandle OtherCiv;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FStoryPendingTrigger& P)
	{
		Ar << P.Trigger << P.Subject << P.Other << P.City << P.Civ << P.OtherCiv << P.Turn;
		return Ar;
	}
};

/** 后果「安排剧情」排下的（A-3g）：到 Turn 那回合直接试 Id 那段（不看它的触发点），不满足就作废 */
struct FStoryScheduled
{
	FString Id;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FStoryScheduled& S)
	{
		Ar << S.Id << S.Turn;
		return Ar;
	}
};

/** 一个文明认识了哪些文明（「认识新文明」比较用） */
struct FStoryAcquaintance
{
	FCivilizationHandle Civ;
	TArray<FCivilizationHandle> Known;

	friend FArchive& operator<<(FArchive& Ar, FStoryAcquaintance& A)
	{
		Ar << A.Civ << A.Known;
		return Ar;
	}
};

/** 世界里剧情的状态（进存档） */
struct FStoryState
{
	/** 剧情自己的随机流（「挑」抽人）：从地图种子来，不动世界的随机流 */
	FRandomStream Stream;
	TArray<FStoryRecord> Records;
	TArray<FStoryPendingTrigger> Pending;
	TArray<FStoryScheduled> Scheduled;
	/** 按文明句柄序 */
	TArray<FStoryAcquaintance> Acquaintances;

	/** Id → 记录下标（不进存档，读档后重建） */
	TMap<FString, int32> RecordIndex;

	void RebuildIndex();
	const FStoryRecord* Find(const FString& Id) const { const int32* I = RecordIndex.Find(Id); return I ? &Records[*I] : nullptr; }

	friend XWCORE_API FArchive& operator<<(FArchive& Ar, FStoryState& State);
};

/** 玩家提交的选择路径过不过得了（`剧情选择` 指令） */
enum class EStoryChoiceResult : uint8
{
	Ok = 0,
	/** 没有这段剧情，或它没发生 */
	NoStory,
	/** 这段不在等玩家选（选过了，或不是玩家的） */
	NotAwaiting,
	/** 这段是别的文明的 */
	NotYourStory,
	/** 选择路径走不通：选了看不到的选项、少了一次抉择或多了 */
	BadPath,
	Num
};

XWCORE_API const TCHAR* GetStoryChoiceResultName(EStoryChoiceResult Result);

/** 一段剧情从头走到尾的一条路线（A-3i：给大模型的候选） */
struct FStoryRoute
{
	/** 每次抉择选那一页的第几个选项（从 1 数） */
	TArray<int32> Path;
	/** 选项原文（人名照现在的填），用「 → 」连 */
	FString Text;
};

struct FRuleSkip;

namespace XWStoryEngine
{
	/** 新开一局：清空，随机流按地图种子定 */
	XWCORE_API void Reset(FXWWorld& World, int32 Seed);

	/** 报一次世界触发点（只记下，等 `Resolve`） */
	XWCORE_API void Note(FXWWorld& World, const FString& Trigger, FPersonHandle Subject, FPersonHandle Other = FPersonHandle(), FCityHandle City = FCityHandle(),
		FCivilizationHandle Civ = FCivilizationHandle(), FCivilizationHandle OtherCiv = FCivilizationHandle());

	/** 世界事件来了：倒下 / 打倒敌人、被救起、晋升、通关神迹、城挨打（每城每回合一次）、编年史.<种类>、城易主（订阅 `XWEvents`，由它记事件时转来，解耦 J2） */
	XWCORE_API void OnEvent(FXWWorld& World, const FWorldEvent& Event);

	/**
	 * 结算：先看各文明有没有新认识的文明（报「认识新文明」），bTurnStart 时先试「回合开始」上的剧情，再按先后结算攒下的触发。
	 * 每回合规则兜底跑完那一刻调；开发命令手动报触发后也调（不带回合开始）
	 */
	XWCORE_API void Resolve(FXWWorld& World, bool bTurnStart);

	/** 记录里的角色绑回去（表现层播「待玩家选」的剧情用；人不在了的角色不绑，文字里显示「？」） */
	XWCORE_API FStoryBinding MakeBinding(const FXWWorld& World, const FStoryRecord& Record);

	/** 这个文明在等玩家选的剧情（按发生的先后） */
	XWCORE_API void GetAwaiting(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FStoryRecord*>& Out);

	/** 玩家的选择路径（每次抉择选了那一页的第几个选项，从 1 数）检查 / 生效（后果到 A-3g） */
	XWCORE_API EStoryChoiceResult CheckChoice(const FXWWorld& World, FCivilizationHandle Civ, const FString& Id, const TArray<int32>& Path);
	XWCORE_API EStoryChoiceResult Choose(FXWWorld& World, FCivilizationHandle Civ, const FString& Id, const TArray<int32>& Path);

	/** 回合推进时还在等玩家选的：替玩家选第一项（同 AI 的走法，A-3f2 用户定甲） */
	XWCORE_API void AutoChooseAwaiting(FXWWorld& World);

	/**
	 * 沿跳页列出这段剧情能走的路线（A-3i）：每次抉择只看现在能看到的选项，按表里的先后深搜，最多 Max 条。
	 * 没有抉择的剧情返回一条空路线
	 */
	XWCORE_API void ListRoutes(const FXWWorld& World, const FStoryDef& Story, const FStoryBinding& Binding, int32 Max, TArray<FStoryRoute>& Out);

	/** 这个文明在等大模型选的剧情（按发生的先后；A-3i） */
	XWCORE_API void GetAwaitingModel(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FStoryRecord*>& Out);

	/**
	 * 大模型答回来的剧情选择（`FRuleSkip::Answers` 里 `bStory` 的）生效（A-3i）：补跑规则时、结算新剧情之前调。
	 * 路线走不通（局面变了）就替选第一项；记录标「大模型选的」、存理由
	 */
	XWCORE_API void ApplyModelAnswers(FXWWorld& World, const FRuleSkip& Skip);

	/** 这段选了什么，换回选项原文（人名照现在的填），用「 → 」连；没有抉择返回空（日志「剧情」页签用，A-3f3） */
	XWCORE_API FString DescribeChoices(const FXWWorld& World, const FStoryRecord& Record);

	/** 发生过的这段（没发生过 nullptr） */
	XWCORE_API const FStoryRecord* FindRecord(const FXWWorld& World, const FString& Id);

	/** 最近几条记录写成人话（`XW.Story.Log`） */
	XWCORE_API void DescribeRecords(const FXWWorld& World, int32 Count, TArray<FString>& OutLines);
}
