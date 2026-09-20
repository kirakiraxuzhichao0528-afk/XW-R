// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MapOccupancy.h"
#include "World/CityYields.h"
#include "World/WorldMap.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 产出系统的测试
 * ============================================================================
 *
 * ⭐ 两条要紧的：
 *   ① **两个市民不能工作同一格** —— 破了会凭空多出产出
 *   ② **自动分配必须是确定的** —— 否则同样的局面每次结果不同，模拟不可复现
 * ============================================================================
 */

namespace XWYieldTest
{
	struct FScene
	{
		FWorldMap Map;
		FEntityRegistry Entities;
		FMapOccupancy Occupancy;
		FCityRegistry Cities;
		FCityFoundingParams Params;
		FCivilizationHandle Civ;

		const FHexGrid& Grid() const { return Map.GetGrid(); }
		int32 At(int32 Col, int32 Row) const
		{
			return Map.GetGrid().ToIndex(FHexOffset(Col, Row));
		}
	};

	static void Build(FScene& Scene)
	{
		Scene.Map.Initialize(30, 20);
		{
			FWorldMapBulkScope Bulk(Scene.Map);
			for (int32 Index = 0; Index < Scene.Map.GetTileCount(); ++Index)
			{
				Scene.Map.SetTerrain(Index, ETerrainType::Grassland);
				Scene.Map.SetElevation(Index, EElevationType::Flat);
			}
		}

		FCivilization C; C.Name = TEXT("甲国");
		Scene.Civ = Scene.Entities.AddCivilization(MoveTemp(C));
	}

	static FCityHandle FoundAt(FScene& Scene, int32 TileIndex, int32 ExtraCitizens = 0)
	{
		for (int32 Index = 0; Index < Scene.Params.RequiredFounders + ExtraCitizens; ++Index)
		{
			FPerson Person;
			Person.Name = FString::Printf(TEXT("人%d"), Index);
			Person.State = EPersonState::OnMap;
			Person.TileIndex = TileIndex;
			const FPersonHandle Handle =
				Scene.Entities.AddPerson(Scene.Civ, MoveTemp(Person));
			Scene.Occupancy.OnPersonMoved(Handle, INDEX_NONE, TileIndex);
		}

		const FCityHandle City = Scene.Cities.FoundCity(TileIndex, Scene.Civ,
			Scene.Entities, Scene.Occupancy, Scene.Map, Scene.Grid(),
			Scene.Params, TEXT("测试城"));

		// 建城只吸收所需人数，多的还在地图上 —— 手动收进城当市民
		if (City.IsSet() && ExtraCitizens > 0)
		{
			// 先拷一份 —— 下面的循环会改动占位索引
			TArray<FPersonHandle> Remaining;
			{
				TConstArrayView<FPersonHandle> View = Scene.Occupancy.GetPeopleAt(TileIndex);
				Remaining.Append(View.GetData(), View.Num());
			}

			for (FPersonHandle Handle : Remaining)
			{
				const FPerson* Person = Scene.Entities.FindPerson(Handle);
				if (Person) { Scene.Occupancy.OnPersonRemoved(Handle, Person->TileIndex); }
				Scene.Cities.AddCitizen(City, Handle, Scene.Entities);
			}
		}

		return City;
	}
}


