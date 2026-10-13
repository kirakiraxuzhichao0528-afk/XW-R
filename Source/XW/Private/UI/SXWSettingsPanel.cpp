// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWSettingsPanel.h"

#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/SlateStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "Game/XWGameUserSettings.h"
#include "LLM/XWLLMClient.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#define LOCTEXT_NAMESPACE "XWSettings"

namespace
{
	constexpr double VideoConfirmSeconds = 15.0;
	constexpr int32 QualityLevels = 5;   // 引擎的整体画质档：0 低 ~ 4 电影

	FText WindowModeText(EWindowMode::Type Mode)
	{
		switch (Mode)
		{
		case EWindowMode::Fullscreen:         return LOCTEXT("ModeFullscreen", "全屏");
		case EWindowMode::WindowedFullscreen: return LOCTEXT("ModeBorderless", "无边框窗口");
		default:                              return LOCTEXT("ModeWindowed", "窗口");
		}
	}

	FText QualityText(int32 Level)
	{
		switch (Level)
		{
		case 0:  return LOCTEXT("QLow", "低");
		case 1:  return LOCTEXT("QMedium", "中");
		case 2:  return LOCTEXT("QHigh", "高");
		case 3:  return LOCTEXT("QEpic", "极高");
		case 4:  return LOCTEXT("QCinematic", "电影");
		default: return LOCTEXT("QCustom", "自定义");
		}
	}

	/** 语言名永远用它自己的语言写，不参与翻译 —— 切错了也认得出怎么切回来 */
	FText LanguageText(const FString& Culture)
	{
		if (Culture == TEXT("ja"))
		{
			return FText::AsCultureInvariant(TEXT("日本語"));
		}
		return FText::AsCultureInvariant(TEXT("中文"));
	}

	/** 窗口模式的切换顺序 */
	const EWindowMode::Type WindowModes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
}

bool SXWSettingsPanel::FPending::operator==(const FPending& Other) const
{
	return Resolution == Other.Resolution
		&& WindowMode == Other.WindowMode
		&& Quality == Other.Quality
		&& bVSync == Other.bVSync
		&& FMath::IsNearlyEqual(UIScale, Other.UIScale)
		&& AutosaveInterval == Other.AutosaveInterval
		&& Language == Other.Language
		&& bLLM == Other.bLLM
		&& bTutorial == Other.bTutorial;
}

void SXWSettingsPanel::Construct(const FArguments& InArgs)
{
	OnClose = InArgs._OnClose;
	TutorialGetter = InArgs._TutorialGetter;
	TutorialSetter = InArgs._TutorialSetter;

	LoadFromSettings();

	ChildSlot
	[
		SNew(SOverlay)

		// --- 面板本体 ------------------------------------------------------------
		+ SOverlay::Slot()
		[
			SNew(SXWPanel)
			.Padding(FMargin(40.0f, 28.0f))
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 48.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Title", "设置"))
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						BuildTabHeader()
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 16.0f, 0.0f, 8.0f)
				[
					XWMakeDivider()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.MinDesiredHeight(260.0f)
					[
						SAssignNew(TabHost, SBox)
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 8.0f, 0.0f, 16.0f)
				[
					XWMakeDivider()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Text(LOCTEXT("Defaults", "恢复默认"))
						.MinWidth(150.0f)
						.OnClicked_Lambda([this]() { RestoreDefaults(); })
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(SXWButton)
						.Text(LOCTEXT("Back", "返回"))
						.MinWidth(150.0f)
						.OnClicked(OnClose)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Text(LOCTEXT("Apply", "应用"))
						.Kind(EXWButtonKind::Primary)
						.MinWidth(150.0f)
						.IsEnabled_Lambda([this]() { return IsDirty(); })
						.OnClicked_Lambda([this]() { Apply(); })
					]
				]
			]
		]

		// --- 保留显示设置？（15 秒倒计时） ---------------------------------------
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return bConfirmingVideo ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SXWConfirmDialog)
				.Title(LOCTEXT("KeepTitle", "保留此显示设置？"))
				.Message_Lambda([this]()
				{
					const int32 Left = FMath::Max(0, FMath::CeilToInt(ConfirmDeadline - FPlatformTime::Seconds()));
					return FText::Format(LOCTEXT("KeepMsg", "{0} 秒后自动还原"), FText::AsNumber(Left));
				})
				.ConfirmText(LOCTEXT("Keep", "保留"))
				.CancelText(LOCTEXT("Revert", "还原"))
				.OnConfirm_Lambda([this]() { KeepVideoMode(); })
				.OnCancel_Lambda([this]() { RevertVideoMode(); })
			]
		]
	];

	ShowTab(ETab::Display);
}

