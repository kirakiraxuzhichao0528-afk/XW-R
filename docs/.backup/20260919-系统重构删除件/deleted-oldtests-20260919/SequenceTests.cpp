// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Movement/MovementRules.h"
#include "World/Clamor.h"
#include "World/DivineState.h"
#include "World/PathwayTraining.h"
#include "World/Sequence.h"
#include "World/Items.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 序列晋升 · 突破 · 天使之王 · 转途径（L5-1，M6.5）
 * ============================================================================
 *
 * ⚠️⚠️ **第九个休眠件**：`ESequenceRank` 与名额表 M1 就写好了，
 *    但 `FPerson::Rank` **从来没被改过** —— ⭐ 整把尺子立了快六个里程碑，
 *    **没有一个人往上爬过一格**。这一步让它真的动起来。
 *
 * ⭐⭐ 三条最要紧的：
 *
 *   1. **神性第一次真的被花出去** —— M3.4 定了这个购买域，
 *      ⚠️ 但神性至今没有任何花出去的地方。
 *
 *   2. ⭐⭐ **没有古神就没有天使之王** —— 不是一句设定，是**机制上成立**：
 *      特质只在旧日→古神那一刻分化，而天使之王必须容纳一份。
 *
 *   3. ⭐⭐ **转途径的代价是杀一个同阶的目标途径者** ——
 *      ⚠️ 于是它不是一次自我修行，是**一次对别人的攻击**。
 * ============================================================================
 */

