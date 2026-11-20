// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Render/XWMapRenderer.h"
#include "Render/XWRenderParamTable.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 3D 地图美术参数表（MF.5 开局向导第三页）
 * ============================================================================
 *
 * 1. FXWRenderSettings 的默认值 == AXWMapRenderer 类默认值（两边各写了一份，漂了就红）
 * 2. 参数表正好 17 项（用户定 A：只放美术向参数；2026-09-26 起伏七项移走，高度层与坡进模拟层）
 * 3. 每项读写往返，且只改到自己
 * ============================================================================
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWRenderParamTableTest,
	"XW.Render.ParamTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWRenderParamTableTest::RunTest(const FString& Parameters)
{
	const FXWRenderSettings Defaults;

	TestTrue(TEXT("FXWRenderSettings defaults match AXWMapRenderer class defaults"),
		FXWRenderSettings::FromRenderer(*GetDefault<AXWMapRenderer>()) == Defaults);

	TestEqual(TEXT("user default: water depth 500"), Defaults.SeaBedDepth, 500.0f);
	TestEqual(TEXT("user default: clouds 0"), Defaults.CloudSparsity, 0);

	// 17 → 9：KayKit 叠块旧画法删了，铺海底、河流六项、地块缩放随之从面板上删掉（低模地图美术 M-7b，2026-10-19）
	TestEqual(TEXT("exactly 4 art parameters"), XWRenderParams::CountEntries(), 4);   // 2026-11-20 开局向导美术页清理：水体风格、河流变体、植被上限、环绕副本删了（原 8）

	const TArray<FXWRenderParamGroup>& Groups = XWRenderParams::GetGroups();
	TestEqual(TEXT("2 groups: water / decoration"), Groups.Num(), 2);

	TSet<FString> Labels;
	for (const FXWRenderParamGroup& Group : Groups)
	{
		for (const FXWRenderParamEntry& Entry : Group.Entries)
		{
			const FString Label = Entry.Label.ToString();
			TestFalse(*FString::Printf(TEXT("parameter names are unique: %s"), *Label), Labels.Contains(Label));
			Labels.Add(Label);

			const float DefaultValue = Entry.Get(Defaults);
			TestTrue(*FString::Printf(TEXT("%s: default %.3f within [%.3f, %.3f]"), *Label, DefaultValue, Entry.Min, Entry.Max),
				DefaultValue >= Entry.Min - KINDA_SMALL_NUMBER && DefaultValue <= Entry.Max + KINDA_SMALL_NUMBER);

			if (Entry.Kind == EXWRenderParamKind::Enum)
			{
				TestEqual(*FString::Printf(TEXT("%s: option count = Max + 1"), *Label), Entry.Options.Num(), FMath::RoundToInt(Entry.Max) + 1);
			}

			// 写一个与默认不同的合法值
			float Target = 0.0f;
			switch (Entry.Kind)
			{
			case EXWRenderParamKind::Bool:  Target = DefaultValue > 0.5f ? 0.0f : 1.0f; break;
			case EXWRenderParamKind::Enum:
			case EXWRenderParamKind::Int:   Target = FMath::IsNearlyEqual(DefaultValue, Entry.Max) ? Entry.Min : Entry.Max; break;
			default:                        Target = FMath::Lerp(Entry.Min, Entry.Max, 0.37f); break;
			}

			FXWRenderSettings Probe = Defaults;
			Entry.Set(Probe, Target);
			TestTrue(*FString::Printf(TEXT("%s: write %.3f reads back"), *Label, Target),
				FMath::IsNearlyEqual(Entry.Get(Probe), Target, 1e-3f));

			int32 OthersChanged = 0;
			for (const FXWRenderParamGroup& OtherGroup : Groups)
			{
				for (const FXWRenderParamEntry& Other : OtherGroup.Entries)
				{
					if (&Other != &Entry && !FMath::IsNearlyEqual(Other.Get(Probe), Other.Get(Defaults)))
					{
						++OthersChanged;
					}
				}
			}
			TestEqual(*FString::Printf(TEXT("%s: only changes itself"), *Label), OthersChanged, 0);
		}
	}

	return true;
}

#endif
