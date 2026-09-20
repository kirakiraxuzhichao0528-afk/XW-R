// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Movement/MapOccupancy.h"
#include "Movement/MovementRules.h"
#include "World/CombatStats.h"
#include "World/Combat.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 战斗数值 + 队伍与 1UPT（L5-2，M7.1 / M7.2）
 * ============================================================================
 *
 * 【⏳ 演算规则是占位的】（2026-09-06 用户定）
 *
 *   > 「先不用我的规则，用最简单的**攻防血速**做占位，
 *   >   你打我一下我打你一下就好了」
 *
 *   ⭐ 所以这里测的**不是平衡**，是**结构**：
 *      ⚠️ 面板稳不稳定、碾压有没有从属性差里长出来、1UPT 拦不拦得住。
 *
 * 【⚠️⚠️ 为什么 1UPT 一定要有测试】
 *
 *   ⭐ 在 M7.2 之前 `FMapOccupancy` **没有任何上限** ——
 *      一格上想站几个站几个。
 *   ⚠️ 而加上规则之后全量测试**一条都没红** ——
 *      ⭐ 那既可能是"规则对了"，也可能是"规则根本没被碰到"。
 *      ⚠️⚠️ **一条从不触发的规则，与没有这条规则是分不清的。**
 * ============================================================================
 */

