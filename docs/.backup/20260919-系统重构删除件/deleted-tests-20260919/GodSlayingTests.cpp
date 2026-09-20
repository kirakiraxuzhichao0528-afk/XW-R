// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Movement/MapOccupancy.h"
#include "World/Combat.h"
#include "World/CombatStats.h"
#include "World/DivineState.h"
#include "World/DivinityLedger.h"
#include "World/AppeasementTypes.h"
#include "World/OuterGods.h"
#include "World/Sequence.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⭐⭐ 弑神与特质道具化（M7.5）
 * ============================================================================
 *
 * 【⭐⭐ 这一步接的是四个「写好了没人调」的洞】
 *
 *   ① 消灭 / 拦截 —— ⚠️ 从来没打过一场仗，直接置为陨落
 *   ② 弑神者那 1/3 —— ⚠️ `Slayer` 参数留了很久，**没人传过**
 *   ③ 特质回到可抢 —— ⚠️⚠️ `KillPerson` **根本不调** `ReleaseTraitsOf`
 *   ④ `Expel` —— ⚠️ **没有任何生产调用方**
 *
 * 【⚠️⚠️ 其中 ③ 最狠】
 *   ⭐ 杀掉一位天使之王，他的特质**永远锁在一个死人的句柄上** ——
 *      ⚠️ 而 M6.5 白纸黑字写着「杀掉对方的天使之王来抢特质」。
 *   ⭐⭐ **那句话在 M7.5 之前一直是假的。**
 * ============================================================================
 */

