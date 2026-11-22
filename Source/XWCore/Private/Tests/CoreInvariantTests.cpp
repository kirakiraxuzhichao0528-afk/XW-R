// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTemplate.h"
#include "MapGen/MapGenerator.h"
#include "World/Combat.h"
#include "Movement/MovementRules.h"
#include "World/EffectExecutor.h"
#include "Entity/GodTypes.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "Entity/CivilizationTypes.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⭐⭐ 新测试系统（2026-09-19 用户批准）
 * ============================================================================
 *
 * 【⚠️⚠️ 为什么旧的 225 项会变成负担】
 *
 *   ⭐ 它们断言的是**内容数值**：「草原产 3 食物」「准神要 2 位」。
 *   ⚠️ 一重构内容全变，测试就整片变红 ——
 *      ⭐⭐ 而红的原因不是代码错了，是**测试在测一个已经不存在的约定**。
 *      ⚠️ 于是每次改设计都要先花半天把测试改回绿，改测试的过程里
 *         真正的回归就藏进去了。
 *
 * 【⭐ 新系统换个立足点：不测内容，测不变量】
 *
 *   ```
 *   ① 不变量   守恒、边界 —— ⭐ 容量从 2800 改成 5000 也照样成立
 *   ② 确定性   同种子两遍必须一样 —— ⭐ 所有其他测试的地基
 *   ③ 分布     ⚠️ 这一类**确实认数值**，但它认的是**设计参数本身**，
 *              ⭐ 参数改了就改期望值，一行的事
 *   ```
 *
 *   ⚠️ 用户 2026-09-19 砍掉了原方案里的第 ④ 类（黄金快照）：
 *      「那些数据我都不要了，因为也要重构」。
 *
 * 【⚠️ 命名】新系统一律 `XW.Core.*` —— ⭐ 与旧的 `XW.*` 分开，
 *    ⚠️ 旧的那批还没删，且**其中一批现在必然是红的**（它们测的是旧理性模型）。
 * ============================================================================
 */

namespace XWCoreInvariantTest
{
	static void BuildWorld(FXWWorld& World, int32 Seed)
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

	/** ⭐ 一局的关键读数 —— 确定性测试拿它做比对 */
	struct FSnapshot
	{
		int32 People = 0;
		int32 Cities = 0;
		double TotalCapacity = 0.0;
		double TotalDivinity = 0.0;
		double PoolAvailable = 0.0;

		bool operator==(const FSnapshot& Other) const
		{
			return People == Other.People
				&& Cities == Other.Cities
				&& FMath::IsNearlyEqual(TotalCapacity, Other.TotalCapacity, 0.001)
				&& FMath::IsNearlyEqual(TotalDivinity, Other.TotalDivinity, 0.001)
				&& FMath::IsNearlyEqual(PoolAvailable, Other.PoolAvailable, 0.001);
		}

		FString ToString() const
		{
			return FString::Printf(
				TEXT("people %d | cities %d | capacity total %.3f | divinity total %.3f | pool %.3f"),
				People, Cities, TotalCapacity, TotalDivinity, PoolAvailable);
		}
	};

	static FSnapshot Capture(const FXWWorld& World)
	{
		FSnapshot Snap;
		Snap.Cities = World.GetCities().Num();
		Snap.PoolAvailable = World.GetReasonPool().GetAvailable();

		World.GetEntities().ForEachPerson(
			[&Snap](FPersonHandle, const FPerson& Person)
			{
				++Snap.People;
				Snap.TotalCapacity += Person.ReasonCapacity;
				Snap.TotalDivinity += Person.GetHeldDivinity();
			});

		return Snap;
	}
}


