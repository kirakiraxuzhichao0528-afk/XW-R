// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTemplate.h"
#include "MapGen/MapGenerator.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "Entity/GodTypes.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⭐⭐ 新测试系统（2026-09-19 用户批准）
 * ============================================================================
 *
 * 【⚠️⚠️ 为什么旧的 225 项会变成负担】
 *
 *   ⭐ 它们断言的是**内容数值**：「草原产 3 食物」「天使之王要 2 位」。
 *   ⚠️ 一重构内容全变，测试就整片变红 ——
 *      ⭐⭐ 而红的原因不是代码错了，是**测试在测一个已经不存在的约定**。
 *      ⚠️ 于是每次改设计都要先花半天把测试改回绿，改测试的过程里
 *         真正的回归就藏进去了。
 *
 * 【⭐ 新系统换个立足点：不测内容，测不变量】
 *
 *   ```
 *   ① 不变量   守恒、边界 —— ⭐ 容量从 2800 改成 5000 也照样成立
 *   ② 确定性   同种子两遍必须一样 —— ⭐ 所有其他测试的地基
 *   ③ 分布     ⚠️ 这一类**确实认数值**，但它认的是**设计参数本身**，
 *              ⭐ 参数改了就改期望值，一行的事
 *   ```
 *
 *   ⚠️ 用户 2026-09-19 砍掉了原方案里的第 ④ 类（黄金快照）：
 *      「那些数据我都不要了，因为也要重构」。
 *
 * 【⚠️ 命名】新系统一律 `XW.Core.*` —— ⭐ 与旧的 `XW.*` 分开，
 *    ⚠️ 旧的那批还没删，且**其中一批现在必然是红的**（它们测的是旧理性模型）。
 * ============================================================================
 */

namespace XWCoreInvariantTest
{
	static void BuildWorld(FXWWorld& World, int32 Seed)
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

	/** ⭐ 一局的关键读数 —— 确定性测试拿它做比对 */
	struct FSnapshot
	{
		int32 People = 0;
		int32 Cities = 0;
		int32 Rogues = 0;
		double TotalCapacity = 0.0;
		double TotalDivinity = 0.0;
		double PoolAvailable = 0.0;

		bool operator==(const FSnapshot& Other) const
		{
			return People == Other.People
				&& Cities == Other.Cities
				&& Rogues == Other.Rogues
				&& FMath::IsNearlyEqual(TotalCapacity, Other.TotalCapacity, 0.001)
				&& FMath::IsNearlyEqual(TotalDivinity, Other.TotalDivinity, 0.001)
				&& FMath::IsNearlyEqual(PoolAvailable, Other.PoolAvailable, 0.001);
		}

		FString ToString() const
		{
			return FString::Printf(
				TEXT("人 %d｜城 %d｜失控 %d｜容量合计 %.3f｜神性合计 %.3f｜池余 %.3f"),
				People, Cities, Rogues, TotalCapacity, TotalDivinity, PoolAvailable);
		}
	};

	static FSnapshot Capture(const FXWWorld& World)
	{
		FSnapshot Snap;
		Snap.Cities = World.GetCities().Num();
		Snap.PoolAvailable = World.GetReasonPool().GetAvailable();

		World.GetEntities().ForEachPerson(
			[&Snap](FPersonHandle, const FPerson& Person)
			{
				++Snap.People;
				if (Person.bRogue) { ++Snap.Rogues; }
				Snap.TotalCapacity += Person.ReasonCapacity;
				Snap.TotalDivinity += Person.GetHeldDivinity();
			});

		return Snap;
	}
}


