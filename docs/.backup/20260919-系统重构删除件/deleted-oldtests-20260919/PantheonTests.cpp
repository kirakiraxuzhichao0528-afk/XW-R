// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenerator.h"
#include "Entity/GodRegistry.h"
#include "World/Pantheon.h"
#include "World/XWWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 神实体 + 途径 + 星空谱（M6.1）
 * ============================================================================
 *
 * ⭐⭐ 最要紧的一条：**神是一等实体，不是文明的一个字段**（L1-0）。
 *
 *   文明灭亡 → 神**还在**，只是变成无主 → 可被新诞生的文明重新信奉。
 *   ⚠️ 这条循环不成立的话，"300 回合后期始终有新变量入场"就没了来源。
 *
 * ⭐ 第二条：**星空谱的关系固定、方位每局随机**（2026-09-01 用户定）。
 *   位置全固定的话，每一局外神到达的顺序都一样，
 *   那张星图就退化成了一张背景图。
 * ============================================================================
 */

namespace XWPantheonTest
{
	static void Build(FXWWorld& World, int32 Seed = 20260901)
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

	static FGodHandle FindByName(const FXWWorld& World, const FString& Name)
	{
		FGodHandle Result;
		World.GetGods().ForEachGod(
			[&Result, &Name](FGodHandle Handle, const FGod& God)
			{
				if (!Result.IsSet() && God.Name == Name) { Result = Handle; }
			});
		return Result;
	}
}


