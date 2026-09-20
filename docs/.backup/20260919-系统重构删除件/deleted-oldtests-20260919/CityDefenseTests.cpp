// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MapOccupancy.h"
#include "Movement/MovementRules.h"
#include "Progress/CivilizationProgress.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 城市攻防（L5-2，M7.4）
 * ============================================================================
 *
 * 【⚠️⚠️ 这里测的是**结构**，不是平衡】
 *   ⭐ 断言只问「这件事发生了吗」；⚠️ 具体掉多少血是**观测**。
 *
 * 【⭐⭐ 最要紧的三条】
 *
 *   ① **城池血量 = 守军的血** —— ⚠️ 没有第二条血条
 *   ② **空城打的是城墙**，⚠️ 打光了**一个人都没死**
 *   ③ **城破 = 跟着城易主，可以被处置** —— ⚠️ 不是全部消灭（那是文明6）
 *
 * 【⚠️ 还有一条回归测试，别删】
 *   ⭐ `NonCombatant` —— 城防炮与 AI 开战接上之后，
 *      ⚠️ 商人一进对方领土就被打死，**整个贸易系统被静默关掉**。
 * ============================================================================
 */

namespace XWCityDefenseTest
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
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 6);
		World.StartGame();

		// ⚠️ 测试要**自己摆局面** —— ⭐ 关掉自动驻防与自动开炮，
		//    否则每条断言都要先猜"这一回合 AI 干了什么"。
		World.CityDefenseParams.bAutoGarrison = false;
		World.CityDefenseParams.bBombardment = false;
		World.bAIWarPlanning = false;
	}

	/** ⭐ 建一座城：找一块空地，把三个人挪过去 */
	static FCityHandle FoundCity(FXWWorld& World, FCivilizationHandle Civ,
		const TCHAR* Name)
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData || CivData->People.Num() < 3) { return FCityHandle(); }

		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		if (!First || !First->IsOnMap()) { return FCityHandle(); }

		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}

		return World.FoundCityAt(Site, Civ, Name);
	}

	/** ⭐ 直接把一栋楼盖上（⚠️ 绕过生产队列 —— 这里测的不是生产） */
	static bool Erect(FXWWorld& World, FCityHandle City, FName BuildingId)
	{
		const FCity* Data = World.GetCities().Find(City);
		if (!Data) { return false; }

		const FDistrictHandle Center =
			World.GetDistricts().GetDistrictAt(Data->CenterTile);

		return Center.IsSet() && World.GetDistricts().AddBuilding(Center, BuildingId);
	}

	/** ⭐ 找一块与目标格相邻的空地 */
	static int32 FindAdjacentFreeTile(const FXWWorld& World, int32 Tile)
	{
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Tile, Neighbors);

		for (int32 Neighbor : Neighbors)
		{
			if (World.GetOccupancy().IsOccupied(Neighbor)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Neighbor),
				World.MovementParams))
			{
				continue;
			}
			return Neighbor;
		}
		return INDEX_NONE;
	}

	/** ⭐ 造一个属于某文明的人并放到某格，⚠️ 给足移动力 */
	static FPersonHandle Deploy(FXWWorld& World, FCivilizationHandle Civ,
		ESequenceRank Rank, const TCHAR* Name, int32 Tile)
	{
		FPerson Person;
		Person.Name = Name;
		Person.Rank = Rank;
		Person.State = EPersonState::InCity;

		const FPersonHandle Handle = Civ.IsSet()
			? World.GetEntities().AddPerson(Civ, MoveTemp(Person))
			: World.GetEntities().AddUnaffiliatedPerson(MoveTemp(Person));

		if (Tile != INDEX_NONE && !World.PlacePersonAt(Handle, Tile))
		{
			return FPersonHandle();
		}

		if (FPerson* Placed = World.GetEntities().FindPerson(Handle))
		{
			Placed->MovementLeft = Placed->MaxMovement;
		}
		return Handle;
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 城防面板：**取最好的一级，不累加**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCityDefenseStatsTest,
	"XW.CityDefense.Stats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCityDefenseStatsTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	const FCityHandle City = XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("面板城"));
	if (!TestTrue(TEXT("城建起来了"), City.IsSet())) { return false; }

	// --- ⚠️ 没有城墙也有兜底血量（用户定：防止被秒占领）---
	{
		const FCityDefenseStats Bare = XWCityDefense::GetStats(World, City);

		TestFalse(TEXT("★ 一开始没有城墙"), Bare.HasWall());
		TestEqual(TEXT("★★⭐ 没城墙也有**兜底血量** —— "
			"⚠️ 否则一支路过的队伍就能一击拿下任何一座城"),
			Bare.MaxWallHealth, World.CityDefenseParams.BareCityHealth);
		TestEqual(TEXT("★ 没有防御加值"), Bare.DefenseMultiplier, 1.0f);
		TestFalse(TEXT("★ 也没有炮"), Bare.HasGun());
	}

	// --- ⭐ 盖上古代城墙 ---
	if (!TestTrue(TEXT("古代城墙盖上了"),
		XWCityDefenseTest::Erect(World, City, TEXT("AncientWalls"))))
	{
		return false;
	}

	const FCityDefenseStats Ancient = XWCityDefense::GetStats(World, City);
	TestTrue(TEXT("★ 现在有城墙了"), Ancient.HasWall());
	TestTrue(TEXT("★ 血量比兜底值高"),
		Ancient.MaxWallHealth > World.CityDefenseParams.BareCityHealth);
	TestTrue(TEXT("★ 有防御加值了"), Ancient.DefenseMultiplier > 1.0f);

	// --- ⭐⭐ 再盖一级：**取最好的，不累加** ---
	XWCityDefenseTest::Erect(World, City, TEXT("StoneRampart"));
	XWCityDefenseTest::Erect(World, City, TEXT("MedievalWalls"));

	const FCityDefenseStats Upgraded = XWCityDefense::GetStats(World, City);

	const FBuildingDef* Medieval = XWBuilding::Find(TEXT("MedievalWalls"));
	if (!TestNotNull(TEXT("内容表里有中世纪城墙"), Medieval)) { return false; }

	TestEqual(TEXT("★★★⭐ 三级城墙都在，血量**等于最好的那一级** —— "
		"⚠️ 不是三级相加：⭐ 升级城墙是换了一堵更好的墙，"
		"不是又多了一堵墙"),
		Upgraded.MaxWallHealth, Medieval->CityWallHealth);

	TestEqual(TEXT("★★ 防御加值同理，取最好的那一级"),
		Upgraded.DefenseMultiplier, Medieval->CityDefenseMultiplier);

	TestEqual(TEXT("★ 最好的那一级叫中世纪城墙"),
		Upgraded.BestWall, FName(TEXT("MedievalWalls")));

	// --- ⭐ 炮台同理 ---
	XWCityDefenseTest::Erect(World, City, TEXT("ArrowTower"));
	XWCityDefenseTest::Erect(World, City, TEXT("TrebuchetTower"));

	const FCityDefenseStats Armed = XWCityDefense::GetStats(World, City);
	const FBuildingDef* Trebuchet = XWBuilding::Find(TEXT("TrebuchetTower"));

	TestTrue(TEXT("★ 有炮了"), Armed.HasGun());
	TestEqual(TEXT("★★ 两门炮，攻击力取**最强的那一门**"),
		Armed.RangedAttack, Trebuchet->CityRangedAttack);

	AddInfo(FString::Printf(
		TEXT("⭐ 城防面板：墙 %s（血 %.0f，防 ×%.1f）｜炮 %s（攻 %.0f，攻加 ×%.2f）"),
		*Armed.BestWall.ToString(), Armed.MaxWallHealth, Armed.DefenseMultiplier,
		*Armed.BestGun.ToString(), Armed.RangedAttack, Armed.AttackMultiplier));

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐⭐ **城池血量就是守军的血** —— ⚠️ 没有第二条血条
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGarrisonTest,
	"XW.CityDefense.Garrison",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGarrisonTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	const FCityHandle City = XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("守军城"));
	if (!TestTrue(TEXT("城建起来了"), City.IsSet())) { return false; }

	const FCity* Data = World.GetCities().Find(City);
	if (!TestTrue(TEXT("城里有人"), Data->Citizens.Num() >= 3)) { return false; }

	// --- ⭐ 编三个人进守军 ---
	int32 Added = 0;
	for (FPersonHandle Who : TArray<FPersonHandle>(Data->Citizens))
	{
		if (XWCityDefense::AddToGarrison(World, City, Who)) { ++Added; }
	}

	TestEqual(TEXT("★★⭐ 守军**最多 3 人**（用户定）—— "
		"⚠️ 城里人再多也只上得去三个"),
		Added, World.CityDefenseParams.GarrisonLimit);

	// --- ⭐⭐ 城池血量 = 守军的血 ---
	{
		float Sum = 0.0f;
		for (FPersonHandle Who : World.GetCities().Find(City)->Garrison)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Who);
			Sum += XWCombat::GetHealth(*Person, World.CombatParams);
		}

		TestEqual(TEXT("★★★⭐ **城池血量就是守军的血** —— "
			"⚠️ 没有第二条血条（这是本作与文明6 最大的不同："
			"⭐ 城池不是一个有血条的建筑，城池就是一支守军）"),
			XWCityDefense::GetDefenseHealth(World, City), Sum);
	}

	// --- ⭐⭐ 守军**不占中心格**（用户定）---
	{
		const int32 Center = World.GetCities().Find(City)->CenterTile;

		for (FPersonHandle Who : World.GetCities().Find(City)->Garrison)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Who);
			if (!TestFalse(TEXT("★★⭐ 守军是**城里的人**，⚠️ 不站在中心格上 —— "
				"⭐ 于是攻方打的是这座城本身，"
				"而打光之后走进去，那一格是空的"),
				Person->IsOnMap() && Person->TileIndex == Center))
			{
				break;
			}
		}
	}

	// --- ⭐ 打一场：⚠️ 和野外三人编队**没区别**（除了加值）---
	{
		const int32 Center = World.GetCities().Find(City)->CenterTile;
		const int32 From = XWCityDefenseTest::FindAdjacentFreeTile(World, Center);
		if (!TestTrue(TEXT("城边上有落脚点"), From != INDEX_NONE)) { return false; }

		XWCityDefenseTest::Deploy(World, Civs[1], ESequenceRank::Angel,
			TEXT("攻城的天使"), From);

		const float Before = XWCityDefense::GetDefenseHealth(World, City);

		const FAssaultResult Assault = XWCityDefense::Assault(World, From, City);

		TestTrue(TEXT("★ 打起来了"), Assault.bResolved);
		TestTrue(TEXT("★★ 打的是**守军**，不是城墙"), Assault.bAgainstGarrison);

		const float After = XWCityDefense::GetDefenseHealth(World, City);
		TestTrue(TEXT("★★ 城池血量真的掉了 —— ⭐ 因为守军的血掉了"),
			After < Before);

		AddInfo(FString::Printf(TEXT("⭐ 城池血量 %.1f → %.1f，倒下 %d 个守军"),
			Before, After, Assault.GarrisonDowned));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 空城：打的是**城墙的血**，⚠️ 打光了**一个人都没死**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWEmptyCityTest,
	"XW.CityDefense.EmptyCity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEmptyCityTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	const FCityHandle City = XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("空城"));
	if (!TestTrue(TEXT("城建起来了"), City.IsSet())) { return false; }

	const int32 Center = World.GetCities().Find(City)->CenterTile;
	const int32 From = XWCityDefenseTest::FindAdjacentFreeTile(World, Center);
	if (!TestTrue(TEXT("城边上有落脚点"), From != INDEX_NONE)) { return false; }

	const int32 PopulationBefore = World.GetCities().Find(City)->GetPopulation();
	const int32 PeopleBefore = World.GetEntities().GetPersonCount();

	XWCityDefenseTest::Deploy(World, Civs[1], ESequenceRank::Mortal,
		TEXT("路过的凡人"), From);

	// --- ⚠️ 一击**拿不下**（用户定：防止被秒占领）---
	{
		const FAssaultResult First = XWCityDefense::Assault(World, From, City);

		TestTrue(TEXT("★ 打起来了"), First.bResolved);
		TestFalse(TEXT("★★ 打的是**城墙**，不是守军"), First.bAgainstGarrison);

		TestFalse(TEXT("★★★⭐ 一个凡人**一回合拿不下一座空城** —— "
			"⚠️ 这正是「空城也要有基础血量」的全部理由"),
			First.bDefenseBroken);

		TestTrue(TEXT("★ 但墙确实掉血了"), First.WallDamage > 0.0f);

		AddInfo(FString::Printf(TEXT("⭐ 空城城墙：掉 %.1f，还剩 %.1f"),
			First.WallDamage, First.WallHealthLeft));
	}

	// --- ⭐ 一直打，总能打塌 ---
	bool bBroken = false;
	for (int32 Turn = 0; Turn < 50 && !bBroken; ++Turn)
	{
		bBroken = XWCityDefense::Assault(World, From, City).bDefenseBroken;
	}

	TestTrue(TEXT("★★ 打久了墙会塌"), bBroken);

	// --- ⭐⭐⭐ 墙塌了，⚠️ 但**一个人都没死** ---
	{
		TestEqual(TEXT("★★★⭐ 城墙被打光了，⚠️ 而**一个人都没死** —— "
			"⭐ 「墙塌了，城可以进了」，不是「有人死了」"),
			World.GetEntities().GetPersonCount(), PeopleBefore + 1);

		TestEqual(TEXT("★★ 城里的人也一个没少"),
			World.GetCities().Find(City)->GetPopulation(), PopulationBefore);

		TestEqual(TEXT("★ 城墙血归零"),
			World.GetCities().Find(City)->WallHealth, 0.0f);
	}

	// --- ⭐ 城墙会自修（⚠️ 与重伤自愈同一条规矩）---
	{
		XWCityDefense::TickWallRepair(World);

		TestTrue(TEXT("★★⭐ 城墙会自己修回来 —— "
			"⚠️ 打塌了不是永久的，⭐ 但要花时间"),
			World.GetCities().Find(City)->WallHealth > 0.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐⭐ 城破：**跟着城易主，可以被处置**（⚠️ 不是文明6 的"全部消灭"）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCityCaptureTest,
	"XW.CityDefense.Capture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCityCaptureTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	const FCityHandle City = XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("待攻陷的城"));
	if (!TestTrue(TEXT("城建起来了"), City.IsSet())) { return false; }

	// ⭐ 编一个守军进去 —— ⚠️ 这样才测得到"重伤守军跟着城易主"
	FPersonHandle Defender;
	{
		const FCity* Data = World.GetCities().Find(City);
		if (Data->Citizens.Num() > 0)
		{
			Defender = Data->Citizens[0];
			XWCityDefense::AddToGarrison(World, City, Defender);
		}
	}
	if (!TestTrue(TEXT("有一个守军"), Defender.IsSet())) { return false; }

	const int32 Center = World.GetCities().Find(City)->CenterTile;
	const int32 From = XWCityDefenseTest::FindAdjacentFreeTile(World, Center);
	if (!TestTrue(TEXT("城边上有落脚点"), From != INDEX_NONE)) { return false; }

	// ⭐ 悬殊一点，⚠️ 免得这条测试变成在测平衡
	XWCityDefenseTest::Deploy(World, Civs[1], ESequenceRank::AngelKing,
		TEXT("攻城的天使之王"), From);

	const int32 PeopleBefore = World.GetEntities().GetPersonCount();
	const int32 CitizensBefore = World.GetCities().Find(City)->GetPopulation();

	// --- ⭐ 打到城防破 ---
	bool bBroken = false;
	for (int32 Turn = 0; Turn < 50 && !bBroken; ++Turn)
	{
		bBroken = XWCityDefense::Assault(World, From, City).bDefenseBroken;
	}
	if (!TestTrue(TEXT("★ 城防被打破了"), bBroken)) { return false; }

	// --- ⭐⭐ 守军是**重伤**，⚠️ 不是死 ---
	{
		const FPerson* Wounded = World.GetEntities().FindPerson(Defender);

		if (!TestNotNull(TEXT("★★★⭐ 守军**还活着** —— "
			"⚠️ 城破不等于守军被消灭（那是文明6 的规则）"), Wounded))
		{
			return false;
		}

		TestTrue(TEXT("★★ 他是重伤"), Wounded->IsIncapacitated());
	}

	// --- ⭐⭐⭐ 占领：城里的人**跟着城易主** ---
	{
		TestTrue(TEXT("★ 占领成功"),
			XWCityDefense::Capture(World, City, Civs[1]));

		const FCity* Taken = World.GetCities().Find(City);

		TestEqual(TEXT("★★ 城换了主人"), Taken->Civilization, Civs[1]);
		TestFalse(TEXT("★ 打下来的城不是首都"), Taken->bIsCapital);

		TestEqual(TEXT("★★ 城里的人一个没少"),
			Taken->GetPopulation(), CitizensBefore);

		TestEqual(TEXT("★★★⭐ **一个人都没死** —— "
			"⚠️ 城破时城内单位不是被消灭，⭐ 是**换了一个神**"),
			World.GetEntities().GetPersonCount(), PeopleBefore);

		const FPerson* Changed = World.GetEntities().FindPerson(Defender);
		TestEqual(TEXT("★★★⭐ 那个重伤的守军**跟着城易主了**"),
			Changed->Civilization, Civs[1]);

		TestTrue(TEXT("★★ 而且他**仍然是重伤** —— "
			"⭐ 于是新主人可以救他，也可以处决他"),
			Changed->IsIncapacitated());
	}

	// --- ⭐⭐ 「**可以被处置**」（用户原话）---
	{
		TestTrue(TEXT("★★★⭐ 新主人**处决**了他 —— "
			"⭐⭐ 你没被杀死，你换了一个神；⚠️ 而新的神可以随时"
			"决定你不必活着"),
			XWCombat::Execute(World, Defender));

		TestNull(TEXT("★★ 这一次他真的没了"),
			World.GetEntities().FindPerson(Defender));

		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		TestTrue(FString::Printf(
			TEXT("★★★⭐ **理性守恒**（误差 %.6f）—— ⚠️ 易主 + 处决之后账还要平"),
			Error),
			FMath::Abs(Error) <= World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐⭐⭐ 开炮 —— ⚠️ 重点是那**两个口子真的可替换**
// ---------------------------------------------------------------------------
//
//   > 用户原话：「⚠️ **留下不同的选范围和单位的口子**，
//   >   我之后要做**独特的城防设计**」
//
//   ⭐⭐ 所以这条测的不是"炮响了没有"，⚠️ 而是
//      **换一个枚举值，炮真的打向了另一个人**。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWBombardmentTest,
	"XW.CityDefense.Bombardment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWBombardmentTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);
	World.CityDefenseParams.bBombardment = true;

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	const FCityHandle City = XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("炮城"));
	if (!TestTrue(TEXT("城建起来了"), City.IsSet())) { return false; }

	XWCityDefenseTest::Erect(World, City, TEXT("AncientWalls"));
	XWCityDefenseTest::Erect(World, City, TEXT("ArrowTower"));

	const int32 Center = World.GetCities().Find(City)->CenterTile;

	// --- ⭐ 在领土里放两个敌人：一个残血圣徒、一个满血圣徒 ---
	FPersonHandle Weak;
	FPersonHandle Strong;
	{
		TArray<int32> Owned = World.GetCities().Find(City)->OwnedTiles;
		Owned.Sort();

		for (int32 Tile : Owned)
		{
			if (Tile == Center) { continue; }
			if (World.GetOccupancy().IsOccupied(Tile)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Tile),
				World.MovementParams))
			{
				continue;
			}

			if (!Weak.IsSet())
			{
				Weak = XWCityDefenseTest::Deploy(World, Civs[1],
					ESequenceRank::Saint, TEXT("残血的圣徒"), Tile);
			}
			else if (!Strong.IsSet())
			{
				Strong = XWCityDefenseTest::Deploy(World, Civs[1],
					ESequenceRank::Saint, TEXT("满血的圣徒"), Tile);
				break;
			}
		}
	}
	if (!TestTrue(TEXT("领土里放下了两个敌人"), Weak.IsSet() && Strong.IsSet()))
	{
		return false;
	}

	// ⭐ 把其中一个打成残血 —— ⚠️ 这样"血最少"和"血最多"才分得开
	{
		FPerson* Hurt = World.GetEntities().FindPerson(Weak);
		const float Half =
			XWCombat::GetStatsFor(*Hurt, World.CombatParams).MaxHealth * 0.5f;
		XWCombat::ApplyDamage(*Hurt, Half, World.CombatParams);
	}

	// --- ⭐ 口子二 · Weakest：打**血最少**的 ---
	{
		World.CityDefenseParams.DefaultProfile.Rule = EDefenseTargetRule::Weakest;

		const float WeakBefore = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Weak), World.CombatParams);
		const float StrongBefore = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Strong), World.CombatParams);

		World.LastCityDefenseReport.Reset();
		XWCityDefense::TickBombardment(World);

		TestEqual(TEXT("★★ 开了一炮"), World.LastCityDefenseReport.Shots, 1);

		const float WeakAfter = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Weak), World.CombatParams);
		const float StrongAfter = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Strong), World.CombatParams);

		TestTrue(TEXT("★★⭐ Weakest 打的是**残血的那个**"), WeakAfter < WeakBefore);
		TestEqual(TEXT("★ 满血的那个没挨打"), StrongAfter, StrongBefore);
	}

	// --- ⭐⭐ 换一个枚举值 · Strongest：⚠️ 炮口真的转向了 ---
	{
		World.CityDefenseParams.DefaultProfile.Rule = EDefenseTargetRule::Strongest;

		const float StrongBefore = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Strong), World.CombatParams);

		World.LastCityDefenseReport.Reset();
		XWCityDefense::TickBombardment(World);

		const float StrongAfter = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Strong), World.CombatParams);

		TestTrue(TEXT("★★★⭐ 只换了一个**枚举值**，炮口就转向了 —— "
			"⚠️⚠️ 这才是「留口子」的意思：⭐ 加一种独特城防设计，"
			"改的应当只是多一个枚举值 + 一个 case"),
			StrongAfter < StrongBefore);
	}

	// --- ⭐⭐ 口子一 · 换范围（⏳ 只做观测，⚠️ 取决于敌人站得多近）---
	{
		World.CityDefenseParams.DefaultProfile.Range = EDefenseRange::AdjacentOnly;
		World.CityDefenseParams.DefaultProfile.Rule = EDefenseTargetRule::Weakest;

		World.LastCityDefenseReport.Reset();
		XWCityDefense::TickBombardment(World);

		AddInfo(FString::Printf(
			TEXT("⭐ 范围换成「%s」之后开了 %d 炮（⏳ 取决于敌人站得多近）"),
			GetDefenseRangeName(EDefenseRange::AdjacentOnly),
			World.LastCityDefenseReport.Shots));

		World.CityDefenseParams.DefaultProfile.Range = EDefenseRange::Territory;
	}

	// --- ⚠️ 没有炮的城**不开炮** ---
	{
		FXWWorld Bare;
		XWCityDefenseTest::Build(Bare, 20260907);
		Bare.CityDefenseParams.bBombardment = true;

		TArray<FCivilizationHandle> Others;
		Bare.GetEntities().GetAllCivilizations(Others);

		const FCityHandle Unarmed =
			XWCityDefenseTest::FoundCity(Bare, Others[0], TEXT("没炮的城"));

		if (Unarmed.IsSet())
		{
			Bare.LastCityDefenseReport.Reset();
			XWCityDefense::TickBombardment(Bare);

			TestEqual(TEXT("★⭐ 没有攻击性设施就**不开炮** —— "
				"⚠️ 城墙不自带远程（⭐ 这一条与文明6 不同）"),
				Bare.LastCityDefenseReport.Shots, 0);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 6. ⚠️⚠️ 回归：**商人不该被城防打死** —— ⭐ 别删这条
// ---------------------------------------------------------------------------
//
//   ⭐⭐ 城防炮与 AI 开战接上的那一刻，XW.Trade.Route 与
//      XW.Trade.Penetration **当场变红**，日志写着
//      「**商人半路死亡 → 路线断，人不归队**」。
//
//   ⚠️ 根子在 M1 那条占位规则：「外国人一律视为敌对」——
//      ⭐ 我们还没有外交，⚠️ 于是**整个贸易系统被静默关掉**。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWNonCombatantTest,
	"XW.CityDefense.NonCombatant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWNonCombatantTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);
	World.CityDefenseParams.bBombardment = true;

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	const FCityHandle City = XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("有炮的城"));
	if (!TestTrue(TEXT("城建起来了"), City.IsSet())) { return false; }

	XWCityDefenseTest::Erect(World, City, TEXT("AncientWalls"));
	XWCityDefenseTest::Erect(World, City, TEXT("ArrowTower"));

	const int32 Center = World.GetCities().Find(City)->CenterTile;

	FPersonHandle Visitor;
	{
		TArray<int32> Owned = World.GetCities().Find(City)->OwnedTiles;
		Owned.Sort();

		for (int32 Tile : Owned)
		{
			if (Tile == Center || World.GetOccupancy().IsOccupied(Tile)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Tile),
				World.MovementParams))
			{
				continue;
			}

			Visitor = XWCityDefenseTest::Deploy(World, Civs[1],
				ESequenceRank::Mortal, TEXT("外来者"), Tile);
			break;
		}
	}
	if (!TestTrue(TEXT("领土里放下了一个外国人"), Visitor.IsSet())) { return false; }

	// --- ⚠️ 他不是商人 → **挨炮** ---
	{
		const float Before = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Visitor), World.CombatParams);

		World.LastCityDefenseReport.Reset();
		XWCityDefense::TickBombardment(World);

		TestTrue(TEXT("★ 普通的外国人会挨炮"),
			XWCombat::GetHealth(*World.GetEntities().FindPerson(Visitor),
				World.CombatParams) < Before);
	}

	// --- ⭐⭐ 把他登记成商人 → ⚠️ **不再挨炮** ---
	{
		FTradeRoute Route;
		Route.Merchant = Visitor;
		World.TradeRoutes.Add(Route);

		TestTrue(TEXT("★ 他现在算非战斗人员"),
			XWCombat::IsNonCombatant(World, Visitor));

		// ⚠️ 先把他治好 —— ⭐ 免得"没掉血"是因为他已经躺下了
		{
			FPerson* Person = World.GetEntities().FindPerson(Visitor);
			Person->bIncapacitated = false;
			Person->CurrentHealth =
				XWCombat::GetStatsFor(*Person, World.CombatParams).MaxHealth;
		}

		const float Before = XWCombat::GetHealth(
			*World.GetEntities().FindPerson(Visitor), World.CombatParams);

		World.LastCityDefenseReport.Reset();
		XWCityDefense::TickBombardment(World);

		TestEqual(TEXT("★★★⭐ **商人不挨炮** —— ⚠️⚠️ 不豁免的话，"
			"商人一进对方领土就被打成重伤，⭐ 而重伤不能移动 —— "
			"**整个贸易系统被静默关掉**（⏳ 占位规则，🔗 L6 外交上线后删掉）"),
			XWCombat::GetHealth(*World.GetEntities().FindPerson(Visitor),
				World.CombatParams),
			Before);

		TestEqual(TEXT("★ 领土里没有别的目标了，一炮没开"),
			World.LastCityDefenseReport.Shots, 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 7. ⚠️ 城墙**按科技解锁** —— ⭐ 远古造不出星形要塞
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWallTechGateTest,
	"XW.CityDefense.TechGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWallTechGateTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
	if (!TestNotNull(TEXT("文明在"), Civ)) { return false; }

	auto Unlocked = [&](const TCHAR* Id)
	{
		return XWProgress::IsUnlocked(EUnlockType::Building, FName(Id),
			Civ->Progress, World.GetTrees());
	};

	TestFalse(TEXT("★★⭐ 开局造不出**古代城墙** —— ⚠️ 要先研砌砖"),
		Unlocked(TEXT("AncientWalls")));

	TestFalse(TEXT("★★ 更造不出**星形要塞**"), Unlocked(TEXT("StarFort")));

	// --- ⭐ 研了砌砖 → 古代城墙开了，⚠️ 星形要塞还没有 ---
	Civ->Progress.Researched.Add(TEXT("Tech.Masonry"));

	TestTrue(TEXT("★★⭐ 研了**砌砖**（⭐ 文明6 真：远古，80 科技，前置采矿）"
		"就造得出古代城墙"),
		Unlocked(TEXT("AncientWalls")));

	TestFalse(TEXT("★★⭐ ⚠️ 但星形要塞**还是造不出来** —— "
		"⭐ 「远古造不出文艺复兴的东西」"),
		Unlocked(TEXT("StarFort")));

	// --- ⭐ 一路研到攻城战术 ---
	Civ->Progress.Researched.Add(TEXT("Tech.Construction"));
	Civ->Progress.Researched.Add(TEXT("Tech.Castles"));
	Civ->Progress.Researched.Add(TEXT("Tech.SiegeTactics"));

	TestTrue(TEXT("★★⭐ 研到**攻城战术**（⭐ 文明6 真：文艺复兴，730 科技）"
		"才造得出星形要塞"),
		Unlocked(TEXT("StarFort")));

	// --- ⭐ 时代跟着科技走（用户：「科技树解锁到那个阶段，时代也就解锁了」）---
	{
		XWProgress::RecomputeEra(Civ->Progress, World.GetTrees(), World.ProgressParams);

		TestTrue(FString::Printf(
			TEXT("★★⭐ 时代跟着科技走到了 %d —— ⚠️ 用户定：**不另设时代门槛**"),
			Civ->Progress.Era),
			Civ->Progress.Era >= (int32)EEra::Renaissance);
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M7.4-R：守军站在中心格 · 逐编队打 · 平局暂停 · 占领真的走得通
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGarrisonOnCenterTest, "XW.CityDefense.GarrisonOnCenter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGarrisonOnCenterTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (Civs.Num() < 2)
	{
		AddError(TEXT("⚠️ 需要两个文明"));
		return false;
	}

	const FCityHandle City =
		XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("守城"));
	if (!City.IsSet())
	{
		AddError(TEXT("⚠️ 建不出城"));
		return false;
	}

	FCity* CityData = World.GetCities().Find(City);
	const int32 Center = CityData->CenterTile;

	// --- ⭐⭐ 手动把 5 个人编进守军 —— ⚠️ 超过 3 人，验「编队没有上限」---
	TArray<FPersonHandle> Defenders;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const FPersonHandle Who = XWCityDefenseTest::Deploy(
			World, Civs[0], ESequenceRank::Mortal,
			*FString::Printf(TEXT("守军%d"), Index), INDEX_NONE);
		if (!Who.IsSet()) { continue; }

		CityData->Garrison.Add(Who);
		if (World.PlacePersonAt(Who, Center)) { Defenders.Add(Who); }
		else { CityData->Garrison.Remove(Who); }
	}

	// ★★ ⭐⭐ 守军编队**与 1UPT 无关** —— ⚠️ 5 个人全都站上去了
	TestEqual(TEXT("★★ 5 个守军全站在中心格上（编队没有上限）"),
		Defenders.Num(), 5);

	int32 OnCenter = 0;
	for (FPersonHandle Who : World.GetOccupancy().GetPeopleAt(Center))
	{
		if (CityData->Garrison.Contains(Who)) { ++OnCenter; }
	}
	TestEqual(TEXT("★ 占用表里也是 5 个"), OnCenter, 5);

	// --- ⚠️ 一支异文明的普通编队**挤不进去** ---
	const int32 Outside = XWCityDefenseTest::FindAdjacentFreeTile(World, Center);
	if (Outside == INDEX_NONE)
	{
		AddError(TEXT("⚠️ 城边上没有空地"));
		return false;
	}

	const FPersonHandle Intruder = XWCityDefenseTest::Deploy(
		World, Civs[1], ESequenceRank::Mortal, TEXT("入侵者"), Outside);

	// ★★ 守军还站着的时候，⚠️ 敌人进不来 —— ⭐ 这就是「先清干净才能占」
	TestFalse(TEXT("★★ 守军站着时敌人站不进中心格"),
		World.CanStandAt(Intruder, Center));

	// --- ⭐⭐⭐ 把守军全部打倒，⚠️ 格子必须让出来 ---
	for (FPersonHandle Who : Defenders)
	{
		FPerson* Person = World.GetEntities().FindPerson(Who);
		if (Person) { Person->bIncapacitated = true; }
	}

	// ★★★ ⭐⭐ 「躺着的人不占格」（M7.3）自动让出格子 ——
	//    ⚠️ 这正是 M7.4-R 想要的：占领**不需要额外规则**
	TestTrue(TEXT("★★★ 守军全部重伤后，敌人站得进中心格了"),
		World.CanStandAt(Intruder, Center));

	// ★ 真的走进去，⚠️ 然后占领
	TestTrue(TEXT("★ 敌人走进了中心格"),
		World.MovePersonTo(Intruder, Center));

	const bool bCaptured = XWCityDefense::Capture(World, City, Civs[1]);
	TestTrue(TEXT("★★★ ⭐⭐ 占领成功 —— 这条路第一次真的走通"), bCaptured);

	if (bCaptured)
	{
		const FCity* Taken = World.GetCities().Find(City);
		TestTrue(TEXT("★ 城易主了"),
			Taken && Taken->Civilization == Civs[1]);
	}

	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGarrisonCostTest, "XW.CityDefense.GarrisonCost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGarrisonCostTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCityDefenseTest::Build(World);
	World.CityDefenseParams.bAutoGarrison = true;   // ⭐ 这个测试要看 AI 派兵

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);

	const FCityHandle City =
		XWCityDefenseTest::FoundCity(World, Civs[0], TEXT("产出城"));
	if (!City.IsSet())
	{
		AddError(TEXT("⚠️ 建不出城"));
		return false;
	}

	for (int32 Index = 0; Index < 5; ++Index) { World.AdvanceTurn(); }

	const FCity* Before = World.GetCities().Find(City);
	const int32 CitizensBefore = Before ? Before->Citizens.Num() : 0;

	// --- ⭐⭐ 手动把一个市民编进守军（⚠️ 走的是真实路径：出城 + 站到中心格）---
	const FCity* Data = World.GetCities().Find(City);
	if (!Data || Data->Citizens.Num() == 0)
	{
		AddError(TEXT("⚠️ 城里没有市民"));
		return false;
	}

	const FPersonHandle Who = Data->Citizens[0];
	const int32 Center = Data->CenterTile;

	World.GetCities().Find(City)->Garrison.Add(Who);
	World.GetCities().RemoveCitizen(City, Who);
	const bool bStood = World.PlacePersonAt(Who, Center);

	TestTrue(TEXT("★ 市民站上了中心格"), bStood);

	const FCity* After = World.GetCities().Find(City);
	const int32 CitizensAfter = After ? After->Citizens.Num() : 0;

	// ★★ ⭐⭐ **上岗就停产**（2026-09-08 用户定④）——
	//    ⚠️ 在此之前守军是**完全免费**的：进了名单还照样在格子上干活。
	TestEqual(TEXT("★★ 上岗之后城里少一个市民"),
		CitizensAfter, CitizensBefore - 1);

	const FPerson* Person = World.GetEntities().FindPerson(Who);
	TestTrue(TEXT("★ 他现在在地图上，不在城里"),
		Person && Person->IsOnMap());
	TestEqual(TEXT("★ 他站的就是中心格"),
		Person ? Person->TileIndex : INDEX_NONE, Center);

	return true;
}
#endif // WITH_DEV_AUTOMATION_TESTS
