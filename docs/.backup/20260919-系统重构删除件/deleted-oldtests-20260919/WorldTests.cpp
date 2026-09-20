// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * FXWWorld 的测试
 * ============================================================================
 *
 * 这一层的价值在于**跨系统的一致性**：
 * 移动一个人要同时改位置、占位索引、移动力、视野，一个都不能漏。
 * ============================================================================
 */

namespace XWWorldTest
{
	static void BuildWorld(FXWWorld& World, int32 Seed = 20260830)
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
// 1. 开局
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldSetupTest,
	"XW.World.Setup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldSetupTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWWorldTest::BuildWorld(World);

	TestTrue(TEXT("世界应有效"), World.IsValid());
	TestEqual(TEXT("应在第 1 回合"), World.GetCurrentTurn(), 1);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	TestEqual(TEXT("文明数应与起始点数一致"),
		Civs.Num(), World.GetGenResult().StartPositions.Num());
	TestTrue(TEXT("应至少有一个文明"), Civs.Num() > 0);

	// 每个文明都该有人，且都在可通行的格上
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* Civilization = World.GetEntities().FindCivilization(Civ);
		if (!Civilization || Civilization->People.Num() == 0)
		{
			AddError(TEXT("有文明一个人都没有"));
			return false;
		}

		for (FPersonHandle Handle : Civilization->People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person || !Person->IsOnMap())
			{
				AddError(TEXT("人不在地图上"));
				return false;
			}
			if (!XWMovement::IsPassable(
				World.GetMap().GetTile(Person->TileIndex), World.MovementParams))
			{
				AddError(TEXT("★ 有人被放在了不可通行的格上"));
				return false;
			}
			if (Person->Name.IsEmpty())
			{
				AddError(TEXT("人没有姓名"));
				return false;
			}
		}

		// 每个文明都该有自己的认知，且开局就看得见一片
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Civ);
		if (!Knowledge)
		{
			AddError(TEXT("文明没有认知"));
			return false;
		}
		if (Knowledge->GetVisibleCount() == 0)
		{
			AddError(TEXT("开局应当已经能看见一片区域"));
			return false;
		}
	}

	// 占位索引应与人数对得上
	int32 OnMapCount = 0;
	World.GetEntities().ForEachPerson(
		[&OnMapCount](FPersonHandle, const FPerson& Person)
		{
			if (Person.IsOnMap()) { ++OnMapCount; }
		});
	TestTrue(TEXT("占位索引应有内容"), World.GetOccupancy().GetOccupiedTileCount() > 0);
	TestTrue(TEXT("占位格数不应超过在地图上的人数"),
		World.GetOccupancy().GetOccupiedTileCount() <= OnMapCount);

	return true;
}


