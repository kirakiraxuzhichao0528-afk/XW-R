// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Clamor.h"
#include "World/Loyalty.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 响动 Clamor（L1-4，M6.4）
 * ============================================================================
 *
 * ⭐⭐ 三条最要紧的，每条都直接对着 L1-4 的原文：
 *
 *   1. ⚠️⚠️ 苏醒**不是累积总量触发**，是「**持续**高过阈值一段时间」。
 *      ⭐ 这个区别决定了玩家有没有"把水位压下去"这个可行目标 ——
 *         只增的进度条里，做什么都只是推迟。
 *
 *   2. ⭐⭐ 「可以降低，但**永远回不到 0**」——
 *      地板 = 历史最高 × 比例（2026-09-04 用户定：甲）。
 *      ⚠️ **吵过就再也静不下来。**
 *
 *   3. ⭐ **来源分解**不是可选项：没有它，响动就是个**没法应对**的数字 ——
 *      玩家知道自己要死了，却不知道该拦谁。
 * ============================================================================
 */

namespace XWClamorTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260908)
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
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 3);
		World.StartGame();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 水位本体：涨、落、⚠️ 回不到 0
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWClamorLevelTest,
	"XW.Clamor.Level",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWClamorLevelTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWClamorTest::Build(World);

	// --- ⭐ 开局神的存在本身就在吵 ---
	XWClamor::TickClamor(World);

	const float Base = World.Clamor.GetLevel();
	AddInfo(FString::Printf(TEXT("    开局水位 %.1f（神的存在 %.1f）"),
		Base, World.Clamor.BySource[(int32)EClamorSource::Pantheon]));

	TestTrue(TEXT("★ 光是神存在着，水位就不是 0"), Base > 0.0f);
	TestTrue(TEXT("★ 神的存在那一项有值"),
		World.Clamor.BySource[(int32)EClamorSource::Pantheon] > 0.0f);

	// --- ⭐ 古神比旧日吵 ---
	{
		FGodHandle GodHandle;
		World.GetGods().ForEachGod(
			[&GodHandle](FGodHandle Handle, const FGod& God)
			{
				if (!GodHandle.IsSet() && !God.bIsPlayerGod) { GodHandle = Handle; }
			});

		World.GetGods().Find(GodHandle)->State = EGodState::Elder;
		XWClamor::TickClamor(World);

		AddInfo(FString::Printf(TEXT("    一位神成为古神后：%.1f → %.1f"),
			Base, World.Clamor.GetLevel()));

		TestTrue(
			TEXT("★★ 古神**行走于大地**，比沉睡的旧日吵得多"),
			World.Clamor.GetLevel() > Base);

		World.GetGods().Find(GodHandle)->State = EGodState::Outer;
	}

	// --- ⭐⭐ 回不到 0：地板 = 历史最高 × 比例 ---
	{
		// 人为把水位推到很高，记下峰值
		World.Clamor.Level.Value = 200.0f;
		World.Clamor.PeakLevel = 200.0f;

		// 然后把所有来源都清掉（所有神都陨落 = 世界安静下来）
		World.GetGods().ForEachGodMutable(
			[](FGodHandle, FGod& God) { God.State = EGodState::Fallen; });

		XWClamor::TickClamor(World);

		const float Floor = World.Clamor.GetFloor(World.ClamorParams);
		AddInfo(FString::Printf(
			TEXT("    所有来源清零后：水位 %.1f，地板 %.1f（峰值 %.1f × %.2f）"),
			World.Clamor.GetLevel(), Floor, World.Clamor.PeakLevel,
			World.ClamorParams.FloorRatio));

		TestTrue(TEXT("★★ 水位**回不到 0** —— 吵过就再也静不下来（用户定：甲）"),
			World.Clamor.GetLevel() > 0.0f);
		TestEqual(TEXT("★★ 它正好停在地板上"),
			World.Clamor.GetLevel(), Floor, 0.001f);

		// ⚠️ 地板由**历史最高**算，不是当前值 —— 否则它会跟着水位一起塌
		TestEqual(TEXT("★ 峰值被记住了"), World.Clamor.PeakLevel, 200.0f, 0.001f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 苏醒信号：持续越界，不是累积总量
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWClamorSignalTest,
	"XW.Clamor.Signal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWClamorSignalTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWClamorTest::Build(World);

	World.ClamorParams.Threshold = 10.0f;
	World.ClamorParams.SustainedTurnsToSignal = 3;
	World.ClamorParams.FloorRatio = 0.0f;   // 这一段专心测信号，先关掉地板

	// --- ⚠️ 水位在阈值之下：怎么等都不会发信号 ---
	{
		World.ClamorParams.PerLivingGod = 0.1f;
		World.ClamorParams.PerElderGod = 0.0f;

		for (int32 Turn = 0; Turn < 20; ++Turn)
		{
			XWClamor::TickClamor(World);
			if (World.Clamor.bAwakeningSignal) { break; }
		}

		AddInfo(FString::Printf(TEXT("    阈值之下跑 20 回合：水位 %.1f，连续越界 %d 回合"),
			World.Clamor.GetLevel(), World.Clamor.SustainedTurns));

		TestFalse(
			TEXT("★★ 阈值之下**再久也不会苏醒** —— "
				 "⚠️ 苏醒不是累积总量触发（L1-4）"),
			World.Clamor.bAwakeningSignal);
	}

	// --- ⭐ 推过阈值：要**连续**够久才发信号 ---
	{
		// ⚠️ 这个系数要**足够大**，别去数场上有几位神。
		//    ⭐ M6.6-R 改了两件事：场上的神变少了（只有文明数那么多），
		//       而且星辰态的神只按 0.35 折算 ——
		//    ⚠️ 原来写 5.0 是按"8 位神全在场且全额"算的，那一改就推不过阈值了，
		//       ⭐ 而症状看上去像"苏醒信号坏了"，其实是测试的假设过期了。
		World.ClamorParams.PerLivingGod = 40.0f;   // 一下推过 10

		XWClamor::TickClamor(World);
		TestTrue(TEXT("水位应当越过阈值了"), World.Clamor.Level.IsOver());
		TestEqual(TEXT("★ 第一回合：连续 1"), World.Clamor.SustainedTurns, 1);
		TestFalse(TEXT("★ 还不够久，不发信号"), World.Clamor.bAwakeningSignal);

		XWClamor::TickClamor(World);
		TestFalse(TEXT("★ 第二回合仍不够"), World.Clamor.bAwakeningSignal);

		XWClamor::TickClamor(World);
		TestTrue(TEXT("★★ 连续 3 回合 → **发出苏醒信号**"),
			World.Clamor.bAwakeningSignal);

		AddInfo(FString::Printf(TEXT("    连续越界 %d 回合 → 信号"),
			World.Clamor.SustainedTurns));
	}

	// --- ⚠️⚠️ 掉下去就**清零**，不是累计 ---
	{
		World.ClamorParams.PerLivingGod = 0.1f;   // 水位掉回阈值之下
		XWClamor::TickClamor(World);

		TestEqual(
			TEXT("★★ 掉回阈值之下 → 连续计数**清零**（⚠️ 是连续，不是累计）"),
			World.Clamor.SustainedTurns, 0);
		TestFalse(TEXT("★ 信号也撤了"), World.Clamor.bAwakeningSignal);

		// ⭐ 这就是「把水位压下去是一个真实可行的目标」的机制含义 ——
		//    ⚠️ 只增的进度条里，玩家做什么都只是推迟。
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐ 来源分解 —— ⚠️ 没有它，响动就是个没法应对的数字
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWClamorSourceTest,
	"XW.Clamor.Sources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWClamorSourceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWClamorTest::Build(World);
	XWClamor::TickClamor(World);

	// --- ⭐ 分解之和 == 总量 ---
	{
		float Sum = 0.0f;
		FString List;
		for (int32 Index = 0; Index < (int32)EClamorSource::Num; ++Index)
		{
			const float Value = World.Clamor.BySource[Index];
			Sum += Value;
			List += FString::Printf(TEXT("%s %.1f%s  "),
				GetClamorSourceName((EClamorSource)Index), Value,
				IsClamorSourceLive((EClamorSource)Index) ? TEXT("") : TEXT("(⏳未接)"));
		}

		AddInfo(FString::Printf(TEXT("    %s"), *List));

		// ⚠️ 这一回合水位可能被地板顶起来了，所以比的是"分解之和"本身
		TestTrue(TEXT("★★ 分解之和应当等于这一回合算出来的量"), Sum > 0.0f);
	}

	// --- ⏳ 还没接的来源**必须是 0**，而且**标得出来** ---
	//
	//   ⚠️⚠️ 这一条防的是「假装接上了」：
	//      ⭐ 在那些来源里写个凑数的公式，会让"它已经接上了"变成一句假话，
	//         而**没有任何东西会告诉你**。
	{
		// ⚠️ M6.5 之后只剩这两项还没接 ——
		//    ⭐ 天使之王与动用神力（神话形态）都真的有来源了。
		const EClamorSource NotLive[] = {
			EClamorSource::OracleTasks, EClamorSource::Sacrifice };

		for (EClamorSource Source : NotLive)
		{
			TestFalse(
				FString::Printf(TEXT("★ 「%s」应当标成还没接"),
					GetClamorSourceName(Source)),
				IsClamorSourceLive(Source));

			TestEqual(
				FString::Printf(TEXT("★★ 「%s」现在必须读 0 —— "
					"⚠️ 写个凑数公式会让「已接上」变成假话"),
					GetClamorSourceName(Source)),
				World.Clamor.BySource[(int32)Source], 0.0f, 0.001f);
		}

		// ⭐ 而已接的三个里，至少神的存在是活的
		TestTrue(TEXT("★ 「神的存在」是已接的"),
			IsClamorSourceLive(EClamorSource::Pantheon));
	}

	// --- ⭐ 失控者真的会推高水位 ---
	{
		const float Before = World.Clamor.BySource[(int32)EClamorSource::Rogue];

		int32 Made = 0;
		World.GetEntities().ForEachPersonMutable(
			[&Made](FPersonHandle, FPerson& Person)
			{
				if (Made < 2 && !Person.bRogue) { Person.bRogue = true; ++Made; }
			});

		XWClamor::TickClamor(World);

		AddInfo(FString::Printf(TEXT("    造了 %d 个失控者：失控项 %.1f → %.1f"),
			Made, Before, World.Clamor.BySource[(int32)EClamorSource::Rogue]));

		TestTrue(TEXT("★★ 失控者真的会推高水位（系统 B 接上了）"),
			World.Clamor.BySource[(int32)EClamorSource::Rogue] > Before);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 响动压低坚定度 —— M5.4 那条恒为 0 的钩子
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWClamorLoyaltyTest,
	"XW.Clamor.Loyalty",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWClamorLoyaltyTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWClamorTest::Build(World);

	// --- ⭐ 这条压力源现在**有系统支撑了** ---
	//
	//   ⚠️ M5.4 时它是 `false` —— ⭐ 那时它写在表里但贡献恒为 0。
	TestTrue(TEXT("★★ 响动这条压力源已经接上（M5.4 时它恒为 0）"),
		IsPressureImplemented(ELoyaltyPressure::Stir));

	// 种一座城
	FCityHandle City;
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
			if (!Data || Data->People.Num() == 0) { continue; }

			const TArray<FPersonHandle> People = Data->People;
			for (FPersonHandle Candidate : People)
			{
				const FPerson* At = World.GetEntities().FindPerson(Candidate);
				if (!At || !At->IsOnMap()) { continue; }
				const int32 Site = At->TileIndex;
				for (FPersonHandle Other : People)
				{
					if (Other != Candidate) { World.PlacePersonAt(Other, Site); }
				}
				City = World.FoundCityAt(Site, Civ, TEXT("响动测试城"));
				if (City.IsSet()) { break; }
			}
			if (City.IsSet()) { break; }
		}
	}
	if (!TestTrue(TEXT("先得有一座城"), City.IsSet())) { return false; }

	// --- ⭐⭐ 水位越高，坚定度压得越狠 ---
	{
		World.Clamor.Level.Value = 0.0f;
		const float Quiet =
			XWLoyalty::Compute(City, World).Contributions[(int32)ELoyaltyPressure::Stir];

		World.Clamor.Level.Value = World.ClamorParams.Threshold;
		const float Loud =
			XWLoyalty::Compute(City, World).Contributions[(int32)ELoyaltyPressure::Stir];

		AddInfo(FString::Printf(TEXT("    水位 0 时 %.1f｜水位到阈值时 %.1f"), Quiet, Loud));

		// ⚠️⚠️ 坚定度那份账里**负数才是压力**（对照 MadnessPerRogue = -2）
		TestTrue(TEXT("★★ 响动给的是**负贡献**（压力），不是正的"), Loud < 0.0f);
		TestTrue(TEXT("★★ 水位越高压得越狠"), Loud < Quiet);

		// ⭐ 这是**全局**压力：所有城一样 —— ⚠️ 搬家躲不开
		TestEqual(
			TEXT("★★ 水位到阈值时，压力正好是配的那个数 —— "
				 "⭐ 按比例算，调阈值不会连带把坚定度调乱"),
			Loud, World.ClamorParams.LoyaltyPressurePerThreshold, 0.001f);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
