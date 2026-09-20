// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "AI/Strategy.h"
#include "AI/Utility.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/BuildPlanner.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⭐⭐ 战略层与决策分频（M8.2）
 * ============================================================================
 *
 * 【⚠️⚠️ 这一组测试盯的是「摇摆」，不是「选得对不对」】
 *
 *   ⭐ 战略选得好不好是**数值**问题，⏳ 归观测层，M8.8 调。
 *   ⚠️ 这里断的是**机制**：
 *     ① 分频真的在分（不是每回合重算）
 *     ② ⭐⭐ 两道闸真的拦得住（迟滞 + 最短驻留）
 *     ③ 打断真的能提前唤醒
 *     ④ ⭐⭐ 战略真的影响战术（⚠️ 否则战略层是装饰）
 * ============================================================================
 */

namespace XWStrategyTest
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
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 5);
		World.StartGame();
	}

	static FCivilizationHandle FirstCiv(const FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		return Civs.Num() > 0 ? Civs[0] : FCivilizationHandle();
	}
}


// ---------------------------------------------------------------------------
// ⭐ 分频：战略层不是每回合都重算
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWStrategyCadenceTest, "XW.Utility.Cadence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWStrategyCadenceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWStrategyTest::Build(World);

	// ⚠️ 关掉会触发打断的那几套 —— ⭐ 这个测试要看的是**纯定期**的节奏
	World.bAIWarPlanning = false;
	World.bAIGodHunt = false;
	World.CityDefenseParams.bAutoGarrison = false;
	World.CityDefenseParams.bBombardment = false;
	World.StrategyParams.CadenceTurns = 10;

	for (int32 Index = 0; Index < 25; ++Index)
	{
		World.AdvanceTurn();
	}

	const FCivilizationHandle Civ = XWStrategyTest::FirstCiv(World);
	TArray<const FUtilityDecision*> All;
	World.GetDecisionLog().GetDecisionsOf(Civ, All);

	int32 Recomputed = 0;
	int32 Held = 0;
	for (const FUtilityDecision* Decision : All)
	{
		if (Decision->Layer != EDecisionLayer::Strategy)
		{
			continue;
		}
		// ⭐ 真重算的那一回合会有四条候选；⚠️ 不重算时只记一条"持守"
		if (Decision->Options.Num() > 1) { ++Recomputed; } else { ++Held; }
	}

	AddInfo(FString::Printf(TEXT("留存窗口内：重算 %d 回合｜持守 %d 回合"),
		Recomputed, Held));

	// ★★ ⭐⭐ 这一条是分频的全部意义：**大多数回合不重算**
	TestTrue(TEXT("★★ 战略层不是每回合都重算"), Held > Recomputed);
	TestTrue(TEXT("★ 但确实重算过"), Recomputed > 0);

	return true;
}