// ---------------------------------------------------------------------------
// 1. 地块产出表
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTileYieldTest,
	"XW.Yield.TileYields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTileYieldTest::RunTest(const FString& Parameters)
{
	const FYieldTable& Table = FYieldTable::GetPlaceholder();

	auto MakeTile = [](ETerrainType Terrain, EElevationType Elevation, EFeatureType Feature)
	{
		FTile Tile;
		Tile.Terrain = Terrain;
		Tile.Elevation = Elevation;
		Tile.Feature = Feature;
		return Tile;
	};

	// --- 基础：断言**关系**，不断言具体数值 ---
	//
	// ⚠️ 这里原本写死"草原产 2 食物"。后来因为三人建城撑不住而把宜居地形
	//    整体加了一档，这条就红了 —— 但它红得毫无价值：数值本来就是占位的，
	//    真正不该变的是**地形之间的高下关系**。
	//    占位数值会一直调，别再把它们钉进测试里。
	{
		auto Food = [&](ETerrainType Terrain)
		{
			return Table.ComputeTileYields(
				MakeTile(Terrain, EElevationType::Flat, EFeatureType::None))
				.Get(EYieldType::Food);
		};

		TestTrue(TEXT("★ 草原应比平原更养人"),
			Food(ETerrainType::Grassland) > Food(ETerrainType::Plains));
		TestTrue(TEXT("★ 平原应比苔原更养人"),
			Food(ETerrainType::Plains) > Food(ETerrainType::Tundra));
		TestTrue(TEXT("★ 苔原应比沙漠更养人"),
			Food(ETerrainType::Tundra) > Food(ETerrainType::Desert));
		TestEqual(TEXT("雪原不产食物"), Food(ETerrainType::Snow), 0.0f);

		const FYields Grassland = Table.ComputeTileYields(
			MakeTile(ETerrainType::Grassland, EElevationType::Flat, EFeatureType::None));
		TestEqual(TEXT("草原平地不产生产力（生产力来自丘陵与森林）"),
			Grassland.Get(EYieldType::Production), 0.0f);
	}

	// --- ⭐ 地貌是叠加，不是替换 ---
	{
		const FYields Flat = Table.ComputeTileYields(
			MakeTile(ETerrainType::Grassland, EElevationType::Flat, EFeatureType::None));
		const FYields Forest = Table.ComputeTileYields(
			MakeTile(ETerrainType::Grassland, EElevationType::Flat, EFeatureType::Forest));

		TestEqual(TEXT("★ 草原森林应保留草原的食物"),
			Forest.Get(EYieldType::Food), Flat.Get(EYieldType::Food));
		TestTrue(TEXT("★ 并额外获得森林的生产力"),
			Forest.Get(EYieldType::Production) > Flat.Get(EYieldType::Production));
	}

	// --- 起伏也是叠加 ---
	{
		const FYields Hills = Table.ComputeTileYields(
			MakeTile(ETerrainType::Grassland, EElevationType::Hills, EFeatureType::None));
		const FYields HillsForest = Table.ComputeTileYields(
			MakeTile(ETerrainType::Grassland, EElevationType::Hills, EFeatureType::Forest));

		TestEqual(TEXT("丘陵应加 1 生产力"), Hills.Get(EYieldType::Production), 1.0f);
		TestEqual(TEXT("★ 丘陵森林应是两者之和"),
			HillsForest.Get(EYieldType::Production), 2.0f);
	}

	// --- 产出不为负 ---
	{
		for (int32 T = 0; T < (int32)ETerrainType::Num; ++T)
		{
			for (int32 F = 0; F < (int32)EFeatureType::Num; ++F)
			{
				for (int32 E = 0; E < (int32)EElevationType::Num; ++E)
				{
					const FYields Y = Table.ComputeTileYields(
						MakeTile((ETerrainType)T, (EElevationType)E, (EFeatureType)F));
					for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
					{
						if (Y.Values[Index] < 0.0f)
						{
							AddError(TEXT("产出出现负值"));
							return false;
						}
					}
				}
			}
		}
	}

	// --- 相同输入必得相同输出 ---
	{
		const FTile Tile = MakeTile(
			ETerrainType::Plains, EElevationType::Hills, EFeatureType::Forest);
		const FYields A = Table.ComputeTileYields(Tile);
		const FYields B = Table.ComputeTileYields(Tile);
		for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
		{
			TestEqual(TEXT("产出计算应是纯函数"), A.Values[Index], B.Values[Index]);
		}
	}

	// --- 山脉不可工作 ---
	TestFalse(TEXT("山脉不可工作"),
		XWCityYields::IsTileWorkable(
			MakeTile(ETerrainType::Grassland, EElevationType::Mountains, EFeatureType::None)));
	TestFalse(TEXT("水域暂不可工作"),
		XWCityYields::IsTileWorkable(
			MakeTile(ETerrainType::Coast, EElevationType::Flat, EFeatureType::None)));
	TestTrue(TEXT("草原可工作"),
		XWCityYields::IsTileWorkable(
			MakeTile(ETerrainType::Grassland, EElevationType::Flat, EFeatureType::None)));

	return true;
}


