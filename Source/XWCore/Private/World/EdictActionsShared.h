// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 敕令检查与执行的几份 .cpp（EdictActions.cpp 入口与共用小工具、EdictDuties.cpp 许诺与职守、EdictChecks.cpp 对象检查、
// EdictInstant.cpp 立刻结算与差事、EdictSchemes.cpp 年号与谋划）共用的声明。Edicts.cpp 不 include 它。

#include "CoreMinimal.h"
#include "World/Edicts.h"
#include "World/EdictsShared.h"
#include "World/CityPlans.h"
#include "World/Holdings.h"
#include "World/WorldEvents.h"

class FXWWorld;
struct FPerson;
struct FDeceasedRecord;

namespace XWEdicts
{
namespace Shared
{
	// --- 共用小工具（EdictActions.cpp） ---
	FCommandResult Fail(const TCHAR* Code, const TCHAR* Key);
	FCommandResult FailText(const TCHAR* Code, const FString& Text);
	int32 TurnsPerYear(const FXWWorld& World);
	const FPerson* OwnPerson(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H);
	int32 CountFavorites(const FXWWorld& World, FPersonHandle King);
	void Officials(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Except, TArray<FPersonHandle>& Out);
	void AddFrom(FXWWorld& World, const TArray<FPersonHandle>& From, FName Kind, FPersonHandle To, float Delta, FName Reason);
	void Note(FXWWorld& World, EWorldEventKind Kind, FCivilizationHandle Civ, FName Id, FPersonHandle Person, FPersonHandle Other = FPersonHandle(),
		FCivilizationHandle OtherCiv = FCivilizationHandle(), FCityHandle City = FCityHandle(), int32 Count = 0, float Amount = 0.0f, FName Detail = NAME_None);
	FCityHandle ExileCity(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Who, FPersonHandle Partner);
	bool IsPairEdict(FName Id);
	void NoteDone(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C, int32 Count);

	// --- 许诺与职守（EdictDuties.cpp） ---
	/** 优先晋升的点名：关系网络标签（王 → 人） */
	inline const FName PromoteFirstKind(TEXT("PromoteFirst"));
	void BreakPromise(FXWWorld& World, const FEdictPromise& Promise, FName Reason);
	void BreakSpares(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Subject);
	void KeepPromise(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);
	FCityPlanItem PlanItemOf(const FXWCommand& C);
	FHolder PayerOf(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& C);
	FCommandResult CheckAssignDuty(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& C);
	/** 和对象无关的那几关：临世里、次数、解锁、冷却、金币（CheckCommon 的一段；谕令单「都不行」时先看是不是卡在这里） */
	FCommandResult CheckGlobal(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C);
	/** 指派专人能派的几件职守（表序） */
	TConstArrayView<FName> GetDutyKinds();
	FName EdictOfGoal(FName Goal);
	const FDeceasedRecord* OwnDeceased(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H);
	bool IsOwnPrisoner(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H);
	FName ProposeEvaluation(const FXWWorld& World, FPersonHandle Person);
	bool PromoteOneGrade(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person);
	void OnPolicyEvent(FXWWorld& World, const FWorldEvent& Event);

	// --- 对象检查（EdictChecks.cpp） ---
	FCommandResult CheckTarget(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C);
	FCommandResult CheckTeam(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& C);

	// --- 立刻结算与差事（EdictInstant.cpp） ---
	void ExecuteInstant(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C);
	int32 StartErrand(FXWWorld& World, const FEdictDef& Def, const FXWCommand& C);
	void OnErrandEnded(FXWWorld& World, const FWorldEvent& Event);

	// --- 年号与谋划（EdictSchemes.cpp） ---
	struct FSchemeGoalDef
	{
		FName Id;
		/** Civ 或 Person */
		FName Target;
		float Years = 5.0f;
		float Legitimacy = 2.0f;
		FString DisplayName;
	};
	const TArray<FName>& ReignNames();
	const FSchemeGoalDef* FindGoal(FName Id);
	int32 CountCities(const FXWWorld& World, FCivilizationHandle Civ);
	int32 JudgeScheme(const FXWWorld& World, const FScheme& S, bool bDeadline);
	void EndScheme(FXWWorld& World, FScheme& S, ESchemeStatus Status);
}
}
