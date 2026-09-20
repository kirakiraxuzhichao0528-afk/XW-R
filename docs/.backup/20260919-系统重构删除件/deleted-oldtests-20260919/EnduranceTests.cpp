// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "MapGen/MapGenerator.h"
#include "World/DistrictAdjacency.h"
#include "World/DivinityOverflow.h"
#include "World/DivinitySuppression.h"
#include "World/ProductionQueue.h"
#include "Progress/ProgressTree.h"
#include "World/Loyalty.h"
#include "World/TradeRoutes.h"
#include "World/DivinityLedger.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 长跑验证
 * ============================================================================
 *
 * 【它抓的是另一类 bug】
 *   单元测试问"这个函数对不对"，长跑问"这套系统跑三百回合会不会烂掉"。
 *
 *   后者的典型症状都不是崩溃：
 *       · 某个数悄悄变成 NaN，之后所有比较都是 false，系统静静失效
 *       · 某个量单调增长，两百回合后大到失去意义
 *       · 守恒在某个罕见分支上漏一点，累积三百回合就面目全非
 *       · 引用失效但没人检查，读到已被覆盖的槽位
 *
 *   这些在十回合的测试里全都看不见。
 *
 * 【为什么现在才做得了】
 *   M2.4d 之前失控是不可逆的，跑三百回合必然收敛到"所有人都失控"——
 *   那不是真实的收敛，是系统坏掉的样子。人会康复之后，长跑才有意义。
 * ============================================================================
 */

namespace XWEnduranceTest
{
	static bool IsBad(float Value)
	{
		return !FMath::IsFinite(Value);
	}

	/** 造一个有城的世界 */
	static FCityHandle BuildWorldWithCity(FXWWorld& World, int32 Seed)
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
		if (Civs.Num() == 0)
		{
			return FCityHandle();
		}

		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
		if (!Civ || Civ->People.Num() < 3)
		{
			return FCityHandle();
		}

		const FPerson* First = World.GetEntities().FindPerson(Civ->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(Civ->People[Index], Site);
		}

