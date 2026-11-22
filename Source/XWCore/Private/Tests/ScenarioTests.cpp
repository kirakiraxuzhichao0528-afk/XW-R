// Copyright Epic Games, Inc. All Rights Reserved.
//
// 场景测试（ER-6-11d d2，用户 2026-09-29 定甲）：`Content/XW/Data/Scenarios/*.json`，一个文件一个场景。
// 一小块铺平的地图 + 写死的人 + 一串动作与检查，对不上就报是哪个场景的第几步。加场景不用重新编译。
// 格式见规格 12「场景测试」。
//
// 这个文件：测试入口 XW.Core.Scenarios、沙盘命令 XW.Sandbox.Run、步骤总分派 RunStep、场景直接挂的加成；
// 一局（FRun）与各类步骤见 Tests/ScenarioRunner.h。

#include "Tests/ScenarioRunner.h"
#include "Misc/AutomationTest.h"
#include "World/Modifiers.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Core/XWData.h"
#include "World/XWWorld.h"
#include "Core/XWParams.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Core/XWLog.h"

namespace XWScenario
{
	/** 场景直接给城挂的加成条目（骨架-领地 5-0 起，`CityModifier` 步骤）：一个场景一份，开场清空 */
	TArray<TPair<FCityHandle, TArray<FModifierEntry>>>& ScenarioModifiers() { static TArray<TPair<FCityHandle, TArray<FModifierEntry>>> M; return M; }

