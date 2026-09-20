// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MapGen/MapGenerator.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "Progress/CivilizationProgress.h"
#include "World/CityDefense.h"
#include "World/CivilizationBirth.h"
#include "World/Clamor.h"
#include "World/DivinityLedger.h"
#include "World/Sequence.h"
#include "World/OuterGods.h"
#include "World/ReasonPool.h"
#include "World/Items.h"
#include "World/XWWorld.h"
#include "AI/Utility.h"
#include "AI/Strategy.h"
#include "World/Chronicle.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 神谱长跑 + ⭐⭐ 观测层（M6.8）
 * ============================================================================
 *
 * 【⭐⭐ 两层，分工明确】（🔗 2026-09-04 用户定）
 *
 * | 层 | 内容 | 变了怎么办 |
 * | --- | --- | --- |
 * | **断言层** | 守恒 / 不崩 / 不死锁 / 范围 | ⚠️ 变红 = 真出事了 |
 * | ⭐ **观测层** | 人口、古神数、天使之王数、神死数… | ⭐ 存基线，跑完输出 **diff** |
 *
 *   ⭐⭐ 观测层**不断言、只对比**：看到的是 `古神 3 → 0（-3）`
 *      而不是一个红叉。⚠️ 基线该变就更新它，
 *      ⭐ 但变了多少、哪一项变了，**一定看得见**。
 *
 * 【⏳ 这一局的**靶子**：3 / 3 / 3】（2026-09-06 用户定）
 *
 * ```
 * 600 回合  →  ⭐ 古神 ≥ 3｜天使之王 ≥ 3｜神死 ≥ 3
 * ```
 *
 *   ⚠️⚠️ **它们不是断言。** 数值是最后才调的 ——
 *      ⭐ 写成断言的话，每改一个参数都要跑一遍 600 回合看它红不红，
 *         而那些红**没有一次是真的出事**，只是还没调到。
 *   ⭐⭐ 靶子归观测层，⚠️ 会变红的只有**不变量**（两条守恒、不崩、范围）。
 * ============================================================================
 */

namespace XWObservation
{
	/**
	 * ⭐⭐ 一份观测记录：**只记数，不判对错**。
	 *
	 * ⚠️ 别在这里加断言 —— ⭐ 观测层的价值就在于它**不会变红**：
	 *    基线一变就红的话，人会去改断言，⚠️ 而不是去看发生了什么。
	 */
	struct FRecord
	{
		TArray<TPair<FString, FString>> Entries;

		void Add(const FString& Key, const FString& Value)
		{
			Entries.Add({ Key, Value });
		}

		void Add(const FString& Key, int32 Value)
		{
			Add(Key, FString::Printf(TEXT("%d"), Value));
		}

		void Add(const FString& Key, float Value)
		{
			Add(Key, FString::Printf(TEXT("%.1f"), Value));
		}

		FString Serialize() const
		{
			FString Out;
			for (const TPair<FString, FString>& Pair : Entries)
			{
				Out += FString::Printf(TEXT("%s = %s\n"), *Pair.Key, *Pair.Value);
			}
			return Out;
		}
	};

	static FString BaselinePathFor(const FString& Name)
	{
		return FPaths::ProjectSavedDir() / TEXT("XWBaseline") / (Name + TEXT(".txt"));
	}

	/**
	 * ⭐⭐ 与上一次的基线比一比，把**差异**写成人话。
	 *
	 * ⚠️ 第一次跑没有基线 —— ⭐ 那就把这一次存下来当基线，并说清楚。
	 *
	 * @return 给 AddInfo 用的几行字
	 */
	static TArray<FString> CompareAndSave(const FString& Name, const FRecord& Now)
	{
		TArray<FString> Report;

		const FString Path = BaselinePathFor(Name);
		FString Previous;

		if (!FFileHelper::LoadFileToString(Previous, *Path))
		{
			FFileHelper::SaveStringToFile(Now.Serialize(), *Path);
			Report.Add(FString::Printf(
				TEXT("⭐ 第一次跑，已存下基线：%s"), *Path));
			return Report;
		}

		// ⭐ 把旧基线读成 键 → 值
		TMap<FString, FString> Old;
		{
			TArray<FString> OldLines;
			Previous.ParseIntoArrayLines(OldLines);
			for (const FString& Line : OldLines)
			{
				FString Key;
				FString Value;
				if (Line.Split(TEXT(" = "), &Key, &Value))
				{
					Old.Add(Key.TrimStartAndEnd(), Value.TrimStartAndEnd());
				}
			}
		}

		int32 Changed = 0;
		for (const TPair<FString, FString>& Pair : Now.Entries)
		{
			const FString* Before = Old.Find(Pair.Key);

			if (!Before)
			{
				Report.Add(FString::Printf(TEXT("  ⭐ 新增  %s = %s"),
					*Pair.Key, *Pair.Value));
				++Changed;
				continue;
			}

			if (*Before != Pair.Value)
			{
				Report.Add(FString::Printf(TEXT("  ⚠️ 变了  %s：%s → %s"),
					*Pair.Key, **Before, *Pair.Value));
				++Changed;
			}
		}

		if (Changed == 0)
		{
			Report.Add(TEXT("⭐ 与基线**一模一样** —— 这一次改动没有动到长跑的结果"));
		}
		else
		{
			Report.Add(FString::Printf(
				TEXT("⚠️ 与基线相比有 %d 项变了 —— "
					 "⭐ 该变就更新基线（删掉那个文件重跑），"
					 "但**变了什么一定要先看一眼**"), Changed));
		}

		// ⭐ 每次都覆盖成最新的 —— ⚠️ 于是"基线"永远是"上一次"，
		//    ⭐ 看的是**增量**而不是与远古某一版的差别。
		FFileHelper::SaveStringToFile(Now.Serialize(), *Path);

		return Report;
	}
}


