// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/DivinityOverflow.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 系统 A —— 神性载量与溢出外泄
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**没溢出就一滴都不泄**。
 *
 *   这条比"会外泄"更容易写错。任何按比例、按水位、按压力的写法
 *   都会在没到线时也漏一点点 —— 而那正是 2026-08-31 被推翻的
 *   「越满越泄」模型。水没过堤坝才有水出去，出去的就是没过的那一截。
 *
 * ⭐ 第二条：**系统 A 真的喂到了系统 B**。
 *   设施泄出来的神性走的是与失控者完全相同的传播管线，
 *   所以它能点着市民、能触发连锁。两套系统咬合，而不是各跑各的。
 * ============================================================================
 */

namespace XWOverflowTest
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
		return World.FoundCityAt(Site, Civs[0], TEXT("溢出测试城"));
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
			Person.ReasonRecoveryRate = 1.0f;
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

	static FDistrictHandle PlaceCloister(FXWWorld& World, FCityHandle City)
	{
		const FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return FDistrictHandle(); }

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.CanPlaceDistrict(City, TileIndex,
				EDistrictType::DivineCloister, EBuildTrack::Miracle)
				== EDistrictPlacementResult::Ok)
			{
				return World.PlaceDistrict(City, TileIndex,
					EDistrictType::DivineCloister, EBuildTrack::Miracle);
			}
		}
		return FDistrictHandle();
	}

	/** 把城市的安抚物换成指定的载量总额 */
	static void SetCapacity(FXWWorld& World, FCityHandle City, float Capacity)
	{
		FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return; }

		// ⭐ M7.6：清空城市国库 —— ⚠️ Destroy 会把理性还回去
		{
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, City, Stock);
			for (FItemHandle Each : Stock) { XWItems::Destroy(World, Each); }
		}
		if (Capacity > 0.0f)
		{
			FItemInstance Item = XWAppeasement::MakeAbsorber(1.0f);
			Item.Effects.Add({ EItemEffect::DivinityCapacity, Capacity, NAME_None });
			XWItems::PlaceInstance(World, MoveTemp(Item),
				FItemLocation::InCity(City));
		}
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 溢出才泄，且只泄溢出的那一部分
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOverflowThresholdTest,
	"XW.Overflow.OnlyTheExcess",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOverflowThresholdTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWOverflowTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWOverflowTest::RaiseLimit(World, City, 6);

	// --- ⭐⭐ 什么都没建时：完全不溢出 ---
	{
		XWOverflowTest::SetCapacity(World, City, 0.0f);

		const FCityDivinityStatus Status =
			XWDivinityOverflow::GetStatus(City, World.GetCities(), World.GetDistricts(), &World);

		TestEqual(TEXT("★★ 没有神迹设施时载量占用为 0"), Status.FacilityLoad, 0.0f);
		TestEqual(TEXT("★★ 没有存量时也不该溢出"), Status.GetTotalOverflow(), 0.0f);
		TestFalse(TEXT("★★ 纯普通轨的城市完全不会溢出"), Status.IsOverflowing());
	}

	const FDistrictHandle Cloister = XWOverflowTest::PlaceCloister(World, City);
	if (!Cloister.IsSet())
	{
		AddError(TEXT("放不下神性回廊，测试无法进行"));
		return false;
	}

	// --- ⭐⭐ 存量恰好等于容量：一滴都不泄 ---
	{
		const FCityDivinityStatus Before =
			XWDivinityOverflow::GetStatus(City, World.GetCities(), World.GetDistricts(), &World);
		const float Capacity = Before.StorageCapacity;

		TestTrue(TEXT("回廊应当自带仓储容量"), Capacity > 0.0f);

		World.GetCities().Find(City)->StoredDivinity = Capacity;

		const FCityDivinityStatus Status =
			XWDivinityOverflow::GetStatus(City, World.GetCities(), World.GetDistricts(), &World);

		TestEqual(
			TEXT("★★ 存量恰好等于容量时**一滴都不泄** ——"
				 "任何按比例/按水位的写法都会在这里漏一点"),
			Status.GetStorageOverflow(), 0.0f);

		AddInfo(FString::Printf(TEXT("    存量 %.0f / 容量 %.0f → 溢出 0"),
			Status.StoredDivinity, Status.StorageCapacity));
	}

	// --- ⭐⭐ 超出之后：只泄超出的那一截 ---
	{
		const FCityDivinityStatus Before =
			XWDivinityOverflow::GetStatus(City, World.GetCities(), World.GetDistricts(), &World);
		const float Capacity = Before.StorageCapacity;
		const float Excess = 7.0f;

		World.GetCities().Find(City)->StoredDivinity = Capacity + Excess;

		const FCityDivinityStatus Status =
			XWDivinityOverflow::GetStatus(City, World.GetCities(), World.GetDistricts(), &World);

		TestEqual(
			TEXT("★★ 只泄超出的那一部分 —— 不是全部、不是按比例"),
			Status.GetStorageOverflow(), Excess);

		AddInfo(FString::Printf(TEXT("    存量 %.0f / 容量 %.0f → 溢出 %.0f"),
			Status.StoredDivinity, Status.StorageCapacity, Status.GetStorageOverflow()));

		// 走一回合：溢出的那部分应当真的从库存里消失
		World.AdvanceTurn();

		TestTrue(TEXT("★ 泄出去的量应当从库存里扣掉"),
			World.GetCities().Find(City)->StoredDivinity <= Capacity + 0.01f);
		TestTrue(TEXT("★★ 报告里应当记着这次溢出"),
			World.GetLastLeakReport().FacilityOverflow > 0.0f);
	}

	// --- ⭐ 载量溢出同理 ---
	{
		XWOverflowTest::SetCapacity(World, City, 0.0f);
		World.GetCities().Find(City)->StoredDivinity = 0.0f;

		// 神性仓库占 2 点载量，而容量是 0 → 溢出 2
		World.GetDistricts().AddBuilding(Cloister, TEXT("DivineVault"));

		const FCityDivinityStatus Status =
			XWDivinityOverflow::GetStatus(City, World.GetCities(), World.GetDistricts(), &World);

		TestTrue(TEXT("★ 神迹设施应当占用载量"), Status.FacilityLoad > 0.0f);
		TestEqual(TEXT("★★ 载量溢出 = 占用 − 容量"),
			Status.GetLoadOverflow(), Status.FacilityLoad);

		// 给足安抚物 → 不再溢出
		XWOverflowTest::SetCapacity(World, City, Status.FacilityLoad);

		const FCityDivinityStatus After =
			XWDivinityOverflow::GetStatus(City, World.GetCities(), World.GetDistricts(), &World);
		TestEqual(TEXT("★★ 安抚物补足载量后就完全不溢出了"),
			After.GetLoadOverflow(), 0.0f);

		AddInfo(FString::Printf(
			TEXT("    载量：占用 %.0f，安抚物提供 %.0f → 溢出 %.0f"),
			After.FacilityLoad, After.LoadCapacity, After.GetLoadOverflow()));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 强行建 → 外泄 → 失效 → 花信仰激活
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWForcedMiracleTest,
	"XW.Overflow.ForcedMiracleBuild",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWForcedMiracleTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWOverflowTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWOverflowTest::RaiseLimit(World, City, 6);

	const FDistrictHandle Cloister = XWOverflowTest::PlaceCloister(World, City);
	if (!Cloister.IsSet())
	{
		AddError(TEXT("放不下神性回廊"));
		return false;
	}

	// ⭐ 一点安抚物都没有
	XWOverflowTest::SetCapacity(World, City, 0.0f);

	// --- ⭐ 载量不够时应当有警告，但**不禁止** ---
	{
		const FBuildingDef* Vault = XWBuilding::Find(TEXT("DivineVault"));
		TestFalse(TEXT("★ 没有安抚物时载量不够"),
			XWDivinityOverflow::HasCapacityFor(City, Vault->DivinityLoad,
				World.GetCities(), World.GetDistricts()));

		TestEqual(
			TEXT("★★ 但**可以强行建** —— 用户定的是「强行建会直接开始外泄」，不是禁止"),
			(int32)World.GetDistricts().CanAddBuilding(Cloister, TEXT("DivineVault")),
			(int32)EBuildingPlacementResult::Ok);

		TestTrue(TEXT("强行建"),
			World.GetDistricts().AddBuilding(Cloister, TEXT("DivineVault")));
	}

	// --- ⭐⭐ 强行建之后：立刻外泄，且建筑失效 ---
	{
		World.GetCities().Find(City)->StoredDivinity = 0.0f;
		World.AdvanceTurn();

		const FDivinityTurnReport& Report = World.GetLastLeakReport();

		TestTrue(TEXT("★★ 强行建之后应当立刻开始外泄"),
			Report.FacilityOverflow > 0.0f);
		TestTrue(TEXT("★★ 而且那栋楼应当失效"),
			Report.DeactivatedBuildings.Num() > 0);

		const FDistrict* District = World.GetDistricts().Find(Cloister);
		const FDistrictBuilding* Vault = District->FindBuilding(TEXT("DivineVault"));
		TestTrue(TEXT("神性仓库还在"), Vault != nullptr);
		TestFalse(TEXT("★★ 但它已经失效了"), Vault->bActive);

		AddInfo(FString::Printf(TEXT("    强行建之后：溢出 %.1f，失效建筑 %d 栋"),
			Report.FacilityOverflow, Report.DeactivatedBuildings.Num()));
	}

	// --- ⭐⭐ 失效 = **彻底停摆**（2026-09-11 用户改定）---
	//
	//   ⚠️⚠️ 规则翻了，断言跟着翻，不是删掉。旧规则是
	//      「不产出、不给槽位，但**照收维护费、照占载量**，拆掉才是止损」。
	//   ⭐⭐ 而那条规则的两条出口**双双堵死**：强拆 2026-09-09 已关闭，
	//      花信仰激活那个函数**零调用** —— 一旦超编就一栋接一栋废下去，永远回不来。
	{
		FDistrictRegistry& Districts = World.GetDistricts();

		TestEqual(TEXT("★★ 失效的仓库不再提供仓储"),
			Districts.GetCityDivinityStorage(City),
			XWDistrict::GetCloisterBaseStorage());   // 只剩回廊自带那份

		TestEqual(TEXT("★★ 失效的建筑不给专家槽位"),
			Districts.GetSpecialistSlots(Cloister), 0);

		TestEqual(TEXT("★★ 失效之后**不收维护费** —— 停摆就是彻底停摆"),
			Districts.GetCityGoldMaintenance(City), 0.0f);

		TestEqual(TEXT("★★ 失效之后**不占神性载量** —— 于是超编是可自愈的"),
			Districts.GetCityDivinityLoad(City), 0.0f);
	}

	// --- ⭐⭐ 容量够了它自己回来，不花信仰 ---
	{
		// ⚠️ 先确认它不会**凭空**回来：容量仍然是 0
		World.AdvanceTurn();
		TestFalse(TEXT("★ 容量没补上时，失效的建筑不该自己回来"),
			World.GetDistricts().Find(Cloister)
				->FindBuilding(TEXT("DivineVault"))->bActive);

		// ⭐ 补足安抚物 —— ⚠️ 载量此刻是 0（失效的不占），
		//    所以要按**那栋楼自己的**占用来给容量。
		const FBuildingDef* Def = XWBuilding::Find(TEXT("DivineVault"));
		XWOverflowTest::SetCapacity(World, City, Def->DivinityLoad);

		World.AdvanceTurn();

		TestTrue(TEXT("★★ 容量够了，失效的建筑**自己回来**了 —— 不用花信仰"),
			World.GetDistricts().Find(Cloister)
				->FindBuilding(TEXT("DivineVault"))->bActive);

		TestEqual(TEXT("★★ 回来之后也不再外泄"),
			World.GetLastLeakReport().FacilityOverflow, 0.0f);

		TestTrue(TEXT("★ 回来之后维护费也跟着回来 —— 停摆与运转是一对"),
			World.GetDistricts().GetCityGoldMaintenance(City) > 0.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 系统 A 喂给系统 B
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSystemAFeedsBTest,
	"XW.Overflow.FeedsSystemB",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSystemAFeedsBTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWOverflowTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWOverflowTest::RaiseLimit(World, City, 6);

	const FDistrictHandle Cloister = XWOverflowTest::PlaceCloister(World, City);
	if (!Cloister.IsSet())
	{
		AddError(TEXT("放不下神性回廊"));
		return false;
	}

	// ⭐ 制造一次很大的存量溢出
	XWOverflowTest::SetCapacity(World, City, 100.0f);   // 载量管够，只测存量溢出
	{
		const float StorageCapacity =
			World.GetDistricts().GetCityDivinityStorage(City);
		World.GetCities().Find(City)->StoredDivinity = StorageCapacity + 40.0f;
	}

	// 把市民的理性压低，让他们接不住
	{
		const FCity* CityData = World.GetCities().Find(City);
		for (FPersonHandle Citizen : CityData->Citizens)
		{
			if (FPerson* Person = World.GetEntities().FindPerson(Citizen))
			{
				World.GetReasonPool().Deposit(Person->GetTotalReasonHeld());
				Person->ReasonCapacity = 3.0f;
				Person->ReasonRecoveryRate = 0.1f;
				Person->CurrentReason = 1.0f;
				Person->BoundReason = 0.0f;
				World.GetReasonPool().Withdraw(1.0f);
			}
		}
	}

	int32 TotalRogues = 0;
	float TotalOverflow = 0.0f;

	for (int32 Turn = 0; Turn < 5; ++Turn)
	{
		World.AdvanceTurn();

		const FDivinityTurnReport& Report = World.GetLastLeakReport();
		TotalOverflow += Report.FacilityOverflow;
		TotalRogues += Report.GetTotalNewRogues();

		if (Report.FacilityOverflow > 0.0f || Report.GetTotalNewRogues() > 0)
		{
			AddInfo(FString::Printf(
				TEXT("    第 %d 回合：设施溢出 %.1f｜外泄 %d 次 共 %.1f｜"
					 "被接住 %.1f｜新失控 %d 人"),
				Turn + 1, Report.FacilityOverflow, Report.LeakCount,
				Report.TotalLeaked, Report.TotalDelivered,
				Report.GetTotalNewRogues()));
		}
	}

	TestTrue(TEXT("★ 应当确实发生过设施溢出"), TotalOverflow > 0.0f);

	// --- ⭐⭐ 核心：设施泄出来的神性真的砸到了人身上 ---
	TestTrue(
		TEXT("★★ 设施外泄必须能点着市民 —— 这是系统 A 喂给系统 B 的唯一证据。"
			 "两套系统若各跑各的，整个「神迹越多越危险」的设计就只是文案"),
		TotalRogues > 0);

	AddInfo(FString::Printf(TEXT("    ── 5 回合：设施溢出共 %.1f，被点着 %d 人"),
		TotalOverflow, TotalRogues));

	// --- ⭐⭐ 全程理性守恒 ---
	TestTrue(TEXT("★★ 系统 A 接入之后理性仍然守恒"),
		World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)
			< World.GetReasonPool().GetConservationTolerance());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
