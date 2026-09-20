// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Pantheon.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 人的途径归属（M6.3-1）
 * ============================================================================
 *
 * > 用户 2026-09-04：「**正常文明的途径只有一条。**
 * >   通过区域和专家岗控制角色每一段的途径是**玩家文明特有的**，
 * >   可以放到后面玩家相关的里程碑里去。」
 *
 * ⭐⭐ 这句话把原本以为最难的一步变成了最简单的一步：
 *    途径**不用培养、不用选** —— 跟着文明所信之神走就行。
 *
 * ⭐ 落地上做成**推导 + 可覆写**：
 *
 *   ```
 *   FPerson::AssignedPathway 有值  →  用它（⏳ 只有玩家能写，M9）
 *   空（常态）                     →  ⭐ 文明 → 神 → 途径
 *   ```
 *
 * ⚠️⚠️ 之所以不在出生时写死：文明改信别的神时，所有人的途径**自动跟着变** ——
 *    ⭐ 一行同步代码都不用写，也就没有「忘了同步」这种 bug。
 * ============================================================================
 */

namespace XWPathwayTest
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
		World.StartGame();
	}

	static FGodHandle FirstOwnedGod(const FXWWorld& World)
	{
		FGodHandle Result;
		World.GetGods().ForEachGod(
			[&Result](FGodHandle Handle, const FGod& God)
			{
				if (!Result.IsSet() && God.BelieverCivilization.IsSet() && !God.bIsPlayerGod)
				{
					Result = Handle;
				}
			});
		return Result;
	}
}


// ---------------------------------------------------------------------------
// ⭐⭐ 途径跟着文明所信之神走
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPathwayOwnershipTest,
	"XW.Pathway.Ownership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPathwayOwnershipTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWPathwayTest::Build(World);

	const FGodHandle GodHandle = XWPathwayTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FCivilizationHandle CivHandle =
		World.GetGods().Find(GodHandle)->BelieverCivilization;
	const FName GodPathway = World.GetGods().Find(GodHandle)->Pathway;

	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!TestTrue(TEXT("这个文明得有人"), Civ && Civ->People.Num() > 0)) { return false; }

	const TArray<FPersonHandle> People = Civ->People;

	// --- ⭐ 文明里**所有人**都走同一条途径 ---
	{
		for (FPersonHandle Handle : People)
		{
			TestTrue(TEXT("★★ 文明里每个人的途径都 = 它所信之神的途径"),
				World.GetPathwayOf(Handle) == GodPathway);

			// ⚠️ 而他们的 `AssignedPathway` **是空的** —— 途径是推出来的，不是存的
			TestTrue(
				TEXT("★★ AI 文明的人不该有单独指派 —— 途径是推导出来的"),
				World.GetEntities().FindPerson(Handle)->AssignedPathway.IsNone());
		}

		AddInfo(FString::Printf(TEXT("    %s 的 %d 个人，途径都是「%s」"),
			*World.GetGods().Find(GodHandle)->Name, People.Num(),
			*GodPathway.ToString()));
	}

	// --- ⭐⭐ 文明改信别的神 → 途径**自动跟着变**，零同步代码 ---
	{
		// 找另一位神，把信仰改过去
		FGodHandle Other;
		FName OtherPathway;
		World.GetGods().ForEachGod(
			[&Other, &OtherPathway, GodHandle](FGodHandle Handle, const FGod& God)
			{
				if (!Other.IsSet() && Handle != GodHandle && !God.bIsPlayerGod
					&& !God.BelieverCivilization.IsSet())
				{
					Other = Handle;
					OtherPathway = God.Pathway;
				}
			});

		if (TestTrue(TEXT("得有一位无主之神可以改信"), Other.IsSet()))
		{
			World.GetGods().Find(GodHandle)->BelieverCivilization = FCivilizationHandle();
			World.GetGods().Find(Other)->BelieverCivilization = CivHandle;

			for (FPersonHandle Handle : People)
			{
				TestTrue(
					TEXT("★★ 改信之后途径**自动**变了 —— 一行同步代码都没写"),
					World.GetPathwayOf(Handle) == OtherPathway);
			}

			AddInfo(FString::Printf(TEXT("    改信 %s 之后，途径变成「%s」"),
				*World.GetGods().Find(Other)->Name, *OtherPathway.ToString()));

			// 改回去
			World.GetGods().Find(Other)->BelieverCivilization = FCivilizationHandle();
			World.GetGods().Find(GodHandle)->BelieverCivilization = CivHandle;
		}
	}

	// --- ⚠️ 无主文明的人**没有途径**（合法状态，不是错误）---
	{
		World.GetGods().Find(GodHandle)->BelieverCivilization = FCivilizationHandle();

		TestTrue(TEXT("★★ 无主文明的人没有途径 —— 空值是合法的"),
			World.GetPathwayOf(People[0]).IsNone());

		World.GetGods().Find(GodHandle)->BelieverCivilization = CivHandle;
	}

	// --- ⏳ 单独指派会**覆写**推导结果（M9 玩家特权的入口）---
	{
		const FName Fake = TEXT("Path.Wind");
		World.GetEntities().FindPerson(People[0])->AssignedPathway = Fake;

		TestTrue(TEXT("★ 单独指派覆写掉了推导结果"),
			World.GetPathwayOf(People[0]) == Fake);

		// ⚠️ 而**同一文明的其他人不受影响** —— 指派是按人的，不是按文明的
		TestTrue(TEXT("★★ 只影响被指派的那个人，其他人照旧"),
			World.GetPathwayOf(People[1]) == GodPathway);

		World.GetEntities().FindPerson(People[0])->AssignedPathway = NAME_None;
		TestTrue(TEXT("★ 清掉指派就回到推导结果"),
			World.GetPathwayOf(People[0]) == GodPathway);
	}

	// --- ⭐ 途径 id 得是**内容表里真有**的那条 ---
	{
		bool bFound = false;
		for (const FPathwayDef& Def : XWPantheonContent::GetPathways())
		{
			if (Def.Id == GodPathway) { bFound = true; break; }
		}
		TestTrue(
			TEXT("★★ 推出来的途径必须在内容表里真的存在 ——"
				 "否则技能挂上去会**静默地什么都学不到**"),
			bFound);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
