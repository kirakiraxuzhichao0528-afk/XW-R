// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "CharacterMaker2D/XWCM2DAppearanceBridge.h"
#include "Engine/DataTable.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * ⭐⭐ 外观桥的同步测试（2026-09-19，重构日志 旧 H-12）
 * ============================================================================
 *
 * 【⚠️⚠️ 这条测试守的是什么】
 *
 *   `XWCore` 存部件**名**，`XW` 的部件表存**按下标排列的 sprite** ——
 *   ⭐ 两边靠 `SPR_CM2D_` 这条**命名约定**桥接。
 *
 *   ⚠️ 约定不是保证。哪天导入脚本改了前缀、或者目录生成脚本没重跑，
 *      ⭐⭐ 两边就会**悄悄错开**：`XWCore` 滚出一个叫 `Body_Eye_007` 的眼睛，
 *      而 `XW` 侧解析不到，于是那个人**没有眼睛** ——
 *      ⚠️ 画面上看着像美术漏了一张图，查一整天也查不到这两张表上。
 *
 *   ⭐ 所以这条测试**逐条**验证：目录里每一个名字都解析得到。
 *
 * 【⚠️ 它只能在编辑器里跑】要加载 `DT_CM2D_Parts` 资产。
 * ============================================================================
 */

namespace XWAppearanceBridgeTest
{
	static UDataTable* LoadPartsTable()
	{
		return LoadObject<UDataTable>(nullptr,
			TEXT("/Game/XW/CharacterMaker2D/Data/DT_CM2D_Parts.DT_CM2D_Parts"));
	}
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAppearanceBridgeTest,
	"XW.CM2D.AppearanceBridge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAppearanceBridgeTest::RunTest(const FString& Parameters)
{
	// --- ⚠️ 防空转：目录是空的话下面每一条都会轻松通过 ---
	if (!TestTrue(TEXT("XWCore part catalog is not empty (if it is, gen_appearance_catalogue.py has not been run)"),
		XWAppearance::IsCatalogueLoaded()))
	{
		return false;
	}

	TestTrue(FString::Printf(TEXT("catalog should have hundreds of parts (got %d)"),
		XWAppearance::GetTotalPartCount()),
		XWAppearance::GetTotalPartCount() > 300);

	UDataTable* PartsTable = XWAppearanceBridgeTest::LoadPartsTable();
	if (!TestNotNull(TEXT("DT_CM2D_Parts must load"), PartsTable))
	{
		return false;
	}

	// --- ⭐⭐ 逐条验证：目录里每个名字都解析得到 ---
	int32 Checked = 0;
	int32 Unresolved = 0;
	FString FirstBad;

	for (int32 SlotIndex = 0; SlotIndex < (int32)EAppearanceSlot::Num; ++SlotIndex)
	{
		const EAppearanceSlot Slot = (EAppearanceSlot)SlotIndex;

		for (FName PartName : XWAppearance::GetParts(Slot))
		{
			++Checked;
			if (XWCM2DAppearance::FindPartIndex(PartsTable, Slot, PartName) == INDEX_NONE)
			{
				++Unresolved;
				if (FirstBad.IsEmpty())
				{
					FirstBad = FString::Printf(TEXT("slot %s part %s"),
						GetAppearanceSlotName(Slot), *PartName.ToString());
				}
			}
		}
	}

	TestEqual(FString::Printf(
		TEXT("every XWCore catalog name resolves to an asset (checked %d, %d unresolved, first: %s)"),
		Checked, Unresolved, FirstBad.IsEmpty() ? TEXT("none") : *FirstBad),
		Unresolved, 0);

	// --- ⭐ 反向也要对得上：下标 → 名字 → 下标，必须回到原处 ---
	{
		int32 RoundTripFailures = 0;

		for (int32 SlotIndex = 0; SlotIndex < (int32)EAppearanceSlot::Num; ++SlotIndex)
		{
			const EAppearanceSlot Slot = (EAppearanceSlot)SlotIndex;
			const int32 Count = XWAppearance::GetParts(Slot).Num();

			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FName Name = XWCM2DAppearance::FindPartName(PartsTable, Slot, Index);
				if (Name.IsNone()
					|| XWCM2DAppearance::FindPartIndex(PartsTable, Slot, Name) != Index)
				{
					++RoundTripFailures;
				}
			}
		}

		TestEqual(FString::Printf(
			TEXT("index -> name -> index round-trips (%d mismatches)"), RoundTripFailures),
			RoundTripFailures, 0);
	}

	return true;
}