// ---------------------------------------------------------------------------
// ① 不变量 —— 理性守恒
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 2026-09-19 语义反转后，守恒是**一条式子**：
 *
 * ```
 * 犹格池减少量 = 所有活人的理性容量之和
 * ```
 *
 * ⚠️ 旧模型是"当前持有 + 已绑定"两项相加，⭐ 而「已绑定」那一项漏算过好几次
 *    （它不在个人手里，容易被忘掉）。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreReasonConservationTest,
	"XW.Core.ReasonConservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreReasonConservationTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCoreInvariantTest::BuildWorld(World, 20260919);

	// ⚠️⚠️ **防空转**：一个建失败的世界里一个人都没有，
	//    ⭐ 上面每一条断言都会**轻松通过** —— ⚠️ 那比没有测试更坏。
	{
		const XWCoreInvariantTest::FSnapshot Snap = XWCoreInvariantTest::Capture(World);
		TestTrue(FString::Printf(TEXT("★★ 世界里得真的有人（实测：%s）"),
			*Snap.ToString()), Snap.People > 0);
		TestTrue(TEXT("★★ 活人的理性容量合计应大于 0"), Snap.TotalCapacity > 0.0);
	}

	// ⚠️ 开局就要成立 —— ⭐ 不然后面每一回合的误差都说不清是谁引进来的
	{
		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		TestTrue(FString::Printf(TEXT("★★ 开局理性守恒应成立（误差 %.4f）"), Error),
			Error < 0.01f);
	}

	// ⭐ 跑一段 —— ⚠️ 出生、死亡、承载神性、听神谕都会动这本账
	constexpr int32 Turns = 120;
	for (int32 Turn = 0; Turn < Turns; ++Turn)
	{
		World.AdvanceTurn();
	}

	{
		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		// ⚠️ 阈值放在 0.5：⭐ 上百回合的浮点累加会有零头，
		//    ⚠️⚠️ 但**真正的漏账是几十上百的量级**（历史上那次是 0 → 50），
		//       所以这个阈值抓得住它。
		TestTrue(FString::Printf(
			TEXT("★★ 跑 %d 回合后理性守恒仍应成立（误差 %.4f）"), Turns, Error),
			Error < 0.5f);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ① 不变量 —— 没有人装得比盒子还多
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 新模型的核心边界：**神性装不进盒子就该失控，不该硬塞进去**。
 *
 * ⚠️ 失控者例外 —— ⭐ 他不再是容器，身上那份正在往外泄。
 * ⚠️ 听过神谕的人也可能超载（盒子被削掉一截）—— ⭐ 那是设计，
 *    所以这里**只查没失控、且没被削过的人**做不到就报。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreDivinityWithinCapacityTest,
	"XW.Core.DivinityWithinCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreDivinityWithinCapacityTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWCoreInvariantTest::BuildWorld(World, 20260919);

	for (int32 Turn = 0; Turn < 120; ++Turn)
	{
		World.AdvanceTurn();
	}

	// ⚠️⚠️ **防空转**：一个建失败的世界里一个人都没有，
	//    ⭐ 上面每一条断言都会**轻松通过** —— ⚠️ 那比没有测试更坏。
	{
		const XWCoreInvariantTest::FSnapshot Snap = XWCoreInvariantTest::Capture(World);
		TestTrue(FString::Printf(TEXT("★★ 世界里得真的有人（实测：%s）"),
			*Snap.ToString()), Snap.People > 0);
		TestTrue(TEXT("★★ 活人的理性容量合计应大于 0"), Snap.TotalCapacity > 0.0);
	}


	int32 Violations = 0;
	FString FirstWho;

	// --- ⭐⭐ 观测层：**防止这条测试变成空转**（2026-09-19 阶段 1 加）---
	//
	//   ⚠️⚠️ 判据这一轮**改严了**（凡人的上限从「容量 2800」变成「阶梯 100」），
	//      ⭐ 而它照样绿 —— ⚠️ 那有两种可能，必须分得清：
	//
	//      ```
	//      真的没人超      ⭐ 好
	//      根本没人持有神性  ⚠️⚠️ **空转** —— 比没有测试更坏
	//      ```
	//
	//   ⭐ 所以把「有多少人身上有神性」「最高载荷率是多少」**打印出来**。
	//   ⚠️ 这是**观测，不是断言** —— 数值怎么调都不会让它变红，
	//      ⭐ 但一旦哪天读数变成「0 人持有神性」，看日志的人**当场就能看见**。
	int32 Holders = 0;
	float MaxHeld = 0.0f;

	World.GetEntities().ForEachPerson(
		[&Violations, &FirstWho, &Holders, &MaxHeld]
		(FPersonHandle, const FPerson& Person)
		{
			if (Person.GetHeldDivinity() > 0.0f)
			{
				++Holders;
				MaxHeld = FMath::Max(MaxHeld, Person.GetHeldDivinity());
			}

			if (Person.bRogue) { return; }   // ⭐ 失控者不再是容器

			// ⚠️⚠️ **2026-09-19 阶段 1 改**：上限不再只是 `ReasonCapacity`，
			//    ⭐ 而是**阶梯与容量取小**（`GetDivinityCeiling()`）——
			//       「不晋升神性也没法再持有」（用户定）。
			//
			//    ⭐⭐ 这一改让这条测试**严格变紧**：
			//       ⚠️ 一个容量 2800 的凡人，旧判据允许他装到 2800，
			//          新判据只允许 100 —— 多出来的那一截该溢出去，不该留在他身上。
			const float Ceiling = Person.GetDivinityCeiling();

			// ⚠️ 留一点浮点余量
			if (Person.GetHeldDivinity() > Ceiling + 0.01f)
			{
				++Violations;
				if (FirstWho.IsEmpty())
				{
					FirstWho = FString::Printf(
						TEXT("%s（%s）神性 %.2f / 上限 %.2f（阶梯 %.0f，容量 %.2f）"),
						*Person.Name, GetSequenceRankName(Person.Rank),
						Person.GetHeldDivinity(), Ceiling,
						GetDivinityCeilingForRank(Person.Rank), Person.ReasonCapacity);
				}
			}
		});

	// ⭐ 观测：⚠️ 读数变成「0 人持有神性」就说明这条测试在空转
	AddInfo(FString::Printf(
		TEXT("〔观测〕120 回合后：%d 人身上有神性，最高持有 %.2f"),
		Holders, MaxHeld));

	TestEqual(FString::Printf(
		TEXT("★★ 没失控的人不该装得比上限还多（%d 人越界，首例：%s）"),
		Violations, FirstWho.IsEmpty() ? TEXT("无") : *FirstWho),
		Violations, 0);

	return true;
}


