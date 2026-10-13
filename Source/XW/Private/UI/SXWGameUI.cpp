// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWGameUI.h"

#include "Styling/SlateStyle.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "UI/SXWSettingsPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	/** 分隔线：两端淡出的细金线（样稿 .divider 的简化版） */
	TSharedRef<SWidget> MakeMenuTitle(const FText& Text)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FXWStyle::Font(EXWFontSize::Title, true))
			.ColorAndOpacity(XWColors::GoldHi)
			.Justification(ETextJustify::Center);
	}
}

// ============================================================================
// SXWTurnBar
// ============================================================================

void SXWTurnBar::Construct(const FArguments& InArgs)
{
	TAttribute<int32> Turn = InArgs._Turn;

	ChildSlot
	[
		SNew(SXWPanel)
		.Padding(FMargin(22.0f, 16.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 24.0f, 0.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text_Lambda([Turn]()
					{
						return FText::FormatNamed(XWText::Get(TEXT("GameUI.TurnFmt")), TEXT("Turn"), FText::AsNumber(Turn.Get(0)));
					})
					.Font(FXWStyle::Font(EXWFontSize::Subtitle, true))
					.ColorAndOpacity(XWColors::GoldHi)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(XWText::Get(TEXT("GameUI.TurnHintEvents")))
					.Font(FXWStyle::Font(EXWFontSize::Caption))
					.ColorAndOpacity(XWColors::PaperDim)
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SXWButton)
				.Text(InArgs._ButtonText.IsSet() ? InArgs._ButtonText : TAttribute<FText>(XWText::Get(TEXT("GameUI.NextTurn"))))
				.Kind(EXWButtonKind::Primary)
				.FontSize(EXWFontSize::Subtitle)
				.MinWidth(170.0f)
				.OnClicked(InArgs._OnNextTurn)
			]
		]
	];
}

// ============================================================================
// SXWPauseMenu
// ============================================================================

void SXWPauseMenu::Construct(const FArguments& InArgs)
{
	CurrentLook = InArgs._CurrentLook;
	CurrentTurn = InArgs._CurrentTurn;
	OnResume = InArgs._OnResume;
	OnSaveGame = InArgs._OnSaveGame;
	OnLoadSave = InArgs._OnLoadSave;
	OnSelectLook = InArgs._OnSelectLook;
	OnReturnToFrontEnd = InArgs._OnReturnToFrontEnd;
	TutorialGetter = InArgs._TutorialGetter;
	TutorialSetter = InArgs._TutorialSetter;
	OnQuit = InArgs._OnQuit;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim))
		]
		+ SOverlay::Slot()
		[
			SAssignNew(PageHost, SBox)
		]
	];

	ShowPage(EPage::Main);
}

void SXWPauseMenu::ResetToMainPage()
{
	ShowPage(EPage::Main);
}

void SXWPauseMenu::ShowPage(EPage Page)
{
	CurrentPage = Page;
	switch (Page)
	{
	case EPage::Looks:       PageHost->SetContent(BuildLooksPage()); break;
	case EPage::ConfirmQuit: PageHost->SetContent(BuildConfirmQuit()); break;
	case EPage::Save:
		PageHost->SetContent(
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(980.0f)
				[
					SAssignNew(SavePage, SXWSavePage)
					.CurrentTurn(CurrentTurn.Get(0))
					.OnClose_Lambda([this]() { ShowPage(EPage::Main); })
					.OnSave_Lambda([this](const FString& ExistingPath, const FString& Name)
					{
						const bool bOk = OnSaveGame.IsBound() && OnSaveGame.Execute(ExistingPath, Name);
						if (bOk)
						{
							ShowPage(EPage::Main);
						}
						return bOk;
					})
				]
			]);
		break;
	case EPage::Load:
		PageHost->SetContent(
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(980.0f)
				[
					SAssignNew(LoadPage, SXWLoadPage)
					.OnClose_Lambda([this]() { ShowPage(EPage::Main); })
					.OnLoad(OnLoadSave)
				]
			]);
		break;
	case EPage::Settings:
		PageHost->SetContent(
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(820.0f)
				[
					SAssignNew(SettingsPanel, SXWSettingsPanel)
					.OnClose_Lambda([this]() { ShowPage(EPage::Main); })
					.TutorialGetter(TutorialGetter)
					.TutorialSetter(TutorialSetter)
				]
			]);
		break;
	default:                 PageHost->SetContent(BuildMainPage()); break;
	}
}

