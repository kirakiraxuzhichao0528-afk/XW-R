// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/DivinityLeak.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 神性外泄的空间传播与连锁
 * ============================================================================
 *
 * ⭐⭐ 这个文件里最要紧的两条，恰好是一对：
 *
 *   1. **连锁真的会发生** —— 一个失控者能点着旁边的人。
 *      如果它失效，整个"神性是危险的"设定就只是文案。
 *
 *   2. **把他移到无人区，连锁就停** —— 「流放边疆」真的有效。
 *      如果它失效，玩家最直觉的一种干预手段就是假的。
 *
 *   两条必须同时成立。只有 1 是灾难，只有 2 是无聊。
 * ============================================================================
 */

namespace XWLeakTest
{
	/** 造一个空世界（有地图，没有城，人由测试自己摆） */
	static void BuildEmptyWorld(FXWWorld& World, int32 Seed = 20260831)
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 1;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);

		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 0);
	}

	/** 找一片连通的陆地，返回中心格 */
	static int32 FindOpenLand(const FXWWorld& World, int32 MinNeighbours = 12)
	{
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Spiral;

		for (int32 Index = 0; Index < Grid.GetTileCount(); ++Index)
		{
			if (World.GetMap().GetTile(Index).IsWater())
			{
				continue;
			}

			Grid.GetSpiral(Index, 2, Spiral);

			int32 LandCount = 0;
			for (int32 Near : Spiral)
			{
				if (!World.GetMap().GetTile(Near).IsWater())
				{
					++LandCount;
				}
			}

			if (LandCount >= MinNeighbours)
			{
				return Index;
			}
		}

		return INDEX_NONE;
	}

	/** 在指定格放一个天赋写死的人 */
	static FPersonHandle PlacePerson(FXWWorld& World, FCivilizationHandle Civ,
		int32 TileIndex, float Capacity, float CurrentReason)
	{
		FPerson Person;
		Person.Name = FString::Printf(TEXT("测试者%d"), TileIndex);
		Person.Origin = TEXT("测试");
		Person.ReasonCapacity = Capacity;
		Person.ReasonRecoveryRate = 0.0f;   // ⚠️ 不恢复，免得测试里理性偷偷涨回来
		Person.CurrentReason = CurrentReason;
		Person.BoundReason = 0.0f;
		Person.State = EPersonState::OnMap;
		Person.TileIndex = TileIndex;
		XWDivinity::InitStrain(Person, World.StrainParams);

		const FPersonHandle Handle =
			World.GetEntities().AddPerson(Civ, MoveTemp(Person));

		// 池子要跟着扣，否则守恒审计会报警
		World.GetReasonPool().Withdraw(CurrentReason);
		return Handle;
	}
}


