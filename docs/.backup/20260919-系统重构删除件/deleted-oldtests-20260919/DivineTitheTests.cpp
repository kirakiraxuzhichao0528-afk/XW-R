// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/DivineState.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 1 : 1.25 承载 · 守恒补上神 · 神性双向流动（M6.2-3）
 * ============================================================================
 *
 * ⭐⭐ 这一步把「驯化」从一个**空缺**变成了一条**闭环**：
 *
 *   ```
 *   信徒承载 1 点神性  →  付 1.25 点理性
 *                       ├─ 1.00 绑定在自己身上
 *                       └─ 0.25 ⭐ 流向神 —— 这就是神的理性来源
 *   ```
 *
 *   ⚠️ 在这之前，`FGod::Reason` 只能靠手动赋值 ——
 *      ⭐ 「神怎么被驯化」在代码里根本没有入口。
 *
 * ⭐⭐ 而「散出去才换来清醒」是两条线一起动的结果：
 *
 *   ```
 *   神把神性分给信徒  →  神的 Divinity ↓
 *   信徒承载时交税    →  神的 Reason   ↑
 *                        清醒度 = Reason / Divinity  ⭐ 两头一起推
 *   ```
 *
 *   ⚠️ 算出来：从零理性起步，**散出约八成神性**时理性追平神性 → 古神。
 *
 * ⚠️⚠️ 全程**理性守恒不能破**。而守恒账本这一步刚加了第四栏（神持有）——
 *    ⭐ 所以这里的守恒断言同时也在验证那一栏加对了。
 * ============================================================================
 */

