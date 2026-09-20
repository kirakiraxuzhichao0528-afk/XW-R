// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Progress/ProgressTree.h"
#include "World/ImprovementTypes.h"
#include "World/ImprovePlanner.h"
#include "World/Improving.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 改良设施（M5.2）
 * ============================================================================
 *
 * ⭐⭐ 最要紧的两条：
 *
 *   1. **人走了就停，但进度留在地块上**。
 *      进度挂在人身上的话，"人带着进度跑到别处去建"会自然发生 ——
 *      而那听起来荒唐，实现起来却是默认行为。
 *
 *   2. **`EUnlockType::Improvement` 是最后一条接上的解锁**。
 *      在此之前它和 District/Building/BuildTrack 一样，
 *      在整个代码库里除了取名字之外一次都没被查过。
 *      ⚠️ 而"根本没在查"和"查了并通过"长得一模一样 ——
 *         所以必须有一条断言它**真的会拦人**。
 * ============================================================================
 */

namespace XWImpTest
{
	struct FSetup
	{
		FCivilizationHandle Civ;
		FCityHandle City;
		FPersonHandle Worker;
	};

	static bool Build(FXWWorld& World, FSetup& Out, int32 Seed = 20260901)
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
		if (Civs.Num() == 0) { return false; }
		Out.Civ = Civs[0];

		const FCivilization* CivData = World.GetEntities().FindCivilization(Out.Civ);
		if (CivData->People.Num() < 4) { return false; }

		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}
		Out.City = World.FoundCityAt(Site, Out.Civ, TEXT("改良测试城"));
		if (!Out.City.IsSet()) { return false; }

		// ⚠️ 建城会把参与建城的人变成市民，所以用**没参与**的那一个当工人
		Out.Worker = CivData->People[3];
		return true;
	}

	/**
	 * ⭐ 在领土里挑一块空地，**把指定资源摆上去**。
	 *
	 * ⚠️ 早先这个测试是"在地图上找一块带铁的丘陵"，结果这个种子的首都
	 *    七格地里既没有丘陵也没有战略资源 —— 整段测试直接放弃了。
	 *
	 *    ⭐ 测试不该指望地图刚好给它想要的东西。自己摆，
	 *       于是它验的是**规则**，而不是"这个种子运气好不好"。
	 *
	 * ⭐ 摆了资源之后地形限制会被放行（有对应资源时可以建）——
	 *    与文明6 一致：山羊长在丘陵上，牧场就能建在丘陵上。
	 */
	static int32 PlantResource(FXWWorld& World, FCityHandle City, FName ResourceName)
	{
		const FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return INDEX_NONE; }

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (Tile.Resource.IsValid()) { continue; }
			if (Tile.Improvement.IsValid()) { continue; }
			if (World.GetDistricts().HasDistrictAt(TileIndex)) { continue; }
			if (IsWaterTerrain(Tile.Terrain)) { continue; }

			World.GetMapMutable().SetResource(TileIndex,
				XWResources::FindId(ResourceName));
			return TileIndex;
		}
		return INDEX_NONE;
	}

	/** 在这座城的领土里找一块能建这种改良的空地 */
	static int32 FindSite(const FXWWorld& World, FCityHandle City, FName ImprovementId)
	{
		const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
		const FCity* CityData = World.GetCities().Find(City);
		if (!Def || !CityData) { return INDEX_NONE; }

		for (int32 TileIndex : CityData->OwnedTiles)
		{
			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (Tile.Improvement.IsValid()) { continue; }
			if (World.GetDistricts().HasDistrictAt(TileIndex)) { continue; }
			if (!Def->MatchesTerrain(Tile.Terrain, Tile.Feature, Tile.Elevation))
			{
				continue;
			}
			return TileIndex;
		}
		return INDEX_NONE;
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
}


