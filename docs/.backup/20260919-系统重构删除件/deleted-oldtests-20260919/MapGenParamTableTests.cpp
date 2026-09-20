// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "MapGen/MapGenParamTable.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 地图生成参数表（MF.4）
 * ============================================================================
 *
 * 这张表是开局向导第一页的唯一来源。表里写错一个读写函数（比如 Get 读 A、Set 写 B），
 * 界面上就会出现「拖了没反应」或「改一个动两个」—— 肉眼很难发现，所以逐项验。
 * ============================================================================
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWMapGenParamTableTest,
	"XW.MapGen.ParamTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWMapGenParamTableTest::RunTest(const FString& Parameters)
{
	const TArray<FMapGenParamGroup>& Groups = XWMapGenParams::GetGroups();

	// ⭐ 编辑器面板原有 74 项，去掉「文明数量」（用户定：测试用）= 73
	TestEqual(TEXT("参数表共 73 项"), XWMapGenParams::CountEntries(), 73);
	// ⚠️ MF.4 方案里写的是「17 组」，实数是 16 组（首跑本测试时发现，方案数错了）
	TestEqual(TEXT("16 个分组"), Groups.Num(), 16);

	const FMapGenParams Defaults;
	TSet<FString> Labels;

	for (const FMapGenParamGroup& Group : Groups)
	{
		TestFalse(TEXT("分组名不为空"), Group.Title.IsEmpty());

		for (const FMapGenParamEntry& Entry : Group.Entries)
		{
			const FString Label = Entry.Label.ToString();
			TestFalse(*FString::Printf(TEXT("参数名不重复：%s"), *Label), Labels.Contains(Label));
			Labels.Add(Label);

			TestTrue(*FString::Printf(TEXT("%s：范围 Min < Max"), *Label), Entry.Min < Entry.Max);

			const float DefaultValue = Entry.Get(Defaults);
			TestTrue(*FString::Printf(TEXT("%s：默认值 %.4f 在范围 [%.4f, %.4f] 内"), *Label, DefaultValue, Entry.Min, Entry.Max),
				DefaultValue >= Entry.Min - KINDA_SMALL_NUMBER && DefaultValue <= Entry.Max + KINDA_SMALL_NUMBER);

			// 读写往返：写一个与默认值不同的值，读回来应当相等，且其余参数不受影响
			FMapGenParams Probe = Defaults;
			float Target = Entry.bIsInteger
				? FMath::RoundToFloat((Entry.Min + Entry.Max) * 0.5f)
				: (Entry.Min + Entry.Max) * 0.5f;
			if (FMath::IsNearlyEqual(Target, DefaultValue))
			{
				Target = Entry.bIsInteger ? FMath::Min(Entry.Max, Target + 1.0f) : FMath::Lerp(Entry.Min, Entry.Max, 0.25f);
			}
			Entry.Set(Probe, Target);
			TestTrue(*FString::Printf(TEXT("%s：写 %.4f 读回一致"), *Label, Target),
				FMath::IsNearlyEqual(Entry.Get(Probe), Target, 1e-3f));

			int32 OthersChanged = 0;
			for (const FMapGenParamGroup& OtherGroup : Groups)
			{
				for (const FMapGenParamEntry& Other : OtherGroup.Entries)
				{
					if (&Other != &Entry && !FMath::IsNearlyEqual(Other.Get(Probe), Other.Get(Defaults)))
					{
						++OthersChanged;
					}
				}
			}
			TestEqual(*FString::Printf(TEXT("%s：只改到自己"), *Label), OthersChanged, 0);
			TestEqual(*FString::Printf(TEXT("%s：不会碰到文明数量"), *Label), Probe.CivilizationCount, Defaults.CivilizationCount);
		}
	}

	TestFalse(TEXT("表里没有「文明数量」"), Labels.Contains(TEXT("文明数量")));
	return true;
}

#endif
