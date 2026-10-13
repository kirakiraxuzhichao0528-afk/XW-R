// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWGameOverPanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Story/StoryTable.h"
#include "Story/StoryTypes.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


void XWGameOver::Build(const FXWWorld& World, FCivilizationHandle Viewer, bool bAwakening, FXWGameOverData& Out)
{
	Out = FXWGameOverData();
	Out.bValid = true;
	const FStoryDef* Story = XWStory::FindStory(bAwakening ? TEXT("Notice.GameOver.Awakening") : TEXT("Notice.GameOver.YogFallen"));
	Out.Title = Story && !Story->Title.IsEmpty() ? Story->Title : FString(bAwakening ? TEXT("阿撒托斯苏醒") : TEXT("犹格文明覆灭"));
	Out.Message = Story && Story->Pages.Num() > 0 ? Story->Pages[0].Text : FString();

	// 坚持了几回合：本文明第一条「建城」到现在
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
	const FChronicleEntry* Founded = Entries.FindByPredicate([Viewer](const FChronicleEntry& E) { return E.Kind == EChronicleKind::CityFounded && E.Civ == Viewer; });
	Out.TurnLine = Founded
		? FString::Printf(TEXT("从第 %d 回合建起「%s」，到第 %d 回合"), Founded->Turn, *Founded->SubjectName, World.GetCurrentTurn())
		: FString::Printf(TEXT("第 %d 回合"), World.GetCurrentTurn());

	// 犹格看得见的最近 8 条（旧的在上）
	for (int32 I = Entries.Num() - 1; I >= 0 && Out.Events.Num() < 8; --I)
	{
		if (Viewer.IsSet() && !XWChronicle::IsVisibleTo(Entries[I], Viewer)) { continue; }
		Out.Events.Insert(XWChronicle::Describe(Entries[I]), 0);   // 句子里本来就有「第 n 回合」
	}

	// 几项计数：都从编年史里数本文明的
	auto Count = [&Entries, Viewer](EChronicleKind Kind)
	{
		int32 N = 0;
		for (const FChronicleEntry& E : Entries) { if (E.Kind == Kind && E.Civ == Viewer) { ++N; } }
		return N;
	};
	Out.Counts = FString::Printf(TEXT("晋升 %d 次 · 神迹通关 %d 个 · 构筑神迹建成 %d 座 · 主角从门后归来 %d 次"),
		Count(EChronicleKind::Promoted), Count(EChronicleKind::LandmarkCleared), Count(EChronicleKind::WonderBuilt), Count(EChronicleKind::ProtagonistReturned));
}

FString XWGameOver::Describe(const FXWGameOverData& D)
{
	if (!D.bValid) { return TEXT("失败画面没开"); }
	FString S = D.Title + TEXT("\n") + D.Message + TEXT("\n") + D.TurnLine;
	for (const FString& E : D.Events) { S += TEXT("\n  · ") + E; }
	S += TEXT("\n") + D.Counts + TEXT("\n按钮：读档 · 回主菜单 · 留下来看地图");
	return S;
}

// ---------------------------------------------------------------------------

void SXWGameOverPanel::Construct(const FArguments& InArgs)
{
	const FXWGameOverData& D = InArgs._Data;
	OnStay = InArgs._OnStay;
	TSharedRef<SVerticalBox> Events = SNew(SVerticalBox);
	for (const FString& E : D.Events)
	{
		Events->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(E)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
		];
	}
	if (D.Events.Num() == 0)
	{
		Events->AddSlot().AutoHeight() [ SNew(STextBlock).Text(XWText::Get(TEXT("GameOver.NoEvents"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim) ];
	}
	const FSimpleDelegate OnLoad = InArgs._OnLoad;
	const FSimpleDelegate OnMainMenu = InArgs._OnMainMenu;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(36.0f, 24.0f))
			[
				SNew(SBox).WidthOverride(720.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(D.Title)).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(XWColors::CinnabarHi)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 12.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock).Text(FText::FromString(D.Message)).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true).Justification(ETextJustify::Center)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f).HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(D.TurnLine)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::GoldHi)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 4.0f) [ XWMakeDivider() ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
					[
						SNew(STextBlock).Text(XWText::Get(TEXT("GameOver.LastEvents"))).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Gold)
					]
					+ SVerticalBox::Slot().AutoHeight() [ Events ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock).Text(FText::FromString(D.Counts)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 18.0f, 0.0f, 0.0f).HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
						[
							SNew(SXWButton).Kind(EXWButtonKind::Primary).Text(XWText::Get(TEXT("GameOver.Load"))).MinWidth(150.0f).OnClicked_Lambda([OnLoad]() { OnLoad.ExecuteIfBound(); })
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
						[
							SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("GameOver.Menu"))).MinWidth(150.0f).OnClicked_Lambda([OnMainMenu]() { OnMainMenu.ExecuteIfBound(); })
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
						[
							SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("GameOver.Stay"))).MinWidth(150.0f).OnClicked_Lambda([this]() { OnStay.ExecuteIfBound(); })
						]
					]
				]
			]
		]
	];
}

FReply SXWGameOverPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnStay.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

