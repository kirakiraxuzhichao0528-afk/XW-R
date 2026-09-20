// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonFactory.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 实体基础设施的测试
 * ============================================================================
 *
 * 这一层的两条命脉：
 *   ① 句柄在人死后必须失效，绝不能静默指向后来占用同一槽位的另一个人
 *   ② 序列名额是硬约束，**不可能**被突破 —— 它是核心战略循环的天花板
 * ============================================================================
 */

namespace XWEntityTest
{
	static FCivilizationHandle MakeCiv(FEntityRegistry& Registry, const TCHAR* Name)
	{
		FCivilization Civ;
		Civ.Name = Name;
		return Registry.AddCivilization(MoveTemp(Civ));
	}

	static FPersonHandle MakePerson(FEntityRegistry& Registry,
		FCivilizationHandle Civ, const TCHAR* Name, ESequenceRank Rank = ESequenceRank::Mortal)
	{
		FPerson Person;
		Person.Name = Name;
		Person.Rank = Rank;
		return Registry.AddPerson(Civ, MoveTemp(Person));
	}
}


// ---------------------------------------------------------------------------
// 1. 句柄：死后失效，槽位复用不串号
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWHandleStabilityTest,
	"XW.Entity.HandleStability",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWHandleStabilityTest::RunTest(const FString& Parameters)
{
	FEntityRegistry Registry;
	const FCivilizationHandle Civ = XWEntityTest::MakeCiv(Registry, TEXT("测试文明"));

	// --- 默认构造的句柄必须无效 ---
	TestNull(TEXT("默认句柄不应解引用到任何人"),
		Registry.FindPerson(FPersonHandle()));

	// --- 基本增删查 ---
	const FPersonHandle A = XWEntityTest::MakePerson(Registry, Civ, TEXT("甲"));
	TestTrue(TEXT("新建的人应能找到"), Registry.FindPerson(A) != nullptr);
	TestEqual(TEXT("人数应为 1"), Registry.GetPersonCount(), 1);

	TestTrue(TEXT("移除应成功"), Registry.RemovePerson(A));
	TestNull(TEXT("移除后旧句柄应失效"), Registry.FindPerson(A));
	TestEqual(TEXT("人数应回到 0"), Registry.GetPersonCount(), 0);

	// --- ★ 核心：槽位复用后，旧句柄绝不能指向新人 ---
	// 这是整个句柄系统存在的理由。裸索引在这里会静默串号，
	// 表现为"某个角色的记忆错乱了"，且不报任何错。
	const FPersonHandle B = XWEntityTest::MakePerson(Registry, Civ, TEXT("乙"));

	TestEqual(TEXT("新人应复用刚空出来的槽位"), B.Index, A.Index);
	TestNotEqual(TEXT("但世代号必须不同"), B.Generation, A.Generation);
	TestNull(TEXT("★ 旧句柄绝不能解引用到新人"), Registry.FindPerson(A));

	if (const FPerson* PersonB = Registry.FindPerson(B))
	{
		TestEqual(TEXT("新句柄应指向新人"), PersonB->Name, FString(TEXT("乙")));
	}

	// --- 重复移除应干净地失败 ---
	TestFalse(TEXT("移除已失效的句柄应返回 false"), Registry.RemovePerson(A));

	// --- 多轮复用：世代号必须持续递增，不会绕回 ---
	FPersonHandle Last = B;
	for (int32 Round = 0; Round < 20; ++Round)
	{
		Registry.RemovePerson(Last);
		const FPersonHandle Next = XWEntityTest::MakePerson(Registry, Civ, TEXT("丙"));

		if (Registry.FindPerson(Last) != nullptr)
		{
			AddError(FString::Printf(TEXT("第 %d 轮复用后旧句柄仍然有效"), Round));
			return false;
		}
		Last = Next;
	}

	return true;
}


