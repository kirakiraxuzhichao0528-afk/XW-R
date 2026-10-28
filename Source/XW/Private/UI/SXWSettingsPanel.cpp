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
#include "Core/XWText.h"


namespace
{
	constexpr double VideoConfirmSeconds = 15.0;
	constexpr int32 QualityLevels = 5;   // 引擎的整体画质档：0 低 ~ 4 电影

	FText WindowModeText(EWindowMode::Type Mode)
	{
		switch (Mode)
		{
		case EWindowMode::Fullscreen:         return XWText::Get(TEXT("Settings.ModeFullscreen"));
		case EWindowMode::WindowedFullscreen: return XWText::Get(TEXT("Settings.ModeBorderless"));
		default:                              return XWText::Get(TEXT("Settings.ModeWindowed"));
		}
	}

	FText QualityText(int32 Level)
	{
		switch (Level)
		{
		case 0:  return XWText::Get(TEXT("Settings.QLow"));
		case 1:  return XWText::Get(TEXT("Settings.QMedium"));
		case 2:  return XWText::Get(TEXT("Settings.QHigh"));
		case 3:  return XWText::Get(TEXT("Settings.QEpic"));
		case 4:  return XWText::Get(TEXT("Settings.QCinematic"));
		default: return XWText::Get(TEXT("Settings.QCustom"));
		}
	}

