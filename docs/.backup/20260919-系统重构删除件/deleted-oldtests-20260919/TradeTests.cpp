// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Progress/ProgressTree.h"
#include "World/TradeRoutes.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 贸易路线与道路（M5.3）
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**商人是一个有名有姓的人，不是一个单位图标**。
 *
 *   派出商人 = 从二十来人的城里抽走一个具体的人。
 *   于是他天然同时是：信仰渗透的管道 / 情报来源 / 煽动的载体 /
 *   ⚠️ **人质** —— 他在别人地盘上，随时可能死。
 *
 *   ⭐ 贸易的风险不是一个抽象的百分比，是"那个人回不来了"。
 *
 * ⭐ 第二条：**道路是贸易的副产品**（L3-1），不是单独去修的。
 * ============================================================================
 */

namespace XWTradeTest
{
	struct FSetup
	{
		FCivilizationHandle CivA;
		FCivilizationHandle CivB;
		FCityHandle CityA;
		FCityHandle CityB;
	};

	/** 给一个文明建一座城 */
	static FCityHandle FoundFor(FXWWorld& World, FCivilizationHandle Civ,
		const TCHAR* Name)
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData || CivData->People.Num() < 3) { return FCityHandle(); }

		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}
		return World.FoundCityAt(Site, Civ, Name);
	}

	/** 把城撑到指定人口 */
	static void Grow(FXWWorld& World, FCityHandle City, int32 Target)
	{
		FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return; }

		while (CityData->GetPopulation() < Target)
		{
			FPerson Person;
			Person.Name = TEXT("填充市民");
			Person.ReasonCapacity = 10.0f;
			Person.State = EPersonState::InCity;

			const FPersonHandle Handle = World.GetEntities().AddPerson(
				CityData->Civilization, MoveTemp(Person));
			if (!Handle.IsSet()) { break; }

			World.GetCities().AddCitizen(City, Handle, World.GetEntities());
			CityData = World.GetCities().Find(City);
		}
		CityData->BaseHousing = static_cast<float>(Target) + 6.0f;
		CityData->Housing = CityData->BaseHousing;
	}

	static void ResearchAll(FXWWorld& World, FCivilizationHandle Civ)
	{
		FCivilization* Mutable = World.GetEntities().FindCivilization(Civ);
		for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
		{
			TArray<FName> Ids;
			World.GetTrees().GetNodesOf((EProgressTree)TreeIndex, Ids);
			for (FName Id : Ids) { Mutable->Progress.Researched.Add(Id); }
		}
	}

	static bool Build(FXWWorld& World, FSetup& Out)
	{
		FMapGenParams Params;
		Params.Seed = 20260901;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 2;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
		World.StartGame();

		// ⚠️ 关掉别的 AI —— 这个测试只看贸易，
		//    让建造/改良同时在跑会把因果搅浑。
		World.bAIBuildPlanning = false;
		World.bAIImprovePlanning = false;
		World.bAITradePlanning = false;

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		if (Civs.Num() < 2) { return false; }

		Out.CivA = Civs[0];
		Out.CivB = Civs[1];
		Out.CityA = FoundFor(World, Out.CivA, TEXT("甲城"));
		if (!Out.CityA.IsSet()) { return false; }

		// ⚠️⚠️ **把乙城摆到甲城旁边**，不要用它自己的出生点。
		//
		//   这个种子的两个文明在**不同陆块**上 —— 商人根本走不过去，
		//   于是整个贸易测试第一步就挂了（报「走不到那座城」）。
		//
		//   ⭐ 与 M5.2 学到的是同一条：**测试不该指望地图刚好给它想要的局面**。
		//      要验的是"贸易机制通不通"，不是"这个种子的两块大陆连不连"。
		//   ⏳ 跨海贸易要等水路，那是 M7 之后的事。
		{
			const FCity* CityAData = World.GetCities().Find(Out.CityA);
			const FCivilization* CivBData =
				World.GetEntities().FindCivilization(Out.CivB);
			if (!CityAData || !CivBData || CivBData->People.Num() < 3) { return false; }

			// 在甲城外一圈找一块能建城的地（要满足最小城距）
			TArray<int32> Spiral;
			World.GetGrid().GetSpiral(CityAData->CenterTile,
				World.CityParams.MinDistanceBetweenCities + 2, Spiral);

			int32 SiteB = INDEX_NONE;
			for (int32 TileIndex : Spiral)
			{
				const int32 Distance =
					World.GetGrid().GetDistance(CityAData->CenterTile, TileIndex);
				if (Distance < World.CityParams.MinDistanceBetweenCities) { continue; }
				if (!XWMovement::IsPassable(World.GetMap().GetTile(TileIndex),
					World.MovementParams))
				{
					continue;
				}

				// ⚠️ 还要真的走得到 —— 隔着山也算白搭
				if (!World.PlacePersonAt(CivBData->People[0], TileIndex)) { continue; }
				SiteB = TileIndex;
				break;
			}

			if (SiteB == INDEX_NONE) { return false; }

			for (int32 Index = 1; Index < 3; ++Index)
			{
				World.PlacePersonAt(CivBData->People[Index], SiteB);
			}
			Out.CityB = World.FoundCityAt(SiteB, Out.CivB, TEXT("乙城"));
		}

		return Out.CityA.IsSet() && Out.CityB.IsSet();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 开路线：解锁、抽人、走到、产出、回家
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTradeRouteTest,
	"XW.Trade.Route",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTradeRouteTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWTradeTest::FSetup S;
	if (!XWTradeTest::Build(World, S))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}

	XWTradeTest::Grow(World, S.CityA, 10);
	XWTradeTest::Grow(World, S.CityB, 10);

	// --- ⚠️⚠️ 没研出「对外贸易」就开不了路线 ---
	{
		const ETradeResult Result = XWTrade::CanEstablish(S.CityA, S.CityB, World);
		TestEqual(
			TEXT("★★ 文明还没研出「对外贸易」时开不了商路 ——"
				 "整棵树对贸易毫无约束力的话，解锁就等于没接上"),
			Result, ETradeResult::NotUnlocked);

		AddInfo(FString::Printf(TEXT("    没解锁时的说法：%s"),
			GetTradeResultName(Result)));

		// ⭐ 而且它必须真的挂在某个节点上 —— 漏配会开局白送
		const FName Unlocker = World.GetTrees().FindUnlockingNode(
			EUnlockType::Other, World.TradeParams.TradeUnlock);
		TestFalse(TEXT("★★ 「对外贸易」必须有节点解锁它"), Unlocker.IsNone());
	}

	XWTradeTest::ResearchAll(World, S.CivA);

	// --- ⭐ 开一条国际路线，人真的从城里少掉 ---
	FPersonHandle Merchant;
	{
		const int32 PopBefore = World.GetCities().Find(S.CityA)->GetPopulation();

		const ETradeResult Opened =
			XWTrade::Establish(S.CityA, S.CityB, /*bPenetrate*/ false, World);
		if (Opened != ETradeResult::Ok)
		{
			// ⚠️ 把**具体原因**打出来 —— 只报"开不了"会让人乱猜一轮
			AddError(FString::Printf(TEXT("开不了路线：%s"),
				GetTradeResultName(Opened)));
			return false;
		}

		TestEqual(TEXT("★★ 商队应当真的从城里抽走一个人 ——"
			"「派出商人 = 少一个人干活」是这条设计的全部重量"),
			World.GetCities().Find(S.CityA)->GetPopulation(), PopBefore - 1);

		if (World.TradeRoutes.Num() != 1)
		{
			AddError(TEXT("路线没开起来"));
			return false;
		}
		Merchant = World.TradeRoutes[0].Merchant;

		const FPerson* Person = World.GetEntities().FindPerson(Merchant);
		TestTrue(TEXT("★ 商人应当在地图上，不在城里"),
			Person && Person->IsOnMap());
	}

	// --- ⚠️ 同一对城不能开两条 ---
	{
		TestEqual(TEXT("★ 同一对城之间不能开第二条"),
			XWTrade::CanEstablish(S.CityA, S.CityB, World),
			ETradeResult::AlreadyHasRoute);

		TestEqual(TEXT("★ 起点终点相同要被挡住"),
			XWTrade::CanEstablish(S.CityA, S.CityA, World),
			ETradeResult::SameCity);
	}

	// --- ⭐⭐ 跑起来：走到 → 停留产出 → 踩出道路 → 回家 ---
	{
		const FCivilization* CivBefore = World.GetEntities().FindCivilization(S.CivA);
		const float GoldBefore = CivBefore->GetTreasury(EYieldType::Gold);

		int32 ReachedTurn = INDEX_NONE;
		int32 ReturnedTurn = INDEX_NONE;

		for (int32 Turn = 0; Turn < 300; ++Turn)
		{
			World.AdvanceTurn();

			if (World.TradeRoutes.Num() > 0)
			{
				if (ReachedTurn == INDEX_NONE
					&& World.TradeRoutes[0].State != ETradeLegState::Outbound)
				{
					ReachedTurn = Turn;
				}
			}
			else if (ReturnedTurn == INDEX_NONE && ReachedTurn != INDEX_NONE)
			{
				ReturnedTurn = Turn;
				break;
			}
		}

		AddInfo(FString::Printf(
			TEXT("    第 %d 回合到达乙城，第 %d 回合结束这一趟"),
			ReachedTurn, ReturnedTurn));

		TestTrue(
			TEXT("★★ 商人必须真的走到对方城里 ——"
				 "到不了的话，「贸易 / 情报 / 渗透」三条线全是空的"),
			ReachedTurn != INDEX_NONE);

		const FCivilization* CivAfter = World.GetEntities().FindCivilization(S.CivA);
		TestTrue(
			FString::Printf(TEXT("★★ 停留期间必须真的有金币进账（%.0f → %.0f）"),
				GoldBefore, CivAfter->GetTreasury(EYieldType::Gold)),
			CivAfter->GetTreasury(EYieldType::Gold) > GoldBefore);

		// --- ⭐ 道路：商人走过的地方要有路 ---
		{
			int32 RoadTiles = 0;
			const int32 TileCount = World.GetMap().GetTileCount();
			for (int32 Index = 0; Index < TileCount; ++Index)
			{
				if (World.GetMap().GetTile(Index).bHasRoad != 0) { ++RoadTiles; }
			}

			AddInfo(FString::Printf(TEXT("    商人踩出了 %d 格道路"), RoadTiles));
			TestTrue(
				TEXT("★★ 道路是**贸易的副产品** —— 商人走过就该有路"),
				RoadTiles > 0);
		}

		// --- ⭐ 回家之后人要归队 ---
		if (ReturnedTurn != INDEX_NONE)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Merchant);
			TestTrue(
				TEXT("★★ 商人回家之后应当归队当市民 ——"
					 "不归队的话这座城会被一趟趟商路慢慢抽干"),
				Person && Person->State == EPersonState::InCity);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 商人是人质：他死了，路线当场断
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTradeHostageTest,
	"XW.Trade.Hostage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTradeHostageTest::RunTest(const FString& Parameters)
{
	// ⭐⭐ L3-1 说商队"同时是人质"。
	//    ⚠️ 这一条不落地的话，贸易就变成了没有风险的免费产出 ——
	//       而"派谁去、他还回不回得来"正是这套设计全部的重量。

	FXWWorld World;
	XWTradeTest::FSetup S;
	if (!XWTradeTest::Build(World, S))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}

	XWTradeTest::Grow(World, S.CityA, 10);
	XWTradeTest::Grow(World, S.CityB, 10);
	XWTradeTest::ResearchAll(World, S.CivA);

	if (XWTrade::Establish(S.CityA, S.CityB, false, World) != ETradeResult::Ok)
	{
		AddError(TEXT("开不了路线"));
		return false;
	}

	// 走几回合，让他离开家门
	for (int32 Turn = 0; Turn < 5; ++Turn)
	{
		World.AdvanceTurn();
	}

	if (World.TradeRoutes.Num() == 0)
	{
		AddError(TEXT("路线提前结束了，测不到人质那一条"));
		return false;
	}

	const FPersonHandle Merchant = World.TradeRoutes[0].Merchant;
	const int32 PopBefore = World.GetCities().Find(S.CityA)->GetPopulation();

	// ⚠️ 半路把他杀掉
	World.GetEntities().RemovePerson(Merchant);

	World.AdvanceTurn();

	TestEqual(
		TEXT("★★ 商人死在半路，路线必须当场断掉 ——"
			 "贸易的风险不是一个抽象的百分比，是「那个人回不来了」"),
		World.TradeRoutes.Num(), 0);

	TestEqual(
		TEXT("★★ 而且他**不会**回到城里 —— 人没了就是没了"),
		World.GetCities().Find(S.CityA)->GetPopulation(), PopBefore);

	AddInfo(TEXT("    商人半路死亡 → 路线断，人不归队"));

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 信仰渗透是**主动选**的，不是自动发生
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTradePenetrationTest,
	"XW.Trade.Penetration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTradePenetrationTest::RunTest(const FString& Parameters)
{
	// ⚠️⚠️ 2026-09-01 用户修订：渗透**不是自动发生的副作用**，
	//    是一个要下决心去用的介入手段。
	//    ⭐ 这个改动把商队从"会顺带传教的产出线"变成了"手段"。

	auto RunOnce = [this](bool bPenetrate, float& OutLedger)
	{
		FXWWorld World;
		XWTradeTest::FSetup S;
		if (!XWTradeTest::Build(World, S)) { return false; }

		XWTradeTest::Grow(World, S.CityA, 10);
		XWTradeTest::Grow(World, S.CityB, 10);
		XWTradeTest::ResearchAll(World, S.CivA);

		if (XWTrade::Establish(S.CityA, S.CityB, bPenetrate, World)
			!= ETradeResult::Ok)
		{
			return false;
		}

		for (int32 Turn = 0; Turn < 200; ++Turn)
		{
			World.AdvanceTurn();
			if (World.TradeRoutes.Num() == 0) { break; }
		}

		const float* Found = World.PenetrationLedger.Find(S.CityB);
		OutLedger = Found ? *Found : 0.0f;
		return true;
	};

	float WithoutPenetration = -1.0f;
	float WithPenetration = -1.0f;

	if (!RunOnce(false, WithoutPenetration) || !RunOnce(true, WithPenetration))
	{
		AddError(TEXT("跑不起来"));
		return false;
	}

	AddInfo(FString::Printf(TEXT("    不选渗透：%.1f｜选了渗透：%.1f"),
		WithoutPenetration, WithPenetration));

	TestEqual(
		TEXT("★★ **不选就不该发生** —— 渗透是主动的决定，"
			 "不是贸易的免费副作用（2026-09-01 用户修订）"),
		WithoutPenetration, 0.0f);

	TestTrue(
		TEXT("★★ 选了就要真的记上账 —— 只有开关没有效果等于没做"),
		WithPenetration > 0.0f);

	// --- ⭐⭐ 玩家没有"这一趟给我渗透"的接口（架构原则 7）---
	//
	// ⚠️ 玩家能改的只有 PenetrationTendency 这个**权重**。
	//    倾向为 0 时 AI 不该做渗透，为 1 时才做 ——
	//    ⭐ 这与 M4.5 的政策卡是同一套：影响，不是指令。
	{
		auto RunPlanned = [](float Tendency, int32& OutPenetrating)
		{
			FXWWorld World;
			XWTradeTest::FSetup S;
			if (!XWTradeTest::Build(World, S)) { return false; }

			World.bAITradePlanning = true;
			World.TradeParams.PenetrationTendency = Tendency;

			XWTradeTest::Grow(World, S.CityA, 10);
			XWTradeTest::Grow(World, S.CityB, 10);
			XWTradeTest::ResearchAll(World, S.CivA);
			XWTradeTest::ResearchAll(World, S.CivB);

			OutPenetrating = 0;
			for (int32 Turn = 0; Turn < 60; ++Turn)
			{
				World.AdvanceTurn();
				for (const FTradeRoute& Route : World.TradeRoutes)
				{
					if (Route.bPenetrate) { ++OutPenetrating; }
				}
			}
			return true;
		};

		int32 AtZero = -1;
		int32 AtOne = -1;
		if (RunPlanned(0.0f, AtZero) && RunPlanned(1.0f, AtOne))
		{
			AddInfo(FString::Printf(
				TEXT("    渗透倾向 0 时 AI 渗透 %d 次；倾向 1 时 %d 次"),
				AtZero, AtOne));

			TestEqual(
				TEXT("★★ 渗透倾向为 0 时 AI 一次都不该渗透"),
				AtZero, 0);
			TestTrue(
				TEXT("★★ 倾向为 1 时才会渗透 ——"
					 "玩家能改的是**权重**，不是「这一趟给我渗透」（原则 7）"),
				AtOne > 0);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
