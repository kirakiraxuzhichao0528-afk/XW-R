// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/AppeasementTypes.h"
#include "World/DivinityLeak.h"
#include "World/DivinitySuppression.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 安抚物
 * ============================================================================
 *
 * ⭐⭐ 2026-08-31 修订后最要紧的一条：**恢复不需要任何外力**。
 *
 *   恢复条件只有「当前理性 >= 体内神性」一条 ——
 *   外泄本来就是因为理性不足，理性够了失控自然停止。
 *
 *   早先要求"必须被安抚物压制"会造出**死锁**：
 *   压制若阻止外泄，体内神性永不下降，永远达不到恢复条件。
 *
 * ⭐ 那为什么不会"刚失控泄一下就好了"：
 *   因为失控期间会**持续烧掉理性**，烧的量挂在体内剩余神性上。
 *   神性多时烧得比恢复得快；泄空后燃烧停止，人一定能缓过来。
 *
 * ⭐ 安抚物做的是三件事，都只是**加速**：
 *   吸掉一部分外泄 / 加快理性恢复 / 抬高理性上限。
 * ============================================================================
 */

namespace XWSuppressTest
{
	/** 造一个有城的世界，返回城市句柄 */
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
		if (Civs.Num() == 0)
		{
			return FCityHandle();
		}

		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
		if (!Civ || Civ->People.Num() < 3)
		{
			return FCityHandle();
		}

		// ⚠️ 建城要**三个人站在同一格** —— 初始化只是把人撒开，
		//    不先聚拢的话 FoundCityAt 一定失败，测试会静默地整个跳过。
		const FPerson* First = World.GetEntities().FindPerson(Civ->People[0]);
		const int32 Site = First->TileIndex;

		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(Civ->People[Index], Site);
		}

		return World.FoundCityAt(Site, Civs[0], TEXT("测试城"));
	}

	/** 把某人变成体内带 Divinity 点神性的失控者，账目摆平 */
	static void MakeRogue(FXWWorld& World, FPersonHandle Handle,
		float Capacity, float Divinity)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person)
		{
			return;
		}

		// 先把他原有的占用还回去，再按测试要的数重新取，免得守恒被破坏
		World.GetReasonPool().Deposit(Person->GetTotalReasonHeld());

		Person->ReasonCapacity = Capacity;
		Person->ReasonRecoveryRate = 1.0f;
		Person->CurrentReason = 0.0f;
		Person->BoundReason = Divinity;
		World.GetReasonPool().Withdraw(Divinity);

		XWDivinity::InitStrain(*Person, World.StrainParams);
		XWDivinity::GoRogue(*Person);
	}

	/** 给某人一件随身安抚物，并从犹格池里扣掉它凝固的理性 */
	static void GiveCarried(FXWWorld& World, FPersonHandle Handle,
		const FItemInstance& Item)
	{
		if (FPerson* Person = World.GetEntities().FindPerson(Handle))
		{
			FItemInstance Copy = Item;
			Copy.StoredReason = World.GetReasonPool().Withdraw(Item.StoredReason);
			XWItems::PlaceInstance(World, MoveTemp(Copy),
				FItemLocation::OnPerson(Handle));
		}
	}

	/** 清空城市库存，并把那些理性还给犹格（做对照组时用） */
	static void ClearCityStock(FXWWorld& World, FCityHandle City)
	{
		if (FCity* Mutable = World.GetCities().Find(City))
		{
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, City, Stock);
			for (FItemHandle Each : Stock) { XWItems::Destroy(World, Each); }
		}
	}
}


