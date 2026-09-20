// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MapOccupancy.h"
#include "World/WorldMap.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 城市与建城的测试
 * ============================================================================
 *
 * ⭐ 最要紧的两条：
 *   ① **建城不消耗任何人** —— 三个建城者变成三个市民，一个都不能少
 *   ② **一格只能属于一座城** —— 破了会出现两座城在同一格上重复收产出，
 *      而那种 bug 只表现为"数值不太对"，极难定位
 * ============================================================================
 */

namespace XWCityTest
{
	struct FScene
	{
		FWorldMap Map;
		FEntityRegistry Entities;
		FMapOccupancy Occupancy;
		FCityRegistry Cities;
		FCityFoundingParams Params;

		FCivilizationHandle CivA;
		FCivilizationHandle CivB;

		const FHexGrid& Grid() const { return Map.GetGrid(); }
		int32 At(int32 Col, int32 Row) const
		{
			return Map.GetGrid().ToIndex(FHexOffset(Col, Row));
		}
	};

	static void Build(FScene& Scene, int32 Width = 30, int32 Height = 20)
	{
		Scene.Map.Initialize(Width, Height);
		{
			FWorldMapBulkScope Bulk(Scene.Map);
			for (int32 Index = 0; Index < Scene.Map.GetTileCount(); ++Index)
			{
				Scene.Map.SetTerrain(Index, ETerrainType::Grassland);
				Scene.Map.SetElevation(Index, EElevationType::Flat);
			}
		}

		FCivilization A; A.Name = TEXT("甲国");
		Scene.CivA = Scene.Entities.AddCivilization(MoveTemp(A));

		FCivilization B; B.Name = TEXT("乙国");
		Scene.CivB = Scene.Entities.AddCivilization(MoveTemp(B));
	}

