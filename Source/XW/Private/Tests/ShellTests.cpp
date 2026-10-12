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
	TestEqual(TEXT("样式表名"), Style.GetStyleSetName(), FName(TEXT("XWStyle")));

	// ⭐ 字体资产没导入时界面会退回引擎默认字体（中文可能缺字）—— 这里要红
	TestTrue(TEXT("霞鹜文楷字体资产已导入（Scripts/import_xw_ui_fonts.py）"), FXWStyle::AreFontsLoaded());

	const FSlateFontInfo Body = FXWStyle::Font(EXWFontSize::Body);
	const FSlateFontInfo Bold = FXWStyle::Font(EXWFontSize::Body, true);
	TestTrue(TEXT("正文字体有复合字体"), Body.GetCompositeFont() != nullptr);
	TestEqual(TEXT("粗体取 Bold 字型"), Bold.TypefaceFontName, FName(TEXT("Bold")));
	TestTrue(TEXT("五档字号严格递增"),
		FXWStyle::Font(EXWFontSize::Caption).Size < FXWStyle::Font(EXWFontSize::Body).Size
		&& FXWStyle::Font(EXWFontSize::Body).Size < FXWStyle::Font(EXWFontSize::Subtitle).Size
		&& FXWStyle::Font(EXWFontSize::Subtitle).Size < FXWStyle::Font(EXWFontSize::Title).Size
		&& FXWStyle::Font(EXWFontSize::Title).Size < FXWStyle::Font(EXWFontSize::Display).Size);

	for (const FName& Name : { FXWStyle::ButtonPrimary, FXWStyle::ButtonSecondary, FXWStyle::ButtonListItem })
	{
		TestTrue(*FString::Printf(TEXT("按钮样式 %s 已注册"), *Name.ToString()),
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
	TestEqual(TEXT("观感关卡正好九张"), XWLooks::GetAll().Num(), 9);

	for (const FXWLookInfo& Info : XWLooks::GetAll())
	{
		const FString Package = XWLooks::GetPackageName(Info.Look);
		TestTrue(*FString::Printf(TEXT("观感关卡存在：%s"), *Package), FPackageName::DoesPackageExist(Package));

		EXWLook Found = EXWLook::Num;
		TestTrue(*FString::Printf(TEXT("能按关卡名反查：%s"), Info.LevelName),
			XWLooks::FindByLevelName(Info.LevelName, Found) && Found == Info.Look);
	}

	TestEqual(TEXT("默认观感是 DaySunny（= Demo_1）"),
		FString(XWLooks::GetInfo(XWLooks::Default).LevelName), FString(TEXT("XWLook_DaySunny")));

	TestTrue(TEXT("前端关卡存在（Scripts/create_xw_frontend_levels.py）"), FPackageName::DoesPackageExist(XWMaps::Front));
	TestTrue(TEXT("游戏关卡存在（Scripts/create_xw_frontend_levels.py）"), FPackageName::DoesPackageExist(XWMaps::Game));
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
	TestEqual(TEXT("默认地图宽 168"), Config.MapGen.HexWidth, 168);
	TestEqual(TEXT("默认地图高 108"), Config.MapGen.HexHeight, 108);
	TestTrue(TEXT("demo 用 KayKit 素材"), Config.bUseKayKitMeshes);
	TestTrue(TEXT("默认观感 = XWLooks::Default"), Config.Look == XWLooks::Default);

	// ⭐ 用户 2026-09-16 定的两个渲染默认值（MF.0）
	const AXWMapRenderer* Defaults = GetDefault<AXWMapRenderer>();
	TestEqual(TEXT("渲染器默认水深 500"), Defaults->KayKitSeaBedDepth, 500.0f);
	TestEqual(TEXT("渲染器默认不放装饰云"), Defaults->KayKitCloudSparsity, 0);
	TestFalse(TEXT("BeginPlay 默认仍会自重建（只有 demo 显式关掉）"), Defaults->bSkipBeginPlayRegenerate);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWShellSettingsTest,
	"XW.Shell.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWShellSettingsTest::RunTest(const FString& Parameters)
{
	// ⭐ DefaultEngine.ini 里注册的设置类要真的生效，否则界面读写的是引擎基类
	TestNotNull(TEXT("GameUserSettingsClassName 已指向 UXWGameUserSettings"), UXWGameUserSettings::Get());

	UXWGameUserSettings* Settings = NewObject<UXWGameUserSettings>(GetTransientPackage());
	TestEqual(TEXT("默认界面缩放 100%"), Settings->GetUIScale(), 1.0f);
	// 新建的设置对象会读本机的 GameUserSettings.ini（存过就是存的值），所以这里只查读出来的在可选档位里；默认值看下面「恢复默认」
	TestTrue(TEXT("存档间隔在可选档位里（0 = 关闭）"), Settings->GetAutosaveIntervalTurns() == 0 || UXWGameUserSettings::GetAutosaveIntervalSteps().Contains(Settings->GetAutosaveIntervalTurns()));
	TestEqual(TEXT("默认保留 5 个自动存档（用户定）"), Settings->GetAutosaveKeepCount(), 5);

	Settings->SetUIScale(1.3f);
	TestEqual(TEXT("缩放吸附到最近档：1.3 → 125%"), Settings->GetUIScale(), 1.25f);
	Settings->SetUIScale(9.0f);
	TestEqual(TEXT("缩放越界夹到最高档 150%"), Settings->GetUIScale(), 1.5f);
	Settings->SetUIScale(0.1f);
	TestEqual(TEXT("缩放越界夹到最低档 75%"), Settings->GetUIScale(), 0.75f);

	Settings->SetAutosaveIntervalTurns(7);
	TestEqual(TEXT("存档间隔吸附：7 → 5"), Settings->GetAutosaveIntervalTurns(), 5);
	Settings->SetAutosaveIntervalTurns(-3);
	TestEqual(TEXT("存档间隔 ≤ 0 = 关闭"), Settings->GetAutosaveIntervalTurns(), 0);

	Settings->SetToDefaults();
	TestEqual(TEXT("恢复默认后缩放回 100%"), Settings->GetUIScale(), 1.0f);
	TestEqual(TEXT("恢复默认后存档间隔回 5（玩家介入 E-8a 用户定）"), Settings->GetAutosaveIntervalTurns(), 5);
	return true;
}

#endif