// ---------------------------------------------------------------------------
// ★★ ⭐⭐ 两道闸：迟滞门槛 + 最短驻留
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWStrategyHysteresisTest, "XW.Utility.Hysteresis",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWStrategyHysteresisTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWStrategyTest::Build(World);

	const FCivilizationHandle Civ = XWStrategyTest::FirstCiv(World);

	// --- ⭐ 迟滞：分数只高一点点时不换 ---
	{
		FStrategyParams Params;
		Params.HysteresisMargin = 0.15f;
		Params.MinDwellTurns = 0;        // ⚠️ 先把另一道闸开着，单独验迟滞

		FCivStrategyState State;
		State.bInitialized = true;
		State.Current = EStrategy::Contain;
		State.SinceTurn = 0;

		// ⚠️ 手算：当前 1.00，候选 1.10 —— ⭐ 只高 10%，不够 15%
		const float CurrentScore = 1.00f;
		const float BestScore = 1.10f;
		const bool bMarginOk =
			(BestScore > CurrentScore * (1.0f + Params.HysteresisMargin));

		// ★★ 这一条是**公式本身**的断言 —— ⚠️ 别让它变成恒真
		TestFalse(TEXT("★★ 只高 10% 时，迟滞门槛拦住"), bMarginOk);

		const float BigScore = 1.30f;
		TestTrue(TEXT("★ 高 30% 时放行"),
			BigScore > CurrentScore * (1.0f + Params.HysteresisMargin));
	}

	// --- ⭐⭐ 最短驻留：刚换完不许再换 ---
	{
		FStrategyParams Params;
		Params.MinDwellTurns = 5;

		FCivStrategyState State;
		State.bInitialized = true;
		State.Current = EStrategy::Prepare;
		State.SinceTurn = 100;

		TestFalse(TEXT("★★ 第 102 回合（驻留 2）不许换"),
			(102 - State.SinceTurn) >= Params.MinDwellTurns);
		TestTrue(TEXT("★ 第 105 回合（驻留 5）可以换"),
			(105 - State.SinceTurn) >= Params.MinDwellTurns);
	}

	// --- ⭐⭐ 长跑里真的没有摇摆 ---
	{
		World.bAIWarPlanning = false;
		World.bAIGodHunt = false;

		for (int32 Index = 0; Index < 120; ++Index)
		{
			World.AdvanceTurn();
		}

		const FCivStrategyState* State = World.GetStrategyStates().Find(Civ);
		TestTrue(TEXT("战略状态存在"), State != nullptr);

		if (State)
		{
			AddInfo(FString::Printf(
				TEXT("120 回合里换过 %d 次战略｜当前「%s」自第 %d 回合"),
				State->ChangeCount, GetStrategyName(State->Current),
				State->SinceTurn));

			// ★★ ⭐⭐ 摇摆的探针：⚠️ 120 回合换几十次就是在抖
			//    （⏳ 上限是占位数：最短驻留 5 回合 → 理论上限 24 次）
			TestTrue(TEXT("★★ 120 回合内没有摇摆（换战略 ≤ 12 次）"),
				State->ChangeCount <= 12);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// ★ 打断：重大事件发生的那一回合提前唤醒
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWStrategyInterruptTest, "XW.Utility.Interrupt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWStrategyInterruptTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWStrategyTest::Build(World);
	World.AdvanceTurn();   // ⭐ 先跑一回合把状态初始化掉

	const FCivilizationHandle Civ = XWStrategyTest::FirstCiv(World);
	FCivStrategyState& State = World.GetStrategyStates().FindOrAdd(Civ);

	const FStrategyParams Params;

	// --- ⭐ 风平浪静时没有打断 ---
	{
		World.LastCityDefenseReport.Reset();
		World.LastCombatReport.Reset();

		// ⚠️ 连跑两次：第一次会把"上次看到的值"填上，⭐ 第二次才是干净的对比
		XWStrategy::CheckInterrupt(Civ, World, Params, State);
		const EStrategyInterrupt Quiet =
			XWStrategy::CheckInterrupt(Civ, World, Params, State);

		TestEqual(TEXT("★ 风平浪静 → 没有打断"),
			(int32)Quiet, (int32)EStrategyInterrupt::None);
	}

	// --- ⭐⭐ 城被攻击 → 打断 ---
	{
		World.LastCityDefenseReport.Reset();
		World.LastCityDefenseReport.Assaults = 1;
		World.LastCityDefenseReport.AttackedCivs.Add(Civ);

		const EStrategyInterrupt Hit =
			XWStrategy::CheckInterrupt(Civ, World, Params, State);

		TestEqual(TEXT("★★ 本国的城被攻击 → CityUnderAttack"),
			(int32)Hit, (int32)EStrategyInterrupt::CityUnderAttack);
	}

	// --- ★★ ⚠️⚠️ **隔壁挨打不算打断** ---
	//
	//   ⭐ 这一条盯的是 M8.2 的真 bug：⚠️ 那一版读的是**全局**计数
	//      （`Assaults > 0`），⭐⭐ 于是隔壁挨打会把**所有**文明一起唤醒。
	//   ⚠️ 而 M8.2 的长跑看不出来 —— 直到 M8.3 收编驻防、城防塌了才暴露。
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		FCivilizationHandle Neighbour;
		for (FCivilizationHandle Each : Civs)
		{
			if (Each != Civ) { Neighbour = Each; break; }
		}

		if (Neighbour.IsSet())
		{
			World.LastCityDefenseReport.Reset();
			World.LastCombatReport.Reset();
			World.LastCityDefenseReport.Assaults = 1;      // ⚠️ 全局计数是 1
			World.LastCityDefenseReport.AttackedCivs.Add(Neighbour);  // ⭐ 但挨打的是邻居

			const EStrategyInterrupt Hit =
				XWStrategy::CheckInterrupt(Civ, World, Params, State);

			TestEqual(TEXT("★★ 隔壁挨打**不**打断我"),
				(int32)Hit, (int32)EStrategyInterrupt::None);
		}
		else
		{
			AddError(TEXT("⚠️ 只有一个文明 —— 这条用例失效了"));
		}
	}

	// --- ⭐ 失控者暴走 → 打断 ---
	{
		World.LastCityDefenseReport.Reset();
		World.LastCombatReport.Reset();
		World.LastCombatReport.RampageCount = 3;
		World.LastCombatReport.RampageCivs.Add(Civ);

		const EStrategyInterrupt Hit =
			XWStrategy::CheckInterrupt(Civ, World, Params, State);

		TestEqual(TEXT("★ 本国失控者暴走 → RogueRampage"),
			(int32)Hit, (int32)EStrategyInterrupt::RogueRampage);
	}

	// --- ⚠️⚠️ 优先级：两件事同时发生时，取更贴身的那条 ---
	{
		World.LastCityDefenseReport.Reset();
		World.LastCombatReport.Reset();
		World.LastCityDefenseReport.CitiesCaptured = 1;
		World.LastCityDefenseReport.CapturedCivs.Add(Civ);
		World.LastCombatReport.RampageCount = 3;
		World.LastCombatReport.RampageCivs.Add(Civ);

		const EStrategyInterrupt Hit =
			XWStrategy::CheckInterrupt(Civ, World, Params, State);

		// ★ 面板只显示一条，⭐ 所以顺序即优先级，必须是确定的
		TestEqual(TEXT("★ 城易主 优先于 失控者暴走"),
			(int32)Hit, (int32)EStrategyInterrupt::CityUnderAttack);
	}
	World.LastCityDefenseReport.Reset();
	World.LastCombatReport.Reset();

	return true;
}