// ---------------------------------------------------------------------------
// ① 不变量 —— 理性守恒
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 2026-09-19 语义反转后，守恒是**一条式子**：
 *
 * ```
 * 犹格池减少量 = 所有活人的理性容量之和
 * ```
 *
 * ⚠️ 旧模型是"当前持有 + 已绑定"两项相加，⭐ 而「已绑定」那一项漏算过好几次
 *    （它不在个人手里，容易被忘掉）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreReasonConservationTest,
	"XW.Core.ReasonConservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreReasonConservationTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCoreInvariantTest::BuildWorld(World, 20260919);

	// ⚠️⚠️ **防空转**：一个建失败的世界里一个人都没有，
	//    ⭐ 上面每一条断言都会**轻松通过** —— ⚠️ 那比没有测试更坏。
	{
		const XWCoreInvariantTest::FSnapshot Snap = XWCoreInvariantTest::Capture(World);
		TestTrue(FString::Printf(TEXT("the world has people (got: %s)"),
			*Snap.ToString()), Snap.People > 0);
		TestTrue(TEXT("total reason capacity of the living is positive"), Snap.TotalCapacity > 0.0);
	}

	// ⚠️ 开局就要成立 —— ⭐ 不然后面每一回合的误差都说不清是谁引进来的
	{
		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetGods(), &World.Items);

		TestTrue(FString::Printf(TEXT("reason conserved at start (error %.4f)"), Error),
			Error < 0.01f);
	}

	// ⭐ 跑一段 —— ⚠️ 出生、死亡、承载神性、听神谕都会动这本账
	constexpr int32 Turns = 120;
	for (int32 Turn = 0; Turn < Turns; ++Turn)
	{
		World.AdvanceTurn();
	}

	{
		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetGods(), &World.Items);

		// ⚠️ 阈值放在 0.5：⭐ 上百回合的浮点累加会有零头，
		//    ⚠️⚠️ 但**真正的漏账是几十上百的量级**（历史上那次是 0 → 50），
		//       所以这个阈值抓得住它。
		TestTrue(FString::Printf(
			TEXT("reason conserved after %d turns (error %.4f)"), Turns, Error),
			Error < 0.5f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ① 不变量 —— 没有人装得比盒子还多
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 新模型的核心边界：**神性装不进盒子就该失控，不该硬塞进去**。
 *
 * ⚠️ 失控者例外 —— ⭐ 他不再是容器，身上那份正在往外泄。
 * ⚠️ 听过神谕的人也可能超载（盒子被削掉一截）—— ⭐ 那是设计，
 *    所以这里**只查没失控、且没被削过的人**做不到就报。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreDivinityWithinCapacityTest,
	"XW.Core.DivinityWithinCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreDivinityWithinCapacityTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCoreInvariantTest::BuildWorld(World, 20260919);

	// 2.0 落地 B0-1 起一回合一年：原来 120 回合（一年 12 回合 = 10 年），照同样的年数走 10 回合；走 120 年人都老死了
	constexpr int32 CapTurns = 10;
	for (int32 Turn = 0; Turn < CapTurns; ++Turn)
	{
		World.AdvanceTurn();
	}

	// ⚠️⚠️ **防空转**：一个建失败的世界里一个人都没有，
	//    ⭐ 上面每一条断言都会**轻松通过** —— ⚠️ 那比没有测试更坏。
	{
		const XWCoreInvariantTest::FSnapshot Snap = XWCoreInvariantTest::Capture(World);
		TestTrue(FString::Printf(TEXT("the world has people (got: %s)"),
			*Snap.ToString()), Snap.People > 0);
		TestTrue(TEXT("total reason capacity of the living is positive"), Snap.TotalCapacity > 0.0);
	}


	int32 Violations = 0;
	FString FirstWho;

	// --- ⭐⭐ 观测层：**防止这条测试变成空转**（2026-09-19 阶段 1 加）---
	//
	//   ⚠️⚠️ 判据这一轮**改严了**（凡人的上限从「容量 2800」变成「阶梯 100」），
	//      ⭐ 而它照样绿 —— ⚠️ 那有两种可能，必须分得清：
	//
	//      ```
	//      真的没人超      ⭐ 好
	//      根本没人持有神性  ⚠️⚠️ **空转** —— 比没有测试更坏
	//      ```
	//
	//   ⭐ 所以把「有多少人身上有神性」「最高载荷率是多少」**打印出来**。
	//   ⚠️ 这是**观测，不是断言** —— 数值怎么调都不会让它变红，
	//      ⭐ 但一旦哪天读数变成「0 人持有神性」，看日志的人**当场就能看见**。
	int32 Holders = 0;
	float MaxHeld = 0.0f;

	World.GetEntities().ForEachPerson(
		[&Violations, &FirstWho, &Holders, &MaxHeld]
		(FPersonHandle, const FPerson& Person)
		{
			if (Person.GetHeldDivinity() > 0.0f)
			{
				++Holders;
				MaxHeld = FMath::Max(MaxHeld, Person.GetHeldDivinity());
			}

			// ⚠️⚠️ **2026-09-19 阶段 1 改**：上限不再只是 `ReasonCapacity`，
			//    ⭐ 而是**阶梯与容量取小**（`GetDivinityCeiling()`）——
			//       「不晋升神性也没法再持有」（用户定）。
			//
			//    ⭐⭐ 这一改让这条测试**严格变紧**：
			//       ⚠️ 一个容量 2800 的凡人，旧判据允许他装到 2800，
			//          新判据只允许 100 —— 多出来的那一截该溢出去，不该留在他身上。
			// 准神例外（C0-03 用户 11-11 改：准神身上有特质，神性就是本国国库，不受理性容量限制）
			if (Person.Rank == ESequenceRank::QuasiGod) { return; }
			const float Ceiling = Person.GetDivinityCeiling();

			// ⚠️ 留一点浮点余量
			if (Person.GetHeldDivinity() > Ceiling + 0.01f)
			{
				++Violations;
				if (FirstWho.IsEmpty())
				{
					FirstWho = FString::Printf(
						TEXT("%s (%s) divinity %.2f / ceiling %.2f (step %.0f, capacity %.2f)"),
						*Person.Name, GetSequenceRankName(Person.Rank),
						Person.GetHeldDivinity(), Ceiling,
						GetCondenseCeiling(Person.Rank), Person.ReasonCapacity);
				}
			}
		});

	// ⭐ 观测：⚠️ 读数变成「0 人持有神性」就说明这条测试在空转
	AddInfo(FString::Printf(
		TEXT("[observe] after 10 turns: %d people hold divinity, max %.2f"),
		Holders, MaxHeld));

	TestEqual(FString::Printf(
		TEXT("people hold no more than the ceiling (%d over, first: %s)"),
		Violations, FirstWho.IsEmpty() ? TEXT("none") : *FirstWho),
		Violations, 0);

	return true;
}