// ---------------------------------------------------------------------------
// 1. ⭐ 途径内容表
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPathwayTableTest,
	"XW.Pantheon.Pathways",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPathwayTableTest::RunTest(const FString& Parameters)
{
	const TArray<FPathwayDef>& All = XWPantheonContent::GetPathways();

	// ⭐⭐ M6.6-R 起，**内容表里的神全都从宇宙来** ——
	//    ⚠️ 「起始神」这个词退休了：那八位不是起始的，是**最先到的八位**。
	//    ⭐ 于是「谁在场上」不再是内容表说了算，而是 `CreatePantheon` 决定的；
	//       ⚠️ 这里该断言的只剩**内容配全了没有**。
	int32 Authored = 0;
	int32 Stubs = 0;
	for (const FPathwayDef& Def : All)
	{
		(Def.bContentStub ? Stubs : Authored) += 1;
	}

	TestTrue(TEXT("★ 配全内容的途径应当不少于最初那八条"), Authored >= 8);
	TestTrue(TEXT("★ 表里还有⏳只配了名字的占位途径"), Stubs > 0);
	AddInfo(FString::Printf(TEXT("    途径 %d 条：配全 %d，⏳ 占位 %d"),
		All.Num(), Authored, Stubs));

	FString Line;
	for (const FPathwayDef& Def : All)
	{
		Line += FString::Printf(TEXT("%s(%s) "), *Def.DisplayName, *Def.GodName);
	}
	AddInfo(FString::Printf(TEXT("    途径：%s"), *Line));

	// --- ⚠️⚠️ 莎布不在名单里（用户定：她有自己的位置与天使之王亚当）---
	for (const FPathwayDef& Def : All)
	{
		TestFalse(
			TEXT("★★ 莎布·尼古拉斯**不该**在起始神名单里 ——"
				 "她在世界观里有自己的位置，也有自己的天使之王亚当"),
			Def.GodName.Contains(TEXT("莎布")));
	}

	// --- ⚠️ 三柱神也不在文明神名单里 ---
	//
	//   ⭐ 他们各自是一整套机制：阿撒托斯是响动的终点、
	//      奈亚是社交推理、犹格是玩家自己。
	for (const FPathwayDef& Def : All)
	{
		const bool bPillar = Def.GodName.Contains(TEXT("阿撒托斯"))
			|| Def.GodName.Contains(TEXT("奈亚"))
			|| Def.GodName.Contains(TEXT("犹格"));

		TestFalse(
			FString::Printf(
				TEXT("★★ 三柱神不该是某个文明的神（%s）——"
					 "他们各自是一整套机制"),
				*Def.GodName),
			bPillar);
	}

	// --- ⭐ 每条途径的 8 个序列都要有名字 ---
	for (const FPathwayDef& Def : All)
	{
		for (int32 Index = 0; Index < (int32)ESequenceRank::Num; ++Index)
		{
			TestFalse(
				FString::Printf(TEXT("★ 途径「%s」的第 %d 级应当有称号"),
					*Def.DisplayName, Index),
				Def.Ranks[Index].Title.IsEmpty());
		}

		// ⭐ 途径专属被动从**圣者**起才有 —— 之前只是数值成长
		TestFalse(
			FString::Printf(TEXT("★ 途径「%s」的圣者级应当有专属被动"),
				*Def.DisplayName),
			Def.Ranks[(int32)ESequenceRank::Saint].Signature.IsEmpty());
		TestTrue(
			FString::Printf(TEXT("★ 途径「%s」的初阶不该有专属被动"),
				*Def.DisplayName),
			Def.Ranks[(int32)ESequenceRank::LowExtraordinary].Signature.IsEmpty());
	}

	// --- ⭐ 能力逐级递进 ---
	for (const FPathwayDef& Def : All)
	{
		float Last = -1.0f;
		for (int32 Index = (int32)ESequenceRank::LowExtraordinary;
			Index <= (int32)ESequenceRank::AngelKing; ++Index)
		{
			const float Value = Def.Ranks[Index].ReasonCapacityBonus;
			TestTrue(
				FString::Printf(TEXT("★ 途径「%s」的理性上限加成应当逐级递增"),
					*Def.DisplayName),
				Value > Last);
			Last = Value;
		}
	}

	// --- ⭐ 设计好的关系里提到的神，都要在名单里 ---
	{
		TSet<FString> Known;
		for (const FPathwayDef& Def : All) { Known.Add(Def.GodName); }

		for (const FPantheonRelation& Relation : XWPantheonContent::GetRelations())
		{
			TestTrue(
				FString::Printf(TEXT("★★ 关系里的「%s」必须在起始神名单里 ——"
					"打错字的话这条关系会**静悄悄地不生效**"), *Relation.A),
				Known.Contains(Relation.A));
			TestTrue(
				FString::Printf(TEXT("★★ 关系里的「%s」必须在起始神名单里"),
					*Relation.B),
				Known.Contains(Relation.B));
		}

		AddInfo(FString::Printf(TEXT("    设计好的神谱关系 %d 条"),
			XWPantheonContent::GetRelations().Num()));
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. ⭐⭐ 神是一等实体：文明灭亡后它还在
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWGodEntityTest,
	"XW.Pantheon.GodEntity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWGodEntityTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWPantheonTest::Build(World);

	// --- ⭐⭐ 在场的神 vs 场外的神（M6.6）---
	//
	//   ⚠️ 「造了几位」不再等于「场上有几位」——
	//   ⭐ 场外那批也是**真的神实体**（它们在星图上有坐标、正在逼近），
	//      只是 `Presence == Beyond`。
	{
		int32 OnField = 0;
		int32 Beyond = 0;
		World.GetGods().ForEachGod(
			[&OnField, &Beyond](FGodHandle, const FGod& God)
			{
				(God.Presence == EGodPresence::Beyond ? Beyond : OnField) += 1;
			});

		// ⭐ 场上的神 = 文明数 + 犹格（M6.6-R）——
		//    ⚠️ 「起始八位全在场」那条已经不成立了：所有神都从宇宙来，
		//       ⭐ 直开局只把与文明数相等的那几位拉到天上。
		const int32 CivCount = World.GetEntities().GetCivilizationCount();
		TestEqual(TEXT("★ 场上的神 = 文明数 + 犹格"), OnField, CivCount + 1);
		TestTrue(TEXT("★⭐ 场外应当真的有一批还没降临的外神 —— "
			"⚠️ M6.6 之前「地图之外」是空的"), Beyond > 0);

		AddInfo(FString::Printf(TEXT("    神共 %d 位：场上 %d，⭐ 场外 %d"),
			World.GetGods().Num(), OnField, Beyond));
	}

	// --- ⭐ 犹格是玩家自己，且钉在原点 ---
	{
		const FGodHandle Yog = World.GetGods().FindPlayerGod();
		if (!Yog.IsSet())
		{
			AddError(TEXT("找不到犹格"));
			return false;
		}

		const FGod* God = World.GetGods().Find(Yog);
		TestTrue(TEXT("★ 犹格应当在星图**原点**"),
			God->PantheonPosition.IsNearlyZero());
		TestEqual(TEXT("★ 玩家的神是能对话的（古神）"),
			God->State, EGodState::Elder);
	}

	// --- ⭐ 文明与神双向绑定 ---
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);

	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		if (!CivData->God.IsSet()) { continue; }

		const FGod* God = World.GetGods().Find(CivData->God);
		if (!God)
		{
			AddError(TEXT("★★ 文明指向了一位不存在的神"));
			return false;
		}

		TestEqual(TEXT("★★ 绑定必须是双向的 —— 神也要知道谁在信它"),
			God->BelieverCivilization, Civ);
		TestEqual(TEXT("★ 途径跟着神走（神:途径:文明 = 1:1:1）"),
			CivData->Pathway, God->Pathway);
	}

	// --- ⭐⭐ 文明灭亡 → 神还在，只是变成无主 ---
	{
		const FCivilizationHandle Doomed = Civs[0];
		const FGodHandle ItsGod = World.GetGods().FindGodOf(Doomed);
		if (!ItsGod.IsSet())
		{
			AddError(TEXT("这个文明没有神，测不到"));
			return false;
		}

		const int32 GodsBefore = World.GetGods().Num();

		World.GetGods().OnCivilizationLost(Doomed);

		TestEqual(
			TEXT("★★ 文明灭亡后神的数量**不该变** —— 神是一等实体，不是文明的字段"),
			World.GetGods().Num(), GodsBefore);

		const FGod* God = World.GetGods().Find(ItsGod);
		TestTrue(
			TEXT("★★ 那位神应当变成**无主** —— 等着被新诞生的文明重新信奉。"
				 "这条循环是「后期始终有新变量入场」的唯一来源"),
			God && God->IsUnclaimed());

		TArray<FGodHandle> Unclaimed;
		World.GetGods().GetUnclaimedGods(Unclaimed);
		TestTrue(TEXT("★ 无主神列表里应当有它"), Unclaimed.Contains(ItsGod));

		// --- ⭐ 无主的神能被重新信奉 ---
		if (Civs.Num() > 1)
		{
			// 先把新信徒原来那位解绑
			const FGodHandle Previous = World.GetGods().FindGodOf(Civs[1]);
			if (Previous.IsSet())
			{
				World.GetGods().BindToCivilization(Previous, FCivilizationHandle(),
					World.GetEntities());
			}

			TestTrue(
				TEXT("★★ 无主的神能被新文明重新信奉"),
				World.GetGods().BindToCivilization(ItsGod, Civs[1],
					World.GetEntities()));

			TestEqual(TEXT("★ 绑定之后它就不再无主了"),
				World.GetGods().Find(ItsGod)->BelieverCivilization, Civs[1]);
		}
	}

	// --- ⚠️ 一位神不能有两个信徒 ---
	{
		const FGodHandle Taken = World.GetGods().FindGodOf(Civs[1]);
		if (Taken.IsSet() && Civs.Num() > 2)
		{
			TestFalse(
					TEXT("★★ 一位神不能同时被**两个文明**信奉 —— L1-0 的硬规则。"
					 "⚠️ 说的是绑定关系 1:1，不是「只能有一个信徒」："
					 "信徒是那个文明里的所有人，一条途径上可以有很多人"),
				World.GetGods().BindToCivilization(Taken, Civs[2],
					World.GetEntities()));
		}
	}

	// --- ⭐⭐ 活着的神数 = 天使之王的全球上限（L5-1）---
	{
		const int32 Living = World.GetGods().CountLivingGods();
		AddInfo(FString::Printf(
			TEXT("    活着的神 %d 位 → ⭐ 天使之王的**理论上限** %d"
				 "（⚠️ 实际不会有这么多 —— 真正的约束是响动，M6.4）"),
			Living, Living));
		TestEqual(TEXT("★ 活着且在场的神 = 文明数 + 犹格"),
			Living, World.GetEntities().GetCivilizationCount() + 1);
	}

	return true;
}