namespace XWSeqTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260909)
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

	/**
	 * ⭐ 给这位神的信徒文明建一座首都。
	 *
	 * ⚠️ 古神的化身只降临在首都 —— 不种出来，`AscendToElder` 会打一条
	 *    `UE_LOG(Error)`，⭐ 而 UE 的自动化框架**把 Error 算作测试失败**。
	 *    ⚠️ 正确的修法是把首都种出来，不是把日志消音。
	 */
	static FCityHandle FoundCapitalFor(FXWWorld& World, FGodHandle GodHandle)
	{
		const FGod* God = World.GetGods().Find(GodHandle);
		if (!God || !God->BelieverCivilization.IsSet()) { return FCityHandle(); }

		const FCivilizationHandle CivHandle = God->BelieverCivilization;
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return FCityHandle(); }

		const TArray<FPersonHandle> People = Civ->People;
		for (FPersonHandle Candidate : People)
		{
			const FPerson* At = World.GetEntities().FindPerson(Candidate);
			if (!At || !At->IsOnMap()) { continue; }

			const int32 Site = At->TileIndex;
			for (FPersonHandle Other : People)
			{
				if (Other != Candidate) { World.PlacePersonAt(Other, Site); }
			}

			const FCityHandle City =
				World.FoundCityAt(Site, CivHandle, TEXT("测试首都"));
			if (City.IsSet()) { return City; }
		}
		return FCityHandle();
	}

	/** ⭐ 把一个人喂到"就差突破"的状态 —— ⚠️ 理性与神性都从池子里来 */
	static void ReadyForBreakthrough(FXWWorld& World, FPersonHandle Handle,
		ESequenceRank Target)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return; }

		const FSequenceParams& Params = World.SequenceParams;
		const float NeedDiv = Params.DivinityCost[(int32)Target];
		const float NeedReason = Params.ReasonRequired[(int32)Target];

		// ⚠️ 理性只能从池子里取 —— 凭空写会让守恒断言变成自欺欺人
		Person->ReasonCapacity = NeedDiv + NeedReason + 50.0f;
		Person->CurrentReason +=
			World.GetReasonPool().Withdraw(NeedDiv + NeedReason + 10.0f);

		// 体内神性 ≡ BoundReason —— 从他自己的理性里挪过去（不动池子）
		const float Move = FMath::Min(NeedDiv, Person->CurrentReason);
		Person->CurrentReason -= Move;
		Person->BoundReason += Move;

		Person->bBathedInGrace = true;

		// ⏳ 试炼是神谕任务的一种（M11）—— 这里直接盖章
		if (const ETrial Trial = GetRequiredTrial(Target); Trial != ETrial::Num)
		{
			Person->PassedTrials.Add((uint8)Trial);
		}
	}

	static float Audit(const FXWWorld& World)
	{
		return World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 突破：凡人真的能往上爬，且神性真的被花出去
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSequenceBreakthroughTest,
	"XW.Sequence.Breakthrough",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSequenceBreakthroughTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSeqTest::Build(World);

	const FGodHandle GodHandle = XWSeqTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FCivilization* Civ = World.GetEntities().FindCivilization(
		World.GetGods().Find(GodHandle)->BelieverCivilization);
	const FPersonHandle Who = Civ->People[0];

	TestEqual(TEXT("★ 一开始是凡人"),
		(int32)World.GetEntities().FindPerson(Who)->Rank, (int32)ESequenceRank::Mortal);

	// --- ⚠️ 没沐浴神恩：升不上去，且**说得出是为什么** ---
	TestEqual(TEXT("★★ 没沐浴神恩就升不上去，且报得出原因"),
		(int32)XWSequence::CanBreakThrough(Who, World),
		(int32)EBreakthroughResult::NotBathed);

	// --- ⚠️ 沐浴了但神性不够 ---
	{
		World.GetEntities().FindPerson(Who)->bBathedInGrace = true;
		TestEqual(TEXT("★ 神性不够也升不上去"),
			(int32)XWSequence::CanBreakThrough(Who, World),
			(int32)EBreakthroughResult::NotEnoughDivinity);
	}

	// --- ⭐⭐ 条件齐了 → 突破 ---
	{
		XWSeqTest::ReadyForBreakthrough(World, Who, ESequenceRank::LowExtraordinary);

		const float AuditBefore = XWSeqTest::Audit(World);
		const float DivBefore = World.GetEntities().FindPerson(Who)->GetHeldDivinity();
		const float PoolBefore = World.GetReasonPool().GetAvailable();

		TestEqual(TEXT("★★ 突破成功"),
			(int32)XWSequence::BreakThrough(Who, World),
			(int32)EBreakthroughResult::Ok);

		const FPerson* Person = World.GetEntities().FindPerson(Who);

		AddInfo(FString::Printf(TEXT("    %s → %s｜体内神性 %.1f → %.1f"),
			TEXT("凡人"), GetSequenceRankName(Person->Rank),
			DivBefore, Person->GetHeldDivinity()));

		// ⚠️⚠️ **`FPerson::Rank` 第一次真的被改了**
		TestEqual(TEXT("★★ 序列真的升了 —— ⚠️ 在这之前所有人恒为凡人"),
			(int32)Person->Rank, (int32)ESequenceRank::LowExtraordinary);

		// ⭐⭐ **神性第一次真的被花出去**
		const float Cost = World.SequenceParams.DivinityCost[
			(int32)ESequenceRank::LowExtraordinary];
		TestEqual(
			TEXT("★★ 晋升**真的消耗了神性** —— ⚠️ 神性此前从没被花出去过"),
			Person->GetHeldDivinity(), DivBefore - Cost, 0.001f);

		// ⚠️ 神性离体 → 绑定它的理性**回犹格**，不回个人
		TestEqual(
			TEXT("★★ 那份理性**回到了犹格的池子**，不是回到他自己 —— "
				 "⚠️ 回个人的话晋升就成了白嫖理性的手段"),
			World.GetReasonPool().GetAvailable(), PoolBefore + Cost, 0.001f);

		TestTrue(TEXT("★★ 晋升全程理性守恒"),
			XWSeqTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());
		TestTrue(TEXT("★ 没把守恒误差做大"),
			XWSeqTest::Audit(World) <= AuditBefore + 0.001f);

		// ⭐ 授予了该级的三个途径技能（M6.3-3 铺好的）
		TArray<FPathwaySkill> Known;
		XWPathway::GetKnownSkills(Who, World, Known);
		TestEqual(TEXT("★★ 突破授予了该级的三个途径技能"), Known.Num(), 3);

		FString List;
		for (const FPathwaySkill& Skill : Known)
		{
			List += FString::Printf(TEXT("%s(%s) "),
				*Skill.Name, GetSkillKindName(Skill.Kind));
		}
		AddInfo(FString::Printf(TEXT("    学到：%s"), *List));

		// ⚠️ 门用掉了 —— 下一级要重新沐浴
		TestFalse(TEXT("★★ 沐浴神恩的门**用掉了** —— 下一级要重新沐浴"),
			Person->bBathedInGrace);
	}

	// --- ⏳ 高序列要先过试炼 ---
	{
		FPerson* Person = World.GetEntities().FindPerson(Who);
		Person->Rank = ESequenceRank::HighExtraordinary;
		Person->PassedTrials.Reset();
		XWSeqTest::ReadyForBreakthrough(World, Who, ESequenceRank::Saint);
		Person = World.GetEntities().FindPerson(Who);
		Person->PassedTrials.Reset();   // ⚠️ 把试炼章撕掉

		TestEqual(
			TEXT("★★ 升圣徒要先过**圣徒试炼**（⏳ 试炼是神谕任务的一种，M11）"),
			(int32)XWSequence::CanBreakThrough(Who, World),
			(int32)EBreakthroughResult::TrialNotPassed);

		World.GetEntities().FindPerson(Who)->PassedTrials.Add((uint8)ETrial::Saint);
		TestEqual(TEXT("★ 盖了章就能升"),
			(int32)XWSequence::CanBreakThrough(Who, World),
			(int32)EBreakthroughResult::Ok);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐ 名额**按途径**数（用户 2026-09-04 定：改）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPathwayQuotaTest,
	"XW.Sequence.Quota",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPathwayQuotaTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSeqTest::Build(World);

	const FGodHandle GodHandle = XWSeqTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FName Pathway = World.GetGods().Find(GodHandle)->Pathway;
	const FCivilizationHandle Civ =
		World.GetGods().Find(GodHandle)->BelieverCivilization;
	const FCivilization* Data = World.GetEntities().FindCivilization(Civ);
	const TArray<FPersonHandle> People = Data->People;

	// --- ⭐ 名额是每条途径的：圣徒 4 / 天使 2 / 天使之王 1 ---
	TestEqual(TEXT("★ 圣徒 4"), GetSequenceQuota(ESequenceRank::Saint), 4);
	TestEqual(TEXT("★ 天使 2"), GetSequenceQuota(ESequenceRank::Angel), 2);
	TestEqual(TEXT("★★ 天使之王 1"), GetSequenceQuota(ESequenceRank::AngelKing), 1);

	TestEqual(TEXT("★ 一开始这条途径上一个天使都没有"),
		XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::Angel), 0);

	// --- ⭐⭐ 占满就升不上去，且**报出具体原因** ---
	{
		if (!TestTrue(TEXT("这个文明得有至少 3 个人"), People.Num() >= 3)) { return false; }

		// 先塞满两个天使（⚠️ 直接改 Rank —— 这里测的是名额，不是晋升流程）
		World.GetEntities().FindPerson(People[0])->Rank = ESequenceRank::Angel;
		World.GetEntities().FindPerson(People[1])->Rank = ESequenceRank::Angel;

		TestEqual(TEXT("★ 这条途径上已经有 2 个天使"),
			XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::Angel), 2);
		TestFalse(TEXT("★★ 名额满了"),
			XWSequence::HasQuotaOnPathway(World, Pathway, ESequenceRank::Angel));

		// 第三个人想升天使
		FPerson* Third = World.GetEntities().FindPerson(People[2]);
		Third->Rank = ESequenceRank::Saint;
		XWSeqTest::ReadyForBreakthrough(World, People[2], ESequenceRank::Angel);

		TestEqual(
			TEXT("★★ 名额满了就升不上去，而且**说得出是名额的问题** —— "
				 "⭐「升不上去」和「天使已经有两个了」是完全不同的两句话"),
			(int32)XWSequence::CanBreakThrough(People[2], World),
			(int32)EBreakthroughResult::QuotaFull);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 天使之王：必须容纳特质；没有古神就一个都升不上去
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAngelKingTest,
	"XW.Sequence.AngelKing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAngelKingTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSeqTest::Build(World);

	const FGodHandle GodHandle = XWSeqTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FCivilization* Data = World.GetEntities().FindCivilization(
		World.GetGods().Find(GodHandle)->BelieverCivilization);
	const FPersonHandle Who = Data->People[0];

	// ⭐ 古神的化身只降临在首都 —— 不种出来会打 Error，而 UE 把 Error 算作测试失败
	XWSeqTest::FoundCapitalFor(World, GodHandle);

	World.GetEntities().FindPerson(Who)->Rank = ESequenceRank::Angel;
	XWSeqTest::ReadyForBreakthrough(World, Who, ESequenceRank::AngelKing);

	// --- ⭐⭐ **没有古神 → 一份特质都没有 → 天使之王升不上去** ---
	//
	//   ⚠️ 这不是一句设定，是**机制上成立**：
	//      特质只在旧日→古神那一刻分化（M6.2），而天使之王必须容纳一份。
	{
		TestEqual(TEXT("★ 开局一份特质都没有"), XWItems::CountTraits(World), 0);

		TestEqual(
			TEXT("★★ **没有古神时，天使之王一个都升不上去** —— "
				 "⚠️ 特质只在旧日→古神那一刻分化"),
			(int32)XWSequence::CanBreakThrough(Who, World),
			(int32)EBreakthroughResult::NoTraitAvailable);
	}

	// --- ⭐ 让它的神成为古神 → 分化出一份特质 ---
	FItemHandle TraitItem;
	{
		XWDivineState::AscendToElder(GodHandle, World);

		// --- ⭐⭐ M7.5 起特质**不再是全局公共池** ---
		//
		//   ⚠️ 它默认存进信徒文明的首都，⭐ 所以 `GetAvailableTraits`（可抢）
		//      现在返回**空** —— ⚠️ 那不是回归，是道具化的本意。
		//   ⭐ 要突破的人得**够得着**它：在他手上，或在他文明的城里。
		TraitItem = XWSequence::FindReachableTrait(Who, World);

		if (!TestTrue(TEXT("★★⭐ 古神分化出了特质，⭐ 而且**他的信徒够得着** —— "
			"⚠️ 它就存在这个文明的首都里"),
			TraitItem.IsSet()))
		{
			return false;
		}

		AddInfo(FString::Printf(TEXT("    「%s」成为古神，分化出特质「%s」"),
			*World.GetGods().Find(GodHandle)->Name,
			*XWItems::Describe(World, TraitItem)));

		// ⚠️ 不指定特质的话，`BreakThrough` 会挡住 —— 必须**明确**容纳哪一份
		TestEqual(TEXT("★★ 天使之王必须**明确**容纳一份特质（那决定了他的形状）"),
			(int32)XWSequence::CanBreakThrough(Who, World),
			(int32)EBreakthroughResult::NeedsTrait);
	}

	// --- ⭐⭐ 容纳本途径的特质 → 升上去，且**不半疯** ---
	{
		TestEqual(TEXT("★★ 容纳特质 → 成为天使之王"),
			(int32)XWSequence::BreakThroughToAngelKing(Who, TraitItem, World),
			(int32)EBreakthroughResult::Ok);

		const FPerson* Person = World.GetEntities().FindPerson(Who);
		TestEqual(TEXT("★ 序列是天使之王"),
			(int32)Person->Rank, (int32)ESequenceRank::AngelKing);

		TestTrue(TEXT("★★ 那份特质**真的被他占住了**"),
			World.Items.Find(TraitItem)->Where.Place == EItemPlace::Contained
				&& World.Items.Find(TraitItem)->Where.Person == Who);
		TestFalse(TEXT("★★ 容纳**本途径**的特质不会半疯"), Person->bMaddened);

		// ⚠️ 特质被抢光了
		TArray<FItemHandle> Available;
		XWDivineState::GetAvailableTraits(World, Available);
		TestEqual(TEXT("★★ 这份特质不再可抢"), Available.Num(), 0);
	}

	// --- ⭐⭐ 他死了 → 特质**回到"可抢"**（用户 2026-09-04 定）---
	//
	//   ⭐ 于是「**杀掉对方的天使之王来抢特质**」成立了 ——
	//      ⚠️ 天使之王因此变成全场最高价值的目标。
	{
		const int32 Released = XWSequence::ReleaseTraitsOf(Who, World);
		TestEqual(TEXT("★ 释放了一份"), Released, 1);

		TArray<FItemHandle> Available;
		XWDivineState::GetAvailableTraits(World, Available);
		TestEqual(
			TEXT("★★ 天使之王死后特质**回到可抢** —— "
				 "⭐ 于是「杀掉对方的天使之王来抢特质」成立了"),
			Available.Num(), 1);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 转途径：代价是杀一个同阶的目标途径者
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSwitchPathwayTest,
	"XW.Sequence.SwitchPathway",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSwitchPathwayTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSeqTest::Build(World);

	// 找两位**不同途径**、都有信徒的神
	FGodHandle GodA, GodB;
	World.GetGods().ForEachGod(
		[&](FGodHandle Handle, const FGod& God)
		{
			if (God.bIsPlayerGod || !God.BelieverCivilization.IsSet()) { return; }
			if (!GodA.IsSet())      { GodA = Handle; }
			else if (!GodB.IsSet()) { GodB = Handle; }
		});
	if (!TestTrue(TEXT("得有两位有信徒的神"), GodA.IsSet() && GodB.IsSet()))
	{
		return false;
	}

	const FName PathA = World.GetGods().Find(GodA)->Pathway;
	const FName PathB = World.GetGods().Find(GodB)->Pathway;

	const FPersonHandle Mover = World.GetEntities().FindCivilization(
		World.GetGods().Find(GodA)->BelieverCivilization)->People[0];
	const FPersonHandle Victim = World.GetEntities().FindCivilization(
		World.GetGods().Find(GodB)->BelieverCivilization)->People[0];

	TestTrue(TEXT("★ 转之前走的是 A 途径"), World.GetPathwayOf(Mover) == PathA);

	// 先给他学一个 A 途径的技能 —— ⭐ 转途径后要**保留**（用户定：乙）
	World.GetEntities().FindPerson(Mover)->Rank = ESequenceRank::LowExtraordinary;
	XWPathway::GrantSkillsForRank(Mover, ESequenceRank::LowExtraordinary, World);

	TArray<FPathwaySkill> Before;
	XWPathway::GetKnownSkills(Mover, World, Before);
	TestEqual(TEXT("学了 3 个 A 途径技能"), Before.Num(), 3);

	// --- ⚠️ 没沐浴神恩：转不了 ---
	TestFalse(TEXT("★★ 没沐浴神恩转不了 —— ⭐ 只能在**晋阶那一刻**转（用户定）"),
		XWSequence::SwitchPathway(Mover, Victim, World));

	// --- ⚠️ 序列等级不同：转不了 ---
	{
		World.GetEntities().FindPerson(Mover)->bBathedInGrace = true;
		World.GetEntities().FindPerson(Victim)->Rank = ESequenceRank::Mortal;

		TestFalse(
			TEXT("★★ 献祭的人**序列等级不同**就转不了 —— "
				 "⭐ 代价必须是**同阶者**，而同阶者本来就稀缺"),
			XWSequence::SwitchPathway(Mover, Victim, World));
	}

	// --- ⭐⭐ 同阶 + 目标途径 → 转过去，代价是那个人死了 ---
	{
		World.GetEntities().FindPerson(Victim)->Rank = ESequenceRank::LowExtraordinary;

		const float AuditBefore = XWSeqTest::Audit(World);
		const int32 PeopleBefore = World.GetEntities().GetPersonCount();

		TestTrue(TEXT("★★ 献祭一个同阶的 B 途径者 → 转过去"),
			XWSequence::SwitchPathway(Mover, Victim, World));

		AddInfo(FString::Printf(TEXT("    %s → %s（献祭了一个同阶者）"),
			*PathA.ToString(), *PathB.ToString()));

		TestTrue(TEXT("★★ 途径真的变了"), World.GetPathwayOf(Mover) == PathB);

		// ⚠️⚠️ 那个人**真的死了** —— ⭐ 转途径是一次对别人的攻击
		TestEqual(TEXT("★★ 被献祭的人真的没了"),
			World.GetEntities().GetPersonCount(), PeopleBefore - 1);
		TestTrue(TEXT("★ 旧句柄失效了"),
			World.GetEntities().FindPerson(Victim) == nullptr);

		// ⚠️ 献祭要走与死亡相同的路径把理性还给犹格 —— 否则守恒当场破
		TestTrue(TEXT("★★ 献祭全程理性守恒"),
			XWSeqTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());
		TestTrue(TEXT("★ 没把误差做大"),
			XWSeqTest::Audit(World) <= AuditBefore + 0.001f);

		// --- ⭐ 旧途径的技能**保留**（用户定：乙）---
		{
			const FPerson* Person = World.GetEntities().FindPerson(Mover);
			TestEqual(
				TEXT("★★ 旧途径的技能 id **还在身上** —— "
					 "⭐ 技能是学过的东西，忘不掉（用户定：乙）"),
				Person->Skills.Num(), 3);

			// ⚠️ 但按**新途径**去查，就查不到那三个了 ——
			//    ⭐ 这是"保留"的准确含义：它们还在，只是不属于这条路。
			TArray<FPathwaySkill> After;
			XWPathway::GetKnownSkills(Mover, World, After);
			TestEqual(
				TEXT("★★ 而按新途径查不到它们 —— "
					 "⭐ 「保留」是留在身上，不是变成新途径的技能"),
				After.Num(), 0);
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐⭐ 神话生物形态：同时烧响动与他自己的理性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMythicFormTest,
	"XW.Sequence.MythicForm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMythicFormTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSeqTest::Build(World);

	const FGodHandle GodHandle = XWSeqTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FPersonHandle Who = World.GetEntities().FindCivilization(
		World.GetGods().Find(GodHandle)->BelieverCivilization)->People[0];

	// --- ⚠️ 只有天使之王有神话形态 ---
	TestFalse(TEXT("★ 凡人展不开神话形态"),
		XWSequence::SetMythicForm(Who, true, World));

	World.GetEntities().FindPerson(Who)->Rank = ESequenceRank::AngelKing;
	TestTrue(TEXT("★ 天使之王可以展开"), XWSequence::SetMythicForm(Who, true, World));

	// --- ⭐⭐ 展开着：同时烧响动与他自己的理性 ---
	{
		FPerson* Person = World.GetEntities().FindPerson(Who);
		// ⚠️⚠️ 用 `+=` 不是 `=` —— ⭐ 覆写会把他原有的理性**凭空抹掉**，
		//    而那笔理性没回池子，守恒当场就破。这个坑今天已经踩过一次了。
		Person->ReasonCapacity = Person->GetTotalReasonHeld() + 110.0f;
		Person->CurrentReason += World.GetReasonPool().Withdraw(100.0f);

		const float ReasonBefore = Person->CurrentReason;
		const float PoolBefore = World.GetReasonPool().GetAvailable();
		const float AuditBefore = XWSeqTest::Audit(World);

		const float Clamor = XWSequence::TickMythicForms(World);

		Person = World.GetEntities().FindPerson(Who);
		const float Burn = World.SequenceParams.MythicFormReasonPerTurn;

		AddInfo(FString::Printf(
			TEXT("    展开一回合：响动 +%.1f｜他的理性 %.1f → %.1f"),
			Clamor, ReasonBefore, Person->CurrentReason));

		TestEqual(TEXT("★★ 往响动里灌了一笔"),
			Clamor, World.SequenceParams.MythicFormClamorPerTurn, 0.001f);
		TestEqual(TEXT("★★ 烧掉了他自己的理性"),
			Person->CurrentReason, ReasonBefore - Burn, 0.001f);

		// ⚠️⚠️ 烧掉的理性**回犹格的池子** —— ⭐ 理性守恒没有例外
		TestEqual(
			TEXT("★★ 烧掉的理性**回到了犹格的池子**，不是凭空消失"),
			World.GetReasonPool().GetAvailable(), PoolBefore + Burn, 0.001f);
		TestTrue(TEXT("★★ 全程守恒"),
			XWSeqTest::Audit(World) < World.GetReasonPool().GetConservationTolerance());
		TestTrue(TEXT("★ 没把误差做大"),
			XWSeqTest::Audit(World) <= AuditBefore + 0.001f);
	}

	// --- ⚠️ 理性烧光 → **自动收起** ---
	{
		FPerson* Person = World.GetEntities().FindPerson(Who);
		World.GetReasonPool().Deposit(Person->CurrentReason);
		Person->CurrentReason = 0.0f;

		XWSequence::TickMythicForms(World);

		TestFalse(
			TEXT("★★ 理性烧光就撑不住了，**自动收起形态** —— "
				 "⚠️ 不收的话它会一直白吃响动，而那看起来像「响动无缘无故涨」"),
			World.GetEntities().FindPerson(Who)->bMythicFormActive);
	}

	// --- ⭐⭐ 它填上了 M6.4 那个正读 0 的「动用神力」来源 ---
	{
		World.GetEntities().FindPerson(Who)->ReasonCapacity = 200.0f;
		World.GetEntities().FindPerson(Who)->CurrentReason +=
			World.GetReasonPool().Withdraw(100.0f);
		XWSequence::SetMythicForm(Who, true, World);

		XWClamor::TickClamor(World);

		AddInfo(FString::Printf(TEXT("    响动里「动用神力」那一项：%.1f"),
			World.Clamor.BySource[(int32)EClamorSource::GodPower]));

		TestTrue(TEXT("★★ 「动用神力」那一项**不再读 0**（M6.4 留的口）"),
			World.Clamor.BySource[(int32)EClamorSource::GodPower] > 0.0f);
		TestTrue(TEXT("★★ 「天使之王」那一项也不再读 0"),
			World.Clamor.BySource[(int32)EClamorSource::AngelKings] > 0.0f);
	}

	return true;
}

// ---------------------------------------------------------------------------
// 6. ⭐⭐ 飞行：天使无视地形消耗、能跨水域（M6.5，用户定：丙）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAngelFlightTest,
	"XW.Sequence.Flight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAngelFlightTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWSeqTest::Build(World);

	const FGodHandle GodHandle = XWSeqTest::FirstOwnedGod(World);
	if (!TestTrue(TEXT("先得有一位有信徒的神"), GodHandle.IsSet())) { return false; }

	const FPersonHandle Who = World.GetEntities().FindCivilization(
		World.GetGods().Find(GodHandle)->BelieverCivilization)->People[0];

	// --- ⚠️ 凡人不会飞 ---
	{
		const FMovementCostParams Mortal = World.GetMovementParamsFor(Who);
		TestFalse(TEXT("★ 凡人不会飞"), Mortal.bFlying);
	}

	// --- ⭐⭐ 天使会飞 —— ⚠️ 这是"翅膀"落到机制上的地方 ---
	{
		World.GetEntities().FindPerson(Who)->Rank = ESequenceRank::Angel;
		const FMovementCostParams Angel = World.GetMovementParamsFor(Who);

		TestTrue(TEXT("★★ 天使长出翅膀就会飞"), Angel.bFlying);

		// ⭐ 天使之王（六翼）当然也会
		World.GetEntities().FindPerson(Who)->Rank = ESequenceRank::AngelKing;
		TestTrue(TEXT("★ 天使之王（六翼）也会飞"),
			World.GetMovementParamsFor(Who).bFlying);

		// ⚠️ 圣徒还不会 —— ⭐ 翅膀是**天使**那一跃才长出来的
		World.GetEntities().FindPerson(Who)->Rank = ESequenceRank::Saint;
		TestFalse(
			TEXT("★★ 圣徒还不会飞 —— ⭐ 翅膀是**天使**那一跃才长出来的"),
			World.GetMovementParamsFor(Who).bFlying);
	}

	// --- ⭐ 飞行真的改变了通行规则 ---
	{
		FMovementCostParams Ground = World.MovementParams;
		FMovementCostParams Sky = World.MovementParams;
		Sky.bFlying = true;

		// 找一格水、一格山、一格森林
		const FWorldMap& Map = World.GetMap();
		const int32 Count = World.GetGrid().GetTileCount();

		int32 Water = INDEX_NONE, Mountain = INDEX_NONE, Forest = INDEX_NONE;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FTile& Tile = Map.GetTile(Index);
			if (Water == INDEX_NONE && Tile.IsWater()) { Water = Index; }
			if (Mountain == INDEX_NONE
				&& Tile.Elevation == EElevationType::Mountains) { Mountain = Index; }
			if (Forest == INDEX_NONE && !Tile.IsWater()
				&& Tile.Feature == EFeatureType::Forest) { Forest = Index; }
		}

		if (TestTrue(TEXT("地图上得有水"), Water != INDEX_NONE))
		{
			TestFalse(TEXT("★ 走地上过不了水"),
				XWMovement::IsPassable(Map.GetTile(Water), Ground));
			TestTrue(TEXT("★★ 飞起来就能跨水域（用户定：丙）"),
				XWMovement::IsPassable(Map.GetTile(Water), Sky));
		}

		if (TestTrue(TEXT("地图上得有山"), Mountain != INDEX_NONE))
		{
			TestFalse(TEXT("★ 走地上过不了山"),
				XWMovement::IsPassable(Map.GetTile(Mountain), Ground));

			// ⚠️⚠️ **这一条是我推的，不是用户明说的** ——
			//    ⭐ 用户说的是"无视地形消耗 + 能跨水域"；
			//       而山脉与水域一样是**不可通行**，
			//    ⚠️ 一个能飞过海却飞不过山的天使很怪，所以按同一条逻辑放开了。
			TestTrue(
				TEXT("★★ 飞起来也能过山 —— ⚠️ 这一条是推的，不是用户明说的"),
				XWMovement::IsPassable(Map.GetTile(Mountain), Sky));
		}

		if (TestTrue(TEXT("地图上得有森林"), Forest != INDEX_NONE))
		{
			const float GroundCost = XWMovement::GetEnterCost(Map.GetTile(Forest), Ground);
			const float SkyCost = XWMovement::GetEnterCost(Map.GetTile(Forest), Sky);

			AddInfo(FString::Printf(TEXT("    森林：走 %.1f｜飞 %.1f（平地 %.1f）"),
				GroundCost, SkyCost, Ground.FlatCost));

			TestTrue(TEXT("★ 走森林比走平地贵"), GroundCost > Ground.FlatCost);
			TestEqual(TEXT("★★ 飞行**无视地形消耗** —— 一律按平地算"),
				SkyCost, Sky.FlatCost, 0.001f);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