// ---------------------------------------------------------------------------
// ⭐⭐ 神谱长跑：600 回合，看后期链跑不跑得起来
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPantheonEnduranceTest,
	"XW.Endurance.Pantheon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPantheonEnduranceTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	{
		FMapGenParams Params;
		Params.Seed = 20260906;
		Params.HexWidth = 48;
		Params.HexHeight = 32;
		Params.ResolutionMultiplier = 3;
		Params.CivilizationCount = 6;

		const FMapGenerator Generator;
		FMapGenContext Context;
		Generator.Generate(Params, Context);
		World.InitializeFromGeneration(Context, /*PeoplePerCivilization*/ 4);
		World.StartGame();
	}

	constexpr int32 TurnCount = 600;

	// --- ⭐ 累计观测量（⚠️ 只记，不判）---
	int32 EverElder = 0;
	int32 EverAngelKing = 0;
	int32 EverFallen = 0;
	int32 EverArrived = 0;
	int32 BarrierLiftedTurn = -1;
	float PeakLucidity = 0.0f;
	float PeakClamor = 0.0f;
	int32 PeakCities = 0;

	// --- ⭐⭐ 战斗（M7.3）---
	//
	//   ⚠️⚠️ 这几栏是**必须加的**：⭐ M7.3 的验收里有一条
	//      「长跑里**真的打起来过**」，⚠️ 而没有这几栏就**回答不了** ——
	//      ⭐ 战斗系统可以一场都没跑，而基线**分毫不差**，谁也发现不了。
	//      ⚠️ 那正是这个项目已经栽过十几次的那个病。
	int32 TotalBattles = 0;
	int32 TotalRampages = 0;
	int32 TotalDowned = 0;
	int32 TotalExecuted = 0;
	int32 TotalRecovered = 0;
	int32 PeakIncapacitated = 0;

	// --- ⭐⭐ 城防（M7.4）---
	//
	//   ⚠️ 与战斗那几栏同一个理由：⭐ 没有这几栏，
	//      「长跑里真的有城被攻打过吗」**回答不了** ——
	//      ⚠️ 而 M7.3 已经栽过一次：系统在跑，观测层关着，报告说"一模一样"。
	int32 TotalShots = 0;
	int32 TotalAssaults = 0;
	int32 TotalCitiesBroken = 0;
	int32 TotalCitiesCaptured = 0;
	int32 TotalCaptureBlocked = 0;   // ⚠️ 打破了却走不进中心格
	int32 TotalBlockedByFoes = 0;    // ⚠️ 其中：格子上还站着人
	int32 TotalBlockedByMove = 0;    // ⚠️ 其中：走不动 / 没人可派
	int32 TotalGarrisonAssigned = 0;
	int32 PeakWalls = 0;

	// --- ⭐⭐ 特质与弑神（M7.5）---
	//
	//   ⚠️ 「特质有没有真的在流动」只能靠这几栏 ——
	//      ⭐ 而 M7.5 之前它们**一份都不会易手**（`KillPerson` 不碰特质）。
	int32 PeakTraits = 0;
	int32 PeakHeldTraits = 0;
	int32 PeakCarriedTraits = 0;

	// --- ⭐⭐ 全局道具表（M7.6 / M7.8）---
	//
	//   ⚠️ 「道具有没有在流动」只能靠这几栏 ——
	//      ⭐ 而 M7.3 栽过一次：系统在跑、观测层关着，报告说"一模一样"。
	int32 PeakItems = 0;
	int32 PeakItemsOnGround = 0;
	float PeakItemReason = 0.0f;

	TSet<FString> SeenElders;
	TSet<FString> SeenFallen;
	TSet<FString> SeenKings;

	// ⭐ 逐回合增量审计用的上一回合快照
	FDivinityAudit Prev;
	float PrevError = 0.0f;
	bool bReportedDivergence = false;

	for (int32 Turn = 1; Turn <= TurnCount; ++Turn)
	{
		World.AdvanceTurn();

		// --- ★ 断言层：⭐ 一座城不该有两个同型区域（M8.6-6）---
		//
		//   ⚠️ 规则**早就有**（`bOnePerCity` 默认 true，`CanPlaceDistrict`
		//      第 ⑤ 关拦下）—— ⭐ 缺的一直是**钉子**：
		//      全图从来没有人查过「有没有哪座城真的拿到了两个」。
		//   ⚠️⚠️ 而这条规则一旦破，症状是「产出莫名其妙偏高」——
		//      ⭐ 那种偏差在长跑报告上**看不出是谁干的**。
		//   ⏳ 例外：邻里与运河 `bOnePerCity = false`（真文明6 规则）。
		{
			TArray<FCityHandle> AllCities;
			World.GetCities().GetAllCities(AllCities);

			for (FCityHandle CityHandle : AllCities)   // ⚠️ 按槽位序
			{
				TArray<FDistrictHandle> Ds;
				World.GetDistricts().GetDistrictsOf(CityHandle, Ds);

				TSet<EDistrictType> Seen;
				for (FDistrictHandle D : Ds)
				{
					const FDistrict* Dist = World.GetDistricts().Find(D);
					if (!Dist) { continue; }

					// ⭐ 允许建多个的那几种放过
					if (!XWDistrict::GetPlacementRule(Dist->Type).bOnePerCity) { continue; }

					bool bAlready = false;
					Seen.Add(Dist->Type, &bAlready);
					if (bAlready)
					{
						const FCity* CityData = World.GetCities().Find(CityHandle);
						AddError(FString::Printf(
							TEXT("★★ 第 %d 回合「%s」有两个「%s」—— "
								 "⚠️ 每城一个的规则破了"),
							Turn, CityData ? *CityData->Name : TEXT("?"),
							GetDistrictTypeName(Dist->Type)));
						return false;
					}
				}
			}
		}

		// --- ⚠️⚠️ 断言层：两条守恒每回合都查 ---
		{
			const float ReasonError = World.GetReasonPool().AuditConservation(
				World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
			if (ReasonError >= World.GetReasonPool().GetConservationTolerance())
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合理性守恒被破坏，误差 %.4f"),
					Turn, ReasonError));
				return false;
			}

			const FDivinityAudit DivAudit = XWDivinityLedger::Audit(World);

			// --- ⭐⭐⭐ 逐回合**增量**审计（2026-09-08 加）---
			//
			//   ⚠️⚠️ 只报「总账差了多少」是查不出来的 —— ⭐ 那正是这个项目
			//      反复吃亏的地方：⭐⭐ 靠**关掉功能二分**去猜，
			//      ⚠️ 而关掉一条行为会让整局轨迹完全不同，两次的数根本不可比。
			//
			//   ⭐ 所以这里记下**每一栏**的上一回合值，⚠️ 误差第一次跳的那一刻，
			//      ⭐⭐ 直接把「哪一栏掉了多少」打出来。
			if (DivAudit.GetError() >= XWDivinityLedger::ConservationTolerance
				&& !bReportedDivergence)
			{
				bReportedDivergence = true;

				AddInfo(FString::Printf(
					TEXT("    ── ⚠️⚠️ 第 %d 回合神性守恒**第一次**破 ──"), Turn));
				AddInfo(FString::Printf(TEXT("      误差 %.4f（上回合 %.4f）"),
					DivAudit.GetError(), PrevError));

				auto Delta = [this](const TCHAR* Name, float Now, float Was)
				{
					if (!FMath::IsNearlyEqual(Now, Was, 0.001f))
					{
						AddInfo(FString::Printf(TEXT("      %-14s %10.3f → %10.3f  (%+.3f)"),
							Name, Was, Now, Now - Was));
					}
				};

				Delta(TEXT("神"),       DivAudit.HeldByGods,     Prev.HeldByGods);
				Delta(TEXT("人"),       DivAudit.HeldByPeople,   Prev.HeldByPeople);
				Delta(TEXT("国库"),     DivAudit.InTreasuries,   Prev.InTreasuries);
				Delta(TEXT("城"),       DivAudit.InCities,       Prev.InCities);
				Delta(TEXT("设施"),     DivAudit.InFacilities,   Prev.InFacilities);
				Delta(TEXT("散落"),     DivAudit.Scattered,      Prev.Scattered);
				Delta(TEXT("在途"),     DivAudit.InTransit,      Prev.InTransit);
				Delta(TEXT("散逸"),     DivAudit.Dissipated,     Prev.Dissipated);
				Delta(TEXT("凝入序列"), DivAudit.ConsumedByRank, Prev.ConsumedByRank);
				Delta(TEXT("凭空造"),   DivAudit.Created,        Prev.Created);
				Delta(TEXT("合计"),     DivAudit.Total,          Prev.Total);

			}


			PrevError = DivAudit.GetError();
			Prev = DivAudit;

			if (DivAudit.Created > 0.0f)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合有 %.1f 神性是**凭空造出来的**"),
					Turn, DivAudit.Created));
				return false;
			}
			if (DivAudit.GetError() >= XWDivinityLedger::ConservationTolerance)
			{
				AddError(FString::Printf(
					TEXT("★★ 第 %d 回合**神性守恒**被破坏：%s"),
					Turn, *DivAudit.ToString()));
				return false;
			}
		}

		// --- ⭐ 观测层：只记数 ---
		if (BarrierLiftedTurn < 0 && !World.YogBarrier.bActive)
		{
			BarrierLiftedTurn = Turn;
		}

		PeakClamor = FMath::Max(PeakClamor, World.Clamor.GetLevel());
		PeakCities = FMath::Max(PeakCities, World.GetCities().Num());

		// --- ⭐⭐ 战斗（M7.3）—— ⚠️ 每回合把战报累加起来 ---
		TotalBattles += World.LastCombatReport.BattleCount;
		TotalRampages += World.LastCombatReport.RampageCount;
		TotalDowned += World.LastCombatReport.DownedCount;
		TotalExecuted += World.LastCombatReport.ExecutedCount;
		TotalRecovered += World.LastCombatReport.RecoveredCount;

		{
			int32 Down = 0;
			World.GetEntities().ForEachPerson(
				[&Down](FPersonHandle, const FPerson& Person)
				{
					if (Person.IsIncapacitated()) { ++Down; }
				});
			PeakIncapacitated = FMath::Max(PeakIncapacitated, Down);
		}


		// --- ⭐⭐ 城防（M7.4）---
		TotalShots += World.LastCityDefenseReport.Shots;
		TotalAssaults += World.LastCityDefenseReport.Assaults;
		TotalCitiesBroken += World.LastCityDefenseReport.CitiesBroken;
		TotalCitiesCaptured += World.LastCityDefenseReport.CitiesCaptured;
		TotalCaptureBlocked += World.LastCityDefenseReport.CaptureBlocked;
		TotalBlockedByFoes += World.LastCityDefenseReport.CaptureBlockedByFoes;
		TotalBlockedByMove += World.LastCityDefenseReport.CaptureBlockedByMove;
		TotalGarrisonAssigned += World.LastCityDefenseReport.GarrisonAssigned;

		{
			int32 Walled = 0;
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			for (FCityHandle Handle : Cities)
			{
				if (XWCityDefense::GetStats(World, Handle).HasWall()) { ++Walled; }
			}
			PeakWalls = FMath::Max(PeakWalls, Walled);
		}

		// --- ⭐⭐ 特质（M7.5）---
		{
			int32 Held = 0, Carried = 0;
			TArray<FItemHandle> AllTraits;
			XWItems::GetAllTraits(World, AllTraits);
			for (FItemHandle Each : AllTraits)
			{
				const FItemInstance& Trait = *World.Items.Find(Each);
				if (Trait.Where.Place == EItemPlace::Contained) { ++Held; }
				if (Trait.Where.Place == EItemPlace::Person) { ++Carried; }
			}
			PeakTraits = FMath::Max(PeakTraits, XWItems::CountTraits(World));
			PeakHeldTraits = FMath::Max(PeakHeldTraits, Held);
			PeakCarriedTraits = FMath::Max(PeakCarriedTraits, Carried);
		}

		// --- ⭐⭐ 全局道具表（M7.8）---
		{
			int32 OnGround = 0;
			float Reason = 0.0f;
			XWItems::ForEach(World,
				[&OnGround, &Reason](FItemHandle, const FItemInstance& Item)
				{
					Reason += Item.StoredReason;
					if (Item.Where.Place == EItemPlace::Tile) { ++OnGround; }
				});

			PeakItems = FMath::Max(PeakItems, World.Items.Num());
			PeakItemsOnGround = FMath::Max(PeakItemsOnGround, OnGround);
			PeakItemReason = FMath::Max(PeakItemReason, Reason);
		}

		World.GetGods().ForEachGod(
			[&](FGodHandle, const FGod& God)
			{
				if (God.bIsPlayerGod) { return; }

				if (God.Presence != EGodPresence::Beyond)
				{
					PeakLucidity = FMath::Max(PeakLucidity, God.GetLucidity());
				}

				if (God.State == EGodState::Elder) { SeenElders.Add(God.Name); }
				if (God.State == EGodState::Fallen) { SeenFallen.Add(God.Name); }
			});

		World.GetEntities().ForEachPerson(
			[&SeenKings](FPersonHandle Handle, const FPerson& Person)
			{
				if (Person.Rank == ESequenceRank::AngelKing)
				{
					SeenKings.Add(FString::Printf(TEXT("%s%s"),
						*Person.Name, *Handle.ToString()));
				}
			});
	}

	EverElder = SeenElders.Num();
	EverFallen = SeenFallen.Num();
	EverAngelKing = SeenKings.Num();

	{
		int32 StillBeyond = 0;
		World.GetGods().ForEachGod(
			[&StillBeyond](FGodHandle, const FGod& God)
			{
				if (God.Presence == EGodPresence::Beyond) { ++StillBeyond; }
			});
		// ⭐ 内容表里 16 位神 —— 不在场外的（除犹格）就是到过的
		EverArrived = World.GetGods().Num() - StillBeyond - 1;
	}

	// --- ⭐⭐ 观测层输出 + 与基线对比 ---
	XWObservation::FRecord Record;
	Record.Add(TEXT("回合数"), TurnCount);
	Record.Add(TEXT("文明数"), World.GetEntities().GetCivilizationCount());
	Record.Add(TEXT("城市数峰值"), PeakCities);
	Record.Add(TEXT("屏障撤去回合"), BarrierLiftedTurn);
	Record.Add(TEXT("到过场的神"), EverArrived);
	Record.Add(TEXT("⭐古神数"), EverElder);
	Record.Add(TEXT("⭐天使之王数"), EverAngelKing);
	Record.Add(TEXT("⭐神死数"), EverFallen);
	Record.Add(TEXT("最高清醒度"), PeakLucidity);
	Record.Add(TEXT("响动峰值"), PeakClamor);
	Record.Add(TEXT("犹格已耗"), World.GetReasonPool().GetDrainedRatio() * 100.0f);
	Record.Add(TEXT("神性散逸"), World.DivinityLedger.Dissipated);
	Record.Add(TEXT("神性散落"), XWDivinityLedger::GetTotalScattered(World));
	Record.Add(TEXT("⭐打过几场"), TotalBattles);
	Record.Add(TEXT("⭐失控者暴走"), TotalRampages);
	Record.Add(TEXT("⭐倒下人次"), TotalDowned);
	Record.Add(TEXT("⭐被处决"), TotalExecuted);
	Record.Add(TEXT("⭐站起来人次"), TotalRecovered);
	Record.Add(TEXT("同时躺着的峰值"), PeakIncapacitated);
	Record.Add(TEXT("⭐有城墙的城峰值"), PeakWalls);
	Record.Add(TEXT("⭐城防开炮"), TotalShots);
	Record.Add(TEXT("⭐攻城次数"), TotalAssaults);
	Record.Add(TEXT("⭐城防被打破"), TotalCitiesBroken);
	Record.Add(TEXT("⭐城被攻陷"), TotalCitiesCaptured);
	// ⚠️⚠️ 与「城被攻陷」配对的一栏 —— ⭐ 只记成功次数的话，
	//    0 有两种含义（没轮到 / 试了但失败），⚠️ 而两种长得一模一样。
	Record.Add(TEXT("⚠️打破却进不去"), TotalCaptureBlocked);
	Record.Add(TEXT("⚠️其中·有人挡着"), TotalBlockedByFoes);
	Record.Add(TEXT("⚠️其中·走不动"), TotalBlockedByMove);
	Record.Add(TEXT("⭐派过守军"), TotalGarrisonAssigned);
	Record.Add(TEXT("⭐特质总数"), PeakTraits);
	Record.Add(TEXT("⭐被容纳的特质"), PeakHeldTraits);
	Record.Add(TEXT("⭐被当道具拿着的特质"), PeakCarriedTraits);
	Record.Add(TEXT("⭐道具总数峰值"), PeakItems);
	Record.Add(TEXT("⭐掉在地上的峰值"), PeakItemsOnGround);
	Record.Add(TEXT("⭐道具凝固理性峰值"), PeakItemReason);

	// --- ⭐ 诊断用：链条断在哪一环，看这几个数就知道 ---
	{
		int32 Districts = 0;
		int32 Cloisters = 0;
		int32 Specialists = 0;
		float TreasuryDivinity = 0.0f;
		int32 Extraordinary = 0;
		float HeldByPeople = 0.0f;

		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);
		for (FCityHandle Handle : AllCities)
		{
			TArray<FDistrictHandle> Owned;
			World.GetDistricts().GetDistrictsOf(Handle, Owned);
			Districts += Owned.Num();
			for (FDistrictHandle D : Owned)
			{
				const FDistrict* Data = World.GetDistricts().Find(D);
				if (!Data) { continue; }
				if (Data->Type == EDistrictType::DivineCloister) { ++Cloisters; }
				Specialists += Data->Specialists.Num();
			}
		}

		World.GetEntities().ForEachCivilization(
			[&TreasuryDivinity](FCivilizationHandle, const FCivilization& Civ)
			{
				TreasuryDivinity += Civ.Treasury.Get(EYieldType::Divinity);
			});

		World.GetEntities().ForEachPerson(
			[&Extraordinary, &HeldByPeople](FPersonHandle, const FPerson& Person)
			{
				if (Person.Rank != ESequenceRank::Mortal
					&& Person.Rank != ESequenceRank::God)
				{
					++Extraordinary;
				}
				HeldByPeople += Person.GetHeldDivinity();
			});

		Record.Add(TEXT("区域数"), Districts);
		Record.Add(TEXT("神性回廊数"), Cloisters);
		Record.Add(TEXT("专家数"), Specialists);
		Record.Add(TEXT("国库神性"), TreasuryDivinity);
		Record.Add(TEXT("人体内神性"), HeldByPeople);
		Record.Add(TEXT("非凡者数"), Extraordinary);

		// ⭐ 再往下一层：神性回廊到底是**没解锁**还是**没地方建**
		{
			int32 UnlockedCount = 0;
			int32 SlotsLeft = 0;
			int32 MaxEra = 0;

			World.GetEntities().ForEachCivilization(
				[&](FCivilizationHandle CivHandle, const FCivilization& Civ)
				{
					MaxEra = FMath::Max(MaxEra, Civ.Progress.Era);
					if (Civ.Progress.HasResearched(TEXT("Theo.DivineCloister")))
					{
						++UnlockedCount;
					}

					TArray<FCityHandle> Owned;
					World.GetCities().GetCitiesOf(CivHandle, Owned);
					for (FCityHandle C : Owned)
					{
						SlotsLeft += World.GetDistricts().GetRemainingDistrictSlots(
							C, World.GetCities(), World.DistrictParams);
					}
				});

			Record.Add(TEXT("解锁了神性回廊的文明"), UnlockedCount);
			Record.Add(TEXT("剩余区域名额"), SlotsLeft);
			// ⭐ M8.7-1：⚠️ 拆楼会带走**专家岗位** —— 而它以前完全不可见
			Record.Add(TEXT("⚠️被强拆的楼"), World.GetForcedSaleCount());
			Record.Add(TEXT("最高时代"), MaxEra);

			// ⭐ 突破链的三个卡点：站对地方没有、养成够没有、沐浴过没有
			{
				int32 InUnique = 0;
				int32 Bathed = 0;
				float TopProgress = 0.0f;

				World.GetEntities().ForEachPerson(
					[&](FPersonHandle Handle, const FPerson& Person)
					{
						if (Person.bBathedInGrace) { ++Bathed; }
						// ⚠️⚠️ M8.6-1：这里以前读的是 `TrainingProgress` ——
						//    ⭐ 那个字段全项目**只被置 0，从来没有人加过**，
						//    ⭐⭐ 于是这一栏从加上去那天起就**永远显示 0.0**。
						//    ⚠️ 真正在涨的是 `PathwayProgress`（`TickTraining` 每回合加）。
						TopProgress = FMath::Max(TopProgress, Person.PathwayProgress);

						const FDistrictHandle D =
							World.GetDistricts().GetSpecialistDistrict(Handle);
						if (!D.IsSet()) { return; }

						const FDistrict* Data = World.GetDistricts().Find(D);
						if (Data && Data->Type == World.GetUniqueDistrictTypeOf(
							Person.Civilization))
						{
							++InUnique;
						}
					});

				Record.Add(TEXT("特色区域上岗数"), InUnique);
				Record.Add(TEXT("沐浴过神恩的人"), Bathed);
				Record.Add(TEXT("最高养成进度"), TopProgress);

				// ⭐ 沐浴过却没突破的，卡在哪一条？⚠️ 只有问它本人才知道
				{
					TMap<FString, int32> Reasons;
					World.GetEntities().ForEachPerson(
						[&](FPersonHandle Handle, const FPerson& Person)
						{
							if (!Person.bBathedInGrace) { return; }
							const EBreakthroughResult R =
								XWSequence::CanBreakThrough(Handle, World);
							Reasons.FindOrAdd(GetBreakthroughResultName(R)) += 1;
						});

					FString Line;
					for (const TPair<FString, int32>& P : Reasons)
					{
						Line += FString::Printf(TEXT("%s×%d "), *P.Key, P.Value);
					}
					Record.Add(TEXT("沐浴过的人卡在"),
						Line.IsEmpty() ? TEXT("（无）") : Line.TrimEnd());

					// --- ⚠️⚠️ **逐人体检**（M8.8-4）—— ⭐ 「体内神性不够」
					//     有两种：**喂不到**（供给）还是**装不下**（容量）。
					//     ⭐⭐ 只看一句「体内神性不够」分不出来，
					//     ⚠️ 而我已经为此猜错过两轮。
					{
						AddInfo(TEXT("    ── ⚠️ 沐浴过的人：逐个体检 ──"));

						const int32 K = (int32)ESequenceRank::AngelKing;
						const float NeedDiv  = World.SequenceParams.DivinityCost[K];
						const float NeedReas = World.SequenceParams.ReasonRequired[K];

						World.GetEntities().ForEachPerson(
							[&](FPersonHandle Handle, const FPerson& Person)
							{
								if (!Person.bBathedInGrace) { return; }

								const float Carried = XWItems::SumEffectOn(
									World, Handle, EItemEffect::ReasonCapacity);

								// ⚠️ 发放走的是「他所在的城」—— ⭐ 把城和城里的货一起打出来，
								//    ⭐⭐ 「没城」和「城里没货」是两种完全不同的断法。
								const FCityHandle His = World.GetCities().GetCityOf(Handle);
								const int32 InStock = His.IsSet()
									? XWItems::CountStoredIn(World, His) : -1;

								// --- ⚠️⚠️ 喂食循环里那四个上限，**逐项打出来** ---
								//
								//   ⭐ `Amount = min(一口的量, 国库余量, 理性够垫的, 载量还剩的)`
								//   ⚠️⚠️ 我已经为「到底哪一项在卡」猜错过两次 ——
								//      ⭐⭐ 四个数并排一放，一眼就看得出。
								{
									const float Tithe = World.StrainParams.DivineTitheRate;
									const float Effective = Person.ReasonCapacity + Carried;

									const float ReasonRoom =
										Person.CurrentReason / (1.0f + Tithe);
									const float LoadRoom =
										Effective * World.AscensionParams.MaxLoadRatio
										- Person.GetHeldDivinity();

									float Purse = 0.0f;
									if (const FCivilization* Owner =
										World.GetEntities().FindCivilization(Person.Civilization))
									{
										Purse = Owner->GetTreasury(EYieldType::Divinity)
											- World.AscensionParams.TreasuryReserve;
									}

									AddInfo(FString::Printf(
										TEXT("          └ 一口 %.1f ｜ 国库余 %.1f ｜ "
											 "理性够垫 %.1f ｜ 载量还剩 %.1f  →  实际喂 %.1f"),
										World.AscensionParams.FeedAmount, Purse,
										ReasonRoom, LoadRoom,
										FMath::Min(
											FMath::Min(World.AscensionParams.FeedAmount, Purse),
											FMath::Min(ReasonRoom, LoadRoom))));
								}

								AddInfo(FString::Printf(
									TEXT("      %-10s %s｜天赋容量 %.0f + 背包 %.0f = %.0f"
										 "｜已持神性 %.1f/%.0f｜现有理性 %.1f/%.0f"
										 "｜背包 %d 件｜城 %s｜城里存货 %d｜失控 %s"),
									*Person.Name, GetSequenceRankName(Person.Rank),
									Person.ReasonCapacity, Carried,
									Person.ReasonCapacity + Carried,
									Person.GetHeldDivinity(), NeedDiv,
									Person.CurrentReason, NeedReas,
									XWItems::CountCarriedBy(World, Handle),
									His.IsSet() ? TEXT("有") : TEXT("⚠️ 无"),
									InStock,
									Person.bRogue ? TEXT("是") : TEXT("否")));
							});
					}

					// ⚠️ 失控的人**永远吃不到神性**（喂神性会跳过他们）——
					//    ⭐ 沐浴过的人一旦失控，就永久卡在这一级
					int32 Rogues = 0;
					int32 BathedRogues = 0;
					World.GetEntities().ForEachPerson(
						[&Rogues, &BathedRogues](FPersonHandle, const FPerson& P)
						{
							if (!P.bRogue) { return; }
							++Rogues;
							if (P.bBathedInGrace) { ++BathedRogues; }
						});
					Record.Add(TEXT("此刻失控者"), Rogues);
					Record.Add(TEXT("其中沐浴过的"), BathedRogues);
				}
			}
		}
	}


	// --- ⭐⭐ 决策层的观测（M8.1）------------------------------------------
	//
	//   ⚠️⚠️ 加这几栏是因为同一条教训又一次适用：
	//      ⭐⭐ 「系统关着」和「观测关着」在长跑报告上**长得一模一样**。
	//      ⚠️ M8.1 换掉了整个建造决策骨架，⭐ 而如果决策层哪天悄悄不记了，
	//         没有这几栏的话报告依然会说「与基线一模一样」。
	{
		const FDecisionLog& Log = World.GetDecisionLog();

		int32 GoalCount = 0;
		int32 StrategyCount = 0;
		int32 TacticCount = 0;
		int32 Blocked = 0;
		int32 Viable = 0;
		int32 NoChoice = 0;
		int32 Gated = 0;
		int32 Evaluated = 0;

		Log.ForEach([&](const FUtilityDecision& Decision)
		{
			GoalCount     += (Decision.Layer == EDecisionLayer::Goal)     ? 1 : 0;
			StrategyCount += (Decision.Layer == EDecisionLayer::Strategy) ? 1 : 0;
			TacticCount   += (Decision.Layer == EDecisionLayer::Tactic)   ? 1 : 0;

			if (Decision.Layer == EDecisionLayer::Tactic)
			{
				// ⚠️⚠️ 这里必须把两种"没选"分开数 —— ⭐ 第一版没分，
				//    结果「⚠️战术层一项都不可行 = 120」把
				//    **闸门拦下（压根没评估）** 和 **评估了但没得选** 混成一个数，
				//    ⭐⭐ 而那正是这一页要治的病：空白有两种含义。
				if (Decision.Options.Num() == 0)
				{
					++Gated;   // ⭐ 队列没空 / 防震荡闸 —— 这一回合它没想
				}
				else
				{
					++Evaluated;
					const int32 Ok = Decision.CountViable();
					Viable += Ok;
					Blocked += Decision.Options.Num() - Ok;
					NoChoice += (Decision.ChosenIndex == INDEX_NONE) ? 1 : 0;
				}
			}
		});

		Record.Add(TEXT("⭐决策记录条数"), Log.Num());
		Record.Add(TEXT("⭐决策·目标层"), GoalCount);
		Record.Add(TEXT("⭐决策·战略层"), StrategyCount);
		Record.Add(TEXT("⭐决策·战术层"), TacticCount);
		Record.Add(TEXT("⭐候选·可行"), Viable);
		Record.Add(TEXT("⭐候选·被过滤"), Blocked);
		Record.Add(TEXT("⭐战术层·真的想了"), Evaluated);
		Record.Add(TEXT("⭐战术层·闸门拦下没想"), Gated);
		Record.Add(TEXT("⚠️想了但一项都不可行"), NoChoice);
	}

	// --- ⭐ 把最后一回合的过滤理由打出来（⚠️ 只 AddInfo，不进基线）------
	{
		const FDecisionLog& Log = World.GetDecisionLog();
		const int32 Latest = Log.GetLatestTurn();

		AddInfo(TEXT("    ── ⭐ 最后一回合的战术候选（为什么建不了）──"));

		int32 Shown = 0;
		Log.ForEach([&](const FUtilityDecision& Decision)
		{
			if (Decision.Layer != EDecisionLayer::Tactic
				|| Decision.Turn != Latest || Shown >= 3)
			{
				return;
			}
			++Shown;

			AddInfo(FString::Printf(TEXT("      ▼ %s   候选 %d｜可行 %d｜%s"),
				*Decision.Subject, Decision.Options.Num(),
				Decision.CountViable(), *Decision.Note));

			TMap<FString, int32> ReasonCount;
			for (const FUtilityOption& Option : Decision.Options)
			{
				if (!Option.bViable)
				{
					ReasonCount.FindOrAdd(Option.Why)++;
				}
			}
			for (const TPair<FString, int32>& Pair : ReasonCount)
			{
				AddInfo(FString::Printf(TEXT("          %2d 项 —— %s"),
					Pair.Value, *Pair.Key));
			}
		});
	}
	{

	// --- ⭐⭐ 战略层的观测（M8.2）--------------------------------------
	//
	//   ⚠️⚠️ 「换战略次数」是**摇摆的探针**：
	//      ⭐ 600 回合换 200 次 = 在抖；⚠️ 换 0 次 = 两道闸卡死了。
	//      ⭐⭐ 两头都不对，而两头在别的栏位上**长得一模一样**。
	{
		int32 TotalChanges = 0;
		int32 CivsWithStrategy = 0;
		int32 StrategyCount[(int32)EStrategy::Num] = {};

		for (const TPair<FCivilizationHandle, FCivStrategyState>& Pair
			: World.GetStrategyStates())
		{
			++CivsWithStrategy;
			TotalChanges += Pair.Value.ChangeCount;
			if ((int32)Pair.Value.Current < (int32)EStrategy::Num)
			{
				++StrategyCount[(int32)Pair.Value.Current];
			}
		}

		Record.Add(TEXT("⭐有战略的文明"), CivsWithStrategy);
		Record.Add(TEXT("⭐⭐换战略总次数"), TotalChanges);
		Record.Add(TEXT("⭐此刻·压住失控"), StrategyCount[(int32)EStrategy::Contain]);
		Record.Add(TEXT("⭐此刻·让神清醒"), StrategyCount[(int32)EStrategy::Awaken]);
		Record.Add(TEXT("⭐此刻·扩张"),     StrategyCount[(int32)EStrategy::Expand]);
		Record.Add(TEXT("⭐此刻·备战"),     StrategyCount[(int32)EStrategy::Prepare]);

		AddInfo(TEXT("    ── ⭐ 各文明的战略 ──"));
		for (const TPair<FCivilizationHandle, FCivStrategyState>& Pair
			: World.GetStrategyStates())
		{
			AddInfo(FString::Printf(TEXT("      %s｜自第 %d 回合｜换过 %d 次｜%s"),
				GetStrategyName(Pair.Value.Current), Pair.Value.SinceTurn,
				Pair.Value.ChangeCount,
				Pair.Value.LastChangeReason.IsEmpty()
					? TEXT("从没换过") : *Pair.Value.LastChangeReason));
		}
	}
	}

	{

	// --- ⭐⭐⭐ 编年史的观测（M8.5）------------------------------------
	//
	//   ⚠️⚠️ 「条数」这一栏是**阈值的探针**：
	//      ⭐ 太多说明「大规模失控」那道线太松（流水账），
	//      ⚠️ 太少说明这一局真的平淡 —— ⭐⭐ 或者事件根本没接上。
	{
		const FChronicle& Book = World.GetChronicle();

		Record.Add(TEXT("⭐编年史条数"), Book.Num());
		Record.Add(TEXT("⭐史·城易主"),
			Book.CountOf(EChronicleKind::CityCaptured));
		Record.Add(TEXT("⭐史·文明诞生"),
			Book.CountOf(EChronicleKind::CivilizationBorn));
		Record.Add(TEXT("⭐史·文明覆灭"),
			Book.CountOf(EChronicleKind::CivilizationFell));
		Record.Add(TEXT("⭐史·晋升古神"),
			Book.CountOf(EChronicleKind::GodAscended));
		Record.Add(TEXT("⭐史·神死"),
			Book.CountOf(EChronicleKind::GodFell));
		Record.Add(TEXT("⭐史·天使之王"),
			Book.CountOf(EChronicleKind::AngelKingRose));
		Record.Add(TEXT("⭐史·改主意"),
			Book.CountOf(EChronicleKind::StrategyChanged));
		Record.Add(TEXT("⚠️史·大规模失控"),
			Book.CountOf(EChronicleKind::MassRogue));

		// ⭐⭐ 把**最后十条**打出来 —— ⚠️ 这才是「一份可读的历史」长什么样
		AddInfo(TEXT("    ── ⭐⭐⭐ 编年史（最后十条）──"));
		const TArray<FChronicleEntry>& All = Book.GetEntries();
		for (int32 Index = FMath::Max(0, All.Num() - 10); Index < All.Num(); ++Index)
		{
			AddInfo(FString::Printf(TEXT("      第 %4d 回合  %s"),
				All[Index].Turn, *XWChronicle::Describe(All[Index])));
		}
	}
	}

	// --- ⭐⭐ 产能总账（M8.3-8）—— ⚠️ 「神性回廊 3 → 2」的答案在这张表里 ---
	//
	//   ⭐ 打全表，⚠️ 不筛 —— ⭐⭐ 因为「谁把谁挤掉了」要对照着才看得出来。
	{
		AddInfo(TEXT("    ── ⭐⭐ 产能总账（一整局累计）──"));
		AddInfo(FString::Printf(TEXT("      %-22s %5s %5s %5s %8s %5s %5s  %s"),
			TEXT("建造项"), TEXT("想过"), TEXT("可行"), TEXT("选中"),
			TEXT("投入锤"), TEXT("完成"), TEXT("均等"), TEXT("最常见的挡路理由")));

		TArray<TPair<FName, FBuildAccount>> Rows;
		World.GetProductionLedger().GetSorted(Rows);

		for (const TPair<FName, FBuildAccount>& Row : Rows)
		{
			const FBuildAccount& A = Row.Value;
			const EBuildBlockReason Top = A.GetTopBlockReason();

			AddInfo(FString::Printf(
				TEXT("      %-22s %5d %5d %5d %8.0f %5d %5.1f  %s ×%d%s"),
				*Row.Key.ToString(), A.Considered, A.Viable, A.Chosen,
				A.Invested, A.Completed, A.GetAverageWait(),
				GetBuildBlockReasonName(Top),
				(Top == EBuildBlockReason::None) ? 0 : A.BlockedBy[(int32)Top],
				A.DivinityStallTurns > 0
					? *FString::Printf(TEXT("   ⚠️⚠️ 卡神性 %d 回合"),
						A.DivinityStallTurns)
					: TEXT("")));

			// ⭐⭐ ⚠️⚠️ **全部理由都要打** —— 只打「最常见的那条」会藏住答案：
			//    ⭐ 一项可以同时被「已经有了」挡 1945 次、被「区域名额」挡 3000 次，
			//    ⚠️ 而这两条指向的是**完全不同的病**。
			FString Spread;
			for (int32 Index = 1; Index < (int32)EBuildBlockReason::Num; ++Index)
			{
				if (A.BlockedBy[Index] <= 0) { continue; }
				Spread += FString::Printf(TEXT("%s %d ｜ "),
					GetBuildBlockReasonName((EBuildBlockReason)Index),
					A.BlockedBy[Index]);
			}
			if (!Spread.IsEmpty())
			{
				AddInfo(FString::Printf(TEXT("        └ %s"), *Spread));
			}
		}
	}

	// --- ⚠️⚠️ 收官时**每座城逐格问一遍**：那三条产出线到底卡在哪 ---
	//
	//   ⭐⭐ 为什么还要这一段：产能总账里的「挡路理由」是**归类后**的，
	//      ⚠️ 而且 `ExplainDistrictBlock` 报的是「**出现次数最多**的那条」——
	//      ⭐ 那不等于「**真正拦住它的**那条」。
	//
	//   ⚠️⚠️ `CanPlaceDistrict` 把**人口名额放在最后**检查（刻意的）——
	//      ⭐ 于是一格只要先撞上「超出三环」，就会报「位置」，
	//         ⚠️ 哪怕名额其实是 0、哪怕换哪一格都不行。
	//      ⭐⭐ 于是「位置不合法 ×2792」有可能是**名额病戴了位置的面具**。
	//
	//   ⭐ 所以这里打**原始枚举**，不归类。
	{
		AddInfo(TEXT("    ── ⚠️⚠️ 收官逐格体检（原始枚举，⭐ 不归类）──"));

		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);

		static const EDistrictType Probes[] = {
			EDistrictType::CommercialHub,
			EDistrictType::IndustrialZone,
			EDistrictType::EntertainmentComplex,
			EDistrictType::DivineCloister,
		};

		for (EDistrictType Type : Probes)
		{
			TMap<EDistrictPlacementResult, int32> Spread;
			int32 Tiles = 0;

			for (FCityHandle CityHandle : AllCities)   // ⚠️ 按槽位序 —— 确定性
			{
				const FCity* City = World.GetCities().Find(CityHandle);
				if (!City) { continue; }

				const EBuildTrack Track = (Type == EDistrictType::DivineCloister)
					? EBuildTrack::Miracle : EBuildTrack::Normal;

				for (int32 TileIndex : City->OwnedTiles)
				{
					Spread.FindOrAdd(
						World.CanPlaceDistrict(CityHandle, TileIndex, Type, Track))++;
					++Tiles;
				}
			}

			FString Line;
			// ⚠️ 按枚举序输出 —— ⭐ `TMap` 是哈希序
			for (int32 Index = 0; Index < (int32)EDistrictPlacementResult::Num; ++Index)
			{
				const int32* Found = Spread.Find((EDistrictPlacementResult)Index);
				if (!Found || *Found <= 0) { continue; }
				Line += FString::Printf(TEXT("%s %d ｜ "),
					GetPlacementResultName((EDistrictPlacementResult)Index), *Found);
			}

			AddInfo(FString::Printf(TEXT("      %-10s（共 %d 格）  %s"),
				GetDistrictTypeName(Type), Tiles, *Line));
		}

		// ⭐ 顺带把「还剩几个名额」摆出来 —— ⚠️ 名额病的直接读数
		FString Slots;
		for (FCityHandle CityHandle : AllCities)
		{
			Slots += FString::Printf(TEXT("%d ｜ "),
				World.GetDistricts().GetRemainingDistrictSlots(
					CityHandle, World.GetCities(), World.DistrictParams));
		}
		AddInfo(FString::Printf(TEXT("      ⭐ 各城剩余区域名额：%s"), *Slots));
	}

	// --- ⚠️⚠️ 收官体检二：**每个文明的特色区域到底在不在** ---
	//
	//   ⭐ 「沐浴神恩必须在特色区域上岗」是突破链的第一道门。
	//   ⚠️ 观测栏「特色区域上岗数 = 0」说明这道门关着，⭐ 但没说是哪一环断的：
	//      ⚠️ 是这个文明的特色区域**建不出来**，还是**建出来了没人上岗**？
	{
		AddInfo(TEXT("    ── ⚠️⚠️ 收官体检二：特色区域 ──"));

		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		for (FCivilizationHandle Civ : Civs)   // ⚠️ 按槽位序
		{
			const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
			if (!Data) { continue; }

			const EDistrictType Unique = World.GetUniqueDistrictTypeOf(Civ);

			int32 Built = 0;
			int32 Slots = 0; int32 Free = 0; int32 Buildings = 0; int32 Active = 0;
			int32 Pop = 0;
			int32 Staffed = 0;
			TArray<FCityHandle> Owned;
			World.GetCities().GetCitiesOf(Civ, Owned);
			for (FCityHandle CityHandle : Owned)
			{
				if (const FCity* C2 = World.GetCities().Find(CityHandle)) { Pop += C2->GetPopulation(); }
				TArray<FDistrictHandle> Ds;
				World.GetDistricts().GetDistrictsOf(CityHandle, Ds);
				for (FDistrictHandle D : Ds)
				{
					const FDistrict* Dist = World.GetDistricts().Find(D);
					if (!Dist || Dist->Type != Unique) { continue; }
					++Built;
					Slots += World.GetDistricts().GetSpecialistSlots(D);
					Free  += World.GetDistricts().GetFreeSpecialistSlots(D);
					Buildings += Dist->Buildings.Num();
					for (const FDistrictBuilding& B : Dist->Buildings)
					{ Active += B.bActive ? 1 : 0; }
					Staffed += Dist->Specialists.Num();
				}
			}

			AddInfo(FString::Printf(
				TEXT("      %-10s 特色区域 %-10s ｜ 城 %d 人口 %d ｜ 建了 %d 座 ｜ 楼 %d(活 %d) ｜ 岗位 %d(空 %d) ｜ 上岗 %d 人"),
				*Data->Name,
				(Unique == EDistrictType::Num) ? TEXT("（没有）") : GetDistrictTypeName(Unique),
				Owned.Num(), Pop, Built, Buildings, Active, Slots, Free, Staffed));
		}
	}

	AddInfo(TEXT("    ── ⭐ 观测层 ──"));
	for (const TPair<FString, FString>& Pair : Record.Entries)
	{
		AddInfo(FString::Printf(TEXT("      %s = %s"), *Pair.Key, *Pair.Value));
	}

	AddInfo(TEXT("    ── ⭐ 与上一次基线的差异 ──"));
	for (const FString& Line : XWObservation::CompareAndSave(TEXT("Pantheon600"), Record))
	{
		AddInfo(FString::Printf(TEXT("    %s"), *Line));
	}

	// --- ⏳⏳ **靶子：3 / 3 / 3**（2026-09-06 用户定）---
	//
	//   ⚠️⚠️ 这三条**刻意不写成断言**（2026-09-06 用户更正）。
	//
	//      ⭐ 它们是**数值结果**，而数值是最后才调的 ——
	//         写成断言的话，每改一个参数都要跑一遍 600 回合看它红不红，
	//         ⚠️ 而那些红**没有一次是真的出事**，只是还没调到。
	//
	//      ⭐⭐ 这正是观测层存在的理由：**不断言、只对比**。
	//         ⚠️ 我自己在这儿犯过一次这个错，写进来提醒下一个人。
	//
	//   ⭐ 真正会变红的是上面那些**不变量**：两条守恒、不崩、范围。
	//      ⏳ 靶子达没达到，看观测层那几行和它与基线的差异。
	{
		const TCHAR* Mark = (EverElder >= 3 && EverAngelKing >= 3 && EverFallen >= 3)
			? TEXT("⭐ 达标")
			: TEXT("⏳ 还没调到");

		AddInfo(FString::Printf(
			TEXT("    ── ⏳ 靶子 3/3/3：古神 %d｜天使之王 %d｜神死 %d  →  %s"),
			EverElder, EverAngelKing, EverFallen, Mark));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
