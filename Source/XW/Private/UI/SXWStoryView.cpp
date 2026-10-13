// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWStoryView.h"

#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Story/StoryTable.h"
#include "Styling/SlateBrush.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	/** 开场页没图时的底色（上面图的位置略浅、下面文字区更深） */
	const FLinearColor OpeningTop(0.016f, 0.014f, 0.02f, 1.0f);
	const FLinearColor OpeningBottom(0.006f, 0.005f, 0.007f, 1.0f);
}

void SXWStoryView::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	OptionCount = InArgs._Options.Num();
	OnChoose = InArgs._OnChoose;
	OnSkip = InArgs._OnSkip;
	LoadImage(InArgs._Image);

	switch (Kind)
	{
	case EStoryKind::Opening: ChildSlot[BuildOpening(InArgs)]; break;
	case EStoryKind::Advisor: ChildSlot[BuildAdvisor(InArgs)]; break;
	default:                  ChildSlot[BuildDialog(InArgs)]; break;
	}
	// 顾问不挡操作：铺满视口的这一层让鼠标穿过去，只有左下那块面板接鼠标（不然整张地图都拾取不到格）
	if (Kind == EStoryKind::Advisor) { SetVisibility(EVisibility::SelfHitTestInvisible); }
}

bool SXWStoryView::LoadImage(const FString& RelativePath)
{
	if (RelativePath.IsEmpty()) { return false; }
	const FString Path = XWStory::GetStoryDir() / RelativePath;
	if (!FPaths::FileExists(Path)) { return false; }
	UTexture2D* Loaded = FImageUtils::ImportFileAsTexture2D(Path);
	if (!Loaded)
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW.Story] Image cannot be read: %s"), *Path);
		return false;
	}
	Texture.Reset(Loaded);
	ImageBrush = MakeShared<FSlateBrush>();
	ImageBrush->SetResourceObject(Loaded);
	ImageBrush->ImageSize = FVector2D(Loaded->GetSizeX(), Loaded->GetSizeY());
	ImageBrush->DrawAs = ESlateBrushDrawType::Image;
	return true;
}

TSharedRef<SWidget> SXWStoryView::BuildButtons(const FArguments& InArgs)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	TWeakPtr<SXWStoryView> Weak = SharedThis(this);
	if (InArgs._Options.Num() == 0)
	{
		Box->AddSlot()
		.AutoHeight()
		.HAlign(Kind == EStoryKind::Advisor ? HAlign_Right : HAlign_Center)
		[
			SNew(SXWButton)
			.Text(InArgs._ContinueText)
			.Kind(EXWButtonKind::Primary)
			.MinWidth(Kind == EStoryKind::Advisor ? 120.0f : 180.0f)
			.OnClicked_Lambda([Weak]() { if (TSharedPtr<SXWStoryView> Self = Weak.Pin()) { Self->OnChoose.ExecuteIfBound(-1); } })
		];
		return Box;
	}
	for (int32 I = 0; I < InArgs._Options.Num(); ++I)
	{
		Box->AddSlot()
		.AutoHeight()
		.Padding(0.0f, I == 0 ? 0.0f : 8.0f, 0.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(InArgs._Options[I])
			.Kind(EXWButtonKind::Secondary)
			.HAlign(HAlign_Left)
			.OnClicked_Lambda([Weak, I]() { if (TSharedPtr<SXWStoryView> Self = Weak.Pin()) { Self->OnChoose.ExecuteIfBound(I); } })
		];
	}
	return Box;
}