// ---------------------------------------------------------------------------
// 2. 双向引用一致性
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWEntityLinkageTest,
	"XW.Entity.Linkage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEntityLinkageTest::RunTest(const FString& Parameters)
{
	FEntityRegistry Registry;
	const FCivilizationHandle CivA = XWEntityTest::MakeCiv(Registry, TEXT("甲国"));
	const FCivilizationHandle CivB = XWEntityTest::MakeCiv(Registry, TEXT("乙国"));

	const FPersonHandle P1 = XWEntityTest::MakePerson(Registry, CivA, TEXT("一"));
	const FPersonHandle P2 = XWEntityTest::MakePerson(Registry, CivA, TEXT("二"));
	const FPersonHandle P3 = XWEntityTest::MakePerson(Registry, CivB, TEXT("三"));

	// --- 人知道自己属于谁 ---
	TestTrue(TEXT("人应记录自己的文明"),
		Registry.FindPerson(P1)->Civilization == CivA);
	TestTrue(TEXT("人应记录自己的文明"),
		Registry.FindPerson(P3)->Civilization == CivB);

	// --- 文明知道自己有谁 ---
	TestEqual(TEXT("甲国应有 2 人"), Registry.FindCivilization(CivA)->People.Num(), 2);
	TestEqual(TEXT("乙国应有 1 人"), Registry.FindCivilization(CivB)->People.Num(), 1);

	// --- 人死后必须从文明名单里摘掉 ---
	// 不摘的话名单里会留下失效句柄，遍历时到处是 nullptr
	Registry.RemovePerson(P2);
	TestEqual(TEXT("甲国应剩 1 人"), Registry.FindCivilization(CivA)->People.Num(), 1);
	TestFalse(TEXT("死者不应还留在名单里"),
		Registry.FindCivilization(CivA)->People.Contains(P2));

	// --- 文明灭亡时，它的人一起没了 ---
	Registry.RemoveCivilization(CivA);
	TestNull(TEXT("文明灭亡后其成员也应消失"), Registry.FindPerson(P1));
	TestNull(TEXT("文明本身应消失"), Registry.FindCivilization(CivA));

	// 另一个文明不受影响
	TestTrue(TEXT("其他文明不应受影响"), Registry.FindPerson(P3) != nullptr);
	TestEqual(TEXT("总人数应只剩 1"), Registry.GetPersonCount(), 1);

	// --- 往失效的文明里加人应失败 ---
	TestFalse(TEXT("往已灭亡的文明加人应失败"),
		XWEntityTest::MakePerson(Registry, CivA, TEXT("幽灵")).IsSet());

	return true;
}


