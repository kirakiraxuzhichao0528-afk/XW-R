// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "World/DivinityTypes.h"
#include "World/ReasonPool.h"
#include "World/ThresholdAccumulator.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ⚠️⚠️ 承载神性从 M6.2-3 起是 **1 : 1.25** —— 多出来的 0.25 要**交给神**。
 *
 * ⭐ 这些单元测试里没有神，所以那笔税**回犹格的池子**（有池子时）。
 *    ⚠️ 丢掉它的话，凡是查守恒的断言都会变红 —— 而那是**对的**：
 *       底层函数只把税额算给你，**送不送到位是调用方的事**。
 */
static EDivinityAbsorbResult AbsorbInto(FPerson& Person, float Amount,
	const FDivinityStrainParams& Params, float& OutOverflow,
	FReasonPool* Pool = nullptr)
{
	float Tithe = 0.0f;
	const EDivinityAbsorbResult Outcome =
		XWDivinity::AbsorbDivinity(Person, Amount, Params, OutOverflow, Tithe);

	if (Pool && Tithe > 0.0f)
	{
		Pool->Deposit(Tithe);
	}
	return Outcome;
}


/**
 * ============================================================================
 * 神性承载与失控的测试（系统 B）
 * ============================================================================
 *
 * ⭐⭐ 最要紧的两条：
 *
 *   1. **理性守恒仍然成立**。失控者外泄神性时，绑定的理性必须精确回到犹格。
 *      这是整个"文明越繁盛，犹格越疯"的账本，漏一点就全错。
 *
 *   2. **失控不清空体内神性**。一次性吐光的话，"可逆"就没有意义了 ——
 *      人一失控就变回空容器，救不救都一样。这条如果被谁"顺手优化"掉，
 *      症状是玩家永远用不上安抚物，而不会有任何报错。
 * ============================================================================
 */

namespace XWDivinityTest
{
	/** 造一个天赋固定的人，免得测试受随机影响 */
	static FPerson MakePerson(float Capacity, float CurrentReason,
		const FDivinityStrainParams& Params)
	{
		FPerson Person;
		Person.Name = TEXT("测试者");
		Person.ReasonCapacity = Capacity;
		Person.ReasonRecoveryRate = 1.0f;
		Person.CurrentReason = CurrentReason;
		Person.BoundReason = 0.0f;
		XWDivinity::InitStrain(Person, Params);
		return Person;
	}
}