// ---------------------------------------------------------------------------
// 1. ⭐ 改良设施内容表：文明6 真数据
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWImprovementTableTest,
	"XW.Improvement.Table",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWImprovementTableTest::RunTest(const FString& Parameters)
{
	const TArray<FImprovementDef>& All = XWImprovements::GetAll();
	TestTrue(TEXT("★ 改良设施表不该是空的"), All.Num() > 0);

	FString Line;
	for (const FImprovementDef& Def : All)
	{
		Line += FString::Printf(TEXT("%s(%s) "),
			*Def.DisplayName, *Def.Yields.ToString());
	}
	AddInfo(FString::Printf(TEXT("    改良设施 %d 种：%s"), All.Num(), *Line));

	// --- ⭐⭐ 农场**不需要任何科技** —— 查证时抓到的那个错 ---
	{
		const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();

		TestTrue(
			TEXT("★★ 农场在文明6 里**不需要任何科技**（开局就能建）——"
				 "原先写成了「灌溉→农场」，2026-09-01 查证后改的"),
			Trees.FindUnlockingNode(EUnlockType::Improvement, TEXT("Farm")).IsNone());

		// ⭐ 灌溉解锁的是**种植园**
		TestEqual(TEXT("★★ 灌溉解锁的是种植园，不是农场"),
			Trees.FindUnlockingNode(EUnlockType::Improvement, TEXT("Plantation")),
			FName(TEXT("Tech.Irrigation")));

		TestEqual(TEXT("★ 矿山由采矿解锁"),
			Trees.FindUnlockingNode(EUnlockType::Improvement, TEXT("Mine")),
			FName(TEXT("Tech.Mining")));
		TestEqual(TEXT("★ 采石场也由采矿解锁"),
			Trees.FindUnlockingNode(EUnlockType::Improvement, TEXT("Quarry")),
			FName(TEXT("Tech.Mining")));
		TestEqual(TEXT("★ 牧场由畜牧解锁"),
			Trees.FindUnlockingNode(EUnlockType::Improvement, TEXT("Pasture")),
			FName(TEXT("Tech.AnimalHusbandry")));
		TestEqual(TEXT("★ 营地也由畜牧解锁"),
			Trees.FindUnlockingNode(EUnlockType::Improvement, TEXT("Camp")),
			FName(TEXT("Tech.AnimalHusbandry")));
	}

	// --- ⭐ 那几个反直觉的产出 ---
	{
		const FImprovementDef* Camp = XWImprovements::Find(TEXT("Camp"));
		const FImprovementDef* Plantation = XWImprovements::Find(TEXT("Plantation"));
		const FImprovementDef* Mine = XWImprovements::Find(TEXT("Mine"));

		if (!Camp || !Plantation || !Mine)
		{
			AddError(TEXT("找不到营地/种植园/矿山"));
			return false;
		}

		// ⚠️ 营地和种植园给的是**金币**，不是食物/生产力
		// ⚠️⚠️ 2026-09-11 第二次核对：是 **+2** 不是 +1，原先写小了一半
		TestEqual(TEXT("★★ 营地给的是**金币 +2**"),
			Camp->Yields.Get(EYieldType::Gold), 2.0f);
		TestEqual(TEXT("★★ 种植园给的也是**金币 +2**"),
			Plantation->Yields.Get(EYieldType::Gold), 2.0f);
		TestEqual(TEXT("★ 矿山给生产力 +1"),
			Mine->Yields.Get(EYieldType::Production), 1.0f);
	}

	// --- ⚠️ 表里的每一种都必须要么有解锁节点、要么是刻意不设的 ---
	{
		const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();

		// ⭐ 只有农场是刻意不设的（文明6 真行为）
		for (const FImprovementDef& Def : All)
		{
			if (Def.Id == FName(TEXT("Farm"))) { continue; }

			TestFalse(
				FString::Printf(
					TEXT("★★ 改良「%s」必须有节点解锁它 ——"
						 "漏配不会锁死，而是**开局白送**"),
					*Def.DisplayName),
				Trees.FindUnlockingNode(EUnlockType::Improvement, Def.Id).IsNone());
		}
	}

	// --- ⭐ 每种资源最多配一种改良 ---
	{
		TMap<FName, FName> ResourceToImprovement;
		for (const FImprovementDef& Def : All)
		{
			for (FName Resource : Def.ImprovedResources)
			{
				if (const FName* Existing = ResourceToImprovement.Find(Resource))
				{
					AddError(FString::Printf(
						TEXT("★★ 资源「%s」同时被「%s」和「%s」配 ——"
							 "那样 SuggestImprovement 会有两个答案"),
						*Resource.ToString(), *Existing->ToString(),
						*Def.Id.ToString()));
				}
				ResourceToImprovement.Add(Resource, Def.Id);
			}
		}
		AddInfo(FString::Printf(TEXT("    有 %d 种资源配得上改良"),
			ResourceToImprovement.Num()));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 派人去建：解锁、走开就停、进度留在地上
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWImprovingTest,
	"XW.Improvement.Building",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWImprovingTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWImpTest::FSetup Setup;
	if (!XWImpTest::Build(World, Setup))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}

	// ⭐ 自己摆一块铁矿 —— 不指望地图刚好给
	const int32 Site = XWImpTest::PlantResource(World, Setup.City, TEXT("Iron"));
	if (Site == INDEX_NONE)
	{
		AddError(TEXT("领土里找不到能摆资源的空地"));
		return false;
	}

	if (!World.PlacePersonAt(Setup.Worker, Site))
	{
		AddError(TEXT("放不到目标地块上"));
		return false;
	}

	// --- ⚠️⚠️ 没研出「采矿」就建不了矿山 ---
	//
	//   这是 EUnlockType::Improvement **第一次真的被查**。
	//   ⚠️ 在此之前"根本没在查"和"查了并通过"长得一模一样。
	{
		const EImproveResult Result =
			XWImprove::CanStart(Setup.Worker, TEXT("Mine"), World);

		TestEqual(
			TEXT("★★ 没研出「采矿」就建不了矿山 ——"
				 "Improvement 是最后一条接上的解锁，不验它就等于没接"),
			Result, EImproveResult::NotUnlocked);

		AddInfo(FString::Printf(TEXT("    没解锁时的说法：%s"),
			GetImproveResultName(Result)));
	}

	// --- ⭐ 农场不需要解锁，所以现在就能建 ---
	{
		const int32 FarmSite = XWImpTest::FindSite(World, Setup.City, TEXT("Farm"));
		if (FarmSite != INDEX_NONE && World.PlacePersonAt(Setup.Worker, FarmSite))
		{
			TestEqual(
				TEXT("★★ 农场不需要任何科技，开局就能建 ——"
					 "「没有节点解锁它 = 不需要解锁」正好是文明6 的行为"),
				XWImprove::CanStart(Setup.Worker, TEXT("Farm"), World),
				EImproveResult::Ok);
		}
		World.PlacePersonAt(Setup.Worker, Site);
	}

	// 研出全部科技
	XWImpTest::ResearchAll(World, Setup.Civ);

	// --- ⭐ 开工，然后**人走开** ---
	{
		TestEqual(TEXT("★ 研出来之后就能开工"),
			XWImprove::Start(Setup.Worker, TEXT("Mine"), World),
			EImproveResult::Ok);

		const FImprovementWork* Work = World.ImprovementWorks.Find(Site);
		if (!Work)
		{
			AddError(TEXT("开工了却没有工程记录"));
			return false;
		}
		const int32 Required = Work->TurnsRequired;
		TestTrue(TEXT("★ 应当要花几回合"), Required > 1);

		// 推一回合，有人在，进度应当涨
		XWImprove::TickImprovements(World);
		TestEqual(TEXT("★ 有人守着时进度应当推进"),
			World.ImprovementWorks[Site].TurnsInvested, 1);

		// ⚠️⚠️ 把人挪走，进度应当**停住但不清零**
		const FCity* CityData = World.GetCities().Find(Setup.City);
		int32 Elsewhere = INDEX_NONE;
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (TileIndex != Site) { Elsewhere = TileIndex; break; }
		}
		World.PlacePersonAt(Setup.Worker, Elsewhere);

		for (int32 Turn = 0; Turn < 5; ++Turn)
		{
			XWImprove::TickImprovements(World);
		}

		TestEqual(
			TEXT("★★ 人走了就停 —— 进度不该继续涨"),
			World.ImprovementWorks[Site].TurnsInvested, 1);
		TestTrue(
			TEXT("★★ 但进度**留在地块上**，不该被清掉 ——"
				 "挂在人身上的话，「人带着进度跑到别处去建」会自然发生"),
			World.ImprovementWorks.Contains(Site));
		TestFalse(TEXT("★ 而且这块地还没被改良"),
			World.GetMap().GetTile(Site).Improvement.IsValid());

		// --- ⭐ 换个人回来接着建 ---
		const FCivilization* Civ = World.GetEntities().FindCivilization(Setup.Civ);
		FPersonHandle Replacement;
		for (FPersonHandle Handle : Civ->People)
		{
			if (Handle != Setup.Worker) { Replacement = Handle; break; }
		}
		if (World.PlacePersonAt(Replacement, Site))
		{
			for (int32 Turn = 0; Turn < Required; ++Turn)
			{
				XWImprove::TickImprovements(World);
			}

			TestTrue(
				TEXT("★★ 换个人回来接着建，应当能建成 ——"
					 "进度属于那块地，不属于那个人"),
				World.GetMap().GetTile(Site).Improvement.IsValid());

			TestFalse(
				TEXT("★★ 建成后要从工程表里删掉 ——"
					 "留着这张表只会越长越大"),
				World.ImprovementWorks.Contains(Site));

			const FImprovementDef* Built =
				XWImprovements::Find(World.GetMap().GetTile(Site).Improvement);
			AddInfo(FString::Printf(TEXT("    建成：%s（%d 回合）"),
				Built ? *Built->DisplayName : TEXT("?"), Required));
		}
	}

	// --- ⚠️ 已经改良过的地不能再建 ---
	{
		// ⚠️ 上一段把工人挪走了 —— 得先放回来，
		//    否则会先撞上"人不在那块地上"，验的就不是 AlreadyImproved 了。
		if (!World.PlacePersonAt(Setup.Worker, Site))
		{
			AddError(TEXT("放不回目标地块"));
			return false;
		}

		TestEqual(TEXT("★ 建过一次之后不能再建"),
			XWImprove::CanStart(Setup.Worker, TEXT("Mine"), World),
			EImproveResult::AlreadyImproved);
	}

	// --- ⚠️ 领土外建不了 ---
	{
		const FCity* CityData = World.GetCities().Find(Setup.City);
		int32 Outside = INDEX_NONE;
		const int32 TileCount = World.GetMap().GetTileCount();
		for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
		{
			if (!CityData->OwnedTiles.Contains(TileIndex)
				&& World.GetMap().GetTile(TileIndex).Terrain == ETerrainType::Grassland)
			{
				Outside = TileIndex;
				break;
			}
		}

		if (Outside != INDEX_NONE && World.PlacePersonAt(Setup.Worker, Outside))
		{
			TestEqual(
				TEXT("★★ 领土外建不了 —— 改良设施不占区域名额，"
					 "但它仍然只能建在自己地盘上"),
				XWImprove::CanStart(Setup.Worker, TEXT("Farm"), World),
				EImproveResult::OutsideTerritory);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 改良之后资源才给全额 / 战略资源才进存量
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWImprovedYieldTest,
	"XW.Improvement.Yields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWImprovedYieldTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWImpTest::FSetup Setup;
	if (!XWImpTest::Build(World, Setup))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}
	XWImpTest::ResearchAll(World, Setup.Civ);

	// ⭐ 自己摆一块铁。
	//
	// ⚠️ 早先这里是"在领土里找找看有没有战略资源"，
	//    结果这个种子的首都七格地里一块都没有，整段**静悄悄地跳过了** ——
	//    而跳过的测试和通过的测试在结果里长得一模一样。
	//    ⭐ 测试要验的是**规则**，不是"这个种子运气好不好"。
	const FCity* CityData = World.GetCities().Find(Setup.City);
	const FName StrategicName = TEXT("Iron");
	const int32 StrategicTile =
		XWImpTest::PlantResource(World, Setup.City, StrategicName);

	if (StrategicTile == INDEX_NONE)
	{
		AddError(TEXT("领土里找不到能摆资源的空地"));
		return false;
	}
	else
	{
		const FTile& Tile = World.GetMap().GetTile(StrategicTile);
		const FYields Before = FYieldTable::GetPlaceholder().ComputeTileYields(Tile);

		// --- ⚠️ 没改良时**不进存量** ---
		{
			FCivilization* Civ = World.GetEntities().FindCivilization(Setup.Civ);
			Civ->StrategicStockpile.Reset();

			World.AdvanceTurn();

			const FCivilization* After =
				World.GetEntities().FindCivilization(Setup.Civ);
			TestEqual(
				FString::Printf(
					TEXT("★★ 「%s」没改良时**不该进存量** ——"
						 "地图上有一块铁不等于你能用它"),
					*StrategicName.ToString()),
				After->GetStockpile(StrategicName), 0.0f);
		}

		// --- ⭐ 改良之后：产出翻倍 + 开始进存量 ---
		{
			const FName ImprovementId =
				XWImprovements::FindImprovementForResource(StrategicName);
			const FImprovementId Id = XWImprovements::FindId(ImprovementId);
			World.GetMapMutable().SetImprovement(StrategicTile, Id);

			const FYields After = FYieldTable::GetPlaceholder().ComputeTileYields(
				World.GetMap().GetTile(StrategicTile));

			AddInfo(FString::Printf(
				TEXT("    「%s」改良前 %s → 改良后 %s（%s）"),
				*StrategicName.ToString(), *Before.ToString(), *After.ToString(),
				*ImprovementId.ToString()));

			// ⚠️ 断言**精确值**：资源产出翻倍 + 改良本身的产出
			const FResourceDefinition* Res = XWResources::Find(StrategicName);
			const FImprovementDef* Imp = XWImprovements::Find(ImprovementId);
			for (int32 Axis = 0; Axis < (int32)EYieldType::Num; ++Axis)
			{
				const float Expected = Before.Values[Axis]
					+ Res->Yields.Values[Axis] + Imp->Yields.Values[Axis];
				TestEqual(
					FString::Printf(TEXT("★★ 改良后 %s 应当是精确的 %.1f"),
						GetYieldName((EYieldType)Axis), Expected),
					After.Values[Axis], Expected);
			}

			FCivilization* Civ = World.GetEntities().FindCivilization(Setup.Civ);
			Civ->StrategicStockpile.Reset();

			World.AdvanceTurn();

			const FCivilization* Now =
				World.GetEntities().FindCivilization(Setup.Civ);
			TestTrue(
				TEXT("★★ 改良之后战略资源才开始进存量 ——"
					 "「攒够资源办一场大献祭」这个节奏得有东西驱动"),
				Now->GetStockpile(StrategicName) > 0.0f);

			AddInfo(FString::Printf(TEXT("    存量：%s %.1f"),
				*StrategicName.ToString(), Now->GetStockpile(StrategicName)));
		}
	}

	// --- ⚠️ 配不上的改良不给资源加成 ---
	{
		// 在一块**没有**资源的地上建农场，产出只该多农场自己那份
		int32 EmptyTile = INDEX_NONE;
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (!Tile.Resource.IsValid() && !Tile.Improvement.IsValid()
				&& Tile.Terrain == ETerrainType::Grassland
				&& Tile.Elevation == EElevationType::Flat)
			{
				EmptyTile = TileIndex;
				break;
			}
		}

		if (EmptyTile != INDEX_NONE)
		{
			const FYields Before =
				FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap().GetTile(EmptyTile));

			World.GetMapMutable().SetImprovement(EmptyTile,
				XWImprovements::FindId(TEXT("Farm")));

			const FYields After =
				FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap().GetTile(EmptyTile));

			TestEqual(
				TEXT("★★ 空地上的农场只加它自己那 +1 食物 ——"
					 "没有资源就没有资源加成"),
				After.Get(EYieldType::Food), Before.Get(EYieldType::Food) + 1.0f);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 长跑：AI 真的会派人去改良
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWImprovePlannerTest,
	"XW.Improvement.Planner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWImprovePlannerTest::RunTest(const FString& Parameters)
{
	// ⚠️⚠️ 这个测试存在的理由：
	//
	//   同一种病已经栽过**三次** —— **系统不报错地关着**：
	//     没有金币来源 / 没人往队列下单 / 解锁从没被查过。
	//   每一次的症状都是"某个数字莫名其妙地不动"，而不是报错。
	//
	//   ⭐ 改良设施做完**必须同时有人会去用它**，否则它就是第四次。

	FXWWorld World;
	XWImpTest::FSetup Setup;
	if (!XWImpTest::Build(World, Setup))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}

	// ⚠️⚠️ **只数本文明派出去的人**（2026-09-11 修）。
	//
	//   ⭐ `World.WorkerAssignments` 是**全局**表，装着所有文明的在外任务。
	//   ⚠️⚠️ 原先「AI 必须真的派过人」直接数它的条数 —— 那是**假通过**：
	//      测试后面数的改良块只算 `Setup.Civ` 的领土，
	//      而派人的完全可能是文明2。⭐ 两个数字量的不是同一个东西，
	//      于是"派了人却一块没建成"这条真 bug 被这条断言遮了过去。
	auto CountOurWorkers = [&World, &Setup]() -> int32
	{
		int32 Count = 0;
		for (const TPair<FPersonHandle, FWorkerAssignment>& Pair : World.WorkerAssignments)
		{
			const FCity* Home = World.GetCities().Find(Pair.Value.HomeCity);
			if (Home && Home->Civilization == Setup.Civ)
			{
				++Count;
			}
		}
		return Count;
	};

	int32 EverDispatched = 0;
	int32 FirstDispatchTurn = INDEX_NONE;

	for (int32 Turn = 0; Turn < 400; ++Turn)
	{
		World.AdvanceTurn();

		const int32 OurWorkers = CountOurWorkers();
		if (OurWorkers > 0 && FirstDispatchTurn == INDEX_NONE)
		{
			FirstDispatchTurn = Turn;
		}
		EverDispatched = FMath::Max(EverDispatched, OurWorkers);
	}

	// --- 数一数最后到底改良出了多少 ---
	int32 ImprovedTiles = 0;
	FString Built;
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Setup.Civ, Cities);

		TMap<FName, int32> ByType;
		for (FCityHandle City : Cities)
		{
			const FCity* CityData = World.GetCities().Find(City);
			for (int32 TileIndex : CityData->OwnedTiles)
			{
				const FTile& Tile = World.GetMap().GetTile(TileIndex);
				if (!Tile.Improvement.IsValid()) { continue; }

				++ImprovedTiles;
				if (const FImprovementDef* Def = XWImprovements::Find(Tile.Improvement))
				{
					ByType.FindOrAdd(FName(*Def->DisplayName)) += 1;
				}
			}
		}

		TArray<FName> Keys;
		ByType.GetKeys(Keys);
		Keys.Sort([](FName A, FName B) { return A.LexicalLess(B); });
		for (FName Key : Keys)
		{
			Built += FString::Printf(TEXT("%s×%d "), *Key.ToString(), ByType[Key]);
		}
	}

	const FCivilization* Civ = World.GetEntities().FindCivilization(Setup.Civ);

	FString Stockpile;
	{
		TArray<FName> Keys;
		Civ->StrategicStockpile.GetKeys(Keys);
		Keys.Sort([](FName A, FName B) { return A.LexicalLess(B); });
		for (FName Key : Keys)
		{
			Stockpile += FString::Printf(TEXT("%s %.0f  "),
				*Key.ToString(), Civ->StrategicStockpile[Key]);
		}
	}

	// ⚠️ 「只改良了 2 块」到底是"没地可改"还是"AI 卡住了"？
	//    ⭐ 这两种情况从数字上长得一模一样 —— 必须量出来，不能猜。
	int32 OwnedTiles = 0;
	int32 StillImprovable = 0;
	int32 OurCityCount = 0;
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Setup.Civ, Cities);
		OurCityCount = Cities.Num();

		for (FCityHandle City : Cities)
		{
			const FCity* CityData = World.GetCities().Find(City);
			OwnedTiles += CityData->OwnedTiles.Num();

			FName Unused;
			if (XWImprovePlan::PickTileToImprove(City, World, Unused) != INDEX_NONE)
			{
				++StillImprovable;
			}
		}
	}

	AddInfo(FString::Printf(
		TEXT("    400 回合后：改良 %d 块 / 领土 %d 格｜第 %d 回合首次派人｜%s"),
		ImprovedTiles, OwnedTiles, FirstDispatchTurn, *Built));
	// ⚠️ 这个数只说"还有没有候选地块"，**不代表 AI 在偷懒** ——
	//    剩下的那些多半是走不到的（隔着山水）。
	//    ⭐ 刚在这个 bug 上栽过：诊断打错对象比没有诊断更坏，
	//       所以这里把话说准，别让下一个人又被它带偏。
	AddInfo(FString::Printf(
		TEXT("    还有候选地块的城：%d（⚠️ 未计可达性，不等于 AI 在偷懒）"),
		StillImprovable));


	// ⭐ 卡住了的话，把内部状态全打出来 —— 猜不如量
	{
		FString Detail;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Setup.Civ, Cities);
		for (FCityHandle City : Cities)
		{
			const FCity* CityData = World.GetCities().Find(City);
			const int32* Out = World.CityWorkerCount.Find(City);
			Detail += FString::Printf(TEXT("[人口%d 派出%d] "),
				CityData->GetPopulation(), Out ? *Out : 0);
		}
		AddInfo(FString::Printf(
			TEXT("    内部状态：本文明在外任务 %d（全局 %d）｜在建工程 %d｜%s"
				 "（派人门槛人口 %d）"),
			CountOurWorkers(), World.WorkerAssignments.Num(),
			World.ImprovementWorks.Num(), *Detail,
			World.ImprovePlannerParams.MinPopulationToSendWorker));

		// ⭐ 把每个卡住的任务摊开 —— 它到底停在哪一步
		// ⚠️ 同样只看本文明的，别把别人的任务混进来读
		for (const TPair<FPersonHandle, FWorkerAssignment>& Pair : World.WorkerAssignments)
		{
			const FCity* Home = World.GetCities().Find(Pair.Value.HomeCity);
			if (!Home || Home->Civilization != Setup.Civ) { continue; }

			const FPerson* Worker = World.GetEntities().FindPerson(Pair.Key);
			// ⚠️ 报**目标格**的情况，不是人脚下那一格的。
			//    ⭐ 第一次查这个 bug 时我打的是 CanStart（用的是人的位置），
			//       于是被自己的诊断带偏了整整一轮。
			const FPathResult Path = Worker
				? World.PlanPath(Pair.Key, Pair.Value.TargetTile, false)
				: FPathResult();

			AddInfo(FString::Printf(
				TEXT("      任务：目标格 %d｜人在 %d｜在路上 %d 回合｜"
					 "要建 %s｜目标有区域=%s｜走得到=%s｜移动力 %.1f/%.1f｜路长 %d 花费 %.1f"),
				Pair.Value.TargetTile,
				Worker ? Worker->TileIndex : -1,
				Pair.Value.TurnsTraveling,
				*Pair.Value.ImprovementId.ToString(),
				World.GetDistricts().HasDistrictAt(Pair.Value.TargetTile)
					? TEXT("是") : TEXT("否"),
				Path.bSuccess ? TEXT("是") : TEXT("否"),
				Worker ? Worker->MovementLeft : -1.0f,
				Worker ? Worker->MaxMovement : -1.0f,
				Path.GetStepCount(), Path.TotalCost));
		}
	}
	AddInfo(FString::Printf(TEXT("    战略存量：%s"),
		Stockpile.IsEmpty() ? TEXT("（无）") : *Stockpile));

	// --- ⭐⭐ 硬断言 ---
	TestTrue(
		TEXT("★★ AI 必须真的派过人出去 ——"
			 "没派过的话，改良设施在长跑里就是第四个「不报错地关着」的系统"),
		FirstDispatchTurn != INDEX_NONE);

	TestTrue(
		TEXT("★★ 400 回合里必须真的改良出地块来 ——"
			 "只派了人而没建成，说明「走过去→开工→建成」这条链断在某处"),
		ImprovedTiles > 0);

	// ⚠️ 派出去的人不该无限增长 —— 那说明回收逻辑漏了
	TestTrue(
		FString::Printf(
			TEXT("★★ 同时在外的人不该失控增长（峰值 %d）——"
				 "任务做完不回收的话，这座城会被慢慢抽干"),
			EverDispatched),
		EverDispatched <= World.ImprovePlannerParams.MaxWorkersPerCity
			* FMath::Max(1, OurCityCount));

	// ⚠️ 守恒照样不能破
	{
		const float Audit = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
		TestTrue(
			FString::Printf(TEXT("★★ 长跑后守恒仍然成立（误差 %.6f）"), Audit),
			FMath::Abs(Audit) <= World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
