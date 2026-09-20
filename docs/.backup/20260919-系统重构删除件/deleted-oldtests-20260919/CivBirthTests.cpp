// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "World/CityPlanner.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/GodRegistry.h"
#include "World/CivilizationBirth.h"
#include "World/OuterGods.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 文明的生与灭（L1-0，M6.6-4 / M6.6-R）
 * ============================================================================
 *
 * ⭐⭐ L1-0 那条循环在这一步之前**两头都是断的**：
 *
 * ```
 * `RemoveCivilization`  ⚠️ 只有测试在调 —— 生产代码里文明**不会死**
 * `AddCivilization`     ⚠️ 只在世界初始化时调过 —— 文明也**不会生**
 * ```
 *
 * 【⭐⭐ 两种失去归属的城】（2026-09-05 用户重新界定）
 *
 *   分界线：**「主」= 人，「信仰」= 神。**
 *
 * ```
 * 人死完  →  ⭐ **无主之城**（空城）      →  被别人**占领**
 * 神死了  →  ⭐ **无信仰之城**（人还在）  →  找新神 → **新文明**
 * ```
 *
 *   ⚠️⚠️ 我最初把这两件事混成了一个字段，判据还写错了：
 *      解散条件是「0 人**且** 0 城」—— ⭐ 有城就永远不解散，
 *      于是生产代码里一座无主之城都产生不出来。
 *
 * 【⭐⭐ 犹格永远不是无主之神】
 *
 *   ⚠️⚠️ 实测踩过：不挡的话「诞生新文明」会把玩家自己发给一个 AI 文明，
 *      而犹格的理性就是那个池子 —— **理性守恒当场就破**。
 * ============================================================================
 */

