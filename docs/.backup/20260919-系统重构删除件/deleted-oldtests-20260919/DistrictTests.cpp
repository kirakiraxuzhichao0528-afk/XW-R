// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 区域的放置规则
 * ============================================================================
 *
 * ⭐⭐ 最要紧的两条：
 *
 *   1. **一格只能有一个区域**。这是去堆叠的全部含义 ——
 *      破了它，城市规划的空间取舍就整个消失了。
 *
 *   2. **失败要报出具体原因**。「不能建」和「不能建，因为这一格不临河」
 *      对玩家是完全不同的两句话。M2.1 的建城已经吃过一次这个亏
 *      （建不了城时分不清是"地不行"还是"人不够"）。
 * ============================================================================
 */

namespace XWDistrictTest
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

		return World.FoundCityAt(Site, Civs[0], TEXT("测试城"));
	}

	/** 在城市领土里找一块能放这种区域的地 */
	static int32 FindPlaceableTile(const FXWWorld& World, FCityHandle City,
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

	/** 把城市人口撑到能放下 Count 个区域 */
	static void RaiseDistrictLimit(FXWWorld& World, FCityHandle City, int32 Count)
	{
		FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return; }

		// ⚠️ 直接塞人而不是等它自然增长 —— 自然增长要几十回合，
		//    而这里测的是**放置规则**，不是增长曲线。
		const int32 Needed = Count * World.DistrictParams.PopulationPerDistrict;

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		while (CityData->GetPopulation() < Needed)
		{
			FPerson Person;
			Person.Name = TEXT("填充市民");
			Person.ReasonCapacity = 10.0f;
			Person.ReasonRecoveryRate = 1.0f;
			Person.CurrentReason = 0.0f;
			Person.State = EPersonState::InCity;

			const FPersonHandle Handle =
				World.GetEntities().AddPerson(CityData->Civilization, MoveTemp(Person));
			if (!Handle.IsSet()) { break; }

			World.GetCities().AddCitizen(City, Handle, World.GetEntities());
			CityData = World.GetCities().Find(City);
		}

		// 住房也要跟上，否则城市会一直处在"超上限"状态
		CityData->Housing = FMath::Max(CityData->Housing,
			static_cast<float>(CityData->GetPopulation()) + 2.0f);
	}
}