// ---------------------------------------------------------------------------
// ② 确定性 —— 同种子两遍必须一样
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 这条是**所有其他测试的地基**。
 *
 * ⚠️⚠️ 不确定的话，任何一条红了都说不清是"代码错了"还是"这次运气不同" ——
 *    ⭐ 而那种情况下，测试套件整体失去意义。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreDeterminismTest,
	"XW.Core.Determinism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreDeterminismTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 20260919;
	constexpr int32 Turns = 60;

	auto RunOnce = [&]() -> XWCoreInvariantTest::FSnapshot
	{
		FXWWorld World;
		XWCoreInvariantTest::BuildWorld(World, Seed);
		for (int32 Turn = 0; Turn < Turns; ++Turn)
		{
			World.AdvanceTurn();
		}
		return XWCoreInvariantTest::Capture(World);
	};

	const XWCoreInvariantTest::FSnapshot A = RunOnce();
	const XWCoreInvariantTest::FSnapshot B = RunOnce();

	// ⚠️ 防空转 —— ⭐ 两个空快照也是“一致”的
	TestTrue(FString::Printf(TEXT("snapshot is not empty (%s)"), *A.ToString()),
		A.People > 0 && A.TotalCapacity > 0.0);

	TestTrue(FString::Printf(TEXT("two runs with the same seed give the same readout\n  first: %s\n  second: %s"),
		*A.ToString(), *B.ToString()), A == B);

	return true;
}