// ---------------------------------------------------------------------------
// 2. ★ 移动的跨系统一致性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldMovementTest,
	"XW.World.Movement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldMovementTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWWorldTest::BuildWorld(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilizationHandle Civ = Civs[0];
	const FPersonHandle Traveler = World.GetEntities().FindCivilization(Civ)->People[0];

	const int32 StartTile = World.GetEntities().FindPerson(Traveler)->TileIndex;
	const float StartMovement = World.GetEntities().FindPerson(Traveler)->MovementLeft;

	TestTrue(TEXT("开局应有移动力"), StartMovement > 0.0f);

	// 找一个走得到的相邻格
	int32 Target = INDEX_NONE;
	{
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(StartTile, Neighbors);
		for (int32 TileIndex : Neighbors)
		{
			if (XWMovement::IsPassable(
					World.GetMap().GetTile(TileIndex), World.MovementParams)
				&& !World.GetOccupancy().IsOccupied(TileIndex))
			{
				Target = TileIndex;
				break;
			}
		}
	}

	if (Target == INDEX_NONE)
	{
		AddWarning(TEXT("这张图上找不到可移动的相邻格，跳过移动检查"));
		return true;
	}

	const int32 ExploredBefore = World.GetKnowledge(Civ)->GetExploredCount();

	TestTrue(TEXT("移动应成功"), World.MovePersonTo(Traveler, Target));

	// --- 四处都要更新，一处都不能漏 ---
	const FPerson* Person = World.GetEntities().FindPerson(Traveler);

	TestEqual(TEXT("① 位置应更新"), Person->TileIndex, Target);
	TestTrue(TEXT("② 移动力应扣减"), Person->MovementLeft < StartMovement);

	TestEqual(TEXT("③ 占位索引：旧格应清空"),
		World.GetOccupancy().GetPeopleAt(StartTile).Num(), 0);
	TestEqual(TEXT("③ 占位索引：新格应有人"),
		World.GetOccupancy().GetPeopleAt(Target).Num(), 1);

	TestTrue(TEXT("④ 视野应已刷新（探索范围不减）"),
		World.GetKnowledge(Civ)->GetExploredCount() >= ExploredBefore);
	TestTrue(TEXT("④ 新位置应可见"), World.GetKnowledge(Civ)->IsVisible(Target));

	// --- 移动力耗尽后不能再走 ---
	{
		FPerson* Mutable = World.GetEntities().FindPerson(Traveler);
		Mutable->MovementLeft = 0.0f;

		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Target, Neighbors);
		for (int32 TileIndex : Neighbors)
		{
			if (XWMovement::IsPassable(
				World.GetMap().GetTile(TileIndex), World.MovementParams))
			{
				TestFalse(TEXT("★ 移动力耗尽后不应能移动"),
					World.MovePersonTo(Traveler, TileIndex));
				break;
			}
		}
	}

	// --- 回合推进应恢复移动力 ---
	World.AdvanceTurn();
	TestEqual(TEXT("应进到第 2 回合"), World.GetCurrentTurn(), 2);
	TestEqual(TEXT("★ 回合开始应恢复移动力"),
		World.GetEntities().FindPerson(Traveler)->MovementLeft,
		World.GetEntities().FindPerson(Traveler)->MaxMovement);

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐ 移动他人不应给别的文明免费情报
// ---------------------------------------------------------------------------
/**
 * `MovePersonTo` 只刷新**移动者自己**文明的认知。
 *
 * 若顺手把所有文明都刷一遍，等于每次有人动一下，全世界都立刻重新观察一遍 ——
 * 那是免费的即时情报，"AI 会误判"就被悄悄削弱了。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldKnowledgeScopeTest,
	"XW.World.KnowledgeScope",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldKnowledgeScopeTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWWorldTest::BuildWorld(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	if (Civs.Num() < 2)
	{
		AddWarning(TEXT("文明数不足 2，跳过"));
		return true;
	}

	const FCivilizationHandle Mover = Civs[0];
	const FCivilizationHandle Bystander = Civs[1];

	const int32 BystanderExploredBefore =
		World.GetKnowledge(Bystander)->GetExploredCount();

	// 让第一个文明的人到处走
	const FCivilization* MoverCiv = World.GetEntities().FindCivilization(Mover);
	for (FPersonHandle Handle : MoverCiv->People)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { continue; }

		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Person->TileIndex, Neighbors);
		for (int32 TileIndex : Neighbors)
		{
			if (World.MovePersonTo(Handle, TileIndex))
			{
				break;
			}
		}
	}

	TestEqual(TEXT("★ 旁观文明的探索范围不应因别人移动而变化"),
		World.GetKnowledge(Bystander)->GetExploredCount(), BystanderExploredBefore);

	return true;
}


// ---------------------------------------------------------------------------
// 4. 多回合运行的稳定性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWWorldRunTest,
	"XW.World.Run",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWWorldRunTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWWorldTest::BuildWorld(World);

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);

	// 跑 30 回合，每回合让每个人随机走一步 —— 模拟"世界在动"
	FRandomStream Stream(4242);

	for (int32 Turn = 0; Turn < 30; ++Turn)
	{
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);

		for (FPersonHandle Handle : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person || !Person->IsOnMap())
			{
				continue;
			}

			TArray<int32> Neighbors;
			World.GetGrid().GetNeighbors(Person->TileIndex, Neighbors);
			if (Neighbors.Num() > 0)
			{
				World.MovePersonTo(Handle,
					Neighbors[Stream.RandRange(0, Neighbors.Num() - 1)]);
			}
		}

		World.AdvanceTurn();
	}

	TestEqual(TEXT("应跑到第 31 回合"), World.GetCurrentTurn(), 31);

	// --- 跑完之后各系统仍应自洽 ---
	int32 OnMapCount = 0;
	World.GetEntities().ForEachPerson(
		[&](FPersonHandle Handle, const FPerson& Person)
		{
			if (!Person.IsOnMap())
			{
				return;
			}
			++OnMapCount;

			// 每个人都必须出现在自己所在格的占位索引里
			if (!World.GetOccupancy().GetPeopleAt(Person.TileIndex).Contains(Handle))
			{
				AddError(FString::Printf(
					TEXT("★ %s 在第 %d 格，但占位索引里没有他 —— 索引与真相不同步"),
					*Person.Name, Person.TileIndex));
			}

			// 谁也不该站在不可通行的格上
			if (!XWMovement::IsPassable(
				World.GetMap().GetTile(Person.TileIndex), World.MovementParams))
			{
				AddError(FString::Printf(
					TEXT("★ %s 站在了不可通行的格上"), *Person.Name));
			}
		});

	TestTrue(TEXT("跑完后仍应有人在地图上"), OnMapCount > 0);

	// 探索范围应当扩大了
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Civ);
		if (Knowledge->GetExploredCount() == 0)
		{
			AddError(TEXT("跑了 30 回合还是一格都没探索"));
			return false;
		}
		// 认知的地图尺寸必须与真实地图一致
		if (Knowledge->GetBelievedMap().GetTileCount() != World.GetMap().GetTileCount())
		{
			AddError(TEXT("认知地图与真实地图尺寸不符"));
			return false;
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
