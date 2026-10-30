// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWGameUI.h"

#include "Styling/SlateStyle.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "UI/SXWSettingsPanel.h"
#include "UI/SXWTopBar.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"
#include "Core/XWParams.h"
#include "World/Aging.h"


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
// SXWTurnBar（R-9：右下一条猩红燕尾缎带，上面一行提醒，照界面原型的 #act）
// ============================================================================

void SXWTurnBar::Construct(const FArguments& InArgs)
{
	TAttribute<FText> Warn = InArgs._Warn;
	const TAttribute<FText> ButtonText = InArgs._ButtonText.IsSet() ? InArgs._ButtonText : TAttribute<FText>(XWText::Get(TEXT("GameUI.NextTurn")));

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
			.BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x0B, 0x07, 0x09, 0xDB)))
			.Padding(FMargin(12.0f, 4.0f))
			.Visibility_Lambda([Warn]() { return Warn.Get().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			[
				SNew(STextBlock).Text(Warn).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0xFF, 0xB3, 0xBC)))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
		[
			SNew(SBox)
			.WidthOverride(268.0f)
			.HeightOverride(78.0f)
			[
				SNew(SXWShapeButton)
				.Shape(EXWShape::Ribbon)
				.Fill(XWColors::Cinnabar)
				.FillHover(XWColors::CinnabarHi)
				.bStripes(true)
				.HoverShift(FVector2f(0.0f, -2.0f))
				.OnClicked(InArgs._OnNextTurn)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.0f) [ SNew(SBox) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(ButtonText).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(FLinearColor::White)
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 2.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock).Text(XWText::Get(TEXT("GameUI.EndTurnEn"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::RoseFaint)
					]
					+ SVerticalBox::Slot().FillHeight(1.0f) [ SNew(SBox) ]
				]
			]
		]
	];
}

// ============================================================================
// SXWCourtNav（R-9）
// ============================================================================

