// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Progress/BoostDetector.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Progress/PolicySystem.h"
#include "Progress/ProgressTree.h"
#include "World/BuildPlanner.h"
#include "World/ProductionQueue.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 进步树的通用框架
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**「没有节点解锁它」= 不需要解锁**，不是"永远锁着"。
 *
 *   城市中心、谷仓这类东西从一开始就能用。把这两种情况搞混，
 *   游戏会从第一回合就瘫痪 —— 而症状只是"什么都建不了"，
 *   一眼看不出是解锁系统的问题。
 *
 * ⭐ 第二条：**内容表本身要能自检**。
 *   前置指向不存在的节点、跨树前置、一样东西被两个节点解锁、前置成环 ——
 *   这四种错都不会崩，只会让某些节点**永远研不了**或者
 *   "解锁了吗"有两个答案。表越大越容易犯，所以要有 Validate。
 * ============================================================================
 */

// ---------------------------------------------------------------------------
// 1. ⭐ 内容表自检
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWProgressTableTest,
	"XW.Progress.TableIntegrity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWProgressTableTest::RunTest(const FString& Parameters)
{
	const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();

	// --- ⭐⭐ 占位表必须自检通过 ---
	{
		TArray<FString> Errors;
		const bool bValid = Trees.Validate(Errors);

		for (const FString& Error : Errors)
		{
			AddError(FString::Printf(TEXT("★★ 内容表有问题：%s"), *Error));
		}

		TestTrue(TEXT("★★ 占位内容表必须通过自检"), bValid);
	}

	// --- 三棵树都有节点 ---
	{
		for (int32 Index = 0; Index < (int32)EProgressTree::Num; ++Index)
		{
			const EProgressTree Tree = (EProgressTree)Index;

			TArray<FName> Ids;
			Trees.GetNodesOf(Tree, Ids);

			AddInfo(FString::Printf(TEXT("    %s：%d 个节点，燃料 %s（%s）"),
				GetProgressTreeName(Tree), Ids.Num(),
				GetYieldName(GetTreeFuel(Tree)),
				IsTreeFuelStored(Tree) ? TEXT("存储型") : TEXT("直接烧掉")));

			TestTrue(*FString::Printf(TEXT("%s 应当有节点"), GetProgressTreeName(Tree)),
				Ids.Num() > 0);
		}
	}

	// --- ⭐ 燃料的存储语义（照文明6） ---
	{
		TestFalse(TEXT("★★ 科技不存储 —— 文明6 里它不是货币，是直接烧掉的燃料"),
			IsTreeFuelStored(EProgressTree::Technology));
		TestFalse(TEXT("★ 文化同样不存储"),
			IsTreeFuelStored(EProgressTree::Civic));
		TestTrue(
			TEXT("★★ 信仰**存储** —— 于是推神学树与买神迹建筑抢的是同一笔钱"),
			IsTreeFuelStored(EProgressTree::Theology));
	}

	// --- ⭐ 反向索引 ---
	{
		TestEqual(TEXT("★ 学院应当由「书写」解锁"),
			Trees.FindUnlockingNode(EUnlockType::District, TEXT("Campus")),
			FName(TEXT("Tech.Writing")));

		// ⚠️ 文明6 的真实规则：剧院广场是**市政树**解锁的
		TestEqual(TEXT("★★ 剧院广场由**市政树**解锁，不是科技树"),
			Trees.FindUnlockingNode(EUnlockType::District, TEXT("TheaterSquare")),
			FName(TEXT("Civic.DramaAndPoetry")));
		TestEqual(TEXT("★★ 娱乐中心同样在市政树上"),
			Trees.FindUnlockingNode(EUnlockType::District, TEXT("EntertainmentComplex")),
			FName(TEXT("Civic.GamesAndRecreation")));

		// ⭐ 神迹轨在神学树上 —— 与 M3.5 定的对上
		TestEqual(TEXT("★★ 神迹轨由神学树解锁"),
			Trees.FindUnlockingNode(EUnlockType::BuildTrack, TEXT("Miracle")),
			FName(TEXT("Theo.MiracleCraft")));

		// ⭐ 没人解锁的东西
		TestEqual(TEXT("★★ 城市中心没有任何节点解锁它"),
			Trees.FindUnlockingNode(EUnlockType::District, TEXT("CityCenter")),
			FName());
	}

	// --- ⭐ 尤里卡条件必须能翻译成话（给 LLM 用） ---
	{
		const FProgressNode* Currency = Trees.FindNode(TEXT("Tech.Currency"));
		if (!Currency)
		{
			AddError(TEXT("找不到「货币」节点"));
			return false;
		}

		TestTrue(TEXT("★ 货币应当有尤里卡条件"), Currency->Boost.IsSet());

		const FString Description = Currency->Boost.Describe();
		TestFalse(
			TEXT("★★ 尤里卡条件必须能翻译成一句人话 —— "
				 "它是给 LLM 的行为提示来源，lambda 做不到这件事"),
			Description.IsEmpty());

		AddInfo(FString::Printf(TEXT("    「%s」的尤里卡：%s"),
			*Currency->DisplayName, *Description));

		// 有条件的节点都该能描述
		int32 WithBoost = 0;
		for (int32 Index = 0; Index < (int32)EProgressTree::Num; ++Index)
		{
			TArray<FName> Ids;
			Trees.GetNodesOf((EProgressTree)Index, Ids);
			for (FName Id : Ids)
			{
				const FProgressNode* Node = Trees.FindNode(Id);
				if (Node && Node->Boost.IsSet())
				{
					++WithBoost;
					if (Node->Boost.Describe().IsEmpty())
					{
						AddError(FString::Printf(
							TEXT("★★ 节点「%s」有尤里卡条件却描述不出来"),
							*Node->DisplayName));
					}
				}
			}
		}
		AddInfo(FString::Printf(TEXT("    共 %d 个节点带尤里卡/鼓舞"), WithBoost));
	}

	// --- ⭐ 自检要真的能抓到错 ---
	{
		FProgressTreeSet Broken;

		FProgressNode A;
		A.Id = TEXT("A");
		A.Tree = EProgressTree::Technology;
		A.Prerequisites.Add(TEXT("NotExist"));
		Broken.AddNode(A);

		FProgressNode B;
		B.Id = TEXT("B");
		B.Tree = EProgressTree::Technology;
		B.Prerequisites.Add(TEXT("C"));
		Broken.AddNode(B);

		FProgressNode C;
		C.Id = TEXT("C");
		C.Tree = EProgressTree::Technology;
		C.Prerequisites.Add(TEXT("B"));   // ⭐ B ↔ C 成环
		Broken.AddNode(C);

		FProgressNode D;
		D.Id = TEXT("D");
		D.Tree = EProgressTree::Civic;
		D.Prerequisites.Add(TEXT("A"));   // ⭐ 跨树前置
		D.Unlocks.Add({ EUnlockType::District, TEXT("Dup") });
		Broken.AddNode(D);

		FProgressNode E;
		E.Id = TEXT("E");
		E.Tree = EProgressTree::Civic;
		E.Unlocks.Add({ EUnlockType::District, TEXT("Dup") });   // ⭐ 重复解锁
		Broken.AddNode(E);

		Broken.RebuildIndex();

		TArray<FString> Errors;
		TestFalse(TEXT("★★ 坏表必须被自检抓住"), Broken.Validate(Errors));

		AddInfo(FString::Printf(TEXT("    故意造的坏表被抓出 %d 个问题："), Errors.Num()));
		for (const FString& Error : Errors)
		{
			AddInfo(FString::Printf(TEXT("        %s"), *Error));
		}

		TestTrue(TEXT("★ 应当抓到前置不存在"),
			Errors.ContainsByPredicate([](const FString& S)
				{ return S.Contains(TEXT("不存在")); }));
		TestTrue(TEXT("★ 应当抓到跨树前置"),
			Errors.ContainsByPredicate([](const FString& S)
				{ return S.Contains(TEXT("另一棵树")); }));
		TestTrue(TEXT("★ 应当抓到重复解锁"),
			Errors.ContainsByPredicate([](const FString& S)
				{ return S.Contains(TEXT("被两个节点解锁")); }));
		TestTrue(TEXT("★★ 应当抓到环 —— 环不会崩，只会让节点永远研不了"),
			Errors.ContainsByPredicate([](const FString& S)
				{ return S.Contains(TEXT("有环")); }));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 研究、前置、解锁
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWProgressResearchTest,
	"XW.Progress.Research",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWProgressResearchTest::RunTest(const FString& Parameters)
{
	const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();
	const FProgressParams Params;

	FCivilizationProgress Progress;

	// --- ⭐⭐ 「没人解锁」= 不需要解锁 ---
	{
		TestTrue(
			TEXT("★★ 城市中心没有任何节点解锁它 —— 必须视为**一开始就能用**。"
				 "把它当成「永远锁着」会让游戏从第一回合就瘫痪"),
			XWProgress::IsUnlocked(EUnlockType::District, TEXT("CityCenter"),
				Progress, Trees));

		TestFalse(TEXT("★ 而学院要等「书写」研完"),
			XWProgress::IsUnlocked(EUnlockType::District, TEXT("Campus"),
				Progress, Trees));
	}

	// --- 前置是 AND ---
	{
		TestEqual(TEXT("★ 没有前置的节点可以直接研"),
			(int32)XWProgress::CanResearch(TEXT("Tech.Pottery"), Progress, Trees),
			(int32)EResearchResult::Ok);

		TestEqual(TEXT("★ 前置没研完就研不了"),
			(int32)XWProgress::CanResearch(TEXT("Tech.Writing"), Progress, Trees),
			(int32)EResearchResult::MissingPrerequisite);

		// 「神权政治」有两个前置 —— 只满足一个不够
		Progress.Researched.Add(TEXT("Civic.CodeOfLaws"));
		Progress.Researched.Add(TEXT("Civic.Craftsmanship"));
		Progress.Researched.Add(TEXT("Civic.StateWorkforce"));
		Progress.Researched.Add(TEXT("Civic.PoliticalPhilosophy"));

		TestEqual(
			TEXT("★★ 前置是 AND —— 「神权政治」的两个前置只满足一个还不行"),
			(int32)XWProgress::CanResearch(TEXT("Civic.Theocracy"), Progress, Trees),
			(int32)EResearchResult::MissingPrerequisite);

		Progress.Researched.Add(TEXT("Civic.Mysticism"));
		TestEqual(TEXT("★ 两个前置都满足才行"),
			(int32)XWProgress::CanResearch(TEXT("Civic.Theocracy"), Progress, Trees),
			(int32)EResearchResult::Ok);
	}

	// --- ⭐ 神学树本身要先解锁 ---
	{
		FCivilizationProgress Fresh;

		TestEqual(
			TEXT("★★ 神学树一开始是锁着的 —— 一个文明得先「意识到神在那里」"),
			(int32)XWProgress::CanResearch(TEXT("Theo.FirstListening"), Fresh, Trees),
			(int32)EResearchResult::TreeLocked);

		Fresh.Researched.Add(TEXT("Civic.Mysticism"));   // 市政树上的「神秘主义」
		TestEqual(TEXT("★★ 研出「神秘主义」之后神学树才开门"),
			(int32)XWProgress::CanResearch(TEXT("Theo.FirstListening"), Fresh, Trees),
			(int32)EResearchResult::Ok);
	}

	// --- ⭐ 投燃料与完成 ---
	{
		FCivilizationProgress P;
		XWProgress::SetResearch(TEXT("Tech.Pottery"), P, Trees);

		const FProgressNode* Pottery = Trees.FindNode(TEXT("Tech.Pottery"));
		const float Cost = Pottery->Cost;

		FName Completed;
		XWProgress::InvestFuel(EProgressTree::Technology, Cost * 0.5f,
			P, Trees, Params, Completed);

		TestTrue(TEXT("★ 投一半不该完成"), Completed.IsNone());
		TestTrue(TEXT("★ 但投进去的要记账"), P.GetInvested(TEXT("Tech.Pottery")) > 0.0f);

		const float Spent = XWProgress::InvestFuel(EProgressTree::Technology, Cost,
			P, Trees, Params, Completed);

		TestEqual(TEXT("★★ 补齐后应当完成"), Completed, FName(TEXT("Tech.Pottery")));
		TestTrue(TEXT("★ 只该消耗真正需要的那部分，不是全部"), Spent < Cost);
		TestTrue(TEXT("★ 完成后该节点进入已研集合"), P.HasResearched(TEXT("Tech.Pottery")));

		TestTrue(TEXT("★★ 谷仓因此解锁"),
			XWProgress::IsUnlocked(EUnlockType::Building, TEXT("Granary"), P, Trees));
	}

	// --- ⭐ 尤里卡打折 ---
	{
		FCivilizationProgress P;
		const FProgressNode* Node = Trees.FindNode(TEXT("Tech.Currency"));

		const float Full = XWProgress::GetEffectiveCost(*Node, P, Params);
		P.AchievedBoosts.Add(TEXT("Tech.Currency"));
		const float Boosted = XWProgress::GetEffectiveCost(*Node, P, Params);

		TestTrue(TEXT("★ 达成尤里卡后花费应当变少"), Boosted < Full);
		TestEqual(TEXT("★ 折扣应当等于参数"), Boosted, Full * Params.BoostDiscount, 0.01f);

		AddInfo(FString::Printf(TEXT("    「货币」花费 %.0f → 尤里卡后 %.0f"),
			Full, Boosted));
	}

	// --- ⭐ 换研究方向不丢进度 ---
	{
		FCivilizationProgress P;
		XWProgress::SetResearch(TEXT("Tech.Pottery"), P, Trees);

		FName Completed;
		XWProgress::InvestFuel(EProgressTree::Technology, 10.0f, P, Trees, Params, Completed);
		const float Saved = P.GetInvested(TEXT("Tech.Pottery"));

		XWProgress::SetResearch(TEXT("Tech.Mining"), P, Trees);
		XWProgress::SetResearch(TEXT("Tech.Pottery"), P, Trees);

		TestEqual(
			TEXT("★★ 换研究方向再换回来，进度不该丢 —— "
				 "这让「临时插一个急需的科技」成为可行的操作"),
			P.GetInvested(TEXT("Tech.Pottery")), Saved);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 时代：**真文明6 规则**，且可逆
// ---------------------------------------------------------------------------
/**
 * ⚠️⚠️ **2026-09-04 改真**（M6.2-1）。
 *
 *   旧实现是自己编的「已研究节点总数 ÷ 4」，⭐ 而每个节点上早就带着 `Era` 标签，
 *   那段代码完全没看它 —— 撞在「凡是文明6原本就有的设计，不要自己编」上。
 *
 * 【⭐ 真规则】（已核实）
 *
 *     进入新时代 = **拥有任一属于新时代的节点**
 *                  **或** 拥有当前时代的**全部**节点（按树算）
 *
 * ⚠️ 旧测试测的是"3 个节点 → 时代 1"，那是在**验证一条编出来的规则** ——
 *    ⭐ 它一直是绿的，而且绿得毫无意义。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWProgressEraTest,
	"XW.Progress.Era",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWProgressEraTest::RunTest(const FString& Parameters)
{
	const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();
	const FProgressParams Params;

	FCivilizationProgress Progress;

	TestEqual(TEXT("初始时代为 0"), Progress.Era, 0);

	// --- ⚠️ 攒同一个时代的节点，**不会**推进时代 ---
	//     ⭐ 这正是旧规则最错的地方：它按"数量"推进，
	//        于是猛点远古科技就能一路点进未来。
	{
		Progress.Researched.Add(TEXT("Tech.Pottery"));
		Progress.Researched.Add(TEXT("Tech.Mining"));
		Progress.Researched.Add(TEXT("Civic.CodeOfLaws"));
		Progress.Researched.Add(TEXT("Civic.Craftsmanship"));

		TestFalse(TEXT("★★ 攒一堆**同一个时代**的节点不该推进时代"),
			XWProgress::RecomputeEra(Progress, Trees, Params));
		TestEqual(TEXT("★★ 4 个远古节点 → 仍是远古"), Progress.Era, 0);
	}

	// --- ⭐ 规则一：拥有任一属于**新时代**的节点 ---
	{
		Progress.Researched.Add(TEXT("Tech.Currency"));   // 时代 1

		TestTrue(TEXT("★ 时代应当推进"),
			XWProgress::RecomputeEra(Progress, Trees, Params));
		TestEqual(TEXT("★★ 拿到一项**古典**科技 → 直接进入古典"),
			Progress.Era, (int32)EEra::Classical);

		AddInfo(FString::Printf(TEXT("    拿到「货币」→ %s"),
			GetEraName(ToEra(Progress.Era))));
	}

	// --- ⭐⭐ 可逆（本作独有，文明6 没有）---
	{
		Progress.Researched.Remove(TEXT("Tech.Currency"));

		TestTrue(TEXT("★ 时代应当变化"),
			XWProgress::RecomputeEra(Progress, Trees, Params));
		TestEqual(
			TEXT("★★ 时代**可逆** —— 文明衰落时会退回去（L1-2）。"
				 "而时代是神迹轨的解锁门槛，所以崩坏中的文明会失去建神迹的资格"),
			Progress.Era, (int32)EEra::Ancient);
	}

	// --- ⭐ 规则二：拥有当前时代的**全部**节点 ---
	//     神学树的远古档只有两个，正好拿来测"点满"。
	{
		Progress.Researched.Add(TEXT("Theo.FirstListening"));
		Progress.Researched.Add(TEXT("Theo.SacrificeRite"));

		TestTrue(TEXT("★ 时代应当推进"),
			XWProgress::RecomputeEra(Progress, Trees, Params));
		TestEqual(
			TEXT("★★ **神学树的远古档点满** → 进入古典（哪怕科技市政都没点满）"),
			Progress.Era, (int32)EEra::Classical);
	}

	// --- ⚠️⚠️ 「全部」必须**按树**算，不能三棵树一锅算 ---
	//     一锅算的话，任一棵树没点完就会把另外两棵拖住 ——
	//     ⭐ 那等于把三棵树焊成了一棵，而测试还是绿的。
	{
		TestFalse(TEXT("★★ 科技树的远古档**没**点满，但时代已经推进了 —— "
					   "证明「全部」是按树算的"),
			Progress.HasResearched(TEXT("Tech.Writing")));
	}

	// --- ⚠️⚠️ 内容没填的时代**不能白送** ---
	//     把神学树整棵点满（内容只填到第 3 档），时代应当停在 4，
	//     ⭐ 而不是一路空档滑到 8。
	{
		for (const TCHAR* Id : { TEXT("Theo.DivineCloister"), TEXT("Theo.MiracleCraft"),
			TEXT("Theo.GateOfSequence"), TEXT("Theo.StepOfSaints"),
			TEXT("Theo.StepOfAngels"), TEXT("Theo.AngelKing"),
			TEXT("Theo.PantheonEmbrace") })
		{
			Progress.Researched.Add(Id);
		}

		XWProgress::RecomputeEra(Progress, Trees, Params);

		AddInfo(FString::Printf(TEXT("    神学树整棵点满 → %s（第 %d 档）"),
			GetEraName(ToEra(Progress.Era)), Progress.Era));

		TestEqual(
			TEXT("★★ 点满内容最高的那一档（第 3 档）→ 进入第 4 档，**就停在这儿**"),
			Progress.Era, (int32)EEra::Industrial);

		TestNotEqual(
			TEXT("★★ ⚠️ 绝不能沿着**没有内容的空时代**一路滑到未来 —— "
				 "那是「数值自己往上跳、谁也没做错什么」的白送"),
			Progress.Era, (int32)EEra::Future);
	}

	// --- 没变化时不该报变化 ---
	{
		TestFalse(TEXT("★ 时代没变时不该报变化"),
			XWProgress::RecomputeEra(Progress, Trees, Params));
	}

	// --- ⭐ 九个时代的名字都要说得出口 ---
	{
		TestEqual(TEXT("★ 一共九个时代（GS 完整表）"), GetEraCount(), 9);
		for (int32 Index = 0; Index < GetEraCount(); ++Index)
		{
			TestNotEqual(
				FString::Printf(TEXT("第 %d 档要有名字"), Index),
				FString(GetEraName((EEra)Index)), FString(TEXT("未知时代")));
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. ⭐ 接进回合结算
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWProgressInWorldTest,
	"XW.Progress.InWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWProgressInWorldTest::RunTest(const FString& Parameters)
{
	FXWWorld World;

	FMapGenParams Params;
	Params.Seed = 20260831;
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
		AddError(TEXT("没有文明"));
		return false;
	}

	// 建一座城，好有产出
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
		if (Civ->People.Num() >= 3)
		{
			const FPerson* First = World.GetEntities().FindPerson(Civ->People[0]);
			const int32 Site = First->TileIndex;
			for (int32 Index = 1; Index < 3; ++Index)
			{
				World.PlacePersonAt(Civ->People[Index], Site);
			}
			World.FoundCityAt(Site, Civs[0], TEXT("研究测试城"));
		}
	}

	// --- ⭐⭐ 科技与文化**不进国库** ---
	{
		for (int32 Turn = 0; Turn < 10; ++Turn)
		{
			World.AdvanceTurn();
		}

		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);

		TestEqual(
			TEXT("★★ 科技不该在国库里累积 —— 文明6 里它不是货币，"
				 "存起来会得到「攒两百科技一口气买断科技树」"),
			Civ->GetTreasury(EYieldType::Science), 0.0f, 0.01f);
		TestEqual(TEXT("★★ 文化同样不进国库"),
			Civ->GetTreasury(EYieldType::Culture), 0.0f, 0.01f);
		TestTrue(TEXT("★ 但金币要进国库"),
			Civ->GetTreasury(EYieldType::Gold) > 0.0f);
	}

	// --- ⭐ 树真的在动 ---
	{
		for (int32 Turn = 0; Turn < 60; ++Turn)
		{
			World.AdvanceTurn();
		}

		const FCivilization* Civ = World.GetEntities().FindCivilization(Civs[0]);
		const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();

		const int32 Tech = Civ->Progress.CountResearched(EProgressTree::Technology, Trees);
		const int32 Civic = Civ->Progress.CountResearched(EProgressTree::Civic, Trees);
		const int32 Theo = Civ->Progress.CountResearched(EProgressTree::Theology, Trees);

		AddInfo(FString::Printf(
			TEXT("    70 回合后：科技 %d 个、市政 %d 个、神学 %d 个，时代 %d"),
			Tech, Civic, Theo, Civ->Progress.Era));

		TestTrue(TEXT("★★ 科技树应当在推进"), Tech > 0);
		TestTrue(TEXT("★★ 市政树应当在推进"), Civic > 0);

		// ⭐ 解锁真的生效了
		if (Civ->Progress.HasResearched(TEXT("Tech.Writing")))
		{
			TestTrue(TEXT("★★ 研完「书写」后学院应当解锁"),
				XWProgress::IsUnlocked(EUnlockType::District, TEXT("Campus"),
					Civ->Progress, Trees));
		}
	}

	return true;
}



// ---------------------------------------------------------------------------
// 5. ⭐⭐ 尤里卡 / 鼓舞的判定 + 给 LLM 的行为动机
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWBoostDetectorTest,
	"XW.Progress.BoostDetector",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWBoostDetectorTest::RunTest(const FString& Parameters)
{
	FXWWorld World;

	FMapGenParams Params;
	Params.Seed = 20260831;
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
		AddError(TEXT("没有文明"));
		return false;
	}
	const FCivilizationHandle Civ = Civs[0];

	// 建一座城
	FCityHandle City;
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (CivData->People.Num() >= 3)
		{
			const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
			const int32 Site = First->TileIndex;
			for (int32 Index = 1; Index < 3; ++Index)
			{
				World.PlacePersonAt(CivData->People[Index], Site);
			}
			City = World.FoundCityAt(Site, Civ, TEXT("尤里卡测试城"));
		}
	}
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城"));
		return false;
	}

	const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();

	// --- ⏳ 判不了的条件必须被标出来 ---
	{
		// ⚠️⚠️ 规则翻了，断言跟着翻（2026-09-11）：⭐ 改良地块与贸易路线**已经判得了**。
		//   ⭐⭐ 它们当初标成「判不了」的理由是「等 M5.2 / M5.3」，
		//      ⚠️ 而那两期早就做完了 —— 三个尤里卡（采矿·手工业·货币）因此永远触发不了，
		//      而症状只是「这几项研得慢一点」，不报错、不红、看不出来。
		TestTrue(TEXT("★★ 改良地块判得了 —— M5.2 早就做完了"),
			XWBoost::IsConditionImplemented(EBoostConditionType::ImproveTiles));
		TestTrue(TEXT("★★ 贸易路线判得了 —— M5.3 早就做完了"),
			XWBoost::IsConditionImplemented(EBoostConditionType::EstablishTradeRoutes));
		TestFalse(TEXT("★ 献祭还判不了（M11）—— ⭐ 这一条是真的还没有"),
			XWBoost::IsConditionImplemented(EBoostConditionType::PerformSacrifices));

		TestTrue(TEXT("★ 建造区域是判得了的"),
			XWBoost::IsConditionImplemented(EBoostConditionType::BuildDistricts));

		// ⭐ 判不了的条件**恒为未达成** —— 不能因为判不了就算达成
		FBoostTrigger Trigger;
		Trigger.Type = EBoostConditionType::PerformSacrifices;
		Trigger.Count = 1;

		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		const FBoostProgress Status =
			XWBoost::Evaluate(Trigger, Civ, World, CivData->Progress, Trees);

		TestFalse(
			TEXT("★★ 判不了的条件恒为未达成 —— 不能因为判不了就白送折扣"),
			Status.IsAchieved());
		TestFalse(TEXT("★ 而且要标明它判不了"), Status.bImplemented);
	}

	// --- ⭐ 建区域的条件真的会被检测到 ---
	{
		// 「数学」的尤里卡是"建造 1 座 Campus"
		const FProgressNode* Math = Trees.FindNode(TEXT("Tech.Mathematics"));
		if (!Math || !Math->Boost.IsSet())
		{
			AddError(TEXT("「数学」没有尤里卡条件"));
			return false;
		}

		{
			const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
			const FBoostProgress Before =
				XWBoost::Evaluate(Math->Boost, Civ, World, CivData->Progress, Trees);
			TestFalse(TEXT("★ 还没建学院时不该达成"), Before.IsAchieved());
			TestEqual(TEXT("★ 计数应当是 0"), Before.Current, 0);
		}

		// 撑起人口并建一座学院
		{
			FCity* CityData = World.GetCities().Find(City);
			while (CityData->GetPopulation() < 6)
			{
				FPerson Person;
				Person.Name = TEXT("填充市民");
				Person.ReasonCapacity = 8.0f;
				Person.State = EPersonState::InCity;
				const FPersonHandle Handle =
					World.GetEntities().AddPerson(Civ, MoveTemp(Person));
				if (!Handle.IsSet()) { break; }
				World.GetCities().AddCitizen(City, Handle, World.GetEntities());
				CityData = World.GetCities().Find(City);
			}
			CityData->BaseHousing = 12.0f;
			CityData->Housing = 12.0f;

			bool bPlaced = false;
			for (int32 TileIndex : CityData->OwnedTiles)
			{
				if (World.CanPlaceDistrict(City, TileIndex, EDistrictType::Campus)
					== EDistrictPlacementResult::Ok)
				{
					bPlaced = World.PlaceDistrict(City, TileIndex,
						EDistrictType::Campus).IsSet();
					break;
				}
			}
			if (!bPlaced)
			{
				AddError(TEXT("放不下学院"));
				return false;
			}
		}

		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		const FBoostProgress After =
			XWBoost::Evaluate(Math->Boost, Civ, World, CivData->Progress, Trees);

		TestEqual(TEXT("★★ 建了学院之后计数应当变成 1"), After.Current, 1);
		TestTrue(TEXT("★★ 条件应当达成"), After.IsAchieved());

		AddInfo(FString::Printf(TEXT("    「数学」的尤里卡：%s → %d/%d"),
			*Math->Boost.Describe(), After.Current, After.Required));
	}

	// --- ⭐ 走一回合，尤里卡应当被记下来并生效 ---
	{
		World.AdvanceTurn();

		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		TestTrue(TEXT("★★ 达成的尤里卡应当被记进文明的进度里"),
			CivData->Progress.HasBoost(TEXT("Tech.Mathematics")));

		const FProgressNode* Math = Trees.FindNode(TEXT("Tech.Mathematics"));
		const FProgressParams ProgParams;
		TestTrue(TEXT("★ 而且花费真的打折了"),
			XWProgress::GetEffectiveCost(*Math, CivData->Progress, ProgParams)
				< Math->Cost);
	}

	// --- ⭐⭐ 给 LLM 的行为动机 ---
	{
		// ⚠️ 必须**主动摆一个未达成的条件**，否则这一段会因为
		//    "当前研究项恰好没有尤里卡"而报 0 条 —— 那是一次什么都没验到的空过。
		//    「书写」的尤里卡是"遇见 1 个文明"，判得了且此时多半没达成。
		{
			FCivilization* Mutable = World.GetEntities().FindCivilization(Civ);
			Mutable->Progress.AchievedBoosts.Remove(TEXT("Tech.Writing"));
			Mutable->Progress.Researched.Remove(TEXT("Tech.Writing"));
			Mutable->Progress.Researched.Add(TEXT("Tech.Pottery"));
			XWProgress::SetResearch(TEXT("Tech.Writing"), Mutable->Progress, Trees);
		}

		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);

		TArray<FString> Motivations;
		XWBoost::DescribeCurrentMotivations(Civ, World, CivData->Progress,
			Trees, Motivations);

		AddInfo(FString::Printf(TEXT("    这个文明最近想干什么（%d 条）："),
			Motivations.Num()));
		for (const FString& Line : Motivations)
		{
			AddInfo(FString::Printf(TEXT("        %s"), *Line));
		}

		TestTrue(
			TEXT("★★ 摆好未达成的条件之后必须报得出动机 ——"
				 "0 条就说明这一整段什么都没验到"),
			Motivations.Num() > 0);

		// 必须是**人能读懂的一句话**。
		for (const FString& Line : Motivations)
		{
			TestFalse(
				TEXT("★★ 动机描述不能是空的 —— 它要直接喂给 LLM 当行为理由"),
				Line.IsEmpty());
			TestTrue(TEXT("★ 应当说清楚想解锁什么"),
				Line.Contains(TEXT("想解锁")));
		}
	}

	// --- ⭐ 已达成的不该再出现在"想干什么"里 ---
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);

		TArray<FString> Motivations;
		XWBoost::DescribeCurrentMotivations(Civ, World, CivData->Progress,
			Trees, Motivations);

		for (const FString& Line : Motivations)
		{
			TestFalse(
				TEXT("★★ 已经做到的事不构成「想干什么」——"
					 "把已达成的也报给 LLM 会让它说出前后矛盾的话"),
				Line.Contains(TEXT("数学")));
		}
	}

	return true;
}



// ---------------------------------------------------------------------------
// 6. ⭐⭐ 政体与政策卡（M4.5）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPolicyTest,
	"XW.Progress.Policy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPolicyTest::RunTest(const FString& Parameters)
{
	const FProgressTreeSet& Trees = XWProgress::GetPlaceholderTrees();
	const FPolicyParams Params;

	FCivilizationProgress Progress;
	FCivilizationPolicies Policies;
	FYields Treasury;
	Treasury.Set(EYieldType::Gold, 1000.0f);
	Treasury.Set(EYieldType::Faith, 1000.0f);

	// --- ⚠️⚠️ 表里不能有"没人解锁"的政体或卡 ---
	//
	// XWProgress::IsUnlocked 的规则是「没有任何节点提到它 = 不需要解锁」。
	// 所以往表里塞一个漏了解锁节点的政体，结果不是"永远锁着"，
	// 而是**第一回合就能用** —— 这种错静悄悄，只能靠这条断言拦。
	{
		for (const FGovernmentDef& Gov : XWPolicy::GetGovernments())
		{
			TestFalse(
				FString::Printf(TEXT("★★ 政体「%s」必须有节点解锁它 ——"
					"漏了不会锁死，而是开局白送"), *Gov.DisplayName),
				Trees.FindUnlockingNode(EUnlockType::Government, Gov.Id).IsNone());
		}
		for (const FPolicyCardDef& Card : XWPolicy::GetPolicyCards())
		{
			TestFalse(
				FString::Printf(TEXT("★★ 政策卡「%s」必须有节点解锁它"),
					*Card.DisplayName),
				Trees.FindUnlockingNode(EUnlockType::PolicyCard, Card.Id).IsNone());
		}
	}

	// --- ⭐ 验收①：两套插槽独立，各自由对应的树解锁 ---
	{
		// 什么都没研 → 没政体 → 一个位都没有
		XWPolicy::RebuildSlots(Policies, Progress, Trees, Params);
		TestEqual(TEXT("★ 没政体时没有世俗插槽"), Policies.SecularSlots.Num(), 0);
		TestEqual(TEXT("★ 没研神学时没有信条位"), Policies.TheologySlots.Num(), 0);

		TestEqual(TEXT("★ 酋邦此时还锁着"),
			XWPolicy::CanAdoptGovernment(TEXT("Gov.Chiefdom"), Progress, Trees),
			EPolicyChangeResult::GovernmentLocked);

		// 研出「编年史」→ 酋邦开放
		Progress.Researched.Add(TEXT("Civic.CodeOfLaws"));
		// ⚠️ 边防军挂在早期帝国上（2026-09-11 内容表改版）——
		//    ⭐ 这个测试要一张**已解锁的军事卡**，而军事卡现在只有两张。
		Progress.Researched.Add(TEXT("Civic.ForeignTrade"));
		Progress.Researched.Add(TEXT("Civic.EarlyEmpire"));
		TestEqual(TEXT("★ 研完编年史后酋邦开放"),
			XWPolicy::AdoptGovernment(TEXT("Gov.Chiefdom"), Policies, Progress,
				Trees, Params),
			EPolicyChangeResult::Ok);

		// 酋邦 = 1 军 1 经
		TestEqual(TEXT("★ 酋邦给 2 个世俗位"), Policies.SecularSlots.Num(), 2);
		TestEqual(TEXT("★ 换政体不会凭空长出信条位"),
			Policies.TheologySlots.Num(), 0);

		// ⭐⭐ 神学位只跟神学树走 —— 政体没变，位数照样涨
		const FName SecularGov = Policies.Government;
		Progress.Researched.Add(TEXT("Civic.Mysticism"));
		Progress.Researched.Add(TEXT("Theo.FirstListening"));
		Progress.Researched.Add(TEXT("Theo.SacrificeRite"));
		Progress.Researched.Add(TEXT("Theo.DivineCloister"));
		XWPolicy::RebuildSlots(Policies, Progress, Trees, Params);

		TestEqual(TEXT("★★ 研 3 个神学节点开出 1 个信条位"),
			Policies.TheologySlots.Num(), 1);
		TestEqual(TEXT("★★ 而政体一点没动 —— 两套插槽是独立的"),
			Policies.Government, SecularGov);
		TestEqual(TEXT("★ 世俗位也没受影响"), Policies.SecularSlots.Num(), 2);
	}

	// --- ⭐ 免费换卡次数：只有市政与神学给，科技不给 ---
	{
		FCivilizationPolicies Fresh;

		XWPolicy::GrantFreeSwapForCompletedNode(EProgressTree::Technology, Fresh);
		TestEqual(TEXT("★★ 研科技**不**给免费换卡 —— 文明6 里科技不开换卡窗口"),
			Fresh.FreeSwaps[(int32)EPolicyDomain::Secular], 0);

		XWPolicy::GrantFreeSwapForCompletedNode(EProgressTree::Civic, Fresh);
		TestEqual(TEXT("★ 研市政给世俗免费次数"),
			Fresh.FreeSwaps[(int32)EPolicyDomain::Secular], 1);
		TestEqual(TEXT("★★ 但不该顺手给神学 —— 研市政不能白送你换信条"),
			Fresh.FreeSwaps[(int32)EPolicyDomain::Theological], 0);

		XWPolicy::GrantFreeSwapForCompletedNode(EProgressTree::Theology, Fresh);
		TestEqual(TEXT("★ 研神学给神学免费次数"),
			Fresh.FreeSwaps[(int32)EPolicyDomain::Theological], 1);
	}

	// --- ⭐ 插槽类型要对得上 ---
	{
		// 酋邦的第 0 位是军事位
		TestEqual(TEXT("★ 酋邦第 0 位是军事位"),
			Policies.SecularSlots[0].Type, EPolicySlotType::Military);

		TestEqual(TEXT("★ 经济卡插不进军事位"),
			XWPolicy::CanSlotCard(TEXT("Card.GodKing"), EPolicyDomain::Secular, 0,
				Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::SlotTypeMismatch);

		TestEqual(TEXT("★ 越界的插槽下标要被挡住"),
			XWPolicy::CanSlotCard(TEXT("Card.Limitanei"), EPolicyDomain::Secular, 9,
				Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::NoSuchSlot);

		// ⭐⭐ 神学位只收信条，世俗卡进不去
		TestEqual(TEXT("★★ 世俗卡插不进信条位 —— 否则两套插槽的独立性就没了"),
			XWPolicy::CanSlotCard(TEXT("Card.Limitanei"), EPolicyDomain::Theological,
				0, Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::SlotTypeMismatch);

		// 还没研到的卡插不了
		TestEqual(TEXT("★ 没解锁的卡插不了"),
			XWPolicy::CanSlotCard(TEXT("Card.Conscription"), EPolicyDomain::Secular, 0,
				Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::CardLocked);
	}

	// --- ⭐⭐ 验收②：换卡按插槽类型扣不同货币 ---
	{
		// 先把两个位填上（填空位免费）
		TestEqual(TEXT("★ 填军事空位"),
			XWPolicy::SlotCard(TEXT("Card.Limitanei"), EPolicyDomain::Secular, 0,
				Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::Ok);
		TestEqual(TEXT("★ 填经济空位"),
			XWPolicy::SlotCard(TEXT("Card.GodKing"), EPolicyDomain::Secular, 1,
				Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::Ok);
		TestEqual(TEXT("★ 填信条空位"),
			XWPolicy::SlotCard(TEXT("Creed.SilentVigil"), EPolicyDomain::Theological,
				0, Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::Ok);

		TestEqual(TEXT("★★ 填空位不该花钱"),
			Treasury.Get(EYieldType::Gold), 1000.0f);
		TestEqual(TEXT("★★ 填空位也不该花信仰"),
			Treasury.Get(EYieldType::Faith), 1000.0f);

		// ⚠️ 免费次数清零，逼它真的付钱
		Policies.FreeSwaps[(int32)EPolicyDomain::Secular] = 0;
		Policies.FreeSwaps[(int32)EPolicyDomain::Theological] = 0;

		const float ExpectedCost =
			Params.SwapCostBase + Params.SwapCostPerEra * Progress.Era;

		// --- 世俗换卡 → 只动金币 ---
		{
			const float GoldBefore = Treasury.Get(EYieldType::Gold);
			const float FaithBefore = Treasury.Get(EYieldType::Faith);

			TestEqual(TEXT("★ 把经济位换成城市规划"),
				XWPolicy::SlotCard(TEXT("Card.UrbanPlanning"), EPolicyDomain::Secular,
					1, Policies, Progress, Trees, Treasury, Params),
				EPolicyChangeResult::Ok);

			// ⚠️ 断言**精确值** —— 方向性断言（"少了一点"）挡不住重复扣费
			TestEqual(TEXT("★★ 世俗换卡扣的金币要正好是那个数"),
				Treasury.Get(EYieldType::Gold), GoldBefore - ExpectedCost);
			TestEqual(TEXT("★★ 世俗换卡**不能**动信仰"),
				Treasury.Get(EYieldType::Faith), FaithBefore);
		}

		// --- 神学换卡 → 只动信仰 ---
		{
			const float GoldBefore = Treasury.Get(EYieldType::Gold);
			const float FaithBefore = Treasury.Get(EYieldType::Faith);

			TestEqual(TEXT("★ 把信条位换成结晶供奉"),
				XWPolicy::SlotCard(TEXT("Creed.CrystalOffering"),
					EPolicyDomain::Theological, 0, Policies, Progress, Trees,
					Treasury, Params),
				EPolicyChangeResult::Ok);

			TestEqual(TEXT("★★ 神学换卡扣的信仰要正好是那个数"),
				Treasury.Get(EYieldType::Faith), FaithBefore - ExpectedCost);
			TestEqual(TEXT("★★ 神学换卡**不能**动金币"),
				Treasury.Get(EYieldType::Gold), GoldBefore);
		}

		AddInfo(FString::Printf(
			TEXT("    换一次卡：世俗 %.0f 金币 / 神学 %.0f 信仰（时代 %d）"),
			ExpectedCost, ExpectedCost, Progress.Era));
	}

	// --- ⭐ 同一张卡不能插两份 ---
	{
		// 酋邦只有 1 军 1 经，先换个位数多的政体腾地方
		Progress.Researched.Add(TEXT("Civic.Craftsmanship"));
		Progress.Researched.Add(TEXT("Civic.StateWorkforce"));
		Progress.Researched.Add(TEXT("Civic.PoliticalPhilosophy"));
		XWPolicy::AdoptGovernment(TEXT("Gov.ClassicalRepublic"), Policies, Progress,
			Trees, Params);

		// 古典共和 = 0 军 2 经 1 外 1 通
		TestEqual(TEXT("★ 古典共和给 4 个世俗位"), Policies.SecularSlots.Num(), 4);

		// ⭐ 换政体时留得下的卡应当留下（城市规划是经济卡，古典共和有经济位）
		TestTrue(TEXT("★★ 换政体时能留的卡要留下 —— 不该把攒的卡全打掉"),
			Policies.IsCardSlotted(TEXT("Card.UrbanPlanning")));

		// ⭐ 古典共和没有军事位，但有**通配位** —— 军事卡合法地挪进通配位。
		//    ⚠️ 这是文明6 的真行为：通配位收任何世俗卡。
		//       别把"没有对应类型的位"直接当成"这张卡要掉"。
		{
			int32 WildcardIndex = INDEX_NONE;
			for (int32 i = 0; i < Policies.SecularSlots.Num(); ++i)
			{
				if (Policies.SecularSlots[i].Type == EPolicySlotType::Wildcard)
				{
					WildcardIndex = i;
					break;
				}
			}
			TestTrue(TEXT("★ 古典共和应当有一个通配位"), WildcardIndex != INDEX_NONE);
			TestEqual(TEXT("★★ 军事卡应当挪进通配位，而不是被丢掉"),
				Policies.SecularSlots[WildcardIndex].Card, FName(TEXT("Card.Limitanei")));
		}

		// 找一个空的经济位，试着把已经插着的城市规划再插一次
		int32 EmptyEconomic = INDEX_NONE;
		for (int32 i = 0; i < Policies.SecularSlots.Num(); ++i)
		{
			if (Policies.SecularSlots[i].Card.IsNone()
				&& Policies.SecularSlots[i].Type == EPolicySlotType::Economic)
			{
				EmptyEconomic = i;
				break;
			}
		}
		if (EmptyEconomic == INDEX_NONE)
		{
			AddError(TEXT("古典共和应当还有一个空的经济位"));
			return false;
		}

		TestEqual(TEXT("★★ 同一张卡不能插两份"),
			XWPolicy::CanSlotCard(TEXT("Card.UrbanPlanning"), EPolicyDomain::Secular,
				EmptyEconomic, Policies, Progress, Trees, Treasury, Params),
			EPolicyChangeResult::AlreadySlotted);
	}

	// --- ⭐ 真的没位置时，卡要掉 ---
	//
	// ⚠️ 在**单独一份**政策上做，免得搅乱上面那条主线。
	//
	// ⚠️⚠️ 2026-09-11 改写：原先用**外交卡**演示（古典共和有外交位、酋邦没有）——
	//    ⭐ 而内容表改版之后**一张外交卡都不剩**：外交卡的效果全要城邦与使者，
	//       本作没有那套系统，⭐⭐ 放进来就是又造一条"写着但不生效"的规则。
	//
	//    ⭐ 改用**经济位数量**演示同一件事：古典共和 2 个经济位，酋邦只有 1 个，
	//       ⚠️ 于是插满两张经济卡之后换过去，必然有一张无处可去。
	{
		FCivilizationPolicies Shrinking;
		XWPolicy::AdoptGovernment(TEXT("Gov.ClassicalRepublic"), Shrinking, Progress,
			Trees, Params);

		TArray<int32> EconomicSlots;
		for (int32 i = 0; i < Shrinking.SecularSlots.Num(); ++i)
		{
			if (Shrinking.SecularSlots[i].Type == EPolicySlotType::Economic)
			{
				EconomicSlots.Add(i);
			}
		}
		if (EconomicSlots.Num() < 2)
		{
			AddError(TEXT("古典共和应当有两个经济位"));
			return false;
		}

		FYields Rich;
		Rich.Set(EYieldType::Gold, 1000.0f);
		TestEqual(TEXT("★ 先把两个经济位都插上"),
			XWPolicy::SlotCard(TEXT("Card.UrbanPlanning"), EPolicyDomain::Secular,
				EconomicSlots[0], Shrinking, Progress, Trees, Rich, Params),
			EPolicyChangeResult::Ok);
		TestEqual(TEXT("★ 第二张也插上"),
			XWPolicy::SlotCard(TEXT("Card.GodKing"), EPolicyDomain::Secular,
				EconomicSlots[1], Shrinking, Progress, Trees, Rich, Params),
			EPolicyChangeResult::Ok);

		XWPolicy::AdoptGovernment(TEXT("Gov.Chiefdom"), Shrinking, Progress,
			Trees, Params);

		TestEqual(TEXT("★ 酋邦只有 2 个位"), Shrinking.SecularSlots.Num(), 2);

		// ⚠️ 酋邦是 1 军 1 经 —— ⭐ 两张经济卡里必然**掉一张**
		const int32 Kept =
			(Shrinking.IsCardSlotted(TEXT("Card.UrbanPlanning")) ? 1 : 0)
			+ (Shrinking.IsCardSlotted(TEXT("Card.GodKing")) ? 1 : 0);

		TestEqual(
			TEXT("★★ 真的无处可去的卡要掉 ——"
				 "这是换政体唯一的代价，不该悄悄替它留着"),
			Kept, 1);
	}

	// --- ⭐ 验收③：钱不够时换不了，且报得出**具体**原因 ---
	{
		Policies.FreeSwaps[(int32)EPolicyDomain::Secular] = 0;
		Policies.FreeSwaps[(int32)EPolicyDomain::Theological] = 0;

		FYields Broke;
		Broke.Set(EYieldType::Gold, 0.0f);
		Broke.Set(EYieldType::Faith, 1000.0f);

		// 找一个**已经插着卡**的经济位 —— 换掉它才要钱
		int32 Occupied = INDEX_NONE;
		for (int32 i = 0; i < Policies.SecularSlots.Num(); ++i)
		{
			if (!Policies.SecularSlots[i].Card.IsNone()
				&& Policies.SecularSlots[i].Type == EPolicySlotType::Economic)
			{
				Occupied = i;
				break;
			}
		}
		if (Occupied == INDEX_NONE)
		{
			AddError(TEXT("应当有一个插着卡的经济位"));
			return false;
		}

		const EPolicyChangeResult Result = XWPolicy::CanSlotCard(TEXT("Card.Ilkum"),
			EPolicyDomain::Secular, Occupied, Policies, Progress, Trees, Broke, Params);

		TestEqual(TEXT("★★ 没金币就换不了世俗卡"),
			Result, EPolicyChangeResult::NotEnoughCurrency);

		AddInfo(FString::Printf(TEXT("    换不了的原因：%s"),
			GetPolicyChangeResultName(Result)));

		// ⚠️ 而信仰满仓 —— 说明它查的确实是**这一套对应的**那种货币
		TestEqual(TEXT("★★ 信仰再多也换不了世俗卡 —— 两套货币不能串"),
			XWPolicy::CanSlotCard(TEXT("Card.Ilkum"), EPolicyDomain::Secular,
				Occupied, Policies, Progress, Trees, Broke, Params),
			EPolicyChangeResult::NotEnoughCurrency);

		// 真的插一次也要失败，且**不能**扣走信仰
		const float FaithBefore = Broke.Get(EYieldType::Faith);
		XWPolicy::SlotCard(TEXT("Card.Ilkum"), EPolicyDomain::Secular, Occupied,
			Policies, Progress, Trees, Broke, Params);
		TestEqual(TEXT("★★ 失败的换卡不能扣走任何东西"),
			Broke.Get(EYieldType::Faith), FaithBefore);
	}

	// --- ⭐⭐ 验收④：玩家只能改权重 ---
	{
		FCivilizationPolicies Fresh;
		XWPolicy::AdoptGovernment(TEXT("Gov.ClassicalRepublic"), Fresh, Progress,
			Trees, Params);

		// 不加干预时 AI 会挑谁
		XWPolicy::AutoFillSlots(Fresh, Progress, Trees);

		int32 EconomicSlot = INDEX_NONE;
		for (int32 i = 0; i < Fresh.SecularSlots.Num(); ++i)
		{
			if (Fresh.SecularSlots[i].Type == EPolicySlotType::Economic)
			{
				EconomicSlot = i;
				break;
			}
		}
		const FName Unbiased = Fresh.SecularSlots[EconomicSlot].Card;
		TestFalse(TEXT("★ AI 应当自己填上了经济位"), Unbiased.IsNone());

		// ⭐ 玩家把另一张经济卡的权重抬高
		FName Other;
		for (const FPolicyCardDef& Card : XWPolicy::GetPolicyCards())
		{
			if (Card.Slot == EPolicySlotType::Economic && Card.Id != Unbiased
				&& XWProgress::IsUnlocked(EUnlockType::PolicyCard, Card.Id,
					Progress, Trees))
			{
				Other = Card.Id;
				break;
			}
		}
		if (Other.IsNone())
		{
			AddError(TEXT("需要至少两张已解锁的经济卡才能验权重"));
			return false;
		}

		FCivilizationPolicies Biased;
		Biased.Influence.CardBias.Add(Other, 10.0f);
		XWPolicy::AdoptGovernment(TEXT("Gov.ClassicalRepublic"), Biased, Progress,
			Trees, Params);
		XWPolicy::AutoFillSlots(Biased, Progress, Trees);

		TestEqual(TEXT("★★ 抬高权重后 AI 应当改挑那一张 ——"
			"这是玩家唯一的介入方式（架构原则 7）"),
			Biased.SecularSlots[EconomicSlot].Card, Other);

		AddInfo(FString::Printf(TEXT("    不干预时 AI 挑「%s」，抬权重后挑「%s」"),
			*XWPolicy::FindCard(Unbiased)->DisplayName,
			*XWPolicy::FindCard(Other)->DisplayName));

		// ⚠️ 权重是**影响**不是**指令**：抬得再高，没解锁的卡也上不去
		FCivilizationPolicies Impossible;
		Impossible.Influence.CardBias.Add(TEXT("Card.Conscription"), 999.0f);
		XWPolicy::AdoptGovernment(TEXT("Gov.ClassicalRepublic"), Impossible, Progress,
			Trees, Params);
		XWPolicy::AutoFillSlots(Impossible, Progress, Trees);

		TestFalse(
			TEXT("★★ 权重再高也绕不过解锁 —— 影响不等于指令"),
			Impossible.IsCardSlotted(TEXT("Card.Conscription")));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 7. ⭐ 政体与政策卡：接进世界，走一段回合
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPolicyInWorldTest,
	"XW.Progress.PolicyInWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPolicyInWorldTest::RunTest(const FString& Parameters)
{
	FXWWorld World;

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

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilizationHandle Civ = Civs[0];

	// 建一座城，好让它有产出去推树
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3 && Index < CivData->People.Num(); ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}
		if (!World.FoundCityAt(Site, Civ, TEXT("政体测试城")).IsSet())
		{
			AddError(TEXT("建不了城"));
			return false;
		}
	}

	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		TestTrue(TEXT("★ 开局还没有政体"), CivData->Policies.Government.IsNone());
	}

	// --- 跑一段，看政体会不会自己立起来 ---
	int32 FirstGovernmentTurn = INDEX_NONE;
	for (int32 Turn = 0; Turn < 400; ++Turn)
	{
		World.AdvanceTurn();

		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (FirstGovernmentTurn == INDEX_NONE && !CivData->Policies.Government.IsNone())
		{
			FirstGovernmentTurn = Turn;
		}
	}

	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);

	TestTrue(TEXT("★★ 跑完 120 回合应当已经立了政体 ——"
		"没立就说明整条链路（研市政→解锁政体→AI 采用）断在某处"),
		!CivData->Policies.Government.IsNone());

	const FGovernmentDef* Gov = XWPolicy::FindGovernment(CivData->Policies.Government);
	if (!Gov)
	{
		AddError(TEXT("政体 id 不在表里"));
		return false;
	}

	TestEqual(TEXT("★★ 插槽数要和政体表对得上"),
		CivData->Policies.SecularSlots.Num(), Gov->GetTotalSlots());

	// ⭐ AI 应当把能填的位都填上了
	int32 FilledSecular = 0;
	for (const FPolicySlot& Slot : CivData->Policies.SecularSlots)
	{
		if (!Slot.Card.IsNone()) { ++FilledSecular; }
	}
	TestTrue(TEXT("★★ AI 应当自己插了卡 —— 一张都没插说明 AutoFill 没被调到"),
		FilledSecular > 0);

	// ⚠️ 插着的卡必须都是真解锁了的 —— 免得 AI 白嫖
	for (const FPolicySlot& Slot : CivData->Policies.SecularSlots)
	{
		if (Slot.Card.IsNone()) { continue; }
		TestTrue(
			FString::Printf(TEXT("★★ 插着的卡「%s」必须是解锁过的"),
				*Slot.Card.ToString()),
			XWProgress::IsUnlocked(EUnlockType::PolicyCard, Slot.Card,
				CivData->Progress, XWProgress::GetPlaceholderTrees()));
	}

	// ⚠️ 一张卡不能同时出现在两个位置上
	{
		TSet<FName> Seen;
		for (const FPolicySlot& Slot : CivData->Policies.SecularSlots)
		{
			if (Slot.Card.IsNone()) { continue; }
			TestFalse(
				FString::Printf(TEXT("★★ 卡「%s」被插了两次"), *Slot.Card.ToString()),
				Seen.Contains(Slot.Card));
			Seen.Add(Slot.Card);
		}
	}

	FString SlotLine;
	for (const FPolicySlot& Slot : CivData->Policies.SecularSlots)
	{
		SlotLine += FString::Printf(TEXT("[%s:%s] "),
			GetPolicySlotTypeName(Slot.Type),
			Slot.Card.IsNone() ? TEXT("空")
				: *XWPolicy::FindCard(Slot.Card)->DisplayName);
	}
	for (const FPolicySlot& Slot : CivData->Policies.TheologySlots)
	{
		SlotLine += FString::Printf(TEXT("[%s:%s] "),
			GetPolicySlotTypeName(Slot.Type),
			Slot.Card.IsNone() ? TEXT("空")
				: *XWPolicy::FindCard(Slot.Card)->DisplayName);
	}

	// ⚠️ 量一量这 120 回合到底攒了什么 ——
	//    "有没有立政体"这一条太容易绿了，绿了也说明不了树在往前走。
	{
		TArray<FCityHandle> CityHandles;
		World.GetCities().GetCitiesOf(Civ, CityHandles);

		int32 BuildingCount = 0;
		int32 QueueLength = 0;
		for (FCityHandle Handle : CityHandles)
		{
			TArray<FDistrictHandle> Ds;
			World.GetDistricts().GetDistrictsOf(Handle, Ds);
			for (FDistrictHandle D : Ds)
			{
				if (const FDistrict* District = World.GetDistricts().Find(D))
				{
					BuildingCount += District->Buildings.Num();
				}
			}
			if (const FCity* CityData = World.GetCities().Find(Handle))
			{
				QueueLength += CityData->ProductionQueue.Num();
			}
		}

		const FYields Income = World.ComputeCivilizationYields(Civ);

		// --- ⭐⭐ M3.7 的验收：建造系统必须真的在长跑里转 ---
		//
		// ⚠️ 这几条以前只是 AddInfo。改成断言，是因为这套东西**塌过一次**：
		//    没有 AI 下单时，这个文明 120 回合只有建城白送的宫殿一栋楼，
		//    信仰恒为 0，神学树永远打不开 —— 而当时 98 个测试全绿。
		TestTrue(TEXT("★★ AI 必须真的在建东西 —— 只有宫殿就说明没人下单"),
			BuildingCount > 1);
		TestTrue(
			TEXT("★★ 信仰产出必须 > 0 ——"
				 "没有圣地就没有神龛，神学树永远拿不到燃料"),
			Income.Get(EYieldType::Faith) > 0.0f);

		const int32 TheologyDone = CivData->Progress.CountResearched(
			EProgressTree::Theology, XWProgress::GetPlaceholderTrees());
		TestTrue(
			TEXT("★★ 400 回合内神学树必须研出节点 ——"
				 "它的钥匙「神秘主义」在市政树上，所以这一条同时验了"
				 "文化产出 → 市政树 → 神学树解锁 → 信仰有处可花 整条链"),
			TheologyDone > 0);

		TestTrue(
			TEXT("★★ 政体必须升级过 —— 一直停在酋邦说明市政树没真正推进"),
			CivData->Policies.Government != FName(TEXT("Gov.Chiefdom")));

		TestTrue(TEXT("★★ 神学信条位必须真的开出来过"),
			CivData->Policies.TheologySlots.Num() > 0);

		AddInfo(FString::Printf(
			TEXT("    400 回合后：建筑 %d 栋｜队列 %d 项｜"
				 "文化 %.1f/回合 信仰 %.1f/回合｜已研 科技%d 市政%d 神学%d"),
			BuildingCount, QueueLength,
			Income.Get(EYieldType::Culture), Income.Get(EYieldType::Faith),
			CivData->Progress.CountResearched(EProgressTree::Technology,
				XWProgress::GetPlaceholderTrees()),
			CivData->Progress.CountResearched(EProgressTree::Civic,
				XWProgress::GetPlaceholderTrees()),
			CivData->Progress.CountResearched(EProgressTree::Theology,
				XWProgress::GetPlaceholderTrees())));
	}

	AddInfo(FString::Printf(TEXT("    第 %d 回合立了政体，最终「%s」"),
		FirstGovernmentTurn, *Gov->DisplayName));
	AddInfo(FString::Printf(TEXT("    插槽：%s"), *SlotLine));
	AddInfo(FString::Printf(TEXT("    免费换卡余额：世俗 %d / 神学 %d"),
		CivData->Policies.FreeSwaps[(int32)EPolicyDomain::Secular],
		CivData->Policies.FreeSwaps[(int32)EPolicyDomain::Theological]));

	return true;
}



// ---------------------------------------------------------------------------
// 8. ⭐⭐ 三棵树对建造的约束力（M4.6 补漏）
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWProgressUnlockGateTest,
	"XW.Progress.UnlockGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWProgressUnlockGateTest::RunTest(const FString& Parameters)
{
	// ⚠️⚠️ 这个测试存在的理由：
	//
	//   在 M4.6 之前，EUnlockType::District / Building / BuildTrack
	//   在整个代码库里**除了取名字之外一次都没被查过**。
	//   三棵树全研出来了，却没有任何东西是"研出来才能建"的。
	//
	//   ⭐ 而当时 98 个测试全绿 —— 因为没有一个测试问过
	//      "**没**研出来的东西能不能建"。
	//      **只测正面路径的测试，挡不住"整条规则没接上"。**

	FXWWorld World;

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

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilizationHandle Civ = Civs[0];

	FCityHandle City;
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3 && Index < CivData->People.Num(); ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}
		City = World.FoundCityAt(Site, Civ, TEXT("解锁测试城"));
	}
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城"));
		return false;
	}

	// 撑起人口，免得被区域名额挡住而误判成"没解锁"
	{
		FCity* CityData = World.GetCities().Find(City);
		while (CityData->GetPopulation() < 12)
		{
			FPerson Person;
			Person.Name = TEXT("填充市民");
			Person.ReasonCapacity = 10.0f;
			Person.State = EPersonState::InCity;
			const FPersonHandle Handle =
				World.GetEntities().AddPerson(Civ, MoveTemp(Person));
			if (!Handle.IsSet()) { break; }
			World.GetCities().AddCitizen(City, Handle, World.GetEntities());
			CityData = World.GetCities().Find(City);
		}
		CityData->BaseHousing = 20.0f;
		CityData->Housing = 20.0f;
	}

	/** 找一块能放这种区域的地 */
	auto FindSite = [&World, City](EDistrictType Type, EBuildTrack Track)
	{
		const FCity* CityData = World.GetCities().Find(City);
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.CanPlaceDistrict(City, TileIndex, Type, Track)
				== EDistrictPlacementResult::Ok)
			{
				return TileIndex;
			}
		}
		return (int32)INDEX_NONE;
	};

	auto TryEnqueue = [&World, City](const FProductionItem& Item)
	{
		return XWProduction::CanEnqueue(City, Item, World.GetCities(),
			World.GetDistricts(), World.GetMap(), World.GetGrid(),
			World.DistrictParams, World.GetEntities(), World.GetTrees());
	};

	// --- ⭐⭐ 没研出来就建不了 ---
	{
		const int32 Site = FindSite(EDistrictType::Campus, EBuildTrack::Normal);
		if (Site == INDEX_NONE)
		{
			AddError(TEXT("找不到能放学院的地"));
			return false;
		}

		const FProductionItem Campus = XWProduction::MakeDistrictItem(
			EDistrictType::Campus, Site, EBuildTrack::Normal);

		TestEqual(
			TEXT("★★ 没研「书写」就建不了学院 ——"
				 "这一条不成立的话，整棵科技树对建造毫无约束力"),
			TryEnqueue(Campus), EProductionResult::NotUnlocked);

		// ⭐ 研出来之后就能建了
		FCivilization* Mutable = World.GetEntities().FindCivilization(Civ);
		Mutable->Progress.Researched.Add(TEXT("Tech.Pottery"));
		Mutable->Progress.Researched.Add(TEXT("Tech.Writing"));

		TestEqual(TEXT("★★ 研完「书写」之后学院就能建了"),
			TryEnqueue(Campus), EProductionResult::Ok);
	}

	// --- ⭐ 「没人解锁 = 不需要解锁」这条规则不能被这次改动破坏 ---
	{
		// 谷仓由「陶艺」解锁（已研）；纪念碑**没有任何节点解锁它**，
		// 所以它应当从第一回合就能建 —— 这正是 IsUnlocked 的核心规则。
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);

		FDistrictHandle CityCenter;
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (District && District->Type == EDistrictType::CityCenter)
			{
				CityCenter = Handle;
				break;
			}
		}
		if (!CityCenter.IsSet())
		{
			AddError(TEXT("找不到城市中心"));
			return false;
		}

		TestEqual(
			TEXT("★★ 纪念碑没有任何节点解锁它 —— 必须一开始就能建。"
				 "把「没人解锁」当成「永远锁着」会让游戏从第一回合就瘫痪"),
			TryEnqueue(XWProduction::MakeBuildingItem(TEXT("Monument"), CityCenter)),
			EProductionResult::Ok);
	}

	// --- ⭐⭐ 信仰的入口不能自己锁自己 ---
	{
		// ⚠️ 这是 M4.6 查出来的死锁：早先圣地挂在神学树上，
		//    而神学树烧信仰，信仰又只来自圣地里的神龛。
		//    照文明6 改成由科技树的「占星术」解锁之后才通。
		const FName Unlocker =
			World.GetTrees().FindUnlockingNode(EUnlockType::District, TEXT("HolySite"));

		const FProgressNode* Node = World.GetTrees().FindNode(Unlocker);
		if (!Node)
		{
			AddError(TEXT("圣地没有解锁节点 —— 那它会变成开局白送"));
			return false;
		}

		TestEqual(
			TEXT("★★ 圣地必须由**科技树**解锁 ——"
				 "挂在神学树上会形成「圣地←神学树←信仰←圣地」的死锁，"
				 "第一点信仰永远拿不到"),
			Node->Tree, EProgressTree::Technology);

		AddInfo(FString::Printf(TEXT("    圣地由「%s」（%s）解锁"),
			*Node->DisplayName, GetProgressTreeName(Node->Tree)));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 9. ⭐⭐ 文明衰落：时代倒退，神迹轨被锁
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWCivilizationDeclineTest,
	"XW.Progress.Decline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWCivilizationDeclineTest::RunTest(const FString& Parameters)
{
	// ⭐⭐ 这个测试是 M4.6 的核心验收。
	//
	//   L1-2 定的是「时代**可逆**」，而 M3.5 定的是「神迹轨由时代 + 神学树解锁」。
	//   两条合起来意味着一件很要紧的事：
	//
	//       **一个崩坏中的文明会失去建神迹的资格。**
	//
	//   ⚠️ 这件事光看代码看不出来 —— 时代会退是一处，神迹轨被锁是另一处，
	//      中间隔着解锁系统。只有真的把节点剥夺掉、再去排一个神迹项，
	//      才知道这条链是不是通的。
	//
	//   ⏳ 真正让文明丢节点的机制（崩坏 / 被夺）在 M6 之后。
	//      这里**人为制造**一次衰落。

	FXWWorld World;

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

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	const FCivilizationHandle Civ = Civs[0];

	FCityHandle City;
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		const FPerson* First = World.GetEntities().FindPerson(CivData->People[0]);
		const int32 Site = First->TileIndex;
		for (int32 Index = 1; Index < 3 && Index < CivData->People.Num(); ++Index)
		{
			World.PlacePersonAt(CivData->People[Index], Site);
		}
		City = World.FoundCityAt(Site, Civ, TEXT("衰落测试城"));
	}
	if (!City.IsSet())
	{
		AddError(TEXT("建不了城"));
		return false;
	}

	{
		FCity* CityData = World.GetCities().Find(City);
		while (CityData->GetPopulation() < 12)
		{
			FPerson Person;
			Person.Name = TEXT("填充市民");
			Person.ReasonCapacity = 10.0f;
			Person.State = EPersonState::InCity;
			const FPersonHandle Handle =
				World.GetEntities().AddPerson(Civ, MoveTemp(Person));
			if (!Handle.IsSet()) { break; }
			World.GetCities().AddCitizen(City, Handle, World.GetEntities());
			CityData = World.GetCities().Find(City);
		}
		CityData->BaseHousing = 20.0f;
		CityData->Housing = 20.0f;
	}

	// --- 先把这个文明推到鼎盛：三棵树全研完 ---
	{
		FCivilization* Mutable = World.GetEntities().FindCivilization(Civ);
		for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
		{
			TArray<FName> Ids;
			World.GetTrees().GetNodesOf((EProgressTree)TreeIndex, Ids);
			for (FName Id : Ids)
			{
				Mutable->Progress.Researched.Add(Id);
			}
		}
		XWProgress::RecomputeEra(Mutable->Progress, World.GetTrees(),
			World.ProgressParams);
	}

	auto FindMiracleSite = [&World, City]()
	{
		const FCity* CityData = World.GetCities().Find(City);
		for (int32 TileIndex : CityData->OwnedTiles)
		{
			if (World.CanPlaceDistrict(City, TileIndex, EDistrictType::DivineCloister,
				EBuildTrack::Miracle) == EDistrictPlacementResult::Ok)
			{
				return TileIndex;
			}
		}
		return (int32)INDEX_NONE;
	};

	const int32 MiracleSite = FindMiracleSite();
	if (MiracleSite == INDEX_NONE)
	{
		AddError(TEXT("找不到能放神迹区域的地"));
		return false;
	}

	const FProductionItem MiracleItem = XWProduction::MakeDistrictItem(
		EDistrictType::DivineCloister, MiracleSite, EBuildTrack::Miracle);

	auto TryMiracle = [&World, City, &MiracleItem]()
	{
		return XWProduction::CanEnqueue(City, MiracleItem, World.GetCities(),
			World.GetDistricts(), World.GetMap(), World.GetGrid(),
			World.DistrictParams, World.GetEntities(), World.GetTrees());
	};

	// --- 鼎盛期：神迹轨是开着的 ---
	int32 PeakEra = 0;
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		PeakEra = CivData->Progress.Era;

		TestTrue(TEXT("★ 三棵树研完之后时代应当推上去了"), PeakEra > 0);

		TestTrue(TEXT("★★ 鼎盛期神迹轨必须是开着的 ——"
			"它要是本来就锁着，后面那条「衰落后被锁」就什么都没验到"),
			XWProgress::IsUnlocked(EUnlockType::BuildTrack, TEXT("Miracle"),
				CivData->Progress, World.GetTrees()));

		TestEqual(TEXT("★★ 鼎盛期应当排得进神迹项"),
			TryMiracle(), EProductionResult::Ok);

		AddInfo(FString::Printf(TEXT("    鼎盛：时代 %d，已研 %d 个节点，神迹轨开着"),
			PeakEra, CivData->Progress.Researched.Num()));
	}

	// --- ⭐⭐ 人为制造一次衰落：把神学树的后半截剥夺掉 ---
	{
		FCivilization* Mutable = World.GetEntities().FindCivilization(Civ);

		// ⚠️ 连「神迹建造」一起剥夺 —— 这正是"文明忘了怎么造神迹"
		TArray<FName> TheologyIds;
		World.GetTrees().GetNodesOf(EProgressTree::Theology, TheologyIds);
		for (FName Id : TheologyIds)
		{
			Mutable->Progress.Researched.Remove(Id);
		}

		// 市政树也剥一半，让时代掉得更明显
		TArray<FName> CivicIds;
		World.GetTrees().GetNodesOf(EProgressTree::Civic, CivicIds);
		for (int32 Index = CivicIds.Num() / 2; Index < CivicIds.Num(); ++Index)
		{
			Mutable->Progress.Researched.Remove(CivicIds[Index]);
		}

		// ⚠️⚠️ **科技树也要剥**（M7.4 补）——
		//
		//   ⭐ 这条测试原先只剥神学树 + 半棵市政树就够了，
		//      ⚠️ 因为那时**科技树最高只到古典（时代 1）**，
		//         时代的天花板是由另外两棵树顶起来的。
		//   ⭐⭐ M7.4 把防御链补到了**未来时代（8）**，
		//      ⚠️ 于是不剥科技树的话 `HighestOwned` 恒为 8，时代**纹丝不动** ——
		//         测试当场变红。
		//   ⭐ 那不是回归，是这条测试**藏着一个"科技树很短"的假设**，
		//      ⚠️ 而那个假设现在不成立了。
		TArray<FName> TechIds;
		World.GetTrees().GetNodesOf(EProgressTree::Technology, TechIds);
		for (int32 Index = TechIds.Num() / 2; Index < TechIds.Num(); ++Index)
		{
			Mutable->Progress.Researched.Remove(TechIds[Index]);
		}

		const bool bEraChanged = XWProgress::RecomputeEra(Mutable->Progress,
			World.GetTrees(), World.ProgressParams);

		TestTrue(TEXT("★★ 剥夺节点之后 RecomputeEra 必须报告时代变了"), bEraChanged);
	}

	// --- 衰落之后：时代退了，神迹轨锁上了 ---
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);

		TestTrue(
			FString::Printf(TEXT("★★ 时代必须**倒退**（%d → %d）——"
				"这是 L1-2「时代可逆」唯一的落地证据"),
				PeakEra, CivData->Progress.Era),
			CivData->Progress.Era < PeakEra);

		TestFalse(
			TEXT("★★ 神迹轨必须被锁上 ——"
				 "一个崩坏中的文明会**失去建神迹的资格**"),
			XWProgress::IsUnlocked(EUnlockType::BuildTrack, TEXT("Miracle"),
				CivData->Progress, World.GetTrees()));

		TestEqual(
			TEXT("★★ 而且要真的排不进去 ——"
				 "「解锁标记变了」和「队列真的拒绝」是两回事，必须都验"),
			TryMiracle(), EProductionResult::NotUnlocked);

		// ⭐ AI 也不该再去排它
		FBuildInfluence Influence;
		Influence.TrackBias[(int32)EBuildTrack::Miracle] = 999.0f;   // 使劲怂恿它

		FProductionItem Planned;
		if (XWBuild::PlanNextItem(City, World, Influence, Planned))
		{
			TestNotEqual(
				TEXT("★★ 权重开到 999 也不该让 AI 排神迹轨 —— 影响不等于指令"),
				Planned.Track, EBuildTrack::Miracle);
		}

		AddInfo(FString::Printf(
			TEXT("    衰落：时代 %d → %d，已研 %d 个节点，神迹轨已锁（%s）"),
			PeakEra, CivData->Progress.Era,
			CivData->Progress.Researched.Num(),
			GetProductionResultName(TryMiracle())));
	}

	// --- ⭐ 重新研回来之后要能恢复 ---
	{
		FCivilization* Mutable = World.GetEntities().FindCivilization(Civ);

		TArray<FName> TheologyIds;
		World.GetTrees().GetNodesOf(EProgressTree::Theology, TheologyIds);
		for (FName Id : TheologyIds)
		{
			Mutable->Progress.Researched.Add(Id);
		}
		XWProgress::RecomputeEra(Mutable->Progress, World.GetTrees(),
			World.ProgressParams);

		TestEqual(
			TEXT("★★ 重新研回来之后神迹轨要能再开 ——"
				 "衰落必须是**可逆**的，否则一次崩坏就是永久判死刑"),
			TryMiracle(), EProductionResult::Ok);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