	/** 语言名永远用它自己的语言写，不参与翻译 —— 切错了也认得出怎么切回来 */
	FText LanguageText(const FString& Culture)
	{
		if (Culture == TEXT("ja"))
		{
			return XWText::Get(TEXT("Settings.LanguageJa"));
		}
		return XWText::Get(TEXT("Settings.LanguageZh"));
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
						.Text(XWText::Get(TEXT("Settings.Title")))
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
						.Text(XWText::Get(TEXT("Settings.Defaults")))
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
						.Text(XWText::Get(TEXT("Settings.Back")))
						.MinWidth(150.0f)
						.OnClicked(OnClose)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Text(XWText::Get(TEXT("Settings.Apply")))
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
				.Title(XWText::Get(TEXT("Settings.KeepTitle")))
				.Message_Lambda([this]()
				{
					const int32 Left = FMath::Max(0, FMath::CeilToInt(ConfirmDeadline - FPlatformTime::Seconds()));
					return FText::FormatNamed(XWText::Get(TEXT("Settings.KeepMsg")), TEXT("Seconds"), FText::AsNumber(Left));
				})
				.ConfirmText(XWText::Get(TEXT("Settings.Keep")))
				.CancelText(XWText::Get(TEXT("Settings.Revert")))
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

	AddTab(ETab::Display, XWText::Get(TEXT("Settings.TabDisplay")));
	AddTab(ETab::Interface, XWText::Get(TEXT("Settings.TabInterface")));
	AddTab(ETab::Game, XWText::Get(TEXT("Settings.TabGame")));
	AddTab(ETab::Keys, XWText::Get(TEXT("Settings.TabKeys")));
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
			MakeRow(XWText::Get(TEXT("Settings.Resolution")),
				TAttribute<FText>::CreateLambda([this]()
				{
					if (Pending.WindowMode == EWindowMode::WindowedFullscreen)
					{
						return XWText::Get(TEXT("Settings.ResDesktop"));
					}
					return FText::FormatNamed(XWText::Get(TEXT("Settings.ResFmt")),
						TEXT("Width"), FText::AsNumber(Pending.Resolution.X, &FNumberFormattingOptions::DefaultNoGrouping()),
						TEXT("Height"), FText::AsNumber(Pending.Resolution.Y, &FNumberFormattingOptions::DefaultNoGrouping()));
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
			MakeRow(XWText::Get(TEXT("Settings.WindowMode")),
				TAttribute<FText>::CreateLambda([this]() { return WindowModeText(Pending.WindowMode); }),
				FSimpleDelegate::CreateLambda([this]() { CycleWindowMode(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleWindowMode(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(XWText::Get(TEXT("Settings.Quality")),
				TAttribute<FText>::CreateLambda([this]() { return QualityText(Pending.Quality); }),
				FSimpleDelegate::CreateLambda([this]() { CycleQuality(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleQuality(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(XWText::Get(TEXT("Settings.VSync")),
				TAttribute<FText>::CreateLambda([this]() { return Pending.bVSync ? XWText::Get(TEXT("Settings.On")) : XWText::Get(TEXT("Settings.Off")); }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bVSync = !Pending.bVSync; }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bVSync = !Pending.bVSync; }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 6.0f, 8.0f, 0.0f)
		[
			SNew(STextBlock)
			.Visibility(GIsEditor ? EVisibility::Visible : EVisibility::Collapsed)
			.Text(XWText::Get(TEXT("Settings.EditorNote")))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
		];
}

TSharedRef<SWidget> SXWSettingsPanel::BuildInterfaceTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(XWText::Get(TEXT("Settings.UIScale")),
				TAttribute<FText>::CreateLambda([this]()
				{
					return FText::FormatNamed(XWText::Get(TEXT("Settings.PercentFmt")), TEXT("Percent"), FText::AsNumber(FMath::RoundToInt(Pending.UIScale * 100.0f)));
				}),
				FSimpleDelegate::CreateLambda([this]() { CycleUIScale(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleUIScale(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(XWText::Get(TEXT("Settings.Language")),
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
			MakeRow(XWText::Get(TEXT("Settings.Autosave")),
				TAttribute<FText>::CreateLambda([this]()
				{
					return Pending.AutosaveInterval <= 0
						? XWText::Get(TEXT("Settings.AutosaveOff"))
						: FText::FormatNamed(XWText::Get(TEXT("Settings.AutosaveFmt")), TEXT("Turns"), FText::AsNumber(Pending.AutosaveInterval));
				}),
				FSimpleDelegate::CreateLambda([this]() { CycleAutosave(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleAutosave(+1); }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f, 8.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text(XWText::Get(TEXT("Settings.AutosaveNote")))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
		]
		// 新手指引：这一局（E-8a，暂停菜单里才有）
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox)
			.Visibility(TutorialSetter ? EVisibility::Visible : EVisibility::Collapsed)
			[
				MakeRow(XWText::Get(TEXT("Settings.Tutorial")),
					TAttribute<FText>::CreateLambda([this]() { return Pending.bTutorial ? XWText::Get(TEXT("Settings.On")) : XWText::Get(TEXT("Settings.Off")); }),
					FSimpleDelegate::CreateLambda([this]() { Pending.bTutorial = !Pending.bTutorial; }),
					FSimpleDelegate::CreateLambda([this]() { Pending.bTutorial = !Pending.bTutorial; }))
			]
		]
		// 大模型（E-8a）：开关记进设置文件；密钥打码输入、只写进 LLM.ini，任何地方都不显示密钥本身
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRow(XWText::Get(TEXT("Settings.LLM")),
				TAttribute<FText>::CreateLambda([this]() { return Pending.bLLM ? XWText::Get(TEXT("Settings.On")) : XWText::Get(TEXT("Settings.Off")); }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bLLM = !Pending.bLLM; }),
				FSimpleDelegate::CreateLambda([this]() { Pending.bLLM = !Pending.bLLM; }))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(XWText::Get(TEXT("Settings.ApiKey")))
				.Font(FXWStyle::Font(EXWFontSize::Subtitle))
				.ColorAndOpacity(XWColors::Paper)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SBox).WidthOverride(300.0f)
				[
					SAssignNew(KeyBox, SEditableTextBox)
					.IsPassword(true)
					.HintText(XWText::Get(TEXT("Settings.KeyHint")))
					.Font(FXWStyle::Font(EXWFontSize::Body))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(XWText::Get(TEXT("Settings.SaveKey")))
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
				const FText Status = !bHave ? XWText::Get(TEXT("Settings.KeyNone"))
					: XWLLM::IsEnvKeySource(Where) ? FText::FormatNamed(XWText::Get(TEXT("Settings.KeyEnv")), TEXT("Source"), FText::FromString(Where))
					: FText::FormatNamed(XWText::Get(TEXT("Settings.KeyFile")), TEXT("Source"), FText::FromString(Where));
				return KeyMessage.IsEmpty() ? Status : FText::FormatNamed(XWText::Get(TEXT("Settings.KeyStatusMsg")), TEXT("Status"), Status, TEXT("Message"), KeyMessage);
			})
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> SXWSettingsPanel::BuildKeysTab()
{
	struct FKeyRow { FText Key; FText What; };   // 键名两种语言各写各的（方向键、空格）；字母键原样
	const FKeyRow Rows[] =
	{
		{ XWText::Get(TEXT("Settings.KeyNameMove")), XWText::Get(TEXT("Settings.KeyCamera")) },
		{ FText::AsCultureInvariant(TEXT("Enter")), XWText::Get(TEXT("Settings.KeyNext")) },
		{ XWText::Get(TEXT("Settings.KeyNameSpace")), XWText::Get(TEXT("Settings.KeySpace")) },
		{ FText::AsCultureInvariant(TEXT("T")), XWText::Get(TEXT("Settings.KeyT")) },
		{ FText::AsCultureInvariant(TEXT("P")), XWText::Get(TEXT("Settings.KeyP")) },
		{ FText::AsCultureInvariant(TEXT("R")), XWText::Get(TEXT("Settings.KeyR")) },
		{ FText::AsCultureInvariant(TEXT("K")), XWText::Get(TEXT("Settings.KeyK")) },
		{ FText::AsCultureInvariant(TEXT("C")), XWText::Get(TEXT("Settings.KeyC")) },
		{ FText::AsCultureInvariant(TEXT("N")), XWText::Get(TEXT("Settings.KeyN")) },
		{ FText::AsCultureInvariant(TEXT("L")), XWText::Get(TEXT("Settings.KeyL")) },
		{ FText::AsCultureInvariant(TEXT("Y")), XWText::Get(TEXT("Settings.KeyY")) },
		{ FText::AsCultureInvariant(TEXT("F5 / F9")), XWText::Get(TEXT("Settings.KeyF5")) },
		{ FText::AsCultureInvariant(TEXT("Esc")), XWText::Get(TEXT("Settings.KeyEsc")) },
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
					SNew(STextBlock).Text(Row.Key).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::GoldHi)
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
		SNew(STextBlock).Text(XWText::Get(TEXT("Settings.KeysNote"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
	];
	return Box;
}

void SXWSettingsPanel::SaveKey()
{
	if (!KeyBox.IsValid()) { return; }
	const FString Why = XWLLM::SaveApiKey(KeyBox->GetText().ToString());
	KeyBox->SetText(FText::GetEmpty());   // 存完就清掉输入框
	KeyMessage = Why.IsEmpty() ? XWText::Get(TEXT("Settings.KeySaved")) : FText::FromString(Why);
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
	Settings->ApplyLLM();   // 当场生效（E-8a；L8b-8 起连同用哪边、地址）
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

