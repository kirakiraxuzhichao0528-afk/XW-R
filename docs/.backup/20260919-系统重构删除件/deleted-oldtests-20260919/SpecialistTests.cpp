// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/SpecialistTypes.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 专家岗补债 · 特色区域 · 神性从神那里扣（M6.3-2a / 2b / 2c）
 * ============================================================================
 *
 * ⚠️⚠️ **2a 是补债，不是新功能。**
 *
 *   `SpecialistSlots` / `Specialists` / `AssignSpecialist` 从 M3.3 就都在了，
 *   ⭐ 但**产出结算里一次都没出现过专家**，而 `AssignSpecialist`
 *      **只被 `BuildingTests` 调过** —— 游戏里没有任何东西会派人上岗。
 *
 *   ⚠️ 于是整个专家岗系统从 M3.3 起**一次都没运转过**，而且**不报错**：
 *      症状只是"派人上岗好像没什么用"。
 *   ⭐⭐ 这是「系统不报错地关着」的第六、七例。
 *
 * ⚠️ 所以这里的测试特意去查**它真的转起来了**，而不只是 API 存在。
 * ============================================================================
 */

namespace XWSpecTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260906)
	{
		FMapGenParams Params;
		Params.Seed = Seed;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 4;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 3);
		World.StartGame();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 专家产出照抄真文明6
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSpecialistYieldTest,
	"XW.Specialist.Yields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSpecialistYieldTest::RunTest(const FString& Parameters)
{
	using ED = EDistrictType;
	using EY = EYieldType;

	auto Check = [this](ED District, EY Yield, float Expected, const TCHAR* What)
	{
		TestEqual(FString::Printf(TEXT("★ %s"), What),
			XWSpecialist::GetYieldPerSpecialist(District).Get(Yield), Expected, 0.001f);
	};

	// ⭐ 真文明6 数值（已核实，非记忆）
	Check(ED::Campus,         EY::Science,    2.0f, TEXT("学院：科学家 +2 科技"));
	Check(ED::HolySite,       EY::Faith,      2.0f, TEXT("圣地：祭司 +2 信仰"));
	Check(ED::TheaterSquare,  EY::Culture,    2.0f, TEXT("剧院广场：艺术家 +2 文化"));
	Check(ED::CommercialHub,  EY::Gold,       4.0f, TEXT("商业中心：商人 +4 金币"));
	Check(ED::IndustrialZone, EY::Production, 2.0f, TEXT("工业区：工程师 +2 生产力"));
	Check(ED::Harbor,         EY::Food,       1.0f, TEXT("港口：船长 +1 食物"));
	Check(ED::Harbor,         EY::Gold,       2.0f, TEXT("港口：船长 +2 金币"));
	Check(ED::Encampment,     EY::Production, 1.0f, TEXT("军营：指挥官 +1 生产力"));
	Check(ED::Encampment,     EY::Gold,       2.0f, TEXT("军营：指挥官 +2 金币"));

	// ⭐ 本作独有
	Check(ED::DivineCloister, EY::Divinity,   2.0f, TEXT("神性回廊：承神者 +2 神性"));

	// --- ⚠️⚠️ **没有伟人点数** ---
	//     ⭐ 顺带核实到：文明6 的专家**本来就不给**伟人点数
	//        （那些点数来自区域与建筑本身）。而本作连伟人概念都没有（L4-3）——
	//     ⚠️ 所以这条是「确保别顺手把它抄进来」。
	{
		bool bHasGreatPersonYield = false;
		for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
		{
			const FString Name = GetYieldName((EYieldType)Index);
			if (Name.Contains(TEXT("伟人"))) { bHasGreatPersonYield = true; }
		}
		TestFalse(TEXT("★★ 产出类型里根本不该有「伟人点数」这一项（L4-3 天使体系替代伟人）"),
			bHasGreatPersonYield);
	}

	// --- ⚠️ 不收专家的区域必须**产出为零** ---
	//     ⭐ 「收不收专家」与「有没有产出」必须同源，
	//     ⚠️ 否则会出现"能派人上岗但什么都不给"，而那**不报错**。
	{
		TestFalse(TEXT("★ 水渠不收专家"), XWSpecialist::AcceptsSpecialists(ED::Aqueduct));
		TestTrue (TEXT("★ 水渠的专家产出为零"),
			XWSpecialist::GetYieldPerSpecialist(ED::Aqueduct).IsZero());

		TestTrue(TEXT("★★ 收专家的区域必然有产出"),
			XWSpecialist::AcceptsSpecialists(ED::Campus));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⚠️⚠️ 补债：专家真的有产出，AI 真的会派人
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSpecialistDebtTest,
	"XW.Specialist.Debt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSpecialistDebtTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSpecTest::Build(World);

	// --- 种一座城 + 一个学院 + 一栋楼（楼才给专家位）---
	FCityHandle City;
	FDistrictHandle Campus;
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
			if (!Data || Data->People.Num() == 0) { continue; }

			const TArray<FPersonHandle> People = Data->People;
			for (FPersonHandle Candidate : People)
			{
				const FPerson* At = World.GetEntities().FindPerson(Candidate);
				if (!At || !At->IsOnMap()) { continue; }

				const int32 Site = At->TileIndex;
				for (FPersonHandle Other : People)
				{
					if (Other != Candidate) { World.PlacePersonAt(Other, Site); }
				}
				City = World.FoundCityAt(Site, Civ, TEXT("专家测试城"));
				if (City.IsSet()) { break; }
			}
			if (City.IsSet()) { break; }
		}
	}
	if (!TestTrue(TEXT("先得有一座城"), City.IsSet())) { return false; }

	// 在城边找一格建学院
	{
		const FCity* Data = World.GetCities().Find(City);
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Data->CenterTile, Neighbors);

		for (int32 Tile : Neighbors)
		{
			Campus = World.GetDistricts().PlaceDistrict(City, Tile,
				EDistrictType::Campus, EBuildTrack::Normal,
				World.GetCities(), World.GetMap(), World.GetGrid(),
				World.DistrictParams);
			if (Campus.IsSet()) { break; }
		}
	}
	if (!TestTrue(TEXT("先得有一个学院"), Campus.IsSet())) { return false; }

	// ⚠️ 专家位来自**建筑**，光有区域是 0 个位
	TestEqual(TEXT("★ 空学院没有专家位（位子来自建筑）"),
		World.GetDistricts().GetSpecialistSlots(Campus), 0);

	World.GetDistricts().AddBuilding(Campus, TEXT("Library"));
	const int32 Slots = World.GetDistricts().GetSpecialistSlots(Campus);
	if (!TestTrue(TEXT("盖了楼就该有专家位"), Slots > 0)) { return false; }

	// --- ⭐⭐ 派一个人上岗，产出**必须**变多 ---
	{
		const FYields Before = World.ComputeCityYields(City);

		const FCity* Data = World.GetCities().Find(City);
		if (!TestTrue(TEXT("城里得有人"), Data->Citizens.Num() > 0)) { return false; }

		const bool bAssigned = World.GetDistricts().AssignSpecialist(
			Campus, Data->Citizens[0], World.GetEntities());
		if (!TestTrue(TEXT("应当能派上岗"), bAssigned)) { return false; }

		const FYields After = World.ComputeCityYields(City);

		AddInfo(FString::Printf(TEXT("    上岗前后：科技 %.1f → %.1f｜信仰 %.1f → %.1f"),
			Before.Get(EYieldType::Science), After.Get(EYieldType::Science),
			Before.Get(EYieldType::Faith), After.Get(EYieldType::Faith)));

		// ⚠️⚠️ 这一条就是**债本身**：在 M6.3-2a 之前，
		//    上岗对城市产出**没有任何影响** —— 占着一个人，什么都不给。
		TestEqual(
			TEXT("★★ 上岗真的产出了 +2 科技 —— ⚠️ 在这之前上岗是**纯亏**"),
			After.Get(EYieldType::Science),
			Before.Get(EYieldType::Science) + 2.0f, 0.001f);

		// ⭐ 本作独有：每个专家额外给信仰（顶替伟人点数的位置）
		TestEqual(TEXT("★★ 每个专家额外给信仰"),
			After.Get(EYieldType::Faith),
			Before.Get(EYieldType::Faith) + World.SpecialistParams.FaithPerSpecialist,
			0.001f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⚠️⚠️ AI 真的会往岗位上派人（不只是 API 存在）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSpecialistStaffingTest,
	"XW.Specialist.Staffing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSpecialistStaffingTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSpecTest::Build(World);

	// 种城
	FCityHandle City;
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle Civ : Civs)
		{
			const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
			if (!Data || Data->People.Num() == 0) { continue; }

			const TArray<FPersonHandle> People = Data->People;
			for (FPersonHandle Candidate : People)
			{
				const FPerson* At = World.GetEntities().FindPerson(Candidate);
				if (!At || !At->IsOnMap()) { continue; }
				const int32 Site = At->TileIndex;
				for (FPersonHandle Other : People)
				{
					if (Other != Candidate) { World.PlacePersonAt(Other, Site); }
				}
				City = World.FoundCityAt(Site, Civ, TEXT("派人测试城"));
				if (City.IsSet()) { break; }
			}
			if (City.IsSet()) { break; }
		}
	}
	if (!TestTrue(TEXT("先得有一座城"), City.IsSet())) { return false; }

	// 建学院 + 图书馆，再把人口撑起来
	{
		const FCity* Data = World.GetCities().Find(City);
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Data->CenterTile, Neighbors);
		for (int32 Tile : Neighbors)
		{
			const FDistrictHandle D = World.GetDistricts().PlaceDistrict(City, Tile,
				EDistrictType::Campus, EBuildTrack::Normal, World.GetCities(),
				World.GetMap(), World.GetGrid(), World.DistrictParams);
			if (D.IsSet())
			{
				World.GetDistricts().AddBuilding(D, TEXT("Library"));
				break;
			}
		}
	}

	TestEqual(TEXT("一开始没有人在岗"),
		World.GetDistricts().GetCitySpecialistCount(City), 0);

	// ⚠️ 人口要够 —— AI 会留 `MinimumTileWorkers` 个人种地
	World.MinimumTileWorkers = 0;

	// --- ⭐⭐ 跑几回合，AI 应当**真的**把人派上去 ---
	for (int32 Turn = 0; Turn < 5; ++Turn)
	{
		World.AdvanceTurn();
	}

	const int32 Staffed = World.GetDistricts().GetCitySpecialistCount(City);
	AddInfo(FString::Printf(TEXT("    5 回合后在岗人数：%d"), Staffed));

	// ⚠️⚠️ 这一条就是那笔债：在 M6.3-2a 之前，`AssignSpecialist`
	//    **只被测试调过** —— 游戏里没有任何东西会派人上岗，
	//    ⭐ 而这**不报错**：整个专家岗系统安静地关着。
	TestTrue(
		TEXT("★★ AI 真的会往岗位上派人 —— ⚠️ 在这之前只有测试会调 AssignSpecialist"),
		Staffed > 0);

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 八个特色区域
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWUniqueDistrictTest,
	"XW.Specialist.UniqueDistrict",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWUniqueDistrictTest::RunTest(const FString& Parameters)
{
	const TArray<FPathwayDef>& All = XWPantheonContent::GetPathways();

	// --- ⭐ 配全的途径都有特色区域，且**替换的区域各不相同** ---
	//
	//   ⚠️⚠️ 用户 2026-09-04 更正：「文明6 的特色区域是**所有区域都有的**」——
	//      ⭐ 我先前把八个都塞进圣地，是抄错了。
	//
	//   ⚠️ M6.6 起表里有**⏳占位途径**（只配了名字）——
	//      ⭐ 对它们要断言的是"**真的还没配**"，而不是跳过：
	//         配了一半的占位比全空更难发现。
	{
		TSet<int32> Replaced;
		int32 Authored = 0;

		for (const FPathwayDef& Def : All)
		{
			if (Def.bContentStub)
			{
				TestTrue(
					FString::Printf(
						TEXT("★★ 「%s」是⏳占位途径 —— 特色区域**应当还是空的**"),
						*Def.DisplayName),
					Def.UniqueDistrictName.IsEmpty());
				continue;
			}

			++Authored;

			TestFalse(FString::Printf(TEXT("★ 「%s」要有特色区域"), *Def.DisplayName),
				Def.UniqueDistrictName.IsEmpty());

			Replaced.Add((int32)Def.ReplacesDistrict);

			// --- ⭐⭐⭐ M8.7-6：断的口径**换了一条**（2026-09-09）---
			//
			//   ⚠️ 旧断言是「特色区域要覆盖**不同**的标准区域」。
			//   ⭐⭐ 它一直是绿的，⚠️⚠️ **却什么都没保住** ——
			//      因为四条途径挂在了**不收专家的区域**上
			//      （自然保护区 / 水渠 / 邻里 / 娱乐中心），
			//      ⭐ 而「沐浴神恩必须在特色区域上岗」对它们永远不成立。
			//
			//   ⭐⭐ **覆盖不重复没有意义；收不收专家才决定这条途径通不通。**
			//   ⚠️ 专家位在文明6 里来自**建筑**，⭐ 而那四种区域的建筑
			//      都不给 Citizen slot —— 这是真文明6 的规则，不是本作的选择。
			TestTrue(
				FString::Printf(
					TEXT("★★★ 「%s」替换的「%s」**必须收专家** —— "
						 "⚠️ 不收的话这条途径一个人都沐浴不了神恩"),
					*Def.UniqueDistrictName,
					GetDistrictTypeName(Def.ReplacesDistrict)),
				XWSpecialist::AcceptsSpecialists(Def.ReplacesDistrict));

			AddInfo(FString::Printf(TEXT("    %s（%s）→ 替换 %s%s"),
				*Def.UniqueDistrictName, *Def.DisplayName,
				GetDistrictTypeName(Def.ReplacesDistrict),
				XWSpecialist::AcceptsSpecialists(Def.ReplacesDistrict)
					? TEXT("") : TEXT("   ⚠️ 不收专家！")));
		}

		// ⭐ 允许重复之后，只断「至少覆盖到几种」—— ⚠️ 全挤在一种上也是病
		TestTrue(
			FString::Printf(
				TEXT("★★ 配全的 %d 条途径至少铺开到 3 种标准区域上（实际 %d 种）"),
				Authored, Replaced.Num()),
			Replaced.Num() >= 3);
	}

	// --- ⭐ 世界层：名字与成本 ---
	{
		FXWWorld World;
		XWSpecTest::Build(World);

		FGodHandle GodHandle;
		World.GetGods().ForEachGod(
			[&GodHandle](FGodHandle Handle, const FGod& God)
			{
				if (!GodHandle.IsSet() && God.BelieverCivilization.IsSet()
					&& !God.bIsPlayerGod)
				{
					GodHandle = Handle;
				}
			});
		if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

		const FGod* God = World.GetGods().Find(GodHandle);
		const FCivilizationHandle Civ = God->BelieverCivilization;
		const FPathwayDef* Def = XWPantheonContent::FindPathway(God->Pathway);
		if (!TestNotNull(TEXT("途径定义要找得到"), Def)) { return false; }

		// ⭐ 它的特色区域用途径的名字
		TestEqual(TEXT("★★ 这个文明看到的是**特色区域的名字**"),
			World.GetDistrictNameFor(Civ, Def->ReplacesDistrict),
			Def->UniqueDistrictName);

		// ⚠️ 别的区域仍用标准名
		const EDistrictType Other = (Def->ReplacesDistrict == EDistrictType::Campus)
			? EDistrictType::HolySite : EDistrictType::Campus;
		TestEqual(TEXT("★ 别的区域仍是标准名"),
			World.GetDistrictNameFor(Civ, Other), FString(GetDistrictTypeName(Other)));

		// --- ⭐⭐ **成本减半**（真文明6 规则：拉夫拉 27 vs 圣地 54）---
		const float Unique = World.GetDistrictCostFor(Civ, Def->ReplacesDistrict,
			EBuildTrack::Normal);
		const float Standard = World.GetDistrictCostFor(Civ, Other, EBuildTrack::Normal);

		AddInfo(FString::Printf(TEXT("    %s %.0f vs 标准区域 %.0f"),
			*Def->UniqueDistrictName, Unique, Standard));

		TestEqual(TEXT("★★ 特色区域生产力成本**减半**"), Unique, Standard * 0.5f, 0.001f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐⭐ 神性从神那里扣 —— 神空了收入就断
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWDivinityFromGodTest,
	"XW.Specialist.DivinityFromGod",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWDivinityFromGodTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSpecTest::Build(World);

	FGodHandle GodHandle;
	World.GetGods().ForEachGod(
		[&GodHandle](FGodHandle Handle, const FGod& God)
		{
			if (!GodHandle.IsSet() && God.BelieverCivilization.IsSet() && !God.bIsPlayerGod)
			{
				GodHandle = Handle;
			}
		});
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FCivilizationHandle Civ =
		World.GetGods().Find(GodHandle)->BelieverCivilization;

	// 种一座城 + 一个神性回廊（它有基础神性产出）
	{
		const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
		const TArray<FPersonHandle> People = Data->People;
		FCityHandle City;
		for (FPersonHandle Candidate : People)
		{
			const FPerson* At = World.GetEntities().FindPerson(Candidate);
			if (!At || !At->IsOnMap()) { continue; }
			const int32 Site = At->TileIndex;
			for (FPersonHandle Other : People)
			{
				if (Other != Candidate) { World.PlacePersonAt(Other, Site); }
			}
			City = World.FoundCityAt(Site, Civ, TEXT("神性测试城"));
			if (City.IsSet()) { break; }
		}
		if (!TestTrue(TEXT("先得有一座城"), City.IsSet())) { return false; }

		const FCity* CityData = World.GetCities().Find(City);
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(CityData->CenterTile, Neighbors);

		// ⚠️⚠️ 建不成就**当场失败**，别静默继续 ——
		//    ⭐ 静默继续的话，后面"没有神性收入"会看起来像实现的 bug，
		//       其实是测试自己没把场面搭起来。
		FDistrictHandle Cloister;
		EDistrictPlacementResult LastWhy = EDistrictPlacementResult::Ok;
		for (int32 Tile : Neighbors)
		{
			LastWhy = World.GetDistricts().CanPlaceDistrict(City, Tile,
				EDistrictType::DivineCloister, EBuildTrack::Miracle, World.GetCities(),
				World.GetMap(), World.GetGrid(), World.DistrictParams);

			Cloister = World.GetDistricts().PlaceDistrict(City, Tile,
				EDistrictType::DivineCloister, EBuildTrack::Miracle, World.GetCities(),
				World.GetMap(), World.GetGrid(), World.DistrictParams);
			if (Cloister.IsSet()) { break; }
		}

		if (!TestTrue(
			FString::Printf(TEXT("测试要自己把神性回廊建出来（最后一次不行的原因：%s）"),
				GetPlacementResultName(LastWhy)),
			Cloister.IsSet()))
		{
			return false;
		}
	}

	// --- ⭐⭐ 神有神性时：收入进来，神身上少掉同样多 ---
	{
		World.GetGods().Find(GodHandle)->Divinity = 500.0f;
		const float GodBefore = World.GetGods().Find(GodHandle)->Divinity;
		const float BankBefore =
			World.GetEntities().FindCivilization(Civ)->Treasury.Values[(int32)EYieldType::Divinity];

		World.AdvanceTurn();

		const float GodAfter = World.GetGods().Find(GodHandle)->Divinity;
		const float BankAfter =
			World.GetEntities().FindCivilization(Civ)->Treasury.Values[(int32)EYieldType::Divinity];

		const float Gained = BankAfter - BankBefore;
		const float Lost = GodBefore - GodAfter;

		AddInfo(FString::Printf(TEXT("    国库 +%.1f 神性｜神身上 -%.1f"), Gained, Lost));

		if (TestTrue(TEXT("这一回合该有神性收入"), Gained > 0.0f))
		{
			// ⚠️⚠️ 神性**不再凭空生成** —— 进国库多少，神身上就少多少
			TestEqual(
				TEXT("★★ 进国库的神性**正是从神身上扣掉的那些** —— 不再凭空生成"),
				Lost, Gained, 0.01f);
		}
	}

	// --- ⚠️⚠️ 神散空了 → 收入**真的断了** ---
	{
		World.GetGods().Find(GodHandle)->Divinity = 0.0f;

		// ⚠️⚠️ **这条断言测的是「收入」，不是「余额」**（2026-09-08 修）。
		//
		//   ⭐ 原来直接比 `BankAfter == BankBefore` —— ⚠️ 那只在
		//      **没有任何东西花神性**时才等价。
		//   ⚠️⚠️ 2026-09-08 把理性容量从 12 抬到 300 之后，
		//      ⭐ 人**终于装得下神性了**，⭐⭐ 于是养成 planner 开始真的喂 ——
		//      国库当回合从 10 掉到 5，⚠️ 断言当场变红。
		//
		//   ⭐ 那**不是收入没断**，是**余额被花掉了** —— 两回事。
		//      ⚠️ 所以这里先关掉喂食，⭐ 让这一回合只剩"收入"这一项。
		World.AscensionParams.bEnabled = false;

		const float BankBefore =
			World.GetEntities().FindCivilization(Civ)->Treasury.Values[(int32)EYieldType::Divinity];
		World.AdvanceTurn();
		const float BankAfter =
			World.GetEntities().FindCivilization(Civ)->Treasury.Values[(int32)EYieldType::Divinity];

		AddInfo(FString::Printf(TEXT("    神散空之后：国库神性 %.1f → %.1f"),
			BankBefore, BankAfter));

		// ⭐ 用户 2026-09-04：「从神那里来的神性就空了，
		//    也就是信仰不能换神性了，需要其他途径获取」
		TestEqual(
			TEXT("★★ 神散空之后神性收入**真的断了** —— "
				 "⏳ 其他获取途径后期设计，在那之前空了就是真的空了"),
			BankAfter, BankBefore, 0.001f);

		// ⚠️ 而且不会把神扣成负数
		TestTrue(TEXT("★ 神的神性不会被扣成负数"),
			World.GetGods().Find(GodHandle)->Divinity >= 0.0f);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