namespace XWSlayTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260907)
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

		// ⚠️ 测试自己摆局面 —— ⭐ 关掉自动的那几套
		World.bAIWarPlanning = false;
		World.bAIGodHunt = false;
		World.CityDefenseParams.bAutoGarrison = false;
		World.CityDefenseParams.bBombardment = false;
	}

	/** ⭐ 造一个指定序列的人（⚠️ 不放地图） */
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


	/**
	 * ⭐⭐ 攒一支**天使之王小队** —— ⚠️ 必须**跨文明**。
	 *
	 * ⚠️⚠️ 这里踩过一个坑：一开始给同一个文明造三个天使之王，
	 *    ⭐ 结果**只造出来一个** —— `FEntityRegistry::AddPerson` 会查名额，
	 *       而**天使之王每条途径只有 1 个**（M6 的名额约束，途径与文明一对一）。
	 *
	 * ⭐⭐ 于是用户那句「**三个天使之王组队能打赢**」有了更强的含义：
	 *    ⚠️ 单个文明**永远凑不出三个** —— 那是一场**跨文明的联手**。
	 *    ⭐ 而这正合世界观：屏障之所以撤得掉，靠的就是
	 *       「犹格 + 古神 + 马上到来的天使之王」一起顶住。
	 *
	 * ⏳ 这里前几个挂在不同文明名下，⭐ 不够就用**无归属的人**兜底
	 *    （⚠️ 无归属不占谁的名额）。
	 */
	static void MakeKingSquad(FXWWorld& World, const TArray<FCivilizationHandle>& Civs,
		int32 Count, TArray<FPersonHandle>& Out)
	{
		Out.Reset();

		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FCivilizationHandle Civ =
				Civs.IsValidIndex(Index) ? Civs[Index] : FCivilizationHandle();

			const FString Name = FString::Printf(TEXT("天使之王%d"), Index + 1);

			FPersonHandle Who = MakePerson(World, Civ, ESequenceRank::AngelKing, *Name);

			// ⚠️ 那个文明的名额已经被占了 —— ⭐ 退回**无归属**（不占谁的名额）
			if (!Who.IsSet())
			{
				Who = MakePerson(World, FCivilizationHandle(),
					ESequenceRank::AngelKing, *Name);
			}

			if (!Who.IsSet()) { continue; }

			// ⭐ 给足理性 —— ⚠️ 不然弑神者接不住那 1/3，测的就变成外泄了。
			//
			//   ⚠️⚠️ **必须走 `Withdraw`**，不能直接赋值 ——
			//      ⭐ 理性是全局守恒量，⚠️ 直接赋值就是**凭空造理性**，
			//         而守恒审计会当场抓到（实测误差 30000）。
			if (FPerson* Person = World.GetEntities().FindPerson(Who))
			{
				Person->ReasonCapacity = 500.0f;
				Person->CurrentReason += World.GetReasonPool().Withdraw(500.0f);
			}
			Out.Add(Who);
		}
	}


	/** ⭐ 内容表里随便一个特质 def */
	static FName AnyTraitDefId()
	{
		TArray<FName> Ids;
		XWItems::GetDefsByCategory(XWItems::GetTraitCategory(), Ids);
		return Ids.Num() > 0 ? Ids[0] : FName();
	}

	/** ⭐ 找一位场外的神，把它拽到地上（造一个化身） */
	static FGodHandle PlantWalkingGod(FXWWorld& World, int32 Tile)
	{
		FGodHandle Found;
		World.GetGods().ForEachGod(
			[&Found](FGodHandle Handle, const FGod& God)
			{
				if (!Found.IsSet() && !God.bIsPlayerGod
					&& God.State != EGodState::Fallen)
				{
					Found = Handle;
				}
			});

		FGod* God = World.GetGods().Find(Found);
		if (!God) { return FGodHandle(); }

		God->Presence = EGodPresence::Walking;
		God->Divinity = 300.0f;

		const FPersonHandle Avatar = MakePerson(World, FCivilizationHandle(),
			ESequenceRank::God, *God->Name);

		if (Avatar.IsSet() && World.PlacePersonAt(Avatar, Tile))
		{
			God->Avatar = Avatar;
			return Found;
		}
		return FGodHandle();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 消灭一位神：**要真打一场**，⚠️ 打输了它还站在那儿
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSlayGodTest,
	"XW.GodSlaying.Kill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSlayGodTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSlayTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	// ⭐ 找一块空地把神种上去
	int32 Tile = INDEX_NONE;
	{
		const FHexGrid& Grid = World.GetGrid();
		for (int32 Index = 0; Index < Grid.GetWidth() * Grid.GetHeight(); ++Index)
		{
			if (!World.GetOccupancy().IsOccupied(Index)
				&& XWMovement::IsPassable(World.GetMap().GetTile(Index),
					World.MovementParams))
			{
				Tile = Index;
				break;
			}
		}
	}
	if (!TestTrue(TEXT("得有空地"), Tile != INDEX_NONE)) { return false; }

	const FGodHandle God = XWSlayTest::PlantWalkingGod(World, Tile);
	if (!TestTrue(TEXT("神站到地上了"), God.IsSet())) { return false; }

	// --- ⚠️ 没带人去 → 打不了 ---
	{
		World.OuterGodParams.AngelKingsToKill = 0;   // ⏳ 门槛先放开，测的是别的

		TestEqual(TEXT("★★⭐ **没带人去就动不了手** —— "
			"⚠️ M7.5 之前这里直接置为陨落，⭐ 一场仗都不用打"),
			(int32)XWOuterGods::Expel(God, EExpulsion::Kill, World),
			(int32)EExpulsionResult::NoAttackers);

		TestNotEqual(TEXT("★ 神还活着"),
			(int32)World.GetGods().Find(God)->State, (int32)EGodState::Fallen);
	}

	// --- ⚠️⚠️ 带一个凡人去 → **打输了，神还站在那儿** ---
	{
		TArray<FPersonHandle> Weaklings;
		Weaklings.Add(XWSlayTest::MakePerson(World, Civs[0],
			ESequenceRank::Mortal, TEXT("送死的凡人")));

		TestEqual(TEXT("★★★⭐ **打输了** —— ⚠️ 这才是「消灭」与「驱逐」的区别："
			"⭐ 驱逐花的是犹格之力（必成，但它会回来），"
			"⚠️ 消灭花的是**人命**（可能失败，但成了就是永久的）"),
			(int32)XWOuterGods::Expel(God, EExpulsion::Kill, World, Weaklings),
			(int32)EExpulsionResult::AttackFailed);

		TestNotEqual(TEXT("★★ 神**还站在那儿**"),
			(int32)World.GetGods().Find(God)->State, (int32)EGodState::Fallen);
	}

	// --- ⭐⭐ 带三个天使之王去 → 打赢，⚠️ 而且**弑神者拿到那 1/3** ---
	{
		const float Divinity = World.GetGods().Find(God)->Divinity;

		// ⭐⭐ **跨文明**的三王小队 —— ⚠️ 单个文明凑不出三个（名额只有 1）
		TArray<FPersonHandle> Kings;
		XWSlayTest::MakeKingSquad(World, Civs, 3, Kings);

		if (!TestEqual(TEXT("凑齐了三个天使之王"), Kings.Num(), 3)) { return false; }

		TestEqual(TEXT("★★★⭐ 三个天使之王**打赢了**"),
			(int32)XWOuterGods::Expel(God, EExpulsion::Kill, World, Kings),
			(int32)EExpulsionResult::Done);

		TestEqual(TEXT("★★ 神**陨落**了 —— ⚠️ 不是删掉，⭐ 陨落也是一种在场"),
			(int32)World.GetGods().Find(God)->State, (int32)EGodState::Fallen);

		// --- ⭐⭐⭐ 弑神者那 1/3 ---
		float Taken = 0.0f;
		for (FPersonHandle Who : Kings)
		{
			if (const FPerson* Person = World.GetEntities().FindPerson(Who))
			{
				Taken += Person->GetHeldDivinity();
			}
		}

		TestTrue(FString::Printf(
			TEXT("★★★⭐ **弑神者真的拿到神性了**（%.1f / 总共 %.1f）—— "
				"⚠️⚠️ `ReleaseOnFall` 的 `Slayer` 参数从 M6.7 起就留着，"
				"⭐ 而在 M7.5 之前**没有任何生产代码传过它**"),
			Taken, Divinity),
			Taken > 0.0f);

		// ⭐ 观测（⚠️ 不是断言）：三个天使之王打一位神是什么光景
		int32 Standing = 0;
		for (FPersonHandle Who : Kings)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Who);
			if (Person && Person->IsStanding()) { ++Standing; }
		}

		AddInfo(FString::Printf(
			TEXT("⭐ 三个天使之王打一位神：打赢了，事后还站着 %d 个 "
				"（⏳ 靶子是「组队能赢，但要死人」）"), Standing));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 拦截：**抽象战** —— ⚠️ 地球外没有格子
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWInterceptTest,
	"XW.GodSlaying.Intercept",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWInterceptTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSlayTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	// ⭐ 找一位**还在场外**的神
	FGodHandle Beyond;
	World.GetGods().ForEachGod(
		[&Beyond](FGodHandle Handle, const FGod& God)
		{
			if (!Beyond.IsSet() && !God.bIsPlayerGod
				&& God.Presence == EGodPresence::Beyond
				&& God.State != EGodState::Fallen)
			{
				Beyond = Handle;
			}
		});
	if (!TestTrue(TEXT("得有一位场外的神"), Beyond.IsSet())) { return false; }

	World.OuterGodParams.AngelKingsToIntercept = 0;   // ⏳ 门槛放开
	World.GetGods().Find(Beyond)->Divinity = 300.0f;

	const int32 PeopleBefore = World.GetEntities().GetPersonCount();

	// --- ⚠️ 地上的神拦截不了 ---
	{
		TArray<FPersonHandle> Any;
		Any.Add(XWSlayTest::MakePerson(World, Civs[0],
			ESequenceRank::AngelKing, TEXT("待命的王")));

		FGod* God = World.GetGods().Find(Beyond);
		God->Presence = EGodPresence::Walking;

		TestEqual(TEXT("★⭐ **落地的神拦截不了** —— "
			"⚠️ 拦截的定义就是「还在场外时就在地球外解决」"),
			(int32)XWOuterGods::Expel(Beyond, EExpulsion::Intercept, World, Any),
			(int32)EExpulsionResult::WrongPresence);

		God = World.GetGods().Find(Beyond);
		God->Presence = EGodPresence::Beyond;
	}

	// --- ⭐⭐ 抽象战：⚠️ 全程不碰地图 ---
	{
		// ⭐⭐ **跨文明**的三王小队 —— ⚠️ 单个文明凑不出三个（名额只有 1）
		TArray<FPersonHandle> Kings;
		XWSlayTest::MakeKingSquad(World, Civs, 3, Kings);

		if (!TestEqual(TEXT("凑齐了三个天使之王"), Kings.Num(), 3)) { return false; }

		const int32 OccupiedBefore = World.GetOccupancy().GetOccupiedTileCount();

		TestEqual(TEXT("★★★⭐ **在地球外把它解决了**（用户定：甲，抽象战）"),
			(int32)XWOuterGods::Expel(Beyond, EExpulsion::Intercept, World, Kings),
			(int32)EExpulsionResult::Done);

		TestEqual(TEXT("★★ 它陨落了"),
			(int32)World.GetGods().Find(Beyond)->State, (int32)EGodState::Fallen);

		TestEqual(TEXT("★★⭐ **地图一点没动** —— "
			"⚠️ 地球外没有格子，⭐ 临时化身自始至终没落过地"),
			World.GetOccupancy().GetOccupiedTileCount(), OccupiedBefore);
	}

	// --- ⚠️ 临时化身要收回去，⭐ 别在世界上留幽灵 ---
	{
		int32 Ghosts = 0;
		World.GetEntities().ForEachPerson(
			[&Ghosts](FPersonHandle, const FPerson& Person)
			{
				if (Person.Rank == ESequenceRank::God) { ++Ghosts; }
			});

		TestEqual(TEXT("★★⭐ 打完之后**没有留下幽灵化身**"), Ghosts, 0);
	}

	// --- ⭐ 守恒还得平 ---
	{
		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		TestTrue(FString::Printf(TEXT("★★★⭐ **理性守恒**（误差 %.6f）"), Error),
			FMath::Abs(Error) <= World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐⭐ 特质是**道具** —— ⚠️⚠️ 那句「杀掉天使之王来抢特质」以前是假的
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWTraitLootTest,
	"XW.GodSlaying.TraitLoot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWTraitLootTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSlayTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有两个文明"), Civs.Num() >= 2)) { return false; }

	// ⭐ 手工摆一份特质，⚠️ 让它长在一个"天使之王"身上
	const FPersonHandle King = XWSlayTest::MakePerson(World, Civs[0],
		ESequenceRank::AngelKing, TEXT("持有特质的天使之王"));
	const FPersonHandle Killer = XWSlayTest::MakePerson(World, Civs[1],
		ESequenceRank::Angel, TEXT("弑王者"));

	const FItemHandle TraitItem = XWItems::Create(World,
		XWSlayTest::AnyTraitDefId(), FItemLocation::ContainedBy(King));

	TestFalse(TEXT("★ 有人容纳着，所以不可抢"),
		World.Items.Find(TraitItem)->Where.IsUnowned());

	// --- ⭐⭐⭐ 杀了他 → 特质**转进杀死者的道具栏** ---
	TestTrue(TEXT("★ 杀掉天使之王"), World.KillPerson(King, Killer));

	TestEqual(TEXT("★★★⭐ 特质**转给了杀死者**（2026-09-07 用户定：乙）—— "
		"⚠️⚠️ M7.5 之前 `KillPerson` **根本不碰特质**，"
		"⭐ 那份特质会永远锁在一个死人的句柄上，"
		"⭐⭐ 而 M6.5 白纸黑字写的「杀掉对方的天使之王来抢特质」**一直是假的**"),
		World.Items.Find(TraitItem)->Where.Person, Killer);

	TestFalse(TEXT("★★ 他只是**拿着**，还没容纳"),
		World.Items.Find(TraitItem)->Where.Place == EItemPlace::Contained);

	TestFalse(TEXT("★ 拿在别人手上，所以不算"),
		World.Items.Find(TraitItem)->Where.IsUnowned());

	// --- ⭐⭐ 「拿到 ≠ 容纳」：⚠️ 一个天使拿着它，⭐ 但还不是天使之王 ---
	{
		const FPerson* Person = World.GetEntities().FindPerson(Killer);
		TestEqual(TEXT("★★⭐ **拿到不等于容纳** —— "
			"⚠️ 他还是天使，⭐ 而那正是「不会接不住」的原因："
			"特质可以当道具先揣着"),
			(int32)Person->Rank, (int32)ESequenceRank::Angel);
	}

	// --- ⭐ 够得着：⚠️ 在他手上 → 够得着；别人够不着 ---
	{
		TestTrue(TEXT("★★ 东西在他手上，他够得着"),
			XWSequence::CanReachTrait(Killer, TraitItem, World));

		const FPersonHandle Outsider = XWSlayTest::MakePerson(World, Civs[0],
			ESequenceRank::Angel, TEXT("眼馋的外人"));

		TestFalse(TEXT("★★⭐ **别人够不着** —— ⚠️ 想要就去抢；"
			"⭐ M7.5 之前谁都能拿走任何一份，那时「抢」没有意义"),
			XWSequence::CanReachTrait(Outsider, TraitItem, World));
	}

	// --- ⭐⭐ 没有杀死者的死 → 回到**可抢** ---
	{
		const FPersonHandle Lonely = XWSlayTest::MakePerson(World, Civs[0],
			ESequenceRank::AngelKing, TEXT("无人问津地死去的王"));

		const FItemHandle SecondItem = XWItems::Create(World,
			XWSlayTest::AnyTraitDefId(), FItemLocation::ContainedBy(Lonely));

		World.KillPerson(Lonely);   // ⚠️ 不传杀死者

		TestTrue(TEXT("★★⭐ 没有杀死者 → 特质**回到可抢** —— "
			"⭐ 病死的、献祭的、自爆的都走这条"),
			World.Items.Find(SecondItem)->Where.IsUnowned());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ AI 会去打外神 —— ⚠️ 不接的话「神死 ≥ 3」永远到不了
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGodHuntTest,
	"XW.GodSlaying.GodHunt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGodHuntTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSlayTest::Build(World);
	World.bAIGodHunt = true;
	World.OuterGodParams.AngelKingsToIntercept = 0;
	World.OuterGodParams.AngelKingsToKill = 0;

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	// --- ⚠️ 没人打得动 → 一位都不死 ---
	{
		TestEqual(TEXT("★⭐ 场上只有凡人时**一位神都杀不了** —— "
			"⚠️ 这是对的，不是 bug"),
			XWOuterGods::TickGodHunt(World), 0);
	}

	// --- ⭐⭐ 攒出一支打得动的队伍 ---
	{
		// ⭐⭐ **跨文明**攒队 —— ⚠️ 一个文明只出得起一个天使之王
		TArray<FPersonHandle> Squad;
		XWSlayTest::MakeKingSquad(World, Civs, 4, Squad);

		if (!TestTrue(TEXT("攒出了一支打得动的队伍"), Squad.Num() >= 3))
		{
			return false;
		}

		const int32 Slain = XWOuterGods::TickGodHunt(World);

		TestTrue(TEXT("★★★⭐ **AI 真的弄死了一位神** —— "
			"⚠️⚠️ `Expel` 在 M7.5 之前**没有任何生产调用方**，"
			"⭐ 而杀神的唯一路径就是它：⭐⭐ 不接的话「神死 ≥ 3」永远到不了"),
			Slain >= 1);

		AddInfo(FString::Printf(TEXT("⭐ 这一回合弄死了 %d 位"), Slain));
	}

	// --- ⭐ 总开关关得掉 ---
	{
		World.bAIGodHunt = false;
		TestEqual(TEXT("★ 关掉之后一位都不打"), XWOuterGods::TickGodHunt(World), 0);
	}

	return true;
}



