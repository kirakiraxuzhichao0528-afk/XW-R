// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/Persona.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⏳ 人格对抗（L4-4，M7.7）—— ⚠️ **占位**
 * ============================================================================
 *
 * 【⚠️ 这里测的是**骨架**，不是内容】
 *
 *   ⭐ 2026-09-07 用户定：「**先做占位，目前没必要做深**」。
 *   ⚠️ 所以断言只问四件事：
 *      ① 三个数值取得到       ② 三种较量**偏向不同**
 *      ③ ⭐⭐ **判定器换得掉**  ④ 输家的理性**回了池子**（守恒不破）
 *
 * ⚠️⚠️ **没有 AI 调用方** —— ⭐ 这是登记在册的空接口，🔗 M10 接 LLM 时一起接。
 * ============================================================================
 */

namespace XWPersonaTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260907)
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 4;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 5);
		World.StartGame();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 三个数值 + 三种较量**偏向不同**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPersonaStatsTest,
	"XW.Persona.Stats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPersonaStatsTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWPersonaTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
	const FPersonHandle Who = Civ->People[0];

	const FPersonaStats Stats = XWPersona::GetStats(World, Who);

	TestTrue(TEXT("★ 理性取得到"), Stats.Reason > 0.0f);
	TestTrue(TEXT("★ 序列量级至少是 1"), Stats.RankScale >= 1.0f);

	// --- ⭐⭐ 三种较量**偏向不同** ---
	//
	//   ⚠️ 一个只有神性、没有理性的人，⭐ 在「诱惑」里应当比在「辩论」里强。
	{
		FPersonaStats Tempter;
		Tempter.Divinity = 100.0f;
		Tempter.Reason = 0.0f;
		Tempter.Faith = 0.0f;

		const float InTemptation =
			XWPersona::Score(Tempter, EPersonaContest::Temptation, World.PersonaParams);
		const float InDebate =
			XWPersona::Score(Tempter, EPersonaContest::Debate, World.PersonaParams);

		TestTrue(TEXT("★★⭐ 满身神性的人**擅长诱惑，不擅长辩论** —— "
			"⚠️ 三种较量偏向不同，⭐ 否则「三种」就只是一个名字"),
			InTemptation > InDebate);
	}

	{
		FPersonaStats Scholar;
		Scholar.Reason = 100.0f;

		TestTrue(TEXT("★★ 满脑子理性的人**擅长辩论**"),
			XWPersona::Score(Scholar, EPersonaContest::Debate, World.PersonaParams)
			> XWPersona::Score(Scholar, EPersonaContest::Domination, World.PersonaParams));
	}

	// --- ⚠️ 三项全空的人不该拿到分 ---
	{
		FPersonaStats Empty;
		TestEqual(TEXT("★ 三项全空就是 0 分"),
			XWPersona::Score(Empty, EPersonaContest::Debate, World.PersonaParams), 0.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 对抗：输家的理性**回了池子** —— ⚠️ 守恒不破
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPersonaContestTest,
	"XW.Persona.Contest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPersonaContestTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWPersonaTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	const FPersonHandle A =
		World.GetEntities().FindCivilization(Civs[0])->People[0];
	const FPersonHandle B =
		World.GetEntities().FindCivilization(Civs[1])->People[0];

	const float PoolBefore = World.GetReasonPool().GetAvailable();

	const FPersonaOutcome Out =
		XWPersona::Contest(A, B, EPersonaContest::Debate, World);

	TestTrue(TEXT("★ 这场辩论真的打起来了"), Out.bResolved);
	TestTrue(TEXT("★ 成功率在合法区间"), Out.Chance > 0.0f && Out.Chance < 1.0f);

	AddInfo(FString::Printf(TEXT("⭐ %s"), *Out.Note));

	// --- ⭐⭐ 输家掉的理性**回了犹格的池子** ---
	if (Out.ReasonLost > 0.0f)
	{
		// ⚠️⚠️ 容差要**跟着量级走**（2026-09-08）。
		//
		//   ⭐ 原来写死 1e-4。⚠️ 2026-09-08 把理性容量从 12 抬到 300 之后，
		//      池子的绝对值涨到四千多 —— ⭐⭐ float 在那个量级上的分辨率
		//      本身就大于 1e-4，⚠️ 这条断言当场变红（差 0.0005）。
		//
		//   ⚠️ 那**不是守恒破了**，是**容差没跟着量级走** ——
		//      ⭐ 改成相对容差（百万分之一），⚠️ 真漏一分钱照样抓得住。
		const float Expected = PoolBefore + Out.ReasonLost;
		TestTrue(FString::Printf(
			TEXT("★★★⭐ 输家掉的理性**回了池子**（%.4f vs %.4f）—— "
				 "⚠️ 不是凭空消失；⭐⭐ 一场辩论输了，你的一部分清醒"
				 "回到了那个正在发疯的池子里"),
			World.GetReasonPool().GetAvailable(), Expected),
			FMath::IsNearlyEqual(World.GetReasonPool().GetAvailable(), Expected,
				FMath::Max(1e-4f, FMath::Abs(Expected) * 1e-6f)));
	}

	const float Error = World.GetReasonPool().AuditConservation(
		World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

	TestTrue(FString::Printf(TEXT("★★★⭐ **理性守恒**（误差 %.6f）"), Error),
		FMath::Abs(Error) <= World.GetReasonPool().GetConservationTolerance());

	// --- ⚠️ 自己不能跟自己辩论 ---
	TestFalse(TEXT("★ 自己跟自己辩不起来"),
		XWPersona::Contest(A, A, EPersonaContest::Debate, World).bResolved);

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐⭐ **判定器换得掉** —— ⚠️ 这是这一层唯一要长久的东西
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPersonaJudgeTest,
	"XW.Persona.Judge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPersonaJudgeTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWPersonaTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	const FPersonHandle A =
		World.GetEntities().FindCivilization(Civs[0])->People[0];
	const FPersonHandle B =
		World.GetEntities().FindCivilization(Civs[1])->People[0];

	// --- ⭐⭐ 换一个"挑战者永远赢"的判定器 ---
	XWPersona::SetJudge(
		[](FPersonHandle, FPersonHandle, EPersonaContest, FXWWorld&)
		{
			FPersonaOutcome Fake;
			Fake.bResolved = true;
			Fake.bChallengerWon = true;
			Fake.Chance = 1.0f;
			Fake.Note = TEXT("⏳ 假判定器：挑战者必胜");
			return Fake;
		});

	{
		const FPersonaOutcome Out =
			XWPersona::Contest(A, B, EPersonaContest::Temptation, World);

		TestTrue(TEXT("★★★⭐ **换掉判定器，结果就换了** —— "
			"⚠️ 对抗流程一行都没动；⭐⭐ M10 接 LLM 就是换这一处"),
			Out.bChallengerWon);

		TestEqual(TEXT("★★ 用的是假判定器给的说明"),
			Out.Note, FString(TEXT("⏳ 假判定器：挑战者必胜")));

		TestTrue(TEXT("★★⭐ ⚠️ 但**后果照旧由本体结算** —— "
			"⭐ 输家还是掉了理性（判定器只负责判，不负责改世界）"),
			Out.ReasonLost > 0.0f);
	}

	// --- ⭐ 传空恢复占位判定 ---
	XWPersona::SetJudge(FPersonaJudge());

	{
		const FPersonaOutcome Out =
			XWPersona::Contest(A, B, EPersonaContest::Temptation, World);

		TestTrue(TEXT("★ 传空之后回到占位判定"),
			Out.bResolved && Out.Note.Contains(TEXT("诱惑")));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