	void ProvideScenarioModifiers(const FXWWorld&, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		if (Target.Scope != EModifierScope::City) { return; }
		for (const TPair<FCityHandle, TArray<FModifierEntry>>& M : ScenarioModifiers())
		{
			if (M.Key != Target.City) { continue; }
			for (const FModifierEntry& E : M.Value)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				FModifierHit H;
				H.SourceKind = TEXT("Scenario");
				H.SourceId = TEXT("Scenario");
				H.Entry = E;
				Out.Add(MoveTemp(H));
			}
		}
	}
	FXWModifierProviderRegistrar GScenarioModifierProvider(&ProvideScenarioModifiers);

	void RunStep(FRun& Run, int32 Index, const FJsonObject& S)
	{
		FString Do, Check;
		S.TryGetStringField(TEXT("Do"), Do);
		S.TryGetStringField(TEXT("Check"), Check);
		const FString Who = S.HasField(TEXT("Who")) ? S.GetStringField(TEXT("Who")) : FString();
		if (!Who.IsEmpty() && !Run.Get(Who).IsSet()) { Run.Fail(Index, FString::Printf(TEXT("no person named '%s'"), *Who)); return; }
		if (RunDiploStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCommandStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunGearStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunLedgerStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCourtStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunRevenueStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunDivinityStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunOracleStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCampStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunExploreStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunDisasterStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunRomanceStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunPactStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunWarfareStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunAbilityStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCourtDayStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunStoryStep(Run, Index, S, Do, Check, Who)) { return; }

		if (RunCombatActionStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunWorldEditStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunTurnActionStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunStateCheckStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCityCheckStep(Run, Index, S, Do, Check, Who)) { return; }
		if (RunCombatCheckStep(Run, Index, S, Do, Check, Who)) { return; }
		Run.Fail(Index, TEXT("unknown step (bad Do / Check?)"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreScenariosTest,
	"XW.Core.Scenarios",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreScenariosTest::RunTest(const FString& Parameters)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(XWData::GetDataDir() / TEXT("Scenarios") / TEXT("*.json")), true, false);
	Files.Sort();
	TestTrue(TEXT("at least one scenario file (Content/XW/Data/Scenarios/*.json)"), Files.Num() > 0);

	int32 Steps = 0;
	for (const FString& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		TArray<FString> LoadErrors;
		if (!XWData::LoadJson(TEXT("Scenarios") / File, Json, LoadErrors))
		{
			for (const FString& E : LoadErrors) { AddError(E); }
			continue;
		}

		XWScenario::FRun Run;
		Run.Name = Json->HasField(TEXT("Name")) ? Json->GetStringField(TEXT("Name")) : File;
		if (XWScenario::Build(Run, *Json))
		{
			const TArray<TSharedPtr<FJsonValue>>* StepsJson = nullptr;
			if (Json->TryGetArrayField(TEXT("Steps"), StepsJson))
			{
				for (int32 I = 0; I < StepsJson->Num(); ++I)
				{
					XWScenario::RunStep(Run, I, *(*StepsJson)[I]->AsObject());
					++Steps;
				}
			}
		}
		for (const FString& E : Run.Errors) { AddError(E); }
		AddInfo(FString::Printf(TEXT("[XW.Scenario] %s: %s"), *Run.Name, Run.Errors.Num() == 0 ? TEXT("passed") : TEXT("failed")));
	}
	AddInfo(FString::Printf(TEXT("[XW.Scenario] %d files, %d steps"), Files.Num(), Steps));
	return true;
}

namespace
{
	/**
	 * XW.Sandbox.Run <沙盘名>（数值统一调 T2，2026-11-12 用户定）：单独跑 `Content/XW/Data/Sandbox/<名>.json` 一份。
	 * 格式同场景测试，多一项 "Params"：{"System.Field": 值}，只在这一份里盖掉 Params.csv 的数，跑完恢复，不改表。
	 * 不进 XW.Core.Scenarios、不算测试；检查对不上照样报（[XW.Sandbox] 警告）。不带参数列出全部沙盘。
	 */
	void RunSandbox(const TArray<FString>& Args)
	{
		const FString Dir = XWData::GetDataDir() / TEXT("Sandbox");
		if (Args.Num() == 0)
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.json")), true, false);
			Files.Sort();
			UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] Usage: XW.Sandbox.Run <name>; %d sandboxes in %s"), Files.Num(), *Dir);
			for (const FString& F : Files) { UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox]   %s"), *FPaths::GetBaseFilename(F)); }
			return;
		}
		FString File = Args[0];
		if (!File.EndsWith(TEXT(".json"))) { File += TEXT(".json"); }
		TSharedPtr<FJsonObject> Json;
		TArray<FString> LoadErrors;
		if (!XWData::LoadJson(TEXT("Sandbox") / File, Json, LoadErrors))
		{
			for (const FString& E : LoadErrors) { UE_LOG(LogXWCore, Error, TEXT("[XW.Sandbox] %s"), *E); }
			return;
		}

		// 盖数：世界构造时从表里拷参数，所以要在建 FRun 之前
		TMap<FString, FString> Overrides;
		const TSharedPtr<FJsonObject>* ParamsJson = nullptr;
		if (Json->TryGetObjectField(TEXT("Params"), ParamsJson))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*ParamsJson)->Values)
			{
				FString Value;
				if (P.Value->Type == EJson::Number)
				{
					const double N = P.Value->AsNumber();
					Value = N == FMath::RoundToDouble(N) ? FString::Printf(TEXT("%lld"), (int64)N) : FString::SanitizeFloat(N);
				}
				else { Value = P.Value->AsString(); }
				Overrides.Add(P.Key, Value);
			}
		}
		if (Overrides.Num() > 0)
		{
			TArray<FString> ParamErrors;
			XWParams::ReloadWithOverrides(Overrides, ParamErrors);
			for (const FString& E : ParamErrors) { UE_LOG(LogXWCore, Error, TEXT("[XW.Sandbox] %s"), *E); }
			if (ParamErrors.Num() > 0)
			{
				TArray<FString> Ignore;
				XWParams::ReloadWithOverrides(TMap<FString, FString>(), Ignore);
				return;
			}
			for (const TPair<FString, FString>& O : Overrides) { UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] param %s = %s"), *O.Key, *O.Value); }
		}

		{
			const double Start = FPlatformTime::Seconds();
			XWScenario::FRun Run;
			Run.Name = FPaths::GetBaseFilename(File);
			UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] '%s' start"), *Run.Name);
			int32 Steps = 0;
			if (XWScenario::Build(Run, *Json))
			{
				const TArray<TSharedPtr<FJsonValue>>* StepsJson = nullptr;
				if (Json->TryGetArrayField(TEXT("Steps"), StepsJson))
				{
					for (int32 I = 0; I < StepsJson->Num(); ++I) { XWScenario::RunStep(Run, I, *(*StepsJson)[I]->AsObject()); ++Steps; }
				}
			}
			for (const FString& E : Run.Errors) { UE_LOG(LogXWCore, Warning, TEXT("[XW.Sandbox] %s"), *E); }
			UE_LOG(LogXWCore, Display, TEXT("[XW.Sandbox] '%s' done: %d steps, turn %d, %d failed checks, %.1f s"),
				*Run.Name, Steps, Run.World.GetCurrentTurn(), Run.Errors.Num(), FPlatformTime::Seconds() - Start);
		}

		if (Overrides.Num() > 0)
		{
			TArray<FString> Ignore;
			XWParams::ReloadWithOverrides(TMap<FString, FString>(), Ignore);   // 回到表里的数
		}
	}

	FAutoConsoleCommand GXWSandboxRun(
		TEXT("XW.Sandbox.Run"),
		TEXT("Runs one sandbox Content/XW/Data/Sandbox/<name>.json (scenario format plus \"Params\": {\"System.Field\": value} overrides; Report step and EndTurn ReportEvery print [XW.Econ]). Not a test. Usage: XW.Sandbox.Run [name]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RunSandbox));
}