namespace XWTitheTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260904)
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

	static FGodHandle FirstOwnedGod(const FXWWorld& World)
	{
		FGodHandle Result;
		World.GetGods().ForEachGod(
			[&Result](FGodHandle Handle, const FGod& God)
			{
				if (!Result.IsSet() && God.BelieverCivilization.IsSet() && !God.bIsPlayerGod)
				{
					Result = Handle;
				}
			});
		return Result;
	}

	/**
	 * ⭐ 给这位神的信徒文明建一座**首都** —— 古神的化身只降临在那儿（M6.2-4）。
	 *
	 * ⚠️⚠️ 不建的话，神晋升古神时会打一条 `UE_LOG(Error)`，
	 *    而 UE 的自动化框架**把 Error 日志算作测试失败** ——
	 *    ⭐ 这是好事：那条 Error 说的是"有个没有城的文明在信奉神"，
	 *       按设计它就不该存在（用户：「没城文明就不存在了」）。
	 *    ⚠️ 所以正确的修法是**把首都种出来**，不是把日志消音。
	 */
	static FCityHandle FoundCapitalFor(FXWWorld& World, FGodHandle GodHandle)
	{
		const FGod* God = World.GetGods().Find(GodHandle);
		if (!God || !God->BelieverCivilization.IsSet()) { return FCityHandle(); }

		const FCivilizationHandle CivHandle = God->BelieverCivilization;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return FCityHandle(); }

		// ⚠️ 建城要足够多的人站在同一格，且不是每一格都能建 —— 逐个候选点试
		const TArray<FPersonHandle> People = Civ->People;
		for (FPersonHandle Candidate : People)
		{
			const FPerson* At = World.GetEntities().FindPerson(Candidate);
			if (!At || !At->IsOnMap()) { continue; }

			const int32 Site = At->TileIndex;
			for (FPersonHandle Other : People)
			{
				if (Other != Candidate) { World.PlacePersonAt(Other, Site); }
			}

			const FCityHandle City =
				World.FoundCityAt(Site, CivHandle, TEXT("测试首都"));
			if (City.IsSet()) { return City; }
		}

		return FCityHandle();
	}

	static FPersonHandle FirstBeliever(const FXWWorld& World, FGodHandle GodHandle)
	{
		const FGod* God = World.GetGods().Find(GodHandle);
		if (!God) { return FPersonHandle(); }

		const FCivilization* Civ =
			World.GetEntities().FindCivilization(God->BelieverCivilization);
		if (!Civ || Civ->People.Num() == 0) { return FPersonHandle(); }

		return Civ->People[0];
	}

	/** ⚠️ 理性只能从池子里取 —— 凭空写会让守恒断言变成自欺欺人 */
	static void Fund(FXWWorld& World, FPersonHandle Handle, float Amount)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return; }

		const float Got = World.GetReasonPool().Withdraw(Amount);
		Person->ReasonCapacity =
			FMath::Max(Person->ReasonCapacity, Person->GetTotalReasonHeld() + Got + 1.0f);
		Person->CurrentReason += Got;
	}

	static float Audit(const FXWWorld& World)
	{
		return World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 开局就该守恒 —— 账本刚加了「神持有」那一栏
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivineLedgerTest,
	"XW.Divine.Ledger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivineLedgerTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWTitheTest::Build(World);

	// ⚠️⚠️ 这一条是整个 M6.2-3 的地基。
	//    ⭐ 神的开局理性早先是**凭空写**的（`God.Reason = InitialGodReason`）——
	//       在账本还不认识神的时候毫无症状；账本一认它，开局就差 800 点。
	TestTrue(
		TEXT("★★ 开局理性守恒 —— 神的理性是**从池子里取**的，不是凭空造的"),
		XWTitheTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	// --- ⭐ 神真的持有理性 ---
	float GodReasonTotal = 0.0f;
	int32 PlayerGods = 0;
	World.GetGods().ForEachGod(
		[&GodReasonTotal, &PlayerGods](FGodHandle, const FGod& God)
		{
			if (God.bIsPlayerGod) { ++PlayerGods; return; }
			GodReasonTotal += God.Reason;
		});

	// ⚠️⚠️ **神开局没有理性**（2026-09-04 用户定）——
	//    ⭐ 它的理性**全部**来自信徒承载神性时交的什一税。
	//       开局给它理性，等于白送一段驯化进度；
	//    ⭐ 而且从零起步，「散出八成 → 理性追平神性」这个数才是精确的。
	TestEqual(TEXT("★★ 神开局**没有理性** —— 驯化必须从零挣起"),
		GodReasonTotal, 0.0f, 0.001f);
	TestEqual(TEXT("★ 有且只有一位玩家的神（犹格）"), PlayerGods, 1);

	// ⚠️⚠️ 犹格**不另开一本账** —— 它的理性就是池子本身
	World.GetGods().ForEachGod(
		[this](FGodHandle, const FGod& God)
		{
			if (God.bIsPlayerGod)
			{
				TestEqual(
					TEXT("★★ 犹格自己的 Reason 必须是 0 —— 否则同一份理性会"
						 "同时出现在池子里和它身上，守恒当场重复记账"),
					God.Reason, 0.0f);
			}
		});

	AddInfo(FString::Printf(TEXT("    池 %.1f ｜ 神持有 %.1f ｜ 总量 %.1f"),
		World.GetReasonPool().GetAvailable(), GodReasonTotal,
		World.GetReasonPool().GetTotalReason()));

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 1 : 1.25 —— 那 0.25 真的到了神那里
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivineTitheTest,
	"XW.Divine.Tithe",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivineTitheTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWTitheTest::Build(World);

	const FGodHandle GodHandle = XWTitheTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FPersonHandle Handle = XWTitheTest::FirstBeliever(World, GodHandle);
	if (!TestTrue(TEXT("先得有一个信徒"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在首都 —— 不种出来，晋升古神时会打 Error（那会算测试失败）
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWTitheTest::FoundCapitalFor(World, GodHandle).IsSet())) { return false; }

	XWTitheTest::Fund(World, Handle, 100.0f);

	const float Rate = World.StrainParams.DivineTitheRate;
	const float Amount = 10.0f;

	const float ReasonBefore = World.GetEntities().FindPerson(Handle)->CurrentReason;
	const float GodReasonBefore = World.GetGods().Find(GodHandle)->Reason;

	float Overflow = 0.0f;
	const EDivinityAbsorbResult Outcome =
		World.AbsorbDivinityFor(Handle, Amount, Overflow);

	TestEqual(TEXT("应当接住"), (int32)Outcome, (int32)EDivinityAbsorbResult::Absorbed);

	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	const FGod* God = World.GetGods().Find(GodHandle);

	AddInfo(FString::Printf(
		TEXT("    承载 %.1f 神性：信徒理性 %.2f → %.2f｜神的理性 %.2f → %.2f"),
		Amount, ReasonBefore, Person->CurrentReason, GodReasonBefore, God->Reason));

	TestEqual(TEXT("★★ 扣的是 1.25 倍"),
		Person->CurrentReason, ReasonBefore - Amount * (1.0f + Rate), 0.001f);
	TestEqual(TEXT("★ 绑定的仍是等额"), Person->BoundReason, Amount, 0.001f);

	// ⭐⭐ 这一条是整条设计的落点
	TestEqual(TEXT("★★ 那 0.25 **真的进了神的账** —— 这就是驯化的燃料"),
		God->Reason, GodReasonBefore + Amount * Rate, 0.001f);

	TestTrue(TEXT("★★ 承载全程理性守恒"),
		XWTitheTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	// --- ⚠️ 无主文明：没有神收税 → 回犹格的池子，不凭空消失 ---
	{
		FGod* Mutable = World.GetGods().Find(GodHandle);
		const FCivilizationHandle Civ = Mutable->BelieverCivilization;
		Mutable->BelieverCivilization = FCivilizationHandle();   // 让它变无主

		XWTitheTest::Fund(World, Handle, 100.0f);
		const float PoolBefore = World.GetReasonPool().GetAvailable();
		const float GodBefore = World.GetGods().Find(GodHandle)->Reason;

		float Over2 = 0.0f;
		World.AbsorbDivinityFor(Handle, Amount, Over2);

		TestEqual(TEXT("★ 无主时神收不到税"),
			World.GetGods().Find(GodHandle)->Reason, GodBefore, 0.001f);
		TestEqual(TEXT("★★ 那笔税**回了犹格的池子** —— 理性守恒没有例外"),
			World.GetReasonPool().GetAvailable(), PoolBefore + Amount * Rate, 0.001f);
		TestTrue(TEXT("★★ 无主路径同样守恒"),
			XWTitheTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

		World.GetGods().Find(GodHandle)->BelieverCivilization = Civ;
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 散出去才换来清醒 —— 散约八成 → 古神
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivineGrantTest,
	"XW.Divine.Grant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivineGrantTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWTitheTest::Build(World);

	const FGodHandle GodHandle = XWTitheTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FPersonHandle Handle = XWTitheTest::FirstBeliever(World, GodHandle);
	if (!TestTrue(TEXT("先得有一个信徒"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在首都 —— 不种出来，晋升古神时会打 Error（那会算测试失败）
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWTitheTest::FoundCapitalFor(World, GodHandle).IsSet())) { return false; }

	// ⭐ 从**零理性**起步，好让"散出八成"这个数干净地显出来。
	//    ⚠️ 理性要还回池子，不能直接抹掉。
	const float StartDivinity = 200.0f;
	{
		FGod* God = World.GetGods().Find(GodHandle);
		World.GetReasonPool().Deposit(God->Reason);
		God->Reason = 0.0f;
		God->Divinity = StartDivinity;
	}

	TestTrue(TEXT("★ 动手之前守恒是绿的"),
		XWTitheTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	// --- ⭐⭐ 一点一点把神性散给信徒 ---
	float TotalGranted = 0.0f;
	int32 Guard = 0;
	while (World.GetGods().Find(GodHandle)->State != EGodState::Elder && Guard < 500)
	{
		// ⚠️ 信徒得有理性才接得住 —— 每次先从池子里给他补上
		XWTitheTest::Fund(World, Handle, 20.0f);

		const float Before = World.GetGods().Find(GodHandle)->Divinity;
		TotalGranted += World.GrantDivinityFromGod(GodHandle, Handle, 8.0f);
		const float After = World.GetGods().Find(GodHandle)->Divinity;

		TestTrue(TEXT("★ 每次分出去，神的神性都该**真的减少**"), After < Before);

		XWDivineState::TickGodStates(World);
		++Guard;
	}

	const FGod* God = World.GetGods().Find(GodHandle);

	AddInfo(FString::Printf(
		TEXT("    散出 %.1f / %.1f（%.0f%%）→ 神性 %.1f，理性 %.1f，清醒度 %.2f"),
		TotalGranted, StartDivinity, TotalGranted / StartDivinity * 100.0f,
		God->Divinity, God->Reason, God->GetLucidity()));

	TestEqual(TEXT("★★ 散够了 → 成为古神"),
		(int32)God->State, (int32)EGodState::Elder);

	// ⭐⭐ 算出来的那个数：从零理性起步，(D − 0) / 1.25 = 0.8D
	//    ⚠️ 只断言量级，不钉死小数 —— 分块粒度会带来一点overshoot。
	const float Ratio = TotalGranted / StartDivinity;
	TestTrue(
		TEXT("★★ **散出约八成**神性时理性追平 —— 「神把自己分出去，才换来清醒」"),
		Ratio > 0.70f && Ratio < 0.90f);

	TestTrue(TEXT("★★ 整个驯化过程理性守恒不破"),
		XWTitheTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⚠️⚠️ 管子必须是**双向**的
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivineReturnTest,
	"XW.Divine.Return",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivineReturnTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWTitheTest::Build(World);

	const FGodHandle GodHandle = XWTitheTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FPersonHandle Handle = XWTitheTest::FirstBeliever(World, GodHandle);
	if (!TestTrue(TEXT("先得有一个信徒"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在首都 —— 不种出来，晋升古神时会打 Error（那会算测试失败）
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWTitheTest::FoundCapitalFor(World, GodHandle).IsSet())) { return false; }

	World.GetGods().Find(GodHandle)->Divinity = 200.0f;
	XWTitheTest::Fund(World, Handle, 100.0f);

	// 先让他承载一些
	float Overflow = 0.0f;
	World.GrantDivinityFromGod(GodHandle, Handle, 40.0f);

	const float HeldBefore = World.GetEntities().FindPerson(Handle)->BoundReason;
	if (!TestTrue(TEXT("信徒身上得先有神性"), HeldBefore > 0.0f)) { return false; }

	const float GodDivBefore = World.GetGods().Find(GodHandle)->Divinity;
	const float PoolBefore = World.GetReasonPool().GetAvailable();

	// --- ⭐⭐ 反向：把神性还回去 ---
	const float Returned = World.ReturnDivinityToGod(Handle, GodHandle, 15.0f);

	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	const FGod* God = World.GetGods().Find(GodHandle);

	AddInfo(FString::Printf(
		TEXT("    还回 %.1f：信徒体内神性 %.1f → %.1f｜神的神性 %.1f → %.1f"),
		Returned, HeldBefore, Person->BoundReason, GodDivBefore, God->Divinity));

	TestEqual(TEXT("★ 还回去的量正确"), Returned, 15.0f, 0.001f);
	TestEqual(TEXT("★★ 神性真的回到了神身上"),
		God->Divinity, GodDivBefore + 15.0f, 0.001f);
	TestEqual(TEXT("★ 信徒体内神性相应减少"),
		Person->BoundReason, HeldBefore - 15.0f, 0.001f);

	// ⚠️⚠️ 绑定它的那份理性**回犹格，不回个人**
	//    ⭐ 与失控外泄同一条规矩；否则"还神性"会变成白嫖理性的手段。
	TestEqual(
		TEXT("★★ 绑定的理性**回到犹格**，不是回到这个人 ——"
			 "否则「把神性还回去」就成了白嫖理性的手段"),
		World.GetReasonPool().GetAvailable(), PoolBefore + 15.0f, 0.001f);

	TestTrue(TEXT("★★ 反向流动同样守恒"),
		XWTitheTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	// --- ⚠️ 还不了超过身上有的 ---
	{
		const float Have = World.GetEntities().FindPerson(Handle)->BoundReason;
		const float Over = World.ReturnDivinityToGod(Handle, GodHandle, Have + 1000.0f);
		TestEqual(TEXT("★ 最多只能还掉身上有的那些"), Over, Have, 0.001f);
		TestEqual(TEXT("★ 身上归零"),
			World.GetEntities().FindPerson(Handle)->BoundReason, 0.0f, 0.001f);
	}

	// --- ⚠️ 神也分不出它没有的 ---
	{
		FGod* Mutable = World.GetGods().Find(GodHandle);
		Mutable->Divinity = 5.0f;

		XWTitheTest::Fund(World, Handle, 100.0f);
		World.GrantDivinityFromGod(GodHandle, Handle, 999.0f);

		TestEqual(TEXT("★ 神最多分出它真有的那些，不会分成负数"),
			World.GetGods().Find(GodHandle)->Divinity, 0.0f, 0.001f);
	}

	TestTrue(TEXT("★★ 边界情况下守恒依然成立"),
		XWTitheTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
