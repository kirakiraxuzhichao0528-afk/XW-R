// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "AI/Utility.h"
#include "MapGen/MapGenerator.h"
#include "World/Chronicle.h"
#include "AI/Errands.h"
#include "World/Combat.h"
#include "World/Items.h"
#include "World/Sequence.h"
#include "AI/Labor.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/BuildPlanner.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⭐⭐⭐ 效用骨架（M8.1）
 * ============================================================================
 *
 * 【⭐⭐ 这一组测试要证明的只有一件事：**换骨架没换行为**】
 *
 *   ⚠️ 2026-09-07 用户定（③ 甲）：**要求完全等价**，长跑基线 diff 必须为空。
 *
 *   ⭐ 证据分两层：
 *     ① ★★ 这里的 `BuildEquivalence` —— ⚠️ 从**公开的优先级表**重算一遍
 *        旧公式，断言效用层产出的分数与顺序**逐项相同**（非循环论证）
 *     ② ⭐⭐ `XW.Pantheon.Endurance` 的 600 回合基线 diff —— ⚠️ 必须为空
 *
 * 【⚠️⚠️ 我在拆分方案里写错过一次公式】
 *
 *   ⭐ 方案里写的是 `(表长 - 位次) / 表长 × Bias`。
 *   ⚠️⚠️ **那是错的** —— 旧 planner 用的是 `Bias / (位次 + 1)`。
 *      权重全为 1 时两者同序，⚠️ 但玩家一调权重（架构原则 7 唯一的介入口）
 *      两个公式给出的排序**不一样**。
 *   ⭐⭐ 下面的 `BiasedOrder` 就是专门盯这一条的。
 * ============================================================================
 */

namespace XWUtilityTest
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

	/** ⭐ 跑几回合，让城里真的有东西可建 */
	static void Advance(FXWWorld& World, int32 Turns)
	{
		for (int32 Index = 0; Index < Turns; ++Index)
		{
			World.AdvanceTurn();
		}
	}

	static FCityHandle FirstCity(const FXWWorld& World)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		return Cities.Num() > 0 ? Cities[0] : FCityHandle();
	}

	/**
	 * ⭐⭐ **旧算法的参考实现** —— ⚠️ 只用公开接口重写一遍。
	 *
	 * ⚠️ 刻意不调 `PlanBuildDecision` 里的任何东西：
	 *    ⭐ 用它去验它自己就成了循环论证。
	 *
	 * @return 按旧公式排出来的表内位次序列
	 */
	static void OldOrder(const FBuildInfluence& Influence, TArray<int32>& Out)
	{
		const TArray<FBuildPriorityEntry>& Table = XWBuild::GetPriorityTable();

		Out.Reset();
		for (int32 Index = 0; Index < Table.Num(); ++Index)
		{
			Out.Add(Index);
		}

		// ⚠️ 旧代码原样：分数 = Bias / (位次 + 1)，**稳定**排序
		Algo::StableSortBy(Out, [&Table, &Influence](int32 Index)
		{
			const FBuildPriorityEntry& Entry = Table[Index];
			return -(Influence.GetBias(Entry.Id, Entry.Track) / (float)(Index + 1));
		});
	}
}


