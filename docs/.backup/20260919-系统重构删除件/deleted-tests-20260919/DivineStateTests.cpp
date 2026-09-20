// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/DivineState.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 神的状态机 + 特质分化 + 神谕（M6.2）
 * ============================================================================
 *
 * ⭐⭐ 这一步真正要守住的是三条：
 *
 *   1. **实体不重建**（L5-3）。神从旧日走到古神，是同一个东西变了状态，
 *      不是删掉一个再造一个 —— 否则「驯化」就只是换了张皮。
 *
 *   2. **特质只在旧日→古神那一刻分化出来**，而且**有限**。
 *      ⚠️ 天使之王必须容纳特质才能晋升（M6.5），
 *         所以这条断了，整条晋升链就是一段「绿着但永远走不到」的代码 ——
 *         那种病已经栽过四次（金币来源、生产队列、解锁检查、魅力度脏标记）。
 *
 *   3. **神谕真的要有人付理性**，而且这笔理性**回到犹格的池子**。
 *      ⭐ 这让「神的理性程度 = 语言能力」从叙事变成机制：
 *         旧日不是台词写得少，是**每说一句话都得有人付账**。
 *
 * ⚠️ 因此这里特意去查**语言的来源库**，而不只是「取到了非空字符串」——
 *    取到字符串证明不了状态机在起作用。
 * ============================================================================
 */