// ---------------------------------------------------------------------------
// 3. ★ 序列名额是硬约束
// ---------------------------------------------------------------------------
/**
 * 名额破了，「全球天使之王的数量上限 = 当前存在的神的数量」这条推论就不成立，
 * 而那正是核心战略循环的硬天花板 —— 整个玩法会塌。
 * 所以这里要从各个角度确认它**不可能**被突破。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWSequenceQuotaTest,
	"XW.Entity.SequenceQuota",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWSequenceQuotaTest::RunTest(const FString& Parameters)
{
	FEntityRegistry Registry;
	const FCivilizationHandle Civ = XWEntityTest::MakeCiv(Registry, TEXT("测试文明"));

	// --- 名额表本身 ---
	TestEqual(TEXT("圣者名额应为 4"), GetSequenceQuota(ESequenceRank::Saint), 4);
	TestEqual(TEXT("天使名额应为 2"), GetSequenceQuota(ESequenceRank::Angel), 2);
	TestEqual(TEXT("天使之王名额应为 1"), GetSequenceQuota(ESequenceRank::AngelKing), 1);
	TestEqual(TEXT("凡人不应有名额限制"), GetSequenceQuota(ESequenceRank::Mortal), 0);
	TestEqual(TEXT("高阶非凡者不应有名额限制"),
		GetSequenceQuota(ESequenceRank::HighExtraordinary), 0);

	// --- 无名额限制的序列可以无限多 ---
	for (int32 Index = 0; Index < 30; ++Index)
	{
		const FPersonHandle Handle = XWEntityTest::MakePerson(
			Registry, Civ, TEXT("非凡者"), ESequenceRank::HighExtraordinary);
		if (!Handle.IsSet())
		{
			AddError(TEXT("高阶非凡者不该有名额限制，却创建失败了"));
			return false;
		}
	}

	// --- 晋升到有名额的序列：满了就该拒绝 ---
	TArray<FPersonHandle> Candidates;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Candidates.Add(XWEntityTest::MakePerson(Registry, Civ, TEXT("候选")));
	}

	int32 PromotedSaints = 0;
	for (FPersonHandle Handle : Candidates)
	{
		if (Registry.PromotePerson(Handle, ESequenceRank::Saint))
		{
			++PromotedSaints;
		}
	}

	TestEqual(TEXT("★ 圣者最多只能晋升 4 个"), PromotedSaints, 4);
	TestEqual(TEXT("实际圣者数应为 4"),
		Registry.CountRankInCivilization(Civ, ESequenceRank::Saint), 4);
	TestFalse(TEXT("满额后应报告不可再晋升"),
		Registry.CanPromoteTo(Civ, ESequenceRank::Saint));

	// --- 造人时也要挡，不能"生"出一个超额的天使之王 ---
	TestTrue(TEXT("第一个天使之王应能创建"),
		XWEntityTest::MakePerson(Registry, Civ, TEXT("王"),
			ESequenceRank::AngelKing).IsSet());
	TestFalse(TEXT("★ 第二个天使之王应被拒绝"),
		XWEntityTest::MakePerson(Registry, Civ, TEXT("伪王"),
			ESequenceRank::AngelKing).IsSet());

	// --- 有人死了，名额应当释放 ---
	{
		TArray<FPersonHandle> All;
		Registry.GetAllPeople(All);

		FPersonHandle ASaint;
		for (FPersonHandle Handle : All)
		{
			if (Registry.FindPerson(Handle)->Rank == ESequenceRank::Saint)
			{
				ASaint = Handle;
				break;
			}
		}

		TestTrue(TEXT("应能找到一个圣者"), ASaint.IsSet());
		Registry.RemovePerson(ASaint);

		TestEqual(TEXT("圣者应剩 3 个"),
			Registry.CountRankInCivilization(Civ, ESequenceRank::Saint), 3);
		TestTrue(TEXT("死了一个之后应能再晋升一个"),
			Registry.CanPromoteTo(Civ, ESequenceRank::Saint));
	}

	// --- 名额是**按文明**算的，不是全局 ---
	// 每个神一条途径，一条途径一个文明，所以名额天然是每文明的
	{
		const FCivilizationHandle Other = XWEntityTest::MakeCiv(Registry, TEXT("另一个文明"));
		TestTrue(TEXT("另一个文明应能有自己的天使之王"),
			XWEntityTest::MakePerson(Registry, Other, TEXT("他国之王"),
				ESequenceRank::AngelKing).IsSet());
	}

	return true;
}


// ---------------------------------------------------------------------------
// 4. 人格与问卷：双用途路径一致
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWPersonalityTest,
	"XW.Entity.Personality",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWPersonalityTest::RunTest(const FString& Parameters)
{
	const TArray<XWPersonFactory::FQuestionnaireItem>& Items =
		XWPersonFactory::GetQuestionnaire();

	TestTrue(TEXT("问卷不应为空"), Items.Num() > 0);

	// 每条人格轴都该有题目覆盖，否则那条轴永远是 0
	{
		bool bAxisCovered[(int32)EPersonalityAxis::Num] = {};
		for (const auto& Item : Items)
		{
			bAxisCovered[(int32)Item.Axis] = true;
		}
		for (int32 AxisIndex = 0; AxisIndex < (int32)EPersonalityAxis::Num; ++AxisIndex)
		{
			if (!bAxisCovered[AxisIndex])
			{
				AddError(FString::Printf(
					TEXT("人格轴「%s」没有任何题目覆盖，它会永远是 0"),
					GetPersonalityAxisName(static_cast<EPersonalityAxis>(AxisIndex))));
				return false;
			}
		}
	}

	// --- 全部答"是"应把各轴推到极端，且不越界 ---
	{
		TArray<float> AllYes;
		AllYes.Init(1.0f, Items.Num());
		const FPersonality Extreme = XWPersonFactory::BuildPersonalityFromAnswers(AllYes);

		for (int32 AxisIndex = 0; AxisIndex < (int32)EPersonalityAxis::Num; ++AxisIndex)
		{
			const float Value = Extreme.Axes[AxisIndex];
			if (Value < -1.0f || Value > 1.0f)
			{
				AddError(TEXT("人格轴超出 [-1,1]"));
				return false;
			}
		}
	}

	// --- 中立答案应得到中立人格 ---
	{
		TArray<float> AllNeutral;
		AllNeutral.Init(0.0f, Items.Num());
		const FPersonality Neutral = XWPersonFactory::BuildPersonalityFromAnswers(AllNeutral);

		for (float Value : Neutral.Axes)
		{
			if (!FMath::IsNearlyZero(Value, 1e-4f))
			{
				AddError(TEXT("全中立的答案应得到全零人格"));
				return false;
			}
		}
	}

	// --- 相同答案必得相同人格（可复现） ---
	{
		FRandomStream A(12345);
		FRandomStream B(12345);
		const FPersonality PA = XWPersonFactory::RollPersonality(A);
		const FPersonality PB = XWPersonFactory::RollPersonality(B);

		TestTrue(TEXT("同种子滚出的人格应完全一致"),
			FMath::IsNearlyZero(PA.DistanceTo(PB), 1e-6f));
	}

	// --- 随机滚出的人格应分布在合法范围内，且确实有差异 ---
	{
		FRandomStream Stream(999);
		FPersonality First = XWPersonFactory::RollPersonality(Stream);

		int32 DifferentCount = 0;
		for (int32 Trial = 0; Trial < 100; ++Trial)
		{
			const FPersonality Rolled = XWPersonFactory::RollPersonality(Stream);
			for (float Value : Rolled.Axes)
			{
				if (Value < -1.0f || Value > 1.0f)
				{
					AddError(TEXT("随机滚出的人格越界"));
					return false;
				}
			}
			if (Rolled.DistanceTo(First) > 0.05f)
			{
				++DifferentCount;
			}
		}

		if (DifferentCount < 80)
		{
			AddError(FString::Printf(
				TEXT("100 次随机只有 %d 次与首个人格明显不同 —— 多样性不足"),
				DifferentCount));
			return false;
		}
	}

	// --- 造人：姓名、出身不应为空 ---
	{
		FRandomStream Stream(4242);
		for (int32 Index = 0; Index < 50; ++Index)
		{
			const FPerson Person = XWPersonFactory::RollMortal(Stream);
			if (Person.Name.IsEmpty() || Person.Origin.IsEmpty())
			{
				AddError(TEXT("生成的人缺少姓名或出身"));
				return false;
			}
			if (Person.Rank != ESequenceRank::Mortal)
			{
				AddError(TEXT("新造的人应当是凡人"));
				return false;
			}
		}
	}

	return true;
}


// ---------------------------------------------------------------------------
// 5. 序列化往返
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWEntitySerializationTest,
	"XW.Entity.Serialization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWEntitySerializationTest::RunTest(const FString& Parameters)
{
	FEntityRegistry Original;
	FRandomStream Stream(20260830);

	// 造一个有历史的注册表：有生有死，槽位被复用过
	TArray<FCivilizationHandle> Civs;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Civs.Add(XWEntityTest::MakeCiv(Original,
			*FString::Printf(TEXT("文明%d"), Index)));
	}

	TArray<FPersonHandle> Handles;
	for (int32 Index = 0; Index < 40; ++Index)
	{
		FPerson Person = XWPersonFactory::RollMortal(Stream);
		Person.TileIndex = Stream.RandRange(0, 4535);
		Person.State = EPersonState::OnMap;
		Handles.Add(Original.AddPerson(Civs[Index % Civs.Num()], MoveTemp(Person)));
	}

	// 杀掉一部分，制造世代号断层
	for (int32 Index = 0; Index < Handles.Num(); Index += 3)
	{
		Original.RemovePerson(Handles[Index]);
	}

	const int32 ExpectedCount = Original.GetPersonCount();

	TArray<uint8> Bytes;
	{
		FMemoryWriter Writer(Bytes);
		Writer << Original;
	}

	FEntityRegistry Restored;
	{
		FMemoryReader Reader(Bytes);
		Reader << Restored;
	}

	TestEqual(TEXT("人数应一致"), Restored.GetPersonCount(), ExpectedCount);
	TestEqual(TEXT("文明数应一致"),
		Restored.GetCivilizationCount(), Original.GetCivilizationCount());

	// ★ 反序列化后，原本失效的句柄必须**仍然失效**
	// 否则读档会让死人复活，或让旧引用重新指向别人
	for (int32 Index = 0; Index < Handles.Num(); ++Index)
	{
		const bool bAliveInOriginal = Original.FindPerson(Handles[Index]) != nullptr;
		const bool bAliveInRestored = Restored.FindPerson(Handles[Index]) != nullptr;

		if (bAliveInOriginal != bAliveInRestored)
		{
			AddError(FString::Printf(
				TEXT("句柄 %s 的有效性在序列化前后不一致"), *Handles[Index].ToString()));
			return false;
		}

		if (bAliveInOriginal)
		{
			const FPerson* A = Original.FindPerson(Handles[Index]);
			const FPerson* B = Restored.FindPerson(Handles[Index]);
			if (A->Name != B->Name || A->TileIndex != B->TileIndex
				|| A->Rank != B->Rank)
			{
				AddError(TEXT("序列化往返后人的数据不一致"));
				return false;
			}
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