/**
 * ⭐⭐ 滚外观的三条约束 —— ⚠️ 逐槽独立滚做不到的那三条。
 *
 * ⚠️ 这条**不需要资产**，纯 `XWCore` 逻辑。
 *
 * ⚠️⚠️ **它盖不到 2026-09-19 加的那批必选项**（头发 / 衣服 / 右手武器必有、
 *    女性无胡子、弓弩时左手空）—— ⭐ 用户定：那几条不写测试，逻辑有就行。
 *    ⭐⭐ 写在这里是为了下次有人看着这条绿灯以为"外观约束都验过了"。
 *
 *    ⏳ 当时临时加过一轮断言并做了**故意打破的验证**：
 *    把女性那条注掉后，2000 个女性里有 1306 个长出了胡子，断言抓到了。
 *    也就是说**逻辑本身是验证过的**，只是没留下常驻测试。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAppearanceRollTest,
	"XW.CM2D.AppearanceRoll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAppearanceRollTest::RunTest(const FString& Parameters)
{
	if (!TestTrue(TEXT("part catalog is not empty"), XWAppearance::IsCatalogueLoaded()))
	{
		return false;
	}

	FRandomStream Stream(20260919);

	int32 MultiRight = 0, MultiLeft = 0;
	int32 ArrowWithoutBow = 0;
	int32 NoEye = 0;
	int32 WithHelmet = 0, WithRangedWeapon = 0;

	constexpr int32 Samples = 4000;

	for (int32 Index = 0; Index < Samples; ++Index)
	{
		// ⭐ 男女交替 —— ⚠️ 只滚一种性别的话，
		//    「女性不滚胡子」那条分支在这条测试里**一次都不会走到**
		//    （⏳ 这里不断言它，只是让两条路都跑一遍，免得哪天它崩了这条也不报）。
		const EGender Gender = (Index % 2 == 0) ? EGender::Male : EGender::Female;
		const FAppearance A = XWAppearance::Roll(Stream, Gender);

		// ① 每只手最多一件
		int32 Right = 0, Left = 0;
		for (int32 SlotIndex = 0; SlotIndex < (int32)EAppearanceSlot::Num; ++SlotIndex)
		{
			const EAppearanceSlot Slot = (EAppearanceSlot)SlotIndex;
			if (A.Get(Slot).IsNone()) { continue; }

			if (XWAppearance::GetGroup(Slot) == EAppearanceGroup::HandRight) { ++Right; }
			if (XWAppearance::GetGroup(Slot) == EAppearanceGroup::HandLeft)  { ++Left; }
		}
		if (Right > 1) { ++MultiRight; }
		if (Left > 1)  { ++MultiLeft; }

		// ② 跟随件
		const bool bRanged = !A.Get(EAppearanceSlot::Bow).IsNone()
			|| !A.Get(EAppearanceSlot::Crossbow).IsNone();
		const bool bHelmet = !A.Get(EAppearanceSlot::Helmet).IsNone();

		if (!A.Get(EAppearanceSlot::Arrow).IsNone() && !bRanged) { ++ArrowWithoutBow; }

		if (bHelmet) { ++WithHelmet; }
		if (bRanged) { ++WithRangedWeapon; }

		// ③ 眼睛必填
		if (A.Get(EAppearanceSlot::Eye).IsNone()) { ++NoEye; }
	}

	TestEqual(FString::Printf(
		TEXT("at most one item in the right hand (%d violations)"),
		MultiRight), MultiRight, 0);
	TestEqual(FString::Printf(TEXT("at most one item in the left hand (%d violations)"), MultiLeft),
		MultiLeft, 0);
	TestEqual(FString::Printf(TEXT("no quiver without a bow or crossbow (%d cases)"), ArrowWithoutBow),
		ArrowWithoutBow, 0);
	// ⚠️⚠️ 「没戴头盔就不该有盔下发」这条断言**已删**（2026-09-19）——
	//    ⭐ 盔下发现在**永远是空槽**（`Roll` 不再滚它，它是完全派生的），
	//       那条断言就**永远为真**了。
	//    ⭐⭐ 一个永远不会红的检查比没有更让人误解 ——
	//       ⚠️ 它会让人以为“盔下发这一块有人盯着”。
	//    ⏳ 真要盯的话，该断的是「盔下发永远为空」。
	TestEqual(FString::Printf(TEXT("eyes are required (%d missing)"), NoEye), NoEye, 0);

	// --- ⚠️ 防空转：⭐ 如果什么都滚不出来，上面每条都会是 0 ---
	TestTrue(FString::Printf(TEXT("someone actually wears a helmet (%d / %d)"), WithHelmet, Samples),
		WithHelmet > 0);
	TestTrue(FString::Printf(TEXT("someone actually holds a ranged weapon (%d / %d)"),
		WithRangedWeapon, Samples), WithRangedWeapon > 0);

	// --- ⭐ 确定性 ---
	{
		FRandomStream A1(777), A2(777);
		const FAppearance X = XWAppearance::Roll(A1, EGender::Male);
		const FAppearance Y = XWAppearance::Roll(A2, EGender::Male);

		bool bSame = true;
		for (int32 Index = 0; Index < (int32)EAppearanceSlot::Num; ++Index)
		{
			if (X.Parts[Index] != Y.Parts[Index]) { bSame = false; break; }
		}
		TestTrue(TEXT("same seed gives the same face"), bSame);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