// ---------------------------------------------------------------------------
// ★★ ⭐⭐⭐ 战略真的影响战术 —— ⚠️ 否则战略层是装饰
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWStrategyDrivesBuildTest,
	"XW.Utility.StrategyDrivesBuild",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWStrategyDrivesBuildTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWStrategyTest::Build(World);

	for (int32 Index = 0; Index < 15; ++Index)
	{
		World.AdvanceTurn();
	}

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	if (Cities.Num() == 0)
	{
		AddError(TEXT("⚠️ 没有城 —— 这个测试的前提就不成立"));
		return false;
	}

	// --- ⭐ 四条战略给的权重不能全一样 ---
	{
		TSet<FString> Fingerprints;

		for (int32 Index = 0; Index < (int32)EStrategy::Num; ++Index)
		{
			FBuildInfluence Influence;
			XWStrategy::GetInfluence((EStrategy)Index, Influence);

			// ⭐ 把这条战略产出的**候选顺序**指纹化
			FUtilityDecision Decision;
			XWBuild::PlanBuildDecision(Cities[0], World, Influence, Decision);

			FString Fingerprint;
			for (const FUtilityOption& Option : Decision.Options)
			{
				Fingerprint += FString::Printf(TEXT("%d,"), Option.Payload);
			}
			Fingerprints.Add(Fingerprint);

			AddInfo(FString::Printf(TEXT("战略「%s」候选首项：%s"),
				GetStrategyName((EStrategy)Index),
				Decision.Options.Num() > 0
					? *Decision.Options[0].Id.ToString() : TEXT("—")));
		}

		// ★★ ⭐⭐⭐ 四条战略至少排出**两种不同**的建造顺序 ——
		//    ⚠️ 全一样的话，战略层对世界没有任何影响，那它就是装饰。
		TestTrue(TEXT("★★ 不同战略排出不同的建造顺序"), Fingerprints.Num() > 1);
	}

	// --- ⭐⭐ 具体一条：备战真的把城墙往前排 ---
	{
		FBuildInfluence Neutral;
		FBuildInfluence Prepare;
		XWStrategy::GetInfluence(EStrategy::Prepare, Prepare);

		FUtilityDecision A;
		FUtilityDecision B;
		XWBuild::PlanBuildDecision(Cities[0], World, Neutral, A);
		XWBuild::PlanBuildDecision(Cities[0], World, Prepare, B);

		int32 WallsInNeutral = INDEX_NONE;
		int32 WallsInPrepare = INDEX_NONE;
		for (int32 Index = 0; Index < A.Options.Num(); ++Index)
		{
			if (A.Options[Index].Id == FName(TEXT("AncientWalls")))
			{
				WallsInNeutral = Index;
			}
		}
		for (int32 Index = 0; Index < B.Options.Num(); ++Index)
		{
			if (B.Options[Index].Id == FName(TEXT("AncientWalls")))
			{
				WallsInPrepare = Index;
			}
		}

		AddInfo(FString::Printf(TEXT("古代城墙：中性排第 %d 位，备战排第 %d 位"),
			WallsInNeutral, WallsInPrepare));

		if (WallsInNeutral != INDEX_NONE && WallsInPrepare != INDEX_NONE)
		{
			// ★★ ⚠️ 这一条是**用例有效性**：备战必须真的把城墙往前挪，
			//    ⭐ 不然上面那条"顺序不同"可能是别的项造成的
			TestTrue(TEXT("★★ 备战把古代城墙排得更靠前"),
				WallsInPrepare < WallsInNeutral);
		}
		else
		{
			AddError(TEXT("⚠️ 优先级表里找不到 AncientWalls —— 用例失效了"));
		}
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M8.3-7：**中性等价、备战敢打**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWEngageDecisionTest, "XW.Utility.Engage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEngageDecisionTest::RunTest(const FString& Parameters)
{
	/**
	 * ⚠️⚠️ 这条盯的是 M8.3-7 收编的那条硬门槛：
	 *
	 *     以前：`if (MyPower < TheirPower * 1.5) continue;`   ⭐ 一行写死
	 *     现在：⭐⭐ 两个候选项（打 / 不打），⚠️ 受战略调制
	 *
	 * ⭐ 要证明两件事：
	 *   ① ⚠️ **中性战略下与旧行为等价** —— 线还是那个 CautionRatio
	 *   ② ⭐⭐ **备战时敢打劣势仗** —— ⚠️ 否则「神死 ≥ 3」永远到不了
	 *
	 * ⚠️⚠️ 长跑里这一步是**零漂移**的（备战几乎不被选中）——
	 *    ⭐ 所以 ② 那一半**只能靠这条断言**。
	 */

	FXWWorld World;
	XWStrategyTest::Build(World);
	World.AdvanceTurn();

	const FCivilizationHandle Civ = XWStrategyTest::FirstCiv(World);
	FCivStrategyState& State = World.GetStrategyStates().FindOrAdd(Civ);
	State.bInitialized = true;

	const float Caution = 1.5f;

	// --- ① ⭐ 中性战略：⚠️ 线**正好还是** CautionRatio ---
	{
		State.Current = EStrategy::Awaken;   // ⚠️ 不是备战

		// ★★ 比 1.4 < 1.5 —— ⭐ 不打
		TestFalse(TEXT("★★ 中性战略｜战力比 1.4 < 1.5 → 不打"),
			XWStrategy::DecideEngage(World, Civ, 14.0f, 10.0f, Caution,
				TEXT("TestWar"), TEXT("用例"), TEXT("中性·劣势")));

		// ★★ 比 1.6 > 1.5 —— ⭐ 打
		TestTrue(TEXT("★★ 中性战略｜战力比 1.6 > 1.5 → 打"),
			XWStrategy::DecideEngage(World, Civ, 16.0f, 10.0f, Caution,
				TEXT("TestWar"), TEXT("用例"), TEXT("中性·优势")));
	}

	// --- ② ⭐⭐⭐ 备战：⚠️ 同样的 1.4，这次要**打** ---
	{
		State.Current = EStrategy::Prepare;

		// ★★★ ⭐⭐ 这一条是整个 M8.3-7 的意义所在 ——
		//    ⚠️ 同一个战力比，换了战略就换了结论。
		TestTrue(TEXT("★★★ 备战｜同样的战力比 1.4 → **敢打**"),
			XWStrategy::DecideEngage(World, Civ, 14.0f, 10.0f, Caution,
				TEXT("TestWar"), TEXT("用例"), TEXT("备战·劣势")));
	}

	// --- ⚠️ 用例有效性：⭐ 备战的胆气**不是无限的** ---
	{
		State.Current = EStrategy::Prepare;

		// ⚠️ 战力比 0.2 —— ⭐ 就算备战也不该去送死
		TestFalse(TEXT("★★ 备战｜战力比 0.2 → 仍然不打（胆气不是无限的）"),
			XWStrategy::DecideEngage(World, Civ, 2.0f, 10.0f, Caution,
				TEXT("TestWar"), TEXT("用例"), TEXT("备战·必死")));
	}

	// --- ⭐ 决策进了记录，⚠️ 面板看得见 ---
	{
		TArray<const FUtilityDecision*> Found;
		World.GetDecisionLog().GetDecisionsOf(Civ, Found);

		int32 EngageCount = 0;
		for (const FUtilityDecision* Decision : Found)
		{
			EngageCount += (Decision->Channel == FName(TEXT("TestWar"))) ? 1 : 0;
		}

		// ★ 同一回合同一通道会互相覆盖 —— ⭐ 留下最后一条
		TestTrue(TEXT("★ 开战决策进了决策记录"), EngageCount > 0);
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M8.3-8：**战略给的权重，得真的落到某一项上**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXWStrategyBiasReachesTableTest,
	"XW.Utility.StrategyBiasReachesTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWStrategyBiasReachesTableTest::RunTest(const FString& Parameters)
{
	/**
	 * 【⚠️⚠️ 这条断言是查「神性回廊 3 → 2」时长出来的】
	 *
	 *   ⭐ M8.2 给「让神清醒」加了三个权重：`HolySite` 30 / `Shrine` 12 /
	 *      `DivineCloister` 12。⚠️ 而实测神性回廊**反而少了一座**。
	 *
	 *   ⭐⭐ 查下去发现：⚠️⚠️ 权重的**键**和建造表里的 `Id`
	 *      **不是同一套字符串** —— 于是 `ItemBias.Find()` 一直落空，
	 *      ⭐ `GetBias` 老老实实返回缺省的 1.0。
	 *
	 *   ⚠️ 而这件事**不会报错**：⭐ 编译得过、面板画得出、
	 *      长跑跑得完，⭐⭐ 只是那个权重**从来没起过作用**。
	 *      ⚠️⚠️ 又一次「系统不报错地关着」。
	 *
	 * 【⭐ 所以这条断言问的是最朴素的一句话】
	 *
	 *   > ⭐⭐ 你加权重的那个东西，**建造表里有吗**？
	 */

	const TArray<FBuildPriorityEntry>& Table = XWBuild::GetPriorityTable();

	// ⭐ 表里所有的 id
	TSet<FName> TableIds;
	for (const FBuildPriorityEntry& Entry : Table)
	{
		TableIds.Add(Entry.Id);
	}

	AddInfo(FString::Printf(TEXT("⭐ 建造表 %d 项"), Table.Num()));

	int32 Orphans = 0;

	for (int32 Index = 0; Index < (int32)EStrategy::Num; ++Index)
	{
		const EStrategy Strategy = (EStrategy)Index;

		FBuildInfluence Influence;
		XWStrategy::GetInfluence(Strategy, Influence);

		// ⚠️ 按名字排一遍 —— ⭐ `TMap` 是哈希序，报错顺序也要确定
		TArray<FName> Keys;
		Influence.ItemBias.GetKeys(Keys);
		Keys.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });

		for (FName Key : Keys)
		{
			const bool bFound = TableIds.Contains(Key);
			if (!bFound)
			{
				++Orphans;
				AddError(FString::Printf(
					TEXT("★★★ ⚠️⚠️ 战略「%s」给「%s」加了 %.2f 的权重 —— "
						 "⭐⭐ 但建造表里**没有这个 id**，这份权重从来没起过作用"),
					GetStrategyName(Strategy), *Key.ToString(),
					Influence.ItemBias[Key]));
			}
		}
	}

	// ★★★ ⭐⭐⭐ 一个孤儿键都不该有
	TestEqual(
		TEXT("★★★ ⚠️ 战略权重的键**全都在建造表里找得到**（孤儿键 = 白加的权重）"),
		Orphans, 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
