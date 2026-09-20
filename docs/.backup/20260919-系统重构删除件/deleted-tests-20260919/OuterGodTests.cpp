// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Clamor.h"
#include "World/OuterGods.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 外神逼近与降临（M6.6）
 * ============================================================================
 *
 * ⭐⭐ 这一步之前，**「地图之外」是空的** —— 八位起始神加犹格全在场上，
 *    「外神从星空逼近」这条设计没有任何东西可以逼近。
 *
 * 【⭐⭐ 这几条测试真正在守什么】
 *
 *   1. ⭐⭐ **`Presence` 与 `State` 正交**。
 *      ⚠️ 一旦有人把「星辰」塞进 `EGodState`，
 *         「在哪儿」和「清醒到什么程度」就再也分不开了。
 *
 *   2. ⭐⭐ **星辰态的响动真的更低** ——
 *      ⚠️ 这一折**就是交涉的全部动机**。它要是等于 1，
 *         「把神请到天上去」就变成一句没有后果的设定。
 *
 *   3. ⭐⭐ **犹格之力是一本总账，整局九次**（用户定）。
 *      ⚠️ 按用途各记一本，这条设计会悄悄失效。
 *
 *   4. ⭐⭐ **驱逐之后它会回来**（用户定）。
 *      ⚠️ 这不是驱逐失败，⭐ 这是前期"你只能想办法谈"的由来。
 * ============================================================================
 */

namespace XWOuterTest
{
	/**
	 * ⭐ 测试用的直开局。
	 *
	 * ⚠️ **默认把屏障撤掉** —— ⭐ 屏障立着的时候，到达的外神一律
	 *    被挡在天上、不走交涉，那几条测交涉的用例就测不到东西了。
	 *    ⭐ 屏障本身由 `XW.OuterGod.Barrier` 单独测。
	 */
	static void Build(FXWWorld& World, int32 Seed = 20260905,
		bool bKeepBarrier = false)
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

