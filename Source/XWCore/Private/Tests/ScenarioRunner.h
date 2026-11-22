// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景测试与沙盘共用的一局（`FRun`）和步骤函数的声明：只给 Private/Tests 下的场景测试几个文件用。
// 步骤按种类分在 ScenarioSteps*.cpp，建局与共用的小函数在 ScenarioRunner.cpp，总分派 RunStep 与测试本身在 ScenarioTests.cpp。

#pragma once

#include "CoreMinimal.h"
#include "World/XWWorld.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "World/Modifiers.h"

class FJsonObject;
struct FXWCommand;
struct FObservedUnavailable;
struct FWorldEvent;

namespace XWScenario
{
	struct FRun
	{
		FXWWorld World;
		TMap<FString, FPersonHandle> People;   // 场景里的 Id → 人
		TMap<FString, FCityHandle> Cities;     // 场景里的城名 → 城
		TArray<FCivilizationHandle> CivList;   // 文明序号 → 文明
		TMap<FString, FItemHandle> Maps;       // 场景里的图名 → 秘藏神启（ER-6-11g pre-2；L5d 起指向落叶之地）
		TMap<FString, int32> Sites;            // 场景里的名字 → 探索点 Id（第一版落地 L5d）
		TMap<FString, FItemHandle> Items;      // 场景里的东西名 → 道具（ER-6-11g pre-3）
		TArray<FString> Errors;
		FString Name;
		FRunReport LastCast;   // 上一次 Cast 的执行报告
		XWCombat::FActReport LastAct;   // 上一次 Attack（出手）的报告
		TMap<FString, float> Marks;     // Mark 记下的神性

		void Fail(int32 Step, const FString& Why) { Errors.Add(FString::Printf(TEXT("'%s' step %d: %s"), *Name, Step + 1, *Why)); }

		FPersonHandle Get(const FString& Id) const { const FPersonHandle* H = People.Find(Id); return H ? *H : FPersonHandle(); }
		FPerson* Person(const FString& Id) { return World.GetEntities().FindPerson(Get(Id)); }
		FString NameOf(FPersonHandle H) const
		{
			for (const TPair<FString, FPersonHandle>& P : People) { if (P.Value == H) { return P.Key; } }
			return TEXT("?");
		}
	};

	/** 点亮一颗星连同它没点亮的前置（开局 CivSetup 的 Unlock 与步骤 Light 共用） */
	void ScenarioLightStar(FXWWorld& World, FCivilization& Civ, FName Id);
	/** 这座城成长所需食物（含教义 · 新生，与世界结算同一条路：GetFoodRequiredForNextPop + 效果骨架 GrowthFoodPct） */
	float FoodToGrow(FRun& Run, FCityHandle CityHandle);
	/** 城的几项数（ER-6-11f b2）：与世界结算走同一个函数 */
	const TArray<const TCHAR*>& CityStatNames();
	/** 人的几项数（ER-6-11f b3，Mark 时都记下）：Preach 布道 / Resist 对外神的抵御 / Divinity / MissionTurns 传教回合 / LoyaltyTarget 对本国君主的忠诚目标（5c） */
	const TArray<const TCHAR*>& PersonStatNames();
	float PersonStat(FRun& Run, FPersonHandle H, const FString& Stat);
	float CityStat(FRun& Run, FCityHandle City, const FString& Stat);
	bool FindAttackResult(const FString& Text, EAttackResult& Out);
	bool FindFallenResult(const FString& Text, EFallenActionResult& Out);
	/** [列, 行] → 格号 */
	int32 TileAt(FRun& Run, const FJsonObject& S, const TCHAR* Field);
	/** 城里第一格能放楼的空地（本城领土按格号、不是城心、没有楼和神迹、是陆地不是山、没排着在建的）；没有返回 INDEX_NONE（2.0 落地 B5） */
	int32 FreeBuildingTile(FRun& Run, FCityHandle CityHandle);
	/** 场景摆楼（不查放置规则）：这条线已有就原地换成这一级；没有就放在 At（INDEX_NONE = 自己挑一格空地）。王座不占格（首都就有） */
	bool PutBuilding(FRun& Run, FCityHandle City, FName Id, int32 At);
	/** 场景直接给城挂的加成条目（骨架-领地 5-0 起，`CityModifier` 步骤）：一个场景一份，开场清空 */
	TArray<TPair<FCityHandle, TArray<FModifierEntry>>>& ScenarioModifiers();
	/** 造世界：生成一张小图、按场景的文明数与人数生成人，然后整张图铺成同一层的草原平地，再把人摆好 */
	bool Build(FRun& Run, const FJsonObject& Json);
	int32 TileOf(FRun& Run, const FString& Id);
	/**
	 * 能做的事 / 做不了的事（观察层 b2、b3 共用）：
	 *   Action = 动词中文名，可带 ActionTile / ActionTarget / ActionId；Has（默认 true）= 想要在 / 不在候选里
	 *   Unavailable = 动词中文名；Has（默认 true）；Code = 想要的原因代码
	 */
	void CheckObservedActions(FRun& Run, int32 Index, const FJsonObject& S, const FString& Who, const TArray<FXWCommand>& Actions, const TArray<FObservedUnavailable>& Unavailable);
	/**
	 * 最近发生的事（观察层 b5，三种局面共用）：Event = 种类中文名（大事写编年史的种类名）；EventOther = 对方的名字；EventWho = 主角是场景里的哪个人；Has（默认 true）
	 */
	void CheckObservedEvents(FRun& Run, int32 Index, const FJsonObject& S, const FString& Who, const TArray<FWorldEvent>& Events);
	/** 沙盘的「打印读数」（数值统一调 T2）：标出哪个沙盘、第几步、第几年，再打一份与长跑同格式的 [XW.Econ] */
	void Report(FRun& Run, int32 Index);

	// 步骤：按种类各一个，RunStep 依次问，认领了返回 true
	bool RunCommandStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunDiploStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunDiploActionStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunDiploCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunGearStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunLedgerStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunCampStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunOracleStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunExploreStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunDivinityStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunRevenueStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunDisasterStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunRomanceStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunWarfareStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunPactStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunCourtStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunCourtDayStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunAbilityStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunStoryStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunCombatActionStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunWorldEditStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunTurnActionStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunStateCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunCityCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);
	bool RunCombatCheckStep(FRun& Run, int32 Index, const FJsonObject& S, const FString& Do, const FString& Check, const FString& Who);

	/** 跑场景的一步：按 Do / Check 分派给各类步骤，都不认领就报「不认识的步骤」 */
	void RunStep(FRun& Run, int32 Index, const FJsonObject& S);
}
