// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/DivinityLedger.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 神性守恒 · 神格更替（L1-0，M6.7）
 * ============================================================================
 *
 * > **神性与理性一样是守恒的，神死了神性不灭。这是这个世界的物理定律。**
 *
 * 【⭐⭐ 这套审计一上线就抓到了两个真漏】
 *
 *   1. ⚠️ **安抚物吸收掉的神性没有去处** —— 安抚物存的是**理性**，
 *      它中和掉的那份神性就这么没了。⏳ 实测 45 回合累计差 1.43。
 *   2. ⚠️⚠️ **载量超编的那一截是凭空造的** —— 外泄的量是
 *      `存量溢出 + 载量超编`，⭐ 可只有存量溢出真的从库存扣了。
 *      ⏳ 这是个**每回合**都在发生的漏。
 *
 *   ⭐ 两个都不报错，都只有在"每回合核账"下才现形。
 *
 * 【⭐⭐ 登临神位 = 成为**旧日**，不是古神】（2026-09-05 用户定）
 *
 *   ⭐ 天使之王汲取大量神性 → 清醒度掉到 **0.5** → 成为旧日。
 *   ⚠️ 一位刚登位的新神是**疯的** —— 它得再被人驯化一遍。
 *   ⭐⭐ **登临神位不是终点，是重新回到起点。**
 * ============================================================================
 */