		if (!bKeepBarrier)
		{
			World.YogBarrier.bActive = false;
		}
	}

	/** ⭐ 随便找一位场外的神 */
	static FGodHandle FindOffstage(const FXWWorld& World)
	{
		FGodHandle Result;
		World.GetGods().ForEachGod(
			[&Result](FGodHandle Handle, const FGod& God)
			{
				if (!Result.IsSet() && God.Presence == EGodPresence::Beyond)
				{
					Result = Handle;
				}
			});
		return Result;
	}

	/** ⭐ 把一位场外的神**搬到门口** —— ⚠️ 免得测试要空转几百回合 */
	static void PutAtDoorstep(FXWWorld& World, FGodHandle Handle)
	{
		FGod* God = World.GetGods().Find(Handle);
		if (!God) { return; }

		const float Target = World.OuterGodParams.ArrivalDistance * 0.5f;
		const float Current = God->GetPantheonDistance();

		God->PantheonPosition = (Current > KINDA_SMALL_NUMBER)
			? God->PantheonPosition * (Target / Current)
			: FVector(Target, 0.0f, 0.0f);
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐⭐ 场外真的有一批外神
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOuterGodOffstageTest,
	"XW.OuterGod.Offstage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOuterGodOffstageTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWOuterTest::Build(World);

	int32 Beyond = 0;
	int32 Star = 0;
	int32 Walking = 0;

	World.GetGods().ForEachGod(
		[&](FGodHandle, const FGod& God)
		{
			switch (God.Presence)
			{
			case EGodPresence::Beyond:  ++Beyond;  break;
			case EGodPresence::Star:    ++Star;    break;
			default:                    ++Walking; break;
			}

			// ⚠️⚠️ **场外的神不可能有信徒** —— ⭐ 它还没到。
			if (God.Presence == EGodPresence::Beyond)
			{
				TestFalse(
					FString::Printf(
						TEXT("★★ %s 还在场外，**不该**有信徒文明 —— "
							 "「放一个外神进来 = +1 个席位」里的"
							 "「放进来」是有分量的"), *God.Name),
					God.BelieverCivilization.IsSet());

				// ⭐ 它得真的**在远处** —— ⚠️ 就在门口的话，开局第一回合就降临了
				TestTrue(
					FString::Printf(TEXT("★ %s 应当离原点很远（现在 %.1f）"),
						*God.Name, God.GetPantheonDistance()),
					God.GetPantheonDistance() > World.OuterGodParams.ArrivalDistance);
			}
		});

	AddInfo(FString::Printf(TEXT("    神：场外 %d，寄居天空 %d，行走于大地 %d"),
		Beyond, Star, Walking));

	TestTrue(TEXT("★⭐⭐ 场外应当真的有一批外神 —— "
		"⚠️ M6.6 之前「地图之外」是空的"), Beyond > 0);

	// ⭐ 直开局（测试用）：⚠️ 只把与文明数相等的那几位拉到天上，
	//    ⭐ 剩下的全在场外 —— **不再有开局就无主地挂在天上的神**。
	//    ⚠️ 加上犹格，所以是 文明数 + 1。
	const int32 CivCount = World.GetEntities().GetCivilizationCount();
	TestEqual(TEXT("★⭐ 场上的神 = 文明数 + 犹格 —— "
		"⚠️ 开局不该有无主之神挂在天上"), Star, CivCount + 1);

	// --- ⭐ 内容：每位神的名字与意象都得有 ---
	{
		const TArray<FPathwayDef>& All = XWPantheonContent::GetPathways();

		int32 Authored = 0;
		int32 Stubs = 0;

		for (const FPathwayDef& Def : All)
		{
			(Def.bContentStub ? Stubs : Authored) += 1;

			// ⭐ 无论配没配全，**意象与神名都得有** ——
			//    ⚠️ 一位没名字的神在面板上就是一行空白。
			TestFalse(FString::Printf(TEXT("★ 「%s」要有神名"),
				*Def.DisplayName), Def.GodName.IsEmpty());
			TestFalse(FString::Printf(TEXT("★ 「%s」要有意象"),
				*Def.DisplayName), Def.Flavor.IsEmpty());

			// ⭐⭐ 特质名**全都要有**（连占位的也要）——
			//    ⚠️ 缺了它，这位神一旦降临并被信奉，
			//       它的天使之王会顶着「⏳未命名特质」上场。
			const FString Trait = GetTraitNameFor(Def.Id, 0);
			TestFalse(
				FString::Printf(TEXT("★★ 「%s」的特质名不能是未命名占位（现在是「%s」）"),
					*Def.DisplayName, *Trait),
				Trait.Contains(TEXT("未命名")));
		}

		AddInfo(FString::Printf(TEXT("    神谱内容：配全 %d 位，⏳ 占位 %d 位"),
			Authored, Stubs));

		TestTrue(TEXT("★ 配全的应当不少于 10 位（原八位 + 2–3 位新的）"),
			Authored >= 10);
		TestTrue(TEXT("★ 其余的是⏳极简占位"), Stubs > 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 逼近：复用星图距离，响动越高越快
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOuterGodApproachTest,
	"XW.OuterGod.Approach",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOuterGodApproachTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 安静的世界 ---
	FXWWorld Quiet;
	XWOuterTest::Build(Quiet);

	// --- ⚠️ 吵闹的世界（同种子、同一位神）---
	FXWWorld Loud;
	XWOuterTest::Build(Loud);

	const FGodHandle QuietGod = XWOuterTest::FindOffstage(Quiet);
	const FGodHandle LoudGod = XWOuterTest::FindOffstage(Loud);

	if (!TestTrue(TEXT("得有一位场外的神"), QuietGod.IsSet() && LoudGod.IsSet()))
	{
		return false;
	}

	// ⚠️ 两边起点必须一样 —— ⭐ 同种子同一张星图，这里只是把它钉死
	const float Start = Quiet.GetGods().Find(QuietGod)->GetPantheonDistance();
	TestEqual(TEXT("★ 同种子 → 同一张星图 → 同一个起点"),
		Loud.GetGods().Find(LoudGod)->GetPantheonDistance(), Start, 0.01f);

	// ⭐ 把吵闹的那个世界的水位抬起来
	Loud.Clamor.Level.Value = Loud.ClamorParams.Threshold * 2.0f;
	Loud.Clamor.PeakLevel = Loud.Clamor.Level.Value;

	XWOuterGods::TickApproach(Quiet);
	XWOuterGods::TickApproach(Loud);

	const float QuietAfter = Quiet.GetGods().Find(QuietGod)->GetPantheonDistance();
	const float LoudAfter = Loud.GetGods().Find(LoudGod)->GetPantheonDistance();

	AddInfo(FString::Printf(
		TEXT("    起点 %.2f → 安静的世界 %.2f（走了 %.2f），⚠️ 吵闹的世界 %.2f（走了 %.2f）"),
		Start, QuietAfter, Start - QuietAfter, LoudAfter, Start - LoudAfter));

	TestTrue(TEXT("★ 场外的神应当在**朝原点走**"), QuietAfter < Start);

	// ⭐⭐ 「世界越吵，外神来得越快」—— ⚠️ 这是一条乘法，不是一句设定
	TestTrue(TEXT("★★ 响动越高，逼近越快 —— ⚠️ 没有这一条，"
		"「吵醒了什么东西」就只是文案"), LoudAfter < QuietAfter);

	// --- ⭐ 到达 → 降临 ---
	{
		FXWWorld World;
		XWOuterTest::Build(World);

		const FGodHandle Handle = XWOuterTest::FindOffstage(World);
		XWOuterTest::PutAtDoorstep(World, Handle);

		const int32 Arrived = XWOuterGods::TickApproach(World);
		TestEqual(TEXT("★ 走到门口的那一回合应当降临"), Arrived, 1);

		const FGod* God = World.GetGods().Find(Handle);
		TestTrue(TEXT("★★ 降临之后它**不再在场外**"),
			God && God->Presence != EGodPresence::Beyond);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 交涉：判定器可替换，两条分支都要成立
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOuterGodNegotiateTest,
	"XW.OuterGod.Negotiate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOuterGodNegotiateTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 谈成 → 挂在天空 ---
	{
		FXWWorld World;
		XWOuterTest::Build(World);

		const FGodHandle Handle = XWOuterTest::FindOffstage(World);

		XWOuterGods::SetNegotiationJudge(
			[](FGodHandle, FXWWorld&)
			{
				FNegotiationOutcome Out;
				Out.bAccepted = true;
				Out.Chance = 1.0f;
				Out.Note = TEXT("测试用：必成");
				return Out;
			});

		const FNegotiationOutcome Outcome = XWOuterGods::Arrive(Handle, World);
		TestTrue(TEXT("★ 装上的判定器应当被用上"), Outcome.bAccepted);

		const FGod* God = World.GetGods().Find(Handle);
		TestEqual(TEXT("★★ 谈成 → 以**星辰**的方式寄居天空"),
			God->Presence, EGodPresence::Star);
		TestFalse(TEXT("★ 谈成的神**没有**落地的化身"), God->Avatar.IsSet());
		TestFalse(TEXT("★ 它不是「拒绝交涉」的那一类"), God->bDefiant);

		XWOuterGods::SetNegotiationJudge(nullptr);
	}

	// --- ⚠️ 谈崩 → 落地，⭐ 而且**真的有实体**（用户定：是个 FPerson）---
	{
		FXWWorld World;
		XWOuterTest::Build(World);

		const FGodHandle Handle = XWOuterTest::FindOffstage(World);

		XWOuterGods::SetNegotiationJudge(
			[](FGodHandle, FXWWorld&)
			{
				FNegotiationOutcome Out;
				Out.bAccepted = false;
				Out.Note = TEXT("测试用：必崩");
				return Out;
			});

		XWOuterGods::Arrive(Handle, World);

		const FGod* God = World.GetGods().Find(Handle);
		TestEqual(TEXT("★★ 谈崩 → 落地，行走于大地"),
			God->Presence, EGodPresence::Walking);
		TestTrue(TEXT("★ 它被记成「拒绝过交涉」—— "
			"⚠️ 驱逐之后回来的是同一位神"), God->bDefiant);

		if (TestTrue(TEXT("★★ 降临的外神**有实体**（用户定：是个 FPerson）"),
			God->Avatar.IsSet()))
		{
			const FPerson* Avatar = World.GetEntities().FindPerson(God->Avatar);
			if (TestNotNull(TEXT("★ 化身实体要找得到"), Avatar))
			{
				TestEqual(TEXT("★ 化身站在地图上"),
					Avatar->State, EPersonState::OnMap);
				TestTrue(TEXT("★ 化身有落脚点"), Avatar->TileIndex != INDEX_NONE);

				// ⭐⭐ 它**不属于任何文明** —— ⚠️ 这是 M6.6 新开的一种人。
				//    ⏳ M7 的蛮族、被驱逐者、无主之城的守军都会走这条路。
				TestFalse(TEXT("★★ 谈崩的外神**不属于任何文明** —— "
					"它谁的信徒也没有"), Avatar->Civilization.IsSet());
			}
		}

		XWOuterGods::SetNegotiationJudge(nullptr);
	}

	// --- ⏳ 占位判定：算得出一个**看得见**的成功率 ---
	{
		FXWWorld World;
		XWOuterTest::Build(World);

		const FGodHandle Handle = XWOuterTest::FindOffstage(World);
		const FNegotiationOutcome Outcome = XWOuterGods::Negotiate(Handle, World);

		AddInfo(FString::Printf(TEXT("    %s"), *Outcome.Note));

		// ⭐ 谁也不该是必成或必败
		TestTrue(TEXT("★★ 成功率夹在 (0,1) 之间 —— ⚠️ 必成或必败的谈判不是谈判"),
			Outcome.Chance > 0.0f && Outcome.Chance < 1.0f);
		TestFalse(TEXT("★ 判定要说得出**为什么** —— "
			"⚠️ 只给一个 bool 的话调参的人无从下手"), Outcome.Note.IsEmpty());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐⭐ 星辰态的响动**真的更低** —— ⚠️ 这一折就是交涉的全部动机
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOuterGodClamorTest,
	"XW.OuterGod.Clamor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOuterGodClamorTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWOuterTest::Build(World);

	const FGodHandle Handle = XWOuterTest::FindOffstage(World);
	if (!TestTrue(TEXT("得有一位场外的神"), Handle.IsSet())) { return false; }

	const int32 Index = (int32)EClamorSource::Pantheon;

	// --- ⚠️ 还在场外：⭐ 它一点都不吵 ---
	XWClamor::TickClamor(World);
	const float Before = World.Clamor.BySource[Index];

	// --- ⭐ 谈成，挂在天上 ---
	XWOuterGods::SetNegotiationJudge(
		[](FGodHandle, FXWWorld&)
		{
			FNegotiationOutcome Out;
			Out.bAccepted = true;
			return Out;
		});
	XWOuterGods::Arrive(Handle, World);
	XWOuterGods::SetNegotiationJudge(nullptr);

	XWClamor::TickClamor(World);
	const float AsStar = World.Clamor.BySource[Index];

	// --- ⚠️ 把它推到地上（⭐ 直接改状态，这里测的是响动不是流程）---
	{
		FGod* God = World.GetGods().Find(Handle);
		God->Presence = EGodPresence::Walking;
		God->bDefiant = true;
	}

	XWClamor::TickClamor(World);
	const float AsDefiant = World.Clamor.BySource[Index];

	AddInfo(FString::Printf(
		TEXT("    「神的存在」这一项：场外 %.2f → 寄居天空 %.2f → ⚠️ 落地拒谈 %.2f"),
		Before, AsStar, AsDefiant));

	TestTrue(TEXT("★★ 场外的神不算响动，⭐ 到了天上才开始算"), AsStar > Before);

	// ⭐⭐ 这一条是整个交涉机制的支点
	TestTrue(TEXT("★★⭐ 落地拒谈**比寄居天空吵得多** —— "
		"⚠️ 这一折就是「犹格为什么要跟它谈」的全部理由"), AsDefiant > AsStar);

	return true;
}


// ---------------------------------------------------------------------------
// 5. ⭐⭐ 犹格之力：整局九次，⚠️ 而且驱逐之后**它会回来**
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOuterGodYogPowerTest,
	"XW.OuterGod.YogPower",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOuterGodYogPowerTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWOuterTest::Build(World);

	TestEqual(TEXT("★⭐ 犹格之力整局**九次**（2026-09-05 用户定）"),
		World.YogPower.MaxUses, 9);
	TestEqual(TEXT("★ 开局一次都没用过"), World.YogPower.Used, 0);

	// --- ⭐ 让一位外神谈崩落地 ---
	const FGodHandle Handle = XWOuterTest::FindOffstage(World);

	XWOuterGods::SetNegotiationJudge(
		[](FGodHandle, FXWWorld&)
		{
			FNegotiationOutcome Out;
			Out.bAccepted = false;
			return Out;
		});
	XWOuterGods::Arrive(Handle, World);
	XWOuterGods::SetNegotiationJudge(nullptr);

	// --- ⚠️ 天使之王一位都没有：⭐ **消灭与拦截都不可用** ---
	{
		TestEqual(TEXT("★ 场上还没有天使之王"),
			XWOuterGods::CountAngelKings(World), 0);

		TestTrue(TEXT("★⭐ 驱逐**一开始就有** —— "
			"用户定：前期只有一位不完整的天使之王，而它能做的只有驱逐"),
			XWOuterGods::IsUnlocked(EExpulsion::Banish, World));

		TestFalse(TEXT("★★ 天使之王 0 位时**消灭不了** —— "
			"⚠️ 前期放进来的外神几乎赶不走，你只能想办法谈"),
			XWOuterGods::IsUnlocked(EExpulsion::Kill, World));
		TestFalse(TEXT("★★ 天使之王 0 位时**拦截不了**"),
			XWOuterGods::IsUnlocked(EExpulsion::Intercept, World));

		TestEqual(TEXT("★ 消灭要报「实力不够」，⚠️ 不是含糊地失败"),
			XWOuterGods::Expel(Handle, EExpulsion::Kill, World),
			EExpulsionResult::NotUnlocked);
	}

	// --- ⭐⭐ 驱逐：花掉一次、造响动、⚠️ 推回场外 ---
	{
		const float ClamorBefore = World.Clamor.GetLevel();

		TestEqual(TEXT("★ 驱逐应当成功"),
			XWOuterGods::Expel(Handle, EExpulsion::Banish, World),
			EExpulsionResult::Done);

		TestEqual(TEXT("★⭐ 花掉一次犹格之力"), World.YogPower.Used, 1);
		TestEqual(TEXT("★ 还剩八次"), World.YogPower.Remaining(), 8);

		const FGod* God = World.GetGods().Find(Handle);
		TestEqual(TEXT("★★ 被驱逐 → 回到**场外**"),
			God->Presence, EGodPresence::Beyond);
		TestFalse(TEXT("★ 化身从地图上消失了"), God->Avatar.IsSet());
		TestEqual(TEXT("★ 被驱逐次数记下来了"), God->BanishCount, 1);

		TestTrue(TEXT("★★ 动用神力是要付账的 —— ⭐ 驱逐会推高响动"),
			World.Clamor.GetLevel() > ClamorBefore);

		// ⭐⭐⭐ **它会回来**（2026-09-05 用户定）——
		//    ⚠️ 这不是驱逐失败，⭐ 这正是这个机制的形状。
		TestTrue(TEXT("★★⭐ 被驱逐的神只是**被推远了** —— 它还活着，还在逼近"),
			God->IsAlive()
			&& God->GetPantheonDistance() > World.OuterGodParams.ArrivalDistance);

		XWOuterTest::PutAtDoorstep(World, Handle);
		TestEqual(TEXT("★★⭐ 它**回来了** —— "
			"⚠️ 前期你赶得走它一次，但赶不掉它"),
			XWOuterGods::TickApproach(World), 1);
	}

	// --- ⚠️ 九次用完 ---
	{
		World.YogPower.Used = World.YogPower.MaxUses;

		// ⚠️ 先让它落地，否则会先撞上 WrongPresence
		FGod* God = World.GetGods().Find(Handle);
		God->Presence = EGodPresence::Walking;

		TestEqual(TEXT("★★ 九次用完之后驱逐不了了 —— "
			"⚠️ 这是**一本总账**，不是「驱逐次数」：以后别的用途也从这里扣"),
			XWOuterGods::Expel(Handle, EExpulsion::Banish, World),
			EExpulsionResult::NoYogPower);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 6. ⭐⭐ 犹格的屏障：挡在天上、不谈判，⚠️ 由**首位古神**触发撤去
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWOuterGodBarrierTest,
	"XW.OuterGod.Barrier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWOuterGodBarrierTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 屏障立着：到达的外神一律挂天上，**不走交涉** ---
	{
		FXWWorld World;
		XWOuterTest::Build(World, 20260905, /*bKeepBarrier*/ true);

		TestTrue(TEXT("★ 开局屏障是立着的 —— ⭐ 新手保护期"),
			XWOuterGods::IsBarrierUp(World));

		// ⚠️ 装一个**必崩**的判定器：⭐ 屏障要是真的绕过了交涉，
		//    它就一次也不会被调到。
		bool bJudgeCalled = false;
		XWOuterGods::SetNegotiationJudge(
			[&bJudgeCalled](FGodHandle, FXWWorld&)
			{
				bJudgeCalled = true;
				FNegotiationOutcome Out;
				Out.bAccepted = false;
				return Out;
			});

		const FGodHandle Handle = XWOuterTest::FindOffstage(World);
		const FNegotiationOutcome Outcome = XWOuterGods::Arrive(Handle, World);

		XWOuterGods::SetNegotiationJudge(nullptr);

		AddInfo(FString::Printf(TEXT("    %s"), *Outcome.Note));

		TestFalse(TEXT("★★⭐ 屏障立着时**根本不谈** —— "
			"⚠️ 判定器一次都不该被调到"), bJudgeCalled);

		const FGod* God = World.GetGods().Find(Handle);
		TestEqual(TEXT("★★ 到达的外神被**阻拦在天空**"),
			God->Presence, EGodPresence::Star);
		TestFalse(TEXT("★ 它没落地，也就没有化身"), God->Avatar.IsSet());
		TestFalse(TEXT("★ 它不算「拒绝过交涉」—— ⚠️ 压根没谈"), God->bDefiant);
	}

	// --- ⭐⭐ 首位古神诞生 → 犹格**撤去**屏障 ---
	{
		FXWWorld World;
		XWOuterTest::Build(World, 20260905, /*bKeepBarrier*/ true);

		// ⚠️ 兜底时代推到最远，⭐ 这样测的就只是「古神」那一条
		World.YogBarrier.FallbackEra = EEra::Future;

		TestFalse(TEXT("★ 还没有古神时，屏障不撤"),
			XWOuterGods::TickBarrier(World));
		TestTrue(TEXT("★ 它还立着"), XWOuterGods::IsBarrierUp(World));

		// ⭐ 随便让一位在场的神变成古神
		{
			FGodHandle Target;
			World.GetGods().ForEachGod(
				[&Target](FGodHandle Handle, const FGod& God)
				{
					if (!Target.IsSet() && !God.bIsPlayerGod
						&& God.Presence != EGodPresence::Beyond)
					{
						Target = Handle;
					}
				});

			if (!TestTrue(TEXT("得有一位在场的神"), Target.IsSet())) { return false; }
			World.GetGods().Find(Target)->State = EGodState::Elder;
		}

		TestTrue(TEXT("★★⭐ 首位古神诞生 → 犹格**撤去**屏障 —— "
			"⚠️ 是主动撤去，不是被顶开"), XWOuterGods::TickBarrier(World));
		TestFalse(TEXT("★ 屏障没了"), XWOuterGods::IsBarrierUp(World));
		TestTrue(TEXT("★ 记下了是哪一回合撤的"), World.YogBarrier.bLifted);

		// ⭐ 撤了就不会再立起来
		TestFalse(TEXT("★ 撤过一次之后不会再撤第二次"),
			XWOuterGods::TickBarrier(World));
	}

	// --- ⏳ 兜底：没人成古神，时代到了也得撤 ---
	//
	//   ⚠️⚠️ 没有这一条的话，一局里要是没有任何神被养到古神，
	//      **屏障永不撤、外神永远进不来** —— ⭐ 局面卡死且不报错。
	{
		FXWWorld World;
		XWOuterTest::Build(World, 20260905, /*bKeepBarrier*/ true);

		World.YogBarrier.FallbackEra = EEra::Ancient;   // ⭐ 远古 = 立刻满足

		TestTrue(TEXT("★★ 兜底时代到了，就算没有古神也要撤 —— "
			"⚠️ 否则没人养出古神时局面会卡死，而且不报错"),
			XWOuterGods::TickBarrier(World));
	}

	// --- ⭐ 撤去之后，交涉恢复 ---
	{
		FXWWorld World;
		XWOuterTest::Build(World, 20260905, /*bKeepBarrier*/ true);
		World.YogBarrier.bActive = false;

		bool bJudgeCalled = false;
		XWOuterGods::SetNegotiationJudge(
			[&bJudgeCalled](FGodHandle, FXWWorld&)
			{
				bJudgeCalled = true;
				FNegotiationOutcome Out;
				Out.bAccepted = true;
				return Out;
			});

		XWOuterGods::Arrive(XWOuterTest::FindOffstage(World), World);
		XWOuterGods::SetNegotiationJudge(nullptr);

		TestTrue(TEXT("★★ 屏障撤了之后，交涉**恢复** —— "
			"⭐ 屏障只是让前期不必谈"), bJudgeCalled);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
