// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWNewGameWizard.h"

#include "HAL/PlatformTime.h"
#include "Styling/SlateStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "Game/XWSessionSubsystem.h"
#include "MapGen/MapGenContext.h"
#include "UI/SXWLookPage.h"
#include "UI/SXWMapGenPage.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#define LOCTEXT_NAMESPACE "XWNewGameWizard"

namespace
{
	/** 美术参数改完停多久才重建 3D 预览（秒） */
	constexpr double PreviewDelay = 0.4;

	/** 第三页左侧那一条的宽度（用户定约 520） */
	constexpr float LookPanelWidth = 520.0f;

	TSharedRef<SWidget> MakeDivider()
	{
		return SNew(SBox)
			.HeightOverride(1.0f)
			[
				SNew(SImage)
				.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
				.ColorAndOpacity(XWColors::GoldDim)
			];
	}

	TSharedRef<SWidget> MakeTitle()
	{
		return SNew(STextBlock)
			.Text(LOCTEXT("WizardTitle", "新游戏"))
			.Font(FXWStyle::Font(EXWFontSize::Title, true))
			.ColorAndOpacity(XWColors::GoldHi);
	}
}

void SXWNewGameWizard::Construct(const FArguments& InArgs)
{
	Config = InArgs._Config;
	check(Config);
	OnBack = InArgs._OnBack;
	OnStart = InArgs._OnStart;
	OnRebuildPreview = InArgs._OnRebuildPreview;
	OnSelectLook = InArgs._OnSelectLook;
	OnPageChanged = InArgs._OnPageChanged;

	// ⚠️ 自身与布局容器都不吃鼠标：第三页右边那一大块要把点击漏给 3D 视口（镜头）
	SetVisibility(EVisibility::SelfHitTestInvisible);

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// --- 一、二页：整块面板 ----------------------------------------------------
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Padding(40.0f)
			.Visibility_Lambda([this]() { return Page != PageLook ? EVisibility::Visible : EVisibility::Collapsed; })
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
							MakeTitle()
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.VAlign(VAlign_Center)
						[
							BuildStepHeader()
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 16.0f, 0.0f, 0.0f)
					[
						MakeDivider()
					]
					+ SVerticalBox::Slot()
					.FillHeight(1.0f)
					.Padding(0.0f, 24.0f)
					[
						SAssignNew(Switcher, SWidgetSwitcher)
						+ SWidgetSwitcher::Slot()
						[
							SAssignNew(MapPage, SXWMapGenPage)
							.Params(&Config->MapGen)
						]
						+ SWidgetSwitcher::Slot()
						[
							BuildRulesPlaceholder()
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 0.0f, 0.0f, 16.0f)
					[
						MakeDivider()
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						BuildFooter()
					]
				]
			]
		]

		// --- 三页：上细条 + 左侧一条 + 下细条，右边露出 3D 地图 -----------------------
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return Page == PageLook ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SVerticalBox)
				.Visibility(EVisibility::SelfHitTestInvisible)

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SXWPanel)
					.bCorners(false)
					.Padding(FMargin(28.0f, 10.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(0.0f, 0.0f, 48.0f, 0.0f)
						[
							MakeTitle()
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.VAlign(VAlign_Center)
						[
							BuildStepHeader()
						]
					]
				]

				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				.HAlign(HAlign_Left)
				.Padding(16.0f, 12.0f, 0.0f, 12.0f)
				[
					SNew(SBox)
					.WidthOverride(LookPanelWidth)
					[
						SNew(SXWPanel)
						.Padding(FMargin(24.0f, 20.0f))
						[
							SNew(SXWLookPage)
							.Config(Config)
							.StatusText_Lambda([this]() { return GetPreviewStatus(); })
							.OnSettingsChanged_Lambda([this]() { MarkPreviewDirty(); })
							.OnSelectLook(OnSelectLook)
						]
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SXWPanel)
					.bCorners(false)
					.Padding(FMargin(28.0f, 10.0f))
					[
						BuildFooter()
					]
				]
			]
		]
	];

	SetPage(PageMap);
}

void SXWNewGameWizard::SetPage(int32 NewPage)
{
	Page = FMath::Clamp(NewPage, 0, PageCount - 1);
	if (Switcher.IsValid() && Page != PageLook)
	{
		Switcher->SetActiveWidgetIndex(Page);
	}

	if (Page == PageLook)
	{
		// 进第三页：该重建就立刻重建，不用等 0.4 s
		LastSettingsChange = 0.0;
		EnsurePreviewTimer();
	}

	OnPageChanged.ExecuteIfBound(Page);
}

TSharedRef<SWidget> SXWNewGameWizard::BuildStepHeader()
{
	// ⭐ 页序：地图 · 规则 · 美术（用户 2026-09-17 定）
	static const FText Labels[PageCount] =
	{
		LOCTEXT("StepMap", "一　地图"),
		LOCTEXT("StepRules", "二　规则"),
		LOCTEXT("StepLook", "三　美术"),
	};

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < PageCount; ++Index)
	{
		if (Index > 0)
		{
			Row->AddSlot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(14.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(36.0f)
				.HeightOverride(1.0f)
				[
					SNew(SImage)
					.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
					.ColorAndOpacity(XWColors::GoldDim)
				]
			];
		}

		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SXWButton)
			.Text(Labels[Index])
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Subtitle)
			.bSelected_Lambda([this, Index]() { return Page == Index; })
			.OnClicked_Lambda([this, Index]() { SetPage(Index); })
		];
	}
	return Row;
}