namespace XWDivTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260906)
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

		// ⚠️ 关掉自发诞生 —— ⭐ 这几条测试要自己决定什么时候生什么时候灭
		World.CivBirthParams.ChancePerTurn = 0.0f;

		World.StartGame();
	}

	static bool Balanced(const FXWWorld& World)
	{
		return XWDivinityLedger::AuditConservation(World)
			< XWDivinityLedger::ConservationTolerance;
	}

	/** ⭐ 给某个文明手工建一座首都 —— ⚠️ 不等 AI，那要看运气 */
	static bool FoundCapitalFor(FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* Civilization = World.GetEntities().FindCivilization(Civ);
		if (!Civilization || Civilization->People.Num() < 3) { return false; }

		const FPerson* First =
			World.GetEntities().FindPerson(Civilization->People[0]);
		if (!First || !First->IsOnMap()) { return false; }

		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(Civilization->People[Index], Site);
		}

		return World.FoundCityAt(Site, Civ, TEXT("神性测试城")).IsSet();
	}

	/** ⭐ 找一位有信徒文明的神 */
	static FGodHandle FindBoundGod(const FXWWorld& World)
	{
		FGodHandle Result;
		World.GetGods().ForEachGod(
			[&Result](FGodHandle Handle, const FGod& God)
			{
				if (!Result.IsSet() && !God.bIsPlayerGod
					&& God.BelieverCivilization.IsSet())
				{
					Result = Handle;
				}
			});
		return Result;
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 账本本身：开局平衡，散逸与散落都记得住
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityLedgerTest,
	"XW.Divinity.Ledger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityLedgerTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivTest::Build(World);

	// --- ⭐ 开局就该是平的 ---
	{
		const FDivinityAudit Start = XWDivinityLedger::Audit(World);
		AddInfo(FString::Printf(TEXT("    开局：%s"), *Start.ToString()));

		TestTrue(TEXT("★★ 开局神性守恒 —— ⚠️ 基准要在造完神谱之后才记"),
			Start.GetError() < XWDivinityLedger::ConservationTolerance);
		TestTrue(TEXT("★ 基准应当是所有神持有之和"), Start.Expected > 0.0f);
		TestEqual(TEXT("★ 开局全在神身上"), Start.HeldByGods, Start.Expected, 0.01f);
	}

	// --- ⭐⭐ 散逸：从神身上拿走一笔，只要记了账就还是平的 ---
	{
		const FGodHandle God = XWDivTest::FindBoundGod(World);
		if (!TestTrue(TEXT("得有一位有信徒的神"), God.IsSet())) { return false; }

		World.GetGods().Find(God)->Divinity -= 50.0f;

		TestFalse(TEXT("★★ 神性凭空少了 50 —— ⚠️ 审计必须**当场变红**"),
			XWDivTest::Balanced(World));

		XWDivinityLedger::Dissipate(World, 50.0f);

		TestTrue(TEXT("★★⭐ 记成「散逸」之后账又平了 —— "
			"⭐ 散逸不是消失，是**流回了阿撒托斯**"), XWDivTest::Balanced(World));
	}

	// --- ⭐ 散落：从神身上拿一笔撒到地上 ---
	{
		const FGodHandle God = XWDivTest::FindBoundGod(World);
		World.GetGods().Find(God)->Divinity -= 30.0f;
		XWDivinityLedger::Scatter(World, /*TileIndex*/ 100, 30.0f);

		TestTrue(TEXT("★★ 撒到地上也是一栏账"), XWDivTest::Balanced(World));
		TestEqual(TEXT("★ 那一格上真的有 30"),
			XWDivinityLedger::GetScatteredAt(World, 100), 30.0f, 0.01f);

		// ⚠️ 没有落脚点的散落**只能散逸** —— ⭐ 不能凭空丢掉
		World.GetGods().Find(God)->Divinity -= 10.0f;
		XWDivinityLedger::Scatter(World, INDEX_NONE, 10.0f);
		TestTrue(TEXT("★★ 没有落脚点时散落转为散逸 —— ⚠️ 不能悄悄消失"),
			XWDivTest::Balanced(World));

		// ⭐ 取走一部分
		const float Taken = XWDivinityLedger::TakeScatteredAt(World, 100, 12.0f);
		TestEqual(TEXT("★ 取到 12"), Taken, 12.0f, 0.01f);
		TestEqual(TEXT("★ 地上还剩 18"),
			XWDivinityLedger::GetScatteredAt(World, 100), 18.0f, 0.01f);

		// ⚠️ 取走之后暂时是不平的（那 12 点悬在半空）—— ⭐ 记成散逸补平
		XWDivinityLedger::Dissipate(World, Taken);
		TestTrue(TEXT("★ 补平"), XWDivTest::Balanced(World));

		// ⭐ 取空的格子要从表里摘掉 —— ⚠️ 否则一局跑下来这张表会长满全图
		XWDivinityLedger::TakeScatteredAt(World, 100, 999.0f);
		TestEqual(TEXT("★ 取空之后这一格不再占位"),
			XWDivinityLedger::GetScatteredAt(World, 100), 0.0f, 0.01f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 神陨落 → 神性释放（三份）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityReleaseTest,
	"XW.Divinity.Release",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityReleaseTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivTest::Build(World);

	const FGodHandle GodHandle = XWDivTest::FindBoundGod(World);
	if (!TestTrue(TEXT("得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FCivilizationHandle Civ =
		World.GetGods().Find(GodHandle)->BelieverCivilization;

	// ⭐ 先给它的信徒文明建一座城 —— ⚠️ 没有首都的话神性**无处可散**，
	//    `Scatter` 会退化成散逸（那条路也对，但这里要测的是落到地上）。
	if (!TestTrue(TEXT("得能给它建一座城"),
		XWDivTest::FoundCapitalFor(World, Civ)))
	{
		return false;
	}

	const float Before = World.GetGods().Find(GodHandle)->Divinity;

	// ⚠️ 神陨落
	World.GetGods().Find(GodHandle)->State = EGodState::Fallen;

	const float Released = XWDivinityLedger::ReleaseOnFall(GodHandle, World);

	AddInfo(FString::Printf(TEXT("    释放了 %.1f（原有 %.1f）"), Released, Before));

	TestEqual(TEXT("★★ 「神死了神性不灭」—— 它身上的全部释放出来"),
		Released, Before, 0.01f);
	TestEqual(TEXT("★ 释放之后它身上是空的"),
		World.GetGods().Find(GodHandle)->Divinity, 0.0f, 0.01f);

	// --- ⭐ 留给原文明的那 1/3 ---
	{
		const FCivilization* Civilization = World.GetEntities().FindCivilization(Civ);
		if (TestNotNull(TEXT("原文明还在"), Civilization))
		{
			TestTrue(TEXT("★ 有一份留在了原文明的国库"),
				Civilization->Treasury.Get(EYieldType::Divinity) > 0.0f);
		}
	}

	// --- ⭐⭐ 没有弑神者 → 那 1/3 并入散落（2026-09-05 用户定）---
	{
		const float Scattered = XWDivinityLedger::GetTotalScattered(World);
		AddInfo(FString::Printf(TEXT("    散落在地图上 %.1f"), Scattered));

		TestTrue(TEXT("★★⭐ 没有弑神者时，那 1/3 并入散落 —— "
			"⚠️ 自爆、拦截这些死法本来就没有弑神者"),
			Scattered > Released * 0.6f);
	}

	TestTrue(TEXT("★★ 释放不能破坏守恒 —— 神性只是换了地方"),
		XWDivTest::Balanced(World));

	// --- ⚠️⚠️ 只释放一次 ---
	//
	//   ⭐ 没有这道闸，`ReapFallenGods` 每回合扫到它就再放一遍 ——
	//      ⚠️ 那是**每回合凭空造神性**。
	{
		TestEqual(TEXT("★★ 第二次调用应当什么都不做"),
			XWDivinityLedger::ReleaseOnFall(GodHandle, World), 0.0f, 0.01f);
		TestTrue(TEXT("★★ 而且账还是平的"), XWDivTest::Balanced(World));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 散落的神性会**对地图产生影响**：站上去的人吸它，接不住就失控
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityScatteredTest,
	"XW.Divinity.Scattered",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityScatteredTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivTest::Build(World);

	// ⭐ 找一个站在地图上的人
	FPersonHandle Who;
	int32 Tile = INDEX_NONE;
	World.GetEntities().ForEachPerson(
		[&Who, &Tile](FPersonHandle Handle, const FPerson& Person)
		{
			if (!Who.IsSet() && Person.IsOnMap() && Person.Rank == ESequenceRank::Mortal)
			{
				Who = Handle;
				Tile = Person.TileIndex;
			}
		});

	if (!TestTrue(TEXT("得有一个站在地图上的凡人"), Who.IsSet())) { return false; }

	// ⭐ 在他脚下撒一堆神性（⚠️ 从一位神身上拿，别凭空造）
	const FGodHandle God = XWDivTest::FindBoundGod(World);
	World.GetGods().Find(God)->Divinity -= 20.0f;
	XWDivinityLedger::Scatter(World, Tile, 20.0f);

	const float HeldBefore = World.GetEntities().FindPerson(Who)->GetHeldDivinity();

	const float Absorbed = XWDivinityLedger::TickScatteredAbsorption(World);

	const FPerson* Person = World.GetEntities().FindPerson(Who);
	AddInfo(FString::Printf(
		TEXT("    脚下 20 点 → 这一回合被吸走 %.1f；他体内 %.1f → %.1f%s"),
		Absorbed, HeldBefore, Person ? Person->GetHeldDivinity() : 0.0f,
		(Person && Person->bRogue) ? TEXT("（⚠️ 失控了）") : TEXT("")));

	TestTrue(TEXT("★★⭐ 站在散落神性上的人会**被动吸收**它 —— "
		"⭐⭐ 于是「一位神死过的地方」是一片走过去就会疯的土地"),
		Absorbed > 0.0f);

	TestTrue(TEXT("★ 地上少了那一份"),
		XWDivinityLedger::GetScatteredAt(World, Tile) < 20.0f);

	TestTrue(TEXT("★★ 吸收不能破坏守恒 —— ⚠️ 接不住的那部分要记成散逸"),
		XWDivTest::Balanced(World));

	// --- ⭐ 一直吸下去，地上总会被吸干，⚠️ 而账始终是平的 ---
	for (int32 Turn = 0; Turn < 30; ++Turn)
	{
		XWDivinityLedger::TickScatteredAbsorption(World);
		if (!XWDivTest::Balanced(World))
		{
			AddError(FString::Printf(TEXT("★★ 第 %d 次吸收后守恒破了：%s"),
				Turn, *XWDivinityLedger::Audit(World).ToString()));
			return false;
		}
	}

	AddInfo(FString::Printf(TEXT("    30 回合后地上还剩 %.1f"),
		XWDivinityLedger::GetScatteredAt(World, Tile)));

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐⭐ 登临神位：天使之王成为**旧日**（不是古神）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityApotheosisTest,
	"XW.Divinity.Apotheosis",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityApotheosisTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivTest::Build(World);

	const FGodHandle GodHandle = XWDivTest::FindBoundGod(World);
	if (!TestTrue(TEXT("得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FCivilizationHandle Civ =
		World.GetGods().Find(GodHandle)->BelieverCivilization;
	const FName Pathway = World.GetGods().Find(GodHandle)->Pathway;

	// ⭐ 挑那个文明里站在地图上的一个人，把他抬成天使之王
	FPersonHandle Who;
	int32 Tile = INDEX_NONE;
	{
		const FCivilization* Civilization = World.GetEntities().FindCivilization(Civ);
		for (FPersonHandle Handle : Civilization->People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (Person && Person->IsOnMap())
			{
				Who = Handle;
				Tile = Person->TileIndex;
				break;
			}
		}
	}

	if (!TestTrue(TEXT("得有一个站在地图上的信徒"), Who.IsSet())) { return false; }
	World.GetEntities().FindPerson(Who)->Rank = ESequenceRank::AngelKing;

	FGodHandle NewGod;

	// --- ⚠️⚠️ 前提：那条途径的神还活着 → 登不上去 ---
	//
	//   ⭐ 神 : 途径 = 1 : 1（L5-1）—— 这条前提就是那个 1:1 的守卫。
	TestEqual(TEXT("★★⭐ 那条途径的神还活着 → **登不上去**（用户定的硬前提）"),
		XWDivinityLedger::AscendToGodhood(Who, World, NewGod),
		XWDivinityLedger::EApotheosisResult::PathwayGodStillAlive);

	// --- ⚠️ 神死了，但地上没有足够的神性 → 也登不上去 ---
	World.GetGods().Find(GodHandle)->State = EGodState::Fallen;
	World.GetGods().Find(GodHandle)->Divinity = 0.0f;   // ⚠️ 它身上是空的
	World.GetGods().Find(GodHandle)->bDivinityReleased = true;
	XWDivinityLedger::Dissipate(World,
		XWDivinityLedger::Audit(World).Expected
			- XWDivinityLedger::Audit(World).Total);

	TestEqual(TEXT("★★ 地上汲取不到足够的神性 → 登不上去 —— "
		"⭐ 这是一道真实的门槛：地上得先躺着一位神的遗产"),
		XWDivinityLedger::AscendToGodhood(Who, World, NewGod),
		XWDivinityLedger::EApotheosisResult::NotEnoughDivinity);

	TestTrue(TEXT("★★ 失败之后**已经拿起来的要放回去** —— "
		"⚠️ 不能停在半空"), XWDivTest::Balanced(World));

	// --- ⭐⭐ 撒足神性，登临神位 ---
	{
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		const float Reason = Person->GetTotalReasonHeld();
		const float Wanted = Reason / World.ApotheosisParams.TargetLucidity;

		// ⚠️ 从别的神身上拿，⭐ 别凭空造
		{
			FGodHandle Donor;
			World.GetGods().ForEachGod(
				[&Donor, GodHandle](FGodHandle Handle, const FGod& God)
				{
					if (!Donor.IsSet() && Handle != GodHandle
						&& !God.bIsPlayerGod && God.Divinity > 500.0f)
					{
						Donor = Handle;
					}
				});
			if (!TestTrue(TEXT("得有一位神能捐"), Donor.IsSet())) { return false; }

			World.GetGods().Find(Donor)->Divinity -= Wanted * 2.0f;
			XWDivinityLedger::Scatter(World, Tile, Wanted * 2.0f);
		}

		const int32 GodsBefore = World.GetGods().Num();

		TestEqual(TEXT("★★⭐ 天使之王**登临神位**"),
			XWDivinityLedger::AscendToGodhood(Who, World, NewGod),
			XWDivinityLedger::EApotheosisResult::Done);

		if (!TestTrue(TEXT("★ 应当造出一位新神"), NewGod.IsSet())) { return false; }
		TestEqual(TEXT("★ 世界上多了一位神"),
			World.GetGods().Num(), GodsBefore + 1);

		const FGod* Born = World.GetGods().Find(NewGod);

		// --- ⭐⭐⭐ 成为**旧日**，不是古神 ---
		TestEqual(TEXT("★★⭐ 「天使之王登临神位后是**成为旧日**」—— "
			"⚠️ 不是古神。⭐ 登临神位不是终点，是重新回到起点"),
			Born->State, EGodState::Outer);

		// --- ⭐⭐ 清醒度 0.5（中度理性）---
		AddInfo(FString::Printf(
			TEXT("    新神：理性 %.1f / 神性 %.1f = 清醒度 %.2f（档 %d）"),
			Born->Reason, Born->Divinity, Born->GetLucidity(),
			Born->GetLucidityTier()));

		TestEqual(TEXT("★★⭐ 「变成只有中度理性，也就是 **0.5 状态**的旧日」"),
			Born->GetLucidity(), World.ApotheosisParams.TargetLucidity, 0.05f);

		// --- ⭐ 继承同一条途径（用户定：甲）---
		TestEqual(TEXT("★★ 新神**继承旧神的途径** —— "
			"⭐ 旧神死了，途径换了主人"), Born->Pathway, Pathway);

		// --- ⭐ 旧日不在地上 ---
		TestEqual(TEXT("★ 旧日挂在天空，不行走于大地"),
			Born->Presence, EGodPresence::Star);
		TestTrue(TEXT("★ 它是无主的，等着被信仰"), Born->IsUnclaimed());

		// --- ⚠️⚠️ 那个人从世界上消失了 ---
		TestNull(TEXT("★★ 他登上去了 —— ⚠️ 人不在世界上了"),
			World.GetEntities().FindPerson(Who));

		// --- ⚠️⚠️ 两本账都要平 ---
		TestTrue(TEXT("★★ 神性守恒"), XWDivTest::Balanced(World));

		TestTrue(TEXT("★★⭐ **理性**守恒也要平 —— "
			"⚠️ 他的理性是**转给新神**的，走 `KillPerson` 会还回犹格的池子，"
			"那就被记了两次"),
			World.GetReasonPool().AuditConservation(
				World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)
				< World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