// ---------------------------------------------------------------------------
// ② 确定性 —— 同种子两遍必须一样
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 这条是**所有其他测试的地基**。
 *
 * ⚠️⚠️ 不确定的话，任何一条红了都说不清是"代码错了"还是"这次运气不同" ——
 *    ⭐ 而那种情况下，测试套件整体失去意义。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreDeterminismTest,
	"XW.Core.Determinism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreDeterminismTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 20260919;
	constexpr int32 Turns = 60;

	auto RunOnce = [&]() -> XWCoreInvariantTest::FSnapshot
	{
		FXWWorld World;
		XWCoreInvariantTest::BuildWorld(World, Seed);
		for (int32 Turn = 0; Turn < Turns; ++Turn)
		{
			World.AdvanceTurn();
		}
		return XWCoreInvariantTest::Capture(World);
	};

	const XWCoreInvariantTest::FSnapshot A = RunOnce();
	const XWCoreInvariantTest::FSnapshot B = RunOnce();

	// ⚠️ 防空转 —— ⭐ 两个空快照也是“一致”的
	TestTrue(FString::Printf(TEXT("★★ 快照不该是空的（%s）"), *A.ToString()),
		A.People > 0 && A.TotalCapacity > 0.0);

	TestTrue(FString::Printf(TEXT("★★ 同种子跑两遍读数必须一致\n  第一遍：%s\n  第二遍：%s"),
		*A.ToString(), *B.ToString()), A == B);

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 理性容量
// ---------------------------------------------------------------------------
/**
 * ⭐ 验的是**设计参数本身**（用户 2026-09-19 给的档位），不是某个魔法数字。
 *
 * ```
 * 300 ~  600   ≈ 84%    ← 用户说的"集中"
 * 600 ~ 1000   ≈ 11%
 * 1000 ~ 2000    4%
 * 2000 ~ 2800    1%
 * ```
 *
 * ⚠️ 容差放得宽（±4 个百分点）：⭐ 这里要抓的是"档位配错了/形状写反了"，
 *    ⚠️ 不是去卡采样噪声。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreReasonCapacityDistributionTest,
	"XW.Core.ReasonCapacityDistribution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreReasonCapacityDistributionTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	{
		FString Why;
		TestTrue(FString::Printf(TEXT("★ 默认模板应通过自检：%s"), *Why),
			Template.Validate(Why));
	}

	constexpr int32 Samples = 40000;
	FRandomStream Stream(20260919);

	int32 Low = 0, Mid = 0, Rare = 0, VeryRare = 0, OutOfRange = 0;

	for (int32 Index = 0; Index < Samples; ++Index)
	{
		const float Value = Template.ReasonCapacity.Roll(Stream);

		if (Value < 300.0f || Value > 2800.0f) { ++OutOfRange; }

		if (Value < 600.0f)        { ++Low; }
		else if (Value < 1000.0f)  { ++Mid; }
		else if (Value < 2000.0f)  { ++Rare; }
		else                       { ++VeryRare; }
	}

	// ⚠️⚠️ 越界一个都不该有 —— ⭐ 这条比比例更硬：
	//    越界说明形状实现错了，而不是参数调得不好
	TestEqual(FString::Printf(TEXT("★★ 理性容量不该越出 [300, 2800]（越界 %d 个）"),
		OutOfRange), OutOfRange, 0);

	auto Pct = [Samples](int32 Count) { return 100.0f * Count / Samples; };

	auto CheckBand = [&](const TCHAR* Label, int32 Count, float Expected, float Tolerance)
	{
		const float Actual = Pct(Count);
		TestTrue(FString::Printf(TEXT("★ %s 应约占 %.0f%%（实测 %.1f%%，容差 ±%.0f）"),
			Label, Expected, Actual, Tolerance),
			FMath::Abs(Actual - Expected) <= Tolerance);
	};

	CheckBand(TEXT("300~600「普通人」"),  Low,      84.0f, 4.0f);
	CheckBand(TEXT("600~1000"),           Mid,      11.0f, 4.0f);
	CheckBand(TEXT("1000~2000「少见」"),  Rare,      4.0f, 1.5f);
	CheckBand(TEXT("2000~2800「极稀有」"), VeryRare,  1.0f, 1.0f);

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 四维成长，以及「初始值 = 基准 × 成长」
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 两件事一起验：
 *   ① 成长的档位比例 —— ⚠️ 用户定「**2 以上 30% 最硬**」
 *   ② 「成长高则初始也高」是**结构保证**的，不是调出来的
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreAttributeGrowthTest,
	"XW.Core.AttributeGrowth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreAttributeGrowthTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	constexpr int32 Samples = 40000;
	FRandomStream Stream(20260919);

	int32 AtLeastTwo = 0, AtLeastThree = 0, OutOfRange = 0;

	for (int32 Index = 0; Index < Samples; ++Index)
	{
		const float G = Template.AttributeGrowth.Roll(Stream);

		if (G < 0.1f || G > 3.5f)  { ++OutOfRange; }
		if (G >= 2.0f)             { ++AtLeastTwo; }
		if (G >= 3.0f)             { ++AtLeastThree; }
	}

	TestEqual(FString::Printf(TEXT("★★ 成长不该越出 [0.1, 3.5]（越界 %d 个）"),
		OutOfRange), OutOfRange, 0);

	const float TwoPct   = 100.0f * AtLeastTwo   / Samples;
	const float ThreePct = 100.0f * AtLeastThree / Samples;

	// ⭐⭐ 用户 2026-09-19：「2 以上 30% 最硬」—— ⚠️ 所以这一条容差收得紧
	TestTrue(FString::Printf(TEXT("★★ 成长 2 以上应占 30%%（实测 %.1f%%）"), TwoPct),
		FMath::Abs(TwoPct - 30.0f) <= 2.0f);

	// ⭐ 「3.0 以上很罕见」
	TestTrue(FString::Printf(TEXT("★ 成长 3 以上应很罕见（约 3%%，实测 %.1f%%）"), ThreePct),
		ThreePct <= 6.0f);

	// --- ⭐⭐ 初始值必须**由成长算出来** ---
	//
	//   ⚠️ 这一条防的是"哪天有人把初始值改成单独滚一次"：
	//      ⭐ 那样就会出现「成长 3.4 但初始只有 2」的人，
	//      ⚠️ 而用户明确要的是**成长高则初始也高**。
	{
		FRandomStream PersonStream(20260919);
		int32 Mismatched = 0;

		for (int32 Index = 0; Index < 500; ++Index)
		{
			const FPerson Person = XWPersonTemplates::Roll(Template, PersonStream);

			for (int32 Axis = 0; Axis < (int32)EAttribute::Num; ++Axis)
			{
				const float Expected = Template.AttributeBase * Person.Attributes.Growth[Axis];
				if (!FMath::IsNearlyEqual(Person.Attributes.Values[Axis], Expected, 0.001f))
				{
					++Mismatched;
				}
			}
		}

		TestEqual(FString::Printf(
			TEXT("★★ 初始四维必须恒等于 基准 × 成长（%d 处不符）"), Mismatched),
			Mismatched, 0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ③ 造人入口 —— 出生时该是白板
// ---------------------------------------------------------------------------
/**
 * ⭐ 用户 2026-09-19：「初始角色都是没身份的」「出场角色都是白板」
 *   「出生必须是凡人」「当前神性初始都是 0」。
 *
 * ⚠️ 这一条测的是**造人唯一入口**有没有守住这些约定 ——
 *    ⭐ 而不是某个具体数值。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreNewbornIsBlankTest,
	"XW.Core.NewbornIsBlank",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreNewbornIsBlankTest::RunTest(const FString& Parameters)
{
	FRandomStream Stream(20260919);

	for (int32 Index = 0; Index < 200; ++Index)
	{
		const FPerson Person = XWPersonTemplates::RollDefault(Stream);

		if (Person.Rank != ESequenceRank::Mortal)
		{
			AddError(TEXT("★★ 出生必须是凡人"));
			break;
		}
		// ⭐⭐ 出生神性 = **10**（2026-09-20 用户定）—— ⚠️ 原来断言的是 0。
		//
		//   ⚠️⚠️ 这一条**不是放宽，是换了一个规则**：
		//      ⭐ 「出生带 10 点」是**确定值**，所以照样卡死，不给区间。
		//   ⭐ 神性 = 兵力 = 血 —— 一个人出生就得有兵，否则一上场就是尸体。
		if (!FMath::IsNearlyEqual(Person.GetHeldDivinity(), 10.0f))
		{
			AddError(FString::Printf(
				TEXT("★★ 出生神性必须是 10（实际 %.2f）"), Person.GetHeldDivinity()));
			break;
		}
		if (Person.PathwayHistory.Num() > 0 || Person.Skills.Num() > 0
			|| Person.PassedTrials.Num() > 0 || Person.PathwayProgress > 0.0f)
		{
			AddError(TEXT("★★ 出场角色必须是白板：不该带履历、技能或试炼"));
			break;
		}
		if (Person.Name.IsEmpty())
		{
			AddError(TEXT("★ 每个人都该有名字"));
			break;
		}
		if (Person.ReasonCapacity <= 0.0f)
		{
			AddError(TEXT("★★ 理性容量不该是 0 —— 那种人一点神性都接不住"));
			break;
		}
		if (!FMath::IsNearlyEqual(Person.MaxMovement, 2.0f))
		{
			AddError(FString::Printf(
				TEXT("★ 凡人的地图移动力应为 2（实测 %.2f）"), Person.MaxMovement));
			break;
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 身体（性别 / 年龄 / 身高 / 体重）
// ---------------------------------------------------------------------------
/**
 * ⭐ 用户 2026-09-19：性别 1:1、开局都是 16 岁、
 *   身高 150~200 集中 165~180、体重同理、性别影响身高体重分布。
 *
 * ⚠️ 这里验的是**设计参数本身**，参数改了就改期望值。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreBodyTest,
	"XW.Core.Body",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreBodyTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	{
		FString Why;
		TestTrue(FString::Printf(TEXT("★ 默认模板应通过自检：%s"), *Why),
			Template.Validate(Why));
	}

	constexpr int32 Samples = 40000;
	FRandomStream Stream(20260919);

	int32 Female = 0, In165to180 = 0, OutOfHeight = 0, OutOfWeight = 0, WrongAge = 0;

	for (int32 Index = 0; Index < Samples; ++Index)
	{
		const FPerson P = XWPersonTemplates::Roll(Template, Stream);

		if (P.Gender == EGender::Female) { ++Female; }
		if (P.Age != 16)                 { ++WrongAge; }

		// ⚠️ 全体人口的范围：男女两套合起来 150~200
		if (P.Height < 150.0f || P.Height > 200.0f) { ++OutOfHeight; }
		if (P.Weight < 40.0f  || P.Weight > 120.0f) { ++OutOfWeight; }

		if (P.Height >= 165.0f && P.Height <= 180.0f) { ++In165to180; }
	}

	// ⭐⭐ 越界一个都不该有 —— ⚠️ 这比比例更硬
	TestEqual(FString::Printf(TEXT("★★ 身高不该越出 [150, 200]（越界 %d 个）"),
		OutOfHeight), OutOfHeight, 0);
	TestEqual(FString::Printf(TEXT("★★ 体重不该越出 [40, 120]（越界 %d 个）"),
		OutOfWeight), OutOfWeight, 0);
	TestEqual(FString::Printf(TEXT("★★ 开局的人都该是 16 岁（%d 个不是）"), WrongAge),
		WrongAge, 0);

	const float FemalePct = 100.0f * Female / Samples;
	TestTrue(FString::Printf(TEXT("★★ 性别应接近 1:1（女性实测 %.1f%%）"), FemalePct),
		FMath::Abs(FemalePct - 50.0f) <= 1.5f);

	// ⭐ “集中在 165~180” —— ⚠️ 容差放宽：要抓的是“分布配反了”，
	//    不是去卡一两个百分点。
	const float CenterPct = 100.0f * In165to180 / Samples;
	TestTrue(FString::Printf(
		TEXT("★ 身高应集中在 165~180（实测 %.1f%%，期望 ≥ 55%%）"), CenterPct),
		CenterPct >= 55.0f);

	// --- ⭐⭐ 性别必须真的影响分布 ---
	//
	//   ⚠️ 防的是“两套分布配成了一样”或“查错下标”——
	//   ⭐ 那样上面每一条都照样绿，而用户要的那条“性别影响分布”惄惄失效。
	{
		FRandomStream S2(20260919);
		double MaleH = 0.0, FemaleH = 0.0;
		int32 M = 0, F = 0;

		for (int32 Index = 0; Index < 20000; ++Index)
		{
			const FPerson P = XWPersonTemplates::Roll(Template, S2);
			if (P.Gender == EGender::Male) { MaleH += P.Height; ++M; }
			else                           { FemaleH += P.Height; ++F; }
		}

		const double AvgM = M ? MaleH / M : 0.0;
		const double AvgF = F ? FemaleH / F : 0.0;

		TestTrue(FString::Printf(
			TEXT("★★ 性别必须真的影响身高分布（男均 %.1f / 女均 %.1f）"),
			AvgM, AvgF), AvgM - AvgF > 5.0);
	}

	return true;
}


// ---------------------------------------------------------------------------
// ③ 分布 —— 百分位必须跟**实际采样**对得上
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 捏人界面要拿百分位显示「高于 99.2% 的人」。
 *
 * ⚠️⚠️ 那个数字是**算**出来的（累积分布函数），而人是**滚**出来的 ——
 *    ⭐ 两条路完全独立。⚠️ 对不上的话，界面上那个百分数就是**假的**，
 *    ⭐⭐ 而假得很像真的 —— 玩家会按它做决定。
 *
 * ⭐ 所以这条测试拿四万个实采样去对公式算出来的值。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCorePercentileTest,
	"XW.Core.Percentile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCorePercentileTest::RunTest(const FString& Parameters)
{
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();

	auto CheckAgainstSamples = [this](const TCHAR* Label, const FRollDistribution& Dist)
	{
		constexpr int32 Samples = 40000;
		FRandomStream Stream(20260919);

		TArray<float> Rolled;
		Rolled.Reserve(Samples);
		for (int32 Index = 0; Index < Samples; ++Index)
		{
			Rolled.Add(Dist.Roll(Stream));
		}
		Rolled.Sort();

		// ⭐ 在几个分位点上比：实采样的第 10% / 25% / 50% / 75% / 90% 个值，
		//    拿去问公式——公式应该回答差不多的百分位。
		for (float Q : { 0.10f, 0.25f, 0.50f, 0.75f, 0.90f, 0.99f })
		{
			const int32 Index = FMath::Clamp(
				(int32)(Q * Samples), 0, Rolled.Num() - 1);
			const float Value = Rolled[Index];
			const float Computed = Dist.GetPercentile(Value);

			// ⚠️ 容差 3 个百分点：⭐ 要抓的是"公式写错了"，不是采样噪声
			TestTrue(FString::Printf(
				TEXT("★★ %s：实采样第 %.0f%% 位的值是 %.2f，"
					 "公式算出百分位 %.1f%%（期望 %.0f%%）"),
				Label, Q * 100.0f, Value, Computed * 100.0f, Q * 100.0f),
				FMath::Abs(Computed - Q) <= 0.03f);
		}
	};

	CheckAgainstSamples(TEXT("理性容量"), Template.ReasonCapacity);
	CheckAgainstSamples(TEXT("四维成长"), Template.AttributeGrowth);
	CheckAgainstSamples(TEXT("男性身高"), Template.Height[(int32)EGender::Male]);

	// --- ⭐ 边界 ---
	{
		const FRollDistribution& D = Template.ReasonCapacity;
		TestTrue(TEXT("★ 低于最小值 → 百分位 0"),
			FMath::IsNearlyZero(D.GetPercentile(D.MinPossible() - 1.0f)));
		TestTrue(TEXT("★ 高于最大值 → 百分位 1"),
			FMath::IsNearlyEqual(D.GetPercentile(D.MaxPossible() + 1.0f), 1.0f, 0.001f));
	}

	// --- ⭐⭐ 用户定的那两个硬数，用百分位再验一遍 ---
	{
		// 「成长 2 以上占 30%」→ 百分位(2.0) 应该是 70%
		const float At2 = Template.AttributeGrowth.GetPercentile(2.0f);
		TestTrue(FString::Printf(
			TEXT("★★ 成长 2.0 的百分位应为 70%%（即「2 以上占 30%%」，实测 %.1f%%）"),
			At2 * 100.0f), FMath::Abs(At2 - 0.70f) <= 0.02f);

		// 「300~600 约占 84%」→ 百分位(600) 应该在 84% 上下
		const float At600 = Template.ReasonCapacity.GetPercentile(600.0f);
		TestTrue(FString::Printf(
			TEXT("★ 理性容量 600 的百分位应约 84%%（实测 %.1f%%）"),
			At600 * 100.0f), FMath::Abs(At600 - 0.84f) <= 0.04f);
	}

	return true;
}

// ---------------------------------------------------------------------------
// ② 确定性 —— ⭐⭐ 演算器：同种子打两遍，**每一下挥击**都要一样
// ---------------------------------------------------------------------------
/**
 * ⭐⭐ 阶段 3 把目标选择从「血最少的」改成了**随机**（率土原规则）——
 * ⚠️⚠️ 那是这一阶段**唯一的真风险点**。
 *
 * ⚠️ 现有的 `XW.Core.Determinism` 比的是**世界快照**
 *    （人 / 城 / 容量 / 神性 / 池余）—— ⭐ 战斗结果若不改变这五个数，
 *    它**抳不出来**。所以这一项直接比逐下挥击。
 *
 * ⭐ 写法：同种子建两个世界 → 同步跑一段 →
 *    从两边按**槽位序**各取同一批人组两队 → 各打一场 → 逐下比。
 *
 * ⚠️ 这是一场**合成的**仗（直接调演算器，不管敌友）——
 *    ⭐ 目的就是把演算器单独拎出来测，不等 AI 去开战。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreBattleDeterminismTest,
	"XW.Core.BattleDeterminism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreBattleDeterminismTest::RunTest(const FString& Parameters)
{
	// ⭐ 按槽位序取前 N 个还站着的人 —— ⚠️ 两个世界必须取到同一批
	auto TakePeople = [](const FXWWorld& World, int32 Count,
		TArray<FPersonHandle>& Out)
	{
		World.GetEntities().ForEachPerson(
			[&Out, Count](FPersonHandle Handle, const FPerson& Person)
			{
				if (Out.Num() >= Count) { return; }
				if (Person.IsStanding()) { Out.Add(Handle); }
			});
	};

	auto RunOne = [&TakePeople](int32 Seed, FBattleResult& OutResult)
	{
		FXWWorld World;
		XWCoreInvariantTest::BuildWorld(World, Seed);
		for (int32 Turn = 0; Turn < 30; ++Turn) { World.AdvanceTurn(); }

		TArray<FPersonHandle> Pool;
		TakePeople(World, 6, Pool);
		if (Pool.Num() < 2) { return 0; }

		const int32 Half = Pool.Num() / 2;
		TArray<FPersonHandle> Side1(Pool.GetData(), Half);
		TArray<FPersonHandle> Side2(Pool.GetData() + Half, Pool.Num() - Half);

		OutResult = XWCombat::ResolveBattleBetween(World, Side1, Side2);
		return Pool.Num();
	};

	FBattleResult First;
	FBattleResult Second;
	const int32 CountA = RunOne(20260919, First);
	const int32 CountB = RunOne(20260919, Second);

	// ⚠️⚠️ **防空转**：没打起来的话，下面每一条断言都会轻松通过 ——
	//    ⭐ 而那比没有测试更坏。
	TestTrue(FString::Printf(TEXT("★★ 两边都要真的收到人（%d / %d）"),
		CountA, CountB), CountA >= 2 && CountA == CountB);

	TestTrue(TEXT("★★ 这仗得真的打起来"), First.bResolved);

	// ⭐ 观测：⚠️ 挥击数变成 0 就说明这条测试在空转
	AddInfo(FString::Printf(
		TEXT("〔观测〕合成战：%d 人入场，打了 %d 回合，%d 下挥击，%d 人倒下"),
		CountA, First.Rounds, First.Blows.Num(), First.Downed.Num()));

	TestTrue(TEXT("★★ 得真的挥击过（≠ 0 下）"), First.Blows.Num() > 0);

	// --- ⭐⭐ 逐下比 ---
	TestEqual(TEXT("★★ 两遍的回合数应一致"), Second.Rounds, First.Rounds);
	TestEqual(TEXT("★★ 两遍的挥击数应一致"),
		Second.Blows.Num(), First.Blows.Num());
	TestEqual(TEXT("★★ 两遍的倒下人数应一致"),
		Second.Downed.Num(), First.Downed.Num());

	int32 Mismatch = INDEX_NONE;
	const int32 Pairs = FMath::Min(First.Blows.Num(), Second.Blows.Num());
	for (int32 Index = 0; Index < Pairs; ++Index)
	{
		const FCombatBlow& A = First.Blows[Index];
		const FCombatBlow& B = Second.Blows[Index];

		if (A.Attacker != B.Attacker || A.Defender != B.Defender
			|| A.Round != B.Round || A.bDowned != B.bDowned
			|| !FMath::IsNearlyEqual(A.Damage, B.Damage, 0.0001f))
		{
			Mismatch = Index;
			break;
		}
	}

	TestEqual(FString::Printf(
		TEXT("★★ 每一下挥击都要完全一致（首例不同在第 %d 下）"),
		Mismatch), Mismatch, INDEX_NONE);

	return true;
}


#endif // WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------
// ⭐⭐⭐ 效果执行器：**它到底跑没跑**
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ 这条测试存在的唯一理由：R27 把执行器接上之后，
 *    观测读数**和接之前一模一样**（16 下挥击 / 1 人倒下）——
 *    ⭐ 因为测试里的人全是**没有任何战法的凡人**，执行器跑了 **0 条 op**。
 *
 * ⭐⭐ 所以这里**临时给他们装上战法**（用户 2026-09-20：
 *    「顺便可以**临时**给他们装一下副技能」），⚠️ 然后看：
 *
 * ```
 * ① 战法真的发动了吗            →  SkillReport.Executed > 0
 * ② 还有多少动词没接线          →  SkillReport.NotWired（⚠️ 允许非零，但要看得见）
 * ③ 同种子跑两遍结果一样吗      →  ⭐⭐ 执行器不能破坏确定性
 * ```
 *
 * ⚠️ **③ 最要紧** —— ⭐ 执行器里掷了概率、抽了随机目标、抽了状态组，
 *    ⚠️⚠️ 任何一处漏走世界随机流，这一条就会红。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCoreEffectExecutionTest,
	"XW.Core.EffectExecution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCoreEffectExecutionTest::RunTest(const FString& Parameters)
{
	auto RunOne = [](int32 Seed, FBattleResult& OutResult, int32& OutEquipped)
	{
		FXWWorld World;
		XWCoreInvariantTest::BuildWorld(World, Seed);
		for (int32 Turn = 0; Turn < 30; ++Turn) { World.AdvanceTurn(); }

		TArray<FPersonHandle> Pool;
		World.GetEntities().ForEachPerson(
			[&Pool](FPersonHandle Handle, const FPerson& Person)
			{
				if (Pool.Num() >= 6) { return; }
				if (Person.IsStanding()) { Pool.Add(Handle); }
			});

		// --- ⭐⭐ 临时装备：⚠️ 提到**智天使**才开得了领域 ---
		//
		//   ⚠️⚠️ 这是**测试专用**的直接写字段 —— ⭐ 正式路径是
		//      `XWPathway::GrantSkillsForRank`，而调它的是「突破」，
		//      而突破在 M6.5（🔗 H-53 之后连 AI 都没了）。
		//
		//   ⭐⭐⭐ **逐个指派不同途径**（2026-09-20 R29 加的）——
		//      ⚠️⚠️ 不指派的话，这批人跟着自己文明的神走，
		//      ⭐ 而一局只有 4 个文明 → **最多只覆盖 4 条途径**。
		//      ⭐⭐ 结果就是 R29 那五处修的东西（`Recast` / `ExtraAction` /
		//         `DetonateStatus` / 「每回合」挂节点）**一处都跑不到** ——
		//         读数会和修之前**一模一样**，而那比测试失败更危险。
		const TArray<FPathwayDef>& AllPathways = XWPantheonContent::GetPathways();

		OutEquipped = 0;
		int32 Which = 0;
		for (FPersonHandle Handle : Pool)
		{
			FPerson* Person = World.GetEntities().FindPerson(Handle);
			if (!Person || AllPathways.Num() == 0) { continue; }

			// ⭐ 轮着指派 —— ⚠️ 顺序固定，**确定性**
			const FPathwayDef* Def = &AllPathways[Which % AllPathways.Num()];
			++Which;
			Person->AssignedPathway = Def->Id;

			Person->Rank = ESequenceRank::Angel;

			if (Def->SignatureSkill.IsValid())
			{
				Person->Skills.Add(Def->SignatureSkill.Id);
			}
			if (Def->Domain.IsValid())
			{
				Person->Skills.Add(Def->Domain.Id);
			}
			++OutEquipped;
		}

		if (Pool.Num() < 2) { return 0; }

		const int32 Half = Pool.Num() / 2;
		TArray<FPersonHandle> Side1(Pool.GetData(), Half);
		TArray<FPersonHandle> Side2(Pool.GetData() + Half, Pool.Num() - Half);

		OutResult = XWCombat::ResolveBattleBetween(World, Side1, Side2);
		return Pool.Num();
	};

	FBattleResult First;
	FBattleResult Second;
	int32 EquippedA = 0;
	int32 EquippedB = 0;

	const int32 CountA = RunOne(20260920, First, EquippedA);
	const int32 CountB = RunOne(20260920, Second, EquippedB);

	// --- ⚠️⚠️ 防空转：三道 ---
	TestTrue(FString::Printf(TEXT("★★ 两边都要真的收到人（%d / %d）"),
		CountA, CountB), CountA >= 2 && CountA == CountB);

	TestTrue(FString::Printf(TEXT("★★ 得**真的装上战法**（装了 %d 人）"),
		EquippedA), EquippedA > 0);

	TestTrue(TEXT("★★ 这仗得真的打起来"), First.bResolved);

	// --- ⭐ 观测：把执行器的账原样打出来 ---
	AddInfo(FString::Printf(
		TEXT("〔观测〕执行器：%s"), *First.SkillReport.ToString()));
	AddInfo(FString::Printf(
		TEXT("〔观测〕装备了 %d 人，逐个指派了不同途径（覆盖 %d 条里的前 %d 条）"),
		EquippedA, XWPantheonContent::GetPathways().Num(), EquippedA));

	// --- ⭐⭐ ① 战法真的跑了吗 ---
	//
	//   ⚠️ 这一条红了，说明「装了战法但一条 op 都没执行」——
	//      ⭐ 那正是 R27 结束时的状态。
	TestTrue(FString::Printf(
		TEXT("★★★ 执行器得**真的执行过**（Executed = %d）"),
		First.SkillReport.Executed), First.SkillReport.Executed > 0);

	// --- ⚠️ ② 没接线的动词：**允许非零，但必须看得见** ---
	if (First.SkillReport.NotWired > 0)
	{
		AddInfo(FString::Printf(
			TEXT("〔观测〕⚠️ 有 %d 条指令的动词还没接线"
				 "（ExtraAction / Recast / DetonateStatus）—— 🔗 H-58"),
			First.SkillReport.NotWired));
	}

	// --- ⭐⭐⭐ ③ 确定性：执行器不能破坏它 ---
	//
	//   ⚠️⚠️ 执行器里掷了概率、抽了随机目标、抽了状态组 ——
	//      ⭐ 任何一处漏走世界随机流，这一条就会红。
	TestEqual(TEXT("★★★ 同种子：执行数一致"),
		Second.SkillReport.Executed, First.SkillReport.Executed);
	TestEqual(TEXT("★★★ 同种子：条件未过数一致"),
		Second.SkillReport.ConditionFailed, First.SkillReport.ConditionFailed);
	TestEqual(TEXT("★★★ 同种子：未接线数一致"),
		Second.SkillReport.NotWired, First.SkillReport.NotWired);
	TestEqual(TEXT("★★★ 同种子：挥击数一致"),
		Second.Blows.Num(), First.Blows.Num());

	TestTrue(FString::Printf(
		TEXT("★★★ 同种子：战法伤害一致（%.2f / %.2f）"),
		First.SkillReport.TotalDamage, Second.SkillReport.TotalDamage),
		FMath::IsNearlyEqual(First.SkillReport.TotalDamage,
			Second.SkillReport.TotalDamage, 0.01f));

	return true;
}