		return World.FoundCityAt(Site, Civs[0], TEXT("长跑城"));
	}

	/** 这一回合世界的快照，用来对比确定性 */
	struct FSnapshot
	{
		int32 Turn = 0;
		int32 Population = 0;
		int32 PeopleTotal = 0;
		int32 RogueCount = 0;
		float PoolAvailable = 0.0f;
		float FoodStockpile = 0.0f;
		float Housing = 0.0f;

		FString ToKey() const
		{
			return FString::Printf(TEXT("%d|%d|%d|%d|%.3f|%.3f|%.3f"),
				Turn, Population, PeopleTotal, RogueCount,
				PoolAvailable, FoodStockpile, Housing);
		}
	};

	static FSnapshot TakeSnapshot(const FXWWorld& World, FCityHandle City)
	{
		FSnapshot Snap;
		Snap.Turn = World.GetCurrentTurn();
		Snap.PoolAvailable = World.GetReasonPool().GetAvailable();

		if (const FCity* CityData = World.GetCities().Find(City))
		{
			Snap.Population = CityData->GetPopulation();
			Snap.FoodStockpile = CityData->FoodStockpile;
			Snap.Housing = CityData->Housing;
		}

		World.GetEntities().ForEachPerson(
			[&Snap](FPersonHandle, const FPerson& Person)
			{
				Snap.PeopleTotal += 1;
				if (Person.bRogue) { Snap.RogueCount += 1; }
			});

		return Snap;
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 300 回合无人值守
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWEnduranceTest,
	"XW.Endurance.ThreeHundredTurns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEnduranceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWEnduranceTest::BuildWorldWithCity(World, 20260831);
	if (!City.IsSet())
	{
		// ⚠️ AddError 而不是 AddWarning —— "测试没跑起来"必须变红。
		AddError(TEXT("建不了城，长跑无法进行"));
		return false;
	}

	const float TotalReason = World.GetReasonPool().GetTotalReason();

	int32 PeakPopulation = 0;
	int32 PeakRogues = 0;
	int32 TotalChainEvents = 0;
	int32 TotalRecoveries = 0;

	constexpr int32 TurnCount = 300;

	// ⭐ 上一回合的神性分栏 —— ⚠️ 守恒一破，光看当前值说不出哪一栏掉的
	FDivinityAudit PrevDivAudit;

	for (int32 Turn = 1; Turn <= TurnCount; ++Turn)
	{
		World.AdvanceTurn();

		// --- ⭐⭐ 每一回合都验守恒 ---------------------------------------
		//
		// 不能只在最后验一次：守恒若在某个罕见分支上漏一点，
		// 最后一次检查只会告诉你"差了 37"，不会告诉你**哪一回合开始差的**。
		{
			const float Error = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
			if (Error >= World.GetReasonPool().GetConservationTolerance())
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合理性守恒被破坏，误差 %.4f"), Turn, Error));
				return false;
			}
		}

		// --- ⭐⭐ 神性守恒也要每回合成立（M6.7）---
		//
		//   ⭐ 理性守恒这套已经在 M6.6 抓到过两次真实的记账错误 ——
		//      ⚠️ 神性照做一遍，而且**同样要每回合查**：
		//         最后一次检查只会告诉你"差了 37"，说不出是哪一回合开始差的。
		{
			const FDivinityAudit DivAudit = XWDivinityLedger::Audit(World);
			ON_SCOPE_EXIT { PrevDivAudit = DivAudit; };

			// ⭐⭐ 「神性不够就建不成神迹」上线之后，这个数**应当恒为 0**
			//    （M6.8，用户定）。⚠️ 它一旦不是 0，就说明有一条路又在凭空造神性 ——
			//    ⭐ 而那种漏本来是审计看不见的（它算在"应该有多少"那一侧）。
			if (DivAudit.Created > 0.0f)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合有 %.1f 神性是**凭空造出来的** —— "
						 "⚠️ 神迹的神性闸门漏了"), Turn, DivAudit.Created));
				return false;
			}

			if (DivAudit.GetError() >= XWDivinityLedger::ConservationTolerance)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合**神性守恒**被破坏：%s"),
					Turn, *DivAudit.ToString()));
				// ⭐ 把**上一回合**的分栏也打出来 —— ⚠️ 只看当前这一行
				//    只知道"少了 2.0"，说不出是哪一栏掉的。
				AddError(FString::Printf(
					TEXT("      上一回合：%s"), *PrevDivAudit.ToString()));

				// ⭐ 把这一回合的外泄总账也打出来 —— ⚠️ 少的那一份多半在这儿
				{
					const FDivinityTurnReport& R = World.GetLastLeakReport();
					AddError(FString::Printf(
						TEXT("      外泄总账：%d 次｜泄出 %.2f｜送到 %.2f｜"
							 "散逸 %.2f｜安抚吸收 %.2f｜设施溢出 %.2f"),
						R.LeakCount, R.TotalLeaked, R.TotalDelivered,
						R.TotalDissipated, R.TotalAbsorbedByAppeasement,
						R.FacilityOverflow));
				}
				return false;
			}
		}

		// --- 池子不能越界 ---
		{
			const float Available = World.GetReasonPool().GetAvailable();
			if (XWEnduranceTest::IsBad(Available)
				|| Available < -0.01f || Available > TotalReason + 0.01f)
			{
				AddError(FString::Printf(
					TEXT("★ 第 %d 回合理性池越界：%.4f（总量 %.1f）"),
					Turn, Available, TotalReason));
				return false;
			}
		}

		// --- ⭐ NaN / Inf 扫描 -------------------------------------------
		//
		// NaN 最阴险的地方是它**不崩溃**：一旦某个数变成 NaN，
		// 所有涉及它的比较都返回 false，于是增长停了、失控判不出来了，
		// 系统安安静静地失效，而日志里一行错误都没有。
		{
			bool bFoundBad = false;
			FString BadWho;

			World.GetEntities().ForEachPerson(
				[&](FPersonHandle Handle, const FPerson& Person)
				{
					if (bFoundBad) { return; }

					if (XWEnduranceTest::IsBad(Person.CurrentReason)
						|| XWEnduranceTest::IsBad(Person.BoundReason)
						|| XWEnduranceTest::IsBad(Person.ReasonCapacity)
						|| XWEnduranceTest::IsBad(Person.ReasonRecoveryRate)
						|| XWEnduranceTest::IsBad(Person.DivinityStrain.Value))
					{
						bFoundBad = true;
						BadWho = FString::Printf(TEXT("人 %s（%s）"),
							*Handle.ToString(), *Person.Name);
					}

					// 理性不能是负数，也不能超过天赋容量
					if (Person.CurrentReason < -0.01f || Person.BoundReason < -0.01f)
					{
						bFoundBad = true;
						BadWho = FString::Printf(TEXT("人 %s 理性为负：当前 %.3f 绑定 %.3f"),
							*Handle.ToString(), Person.CurrentReason, Person.BoundReason);
					}
				});

			if (const FCity* CityData = World.GetCities().Find(City))
			{
				if (XWEnduranceTest::IsBad(CityData->FoodStockpile)
					|| XWEnduranceTest::IsBad(CityData->Housing)
					|| CityData->FoodStockpile < -0.01f)
				{
					bFoundBad = true;
					BadWho = FString::Printf(TEXT("城市：存粮 %.3f 住房 %.3f"),
						CityData->FoodStockpile, CityData->Housing);
				}
			}

			if (bFoundBad)
			{
				AddError(FString::Printf(TEXT("★★ 第 %d 回合数值异常 —— %s"),
					Turn, *BadWho));
				return false;
			}
		}

		// --- ⭐ 市民与地块的一致性 ---------------------------------------
		//
		// 引用失效、一格两人这类问题在长跑里才会撞上罕见的时序。
		if (const FCity* CityData = World.GetCities().Find(City))
		{
			TSet<int32> UsedTiles;
			for (const TPair<FPersonHandle, int32>& Assignment : CityData->WorkAssignments)
			{
				if (!World.GetEntities().FindPerson(Assignment.Key))
				{
					AddError(FString::Printf(
						TEXT("★ 第 %d 回合：工作分配里有失效的市民句柄 %s"),
						Turn, *Assignment.Key.ToString()));
					return false;
				}

				bool bAlreadyThere = false;
				UsedTiles.Add(Assignment.Value, &bAlreadyThere);
				if (bAlreadyThere)
				{
					AddError(FString::Printf(
						TEXT("★★ 第 %d 回合：两个市民工作同一格 %d"),
						Turn, Assignment.Value));
					return false;
				}
			}

			// 派工的人数不能超过人口
			if (CityData->WorkAssignments.Num() > CityData->GetPopulation())
			{
				AddError(FString::Printf(
					TEXT("★ 第 %d 回合：派工 %d 人 > 人口 %d"),
					Turn, CityData->WorkAssignments.Num(), CityData->GetPopulation()));
				return false;
			}
		}

		// --- 采样 ---
		const XWEnduranceTest::FSnapshot Snap =
			XWEnduranceTest::TakeSnapshot(World, City);

		PeakPopulation = FMath::Max(PeakPopulation, Snap.Population);
		PeakRogues = FMath::Max(PeakRogues, Snap.RogueCount);
		TotalChainEvents += World.GetLastLeakReport().RogueByChain.Num();
		TotalRecoveries += World.GetLastLeakReport().Suppression.Recovered.Num();

		if (Turn % 50 == 0 || Turn == 1)
		{
			const FYields Yields = World.ComputeCityYields(City);
			AddInfo(FString::Printf(
				TEXT("    第 %3d 回合｜人口 %2d／住房 %.0f｜存粮 %6.1f｜"
					 "食物 %5.1f 生产 %5.1f｜失控 %d｜犹格剩余 %.0f（%.1f%%）"),
				Turn, Snap.Population, Snap.Housing, Snap.FoodStockpile,
				Yields.Get(EYieldType::Food), Yields.Get(EYieldType::Production),
				Snap.RogueCount, Snap.PoolAvailable,
				World.GetReasonPool().GetDrainedRatio() * 100.0f));
		}
	}

	// --- ⭐ 跑完之后：这座城应当还活着且长大了 ---------------------------
	const FCity* Final = World.GetCities().Find(City);
	if (!Final)
	{
		AddError(TEXT("★★ 城市在 300 回合中消失了"));
		return false;
	}

	AddInfo(FString::Printf(
		TEXT("    ── 峰值人口 %d，峰值失控 %d，连锁点着 %d 人次，恢复 %d 人次"),
		PeakPopulation, PeakRogues, TotalChainEvents, TotalRecoveries));

	TestTrue(TEXT("★★ 300 回合后城市应当长大了（建城时是 3 人口）"),
		Final->GetPopulation() > 3);

	// ⭐ 住房限制人口，但按文明6 的阶梯，余量 0 时仍以 25% 增长，
	//    所以人口**可以比住房多 1**；再多就彻底停了。
	//    这条同时验了"没有无限增长"。
	TestTrue(FString::Printf(
		TEXT("★★ 人口 %d 最多只能比住房上限 %.0f 多 1"),
			Final->GetPopulation(), Final->Housing),
		Final->GetPopulation() <= FMath::CeilToInt(Final->Housing) + 1);

	// ⭐ 犹格必须真的被消耗掉了一些 —— 否则「文明越繁盛，犹格越疯」没有发生
	TestTrue(TEXT("★★ 300 回合后犹格的理性应当被占用了一部分"),
		World.GetReasonPool().GetDrainedRatio() > 0.0f);

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 长跑的可复现性
// ---------------------------------------------------------------------------
/**
 * 同一个种子跑两遍，逐回合的轨迹必须一字不差。
 *
 * 这条比单点的确定性测试狠得多：三百回合会踩到所有分支，
 * 任何一处按哈希序遍历、任何一处未打破的平局，都会在某个回合分岔。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWEnduranceDeterminismTest,
	"XW.Endurance.Determinism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEnduranceDeterminismTest::RunTest(const FString& Parameters)
{
	constexpr int32 TurnCount = 120;

	auto RunTrace = [](TArray<FString>& OutTrace)
	{
		FXWWorld World;
		const FCityHandle City = XWEnduranceTest::BuildWorldWithCity(World, 20260831);
		if (!City.IsSet())
		{
			return false;
		}

		for (int32 Turn = 1; Turn <= TurnCount; ++Turn)
		{
			World.AdvanceTurn();
			OutTrace.Add(XWEnduranceTest::TakeSnapshot(World, City).ToKey());
		}
		return true;
	};

	TArray<FString> TraceA, TraceB;
	if (!RunTrace(TraceA) || !RunTrace(TraceB))
	{
		AddError(TEXT("建不了城，可复现性测试无法进行"));
		return false;
	}

	TestEqual(TEXT("两次跑的轨迹长度应相同"), TraceA.Num(), TraceB.Num());

	for (int32 Index = 0; Index < FMath::Min(TraceA.Num(), TraceB.Num()); ++Index)
	{
		if (TraceA[Index] != TraceB[Index])
		{
			AddError(FString::Printf(
				TEXT("★★ 第 %d 回合起轨迹分岔：\n    A = %s\n    B = %s"),
				Index + 1, *TraceA[Index], *TraceB[Index]));
			return false;
		}
	}

	AddInfo(FString::Printf(
		TEXT("    %d 回合逐回合完全一致（人口／总人数／失控数／理性池／存粮／住房）"),
		TraceA.Num()));

	return true;
}



// ---------------------------------------------------------------------------
// 3. ⭐⭐ 带压力的长跑：让系统 B 真的跑起来
// ---------------------------------------------------------------------------
/**
 * 【为什么必须有这一条】
 *   上面那个"平静的三百回合"里，**失控一次都没发生** ——
 *   神性的来源要到 M6 才有，所以系统 B（承载/失控/外泄/连锁/恢复）
 *   在那个场景里根本没被触发。那轮长跑只证明了"空转三百回合不烂"。
 *
 *   于是这里人为往人身上灌神性，逼着失控与连锁反复发生，
 *   看这套东西在三百回合的反复冲击下会不会烂掉。
 *
 * 【它盯的东西】
 *   · 守恒在**失控这条最复杂的路径上**也要每回合成立
 *   · 失控人数不能单调上升 —— 那意味着恢复实际上没生效
 *   · 也不能永远是 0 —— 那意味着注入压根没起作用，测试是假的
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWEnduranceUnderPressureTest,
	"XW.Endurance.UnderPressure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEnduranceUnderPressureTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWEnduranceTest::BuildWorldWithCity(World, 20260831);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，加压长跑无法进行"));
		return false;
	}

	const float TotalReason = World.GetReasonPool().GetTotalReason();

	// ⚠️ 注入用独立的随机流，不碰 World 内部那条 —— 否则会打乱模拟本身的可复现性
	FRandomStream InjectStream(0xBADC0DE);

	constexpr int32 TurnCount = 300;

	// ⭐ 上一回合的神性分栏 —— ⚠️ 守恒一破，光看当前值说不出哪一栏掉的
	FDivinityAudit PrevDivAudit;
	constexpr int32 InjectEveryTurns = 5;

	int32 PeakRogues = 0;
	int32 TotalChained = 0;
	int32 TotalRecovered = 0;
	int32 TurnsWithAnyRogue = 0;
	float TotalInjected = 0.0f;
	float MaxAuditError = 0.0f;
	FString ErrorTrace;

	// ⭐ 每 50 回合采一次**当时**的失控人数（`bRogue` 的人数）——
	//    ⚠️ 只报告，不断言（M8.7-R，2026-09-09 用户定）。见文末那段说明。
	TArray<int32> RogueSamples;

	for (int32 Turn = 1; Turn <= TurnCount; ++Turn)
	{
		// --- 注入神性 -------------------------------------------------
		//
		// 挑一个还没失控的人，硬塞一口他多半接不住的神性。
		// 这模拟 M6 的神性播撒 / 神迹附近的冲击。
		if (Turn % InjectEveryTurns == 0)
		{
			TArray<FPersonHandle> Candidates;
			World.GetEntities().ForEachPerson(
				[&Candidates](FPersonHandle Handle, const FPerson& Person)
				{
					if (!Person.bRogue)
					{
						Candidates.Add(Handle);
					}
				});

			if (Candidates.Num() > 0)
			{
				const int32 Pick = InjectStream.RandRange(0, Candidates.Num() - 1);
				if (FPerson* Person = World.GetEntities().FindPerson(Candidates[Pick]))
				{
					// 注入量在"接得住"和"接不住"之间来回，
					// 两条失控路径（硬触发 / 软积累）都要被踩到
					const float Amount = InjectStream.FRandRange(2.0f, 9.0f);

					// ⚠️ 走世界层封装 —— 它会把 1:1.25 的什一税送到该去的神那里（M6.2-3）
					float Overflow = 0.0f;
					World.AbsorbDivinityFor(Candidates[Pick], Amount, Overflow);
					TotalInjected += Amount - Overflow;

					// ⭐⭐ 这一笔是**测试凭空注入**的 —— 把神性基准跟着抬高（M6.7）。
					//    ⚠️ 不报的话，测试自己注入的那几点会把审计淹掉，
					//       ⭐ 而真正的漏就藏在那个噪音里。
					//
					// ⚠️⚠️ 报的是**全额** `Amount`，不是 `Amount - Overflow`（M6.8 改）——
					//    ⭐ 接不住的那份现在会变成一次外泄泄给旁人，
					//       它**照样进了这个世界**，只是没进这个人身上。
					XWDivinityLedger::NoteInjected(World, Amount);
				}
			}
		}

		World.AdvanceTurn();

		// --- ⭐⭐ 守恒在失控路径上也要每回合成立 -----------------------
		{
			const float Error = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
			MaxAuditError = FMath::Max(MaxAuditError, Error);
			if (Turn % 25 == 0)
			{
				ErrorTrace += FString::Printf(TEXT("%.4f "), Error);
			}
			if (Error >= World.GetReasonPool().GetConservationTolerance())
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合（加压）理性守恒被破坏，误差 %.4f（容差 %.4f）"),
					Turn, Error, World.GetReasonPool().GetConservationTolerance()));
				return false;
			}
		}

		// --- ⭐⭐ 神性守恒也要每回合成立（M6.7）---
		//
		//   ⭐ 理性守恒这套已经在 M6.6 抓到过两次真实的记账错误 ——
		//      ⚠️ 神性照做一遍，而且**同样要每回合查**：
		//         最后一次检查只会告诉你"差了 37"，说不出是哪一回合开始差的。
		{
			const FDivinityAudit DivAudit = XWDivinityLedger::Audit(World);
			ON_SCOPE_EXIT { PrevDivAudit = DivAudit; };

			// ⭐⭐ 「神性不够就建不成神迹」上线之后，这个数**应当恒为 0**
			//    （M6.8，用户定）。⚠️ 它一旦不是 0，就说明有一条路又在凭空造神性。
			if (DivAudit.Created > 0.0f)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合有 %.1f 神性是**凭空造出来的** —— "
						 "⚠️ 神迹的神性闸门漏了"), Turn, DivAudit.Created));
				return false;
			}

			if (DivAudit.GetError() >= XWDivinityLedger::ConservationTolerance)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合**神性守恒**被破坏：%s"),
					Turn, *DivAudit.ToString()));
				// ⭐ 把**上一回合**的分栏也打出来 —— ⚠️ 只看当前这一行
				//    只知道"少了 2.0"，说不出是哪一栏掉的。
				AddError(FString::Printf(
					TEXT("      上一回合：%s"), *PrevDivAudit.ToString()));

				// ⭐ 把这一回合的外泄总账也打出来 —— ⚠️ 少的那一份多半在这儿
				{
					const FDivinityTurnReport& R = World.GetLastLeakReport();
					AddError(FString::Printf(
						TEXT("      外泄总账：%d 次｜泄出 %.2f｜送到 %.2f｜"
							 "散逸 %.2f｜安抚吸收 %.2f｜设施溢出 %.2f"),
						R.LeakCount, R.TotalLeaked, R.TotalDelivered,
						R.TotalDissipated, R.TotalAbsorbedByAppeasement,
						R.FacilityOverflow));
				}
				return false;
			}
		}

		// --- 数值不能烂掉 ---
		{
			bool bBad = false;
			FString Who;
			World.GetEntities().ForEachPerson(
				[&](FPersonHandle Handle, const FPerson& Person)
				{
					if (bBad) { return; }
					if (XWEnduranceTest::IsBad(Person.CurrentReason)
						|| XWEnduranceTest::IsBad(Person.BoundReason)
						|| XWEnduranceTest::IsBad(Person.DivinityStrain.Value)
						|| Person.CurrentReason < -0.01f
						|| Person.BoundReason < -0.01f)
					{
						bBad = true;
						Who = FString::Printf(
							TEXT("%s 当前 %.3f 绑定 %.3f 压力 %.3f"),
							*Handle.ToString(), Person.CurrentReason,
							Person.BoundReason, Person.DivinityStrain.Value);
					}
				});

			if (bBad)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合（加压）数值异常 —— %s"), Turn, *Who));
				return false;
			}

			const float Available = World.GetReasonPool().GetAvailable();
			if (Available < -0.01f || Available > TotalReason + 0.01f)
			{
				AddError(FString::Printf(
					TEXT("★ 第 %d 回合理性池越界 %.4f"), Turn, Available));
				return false;
			}
		}

		// --- 采样 ---
		int32 RogueCount = 0;
		World.GetEntities().ForEachPerson(
			[&RogueCount](FPersonHandle, const FPerson& Person)
			{
				if (Person.bRogue) { ++RogueCount; }
			});

		PeakRogues = FMath::Max(PeakRogues, RogueCount);
		if (RogueCount > 0) { ++TurnsWithAnyRogue; }

		TotalChained += World.GetLastLeakReport().RogueByChain.Num();
		TotalRecovered += World.GetLastLeakReport().Suppression.Recovered.Num();

		if (Turn % 50 == 0)
		{
			RogueSamples.Add(RogueCount);

			int32 Population = 0;
			if (const FCity* CityData = World.GetCities().Find(City))
			{
				Population = CityData->GetPopulation();
			}

			AddInfo(FString::Printf(
				TEXT("    第 %3d 回合｜人口 %2d｜此刻失控 %d｜累计连锁 %d／恢复 %d｜"
					 "犹格已耗 %.1f%%"),
				Turn, Population, RogueCount, TotalChained, TotalRecovered,
				World.GetReasonPool().GetDrainedRatio() * 100.0f));
		}
	}

	AddInfo(FString::Printf(
		TEXT("    ── 注入神性 %.0f 点｜峰值失控 %d 人｜有人失控的回合 %d/%d｜"
			 "连锁 %d 人次｜恢复 %d 人次"),
		TotalInjected, PeakRogues, TurnsWithAnyRogue, TurnCount,
		TotalChained, TotalRecovered));

	// --- ⭐ 测试本身得是真的：注入必须真的引发过失控 ---
	TestTrue(TEXT("★★ 加压长跑里必须真的发生过失控，否则这条测试是假的"),
		PeakRogues > 0);

	// --- ⭐⭐ 恢复必须真的在起作用 ---
	//
	// 若失控只增不减，说明恢复实际上没生效 ——
	// 那正是 M2.4d 第一版的样子（所有人最终都失控且永不康复）。
	TestTrue(TEXT("★★ 必须发生过恢复，否则失控实际上仍是不可逆的"),
		TotalRecovered > 0);

	// --- ⭐⭐ 失控人数：**只报告，不断言**（M8.7-R，2026-09-09 用户定）---
	//
	//   ⚠️⚠️ 这里原来有一条断言：「失控人数不该**单调堆积**」——
	//      ⭐ 它判的是「每 50 回合采一次，序列**非递减**且末 > 首」。
	//
	//   ⭐⭐ 它度量错了东西：⚠️ **平 ≠ 堆积**。实测序列 `0 0 1 1 1 5`
	//      里有三段是平的，⭐ 而在这种小数字上，一个健康的系统
	//      很容易撞上「非递减」这个形状 —— ⚠️ 同一局里
	//      `失控者暴走 215 → 169`（**少了**）、峰值只有 5。
	//
	//   ⭐ 「系统会不会回落」已经由**另外两条**真的断言守着：
	//      ★ 加压长跑里必须真的发生过失控（不然测的是个空世界）
	//      ★ 必须有人从失控里**恢复**过（`TotalRecovered > 0`）
	//   ⭐⭐ 那两条才是「不会越来越糟」的实质，⚠️ 而不是序列的形状。
	//
	//   ⏳ 于是这一栏降级为**观测**：⚠️ 数字照打，⭐ 不再变红。
	if (RogueSamples.Num() >= 2)
	{
		FString Series;
		for (int32 Count : RogueSamples)
		{
			Series += FString::Printf(TEXT("%d "), Count);
		}
		AddInfo(FString::Printf(
			TEXT("    ⭐ 每 50 回合**当时**的失控人数（观测，不断言）：%s"), *Series));
	}

	// --- 城市要活下来 ---
	const FCity* Final = World.GetCities().Find(City);
	AddInfo(FString::Printf(TEXT("    守恒误差每 25 回合：%s"), *ErrorTrace));
	AddInfo(FString::Printf(TEXT("    守恒误差峰值 %.5f（理性总量 %.0f，相对 %.2e）"),
		MaxAuditError, TotalReason, MaxAuditError / TotalReason));

	TestTrue(TEXT("★ 加压 300 回合后城市仍应存在"), Final != nullptr);

	return true;
}



// ---------------------------------------------------------------------------
// 4. ⭐⭐ 带区域与神迹设施的长跑（M3.6）
// ---------------------------------------------------------------------------
/**
 * 【为什么还要再来一次】
 *   前面两个长跑跑的是"只有城市与人"的世界。M3 加进来的东西
 *   —— 区域、相邻缓存、建筑、生产队列、维护费、神性溢出 ——
 *   全都没被三百回合冲刷过。
 *
 *   ⭐ 尤其是**相邻加成缓存**与**维护费破产拆楼**：
 *      前者错了只会让产出悄悄少几点；后者会在某个回合突然连锁拆掉半座城。
 *      两者都不崩、不报错。
 *
 * 【⚠️ 这次必须真的跑到系统 A】
 *   M2.5 的教训：第一版长跑绿了却什么都没验到。
 *   所以这里**强行建神迹设施**，逼出溢出→外泄→连锁这条链。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWEnduranceWithDistrictsTest,
	"XW.Endurance.WithDistricts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEnduranceWithDistrictsTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	const FCityHandle City = XWEnduranceTest::BuildWorldWithCity(World, 20260831);
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城，长跑无法进行"));
		return false;
	}

	// --- 先把城撑起来，好放得下区域 ---
	{
		FCity* CityData = World.GetCities().Find(City);
		while (CityData->GetPopulation() < 9)
		{
			FPerson Person;
			Person.Name = TEXT("长跑市民");
			Person.ReasonCapacity = 8.0f;
			Person.ReasonRecoveryRate = 1.0f;
			Person.State = EPersonState::InCity;

			const FPersonHandle Handle =
				World.GetEntities().AddPerson(CityData->Civilization, MoveTemp(Person));
			if (!Handle.IsSet()) { break; }
			World.GetCities().AddCitizen(City, Handle, World.GetEntities());
			CityData = World.GetCities().Find(City);
		}
		CityData->BaseHousing = 14.0f;
		CityData->Housing = 14.0f;
	}

	// --- 摆几个区域，其中一个是神迹回廊 ---
	int32 DistrictCount = 0;
	FDistrictHandle Cloister;
	{
		const FCity* CityData = World.GetCities().Find(City);

		auto TryPlace = [&](EDistrictType Type, EBuildTrack Track) -> FDistrictHandle
		{
			for (int32 TileIndex : CityData->OwnedTiles)
			{
				if (World.CanPlaceDistrict(City, TileIndex, Type, Track)
					== EDistrictPlacementResult::Ok)
				{
					const FDistrictHandle Handle =
						World.PlaceDistrict(City, TileIndex, Type, Track);
					if (Handle.IsSet()) { ++DistrictCount; }
					return Handle;
				}
			}
			return FDistrictHandle();
		};

		const FDistrictHandle Campus = TryPlace(EDistrictType::Campus, EBuildTrack::Normal);
		TryPlace(EDistrictType::HolySite, EBuildTrack::Normal);
		Cloister = TryPlace(EDistrictType::DivineCloister, EBuildTrack::Miracle);

		if (Campus.IsSet())
		{
			World.GetDistricts().AddBuilding(Campus, TEXT("Library"));
		}

		// ⭐ 强行建神迹设施 —— 逼出载量溢出。
		// ⚠️ 建城时会自带几件安抚物（载量 6），不清掉的话载量够用、
		//    根本不会溢出 —— 这一整段就白测了。
		if (Cloister.IsSet())
		{
			FCity* Mutable = World.GetCities().Find(City);
			// ⭐ M7.6：清掉城市国库 —— ⚠️ Destroy 会把理性还回去
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, City, Stock);
			for (FItemHandle Each : Stock) { XWItems::Destroy(World, Each); }
			// ⚠️ 直接摆楼**绕开了生产队列**，也就绕开了「神迹的神性从神那里扣」——
			//    ⭐ 所以这栋楼持有的神性是测试凭空塞进来的，基准要跟着走（M6.7）。
			const float LoadBefore = World.GetDistricts().GetCityDivinityLoad(City);
			World.GetDistricts().AddBuilding(Cloister, TEXT("DivineVault"));
			XWDivinityLedger::NoteInjected(World,
				World.GetDistricts().GetCityDivinityLoad(City) - LoadBefore);
		}
	}

	AddInfo(FString::Printf(TEXT("    摆下 %d 个区域，其中神性回廊 %s"),
		DistrictCount, Cloister.IsSet() ? TEXT("有") : TEXT("无")));

	if (!Cloister.IsSet())
	{
		AddError(TEXT("放不下神性回廊 —— 系统 A 这一段没测到"));
		return false;
	}

	// 给点神性存量，制造存量溢出
	World.GetCities().Find(City)->StoredDivinity = 60.0f;

	// ⭐ 同上：这 60 点是测试塞进去的，⚠️ 基准要跟着走（M6.7）
	XWDivinityLedger::NoteInjected(World, 60.0f);

	const float TotalReason = World.GetReasonPool().GetTotalReason();

	constexpr int32 TurnCount = 300;

	// ⭐ 上一回合的神性分栏 —— ⚠️ 守恒一破，光看当前值说不出哪一栏掉的
	FDivinityAudit PrevDivAudit;
	float TotalOverflow = 0.0f;
	int32 TotalDeactivated = 0;
	int32 TotalRogues = 0;
	int32 TotalCompleted = 0;
	float MaxAuditError = 0.0f;

	for (int32 Turn = 1; Turn <= TurnCount; ++Turn)
	{
		// 每 20 回合往队列里塞点东西，让生产系统一直有活干
		if (Turn % 20 == 0)
		{
			const FCity* CityData = World.GetCities().Find(City);
			for (int32 TileIndex : CityData->OwnedTiles)
			{
				const FProductionItem Item = XWProduction::MakeDistrictItem(
					EDistrictType::TheaterSquare, TileIndex, EBuildTrack::Normal);
				if (XWProduction::Enqueue(City, Item, World.GetCities(),
					World.GetDistricts(), World.GetMap(), World.GetGrid(),
					World.DistrictParams, World.GetEntities(), World.GetTrees()) == EProductionResult::Ok)
				{
					break;
				}
			}
		}

		World.AdvanceTurn();

		// --- ⭐⭐ 逐回合验守恒 ---
		{
			const float Error = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
			MaxAuditError = FMath::Max(MaxAuditError, Error);

			if (Error >= World.GetReasonPool().GetConservationTolerance())
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合理性守恒被破坏，误差 %.4f"), Turn, Error));
				return false;
			}
		}

		// --- ⭐⭐ 神性守恒也要每回合成立（M6.7）---
		//
		//   ⭐ 理性守恒这套已经在 M6.6 抓到过两次真实的记账错误 ——
		//      ⚠️ 神性照做一遍，而且**同样要每回合查**：
		//         最后一次检查只会告诉你"差了 37"，说不出是哪一回合开始差的。
		{
			const FDivinityAudit DivAudit = XWDivinityLedger::Audit(World);
			ON_SCOPE_EXIT { PrevDivAudit = DivAudit; };

			// ⭐⭐ 「神性不够就建不成神迹」上线之后，这个数**应当恒为 0**
			//    （M6.8，用户定）。⚠️ 它一旦不是 0，就说明有一条路又在凭空造神性。
			if (DivAudit.Created > 0.0f)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合有 %.1f 神性是**凭空造出来的** —— "
						 "⚠️ 神迹的神性闸门漏了"), Turn, DivAudit.Created));
				return false;
			}

			if (DivAudit.GetError() >= XWDivinityLedger::ConservationTolerance)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合**神性守恒**被破坏：%s"),
					Turn, *DivAudit.ToString()));
				// ⭐ 把**上一回合**的分栏也打出来 —— ⚠️ 只看当前这一行
				//    只知道"少了 2.0"，说不出是哪一栏掉的。
				AddError(FString::Printf(
					TEXT("      上一回合：%s"), *PrevDivAudit.ToString()));

				// ⭐ 把这一回合的外泄总账也打出来 —— ⚠️ 少的那一份多半在这儿
				{
					const FDivinityTurnReport& R = World.GetLastLeakReport();
					AddError(FString::Printf(
						TEXT("      外泄总账：%d 次｜泄出 %.2f｜送到 %.2f｜"
							 "散逸 %.2f｜安抚吸收 %.2f｜设施溢出 %.2f"),
						R.LeakCount, R.TotalLeaked, R.TotalDelivered,
						R.TotalDissipated, R.TotalAbsorbedByAppeasement,
						R.FacilityOverflow));
				}
				return false;
			}
		}

		// --- ⭐ 相邻缓存必须与全量重算始终一致 ---
		//
		// 三百回合里区域会被建、被拆、地形会变，缓存最容易在这种时候飘。
		{
			TArray<FDistrictHandle> Handles;
			World.GetDistricts().GetDistrictsOf(City, Handles);

			for (FDistrictHandle Handle : Handles)
			{
				const FDistrict* District = World.GetDistricts().Find(Handle);
				if (!District) { continue; }

				const FYields Cached = World.GetDistricts().GetAdjacency(
					Handle, World.GetMap(), World.GetGrid());
				const FYields Fresh = XWAdjacency::Compute(*District,
					World.GetMap(), World.GetGrid(), World.GetDistricts());

				for (int32 Index = 0; Index < (int32)EYieldType::Num; ++Index)
				{
					if (!FMath::IsNearlyEqual(
						Cached.Values[Index], Fresh.Values[Index], 0.001f))
					{
						AddError(FString::Printf(
							TEXT("★★ 第 %d 回合：%s 的相邻缓存与全量重算不一致"),
							Turn, GetDistrictTypeName(District->Type)));
						return false;
					}
				}
			}
		}

		// --- 数值不能烂掉 ---
		{
			const FCity* CityData = World.GetCities().Find(City);
			if (!CityData)
			{
				AddError(FString::Printf(TEXT("★★ 第 %d 回合城市消失了"), Turn));
				return false;
			}

			if (XWEnduranceTest::IsBad(CityData->StoredDivinity)
				|| XWEnduranceTest::IsBad(CityData->Housing)
				|| CityData->StoredDivinity < -0.01f)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合数值异常：神性存量 %.3f 住房 %.3f"),
					Turn, CityData->StoredDivinity, CityData->Housing));
				return false;
			}

			const float Available = World.GetReasonPool().GetAvailable();
			if (Available < -0.01f || Available > TotalReason + 0.01f)
			{
				AddError(FString::Printf(
					TEXT("★ 第 %d 回合理性池越界 %.4f"), Turn, Available));
				return false;
			}
		}

		// --- 采样 ---
		const FDivinityTurnReport& Report = World.GetLastLeakReport();
		TotalOverflow += Report.FacilityOverflow;
		TotalDeactivated += Report.DeactivatedBuildings.Num();
		TotalRogues += Report.GetTotalNewRogues();

		if (Turn % 75 == 0)
		{
			const FCity* CityData = World.GetCities().Find(City);
			const FCityDivinityStatus Status = XWDivinityOverflow::GetStatus(
				City, World.GetCities(), World.GetDistricts());
			const FCivilization* Civ =
				World.GetEntities().FindCivilization(CityData->Civilization);

			AddInfo(FString::Printf(
				TEXT("    第 %3d 回合｜人口 %2d｜区域 %d｜队列 %d｜"
					 "神性 %.0f/%.0f 载量 %.0f/%.0f｜金币 %.0f"),
				Turn, CityData->GetPopulation(),
				World.GetDistricts().GetDistrictCount(City),
				CityData->ProductionQueue.Num(),
				Status.StoredDivinity, Status.StorageCapacity,
				Status.FacilityLoad, Status.LoadCapacity,
				Civ ? Civ->GetTreasury(EYieldType::Gold) : 0.0f));
		}
	}

	AddInfo(FString::Printf(
		TEXT("    ── 设施溢出共 %.1f｜失效 %d 次｜新失控 %d 人次｜守恒误差峰值 %.5f"),
		TotalOverflow, TotalDeactivated, TotalRogues, MaxAuditError));

	// --- ⭐ 这次长跑必须真的跑到系统 A ---
	TestTrue(
		TEXT("★★ 长跑里必须真的发生过设施溢出 —— 否则又是一次什么都没验到的空转"),
		TotalOverflow > 0.0f);
	TestTrue(TEXT("★★ 强行建的神迹设施应当被废掉过"), TotalDeactivated > 0);

	// --- 城市要活下来 ---
	const FCity* Final = World.GetCities().Find(City);
	TestTrue(TEXT("★ 300 回合后城市仍应存在"), Final != nullptr);

	return true;
}



// ---------------------------------------------------------------------------
// ⭐⭐ M5.5 长跑：所有 M5 系统一起跑 300 回合
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWM5EnduranceTest,
	"XW.Endurance.M5",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWM5EnduranceTest::RunTest(const FString& Parameters)
{
	// ⚠️⚠️ M2.5 / M3.6 / M4.6 的教训一次比一次清楚：
	//    **长跑最容易变成安慰剂** —— 跑完了、没崩、全绿，
	//    可它到底跑到了什么？
	//
	//    ⭐ 所以这一跑的每一条断言都是"某件事**真的发生过**"，
	//       不是"没有出错"。

	FXWWorld World;

	FMapGenParams Params;
	Params.Seed = 20260901;
	Params.HexWidth = 48;
	Params.HexHeight = 32;
	Params.ResolutionMultiplier = 3;
	Params.CivilizationCount = 4;

	const FMapGenerator Generator;
	FMapGenContext Context;
	Generator.Generate(Params, Context);
	World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
	World.StartGame();

	// 每个文明建一座城
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);

	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData || CivData->People.Num() < 3) { continue; }

		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3; ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}
		World.FoundCityAt(Site, Civ, FString::Printf(TEXT("%s之城"), *CivData->Name));
	}

	// ⚠️⚠️ 再给每个文明建**第二座城**。
	//
	//   这个种子上四个文明的首都在**不同陆块**上 —— 商队走不过去，
	//   于是长跑里商路恒为 0。而那不是贸易系统坏了，是**没有陆路**。
	//
	//   ⭐ 建第二座城之后**国内商路**跑得起来，这一段才验得到东西。
	//   ⏳ 跨海贸易要等水路（M7 之后）。
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData) { continue; }

		TArray<FCityHandle> Owned;
		World.GetCities().GetCitiesOf(Civ, Owned);
		if (Owned.Num() == 0) { continue; }

		const FCity* FirstCity = World.GetCities().Find(Owned[0]);
		const int32 Origin = FirstCity->CenterTile;

		TArray<int32> Spiral;
		World.GetGrid().GetSpiral(Origin,
			World.CityParams.MinDistanceBetweenCities + 2, Spiral);

		for (int32 TileIndex : Spiral)
		{
			if (World.GetGrid().GetDistance(Origin, TileIndex)
				< World.CityParams.MinDistanceBetweenCities)
			{
				continue;
			}
			if (!XWMovement::IsPassable(World.GetMap().GetTile(TileIndex),
				World.MovementParams))
			{
				continue;
			}

			bool bPlaced = true;
			for (int32 Index = 0; Index < World.CityParams.RequiredFounders; ++Index)
			{
				FPerson Person;
				Person.Name = TEXT("二城建者");
				Person.ReasonCapacity = 10.0f;

				const FPersonHandle Handle =
					World.GetEntities().AddPerson(Civ, MoveTemp(Person));
				if (!Handle.IsSet() || !World.PlacePersonAt(Handle, TileIndex))
				{
					bPlaced = false;
					break;
				}
			}

			if (bPlaced && World.FoundCityAt(TileIndex, Civ,
				FString::Printf(TEXT("%s之二城"), *CivData->Name)).IsSet())
			{
				break;
			}
		}
	}

	// --- 跑 300 回合，全程盯着 ---
	int32 EverGathered = 0;
	int32 EverImproved = 0;
	int32 EverTraded = 0;
	int32 EverRoads = 0;
	int32 EverDefected = 0;
	float MaxAuditError = 0.0f;
	float LowestLoyalty = 100.0f;

	int32 CitiesAtStart = World.GetCities().Num();

	for (int32 Turn = 1; Turn <= 300; ++Turn)
	{
		const int32 CitiesBefore = World.GetCities().Num();

		World.AdvanceTurn();

		// ⚠️ 城少了 = 有城叛离或崩解了
		EverDefected += FMath::Max(0, CitiesBefore - World.GetCities().Num());

		EverTraded = FMath::Max(EverTraded, World.TradeRoutes.Num());

		// 守恒每回合都查 —— ⭐ 它是这套系统的立身之本
		MaxAuditError = FMath::Max(MaxAuditError,
			FMath::Abs(World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items)));

		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle Handle : Cities)
		{
			const FCity* City = World.GetCities().Find(Handle);
			if (City) { LowestLoyalty = FMath::Min(LowestLoyalty, City->Loyalty); }
		}

		if (Turn % 100 == 0)
		{
			// 统计当前世界的样子
			int32 Improved = 0, Roads = 0, Appeasements = 0;
			const int32 TileCount = World.GetMap().GetTileCount();
			for (int32 Index = 0; Index < TileCount; ++Index)
			{
				const FTile& Tile = World.GetMap().GetTile(Index);
				if (Tile.Improvement.IsValid()) { ++Improved; }
				if (Tile.bHasRoad != 0) { ++Roads; }
			}
			for (FCityHandle Handle : Cities)
			{
				const FCity* City = World.GetCities().Find(Handle);
				if (City) { Appeasements += XWItems::CountStoredIn(World, Handle); }
			}

			EverImproved = FMath::Max(EverImproved, Improved);
			EverRoads = FMath::Max(EverRoads, Roads);
			EverGathered = FMath::Max(EverGathered, Appeasements);

			AddInfo(FString::Printf(
				TEXT("    第 %3d 回合｜城 %d｜改良 %d 块｜道路 %d 格｜"
					 "安抚物 %d 件｜商路 %d｜最低坚定度 %.1f｜守恒误差 %.2e"),
				Turn, Cities.Num(), Improved, Roads, Appeasements,
				World.TradeRoutes.Num(), LowestLoyalty, MaxAuditError));
		}
	}

	// --- ⭐⭐ 硬断言：每一条都是"真的发生过" ---

	TestTrue(
		FString::Printf(TEXT("★★ 守恒必须始终成立（最大误差 %.3e，容差 %.3e）——"
			"这是整套系统的立身之本"),
			MaxAuditError, World.GetReasonPool().GetConservationTolerance()),
		MaxAuditError <= World.GetReasonPool().GetConservationTolerance());

	TestTrue(
		FString::Printf(TEXT("★★ AI 必须真的改良过地块（%d 块）—— M5.2"),
			EverImproved),
		EverImproved > 0);

	TestTrue(
		FString::Printf(TEXT("★★ 商队必须真的跑起来过（峰值 %d 条）—— M5.3"),
			EverTraded),
		EverTraded > 0);

	TestTrue(
		FString::Printf(TEXT("★★ 道路必须真的被踩出来过（%d 格）——"
			"道路是**贸易的副产品**，没有路就说明商队没走成"),
			EverRoads),
		EverRoads > 0);

	// ⚠️ 采集这一条会不会发生，取决于 AI 有没有研出「手工业」并派人去采。
	//    ⏳ AI 还不会主动派人采集（那要等 M8），所以这里**只报不断言** ——
	//    ⭐ 报出来是为了让人知道"这条线在长跑里还没通"，
	//       而不是让它静悄悄地缺席。
	AddInfo(FString::Printf(
		TEXT("    ⏳ 长跑中采到的安抚物：%d 件"
			 "（AI 还不会主动派人采集，那要等 M8）"),
		EverGathered));

	AddInfo(FString::Printf(TEXT("    城市 %d → %d｜叛离/崩解 %d 次"),
		CitiesAtStart, World.GetCities().Num(), EverDefected));

	// ⚠️ 商路一条都没开的话，把**每一对城的具体原因**打出来。
	//    ⭐ M5.2 / M5.3 都栽在"只说开不了、不说为什么"上，不再犯第三次。
	if (EverTraded == 0)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);

		for (FCityHandle From : Cities)
		{
			const FCity* FromCity = World.GetCities().Find(From);
			if (!FromCity) { continue; }

			FString Reasons;
			for (FCityHandle To : Cities)
			{
				if (To == From) { continue; }
				Reasons += FString::Printf(TEXT("%s "),
					GetTradeResultName(XWTrade::CanEstablish(From, To, World)));
			}

			const FCivilization* Civ =
				World.GetEntities().FindCivilization(FromCity->Civilization);
			AddInfo(FString::Printf(
				TEXT("    ⚠️「%s」人口 %d（门槛 %d）｜研出对外贸易=%s｜对各城：%s"),
				*FromCity->Name, FromCity->GetPopulation(),
				World.TradeParams.MinPopulationToSend,
				(Civ && XWProgress::IsUnlocked(EUnlockType::Other,
					World.TradeParams.TradeUnlock, Civ->Progress, World.GetTrees()))
					? TEXT("是") : TEXT("否"),
				*Reasons));
		}
	}

	// --- ⚠️ 数值不能爆炸 ---
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle Handle : Cities)
		{
			const FCity* City = World.GetCities().Find(Handle);
			if (!City) { continue; }

			TestTrue(TEXT("★ 坚定度必须留在 0~100"),
				City->Loyalty >= 0.0f && City->Loyalty <= 100.0f);
			TestFalse(TEXT("★ 坚定度不能是 NaN"), FMath::IsNaN(City->Loyalty));

			const FCivilization* Civ =
				World.GetEntities().FindCivilization(City->Civilization);
			if (Civ)
			{
				for (float Value : Civ->Treasury.Values)
				{
					TestFalse(TEXT("★★ 国库不能出现 NaN"), FMath::IsNaN(Value));
					TestTrue(TEXT("★ 国库不能爆炸（< 1e9）"),
						FMath::Abs(Value) < 1.0e9f);
				}
			}
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