// ---------------------------------------------------------------------------
// ⭐ 地基：排序、选优、边界
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWUtilityBasicsTest, "XW.Utility.Basics",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWUtilityBasicsTest::RunTest(const FString& Parameters)
{
	// --- ⚠️ 稳定排序：同分保持加入顺序 ---
	{
		TArray<FUtilityOption> Options;
		for (int32 Index = 0; Index < 5; ++Index)
		{
			FUtilityOption Option;
			Option.Id = FName(*FString::Printf(TEXT("Same%d"), Index));
			Option.Score = 1.0f;          // ⚠️ 全同分
			Option.Payload = Index;
			Options.Add(MoveTemp(Option));
		}

		XWUtility::SortByScore(Options);

		for (int32 Index = 0; Index < Options.Num(); ++Index)
		{
			// ★ 同分必须保持原顺序 —— ⚠️ 不然同一个种子重放会摆出不一样的城市
			TestEqual(TEXT("★ 同分保持加入顺序"), Options[Index].Payload, Index);
		}
	}

	// --- ⭐ 降序 + 选最高分的可行项 ---
	{
		TArray<FUtilityOption> Options;

		FUtilityOption High;
		High.Id = TEXT("High");
		High.Score = 9.0f;
		High.bViable = false;         // ⚠️ 分最高，但不可行
		Options.Add(MoveTemp(High));

		FUtilityOption Mid;
		Mid.Id = TEXT("Mid");
		Mid.Score = 5.0f;
		Options.Add(MoveTemp(Mid));

		FUtilityOption Low;
		Low.Id = TEXT("Low");
		Low.Score = 1.0f;
		Options.Add(MoveTemp(Low));

		XWUtility::SortByScore(Options);
		TestEqual(TEXT("降序"), Options[0].Id, FName(TEXT("High")));

		const int32 Chosen = XWUtility::ChooseBest(Options);
		// ★ ⭐⭐ 跳过不可行的那一项 —— 这正是旧 planner「取第一个建得了的」
		TestEqual(TEXT("★ 选中最高分的可行项"), Chosen, 1);

		FUtilityDecision Decision;
		Decision.Options = Options;
		Decision.ChosenIndex = Chosen;
		TestEqual(TEXT("可行项计数"), Decision.CountViable(), 2);
		TestTrue(TEXT("拿得到选中项"), Decision.GetChosen() != nullptr);
	}

	// --- ⚠️ 边界：一项都不可行 / 空表 ---
	{
		TArray<FUtilityOption> Empty;
		TestEqual(TEXT("★ 空表 → INDEX_NONE"),
			XWUtility::ChooseBest(Empty), (int32)INDEX_NONE);

		FUtilityOption Blocked;
		Blocked.Id = TEXT("Blocked");
		Blocked.bViable = false;
		TArray<FUtilityOption> AllBlocked;
		AllBlocked.Add(MoveTemp(Blocked));

		TestEqual(TEXT("★ 全不可行 → INDEX_NONE"),
			XWUtility::ChooseBest(AllBlocked), (int32)INDEX_NONE);

		FUtilityDecision Decision;
		Decision.Options = AllBlocked;
		Decision.ChosenIndex = XWUtility::ChooseBest(AllBlocked);
		// ⚠️ 什么都没选是**合法**的，不该崩
		TestTrue(TEXT("★ 没选中时 GetChosen 给 nullptr"),
			Decision.GetChosen() == nullptr);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ⚠️⚠️ 每个候选项都说得出为什么 —— ⭐ 被过滤的**尤其**要
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWUtilityWhyTest, "XW.Utility.Why",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWUtilityWhyTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWUtilityTest::Build(World);
	XWUtilityTest::Advance(World, 12);

	const FCityHandle City = XWUtilityTest::FirstCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("⚠️ 没有城 —— 这个测试的前提就不成立"));
		return false;
	}

	FBuildInfluence Influence;
	FUtilityDecision Decision;
	XWBuild::PlanBuildDecision(City, World, Influence, Decision);

	// ★ 候选表 = **整张优先级表**，⚠️ 不是"能建的那几项"
	TestEqual(TEXT("★ 候选数 = 优先级表长度"),
		Decision.Options.Num(), XWBuild::GetPriorityTable().Num());

	int32 Blocked = 0;
	for (const FUtilityOption& Option : Decision.Options)
	{
		// ★⭐⭐ 这一条是整层的关键：**每一项都说得出为什么**
		TestTrue(FString::Printf(TEXT("★ %s 有 Why"), *Option.Id.ToString()),
			!Option.Why.IsEmpty());

		TestTrue(TEXT("Payload 是有效的表内位次"),
			XWBuild::GetPriorityTable().IsValidIndex(Option.Payload));

		Blocked += Option.bViable ? 0 : 1;
	}

	// ⚠️⚠️ 这一条不是"数字好看"，是**观测层有没有开着**：
	//    ⭐ 一座刚起步的城绝大多数候选都建不了 ——
	//       如果这里是 0，说明被过滤的项**根本没进候选表**，
	//       ⭐⭐ 那么「神性回廊一座都建不出来而且不报错」那类病
	//          在面板上依然是一片空白。
	TestTrue(TEXT("★⭐⭐ 被过滤掉的候选项确实留在表里"), Blocked > 0);

	AddInfo(FString::Printf(TEXT("候选 %d 项｜可行 %d｜被过滤 %d"),
		Decision.Options.Num(), Decision.CountViable(), Blocked));

	// ⭐ 把被过滤的理由打出来 —— ⚠️ 这就是面板上那一列
	int32 Shown = 0;
	for (const FUtilityOption& Option : Decision.Options)
	{
		if (!Option.bViable && Shown < 6)
		{
			AddInfo(FString::Printf(TEXT("  ⚠️ %-24s 被过滤：%s"),
				*Option.Id.ToString(), *Option.Why));
			++Shown;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// ★★ ⭐⭐⭐ 等价：效用层选的东西 == 旧公式选的东西
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWUtilityBuildEquivalenceTest,
	"XW.Utility.BuildEquivalence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWUtilityBuildEquivalenceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWUtilityTest::Build(World);
	XWUtilityTest::Advance(World, 20);

	const TArray<FBuildPriorityEntry>& Table = XWBuild::GetPriorityTable();

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	TestTrue(TEXT("有城可验"), Cities.Num() > 0);

	// --- ① ⭐ 中性权重：顺序必须与旧公式逐项相同 ---
	{
		FBuildInfluence Influence;

		TArray<int32> Expected;
		XWUtilityTest::OldOrder(Influence, Expected);

		for (FCityHandle City : Cities)
		{
			FUtilityDecision Decision;
			XWBuild::PlanBuildDecision(City, World, Influence, Decision);

			for (int32 Index = 0; Index < Decision.Options.Num(); ++Index)
			{
				// ★★ 逐项对位次 —— ⚠️ 顺序错一位，长跑就是另一个世界
				TestEqual(TEXT("★★ 效用层的顺序 == 旧公式的顺序"),
					Decision.Options[Index].Payload, Expected[Index]);

				// ★ 分数也得是旧公式那个数
				const FBuildPriorityEntry& Entry = Table[Expected[Index]];
				const float Want =
					Influence.GetBias(Entry.Id, Entry.Track) / (float)(Expected[Index] + 1);
				TestEqual(TEXT("★ 分数 == Bias / (位次 + 1)"),
					Decision.Options[Index].Score, Want);
			}
		}
	}

	// --- ② ⭐⭐ 带权重：⚠️ 这一条盯的是我方案里写错的那个公式 ---
	{
		FBuildInfluence Influence;

		// ⚠️⚠️ 权重加在**表内第 1 项**（不是表尾）—— ⭐ 这个位置才**分得开**两个公式：
		//
		//     旧公式  Bias / (位次 + 1)          → 2 / 2   = 1.000
		//     错公式  (表长 − 位次) / 表长 × Bias → 20/21×2 ≈ 1.905
		//     第 0 项（权重 1）：旧 = 1.000，错 ≈ 1.000
		//
		//   ⭐ 于是**旧公式下两者同分**，稳定排序把第 0 项留在前面；
		//     ⚠️ 而错公式会把第 1 项顶到最前 —— ⭐⭐ 顺序不同，长跑就是另一个世界。
		//
		// ⚠️ 我一开始把权重加在表尾，⭐ 结果两个公式在那个位置**恰好相等**
		//    （1/(N−1+1) 与 (N−(N−1))/N 都等于 1/N）—— 断言过了，却什么也没证明。
		const int32 BiasedIndex = 1;
		Influence.ItemBias.Add(Table[BiasedIndex].Id, 2.0f);

		TArray<int32> Expected;
		XWUtilityTest::OldOrder(Influence, Expected);

		// ★★ 先确认这个用例**真的分得开**：旧公式必须仍把第 0 项排在第 1 项之前
		TestEqual(TEXT("★★ 用例有效性：旧公式下第 0 项仍在最前"), Expected[0], 0);
		TestEqual(TEXT("★★ 用例有效性：加权的第 1 项排第二"), Expected[1], BiasedIndex);

		FUtilityDecision Decision;
		XWBuild::PlanBuildDecision(Cities[0], World, Influence, Decision);

		for (int32 Index = 0; Index < Decision.Options.Num(); ++Index)
		{
			TestEqual(TEXT("★★ 带权重时顺序仍与旧公式一致"),
				Decision.Options[Index].Payload, Expected[Index]);
		}

		// ★ 分数也要逐项对上 —— ⚠️ 顺序对了但分数错了，M8.3 一改权重就露馅
		for (int32 Index = 0; Index < Decision.Options.Num(); ++Index)
		{
			const FBuildPriorityEntry& Entry = Table[Expected[Index]];
			const float Want =
				Influence.GetBias(Entry.Id, Entry.Track) / (float)(Expected[Index] + 1);
			TestEqual(TEXT("★ 带权重时分数 == Bias / (位次 + 1)"),
				Decision.Options[Index].Score, Want);
		}
	}
	// --- ③ ★ 选中项 == 排序后第一个可行项 ---
	{
		FBuildInfluence Influence;
		for (FCityHandle City : Cities)
		{
			FUtilityDecision Decision;
			XWBuild::PlanBuildDecision(City, World, Influence, Decision);

			int32 FirstViable = INDEX_NONE;
			for (int32 Index = 0; Index < Decision.Options.Num(); ++Index)
			{
				if (Decision.Options[Index].bViable)
				{
					FirstViable = Index;
					break;
				}
			}

			TestEqual(TEXT("★ 选中项 == 第一个可行项"),
				Decision.ChosenIndex, FirstViable);

			// ★ 薄壳 PlanNextItem 必须给出同一件东西
			FProductionItem Item;
			const bool bPlanned = XWBuild::PlanNextItem(City, World, Influence, Item);
			TestEqual(TEXT("★ PlanNextItem 与决策一致（有没有挑到）"),
				bPlanned, FirstViable != INDEX_NONE);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// ⭐ 决策记录：环形留存 + ⚠️ 同回合去重
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWUtilityLogRetentionTest, "XW.Utility.LogRetention",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWUtilityLogRetentionTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 环形：只留最近 N 回合 ---
	{
		FDecisionLog Log;
		Log.SetTurnsKept(5);

		for (int32 Turn = 1; Turn <= 20; ++Turn)
		{
			FUtilityDecision Decision;
			Decision.Layer = EDecisionLayer::Goal;
			Decision.Turn = Turn;
			Decision.Subject = TEXT("测试文明");
			Log.Record(MoveTemp(Decision));
			Log.PruneOlderThan(Turn);
		}

		// ★ 20 回合跑完只剩 5 条 —— ⚠️ 不裁的话 300 回合会爆
		TestEqual(TEXT("★ 只留最近 5 回合"), Log.Num(), 5);
		TestEqual(TEXT("★ 最新的是第 20 回合"), Log.GetLatestTurn(), 20);

		int32 Oldest = MAX_int32;
		Log.ForEach([&Oldest](const FUtilityDecision& Decision)
		{
			Oldest = FMath::Min(Oldest, Decision.Turn);
		});
		TestEqual(TEXT("★ 最老的是第 16 回合"), Oldest, 16);
	}

	// --- ⚠️⚠️ 同回合去重 ---
	//
	//   ⭐ 起因是个既有事实：`TickBuildPlanning` 是在遍历城市的循环体里调的，
	//      而它自己又遍历一遍所有城 —— ⚠️ C 座城每回合会跑 C×C 次城市决策。
	//   ⚠️ 不去重的话决策记录会被同一回合的重复项撑爆。
	{
		FDecisionLog Log;

		FCivilizationHandle Civ;
		FCityHandle City;

		for (int32 Repeat = 0; Repeat < 8; ++Repeat)
		{
			FUtilityDecision Decision;
			Decision.Layer = EDecisionLayer::Tactic;
			Decision.Civ = Civ;
			Decision.City = City;
			Decision.Turn = 7;
			Decision.Note = FString::Printf(TEXT("第 %d 次"), Repeat);
			Log.Record(MoveTemp(Decision));
		}

		// ★ 同一回合、同一主体、同一层 —— 只留一条
		TestEqual(TEXT("★ 同回合同主体只留一条"), Log.Num(), 1);

		// ★ ⭐ 留的是**最后**那一条：后跑的那次看到的世界更新
		TArray<const FUtilityDecision*> Found;
		Log.GetDecisionsAt(Civ, 7, Found);
		TestEqual(TEXT("查得到"), Found.Num(), 1);
		if (Found.Num() == 1)
		{
			TestEqual(TEXT("★ 留的是最后一条"), Found[0]->Note, FString(TEXT("第 7 次")));
		}

		// ⚠️ 不同层不该互相覆盖
		FUtilityDecision Goal;
		Goal.Layer = EDecisionLayer::Goal;
		Goal.Civ = Civ;
		Goal.Turn = 7;
		Log.Record(MoveTemp(Goal));
		TestEqual(TEXT("★ 不同层各留各的"), Log.Num(), 2);
	}

	// --- ⭐⭐ 世界里真的在记 ---
	{
		FXWWorld World;
		XWUtilityTest::Build(World);
		XWUtilityTest::Advance(World, 6);

		const FDecisionLog& Log = World.GetDecisionLog();

		// ★ 长跑里决策记录**不是空的** ——
		//   ⚠️ 空的话就是第二十次"系统不报错地关着"
		TestTrue(TEXT("★⭐⭐ 世界里记下了决策"), Log.Num() > 0);
		// ⚠️⚠️ 回合号的语义：决策记在**刚结算完的那个回合**上。
		//    ⭐ `AdvanceTurn` 返回时世界已经跨到下一回合，
		//       所以 `GetLatestTurn() == GetCurrentTurn() - 1` —— ⚠️ 不是相等。
		//    ⭐⭐ 记在这里免得下次有人"顺手改成相等"。
		TestEqual(TEXT("★ 最新记录 == 刚结算完的那个回合"),
			Log.GetLatestTurn(), World.GetCurrentTurn() - 1);

		int32 GoalCount = 0;
		int32 StrategyCount = 0;
		int32 TacticCount = 0;
		Log.ForEach([&](const FUtilityDecision& Decision)
		{
			GoalCount     += (Decision.Layer == EDecisionLayer::Goal)     ? 1 : 0;
			StrategyCount += (Decision.Layer == EDecisionLayer::Strategy) ? 1 : 0;
			TacticCount   += (Decision.Layer == EDecisionLayer::Tactic)   ? 1 : 0;
		});

		// ★ ⭐⭐ 三层都在 —— ⚠️ 战略层现在是占位，但**必须看得见**
		//   （2026-09-07 用户定：② 甲 —— 面板形状一次定死）
		TestTrue(TEXT("★ 目标层有记录"), GoalCount > 0);
		TestTrue(TEXT("★ 战略层有记录（⏳ 占位）"), StrategyCount > 0);
		TestTrue(TEXT("★ 战术层有记录"), TacticCount > 0);

		AddInfo(FString::Printf(TEXT("决策记录 %d 条｜目标 %d｜战略 %d｜战术 %d"),
			Log.Num(), GoalCount, StrategyCount, TacticCount));
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★ ⭐⭐ 劳力定价：**正在被培养的人抢得动，但抢得肉疼**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWLaborPricingTest, "XW.Utility.LaborPricing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLaborPricingTest::RunTest(const FString& Parameters)
{
	/**
	 * ⚠️⚠️ 这条盯的是 M8.3-6 收编的那件事：
	 *
	 *   ⭐ 在岗专家**不在** `WorkAssignments` 里 —— ⚠️ 于是在经纪人眼里他是"闲人"，
	 *      ⭐⭐ 驻防 / 改良 / 贸易 / 建城 谁都能**零成本**拿走。
	 *   ⚠️ 而「沐浴神恩必须在特色区域上岗」是突破的前置 ——
	 *      ⭐⭐ 抽走一个沐浴过的人，等于把整条晋升链上的投资**默默扔掉**。
	 *
	 * ⭐ 用户定的是「在岗专家**可以**被抽走」—— ⚠️ 可以，但要出得起价。
	 */

	FXWWorld World;
	XWUtilityTest::Build(World);
	XWUtilityTest::Advance(World, 8);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (Civs.Num() == 0)
	{
		AddError(TEXT("⚠️ 没有文明"));
		return false;
	}

	const FCivilizationHandle Civ = Civs[0];
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData || CivData->People.Num() == 0)
	{
		AddError(TEXT("⚠️ 没有人"));
		return false;
	}

	// --- ⭐ 挑一个人，把他标成"沐浴过神恩" ---
	const FPersonHandle Chosen = CivData->People[0];
	if (FPerson* Person = World.GetEntities().FindPerson(Chosen))
	{
		Person->bBathedInGrace = true;
	}

	FLaborHolding Holding;
	const bool bHeld = XWLabor::GetHolding(World, Chosen, Holding);

	// ★★ ⭐⭐ 他不再是"闲人" —— ⚠️ 这就是这一步收编的全部内容
	TestTrue(TEXT("★★ 沐浴过神恩的人**有主**了（不再被当成闲人）"), bHeld);
	TestEqual(TEXT("★ 归「Ascension」"),
		Holding.Holder, FName(TEXT("Ascension")));

	const float Bar = (Holding.Value + Holding.ReleaseCost)
		* (1.0f + World.LaborParams.RedeemMargin);

	// --- ⚠️ 低价抢不走 ---
	{
		FLaborRequest Request;
		Request.Requester = TEXT("TestCheap");
		Request.Count = 1;
		Request.Score = Bar - 1.0f;         // ⚠️ 差一点点
		Request.Why = TEXT("低价试抢");
		Request.Filter = [Chosen](FPersonHandle Who, const FPerson&)
		{
			return Who == Chosen;
		};

		TArray<FLaborGrant> Grants;
		const int32 Got = XWLabor::Claim(World, Civ, Request, Grants);

		// ★★ 出价不够就抢不走
		TestEqual(TEXT("★★ 出价低于门槛 → 抢不走"), Got, 0);
	}

	// --- ⭐ 高价抢得走（⚠️ 用户定：**可以**被抽走）---
	{
		FLaborRequest Request;
		Request.Requester = TEXT("TestRich");
		Request.Count = 1;
		Request.Score = Bar + 1.0f;
		Request.Why = TEXT("高价试抢");
		Request.Filter = [Chosen](FPersonHandle Who, const FPerson&)
		{
			return Who == Chosen;
		};

		TArray<FLaborGrant> Grants;
		const int32 Got = XWLabor::Claim(World, Civ, Request, Grants);

		// ★★ ⭐ 「可以被抽走」—— ⚠️ 只是要出得起价
		TestEqual(TEXT("★★ 出价高于门槛 → 抢得走"), Got, 1);
		if (Got == 1)
		{
			TestTrue(TEXT("★ 标记为**赎来的**"), Grants[0].bRedeemed);
			TestEqual(TEXT("★ 赎自「Ascension」"),
				Grants[0].From, FName(TEXT("Ascension")));
		}
	}

	AddInfo(FString::Printf(TEXT("沐浴过的人：占用分 %.1f｜赎回门槛 %.2f"),
		Holding.Value, Bar));

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M8.4：**补上的那几条行为真的在跑**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWErrandsTest, "XW.Utility.Errands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWErrandsTest::RunTest(const FString& Parameters)
{
	/**
	 * ⚠️⚠️ 这一组盯的是三条「接口做好了、没人调」的行为：
	 *   ① 采集安抚物（M5 起只有测试调）
	 *   ② 捡起地上的东西（M7.6 起没人捡）
	 *   ③ 救助重伤者（M7.3 起零调用方）
	 *
	 * ⭐⭐ 断言的形状统一是：**它真的发生过**，⚠️ 而不是「API 存在」。
	 */

	// --- ⭐ ② 捡起地上的东西 ---
	{
		FXWWorld World;
		XWUtilityTest::Build(World);
		XWUtilityTest::Advance(World, 3);

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		const FCivilization* CivData =
			World.GetEntities().FindCivilization(Civs[0]);

		FPersonHandle Walker;
		for (FPersonHandle Handle : CivData->People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (Person && Person->IsOnMap() && Person->IsStanding())
			{
				Walker = Handle;
				break;
			}
		}

		if (!Walker.IsSet())
		{
			AddError(TEXT("⚠️ 地图上没有站着的人 —— 用例失效"));
			return false;
		}

		const int32 Tile =
			World.GetEntities().FindPerson(Walker)->TileIndex;

		// ⭐ 在他脚下丢一件东西
		const FItemHandle Item = XWItems::Create(World, TEXT("Appeasement.Generic"),
			FItemLocation::OnTile(Tile));
		if (!TestTrue(TEXT("造得出一件道具"), Item.IsSet())) { return false; }

		TArray<FItemHandle> Before;
		XWItems::GetOnTile(World, Tile, Before);
		TestTrue(TEXT("东西确实躺在地上"), Before.Num() > 0);

		const int32 Picked = XWErrands::TickScavenging(World);

		TArray<FItemHandle> After;
		XWItems::GetOnTile(World, Tile, After);

		// ★★ ⭐⭐ 在 M8.4 之前，⚠️ 这件东西会**永远躺在那儿**
		TestTrue(TEXT("★★ 地上的东西被捡起来了"), Picked > 0);
		TestTrue(TEXT("★ 地上少了一件"), After.Num() < Before.Num());
	}

	// --- ⭐ ③ 救助重伤者：⚠️ 只救自己人、按序列优先 ---
	{
		FXWWorld World;
		XWUtilityTest::Build(World);
		XWUtilityTest::Advance(World, 3);

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		const FCivilization* CivData =
			World.GetEntities().FindCivilization(Civs[0]);

		// ⭐ 造一个重伤的圣徒（⚠️ 凡人不救 —— 自愈就够了）
		FPersonHandle Fallen;
		for (FPersonHandle Handle : CivData->People)
		{
			if (FPerson* Person = World.GetEntities().FindPerson(Handle))
			{
				Person->Rank = ESequenceRank::Saint;
				XWCombat::EnsureHealth(*Person, World.CombatParams);
				Person->CurrentHealth = 0.0f;
				Person->bIncapacitated = true;
				Fallen = Handle;
				break;
			}
		}

		if (!Fallen.IsSet())
		{
			AddError(TEXT("⚠️ 造不出重伤者 —— 用例失效"));
			return false;
		}

		const float Before =
			World.GetEntities().FindPerson(Fallen)->CurrentHealth;

		const int32 Saved = XWErrands::TickRescue(World);

		const float After =
			World.GetEntities().FindPerson(Fallen)->CurrentHealth;

		// ★★ ⭐⭐ `Rescue` 从 M7.3 起零调用方 —— ⚠️ 这是它的第一个
		TestTrue(TEXT("★★ 有人被救了"), Saved > 0);
		TestTrue(TEXT("★★ 重伤者真的回了血"), After > Before);
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M8.5：**编年史真的记下了大事，而且读得懂**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWChronicleTest, "XW.Utility.Chronicle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWChronicleTest::RunTest(const FString& Parameters)
{
	/**
	 * ⚠️⚠️ 这一组盯的是 M8 目标的**另一半**：
	 *   > 「8 个 AI 自己跑完 300 回合，⭐⭐ **产出一份可读的历史**」
	 *
	 * ⭐ 断言的形状：**它真的记下来了**、⚠️ 而且**拼得出人话**。
	 */

	// --- ⭐⭐ 存的是**参数**，句子在显示时才拼 ---
	{
		FChronicleEntry Entry;
		Entry.Turn = 312;
		Entry.Kind = EChronicleKind::GodFell;
		Entry.SubjectName = TEXT("克图格亚");
		Entry.OtherName = TEXT("无面者");
		Entry.Amount = 1000.0f;

		const FString Line = XWChronicle::Describe(Entry);
		AddInfo(FString::Printf(TEXT("⭐ %s"), *Line));

		// ★★ ⚠️ 名字与弑神者都要出现在句子里 —— ⭐ 那是这一条的全部信息量
		TestTrue(TEXT("★★ 句子里有神的名字"), Line.Contains(TEXT("克图格亚")));
		TestTrue(TEXT("★★ 句子里有弑神者"), Line.Contains(TEXT("无面者")));
	}

	// --- ⚠️⚠️ 名字是**当场快照**的 —— ⭐ 实体没了，历史还在 ---
	{
		FXWWorld World;
		XWUtilityTest::Build(World);
		XWUtilityTest::Advance(World, 2);

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::CivilizationFell;
		Entry.Civ = Civs[0];
		XWChronicle::Note(World, MoveTemp(Entry));

		const int32 Count = World.GetChronicle().Num();
		TestTrue(TEXT("记下了"), Count > 0);

		const FChronicleEntry& Saved = World.GetChronicle().GetEntries().Last();

		// ★★ ⭐ `Note` 会补上名字 —— ⚠️ 过了这一刻那个文明就可能不存在了
		TestTrue(TEXT("★★ 名字被当场快照了"), !Saved.SubjectName.IsEmpty());
		TestEqual(TEXT("★ 回合号是当前回合"),
			Saved.Turn, World.GetCurrentTurn());

		// ⭐⭐ 把那个文明**真的删掉**，⚠️ 历史必须还读得出来
		World.GetEntities().RemoveCivilization(Civs[0]);

		const FString Line = XWChronicle::Describe(Saved);
		TestTrue(TEXT("★★★ ⭐⭐ 文明没了，那句历史**仍然读得出来**"),
			Line.Contains(Saved.SubjectName));
		AddInfo(FString::Printf(TEXT("⭐ 删掉文明之后仍然读得出：%s"), *Line));
	}

	// --- ⭐⭐⭐ 长跑里**真的产出了历史** ---
	{
		FXWWorld World;
		XWUtilityTest::Build(World);
		XWUtilityTest::Advance(World, 60);

		const FChronicle& Book = World.GetChronicle();

		AddInfo(FString::Printf(TEXT("60 回合产出 %d 条编年史"), Book.Num()));
		for (const FChronicleEntry& Entry : Book.GetEntries())
		{
			AddInfo(FString::Printf(TEXT("  第 %3d 回合  %s"),
				Entry.Turn, *XWChronicle::Describe(Entry)));
		}

		// ★★★ ⭐⭐ 这一条就是 M8 目标的另一半 ——
		//    ⚠️ 空的话，「产出一份可读的历史」就是一句空话
		TestTrue(TEXT("★★★ 60 回合里**真的发生过大事**（编年史非空）"),
			Book.Num() > 0);

		// ⚠️ 每一条都要拼得出话 —— ⭐ 不能有「？」那种兜底
		for (const FChronicleEntry& Entry : Book.GetEntries())
		{
			const FString Line = XWChronicle::Describe(Entry);
			TestTrue(FString::Printf(TEXT("★ 第 %d 回合那条读得懂"), Entry.Turn),
				!Line.IsEmpty() && Line != TEXT("？"));
		}
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M8.5-6：**只记变化，不记状态**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWMassRogueEscalationTest,
	"XW.Utility.MassRogueEscalation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMassRogueEscalationTest::RunTest(const FString& Parameters)
{
	/**
	 * ⚠️⚠️ 这一条盯的是 M8.5 自己的题目：「**可读的**历史」。
	 *
	 *   ⭐ 600 回合长跑里，最后十条有八条是同一句
	 *      「文明1·城1 同时疯了 4 个人」—— ⚠️ 只有回合号不同。
	 *   ⭐⭐ 阈值没定错，错在**同一件事的持续状态**被记成了九件事。
	 *
	 * ⭐ 判定被抽成纯函数就是为了这里：⚠️ 不需要造世界，六种情形一条不落。
	 */

	TMap<FCityHandle, int32> Peaks;

	// ⚠️ 两座城 —— ⭐ 顺带验「峰值是**按城**分开的」
	const FCityHandle A(0, 1);
	const FCityHandle B(1, 1);

	const int32 Threshold = 3;
	int32 Prev = -1;

	auto Ask = [&](FCityHandle City, int32 Count)
	{
		Prev = -1;
		return XWChronicle::ShouldNoteMassRogue(Peaks, City, Count, Threshold, Prev);
	};

	// --- ① ⚠️ 没到阈值 —— ⭐ 不是大事 ---
	TestFalse(TEXT("★ ① 2 人不到阈值，不记"), Ask(A, 2));

	// --- ② ⭐⭐ 首发 —— ⚠️ `Prev` 必须是 0，文案靠它走「首发」那句 ---
	TestTrue(TEXT("★★ ② 第一次到 4 人，记"), Ask(A, 4));
	TestEqual(TEXT("★★ ② 首发的上次峰值是 0"), Prev, 0);

	// --- ③ ⚠️⚠️ **平了不记** —— ⭐ 这就是刷屏的那八行 ---
	TestFalse(TEXT("★★★ ③ 还是 4 人，不记（这就是刷屏那八行）"), Ask(A, 4));
	TestFalse(TEXT("★★★ ③ 连着第三回合 4 人，还是不记"), Ask(A, 4));

	// --- ④ ⭐ 降了不记 —— ⚠️ 但还在阈值上，这一轮**没结束** ---
	TestFalse(TEXT("★★ ④ 掉到 3 人，不记"), Ask(A, 3));

	// --- ⑤ ⭐⭐ 比的是**本轮峰值**，不是上一回合的数（① 甲）---
	//
	//   ⚠️ 刚才是 4 → 3。⭐ 现在 4：比上一回合（3）多，
	//      ⚠️⚠️ 但**没超过本轮峰值 4** —— 所以不记。
	TestFalse(TEXT("★★★ ⑤ 4→3→4：比上回合多，但没破本轮峰值，不记"), Ask(A, 4));

	// --- ⑥ ⭐⭐ 真的创新高 —— ⚠️ 记，且带上上一次的峰值 ---
	TestTrue(TEXT("★★★ ⑥ 涨到 7 人，记"), Ask(A, 7));
	TestEqual(TEXT("★★★ ⑥ 带出上一次的峰值 4"), Prev, 4);

	// --- ⑦ ⚠️ 另一座城互不干扰 ---
	TestTrue(TEXT("★★ ⑦ 城 B 首发 3 人，记"), Ask(B, 3));
	TestEqual(TEXT("★★ ⑦ 城 B 是**自己的**首发"), Prev, 0);

	// --- ⑧ ⭐⭐⭐ 掉到阈值下 = 这一轮结束（② 甲）---
	//
	//   ⚠️⚠️ 这一步最容易漏：⭐ 生产代码里必须**每座城都过一遍**，
	//      ⚠️ 只遍历「这回合有人疯的城」的话，从 7 人直接归零的城
	//      ⭐⭐ 就**永远清不掉峰值** —— 于是它再也记不进编年史，而且不报错。
	TestFalse(TEXT("★★ ⑧ 城 A 归零，不记"), Ask(A, 0));

	// --- ⑨ ⭐⭐⭐ 新一轮暴发 —— ⚠️ 哪怕只有 3 人（远低于旧峰值 7）---
	TestTrue(TEXT("★★★ ⑨ 平静之后再暴发，算新一轮，记"), Ask(A, 3));
	TestEqual(TEXT("★★★ ⑨ 是**新一轮的首发**，不是「从 7 降到 3」"), Prev, 0);

	// --- ⑩ ⚠️ 城 B 那一轮**没被 A 的事影响** ---
	TestFalse(TEXT("★ ⑩ 城 B 还是 3 人，不记"), Ask(B, 3));

	// --- ⭐ 两句话真的不一样 ---
	{
		FChronicleEntry First;
		First.Kind = EChronicleKind::MassRogue;
		First.SubjectName = TEXT("城1");
		First.Count = 4;
		First.Amount = 0.0f;              // ⭐ 首发

		FChronicleEntry Worse = First;
		Worse.Count = 7;
		Worse.Amount = 4.0f;              // ⭐ 恶化

		const FString L1 = XWChronicle::Describe(First);
		const FString L2 = XWChronicle::Describe(Worse);
		AddInfo(FString::Printf(TEXT("⭐ 首发：%s"), *L1));
		AddInfo(FString::Printf(TEXT("⭐ 恶化：%s"), *L2));

		// ★★ ⚠️ 分不出「又疯了一批」和「一直在疯」的话，换文案就白换了
		TestNotEqual(TEXT("★★ 首发与恶化不是同一句话"), L1, L2);
		TestTrue(TEXT("★★ 恶化那句说得出「从几涨到几」"),
			L2.Contains(TEXT("4")) && L2.Contains(TEXT("7")));
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M8.3-8：**产能总账 —— 把猜换成账**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWProductionLedgerTest,
	"XW.Utility.ProductionLedger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWProductionLedgerTest::RunTest(const FString& Parameters)
{
	/**
	 * ⚠️ M8.2 之后「神性回廊 3 → 2」被读成了「产能竞争」——
	 *    ⭐ 而原话就写着**没有证实**。
	 * ⭐⭐ 这一组盯的是：总账**真的分得出**那五种病。
	 */

	// --- ⭐ 五种病在总账上长得不一样 ---
	{
		FProductionLedger Ledger;

		// ⭐ 名额病：想过很多次，⚠️ 一次都不可行，理由全是名额
		for (int32 Index = 0; Index < 10; ++Index)
		{
			Ledger.NoteConsidered(TEXT("名额病"), false, EBuildBlockReason::DistrictSlots);
		}

		// ⭐ 打分病：可行了 10 次，⚠️ 一次都没被选中
		for (int32 Index = 0; Index < 10; ++Index)
		{
			Ledger.NoteConsidered(TEXT("打分病"), true, EBuildBlockReason::None);
		}

		// ⭐ 产能病：选中了、投了一堆锤子，⚠️ 完不成
		Ledger.NoteConsidered(TEXT("产能病"), true, EBuildBlockReason::None);
		Ledger.NoteChosen(TEXT("产能病"));
		for (int32 Index = 0; Index < 10; ++Index)
		{
			Ledger.NoteInvested(TEXT("产能病"), 5.0f);
		}

		// ⭐ 神性病：锤子够了，⚠️ 卡在等神性
		Ledger.NoteChosen(TEXT("神性病"));
		for (int32 Index = 0; Index < 7; ++Index)
		{
			Ledger.NoteDivinityStall(TEXT("神性病"));
		}

		const FBuildAccount* Slots = Ledger.Find(TEXT("名额病"));
		const FBuildAccount* Score = Ledger.Find(TEXT("打分病"));
		const FBuildAccount* Hammer = Ledger.Find(TEXT("产能病"));
		const FBuildAccount* Divine = Ledger.Find(TEXT("神性病"));

		if (!Slots || !Score || !Hammer || !Divine)
		{
			AddError(TEXT("⚠️ 总账没记住 —— 后面的断言没有意义"));
			return false;
		}

		// ★★ ⭐⭐ 名额病：⚠️ 可行 0，⭐ 而且说得出是哪一条挡的
		TestEqual(TEXT("★★ 名额病：一次都不可行"), Slots->Viable, 0);
		TestEqual(TEXT("★★★ 名额病：⭐⭐ 挡路理由是**名额**，不是「建不了」"),
			(int32)Slots->GetTopBlockReason(), (int32)EBuildBlockReason::DistrictSlots);

		// ★★ ⭐ 打分病：⚠️ 与名额病的区别就在这儿 —— 它**够得着**，只是没被选
		TestEqual(TEXT("★★ 打分病：可行 10 次"), Score->Viable, 10);
		TestEqual(TEXT("★★★ 打分病：⚠️ 一次都没被选中"), Score->Chosen, 0);
		TestEqual(TEXT("★★ 打分病：⭐ 没有挡路理由"),
			(int32)Score->GetTopBlockReason(), (int32)EBuildBlockReason::None);

		// ★★ ⭐ 产能病：投了 50 锤，⚠️ 完成 0 次
		TestEqual(TEXT("★★ 产能病：投了 50 锤"), Hammer->Invested, 50.0f);
		TestEqual(TEXT("★★★ 产能病：⚠️ 一次都没完成"), Hammer->Completed, 0);

		// ★★ ⭐ 神性病：⚠️ 唯一一种「锤子明明够了」的
		TestEqual(TEXT("★★★ 神性病：卡了 7 回合"), Divine->DivinityStallTurns, 7);

		// ★★ ⚠️⚠️ 四种病**互不串味** —— ⭐ 串了的话这张表就分不出病
		TestEqual(TEXT("★★ 打分病没有卡神性"), Score->DivinityStallTurns, 0);
		TestEqual(TEXT("★★ 名额病没投过锤子"), Hammer->Invested > 0.0f, true);
		TestEqual(TEXT("★★ 名额病一锤没投"), Slots->Invested, 0.0f);
	}

	// --- ⭐ 平均等待 ---
	{
		FProductionLedger Ledger;
		Ledger.NoteCompleted(TEXT("楼"), 10);
		Ledger.NoteCompleted(TEXT("楼"), 20);

		const FBuildAccount* A = Ledger.Find(TEXT("楼"));
		TestTrue(TEXT("★ 记住了"), A != nullptr);
		if (A)
		{
			TestEqual(TEXT("★★ 平均等了 15 回合"), A->GetAverageWait(), 15.0f);
		}

		// ⚠️ 没盖过戳的当 0 算 —— ⭐ 别让一个负数把平均拉成负的
		Ledger.NoteCompleted(TEXT("楼"), -5);
		const FBuildAccount* B = Ledger.Find(TEXT("楼"));
		if (B)
		{
			TestEqual(TEXT("★★ ⚠️ 负的等待当 0 算"), B->WaitTurnsTotal, 30);
		}
	}

	// --- ⚠️⚠️ 遍历顺序必须**确定** ---
	{
		// ⭐ `TMap` 是哈希序 —— ⚠️ 不排的话面板每次刷出来的顺序都不一样
		FProductionLedger Ledger;
		Ledger.NoteChosen(TEXT("Zebra"));
		Ledger.NoteChosen(TEXT("Apple"));
		Ledger.NoteChosen(TEXT("Monument"));

		TArray<TPair<FName, FBuildAccount>> Rows;
		Ledger.GetSorted(Rows);

		if (Rows.Num() == 3)
		{
			TestEqual(TEXT("★★ 按名字排好序 [0]"), Rows[0].Key.ToString(), FString(TEXT("Apple")));
			TestEqual(TEXT("★★ 按名字排好序 [1]"), Rows[1].Key.ToString(), FString(TEXT("Monument")));
			TestEqual(TEXT("★★ 按名字排好序 [2]"), Rows[2].Key.ToString(), FString(TEXT("Zebra")));
		}
		else
		{
			AddError(TEXT("⚠️ 行数不对"));
		}
	}

	// --- ⭐⭐⭐ 长跑里总账**真的在记** ---
	{
		FXWWorld World;
		XWUtilityTest::Build(World);
		XWUtilityTest::Advance(World, 40);

		const FProductionLedger& Ledger = World.GetProductionLedger();

		TArray<TPair<FName, FBuildAccount>> Rows;
		Ledger.GetSorted(Rows);

		AddInfo(FString::Printf(TEXT("⭐ 40 回合后总账有 %d 行"), Rows.Num()));
		for (const TPair<FName, FBuildAccount>& Row : Rows)
		{
			const FBuildAccount& A = Row.Value;
			AddInfo(FString::Printf(
				TEXT("  %-22s 想过 %3d 可行 %3d 选中 %2d 投入 %6.0f 完成 %2d  挡：%s"),
				*Row.Key.ToString(), A.Considered, A.Viable, A.Chosen,
				A.Invested, A.Completed,
				GetBuildBlockReasonName(A.GetTopBlockReason())));
		}

		// ★★★ ⚠️ 空的话这一整步就白做了
		TestTrue(TEXT("★★★ 总账非空 —— ⭐ 三个采集点至少接上了一个"), Rows.Num() > 0);

		// ★★ ⭐⭐ 三个采集点**都要**有读数 ——
		//    ⚠️⚠️ 少接一个不会报错，⭐ 只会让那一类病永远查不出来
		int32 WithConsidered = 0;
		int32 WithChosen = 0;
		int32 WithInvested = 0;
		for (const TPair<FName, FBuildAccount>& Row : Rows)
		{
			WithConsidered += (Row.Value.Considered > 0) ? 1 : 0;
			WithChosen     += (Row.Value.Chosen > 0) ? 1 : 0;
			WithInvested   += (Row.Value.Invested > 0.0f) ? 1 : 0;
		}

		TestTrue(TEXT("★★ 采集点①：有项目被打过分"), WithConsidered > 0);
		TestTrue(TEXT("★★ 采集点①：有项目被选中过"), WithChosen > 0);
		TestTrue(TEXT("★★★ 采集点②：⚠️ 真的有锤子投下去了"), WithInvested > 0);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
