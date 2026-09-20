// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Turn/TurnManager.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 回合阶段机的测试
 * ============================================================================
 *
 * 三条命脉：
 *   ① 阶段顺序不重不漏 —— 所有系统都挂在这些点上，错位会全线出问题
 *   ② 延迟效果按确定的顺序恰好触发一次
 *   ③ 回合推进是确定的 —— 同样的起点跑 N 回合必得同样结果
 * ============================================================================
 */

// ---------------------------------------------------------------------------
// 1. 阶段顺序
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTurnPhaseOrderTest,
	"XW.Turn.PhaseOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTurnPhaseOrderTest::RunTest(const FString& Parameters)
{
	FTurnManager Manager;
	Manager.bAutoAdvancePlayerPhase = true;

	// 记录实际走过的 (回合, 阶段) 序列
	TArray<TPair<int32, ETurnPhase>> Trace;
	for (int32 PhaseIndex = 0; PhaseIndex < (int32)ETurnPhase::Num; ++PhaseIndex)
	{
		const ETurnPhase Phase = static_cast<ETurnPhase>(PhaseIndex);
		Manager.OnPhase(Phase).AddLambda(
			[&Trace](int32 Turn, ETurnPhase FiredPhase)
			{
				Trace.Emplace(Turn, FiredPhase);
			});
	}

	Manager.StartGame();
	TestEqual(TEXT("开局应在第 1 回合"), Manager.GetCurrentTurn(), 1);
	TestEqual(TEXT("开局应在阶段 ①"),
		(int32)Manager.GetCurrentPhase(), (int32)ETurnPhase::TurnBegin);

	// ★ 开局时阶段 ① 必须已经执行过。
	// 若不执行，第一回合的"回合开始"就被跳过了 —— 那是个静默的差一错误。
	TestEqual(TEXT("开局应已执行阶段 ①"), Trace.Num(), 1);

	Manager.RunTurns(3);

	// 3 个回合 × 7 个阶段 = 21 次，加上开局那次
	const int32 ExpectedFires = 1 + 3 * (int32)ETurnPhase::Num;
	TestEqual(TEXT("阶段触发次数应精确匹配"), Trace.Num(), ExpectedFires);

	// 逐条核对顺序：不重不漏、回合号正确
	for (int32 Index = 0; Index < Trace.Num(); ++Index)
	{
		const int32 ExpectedTurn = 1 + Index / (int32)ETurnPhase::Num;
		const ETurnPhase ExpectedPhase =
			static_cast<ETurnPhase>(Index % (int32)ETurnPhase::Num);

		if (Trace[Index].Key != ExpectedTurn || Trace[Index].Value != ExpectedPhase)
		{
			AddError(FString::Printf(
				TEXT("第 %d 次触发应为（回合 %d，%s），实为（回合 %d，%s）"),
				Index, ExpectedTurn, GetTurnPhaseName(ExpectedPhase),
				Trace[Index].Key, GetTurnPhaseName(Trace[Index].Value)));
			return false;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 玩家操作阶段的阻塞
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTurnPlayerBlockTest,
	"XW.Turn.PlayerBlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTurnPlayerBlockTest::RunTest(const FString& Parameters)
{
	FTurnManager Manager;
	Manager.bAutoAdvancePlayerPhase = false;   // 正常对局：要等玩家

	Manager.StartGame();
	Manager.RunUntilBlocked();

	TestEqual(TEXT("应停在玩家操作阶段"),
		(int32)Manager.GetCurrentPhase(), (int32)ETurnPhase::PlayerAction);
	TestTrue(TEXT("应报告正在等玩家"), Manager.IsWaitingForPlayer());
	TestFalse(TEXT("未提交时推进应失败"), Manager.AdvancePhase());

	// 提交后应能继续
	Manager.SubmitPlayerActions();
	TestFalse(TEXT("提交后不应再等待"), Manager.IsWaitingForPlayer());
	TestTrue(TEXT("提交后应能推进"), Manager.AdvancePhase());
	TestEqual(TEXT("应进到 AI 行动阶段"),
		(int32)Manager.GetCurrentPhase(), (int32)ETurnPhase::AIAction);

	// ★ 下一回合必须重新等待 —— 提交标记不能粘住
	Manager.RunUntilBlocked();
	TestEqual(TEXT("应停在下一回合的玩家操作阶段"),
		(int32)Manager.GetCurrentPhase(), (int32)ETurnPhase::PlayerAction);
	TestEqual(TEXT("应已进到第 2 回合"), Manager.GetCurrentTurn(), 2);
	TestTrue(TEXT("★ 新回合应重新等待玩家"), Manager.IsWaitingForPlayer());

	// --- 无人值守模式 ---
	// 观察者模式 demo、批量验证、AI 调参都依赖它
	{
		FTurnManager AutoManager;
		AutoManager.bAutoAdvancePlayerPhase = true;
		AutoManager.StartGame();

		const int32 Ran = AutoManager.RunTurns(50);
		TestEqual(TEXT("无人值守应能跑满 50 回合"), Ran, 50);
		TestFalse(TEXT("无人值守时不应报告等待"), AutoManager.IsWaitingForPlayer());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. 延迟效果队列
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTurnDelayedEffectTest,
	"XW.Turn.DelayedEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTurnDelayedEffectTest::RunTest(const FString& Parameters)
{
	FTurnManager Manager;
	Manager.bAutoAdvancePlayerPhase = true;

	TArray<int32> Fired;
	TArray<int32> FiredOnTurn;

	Manager.RegisterEffectHandler(FName(TEXT("TestEffect")),
		FDelayedEffectHandler::CreateLambda(
			[&Fired, &FiredOnTurn, &Manager](const FDelayedEffect& Effect)
			{
				Fired.Add(Effect.IntParams.Num() > 0 ? Effect.IntParams[0] : -1);
				FiredOnTurn.Add(Manager.GetCurrentTurn());
			}));

	Manager.StartGame();

	auto MakeEffect = [](int32 Payload)
	{
		FDelayedEffect Effect;
		Effect.EffectType = FName(TEXT("TestEffect"));
		Effect.IntParams.Add(Payload);
		return Effect;
	};

	// 排三个：分别在 1、2、3 回合之后的阶段 ②
	Manager.ScheduleEffect(MakeEffect(10), 1, ETurnPhase::GlobalResolution);
	Manager.ScheduleEffect(MakeEffect(20), 2, ETurnPhase::GlobalResolution);
	Manager.ScheduleEffect(MakeEffect(30), 3, ETurnPhase::GlobalResolution);

	TestEqual(TEXT("应有 3 个待触发效果"), Manager.GetPendingEffectCount(), 3);

	// ⚠️ RunTurns(N) 停在第 (起始+N) 回合的**阶段 ①**。
	//    所以排在第 2 回合阶段 ② 的效果，RunTurns(1) 之后还没到。
	Manager.RunTurns(1);
	TestEqual(TEXT("停在第 2 回合阶段①时，阶段②的效果尚未触发"), Fired.Num(), 0);
	TestEqual(TEXT("此时应在第 2 回合"), Manager.GetCurrentTurn(), 2);
	TestEqual(TEXT("此时应在阶段 ①"),
		(int32)Manager.GetCurrentPhase(), (int32)ETurnPhase::TurnBegin);

	// 再推一个阶段就进入阶段 ②，效果应触发
	Manager.AdvancePhase();
	TestEqual(TEXT("进入阶段②后应触发第一个"), Fired.Num(), 1);
	TestEqual(TEXT("触发的应是 10"), Fired.Num() > 0 ? Fired[0] : -1, 10);
	TestEqual(TEXT("应在第 2 回合触发"), FiredOnTurn.Num() > 0 ? FiredOnTurn[0] : -1, 2);

	// 推到第 5 回合，另外两个也该触发完
	Manager.RunTurns(3);
	TestEqual(TEXT("三个都应触发完"), Fired.Num(), 3);
	TestEqual(TEXT("队列应清空"), Manager.GetPendingEffectCount(), 0);

	// 触发顺序应与排入顺序一致
	if (Fired.Num() == 3)
	{
		TestEqual(TEXT("第二个应是 20"), Fired[1], 20);
		TestEqual(TEXT("第三个应是 30"), Fired[2], 30);
	}

	// ★ 每个只触发一次 —— 再跑几回合不应再有动静
	Manager.RunTurns(5);
	TestEqual(TEXT("★ 效果不应重复触发"), Fired.Num(), 3);

	// --- 执行顺序必须完全确定 ---
	// 同回合同阶段排了一批，必须按入队顺序执行。
	// 靠"倒序摘取"的实现会把顺序弄反，所以这条必须验。
	{
		FTurnManager OrderManager;
		OrderManager.bAutoAdvancePlayerPhase = true;

		TArray<int32> Order;
		OrderManager.RegisterEffectHandler(FName(TEXT("Ordered")),
			FDelayedEffectHandler::CreateLambda(
				[&Order](const FDelayedEffect& Effect)
				{
					Order.Add(Effect.IntParams[0]);
				}));

		OrderManager.StartGame();

		for (int32 Index = 0; Index < 20; ++Index)
		{
			FDelayedEffect Effect;
			Effect.EffectType = FName(TEXT("Ordered"));
			Effect.IntParams.Add(Index);
			OrderManager.ScheduleEffect(Effect, 1, ETurnPhase::EventCheck);
		}

		// 排在第 2 回合阶段④，要推到超过第 2 回合才会触发
		OrderManager.RunTurns(2);

		if (Order.Num() != 20)
		{
			AddError(FString::Printf(TEXT("应触发 20 个，实际 %d 个"), Order.Num()));
			return false;
		}
		for (int32 Index = 0; Index < 20; ++Index)
		{
			if (Order[Index] != Index)
			{
				AddError(FString::Printf(
					TEXT("★ 执行顺序错乱：第 %d 位应为 %d，实为 %d"),
					Index, Index, Order[Index]));
				return false;
			}
		}
	}

	// --- 没有处理器的效果不应崩，只应被丢弃 ---
	{
		FTurnManager OrphanManager;
		OrphanManager.bAutoAdvancePlayerPhase = true;
		OrphanManager.StartGame();

		FDelayedEffect Effect;
		Effect.EffectType = FName(TEXT("NoSuchHandler"));
		OrphanManager.ScheduleEffect(Effect, 1, ETurnPhase::TurnEnd);

		OrphanManager.RunTurns(2);
		TestEqual(TEXT("无处理器的效果应被清出队列"),
			OrphanManager.GetPendingEffectCount(), 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ★ 回合推进的确定性
// ---------------------------------------------------------------------------
/**
 * 同样的初始状态 + 同样的操作，跑 N 回合必得同样结果。
 *
 * 这是整个模拟的地基。破了的话：存档读不回同一个世界、
 * bug 复现不了、AI 调参没有基准。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTurnDeterminismTest,
	"XW.Turn.Determinism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTurnDeterminismTest::RunTest(const FString& Parameters)
{
	auto RunScenario = [](TArray<FString>& OutLog)
	{
		FTurnManager Manager;
		Manager.bAutoAdvancePlayerPhase = true;

		Manager.RegisterEffectHandler(FName(TEXT("Log")),
			FDelayedEffectHandler::CreateLambda(
				[&OutLog, &Manager](const FDelayedEffect& Effect)
				{
					OutLog.Add(FString::Printf(TEXT("T%d 效果%d"),
						Manager.GetCurrentTurn(), Effect.IntParams[0]));
				}));

		for (int32 PhaseIndex = 0; PhaseIndex < (int32)ETurnPhase::Num; ++PhaseIndex)
		{
			Manager.OnPhase(static_cast<ETurnPhase>(PhaseIndex)).AddLambda(
				[&OutLog](int32 Turn, ETurnPhase Phase)
				{
					OutLog.Add(FString::Printf(TEXT("T%d P%d"), Turn, (int32)Phase));
				});
		}

		Manager.StartGame();

		// 用固定种子在推进过程中不断排新效果，
		// 制造出足够复杂的交错来暴露顺序问题
		FRandomStream Stream(20260830);
		for (int32 Turn = 0; Turn < 12; ++Turn)
		{
			const int32 Count = Stream.RandRange(0, 4);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FDelayedEffect Effect;
				Effect.EffectType = FName(TEXT("Log"));
				Effect.IntParams.Add(Stream.RandRange(0, 999));

				Manager.ScheduleEffect(Effect,
					Stream.RandRange(1, 3),
					static_cast<ETurnPhase>(Stream.RandRange(0, (int32)ETurnPhase::Num - 1)));
			}
			Manager.RunTurns(1);
		}
	};

	TArray<FString> LogA;
	TArray<FString> LogB;
	RunScenario(LogA);
	RunScenario(LogB);

	TestTrue(TEXT("两次运行都应产生日志"), LogA.Num() > 0);

	if (LogA.Num() != LogB.Num())
	{
		AddError(FString::Printf(
			TEXT("两次运行的事件数不同：%d vs %d"), LogA.Num(), LogB.Num()));
		return false;
	}

	for (int32 Index = 0; Index < LogA.Num(); ++Index)
	{
		if (LogA[Index] != LogB[Index])
		{
			AddError(FString::Printf(
				TEXT("★ 第 %d 条不一致：「%s」vs「%s」—— 回合推进不确定"),
				Index, *LogA[Index], *LogB[Index]));
			return false;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. 序列化：排队中的效果必须活过存档
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTurnSerializationTest,
	"XW.Turn.Serialization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTurnSerializationTest::RunTest(const FString& Parameters)
{
	FTurnManager Original;
	Original.bAutoAdvancePlayerPhase = true;
	Original.StartGame();
	Original.RunTurns(7);

	// 排一批还没到期的效果 —— 它们代表"进行到一半的仪式"
	for (int32 Index = 0; Index < 5; ++Index)
	{
		FDelayedEffect Effect;
		Effect.EffectType = FName(TEXT("Ritual"));
		Effect.IntParams.Add(Index);
		Effect.FloatParams.Add(Index * 1.5f);
		Original.ScheduleEffect(Effect, Index + 1, ETurnPhase::CivilizationResolution);
	}

	const int32 ExpectedTurn = Original.GetCurrentTurn();
	const int32 ExpectedPending = Original.GetPendingEffectCount();

	TArray<uint8> Bytes;
	{
		FMemoryWriter Writer(Bytes);
		Writer << Original;
	}

	FTurnManager Restored;
	{
		FMemoryReader Reader(Bytes);
		Reader << Restored;
	}

	TestEqual(TEXT("回合数应一致"), Restored.GetCurrentTurn(), ExpectedTurn);
	TestEqual(TEXT("阶段应一致"),
		(int32)Restored.GetCurrentPhase(), (int32)Original.GetCurrentPhase());

	// ★ 这条是延迟效果做成「数据」而非 lambda 的全部理由。
	//   若存的是 TFunction，读档后这些仪式会凭空消失，且不报任何错。
	TestEqual(TEXT("★ 排队中的效果必须活过存档"),
		Restored.GetPendingEffectCount(), ExpectedPending);

	TConstArrayView<FDelayedEffect> A = Original.GetPendingEffects();
	TConstArrayView<FDelayedEffect> B = Restored.GetPendingEffects();
	for (int32 Index = 0; Index < A.Num(); ++Index)
	{
		if (A[Index].EffectType != B[Index].EffectType
			|| A[Index].TriggerTurn != B[Index].TriggerTurn
			|| A[Index].TriggerPhase != B[Index].TriggerPhase
			|| A[Index].SequenceNumber != B[Index].SequenceNumber
			|| A[Index].IntParams != B[Index].IntParams)
		{
			AddError(FString::Printf(TEXT("第 %d 个效果的数据在往返后不一致"), Index));
			return false;
		}
	}

	// 读档后继续跑，效果应正常触发
	{
		int32 FireCount = 0;
		Restored.RegisterEffectHandler(FName(TEXT("Ritual")),
			FDelayedEffectHandler::CreateLambda(
				[&FireCount](const FDelayedEffect&) { ++FireCount; }));

		Restored.bAutoAdvancePlayerPhase = true;
		Restored.RunTurns(10);

		TestEqual(TEXT("读档后排队的效果应全部正常触发"), FireCount, ExpectedPending);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
