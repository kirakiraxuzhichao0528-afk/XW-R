// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Styling/ISlateStyle.h"

#include "Game/XWGameUserSettings.h"
#include "Game/XWSessionSubsystem.h"
#include "Look/XWLookSubsystem.h"
#include "Render/XWMapRenderer.h"
#include "UI/XWStyle.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * MF 游戏外壳的测试（MF.1）
 * ============================================================================
 *
 * 测得了什么：样式表建得起来、字体资产找得到、九张观感关卡与两张外壳关卡都在、
 *            开局配置的默认值对。
 * 测不了什么：界面好不好看、流式加载后天空对不对 —— 那要 -game 跑起来截图看。
 * ============================================================================
 */

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWShellStyleTest,
	"XW.Shell.Style",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWShellStyleTest::RunTest(const FString& Parameters)
{
	const ISlateStyle& Style = FXWStyle::Get();
	TestEqual(TEXT("style set name"), Style.GetStyleSetName(), FName(TEXT("XWStyle")));

	// ⭐ 字体资产没导入时界面会退回引擎默认字体（中文可能缺字）—— 这里要红
	TestTrue(TEXT("LXGW WenKai font assets imported (Scripts/import_xw_ui_fonts.py)"), FXWStyle::AreFontsLoaded());

	const FSlateFontInfo Body = FXWStyle::Font(EXWFontSize::Body);
	const FSlateFontInfo Bold = FXWStyle::Font(EXWFontSize::Body, true);
	TestTrue(TEXT("body font has a composite font"), Body.GetCompositeFont() != nullptr);
	TestEqual(TEXT("bold uses the Bold typeface"), Bold.TypefaceFontName, FName(TEXT("Bold")));
	TestTrue(TEXT("five font sizes strictly increase"),
		FXWStyle::Font(EXWFontSize::Caption).Size < FXWStyle::Font(EXWFontSize::Body).Size
		&& FXWStyle::Font(EXWFontSize::Body).Size < FXWStyle::Font(EXWFontSize::Subtitle).Size
		&& FXWStyle::Font(EXWFontSize::Subtitle).Size < FXWStyle::Font(EXWFontSize::Title).Size
		&& FXWStyle::Font(EXWFontSize::Title).Size < FXWStyle::Font(EXWFontSize::Display).Size);

	for (const FName& Name : { FXWStyle::ButtonPrimary, FXWStyle::ButtonSecondary, FXWStyle::ButtonListItem })
	{
		TestTrue(*FString::Printf(TEXT("button style %s registered"), *Name.ToString()),
			Style.HasWidgetStyle<FButtonStyle>(Name));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWShellAssetsTest,
	"XW.Shell.Assets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWShellAssetsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("exactly one look level (DaySunny; the other eight were deleted 2026-11-20)"), XWLooks::GetAll().Num(), 1);

	for (const FXWLookInfo& Info : XWLooks::GetAll())
	{
		const FString Package = XWLooks::GetPackageName(Info.Look);
		TestTrue(*FString::Printf(TEXT("look level exists: %s"), *Package), FPackageName::DoesPackageExist(Package));

		EXWLook Found = EXWLook::Num;
		TestTrue(*FString::Printf(TEXT("reverse lookup by level name: %s"), Info.LevelName),
			XWLooks::FindByLevelName(Info.LevelName, Found) && Found == Info.Look);
	}

	TestEqual(TEXT("default look is DaySunny (= Demo_1)"),
		FString(XWLooks::GetInfo(XWLooks::Default).LevelName), FString(TEXT("XWLook_DaySunny")));

	TestTrue(TEXT("frontend level exists (Scripts/create_xw_frontend_levels.py)"), FPackageName::DoesPackageExist(XWMaps::Front));
	TestTrue(TEXT("game level exists (Scripts/create_xw_frontend_levels.py)"), FPackageName::DoesPackageExist(XWMaps::Game));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWShellNewGameDefaultsTest,
	"XW.Shell.NewGameDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWShellNewGameDefaultsTest::RunTest(const FString& Parameters)
{
	const FXWNewGameConfig Config;

	// ⭐ 「照抄默认值」：地图就是生成器的默认尺寸（用户 2026-09-16 定）
	TestEqual(TEXT("default map width 80"), Config.MapGen.HexWidth, 80);
	TestEqual(TEXT("default map height 52"), Config.MapGen.HexHeight, 52);
	TestTrue(TEXT("demo uses KayKit assets"), Config.bUseKayKitMeshes);
	TestTrue(TEXT("default look = XWLooks::Default"), Config.Look == XWLooks::Default);

	// ⭐ 用户 2026-09-16 定的两个渲染默认值（MF.0）
	const AXWMapRenderer* Defaults = GetDefault<AXWMapRenderer>();
	TestEqual(TEXT("renderer default water depth 500"), Defaults->KayKitSeaBedDepth, 500.0f);
	TestEqual(TEXT("renderer places no decoration clouds by default"), Defaults->KayKitCloudSparsity, 0);
	TestFalse(TEXT("BeginPlay still rebuilds by default (only the demo turns it off)"), Defaults->bSkipBeginPlayRegenerate);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWShellSettingsTest,
	"XW.Shell.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWShellSettingsTest::RunTest(const FString& Parameters)
{
	// ⭐ DefaultEngine.ini 里注册的设置类要真的生效，否则界面读写的是引擎基类
	TestNotNull(TEXT("GameUserSettingsClassName points to UXWGameUserSettings"), UXWGameUserSettings::Get());

	UXWGameUserSettings* Settings = NewObject<UXWGameUserSettings>(GetTransientPackage());
	TestEqual(TEXT("default UI scale 100%"), Settings->GetUIScale(), 1.0f);
	// 新建的设置对象会读本机的 GameUserSettings.ini（存过就是存的值），所以这里只查读出来的在可选档位里；默认值看下面「恢复默认」
	TestTrue(TEXT("autosave interval is one of the steps (0 = off)"), Settings->GetAutosaveIntervalTurns() == 0 || UXWGameUserSettings::GetAutosaveIntervalSteps().Contains(Settings->GetAutosaveIntervalTurns()));
	TestEqual(TEXT("default keeps 5 autosaves (user decision)"), Settings->GetAutosaveKeepCount(), 5);

	Settings->SetUIScale(1.3f);
	TestEqual(TEXT("scale snaps to the nearest step: 1.3 -> 125%"), Settings->GetUIScale(), 1.25f);
	Settings->SetUIScale(9.0f);
	TestEqual(TEXT("scale above range clamps to 150%"), Settings->GetUIScale(), 1.5f);
	Settings->SetUIScale(0.1f);
	TestEqual(TEXT("scale below range clamps to 75%"), Settings->GetUIScale(), 0.75f);

	Settings->SetAutosaveIntervalTurns(7);
	TestEqual(TEXT("autosave interval snaps: 7 -> 5"), Settings->GetAutosaveIntervalTurns(), 5);
	Settings->SetAutosaveIntervalTurns(-3);
	TestEqual(TEXT("autosave interval <= 0 = off"), Settings->GetAutosaveIntervalTurns(), 0);

	Settings->SetToDefaults();
	TestEqual(TEXT("scale back to 100% after reset"), Settings->GetUIScale(), 1.0f);
	TestEqual(TEXT("autosave interval back to 5 after reset (E-8a user decision)"), Settings->GetAutosaveIntervalTurns(), 5);
	return true;
}

#endif