namespace XWCombatTest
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
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 5);
		World.StartGame();
	}

	/** ⭐ 造一个指定序列的人，挂在某个文明名下（⚠️ 不放地图） */
	static FPersonHandle MakePerson(FXWWorld& World, FCivilizationHandle Civ,
		ESequenceRank Rank, const TCHAR* Name)
	{
		FPerson Person;
		Person.Name = Name;
		Person.Rank = Rank;
		Person.State = EPersonState::InCity;

		return Civ.IsSet()
			? World.GetEntities().AddPerson(Civ, MoveTemp(Person))
			: World.GetEntities().AddUnaffiliatedPerson(MoveTemp(Person));
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 战斗面板：碾压从属性差里长出来，⚠️ 同一个人的面板是稳定的
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCombatStatsTest,
	"XW.Combat.Stats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCombatStatsTest::RunTest(const FString& Parameters)
{
	const FCombatParams Params;

	// --- ⭐ 逐级递增 ---
	{
		float LastAttack = -1.0f;
		float LastHealth = -1.0f;

		for (int32 Index = 0; Index < (int32)ESequenceRank::Num; ++Index)
		{
			FPerson Person;
			Person.Name = TEXT("样本");
			Person.Rank = (ESequenceRank)Index;

			const FCombatStats Stats = XWCombat::GetStatsFor(Person, Params);

			TestTrue(FString::Printf(TEXT("★ 第 %d 级的攻应当比上一级高"), Index),
				Stats.Attack > LastAttack);
			TestTrue(FString::Printf(TEXT("★ 第 %d 级的血应当比上一级高"), Index),
				Stats.MaxHealth > LastHealth);

			LastAttack = Stats.Attack;
			LastHealth = Stats.MaxHealth;
		}
	}

	// --- ⭐⭐ 「绝对碾压」是**属性差**的结果，⚠️ 不是一条免疫规则 ---
	{
		FPerson Mortal;
		Mortal.Name = TEXT("凡人甲");
		Mortal.Rank = ESequenceRank::Mortal;

		FPerson King;
		King.Name = TEXT("天使之王甲");
		King.Rank = ESequenceRank::AngelKing;

		const FCombatStats MortalStats = XWCombat::GetStatsFor(Mortal, Params);
		const FCombatStats KingStats = XWCombat::GetStatsFor(King, Params);

		const float MortalHit =
			XWCombat::ComputeDamage(MortalStats, KingStats, Params);
		const float KingHit =
			XWCombat::ComputeDamage(KingStats, MortalStats, Params);

		AddInfo(FString::Printf(
			TEXT("    凡人打天使之王 %.2f（对方 %.0f 血）｜"
				 "天使之王打凡人 %.2f（对方 %.0f 血）"),
			MortalHit, KingStats.MaxHealth, KingHit, MortalStats.MaxHealth));

		// ⭐ 一击秒杀
		TestTrue(TEXT("★★ 天使之王一下就能打死凡人"),
			KingHit >= MortalStats.MaxHealth);

		// ⚠️⚠️ 但**不是零** —— ⭐ L5-2：「不做硬性免疫规则」
		TestTrue(TEXT("★★⭐ 凡人打天使之王**仍然有伤害** —— "
			"⚠️ L5-2 明说了不做硬免疫，碾压要由属性差自然产生"),
			MortalHit > 0.0f);

		// ⭐ 但要多到荒谬才打得死 —— 那就是"绝对碾压"的实际含义
		const int32 NeedHits = FMath::CeilToInt(KingStats.MaxHealth / MortalHit);
		AddInfo(FString::Printf(TEXT("    ⭐ 要 %d 个凡人各打一下才堆得死一个天使之王"),
			NeedHits));
		TestTrue(TEXT("★★ 堆死一个天使之王要非常多凡人"), NeedHits > 100);
	}

	// --- ⚠️⚠️ 同一个人的面板必须**稳定** ---
	//
	//   ⭐ 用随机流的话，同一场仗算两遍会得到不同结果 ——
	//      ⚠️ 而"可复现"是这个项目的底线。
	{
		FPerson Person;
		Person.Name = TEXT("同一个人");
		Person.Rank = ESequenceRank::Angel;

		const FCombatStats A = XWCombat::GetStatsFor(Person, Params);
		const FCombatStats B = XWCombat::GetStatsFor(Person, Params);

		TestEqual(TEXT("★★ 同一个人问两次，面板一模一样"),
			A.MaxHealth, B.MaxHealth, 0.0001f);
	}

	// --- ⭐ 同级之间有差异（L5-2：血量每个单位不同）---
	{
		FPerson A;
		A.Name = TEXT("甲");
		A.Rank = ESequenceRank::Saint;

		FPerson B;
		B.Name = TEXT("乙");
		B.Rank = ESequenceRank::Saint;

		TestNotEqual(TEXT("★ 同级的两个人血量不该完全一样"),
			XWCombat::GetStatsFor(A, Params).MaxHealth,
			XWCombat::GetStatsFor(B, Params).MaxHealth);
	}

	// --- ⭐⭐ 失控者：攻涨、防跌（2026-09-06 用户定）---
	{
		FPerson Calm;
		Calm.Name = TEXT("同一个人");
		Calm.Rank = ESequenceRank::MidExtraordinary;

		FPerson Mad = Calm;
		Mad.bRogue = true;

		const FCombatStats CalmStats = XWCombat::GetStatsFor(Calm, Params);
		const FCombatStats MadStats = XWCombat::GetStatsFor(Mad, Params);

		AddInfo(FString::Printf(TEXT("    失控前 攻 %.1f 防 %.1f → 失控后 攻 %.1f 防 %.1f"),
			CalmStats.Attack, CalmStats.Defense,
			MadStats.Attack, MadStats.Defense));

		// ⚠️⚠️ 方向很要紧 —— ⭐ 失控不是"变弱"，
		//    是变成一头**更危险、更脆**的东西。
		TestTrue(TEXT("★★⭐ 失控者的攻**更高** —— ⚠️ 失控不是战斗力下降"),
			MadStats.Attack > CalmStats.Attack);
		TestTrue(TEXT("★★ 失控者的防**更低** —— ⭐ 他也更容易被打死"),
			MadStats.Defense < CalmStats.Defense);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 1UPT / 3 人同格 —— ⚠️ 这条规则以前**完全不存在**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTileStackTest,
	"XW.Combat.TileStack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTileStackTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	// ⭐ 找一块空地
	int32 Tile = INDEX_NONE;
	{
		const FHexGrid& Grid = World.GetGrid();
		const int32 Count = Grid.GetWidth() * Grid.GetHeight();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (World.GetOccupancy().IsOccupied(Index)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Index),
				World.MovementParams))
			{
				continue;
			}
			Tile = Index;
			break;
		}
	}
	if (!TestTrue(TEXT("得有一块空地"), Tile != INDEX_NONE)) { return false; }

	// --- ⭐ 同文明：前 3 个站得上，⚠️ 第 4 个站不上 ---
	{
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const FPersonHandle Who = XWCombatTest::MakePerson(World, Civs[0],
				ESequenceRank::Mortal,
				*FString::Printf(TEXT("队员%d"), Index + 1));

			TestTrue(FString::Printf(TEXT("★ 同文明第 %d 个应当站得上"), Index + 1),
				World.PlacePersonAt(Who, Tile));
		}

		TestEqual(TEXT("★ 这一格上现在有 3 个人"),
			World.GetOccupancy().GetPeopleAt(Tile).Num(), 3);

		const FPersonHandle Fourth = XWCombatTest::MakePerson(World, Civs[0],
			ESequenceRank::Mortal, TEXT("第四个"));

		TestFalse(TEXT("★★⭐ 同文明**第 4 个站不上去** —— "
			"⚠️ 这条上限在 M7.2 之前根本不存在"),
			World.PlacePersonAt(Fourth, Tile));

		TestEqual(TEXT("★ 挤不进去，那一格还是 3 个人"),
			World.GetOccupancy().GetPeopleAt(Tile).Num(), 3);
	}

	// --- ⭐⭐ 异文明：一个都不行（这才是 1UPT 的本意）---
	{
		const FPersonHandle Foreigner = XWCombatTest::MakePerson(World, Civs[1],
			ESequenceRank::Mortal, TEXT("外人"));

		TestFalse(TEXT("★★⭐ **异文明一个都进不来** —— ⚠️ 哪怕那一格只站着一个人"),
			World.PlacePersonAt(Foreigner, Tile));
	}

	// --- ⭐ 无归属的人：各自独立的一方，两个也挤不到一格 ---
	{
		int32 Empty = INDEX_NONE;
		const FHexGrid& Grid = World.GetGrid();
		const int32 Count = Grid.GetWidth() * Grid.GetHeight();
		for (int32 Index = Tile + 1; Index < Count; ++Index)
		{
			if (World.GetOccupancy().IsOccupied(Index)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Index),
				World.MovementParams))
			{
				continue;
			}
			Empty = Index;
			break;
		}
		if (!TestTrue(TEXT("得再有一块空地"), Empty != INDEX_NONE)) { return false; }

		const FPersonHandle Wanderer = XWCombatTest::MakePerson(World,
			FCivilizationHandle(), ESequenceRank::Mortal, TEXT("流浪者甲"));
		const FPersonHandle Other = XWCombatTest::MakePerson(World,
			FCivilizationHandle(), ESequenceRank::Mortal, TEXT("流浪者乙"));

		TestTrue(TEXT("★ 第一个无归属的人站得上"),
			World.PlacePersonAt(Wanderer, Empty));

		TestFalse(TEXT("★★⭐ 第二个**挤不上去** —— "
			"⚠️ 无归属的人不结队，各自是独立的一方"),
			World.PlacePersonAt(Other, Empty));
	}

	// --- ⚠️⚠️ 建城正好要 3 人同格 —— ⭐ 它**必须仍然成得了** ---
	//
	//   ⚠️ 这是加这条上限时最该担心的事：3 人建城**刚好卡在上限**，
	//      ⭐ 差一点就会变成"文明再也建不了城"，而那不会报错。
	{
		FXWWorld Second;
		XWCombatTest::Build(Second, 20260907);

		TArray<FCivilizationHandle> SecondCivs;
		Second.GetEntities().GetAllCivilizations(SecondCivs);

		const FCivilization* Civ =
			Second.GetEntities().FindCivilization(SecondCivs[0]);
		if (!TestTrue(TEXT("得有够人的文明"), Civ && Civ->People.Num() >= 3))
		{
			return false;
		}

		const FPerson* First = Second.GetEntities().FindPerson(Civ->People[0]);
		const int32 Site = First->TileIndex;

		for (int32 Index = 1; Index < 3; ++Index)
		{
			TestTrue(FString::Printf(TEXT("★ 第 %d 个建城者聚得过来"), Index + 1),
				Second.PlacePersonAt(Civ->People[Index], Site));
		}

		TestTrue(TEXT("★★⭐ 三人同格建城**仍然成得了** —— "
			"⚠️ 它刚好卡在上限上，差一点整个文明就再也建不了城"),
			Second.FoundCityAt(Site, SecondCivs[0], TEXT("上限测试城")).IsSet());
	}

	return true;
}


