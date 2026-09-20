// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/DistrictAdjacency.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 区域的相邻加成
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**缓存值与全量重算永远一致**。
 *
 *   缓存出错不会崩、不会报警，只会让某些区域的产出**悄悄少几点**，
 *   而且往往只在特定的建造顺序或地形改动之后才出现。
 *   所以这里用随机改动跑很多轮，逐个对照。
 *
 * ⭐ 第二条：**「每 2 个」是向下取整**。
 *   3 个邻接区域给 +1 而不是 +1.5 —— 浮点除法很容易在这里给出后者。
 * ============================================================================
 */

namespace XWAdjTest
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
		return World.FoundCityAt(Site, Civs[0], TEXT("相邻测试城"));
	}

	/** 把人口撑到能放下 Count 个专业区域 */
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
		CityData->Housing = static_cast<float>(CityData->GetPopulation()) + 2.0f;
	}
}


// ---------------------------------------------------------------------------
// 1. 规则表本身
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAdjacencyRulesTest,
	"XW.Adjacency.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAdjacencyRulesTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 照文明6：学院吃山脉，圣地也吃山脉，商业中心吃河流 ---
	auto HasRule = [](EDistrictType Type, EAdjacencySource Source,
		EYieldType Yield, float Amount, int32 PerCount)
	{
		for (const FAdjacencyRule& Rule : XWAdjacency::GetRules(Type))
		{
			if (Rule.Source == Source && Rule.Yield == Yield
				&& FMath::IsNearlyEqual(Rule.Amount, Amount)
				&& Rule.PerCount == PerCount)
			{
				return true;
			}
		}
		return false;
	};

	TestTrue(TEXT("★ 学院：每座邻接山脉 +1 科技"),
		HasRule(EDistrictType::Campus, EAdjacencySource::Mountain,
			EYieldType::Science, 1.0f, 1));
	TestTrue(TEXT("★ 学院：每 2 片邻接雨林 +1 科技"),
		HasRule(EDistrictType::Campus, EAdjacencySource::Rainforest,
			EYieldType::Science, 1.0f, 2));
	TestTrue(TEXT("★ 学院：每处邻接礁石 +2 科技"),
		HasRule(EDistrictType::Campus, EAdjacencySource::Reef,
			EYieldType::Science, 2.0f, 1));

	TestTrue(TEXT("★ 圣地：每座邻接山脉 +1 信仰"),
		HasRule(EDistrictType::HolySite, EAdjacencySource::Mountain,
			EYieldType::Faith, 1.0f, 1));
	TestTrue(TEXT("★ 圣地：每 2 片邻接森林 +1 信仰"),
		HasRule(EDistrictType::HolySite, EAdjacencySource::Woods,
			EYieldType::Faith, 1.0f, 2));
	TestTrue(TEXT("★ 圣地：每处邻接自然奇观 +2 信仰"),
		HasRule(EDistrictType::HolySite, EAdjacencySource::NaturalWonder,
			EYieldType::Faith, 2.0f, 1));

	// ⭐⭐ 河流对商业中心是**相邻加成**，不是放置要求
	TestTrue(TEXT("★★ 商业中心：邻接河流 +2 金币（这是加成，不是放置条件）"),
		HasRule(EDistrictType::CommercialHub, EAdjacencySource::River,
			EYieldType::Gold, 2.0f, 1));

	TestTrue(TEXT("★ 港口：邻接城市中心 +2 金币"),
		HasRule(EDistrictType::Harbor, EAdjacencySource::CityCenterDistrict,
			EYieldType::Gold, 2.0f, 1));

	// --- 「每 2 个邻接区域」这条几乎人人都有 ---
	{
		const EDistrictType WithStandard[] = {
			EDistrictType::Campus, EDistrictType::HolySite,
			EDistrictType::CommercialHub, EDistrictType::Harbor,
			EDistrictType::IndustrialZone, EDistrictType::TheaterSquare,
			EDistrictType::Encampment };

		for (EDistrictType Type : WithStandard)
		{
			bool bFound = false;
			for (const FAdjacencyRule& Rule : XWAdjacency::GetRules(Type))
			{
				if (Rule.Source == EAdjacencySource::AnyDistrict && Rule.PerCount == 2)
				{
					bFound = true;
					break;
				}
			}
			TestTrue(*FString::Printf(TEXT("★ %s 应有「每 2 个邻接区域 +1」"),
				GetDistrictTypeName(Type)), bFound);
		}
	}

	// --- ⏳ 神性回廊的相邻加成留空（占位待设计） ---
	TestEqual(
		TEXT("★ 神性回廊暂无相邻规则 —— 空表比一张编出来的表诚实"),
		XWAdjacency::GetRules(EDistrictType::DivineCloister).Num(), 0);

	// --- ⏳ 未实现的相邻源应当被标出来 ---
	TestFalse(TEXT("★ 自然奇观尚未实现"),
		IsAdjacencySourceImplemented(EAdjacencySource::NaturalWonder));
	// ⚠️ 规则翻了，断言跟着翻：⭐ 矿场/采石场 2026-09-11 已落地。
	//    ⭐⭐ 它当初"未实现"的理由是「地图里还不存在」——
	//       ⚠️ 而真相是改良链断着，谁都建不出矿山来。
	//       **「没人建得出来」和「规则没实现」长得一模一样。**
	TestTrue(TEXT("★★ 矿场/采石场已实现 —— 工业区每 2 座 +1 生产力"),
		IsAdjacencySourceImplemented(EAdjacencySource::MineOrQuarry));
	TestTrue(TEXT("★ 山脉是实现了的"),
		IsAdjacencySourceImplemented(EAdjacencySource::Mountain));

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐ 计数与取整
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAdjacencyCountingTest,
	"XW.Adjacency.Counting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAdjacencyCountingTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWAdjTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWAdjTest::RaiseLimit(World, City, 6);

	const FCity* CityData = World.GetCities().Find(City);
	const FHexGrid& Grid = World.GetGrid();

	// 找一块能放学院的地
	int32 Site = INDEX_NONE;
	for (int32 TileIndex : CityData->OwnedTiles)
	{
		if (World.CanPlaceDistrict(City, TileIndex, EDistrictType::Campus)
			== EDistrictPlacementResult::Ok)
		{
			Site = TileIndex;
			break;
		}
	}
	if (Site == INDEX_NONE)
	{
		AddError(TEXT("找不到可放置的地块"));
		return false;
	}

	// --- ⭐ 人为把周围摆成已知地形，好手算对照 ---
	TArray<int32> Ring;
	Grid.GetRing(Site, 1, Ring);

	{
		FWorldMapBulkScope Bulk(World.GetMapMutable());

		// 全部清成平地草原，再逐个摆
		for (int32 Near : Ring)
		{
			World.GetMapMutable().SetTerrain(Near, ETerrainType::Grassland);
			World.GetMapMutable().SetElevation(Near, EElevationType::Flat);
			World.GetMapMutable().SetFeature(Near, EFeatureType::None);
		}

		// 2 座山 → 学院 +2 科技
		World.GetMapMutable().SetElevation(Ring[0], EElevationType::Mountains);
		World.GetMapMutable().SetElevation(Ring[1], EElevationType::Mountains);

		// 3 片雨林 → 每 2 片 +1，**向下取整**只给 +1
		World.GetMapMutable().SetFeature(Ring[2], EFeatureType::Rainforest);
		World.GetMapMutable().SetFeature(Ring[3], EFeatureType::Rainforest);
		World.GetMapMutable().SetFeature(Ring[4], EFeatureType::Rainforest);
	}

	const FDistrictHandle Campus = World.PlaceDistrict(City, Site, EDistrictType::Campus);
	if (!Campus.IsSet())
	{
		AddError(TEXT("摆完地形后学院放不下了"));
		return false;
	}

	// 计数本身
	TestEqual(TEXT("★ 应数到 2 座山"),
		XWAdjacency::CountSource(EAdjacencySource::Mountain, Site,
			World.GetMap(), Grid, World.GetDistricts()), 2);
	TestEqual(TEXT("★ 应数到 3 片雨林"),
		XWAdjacency::CountSource(EAdjacencySource::Rainforest, Site,
			World.GetMap(), Grid, World.GetDistricts()), 3);

	// --- ⭐⭐ 向下取整 ---
	{
		TArray<FAdjacencyBreakdownEntry> Breakdown;
		const FYields Adjacency = XWAdjacency::Compute(
			*World.GetDistricts().Find(Campus), World.GetMap(), Grid,
			World.GetDistricts(), &Breakdown);

		for (const FAdjacencyBreakdownEntry& Entry : Breakdown)
		{
			AddInfo(FString::Printf(TEXT("    %s ×%d → %s +%.1f"),
				GetAdjacencySourceName(Entry.Source), Entry.Count,
				GetYieldName(Entry.Yield), Entry.Amount));
		}

		// 2 山 ×1 = +2；3 雨林 ÷2 向下取整 = 1 → +1。合计 +3
		// （邻接区域数视地图而定，这里只断言山与雨林那部分）
		float FromMountain = 0.0f;
		float FromRainforest = 0.0f;
		for (const FAdjacencyBreakdownEntry& Entry : Breakdown)
		{
			if (Entry.Source == EAdjacencySource::Mountain)   { FromMountain = Entry.Amount; }
			if (Entry.Source == EAdjacencySource::Rainforest) { FromRainforest = Entry.Amount; }
		}

		TestEqual(TEXT("★ 2 座山给 +2 科技"), FromMountain, 2.0f);
		TestEqual(
			TEXT("★★ 3 片雨林按「每 2 片 +1」**向下取整**只给 +1，不是 +1.5"),
			FromRainforest, 1.0f);

		TestTrue(TEXT("★ 总科技加成应至少覆盖山与雨林"),
			Adjacency.Get(EYieldType::Science) >= 3.0f);
	}

	// --- ⭐ 明细要能对上总数 —— 面板要靠它展开 ---
	{
		TArray<FAdjacencyBreakdownEntry> Breakdown;
		const FYields Adjacency = XWAdjacency::Compute(
			*World.GetDistricts().Find(Campus), World.GetMap(), Grid,
			World.GetDistricts(), &Breakdown);

		FYields FromBreakdown;
		for (const FAdjacencyBreakdownEntry& Entry : Breakdown)
		{
			FromBreakdown.Values[(int32)Entry.Yield] += Entry.Amount;
		}

		for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
		{
			TestEqual(
				*FString::Printf(TEXT("★★ 明细之和必须等于总数（%s）"),
					GetYieldName((EYieldType)Index)),
				FromBreakdown.Values[Index], Adjacency.Values[Index], 0.001f);
		}
	}

	// --- ⭐ 河流只看自己那一格 ---
	{
		// 这条最容易被顺手写成"数邻接的河流格"
		const int32 Count = XWAdjacency::CountSource(EAdjacencySource::River, Site,
			World.GetMap(), Grid, World.GetDistricts());
		TestTrue(TEXT("★ 河流的计数只会是 0 或 1（看自己那一格临不临河）"),
			Count == 0 || Count == 1);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 缓存与全量重算必须永远一致
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAdjacencyCacheTest,
	"XW.Adjacency.CacheConsistency",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAdjacencyCacheTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWAdjTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWAdjTest::RaiseLimit(World, City, 8);

	const FCity* CityData = World.GetCities().Find(City);
	const FHexGrid& Grid = World.GetGrid();

	// --- 摆下几个区域 ---
	TArray<FDistrictHandle> Placed;
	{
		const EDistrictType Types[] = {
			EDistrictType::Campus, EDistrictType::HolySite,
			EDistrictType::TheaterSquare, EDistrictType::IndustrialZone,
			EDistrictType::Encampment };

		for (EDistrictType Type : Types)
		{
			for (int32 TileIndex : CityData->OwnedTiles)
			{
				if (World.CanPlaceDistrict(City, TileIndex, Type)
					== EDistrictPlacementResult::Ok)
				{
					const FDistrictHandle Handle = World.PlaceDistrict(City, TileIndex, Type);
					if (Handle.IsSet()) { Placed.Add(Handle); }
					break;
				}
			}
		}
	}

	if (Placed.Num() < 3)
	{
		AddError(FString::Printf(TEXT("只放下了 %d 个区域，不足以测缓存"), Placed.Num()));
		return false;
	}
	AddInfo(FString::Printf(TEXT("    放下了 %d 个区域"), Placed.Num()));

	// --- ⭐⭐ 随机改动地形，每一步都比对缓存与全量重算 ---
	//
	// 缓存出错不会崩、不会报警，只会让某些区域的产出悄悄少几点，
	// 而且往往只在特定的建造顺序或地形改动之后才出现。
	FRandomStream Stream(0x0ADCACE);
	int32 Mismatches = 0;

	auto VerifyAll = [&](const TCHAR* Stage)
	{
		for (FDistrictHandle Handle : Placed)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (!District) { continue; }

			const FYields Cached =
				World.GetDistricts().GetAdjacency(Handle, World.GetMap(), Grid);
			const FYields Fresh = XWAdjacency::Compute(
				*District, World.GetMap(), Grid, World.GetDistricts());

			for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
			{
				if (!FMath::IsNearlyEqual(Cached.Values[Index], Fresh.Values[Index], 0.001f))
				{
					++Mismatches;
					AddError(FString::Printf(
						TEXT("★★ %s：%s 的缓存 %s = %.2f，全量重算 = %.2f"),
						Stage, GetDistrictTypeName(District->Type),
						GetYieldName((EYieldType)Index),
						Cached.Values[Index], Fresh.Values[Index]));
					return;
				}
			}
		}
	};

	VerifyAll(TEXT("初始"));

	for (int32 Round = 0; Round < 40 && Mismatches == 0; ++Round)
	{
		// 随便挑一格改地形，然后按规矩做局部失效
		const int32 Pick = CityData->OwnedTiles[
			Stream.RandRange(0, CityData->OwnedTiles.Num() - 1)];

		{
			FWorldMapBulkScope Bulk(World.GetMapMutable());

			const int32 What = Stream.RandRange(0, 2);
			if (What == 0)
			{
				World.GetMapMutable().SetElevation(Pick,
					Stream.RandRange(0, 1) == 0
						? EElevationType::Flat : EElevationType::Mountains);
			}
			else if (What == 1)
			{
				World.GetMapMutable().SetFeature(Pick,
					Stream.RandRange(0, 1) == 0
						? EFeatureType::None : EFeatureType::Forest);
			}
			else
			{
				World.GetMapMutable().SetFeature(Pick,
					Stream.RandRange(0, 1) == 0
						? EFeatureType::None : EFeatureType::Rainforest);
			}
		}

		// ⚠️ 失效半径必须覆盖"以邻居为中心的相邻判定"
		World.GetDistricts().InvalidateAdjacencyNear(Pick, Grid, /*Radius*/ 1);

		VerifyAll(*FString::Printf(TEXT("第 %d 轮改动后"), Round + 1));
	}

	TestEqual(TEXT("★★ 40 轮随机地形改动后，缓存与全量重算必须始终一致"),
		Mismatches, 0);

	// --- ⭐ 缓存命中时不该重算 ---
	{
		const FDistrictHandle First = Placed[0];
		World.GetDistricts().GetAdjacency(First, World.GetMap(), Grid);

		TestFalse(TEXT("★ 读过一次之后缓存应当是干净的"),
			World.GetDistricts().Find(First)->bAdjacencyDirty);
	}

	// --- ⭐ 局部失效不该波及远处 ---
	{
		const FDistrict* First = World.GetDistricts().Find(Placed[0]);
		const int32 FirstTile = First->TileIndex;

		World.GetDistricts().GetAdjacency(Placed[0], World.GetMap(), Grid);

		TArray<int32> Far;
		Grid.GetRing(FirstTile, 5, Far);
		if (Far.Num() > 0)
		{
			World.GetDistricts().InvalidateAdjacencyNear(Far[0], Grid, 1);
			TestFalse(TEXT("★★ 远处的改动不该让这个区域失效 —— 否则缓存等于没有"),
				World.GetDistricts().Find(Placed[0])->bAdjacencyDirty);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