namespace XWDivineTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260902)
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

	/** ⭐ 找一位**有信徒文明**的神 —— 无主之神没有地方可以让化身站上去 */
	static FGodHandle FirstOwnedGod(const FXWWorld& World)
	{
		FGodHandle Result;
		World.GetGods().ForEachGod(
			[&Result](FGodHandle Handle, const FGod& God)
			{
				if (!Result.IsSet()
					&& God.BelieverCivilization.IsSet()
					&& God.State != EGodState::Fallen)
				{
					Result = Handle;
				}
			});
		return Result;
	}

	/**
	 * ⭐⭐ 给这位神的信徒文明**建一座首都**。
	 *
	 * ⚠️⚠️ 古神的化身**只降临在首都**（2026-09-04 用户定）——
	 *    用户的理由：「怎么可能有没有首都的文明，文明有城就肯定有首都，
	 *    没城文明就不存在了」。
	 *
	 * ⭐ 所以"没有首都"不是要优雅降级的常规情况，是个**不该发生的状态**；
	 *    ⚠️ 那也就意味着**测试必须自己把首都种出来**，
	 *       不能指望世界初始化刚好给它一座城 ——
	 *       ⭐ 「测试不该指望地图刚好给它想要的局面」，这条已经栽过几次了。
	 */
	static FCityHandle FoundCapitalFor(FXWWorld& World, FGodHandle GodHandle)
	{
		const FGod* God = World.GetGods().Find(GodHandle);
		if (!God || !God->BelieverCivilization.IsSet()) { return FCityHandle(); }

		const FCivilizationHandle CivHandle = God->BelieverCivilization;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return FCityHandle(); }

		// ⚠️ 建城要**足够多的人站在同一格**（`RequiredFounders`）——
		//    ⭐ 世界初始化把人撒开了，所以得先把他们聚到一处。
		//    ⚠️ 而且不是每一格都能建城（`IsValidCitySite`），
		//       所以逐个候选点试过去，别赌第一个人脚下正好合适。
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

	/** 该神所属文明里的一个人 —— 拿来当倾听者 */
	static FPersonHandle FirstBeliever(const FXWWorld& World, FGodHandle GodHandle)
	{
		const FGod* God = World.GetGods().Find(GodHandle);
		if (!God) { return FPersonHandle(); }

		const FCivilization* Civ =
			World.GetEntities().FindCivilization(God->BelieverCivilization);
		if (!Civ || Civ->People.Num() == 0) { return FPersonHandle(); }

		return Civ->People[0];
	}

	/**
	 * ⚠️ 给人发理性**必须从池子里取**，不能凭空写。
	 *    凭空写的话守恒断言就变成了自欺欺人 —— 它会一直是绿的。
	 */
	static void FundReason(FXWWorld& World, FPersonHandle Handle, float Amount)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return; }

		const float Got = World.GetReasonPool().Withdraw(Amount);
		Person->ReasonCapacity = FMath::Max(Person->ReasonCapacity, Got + 10.0f);
		Person->CurrentReason += Got;
	}

	/**
	 * ⚠️⚠️ 抽干一个人的理性也**必须还给池子** ——
	 *    直接写 `CurrentReason = 0` 会把那笔理性凭空抹掉，
	 *    ⭐ 于是守恒断言从此永远是红的（或者更糟：永远是绿的）。
	 *
	 *    上面 FundReason 的注释写的是同一条规则，我却在**扣**的方向上犯了。
	 *    ⭐ 守恒是双向的：发要从池子发，扣要往池子扣。
	 */
	static void DrainReason(FXWWorld& World, FPersonHandle Handle)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return; }

		World.GetReasonPool().Deposit(Person->CurrentReason);
		Person->CurrentReason = 0.0f;
	}

	static float Audit(const FXWWorld& World)
	{
		return World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 状态机演进 —— 且**实体不重建**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGodStateMachineTest,
	"XW.Divine.StateMachine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGodStateMachineTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	const FGodHandle Handle = XWDivineTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在**首都** —— 测试自己把它种出来（M6.2-4）
	// ⚠️ 建不成就当场失败：静默跳过的话，后面"没有化身"会看起来像实现的 bug
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWDivineTest::FoundCapitalFor(World, Handle).IsSet())) { return false; }

	// --- ⭐ 把「这是同一个东西」的证据先抄下来 ---
	FString Name;
	FName   Pathway;
	FVector Position;
	int32   GodCountBefore = 0;
	{
		const FGod* God = World.GetGods().Find(Handle);
		Name     = God->Name;
		Pathway  = God->Pathway;
		Position = God->PantheonPosition;

		TArray<FGodHandle> All;
		World.GetGods().GetAllGods(All);
		GodCountBefore = All.Num();

		TestEqual(TEXT("★ 神一开始是旧日"),
			(int32)God->State, (int32)EGodState::Outer);
	}

	// ⭐⭐ 状态由**清醒度 = 理性/神性**决定（M6.2-2）——
	//    ⚠️ 门槛是**浮动**的，所以这里固定住神性、只动理性。
	const float Div = 1000.0f;
	World.GetGods().Find(Handle)->Divinity = Div;

	auto SetLucidity = [&World, Handle, Div](float Ratio)
	{
		World.GetGods().Find(Handle)->Reason = Div * Ratio;
	};

	// --- 比值很低 → 还是旧日 ---
	SetLucidity(0.1f);
	XWDivineState::TickGodStates(World);
	TestEqual(TEXT("★ 比值 0.1（档 0）→ 旧日"),
		(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Outer);

	// --- ⚠️ 档位在动，但状态还是旧日 ---
	//     ⭐ **没有「有限理性」这个档位**（2026-09-04 用户更正）——
	//        细粒度全在九档上，状态这层只回答「成为古神了没有」。
	SetLucidity(0.5f);
	XWDivineState::TickGodStates(World);
	TestEqual(TEXT("★ 档位确实是 4"),
		World.GetGods().Find(Handle)->GetLucidityTier(), 4);
	TestEqual(TEXT("★★ 但状态仍是旧日 —— 中间态不存在"),
		(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Outer);

	// --- ⚠️ 差一点点**不算**古神 ---
	SetLucidity(0.99f);
	XWDivineState::TickGodStates(World);
	TestEqual(TEXT("★★ 比值 0.99 还不是古神 —— 古神线是「理性等于神性」"),
		(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Outer);
	TestEqual(TEXT("★★ 0.99 必须落在档 7，不能溜进档 8"),
		World.GetGods().Find(Handle)->GetLucidityTier(), 7);

	// --- ⭐ 理性追平神性 → 古神 ---
	SetLucidity(1.0f);
	TestTrue(TEXT("这一回合有神变了状态"), XWDivineState::TickGodStates(World) > 0);
	TestEqual(TEXT("★★ 理性 = 神性 → 古神（用户定）"),
		(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Elder);
	TestEqual(TEXT("★ 档位是顶档 8"),
		World.GetGods().Find(Handle)->GetLucidityTier(), 8);

	// --- ⭐⭐ 门槛浮动 → 而**退下来就是自爆** ---
	//     ⚠️ 没有中间态之后这条很干脆：古神一退就是旧日，回不来了。
	//     ⭐ 详细的自爆行为在 XW.Divine.Burnout 里测。
	{
		TestTrue(TEXT("先确认它此刻走在地上"),
			World.GetGods().Find(Handle)->Avatar.IsSet());

		World.GetGods().Find(Handle)->Divinity = Div * 1.5f;   // 比值 0.67 → 档 5
		XWDivineState::TickGodStates(World);

		TestEqual(TEXT("★★ 神性回涨 → 跌回旧日（成为古神不是一次性的成就）"),
			(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Outer);
		TestTrue (TEXT("★★ 而这就是**自爆**"),
			World.GetGods().Find(Handle)->bBurnedOut);

		// ⚠️ 退档时化身要从地图上撤走 —— 「行走于大地」是古神独有的
		TestFalse(TEXT("★★ 退档后化身**不该还站在地图上**"),
			World.GetGods().Find(Handle)->Avatar.IsSet());

		// ⭐ 但特质**不收回** —— 分出去的东西收不回来
		TestTrue(TEXT("★★ 已分化的特质**留着** —— 很可能正被天使之王容纳着"),
			XWItems::CountTraits(World) > 0);
	}

	// --- ⭐⭐ 全程是**同一个实体** ---
	{
		const FGod* God = World.GetGods().Find(Handle);
		if (!TestNotNull(TEXT("★★ 旧句柄走完全程依然有效 —— 实体没有被重建"), God))
		{
			return false;
		}

		TestEqual(TEXT("★★ 名字没变"), God->Name, Name);
		TestTrue (TEXT("★★ 途径没变"), God->Pathway == Pathway);
		TestTrue (TEXT("★★ 星空谱上的方位没变 —— 驯化不会把神挪到别处"),
			God->PantheonPosition.Equals(Position, 0.001f));

		TArray<FGodHandle> All;
		World.GetGods().GetAllGods(All);
		TestEqual(TEXT("★★ 神的总数没变 —— 不是「删一个造一个」"),
			All.Num(), GodCountBefore);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 1b. ⭐⭐ 清醒度九档 —— 与时代**同刻度**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWLucidityTierTest,
	"XW.Divine.LucidityTier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLucidityTierTest::RunTest(const FString& Parameters)
{
	// ⭐⭐ 档位数**必须等于时代数** —— 这就是「同刻度对照」的全部意思。
	//    ⚠️ 两把尺子一旦错开，「文明进了工业时代而神还在远古档」这句话
	//       就不再有意义了，而且**不会有任何东西报错**。
	TestEqual(TEXT("★★ 清醒度档位数 = 时代数（九档）"), GetEraCount(), 9);

	FGod God;
	God.Divinity = 1000.0f;

	auto TierAt = [&God](float Ratio)
	{
		God.Reason = God.Divinity * Ratio;
		return God.GetLucidityTier();
	};

	TestEqual(TEXT("比值 0.00 → 档 0"), TierAt(0.00f), 0);
	TestEqual(TEXT("比值 0.10 → 档 0"), TierAt(0.10f), 0);
	TestEqual(TEXT("比值 0.13 → 档 1"), TierAt(0.13f), 1);
	TestEqual(TEXT("★ 比值 0.50 → 档 4（有限理性的入口）"), TierAt(0.50f), 4);
	TestEqual(TEXT("比值 0.80 → 档 6"), TierAt(0.80f), 6);
	TestEqual(TEXT("★★ 比值 0.99 → 档 7 —— ⚠️ 不能溜进顶档"), TierAt(0.99f), 7);
	TestEqual(TEXT("★★ 比值 1.00 → 档 8（古神线）"), TierAt(1.00f), 8);
	TestEqual(TEXT("★ 比值 3.00 仍是档 8 —— 顶档之上继续变强，但没有第 9 档"),
		TierAt(3.00f), 8);

	// ⚠️⚠️ 神性为 0 是个真实的边界
	{
		FGod Empty;
		Empty.Divinity = 0.0f;
		Empty.Reason = 0.0f;
		TestEqual(
			TEXT("★★ 神性为 0 → 顶档。⚠️ 所以开局**必须**给神赋神性，"
				 "否则所有神一上来就是古神，而且不会报任何错"),
			Empty.GetLucidityTier(), 8);
	}

	// --- ⭐ 档位 → 状态 ---
	TestEqual(TEXT("档 0 → 旧日"), (int32)GetGodStateForTier(0), (int32)EGodState::Outer);
	TestEqual(TEXT("档 3 → 旧日"), (int32)GetGodStateForTier(3), (int32)EGodState::Outer);
	TestEqual(TEXT("★ 档 4 → 仍是旧日"), (int32)GetGodStateForTier(4), (int32)EGodState::Outer);
	TestEqual(TEXT("档 7 → 仍是旧日"), (int32)GetGodStateForTier(7), (int32)EGodState::Outer);
	TestEqual(TEXT("★★ 档 8 → 古神"), (int32)GetGodStateForTier(8), (int32)EGodState::Elder);

	// ⚠️⚠️ **没有「有限理性」这个档位**（2026-09-04 用户更正）——
	//    ⭐ 它原本只是个描述用语，我却把它当成了机制档位。
	TestEqual(TEXT("★★ 状态只有三个：旧日 / 古神 / 陨落"),
		(int32)EGodState::Num, 3);

	// --- ⭐⭐ 神谕任务性质**三档**，每档正好覆盖三个时代 ---
	TestEqual(TEXT("档 0 → 原始"),
		(int32)GetOracleDispositionForTier(0), (int32)EOracleDisposition::Primal);
	TestEqual(TEXT("★★ 档 2 → 原始（⚠️ 什么都不在意，包括响动）"),
		(int32)GetOracleDispositionForTier(2), (int32)EOracleDisposition::Primal);
	TestEqual(TEXT("★ 档 3 → 收敛"),
		(int32)GetOracleDispositionForTier(3), (int32)EOracleDisposition::Restrained);
	TestEqual(TEXT("档 5 → 收敛"),
		(int32)GetOracleDispositionForTier(5), (int32)EOracleDisposition::Restrained);
	TestEqual(TEXT("★★ 档 6 → 权衡（顾及响动 / 其他神 / 犹格的态度）"),
		(int32)GetOracleDispositionForTier(6), (int32)EOracleDisposition::Deliberate);
	TestEqual(TEXT("档 8 → 权衡"),
		(int32)GetOracleDispositionForTier(8), (int32)EOracleDisposition::Deliberate);

	// ⭐ 三档必须**正好三三分**（用户定：每档对标三个时代）
	{
		int32 Counts[(int32)EOracleDisposition::Num] = { 0 };
		for (int32 Tier = 0; Tier < GetEraCount(); ++Tier)
		{
			++Counts[(int32)GetOracleDispositionForTier(Tier)];
		}
		for (int32 Index = 0; Index < (int32)EOracleDisposition::Num; ++Index)
		{
			TestEqual(
				FString::Printf(TEXT("★★ 第 %d 档任务性质应当覆盖恰好 3 个时代"), Index),
				Counts[Index], 3);
		}
	}

	// --- ⭐⭐ 语言五阶 ---
	TestEqual(TEXT("档 0 → 嘶吼"),
		(int32)GetGodSpeechForTier(0), (int32)EGodSpeech::Roar);
	TestEqual(TEXT("档 2 → 字符般的话语"),
		(int32)GetGodSpeechForTier(2), (int32)EGodSpeech::Glyphs);
	TestEqual(TEXT("档 4 → 几个单词"),
		(int32)GetGodSpeechForTier(4), (int32)EGodSpeech::Words);
	TestEqual(TEXT("档 6 → 短句"),
		(int32)GetGodSpeechForTier(6), (int32)EGodSpeech::ShortSentence);
	TestEqual(TEXT("★★ 档 8 → 像正常人类（⚠️ 只有这一阶需要 LLM）"),
		(int32)GetGodSpeechForTier(8), (int32)EGodSpeech::Conversation);

	// ⭐ 五阶必须**每一阶都用得到** —— 有一阶永远取不到就是白写的内容
	{
		TSet<int32> Reached;
		for (int32 Tier = 0; Tier < GetEraCount(); ++Tier)
		{
			Reached.Add((int32)GetGodSpeechForTier(Tier));
		}
		TestEqual(TEXT("★★ 九档摊下来，五阶语言**一阶都不落空**"),
			Reached.Num(), (int32)EGodSpeech::Num);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 1c. ⚠️⚠️ 自爆：古神跌回旧日就**回不来了**，且开始死亡倒计时
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGodBurnoutTest,
	"XW.Divine.Burnout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGodBurnoutTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	const FGodHandle Handle = XWDivineTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位神"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在**首都** —— 测试自己把它种出来（M6.2-4）
	// ⚠️ 建不成就当场失败：静默跳过的话，后面"没有化身"会看起来像实现的 bug
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWDivineTest::FoundCapitalFor(World, Handle).IsSet())) { return false; }

	World.DivineStateParams.BurnoutCountdownTurns = 3;   // 缩短，好测

	const float Div = 1000.0f;
	auto Set = [&World, Handle](float Divinity, float Reason)
	{
		FGod* God = World.GetGods().Find(Handle);
		God->Divinity = Divinity;
		God->Reason   = Reason;
	};

	// --- 先养成古神 ---
	Set(Div, Div);
	XWDivineState::TickGodStates(World);
	if (!TestEqual(TEXT("先成为古神"),
		(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Elder))
	{
		return false;
	}
	const int32 TraitsAfterAscend = XWItems::CountTraits(World);

	// --- ⭐⭐ 一次吞下大量神性 → 比值崩塌 → 跌回旧日 ---
	//     ⚠️ 这正是 L5-3 那个「同归于尽」事件雏形的机制底座。
	Set(Div * 20.0f, Div);   // 比值 0.05 → 档 0
	XWDivineState::TickGodStates(World);

	{
		const FGod* God = World.GetGods().Find(Handle);
		TestEqual(TEXT("★★ 跌回旧日"), (int32)God->State, (int32)EGodState::Outer);
		TestTrue (TEXT("★★ 这是**自爆**"), God->bBurnedOut);
		TestTrue (TEXT("★★ 死亡倒计时已经开始"), God->DeathCountdown > 0);
		TestFalse(TEXT("★★ 它**再也不能成为古神**"), God->CanBecomeElder());
		TestFalse(TEXT("★ 化身已从地图上撤走"), God->Avatar.IsSet());

		AddInfo(FString::Printf(TEXT("    %s 自爆，还剩 %d 回合"),
			*God->Name, God->DeathCountdown));
	}

	// --- ⚠️⚠️ 把理性灌回去也回不来 ---
	Set(Div, Div * 5.0f);   // 比值 5.0，远超古神线
	XWDivineState::TickGodStates(World);

	{
		const FGod* God = World.GetGods().Find(Handle);
		TestNotEqual(
			TEXT("★★ 灌回理性也**回不到古神** —— 自爆是不可逆的（用户定）"),
			(int32)God->State, (int32)EGodState::Elder);
		TestEqual(TEXT("★ 它就停在旧日，等着倒计时走完"),
			(int32)God->State, (int32)EGodState::Outer);
	}

	// --- ⚠️ 特质不会因为升降而变多 ---
	TestEqual(
		TEXT("★★ 一升一降之后特质数没变 —— 否则「特质有限」就废了，"
			 "而且天使之王的名额会**悄悄**变多"),
		XWItems::CountTraits(World), TraitsAfterAscend);

	// --- ⭐ 倒计时走完 → 陨落 ---
	{
		// ⚠️ 上面「灌回理性」那一步也走了一次结算，倒计时已经先走掉一格 ——
		//    ⭐ 所以这里从**当前剩余值**开始数，别去数循环跑了几圈。
		const int32 Remaining = World.GetGods().Find(Handle)->DeathCountdown;

		int32 Ticks = 0;
		while (World.GetGods().Find(Handle)->State != EGodState::Fallen && Ticks < 10)
		{
			XWDivineState::TickGodStates(World);
			++Ticks;
		}

		TestEqual(TEXT("★★ 倒计时走完 → 陨落"),
			(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Fallen);
		TestEqual(TEXT("★ 剩几回合就正好再走几回合 —— 不多不少"), Ticks, Remaining);

		AddInfo(FString::Printf(
			TEXT("    自爆时倒计时 %d，其中 1 格在上一步走掉，剩 %d 格 → 再 %d 回合陨落"),
			World.DivineStateParams.BurnoutCountdownTurns, Remaining, Ticks));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 不同状态取到的语言**来源库**不同
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGodSpeechTest,
	"XW.Divine.Speech",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGodSpeechTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	const FGodHandle Handle = XWDivineTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位神"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在**首都** —— 测试自己把它种出来（M6.2-4）
	// ⚠️ 建不成就当场失败：静默跳过的话，后面"没有化身"会看起来像实现的 bug
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWDivineTest::FoundCapitalFor(World, Handle).IsSet())) { return false; }

	FGod* God = World.GetGods().Find(Handle);
	FRandomStream Stream(12345);

	God->Divinity = 1000.0f;

	// ⚠️ 只断言「取到了非空字符串」是**测不出档位的** ——
	//    五阶都能返回非空。所以这里比对的是**来源库**。
	//
	// ⭐ 语言来自**清醒度档位**（M6.2-2），所以这里动的是比值，不是状态字段。
	auto Collect = [&](int32 Tier)
	{
		God->Reason = God->Divinity * ((float)Tier / 8.0f);
		if (Tier >= 8) { God->Reason = God->Divinity; }

		TSet<FString> Lines;
		for (int32 Index = 0; Index < 80; ++Index)
		{
			Lines.Add(XWDivineState::GetGodUtterance(*God, Stream));
		}
		return Lines;
	};

	const TSet<FString> Roar   = Collect(0);   // 嘶吼
	const TSet<FString> Glyphs = Collect(2);   // 字符般的话语
	const TSet<FString> Words  = Collect(4);   // 几个单词
	const TSet<FString> Short  = Collect(6);   // 短句
	const TSet<FString> Elder  = Collect(8);   // 像正常人类

	AddInfo(FString::Printf(TEXT("    嘶吼 %d｜字符 %d｜单词 %d｜短句 %d"),
		Roar.Num(), Glyphs.Num(), Words.Num(), Short.Num()));
	AddInfo(FString::Printf(TEXT("    古神：%s"), **Elder.CreateConstIterator()));

	TestTrue(TEXT("★ 嘶吼库不止一条"),  Roar.Num()   > 1);
	TestTrue(TEXT("★ 字符库不止一条"),  Glyphs.Num() > 1);
	TestTrue(TEXT("★ 单词库不止一条"),  Words.Num()  > 1);
	TestTrue(TEXT("★ 短句库不止一条"),  Short.Num()  > 1);

	// ⭐⭐ 五个来源必须**两两不相交** —— 这才证明档位真的换了来源
	const TArray<const TSet<FString>*> All = { &Roar, &Glyphs, &Words, &Short, &Elder };
	for (int32 A = 0; A < All.Num(); ++A)
	{
		for (int32 B = A + 1; B < All.Num(); ++B)
		{
			TestEqual(
				FString::Printf(TEXT("★★ 第 %d 阶与第 %d 阶的台词库不能有重合 ——"
									 "否则换档换了个寂寞"), A, B),
				All[A]->Intersect(*All[B]).Num(), 0);
		}
	}

	// ⭐ 古神那句里带着神的名字 —— 它是**在跟你说话**，不是在自言自语
	TestTrue(TEXT("★ 古神会指名道姓地对话"),
		(*Elder.CreateConstIterator()).Contains(God->Name));

	// ⚠️⚠️ 「字符一样的话语」**不是噪音**（2026-09-04 用户更正）——
	//    ⭐ 神的话本身有意义，只是人类读不懂。
	//       所以每条都得留着"它有结构"的痕迹，将来才解读得了。
	for (const FString& Line : Glyphs)
	{
		TestTrue(
			TEXT("★★ 字符阶的每一条都要留下「它是有意义的」的痕迹 ——"
				 "写成纯乱码，就把「将来能解读」那条路提前堵死了"),
			Line.Contains(TEXT("——")));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 特质：旧日→古神那一刻分化，而且**有限**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivineTraitTest,
	"XW.Divine.Traits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivineTraitTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	// ⚠️⚠️ 开局**一份特质都不该有** ——
	//    「没有古神就没有天使之王」这条硬天花板全靠这一点。
	TestEqual(TEXT("★★ 开局没有任何特质 —— 没有古神就没有天使之王"),
		XWItems::CountTraits(World), 0);

	const FGodHandle Handle = XWDivineTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位神"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在**首都** —— 测试自己把它种出来（M6.2-4）
	// ⚠️ 建不成就当场失败：静默跳过的话，后面"没有化身"会看起来像实现的 bug
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWDivineTest::FoundCapitalFor(World, Handle).IsSet())) { return false; }

	const int32 Expected = World.DivineStateParams.TraitsPerGod;

	const int32 Spawned = XWDivineState::AscendToElder(Handle, World);
	TestEqual(TEXT("★★ 晋升古神时真的分化出了特质"), Spawned, Expected);
	TestEqual(TEXT("★★ 特质进了世界的账本"), XWItems::CountTraits(World), Expected);

	TArray<FItemHandle> AllTraits;
	XWItems::GetAllTraits(World, AllTraits);

	for (FItemHandle Each : AllTraits)
	{
		const FItemInstance& Trait = *World.Items.Find(Each);
		TestTrue(TEXT("★ 每份特质都记得自己出自哪位神 —— 决定它属于哪条途径"),
			Trait.SourceGod.IsSet());
		TestFalse(TEXT("★★⭐ 刚分化出来的特质**不是「可抢」** —— "
			"⚠️⚠️ M7.5 起它默认存进**信徒文明的首都**（用户定：特质是道具）。"
			"⭐ 不存的话它一诞生就无主，⚠️ 那位神的信徒反倒要去抢自己的东西"),
			Trait.Where.IsUnowned());

		TestEqual(TEXT("★★ 它躺在某座城的国库里"),
			(int32)Trait.Where.Place, (int32)EItemPlace::City);
		TestNotEqual(TEXT("★ 还没有人容纳它"),
			(int32)Trait.Where.Place, (int32)EItemPlace::Contained);
	}

	// --- ⚠️ 再升一次不能再分化一批出来 ---
	const int32 Again = XWDivineState::AscendToElder(Handle, World);
	TestEqual(TEXT("★★ 已是古神就不再分化 —— 否则特质根本不「有限」"), Again, 0);
	TestEqual(TEXT("★★ 账本上的特质数没变"), XWItems::CountTraits(World), Expected);

	// --- ⭐ 特质会被抢光 ---
	TArray<FItemHandle> Available;
	XWDivineState::GetAvailableTraits(World, Available);
	TestEqual(TEXT("★★⭐ 一开始**一份都不「可抢」** —— ⚠️ 它们都在首都里；"
		"⭐ 想要就得去抢（M7.5 起「可抢」= 没人容纳、没人拿着、也不在任何城里）"),
		Available.Num(), 0);

	// --- ⭐⭐ 「可抢」= 从城里被拿出来了（M7.5）---
	//
	//   ⚠️ 旧版本这里直接给 `Holder` 赋值就算"被抢走"。
	//   ⭐ 道具化之后要先把它从国库里取出来，⚠️ 那才是真正的"抢"。
	const FPersonHandle Taker = XWDivineTest::FirstBeliever(World, Handle);
	if (TestTrue(TEXT("得有个人来容纳它"), Taker.IsSet()))
	{
		// ⭐ 把两份都从城里拿出来 —— ⚠️ 现在它们才是"可抢"的
		for (FItemHandle Each : AllTraits)
		{
			XWItems::MoveTo(World, Each, FItemLocation());
		}

		XWDivineState::GetAvailableTraits(World, Available);
		TestEqual(TEXT("★★⭐ 从国库里拿出来之后，它们才变成**可抢**"),
			Available.Num(), Expected);

		XWItems::MoveTo(World, AllTraits[0], FItemLocation::ContainedBy(Taker));

		XWDivineState::GetAvailableTraits(World, Available);
		TestEqual(TEXT("★★ 被人容纳之后就少一份 —— 「抢夺特质」有了物质基础"),
			Available.Num(), Expected - 1);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 古神**行走于大地**：是地图上的一个 FPerson
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWElderWalksTest,
	"XW.Divine.ElderWalks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWElderWalksTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	const FGodHandle Handle = XWDivineTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在**首都** —— 测试自己把它种出来（M6.2-4）
	// ⚠️ 建不成就当场失败：静默跳过的话，后面"没有化身"会看起来像实现的 bug
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWDivineTest::FoundCapitalFor(World, Handle).IsSet())) { return false; }

	TestFalse(TEXT("★ 旧日不在地图上"), World.GetGods().Find(Handle)->Avatar.IsSet());

	const int32 PeopleBefore = World.GetEntities().GetPersonCount();

	XWDivineState::AscendToElder(Handle, World);

	const FGod* God = World.GetGods().Find(Handle);
	if (!TestTrue(TEXT("★★ 古神有了化身"), God->Avatar.IsSet())) { return false; }

	TestEqual(TEXT("★ 世界上多了一个人"),
		World.GetEntities().GetPersonCount(), PeopleBefore + 1);

	const FPerson* Avatar = World.GetEntities().FindPerson(God->Avatar);
	if (!TestNotNull(TEXT("★★ 化身是一个真的 FPerson —— 复用统一的人实体"), Avatar))
	{
		return false;
	}

	TestEqual(TEXT("★★ 化身的序列是「神」"),
		(int32)Avatar->Rank, (int32)ESequenceRank::God);
	TestEqual(TEXT("★ 化身叫神的名字"), Avatar->Name, God->Name);
	TestTrue (TEXT("★★ 古神**站在地图上** —— 它能走、能被看见、能被杀"),
		Avatar->IsOnMap());
	TestTrue (TEXT("★ 化身属于信徒文明"),
		Avatar->Civilization == God->BelieverCivilization);

	AddInfo(FString::Printf(TEXT("    %s 降临于地块 %d"), *Avatar->Name, Avatar->TileIndex));

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐⭐ 神谕：要有人付理性，而且**这笔理性回到犹格的池子**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOracleTest,
	"XW.Divine.Oracle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOracleTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	const FGodHandle GodHandle = XWDivineTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位神"), GodHandle.IsSet())) { return false; }

	// ⭐ 化身只降临在**首都** —— 测试自己把它种出来（M6.2-4）
	// ⚠️ 建不成就当场失败：静默跳过的话，后面"没有化身"会看起来像实现的 bug
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWDivineTest::FoundCapitalFor(World, GodHandle).IsSet())) { return false; }

	const FPersonHandle Listener = XWDivineTest::FirstBeliever(World, GodHandle);
	if (!TestTrue(TEXT("先得有一个倾听者"), Listener.IsSet())) { return false; }

	FDivineStateParams& Params = World.DivineStateParams;
	Params.OracleAppeasementEvery = 0;   // 这一段先不掺安抚物

	// --- ⏳ 不在献祭窗口里，说不出话 ---
	//     ⚠️ 这是**占位**的窗口（M11 换成真的献祭系统）
	Params.SacrificeWindowEvery = 100000;   // 1 % 100000 != 0 → 窗口关着
	{
		const FOracleOutcome Out =
			XWDivineState::SpeakOracle(GodHandle, Listener, World);
		TestEqual(TEXT("★ 不在献祭窗口里就降不了神谕"),
			(int32)Out.Result, (int32)EOracleResult::NoSacrificeWindow);
		TestTrue(TEXT("★ 失败时不该有台词漏出来"), Out.Text.IsEmpty());
	}

	Params.SacrificeWindowEvery = 1;        // 窗口常开，专心测代价

	// --- ⚠️ 理性不够，付不起 ---
	//     ⭐ 开局就先验一次守恒，**基线是绿的**才有资格谈后面的增量。
	TestTrue(TEXT("★★ 开局理性就该是守恒的"),
		XWDivineTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	XWDivineTest::DrainReason(World, Listener);
	TestEqual(TEXT("★ 理性不够就降不了神谕"),
		(int32)XWDivineState::SpeakOracle(GodHandle, Listener, World).Result,
		(int32)EOracleResult::NotEnoughReason);

	// --- ⭐⭐ 正常降一次：**1 : 1.25** ---
	//     1 份回犹格的池子，0.25 份流向这位神。
	XWDivineTest::FundReason(World, Listener, 100.0f);

	const float Rate   = World.StrainParams.DivineTitheRate;
	const float Listen = Params.OracleReasonCost;
	const float ToGod  = Listen * Rate;

	const float AuditBefore  = XWDivineTest::Audit(World);
	const float ReasonBefore = World.GetEntities().FindPerson(Listener)->CurrentReason;
	const float PoolBefore   = World.GetReasonPool().GetAvailable();
	const float GodBefore    = World.GetGods().Find(GodHandle)->Reason;

	FOracleOutcome Out = XWDivineState::SpeakOracle(GodHandle, Listener, World);

	TestEqual(TEXT("★★ 神谕降下了"), (int32)Out.Result, (int32)EOracleResult::Ok);
	TestFalse(TEXT("★ 神说了话"), Out.Text.IsEmpty());

	// ⭐⭐ **神谕是下给整个文明的任务**（2026-09-04 用户定）
	TestTrue(TEXT("★★ 神谕有**下达的对象** —— 它是文明级的，不是对个人说的"),
		Out.TargetCivilization.IsSet());
	TestTrue(TEXT("★★ 下给的正是它的信徒文明"),
		Out.TargetCivilization == World.GetGods().Find(GodHandle)->BelieverCivilization);
	TestFalse(TEXT("★ 带着一份（⏳ 占位的）任务描述"), Out.TaskBrief.IsEmpty());

	// ⭐⭐ 旧日下的任务是**原始**的 —— ⚠️ 它什么都不在意，包括响动
	TestEqual(TEXT("★★ 零理性的旧日下的是**原始**任务（讨伐/扩张/献祭生命）"),
		(int32)Out.Disposition, (int32)EOracleDisposition::Primal);

	const float ReasonAfter = World.GetEntities().FindPerson(Listener)->CurrentReason;
	const float PoolAfter   = World.GetReasonPool().GetAvailable();
	const float GodAfter    = World.GetGods().Find(GodHandle)->Reason;

	AddInfo(FString::Printf(
		TEXT("    倾听者 %.2f → %.2f｜池子 %.2f → %.2f｜神的理性 %.2f → %.2f"),
		ReasonBefore, ReasonAfter, PoolBefore, PoolAfter, GodBefore, GodAfter));
	AddInfo(FString::Printf(TEXT("    「%s」→ %s：%s"), *Out.Text,
		GetOracleDispositionName(Out.Disposition), *Out.TaskBrief));

	TestEqual(TEXT("★★ 倾听者付的是 **1.25 倍**"),
		ReasonAfter, ReasonBefore - (Listen + ToGod), 0.001f);

	// ⚠️⚠️ 关键的一条：**不是凭空消失，是回到了犹格那里**
	//    ⭐ 于是「听神说话」本身就在把这个世界推向疯狂。
	TestEqual(TEXT("★★ 用来倾听的那 1 份**回到了犹格的池子**"),
		PoolAfter, PoolBefore + Listen, 0.001f);

	// ⭐⭐ 而那 0.25 份进了神 —— **听神说话本身就在驯化它**
	TestEqual(TEXT("★★ 那 0.25 份**流向了神** —— 听它说话也在驯化它"),
		GodAfter, GodBefore + ToGod, 0.001f);

	TestTrue(TEXT("★★ 降神谕全程理性守恒"),
		XWDivineTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());
	TestTrue(TEXT("★ 降神谕没有把守恒误差做大"),
		XWDivineTest::Audit(World) <= AuditBefore + 0.001f);

	// --- ⚠️ 每隔几次还要一件安抚物 ---
	Params.OracleAppeasementEvery = 1;   // 每次都要
	TestEqual(TEXT("★ 没有安抚物就降不了这一次"),
		(int32)XWDivineState::SpeakOracle(GodHandle, Listener, World).Result,
		(int32)EOracleResult::NeedsAppeasement);

	{
		// ⚠️ 安抚物里凝固的理性同样出自池子 —— 否则守恒断言又变成自欺欺人
		FItemInstance Item;
		Item.DefId = TEXT("Appeasement.Generic");
		Item.StoredReason = World.GetReasonPool().Withdraw(25.0f);
		XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::OnPerson(Listener));
	}

	const float PoolBeforeItem = World.GetReasonPool().GetAvailable();

	TestEqual(TEXT("★ 有安抚物就能降"),
		(int32)XWDivineState::SpeakOracle(GodHandle, Listener, World).Result,
		(int32)EOracleResult::Ok);

	TestEqual(TEXT("★★ 安抚物被消耗掉了"),
		XWItems::CountCarriedBy(World, Listener), 0);

	// 消耗掉的那件里凝固的 25 点也要还回池子，一点都不能少
	TestEqual(TEXT("★★ 安抚物里凝固的理性也回到了池子"),
		World.GetReasonPool().GetAvailable(),
		PoolBeforeItem + Listen + 25.0f, 0.001f);

	TestTrue(TEXT("★★ 消耗安抚物之后理性依然守恒"),
		XWDivineTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	// --- ⚠️⚠️ **古神降神谕也要付**（2026-09-04 用户更正）---
	//
	//   ⭐ 我先前实现成"古神免费"，把**神谕**和**闲聊**混成了一件事。
	//      免费的是闲聊，不是神谕。
	{
		Params.OracleAppeasementEvery = 0;
		Params.SacrificeWindowEvery = 100000;   // 窗口关着

		FGod* God = World.GetGods().Find(GodHandle);
		God->Divinity = 100.0f;
		God->Reason = 100.0f;                   // 比值 1.0 → 古神
		XWDivineState::TickGodStates(World);

		TestEqual(TEXT("先确认它成了古神"),
			(int32)World.GetGods().Find(GodHandle)->State, (int32)EGodState::Elder);

		TestEqual(
			TEXT("★★ **古神降神谕同样需要献祭窗口** —— 免费的是闲聊，不是神谕"),
			(int32)XWDivineState::SpeakOracle(GodHandle, Listener, World).Result,
			(int32)EOracleResult::NoSacrificeWindow);
	}

	// --- ⭐⭐ 对话：个人的、免费的、**只有古神会** ---
	{
		const float PoolBeforeChat = World.GetReasonPool().GetAvailable();
		const float ReasonBeforeChat =
			World.GetEntities().FindPerson(Listener)->CurrentReason;

		FString Chat;
		TestEqual(TEXT("★★ 古神**就在那儿**，闲聊不需要窗口"),
			(int32)XWDivineState::Converse(GodHandle, Listener, World, Chat),
			(int32)EOracleResult::Ok);
		TestFalse(TEXT("★ 它说了话"), Chat.IsEmpty());

		TestEqual(TEXT("★★ 闲聊**不用谁付理性**"),
			World.GetEntities().FindPerson(Listener)->CurrentReason,
			ReasonBeforeChat, 0.001f);
		TestEqual(TEXT("★ 池子也没动"),
			World.GetReasonPool().GetAvailable(), PoolBeforeChat, 0.001f);

		AddInfo(FString::Printf(TEXT("    闲聊：%s"), *Chat));
	}

	// --- ⚠️⚠️ 旧日**说不出人话** ---
	//
	//   ⭐ 返回 `NotElder`，而**不是**给一句疯话 ——
	//   ⚠️ 给疯话的话，「理性程度 = 语言能力」那条设计就被悄悄抹平了：
	//      调用方会以为"跟谁都能聊，只是内容不同"，而那不是设计的意思。
	{
		FGod* God = World.GetGods().Find(GodHandle);
		God->Divinity = 1000.0f;                // 比值 0.1 → 跌回旧日
		XWDivineState::TickGodStates(World);

		TestEqual(TEXT("先确认它跌回了旧日"),
			(int32)World.GetGods().Find(GodHandle)->State, (int32)EGodState::Outer);

		FString Chat;
		TestEqual(
			TEXT("★★ 旧日**不能对话** —— 它不是台词少，是说不出人话"),
			(int32)XWDivineState::Converse(GodHandle, Listener, World, Chat),
			(int32)EOracleResult::NotElder);
		TestTrue(TEXT("★★ 而且**一个字都不该漏出来**"), Chat.IsEmpty());
	}

	// --- ⚠️ 无主之神没有可以下达的文明 ---
	{
		Params.SacrificeWindowEvery = 1;
		World.GetGods().Find(GodHandle)->BelieverCivilization = FCivilizationHandle();

		TestEqual(TEXT("★★ 神谕是下给文明的 —— 无主之神没有下达的对象"),
			(int32)XWDivineState::SpeakOracle(GodHandle, Listener, World).Result,
			(int32)EOracleResult::NoCivilization);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 6. ⭐ 理性归零 → 自我崩解
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGodFallenTest,
	"XW.Divine.Fallen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGodFallenTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	const FGodHandle Handle = XWDivineTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位神"), Handle.IsSet())) { return false; }

	// ⭐ 化身只降临在**首都** —— 测试自己把它种出来（M6.2-4）
	// ⚠️ 建不成就当场失败：静默跳过的话，后面"没有化身"会看起来像实现的 bug
	if (!TestTrue(TEXT("测试要自己把首都种出来"),
		XWDivineTest::FoundCapitalFor(World, Handle).IsSet())) { return false; }

	// --- ⚠️⚠️ **没有理性不会陨落**（2026-09-04 用户定）---
	//
	//   > 「神可以没有理性，没有理性也不会陨落。」
	//
	//   ⭐ 理性是**被驯化的程度**，不是生命值。
	//      零理性的旧日不是快死了 —— 它只是完全没被驯化，
	//      ⚠️ 而那正是它**最危险**的状态（神谕最原始、最不在意响动）。
	{
		World.GetGods().Find(Handle)->Reason = 0.0f;
		for (int32 Turn = 0; Turn < 5; ++Turn)
		{
			XWDivineState::TickGodStates(World);
		}

		TestEqual(
			TEXT("★★ 零理性的神**不会陨落** —— 它只是完全没被驯化"),
			(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Outer);
	}

	// --- ⭐ 陨落现在**只有一个来源**：自爆倒计时 ---
	{
		World.DivineStateParams.BurnoutCountdownTurns = 2;

		FGod* God = World.GetGods().Find(Handle);
		God->Divinity = 100.0f;
		God->Reason = 100.0f;              // 比值 1.0 → 古神
		XWDivineState::TickGodStates(World);

		God = World.GetGods().Find(Handle);
		God->Divinity = 1000.0f;           // 比值 0.1 → 跌回旧日 = 自爆
		XWDivineState::TickGodStates(World);

		TestTrue(TEXT("先确认它自爆了"), World.GetGods().Find(Handle)->bBurnedOut);

		int32 Guard = 0;
		while (World.GetGods().Find(Handle)->State != EGodState::Fallen && Guard < 10)
		{
			XWDivineState::TickGodStates(World);
			++Guard;
		}
		TestEqual(TEXT("★★ 自爆倒计时走完 → 陨落"),
			(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Fallen);
	}

	// ⚠️ 陨落的神不再说话
	const FPersonHandle Listener = XWDivineTest::FirstBeliever(World, Handle);
	World.DivineStateParams.SacrificeWindowEvery = 1;
	XWDivineTest::FundReason(World, Listener, 100.0f);

	TestEqual(TEXT("★ 陨落的神不再降神谕"),
		(int32)XWDivineState::SpeakOracle(Handle, Listener, World).Result,
		(int32)EOracleResult::GodFallen);

	FString Chat;
	TestEqual(TEXT("★ 陨落的神也不再闲聊"),
		(int32)XWDivineState::Converse(Handle, Listener, World, Chat),
		(int32)EOracleResult::GodFallen);

	// ⚠️⚠️ 而且**回不来** —— 把理性重新灌满也不行。
	//    陨落是终态，否则「神性释放、神格更替」（M6.7）就没有触发点。
	// ⭐ 灌到比值远超 1.0（古神线）也不行
	World.GetGods().Find(Handle)->Divinity = 100.0f;
	World.GetGods().Find(Handle)->Reason   = 1000.0f;
	XWDivineState::TickGodStates(World);

	TestEqual(TEXT("★★ 陨落是终态 —— 灌满理性也回不来"),
		(int32)World.GetGods().Find(Handle)->State, (int32)EGodState::Fallen);

	TestFalse(TEXT("★ 陨落的神没有化身走在地上"),
		World.GetGods().Find(Handle)->Avatar.IsSet());

	return true;
}


// ---------------------------------------------------------------------------
// 7. ⏳ 献祭窗口按周期开启 —— **占位实现**（M11 换成真的）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSacrificeWindowTest,
	"XW.Divine.SacrificeWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSacrificeWindowTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWDivineTest::Build(World);

	// ⏳⏳ 这是 2026-09-01 用户定的**占位**时机。
	//     ⚠️ 测试里也写明白，是为了 M11 开工时有人知道该连这个测试一起替换掉。
	World.DivineStateParams.SacrificeWindowEvery = 3;

	int32 Open = 0;
	int32 Shut = 0;
	FString Trace;

	for (int32 Step = 0; Step < 9; ++Step)
	{
		World.AdvanceTurn();

		const bool bWindow = XWDivineState::IsSacrificeWindow(World);
		const int32 Turn   = World.GetCurrentTurn();

		bWindow ? ++Open : ++Shut;
		Trace += FString::Printf(TEXT("%d%s "), Turn, bWindow ? TEXT("★") : TEXT(""));

		TestEqual(
			FString::Printf(TEXT("第 %d 回合的窗口状态要与周期一致"), Turn),
			bWindow, (Turn % 3) == 0);
	}

	AddInfo(FString::Printf(TEXT("    ⏳ 占位窗口（每 3 回合）：%s"), *Trace));

	// ⚠️ 关键的两条：**开过**，而且**不是一直开着**。
	//    一个恒真或恒假的「周期」看起来跟真的一模一样，
	//    但它会让神谕要么永远降不下来，要么根本没有代价。
	TestTrue(TEXT("★ 窗口真的开过"), Open > 0);
	TestTrue(TEXT("★★ 窗口不是一直开着 —— 恒真的周期等于没有周期"), Shut > 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