// ---------------------------------------------------------------------------
// 2. 城市产出的累加
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCityYieldTest,
	"XW.Yield.CityYields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCityYieldTest::RunTest(const FString& Parameters)
{
	XWYieldTest::FScene Scene;
	XWYieldTest::Build(Scene);

	const int32 Center = Scene.At(10, 10);
	const FCityHandle City = XWYieldTest::FoundAt(Scene, Center);
	const FYieldTable& Table = FYieldTable::GetPlaceholder();

	// --- 无人工作时只有城市中心的产出 ---
	const FYields BaseYields =
		XWCityYields::ComputeCityYields(City, Scene.Cities, Scene.Map, Table,
			FCityGrowthParams());

	TestTrue(TEXT("城市中心应有食物产出"), BaseYields.Get(EYieldType::Food) > 0.0f);
	TestTrue(TEXT("★ 城市中心应有保底生产力（否则雪原上的城什么都造不了）"),
		BaseYields.Get(EYieldType::Production) > 0.0f);

	// --- 派一个市民出去工作，产出应增加 ---
	const FCity* CityData = Scene.Cities.Find(City);
	const FPersonHandle Worker = CityData->Citizens[0];
	const int32 WorkTile = Scene.At(11, 10);

	Scene.Cities.ClaimTile(City, WorkTile);
	TestTrue(TEXT("派工应成功"),
		XWCityYields::AssignCitizenToTile(City, Worker, WorkTile,
			Scene.Cities, Scene.Map, Scene.Grid(), Scene.Params));

	const FYields WithWorker =
		XWCityYields::ComputeCityYields(City, Scene.Cities, Scene.Map, Table,
			FCityGrowthParams());

	const FYields TileYields = Table.ComputeTileYields(Scene.Map.GetTile(WorkTile));
	TestEqual(TEXT("★ 城市产出应精确等于中心 + 该地块"),
		WithWorker.Get(EYieldType::Food),
		BaseYields.Get(EYieldType::Food) + TileYields.Get(EYieldType::Food));

	// --- ⭐ 两个市民不能工作同一格 ---
	{
		const FPersonHandle Second = CityData->Citizens[1];
		TestFalse(TEXT("★ 两个市民不能工作同一格"),
			XWCityYields::AssignCitizenToTile(City, Second, WorkTile,
				Scene.Cities, Scene.Map, Scene.Grid(), Scene.Params));

		const FYields Unchanged =
			XWCityYields::ComputeCityYields(City, Scene.Cities, Scene.Map, Table,
			FCityGrowthParams());
		TestEqual(TEXT("失败的派工不应改变产出"),
			Unchanged.Get(EYieldType::Food), WithWorker.Get(EYieldType::Food));
	}

	// --- 派工的各种拒绝条件 ---
	{
		const FPersonHandle Second = CityData->Citizens[1];

		TestFalse(TEXT("不能工作城市中心"),
			XWCityYields::AssignCitizenToTile(City, Second, Center,
				Scene.Cities, Scene.Map, Scene.Grid(), Scene.Params));

		// 工作范围之外
		const int32 FarTile = Scene.At(20, 10);
		TestFalse(TEXT("不能工作范围外的格"),
			XWCityYields::AssignCitizenToTile(City, Second, FarTile,
				Scene.Cities, Scene.Map, Scene.Grid(), Scene.Params));

		// 山脉
		const int32 MountainTile = Scene.At(9, 10);
		{
			FWorldMapBulkScope Bulk(Scene.Map);
			Scene.Map.SetElevation(MountainTile, EElevationType::Mountains);
		}
		TestFalse(TEXT("不能工作山脉"),
			XWCityYields::AssignCitizenToTile(City, Second, MountainTile,
				Scene.Cities, Scene.Map, Scene.Grid(), Scene.Params));
	}

	// --- 取消派工 ---
	XWCityYields::UnassignCitizen(City, Worker, Scene.Cities);
	const FYields AfterUnassign =
		XWCityYields::ComputeCityYields(City, Scene.Cities, Scene.Map, Table,
			FCityGrowthParams());
	TestEqual(TEXT("取消派工后应回到基础产出"),
		AfterUnassign.Get(EYieldType::Food), BaseYields.Get(EYieldType::Food));

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐ 自动分配：确定性与不重叠
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAutoAssignTest,
	"XW.Yield.AutoAssign",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAutoAssignTest::RunTest(const FString& Parameters)
{
	const FYieldTable& Table = FYieldTable::GetPlaceholder();

	auto RunScenario = [&Table](TArray<int32>& OutAssignments)
	{
		XWYieldTest::FScene Scene;
		XWYieldTest::Build(Scene);

		// 造点地形差异，让评分有高低之分
		{
			FWorldMapBulkScope Bulk(Scene.Map);
			for (int32 Col = 8; Col <= 13; ++Col)
			{
				Scene.Map.SetTerrain(Scene.At(Col, 9), ETerrainType::Plains);
				Scene.Map.SetElevation(Scene.At(Col, 11), EElevationType::Hills);
				Scene.Map.SetFeature(Scene.At(Col, 12), EFeatureType::Forest);
			}
		}

		const int32 Center = Scene.At(10, 10);
		const FCityHandle City = XWYieldTest::FoundAt(Scene, Center, /*ExtraCitizens*/ 5);

		// 把整个工作范围划给这座城
		TArray<int32> Workable;
		Scene.Cities.GetWorkableTiles(City, Scene.Grid(), Scene.Params, Workable);
		for (int32 TileIndex : Workable)
		{
			Scene.Cities.ClaimTile(City, TileIndex);
		}

		XWCityYields::AutoAssignCitizens(City, Scene.Cities, Scene.Entities, Scene.Map,
			Scene.Grid(), Scene.Params, Table, FCityGrowthParams());

		const FCity* CityData = Scene.Cities.Find(City);
		OutAssignments.Reset();
		for (FPersonHandle Citizen : CityData->Citizens)
		{
			const int32* Tile = CityData->WorkAssignments.Find(Citizen);
			OutAssignments.Add(Tile ? *Tile : INDEX_NONE);
		}
	};

	// --- ★ 确定性：跑两遍必须完全一样 ---
	TArray<int32> A, B;
	RunScenario(A);
	RunScenario(B);

	TestTrue(TEXT("应分配出结果"), A.Num() > 0);
	if (A != B)
	{
		AddError(TEXT("★ 自动分配不确定 —— 同样的局面两次结果不同，模拟将不可复现"));
		return false;
	}

	// --- ★ 不重叠 ---
	{
		TSet<int32> Used;
		for (int32 TileIndex : A)
		{
			if (TileIndex == INDEX_NONE)
			{
				continue;
			}
			bool bAlready = false;
			Used.Add(TileIndex, &bAlready);
			if (bAlready)
			{
				AddError(TEXT("★ 自动分配把两个市民派到了同一格"));
				return false;
			}
		}
		TestTrue(TEXT("应有市民被派出去"), Used.Num() > 0);
	}

	// --- 自动分配应当挑好格子 ---
	{
		XWYieldTest::FScene Scene;
		XWYieldTest::Build(Scene);

		// 只有一格是好地（平原丘陵），其余都是雪原
		{
			FWorldMapBulkScope Bulk(Scene.Map);
			for (int32 Index = 0; Index < Scene.Map.GetTileCount(); ++Index)
			{
				Scene.Map.SetTerrain(Index, ETerrainType::Snow);
			}
			Scene.Map.SetTerrain(Scene.At(10, 10), ETerrainType::Grassland);
			Scene.Map.SetTerrain(Scene.At(11, 10), ETerrainType::Grassland);
		}

		const int32 Center = Scene.At(10, 10);
		const FCityHandle City = XWYieldTest::FoundAt(Scene, Center);

		TArray<int32> Workable;
		Scene.Cities.GetWorkableTiles(City, Scene.Grid(), Scene.Params, Workable);
		for (int32 TileIndex : Workable)
		{
			Scene.Cities.ClaimTile(City, TileIndex);
		}

		XWCityYields::AutoAssignCitizens(City, Scene.Cities, Scene.Entities, Scene.Map,
			Scene.Grid(), Scene.Params, Table, FCityGrowthParams());

		const FCity* CityData = Scene.Cities.Find(City);
		bool bPickedGoodTile = false;
		for (const TPair<FPersonHandle, int32>& Assignment : CityData->WorkAssignments)
		{
			if (Assignment.Value == Scene.At(11, 10))
			{
				bPickedGoodTile = true;
			}
		}
		TestTrue(TEXT("★ 自动分配应优先挑产出高的格"), bPickedGoodTile);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