// ---------------------------------------------------------------------------
// 1. 放置的基本规则
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDistrictPlacementTest,
	"XW.District.Placement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDistrictPlacementTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWDistrictTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}

	XWDistrictTest::RaiseDistrictLimit(World, City, 3);

	const FCity* CityData = World.GetCities().Find(City);
	AddInfo(FString::Printf(TEXT("    人口 %d，区域名额 %d"),
		CityData->GetPopulation(),
		World.GetDistricts().GetDistrictLimit(City, World.GetCities(),
			World.DistrictParams)));

	// --- 城市中心不能建区域 ---
	TestEqual(TEXT("★ 不能建在城市中心上"),
		(int32)World.CanPlaceDistrict(City, CityData->CenterTile, EDistrictType::Campus),
		(int32)EDistrictPlacementResult::TileIsCityCenter);

	// --- 找一块能放的地并放下 ---
	const int32 Site = XWDistrictTest::FindPlaceableTile(World, City, EDistrictType::Campus);
	if (Site == INDEX_NONE)
	{
		AddError(TEXT("城市领土里找不到能放学院的地，测试无法进行"));
		return false;
	}

	const FDistrictHandle Campus = World.PlaceDistrict(City, Site, EDistrictType::Campus);
	TestTrue(TEXT("应当放置成功"), Campus.IsSet());

	// --- ⭐⭐ 一格只能有一个区域 ---
	TestEqual(TEXT("★★ 同一格不能再放第二个区域 —— 去堆叠是空间取舍的全部含义"),
		(int32)World.CanPlaceDistrict(City, Site, EDistrictType::IndustrialZone),
		(int32)EDistrictPlacementResult::TileAlreadyHasDistrict);

	TestEqual(TEXT("★ 地块索引应指向这个区域"),
		World.GetDistricts().GetDistrictAt(Site).Index, Campus.Index);

	// --- 领土之外不能建 ---
	{
		int32 Foreign = INDEX_NONE;
		TArray<int32> Spiral;
		World.GetGrid().GetSpiral(CityData->CenterTile, 3, Spiral);
		for (int32 TileIndex : Spiral)
		{
			if (World.GetCities().GetTileOwner(TileIndex) != City)
			{
				Foreign = TileIndex;
				break;
			}
		}

		if (Foreign != INDEX_NONE)
		{
			TestEqual(TEXT("★ 不是自己领土的格不能建"),
				(int32)World.CanPlaceDistrict(City, Foreign, EDistrictType::Campus),
				(int32)EDistrictPlacementResult::NotOwnedByCity);
		}
	}

	// --- 太远不能建 ---
	{
		TArray<int32> FarRing;
		World.GetGrid().GetRing(CityData->CenterTile,
			World.DistrictParams.MaxDistanceFromCenter + 1, FarRing);
		if (FarRing.Num() > 0)
		{
			const EDistrictPlacementResult Result =
				World.CanPlaceDistrict(City, FarRing[0], EDistrictType::Campus);
			// 太远的格通常也不是自己的领土，两种原因都算对
			TestTrue(TEXT("★ 超出范围的格不能建"),
				Result == EDistrictPlacementResult::TooFarFromCenter
				|| Result == EDistrictPlacementResult::NotOwnedByCity);
		}
	}

	// --- 拆掉之后那一格应当空出来 ---
	{
		TestTrue(TEXT("拆除应当成功"), World.GetDistricts().RemoveDistrict(Campus));
		TestFalse(TEXT("★ 拆掉后地块索引应清空"),
			World.GetDistricts().HasDistrictAt(Site));
		// ⚠️ 用同一种区域来测，否则地形规则会混进来 ——
		//    这一格是按"能放学院"挑的，剧院广场未必能放（它不能上丘陵）。
		TestEqual(TEXT("★ 拆掉后同一格可以再建"),
			(int32)World.CanPlaceDistrict(City, Site, EDistrictType::Campus),
			(int32)EDistrictPlacementResult::Ok);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐ 人口名额
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDistrictLimitTest,
	"XW.District.PopulationLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDistrictLimitTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWDistrictTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}

	const FDistrictParams& Params = World.DistrictParams;

	// --- 名额随人口走 ---
	{
		XWDistrictTest::RaiseDistrictLimit(World, City, 2);
		const int32 Limit = World.GetDistricts().GetDistrictLimit(
			City, World.GetCities(), Params);
		TestEqual(TEXT("★ 名额应等于 人口 / 每区域人口"), Limit, 2);
	}

	// --- ⭐ 名额用完之后要报「人口不足」，而不是别的原因 ---
	{
		// 先把两个名额填满
		int32 Placed = 0;
		const EDistrictType Types[] = {
			EDistrictType::Campus, EDistrictType::TheaterSquare, EDistrictType::IndustrialZone };

		for (EDistrictType Type : Types)
		{
			const int32 Site = XWDistrictTest::FindPlaceableTile(World, City, Type);
			if (Site == INDEX_NONE) { continue; }
			if (World.PlaceDistrict(City, Site, Type).IsSet())
			{
				++Placed;
			}
			if (Placed >= 2) { break; }
		}

		TestEqual(TEXT("应当放下 2 个区域"), Placed, 2);
		TestEqual(TEXT("★ 名额应当用完"),
			World.GetDistricts().GetRemainingDistrictSlots(City, World.GetCities(), Params),
			0);

		// 再找一块**地形完全合格**的地，此时唯一的阻碍应当是名额
		const FCity* CityData = World.GetCities().Find(City);
		int32 GoodTile = INDEX_NONE;
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (TileIndex == CityData->CenterTile) { continue; }
			if (World.GetDistricts().HasDistrictAt(TileIndex)) { continue; }

			// ⚠️ 要用一种**这座城还没建过**的区域 ——
			//    否则会先撞上「每城一个」那条规则，报的是「已有这种区域」，
			//    根本走不到人口名额的检查。圣地不挑地，且上面没建过。
			const EDistrictPlacementResult Result =
				World.CanPlaceDistrict(City, TileIndex, EDistrictType::HolySite);
			if (Result == EDistrictPlacementResult::PopulationTooLow)
			{
				GoodTile = TileIndex;
				break;
			}
		}

		TestTrue(
			TEXT("★★ 名额满时应当明确报「人口不足」——"
				 "否则玩家会以为是选址问题，一格格试到怀疑人生"),
			GoodTile != INDEX_NONE);
	}


	// --- ⭐⭐ 每座城每种区域只能有一个（文明6 规则） ---
	{
		// 城里已经有学院了（前面放的），再放一个应当被挡住
		const FCity* CityData = World.GetCities().Find(City);
		bool bFoundDuplicateBlock = false;

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.CanPlaceDistrict(City, TileIndex, EDistrictType::Campus)
				== EDistrictPlacementResult::CityAlreadyHasThisDistrict)
			{
				bFoundDuplicateBlock = true;
				break;
			}
		}

		TestTrue(
			TEXT("★★ 同一座城不能建两个学院 ——"
				 "漏了这条，玩家可以摊一城学院把科技堆到爆，"
				 "而「要哪几个区域」正是单城玩家最痛的取舍"),
			bFoundDuplicateBlock);

		// ⭐ 邻里是例外：文明6 里正是靠邻里的数量堆住房
		TestFalse(TEXT("★ 邻里可以建多个"),
			XWDistrict::GetPlacementRule(EDistrictType::Neighborhood).bOnePerCity);
		TestTrue(TEXT("★ 学院只能有一个"),
			XWDistrict::GetPlacementRule(EDistrictType::Campus).bOnePerCity);
	}
	// --- 人口涨上去，名额跟着涨 ---
	{
		XWDistrictTest::RaiseDistrictLimit(World, City, 4);
		TestTrue(TEXT("★ 人口涨了名额应当跟着涨"),
			World.GetDistricts().GetRemainingDistrictSlots(
				City, World.GetCities(), Params) > 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. 地形要求与轨道
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDistrictTerrainTest,
	"XW.District.TerrainAndTrack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDistrictTerrainTest::RunTest(const FString& Parameters)
{
	// ⚠️ 地形规则是纯函数，直接构造地块来测，不依赖地图运气。
	auto Land = [](ETerrainType Terrain, EElevationType Elevation = EElevationType::Flat,
		EFeatureType Feature = EFeatureType::None)
	{
		FTile Tile;
		Tile.Terrain = Terrain;
		Tile.Elevation = Elevation;
		Tile.Feature = Feature;
		return Tile;
	};

	const FDistrictNeighborInfo None;

	// --- ⭐⭐ 文明6 的大多数专业区域**没有地形硬要求** ---
	//
	// ⚠️ 早先我给商业中心加了「必须临河」，那是编的 ——
	//    文明6 里河流是给它 **+2 金币的相邻加成**，不是放置条件。
	//    这一条是整轮回查里最典型的"自拟规则冒充文明6"。
	{
		const EDistrictType NoRequirement[] = {
			EDistrictType::HolySite, EDistrictType::Campus,
			EDistrictType::CommercialHub, EDistrictType::TheaterSquare,
			EDistrictType::IndustrialZone, EDistrictType::Neighborhood };

		for (EDistrictType Type : NoRequirement)
		{
			TestEqual(*FString::Printf(
				TEXT("★★ %s 在普通草原上应当可建（文明6 无地形硬要求）"),
					GetDistrictTypeName(Type)),
				(int32)XWDistrict::CheckTerrain(Type, Land(ETerrainType::Grassland), None),
				(int32)EDistrictPlacementResult::Ok);

			// 丘陵同样可以 —— 文明6 没有"某某区域不能上丘陵"这种规则
			TestEqual(*FString::Printf(TEXT("★ %s 在丘陵上也应当可建"),
					GetDistrictTypeName(Type)),
				(int32)XWDistrict::CheckTerrain(Type,
					Land(ETerrainType::Grassland, EElevationType::Hills), None),
				(int32)EDistrictPlacementResult::Ok);
		}
	}

	// --- 通用：陆地区域不能上水、任何区域不能上山 ---
	{
		TestEqual(TEXT("★ 陆地区域不能建在水上"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Campus,
				Land(ETerrainType::Ocean), None),
			(int32)EDistrictPlacementResult::TerrainNotAllowed);

		TestEqual(TEXT("★★ 文明6 里没有任何区域能建在山上"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Campus,
				Land(ETerrainType::Grassland, EElevationType::Mountains), None),
			(int32)EDistrictPlacementResult::TerrainNotAllowed);
	}

	// --- ⭐ 港口：水上 + 邻接陆地 ---
	{
		TestEqual(TEXT("★ 港口不能建在陆地上"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Harbor,
				Land(ETerrainType::Grassland), None),
			(int32)EDistrictPlacementResult::NeedsWater);

		TestEqual(TEXT("★ 孤零零的海面上不能建港口"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Harbor,
				Land(ETerrainType::Coast), None),
			(int32)EDistrictPlacementResult::NeedsAdjacentLand);

		FDistrictNeighborInfo NearLand;
		NearLand.bAdjacentToLand = true;
		TestEqual(TEXT("★ 贴着陆地的海面可以建港口"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Harbor,
				Land(ETerrainType::Coast), NearLand),
			(int32)EDistrictPlacementResult::Ok);
	}

	// --- ⭐⭐ 军营不能紧挨城市中心（文明6 的硬规则） ---
	{
		FDistrictNeighborInfo NextToCenter;
		NextToCenter.bAdjacentToCityCenter = true;

		TestEqual(TEXT("★★ 军营不能紧挨城市中心"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Encampment,
				Land(ETerrainType::Grassland), NextToCenter),
			(int32)EDistrictPlacementResult::ForbiddenNextToCityCenter);

		TestEqual(TEXT("★ 离开城市中心一格就可以建军营"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Encampment,
				Land(ETerrainType::Grassland), None),
			(int32)EDistrictPlacementResult::Ok);

		TestEqual(TEXT("★ 自然保护区同样不能紧挨城市中心"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Preserve,
				Land(ETerrainType::Grassland), NextToCenter),
			(int32)EDistrictPlacementResult::ForbiddenNextToCityCenter);
	}

	// --- ⭐ 水渠：必须邻接城市中心**且**靠水源（两个条件都要） ---
	{
		TestEqual(TEXT("★ 水渠必须邻接城市中心"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Aqueduct,
				Land(ETerrainType::Grassland), None),
			(int32)EDistrictPlacementResult::NeedsAdjacentCityCenter);

		FDistrictNeighborInfo NextToCenter;
		NextToCenter.bAdjacentToCityCenter = true;
		TestEqual(TEXT("★★ 光挨着城市中心还不够，还得有水源"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Aqueduct,
				Land(ETerrainType::Grassland), NextToCenter),
			(int32)EDistrictPlacementResult::NeedsWaterSource);

		FDistrictNeighborInfo Both;
		Both.bAdjacentToCityCenter = true;
		Both.bAdjacentToWaterSource = true;
		TestEqual(TEXT("★ 两个条件都满足才能建水渠"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Aqueduct,
				Land(ETerrainType::Grassland), Both),
			(int32)EDistrictPlacementResult::Ok);
	}

	// --- 堤坝要泛滥平原，机场要平地 ---
	{
		TestEqual(TEXT("★ 堤坝必须建在泛滥平原上"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Dam,
				Land(ETerrainType::Grassland), None),
			(int32)EDistrictPlacementResult::NeedsFloodplains);

		TestEqual(TEXT("★ 泛滥平原上可以建堤坝"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Dam,
				Land(ETerrainType::Plains, EElevationType::Flat, EFeatureType::Floodplains),
				None),
			(int32)EDistrictPlacementResult::Ok);

		TestEqual(TEXT("★ 机场不能建在丘陵上"),
			(int32)XWDistrict::CheckTerrain(EDistrictType::Aerodrome,
				Land(ETerrainType::Grassland, EElevationType::Hills), None),
			(int32)EDistrictPlacementResult::NeedsFlatTerrain);
	}

	// --- ⭐ 只有专业区域占人口名额 ---
	{
		TestTrue(TEXT("★ 圣地是专业区域，占名额"),
			IsSpecialtyDistrict(EDistrictType::HolySite));
		TestTrue(TEXT("★ 神性回廊占名额"),
			IsSpecialtyDistrict(EDistrictType::DivineCloister));
		TestFalse(TEXT("★★ 水渠不占名额（文明6 规则）"),
			IsSpecialtyDistrict(EDistrictType::Aqueduct));
		TestFalse(TEXT("★★ 邻里不占名额"),
			IsSpecialtyDistrict(EDistrictType::Neighborhood));
		TestFalse(TEXT("★ 政府广场不占名额"),
			IsSpecialtyDistrict(EDistrictType::GovernmentPlaza));
		TestFalse(TEXT("★ 城市中心不占名额"),
			IsSpecialtyDistrict(EDistrictType::CityCenter));
	}

	// --- ⭐ 轨道：「都分」，只有神性回廊是例外 ---
	{
		// 用户 2026-08-31 定：区域/建筑/奇观**都分**普通与神迹两轨。
		// 所以除神性回廊外，任何区域两条轨都该开着。
		const FDistrictPlacementRule& Holy =
			XWDistrict::GetPlacementRule(EDistrictType::HolySite);
		TestTrue(TEXT("★ 圣地两条轨都能走"),
			Holy.bAllowsNormalTrack && Holy.bAllowsMiracleTrack);

		const FDistrictPlacementRule& Industry =
			XWDistrict::GetPlacementRule(EDistrictType::IndustrialZone);
		TestTrue(TEXT("★ 工业区两条轨也都能走（「都分」）"),
			Industry.bAllowsNormalTrack && Industry.bAllowsMiracleTrack);

		const FDistrictPlacementRule& Cloister =
			XWDistrict::GetPlacementRule(EDistrictType::DivineCloister);
		TestFalse(TEXT("★★ 神性回廊没有普通版 —— 接受神恩本身就是神迹行为"),
			Cloister.bAllowsNormalTrack);
		TestTrue(TEXT("★ 神性回廊只走神迹轨"), Cloister.bAllowsMiracleTrack);
	}

	// --- ⭐ 神迹轨的产出应当更强，且额外渗神性 ---
	{
		const FYields NormalHoly =
			XWDistrict::GetBaseYields(EDistrictType::HolySite, EBuildTrack::Normal);
		const FYields MiracleHoly =
			XWDistrict::GetBaseYields(EDistrictType::HolySite, EBuildTrack::Miracle);

		TestTrue(TEXT("★ 神迹轨的信仰产出应当更高"),
			MiracleHoly.Get(EYieldType::Faith) > NormalHoly.Get(EYieldType::Faith));
		TestTrue(TEXT("★★ 神迹轨会额外渗出神性 —— 走这条路的文明会不自觉地积累载量"),
			MiracleHoly.Get(EYieldType::Divinity) > NormalHoly.Get(EYieldType::Divinity));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐ 相邻缓存的失效（M3.2 的地基）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDistrictInvalidationTest,
	"XW.District.AdjacencyInvalidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDistrictInvalidationTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWDistrictTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWDistrictTest::RaiseDistrictLimit(World, City, 4);

	const int32 FirstSite =
		XWDistrictTest::FindPlaceableTile(World, City, EDistrictType::Campus);
	if (FirstSite == INDEX_NONE)
	{
		AddError(TEXT("找不到可放置的地块"));
		return false;
	}

	const FDistrictHandle First = World.PlaceDistrict(City, FirstSite, EDistrictType::Campus);
	TestTrue(TEXT("第一个区域应放置成功"), First.IsSet());

	// 假装它已经算过了
	World.GetDistricts().Find(First)->bAdjacencyDirty = false;

	// --- ⭐⭐ 在旁边再建一个，第一个的缓存必须失效 ---
	//
	// 区域本身就是别人的相邻源。漏了这条失效，先建的区域**永远看不到后建的邻居**——
	// 症状是"相邻加成比手算的小"，而且只在特定建造顺序下出现，极难复现。
	{
		TArray<int32> Ring;
		World.GetGrid().GetRing(FirstSite, 1, Ring);

		// ⚠️ 用学院（几乎不挑地）而不是剧院广场 ——
		//    否则地形一不合适这一整段就悄悄跳过了，而"跳过"不会让测试变红。
		int32 Neighbour = INDEX_NONE;
		for (int32 TileIndex : Ring)
		{
			if (World.CanPlaceDistrict(City, TileIndex, EDistrictType::Campus)
				== EDistrictPlacementResult::Ok)
			{
				Neighbour = TileIndex;
				break;
			}
		}

		if (Neighbour != INDEX_NONE)
		{
			World.PlaceDistrict(City, Neighbour, EDistrictType::Campus);

			TestTrue(
				TEXT("★★ 在旁边新建区域后，原区域的相邻缓存必须失效 ——"
					 "否则先建的永远看不到后建的邻居"),
				World.GetDistricts().Find(First)->bAdjacencyDirty);
		}
		else
		{
			// 一格都放不下时**退回去直接测机制本身**，而不是跳过。
			// 这条链路照样要有人盯着 —— 它是 M3.2 缓存正确性的地基。
			AddInfo(TEXT("    旁边无处可建，改为直接验证局部失效"));
			World.GetDistricts().InvalidateAdjacencyNear(Ring[0], World.GetGrid(), 1);
			TestTrue(TEXT("★★ 相邻格的改动必须让这个区域失效"),
				World.GetDistricts().Find(First)->bAdjacencyDirty);
		}
	}

	// --- 全量失效 ---
	{
		World.GetDistricts().Find(First)->bAdjacencyDirty = false;
		World.GetDistricts().InvalidateAllAdjacency();
		TestTrue(TEXT("全量失效应当把所有区域标脏"),
			World.GetDistricts().Find(First)->bAdjacencyDirty);
	}

	// --- ⭐ 局部失效不该波及远处 ---
	{
		World.GetDistricts().Find(First)->bAdjacencyDirty = false;

		// 找一块离它很远的格
		TArray<int32> Far;
		World.GetGrid().GetRing(FirstSite, 5, Far);
		if (Far.Num() > 0)
		{
			World.GetDistricts().InvalidateAdjacencyNear(Far[0], World.GetGrid(), 1);
			TestFalse(
				TEXT("★ 远处的改动不该让这个区域失效 —— 否则缓存等于没有"),
				World.GetDistricts().Find(First)->bAdjacencyDirty);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