// ===========================================================================
// M7.3 ⭐⭐ 演算器 + 重伤 + 失控者无差别攻击
// ===========================================================================
//
// 【⚠️⚠️ 这里测的是**结构**，不是平衡】（2026-09-06 用户定）
//
//   > 「这些系统测试不能跳过数值测试吗，要不然要花好多没意义的时间，
//   >   **数值肯定是最后再调整**」
//
//   ⭐ 所以断言只问「**这件事发生了吗**」：倒下了吗、还活着吗、
//      站起来了吗、队友也挨打了吗。
//   ⚠️ 具体掉多少血、几回合站起来 —— ⭐ 那些是**观测**，不是断言。
//
// 【⭐⭐ 最要紧的一条：**倒下 ≠ 死**】
//
//   ⚠️ 这是 M7.3 唯一一条会静默出错的规则：
//      ⭐ 如果哪天有人图省事把 `ApplyDamage` 里的 `bIncapacitated = true`
//         改成 `KillPerson`，**所有别的测试都还是绿的** ——
//      ⚠️⚠️ 只有下面这条断言会红。
// ===========================================================================

namespace XWCombatTest
{
	/** ⭐ 找一块空的可通行地 */
	static int32 FindEmpty(const FXWWorld& World, int32 From = 0)
	{
		const FHexGrid& Grid = World.GetGrid();
		const int32 Count = Grid.GetWidth() * Grid.GetHeight();

		for (int32 Index = From; Index < Count; ++Index)
		{
			if (World.GetOccupancy().IsOccupied(Index)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Index),
				World.MovementParams))
			{
				continue;
			}
			return Index;
		}
		return INDEX_NONE;
	}

	/** ⭐ 找一对**相邻**的空地 —— ⚠️ 战斗全靠相邻 */
	static bool FindAdjacentPair(const FXWWorld& World, int32& OutA, int32& OutB)
	{
		const FHexGrid& Grid = World.GetGrid();
		const int32 Count = Grid.GetWidth() * Grid.GetHeight();

		TArray<int32> Neighbors;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (World.GetOccupancy().IsOccupied(Index)) { continue; }
			if (!XWMovement::IsPassable(World.GetMap().GetTile(Index),
				World.MovementParams))
			{
				continue;
			}

			Grid.GetNeighbors(Index, Neighbors);
			for (int32 Neighbor : Neighbors)
			{
				if (World.GetOccupancy().IsOccupied(Neighbor)) { continue; }
				if (!XWMovement::IsPassable(World.GetMap().GetTile(Neighbor),
					World.MovementParams))
				{
					continue;
				}

				OutA = Index;
				OutB = Neighbor;
				return true;
			}
		}
		return false;
	}

	/** ⭐ 造一个人、放到地图上、⚠️ 给他移动力（新造的人默认是 0） */
	static FPersonHandle Deploy(FXWWorld& World, FCivilizationHandle Civ,
		ESequenceRank Rank, const TCHAR* Name, int32 Tile)
	{
		const FPersonHandle Handle = MakePerson(World, Civ, Rank, Name);
		if (!World.PlacePersonAt(Handle, Tile)) { return FPersonHandle(); }

		if (FPerson* Person = World.GetEntities().FindPerson(Handle))
		{
			Person->MovementLeft = Person->MaxMovement;
		}
		return Handle;
	}

	static float HealthOf(const FXWWorld& World, FPersonHandle Handle)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		return Person ? XWCombat::GetHealth(*Person, World.CombatParams) : -1.0f;
	}
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 演算器：两队打一场固定回合数的仗，⚠️ 全自动无干预
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWBattleTest,
	"XW.Combat.Battle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWBattleTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	int32 A = INDEX_NONE, B = INDEX_NONE;
	if (!TestTrue(TEXT("得有一对相邻空地"),
		XWCombatTest::FindAdjacentPair(World, A, B)))
	{
		return false;
	}

	const FPersonHandle Ally1 = XWCombatTest::Deploy(World, Civs[0],
		ESequenceRank::Mortal, TEXT("攻方甲"), A);
	const FPersonHandle Ally2 = XWCombatTest::Deploy(World, Civs[0],
		ESequenceRank::Mortal, TEXT("攻方乙"), A);
	const FPersonHandle Foe1 = XWCombatTest::Deploy(World, Civs[1],
		ESequenceRank::Mortal, TEXT("守方甲"), B);

	if (!TestTrue(TEXT("三个人都站上去了"),
		Ally1.IsSet() && Ally2.IsSet() && Foe1.IsSet()))
	{
		return false;
	}

	const FBattleResult Battle = XWCombat::ResolveBattle(World, A, B);

	TestTrue(TEXT("★ 这仗打起来了"), Battle.bResolved);
	TestEqual(TEXT("★ 攻方两个人都参战了"), Battle.Attackers.Num(), 2);
	TestEqual(TEXT("★ 守方一个人"), Battle.Defenders.Num(), 1);
	TestTrue(TEXT("★ 真的挥了刀"), Battle.Blows.Num() > 0);

	TestTrue(TEXT("★ 回合数不超过 RoundsPerBattle —— ⚠️ L5-2：固定回合数"),
		Battle.Rounds <= World.CombatParams.RoundsPerBattle);

	for (const FCombatBlow& Blow : Battle.Blows)
	{
		if (!TestTrue(TEXT("★ 每一下都真的造成了伤害 —— "
			"⚠️ L5-2：不做硬免疫，再厚的防也总蹭得掉一点"),
			Blow.Damage > 0.0f))
		{
			break;
		}
	}

	// --- ⭐ 观测（⚠️ 不是断言）：结果看得懂吗 ---
	AddInfo(FString::Printf(
		TEXT("⭐ 战况：%d 回合，%d 下挥击，总伤害 %.1f，倒下 %d 人%s"),
		Battle.Rounds, Battle.Blows.Num(), Battle.GetTotalDamage(),
		Battle.Downed.Num(),
		Battle.bAttackerWon ? TEXT("，攻方胜")
			: (Battle.bDefenderWon ? TEXT("，守方胜") : TEXT("，未分胜负"))));

	for (const FCombatBlow& Blow : Battle.Blows)
	{
		const FPerson* Attacker = World.GetEntities().FindPerson(Blow.Attacker);
		const FPerson* Defender = World.GetEntities().FindPerson(Blow.Defender);

		AddInfo(FString::Printf(TEXT("   第%d回合  %s → %s  %.1f%s"),
			Blow.Round,
			Attacker ? *Attacker->Name : TEXT("?"),
			Defender ? *Defender->Name : TEXT("?"),
			Blow.Damage,
			Blow.bDowned ? TEXT("  ⭐⭐ 倒下（⚠️ 不是死）") : TEXT("")));
	}

	// --- ⚠️ 一方没人站着时，这仗**打不起来** —— ⭐ 不是打了个 0 比 0 ---
	{
		const int32 Empty = XWCombatTest::FindEmpty(World, B + 1);
		if (Empty != INDEX_NONE)
		{
			const FBattleResult Nothing = XWCombat::ResolveBattle(World, A, Empty);
			TestFalse(TEXT("★ 对着空地打不起来"), Nothing.bResolved);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 血量**跨回合持久** —— ⚠️ 打完不复原
// ---------------------------------------------------------------------------
//
//   ⚠️⚠️ 这条是用户定「乙」的**唯一理由**：
//      ⭐ 失控者每回合打邻居一下，如果血不持久，那一下**打完就复原**，
//         等于没打 —— 而那个 bug **完全不报错**。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHealthPersistenceTest,
	"XW.Combat.HealthPersistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHealthPersistenceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	int32 A = INDEX_NONE, B = INDEX_NONE;
	if (!TestTrue(TEXT("得有一对相邻空地"),
		XWCombatTest::FindAdjacentPair(World, A, B)))
	{
		return false;
	}
	// --- ⚠️⚠️ 这里踩过一个坑，记下来 ---
	//
	//   ⭐ 第一版拿「凡人打圣徒」来测，结果圣徒**一滴血都没掉** ——
	//      ⚠️ 因为圣徒速度 20 先出手，一击把凡人打倒，
	//         ⭐ 而**重伤不能攻击**，凡人一刀都没挥出去。
	//   ⭐⭐ 那是系统**对**的表现，是测试摆错了 ——
	//      ⚠️ 所以改成**同序列对砍**，让两边都真的挥得到刀。
	//
	//   ⏳ 再把回合数压到 1：⭐ 这条测的是**跨场持久**，
	//      ⚠️ 不是"八回合打不打得死" —— 那是数值，最后再调。
	World.CombatParams.RoundsPerBattle = 1;

	const FPersonHandle Tough = XWCombatTest::Deploy(World, Civs[1],
		ESequenceRank::Saint, TEXT("圣徒乙"), B);
	XWCombatTest::Deploy(World, Civs[0], ESequenceRank::Saint, TEXT("圣徒甲"), A);

	const float Full = XWCombatTest::HealthOf(World, Tough);
	TestTrue(TEXT("★ 一开始是满血"), Full > 0.0f);

	XWCombat::ResolveBattle(World, A, B);
	const float AfterFirst = XWCombatTest::HealthOf(World, Tough);

	TestTrue(TEXT("★ 第一场之后掉血了"), AfterFirst < Full);

	// --- ⭐⭐ 第二场：⚠️ 起手血量**不是满的** ---
	XWCombat::ResolveBattle(World, A, B);
	const float AfterSecond = XWCombatTest::HealthOf(World, Tough);

	TestTrue(TEXT("★★⭐ 第二场之后**更少了** —— "
		"⚠️ 血量跨场持久，⭐ 打完不复原"),
		AfterSecond < AfterFirst);

	AddInfo(FString::Printf(TEXT("⭐ 血量：满 %.1f → 一场后 %.1f → 两场后 %.1f"),
		Full, AfterFirst, AfterSecond));

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐⭐⭐ 血归零 = **重伤**，⚠️⚠️ **不是死**
// ---------------------------------------------------------------------------
//
//   ⚠️⚠️ M7.3 唯一一条会**静默出错**的规则。
//      ⭐ 谁要是把 `ApplyDamage` 里的 `bIncapacitated = true` 改成
//         `KillPerson`，别的测试**全都还是绿的** —— 只有这里会红。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWIncapacitationTest,
	"XW.Combat.Incapacitation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWIncapacitationTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	int32 A = INDEX_NONE, B = INDEX_NONE;
	if (!TestTrue(TEXT("得有一对相邻空地"),
		XWCombatTest::FindAdjacentPair(World, A, B)))
	{
		return false;
	}

	const FPersonHandle Victim = XWCombatTest::Deploy(World, Civs[0],
		ESequenceRank::Mortal, TEXT("倒下的人"), A);
	if (!TestTrue(TEXT("人放上去了"), Victim.IsSet())) { return false; }

	// ⭐ 记下他身上的理性 —— ⚠️ 「他还活着」的硬证据
	const float HeldBefore =
		World.GetEntities().FindPerson(Victim)->GetTotalReasonHeld();
	const float PoolBefore = World.GetReasonPool().GetAvailable();

	// --- 一记重击 ---
	{
		FPerson* Person = World.GetEntities().FindPerson(Victim);
		const bool bDowned = XWCombat::ApplyDamage(*Person, 99999.0f, World.CombatParams);
		TestTrue(TEXT("★ 这一下把他打倒了"), bDowned);
	}

	// --- ⭐⭐⭐ 倒下 ≠ 死 ---
	{
		const FPerson* Person = World.GetEntities().FindPerson(Victim);

		if (!TestNotNull(TEXT("★★★⭐ **他还在** —— ⚠️ 倒下不是死，"
			"绝不能走 KillPerson"), Person))
		{
			return false;
		}

		TestTrue(TEXT("★★ 他是**重伤**状态"), Person->IsIncapacitated());
		TestFalse(TEXT("★ 他站不起来了"), Person->IsStanding());
		TestEqual(TEXT("★ 血是 0"), Person->CurrentHealth, 0.0f);

		TestEqual(TEXT("★★⭐ 理性**还在他身上** —— "
			"⚠️ 他还活着，两条守恒照旧算他"),
			Person->GetTotalReasonHeld(), HeldBefore);

		TestEqual(TEXT("★ 池子一点没动"),
			World.GetReasonPool().GetAvailable(), PoolBefore);
	}

	// --- ⭐ 不能移动 ---
	TestFalse(TEXT("★★⭐ **重伤的人走不动**（用户定：甲）"),
		World.MovePersonTo(Victim, B));

	// --- ⭐⭐ 不占格：⚠️ 异文明的人走得进来 ---
	{
		const FPersonHandle Enemy = XWCombatTest::MakePerson(World, Civs[1],
			ESequenceRank::Mortal, TEXT("走上来的敌人"));

		TestTrue(TEXT("★★★⭐ **躺着的人不占格** —— "
			"⚠️ 异文明也站得上来，⭐ 而这正是**处决的空间语义**："
			"走到倒下的人身上就是补刀的动作"),
			World.PlacePersonAt(Enemy, A));
	}

	// --- ⭐⭐ 不能攻击：⚠️ 连失控者的无差别攻击也不行（用户定）---
	{
		int32 C = INDEX_NONE, D = INDEX_NONE;
		if (XWCombatTest::FindAdjacentPair(World, C, D))
		{
			const FPersonHandle Rogue = XWCombatTest::Deploy(World, Civs[0],
				ESequenceRank::Saint, TEXT("重伤的失控者"), C);
			const FPersonHandle Bystander = XWCombatTest::Deploy(World, Civs[1],
				ESequenceRank::Mortal, TEXT("旁边的人"), D);

			if (Rogue.IsSet() && Bystander.IsSet())
			{
				FPerson* RoguePerson = World.GetEntities().FindPerson(Rogue);
				RoguePerson->bRogue = true;
				XWCombat::ApplyDamage(*RoguePerson, 99999.0f, World.CombatParams);

				const float Before = XWCombatTest::HealthOf(World, Bystander);
				XWCombat::TickRogueRampage(World);
				const float After = XWCombatTest::HealthOf(World, Bystander);

				TestEqual(TEXT("★★⭐ **重伤的失控者打不了人**（用户定："
					"重伤不能攻击）—— ⚠️ 否则倒下没有任何战术代价"),
					After, Before);
			}
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 6. ⭐⭐ 重伤的两条出路：**处决**（那才是死）与 ⏳ **救助**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWExecuteRescueTest,
	"XW.Combat.ExecuteAndRescue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWExecuteRescueTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	const int32 Tile = XWCombatTest::FindEmpty(World);
	if (!TestTrue(TEXT("得有空地"), Tile != INDEX_NONE)) { return false; }

	// --- ⭐ 站着的人**不能被处决** —— ⚠️ 那是战斗的事 ---
	{
		const FPersonHandle Standing = XWCombatTest::Deploy(World, Civs[0],
			ESequenceRank::Mortal, TEXT("站着的人"), Tile);

		TestFalse(TEXT("★⭐ 站着的人不能被「处决」 —— ⚠️ 处决只对重伤的人成立"),
			XWCombat::Execute(World, Standing));

		TestNotNull(TEXT("★ 他好好的"),
			World.GetEntities().FindPerson(Standing));
	}

	// --- ⭐⭐ 处决：⚠️ **这才是死**，⭐ 而且守恒不破 ---
	{
		const int32 Where = XWCombatTest::FindEmpty(World, Tile + 1);
		if (!TestTrue(TEXT("得再有空地"), Where != INDEX_NONE)) { return false; }

		const FPersonHandle Doomed = XWCombatTest::Deploy(World, Civs[0],
			ESequenceRank::Mortal, TEXT("被处决的人"), Where);

		FPerson* Person = World.GetEntities().FindPerson(Doomed);
		const float Held = Person->GetTotalReasonHeld();
		const float PoolBefore = World.GetReasonPool().GetAvailable();

		XWCombat::ApplyDamage(*Person, 99999.0f, World.CombatParams);

		TestTrue(TEXT("★★⭐ **处决成功** —— ⭐ 这一步才动账"),
			XWCombat::Execute(World, Doomed));

		TestNull(TEXT("★★ 他真的没了"),
			World.GetEntities().FindPerson(Doomed));

		TestTrue(TEXT("★★⭐ 他的理性**回到了犹格的池子** —— "
			"⚠️ 处决走的是现成的 KillPerson，⭐ 两条守恒都不破"),
			World.GetReasonPool().GetAvailable() >= PoolBefore + Held - 0.01f);

		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		TestTrue(FString::Printf(
			TEXT("★★★⭐ **理性守恒**（误差 %.6f）—— ⚠️ 处决之后账要平"), Error),
			FMath::Abs(Error) <= World.GetReasonPool().GetConservationTolerance());
	}

	// --- ⏳ 救助：用户定「先占位」—— ⭐ 但接口的语义现在就要对 ---
	{
		const int32 Where = XWCombatTest::FindEmpty(World, Tile + 2);
		if (!TestTrue(TEXT("得再有空地"), Where != INDEX_NONE)) { return false; }

		const FPersonHandle Saved = XWCombatTest::Deploy(World, Civs[0],
			ESequenceRank::Mortal, TEXT("被救的人"), Where);

		FPerson* Person = World.GetEntities().FindPerson(Saved);
		const float Max = XWCombat::GetStatsFor(*Person, World.CombatParams).MaxHealth;

		XWCombat::ApplyDamage(*Person, 99999.0f, World.CombatParams);
		TestTrue(TEXT("★ 先把他打倒"),
			World.GetEntities().FindPerson(Saved)->IsIncapacitated());

		XWCombat::Rescue(World, Saved, Max);

		TestTrue(TEXT("★★⭐ 救回来之后他**站起来了**（⏳ 占位接口，"
			"⚠️ 目前没有调用方 —— 🔗 M8 / M10）"),
			World.GetEntities().FindPerson(Saved)->IsStanding());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 7. ⭐ 自愈：回到 30% 就站起来
// ---------------------------------------------------------------------------
//
//   ⚠️ 不自愈的话第一次挨打就永久报废 —— ⭐ 那和死没有区别。
//   ⚠️⚠️ 这里**不断言几回合站起来** —— ⭐ 那是数值，最后再调。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWRecoveryTest,
	"XW.Combat.Recovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWRecoveryTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	const int32 Tile = XWCombatTest::FindEmpty(World);
	if (!TestTrue(TEXT("得有空地"), Tile != INDEX_NONE)) { return false; }

	const FPersonHandle Wounded = XWCombatTest::Deploy(World, Civs[0],
		ESequenceRank::Mortal, TEXT("重伤员"), Tile);

	float Max = 0.0f;
	{
		FPerson* Person = World.GetEntities().FindPerson(Wounded);
		Max = XWCombat::GetStatsFor(*Person, World.CombatParams).MaxHealth;
		XWCombat::ApplyDamage(*Person, 99999.0f, World.CombatParams);
	}

	TestTrue(TEXT("★ 先倒下"),
		World.GetEntities().FindPerson(Wounded)->IsIncapacitated());

	// ⚠️ 给一个宽裕的上限跑，⭐ 不断言"第几回合" —— 那是数值
	int32 StoodUpAt = INDEX_NONE;
	for (int32 Turn = 1; Turn <= 200; ++Turn)
	{
		XWCombat::TickRecovery(World);

		const FPerson* Person = World.GetEntities().FindPerson(Wounded);
		if (!Person) { break; }

		if (Person->IsStanding()) { StoodUpAt = Turn; break; }
	}

	TestTrue(TEXT("★★⭐ 他**站起来了** —— ⚠️ 重伤是可逆的，⭐ 死不是"),
		StoodUpAt != INDEX_NONE);

	if (StoodUpAt != INDEX_NONE)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Wounded);

		TestTrue(TEXT("★ 站起来的时候血过了那条线"),
			Person->CurrentHealth >= Max * World.CombatParams.StandUpRatio - 0.01f);

		// ⭐ 观测（⚠️ 不是断言）
		AddInfo(FString::Printf(
			TEXT("⭐ 第 %d 回合站起来，血 %.1f / %.1f（线在 %.0f%%）"),
			StoodUpAt, Person->CurrentHealth, Max,
			World.CombatParams.StandUpRatio * 100.0f));
	}

	// --- ⚠️⚠️ 反过来的坑：倒下的人**不该自己满血复活** ---
	{
		const int32 Where = XWCombatTest::FindEmpty(World, Tile + 1);
		if (Where != INDEX_NONE)
		{
			const FPersonHandle Down = XWCombatTest::Deploy(World, Civs[0],
				ESequenceRank::Mortal, TEXT("刚倒下的人"), Where);

			FPerson* Person = World.GetEntities().FindPerson(Down);
			XWCombat::ApplyDamage(*Person, 99999.0f, World.CombatParams);

			XWCombat::EnsureHealth(*Person, World.CombatParams);

			TestTrue(TEXT("★★⭐ `EnsureHealth` **不会把倒下的人补满** —— "
				"⚠️ 「0 = 还没初始化」这个约定只对站着的人成立，"
				"⭐ 否则倒下的人下一回合就满血站起来了"),
				Person->IsIncapacitated() && Person->CurrentHealth <= 0.0f);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 8. ⭐⭐⭐ 失控者**无差别攻击附近的人** —— ⚠️ 包括自己文明的
// ---------------------------------------------------------------------------
//
//   > 用户原话：「失控者 攻 ×1.5 防 ×0.5 **无差别攻击附近的人**」
//
//   ⭐⭐ 这条把系统 B 从"泄神性"升级成**真的会有人倒下**。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWRogueRampageTest,
	"XW.Combat.RogueRampage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWRogueRampageTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	int32 A = INDEX_NONE, B = INDEX_NONE;
	if (!TestTrue(TEXT("得有一对相邻空地"),
		XWCombatTest::FindAdjacentPair(World, A, B)))
	{
		return false;
	}

	// ⭐ 失控者与**同文明的队友**站同一格 —— ⚠️ 这才测得到"不分敌我"
	const FPersonHandle Rogue = XWCombatTest::Deploy(World, Civs[0],
		ESequenceRank::HighExtraordinary, TEXT("失控者"), A);
	const FPersonHandle Teammate = XWCombatTest::Deploy(World, Civs[0],
		ESequenceRank::Saint, TEXT("同文明的队友"), A);
	const FPersonHandle Enemy = XWCombatTest::Deploy(World, Civs[1],
		ESequenceRank::Saint, TEXT("隔壁的敌人"), B);

	if (!TestTrue(TEXT("三个人都站上去了"),
		Rogue.IsSet() && Teammate.IsSet() && Enemy.IsSet()))
	{
		return false;
	}

	World.GetEntities().FindPerson(Rogue)->bRogue = true;

	const float TeammateBefore = XWCombatTest::HealthOf(World, Teammate);
	const float EnemyBefore = XWCombatTest::HealthOf(World, Enemy);

	XWCombat::TickRogueRampage(World);

	const float TeammateAfter = XWCombatTest::HealthOf(World, Teammate);
	const float EnemyAfter = XWCombatTest::HealthOf(World, Enemy);

	TestTrue(TEXT("★★⭐ 隔壁的敌人挨打了"), EnemyAfter < EnemyBefore);

	TestTrue(TEXT("★★★⭐ **同文明的队友也挨打了** —— "
		"⚠️⚠️ 「无差别」是字面意思，⭐ 失控者不认自己人"),
		TeammateAfter < TeammateBefore);

	TestTrue(TEXT("★ 记进了这一回合的战报"),
		World.LastCombatReport.RampageCount >= 1);

	AddInfo(FString::Printf(
		TEXT("⭐ 暴走一回合：队友 %.1f → %.1f，敌人 %.1f → %.1f"),
		TeammateBefore, TeammateAfter, EnemyBefore, EnemyAfter));

	// --- ⭐ 没失控的人不会乱打 ---
	{
		World.GetEntities().FindPerson(Rogue)->bRogue = false;
		World.LastCombatReport.Reset();

		const float Before = XWCombatTest::HealthOf(World, Teammate);
		XWCombat::TickRogueRampage(World);

		TestEqual(TEXT("★ 不失控就不乱打"),
			XWCombatTest::HealthOf(World, Teammate), Before);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 9. ⭐ 打架的响动**分档很陡** —— ⚠️ 凡人互砍几乎无声
// ---------------------------------------------------------------------------
//
//   > 用户原话：「圣徒以下**微乎其微**，圣徒和天使、天使之王产生的**也不多**，
//   >   但是**神话形态会比较多**」
//
//   ⭐⭐ 于是响动第一次有了「**谁在打**」的分辨率。
//   ⚠️ 断言只测**排序关系**，⭐ 不测具体数值 —— 那些最后再调。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCombatClamorTest,
	"XW.Combat.Clamor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCombatClamorTest::RunTest(const FString& Parameters)
{
	// ⭐ 一场仗吵多少 —— ⚠️ 每次都新开一个世界，免得两场互相污染
	auto NoiseOf = [this](ESequenceRank Rank, bool bMythic) -> float
	{
		FXWWorld World;
		XWCombatTest::Build(World);

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		if (Civs.Num() < 2) { return -1.0f; }

		int32 A = INDEX_NONE, B = INDEX_NONE;
		if (!XWCombatTest::FindAdjacentPair(World, A, B)) { return -1.0f; }

		const FPersonHandle Attacker = XWCombatTest::Deploy(World, Civs[0],
			Rank, TEXT("甲"), A);
		const FPersonHandle Defender = XWCombatTest::Deploy(World, Civs[1],
			Rank, TEXT("乙"), B);

		if (!Attacker.IsSet() || !Defender.IsSet()) { return -1.0f; }

		if (bMythic)
		{
			World.GetEntities().FindPerson(Attacker)->bMythicFormActive = true;
			World.GetEntities().FindPerson(Defender)->bMythicFormActive = true;
		}

		return XWCombat::ResolveBattle(World, A, B).Clamor;
	};

	const float Mortals = NoiseOf(ESequenceRank::Mortal, false);
	const float Saints = NoiseOf(ESequenceRank::Saint, false);
	const float Kings = NoiseOf(ESequenceRank::AngelKing, false);
	const float Mythic = NoiseOf(ESequenceRank::AngelKing, true);

	if (!TestTrue(TEXT("四场仗都打起来了"),
		Mortals >= 0.0f && Saints >= 0.0f && Kings >= 0.0f && Mythic >= 0.0f))
	{
		return false;
	}

	TestTrue(TEXT("★ 凡人互砍 < 圣徒互砍"), Mortals < Saints);
	TestTrue(TEXT("★ 圣徒互砍 < 天使之王互砍"), Saints < Kings);

	TestTrue(TEXT("★★★⭐ **神话形态最吵** —— "
		"⚠️ 你变强了，⭐ 而整个世界都听见了"),
		Mythic > Kings);

	AddInfo(FString::Printf(
		TEXT("⭐ 响动分档：凡人 %.2f ｜ 圣徒 %.2f ｜ 天使之王 %.2f ｜ 神话形态 %.2f"),
		Mortals, Saints, Kings, Mythic));

	// --- ⭐⭐ 噪声真的进了响动水位（⚠️ 而不是攒在那儿没人取）---
	{
		FXWWorld World;
		XWCombatTest::Build(World);

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		int32 A = INDEX_NONE, B = INDEX_NONE;
		if (Civs.Num() >= 2 && XWCombatTest::FindAdjacentPair(World, A, B))
		{
			XWCombatTest::Deploy(World, Civs[0], ESequenceRank::AngelKing,
				TEXT("吵闹的王"), A);
			XWCombatTest::Deploy(World, Civs[1], ESequenceRank::AngelKing,
				TEXT("另一个王"), B);

			XWCombat::ResolveBattle(World, A, B);

			TestTrue(TEXT("★ 噪声先攒在 PendingCombatClamor 上"),
				World.PendingCombatClamor > 0.0f);

			World.AdvanceTurn();

			TestEqual(TEXT("★★⭐ 结算之后**清零了** —— "
				"⚠️ 打架是流量不是存量，⭐ 一场仗只吵这一回合"),
				World.PendingCombatClamor, 0.0f);

			TestTrue(TEXT("★★⭐ 但**地板记住了它** —— "
				"⚠️ 吵过就再也静不下来（L1-4）"),
				World.Clamor.PeakLevel > 0.0f);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 10. ⭐⭐ 最小版「AI 会去打」+ 顺手补刀 + 打赢占格
// ---------------------------------------------------------------------------
//
//   ⚠️⚠️ 不接这个的话演算器**一次都不会跑** ——
//      ⭐ 那正是 M6.8 那四个洞的形状（⑬⑭⑮⑯ 全是写好了没人调）。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWarPlanningTest,
	"XW.Combat.WarPlanning",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWarPlanningTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCombatTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	int32 A = INDEX_NONE, B = INDEX_NONE;
	if (!TestTrue(TEXT("得有一对相邻空地"),
		XWCombatTest::FindAdjacentPair(World, A, B)))
	{
		return false;
	}

	// ⭐ 强弱悬殊 —— ⚠️ 否则 AI 会觉得打不过就不打（那是**对的**行为）
	const FPersonHandle Strong = XWCombatTest::Deploy(World, Civs[0],
		ESequenceRank::Angel, TEXT("强者"), A);
	const FPersonHandle Weak = XWCombatTest::Deploy(World, Civs[1],
		ESequenceRank::Mortal, TEXT("弱者"), B);

	if (!TestTrue(TEXT("两个人都站上去了"), Strong.IsSet() && Weak.IsSet()))
	{
		return false;
	}

	XWCombat::TickWarPlanning(World);

	TestTrue(TEXT("★★⭐ **AI 真的去打了** —— "
		"⚠️ 不接这个的话演算器一次都不会跑"),
		World.LastCombatReport.BattleCount >= 1);

	// --- ⭐⭐ 顺手补刀 —— ⚠️ 不补的话永远不会死人 ---
	TestTrue(TEXT("★★★⭐ **打赢之后补了刀**（用户定：目前是这样，"
		"🔗 后面 LLM 驱动）—— ⚠️⚠️ 不补的话：重伤 → 自愈站起来 → "
		"**永远不会死人**，⭐ 而那直接掐死靶子里的「神死 ≥ 3」"),
		World.LastCombatReport.ExecutedCount >= 1);

	TestNull(TEXT("★★ 弱者真的没了"), World.GetEntities().FindPerson(Weak));

	// --- ⭐⭐ 打赢占格（用户定：丁）---
	{
		const FPerson* Winner = World.GetEntities().FindPerson(Strong);

		if (TestNotNull(TEXT("赢家还在"), Winner))
		{
			TestEqual(TEXT("★★★⭐ **赢家占了那一格**（用户定：丁）—— "
				"⭐ 之所以走得进去，正是因为躺着的人**不占格**（甲）："
				"⚠️ 这两条是配套的"),
				Winner->TileIndex, B);
		}
	}

	// --- ⭐⭐ **强弱悬殊时，只有强的那边动手** ---
	//
	//   ⚠️⚠️ 这一条我连着写错了两版，都很有意思，记下来：
	//
	//   ⭐ 第一版断言「全世界一场都没打」→ **红了**：
	//      生成出来的开局单位本来就挨着，⭐ AI 在地图别处**真的打起来了**。
	//   ⭐ 第二版断言「那个凡人还活着」→ **也红了**：
	//      ⭐⭐ 天使之王**反过来把他打了** —— 战力比 400 : 2，它当然该动手。
	//
	//   ⚠️ 两次都是**系统对、测试错**。⭐ 于是这条改成问一件更值钱的事：
	//      **同一对相邻格上，弱的不动手，强的动手** ——
	//      ⭐⭐ 这一条断言同时盖住了"打不过就不打"和"打得过就打"。
	{
		FXWWorld Second;
		XWCombatTest::Build(Second, 20260907);

		TArray<FCivilizationHandle> Others;
		Second.GetEntities().GetAllCivilizations(Others);

		int32 C = INDEX_NONE, D = INDEX_NONE;
		if (Others.Num() >= 2 && XWCombatTest::FindAdjacentPair(Second, C, D))
		{
			XWCombatTest::Deploy(Second, Others[0],
				ESequenceRank::Mortal, TEXT("以卵击石的人"), C);
			const FPersonHandle King = XWCombatTest::Deploy(Second, Others[1],
				ESequenceRank::AngelKing, TEXT("天使之王"), D);

			const float KingBefore = XWCombatTest::HealthOf(Second, King);

			XWCombat::TickWarPlanning(Second);

			TestEqual(TEXT("★★⭐ **弱的那边不动手** —— "
				"⚠️ 天使之王一根汗毛都没少，⭐ 打不过就不打，这是对的"),
				XWCombatTest::HealthOf(Second, King), KingBefore);

			const FPerson* Winner = Second.GetEntities().FindPerson(King);
			if (TestNotNull(TEXT("天使之王还在"), Winner))
			{
				TestEqual(TEXT("★★⭐ **强的那边动了手，并且占了格** —— "
					"⚠️ 同一对格子上两个方向的判断都对了"),
					Winner->TileIndex, C);
			}
		}
	}

	// --- ⭐ 总开关关得掉 ---
	{
		FXWWorld Third;
		XWCombatTest::Build(Third, 20260908);
		Third.bAIWarPlanning = false;

		TArray<FCivilizationHandle> Others;
		Third.GetEntities().GetAllCivilizations(Others);

		int32 C = INDEX_NONE, D = INDEX_NONE;
		if (Others.Num() >= 2 && XWCombatTest::FindAdjacentPair(Third, C, D))
		{
			XWCombatTest::Deploy(Third, Others[0], ESequenceRank::Angel,
				TEXT("强者"), C);
			XWCombatTest::Deploy(Third, Others[1], ESequenceRank::Mortal,
				TEXT("弱者"), D);

			XWCombat::TickWarPlanning(Third);

			TestEqual(TEXT("★ 关掉之后一场都不打 —— "
				"⚠️ 测试要能在一个没人主动开战的世界里单独验演算器"),
				Third.LastCombatReport.BattleCount, 0);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
