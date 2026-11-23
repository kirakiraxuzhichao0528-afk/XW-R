// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

#include "CharacterMaker2D/XWAuthoredCharacterIO.h"
#include "Entity/PersonTemplate.h"
#include "Entity/PersonTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 捏好的角色：存 → 读 → 必须回到原样
 * ============================================================================
 *
 * ⚠️ 存档**静默损坏**是典型的"不报错的病"：
 *    保存时一切正常，读回来少了一两个字段，
 *    而玩家看到的只是"我捏的人怎么不太对"。
 *
 * 这条测试**不需要界面** —— 而界面那一层是测不了的（Slate 在 commandlet
 *    里起不来），所以能测的部分就要测透。
 *
 * 它真的写盘，但写的是测试专用的临时文件（`SetFilePathOverrideForTests`），
 *    不碰 `Saved/XW/Characters.json` —— 那是长跑的出生池，被重写过就会让长跑分叉。
 * ============================================================================
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWAuthoredCharacterRoundTripTest,
	"XW.CM2D.AuthoredRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWAuthoredCharacterRoundTripTest::RunTest(const FString& Parameters)
{
	const FString TestId = TEXT("__TestCharacter__");

	// 读写指向临时文件，跑完（含中途 return）撤销并删掉
	const FString TempPath = FPaths::AutomationTransientDir() / TEXT("XW_AuthoredRoundTrip.json");
	IFileManager::Get().Delete(*TempPath);
	XWAuthoredCharacterIO::SetFilePathOverrideForTests(TempPath);
	ON_SCOPE_EXIT
	{
		XWAuthoredCharacterIO::SetFilePathOverrideForTests(FString());
		IFileManager::Get().Delete(*TempPath);
	};

	// --- 造一个有辨识度的角色 ---
	FAuthoredCharacter Original;
	Original.Id = TestId;
	Original.Name = TestId;
	Original.Gender = EGender::Female;
	Original.Age = 23;
	Original.Height = 171.5f;
	Original.Weight = 58.25f;
	Original.ReasonCapacity = 2456.75f;
	Original.SavedAt = FDateTime::Now();

	for (int32 Index = 0; Index < static_cast<int32>(EAttribute::Num); ++Index)
	{
		Original.AttributeGrowth[Index] = 0.5f + 0.37f * Index;
	}
	Original.Personality.Type = FName(TEXT("INTJ"));
	for (int32 Index = 0; Index < static_cast<int32>(ECognitiveFunction::Num); ++Index)
	{
		Original.Personality.Functions[Index] = 12.5f + 9.75f * Index;
	}

	// 外观滚一套真的 —— 写死几个名字的话，
	//    测不到「空槽存不存得住」这个真正容易错的点。
	{
		FRandomStream Stream(20260919);
		Original.Appearance = XWAppearance::Roll(Stream, Original.Gender);
	}

	// --- 存 ---
	{
		FString Error;
		if (!TestTrue(FString::Printf(TEXT("saves (%s)"), *Error),
			XWAuthoredCharacterIO::SaveOne(Original, Error)))
		{
			return false;
		}
	}

	// --- 读 ---
	{
		const TArray<FAuthoredCharacter> All = XWAuthoredCharacterIO::LoadAll();
		const FAuthoredCharacter* Found = All.FindByPredicate(
			[&TestId](const FAuthoredCharacter& C) { return C.Id == TestId; });

		if (!TestNotNull(TEXT("loads back"), Found))
		{
			return false;
		}

		TestEqual(TEXT("name"), Found->Name, Original.Name);
		TestTrue(TEXT("gender"), Found->Gender == Original.Gender);
		TestEqual(TEXT("age"), Found->Age, Original.Age);
		TestTrue(TEXT("height"), FMath::IsNearlyEqual(Found->Height, Original.Height, 0.01f));
		TestTrue(TEXT("weight"), FMath::IsNearlyEqual(Found->Weight, Original.Weight, 0.01f));
		TestTrue(TEXT("reason capacity"),
			FMath::IsNearlyEqual(Found->ReasonCapacity, Original.ReasonCapacity, 0.01f));

		for (int32 Index = 0; Index < static_cast<int32>(EAttribute::Num); ++Index)
		{
			TestTrue(FString::Printf(TEXT("%s growth"),
				GetAttributeName(static_cast<EAttribute>(Index))),
				FMath::IsNearlyEqual(Found->AttributeGrowth[Index],
					Original.AttributeGrowth[Index], 0.001f));
		}

		TestEqual(TEXT("personality type"), Found->Personality.Type, Original.Personality.Type);
		for (int32 Index = 0; Index < static_cast<int32>(ECognitiveFunction::Num); ++Index)
		{
			TestTrue(TEXT("personality functions"),
				FMath::IsNearlyEqual(Found->Personality.Functions[Index],
					Original.Personality.Functions[Index], 0.001f));
		}

		// --- 外观：逐槽比，**空槽也要对** ---
		//
		//   空槽（没戴头盔）是合法状态，而它正是最容易在 JSON 里
		//      变成「空串」和「NAME_None」两种写法的地方。
		int32 SlotMismatch = 0;
		for (int32 Index = 0; Index < static_cast<int32>(EAppearanceSlot::Num); ++Index)
		{
			if (Found->Appearance.Parts[Index] != Original.Appearance.Parts[Index])
			{
				++SlotMismatch;
			}
		}
		TestEqual(FString::Printf(
			TEXT("all 18 appearance slots match (%d mismatches)"), SlotMismatch),
			SlotMismatch, 0);

		int32 ColorMismatch = 0;
		for (int32 Index = 0; Index < static_cast<int32>(EAppearanceColor::Num); ++Index)
		{
			if (Found->Appearance.Colors[Index] != Original.Appearance.Colors[Index])
			{
				++ColorMismatch;
			}
		}
		TestEqual(FString::Printf(TEXT("four tint targets (%d mismatches)"), ColorMismatch),
			ColorMismatch, 0);

		// --- 同名覆盖，不追加 ---
		int32 SameId = 0;
		for (const FAuthoredCharacter& C : All)
		{
			if (C.Id == TestId) { ++SameId; }
		}
		TestEqual(TEXT("one entry per name"), SameId, 1);
	}

	// --- ToPerson：出生固定项要与模板一致 ---
	{
		const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
		const FPerson P = Original.ToPerson(Template.AttributeBase, Template.MortalMovement);

		TestTrue(TEXT("born a mortal"), P.Rank == ESequenceRank::Mortal);
		// 出生神性 1~99 —— `ToPerson` 没有随机流，放中位数 50，
		//    真正的值由取人的一方（`TakeFromBirthPool`）滚；这里只查落在区间里
		TestTrue(FString::Printf(TEXT("birth divinity in 1~99 (got %.2f)"),
				P.GetHeldDivinity()),
			P.GetHeldDivinity() >= 1.0f && P.GetHeldDivinity() <= 99.0f);
		TestTrue(TEXT("movement follows the template"),
			FMath::IsNearlyEqual(P.MaxMovement, Template.MortalMovement));

		// 初始四维 = 基准 × 成长 —— 读回来的人也要成立
		int32 Mismatch = 0;
		for (int32 Index = 0; Index < static_cast<int32>(EAttribute::Num); ++Index)
		{
			const float Expected = Template.AttributeBase * Original.AttributeGrowth[Index];
			if (!FMath::IsNearlyEqual(P.Attributes.Values[Index], Expected, 0.001f))
			{
				++Mismatch;
			}
		}
		TestEqual(FString::Printf(
			TEXT("loaded person: initial attributes = base x growth (%d mismatches)"), Mismatch),
			Mismatch, 0);
	}

	// --- 清场 ---
	{
		FString Error;
		XWAuthoredCharacterIO::DeleteOne(TestId, Error);

		const TArray<FAuthoredCharacter> After = XWAuthoredCharacterIO::LoadAll();
		bool bGone = true;
		for (const FAuthoredCharacter& C : After)
		{
			if (C.Id == TestId) { bGone = false; break; }
		}
		TestTrue(TEXT("can be deleted"), bGone);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