TSharedRef<SWidget> SXWNewGameWizard::BuildFooter()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SXWButton)
			.Text(LOCTEXT("Back", "返回"))
			.MinWidth(160.0f)
			.OnClicked(OnBack)
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 16.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(LOCTEXT("Prev", "上一步"))
			.MinWidth(160.0f)
			.IsEnabled_Lambda([this]() { return Page > 0; })
			.OnClicked_Lambda([this]() { SetPage(Page - 1); })
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return Page < PageCount - 1 ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SXWButton)
				.Text(LOCTEXT("Next", "下一步"))
				.MinWidth(180.0f)
				.OnClicked_Lambda([this]() { SetPage(Page + 1); })
			]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return Page == PageCount - 1 ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SXWButton)
				.Text(LOCTEXT("Start", "开始游戏"))
				.Kind(EXWButtonKind::Primary)
				.MinWidth(180.0f)
				.IsEnabled_Lambda([this]() { return CanStart(); })
				.DisabledReason_Lambda([this]() { return GetStartBlockReason(); })
				.OnClicked_Lambda([this]()
				{
					if (CanStart())
					{
						OnStart.ExecuteIfBound(MapPage->GetLatestContext());
					}
				})
			]
		];
}

TSharedRef<SWidget> SXWNewGameWizard::BuildRulesPlaceholder() const
{
	// ⏳ 占位：规则页在 MF.6 接入
	return SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.MaxDesiredWidth(760.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 0.0f, 0.0f, 16.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("RulesTitle", "规则"))
					.Font(FXWStyle::Font(EXWFontSize::Title))
					.ColorAndOpacity(XWColors::Paper)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("RulesBody", "MF.6 接入：规则设置（目前能调的不多，先占位）。\n开局方式：真开局 —— 回合 0 地球上只有犹格与亚当。"))
					.Font(FXWStyle::Font(EXWFontSize::Body))
					.ColorAndOpacity(XWColors::PaperDim)
					.AutoWrapText(true)
					.Justification(ETextJustify::Center)
				]
			]
		];
}

bool SXWNewGameWizard::CanStart() const
{
	return MapPage.IsValid() && MapPage->IsValidForStart();
}

FText SXWNewGameWizard::GetStartBlockReason() const
{
	return MapPage.IsValid() ? MapPage->GetBlockReason() : FText::GetEmpty();
}

// ---------------------------------------------------------------------------
// 第三页 3D 预览
// ---------------------------------------------------------------------------

void SXWNewGameWizard::MarkPreviewDirty()
{
	++SettingsRevision;
	LastSettingsChange = FPlatformTime::Seconds();
	EnsurePreviewTimer();
}

void SXWNewGameWizard::EnsurePreviewTimer()
{
	if (!PreviewTimer.IsValid())
	{
		PreviewTimer = RegisterActiveTimer(0.05f,
			FWidgetActiveTimerDelegate::CreateSP(this, &SXWNewGameWizard::TickPreview)).ToSharedPtr();
	}
}

EActiveTimerReturnType SXWNewGameWizard::TickPreview(double InCurrentTime, float InDeltaTime)
{
	if (Page != PageLook)
	{
		bRebuildPending = false;
		PreviewTimer.Reset();
		return EActiveTimerReturnType::Stop;
	}

	// 第一页此时是折叠的，它自己的定时器不跑 —— 替它把没发起的生成发起掉
	if (MapPage.IsValid())
	{
		MapPage->FlushPendingGeneration();
	}

	// 第一页的地图还没好（生成中 / 开不了局）就先等着
	if (!MapPage.IsValid() || !MapPage->IsValidForStart())
	{
		return EActiveTimerReturnType::Continue;
	}

	const int32 MapRevision = MapPage->GetResultRevision();
	const bool bNeed = MapRevision != BuiltMapRevision || SettingsRevision != BuiltSettingsRevision;
	if (!bNeed)
	{
		return EActiveTimerReturnType::Continue;
	}

	if (FPlatformTime::Seconds() - LastSettingsChange < PreviewDelay)
	{
		return EActiveTimerReturnType::Continue;
	}

	if (!bRebuildPending)
	{
		// ⭐ 先让「重建中……」画出来一帧，下一轮再真正重建（重建是同步的，会卡住这一帧）
		bRebuildPending = true;
		return EActiveTimerReturnType::Continue;
	}

	BuiltMapRevision = MapRevision;
	BuiltSettingsRevision = SettingsRevision;
	bRebuildPending = false;
	OnRebuildPreview.ExecuteIfBound(MapPage->GetLatestContext());
	return EActiveTimerReturnType::Continue;
}

FText SXWNewGameWizard::GetPreviewStatus() const
{
	if (bRebuildPending)
	{
		return LOCTEXT("Rebuilding", "重建中……");
	}
	if (MapPage.IsValid() && !MapPage->IsValidForStart())
	{
		return MapPage->GetBlockReason();
	}
	return LOCTEXT("PreviewHint", "右侧是 3D 预览：右键拖动旋转 · 中键拖动平移 · 滚轮缩放");
}

#undef LOCTEXT_NAMESPACE
