// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 建筑与专家岗
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**只有特色区域的专家岗才影响途径**。
 *
 *   2026-08-31 用户定：「每个文明有一个特色区域（肯定是神迹的），
 *   可以用来携带途径。**其他区域的专家并不会对途径产生影响**。」
 *
 *   少了这条判断，随便进个学院也能推途径 —— 整条 BD 设计就塌了，
 *   而且不会报任何错。
 *
 * ⭐ 第二条：**拆楼要连带拆掉以它为前置的楼**。
 *   否则会留下"大学还在、图书馆没了"这种非法状态。
 *   维护费还不起被迫拆楼时（L3-2）就会撞上。
 * ============================================================================
 */

namespace XWBuildTest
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
		return World.FoundCityAt(Site, Civs[0], TEXT("建筑测试城"));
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
		CityData->BaseHousing = static_cast<float>(CityData->GetPopulation()) + 2.0f;
		CityData->Housing = CityData->BaseHousing;
	}

	/** 在城里放一个指定类型的区域 */
	static FDistrictHandle Place(FXWWorld& World, FCityHandle City,
		EDistrictType Type, EBuildTrack Track = EBuildTrack::Normal)
	{
		const FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return FDistrictHandle(); }

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.CanPlaceDistrict(City, TileIndex, Type, Track)
				== EDistrictPlacementResult::Ok)
			{
				return World.PlaceDistrict(City, TileIndex, Type, Track);
			}
		}
		return FDistrictHandle();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 前置链
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWBuildingChainTest,
	"XW.Building.Prerequisites",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWBuildingChainTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWBuildTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWBuildTest::RaiseLimit(World, City, 6);

	const FDistrictHandle Campus =
		XWBuildTest::Place(World, City, EDistrictType::Campus);
	if (!Campus.IsSet())
	{
		AddError(TEXT("放不下学院"));
		return false;
	}

	FDistrictRegistry& Districts = World.GetDistricts();

	// --- 缺前置建不了 ---
	TestEqual(TEXT("★ 没有图书馆就建不了大学"),
		(int32)Districts.CanAddBuilding(Campus, TEXT("University")),
		(int32)EBuildingPlacementResult::MissingPrerequisite);

	TestTrue(TEXT("图书馆没有前置，可以直接建"),
		Districts.AddBuilding(Campus, TEXT("Library")));

	TestEqual(TEXT("★ 有了图书馆就能建大学"),
		(int32)Districts.CanAddBuilding(Campus, TEXT("University")),
		(int32)EBuildingPlacementResult::Ok);
	TestTrue(TEXT("建大学"), Districts.AddBuilding(Campus, TEXT("University")));

	// --- 不能重复建 ---
	TestEqual(TEXT("★ 同一栋楼不能建两次"),
		(int32)Districts.CanAddBuilding(Campus, TEXT("Library")),
		(int32)EBuildingPlacementResult::AlreadyBuilt);

	// --- 建错区域 ---
	TestEqual(TEXT("★ 图书馆不能建在学院之外的区域上"),
		(int32)Districts.CanAddBuilding(Campus, TEXT("Shrine")),
		(int32)EBuildingPlacementResult::WrongDistrictType);

	// --- ⭐ 轨道必须与区域一致 ---
	{
		const FDistrictHandle MiracleHoly = XWBuildTest::Place(
			World, City, EDistrictType::HolySite, EBuildTrack::Miracle);
		if (MiracleHoly.IsSet())
		{
			TestEqual(TEXT("★★ 普通建筑不能盖在神迹区域上"),
				(int32)Districts.CanAddBuilding(MiracleHoly, TEXT("Shrine")),
				(int32)EBuildingPlacementResult::TrackMismatch);
			TestEqual(TEXT("★ 神迹建筑可以盖在神迹区域上"),
				(int32)Districts.CanAddBuilding(MiracleHoly, TEXT("MiracleSanctum")),
				(int32)EBuildingPlacementResult::Ok);
		}
		else
		{
			AddError(TEXT("放不下神迹圣地 —— 轨道一致性没测到"));
		}
	}

	// --- ⭐⭐ 拆楼要连带拆掉以它为前置的 ---
	{
		TestTrue(TEXT("拆掉图书馆"), Districts.RemoveBuilding(Campus, TEXT("Library")));

		const FDistrict* District = Districts.Find(Campus);
		TestFalse(TEXT("图书馆没了"), District->HasBuilding(TEXT("Library")));
		TestFalse(
			TEXT("★★ 大学也必须跟着没 —— 否则会留下「大学还在、图书馆没了」的非法状态"),
			District->HasBuilding(TEXT("University")));

		AddInfo(TEXT("    拆掉图书馆后，依赖它的大学也一并拆除"));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 建筑的效果：产出 / 住房 / 维护费 / ⭐神性仓储
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWBuildingEffectTest,
	"XW.Building.Effects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWBuildingEffectTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWBuildTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWBuildTest::RaiseLimit(World, City, 8);

	FDistrictRegistry& Districts = World.GetDistricts();

	const FDistrictHandle Campus = XWBuildTest::Place(World, City, EDistrictType::Campus);
	if (!Campus.IsSet())
	{
		AddError(TEXT("放不下学院"));
		return false;
	}

	// --- 产出 ---
	{
		const FYields Before = Districts.GetCityBuildingYields(City);
		Districts.AddBuilding(Campus, TEXT("Library"));
		const FYields After = Districts.GetCityBuildingYields(City);

		TestTrue(TEXT("★ 图书馆应当增加科技产出"),
			After.Get(EYieldType::Science) > Before.Get(EYieldType::Science));
	}

	// --- ⭐ 住房：建筑提供的住房要真的抬高人口上限 ---
	{
		const float HousingBefore = World.GetCities().Find(City)->Housing;

		Districts.AddBuilding(Campus, TEXT("Library"));   // 已有，不会重复
		Districts.AddBuilding(Campus, TEXT("University"));

		// 走一回合，让住房重算
		World.AdvanceTurn();

		const FCity* CityData = World.GetCities().Find(City);
		TestTrue(FString::Printf(
			TEXT("★★ 建筑提供的住房要真的抬高上限（%.0f → %.0f）"),
				HousingBefore, CityData->Housing),
			CityData->Housing > CityData->BaseHousing);

		AddInfo(FString::Printf(TEXT("    住房：基底 %.0f + 建筑 %.0f = %.0f"),
			CityData->BaseHousing,
			Districts.GetCityBuildingHousing(City), CityData->Housing));
	}

	// --- ⭐ 维护费 ---
	{
		// ⚠️ 先确保国库有钱 —— 否则上一步推进回合时
		//    这些楼已经因为还不起维护费被强制拆掉了（L3-2），
		//    这里就变成在测"破产"而不是在测"记账"。
		const FCity* CityData = World.GetCities().Find(City);
		FCivilization* Civ =
			World.GetEntities().FindCivilization(CityData->Civilization);
		Civ->Treasury.Set(EYieldType::Gold, 1000.0f);

		Districts.AddBuilding(Campus, TEXT("Library"));

		const float Maintenance = Districts.GetCityGoldMaintenance(City);
		TestTrue(TEXT("★ 建了楼就该有维护费"), Maintenance > 0.0f);
		AddInfo(FString::Printf(TEXT("    每回合维护费 %.0f 金币"), Maintenance));
	}

	// --- ⭐⭐ 神性仓储：回廊自带 + 仓库扩容 ---
	{
		TestEqual(TEXT("还没有回廊时仓储为 0"),
			Districts.GetCityDivinityStorage(City), 0.0f);

		const FDistrictHandle Cloister = XWBuildTest::Place(
			World, City, EDistrictType::DivineCloister, EBuildTrack::Miracle);
		if (!Cloister.IsSet())
		{
			AddError(TEXT("放不下神性回廊 —— 仓储没测到"));
			return false;
		}

		const float BaseStorage = Districts.GetCityDivinityStorage(City);
		TestTrue(TEXT("★★ 神性回廊**本身就自带**一部分仓储容量"), BaseStorage > 0.0f);

		TestTrue(TEXT("建神性仓库"), Districts.AddBuilding(Cloister, TEXT("DivineVault")));
		const float WithVault = Districts.GetCityDivinityStorage(City);
		TestTrue(TEXT("★★ 神性仓库应当在回廊自带容量之上再扩容"),
			WithVault > BaseStorage);

		AddInfo(FString::Printf(TEXT("    神性仓储：回廊自带 %.0f → 加仓库后 %.0f"),
			BaseStorage, WithVault));

		// 更大的仓库要以小仓库为前置
		TestEqual(TEXT("★ 巨型圣物库要以神性仓库为前置"),
			(int32)Districts.CanAddBuilding(Cloister, TEXT("GreatReliquary")),
			(int32)EBuildingPlacementResult::Ok);
	}

	// --- 娱乐建筑给的是神性稳定度 ---
	{
		const FDistrictHandle Entertainment =
			XWBuildTest::Place(World, City, EDistrictType::EntertainmentComplex);
		if (Entertainment.IsSet())
		{
			Districts.AddBuilding(Entertainment, TEXT("Arena"));
			TestTrue(TEXT("★ 竞技场应当提供神性载量（文明6 的宜居度映射过来）"),
				Districts.GetCityDivinityCapacity(City, World.GetCities(), &World) > 0.0f);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 专家岗与途径 —— 只有特色区域影响途径
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSpecialistPathwayTest,
	"XW.Building.SpecialistPathway",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSpecialistPathwayTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWBuildTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}
	XWBuildTest::RaiseLimit(World, City, 8);

	FDistrictRegistry& Districts = World.GetDistricts();
	FEntityRegistry& Entities = World.GetEntities();

	// --- 摆一个普通学院、一个**特色**圣地 ---
	const FDistrictHandle Campus = XWBuildTest::Place(World, City, EDistrictType::Campus);
	const FDistrictHandle UniqueHoly = XWBuildTest::Place(
		World, City, EDistrictType::HolySite, EBuildTrack::Miracle);

	if (!Campus.IsSet() || !UniqueHoly.IsSet())
	{
		AddError(TEXT("区域放不下，测试无法进行"));
		return false;
	}

	// ⭐ 把神迹圣地标成本文明的特色区域，承载「犹格」这条途径
	const FName YogPathway = TEXT("Pathway.Yog");
	Districts.Find(UniqueHoly)->Pathway = YogPathway;

	TestTrue(TEXT("特色区域应当认得出自己"),
		Districts.Find(UniqueHoly)->IsUniqueDistrict());
	TestFalse(TEXT("普通学院不是特色区域"),
		Districts.Find(Campus)->IsUniqueDistrict());

	// 都盖上能提供专家槽位的楼
	Districts.AddBuilding(Campus, TEXT("Library"));
	Districts.AddBuilding(UniqueHoly, TEXT("MiracleSanctum"));

	TestTrue(TEXT("★ 图书馆应提供专家槽位"),
		Districts.GetSpecialistSlots(Campus) > 0);
	TestTrue(TEXT("★ 神迹圣所应提供专家槽位"),
		Districts.GetSpecialistSlots(UniqueHoly) > 0);

	const FCity* CityData = World.GetCities().Find(City);
	if (CityData->Citizens.Num() < 2)
	{
		AddError(TEXT("市民不足 2 人"));
		return false;
	}
	const FPersonHandle Scholar = CityData->Citizens[0];
	const FPersonHandle Acolyte = CityData->Citizens[1];

	// --- ⭐⭐ 普通区域的专家**不影响途径** ---
	{
		TestTrue(TEXT("派人进学院当专家"),
			Districts.AssignSpecialist(Campus, Scholar, Entities));

		const FPerson* Person = Entities.FindPerson(Scholar);
		TestTrue(
			TEXT("★★ 普通区域的专家不该被挂上任何途径 ——"
				 "少了这条判断，随便进个学院也能推途径，整条 BD 设计就塌了"),
			Person->TrainingPathway.IsNone());
	}

	// --- ⭐⭐ 特色区域的专家**会**挂上途径 ---
	{
		TestTrue(TEXT("派人进特色圣地当专家"),
			Districts.AssignSpecialist(UniqueHoly, Acolyte, Entities));

		const FPerson* Person = Entities.FindPerson(Acolyte);
		TestEqual(TEXT("★★ 特色区域的专家应当开始培养该区域承载的途径"),
			Person->TrainingPathway, YogPathway);

		AddInfo(FString::Printf(TEXT("    %s 在特色圣地当专家，正在走途径 %s"),
			*Person->Name, *YogPathway.ToString()));
	}

	// --- ⭐ 一个人只能在一个地方当专家 ---
	{
		// ⚠️ 学院只有 1 个槽位（图书馆给的），先把占着的人撤下来 ——
		//    否则这里测到的是"槽位满了"，而不是"改派"。
		TestTrue(TEXT("先把学院里的人撤下来"),
			Districts.RemoveSpecialist(Campus, Scholar, Entities));

		TestTrue(TEXT("把他改派到学院"),
			Districts.AssignSpecialist(Campus, Acolyte, Entities));

		TestFalse(TEXT("★ 原来的特色圣地里不该还留着他"),
			Districts.Find(UniqueHoly)->Specialists.Contains(Acolyte));

		const FPerson* Person = Entities.FindPerson(Acolyte);
		TestTrue(TEXT("★★ 改派到普通区域后，途径培养应当停止"),
			Person->TrainingPathway.IsNone());
	}

	// --- 槽位满了就派不进去 ---
	{
		const int32 Slots = Districts.GetSpecialistSlots(Campus);
		int32 Assigned = Districts.Find(Campus)->Specialists.Num();

		for (FPersonHandle Citizen : CityData->Citizens)
		{
			if (Assigned >= Slots) { break; }
			if (Districts.AssignSpecialist(Campus, Citizen, Entities))
			{
				++Assigned;
			}
		}

		TestEqual(TEXT("★ 空位应当用完"), Districts.GetFreeSpecialistSlots(Campus), 0);

		// 再找一个没上岗的人
		FPersonHandle Spare;
		for (FPersonHandle Citizen : CityData->Citizens)
		{
			if (!Districts.GetSpecialistDistrict(Citizen).IsSet())
			{
				Spare = Citizen;
				break;
			}
		}
		if (Spare.IsSet())
		{
			TestFalse(TEXT("★ 槽位满了就派不进去"),
				Districts.AssignSpecialist(Campus, Spare, Entities));
		}
	}

	// --- ⭐ 拆掉提供槽位的楼，超编的专家要被撤下来 ---
	{
		Districts.RemoveBuilding(Campus, TEXT("Library"));

		TestEqual(TEXT("★ 拆掉图书馆后学院不该还有专家槽位"),
			Districts.GetSpecialistSlots(Campus), 0);
		TestEqual(TEXT("★★ 超编的专家必须被撤下来，不能留在不存在的槽位上"),
			Districts.Find(Campus)->Specialists.Num(), 0);
	}

	// --- ⭐⭐ 培养履历是历史，不该因为离岗而消失 ---
	{
		FPerson* Person = Entities.FindPerson(Acolyte);
		Person->PathwayHistory.Add(YogPathway);

		Districts.AssignSpecialist(UniqueHoly, Acolyte, Entities);
		Districts.RemoveSpecialist(UniqueHoly, Acolyte, Entities);

		TestEqual(TEXT("★★ 离岗会停止积累，但**已写进履历的段落不会消失**"),
			Entities.FindPerson(Acolyte)->PathwayHistory.Num(), 1);
		TestEqual(TEXT("★ 履历里记的是那条途径"),
			Entities.FindPerson(Acolyte)->GetLatestPathway(), YogPathway);
	}

	return true;
}



// ---------------------------------------------------------------------------
// 4. ⭐⭐ 宫殿：建城就有，带安抚物格子
// ---------------------------------------------------------------------------
/**
 * ⚠️ 这组测试是**补上一个真实事故**才写的：
 *    宫殿从"首都的隐式产出加成"改成一栋真实建筑之后，
 *    旧的隐式加成没删干净，产出被**算了两遍** ——
 *    而当时 90 项测试全绿，因为**没有人断言过宫殿的精确产出**。
 *
 *    教训：改"某个东西从哪来"的时候，光看测试红不红是不够的 ——
 *    要专门断言**精确值**，否则重复计算永远不会被发现。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPalaceTest,
	"XW.Building.Palace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPalaceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWBuildTest::BuildWorldWithCity(World);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，测试无法进行"));
		return false;
	}

	const FCity* CityData = World.GetCities().Find(City);
	TestTrue(TEXT("★ 第一座城应当是首都"), CityData->bIsCapital);

	// --- ⭐ 城市中心应当是一个**真的区域**，且上面有宫殿 ---
	const FDistrictHandle Center =
		World.GetDistricts().GetDistrictAt(CityData->CenterTile);
	TestTrue(TEXT("★★ 城市中心应当是一个真的区域（宫殿要挂在上面）"), Center.IsSet());

	const FDistrict* CenterDistrict = World.GetDistricts().Find(Center);
	TestEqual(TEXT("★ 它的类型是城市中心"),
		(int32)CenterDistrict->Type, (int32)EDistrictType::CityCenter);
	TestTrue(TEXT("★★ 建城时首都就应该有宫殿"),
		CenterDistrict->HasActiveBuilding(TEXT("Palace")));

	// --- ⭐ 城市中心不占人口名额 ---
	TestFalse(TEXT("★★ 城市中心不占人口名额"),
		IsSpecialtyDistrict(EDistrictType::CityCenter));
	TestEqual(TEXT("★ 所以专业区域计数应当还是 0"),
		World.GetDistricts().GetDistrictCount(City), 0);

	// --- ⭐⭐ 宫殿的产出只能算一遍 ---
	{
		const FBuildingDef* Palace = XWBuilding::Find(TEXT("Palace"));
		if (!Palace)
		{
			AddError(TEXT("建筑表里没有宫殿"));
			return false;
		}

		const FYields BuildingYields = World.GetDistricts().GetCityBuildingYields(City);

		TestEqual(
			TEXT("★★ 建筑汇总里宫殿的金币只能出现**一次** ——"
				 "改成真实建筑后旧的隐式加成没删干净，就会算两遍"),
			BuildingYields.Get(EYieldType::Gold),
			Palace->Yields.Get(EYieldType::Gold), 0.01f);

		// --- ⭐ 城市总产出里，宫殿那一份同样只算一遍 ---
		//
		//   ⚠️⚠️ 这里以前是把总产出**写死**比 `宫殿的金币`（5）——
		//      ⭐ M8.7-R 给**城市中心**加了 ⏳ 基础税基（2 金币）之后，
		//      总产出变成 7，⚠️ 断言当场红了。
		//   ⭐⭐ 但它想断的是「**只算一遍**」，不是「等于 5」——
		//      ⚠️ 所以期望值要**从内容表算出来**，别再写死一个数：
		//      写死的话，每动一次内容就要有人记得回来改这个 5。
		const FYields CityYields = World.ComputeCityYields(City);
		const float CenterBase =
			XWDistrict::GetBaseYields(EDistrictType::CityCenter, EBuildTrack::Normal)
				.Get(EYieldType::Gold);

		TestEqual(TEXT("★★ 城市总产出里的金币同样只算一遍（宫殿 + 城市中心税基）"),
			CityYields.Get(EYieldType::Gold),
			Palace->Yields.Get(EYieldType::Gold) + CenterBase, 0.01f);

		AddInfo(FString::Printf(TEXT("    宫殿产出 %s"), *Palace->Yields.ToString()));
	}

	// --- ⭐⭐ 安抚物格子 ---
	{
		const int32 Slots = World.GetDistricts().GetCityAppeasementSlots(City);
		TestTrue(TEXT("★★ 宫殿应当提供安抚物格子"), Slots > 0);

		AddInfo(FString::Printf(TEXT("    宫殿安抚物格子 %d 个，城里现有安抚物 %d 件"),
			Slots, XWItems::CountStoredIn(World, City)));

		const float Capacity =
			World.GetDistricts().GetCityDivinityCapacity(City, World.GetCities(), &World);
		TestTrue(TEXT("★★ 放在格子里的安抚物应当提供神性载量"), Capacity > 0.0f);

		// --- ⭐⭐ 超出格子数的安抚物**不提供载量** ---
		{
			FCity* Mutable = World.GetCities().Find(City);
			const int32 Before = XWItems::CountStoredIn(World, City);

			// 塞到远超格子数
			for (int32 Index = 0; Index < Slots + 5; ++Index)
			{
				// ⭐ M7.6：造进城市国库 —— ⚠️ 不再往 FCity 的数组里塞
				FItemInstance Item = XWAppeasement::MakeAbsorber(1.5f);
				Item.StoredReason = World.GetReasonPool().Withdraw(0.0f);
				XWItems::PlaceInstance(World, MoveTemp(Item),
					FItemLocation::InCity(City));
			}

			const float After =
				World.GetDistricts().GetCityDivinityCapacity(City,
					World.GetCities(), &World);

			// --- ⭐⭐ 载量被**格子数**卡住，而不是随安抚物件数线性涨 ---
			//
			//   ⚠️⚠️ 这里以前写的是 `PerItem × Slots` —— ⭐ 那默认了
			//      「城里每一件都是吸收型」。⚠️ M8.8-4 之后新城送的是**混合**的
			//      （一半吸收型撑城、⭐ 一半扩容型进人的背包撑晋升），
			//      ⭐⭐ 而扩容型**不给** `DivinityCapacity` —— 断言当场红。
			//
			//   ⭐ 期望值改成**按前 N 件实际算** —— ⚠️ 这不是把断言调绿：
			//      ⭐⭐ 它仍然独立地重算了一遍规则（生产代码走的是另一条路径），
			//      而且**守的性质没变**：多出格子的那几件一点载量都不给。
			float Expected = 0.0f;
			{
				TArray<FItemHandle> Stock;
				XWItems::GetStoredIn(World, City, Stock);

				const int32 Counted = FMath::Min(Slots, Stock.Num());
				for (int32 Index = 0; Index < Counted; ++Index)
				{
					Expected += XWItems::GetEffect(World, Stock[Index],
						EItemEffect::DivinityCapacity);
				}
			}

			TestEqual(
				TEXT("★★ 神性载量被**格子数**卡住 ——"
					 "不是「安抚物越多越好」，多出来的没地方放"),
				After, Expected, 0.01f);

			// ★★ ⭐ 而且**塞了 Slots+5 件之后仍然没超过上限** ——
			//    ⚠️ 这一条才是「卡住」的实质，⭐ 上面那条只是算得对不对
			TestTrue(
				TEXT("★★ 堆到远超格子数之后，载量仍然不超过「格子数 × 单件上限」"),
				After <= 1.5f * (float)Slots + 0.01f);

			AddInfo(FString::Printf(
				TEXT("    安抚物从 %d 件堆到 %d 件，但载量只认 %d 个格子：%.1f"),
				Before, XWItems::CountStoredIn(World, City), Slots, After));
		}
	}

	// --- ⭐ 非首都没有宫殿 ---
	//     ⏳ 目前测试世界只建一座城，这条等多城之后再补。

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