void SXWSettingsPanel::LoadFromSettings()
{
	if (UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Pending.Resolution = Settings->GetScreenResolution();
		Pending.WindowMode = Settings->GetFullscreenMode();
		Pending.Quality = Settings->GetOverallScalabilityLevel();
		Pending.bVSync = Settings->IsVSyncEnabled();
		Pending.UIScale = Settings->GetUIScale();
		Pending.AutosaveInterval = Settings->GetAutosaveIntervalTurns();
		Pending.Language = Settings->GetLanguage();
		Pending.bLLM = Settings->IsLLMEnabled();
	}
	Pending.bTutorial = TutorialGetter ? TutorialGetter() : true;
	Applied = Pending;
	RefreshResolutionList();
}

void SXWSettingsPanel::RefreshResolutionList()
{
	Resolutions.Reset();
	if (Pending.WindowMode == EWindowMode::Fullscreen)
	{
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	}
	else
	{
		UKismetSystemLibrary::GetConvenientWindowedResolutions(Resolutions);
	}

	if (Pending.Resolution.X > 0 && !Resolutions.Contains(Pending.Resolution))
	{
		Resolutions.Add(Pending.Resolution);
	}
	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X * A.Y < B.X * B.Y || (A.X * A.Y == B.X * B.Y && A.X < B.X);
	});
}

void SXWSettingsPanel::ShowTab(ETab Tab)
{
	CurrentTab = Tab;
	switch (Tab)
	{
	case ETab::Interface: TabHost->SetContent(BuildInterfaceTab()); break;
	case ETab::Game:      TabHost->SetContent(BuildGameTab()); break;
	case ETab::Keys:      TabHost->SetContent(BuildKeysTab()); break;
	default:              TabHost->SetContent(BuildDisplayTab()); break;
	}
}

TSharedRef<SWidget> SXWSettingsPanel::BuildTabHeader()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);

	auto AddTab = [this, &Row](ETab Tab, const FText& Label)
	{
		Row->AddSlot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 12.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(Label)
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Subtitle)
			.bSelected_Lambda([this, Tab]() { return CurrentTab == Tab; })
			.OnClicked_Lambda([this, Tab]() { ShowTab(Tab); })
		];
	};

	AddTab(ETab::Display, LOCTEXT("TabDisplay", "画面"));
	AddTab(ETab::Interface, LOCTEXT("TabInterface", "界面"));
	AddTab(ETab::Game, LOCTEXT("TabGame", "游戏"));
	AddTab(ETab::Keys, LOCTEXT("TabKeys", "快捷键"));
	return Row;
}

TSharedRef<SWidget> SXWSettingsPanel::MakeRow(const FText& Label, TAttribute<FText> Value,
	FSimpleDelegate OnPrev, FSimpleDelegate OnNext, TAttribute<bool> CanCycle)
{
	return SNew(SBox)
		.Padding(FMargin(8.0f, 10.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FXWStyle::Font(EXWFontSize::Subtitle))
				.ColorAndOpacity(XWColors::Paper)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(FText::FromString(TEXT("‹")))
				.MinWidth(44.0f)
				.IsEnabled(CanCycle)
				.OnClicked(OnPrev)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(240.0f)
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(Value)
					.Font(FXWStyle::Font(EXWFontSize::Subtitle))
					.ColorAndOpacity(XWColors::GoldHi)
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(FText::FromString(TEXT("›")))
				.MinWidth(44.0f)
				.IsEnabled(CanCycle)
				.OnClicked(OnNext)
			]
		];
}

