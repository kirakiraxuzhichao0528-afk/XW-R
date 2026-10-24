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
	const FStoryDef* Story = XWStory::FindStory(bAwakening ? TEXT("Notice.GameOver.Awakening") : TEXT("Notice.GameOver.Demise"));
	Out.Title = Story && !Story->Title.IsEmpty() ? Story->Title : XWText::Str(bAwakening ? TEXT("GameOver.TitleAwakening") : TEXT("GameOver.TitleDemise"));
	Out.Message = Story && Story->Pages.Num() > 0 ? Story->Pages[0].Text : FString();
	if (!bAwakening && !World.EndingWho.IsEmpty())   // 灭亡结局：主角怎么死的（L2d；按死因细分的结局剧情与本朝史在 L8a）
	{
		const FName Cause = World.EndingCause;
		const FString Line = Cause == TEXT("Slain") ? XWText::Fmt(TEXT("GameOver.CauseSlain"), TEXT("Who"), FText::FromString(World.EndingWho), TEXT("Slayer"), FText::FromString(World.EndingSlayer))
			: Cause == TEXT("OldAge") ? XWText::Fmt(TEXT("GameOver.CauseOldAge"), TEXT("Who"), FText::FromString(World.EndingWho))
			: Cause == TEXT("Sacrifice") ? XWText::Fmt(TEXT("GameOver.CauseSacrifice"), TEXT("Who"), FText::FromString(World.EndingWho))
			: Cause == TEXT("Overwork") ? XWText::Fmt(TEXT("GameOver.CauseOverwork"), TEXT("Who"), FText::FromString(World.EndingWho))   // 透支累死（L3a-1）
			: XWText::Fmt(TEXT("GameOver.CauseOther"), TEXT("Who"), FText::FromString(World.EndingWho));
		Out.Message = Out.Message.IsEmpty() ? Line : Line + TEXT("\n") + Out.Message;
	}

	// 坚持了几回合：本文明第一条「建城」到现在
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
	const FChronicleEntry* Founded = Entries.FindByPredicate([Viewer](const FChronicleEntry& E) { return E.Kind == EChronicleKind::CityFounded && E.Civ == Viewer; });
	Out.TurnLine = Founded
		? XWText::Fmt(TEXT("GameOver.TurnLineFounded"), TEXT("Founded"), XWText::Int(Founded->Turn), TEXT("City"), FText::FromString(Founded->SubjectName), TEXT("Turn"), XWText::Int(World.GetCurrentTurn()))
		: XWText::Fmt(TEXT("GameOver.TurnLine"), TEXT("Turn"), XWText::Int(World.GetCurrentTurn()));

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
	Out.Counts = XWText::Fmt(TEXT("GameOver.Counts"),
		TEXT("Promoted"), XWText::Int(Count(EChronicleKind::Promoted)), TEXT("Landmarks"), XWText::Int(Count(EChronicleKind::LandmarkCleared)),
		TEXT("Wonders"), XWText::Int(Count(EChronicleKind::WonderBuilt)));
}

FString XWGameOver::Describe(const FXWGameOverData& D)
{
	if (!D.bValid) { return TEXT("game over screen is not open"); }
	FString S = D.Title + TEXT("\n") + D.Message + TEXT("\n") + D.TurnLine;
	for (const FString& E : D.Events) { S += TEXT("\n  · ") + E; }
	S += TEXT("\n") + D.Counts + TEXT("\nButtons: ") + XWText::Str(TEXT("GameOver.Load")) + TEXT(" / ") + XWText::Str(TEXT("GameOver.Menu")) + TEXT(" / ") + XWText::Str(TEXT("GameOver.Stay"));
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

