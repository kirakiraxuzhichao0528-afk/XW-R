// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "World/Loyalty.h"
#include "World/ImprovementTypes.h"
#include "World/TileAppeal.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 信仰坚定度 + 魅力度（M5.4）
 * ============================================================================
 *
 * ⭐⭐ 这是**整个玩家玩法的主干道**：玩家不可能靠打仗颠覆一个文明，
 *   只能让他们自己散架（L2-7）。
 *
 * ⚠️ 八条压力源里只有五条现在做得了。做不了的三条**必须贡献恒为 0
 *   且明确标注** —— 与 M4.4 的尤里卡条件同一套。
 *   ⚠️⚠️ 而且要**专门断言它们确实是 0**：
 *      "没做"和"算出来正好是 0"在数字上长得一模一样。
 * ============================================================================
 */

namespace XWLoyaltyTest
{
	static FCityHandle FoundFor(FXWWorld& World, FCivilizationHandle Civ,
		const TCHAR* Name)
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData || CivData->People.Num() < 3) { return FCityHandle(); }

		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}
		return World.FoundCityAt(Site, Civ, Name);
	}

	static void Grow(FXWWorld& World, FCityHandle City, int32 Target)
	{
		FCity* CityData = World.GetCities().Find(City);
		if (!CityData) { return; }

		while (CityData->GetPopulation() < Target)
		{
			FPerson Person;
			Person.Name = TEXT("填充市民");
			Person.ReasonCapacity = 10.0f;
			Person.State = EPersonState::InCity;

			const FPersonHandle Handle = World.GetEntities().AddPerson(
				CityData->Civilization, MoveTemp(Person));
			if (!Handle.IsSet()) { break; }

			World.GetCities().AddCitizen(City, Handle, World.GetEntities());
			CityData = World.GetCities().Find(City);
		}
		CityData->BaseHousing = static_cast<float>(Target) + 6.0f;
		CityData->Housing = CityData->BaseHousing;
	}

	static bool Build(FXWWorld& World, FCivilizationHandle& OutA,
		FCivilizationHandle& OutB, FCityHandle& OutCityA)
	{
		FMapGenParams Params;
		Params.Seed = 20260901;
		Params.HexWidth = 40;
		Params.HexHeight = 26;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 2;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
		World.StartGame();

		// ⚠️ 关掉别的 AI —— 这个测试只看坚定度
		World.bAIBuildPlanning = false;
		World.bAIImprovePlanning = false;
		World.bAITradePlanning = false;

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		if (Civs.Num() < 2) { return false; }

		OutA = Civs[0];
		OutB = Civs[1];
		OutCityA = FoundFor(World, OutA, TEXT("甲城"));
		return OutCityA.IsSet();
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 魅力度：文明6 的规则
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAppealTest,
	"XW.Loyalty.Appeal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAppealTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 分档（文明6 真值）---
	{
		TestEqual(TEXT("★ ≥4 是惊艳"), GetAppealBand(4), EAppealBand::Breathtaking);
		TestEqual(TEXT("★ 2~3 是迷人"), GetAppealBand(2), EAppealBand::Charming);
		TestEqual(TEXT("★ −1~1 是一般"), GetAppealBand(0), EAppealBand::Average);
		TestEqual(TEXT("★ −3~−2 是不宜"), GetAppealBand(-2), EAppealBand::Uninviting);
		TestEqual(TEXT("★ ≤−4 是恶心"), GetAppealBand(-4), EAppealBand::Disgusting);
	}

	FXWWorld World;
	FCivilizationHandle CivA, CivB;
	FCityHandle CityA;
	if (!XWLoyaltyTest::Build(World, CivA, CivB, CityA))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}

	const FCity* City = World.GetCities().Find(CityA);

	// --- ⭐⭐ 山脉：基础 4，且**不受周围影响**（文明6 真规则）---
	{
		int32 Mountain = INDEX_NONE;
		const int32 TileCount = World.GetMap().GetTileCount();
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			if (World.GetMap().GetTile(Index).Elevation == EElevationType::Mountains)
			{
				Mountain = Index;
				break;
			}
		}

		if (Mountain != INDEX_NONE)
		{
			const int32 Appeal = XWAppeal::Compute(Mountain, World.GetMap(),
				World.GetGrid(), World.GetDistricts(), World.AppealParams);

			TestEqual(
				TEXT("★★ 山脉的魅力恒为 4（惊艳），**不受周围影响** ——"
					 "凭直觉会写成「山脉给邻居 +1」，那是另一回事"),
				Appeal, World.AppealParams.MountainAppeal);
		}
		else
		{
			AddWarning(TEXT("这张图上没有山脉，跳过山脉那一条"));
		}
	}

	// --- ⭐⭐ 建一座矿山，周围**真的变难看** ---
	{
		// 找一块领土内的空地
		int32 Target = INDEX_NONE;
		for (int32 TileIndex : City->OwnedTiles)
		{
			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (!Tile.Improvement.IsValid()
				&& Tile.Elevation != EElevationType::Mountains
				&& !IsWaterTerrain(Tile.Terrain))
			{
				Target = TileIndex;
				break;
			}
		}
		if (Target == INDEX_NONE)
		{
			AddError(TEXT("找不到能建矿山的地"));
			return false;
		}

		// 挑一个**邻居**来观察（矿山影响的是周围，不是自己）
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(Target, Neighbors);
		int32 Observer = INDEX_NONE;
		for (int32 NeighborIndex : Neighbors)
		{
			if (World.GetMap().GetTile(NeighborIndex).Elevation
				!= EElevationType::Mountains)
			{
				Observer = NeighborIndex;
				break;
			}
		}
		if (Observer == INDEX_NONE)
		{
			AddError(TEXT("找不到能观察的邻居"));
			return false;
		}

		const int32 Before = XWAppeal::Compute(Observer, World.GetMap(),
			World.GetGrid(), World.GetDistricts(), World.AppealParams);

		World.GetMapMutable().SetImprovement(Target,
			XWImprovements::FindId(TEXT("Mine")));

		const int32 After = XWAppeal::Compute(Observer, World.GetMap(),
			World.GetGrid(), World.GetDistricts(), World.AppealParams);

		AddInfo(FString::Printf(
			TEXT("    建矿山前邻居魅力 %d（%s）→ 建后 %d（%s）"),
			Before, GetAppealBandName(GetAppealBand(Before)),
			After, GetAppealBandName(GetAppealBand(After))));

		TestEqual(
			TEXT("★★ 矿山让**邻居**的魅力 −1 ——"
				 "L0-2 说「人类需要美好」，一座被矿山围住的城人心是真的会散的"),
			After, Before + World.AppealParams.ExtractiveImprovementPenalty);

		// --- ⭐⭐ 增量失效：改一格，**它和邻居**都该被标脏 ---
		{
			TestTrue(
				TEXT("★★ 建矿山之后，这一格应当被标脏"),
				World.DirtyAppealTiles.Contains(Target));
			TestTrue(
				TEXT("★★ **邻居也要被标脏** —— 只标自己的话，"
					 "建矿山不会让周围变难看，而那是这条规则的全部意义"),
				World.DirtyAppealTiles.Contains(Observer));

			const int32 DirtyCount = World.DirtyAppealTiles.Num();
			TestTrue(
				FString::Printf(
					TEXT("★★ 标脏的范围要**小**（%d 格）——"
						 "全量是几千格 × 6 邻居，每回合跑一次太贵"),
					DirtyCount),
				DirtyCount <= 8);

			// 重算之后地块上的值要真的变了
			XWAppeal::RecomputeDirty(World.GetMapMutable(), World.GetGrid(),
				World.GetDistricts(), World.AppealParams, World.DirtyAppealTiles);

			TestEqual(TEXT("★ 重算之后地块上的魅力要更新"),
				(int32)World.GetMap().GetTile(Observer).Appeal, After);
			TestEqual(TEXT("★ 而且脏表要被清空"),
				World.DirtyAppealTiles.Num(), 0);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 八条压力源：做不了的必须恒为 0
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWLoyaltyPressureTest,
	"XW.Loyalty.Pressures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLoyaltyPressureTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	FCivilizationHandle CivA, CivB;
	FCityHandle CityA;
	if (!XWLoyaltyTest::Build(World, CivA, CivB, CityA))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}
	XWLoyaltyTest::Grow(World, CityA, 8);

	// --- ⏳ 三条还没有系统支撑 ---
	{
		TestFalse(TEXT("★ 神学分歧还判不了（M6）"),
			IsPressureImplemented(ELoyaltyPressure::TheologicalRift));
		TestFalse(TEXT("★ 献祭污染还判不了（M11）"),
			IsPressureImplemented(ELoyaltyPressure::SacrificeTaint));
		// ⭐⭐ **响动在 M6.4 接上了** —— 这一条从 false 翻成 true。
		//
		//   ⚠️ 这个断言红了是**好事**：它是 M5.4 特意留的"哨兵" ——
		//      ⭐ 「这条压力源还没系统支撑」写成断言之后，
		//         接上的那一天它会**主动来提醒你改它**，
		//      ⚠️ 而不是安安静静地继续声称"还没做"。
		TestTrue(TEXT("★★ 响动已经判得了（M6.4 接上）"),
			IsPressureImplemented(ELoyaltyPressure::Stir));

		TestTrue(TEXT("★ 地理压力是做得了的"),
			IsPressureImplemented(ELoyaltyPressure::Geography));
		TestTrue(TEXT("★ 魅力度是做得了的"),
			IsPressureImplemented(ELoyaltyPressure::Appeal));
	}

	const FLoyaltyBreakdown Breakdown = XWLoyalty::Compute(CityA, World);

	FString Line;
	for (int32 Index = 0; Index < (int32)ELoyaltyPressure::Num; ++Index)
	{
		const ELoyaltyPressure Pressure = (ELoyaltyPressure)Index;
		Line += FString::Printf(TEXT("%s %+.1f%s  "),
			GetLoyaltyPressureName(Pressure), Breakdown.Contributions[Index],
			IsPressureImplemented(Pressure) ? TEXT("") : TEXT("⏳"));
	}
	AddInfo(FString::Printf(TEXT("    八条压力源：%s"), *Line));
	AddInfo(FString::Printf(TEXT("    净变化 %+.2f"), Breakdown.GetNet()));

	// --- ⚠️⚠️ 做不了的必须**确实是 0** ---
	//
	//   ⭐ "没做"和"算出来正好是 0"在数字上长得一模一样 ——
	//      所以要专门断言。
	for (int32 Index = 0; Index < (int32)ELoyaltyPressure::Num; ++Index)
	{
		const ELoyaltyPressure Pressure = (ELoyaltyPressure)Index;
		if (IsPressureImplemented(Pressure)) { continue; }

		TestEqual(
			FString::Printf(
				TEXT("★★ 「%s」还没有系统支撑，贡献必须**恒为 0** ——"
					 "不能因为判不了就顺手蒙混过去"),
				GetLoyaltyPressureName(Pressure)),
			Breakdown.Contributions[Index], 0.0f);
	}

	// --- ⭐⭐ 一座孤城必须是**稳的** ---
	//
	//   ⚠️ 踩过一次：地理压力只算"别的城"，孤城的地理压力恒为 0，
	//      于是净压力全负，坚定度一路跌到 0，城无缘无故崩解。
	//      ⭐ 少的是**这座城自己的人口给自己的那份正压**（文明6 也有）。
	{
		TestTrue(
			FString::Printf(
				TEXT("★★ 一座没有外敌的孤城，净压力必须是**正的**（%+.2f）——"
					 "漏掉「自己的人口给自己施正压」会让它无缘无故崩解"),
				Breakdown.GetNet()),
			Breakdown.GetNet() > 0.0f);
	}

	// --- ⭐ 玩家免疫 ---
	{
		FCity* City = World.GetCities().Find(CityA);
		City->bImmuneToLoyalty = true;
		City->Loyalty = 50.0f;

		World.AdvanceTurn();

		TestEqual(
			TEXT("★★ 玩家的城免疫坚定度 —— 连算都不算，数字一动不动"),
			World.GetCities().Find(CityA)->Loyalty, 50.0f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 叛离：直接易主 / 没人接手就崩解
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWLoyaltyDefectionTest,
	"XW.Loyalty.Defection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLoyaltyDefectionTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 情形一：有邻国施压 → 直接易主 ---
	{
		FXWWorld World;
		FCivilizationHandle CivA, CivB;
		FCityHandle CityA;
		if (!XWLoyaltyTest::Build(World, CivA, CivB, CityA))
		{
			AddError(TEXT("建不了测试世界"));
			return false;
		}
		XWLoyaltyTest::Grow(World, CityA, 6);

		const int32 PopBefore = World.GetCities().Find(CityA)->GetPopulation();

		// ⚠️ 直接指定接手方 —— 这里验的是**易主本身**，
		//    不是"地理压力算得对不对"（那条在 Pressures 里）。
		TestTrue(TEXT("★ 叛离应当成功"),
			XWLoyalty::Defect(CityA, CivB, World));

		const FCity* City = World.GetCities().Find(CityA);
		if (!City)
		{
			AddError(TEXT("城不该消失 —— 有人接手时是易主，不是崩解"));
			return false;
		}

		TestEqual(TEXT("★★ 城应当归了乙"), City->Civilization, CivB);
		TestEqual(TEXT("★ 人口不该变"), City->GetPopulation(), PopBefore);

		// --- ⚠️⚠️ 市民要跟着换文明 ---
		//
		//   漏掉的话会出现"这个人属于甲、却在乙的城里当市民"，
		//   而所有按文明分组的统计会两边都算错，且不报任何错。
		{
			const FCivilization* A = World.GetEntities().FindCivilization(CivA);
			const FCivilization* B = World.GetEntities().FindCivilization(CivB);

			int32 StillOnA = 0;
			for (FPersonHandle Handle : City->Citizens)
			{
				const FPerson* Person = World.GetEntities().FindPerson(Handle);
				if (Person && Person->Civilization != CivB) { ++StillOnA; }
				if (A && A->People.Contains(Handle)) { ++StillOnA; }
				if (B && !B->People.Contains(Handle)) { ++StillOnA; }
			}

			TestEqual(
				TEXT("★★ 市民必须**完整地**换到新文明名下 ——"
					 "人身上的字段、旧名册、新名册，三处缺一不可"),
				StillOnA, 0);
		}

		TestTrue(TEXT("★ 易主之后坚定度应当回到一半，不是满 ——"
			"回满的话「刚抢过来又被抢回去」就不可能发生了"),
			City->Loyalty > 0.0f && City->Loyalty < World.LoyaltyParams.MaxLoyalty);
	}

	// --- ⚠️⚠️ 情形二：没人接手 → 崩解，且**守恒不破** ---
	{
		FXWWorld World;
		FCivilizationHandle CivA, CivB;
		FCityHandle CityA;
		if (!XWLoyaltyTest::Build(World, CivA, CivB, CityA))
		{
			AddError(TEXT("建不了测试世界"));
			return false;
		}
		XWLoyaltyTest::Grow(World, CityA, 6);

		const float AuditBefore = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
		const float PoolBefore = World.GetReasonPool().GetAvailable();

		// ⚠️ 传一个无效句柄 = 没人接手
		TestTrue(TEXT("★ 崩解应当成功"),
			XWLoyalty::Defect(CityA, FCivilizationHandle(), World));

		TestTrue(
			TEXT("★★ 没人接手时这座城应当**消失** ——"
				 "疯狂/理性匮乏/魅力度这三条与「旁边有没有别国」无关，"
				 "它们必须真的能毁掉一座城，那才是玩家那条主干道"),
			World.GetCities().Find(CityA) == nullptr);

		TestTrue(
			FString::Printf(TEXT("★★ 城里的人应当把理性还给犹格（池 %.1f → %.1f）"),
				PoolBefore, World.GetReasonPool().GetAvailable()),
			World.GetReasonPool().GetAvailable() > PoolBefore);

		const float AuditAfter = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		TestTrue(
			FString::Printf(
				TEXT("★★ 崩解之后守恒仍然成立（%.6f → %.6f）——"
					 "人要走**与死亡相同的路径**还理性，"
					 "漏掉的话那部分理性会永远消失在账外"),
				AuditBefore, AuditAfter),
			FMath::Abs(AuditAfter) <= World.GetReasonPool().GetConservationTolerance());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 长跑：真的压垮一座城
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWLoyaltyCollapseTest,
	"XW.Loyalty.Collapse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWLoyaltyCollapseTest::RunTest(const FString& Parameters)
{
	// ⭐⭐ M5.4 的核心验收：**长跑里真的发生过一次叛离**。
	//
	// ⚠️ M2.5 / M3.6 / M4.6 的教训一次比一次清楚：**长跑最容易变成空转**。
	//    "坚定度这个数字在动"不算数 —— 要真的有城倒下。

	FXWWorld World;
	FCivilizationHandle CivA, CivB;
	FCityHandle CityA;
	if (!XWLoyaltyTest::Build(World, CivA, CivB, CityA))
	{
		AddError(TEXT("建不了测试世界"));
		return false;
	}
	XWLoyaltyTest::Grow(World, CityA, 6);

	// ⚠️ 人为把压力调狠 —— ⏳ 真正让城自然崩溃的压力量级要等平衡期。
	//    ⭐ 这里验的是**链路通不通**，不是平衡对不对。
	// ⚠️ 把自身正压关掉 —— 否则「自己的人口给自己施正压」会一直托着它。
	//    ⭐ 这里要验的是**链路通不通**，不是平衡对不对。
	World.LoyaltyParams.GeographyScale = 0.0f;
	World.LoyaltyParams.AppealScale = 0.0f;
	World.LoyaltyParams.ReasonScarcityScale = -400.0f;

	int32 CollapseTurn = INDEX_NONE;
	float LowestSeen = World.LoyaltyParams.MaxLoyalty;

	for (int32 Turn = 0; Turn < 200; ++Turn)
	{
		World.AdvanceTurn();

		const FCity* City = World.GetCities().Find(CityA);
		if (!City)
		{
			CollapseTurn = Turn;
			break;
		}
		LowestSeen = FMath::Min(LowestSeen, City->Loyalty);
	}

	AddInfo(FString::Printf(
		TEXT("    坚定度最低跌到 %.1f；第 %d 回合这座城倒下"),
		LowestSeen, CollapseTurn));

	TestTrue(
		TEXT("★★ 长跑里必须**真的有城倒下** ——"
			 "只看到「坚定度这个数字在动」不算数，那是空转"),
		CollapseTurn != INDEX_NONE);

	// ⚠️ 倒下之后守恒照样不能破
	{
		const float Audit = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
		TestTrue(
			FString::Printf(TEXT("★★ 城倒下之后守恒仍然成立（误差 %.6f）"), Audit),
			FMath::Abs(Audit) <= World.GetReasonPool().GetConservationTolerance());
	}

	// --- ⚠️⚠️ 被按到 0 的城，**哪怕净压力是正的也必须倒** ---
	//
	//   2026-09-01 试玩时抓到的 bug：判归零写在"加完这一回合的变化之后"，
	//   于是一座被按到 0 的城，下一回合先 +1.9 变成 1.9，
	//   判断时**已经不是 0 了** —— 归零永远触发不了，城一路恢复回满。
	//
	//   ⭐ 之前的测试全绿，是因为它们跑的都是"净压力为负、一路跌下去"那条路，
	//      而**从来没有验过"停在 0 上、净压力却是正的"那一刻**。
	//      ⚠️ 这正是长跑与试玩会撞上、而单元测试撞不上的分支。
	{
		FXWWorld Fresh;
		FCivilizationHandle A, B;
		FCityHandle City;
		if (!XWLoyaltyTest::Build(Fresh, A, B, City))
		{
			AddError(TEXT("建不了测试世界"));
			return false;
		}
		XWLoyaltyTest::Grow(Fresh, City, 6);

		// 确认这座城此刻的净压力**是正的**（自身人口给的正压）
		const FLoyaltyBreakdown Breakdown = XWLoyalty::Compute(City, Fresh);
		TestTrue(
			FString::Printf(TEXT("★ 前提：这座城的净压力应当是正的（%+.2f）"),
				Breakdown.GetNet()),
			Breakdown.GetNet() > 0.0f);

		// 手工按到 0 —— 就像面板上那个「压坚定度」按钮
		Fresh.GetCities().Find(City)->Loyalty = 0.0f;

		Fresh.AdvanceTurn();

		TestTrue(
			TEXT("★★ 坚定度停在 0 的城，下一回合必须倒下 ——"
				 "「归零 = 叛离」是这条设计的全部意思，"
				 "一座人心已经散尽的城不该因为「这回合恰好有正压」就活过来"),
			Fresh.GetCities().Find(City) == nullptr);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
