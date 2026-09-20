// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "World/CivilizationBirth.h"
#include "World/OuterGods.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 存档往返（MF.7 验收标准，用户 2026-09-17 批准新增）
 * ============================================================================
 *
 * 「跑 N 回合存档 → 读档再跑 M 回合」必须与「不存档直接跑 N + M 回合」**逐字节一致**。
 *
 * 只比「读回来的字段相等」不够：漏存的随机数流、AI 跨回合状态、TMap 顺序……
 * 要到后面几回合才会让两边分叉，画面上也看不出来。
 * ============================================================================
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSaveRoundTripTest,
	"XW.Save.RoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace XWSaveTest
{
	TArray<uint8> Snapshot(FXWWorld& World)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		World.SerializeState(Writer);
		return Bytes;
	}

	int32 CountCivilizations(const FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		return Civs.Num();
	}

	/** 第一处不同的字节（没有不同返回 INDEX_NONE） */
	int32 FirstDifference(const TArray<uint8>& A, const TArray<uint8>& B)
	{
		const int32 N = FMath::Min(A.Num(), B.Num());
		for (int32 i = 0; i < N; ++i)
		{
			if (A[i] != B[i]) { return i; }
		}
		return A.Num() == B.Num() ? INDEX_NONE : N;
	}
}

bool FXWSaveRoundTripTest::RunTest(const FString& Parameters)
{
	FMapGenParams Params;
	Params.Seed = 20260917;
	Params.HexWidth = 40;
	Params.HexHeight = 26;
	Params.ResolutionMultiplier = 3;
	Params.CivilizationCount = 4;

	const FMapGenerator Generator;
	FMapGenContext Context;
	Generator.Generate(Params, Context);

	// --- 真开局，并把局面推到「有文明、有城」—— 否则存的几乎是空世界 -----------------
	TUniquePtr<FXWWorld> A = MakeUnique<FXWWorld>();
	A->InitializeNewGame(Context);
	A->StartGame();

	for (int32 Turn = 0; Turn < 10; ++Turn)
	{
		A->AdvanceTurn();
	}

	// 照 XW.CivBirth.NewGame 的做法：请两位场外之神降临，各自收编无归属的人成文明
	for (int32 i = 0; i < 2; ++i)
	{
		FGodHandle Newcomer;
		A->GetGods().ForEachGod([&Newcomer](FGodHandle Handle, const FGod& God)
		{
			if (!Newcomer.IsSet() && God.Presence == EGodPresence::Beyond)
			{
				Newcomer = Handle;
			}
		});
		if (!Newcomer.IsSet())
		{
			break;
		}
		XWOuterGods::Arrive(Newcomer, *A);
		for (int32 Turn = 0; Turn < 10; ++Turn)
		{
			XWCivBirth::TickHumanEmergence(*A);
		}
		FCivBirthResult Result;
		XWCivBirth::FoundInWildland(Newcomer, *A, Result);
	}

	for (int32 Turn = 0; Turn < 30; ++Turn)
	{
		A->AdvanceTurn();
	}

	TestTrue(TEXT("前提：存档时世界里已经有文明"), XWSaveTest::CountCivilizations(*A) > 0);
	AddInfo(FString::Printf(TEXT("存档时：第 %d 回合，%d 个文明"), A->GetCurrentTurn(), XWSaveTest::CountCivilizations(*A)));

	// --- 存 → 读进一个全新的世界 ---------------------------------------------------
	const TArray<uint8> Saved = XWSaveTest::Snapshot(*A);

	TUniquePtr<FXWWorld> B = MakeUnique<FXWWorld>();
	{
		FMemoryReader Reader(Saved);
		if (!TestTrue(TEXT("读档成功"), B->SerializeState(Reader)))
		{
			return false;
		}
	}

	const TArray<uint8> Reloaded = XWSaveTest::Snapshot(*B);
	TestEqual(TEXT("读回后立刻再存：字节与原存档一致"), XWSaveTest::FirstDifference(Saved, Reloaded), (int32)INDEX_NONE);
	TestEqual(TEXT("读回后回合数一致"), B->GetCurrentTurn(), A->GetCurrentTurn());

	// --- 两边各跑 M 回合；逐回合比，第一次分叉时报出回合与所在的段 -------------------------
	const int32 M = 30;
	int32 DivergedTurn = INDEX_NONE;
	for (int32 Turn = 0; Turn < M; ++Turn)
	{
		A->AdvanceTurn();
		B->AdvanceTurn();

		TArray<TPair<FString, int64>> Sections;
		TArray<uint8> BytesA;
		{
			FMemoryWriter Writer(BytesA);
			A->SerializeState(Writer, &Sections);
		}
		const TArray<uint8> BytesB = XWSaveTest::Snapshot(*B);
		const int32 Diff = XWSaveTest::FirstDifference(BytesA, BytesB);
		if (Diff != INDEX_NONE)
		{
			FString Section = TEXT("(头部)");
			for (const TPair<FString, int64>& S : Sections)
			{
				if (S.Value <= Diff) { Section = S.Key; }
			}
			DivergedTurn = A->GetCurrentTurn();
			AddError(FString::Printf(TEXT("读档后第 %d 回合（总第 %d 回合）开始分叉：第 %d 字节，落在「%s」段（大小 %d / %d）"),
				Turn + 1, DivergedTurn, Diff, *Section, BytesA.Num(), BytesB.Num()));
			break;
		}
	}

	TestEqual(*FString::Printf(TEXT("读档后再跑 %d 回合，与不存档直接跑逐字节一致"), M), DivergedTurn, (int32)INDEX_NONE);
	AddInfo(FString::Printf(TEXT("结束时：第 %d 回合，%d 个文明"), A->GetCurrentTurn(), XWSaveTest::CountCivilizations(*A)));

	return true;
}

#endif