// ---------------------------------------------------------------------------
// ②b 存档往返 —— 真开局（远古收尾盘点 V1 · V2；2026-10-02 用户批准新增）
// ---------------------------------------------------------------------------
/**
 * 真开局（`InitializeNewGame`，与 `XW.Sim.Run` 同一条路）跑 60 回合 → 存成字节 → 读进一个全新的世界：
 *   ① 新世界再存一次，字节必须完全一样；
 *   ② 新旧两个世界各接着跑 30 回合，快照（人 / 城 / 失控 / 容量 / 神性 / 池余 / 文明数）必须一样；
 *   ③ 两边理性守恒误差 < 0.5（阈值同 `XW.Core.ReasonConservation`）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreSaveRoundTripTest,
	"XW.Core.SaveRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreSaveRoundTripTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 20260920;
	constexpr int32 TurnsBefore = 60;
	constexpr int32 TurnsAfter = 30;

	FMapGenParams Params;
	Params.Seed = Seed;
	Params.HexWidth = 60;
	Params.HexHeight = 40;
	FMapGenContext Context;
	{
		const FMapGenerator Generator;
		Generator.Generate(Params, Context);
	}

	TUniquePtr<FXWWorld> A = MakeUnique<FXWWorld>();
	A->InitializeNewGame(Context);
	A->StartGame();
	for (int32 Turn = 0; Turn < TurnsBefore; ++Turn) { A->AdvanceTurn(); }

	// 防空转：真开局 60 回合应该已经有人
	TestTrue(TEXT("people exist after 60 turns from a real start"), A->GetEntities().GetPersonCount() > 0);

	TArray<uint8> Saved;
	{
		FMemoryWriter Writer(Saved);
		TestTrue(TEXT("save succeeds"), A->SerializeState(Writer));
	}

	TUniquePtr<FXWWorld> B = MakeUnique<FXWWorld>();
	{
		FMemoryReader Reader(Saved);
		const bool bLoaded = B->SerializeState(Reader);
		TestTrue(TEXT("load into a fresh world succeeds"), bLoaded && !Reader.IsError());
		TestEqual(TEXT("load consumes every byte"), Reader.Tell(), (int64)Saved.Num());
		if (!bLoaded) { return true; }
	}

	// ① 再存一次，字节一致；不一致就报出第一处不同落在哪一段
	{
		TArray<uint8> Again;
		TArray<TPair<FString, int64>> Sections;
		FMemoryWriter Writer(Again);
		B->SerializeState(Writer, &Sections);
		int64 FirstDiff = -1;
		const int64 Common = FMath::Min(Saved.Num(), Again.Num());
		for (int64 I = 0; I < Common; ++I) { if (Saved[I] != Again[I]) { FirstDiff = I; break; } }
		if (FirstDiff < 0 && Saved.Num() != Again.Num()) { FirstDiff = Common; }
		FString Where = TEXT("—");
		for (const TPair<FString, int64>& S : Sections) { if (FirstDiff >= 0 && S.Value <= FirstDiff) { Where = S.Key; } }
		TestTrue(FString::Printf(TEXT("saving again after load gives identical bytes (%d / %d bytes, first difference at %lld, section %s)"),
			Saved.Num(), Again.Num(), FirstDiff, *Where), FirstDiff < 0);
	}

	// ② 两边接着跑，结果一致
	for (int32 Turn = 0; Turn < TurnsAfter; ++Turn) { A->AdvanceTurn(); B->AdvanceTurn(); }
	const XWCoreInvariantTest::FSnapshot SA = XWCoreInvariantTest::Capture(*A);
	const XWCoreInvariantTest::FSnapshot SB = XWCoreInvariantTest::Capture(*B);
	TestTrue(FString::Printf(TEXT("continuing after load matches continuing without load\n  original: %s | civs %d\n  loaded: %s | civs %d"),
		*SA.ToString(), A->GetEntities().GetCivilizationCount(), *SB.ToString(), B->GetEntities().GetCivilizationCount()),
		SA == SB && A->GetEntities().GetCivilizationCount() == B->GetEntities().GetCivilizationCount());

	AddInfo(FString::Printf(TEXT("[save round trip] save %d bytes | after %d turns: %s | civs %d"),
		Saved.Num(), TurnsBefore + TurnsAfter, *SA.ToString(), A->GetEntities().GetCivilizationCount()));

	// ③ 守恒
	for (const FXWWorld* W : { A.Get(), B.Get() })
	{
		const float Error = W->GetReasonPool().AuditConservation(W->GetEntities(), &W->GetGods(), &W->Items);
		TestTrue(FString::Printf(TEXT("reason conserved (error %.4f)"), Error), Error < 0.5f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 理性容量
// ---------------------------------------------------------------------------
/**
 * ⭐ 验的是**设计参数本身**（用户 2026-09-19 给的档位），不是某个魔法数字。
 *
 * ```
 * 300 ~  600   ≈ 84%    ← 用户说的"集中"
 * 600 ~ 1000   ≈ 11%
 * 1000 ~ 2000    4%
 * 2000 ~ 2800    1%
 * ```
 *
 * ⚠️ 容差放得宽（±4 个百分点）：⭐ 这里要抓的是"档位配错了/形状写反了"，
 *    ⚠️ 不是去卡采样噪声。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreReasonCapacityDistributionTest,
	"XW.Core.ReasonCapacityDistribution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreReasonCapacityDistributionTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	{
		FString Why;
		TestTrue(FString::Printf(TEXT("default template passes its self-check: %s"), *Why),
			Template.Validate(Why));
	}

	constexpr int32 Samples = 40000;
	FRandomStream Stream(20260919);

	int32 Low = 0, Mid = 0, Rare = 0, VeryRare = 0, OutOfRange = 0;

	for (int32 Index = 0; Index < Samples; ++Index)
	{
		const float Value = Template.ReasonCapacity.Roll(Stream);

		if (Value < 300.0f || Value > 2800.0f) { ++OutOfRange; }

		if (Value < 600.0f)        { ++Low; }
		else if (Value < 1000.0f)  { ++Mid; }
		else if (Value < 2000.0f)  { ++Rare; }
		else                       { ++VeryRare; }
	}

	// ⚠️⚠️ 越界一个都不该有 —— ⭐ 这条比比例更硬：
	//    越界说明形状实现错了，而不是参数调得不好
	TestEqual(FString::Printf(TEXT("reason capacity within [300, 2800] (%d out)"),
		OutOfRange), OutOfRange, 0);

	auto Pct = [Samples](int32 Count) { return 100.0f * Count / Samples; };

	auto CheckBand = [&](const TCHAR* Label, int32 Count, float Expected, float Tolerance)
	{
		const float Actual = Pct(Count);
		TestTrue(FString::Printf(TEXT("%s should be about %.0f%% (got %.1f%%, tolerance +-%.0f)"),
			Label, Expected, Actual, Tolerance),
			FMath::Abs(Actual - Expected) <= Tolerance);
	};

	CheckBand(TEXT("300~600 common"),  Low,      84.0f, 4.0f);
	CheckBand(TEXT("600~1000"),           Mid,      11.0f, 4.0f);
	CheckBand(TEXT("1000~2000 uncommon"),  Rare,      4.0f, 1.5f);
	CheckBand(TEXT("2000~2800 very rare"), VeryRare,  1.0f, 1.0f);

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 四维成长，以及「初始值 = 基准 × 成长」
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 两件事一起验：
 *   ① 成长的档位比例 —— ⚠️ 用户定「**2 以上 30% 最硬**」
 *   ② 「成长高则初始也高」是**结构保证**的，不是调出来的
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreAttributeGrowthTest,
	"XW.Core.AttributeGrowth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreAttributeGrowthTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	constexpr int32 Samples = 40000;
	FRandomStream Stream(20260919);

	int32 AtLeastTwo = 0, AtLeastThree = 0, OutOfRange = 0;

	for (int32 Index = 0; Index < Samples; ++Index)
	{
		const float G = Template.AttributeGrowth.Roll(Stream);

		if (G < 0.1f || G > 3.5f)  { ++OutOfRange; }
		if (G >= 2.0f)             { ++AtLeastTwo; }
		if (G >= 3.0f)             { ++AtLeastThree; }
	}

	TestEqual(FString::Printf(TEXT("growth within [0.1, 3.5] (%d out)"),
		OutOfRange), OutOfRange, 0);

	const float TwoPct   = 100.0f * AtLeastTwo   / Samples;
	const float ThreePct = 100.0f * AtLeastThree / Samples;

	// ⭐⭐ 用户 2026-09-19：「2 以上 30% 最硬」—— ⚠️ 所以这一条容差收得紧
	TestTrue(FString::Printf(TEXT("growth >= 2 is 30%% (got %.1f%%)"), TwoPct),
		FMath::Abs(TwoPct - 30.0f) <= 2.0f);

	// ⭐ 「3.0 以上很罕见」
	TestTrue(FString::Printf(TEXT("growth >= 3 is rare (about 3%%, got %.1f%%)"), ThreePct),
		ThreePct <= 6.0f);

	// --- ⭐⭐ 初始值必须**由成长算出来** ---
	//
	//   ⚠️ 这一条防的是"哪天有人把初始值改成单独滚一次"：
	//      ⭐ 那样就会出现「成长 3.4 但初始只有 2」的人，
	//      ⚠️ 而用户明确要的是**成长高则初始也高**。
	{
		FRandomStream PersonStream(20260919);
		int32 Mismatched = 0;

		for (int32 Index = 0; Index < 500; ++Index)
		{
			const FPerson Person = XWPersonTemplates::Roll(Template, PersonStream);

			for (int32 Axis = 0; Axis < (int32)EAttribute::Num; ++Axis)
			{
				const float Expected = Template.AttributeBase * Person.Attributes.Growth[Axis];
				if (!FMath::IsNearlyEqual(Person.Attributes.Values[Axis], Expected, 0.001f))
				{
					++Mismatched;
				}
			}
		}

		TestEqual(FString::Printf(
			TEXT("initial attributes = base x growth (%d mismatches)"), Mismatched),
			Mismatched, 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ③ 造人入口 —— 出生时该是白板
// ---------------------------------------------------------------------------
/**
 * ⭐ 用户 2026-09-19：「初始角色都是没身份的」「出场角色都是白板」
 *   「出生必须是凡人」「当前神性初始都是 0」。
 *
 * ⚠️ 这一条测的是**造人唯一入口**有没有守住这些约定 ——
 *    ⭐ 而不是某个具体数值。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreNewbornIsBlankTest,
	"XW.Core.NewbornIsBlank",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreNewbornIsBlankTest::RunTest(const FString& Parameters)
{
	FRandomStream Stream(20260919);

	for (int32 Index = 0; Index < 200; ++Index)
	{
		const FPerson Person = XWPersonTemplates::RollDefault(Stream);

		if (Person.Rank != ESequenceRank::Mortal)
		{
			AddError(TEXT("born a mortal"));
			break;
		}
		// ⭐⭐ 出生神性 **1~99 的整数**（2026-09-26 用户定，取代 2026-09-20 的固定 10）。
		//
		//   ⭐ 神性 = 兵力 = 血 —— 一个人出生就得有兵，否则一上场就是尸体，所以下限是 1 不是 0；
		//      上限 99 卡在凡人阶梯 100 之下。
		const float Born = Person.GetHeldDivinity();
		if (Born < 1.0f || Born > 99.0f || !FMath::IsNearlyEqual(Born, FMath::RoundToFloat(Born)))
		{
			AddError(FString::Printf(
				TEXT("birth divinity is an integer in 1~99 (got %.2f)"), Born));
			break;
		}
		// ⚠️ 2026-09-21：原本还查 `PathwayProgress > 0` —— 那个字段随养成废除已删。
		// ⚠️ 2026-09-27（ER-6-11a d）：`Skills` 集合作废，这里原本的「不该带技能」一并去掉
		if (Person.PathwayHistory.Num() > 0)
		{
			AddError(TEXT("new characters are blank: no pathway history"));
			break;
		}
		if (Person.Name.IsEmpty())
		{
			AddError(TEXT("everyone has a name"));
			break;
		}
		if (Person.ReasonCapacity <= 0.0f)
		{
			AddError(TEXT("reason capacity is not 0 (such a person holds no divinity)"));
			break;
		}
		if (Person.MaxMovement < 1.0f - KINDA_SMALL_NUMBER || Person.MaxMovement > 2.0f + KINDA_SMALL_NUMBER)
		{
			AddError(FString::Printf(
				TEXT("mortal map movement within 1~2 (by agility and rank; got %.2f)"), Person.MaxMovement));
			break;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 身体（性别 / 年龄 / 身高 / 体重）
// ---------------------------------------------------------------------------
/**
 * ⭐ 用户 2026-09-19：性别 1:1、开局都是 16 岁、
 *   身高 150~200 集中 165~180、体重在模板的 BMI 档 × 身高档推出的范围里、性别影响身高体重分布。
 *
 * ⚠️ 这里验的是**设计参数本身**，参数改了就改期望值。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreBodyTest,
	"XW.Core.Body",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreBodyTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	{
		FString Why;
		TestTrue(FString::Printf(TEXT("default template passes its self-check: %s"), *Why),
			Template.Validate(Why));
	}

	constexpr int32 Samples = 40000;
	FRandomStream Stream(20260919);

	int32 Female = 0, In165to180 = 0, OutOfHeight = 0, OutOfWeight = 0, OutOfBmi = 0, WrongAge = 0;

	// 体重 = BMI × 身高²：范围从模板里按性别推，不写死（第一版落地 L2a-7，2026-10-25 用户定）
	auto BandRange = [](const FRollDistribution& D, float& OutMin, float& OutMax)
	{
		OutMin = TNumericLimits<float>::Max();
		OutMax = TNumericLimits<float>::Lowest();
		for (const FRollBand& B : D.Bands) { OutMin = FMath::Min(OutMin, B.Min); OutMax = FMath::Max(OutMax, B.Max); }
	};
	float WeightMin[(int32)EGender::Num], WeightMax[(int32)EGender::Num], BmiMin[(int32)EGender::Num], BmiMax[(int32)EGender::Num];
	for (int32 G = 0; G < (int32)EGender::Num; ++G)
	{
		float HMin, HMax;
		BandRange(Template.Height[G], HMin, HMax);
		BandRange(Template.Bmi[G], BmiMin[G], BmiMax[G]);
		WeightMin[G] = FMath::RoundToFloat(BmiMin[G] * HMin * HMin / 10000.0f);
		WeightMax[G] = FMath::RoundToFloat(BmiMax[G] * HMax * HMax / 10000.0f);
	}

	for (int32 Index = 0; Index < Samples; ++Index)
	{
		const FPerson P = XWPersonTemplates::Roll(Template, Stream);

		if (P.Gender == EGender::Female) { ++Female; }
		if (P.Age != 16)                 { ++WrongAge; }

		// ⚠️ 全体人口的范围：男女两套合起来 150~200
		if (P.Height < 150.0f || P.Height > 200.0f) { ++OutOfHeight; }
		const int32 G = (int32)P.Gender;
		if (P.Weight < WeightMin[G] || P.Weight > WeightMax[G]) { ++OutOfWeight; }
		const float HeightM = P.Height / 100.0f;
		const float Tolerance = 0.5f / (HeightM * HeightM);   // 体重取整带来的误差
		const float Bmi = P.Weight / (HeightM * HeightM);
		if (Bmi < BmiMin[G] - Tolerance || Bmi > BmiMax[G] + Tolerance) { ++OutOfBmi; }

		if (P.Height >= 165.0f && P.Height <= 180.0f) { ++In165to180; }
	}

	// ⭐⭐ 越界一个都不该有 —— ⚠️ 这比比例更硬
	TestEqual(FString::Printf(TEXT("height within [150, 200] (%d out)"),
		OutOfHeight), OutOfHeight, 0);
	TestEqual(FString::Printf(TEXT("weight within the template's BMI x height range (male [%.0f, %.0f], female [%.0f, %.0f]; %d out)"),
		WeightMin[(int32)EGender::Male], WeightMax[(int32)EGender::Male], WeightMin[(int32)EGender::Female], WeightMax[(int32)EGender::Female], OutOfWeight), OutOfWeight, 0);
	TestEqual(FString::Printf(TEXT("BMI within the template's bands (%d out)"), OutOfBmi), OutOfBmi, 0);
	TestEqual(FString::Printf(TEXT("everyone at start is 16 (%d are not)"), WrongAge),
		WrongAge, 0);

	const float FemalePct = 100.0f * Female / Samples;
	TestTrue(FString::Printf(TEXT("gender close to 1:1 (female %.1f%%)"), FemalePct),
		FMath::Abs(FemalePct - 50.0f) <= 1.5f);

	// ⭐ “集中在 165~180” —— ⚠️ 容差放宽：要抓的是“分布配反了”，
	//    不是去卡一两个百分点。
	const float CenterPct = 100.0f * In165to180 / Samples;
	TestTrue(FString::Printf(
		TEXT("height concentrated in 165~180 (got %.1f%%, expect >= 55%%)"), CenterPct),
		CenterPct >= 55.0f);

	// --- ⭐⭐ 性别必须真的影响分布 ---
	//
	//   ⚠️ 防的是“两套分布配成了一样”或“查错下标”——
	//   ⭐ 那样上面每一条都照样绿，而用户要的那条“性别影响分布”惄惄失效。
	{
		FRandomStream S2(20260919);
		double MaleH = 0.0, FemaleH = 0.0;
		int32 M = 0, F = 0;

		for (int32 Index = 0; Index < 20000; ++Index)
		{
			const FPerson P = XWPersonTemplates::Roll(Template, S2);
			if (P.Gender == EGender::Male) { MaleH += P.Height; ++M; }
			else                           { FemaleH += P.Height; ++F; }
		}

		const double AvgM = M ? MaleH / M : 0.0;
		const double AvgF = F ? FemaleH / F : 0.0;

		TestTrue(FString::Printf(
			TEXT("gender affects height (male mean %.1f / female mean %.1f)"),
			AvgM, AvgF), AvgM - AvgF > 5.0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 百分位必须跟**实际采样**对得上
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 捏人界面要拿百分位显示「高于 99.2% 的人」。
 *
 * ⚠️⚠️ 那个数字是**算**出来的（累积分布函数），而人是**滚**出来的 ——
 *    ⭐ 两条路完全独立。⚠️ 对不上的话，界面上那个百分数就是**假的**，
 *    ⭐⭐ 而假得很像真的 —— 玩家会按它做决定。
 *
 * ⭐ 所以这条测试拿四万个实采样去对公式算出来的值。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCorePercentileTest,
	"XW.Core.Percentile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCorePercentileTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	auto CheckAgainstSamples = [this](const TCHAR* Label, const FRollDistribution& Dist)
	{
		constexpr int32 Samples = 40000;
		FRandomStream Stream(20260919);

		TArray<float> Rolled;
		Rolled.Reserve(Samples);
		for (int32 Index = 0; Index < Samples; ++Index)
		{
			Rolled.Add(Dist.Roll(Stream));
		}
		Rolled.Sort();

		// ⭐ 在几个分位点上比：实采样的第 10% / 25% / 50% / 75% / 90% 个值，
		//    拿去问公式——公式应该回答差不多的百分位。
		for (float Q : { 0.10f, 0.25f, 0.50f, 0.75f, 0.90f, 0.99f })
		{
			const int32 Index = FMath::Clamp(
				(int32)(Q * Samples), 0, Rolled.Num() - 1);
			const float Value = Rolled[Index];
			const float Computed = Dist.GetPercentile(Value);

			// ⚠️ 容差 3 个百分点：⭐ 要抓的是"公式写错了"，不是采样噪声
			TestTrue(FString::Printf(
				TEXT("%s: sampled value at the %.0f%% percentile is %.2f, formula gives percentile %.1f%% (expected %.0f%%)"),
				Label, Q * 100.0f, Value, Computed * 100.0f, Q * 100.0f),
				FMath::Abs(Computed - Q) <= 0.03f);
		}
	};

	CheckAgainstSamples(TEXT("reason capacity"), Template.ReasonCapacity);
	CheckAgainstSamples(TEXT("attribute growth"), Template.AttributeGrowth);
	CheckAgainstSamples(TEXT("male height"), Template.Height[(int32)EGender::Male]);

	// --- ⭐ 边界 ---
	{
		const FRollDistribution& D = Template.ReasonCapacity;
		TestTrue(TEXT("below min -> percentile 0"),
			FMath::IsNearlyZero(D.GetPercentile(D.MinPossible() - 1.0f)));
		TestTrue(TEXT("above max -> percentile 1"),
			FMath::IsNearlyEqual(D.GetPercentile(D.MaxPossible() + 1.0f), 1.0f, 0.001f));
	}

	// --- ⭐⭐ 用户定的那两个硬数，用百分位再验一遍 ---
	{
		// 「成长 2 以上占 30%」→ 百分位(2.0) 应该是 70%
		const float At2 = Template.AttributeGrowth.GetPercentile(2.0f);
		TestTrue(FString::Printf(
			TEXT("growth 2.0 is at percentile 70%% (30%% above 2; got %.1f%%)"),
			At2 * 100.0f), FMath::Abs(At2 - 0.70f) <= 0.02f);

		// 「300~600 约占 84%」→ 百分位(600) 应该在 84% 上下
		const float At600 = Template.ReasonCapacity.GetPercentile(600.0f);
		TestTrue(FString::Printf(
			TEXT("reason capacity 600 is at about percentile 84%% (got %.1f%%)"),
			At600 * 100.0f), FMath::Abs(At600 - 0.84f) <= 0.04f);
	}

	return true;
}

// ---------------------------------------------------------------------------
// ② 确定性 —— ⭐⭐ 交战：同种子打两遍，**每一下**都要一样
// ---------------------------------------------------------------------------
/**
 * 现有的 `XW.Core.Determinism` 比的是**世界快照**（人 / 城 / 容量 / 神性 / 池余）——战斗结果若不改变这五个数，
 * 它查不出来。所以这一项直接比每一下攻击。
 *
 * 写法（2026-09-27 ER-6-11d d1-d 改写，旧 3v3 演算器退役）：同种子建两个世界 → 同步跑一段 →
 * 各取按槽位序的第一对敌对的人、摆到第一处相邻同层的两格 → 轮流 `XWCombat::Attack` → 逐下比伤害与是否打倒、最后比神性与伤兵池。
 * 伤害里的 0.30~0.39 那一掷走世界随机流，漏走一处这里就会红。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreBattleDeterminismTest,
	"XW.Core.BattleDeterminism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreBattleDeterminismTest::RunTest(const FString& Parameters)
{
	// ⭐ 2026-09-27（ER-6-11d d1-d）改写：旧 3v3 演算器退役，改测新交战模型 `XWCombat::Attack`（用户批准）。
	//    同一个种子造两个世界，各挑第一对敌对的人摆到相邻平地，轮流互打，逐下比。

	struct FHit { int32 Attacker = 0; float Damage = 0.0f; bool bDowned = false; };
	struct FEnd { float DivA = 0.0f, DivB = 0.0f, WoundedA = 0.0f, WoundedB = 0.0f; };

	auto RunOne = [](int32 Seed, TArray<FHit>& OutHits, FEnd& OutEnd)
	{
		FXWWorld World;
		XWCoreInvariantTest::BuildWorld(World, Seed);
		for (int32 Turn = 0; Turn < 30; ++Turn) { World.AdvanceTurn(); }

		// 按槽位序取第一对敌对的人 —— ⚠️ 两个世界必须取到同一对
		TArray<FPersonHandle> All;
		World.GetEntities().ForEachPerson([&All](FPersonHandle H, const FPerson& P)
		{
			if (P.IsStanding() && P.Rank != ESequenceRank::God) { All.Add(H); }
		});
		// 外交 w1：开局默认和平，这条测的是战斗的确定性，先让所有文明两两交战
		{
			TArray<FCivilizationHandle> Civs;
			World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
			for (int32 i = 0; i < Civs.Num(); ++i)
			{
				for (int32 j = i + 1; j < Civs.Num(); ++j) { XWDiplomacy::SetState(World.GetEntities(), Civs[i], Civs[j], EDiplomaticState::War); }
			}
		}
		FPersonHandle A, B;
		for (int32 i = 0; i < All.Num() && !B.IsSet(); ++i)
		{
			for (int32 j = i + 1; j < All.Num(); ++j)
			{
				if (XWRelations::AreHostile(World, *World.GetEntities().FindPerson(All[i]), *World.GetEntities().FindPerson(All[j]))) { A = All[i]; B = All[j]; break; }
			}
		}
		if (!B.IsSet()) { return false; }
		for (FPersonHandle P : { A, B })
		{
			if (!World.GetEntities().FindPerson(P)->IsOnMap()) { XWMovement::LeaveCity(World, P); }
			XWMovement::TakePersonOffMap(World, P);
		}

		// 第一处相邻、同层、都能站的两格（网格序 —— 确定性）
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Neighbors;
		int32 TA = INDEX_NONE, TB = INDEX_NONE;
		for (int32 T = 0; T < Grid.GetTileCount() && TB == INDEX_NONE; ++T)
		{
			if (!XWMovement::IsStandable(World.GetMap(), T, XWMovement::GetMovementParamsFor(World, A)) || !XWMovement::CanStandAt(World, A, T)) { continue; }
			Grid.GetNeighbors(T, Neighbors);
			for (int32 N : Neighbors)
			{
				if (XWMovement::IsStandable(World.GetMap(), N, XWMovement::GetMovementParamsFor(World, B)) && XWMovement::CanStandAt(World, B, N)
					&& World.GetMap().GetTerrace(N).Tier == World.GetMap().GetTerrace(T).Tier) { TA = T; TB = N; break; }
			}
		}
		if (TB == INDEX_NONE || !XWMovement::PlacePersonAt(World, A, TA) || !XWMovement::PlacePersonAt(World, B, TB)) { return false; }

		// 轮流互打，谁倒了就停
		for (int32 Round = 0; Round < 16; ++Round)
		{
			const bool bAFirst = (Round % 2) == 0;
			const FPersonHandle Me = bAFirst ? A : B;
			const FPersonHandle Them = bAFirst ? B : A;
			World.GetEntities().FindPerson(Me)->AttacksLeft = 1;
			FAttackReport Report;
			if (XWCombat::Attack(World, Me, World.GetEntities().FindPerson(Them)->TileIndex, &Report) != EAttackResult::Ok) { break; }
			OutHits.Add({ bAFirst ? 0 : 1, Report.Damage, Report.bDowned });
			if (Report.bDowned) { break; }
		}
		const FPerson* PA = World.GetEntities().FindPerson(A);
		const FPerson* PB = World.GetEntities().FindPerson(B);
		OutEnd = { PA->GetHeldDivinity(), PB->GetHeldDivinity(), PA->WoundedTroops, PB->WoundedTroops };
		return true;
	};

	TArray<FHit> First, Second;
	FEnd EndA, EndB;
	const bool bRanA = RunOne(20260919, First, EndA);
	const bool bRanB = RunOne(20260919, Second, EndB);

	// ⚠️⚠️ **防空转**：没打起来的话，下面每一条断言都会轻松通过
	TestTrue(TEXT("both worlds place a hostile pair"), bRanA && bRanB);
	TestTrue(FString::Printf(TEXT("hits actually landed (%d)"), First.Num()), First.Num() > 0);
	AddInfo(FString::Printf(TEXT("[observe] %d hits exchanged, final divinity %.2f / %.2f, wounded %.2f / %.2f"),
		First.Num(), EndA.DivA, EndA.DivB, EndA.WoundedA, EndA.WoundedB));

	TestEqual(TEXT("both runs land the same number of hits"), Second.Num(), First.Num());
	int32 Mismatch = INDEX_NONE;
	for (int32 Index = 0; Index < FMath::Min(First.Num(), Second.Num()); ++Index)
	{
		const FHit& X = First[Index];
		const FHit& Y = Second[Index];
		if (X.Attacker != Y.Attacker || X.bDowned != Y.bDowned || !FMath::IsNearlyEqual(X.Damage, Y.Damage, 0.0001f))
		{
			Mismatch = Index;
			break;
		}
	}
	TestEqual(FString::Printf(TEXT("every hit is identical (first difference at hit %d)"), Mismatch), Mismatch, INDEX_NONE);
	TestTrue(TEXT("final divinity and wounded pools match"),
		FMath::IsNearlyEqual(EndA.DivA, EndB.DivA, 0.0001f) && FMath::IsNearlyEqual(EndA.DivB, EndB.DivB, 0.0001f)
		&& FMath::IsNearlyEqual(EndA.WoundedA, EndB.WoundedA, 0.0001f) && FMath::IsNearlyEqual(EndA.WoundedB, EndB.WoundedB, 0.0001f));

	return true;
}


#endif // WITH_DEV_AUTOMATION_TESTS