// ---------------------------------------------------------------------------
// 3. ⭐⭐ 星空谱：关系固定、方位每局随机
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPantheonLayoutTest,
	"XW.Pantheon.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPantheonLayoutTest::RunTest(const FString& Parameters)
{
	FXWWorld World;
	XWPantheonTest::Build(World, 20260901);

	const FPantheonParams& Params = World.PantheonParams;

	// --- ⭐ 设计好的相邻对，必须真的近；拉远对，必须真的远 ---
	{
		FString Report;
		for (const FPantheonRelation& Relation : XWPantheonContent::GetRelations())
		{
			const FGodHandle A = XWPantheonTest::FindByName(World, Relation.A);
			const FGodHandle B = XWPantheonTest::FindByName(World, Relation.B);
			if (!A.IsSet() || !B.IsSet()) { continue; }

			const FGod* GodA = World.GetGods().Find(A);
			const FGod* GodB = World.GetGods().Find(B);
			// ⭐⭐ 量的是**方位**，不是直线距离（M6.6-R）——
			//    ⚠️ 外神被推到半径 320 之后，直线距离量的是"它还有多远到"，
			//       ⭐ 而这里要问的是"它和谁是同类"。
			const float Distance =
				XWPantheon::GetSeparation(*GodA, *GodB, Params);

			Report += FString::Printf(TEXT("%s↔%s %.0f%s  "),
				*Relation.A, *Relation.B, Distance,
				Relation.bNear ? TEXT("(近)") : TEXT("(远)"));

			if (Relation.bNear)
			{
				TestTrue(
					FString::Printf(
						TEXT("★★ 「%s ↔ %s」是设计好的相邻对，距离 %.0f "
							 "应当明显小于拉远对的 %.0f"),
						*Relation.A, *Relation.B, Distance, Params.FarDistance),
					Distance < Params.FarDistance * 0.6f);
			}
			else
			{
				TestTrue(
					FString::Printf(
						TEXT("★★ 「%s ↔ %s」是**刻意拉远**的，距离 %.0f "
							 "应当明显大于相邻对的 %.0f"),
						*Relation.A, *Relation.B, Distance, Params.NearDistance),
					Distance > Params.NearDistance * 1.8f);
			}
		}
		AddInfo(FString::Printf(TEXT("    星图上的设计关系：%s"), *Report));
	}

	// --- ⚠️ 谁都不该挤在一起 ---
	{
		TArray<FGodHandle> All;
		World.GetGods().GetAllGods(All);

		float Closest = FLT_MAX;
		for (int32 A = 0; A < All.Num(); ++A)
		{
			for (int32 B = A + 1; B < All.Num(); ++B)
			{
				const FGod* GodA = World.GetGods().Find(All[A]);
				const FGod* GodB = World.GetGods().Find(All[B]);

				// ⚠️ 犹格钉在原点，它和别人的距离不受最小间距约束
				if (GodA->bIsPlayerGod || GodB->bIsPlayerGod) { continue; }

				Closest = FMath::Min(Closest,
					FVector::Dist(GodA->PantheonPosition, GodB->PantheonPosition));
			}
		}

		AddInfo(FString::Printf(TEXT("    最近的两位神相距 %.1f（最小间距 %.0f）"),
			Closest, Params.MinSeparation));

		TestTrue(TEXT("★ 神不该挤成一团"), Closest > Params.MinSeparation * 0.5f);
	}

	// --- ⭐⭐ 同种子必出同一张星图（可复现是项目底线）---
	{
		FXWWorld Same;
		XWPantheonTest::Build(Same, 20260901);

		bool bIdentical = true;
		World.GetGods().ForEachGod(
			[&](FGodHandle Handle, const FGod& God)
			{
				const FGod* Other = Same.GetGods().Find(Handle);
				if (!Other || !Other->PantheonPosition.Equals(God.PantheonPosition, 0.01f))
				{
					bIdentical = false;
				}
			});

		TestTrue(
			TEXT("★★ 同种子必须出同一张星图 —— 可复现是整个项目的底线"),
			bIdentical);
	}

	// --- ⭐⭐ **不同种子必须出不同的星图** ---
	//
	//   ⚠️ 用户定的就是这一条：位置全固定的话，
	//      每一局外神到达的顺序都一样，那张星图就退化成了背景图。
	{
		FXWWorld Other;
		XWPantheonTest::Build(Other, 19990101);

		float MaxShift = 0.0f;
		World.GetGods().ForEachGod(
			[&](FGodHandle Handle, const FGod& God)
			{
				if (God.bIsPlayerGod) { return; }   // 犹格永远在原点
				if (const FGod* Twin = Other.GetGods().Find(Handle))
				{
					MaxShift = FMath::Max(MaxShift,
						FVector::Dist(Twin->PantheonPosition, God.PantheonPosition));
				}
			});

		AddInfo(FString::Printf(TEXT("    换个种子，神的位置最多挪了 %.1f"), MaxShift));

		TestTrue(
			TEXT("★★ 换个种子星图必须**不一样** ——"
				 "位置全固定的话，每一局外神到达的顺序都相同，"
				 "那张星图就退化成了一张背景图"),
			MaxShift > Params.MinSeparation);
	}

	// --- ⭐⭐ 犹格万能兼容：与任何神的耦合度恒为 1 ---
	{
		const FGod* Yog = World.GetGods().Find(World.GetGods().FindPlayerGod());

		float Lowest = 1.0f;
		World.GetGods().ForEachGod(
			[&](FGodHandle, const FGod& God)
			{
				if (God.bIsPlayerGod) { return; }
				Lowest = FMath::Min(Lowest,
					XWPantheon::GetCoupling(*Yog, God, Params));
			});

		TestEqual(
			TEXT("★★ 犹格与**任何**神的耦合度恒为 1 —— 万能兼容（L4-3）。"
				 "它在原点只保证「不远」，保证不了正好是 1，所以要显式给"),
			Lowest, 1.0f);

		// ⭐ 于是玩家收编任何神的信徒都不会引发疯狂
		World.GetGods().ForEachGod(
			[&](FGodHandle, const FGod& God)
			{
				if (God.bIsPlayerGod) { return; }
				TestFalse(
					FString::Printf(TEXT("★★ 玩家收编「%s」的信徒不该引发疯狂"),
						*God.Name),
					XWPantheon::WouldMadden(*Yog, God, Params));
			});
	}

	// --- ⭐ 而神与神之间**是有远近的** ---
	{
		const FGodHandle A = XWPantheonTest::FindByName(World, TEXT("克苏鲁"));
		const FGodHandle B = XWPantheonTest::FindByName(World, TEXT("达贡"));
		const FGodHandle C = XWPantheonTest::FindByName(World, TEXT("哈斯塔"));

		if (A.IsSet() && B.IsSet() && C.IsSet())
		{
			const FGod* Cthulhu = World.GetGods().Find(A);
			const float Near = XWPantheon::GetCoupling(
				*Cthulhu, *World.GetGods().Find(B), Params);
			const float Far = XWPantheon::GetCoupling(
				*Cthulhu, *World.GetGods().Find(C), Params);

			AddInfo(FString::Printf(
				TEXT("    耦合度：克苏鲁↔达贡 %.2f（臣属）｜克苏鲁↔哈斯塔 %.2f（宿敌）"),
				Near, Far));

			TestTrue(
				TEXT("★★ 臣属之间的耦合度必须高于宿敌之间 ——"
					 "否则「跨谱系容纳会半疯」就没有任何依据"),
				Near > Far);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
