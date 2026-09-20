// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/ProductionQueue.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 生产队列与三种货币的购买
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**三种货币的购买域是内容边界，不是数值**。
 *
 *       金币  →  普通建筑、普通单位
 *       信仰  →  宗教建筑、神迹工程
 *       神性  →  ⭐ 只给单位提升层级用
 *
 *   放开任何一条，另外两种货币就失去意义 ——
 *   尤其「神性只拿来造人」那一条：一旦能用神性买楼，
 *   「神性不是拿来堆产出的」这条核心设定就作废了。
 *
 * ⭐ 第二条：**单队列** —— 生产力只投给队首，溢出滚到下一项。
 * ============================================================================
 */

namespace XWProdTest
{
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

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		if (Civs.Num() == 0) { return FCityHandle(); }

		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
		if (!Civ || Civ->People.Num() < 3) { return FCityHandle(); }

		const FPerson* First = World.GetEntities().FindPerson(Civ->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(Civ->People[Index], Site);
		}
		return World.FoundCityAt(Site, Civs[0], TEXT("生产测试城"));
	}

	/**
	 * ⭐ 把三棵树全部研完。
	 *
	 * ⚠️ M4.6 给 CanEnqueue 加了解锁检查之后，这些**测队列机制**的用例
	 *    会被"学院还没研出来"挡在门外 —— 那不是它们要测的东西。
	 *    解锁本身由 XW.Production.Unlock 专门盯着。
	 */
	static void ResearchEverything(FXWWorld& World, FCityHandle City)
	{
		const FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return; }

		FCivilization* Civ =
			World.GetEntities().FindCivilization(CityData->Civilization);
		if (!Civ) { return; }

		for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
		{
			TArray<FName> Ids;
			World.GetTrees().GetNodesOf((EProgressTree)TreeIndex, Ids);
			for (FName Id : Ids)
			{
				Civ->Progress.Researched.Add(Id);
			}
		}
	}

	static void RaiseLimit(FXWWorld& World, FCityHandle City, int32 Count)
	{
		FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return; }

		const int32 Needed = Count * World.DistrictParams.PopulationPerDistrict;
		while (CityData->GetPopulation() < Needed)
		{
			FPerson Person;
			Person.Name = TEXT("填充市民");
			Person.ReasonCapacity = 10.0f;
			Person.State = EPersonState::InCity;

			const FPersonHandle Handle =
				World.GetEntities().AddPerson(CityData->Civilization, MoveTemp(Person));
			if (!Handle.IsSet()) { break; }
			World.GetCities().AddCitizen(City, Handle, World.GetEntities());
			CityData = World.GetCities().Find(City);
		}
		CityData->BaseHousing = static_cast<float>(CityData->GetPopulation()) + 4.0f;
		CityData->Housing = CityData->BaseHousing;
	}

	/** 找一块能放这种区域的地 */
	static int32 FindSite(const FXWWorld& World, FCityHandle City,
		EDistrictType Type, EBuildTrack Track = EBuildTrack::Normal)
	{
		const FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return INDEX_NONE; }

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.CanPlaceDistrict(City, TileIndex, Type, Track)
				== EDistrictPlacementResult::Ok)
			{
				return TileIndex;
			}
		}
		return INDEX_NONE;
	}

	static FCivilization* GetCiv(FXWWorld& World, FCityHandle City)
	{
		const FCity* CityData = World.GetCities().Find(City);
		return CityData
			? World.GetEntities().FindCivilization(CityData->Civilization) : nullptr;
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 单队列的推进
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWProductionQueueTest,
	"XW.Production.Queue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWProductionQueueTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWProdTest::BuildWorldWithCity(World);
	XWProdTest::ResearchEverything(World, City);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWProdTest::RaiseLimit(World, City, 6);

	const int32 Site = XWProdTest::FindSite(World, City, EDistrictType::Campus);
	if (Site == INDEX_NONE)
	{
		AddError(TEXT("找不到可放置的地块"));
		return false;
	}

	const FProductionItem Item = XWProduction::MakeDistrictItem(
		EDistrictType::Campus, Site, EBuildTrack::Normal);

	// --- 排队 ---
	TestEqual(TEXT("★ 应当能排进队列"),
		(int32)XWProduction::Enqueue(City, Item, World.GetCities(), World.GetDistricts(),
			World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees()),
		(int32)EProductionResult::Ok);

	TestEqual(TEXT("队列里应有 1 项"),
		World.GetCities().Find(City)->ProductionQueue.Num(), 1);

	// --- ⭐ 同一格不能排两次 ---
	TestEqual(TEXT("★ 同一格上排两个区域是没意义的，应当被挡住"),
		(int32)XWProduction::Enqueue(City,
			XWProduction::MakeDistrictItem(EDistrictType::TheaterSquare, Site,
				EBuildTrack::Normal),
			World.GetCities(), World.GetDistricts(),
			World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees()),
		(int32)EProductionResult::AlreadyQueued);

	// --- ⭐ 排一个根本建不了的东西应当当场被拒 ---
	{
		// 山上建不了任何区域
		int32 Mountain = INDEX_NONE;
		const FCity* CityData = World.GetCities().Find(City);
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.GetMap().GetTile(TileIndex).Elevation == EElevationType::Mountains)
			{
				Mountain = TileIndex;
				break;
			}
		}

		if (Mountain != INDEX_NONE)
		{
			TestEqual(
				TEXT("★★ 排队时就要查放置规则 —— 否则要等几十回合才以「完成时作废」暴露"),
				(int32)XWProduction::Enqueue(City,
					XWProduction::MakeDistrictItem(EDistrictType::Campus, Mountain,
						EBuildTrack::Normal),
					World.GetCities(), World.GetDistricts(),
					World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees()),
				(int32)EProductionResult::ItemNotBuildable);
		}
	}

	// --- ⭐ 生产力只投给队首 ---
	{
		const float Cost = Item.ProductionCost;

		// 投一半，不该完成
		XWProduction::TickProduction(City, Cost * 0.5f,
			World.GetCities(), World.GetDistricts(),
			World.GetMap(), World.GetGrid(), World.DistrictParams);

		TestEqual(TEXT("★ 投了一半不该完成"),
			World.GetCities().Find(City)->ProductionQueue.Num(), 1);
		TestTrue(TEXT("★ 但投进去的生产力要记账"),
			World.GetCities().Find(City)->ProductionQueue[0].AccumulatedProduction > 0.0f);

		// 补齐
		const FProductionTickResult Result = XWProduction::TickProduction(City, Cost,
			World.GetCities(), World.GetDistricts(),
			World.GetMap(), World.GetGrid(), World.DistrictParams);

		TestEqual(TEXT("★★ 补齐后应当完成 1 项"), Result.CompletedCount, 1);
		TestEqual(TEXT("队列应当空了"),
			World.GetCities().Find(City)->ProductionQueue.Num(), 0);
		TestTrue(TEXT("★★ 区域应当真的出现在地图上"),
			World.GetDistricts().HasDistrictAt(Site));

		AddInfo(FString::Printf(TEXT("    完成：%s"),
			Result.CompletedDescriptions.Num() > 0
				? *Result.CompletedDescriptions[0] : TEXT("(无)")));
	}

	// --- ⭐ 溢出的生产力滚到下一项 ---
	{
		const FDistrictHandle Campus = World.GetDistricts().GetDistrictAt(Site);

		XWProduction::Enqueue(City,
			XWProduction::MakeBuildingItem(TEXT("Library"), Campus),
			World.GetCities(), World.GetDistricts(),
			World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees());
		XWProduction::Enqueue(City,
			XWProduction::MakeBuildingItem(TEXT("University"), Campus),
			World.GetCities(), World.GetDistricts(),
			World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetEntities(), World.GetTrees());

		// ⚠️ 大学要以图书馆为前置 —— 排队时图书馆还没建成，
		//    所以第二项应当被 CanEnqueue 挡住。这本身就是一条要验的行为。
		TestEqual(TEXT("★★ 前置还没建成时，后续建筑排不进队列"),
			World.GetCities().Find(City)->ProductionQueue.Num(), 1);

		// 一口气投很多生产力
		const FProductionTickResult Result = XWProduction::TickProduction(City, 10000.0f,
			World.GetCities(), World.GetDistricts(),
			World.GetMap(), World.GetGrid(), World.DistrictParams);

		TestTrue(TEXT("★ 生产力足够时应当完成"), Result.CompletedCount >= 1);
		TestTrue(TEXT("★ 图书馆应当真的盖起来了"),
			World.GetDistricts().Find(Campus)->HasBuilding(TEXT("Library")));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 三种货币的购买域
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPurchaseDomainTest,
	"XW.Production.PurchaseDomain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPurchaseDomainTest::RunTest(const FString& Parameters)
{
	// --- 购买域是纯规则，直接构造条目来测 ---
	{
		FProductionItem NormalBuilding;
		NormalBuilding.Type = EProductionItemType::Building;
		NormalBuilding.BuildingId = TEXT("Library");
		NormalBuilding.Track = EBuildTrack::Normal;

		FProductionItem ReligiousBuilding;
		ReligiousBuilding.Type = EProductionItemType::Building;
		ReligiousBuilding.BuildingId = TEXT("Shrine");     // 建在圣地上
		ReligiousBuilding.Track = EBuildTrack::Normal;

		FProductionItem MiracleBuilding;
		MiracleBuilding.Type = EProductionItemType::Building;
		MiracleBuilding.BuildingId = TEXT("MiracleSanctum");
		MiracleBuilding.Track = EBuildTrack::Miracle;

		// --- 金币 ---
		TestTrue(TEXT("★ 金币能买普通建筑"),
			XWProduction::IsPurchasableWith(NormalBuilding, EPurchaseCurrency::Gold));
		TestFalse(TEXT("★★ 金币买不了神迹的东西"),
			XWProduction::IsPurchasableWith(MiracleBuilding, EPurchaseCurrency::Gold));

		// --- 信仰 ---
		TestTrue(TEXT("★ 信仰能买宗教建筑（建在圣地上的）"),
			XWProduction::IsPurchasableWith(ReligiousBuilding, EPurchaseCurrency::Faith));
		TestTrue(TEXT("★ 信仰能买神迹工程"),
			XWProduction::IsPurchasableWith(MiracleBuilding, EPurchaseCurrency::Faith));
		TestFalse(TEXT("★ 信仰买不了普通的世俗建筑"),
			XWProduction::IsPurchasableWith(NormalBuilding, EPurchaseCurrency::Faith));

		// --- ⭐⭐ 神性 ---
		TestFalse(
			TEXT("★★ 神性买不了建筑 —— 「神性不是拿来堆产出的，是拿来造人的」"),
			XWProduction::IsPurchasableWith(NormalBuilding, EPurchaseCurrency::Divinity));
		TestFalse(TEXT("★★ 神性也买不了神迹建筑"),
			XWProduction::IsPurchasableWith(MiracleBuilding, EPurchaseCurrency::Divinity));
		TestFalse(TEXT("★★ 神性买不了区域"),
			XWProduction::IsPurchasableWith(
				XWProduction::MakeDistrictItem(EDistrictType::HolySite, 0,
					EBuildTrack::Miracle),
				EPurchaseCurrency::Divinity));

		AddInfo(TEXT("    神性的购买域目前是空的 —— 它只给单位提升层级用（⏳ M4）"));
	}

	// --- 真的买一次 ---
	{
		FXWWorld World;
		const FCityHandle City = XWProdTest::BuildWorldWithCity(World);
	XWProdTest::ResearchEverything(World, City);
		if (!City.IsSet())
		{
			AddError(TEXT("建不了城，测试无法进行"));
			return false;
		}
		XWProdTest::RaiseLimit(World, City, 6);

		const int32 Site = XWProdTest::FindSite(World, City, EDistrictType::Campus);
		if (Site == INDEX_NONE)
		{
			AddError(TEXT("找不到可放置的地块"));
			return false;
		}
		const FDistrictHandle Campus =
			World.PlaceDistrict(City, Site, EDistrictType::Campus);

		const FProductionItem Library =
			XWProduction::MakeBuildingItem(TEXT("Library"), Campus);

		// --- 钱不够 ---
		{
			FCivilization* Civ = XWProdTest::GetCiv(World, City);
			Civ->Treasury.Set(EYieldType::Gold, 0.0f);

			TestEqual(TEXT("★ 钱不够时应当明确报「钱不够」"),
				(int32)XWProduction::Purchase(City, Library, EPurchaseCurrency::Gold,
					World.GetCities(), World.GetDistricts(), World.GetEntities(),
					World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetTrees()),
				(int32)EProductionResult::NotEnoughCurrency);

			TestEqual(TEXT("★★ 买失败不该扣钱"),
				XWProdTest::GetCiv(World, City)->GetTreasury(EYieldType::Gold), 0.0f);
			TestFalse(TEXT("★ 也不该真的把楼盖起来"),
				World.GetDistricts().Find(Campus)->HasBuilding(TEXT("Library")));
		}

		// --- ⭐ 用错货币 ---
		{
			FCivilization* Civ = XWProdTest::GetCiv(World, City);
			Civ->Treasury.Set(EYieldType::Divinity, 99999.0f);

			TestEqual(TEXT("★★ 神性买楼应当报「这种货币买不了这种东西」，而不是「钱不够」"),
				(int32)XWProduction::Purchase(City, Library, EPurchaseCurrency::Divinity,
					World.GetCities(), World.GetDistricts(), World.GetEntities(),
					World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetTrees()),
				(int32)EProductionResult::WrongCurrency);

			TestEqual(TEXT("★ 神性一点没少"),
				XWProdTest::GetCiv(World, City)->GetTreasury(EYieldType::Divinity),
				99999.0f);
		}

		// --- ⭐ 买成功：直接完成，不是加速 ---
		{
			const float Price =
				XWProduction::GetPurchasePrice(Library, EPurchaseCurrency::Gold);

			FCivilization* Civ = XWProdTest::GetCiv(World, City);
			Civ->Treasury.Set(EYieldType::Gold, Price + 100.0f);

			TestEqual(TEXT("★ 钱够了应当买成功"),
				(int32)XWProduction::Purchase(City, Library, EPurchaseCurrency::Gold,
					World.GetCities(), World.GetDistricts(), World.GetEntities(),
					World.GetMap(), World.GetGrid(), World.DistrictParams, World.GetTrees()),
				(int32)EProductionResult::Ok);

			TestTrue(TEXT("★★ 购买是**直接完成**，楼当场就在（不是加速）"),
				World.GetDistricts().Find(Campus)->HasBuilding(TEXT("Library")));
			TestEqual(TEXT("★ 应当精确扣掉标价"),
				XWProdTest::GetCiv(World, City)->GetTreasury(EYieldType::Gold),
				100.0f, 0.01f);

			AddInfo(FString::Printf(TEXT("    图书馆标价 %.0f 金币，买完剩 100"), Price));
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐ 维护费与破产拆楼（L3-2）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMaintenanceTest,
	"XW.Production.Maintenance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMaintenanceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWProdTest::BuildWorldWithCity(World);
	XWProdTest::ResearchEverything(World, City);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWProdTest::RaiseLimit(World, City, 6);

	const int32 Site = XWProdTest::FindSite(World, City, EDistrictType::Campus);
	if (Site == INDEX_NONE)
	{
		AddError(TEXT("找不到可放置的地块"));
		return false;
	}

	const FDistrictHandle Campus = World.PlaceDistrict(City, Site, EDistrictType::Campus);
	World.GetDistricts().AddBuilding(Campus, TEXT("Library"));
	World.GetDistricts().AddBuilding(Campus, TEXT("University"));

	const float Maintenance = World.GetDistricts().GetCityGoldMaintenance(City);
	TestTrue(TEXT("★ 两栋楼应当有维护费"), Maintenance > 0.0f);
	AddInfo(FString::Printf(TEXT("    图书馆+大学 每回合维护费 %.0f 金币"), Maintenance));

	// --- ⭐⭐ 钱够时不该拆楼 ---
	{
		XWProdTest::GetCiv(World, City)->Treasury.Set(EYieldType::Gold, 1000.0f);
		World.AdvanceTurn();

		TestEqual(TEXT("★★ 钱够时两栋楼都该好好的"),
			World.GetDistricts().Find(Campus)->Buildings.Num(), 2);
	}

	// --- ⭐⭐⭐ 破产时**不再强拆**（M8.7-R，2026-09-09 用户定）---
	//
	//   > 用户原话：「把拆建筑取消，⭐ 先让 AI 不能拆建筑，
	//   >   ⏳ 之后具体算模型的时候再优化」
	//
	//   ⚠️⚠️ 这一段以前断的是 L3-2「还不起维护费就该被强制拆楼」。
	//   ⭐ 关掉它的理由是实测：600 回合里**纪念碑完成了 69 次、强拆 191 栋** ——
	//      「建了拆、拆了建」的稳定震荡。⭐⭐ 而拆掉的楼带走的是
	//      **专家岗位**，那正是整条晋升链的第一道门。
	//   ⭐ 关掉之后实测：⚠️ 强拆 191 → **0**，⭐⭐ 特色区域上岗 1 → **7**。
	{
		XWProdTest::GetCiv(World, City)->Treasury.Set(EYieldType::Gold, -50.0f);
		World.AdvanceTurn();

		const int32 Left = World.GetDistricts().Find(Campus)->Buildings.Num();
		AddInfo(FString::Printf(TEXT("    欠债之后，剩下 %d 栋楼"), Left));

		TestEqual(TEXT("★★★ 欠债**不再拆楼** —— ⚠️ 楼带着专家岗位，拆掉就断链"),
			Left, 2);
	}

	// --- ⚠️ 代价说清楚：**国库会一直往负数走** ---
	//
	//   ⭐ 强拆是原来唯一的止损阀。⚠️ 关掉之后债务不再被"还掉"，
	//      ⭐⭐ 而这一条**刻意不兜底** —— 一个越来越负的国库摆在面板上，
	//      比一个悄悄拆楼的世界诚实得多。
	//   🔗 真正的解法是经济模型（收入 / 维护费 / 该不该建）—— 归 M8.8。
	{
		const float Before =
			XWProdTest::GetCiv(World, City)->GetTreasury(EYieldType::Gold);

		for (int32 Turn = 0; Turn < 20; ++Turn)
		{
			World.AdvanceTurn();
		}

		const float Gold = XWProdTest::GetCiv(World, City)->GetTreasury(EYieldType::Gold);
		AddInfo(FString::Printf(
			TEXT("    ⏳ 20 回合后国库 %.1f → %.1f（⚠️ 不再拆楼，债务照记）"),
			Before, Gold));

		// ★ 只断「楼还在」—— ⭐ 这才是这次改动要保住的东西
		TestEqual(TEXT("★★ 二十回合欠债下来，两栋楼**仍然都在**"),
			World.GetDistricts().Find(Campus)->Buildings.Num(), 2);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
