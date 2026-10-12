// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWNewspaperPanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Core/XWParams.h"
#include "Story/StoryTable.h"
#include "Story/StoryTypes.h"
#include "World/Newspaper.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWNewspaper"

FString FXWNewspaperData::Signature() const
{
	return FString::Printf(TEXT("%d|%d|"), Number, Published) + Header + Note + FString::Join(Items, TEXT("|"));
}

void XWNewspaperPanel::Build(const FXWWorld& World, int32 Number, FXWNewspaperData& Out)
{
	Out = FXWNewspaperData();
	Out.bValid = true;
	Out.Published = XWNewspaper::GetPublishedCount(World);
	const FStoryDef* Story = XWStory::FindStory(TEXT("Notice.Newspaper"));
	Out.Opening = Story && Story->Pages.Num() > 0 ? Story->Pages[0].Text : FString();
	if (Out.Published == 0)
	{
		Out.Header = Story && !Story->Title.IsEmpty() ? Story->Title : FString(TEXT("报纸"));
		Out.Note = FString::Printf(TEXT("第 %d 回合出第一期"), FMath::Max(1, XWParams::Get<FNewspaperParams>().PeriodTurns));
		return;
	}
	Out.Number = Number <= 0 ? Out.Published : FMath::Clamp(Number, 1, Out.Published);
	FNewspaperIssue Issue;
	XWNewspaper::BuildIssue(World, Out.Number, Issue);
	Out.Header = FString::Printf(TEXT("%s · 第 %d 期 · 第 %d ~ %d 回合"), Story && !Story->Title.IsEmpty() ? *Story->Title : TEXT("报纸"), Issue.Number, Issue.FirstTurn, Issue.LastTurn);
	for (const FNewspaperItem& Item : Issue.Items) { Out.Items.Add(Item.Text); }
	Out.Note = Issue.Candidates == 0 ? FString(TEXT("这一段没有记下什么事"))
		: Issue.Candidates > Issue.Items.Num() ? FString::Printf(TEXT("这一段一共 %d 件事，挑了重要的 %d 件"), Issue.Candidates, Issue.Items.Num())
		: FString::Printf(TEXT("这一段一共 %d 件事"), Issue.Candidates);
}

FString XWNewspaperPanel::Describe(const FXWNewspaperData& D)
{
	if (!D.bValid) { return TEXT("报纸面板没开"); }
	FString S = FString::Printf(TEXT("%s（共 %d 期）\n%s"), *D.Header, D.Published, *D.Opening);
	for (const FString& Item : D.Items) { S += TEXT("\n  · ") + Item; }
	S += TEXT("\n") + D.Note;
	return S;
}

// ---------------------------------------------------------------------------

void SXWNewspaperPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnClose = InArgs._OnClose;
	OnAction = InArgs._OnAction;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(28.0f, 18.0f))
			[
				SNew(SBox).WidthOverride(720.0f).MaxDesiredHeight(680.0f)
				[
					SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Body, SVerticalBox) ]
				]
			]
		]
	];
	Rebuild();
}

void SXWNewspaperPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWNewspaperData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWNewspaperPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWNewspaperPanel::Rebuild()
{
	if (!Body.IsValid()) { return; }
	Body->ClearChildren();
	const FXWNewspaperData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	Body->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(D->Header)).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(XWColors::GoldHi).AutoWrapText(true)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(LOCTEXT("Close", "关闭（Esc）")).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
		]
	];
	Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 6.0f)
	[
		SNew(STextBlock).Text(FText::FromString(D->Opening)).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
	];
	Body->AddSlot().AutoHeight().Padding(0.0f, 4.0f) [ XWMakeDivider() ];
	for (const FString& Item : D->Items)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 4.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Item)).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
		];
	}
	Body->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
	[
		SNew(STextBlock).Text(FText::FromString(D->Note)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim)
	];
	if (D->Published > 0)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 12.0f, 0.0f, 0.0f).HAlign(HAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
			[
				SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(LOCTEXT("Prev", "‹ 上一期")).IsEnabled(D->Number > 1).OnClicked_Lambda([this]() { OnAction.ExecuteIfBound(0); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d / %d"), D->Number, D->Published))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::GoldHi)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
			[
				SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(LOCTEXT("Next", "下一期 ›")).IsEnabled(D->Number < D->Published).OnClicked_Lambda([this]() { OnAction.ExecuteIfBound(1); })
			]
		];
	}
}

#undef LOCTEXT_NAMESPACE