// ---------------------------------------------------------------------------
// 1. 安抚物的分配
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAppeasementAllocationTest,
	"XW.Divinity.AppeasementAllocation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAppeasementAllocationTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWSuppressTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		// ⚠️ 用 AddError 而不是 AddWarning：这是"测试没跑起来"，
		//    不是"这局没赶上"。AddWarning 会让它静默通过，我们已经栽过一次。
		AddError(TEXT("建不了城 —— 测试无法进行"));
		return false;
	}

	const FCity* CityData = World.GetCities().Find(City);
	if (!CityData || CityData->Citizens.Num() < 3)
	{
		AddError(TEXT("市民不足 3 人，测试无法进行"));
		return false;
	}

	const int32 CenterTile = CityData->CenterTile;
	TArray<FPersonHandle> Citizens = CityData->Citizens;

	// 三个市民都失控，体内神性各不相同
	XWSuppressTest::MakeRogue(World, Citizens[0], 20.0f, 4.0f);
	XWSuppressTest::MakeRogue(World, Citizens[1], 20.0f, 12.0f);   // 最危险
	XWSuppressTest::MakeRogue(World, Citizens[2], 20.0f, 8.0f);

	// 城市库存精确摆成 2 件
	XWSuppressTest::ClearCityStock(World, City);
	{
		FCity* Mutable = World.GetCities().Find(City);
		for (int32 Index = 0; Index < 2; ++Index)
		{
			FItemInstance Copy = XWAppeasement::MakeAbsorber(1.5f);
			Copy.StoredReason = World.GetReasonPool().Withdraw(Copy.StoredReason);
			XWItems::PlaceInstance(World, MoveTemp(Copy),
				FItemLocation::InCity(City));
		}
	}

	TMap<FPersonHandle, FAppeasementEffect> Effects;
	FSuppressionReport Report;
	XWSuppression::ResolveAppeasement(World,
		Effects, Report);

	TestEqual(TEXT("应识别出 3 个失控者"), Report.RogueCount, 3);
	TestEqual(TEXT("库存 2 件应发出 2 件"), Report.AppeasedCount, 2);
	TestEqual(TEXT("★ 应报告 1 个在领土内却没分到"), Report.UnappeasedInTerritory, 1);

	// --- ⭐ 优先给最危险的 ---
	TestTrue(TEXT("★ 体内神性 12 的应优先拿到"), Effects.Contains(Citizens[1]));
	TestTrue(TEXT("★ 体内神性 8 的其次"), Effects.Contains(Citizens[2]));
	TestFalse(TEXT("★ 体内神性 4 的（最不危险）没分到"), Effects.Contains(Citizens[0]));

	AddInfo(TEXT("    库存 2 件：发给了体内神性 12 与 8 的，跳过了 4 的"));

	// --- ⭐⭐ 随身携带的无条件生效，且能带出城 ---
	{
		XWSuppressTest::GiveCarried(World, Citizens[0],
			XWAppeasement::MakeExpander(5.0f));

		XWSuppression::ResolveAppeasement(World,
			Effects, Report);

		const FAppeasementEffect* Carried = Effects.Find(Citizens[0]);
		TestTrue(TEXT("★ 随身携带的应当生效"), Carried != nullptr);
		if (Carried)
		{
			TestEqual(TEXT("★ 且是 +理性上限 那一种"),
				Carried->ReasonCapacityBonus, 5.0f);
		}

		// 找一块无主之地
		TArray<int32> Spiral;
		World.GetGrid().GetSpiral(CenterTile, 6, Spiral);

		int32 Wilderness = INDEX_NONE;
		for (int32 TileIndex : Spiral)
		{
			if (!World.GetMap().GetTile(TileIndex).IsWater()
				&& !World.GetCities().GetTileOwner(TileIndex).IsSet())
			{
				Wilderness = TileIndex;
				break;
			}
		}

		if (Wilderness != INDEX_NONE)
		{
			World.GetCities().RemoveCitizen(City, Citizens[0]);
			World.PlacePersonAt(Citizens[0], Wilderness);

			XWSuppression::ResolveAppeasement(World,
				Effects, Report);

			const FAppeasementEffect* Outside = Effects.Find(Citizens[0]);
			TestTrue(TEXT("★★ 带着安抚物离开城区，它照样生效"), Outside != nullptr);
			if (Outside)
			{
				TestEqual(TEXT("★★ 效果不打折"), Outside->ReasonCapacityBonus, 5.0f);
			}

			AddInfo(TEXT("    挪到无主之地后，随身的安抚物仍然生效"));
		}
		else
		{
			AddError(TEXT("附近找不到无主之地，「带出城」这一段没测到"));
		}
	}

	// --- ⭐⭐ 安抚物里凝固的理性必须被守恒审计算进去 ---
	TestTrue(TEXT("★★ 有安抚物存在时理性仍然守恒（含凝固在物品里的那部分）"),
		World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)
			< World.GetReasonPool().GetConservationTolerance());

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 失控可逆，且不需要安抚物
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAppeasementRecoveryTest,
	"XW.Divinity.AppeasementRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAppeasementRecoveryTest::RunTest(const FString& Parameters)
{
	// --- ⭐⭐ 城外、身无长物的失控者也能自己爬出来 ---
	{
		FXWWorld World;
		const FCityHandle City = XWSuppressTest::BuildWorldWithCity(World);
		if (!City.IsSet())
		{
			AddError(TEXT("建不了城 —— 测试无法进行"));
			return false;
		}

		// 找一个城外的人
		TArray<FPersonHandle> AllPeople;
		World.GetEntities().GetAllPeople(AllPeople);

		FPersonHandle Exile;
		for (FPersonHandle Handle : AllPeople)
		{
			const FPerson* P = World.GetEntities().FindPerson(Handle);
			if (P && P->IsOnMap()
				&& !World.GetCities().GetTileOwner(P->TileIndex).IsSet())
			{
				Exile = Handle;
				break;
			}
		}

		if (!Exile.IsSet())
		{
			AddError(TEXT("找不到城外的人 —— 测试无法进行"));
			return false;
		}

		XWSuppressTest::MakeRogue(World, Exile, 20.0f, 12.0f);

		int32 Turns = 0;
		float TotalBurned = 0.0f;
		for (int32 Turn = 0; Turn < 100; ++Turn)
		{
			World.AdvanceTurn();
			++Turns;
			TotalBurned += World.GetLastLeakReport().TotalReasonBurned;

			const FPerson* P = World.GetEntities().FindPerson(Exile);
			if (!P || !P->bRogue)
			{
				break;
			}
		}

		const FPerson* Person = World.GetEntities().FindPerson(Exile);
		if (!Person)
		{
			AddError(TEXT("流放者不见了"));
			return false;
		}

		AddInfo(FString::Printf(
			TEXT("    城外无安抚物：%d 回合，失控中=%d，残余神性 %.2f，烧掉理性 %.1f"),
			Turns, Person->bRogue ? 1 : 0,
			Person->GetHeldDivinity(), TotalBurned));

		TestFalse(TEXT("★★ 城外的失控者最终也必须能自己缓过来 —— 不允许永久空壳"),
			Person->bRogue);
		TestTrue(TEXT("★★ 但不能一两回合就好 —— 理性燃烧必须拖住他"), Turns >= 3);
		TestTrue(TEXT("★ 期间确实烧掉了理性"), TotalBurned > 0.0f);

		TestTrue(TEXT("★★ 全程理性守恒"),
			World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)
				< World.GetReasonPool().GetConservationTolerance());
	}

	// --- ⭐ 安抚物只是加速 ---
	{
		auto RunCase = [](bool bWithItem)
		{
			FXWWorld World;
			const FCityHandle City = XWSuppressTest::BuildWorldWithCity(World);
			if (!City.IsSet())
			{
				return -1;
			}

			const FCity* CityData = World.GetCities().Find(City);
			const FPersonHandle Patient = CityData->Citizens[0];
			XWSuppressTest::MakeRogue(World, Patient, 20.0f, 12.0f);

			// 城市自带的安抚物会污染对照，清掉
			XWSuppressTest::ClearCityStock(World, City);

			if (bWithItem)
			{
				XWSuppressTest::GiveCarried(World, Patient,
					XWAppeasement::MakeRestorative(3.0f));
			}

			for (int32 Turn = 0; Turn < 200; ++Turn)
			{
				World.AdvanceTurn();
				const FPerson* P = World.GetEntities().FindPerson(Patient);
				if (!P || !P->bRogue)
				{
					return Turn + 1;
				}
			}
			return 200;
		};

		const int32 Without = RunCase(false);
		const int32 With = RunCase(true);

		if (Without <= 0 || With <= 0)
		{
			AddError(TEXT("对照组建不了城 —— 没测到"));
			return false;
		}

		AddInfo(FString::Printf(
			TEXT("    恢复用时：无安抚物 %d 回合，带 +恢复速度 的 %d 回合"),
			Without, With));

		TestTrue(TEXT("★★ 带 +恢复速度 的安抚物应当更快（或至少不更慢）"),
			With <= Without);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