// ---------------------------------------------------------------------------
// 1. 份额分配：总量守恒 + 距离衰减
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWLeakShareTest,
	"XW.Divinity.LeakShares",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLeakShareTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWLeakTest::BuildEmptyWorld(World);

	const int32 Center = XWLeakTest::FindOpenLand(World);
	if (Center == INDEX_NONE)
	{
		AddWarning(TEXT("这张图上找不到成片的陆地，跳过"));
		return true;
	}

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (Civs.Num() == 0)
	{
		AddError(TEXT("世界里没有文明"));
		return false;
	}

	const FHexGrid& Grid = World.GetGrid();

	// 在中心与 1 环、2 环各放一个人
	TArray<int32> Ring1, Ring2;
	Grid.GetRing(Center, 1, Ring1);
	Grid.GetRing(Center, 2, Ring2);

	const FPersonHandle Near =
		XWLeakTest::PlacePerson(World, Civs[0], Ring1[0], 100.0f, 100.0f);
	const FPersonHandle Far =
		XWLeakTest::PlacePerson(World, Civs[0], Ring2[0], 100.0f, 100.0f);

	FDivinityLeak Leak;
	Leak.SourceTile = Center;
	Leak.Amount = 12.0f;
	Leak.Radius = 2;

	TArray<FDivinityLeakShare> Shares;
	XWDivinityLeak::GatherShares(Leak, World.GetEntities(), World.GetCities(),
		Grid, Shares);

	TestEqual(TEXT("应找到 2 个接收者"), Shares.Num(), 2);
	if (Shares.Num() != 2)
	{
		return false;
	}

	// --- ⭐⭐ 总量守恒 ---
	float Total = 0.0f;
	for (const FDivinityLeakShare& Share : Shares)
	{
		Total += Share.Share;
	}
	TestEqual(TEXT("★★ 各人份额之和应精确等于外泄总量"), Total, Leak.Amount, 0.001f);

	// --- ⭐ 近的分得多 ---
	TestTrue(TEXT("排序应把近的放前面"), Shares[0].Distance < Shares[1].Distance);
	TestTrue(TEXT("★ 离得近的应分得更多"), Shares[0].Share > Shares[1].Share);

	AddInfo(FString::Printf(TEXT("    距离 %d 分得 %.2f，距离 %d 分得 %.2f（总量 %.1f）"),
		Shares[0].Distance, Shares[0].Share,
		Shares[1].Distance, Shares[1].Share, Leak.Amount));

	// --- ⭐ 人越多每人分得越少（守恒的直接推论） ---
	{
		const float TwoPersonNearShare = Shares[0].Share;

		for (int32 Index = 1; Index < Ring1.Num(); ++Index)
		{
			XWLeakTest::PlacePerson(World, Civs[0], Ring1[Index], 100.0f, 100.0f);
		}

		XWDivinityLeak::GatherShares(Leak, World.GetEntities(), World.GetCities(),
			Grid, Shares);

		float NewTotal = 0.0f;
		for (const FDivinityLeakShare& Share : Shares)
		{
			NewTotal += Share.Share;
		}

		TestEqual(TEXT("★★ 人变多后总量仍守恒"), NewTotal, Leak.Amount, 0.001f);
		TestTrue(TEXT("★ 人多了每人分得更少 —— 守恒的直接推论"),
			Shares[0].Share < TwoPersonNearShare);

		AddInfo(FString::Printf(TEXT("    接收者从 2 人增至 %d 人，最近者份额 %.2f → %.2f"),
			Shares.Num(), TwoPersonNearShare, Shares[0].Share));
	}

	// --- 超出半径的人不参与 ---
	{
		TArray<int32> Ring4;
		Grid.GetRing(Center, 4, Ring4);
		if (Ring4.Num() > 0)
		{
			const int32 CountBefore = Shares.Num();
			XWLeakTest::PlacePerson(World, Civs[0], Ring4[0], 100.0f, 100.0f);

			XWDivinityLeak::GatherShares(Leak, World.GetEntities(), World.GetCities(),
				Grid, Shares);
			TestEqual(TEXT("★ 半径之外的人不该被算进来"), Shares.Num(), CountBefore);
		}
	}

	// --- ⭐ 已失控者不参与分摊 ---
	{
		const int32 CountBefore = Shares.Num();

		if (FPerson* NearPerson = World.GetEntities().FindPerson(Near))
		{
			XWDivinity::GoRogue(*NearPerson);
		}

		XWDivinityLeak::GatherShares(Leak, World.GetEntities(), World.GetCities(),
			Grid, Shares);

		TestEqual(TEXT("★ 失控者不该占一份 —— 他不是容器"),
			Shares.Num(), CountBefore - 1);

		float RogueTotal = 0.0f;
		for (const FDivinityLeakShare& Share : Shares)
		{
			RogueTotal += Share.Share;
			TestTrue(TEXT("失控者不该出现在接收者里"), Share.Person != Near);
		}
		TestEqual(TEXT("★★ 剔除失控者后总量仍守恒（那一份应该留给还接得住的人）"),
			RogueTotal, Leak.Amount, 0.001f);
	}

	// 不用 Far，消掉未使用告警
	(void)Far;
	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 连锁 与 流放边疆
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWLeakChainTest,
	"XW.Divinity.Chain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLeakChainTest::RunTest(const FString& Parameters)
{
	TArray<FCivilizationHandle> Civs;

	// --- ⭐⭐ 连锁：一个失控者点着一片 ---
	{
		FXWWorld World;
		XWLeakTest::BuildEmptyWorld(World);
		World.GetEntities().GetAllCivilizations(Civs);

		const int32 Center = XWLeakTest::FindOpenLand(World);
		if (Center == INDEX_NONE || Civs.Num() == 0)
		{
			AddWarning(TEXT("这张图上找不到成片的陆地，跳过"));
			return true;
		}

		// 中心放一个**满载失控者**：容量大、体内神性多 → 泄出来的量也大
		const FPersonHandle Bomb =
			XWLeakTest::PlacePerson(World, Civs[0], Center, 40.0f, 0.0f);
		if (FPerson* Person = World.GetEntities().FindPerson(Bomb))
		{
			// 手工摆账：40 点全部绑定在神性上
			World.GetReasonPool().Withdraw(40.0f);
			Person->BoundReason = 40.0f;
			XWDivinity::GoRogue(*Person);
		}

		// 周围放一圈**天赋很差**的人：容量 3，接不住大份额
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Ring1;
		Grid.GetRing(Center, 1, Ring1);

		TArray<FPersonHandle> Bystanders;
		for (int32 TileIndex : Ring1)
		{
			if (World.GetMap().GetTile(TileIndex).IsWater())
			{
				continue;
			}
			Bystanders.Add(
				XWLeakTest::PlacePerson(World, Civs[0], TileIndex, 3.0f, 3.0f));
		}

		if (Bystanders.Num() < 3)
		{
			AddWarning(TEXT("中心周围陆地不足，跳过连锁测试"));
			return true;
		}

		AddInfo(FString::Printf(TEXT("    中心 1 个失控者（体内神性 40），周围 %d 个容量 3 的人"),
			Bystanders.Num()));

		// 跑几回合看连锁
		int32 TotalChained = 0;
		for (int32 Turn = 0; Turn < 6; ++Turn)
		{
			World.AdvanceTurn();

			const FDivinityTurnReport& Report = World.GetLastLeakReport();
			if (Report.LeakCount > 0 || Report.GetTotalNewRogues() > 0)
			{
				AddInfo(FString::Printf(
					TEXT("    第 %d 回合：外泄 %d 次 共 %.1f，接住 %.1f，散逸 %.1f，新失控 %d 人（连锁 %d）"),
					Turn + 1, Report.LeakCount, Report.TotalLeaked,
					Report.TotalDelivered, Report.TotalDissipated,
					Report.GetTotalNewRogues(), Report.RogueByChain.Num()));
			}
			TotalChained += Report.RogueByChain.Num();
		}

		TestTrue(TEXT("★★ 连锁必须真的发生 —— 一个失控者能点着旁边的人"),
			TotalChained > 0);

		int32 RogueCount = 0;
		World.GetEntities().ForEachPerson(
			[&RogueCount](FPersonHandle, const FPerson& Person)
			{
				if (Person.bRogue) { ++RogueCount; }
			});
		AddInfo(FString::Printf(TEXT("    最终失控人数：%d / %d"),
			RogueCount, Bystanders.Num() + 1));

		// --- ⭐⭐ 理性守恒必须全程成立 ---
		TestTrue(TEXT("★★ 连锁全程理性守恒"),
			World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)
			< World.GetReasonPool().GetConservationTolerance());
	}

	// --- ⭐⭐ 流放边疆：把失控者移到无人区，连锁停止 ---
	{
		FXWWorld World;
		XWLeakTest::BuildEmptyWorld(World);
		World.GetEntities().GetAllCivilizations(Civs);

		const int32 Center = XWLeakTest::FindOpenLand(World);
		if (Center == INDEX_NONE || Civs.Num() == 0)
		{
			AddWarning(TEXT("找不到陆地，跳过"));
			return true;
		}

		// 同样的炸弹，但**周围一个人也没有**
		const FPersonHandle Bomb =
			XWLeakTest::PlacePerson(World, Civs[0], Center, 40.0f, 0.0f);
		if (FPerson* Person = World.GetEntities().FindPerson(Bomb))
		{
			World.GetReasonPool().Withdraw(40.0f);
			Person->BoundReason = 40.0f;
			XWDivinity::GoRogue(*Person);
		}

		float TotalDissipated = 0.0f;
		int32 TotalNewRogues = 0;
		for (int32 Turn = 0; Turn < 6; ++Turn)
		{
			World.AdvanceTurn();
			TotalDissipated += World.GetLastLeakReport().TotalDissipated;
			TotalNewRogues += World.GetLastLeakReport().GetTotalNewRogues();
		}

		TestEqual(TEXT("★★ 无人区里外泄不该点着任何人 —— 流放边疆真的有效"),
			TotalNewRogues, 0);
		TestTrue(TEXT("★ 泄出来的神性应当散逸掉"), TotalDissipated > 0.0f);

		AddInfo(FString::Printf(TEXT("    无人区 6 回合：散逸 %.1f，新失控 0 人"),
			TotalDissipated));

		TestTrue(TEXT("★★ 流放场景下理性同样守恒"),
			World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)
			< World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. 城里的人也会被砸到，且按工作地块定位
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWLeakCitizenPositionTest,
	"XW.Divinity.CitizenPosition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLeakCitizenPositionTest::RunTest(const FString& Parameters)
{
	FXWWorld World;

	FMapGenParams Params;
	Params.Seed = 20260831;
	Params.HexWidth = 40;
	Params.HexHeight = 26;
	Params.ResolutionMultiplier = 3;
	Params.CivilizationCount = 2;

	const FMapGenerator Generator;
	FMapGenContext Context;
	Generator.Generate(Params, Context);
	World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
	World.StartGame();
	// 建城：⚠️ 必须先把三个人聚到同一格。
	//    初始化只是把人撒开，直接 FoundCityAt 一定失败 ——
	//    而失败的表现是整个测试被 AddWarning 静默跳过，看起来还是绿的。
	FCityHandle City;
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		const FCivilization* Civ = Civs.Num() > 0
			? World.GetEntities().FindCivilization(Civs[0]) : nullptr;

		if (Civ && Civ->People.Num() >= 3)
		{
			const FPerson* First = World.GetEntities().FindPerson(Civ->People[0]);
			const int32 Site = First->TileIndex;

			for (int32 Index = 1; Index < 3; ++Index)
			{
				World.PlacePersonAt(Civ->People[Index], Site);
			}

			City = World.FoundCityAt(Site, Civs[0], TEXT("测试城"));
		}
	}

	if (!City.IsSet())
	{
		AddWarning(TEXT("这张图上建不了城，跳过"));
		return true;
	}

	World.AdvanceTurn();   // 让市民派上工

	const FCity* CityData = World.GetCities().Find(City);
	if (!CityData || CityData->WorkAssignments.Num() == 0)
	{
		AddWarning(TEXT("没有市民被派上工，跳过"));
		return true;
	}

	// --- ⭐ 有工作的市民站在他工作的那一格 ---
	for (const TPair<FPersonHandle, int32>& Assignment : CityData->WorkAssignments)
	{
		const int32 Effective = XWDivinityLeak::GetPersonEffectiveTile(
			Assignment.Key, World.GetEntities(), World.GetCities());

		TestEqual(TEXT("★ 有工作分配的市民应站在他工作的地块上"),
			Effective, Assignment.Value);
	}

	// --- ⭐ 闲置市民站在城市中心 ---
	for (FPersonHandle Citizen : CityData->Citizens)
	{
		if (CityData->WorkAssignments.Contains(Citizen))
		{
			continue;
		}

		const int32 Effective = XWDivinityLeak::GetPersonEffectiveTile(
			Citizen, World.GetEntities(), World.GetCities());
		TestEqual(TEXT("★ 闲置市民应站在城市中心"), Effective, CityData->CenterTile);
	}

	// --- ⭐⭐ 城市因此是「摊开的」目标：一次外泄不会同时命中全城 ---
	{
		TSet<int32> DistinctTiles;
		for (FPersonHandle Citizen : CityData->Citizens)
		{
			DistinctTiles.Add(XWDivinityLeak::GetPersonEffectiveTile(
				Citizen, World.GetEntities(), World.GetCities()));
		}

		AddInfo(FString::Printf(TEXT("    %d 个市民分布在 %d 个不同的格子上"),
			CityData->Citizens.Num(), DistinctTiles.Num()));

		TestTrue(TEXT("★★ 市民应分散在多个格子上，而不是全挤在城市中心"),
			DistinctTiles.Num() > 1);
	}

	// --- 城里的市民确实会被外泄砸到 ---
	{
		FDivinityLeak Leak;
		Leak.SourceTile = CityData->CenterTile;
		Leak.Amount = 6.0f;
		Leak.Radius = 2;

		TArray<FDivinityLeakShare> Shares;
		XWDivinityLeak::GatherShares(Leak, World.GetEntities(), World.GetCities(),
			World.GetGrid(), Shares);

		TestTrue(TEXT("★ 城里的市民应当能被外泄砸到（他们不在占位索引里）"),
			Shares.Num() > 0);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
