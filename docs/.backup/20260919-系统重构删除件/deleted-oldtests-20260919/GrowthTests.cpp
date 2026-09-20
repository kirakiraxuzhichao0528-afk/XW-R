// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 人口增长与理性守恒的测试
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**理性守恒**。
 *
 *   池中剩余 + 所有人持有的 == 总量，任何时刻都必须成立。
 *
 *   一旦漏了：要么犹格永远不疯（游戏没有压力），
 *   要么凭空变疯（玩家莫名其妙输掉）。两者都是灾难，
 *   而且都属于"不崩不报错、只是数值不对"的那类 bug。
 * ============================================================================
 */

namespace XWGrowthTest
{
	/** 造一个有城的世界 */
	static FCityHandle BuildWorldWithCity(FXWWorld& World, int32 Seed = 20260831)
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 2;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
		World.StartGame();

		// 找第一个文明的人，让他们在原地建城
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		if (Civs.Num() == 0)
		{
			return FCityHandle();
		}

		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
		if (!Civ || Civ->People.Num() < 3)
		{
			return FCityHandle();
		}

		// 把前三个人聚到同一格
		const FPerson* First = World.GetEntities().FindPerson(Civ->People[0]);
		const int32 Site = First->TileIndex;

		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(Civ->People[Index], Site);
		}

		return World.FoundCityAt(Site, Civs[0], TEXT("测试城"));
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 理性守恒
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWReasonConservationTest,
	"XW.Growth.ReasonConservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWReasonConservationTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWGrowthTest::BuildWorldWithCity(World);

	if (!City.IsSet())
	{
		AddWarning(TEXT("这张图上建不了城，跳过"));
		return true;
	}

	const FReasonPool& Pool = World.GetReasonPool();

	auto CheckConservation = [&](const TCHAR* Stage)
	{
		const float Error = Pool.AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
		if (Error > 0.01f)
		{
			AddError(FString::Printf(
				TEXT("★★ %s：理性守恒被破坏，误差 %.4f"), Stage, Error));
			return false;
		}
		return true;
	};

	if (!CheckConservation(TEXT("开局"))) { return false; }

	// --- 开局时池子已经被占用了一部分 ---
	TestTrue(TEXT("开局应已有人占用理性"), Pool.GetAvailable() < Pool.GetTotalReason());
	TestTrue(TEXT("占用比例应大于 0"), Pool.GetDrainedRatio() > 0.0f);

	// --- 跑若干回合，人口会增长 ---
	const int32 PeopleBefore = World.GetEntities().GetPersonCount();
	const float AvailableBefore = Pool.GetAvailable();

	for (int32 Turn = 0; Turn < 40; ++Turn)
	{
		World.AdvanceTurn();
		if (!CheckConservation(TEXT("跑动中"))) { return false; }
	}

	const int32 PeopleAfter = World.GetEntities().GetPersonCount();
	TestTrue(TEXT("跑 40 回合后人口应增长"), PeopleAfter > PeopleBefore);

	// ⭐ 人越多，犹格残余的理性越少
	TestTrue(TEXT("★ 人口增长后犹格的理性应减少"),
		Pool.GetAvailable() < AvailableBefore);

	// --- ⭐ 人死了，理性应还回去 ---
	{
		TArray<FPersonHandle> All;
		World.GetEntities().GetAllPeople(All);

		const FPerson* Victim = World.GetEntities().FindPerson(All[0]);
		const float HeldByVictim = Victim->GetTotalReasonHeld();
		const float BeforeKill = Pool.GetAvailable();

		TestTrue(TEXT("这个人应确实持有理性"), HeldByVictim > 0.0f);

		World.KillPerson(All[0]);

		TestTrue(TEXT("★ 人死后理性应回归犹格"),
			FMath::IsNearlyEqual(Pool.GetAvailable(), BeforeKill + HeldByVictim, 0.01f));

		if (!CheckConservation(TEXT("死亡后"))) { return false; }
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 理性天赋
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWReasonTraitsTest,
	"XW.Growth.ReasonTraits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWReasonTraitsTest::RunTest(const FString& Parameters)
{
	FReasonTraitParams Params;
	FRandomStream Stream(4242);

	TArray<float> Capacities;
	for (int32 Index = 0; Index < 2000; ++Index)
	{
		FPerson Person;
		XWReason::RollReasonTraits(Person, Stream, Params);

		if (Person.ReasonCapacity < Params.MinCapacity - 0.01f
			|| Person.ReasonCapacity > Params.MaxCapacity + 0.01f)
		{
			AddError(TEXT("理性容量超出设定范围"));
			return false;
		}
		if (Person.ReasonRecoveryRate <= 0.0f)
		{
			AddError(TEXT("恢复速度应为正"));
			return false;
		}

		// ⚠️ 天赋只写能力，不能凭空给理性 —— 必须从全局池取
		if (Person.CurrentReason != 0.0f || Person.BoundReason != 0.0f)
		{
			AddError(TEXT("★ 滚天赋时不应凭空生成理性"));
			return false;
		}

		Capacities.Add(Person.ReasonCapacity);
	}

	// --- ⭐ 高理性者应当稀缺 ---
	// 否则"谁值得培养""谁能靠近神迹"就不成其为决策
	{
		Capacities.Sort();
		const float Median = Capacities[Capacities.Num() / 2];
		const float Midpoint = (Params.MinCapacity + Params.MaxCapacity) * 0.5f;

		TestTrue(TEXT("★ 中位天赋应低于区间中点（高理性者稀缺）"), Median < Midpoint);

		int32 HighCount = 0;
		const float HighThreshold =
			FMath::Lerp(Params.MinCapacity, Params.MaxCapacity, 0.75f);
		for (float Capacity : Capacities)
		{
			if (Capacity >= HighThreshold) { ++HighCount; }
		}
		const float HighRatio = static_cast<float>(HighCount) / Capacities.Num();
		TestTrue(TEXT("★ 高天赋者应少于两成"), HighRatio < 0.20f);
	}

	// --- 承受能力的判定 ---
	{
		FPerson Person;
		Person.ReasonCapacity = 8.0f;
		Person.CurrentReason = 5.0f;

		TestTrue(TEXT("当前理性够就能接住"), Person.CanAbsorbDivinity(5.0f));
		TestFalse(TEXT("当前理性不够就接不住"), Person.CanAbsorbDivinity(6.0f));

		TestFalse(TEXT("天赋上限够，不算必死"), Person.IsDoomedAgainst(8.0f));
		TestTrue(TEXT("★ 天赋上限低于冲击量 = 哪怕满状态也必定失控"),
			Person.IsDoomedAgainst(9.0f));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. 理性池的行为
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWReasonPoolTest,
	"XW.Growth.ReasonPool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWReasonPoolTest::RunTest(const FString& Parameters)
{
	FReasonPool Pool;
	Pool.Initialize(100.0f);

	TestEqual(TEXT("初始应全在犹格手里"), Pool.GetAvailable(), 100.0f);
	TestEqual(TEXT("初始占用比例为 0"), Pool.GetDrainedRatio(), 0.0f);

	// --- 取用 ---
	TestEqual(TEXT("取 30 应给 30"), Pool.Withdraw(30.0f), 30.0f);
	TestEqual(TEXT("剩余应为 70"), Pool.GetAvailable(), 70.0f);

	// --- ⭐ 池不够时只给剩下的，不透支 ---
	TestEqual(TEXT("★ 取 100 只应给到剩余的 70"), Pool.Withdraw(100.0f), 70.0f);
	TestEqual(TEXT("池应见底"), Pool.GetAvailable(), 0.0f);
	TestEqual(TEXT("★ 池空后再取应给 0"), Pool.Withdraw(50.0f), 0.0f);
	TestEqual(TEXT("★ 不应透支成负数"), Pool.GetAvailable(), 0.0f);

	// --- 归还 ---
	Pool.Deposit(40.0f);
	TestEqual(TEXT("归还后应有 40"), Pool.GetAvailable(), 40.0f);

	Pool.Deposit(1000.0f);
	TestEqual(TEXT("★ 归还不应超过总量"), Pool.GetAvailable(), 100.0f);

	// --- ⭐ 池空时人无法恢复理性 ---
	{
		FReasonPool Empty;
		Empty.Initialize(0.0f);

		FPerson Person;
		Person.ReasonCapacity = 10.0f;
		Person.CurrentReason = 0.0f;

		const float Granted = XWReason::ReplenishFromPool(Person, Empty, 5.0f);
		TestEqual(TEXT("★ 池空时汲取不到理性"), Granted, 0.0f);
		TestEqual(TEXT("★ 人的理性应仍为 0 —— 犹格疯到极点，人类承载不住神性"),
			Person.CurrentReason, 0.0f);
	}

	// --- ⭐ 绑定态的理性也占额度 ---
	// 忽略它会让人凭空多拿理性
	{
		FReasonPool Full;
		Full.Initialize(1000.0f);

		FPerson Person;
		Person.ReasonCapacity = 10.0f;
		Person.CurrentReason = 4.0f;
		Person.BoundReason = 6.0f;   // 已经吸了 6 点神性

		const float Granted = XWReason::ReplenishFromPool(Person, Full, 100.0f);
		TestEqual(TEXT("★ 额度已满（4+6=10），不应再汲取"), Granted, 0.0f);
	}

	// --- 归还全部 ---
	{
		FReasonPool P;
		P.Initialize(100.0f);
		P.Withdraw(100.0f);

		FPerson Person;
		Person.CurrentReason = 30.0f;
		Person.BoundReason = 20.0f;

		XWReason::ReturnAllReason(Person, P);

		TestEqual(TEXT("持有与绑定的应一并归还"), P.GetAvailable(), 50.0f);
		TestEqual(TEXT("人身上应清零"), Person.GetTotalReasonHeld(), 0.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. 城市增长
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCityGrowthTest,
	"XW.Growth.CityGrowth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCityGrowthTest::RunTest(const FString& Parameters)
{
	const FCityGrowthParams Params;

	// --- 增长门槛递增 ---
	{
		const float Pop1 = XWCityGrowth::GetFoodRequiredForNextPop(1, Params);
		const float Pop5 = XWCityGrowth::GetFoodRequiredForNextPop(5, Params);
		const float Pop10 = XWCityGrowth::GetFoodRequiredForNextPop(10, Params);

		TestTrue(TEXT("人口越多，长下一个越慢"), Pop5 > Pop1);
		TestTrue(TEXT("且是加速变慢的"), (Pop10 - Pop5) > (Pop5 - Pop1));
	}

	// --- 住房是硬上限 ---
	{
		TestEqual(TEXT("住房充裕时不减速"),
			XWCityGrowth::GetHousingGrowthMultiplier(2, 10.0f, Params), 1.0f);

		const float NearCap = XWCityGrowth::GetHousingGrowthMultiplier(9, 10.0f, Params);
		TestTrue(TEXT("接近上限时应减速"), NearCap > 0.0f && NearCap < 1.0f);

		// ⭐ 文明6 的真实阶梯：余量 0 时**还能以 25% 爬**，不是完全停滞。
		//    所以人口可以比住房多 1，之后才彻底停 —— 这是文明6 的行为。
		TestEqual(TEXT("★ 到达住房上限时仍以 25% 增长（文明6 真值）"),
			XWCityGrowth::GetHousingGrowthMultiplier(10, 10.0f, Params), 0.25f);
		TestEqual(TEXT("★★ 人口超过住房才是完全停滞"),
			XWCityGrowth::GetHousingGrowthMultiplier(15, 10.0f, Params), 0.0f);
		TestEqual(TEXT("★ 余量 1 时 50%"),
			XWCityGrowth::GetHousingGrowthMultiplier(9, 10.0f, Params), 0.5f);
	}

	// --- ⭐⭐ 新城必须养得活自己（不依赖任何随机种子） ---
	//
	// 这条守的是**一整类**问题：建城人口是 3 而不是 1，
	// 于是所有照搬文明6 的数值 —— 住房、城市中心保底、地块食物、增长门槛 ——
	// 都要跟着抬。抬漏任何一个，症状都只是"人口不涨"，很难定位到具体哪一项。
	//
	// 这里用**平原**：它是最普通的陆地，一片全平原的开局必须活得下去。
	// （苔原沙漠养不活是合理的，那是选址失败，不是数值错误。）
	{
		const FCityFoundingParams Founding;
		const FYieldTable& Table = FYieldTable::GetPlaceholder();

		FTile Plains;
		Plains.Terrain = ETerrainType::Plains;
		Plains.Elevation = EElevationType::Flat;
		const float PlainsFood =
			Table.ComputeTileYields(Plains).Get(EYieldType::Food);

		const int32 Pop = Founding.RequiredFounders;
		const float CenterFood = FMath::Max(PlainsFood, Params.CityCenterFoodFloor);
		const float NetFood =
			CenterFood + Pop * PlainsFood - Pop * Params.FoodPerCitizen;

		if (NetFood <= 0.0f)
		{
			AddError(FString::Printf(
				TEXT("★★ 全平原开局的新城净食物为 %.1f —— 它一出生就在饿死。")
				TEXT("建城人口 %d、每人食耗 %.1f、平原食物 %.1f、中心保底 %.1f，")
				TEXT("这四个数至少要动一个。"),
				NetFood, Pop, Params.FoodPerCitizen, PlainsFood,
				Params.CityCenterFoodFloor));
		}

		// 住房也不能一出生就卡死
		TestTrue(TEXT("★★ 新城的住房必须大于建城人口，否则生下来就停滞"),
			Founding.BaseHousing > static_cast<float>(Founding.RequiredFounders));

		// 第一个增长门槛得在合理的等待时间内
		if (NetFood > 0.0f)
		{
			const float Turns = XWCityGrowth::GetFoodRequiredForNextPop(Pop, Params) / NetFood;
			TestTrue(FString::Printf(
				TEXT("★ 全平原新城长第一个人口应在 60 回合内（实际 %.0f 回合）"), Turns),
				Turns <= 60.0f);
		}
	}

	// --- ⭐ 人口增长会诞生一个完整的人 ---
	{
		FXWWorld World;
		const FCityHandle City = XWGrowthTest::BuildWorldWithCity(World);
		if (!City.IsSet())
		{
			AddWarning(TEXT("这张图上建不了城，跳过"));
			return true;
		}

		const int32 PopBefore = World.GetCities().Find(City)->GetPopulation();

		// 跑到长出人口为止
		int32 Guard = 0;
		while (World.GetCities().Find(City)->GetPopulation() == PopBefore && Guard < 200)
		{
			World.AdvanceTurn();
			++Guard;
		}

		const FCity* CityData = World.GetCities().Find(City);
		if (CityData->GetPopulation() <= PopBefore)
		{
			AddWarning(TEXT("200 回合内没长出人口，可能是这块地太差，跳过后续检查"));
			return true;
		}

		// 新市民必须是个完整的人
		for (FPersonHandle Handle : CityData->Citizens)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person)
			{
				AddError(TEXT("市民句柄失效"));
				return false;
			}
			if (Person->Name.IsEmpty() || Person->Origin.IsEmpty())
			{
				AddError(TEXT("★ 新生市民没有姓名或出身"));
				return false;
			}
			if (Person->ReasonCapacity <= 0.0f || Person->ReasonRecoveryRate <= 0.0f)
			{
				AddError(TEXT("★ 新生市民没有理性天赋"));
				return false;
			}
			if (Person->GetTotalReasonHeld() <= 0.0f)
			{
				AddError(TEXT("★ 新生市民没有从全局池拿到理性"));
				return false;
			}
		}

		// 守恒仍然成立
		TestTrue(TEXT("★★ 人口增长后理性仍然守恒"),
			World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)
			< World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 诊断：把一座城的食物账目摊开
// ---------------------------------------------------------------------------
/**
 * 不断言，只输出。人口不长时先看这个 ——
 * 是产出不够、住房卡住、还是根本没人在工作。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGrowthDiagnosticTest,
	"XW.Growth.Diagnostic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGrowthDiagnosticTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWGrowthTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddWarning(TEXT("建不了城"));
		return true;
	}

	const FCity* CityData = World.GetCities().Find(City);
	const FCityGrowthParams& G = World.GrowthParams;

	AddInfo(FString::Printf(
		TEXT("建城完成：人口 %d，住房 %.1f，拥有地块 %d，工作分配 %d"),
		CityData->GetPopulation(), CityData->Housing,
		CityData->OwnedTiles.Num(), CityData->WorkAssignments.Num()));

	// 推一回合让阶段③跑一次
	World.AdvanceTurn();
	CityData = World.GetCities().Find(City);

	const FYields Yields = World.ComputeCityYields(City);
	const float Produced = Yields.Get(EYieldType::Food);
	const float Consumed = CityData->GetPopulation() * G.FoodPerCitizen;
	const float Multiplier = XWCityGrowth::GetHousingGrowthMultiplier(
		CityData->GetPopulation(), CityData->Housing, G);
	const float Required = XWCityGrowth::GetFoodRequiredForNextPop(
		CityData->GetPopulation(), G);

	AddInfo(FString::Printf(TEXT("一回合后：工作分配 %d 人"),
		CityData->WorkAssignments.Num()));
	AddInfo(FString::Printf(
		TEXT("食物：产出 %.2f  消耗 %.2f  净 %.2f  住房倍率 %.2f  实际入库 %.2f"),
		Produced, Consumed, Produced - Consumed, Multiplier,
		(Produced - Consumed) * (Produced > Consumed ? Multiplier : 1.0f)));
	AddInfo(FString::Printf(TEXT("增长门槛 %.1f，当前存粮 %.2f"),
		Required, CityData->FoodStockpile));

	// 逐块列出工作中的地块
	for (const TPair<FPersonHandle, int32>& Assignment : CityData->WorkAssignments)
	{
		const FTile& Tile = World.GetMap().GetTile(Assignment.Value);
		const FYields TileYields =
			FYieldTable::GetPlaceholder().ComputeTileYields(Tile);
		AddInfo(FString::Printf(TEXT("    工作地块 %d：食物 %.1f 生产力 %.1f"),
			Assignment.Value, TileYields.Get(EYieldType::Food),
			TileYields.Get(EYieldType::Production)));
	}

	// 城市中心
	{
		const FTile& Center = World.GetMap().GetTile(CityData->CenterTile);
		const FYields CenterYields =
			FYieldTable::GetPlaceholder().ComputeTileYields(Center);
		AddInfo(FString::Printf(
			TEXT("    城市中心：地形 %d 地貌 %d 起伏 %d，自身食物 %.1f"),
			(int32)Center.Terrain, (int32)Center.Feature,
			(int32)Center.Elevation, CenterYields.Get(EYieldType::Food)));
	}

	// ⭐ 这座城手上到底有什么地 —— 食物分布决定了它能不能活
	{
		TMap<int32, int32> FoodHistogram;
		float BestFood = 0.0f;
		int32 WorkableCount = 0;

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (TileIndex == CityData->CenterTile) { continue; }

			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (!XWCityYields::IsTileWorkable(Tile)) { continue; }

			++WorkableCount;
			const float Food =
				FYieldTable::GetPlaceholder().ComputeTileYields(Tile).Get(EYieldType::Food);
			BestFood = FMath::Max(BestFood, Food);
			++FoodHistogram.FindOrAdd(FMath::RoundToInt(Food));
		}

		AddInfo(FString::Printf(TEXT("    自有地块 %d 块，其中可工作 %d 块，最高食物 %.1f"),
			CityData->OwnedTiles.Num(), WorkableCount, BestFood));

		TArray<int32> Keys;
		FoodHistogram.GetKeys(Keys);
		Keys.Sort();
		for (int32 Food : Keys)
		{
			AddInfo(FString::Printf(TEXT("        食物 %d 的地块：%d 块"),
				Food, FoodHistogram[Food]));
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. 结算的确定性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGrowthDeterminismTest,
	"XW.Growth.Determinism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGrowthDeterminismTest::RunTest(const FString& Parameters)
{
	auto RunScenario = [](TArray<FString>& OutLog)
	{
		FXWWorld World;
		const FCityHandle City = XWGrowthTest::BuildWorldWithCity(World, 31337);
		if (!City.IsSet())
		{
			return;
		}

		for (int32 Turn = 0; Turn < 30; ++Turn)
		{
			World.AdvanceTurn();

			const FCity* CityData = World.GetCities().Find(City);
			OutLog.Add(FString::Printf(TEXT("T%d 人口%d 存粮%.2f 池%.2f"),
				World.GetCurrentTurn(),
				CityData ? CityData->GetPopulation() : -1,
				CityData ? CityData->FoodStockpile : -1.0f,
				World.GetReasonPool().GetAvailable()));
		}
	};

	TArray<FString> A, B;
	RunScenario(A);
	RunScenario(B);

	TestTrue(TEXT("应产生日志"), A.Num() > 0);

	if (A.Num() != B.Num())
	{
		AddError(TEXT("两次运行的记录条数不同"));
		return false;
	}

	for (int32 Index = 0; Index < A.Num(); ++Index)
	{
		if (A[Index] != B[Index])
		{
			AddError(FString::Printf(
				TEXT("★ 第 %d 条不一致：「%s」vs「%s」—— 结算不确定"),
				Index, *A[Index], *B[Index]));
			return false;
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