TSharedRef<SWidget> SXWStoryView::BuildOpening(const FArguments& InArgs)
{
	const FText Progress = FText::FormatNamed(XWText::Get(TEXT("StoryView.Progress")), TEXT("Index"), FText::AsNumber(InArgs._PageIndex), TEXT("Total"), FText::AsNumber(InArgs._PageTotal));
	TWeakPtr<SXWStoryView> Weak = SharedThis(this);
	return SNew(SOverlay)
		// 底：黑
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
			.BorderBackgroundColor(OpeningBottom)
		]
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			// 上：图（没图是暗色底）
			+ SVerticalBox::Slot()
			.FillHeight(0.6f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
					.BorderBackgroundColor(OpeningTop)
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(SImage)
					.Image(ImageBrush.Get())
					.Visibility(ImageBrush.IsValid() ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				XWMakeDivider()
			]
			// 下：文字与按钮
			+ SVerticalBox::Slot()
			.FillHeight(0.4f)
			.Padding(FMargin(120.0f, 36.0f, 120.0f, 40.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(InArgs._Speaker)
					.Font(FXWStyle::Font(EXWFontSize::Subtitle, true))
					.ColorAndOpacity(XWColors::Gold)
					.Visibility(InArgs._Speaker.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				.Padding(0.0f, 10.0f, 0.0f, 16.0f)
				[
					SNew(STextBlock)
					.Text(InArgs._Body)
					.Font(FXWStyle::Font(EXWFontSize::Subtitle))
					.ColorAndOpacity(XWColors::Paper)
					.AutoWrapText(true)
					.LineHeightPercentage(1.45f)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Bottom)
					[
						SNew(STextBlock)
						.Text(Progress)
						.Font(FXWStyle::Font(EXWFontSize::Caption))
						.ColorAndOpacity(XWColors::PaperDim)
						.Visibility(InArgs._PageTotal > 1 ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.MinDesiredWidth(220.0f)
						[
							BuildButtons(InArgs)
						]
					]
				]
			]
		]
		// 右上：跳过
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(24.0f)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("StoryView.Skip")))
			.Kind(EXWButtonKind::Secondary)
			.MinWidth(100.0f)
			.OnClicked_Lambda([Weak]() { if (TSharedPtr<SXWStoryView> Self = Weak.Pin()) { Self->OnSkip.ExecuteIfBound(); } })
		];
}

TSharedRef<SWidget> SXWStoryView::BuildDialog(const FArguments& InArgs)
{
	// 立绘：有图画图，没图画名字牌
	TSharedRef<SWidget> Portrait = ImageBrush.IsValid()
		? StaticCastSharedRef<SWidget>(SNew(SImage).Image(ImageBrush.Get()))
		: StaticCastSharedRef<SWidget>(
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushSeal))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(InArgs._Speaker.IsEmpty() ? XWText::Get(TEXT("StoryView.Narrator")) : InArgs._Speaker)
				.Font(FXWStyle::Font(EXWFontSize::Title, true))
				.ColorAndOpacity(XWColors::Paper)
				.AutoWrapText(true)
				.Justification(ETextJustify::Center)
			]);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim))
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(820.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(28.0f, 28.0f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Top)
					[
						SNew(SBox)
						.WidthOverride(200.0f)
						.HeightOverride(260.0f)
						[
							Portrait
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(28.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text(InArgs._Speaker.IsEmpty() ? XWText::Get(TEXT("StoryView.Narrator")) : InArgs._Speaker)
							.Font(FXWStyle::Font(EXWFontSize::Title, true))
							.ColorAndOpacity(XWColors::GoldHi)
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.0f, 10.0f, 0.0f, 10.0f)
						[
							XWMakeDivider()
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.0f, 4.0f, 0.0f, 24.0f)
						[
							SNew(STextBlock)
							.Text(InArgs._Body)
							.Font(FXWStyle::Font(EXWFontSize::Body))
							.ColorAndOpacity(XWColors::Paper)
							.AutoWrapText(true)
							.LineHeightPercentage(1.4f)
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							BuildButtons(InArgs)
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SXWStoryView::BuildAdvisor(const FArguments& InArgs)
{
	// 左侧偏下：给以后左下角的人物面板（A-7）留出地方
	return SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(24.0f, 0.0f, 0.0f, 300.0f))
		[
			SNew(SBox)
			.WidthOverride(420.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(20.0f, 16.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(InArgs._Speaker.IsEmpty() ? XWText::Get(TEXT("StoryView.Advisor")) : InArgs._Speaker)
						.Font(FXWStyle::Font(EXWFontSize::Subtitle, true))
						.ColorAndOpacity(XWColors::Gold)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 8.0f, 0.0f, 14.0f)
					[
						SNew(STextBlock)
						.Text(InArgs._Body)
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::Paper)
						.AutoWrapText(true)
						.LineHeightPercentage(1.35f)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						BuildButtons(InArgs)
					]
				]
			]
		];
}

FReply SXWStoryView::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// 没有选项时 Enter / 空格 = 继续；Esc 被吃掉（不掉进暂停菜单），开场页上 = 跳过
	const FKey Key = InKeyEvent.GetKey();
	if ((Key == EKeys::Enter || Key == EKeys::SpaceBar) && OptionCount == 0)
	{
		OnChoose.ExecuteIfBound(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Escape)
	{
		if (Kind == EStoryKind::Opening) { OnSkip.ExecuteIfBound(); }
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

