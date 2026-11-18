// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * 一个人的经历账本（玩家介入 A-3e，2026-10-08 用户定）。
 *
 * 世界在各个时刻按 `Content/XW/Data/Experiences.csv` 给人记经历（`XWExperience`）。短时间内反复发生的同一种事并成一段：
 * 离这种经历的最后一段不超过「合并回合」、而且（要看对方的）对方相同，就并进那一段（次数 +1、结束回合改成这回合），否则新开一段。
 * 每种经历的总次数、总段数永久累计；段每人每种最多 `Experience.MaxSegmentsPerKind` 段，满了丢最旧的，第一段永远留。
 * 规则不读它；剧情的条件读（`他.经历.倒下过 >= 2`）；规则 AI 的考量输入 `Exp.<Id>` 读「近 GoalExpYears 年里有没有过」（个人目标，第 112 问甲第 3 条）。
 */
struct FExperienceSegment
{
	/** 经历种类（`Experiences.csv` 的 Id） */
	FName Kind;
	int32 FirstTurn = 0;
	int32 LastTurn = 0;
	/** 这一段里发生了几次 */
	int32 Count = 0;
	/** 第一次时的对方 / 城 / 文明 */
	FPersonHandle Other;
	FCityHandle City;
	FCivilizationHandle Civ;

	friend FArchive& operator<<(FArchive& Ar, FExperienceSegment& S)
	{
		Ar << S.Kind << S.FirstTurn << S.LastTurn << S.Count << S.Other << S.City << S.Civ;
		return Ar;
	}
};

/** 一种经历的永久累计（段丢了也不减） */
struct FExperienceTotal
{
	FName Kind;
	int32 Count = 0;
	int32 Segments = 0;

	friend FArchive& operator<<(FArchive& Ar, FExperienceTotal& T)
	{
		Ar << T.Kind << T.Count << T.Segments;
		return Ar;
	}
};

/** 一生记录里的一句话（原角色档案的一条，2.0 落地 B3-11 并进经历账本）：经历的新一段、`DossierEvents.csv` 列的世界事件都写一句 */
struct FDossierEntry
{
	int32 Turn = 0;
	FName Kind;
	FString Text;
	float Importance = 0.0f;
	friend FArchive& operator<<(FArchive& Ar, FDossierEntry& E) { Ar << E.Turn << E.Kind << E.Text << E.Importance; return Ar; }
};

/** 一个人的一生记录（2.0 落地 B3-11：经历的段与次数 + 原角色档案的句子，一份） */
struct FExperienceLog
{
	/** 按第一次记的先后 */
	TArray<FExperienceTotal> Totals;
	/** 按开段的先后 */
	TArray<FExperienceSegment> Segments;
	/** 一句句的大事（原角色档案；满了丢 重要 × 最近 最低的，`Dossier.MaxEntries`） */
	TArray<FDossierEntry> Notes;

	const FExperienceTotal* FindTotal(FName Kind) const { return Totals.FindByPredicate([Kind](const FExperienceTotal& T) { return T.Kind == Kind; }); }
	int32 GetCount(FName Kind) const { const FExperienceTotal* T = FindTotal(Kind); return T ? T->Count : 0; }
	int32 GetSegmentCount(FName Kind) const { const FExperienceTotal* T = FindTotal(Kind); return T ? T->Segments : 0; }
	/** 这种经历第一段 / 最后一段；没有返回 nullptr */
	const FExperienceSegment* FindFirst(FName Kind) const { return Segments.FindByPredicate([Kind](const FExperienceSegment& S) { return S.Kind == Kind; }); }
	const FExperienceSegment* FindLast(FName Kind) const
	{
		for (int32 I = Segments.Num() - 1; I >= 0; --I) { if (Segments[I].Kind == Kind) { return &Segments[I]; } }
		return nullptr;
	}

	friend FArchive& operator<<(FArchive& Ar, FExperienceLog& Log)
	{
		Ar << Log.Totals << Log.Segments << Log.Notes;   // Notes：2.0 落地 B3-11（存档 180）
		return Ar;
	}
};

/** 一位故人（2.0 落地 B3-12，世界构造第七节「死人」）：重要的人死后，名字、死时的序列与国、生死的回合和一生记录永久留在世界里 */
struct FDeceasedRecord
{
	FString Name;
	uint8 Rank = 0;
	FCivilizationHandle Civ;
	int32 BornTurn = 0;
	int32 DiedTurn = 0;
	FName Cause;
	FExperienceLog Life;
	/** 追授的爵（1 男 ~ 5 公；0 = 没有）、赐过葬没有（内容审核第 1 批） */
	uint8 PosthumousRank = 0;
	bool bFuneral = false;

	friend FArchive& operator<<(FArchive& Ar, FDeceasedRecord& R)
	{
		Ar << R.Name << R.Rank << R.Civ << R.BornTurn << R.DiedTurn << R.Cause << R.Life;
		Ar << R.PosthumousRank << R.bFuneral;   // 内容审核第 1 批
		return Ar;
	}
};