TSharedRef<SWidget> SXWSettingsPanel::BuildDisplayTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("Resolution", "分辨率"),
				TAttribute<FText>::CreateLambda([this]()
				{
					if (Pending.WindowMode == EWindowMode::WindowedFullscreen)
					{
						return LOCTEXT("ResDesktop", "跟随桌面");
					}
					return FText::Format(LOCTEXT("ResFmt", "{0} × {1}"),
						FText::AsNumber(Pending.Resolution.X, &FNumberFormattingOptions::DefaultNoGrouping()),
						FText::AsNumber(Pending.Resolution.Y, &FNumberFormattingOptions::DefaultNoGrouping()));
				}),
				FSimpleDelegate::CreateLambda([this]() { CycleResolution(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleResolution(+1); }),
				TAttribute<bool>::CreateLambda([this]()
				{
					// 无边框窗口永远是桌面分辨率，这一项不可调
					return Pending.WindowMode != EWindowMode::WindowedFullscreen && Resolutions.Num() > 1;
				}))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("WindowMode", "窗口模式"),
				TAttribute<FText>::CreateLambda([this]() { return WindowModeText(Pending.WindowMode); }),
				FSimpleDelegate::CreateLambda([this]() { CycleWindowMode(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleWindowMode(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("Quality", "画质"),
				TAttribute<FText>::CreateLambda([this]() { return QualityText(Pending.Quality); }),
				FSimpleDelegate::CreateLambda([this]() { CycleQuality(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleQuality(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("VSync", "垂直同步"),
				TAttribute<FText>::CreateLambda([this]() { return Pending.bVSync ? LOCTEXT("On", "开") : LOCTEXT("Off", "关"); }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bVSync = !Pending.bVSync; }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bVSync = !Pending.bVSync; }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 0.0f)
		[
			SNew(STextBlock)
			.Visibility(GIsEditor ? EVisibility::Visible : EVisibility::Collapsed)
			.Text(LOCTEXT("EditorNote", "编辑器内运行：分辨率与窗口模式不会生效，请用独立进程测试。"))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
		];
}

TSharedRef<SWidget> SXWSettingsPanel::BuildInterfaceTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("UIScale", "界面缩放"),
				TAttribute<FText>::CreateLambda([this]()
				{
					return FText::Format(LOCTEXT("PercentFmt", "{0}%"), FText::AsNumber(FMath::RoundToInt(Pending.UIScale * 100.0f)));
				}),
				FSimpleDelegate::CreateLambda([this]() { CycleUIScale(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleUIScale(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("Language", "语言"),
				TAttribute<FText>::CreateLambda([this]() { return LanguageText(Pending.Language); }),
				FSimpleDelegate::CreateLambda([this]() { CycleLanguage(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleLanguage(+1); }))
		];
}

TSharedRef<SWidget> SXWSettingsPanel::BuildGameTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("Autosave", "自动存档"),
				TAttribute<FText>::CreateLambda([this]()
				{
					return Pending.AutosaveInterval <= 0
						? LOCTEXT("AutosaveOff", "关闭")
						: FText::Format(LOCTEXT("AutosaveFmt", "每 {0} 回合"), FText::AsNumber(Pending.AutosaveInterval));
				}),
				FSimpleDelegate::CreateLambda([this]() { CycleAutosave(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleAutosave(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("AutosaveNote", "保留最近 5 个自动存档。"))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
		]
		// 新手指引：这一局（E-8a，暂停菜单里才有）
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox)
			.Visibility(TutorialSetter ? EVisibility::Visible : EVisibility::Collapsed)
			[
				MakeRow(LOCTEXT("Tutorial", "新手指引（这一局）"),
					TAttribute<FText>::CreateLambda([this]() { return Pending.bTutorial ? LOCTEXT("On", "开") : LOCTEXT("Off", "关"); }),
					FSimpleDelegate::CreateLambda([this]() { Pending.bTutorial = !Pending.bTutorial; }),
					FSimpleDelegate::CreateLambda([this]() { Pending.bTutorial = !Pending.bTutorial; }))
			]
		]
		// 大模型（E-8a）：开关记进设置文件；密钥打码输入、只写进 LLM.ini，任何地方都不显示密钥本身
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(LOCTEXT("LLM", "大模型"),
				TAttribute<FText>::CreateLambda([this]() { return Pending.bLLM ? LOCTEXT("On", "开") : LOCTEXT("Off", "关"); }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bLLM = !Pending.bLLM; }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bLLM = !Pending.bLLM; }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ApiKey", "密钥"))
				.Font(FXWStyle::Font(EXWFontSize::Subtitle))
				.ColorAndOpacity(XWColors::Paper)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SBox).WidthOverride(300.0f)
				[
					SAssignNew(KeyBox, SEditableTextBox)
					.IsPassword(true)
					.HintText(LOCTEXT("KeyHint", "粘贴密钥，点「保存密钥」"))
					.Font(FXWStyle::Font(EXWFontSize::Body))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(LOCTEXT("SaveKey", "保存密钥"))
				.OnClicked_Lambda([this]() { SaveKey(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text_Lambda([this]()
			{
				FString Where;
				const bool bHave = !XWLLM::FindApiKey(Where).IsEmpty();   // 只看有没有，密钥本身不显示
				const FText Status = !bHave ? LOCTEXT("KeyNone", "密钥：没配置")
					: XWLLM::IsEnvKeySource(Where) ? FText::Format(LOCTEXT("KeyEnv", "密钥：已配置（来自环境变量 {0}，优先于文件）"), FText::FromString(Where))
					: FText::Format(LOCTEXT("KeyFile", "密钥：已配置（来自 {0}）"), FText::FromString(Where));
				return KeyMessage.IsEmpty() ? Status : FText::Format(LOCTEXT("KeyStatusMsg", "{0} · {1}"), Status, KeyMessage);
			})
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> SXWSettingsPanel::BuildKeysTab()
{
	struct FKeyRow { const TCHAR* Key; FText What; };
	const FKeyRow Rows[] =
	{
		{ TEXT("W A S D / 方向键"), LOCTEXT("KeyCamera", "移动镜头（右键拖动、中键、滚轮也能动镜头）") },
		{ TEXT("Enter"),            LOCTEXT("KeyNext", "下一个事件（同右下角回合按钮）") },
		{ TEXT("空格"),             LOCTEXT("KeySpace", "选中的人待命；交战中轮到他时空过") },
		{ TEXT("T"),                LOCTEXT("KeyT", "星位图（研究）") },
		{ TEXT("P"),                LOCTEXT("KeyP", "政令") },
		{ TEXT("R"),                LOCTEXT("KeyR", "信条") },
		{ TEXT("K"),                LOCTEXT("KeyK", "外交（领袖条上第一个文明）") },
		{ TEXT("C"),                LOCTEXT("KeyC", "选中首都、打开城市面板") },
		{ TEXT("N"),                LOCTEXT("KeyN", "下一个没命令的人") },
		{ TEXT("L"),                LOCTEXT("KeyL", "布告日志") },
		{ TEXT("Y"),                LOCTEXT("KeyY", "地块产出图标显隐") },
		{ TEXT("F5 / F9"),          LOCTEXT("KeyF5", "快速存档 / 快速读档") },
		{ TEXT("Esc"),              LOCTEXT("KeyEsc", "退出选格模式 / 取消选中 / 暂停菜单") },
	};
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (const FKeyRow& Row : Rows)
	{
		Box->AddSlot().AutoHeight().Padding(8.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(200.0f)
				[
					SNew(STextBlock).Text(FText::AsCultureInvariant(Row.Key)).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::GoldHi)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Row.What).Font(FXWStyle::Font(EXWFontSize::Subtitle)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
			]
		];
	}
	Box->AddSlot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 0.0f)
	[
		SNew(STextBlock).Text(LOCTEXT("KeysNote", "有面板或弹窗开着、或在输入框里打字时，字母快捷键不触发。现在不能改键。")).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
	];
	return Box;
}

void SXWSettingsPanel::SaveKey()
{
	if (!KeyBox.IsValid()) { return; }
	const FString Why = XWLLM::SaveApiKey(KeyBox->GetText().ToString());
	KeyBox->SetText(FText::GetEmpty());   // 存完就清掉输入框
	KeyMessage = Why.IsEmpty() ? LOCTEXT("KeySaved", "已保存") : FText::FromString(Why);
}

void SXWSettingsPanel::CycleResolution(int32 Delta)
{
	if (Resolutions.Num() == 0)
	{
		return;
	}
	int32 Index = Resolutions.IndexOfByKey(Pending.Resolution);
	Index = (Index == INDEX_NONE) ? 0 : (Index + Delta + Resolutions.Num()) % Resolutions.Num();
	Pending.Resolution = Resolutions[Index];
}

void SXWSettingsPanel::CycleWindowMode(int32 Delta)
{
	int32 Index = 0;
	for (int32 i = 0; i < UE_ARRAY_COUNT(WindowModes); ++i)
	{
		if (WindowModes[i] == Pending.WindowMode) { Index = i; }
	}
	Index = (Index + Delta + UE_ARRAY_COUNT(WindowModes)) % UE_ARRAY_COUNT(WindowModes);
	Pending.WindowMode = WindowModes[Index];

	// 全屏与窗口的可选分辨率不同，换模式后吸到新列表里最接近的一档
	const FIntPoint Previous = Pending.Resolution;
	RefreshResolutionList();
	if (Resolutions.Num() > 0 && !Resolutions.Contains(Previous))
	{
		FIntPoint Best = Resolutions[0];
		for (const FIntPoint& R : Resolutions)
		{
			if (FMath::Abs(R.X * R.Y - Previous.X * Previous.Y) < FMath::Abs(Best.X * Best.Y - Previous.X * Previous.Y))
			{
				Best = R;
			}
		}
		Pending.Resolution = Best;
	}
}

void SXWSettingsPanel::CycleQuality(int32 Delta)
{
	// 「自定义」（-1）进入循环时从「极高」起步
	const int32 Current = Pending.Quality < 0 ? 3 : Pending.Quality;
	Pending.Quality = (Current + Delta + QualityLevels) % QualityLevels;
}

void SXWSettingsPanel::CycleUIScale(int32 Delta)
{
	const TConstArrayView<float> Steps = UXWGameUserSettings::GetUIScaleSteps();
	int32 Index = 0;
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		if (FMath::IsNearlyEqual(Steps[i], Pending.UIScale)) { Index = i; }
	}
	Pending.UIScale = Steps[FMath::Clamp(Index + Delta, 0, Steps.Num() - 1)];
}

void SXWSettingsPanel::CycleAutosave(int32 Delta)
{
	const TConstArrayView<int32> Steps = UXWGameUserSettings::GetAutosaveIntervalSteps();
	int32 Index = Steps.IndexOfByKey(Pending.AutosaveInterval);
	if (Index == INDEX_NONE) { Index = 0; }
	Pending.AutosaveInterval = Steps[FMath::Clamp(Index + Delta, 0, Steps.Num() - 1)];
}

void SXWSettingsPanel::CycleLanguage(int32 Delta)
{
	const TConstArrayView<const TCHAR*> Options = UXWGameUserSettings::GetLanguageOptions();
	int32 Index = 0;
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		if (Pending.Language == Options[i])
		{
			Index = i;
			break;
		}
	}
	Index = (Index + Delta + Options.Num()) % Options.Num();
	Pending.Language = Options[Index];
}

void SXWSettingsPanel::RestoreDefaults()
{
	// 只填回 Pending，⭐ 同样要点「应用」才生效
	Pending.Resolution = UGameUserSettings::GetDefaultResolution();
	Pending.WindowMode = UGameUserSettings::GetDefaultWindowMode();
	Pending.Quality = 3;
	Pending.bVSync = false;
	Pending.UIScale = 1.0f;
	Pending.AutosaveInterval = 5;   // 同 UXWGameUserSettings 的默认（E-8a）
	Pending.bLLM = false;
	// ⭐ 语言不跟着恢复（用户定）：日语玩家点一下就被切回中文会看不懂界面
	RefreshResolutionList();
	if (Pending.Resolution.X <= 0 && Resolutions.Num() > 0)
	{
		Pending.Resolution = Resolutions.Last();
	}
}

void SXWSettingsPanel::Apply()
{
	UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
	if (!Settings || bConfirmingVideo)
	{
		return;
	}

	const bool bVideoChanged = Pending.Resolution != Applied.Resolution || Pending.WindowMode != Applied.WindowMode;

	Settings->SetScreenResolution(Pending.Resolution);
	Settings->SetFullscreenMode(Pending.WindowMode);
	if (Pending.Quality >= 0 && Pending.Quality != Applied.Quality)
	{
		Settings->SetOverallScalabilityLevel(Pending.Quality);
	}
	Settings->SetVSyncEnabled(Pending.bVSync);
	Settings->SetUIScale(Pending.UIScale);
	Settings->SetAutosaveIntervalTurns(Pending.AutosaveInterval);
	Settings->SetLanguage(Pending.Language);   // 下面的 Apply*Settings 里生效
	Settings->SetLLMEnabled(Pending.bLLM);
	XWLLM::SetEnabled(Pending.bLLM);   // 当场生效（E-8a）
	if (TutorialSetter) { TutorialSetter(Pending.bTutorial); }   // 这一局的新手指引

	if (GIsEditor)
	{
		// ⚠️ 编辑器内不动分辨率与窗口模式：视口不归游戏管
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
		Applied = Pending;
		return;
	}

	Settings->ApplySettings(false);
	Applied = Pending;

	if (bVideoChanged)
	{
		bConfirmingVideo = true;
		ConfirmDeadline = FPlatformTime::Seconds() + VideoConfirmSeconds;
		CountdownTimer = RegisterActiveTimer(0.25f,
			FWidgetActiveTimerDelegate::CreateSP(this, &SXWSettingsPanel::TickCountdown)).ToSharedPtr();
	}
	else
	{
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
	}
}

EActiveTimerReturnType SXWSettingsPanel::TickCountdown(double InCurrentTime, float InDeltaTime)
{
	if (!bConfirmingVideo)
	{
		return EActiveTimerReturnType::Stop;
	}
	if (FPlatformTime::Seconds() >= ConfirmDeadline)
	{
		RevertVideoMode();
		return EActiveTimerReturnType::Stop;
	}
	return EActiveTimerReturnType::Continue;
}

void SXWSettingsPanel::KeepVideoMode()
{
	if (UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
	}
	bConfirmingVideo = false;
}

void SXWSettingsPanel::RevertVideoMode()
{
	if (UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->RevertVideoMode();
		Settings->ApplyResolutionSettings(false);
		Settings->SaveSettings();
	}
	bConfirmingVideo = false;

	// 读回还原后的真实值，其余已应用的项（画质、缩放……）不受影响
	LoadFromSettings();
}

void SXWSettingsPanel::HandleEscape()
{
	if (bConfirmingVideo)
	{
		RevertVideoMode();
		return;
	}
	OnClose.ExecuteIfBound();
}

#undef LOCTEXT_NAMESPACE