// ---------------------------------------------------------------------------
// 1. 阈值累积器（通用组件）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWThresholdAccumulatorTest,
	"XW.Divinity.ThresholdAccumulator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWThresholdAccumulatorTest::RunTest(const FString& Parameters)
{
	// --- 基本累积与触发 ---
	{
		FThresholdAccumulator A;
		A.Threshold = 100.0f;

		TestFalse(TEXT("初始不应越界"), A.IsOver());
		TestEqual(TEXT("初始档位是平静"), (int32)A.GetBand(), (int32)EThresholdBand::Calm);

		A.Add(50.0f);
		TestEqual(TEXT("比值应是 0.5"), A.GetRatio(), 0.5f);
		TestEqual(TEXT("0.5 属于不安"), (int32)A.GetBand(), (int32)EThresholdBand::Uneasy);

		A.Add(30.0f);
		TestEqual(TEXT("0.8 属于危急"), (int32)A.GetBand(), (int32)EThresholdBand::Critical);

		A.Add(20.0f);
		TestTrue(TEXT("★ 达到阈值应触发"), A.IsOver());
		TestEqual(TEXT("越界档"), (int32)A.GetBand(), (int32)EThresholdBand::Over);
	}

	// --- ⭐ 自然回落是玩家干预生效的前提 ---
	{
		FThresholdAccumulator A;
		A.Threshold = 100.0f;
		A.DecayPerTurn = 5.0f;
		A.Add(50.0f);

		for (int32 Turn = 0; Turn < 10; ++Turn)
		{
			A.Tick();
		}

		TestEqual(TEXT("★ 10 回合应回落 50"), A.Value, 0.0f);

		// 再 Tick 也不能变成负数
		A.Tick();
		A.Tick();
		TestEqual(TEXT("★ 回落不应把累积量压成负数"), A.Value, 0.0f);
	}

	// --- Add 负值也不该变负 ---
	{
		FThresholdAccumulator A;
		A.Add(10.0f);
		A.Add(-100.0f);
		TestEqual(TEXT("累积量不应为负"), A.Value, 0.0f);
	}

	// --- 越界后仍可继续增长（上层用超出幅度定烈度） ---
	{
		FThresholdAccumulator A;
		A.Threshold = 100.0f;
		A.Add(250.0f);
		TestEqual(TEXT("★ 越界后比值应继续增长"), A.GetRatio(), 2.5f);
	}

	// --- Reset 只清累积量，不动配置 ---
	{
		FThresholdAccumulator A;
		A.Threshold = 80.0f;
		A.DecayPerTurn = 3.0f;
		A.Add(200.0f);
		A.Reset();

		TestEqual(TEXT("Reset 后归零"), A.Value, 0.0f);
		TestEqual(TEXT("★ Reset 不应改变阈值"), A.Threshold, 80.0f);
		TestEqual(TEXT("★ Reset 不应改变回落速度"), A.DecayPerTurn, 3.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 硬触发：接不住就是接不住
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityHardTriggerTest,
	"XW.Divinity.HardTrigger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityHardTriggerTest::RunTest(const FString& Parameters)
{
	const FDivinityStrainParams Params;

	// --- 接得住 ---
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);

		float Overflow = -1.0f;
		const EDivinityAbsorbResult Result =
			AbsorbInto(Person, 4.0f, Params, Overflow);

		TestEqual(TEXT("应当接住"),
			(int32)Result, (int32)EDivinityAbsorbResult::Absorbed);
		TestEqual(TEXT("没有溢出"), Overflow, 0.0f);
		// ⭐⭐ **1 : 1.25**（M6.2-3，2026-09-04 用户定）：
		//    承载 4 点神性 → 扣 5 点理性（4 绑定 + 1 交给神）
		TestEqual(TEXT("★★ 当前理性扣的是 **1.25 倍**，不是等额"),
			Person.CurrentReason, 5.0f);
		TestEqual(TEXT("★ 绑定理性精确增加等额"), Person.BoundReason, 4.0f);
		TestEqual(TEXT("★ 体内神性 == 绑定理性"), Person.GetHeldDivinity(), 4.0f);
		TestFalse(TEXT("不应失控"), Person.bRogue);

		// ⚠️⚠️ **旧断言在这里作废了**：
		//    ~~「吸收不改变从犹格占用的总量」~~
		//
		//    ⭐ 1:1.25 之后，那 0.25 **真的离开了这个人** ——
		//       他持有的总量少了整整一份税额。
		//    ⚠️ 而它没有消失：调用方要把它交给神（或回池子）。
		//       ⭐ 守恒是在**世界层**成立的，不再是在个人身上成立。
		TestEqual(TEXT("★★ 人持有的总量**减少了正好一份税额**（税已离体）"),
			Person.GetTotalReasonHeld(), 9.0f);
	}

	// --- ⭐ 接不住 → 当场失控 ---
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 3.0f, Params);

		float Overflow = -1.0f;
		const EDivinityAbsorbResult Result =
			AbsorbInto(Person, 5.0f, Params, Overflow);

		TestEqual(TEXT("★ 当前理性 3 接不住 5"),
			(int32)Result, (int32)EDivinityAbsorbResult::Overloaded);
		TestTrue(TEXT("★ 应当场失控"), Person.bRogue);
		TestEqual(TEXT("★ 接不住的量应全额溢出"), Overflow, 5.0f);
		TestEqual(TEXT("★ 失败的吸收不应扣理性"), Person.CurrentReason, 3.0f);
		TestEqual(TEXT("★ 失败的吸收不应把神性塞进身体"), Person.BoundReason, 0.0f);
	}

	// --- ⭐⭐ 天赋上限低于冲击量的人，满状态也必定失控 ---
	{
		const float Impact = 8.0f;
		FPerson Doomed = XWDivinityTest::MakePerson(5.0f, 5.0f, Params);   // 满状态

		TestTrue(TEXT("★ 容量 5 的人面对 8 点冲击是必死的"),
			Doomed.IsDoomedAgainst(Impact));

		float Overflow = 0.0f;
		AbsorbInto(Doomed, Impact, Params, Overflow);
		TestTrue(TEXT("★★ 满状态仍然失控 —— 这让「谁该被流放」成为真实决策"),
			Doomed.bRogue);
	}

	// --- 已失控者：神性穿过去，不进身体 ---
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);
		XWDivinity::GoRogue(Person);

		float Overflow = 0.0f;
		const EDivinityAbsorbResult Result =
			AbsorbInto(Person, 3.0f, Params, Overflow);

		TestEqual(TEXT("已失控者不再是容器"),
			(int32)Result, (int32)EDivinityAbsorbResult::AlreadyRogue);
		TestEqual(TEXT("★ 神性应全额穿过"), Overflow, 3.0f);
		TestEqual(TEXT("★ 不应进入身体"), Person.BoundReason, 0.0f);
		TestEqual(TEXT("★ 也不应扣他的理性"), Person.CurrentReason, 10.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. 软积累：慢性中毒
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinitySoftStrainTest,
	"XW.Divinity.SoftStrain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinitySoftStrainTest::RunTest(const FString& Parameters)
{
	const FDivinityStrainParams Params;

	// --- ⭐⭐ 安全载荷率以下：跑多久都不失控 ---
	//
	// 这条守的是「培养非凡者」的可持续性。
	// 如果它红了，意味着任何携带神性的人最终都会失控，
	// 那玩家就没有任何理由去培养长期的非凡者了。
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);

		float Overflow = 0.0f;
		AbsorbInto(Person, 5.0f, Params, Overflow);   // 载荷率正好 0.5

		TestEqual(TEXT("载荷率应为 0.5"), Person.GetDivinityLoadRatio(), 0.5f);

		for (int32 Turn = 0; Turn < 500; ++Turn)
		{
			XWDivinity::TickStrain(Person, Params);
		}

		TestFalse(TEXT("★★ 安全载荷率以下，500 回合也不该失控"), Person.bRogue);
		TestEqual(TEXT("★ 且压力应始终为零"), Person.DivinityStrain.Value, 0.0f);
	}

	// --- ⭐ 满载：压力稳步累积，最终失控 ---
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);

		// ⚠️⚠️ **一次性的载荷上限从 1.0 掉到了 0.8**（M6.2-3）。
		//
		//   承载 X 神性要付 1.25X 理性，而理性最多只有容量 C，
		//   ⭐ 所以**单次**最多承载 `C / 1.25 = 0.8C`。
		//
		//   ⚠️ 早先这里写的是「吸 10 点 = 满载」——
		//      现在那会直接**接不住并当场失控**，载荷率反而是 0。
		//      ⭐ 症状很误导人：看起来像"满载没触发压力"，
		//         其实是**这个人根本没接住**。
		//
		//   ⏳ 注意：多回合慢慢吸 + 理性回复，载荷率仍可**逼近** 1.0 ——
		//      ⚠️ 只是一口气吃不下了。「理论上限」与「一次能吃多少」是两件事。
		float Overflow = 0.0f;
		AbsorbInto(Person, 8.0f, Params, Overflow);   // 8 × 1.25 = 10，正好吃满

		TestEqual(TEXT("★ 没有溢出 —— 8 点正好是单次上限"), Overflow, 0.0f);
		TestFalse(TEXT("★★ 单次上限之内不该失控"), Person.bRogue);
		TestEqual(TEXT("★★ 单次载荷上限是 0.8，不再是 1.0"),
			Person.GetDivinityLoadRatio(), 0.8f);

		int32 TurnsToRogue = 0;
		for (int32 Turn = 0; Turn < 200 && !Person.bRogue; ++Turn)
		{
			XWDivinity::TickStrain(Person, Params);
			++TurnsToRogue;
		}

		TestTrue(TEXT("★★ 满载常年携带最终必定失控"), Person.bRogue);

		// ⚠️⚠️ **实测：1:1.25 把这个数从 20 回合推到了 100 回合。**
		//
		//   载荷 1.0：压力 (1.0−0.5)/0.5 × 10 = 10，回落 5，净 +5 → 阈值 100 / 5 = 20 回合
		//   载荷 0.8：压力 (0.8−0.5)/0.5 × 10 =  6，回落 5，净 +1 → 阈值 100 / 1 = 100 回合
		//
		//   ⭐ 根因：`StrainPerTurnAtFullLoad` 是**按载荷率 1.0 定义**的，
		//      而单次承载上限现在只有 0.8 —— ⚠️ **那个"满载"已经一次吃不到了**。
		//
		// ⏳⏳ **这是个待定的平衡问题，不是 bug**（2026-09-04 标记）：
		//   系统 B 在 300 回合的局里慢了 5 倍，值不值得回调参数，要用户定。
		//   ⚠️ 在这里放宽上界只是**让测试说实话**，不是把问题盖过去。
		AddInfo(FString::Printf(
			TEXT("    载荷 %.2f 时失控用了 %d 回合（⏳ 1:1.25 之前是 20 回合）"),
			0.8f, TurnsToRogue));
		TestTrue(TEXT("★ 失控用时应在合理量级内（5~150 回合）"),
			TurnsToRogue >= 5 && TurnsToRogue <= 150);
	}

	// --- ⭐ 卸下神性后压力会回落 —— 玩家的干预必须有效 ---
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);

		// ⚠️ 8 × 1.25 = 10 —— 单次上限（M6.2-3 起承载是 1:1.25）
		float Overflow = 0.0f;
		AbsorbInto(Person, 8.0f, Params, Overflow);

		for (int32 Turn = 0; Turn < 8; ++Turn)
		{
			XWDivinity::TickStrain(Person, Params);
		}

		const float Peak = Person.DivinityStrain.Value;
		TestTrue(TEXT("满载 8 回合应攒下压力"), Peak > 0.0f);
		TestFalse(TEXT("但还没到失控"), Person.bRogue);

		// 卸掉神性（模拟"把他体内的神性转移走"）
		Person.CurrentReason += Person.BoundReason;
		Person.BoundReason = 0.0f;

		for (int32 Turn = 0; Turn < 100; ++Turn)
		{
			XWDivinity::TickStrain(Person, Params);
		}

		TestEqual(TEXT("★★ 卸下神性后压力应完全回落 —— 干预必须有效"),
			Person.DivinityStrain.Value, 0.0f);
		TestFalse(TEXT("★ 且不该在回落途中失控"), Person.bRogue);
	}

	// --- 载荷越高，失控越快（单调性） ---
	{
		auto TurnsToRogueAtLoad = [&Params](float Load)
		{
			FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);
			float Overflow = 0.0f;
			AbsorbInto(Person, Load, Params, Overflow);

			int32 Turns = 0;
			for (; Turns < 1000 && !Person.bRogue; ++Turns)
			{
				XWDivinity::TickStrain(Person, Params);
			}
			return Person.bRogue ? Turns : 1000;
		};

		const int32 At7 = TurnsToRogueAtLoad(7.0f);
		const int32 At9 = TurnsToRogueAtLoad(9.0f);
		const int32 At10 = TurnsToRogueAtLoad(10.0f);

		AddInfo(FString::Printf(TEXT("    载荷 0.7/0.9/1.0 失控回合：%d / %d / %d"),
			At7, At9, At10));
		TestTrue(TEXT("★ 载荷越高失控越快"), At7 >= At9 && At9 >= At10);
	}

	// --- ⭐⭐ 真正的安全线是 GetEffectiveSafeLoadRatio()，不是 SafeLoadRatio ---
	//
	// 自然回落会吃掉低档压力，所以 SafeLoadRatio 之上还有一段"其实也安全"的区间。
	// 这条测试就是为了让那段区间**显式可见** ——
	// 否则调参的人会以为 0.5 以上就危险，实际要到 0.75。
	{
		const float Effective = Params.GetEffectiveSafeLoadRatio();
		AddInfo(FString::Printf(TEXT("    声明安全线 %.2f，有效安全线 %.2f"),
			Params.SafeLoadRatio, Effective));

		TestTrue(TEXT("★ 有效安全线不会低于声明的安全线"),
			Effective >= Params.SafeLoadRatio - 0.001f);

		auto RogueWithin = [&Params](float LoadRatio, int32 MaxTurns)
		{
			const float Capacity = 100.0f;   // 用大容量以便精细地摆载荷率
			FPerson Person = XWDivinityTest::MakePerson(Capacity, Capacity, Params);
			float Overflow = 0.0f;
			AbsorbInto(Person, Capacity * LoadRatio, Params, Overflow);

			for (int32 Turn = 0; Turn < MaxTurns && !Person.bRogue; ++Turn)
			{
				XWDivinity::TickStrain(Person, Params);
			}
			return Person.bRogue;
		};

		// 有效线**之下**：跑再久也不失控
		TestFalse(TEXT("★★ 有效安全线之下，1000 回合也不失控"),
			RogueWithin(Effective - 0.02f, 1000));

		// 有效线**之上**：迟早失控
		TestTrue(TEXT("★★ 有效安全线之上，终将失控"),
			RogueWithin(Effective + 0.05f, 5000));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 失控者的持续外泄与理性守恒
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityRogueLeakTest,
	"XW.Divinity.RogueLeak",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityRogueLeakTest::RunTest(const FString& Parameters)
{
	const FDivinityStrainParams Params;

	// --- ⭐⭐ 失控**不清空**体内神性 ---
	//
	// 这条如果被"顺手优化"掉，症状是玩家永远用不上安抚物，且不会有任何报错。
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);
		float Overflow = 0.0f;
		AbsorbInto(Person, 6.0f, Params, Overflow);

		XWDivinity::GoRogue(Person);

		TestTrue(TEXT("已失控"), Person.bRogue);
		TestEqual(TEXT("★★ 失控不应清空体内神性 —— 否则「可逆」毫无意义"),
			Person.GetHeldDivinity(), 6.0f);
		TestTrue(TEXT("★ 失控后压力应显示为越界"), Person.DivinityStrain.IsOver());
	}

	// --- ⭐⭐ 外泄时理性精确回归犹格 ---
	{
		FReasonPool Pool;
		Pool.Initialize(1000.0f);

		FPerson Person = XWDivinityTest::MakePerson(10.0f, 0.0f, Params);
		// 手工摆账：从池里取 10 点，其中 6 点绑定在神性上
		Pool.Withdraw(10.0f);
		Person.CurrentReason = 4.0f;
		Person.BoundReason = 6.0f;
		XWDivinity::GoRogue(Person);

		const float TotalBefore = Pool.GetAvailable() + Person.GetTotalReasonHeld();

		float TotalLeaked = 0.0f;
		for (int32 Turn = 0; Turn < 50; ++Turn)
		{
			TotalLeaked += XWDivinity::TickRogueLeak(Person, Pool, Params);
		}

		const float TotalAfter = Pool.GetAvailable() + Person.GetTotalReasonHeld();

		TestEqual(TEXT("★★ 外泄全程理性守恒"), TotalAfter, TotalBefore, 0.001f);
		TestEqual(TEXT("★ 泄出的总量应等于原有的体内神性"), TotalLeaked, 6.0f, 0.001f);
		TestEqual(TEXT("★ 体内应泄空"), Person.GetHeldDivinity(), 0.0f);
		TestEqual(TEXT("★★ 那 6 点理性回的是犹格，不是他自己"),
			Person.CurrentReason, 4.0f, 0.001f);
	}

	// --- 泄空后不再产生外泄 ---
	{
		FReasonPool Pool;
		Pool.Initialize(100.0f);

		FPerson Person = XWDivinityTest::MakePerson(10.0f, 0.0f, Params);
		XWDivinity::GoRogue(Person);

		TestEqual(TEXT("体内本来就空，不该泄出任何东西"),
			XWDivinity::TickRogueLeak(Person, Pool, Params), 0.0f);
	}

	// --- 未失控的人不会外泄 ---
	{
		FReasonPool Pool;
		Pool.Initialize(1000.0f);

		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);
		float Overflow = 0.0f;
		AbsorbInto(Person, 5.0f, Params, Overflow);

		TestEqual(TEXT("★ 没失控就不该漏神性"),
			XWDivinity::TickRogueLeak(Person, Pool, Params), 0.0f);
		TestEqual(TEXT("★ 体内神性应原封不动"), Person.GetHeldDivinity(), 5.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. 失控的可逆（占位条件）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityRecoveryTest,
	"XW.Divinity.Recovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityRecoveryTest::RunTest(const FString& Parameters)
{
	const FDivinityStrainParams Params;

	// --- ⭐⭐ 恢复不需要任何外力，只要理性压得住体内的神性 ---
	//
	// 2026-08-31 修订：早先要求"必须被安抚物压制"，那会造出死锁 ——
	// 压制若阻止外泄，体内神性永不下降，永远达不到恢复条件。
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 1.0f, Params);
		Person.BoundReason = 6.0f;
		XWDivinity::GoRogue(Person);

		TestFalse(TEXT("★ 理性 1 压不住体内的 6：还不能恢复"),
			XWDivinity::CanRecoverFromRogue(Person));

		Person.CurrentReason = 6.0f;
		TestTrue(TEXT("★★ 理性追上体内神性就能恢复 —— 不需要安抚物"),
			XWDivinity::CanRecoverFromRogue(Person));
	}

	// --- ⭐⭐ 「泄一下就好了」被理性燃烧挡住 ---
	//
	// 这是整条设计里唯一防止秒恢复的机制。它如果失效，
	// 失控会变成一个几乎没有代价的状态，玩家不需要为它做任何准备。
	{
		FReasonPool Pool;
		Pool.Initialize(1000.0f);

		// 满载失控：容量 10，体内神性 10，自由理性 0
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 0.0f, Params);
		Pool.Withdraw(10.0f);
		Person.BoundReason = 10.0f;
		XWDivinity::GoRogue(Person);

		int32 TurnsToRecover = 0;
		float TotalBurned = 0.0f;

		for (int32 Turn = 0; Turn < 200; ++Turn)
		{
			++TurnsToRecover;

			// 与 FXWWorld 阶段③ 相同的顺序：烧理性 → 外泄 → 汲取 → 判恢复
			TotalBurned += XWDivinity::TickRogueReasonBurn(Person, Pool, Params);
			XWDivinity::TickRogueLeak(Person, Pool, Params);
			XWReason::ReplenishFromPool(Person, Pool, Person.ReasonRecoveryRate);

			if (XWDivinity::CanRecoverFromRogue(Person))
			{
				XWDivinity::RecoverFromRogue(Person, Params);
				break;
			}
		}

		AddInfo(FString::Printf(
			TEXT("    满载失控：%d 回合后恢复，期间烧掉理性 %.1f，残余神性 %.2f"),
			TurnsToRecover, TotalBurned, Person.GetHeldDivinity()));

		TestTrue(TEXT("★★ 不能一两回合就恢复 —— 理性燃烧必须拖住他"),
			TurnsToRecover >= 3);
		TestFalse(TEXT("★★ 但也必须真的能恢复 —— 不允许永久失控的空壳"),
			Person.bRogue);
		TestTrue(TEXT("★ 期间确实烧掉了理性"), TotalBurned > 0.0f);

		// ⭐⭐ 烧掉的理性回的是犹格，不是凭空消失
		TestEqual(TEXT("★★ 燃烧 + 外泄全程理性守恒"),
			Pool.GetAvailable() + Person.GetTotalReasonHeld(), 1000.0f, 0.01f);
	}

	// --- ⭐ 燃烧量挂在体内神性上：泄空后必须停止 ---
	//
	// 若改成固定值，泄空的人会继续被烧、永远攒不起理性 ——
	// 那就是"永久失控的空壳"，也是这条设计要避免的东西。
	{
		FReasonPool Pool;
		Pool.Initialize(100.0f);

		FPerson Person = XWDivinityTest::MakePerson(10.0f, 5.0f, Params);
		Pool.Withdraw(5.0f);
		Person.BoundReason = 0.0f;      // 已经泄空
		XWDivinity::GoRogue(Person);

		TestEqual(TEXT("★★ 体内泄空后不应再烧理性"),
			XWDivinity::TickRogueReasonBurn(Person, Pool, Params), 0.0f);
		TestTrue(TEXT("★★ 且此刻就该满足恢复条件（理性 5 >= 神性 0）"),
			XWDivinity::CanRecoverFromRogue(Person));
	}

	// --- ⭐⭐ 安抚物的 +理性上限 能救回一个还带着神性的人 ---
	//
	// 没有加成时恢复条件等价于「载荷率 <= 0.5」，人只能被掏空到半载才救得回。
	// 这条测的就是安抚物最值钱的那个效果。
	{
		const float Capacity = 10.0f;
		FPerson Person = XWDivinityTest::MakePerson(Capacity, 0.0f, Params);
		Person.BoundReason = 6.0f;      // 载荷率 0.6，高于半载
		XWDivinity::GoRogue(Person);

		// 无加成：自由理性顶天也只有 容量−绑定 = 4，够不着 6
		Person.CurrentReason = Capacity - Person.BoundReason;
		TestFalse(TEXT("★ 没有安抚物时，理性顶满也救不回来"),
			XWDivinity::CanRecoverFromRogue(Person));

		// 有 +6 上限的安抚物：自由理性上限变成 16−6 = 10，够得着 6
		FAppeasementEffect Effect;
		{
			const FItemInstance Item = XWAppeasement::MakeExpander(6.0f);
			for (const FItemEffect& Each : Item.Effects)
			{
				if (Each.Type == EItemEffect::ReasonCapacity)
				{
					Effect.Add(0.0f, 0.0f, Each.Magnitude);
				}
			}
		}

		const float Effective = XWDivinity::GetEffectiveReasonCapacity(Person, Effect);
		TestEqual(TEXT("有效理性上限应为 16"), Effective, 16.0f);

		Person.CurrentReason = Effective - Person.BoundReason;
		TestTrue(TEXT("★★ 有 +上限的安抚物时，能救回一个**还带着 6 点神性**的人"),
			XWDivinity::CanRecoverFromRogue(Person));
		TestTrue(TEXT("★★ 而且他体内的神性被保住了"),
			Person.GetHeldDivinity() > 0.0f);
	}

	// --- ⭐ 恢复后仍在危急边缘，不是重置 ---
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 5.0f, Params);
		Person.BoundReason = 5.0f;
		XWDivinity::GoRogue(Person);

		XWDivinity::RecoverFromRogue(Person, Params);

		TestFalse(TEXT("已恢复"), Person.bRogue);
		TestTrue(TEXT("★★ 恢复后压力不应归零 —— 救回来是一次喘息，不是一次重置"),
			Person.DivinityStrain.Value > 0.0f);
		TestFalse(TEXT("★ 但也不应还处在越界状态"), Person.DivinityStrain.IsOver());
		TestEqual(TEXT("★ 恢复后应落在危急档，容易二次失控"),
			(int32)Person.DivinityStrain.GetBand(), (int32)EThresholdBand::Critical);
	}

	// --- 没失控的人不存在"恢复" ---
	{
		FPerson Person = XWDivinityTest::MakePerson(10.0f, 10.0f, Params);
		TestFalse(TEXT("没失控就谈不上恢复"),
			XWDivinity::CanRecoverFromRogue(Person));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