// ---------------------------------------------------------------------------
// ⭐⭐⭐ 回归：**带着安抚物死掉，守恒不能破**
// ---------------------------------------------------------------------------
//
//   ⚠️⚠️ 这条一开始是**探针**，它当场量到了一个活着的漏洞：
//
//   ```
//   死之前 守恒误差 = 0.0000
//   死之后 守恒误差 = 50.0000      ⚠️ 50 点理性直接从账上消失
//   ```
//
//   ⭐ 根因：`KillPerson` 不管身上的安抚物，而审计**硬编码枚举每一个容器**。
//   ⭐⭐ M7.6 的全局道具系统修掉了它 —— ⚠️ 这条从此是**断言**，不是观测。
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWItemLeakRegressionTest,
	"XW.GodSlaying.ItemLeakRegression",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWItemLeakRegressionTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSlayTest::Build(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (!TestTrue(TEXT("得有文明"), Civs.Num() >= 1)) { return false; }

	const FPersonHandle Who = XWSlayTest::MakePerson(World, Civs[0],
		ESequenceRank::Mortal, TEXT("带着安抚物的人"));

	// ⭐ 给他一件凝固了 50 点理性的安抚物（⚠️ 走 Withdraw，别凭空造）
	{
		FPerson* Person = World.GetEntities().FindPerson(Who);
		FItemInstance Item;
		Item.DefId = TEXT("Appeasement.Generic");
		Item.StoredReason = World.GetReasonPool().Withdraw(50.0f);
		XWItems::PlaceInstance(World, MoveTemp(Item), FItemLocation::OnPerson(Who));
	}

	const float Before = World.GetReasonPool().AuditConservation(
		World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
	TestEqual(TEXT("★ 死之前守恒是平的"), Before, 0.0f);

	World.KillPerson(Who);

	const float After = World.GetReasonPool().AuditConservation(
		World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
	TestEqual(TEXT("★★★⭐ **带着安抚物死掉，守恒仍然是平的** —— "
		"⚠️⚠️ M7.6 之前这里是 **50**：那 50 点理性随人一起消失，"
		"⭐ 而审计不会报错，因为它压根不知道那件东西存在过"),
		After, 0.0f);

	AddInfo(FString::Printf(TEXT("⭐ 守恒误差：死之前 %.4f → 死之后 %.4f"),
		Before, After));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