	/** 在某格放 N 个属于指定文明的人 */
	static TArray<FPersonHandle> PlaceGroup(FScene& Scene, FCivilizationHandle Civ,
		int32 TileIndex, int32 Count)
	{
		TArray<FPersonHandle> Handles;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FPerson Person;
			Person.Name = FString::Printf(TEXT("人%d"), Index);
			Person.State = EPersonState::OnMap;
			Person.TileIndex = TileIndex;

			const FPersonHandle Handle = Scene.Entities.AddPerson(Civ, MoveTemp(Person));
			Scene.Occupancy.OnPersonMoved(Handle, INDEX_NONE, TileIndex);
			Handles.Add(Handle);
		}
		return Handles;
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 建城不消耗任何人
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCityFoundingTest,
	"XW.City.Founding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCityFoundingTest::RunTest(const FString& Parameters)
{
	XWCityTest::FScene Scene;
	XWCityTest::Build(Scene);

	const int32 Site = Scene.At(10, 10);

	// --- 人不够时不能建 ---
	{
		TArray<FPersonHandle> Two = XWCityTest::PlaceGroup(Scene, Scene.CivA, Site, 2);
		TestFalse(TEXT("只有 2 人时不应能建城"),
			Scene.Cities.CanFoundCityAt(Site, Scene.CivA, Scene.Entities,
				Scene.Occupancy, Scene.Map, Scene.Grid(), Scene.Params));

		const FCityHandle Failed = Scene.Cities.FoundCity(Site, Scene.CivA,
			Scene.Entities, Scene.Occupancy, Scene.Map, Scene.Grid(),
			Scene.Params, TEXT("不该存在"));
		TestFalse(TEXT("人不够时建城应失败"), Failed.IsSet());

		// 失败不该动到任何人
		for (FPersonHandle Handle : Two)
		{
			const FPerson* Person = Scene.Entities.FindPerson(Handle);
			TestTrue(TEXT("建城失败后人应仍在地图上"), Person && Person->IsOnMap());
		}
	}

	// --- 补到 3 人就能建 ---
	const int32 PeopleBefore = Scene.Entities.GetPersonCount();
	XWCityTest::PlaceGroup(Scene, Scene.CivA, Site, 1);

	TestTrue(TEXT("凑够 3 人后应能建城"),
		Scene.Cities.CanFoundCityAt(Site, Scene.CivA, Scene.Entities,
			Scene.Occupancy, Scene.Map, Scene.Grid(), Scene.Params));

	const FCityHandle City = Scene.Cities.FoundCity(Site, Scene.CivA,
		Scene.Entities, Scene.Occupancy, Scene.Map, Scene.Grid(),
		Scene.Params, TEXT("第一城"));

	TestTrue(TEXT("建城应成功"), City.IsSet());

	// --- ★★ 一个人都不能少 ---
	TestEqual(TEXT("★★ 建城不应消耗任何人"),
		Scene.Entities.GetPersonCount(), PeopleBefore + 1);

	const FCity* CityData = Scene.Cities.Find(City);
	TestEqual(TEXT("★ 新城人口应为 3"), CityData->GetPopulation(), 3);

	// 三人都应转为在城里、离开地图、且从占位索引里消失
	for (FPersonHandle Handle : CityData->Citizens)
	{
		const FPerson* Person = Scene.Entities.FindPerson(Handle);
		if (!Person)
		{
			AddError(TEXT("市民句柄失效了"));
			return false;
		}
		TestFalse(TEXT("市民不应还在地图上"), Person->IsOnMap());
		TestEqual(TEXT("市民状态应为在城里"),
			(int32)Person->State, (int32)EPersonState::InCity);
		TestTrue(TEXT("城市应能反查到市民所属"),
			Scene.Cities.GetCityOf(Handle) == City);
	}

	TestEqual(TEXT("建城点的占位索引应已清空"),
		Scene.Occupancy.GetPeopleAt(Site).Num(), 0);

	// --- ⭐ 新城必须有增长空间 ---
	// 三人建城但基础住房只有 2，新城一出生就超上限、永远长不了。
	// 症状只是"人口不涨"，很难一眼看出是住房卡住的，所以写成不变量。
	TestTrue(TEXT("★ 新城的住房必须大于建城人口，否则一出生就停滞"),
		CityData->Housing > static_cast<float>(CityData->GetPopulation()));
	TestTrue(TEXT("★ 基础住房参数本身就该大于所需建城人数"),
		Scene.Params.BaseHousing > static_cast<float>(Scene.Params.RequiredFounders));

	// --- 城市中心与初始领土 ---
	TestEqual(TEXT("城市中心应为建城点"), CityData->CenterTile, Site);
	TestTrue(TEXT("城市应拥有中心格"),
		Scene.Cities.GetTileOwner(Site) == City);
	TestTrue(TEXT("初始领土应含相邻一圈"), CityData->OwnedTiles.Num() > 1);

	// --- 工作范围恰为 37 格 ---
	{
		TArray<int32> Workable;
		Scene.Cities.GetWorkableTiles(City, Scene.Grid(), Scene.Params, Workable);
		TestEqual(TEXT("3 环工作范围应为 37 格"), Workable.Num(), 37);
		TestTrue(TEXT("工作范围应含中心"), Workable.Contains(Site));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 建城点的合法性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCitySiteTest,
	"XW.City.Site",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCitySiteTest::RunTest(const FString& Parameters)
{
	XWCityTest::FScene Scene;
	XWCityTest::Build(Scene);

	// --- 地形限制 ---
	{
		const int32 WaterTile = Scene.At(5, 5);
		const int32 MountainTile = Scene.At(6, 5);
		const int32 LakeTile = Scene.At(7, 5);
		{
			FWorldMapBulkScope Bulk(Scene.Map);
			Scene.Map.SetTerrain(WaterTile, ETerrainType::Ocean);
			Scene.Map.SetElevation(MountainTile, EElevationType::Mountains);
			Scene.Map.SetTerrain(LakeTile, ETerrainType::Lake);
		}

		TestFalse(TEXT("水上不能建城"),
			Scene.Cities.IsValidCitySite(WaterTile, Scene.Map, Scene.Grid(), Scene.Params));
		TestFalse(TEXT("山上不能建城"),
			Scene.Cities.IsValidCitySite(MountainTile, Scene.Map, Scene.Grid(), Scene.Params));
		TestFalse(TEXT("湖上不能建城"),
			Scene.Cities.IsValidCitySite(LakeTile, Scene.Map, Scene.Grid(), Scene.Params));
		TestTrue(TEXT("草原平地可以建城"),
			Scene.Cities.IsValidCitySite(Scene.At(10, 10),
				Scene.Map, Scene.Grid(), Scene.Params));
	}

	// --- 城市间最小间距 ---
	{
		const int32 First = Scene.At(10, 10);
		XWCityTest::PlaceGroup(Scene, Scene.CivA, First, 3);
		Scene.Cities.FoundCity(First, Scene.CivA, Scene.Entities, Scene.Occupancy,
			Scene.Map, Scene.Grid(), Scene.Params, TEXT("甲城"));

		// 紧挨着建第二座
		const int32 TooClose = Scene.At(11, 10);
		TestFalse(TEXT("离已有城市太近不能建"),
			Scene.Cities.IsValidCitySite(TooClose, Scene.Map, Scene.Grid(), Scene.Params));

		// 够远的地方可以
		const int32 FarEnough = Scene.At(20, 10);
		TestTrue(TEXT("离得够远就可以建"),
			Scene.Cities.IsValidCitySite(FarEnough, Scene.Map, Scene.Grid(), Scene.Params));

		// 间距是按**距离**算的，各个方向都要生效
		TArray<int32> Ring;
		Scene.Grid().GetRing(First, Scene.Params.MinDistanceBetweenCities - 1, Ring);
		for (int32 TileIndex : Ring)
		{
			if (Scene.Cities.IsValidCitySite(TileIndex, Scene.Map, Scene.Grid(), Scene.Params))
			{
				AddError(TEXT("最小间距之内的格子不应能建城"));
				return false;
			}
		}
	}

	// --- 只有同文明的人算数 ---
	{
		const int32 Site = Scene.At(24, 15);
		XWCityTest::PlaceGroup(Scene, Scene.CivA, Site, 2);
		XWCityTest::PlaceGroup(Scene, Scene.CivB, Site, 2);

		TestFalse(TEXT("★ 两国各 2 人凑不出建城的 3 人"),
			Scene.Cities.CanFoundCityAt(Site, Scene.CivA, Scene.Entities,
				Scene.Occupancy, Scene.Map, Scene.Grid(), Scene.Params));
		TestFalse(TEXT("对另一国也一样"),
			Scene.Cities.CanFoundCityAt(Site, Scene.CivB, Scene.Entities,
				Scene.Occupancy, Scene.Map, Scene.Grid(), Scene.Params));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐ 一格只能属于一座城
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCityTileOwnershipTest,
	"XW.City.TileOwnership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCityTileOwnershipTest::RunTest(const FString& Parameters)
{
	XWCityTest::FScene Scene;
	XWCityTest::Build(Scene);

	// 两座相距刚好够的城
	const int32 SiteA = Scene.At(10, 10);
	const int32 SiteB = Scene.At(14, 10);

	XWCityTest::PlaceGroup(Scene, Scene.CivA, SiteA, 3);
	const FCityHandle CityA = Scene.Cities.FoundCity(SiteA, Scene.CivA,
		Scene.Entities, Scene.Occupancy, Scene.Map, Scene.Grid(),
		Scene.Params, TEXT("甲城"));

	XWCityTest::PlaceGroup(Scene, Scene.CivB, SiteB, 3);
	const FCityHandle CityB = Scene.Cities.FoundCity(SiteB, Scene.CivB,
		Scene.Entities, Scene.Occupancy, Scene.Map, Scene.Grid(),
		Scene.Params, TEXT("乙城"));

	TestTrue(TEXT("两座城都应建成"), CityA.IsSet() && CityB.IsSet());

	// --- 全图扫一遍：没有任何一格被两座城同时拥有 ---
	{
		TSet<int32> Seen;
		TArray<FCityHandle> All;
		Scene.Cities.GetAllCities(All);

		for (FCityHandle Handle : All)
		{
			const FCity* City = Scene.Cities.Find(Handle);
			for (int32 TileIndex : City->OwnedTiles)
			{
				bool bAlready = false;
				Seen.Add(TileIndex, &bAlready);
				if (bAlready)
				{
					AddError(FString::Printf(
						TEXT("★ 第 %d 格被两座城同时拥有"), TileIndex));
					return false;
				}

				// 反查表也必须指向同一座城
				if (Scene.Cities.GetTileOwner(TileIndex) != Handle)
				{
					AddError(FString::Printf(
						TEXT("第 %d 格的正查与反查不一致"), TileIndex));
					return false;
				}
			}
		}
	}

	// --- 抢别人的格应失败 ---
	{
		const FCity* A = Scene.Cities.Find(CityA);
		const int32 OwnedByA = A->OwnedTiles[0];
		TestFalse(TEXT("★ 不能抢已属于别城的格"),
			Scene.Cities.ClaimTile(CityB, OwnedByA));
		TestTrue(TEXT("归属不应改变"),
			Scene.Cities.GetTileOwner(OwnedByA) == CityA);
	}

	// --- 摧毁城市应释放它的地块 ---
	{
		const FCity* B = Scene.Cities.Find(CityB);
		TArray<int32> WasOwned = B->OwnedTiles;

		Scene.Cities.DestroyCity(CityB);

		for (int32 TileIndex : WasOwned)
		{
			if (Scene.Cities.GetTileOwner(TileIndex).IsSet())
			{
				AddError(TEXT("城市被摧毁后地块仍显示有主"));
				return false;
			}
		}

		TestFalse(TEXT("摧毁后句柄应失效"), Scene.Cities.Find(CityB) != nullptr);

		// 原市民不该跟着消失 —— 他们的去向是玩法决策
		TestTrue(TEXT("市民实体不应随城市销毁"),
			Scene.Entities.GetPersonCount() > 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. 市民归属的一致性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCityCitizenTest,
	"XW.City.Citizen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCityCitizenTest::RunTest(const FString& Parameters)
{
	XWCityTest::FScene Scene;
	XWCityTest::Build(Scene);

	const int32 SiteA = Scene.At(8, 8);
	const int32 SiteB = Scene.At(18, 8);

	XWCityTest::PlaceGroup(Scene, Scene.CivA, SiteA, 3);
	const FCityHandle CityA = Scene.Cities.FoundCity(SiteA, Scene.CivA,
		Scene.Entities, Scene.Occupancy, Scene.Map, Scene.Grid(),
		Scene.Params, TEXT("甲城"));

	XWCityTest::PlaceGroup(Scene, Scene.CivA, SiteB, 3);
	const FCityHandle CityB = Scene.Cities.FoundCity(SiteB, Scene.CivA,
		Scene.Entities, Scene.Occupancy, Scene.Map, Scene.Grid(),
		Scene.Params, TEXT("乙城"));

	const FCity* A = Scene.Cities.Find(CityA);
	const FPersonHandle Mover = A->Citizens[0];

	// --- 一个人只能属于一座城 ---
	TestTrue(TEXT("迁入应成功"),
		Scene.Cities.AddCitizen(CityB, Mover, Scene.Entities));

	TestTrue(TEXT("反查应指向新城"), Scene.Cities.GetCityOf(Mover) == CityB);
	TestFalse(TEXT("★ 原城不应还留着他"),
		Scene.Cities.Find(CityA)->Citizens.Contains(Mover));
	TestTrue(TEXT("新城应有他"),
		Scene.Cities.Find(CityB)->Citizens.Contains(Mover));

	TestEqual(TEXT("原城人口应减 1"), Scene.Cities.Find(CityA)->GetPopulation(), 2);
	TestEqual(TEXT("新城人口应加 1"), Scene.Cities.Find(CityB)->GetPopulation(), 4);

	// --- 离开城市 ---
	Scene.Cities.RemoveCitizen(CityB, Mover);
	TestFalse(TEXT("离开后反查应为空"), Scene.Cities.GetCityOf(Mover).IsSet());
	TestEqual(TEXT("人口应减 1"), Scene.Cities.Find(CityB)->GetPopulation(), 3);

	// 人本身还活着 —— 只是不在任何城里了（比如被派出去当单位）
	TestTrue(TEXT("人不应消失"), Scene.Entities.FindPerson(Mover) != nullptr);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