void SXWCourtNav::Construct(const FArguments& InArgs)
{
	TFunction<const FXWTopBarData*()> Get = InArgs._DataGetter;
	const FLinearColor TileFill = XWColors::InkPanel;
	const FLinearColor TileHover = FLinearColor::FromSRGBColor(FColor(0x30, 0x22, 0x28, 0xC8));

	// 大格：标题 + 英文小字，右边角标或说明（原型 .tile）
	auto Big = [&](const TCHAR* TitleKey, const TCHAR* EnKey, TFunction<FString(const FXWTopBarData&)> Meta, bool bBadge, FSimpleDelegate OnClick) -> TSharedRef<SWidget>
	{
		TSharedRef<SWidget> Right = bBadge
			? StaticCastSharedRef<SWidget>(
				SNew(SBox).MinDesiredWidth(30.0f).HeightOverride(30.0f)
				.Visibility_Lambda([Get, Meta]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D && !Meta(*D).IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					SNew(SXWShape).Fill(XWColors::Cinnabar).Padding(FMargin(8.0f, 0.0f))
					[
						SNew(SBox).VAlign(VAlign_Center).HAlign(HAlign_Center)
						[
							SNew(STextBlock)
							.Text_Lambda([Get, Meta]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D ? FText::FromString(Meta(*D)) : FText::GetEmpty(); })
							.Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(FLinearColor::White)
						]
					]
				])
			: StaticCastSharedRef<SWidget>(
				SNew(STextBlock)
				.Text_Lambda([Get, Meta]() { const FXWTopBarData* D = Get ? Get() : nullptr; return D ? FText::FromString(Meta(*D)) : FText::GetEmpty(); })
				.Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
				.Justification(ETextJustify::Right).AutoWrapText(true));

		return SNew(SBox)
			.HeightOverride(86.0f)
			[
				SNew(SXWShapeButton)
				.Shape(EXWShape::CutBottomRight)
				.Fill(TileFill)
				.FillHover(TileHover)
				.bBrackets(true)
				.bUnderline(true)
				.HoverShift(FVector2f(-8.0f, 0.0f))
				.Padding(FMargin(20.0f, 0.0f))
				.OnClicked(OnClick)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(XWText::Get(TitleKey)).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(XWColors::Paper) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ SNew(STextBlock).Text(XWText::Get(EnKey)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Right).Padding(12.0f, 0.0f, 0.0f, 0.0f)
					[
						Right
					]
				]
			];
	};

	// 小格：两列（原型 .minor .tile），底边金线
	auto Small = [&](const TCHAR* TitleKey, const TCHAR* EnKey, FSimpleDelegate OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.HeightOverride(62.0f)
			[
				SNew(SXWShapeButton)
				.Fill(TileFill)
				.FillHover(TileHover)
				.bUnderline(true)
				.UnderlineColor(XWColors::Gold)
				.HoverShift(FVector2f(-8.0f, 0.0f))
				.Padding(FMargin(16.0f, 0.0f))
				.OnClicked(OnClick)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.0f) [ SNew(SBox) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(XWText::Get(TitleKey)).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Paper) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(XWText::Get(EnKey)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim) ]
					+ SVerticalBox::Slot().FillHeight(1.0f) [ SNew(SBox) ]
				]
			];
	};

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(300.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				Big(TEXT("CourtNav.Memorials"), TEXT("CourtNav.MemorialsEn"),
					[](const FXWTopBarData& D) { return D.MemorialsPending > 0 ? FString::FromInt(D.MemorialsPending) : FString(); }, true, InArgs._OnMemorials)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				Big(TEXT("CourtNav.Policy"), TEXT("CourtNav.PolicyEn"), [](const FXWTopBarData& D) { return D.Policy; }, false, InArgs._OnPolicy)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				Big(TEXT("CourtNav.Oracle"), TEXT("CourtNav.OracleEn"), [](const FXWTopBarData& D) { return D.Oracle; }, false, InArgs._OnOracle)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ Small(TEXT("CourtNav.StarChart"), TEXT("CourtNav.StarChartEn"), InArgs._OnStarChart) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4.0f, 0.0f, 0.0f, 0.0f) [ Small(TEXT("CourtNav.Methods"), TEXT("CourtNav.MethodsEn"), InArgs._OnMethods) ]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f) [ Small(TEXT("CourtNav.Church"), TEXT("CourtNav.ChurchEn"), InArgs._OnChurch) ]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4.0f, 0.0f, 0.0f, 0.0f) [ Small(TEXT("CourtNav.King"), TEXT("CourtNav.KingEn"), InArgs._OnKing) ]
			]
		]
	];
}

// ============================================================================
// SXWTurnBanner（R-9）
// ============================================================================

namespace
{
	constexpr double BannerSeconds = 1.9;

	/** 0..1 的缓出（原型 cubic-bezier(.2,.8,.2,1) 的近似） */
	float EaseOut(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return 1.0f - FMath::Pow(1.0f - T, 3.0f); }
	float EaseIn(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return T * T * T; }
}

void SXWTurnBanner::Construct(const FArguments& InArgs)
{
	Turn = InArgs._Turn;
	SubText = InArgs._SubText;
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(true);
}

void SXWTurnBanner::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	Now = InCurrentTime;
	const int32 T = Turn.Get(0);
	if (T != LastTurn)
	{
		const int32 TurnsPerYear = FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
		if (LastTurn >= 0 && T > LastTurn && T % TurnsPerYear == 0)   // 只在新年那一回合放（同 XWAging::IsNewYear；2026-10-30 用户定：每回合放太频繁）；第一次拿到（开局、读档）不放；读到更早的回合也不放
		{
			StartTime = InCurrentTime;
			ShownBig = FText::FormatNamed(XWText::Get(TEXT("GameUI.YearFmt")), TEXT("Year"), FText::AsNumber(T / TurnsPerYear));
			ShownSub = SubText.Get(FText::GetEmpty());
			ShownEn = FText::FormatNamed(XWText::Get(TEXT("GameUI.TurnEnFmt")), TEXT("Turn"), FText::FromString(FString::Printf(TEXT("%02d"), T)));
		}
		LastTurn = T;
	}
}