namespace XWBirthTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260905)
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

		// ⚠️ 关掉自发诞生 —— ⭐ 这几条测试要**自己**决定什么时候生什么时候灭，
		//    每回合掷一次骰子会让断言变成碰运气。
		World.CivBirthParams.ChancePerTurn = 0.0f;

		World.StartGame();
	}

	/** ⭐ 给第一个文明手动建一座城 —— ⚠️ 不等 AI，那要看运气 */
	static FCivilizationHandle MakeCivWithCity(FXWWorld& World)
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		if (Civs.Num() == 0) { return FCivilizationHandle(); }

		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
		if (!Civ || Civ->People.Num() < 3) { return FCivilizationHandle(); }

		const FPerson* First = World.GetEntities().FindPerson(Civ->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(Civ->People[Index], Site);
		}

		const FCityHandle City =
			World.FoundCityAt(Site, Civs[0], TEXT("文明生灭测试城"));

		return City.IsSet() ? Civs[0] : FCivilizationHandle();
	}

	static float Audit(const FXWWorld& World)
	{
		return World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
	}

	static int32 CountUnaffiliated(const FXWWorld& World)
	{
		TArray<FPersonHandle> People;
		XWCivBirth::GetUnaffiliatedMortals(World, People);
		return People.Num();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ **人死完** → 文明覆灭，城变**无主之城**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCivDisbandTest,
	"XW.CivBirth.Disband",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCivDisbandTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWBirthTest::Build(World);

	const FCivilizationHandle Civ = XWBirthTest::MakeCivWithCity(World);
	if (!TestTrue(TEXT("得有一个建了城的文明"), Civ.IsSet())) { return false; }

	const FGodHandle God = World.FindGodOf(Civ);

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	const int32 CityCount = Cities.Num();

	const float Before = XWBirthTest::Audit(World);

	// --- ⭐⭐ 把人杀光 —— ⚠️ 这才是新界定下「文明覆灭」的判据 ---
	{
		TArray<FPersonHandle> People =
			World.GetEntities().FindCivilization(Civ)->People;
		for (FPersonHandle Person : People) { World.KillPerson(Person); }

		TestTrue(TEXT("★★ 人死完了 = 这个文明不成立了 —— "
			"⚠️ 早先还要求「而且没有城」，⭐ 于是有城就永远不解散"),
			XWCivBirth::IsCivilizationDefunct(Civ, World));
	}

	TestEqual(TEXT("★ 每回合的结算应当把它收掉"),
		XWCivBirth::TickCivilizationBirth(World), 0);

	// --- ⚠️ 文明没了 ---
	TestNull(TEXT("★ 文明实体已经不在了"),
		World.GetEntities().FindCivilization(Civ));

	// --- ⭐ 神还在，只是无主（L1-0：神是一等实体）---
	if (God.IsSet())
	{
		const FGod* Read = World.GetGods().Find(God);
		if (TestNotNull(TEXT("★★ 神**不删** —— 它是一等实体，文明只是容器"), Read))
		{
			TestTrue(TEXT("★★ 它变成**无主之神**，在天空游荡等新信徒"),
				Read->IsUnclaimed());
		}
	}

	// --- ⭐⭐ 城还在，而且是**查得到的**无主状态 ---
	{
		TArray<FCityHandle> Unclaimed;
		XWCivBirth::GetUnclaimedCities(World, Unclaimed);

		AddInfo(FString::Printf(TEXT("    灭亡前有 %d 座城 → 现在 %d 座无主之城"),
			CityCount, Unclaimed.Num()));

		TestEqual(TEXT("★★⭐ 「人死完文明覆灭**城不灭**」—— 城一座都没少"),
			Unclaimed.Num(), CityCount);

		for (FCityHandle Handle : Unclaimed)
		{
			const FCity* City = World.GetCities().Find(Handle);
			TestTrue(TEXT("★★ 无主之城是一个**查得到的状态**，"
				"⚠️ 不是一个悬垂句柄"), City && City->bUnclaimed);
			TestFalse(TEXT("★ 它不是无信仰之城 —— ⚠️ 两种状态互斥"),
				City->bFaithless);
		}
	}

	// --- ⚠️⚠️ 守恒 ---
	{
		const float After = XWBirthTest::Audit(World);
		AddInfo(FString::Printf(TEXT("    守恒误差：灭亡前 %.4f → 灭亡后 %.4f"),
			Before, After));

		TestTrue(TEXT("★★ 文明灭亡不能破坏理性守恒 —— "
			"⚠️ 人死了那份理性要**还回犹格的池子**"),
			After < World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ **神死了** → 文明覆灭，⚠️ 但人不死，城变**无信仰之城**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCivGodFallsTest,
	"XW.CivBirth.GodFalls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCivGodFallsTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWBirthTest::Build(World);

	const FCivilizationHandle Civ = XWBirthTest::MakeCivWithCity(World);
	if (!TestTrue(TEXT("得有一个建了城的文明"), Civ.IsSet())) { return false; }

	const FGodHandle GodHandle = World.FindGodOf(Civ);
	if (!TestTrue(TEXT("这个文明得有神"), GodHandle.IsSet())) { return false; }

	const int32 PeopleBefore =
		World.GetEntities().FindCivilization(Civ)->People.Num();
	const int32 UnaffiliatedBefore = XWBirthTest::CountUnaffiliated(World);
	const float AuditBefore = XWBirthTest::Audit(World);

	// --- ⚠️ 神陨落 ---
	World.GetGods().Find(GodHandle)->State = EGodState::Fallen;

	TestEqual(TEXT("★ 每回合的结算应当收拾这位死神"),
		XWCivBirth::ReapFallenGods(World), 1);

	// --- ⚠️ 文明这个壳没了 ---
	TestNull(TEXT("★ 文明覆灭 —— ⭐ 它只是个壳"),
		World.GetEntities().FindCivilization(Civ));

	// --- ⭐⭐ 但**人不死**（用户定）---
	{
		const int32 UnaffiliatedAfter = XWBirthTest::CountUnaffiliated(World);

		AddInfo(FString::Printf(
			TEXT("    神死前文明里有 %d 人；无归属的人 %d → %d"),
			PeopleBefore, UnaffiliatedBefore, UnaffiliatedAfter));

		TestEqual(TEXT("★★⭐ 「神死文明覆灭，**人不死**」—— "
			"⚠️ 那批人原样活着，只是变成了**无归属的人**"),
			UnaffiliatedAfter, UnaffiliatedBefore + PeopleBefore);
	}

	// --- ⭐⭐ 城变成**无信仰之城** ---
	{
		TArray<FCityHandle> Faithless;
		XWCivBirth::GetFaithlessCities(World, Faithless);

		TestTrue(TEXT("★★ 「城不灭」—— ⭐ 它变成**无信仰之城**：有人，缺神"),
			Faithless.Num() > 0);

		for (FCityHandle Handle : Faithless)
		{
			const FCity* City = World.GetCities().Find(Handle);
			TestFalse(TEXT("★ 它**不是**无主之城 —— ⚠️ 无主说的是没人，"
				"而这座城的人还活着"), City->bUnclaimed);
		}
	}

	TestTrue(TEXT("★★ 守恒不破 —— ⚠️ 人没死，那份理性一点都不该动"),
		XWBirthTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	AddInfo(FString::Printf(TEXT("    守恒误差：%.4f → %.4f"),
		AuditBefore, XWBirthTest::Audit(World)));

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 无信仰之城找到新神 → 新文明（⚠️ **收编原住民**）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCivFromFaithlessCityTest,
	"XW.CivBirth.FaithlessCity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCivFromFaithlessCityTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWBirthTest::Build(World);

	const FCivilizationHandle Doomed = XWBirthTest::MakeCivWithCity(World);
	if (!TestTrue(TEXT("得有一个建了城的文明"), Doomed.IsSet())) { return false; }

	// --- ⚠️ 它的神死了 ---
	const FGodHandle DeadGod = World.FindGodOf(Doomed);
	World.GetGods().Find(DeadGod)->State = EGodState::Fallen;
	XWCivBirth::ReapFallenGods(World);

	TArray<FCityHandle> Faithless;
	XWCivBirth::GetFaithlessCities(World, Faithless);
	if (!TestTrue(TEXT("得有一座无信仰之城"), Faithless.Num() > 0)) { return false; }

	// --- ⭐ 让一位场外的神降临到天上，来接手这座城 ---
	//
	//   ⚠️ M6.6-R 之后**开局不再有无主之神**（场上的神数 = 文明数）——
	//   ⭐ 想要一位可信奉的神，就得真的让它到场：那正是设计要的样子。
	FGodHandle NewGod;
	{
		World.GetGods().ForEachGod(
			[&NewGod](FGodHandle Handle, const FGod& God)
			{
				if (!NewGod.IsSet() && God.Presence == EGodPresence::Beyond)
				{
					NewGod = Handle;
				}
			});

		if (!TestTrue(TEXT("得有一位场外的神"), NewGod.IsSet())) { return false; }

		// ⭐ 屏障立着，所以它只会被挡在天上 —— 正是我们要的星辰态
		XWOuterGods::Arrive(NewGod, World);

		const FGod* Arrived = World.GetGods().Find(NewGod);
		if (!TestTrue(TEXT("它应当已经到了（挂在天上）且无主"),
			Arrived && Arrived->Presence != EGodPresence::Beyond
				&& Arrived->IsUnclaimed()))
		{
			return false;
		}
	}
	const int32 CivsBefore = World.GetEntities().GetCivilizationCount();
	const int32 UnaffiliatedBefore = XWBirthTest::CountUnaffiliated(World);

	FCivBirthResult Result;
	if (!TestTrue(TEXT("★★⭐ 无信仰之城应当能信奉一位无主之神，诞生新文明 —— "
		"⚠️ 这是 L1-0 那条循环的最后一段"),
		XWCivBirth::FoundFromFaithlessCity(Faithless[0], NewGod, World, Result)))
	{
		return false;
	}

	TestEqual(TEXT("★ 世界上多了一个文明"),
		World.GetEntities().GetCivilizationCount(), CivsBefore + 1);

	// --- ⭐⭐ **收编原住民**，不是另生一批 ---
	{
		AddInfo(FString::Printf(TEXT("    ⭐ 收编了 %d 个无归属的人（原有 %d 个）"),
			Result.Recruited, UnaffiliatedBefore));

		TestTrue(TEXT("★★⭐ 应当**收编**原住民 —— "
			"⚠️ 按新界定，神死的时候人是活着的"), Result.Recruited > 0);

		TestEqual(TEXT("★★ 无归属的人**少了**收编走的那些 —— "
			"⚠️ 要是另生一批，这个数不会变，而守恒会慢慢漂"),
			XWBirthTest::CountUnaffiliated(World),
			UnaffiliatedBefore - Result.Recruited);
	}

	// --- ⭐ 城改换门庭 ---
	{
		const FCity* City = World.GetCities().Find(Faithless[0]);
		TestFalse(TEXT("★ 这座城**不再无信仰**"), City->bFaithless);
		TestEqual(TEXT("★ 它归了新文明"), City->Civilization, Result.Civilization);
		TestTrue(TEXT("★★ 新文明的第一座城就是它的**首都**"), City->bIsCapital);
	}

	// --- ⭐⭐ 神与文明双向绑上了 ---
	{
		const FGod* God = World.GetGods().Find(NewGod);
		TestEqual(TEXT("★★ 那位无主之神**被重新信奉了**"),
			God->BelieverCivilization, Result.Civilization);

		const FCivilization* Civ =
			World.GetEntities().FindCivilization(Result.Civilization);
		TestEqual(TEXT("★ 反向也绑上了 —— ⚠️ 双向引用只写一半迟早对不上"),
			Civ->God, NewGod);

		AddInfo(FString::Printf(TEXT("    ⭐ 「%s」诞生了，信奉 %s（种子：%s）"),
			*Civ->Name, *God->Name, GetCivBirthSeedName(Result.Seed)));
	}

	TestTrue(TEXT("★★ 守恒不破"),
		XWBirthTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 无主之城：有人走进去就归他
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCivOccupyTest,
	"XW.CivBirth.Occupy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCivOccupyTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWBirthTest::Build(World);

	const FCivilizationHandle Doomed = XWBirthTest::MakeCivWithCity(World);
	if (!TestTrue(TEXT("得有一个建了城的文明"), Doomed.IsSet())) { return false; }

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Doomed, Cities);
	const FCityHandle CityHandle = Cities[0];
	const int32 CenterTile = World.GetCities().Find(CityHandle)->CenterTile;

	// --- ⚠️ 人死完 → 无主之城 ---
	{
		TArray<FPersonHandle> People =
			World.GetEntities().FindCivilization(Doomed)->People;
		for (FPersonHandle Person : People) { World.KillPerson(Person); }
		XWCivBirth::DisbandCivilization(Doomed, World);
	}

	if (!TestTrue(TEXT("城应当变成无主之城"),
		World.GetCities().Find(CityHandle)->bUnclaimed))
	{
		return false;
	}

	// --- ⭐ 让另一个文明的人走进去 ---
	FCivilizationHandle Occupier;
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		if (!TestTrue(TEXT("得有另一个文明"), Civs.Num() > 0)) { return false; }

		Occupier = Civs[0];
		const FCivilization* Civ = World.GetEntities().FindCivilization(Occupier);
		if (!TestTrue(TEXT("它得有人"), Civ->People.Num() > 0)) { return false; }

		World.PlacePersonAt(Civ->People[0], CenterTile);
	}

	TestEqual(TEXT("★ 应当有一座城易主"), XWCivBirth::TickOccupation(World), 1);

	{
		const FCity* City = World.GetCities().Find(CityHandle);
		TestFalse(TEXT("★★ 「无主之城可以被其他文明占领」—— 它不再无主"),
			City->bUnclaimed);
		TestEqual(TEXT("★ 它归了走进去的那个文明"),
			City->Civilization, Occupier);
	}

	// --- ⭐⭐ 只有无归属的人走进去 → 变成**无信仰之城** ---
	//
	//   ⚠️ 这一条是我从用户那句「其他文明**其他人**」推的 ——
	//   ⭐ 它把两种城串成一条链：空城 → 有人无神 → 找到神 → 新文明。
	{
		FXWWorld Second;
		XWBirthTest::Build(Second);

		const FCivilizationHandle Dead = XWBirthTest::MakeCivWithCity(Second);
		if (!TestTrue(TEXT("得有一个建了城的文明"), Dead.IsSet())) { return false; }

		TArray<FCityHandle> DeadCities;
		Second.GetCities().GetCitiesOf(Dead, DeadCities);
		const FCityHandle Empty = DeadCities[0];
		const int32 Center = Second.GetCities().Find(Empty)->CenterTile;

		{
			TArray<FPersonHandle> People =
				Second.GetEntities().FindCivilization(Dead)->People;
			for (FPersonHandle Person : People) { Second.KillPerson(Person); }
			XWCivBirth::DisbandCivilization(Dead, Second);
		}

		// ⭐ 造一个无归属的人，走进去
		{
			FPerson Wanderer;
			Wanderer.Name = TEXT("流浪者");
			Wanderer.State = EPersonState::InCity;
			const FPersonHandle Handle =
				Second.GetEntities().AddUnaffiliatedPerson(MoveTemp(Wanderer));
			Second.PlacePersonAt(Handle, Center);
		}

		TestEqual(TEXT("★ 应当有一座城改了状态"),
			XWCivBirth::TickOccupation(Second), 1);

		const FCity* City = Second.GetCities().Find(Empty);
		TestFalse(TEXT("★ 它不再是空城"), City->bUnclaimed);
		TestTrue(TEXT("★★⭐ 只有无归属的人走进去 → 空城变成**无信仰之城**："
			"有人了，缺一位神"), City->bFaithless);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐⭐⭐ 犹格**永远不是**无主之神
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCivYogNeverUnclaimedTest,
	"XW.CivBirth.YogNeverUnclaimed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCivYogNeverUnclaimedTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWBirthTest::Build(World);

	const FGodHandle Yog = World.GetGods().FindPlayerGod();
	if (!TestTrue(TEXT("得找得到犹格"), Yog.IsSet())) { return false; }

	const FGod* God = World.GetGods().Find(Yog);
	TestFalse(TEXT("★ 犹格确实没有信徒文明"), God->BelieverCivilization.IsSet());

	// ⭐⭐ 「没有信徒」与「等着被信奉」长得一模一样 —— ⚠️ 但它们不是一回事
	TestFalse(TEXT("★★⭐ 犹格**不算无主** —— 它没有信徒是因为它**是玩家自己**，"
		"不是因为它在等信徒"), God->IsUnclaimed());

	TArray<FGodHandle> Unclaimed;
	World.GetGods().GetUnclaimedGods(Unclaimed);
	TestFalse(TEXT("★★ 无主之神名单里**不该有**犹格"), Unclaimed.Contains(Yog));

	// ⭐⭐ 场外的神也不算无主 —— ⚠️ 它还没到，谁也信不了它
	for (FGodHandle Handle : Unclaimed)
	{
		const FGod* Other = World.GetGods().Find(Handle);
		TestTrue(TEXT("★★ 无主之神名单里**不该有**场外的神 —— "
			"⚠️ 否则「放一个外神进来 = +1 个席位」不放也照样发生"),
			Other && Other->Presence != EGodPresence::Beyond);
	}

	// --- ⚠️⚠️ 真要拿犹格去建文明，必须被挡住 ---
	//
	//   ⭐ 这一条不是防御性编程，是**实测踩到过的坑**：
	//      犹格的理性就是那个池子，审计时跳过它，什一税却真的从池子扣走
	//      → ⚠️ **守恒当场就破**。⏳ 实测第 140 回合误差 0.66，越滚越大。
	{
		FCivBirthResult Result;
		TestFalse(TEXT("★★⭐ **不能**用犹格去建一个新文明"),
			XWCivBirth::FoundInWildland(Yog, World, Result));
	}

	// --- ⭐ 长跑一段，看它会不会自己被发出去 ---
	{
		World.CivBirthParams.ChancePerTurn = 1.0f;   // ⚠️ 每回合必生
		for (int32 Turn = 0; Turn < 30; ++Turn) { World.AdvanceTurn(); }

		const FGod* After = World.GetGods().Find(Yog);
		TestFalse(TEXT("★★⭐ 跑了 30 回合、每回合都在试着生新文明，"
			"⚠️ 犹格**始终**没有被发给谁"), After->BelieverCivilization.IsSet());

		TestTrue(TEXT("★★ 而且守恒一直成立"),
			XWBirthTest::Audit(World)
				< World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 6. ⭐⭐ **真开局**：地球上什么都没有，亚当开始生人
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWNewGameTest,
	"XW.CivBirth.NewGame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWNewGameTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	{
		FMapGenParams Params;
		Params.Seed = 20260905;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 4;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeNewGame(Context);
		World.StartGame();
	}

	// --- ⭐⭐ 回合 0：地球上什么都没有 ---
	{
		TestEqual(TEXT("★★⭐ 「开局什么都没有」—— 一个文明都没有"),
			World.GetEntities().GetCivilizationCount(), 0);
		TestEqual(TEXT("★★ 一座城都没有"), World.GetCities().Num(), 0);

		// ⚠️ 场上只有犹格；⭐ 其余全在宇宙里正朝地球来
		int32 OnField = 0;
		int32 Beyond = 0;
		World.GetGods().ForEachGod(
			[&](FGodHandle, const FGod& God)
			{
				(God.Presence == EGodPresence::Beyond ? Beyond : OnField) += 1;
			});

		AddInfo(FString::Printf(TEXT("    神：场上 %d，宇宙中 %d"), OnField, Beyond));
		TestEqual(TEXT("★★⭐ 「**只有犹格在地球上**」"), OnField, 1);
		TestTrue(TEXT("★⭐ 其余全在宇宙里正一位位靠近"), Beyond > 0);

		TestTrue(TEXT("★ 屏障立着 —— ⭐ 新手保护期"),
			XWOuterGods::IsBarrierUp(World));
	}

	// --- ⭐⭐ 亚当在场 ---
	{
		const FPerson* Adam = World.GetEntities().FindPerson(World.Adam);
		if (TestNotNull(TEXT("★★⭐ 亚当开局就在地球上（第一位天使之王）"), Adam))
		{
			TestEqual(TEXT("★ 他是天使之王"), Adam->Rank, ESequenceRank::AngelKing);
			TestFalse(TEXT("★★ 他**不属于任何文明** —— ⚠️ 开局根本没有文明"),
				Adam->Civilization.IsSet());
			TestTrue(TEXT("★ 他站在地图上"), Adam->TileIndex != INDEX_NONE);
		}
	}

	// --- ⭐⭐ 亚当开始生人 ---
	{
		const float AuditBefore = XWBirthTest::Audit(World);

		int32 Born = 0;
		for (int32 Turn = 0; Turn < 10; ++Turn)
		{
			Born += XWCivBirth::TickHumanEmergence(World);
		}

		AddInfo(FString::Printf(TEXT("    10 回合里亚当生了 %d 个人"), Born));

		// ⚠️ 用户定：每回合 1–3 个
		TestTrue(TEXT("★★⭐ 「第一批人类都是亚当生的」—— 10 回合里应当生出人来"),
			Born > 0);
		TestTrue(TEXT("★ 每回合不超过 3 个（用户定 1–3）"), Born <= 30);

		// ⭐ 生出来的是**无归属的人** —— ⚠️ 还不成文明
		TestEqual(TEXT("★★ 他们全是**无归属的人** —— "
			"⚠️ 第一位外神被信仰之前不建城、不成文明"),
			XWBirthTest::CountUnaffiliated(World), Born);
		TestEqual(TEXT("★ 还是一个文明都没有"),
			World.GetEntities().GetCivilizationCount(), 0);

		AddInfo(FString::Printf(TEXT("    守恒误差：%.4f → %.4f"),
			AuditBefore, XWBirthTest::Audit(World)));
		TestTrue(TEXT("★★ 生人不能凭空造理性 —— ⭐ 那份理性来自犹格的池子"),
			XWBirthTest::Audit(World)
				< World.GetReasonPool().GetConservationTolerance());
	}

	// --- ⭐⭐ 第一位外神被信仰 → **第一个文明诞生** ---
	{
		// ⭐ 把一位外神拉到门口，让它降临（⚠️ 屏障会把它挡在天上）
		FGodHandle Newcomer;
		World.GetGods().ForEachGod(
			[&Newcomer](FGodHandle Handle, const FGod& God)
			{
				if (!Newcomer.IsSet() && God.Presence == EGodPresence::Beyond)
				{
					Newcomer = Handle;
				}
			});

		if (!TestTrue(TEXT("得有一位场外的神"), Newcomer.IsSet())) { return false; }

		XWOuterGods::Arrive(Newcomer, World);

		const FGod* God = World.GetGods().Find(Newcomer);
		TestEqual(TEXT("★ 屏障把它挡在天上"), God->Presence, EGodPresence::Star);
		TestTrue(TEXT("★ 它现在是一位**无主之神**，等着被信仰"),
			God->IsUnclaimed());

		// ⭐ 攒够人之后，这批人信了它
		for (int32 Turn = 0; Turn < 20; ++Turn)
		{
			XWCivBirth::TickHumanEmergence(World);
		}

		FCivBirthResult Result;
		const bool bBorn = XWCivBirth::FoundInWildland(Newcomer, World, Result);

		if (TestTrue(TEXT("★★⭐ 第一位外神被信仰 → **第一个文明诞生**"), bBorn))
		{
			AddInfo(FString::Printf(
				TEXT("    ⭐ 第一个文明诞生了，信奉 %s，收编 %d 人%s"),
				*God->Name, Result.Recruited,
				Result.City.IsSet() ? TEXT("，并建了城") : TEXT("（还没建城）")));

			TestEqual(TEXT("★ 世界上有了第一个文明"),
				World.GetEntities().GetCivilizationCount(), 1);
			TestTrue(TEXT("★★ 它**收编**了无归属的人，不是凭空生的"),
				Result.Recruited > 0);
			TestTrue(TEXT("★⭐ 而且真的建了城 —— ⚠️ 走的是和别人一样的"
				"「三人同格」建城规则"), Result.City.IsSet());
		}

		TestTrue(TEXT("★★ 守恒不破"),
			XWBirthTest::Audit(World)
				< World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}



// ---------------------------------------------------------------------------
// ★★★ M8.3-5：**无城的文明必须建得成城**
// ---------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHomelessCivFoundsTest, "XW.CivBirth.HomelessCivFounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHomelessCivFoundsTest::RunTest(const FString& Parameters)
{
	/**
	 * ⚠️⚠️ 这条断言盯的是一个**真实发生过**的死局：
	 *
	 *   ⭐ M6.6-R 允许「一批人信奉了神，但同格聚不够人 → 没建成城，
	 *      暂时在野地里站着」，⏳ 说好了等 AI 带他们去建城。
	 *   ⚠️ 而长跑里那位神晋升古神时，⭐⭐ **化身永远无法降临** ——
	 *      因为它的信徒文明一座城都没有。
	 *
	 * ⭐ M8.3-5 给了两条：
	 *   ① 无城文明的建城申领**出价极高**（⚠️ 抢得过任何人）
	 *   ② 无城文明**不受全局建城冷却约束**
	 *
	 * ⚠️⚠️ 为什么要单独写这条：⭐ 长跑里这一局**没再出现无城文明** ——
	 *    ⭐⭐ 而「路径没被触达」不等于「修好了」。这条教训今天已经吃过三次。
	 */

	FXWWorld World;
	XWBirthTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (Civs.Num() == 0)
	{
		AddError(TEXT("⚠️ 没有文明"));
		return false;
	}

	const FCivilizationHandle Civ = Civs[0];

	// --- ⭐ 确认它现在**一座城都没有** ---
	TArray<FCityHandle> Owned;
	World.GetCities().GetCitiesOf(Civ, Owned);
	TestEqual(TEXT("前提：这个文明还没有城"), Owned.Num(), 0);

	// --- ⭐ 把它的人聚到一起（⚠️ 建城要 RequiredFounders 个）---
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData || CivData->People.Num() < World.CityParams.RequiredFounders)
	{
		AddError(TEXT("⚠️ 人不够，用例失效"));
		return false;
	}

	const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
	if (!First || !First->IsOnMap())
	{
		AddError(TEXT("⚠️ 第一个人不在地图上"));
		return false;
	}

	const int32 Gathering = First->TileIndex;
	TArray<int32> Ring;
	World.GetGrid().GetNeighbors(Gathering, Ring);

	// ⚠️ 摆在**相邻格**上：⭐ GatherRadius = 2，够得着；
	//    ⭐⭐ 但不同格 —— 那正是 M6.6-R 里「同格聚不够人」的形状。
	for (int32 Index = 1; Index < CivData->People.Num() && Index <= Ring.Num(); ++Index)
	{
		World.PlacePersonAt(CivData->People[Index], Ring[Index - 1]);
	}

	// --- ⚠️⚠️ 把全局建城冷却**顶满** ---
	//
	//   ⭐ 冷却是全局的：任何文明建了城，所有文明都要等 CooldownTurns。
	//   ⚠️ 对一个无城文明来说，那等的每一回合都在流血。
	World.LastCityFoundedTurn = World.GetCurrentTurn();

	// --- ⭐⭐ 跑几回合，⚠️ 城必须建出来 ---
	for (int32 Index = 0; Index < 5; ++Index)
	{
		XWCityPlanner::TickCityFounding(World);
	}

	World.GetCities().GetCitiesOf(Civ, Owned);

	// ★★★ ⭐⭐ 这一条是整个 M8.3-5 的意义所在
	TestTrue(TEXT("★★★ 无城的文明在**冷却期内**也建得成城"), Owned.Num() > 0);

	if (Owned.Num() > 0)
	{
		AddInfo(FString::Printf(TEXT("⭐ 建成了：%s"),
			*World.GetCities().Find(Owned[0])->Name));
	}

	return true;
}
#endif // WITH_DEV_AUTOMATION_TESTS