TSharedRef<SWidget> SXWPauseMenu::BuildMainPage()
{
	TSharedRef<SVerticalBox> Buttons = SNew(SVerticalBox);

	auto AddButton = [&Buttons](TSharedRef<SWidget> Button, float Gap = 10.0f)
	{
		Buttons->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, Gap)[Button];
	};

	AddButton(SNew(SXWButton)
		.Text(XWText::Get(TEXT("GameUI.Resume")))
		.Kind(EXWButtonKind::Primary)
		.FontSize(EXWFontSize::Subtitle)
		.OnClicked(OnResume), 18.0f);

	AddButton(SNew(SXWButton)
		.Text(XWText::Get(TEXT("GameUI.Save")))
		.OnClicked_Lambda([this]() { ShowPage(EPage::Save); }));

	AddButton(SNew(SXWButton)
		.Text(XWText::Get(TEXT("GameUI.Load")))
		.OnClicked_Lambda([this]() { ShowPage(EPage::Load); }));

	AddButton(SNew(SXWButton)
		.Text(XWText::Get(TEXT("GameUI.Looks")))
		.OnClicked_Lambda([this]() { ShowPage(EPage::Looks); }));

	AddButton(SNew(SXWButton)
		.Text(XWText::Get(TEXT("GameUI.Settings")))
		.OnClicked_Lambda([this]() { ShowPage(EPage::Settings); }), 18.0f);

	AddButton(SNew(SXWButton)
		.Text(XWText::Get(TEXT("GameUI.ToFront")))
		.OnClicked(OnReturnToFrontEnd));

	AddButton(SNew(SXWButton)
		.Text(XWText::Get(TEXT("GameUI.Quit")))
		.OnClicked_Lambda([this]() { ShowPage(EPage::ConfirmQuit); }), 0.0f);

	return SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(380.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(40.0f, 30.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeMenuTitle(XWText::Get(TEXT("GameUI.PauseTitle")))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 22.0f)
					[
						XWMakeDivider()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Buttons
					]
				]
			]
		];
}

TSharedRef<SWidget> SXWPauseMenu::BuildLooksPage()
{
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);

	for (const FXWLookInfo& Info : XWLooks::GetAll())
	{
		const EXWLook Look = Info.Look;
		List->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SXWButton)
			.Text(Info.DisplayName)
			.Kind(EXWButtonKind::ListItem)
			.HAlign(HAlign_Left)
			.bSelected_Lambda([this, Look]() { return CurrentLook.Get(EXWLook::Num) == Look; })
			.OnClicked_Lambda([this, Look]()
			{
				// ⭐ 点了立刻换，留在列表里，方便来回比较
				OnSelectLook.ExecuteIfBound(Look);
			})
		];
	}

	return SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(380.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(40.0f, 30.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeMenuTitle(XWText::Get(TEXT("GameUI.LooksTitle")))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 16.0f)
					[
						XWMakeDivider()
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						List
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 18.0f, 0.0f, 0.0f)
					[
						SNew(SXWButton)
						.Text(XWText::Get(TEXT("GameUI.Back")))
						.OnClicked_Lambda([this]() { ShowPage(EPage::Main); })
					]
				]
			]
		];
}

TSharedRef<SWidget> SXWPauseMenu::BuildConfirmQuit()
{
	return SNew(SXWConfirmDialog)
		.Title(XWText::Get(TEXT("GameUI.QuitTitle")))
		.Message(XWText::Get(TEXT("GameUI.QuitMsg")))
		.ConfirmText(XWText::Get(TEXT("GameUI.QuitConfirm")))
		.OnConfirm(OnQuit)
		.OnCancel_Lambda([this]() { ShowPage(EPage::Main); });
}

FReply SXWPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	if (Key == EKeys::Escape)
	{
		switch (CurrentPage)
		{
		case EPage::Main:     OnResume.ExecuteIfBound(); break;
		case EPage::Settings: if (SettingsPanel.IsValid()) { SettingsPanel->HandleEscape(); } break;
		case EPage::Save:     if (SavePage.IsValid()) { SavePage->HandleEscape(); } break;
		case EPage::Load:     if (LoadPage.IsValid()) { LoadPage->HandleEscape(); } break;
		default:              ShowPage(EPage::Main); break;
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