int32 SXWTurnBanner::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float K = (float)((Now - StartTime) / BannerSeconds);
	if (K < 0.0f || K >= 1.0f) { return LayerId; }

	// 横带：0~14% 张开，14~82% 停住，82~100% 合上（原型 @keyframes band）
	const float Open = K < 0.14f ? EaseOut(K / 0.14f) : (K < 0.82f ? 1.0f : 1.0f - EaseIn((K - 0.82f) / 0.18f));
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const float BandH = 150.0f * Open;
	const float CentreY = Size.Y * 0.47f;
	const FGeometry Band = AllottedGeometry.MakeChild(FVector2f(Size.X, BandH), FSlateLayoutTransform(FVector2f(0.0f, CentreY - BandH * 0.5f)));
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, Band.ToPaintGeometry(), FXWStyle::Get().GetBrush(FXWStyle::BrushWhite), ESlateDrawEffect::None, XWColors::Cinnabar);
	XWPaintStripes(OutDrawElements, LayerId + 1, Band, Band.GetLocalSize(), 14.0f, FLinearColor(0.0f, 0.0f, 0.0f, 0.12f));

	// 字：0~20% 从左 160 滑进，20~80% 慢慢右移 20，80~100% 往右滑出（原型 @keyframes slide）
	float Dx = 0.0f;
	float Alpha = 1.0f;
	if (K < 0.2f) { const float E = EaseOut(K / 0.2f); Dx = -160.0f * (1.0f - E); Alpha = E; }
	else if (K < 0.8f) { Dx = 20.0f * (K - 0.2f) / 0.6f; }
	else { const float E = EaseIn((K - 0.8f) / 0.2f); Dx = 20.0f + 140.0f * E; Alpha = 1.0f - E; }

	FSlateFontInfo BigFont = FXWStyle::Font(EXWFontSize::Display, true);
	BigFont.Size = 46.0f;
	BigFont.LetterSpacing = 300;
	const FSlateFontInfo SubFont = FXWStyle::Font(EXWFontSize::Title, true);
	const FSlateFontInfo EnFont = FXWStyle::Font(EXWFontSize::Caption);
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FVector2f BigSize = FVector2f(Measure->Measure(ShownBig, BigFont));
	const FVector2f SubSize = FVector2f(Measure->Measure(ShownSub, SubFont));
	const FVector2f EnSize = FVector2f(Measure->Measure(ShownEn, EnFont));
	const float Gap = 28.0f;
	const float TotalW = BigSize.X + Gap + FMath::Max(SubSize.X, EnSize.X);
	const float X0 = (Size.X - TotalW) * 0.5f + Dx;

	OutDrawElements.PushClip(FSlateClippingZone(Band));
	auto Text = [&](const FText& T, const FSlateFontInfo& Font, const FVector2f& Pos, const FLinearColor& C)
	{
		FLinearColor Col = C;
		Col.A *= Alpha;
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, 200.0f), FSlateLayoutTransform(Pos)), T, Font, ESlateDrawEffect::None, Col);
	};
	Text(ShownBig, BigFont, FVector2f(X0, CentreY - BigSize.Y * 0.5f), FLinearColor::White);
	const float SubX = X0 + BigSize.X + Gap;
	const float SubTop = CentreY - (SubSize.Y + 4.0f + EnSize.Y) * 0.5f;
	Text(ShownSub, SubFont, FVector2f(SubX, SubTop), FLinearColor::White);
	Text(ShownEn, EnFont, FVector2f(SubX, SubTop + SubSize.Y + 4.0f), XWColors::RoseFaint);
	OutDrawElements.PopClip();

	return LayerId + 2;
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

