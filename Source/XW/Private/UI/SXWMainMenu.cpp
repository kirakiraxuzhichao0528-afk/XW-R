// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWMainMenu.h"

#include "Rendering/DrawElements.h"
#include "Styling/SlateStyle.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "UI/SXWWorkshopPage.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	constexpr float MenuButtonWidth = 260.0f;   // 用户定：统一宽度 260

	/** 菜单整组离窗口底边的距离 */
	constexpr float BottomMargin = 72.0f;

	/** 底部压暗带的高度：保证标题和按钮压在亮天空上也读得清 */
	constexpr float BottomShadeHeight = 460.0f;

	/** 朱砂印章 + 一个字 */
	TSharedRef<SWidget> MakeSeal(const FText& Glyph, float Size, EXWFontSize FontSize)
	{
		return SNew(SBox)
			.WidthOverride(Size)
			.HeightOverride(Size)
			[
				SNew(SBorder)
				.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushSeal))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Glyph)
					.Font(FXWStyle::Font(FontSize, true))
					.ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0xF4, 0xE9, 0xD8)))
				]
			];
	}
}

// ============================================================================
// SXWMainMenu
// ============================================================================

void SXWMainMenu::Construct(const FArguments& InArgs)
{
	OnNewGame = InArgs._OnNewGame;
	OnLoadSave = InArgs._OnLoadSave;
	OnOpenCharacterMaker = InArgs._OnOpenCharacterMaker;
	OnQuit = InArgs._OnQuit;

	ChildSlot
	[
		SAssignNew(PageHost, SBox)
	];

	ShowPage(EPage::Main);
}

void SXWMainMenu::ShowLoading(const FText& Text)
{
	LoadingText = Text;
	ShowPage(EPage::Loading);
}

void SXWMainMenu::ShowNotice(const FText& Text)
{
	NoticeText = Text;
	if (CurrentPage == EPage::Main)
	{
		ShowPage(EPage::Main);
	}
}

void SXWMainMenu::ShowDataErrors(const TArray<FString>& Errors)
{
	DataErrors = Errors;
	ShowPage(EPage::DataErrors);
}

void SXWMainMenu::ShowPage(EPage NewPage)
{
	CurrentPage = NewPage;
	switch (NewPage)
	{
	case EPage::ConfirmQuit: PageHost->SetContent(BuildConfirmQuit()); break;
	case EPage::DataErrors:  PageHost->SetContent(BuildDataErrors()); break;
	case EPage::Loading:     PageHost->SetContent(BuildLoading()); break;
	case EPage::Workshop:
		PageHost->SetContent(
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(900.0f)
				.HeightOverride(520.0f)
				[
					SNew(SXWWorkshopPage)
					.OnOpenCharacterMaker(OnOpenCharacterMaker)
					.OnClose_Lambda([this]() { ShowPage(EPage::Main); })
				]
			]);
		break;
	default:                 PageHost->SetContent(BuildMainPage()); break;
	}
}

TSharedRef<SWidget> SXWMainMenu::BuildMainPage()
{
	return SNew(SBox);   // 主菜单是网页的（L9a-16，用户定 3 甲）：这一层只在工坊时露出来，回到这一页前台就把网页接回去
}

TSharedRef<SWidget> SXWMainMenu::BuildConfirmQuit()
{
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			BuildMainPage()
		]
		+ SOverlay::Slot()
		[
			SNew(SXWConfirmDialog)
			.Title(XWText::Get(TEXT("MainMenu.QuitTitle")))
			.Message(XWText::Get(TEXT("MainMenu.QuitMsg")))
			.ConfirmText(XWText::Get(TEXT("MainMenu.QuitConfirm")))
			.OnConfirm(OnQuit)
			.OnCancel_Lambda([this]() { ShowPage(EPage::Main); })
		];
}

TSharedRef<SWidget> SXWMainMenu::BuildDataErrors()
{
	// ER-6-10D D-0（用户定）：数据表有错不开局，把错误列表弹出来
	TSharedRef<SScrollBox> List = SNew(SScrollBox);
	for (const FString& Error : DataErrors)
	{
		List->AddSlot()
		.Padding(0.0f, 2.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Error))
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::Paper)
			.AutoWrapText(true)
		];
	}

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			BuildMainPage()
		]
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
			.WidthOverride(860.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(36.0f, 28.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(XWText::Get(TEXT("MainMenu.DataErrorsTitle")))
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::CinnabarHi)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.0f, 12.0f, 0.0f, 12.0f)
					[
						SNew(STextBlock)
						.Text(FText::FormatNamed(XWText::Get(TEXT("MainMenu.DataErrorsHint")),
							TEXT("Count"), FText::AsNumber(DataErrors.Num())))
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.MaxDesiredHeight(420.0f)
						[
							List
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.0f, 20.0f, 0.0f, 0.0f)
					[
						SNew(SXWButton)
						.Text(XWText::Get(TEXT("MainMenu.DataErrorsBack")))
						.Kind(EXWButtonKind::Primary)
						.MinWidth(150.0f)
						.OnClicked_Lambda([this]() { ShowPage(EPage::Main); })
					]
				]
			]
		];
}

TSharedRef<SWidget> SXWMainMenu::BuildLoading()
{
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
			SNew(STextBlock)
			.Text(LoadingText.IsEmpty() ? XWText::Get(TEXT("MainMenu.Loading")) : LoadingText)
			.Font(FXWStyle::Font(EXWFontSize::Title))
			.ColorAndOpacity(XWColors::GoldHi)
		];
}

FReply SXWMainMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	if (Key == EKeys::Escape)
	{
		switch (CurrentPage)
		{
		case EPage::Main:        ShowPage(EPage::ConfirmQuit); break;
		case EPage::ConfirmQuit: ShowPage(EPage::Main); break;
		default: break;
		}
		return FReply::Handled();
	}

	if (Key == EKeys::Enter && CurrentPage == EPage::ConfirmQuit)
	{
		OnQuit.ExecuteIfBound();
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

FReply SXWMainMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

int32 SXWMainMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// 主页（含其上的退出确认）在底部铺一条从透明到墨黑的压暗带
	if (CurrentPage == EPage::Main || CurrentPage == EPage::ConfirmQuit)
	{
		const FVector2f Size = AllottedGeometry.GetLocalSize();
		const float Band = FMath::Min(BottomShadeHeight, Size.Y);
		const FLinearColor Ink0(XWColors::Ink.R, XWColors::Ink.G, XWColors::Ink.B, 0.0f);
		const FLinearColor InkMid(XWColors::Ink.R, XWColors::Ink.G, XWColors::Ink.B, 0.5f);
		const FLinearColor InkFull(XWColors::Ink.R, XWColors::Ink.G, XWColors::Ink.B, 0.82f);

		// ⚠️ Orient_Horizontal = 渐变沿 Y 方向（Orient_Vertical 才是左右渐变）
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2D(0.0f, 0.0f), Ink0));
		Stops.Add(FSlateGradientStop(FVector2D(0.0f, Band * 0.45f), InkMid));
		Stops.Add(FSlateGradientStop(FVector2D(0.0f, Band), InkFull));

		FSlateDrawElement::MakeGradient(OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, Band), FSlateLayoutTransform(FVector2f(0.0f, Size.Y - Band))),
			MoveTemp(Stops), Orient_Horizontal);
	}

	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements,
		LayerId + 1, InWidgetStyle, bParentEnabled);
}

