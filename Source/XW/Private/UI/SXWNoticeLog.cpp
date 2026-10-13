// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWNoticeLog.h"

#include "Core/XWText.h"

#include "UI/XWNoticeText.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"


namespace
{

/** ⭐ 一条记录 → 标题与正文；⚠️ 文案被删掉时不留空白 */
void ResolveNoticeRow(const FXWNoticeRecord& Record, FText& OutTitle, FText& OutBody)
{
	const FXWNoticeDef* Def = FXWNoticeText::Get().Find(Record.NoticeId);
	if (Def == nullptr)
	{
		OutTitle = FText::GetEmpty();
		OutBody = FText::FormatNamed(XWText::Get(TEXT("NoticeLog.MissingText")), TEXT("Id"), FText::FromString(Record.NoticeId));
		return;
	}

	const FXWNoticeArgs Args = XWNoticeLog::ToArgs(Record);
	OutTitle = FXWNoticeText::Format(Def->Title, Args);
	OutBody = FXWNoticeText::Format(Def->Body, Args);
}

} // namespace


void SXWNoticeLog::Construct(const FArguments& InArgs)
{
	OnClose = InArgs._OnClose;
	OnTabChanged = InArgs._OnTabChanged;
	Records = InArgs._Records;
	Chronicle = InArgs._Chronicle;
	Stories = InArgs._Stories;
	Tab = FMath::Clamp(InArgs._InitialTab, 0, 2);

	List = SNew(SScrollBox);

	// 页签：布告 / 编年史 / 剧情（A-3f3）
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	const FText TabNames[3] = { XWText::Get(TEXT("NoticeLog.TabNotice")), XWText::Get(TEXT("NoticeLog.TabChronicle")), XWText::Get(TEXT("NoticeLog.TabStory")) };
	for (int32 T = 0; T < 3; ++T)
	{
		Tabs->AddSlot()
		.AutoWidth()
		.Padding(6.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(TabNames[T])
			.Kind(EXWButtonKind::Secondary)
			.MinWidth(140.0f)
			.bSelected_Lambda([this, T]() { return Tab == T; })
			.OnClicked_Lambda([this, T]() { SetTab(T); })
		];
	}

	// 编年史页的分组筛选（布告页时收起）
	TSharedRef<SHorizontalBox> Filters = SNew(SHorizontalBox)
		.Visibility_Lambda([this]() { return Tab != 0 ? EVisibility::Visible : EVisibility::Collapsed; });
	static const TCHAR* const Groups[] = { TEXT(""), TEXT("Civ"), TEXT("Person"), TEXT("World"), TEXT("God") };   // 编年史种类表的 Group（T-1b 起是 Id）
	for (const TCHAR* G : Groups)
	{
		const FString Key(G);
		Filters->AddSlot()
		.AutoWidth()
		.Padding(4.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(Key.IsEmpty() ? XWText::Get(TEXT("NoticeLog.GroupAll")) : XWText::Get(*(FString(TEXT("Chronicle.Group.")) + Key)))
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.Visibility_Lambda([this]() { return Tab == 1 ? EVisibility::Visible : EVisibility::Collapsed; })
			.bSelected_Lambda([this, Key]() { return Group == Key; })
			.OnClicked_Lambda([this, Key]() { Group = Key; RebuildList(); })
		];
	}

	// 剧情页的筛选：全部 / 犹格文明 / 别的文明
	static const TCHAR* const StoryFilters[] = { TEXT(""), TEXT("Yog"), TEXT("Others") };
	for (const TCHAR* F : StoryFilters)
	{
		const FString Key(F);
		Filters->AddSlot()
		.AutoWidth()
		.Padding(4.0f, 0.0f)
		[
			SNew(SXWButton)
			.Text(Key.IsEmpty() ? XWText::Get(TEXT("NoticeLog.StoryAll")) : Key == TEXT("Yog") ? XWText::Get(TEXT("NoticeLog.StoryYog")) : XWText::Get(TEXT("NoticeLog.StoryOthers")))
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.Visibility_Lambda([this]() { return Tab == 2 ? EVisibility::Visible : EVisibility::Collapsed; })
			.bSelected_Lambda([this, Key]() { return StoryFilter == Key; })
			.OnClicked_Lambda([this, Key]() { StoryFilter = Key; RebuildList(); })
		];
	}

	RebuildList();

	ChildSlot
	[
		SNew(SOverlay)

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
			.WidthOverride(900.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(40.0f, 30.0f))
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						Tabs
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.0f, 10.0f, 0.0f, 0.0f)
					[
						Filters
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 14.0f, 0.0f, 16.0f)
					[
						XWMakeDivider()
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.HeightOverride(480.0f)
						[
							List.ToSharedRef()
						]
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.0f, 22.0f, 0.0f, 0.0f)
					[
						SNew(SXWButton)
						.Text(XWText::Get(TEXT("NoticeLog.Close")))
						.Kind(EXWButtonKind::Secondary)
						.MinWidth(180.0f)
						.OnClicked(OnClose)
					]
				]
			]
		]
	];
}

void SXWNoticeLog::SetTab(int32 NewTab)
{
	if (Tab == NewTab) { return; }
	Tab = NewTab;
	OnTabChanged.ExecuteIfBound(Tab);
	RebuildList();
}

void SXWNoticeLog::RebuildList()
{
	List->ClearChildren();
	auto AddEmpty = [this](const FText& Text)
	{
		List->AddSlot()
		.Padding(0.0f, 24.0f)
		[
			SNew(STextBlock)
			.Text(Text)
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::PaperDim)
			.Justification(ETextJustify::Center)
		];
	};
	auto AddRow = [this](int32 Turn, const FText& GroupTag, const FText& Title, const FText& Body, bool bMajor)
	{
		List->AddSlot()
		.Padding(0.0f, 0.0f, 12.0f, 18.0f)
		[
			SNew(SVerticalBox)

			// 第 N 回合 · 分组 · 标题
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 14.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::FormatNamed(XWText::Get(TEXT("NoticeLog.TurnLabel")),
						TEXT("Turn"), FText::AsNumber(Turn, &FNumberFormattingOptions::DefaultNoGrouping())))
					.Font(FXWStyle::Font(EXWFontSize::Caption))
					.ColorAndOpacity(XWColors::PaperDim)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 14.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(GroupTag)
					.Font(FXWStyle::Font(EXWFontSize::Caption))
					.ColorAndOpacity(XWColors::GoldDim)
					.Visibility(GroupTag.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Text(Title)
					.Font(FXWStyle::Font(EXWFontSize::Subtitle, true))
					.ColorAndOpacity(XWColors::GoldHi)
					.Visibility(Title.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				]
			]

			// 正文
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(Body)
				.Font(FXWStyle::Font(EXWFontSize::Body, bMajor))
				.ColorAndOpacity(bMajor ? XWColors::CinnabarHi : XWColors::Paper)
				.AutoWrapText(true)
			]
		];
	};

	if (Tab == 0)
	{
		if (Records.Num() == 0) { AddEmpty(XWText::Get(TEXT("NoticeLog.Empty"))); return; }
		for (int32 Index = Records.Num() - 1; Index >= 0; --Index)   // ⭐ 倒序：最新的在上
		{
			FText Title;
			FText Body;
			ResolveNoticeRow(Records[Index], Title, Body);
			AddRow(Records[Index].Turn, FText::GetEmpty(), Title, Body, false);
		}
		return;
	}

	if (Tab == 2)   // 剧情（A-3f3）
	{
		int32 Shown = 0;
		for (int32 Index = Stories.Num() - 1; Index >= 0; --Index)   // 最新的在上
		{
			const FXWStoryLogRow& R = Stories[Index];
			if ((StoryFilter == TEXT("Yog") && !R.bYog) || (StoryFilter == TEXT("Others") && R.bYog)) { continue; }
			FText Body;
			if (R.Status == 2) { Body = XWText::Get(TEXT("NoticeLog.StoryAwaiting")); }
			else if (R.Status == 4) { Body = XWText::Get(TEXT("NoticeLog.StoryAwaitingModel")); }
			else if (R.Status == 3 && !R.Choices.IsEmpty())   // 大模型选的（A-3i）：带上理由
			{
				Body = R.Reason.IsEmpty() ? FText::FormatNamed(XWText::Get(TEXT("NoticeLog.StoryChoseModel")), TEXT("Choices"), FText::FromString(R.Choices))
					: FText::FormatNamed(XWText::Get(TEXT("NoticeLog.StoryChoseModelWhy")), TEXT("Choices"), FText::FromString(R.Choices), TEXT("Reason"), FText::FromString(R.Reason));
			}
			else if (!R.Choices.IsEmpty())
			{
				Body = FText::FormatNamed(R.Status == 1 ? XWText::Get(TEXT("NoticeLog.StoryChoseYou")) : XWText::Get(TEXT("NoticeLog.StoryChose")), TEXT("Choices"), FText::FromString(R.Choices));
			}
			AddRow(R.Turn, FText::FromString(R.Civ), FText::FromString(R.Summary), Body, R.Status == 2);
			++Shown;
		}
		if (Shown == 0) { AddEmpty(XWText::Get(TEXT("NoticeLog.EmptyStory"))); }
		return;
	}

	int32 Shown = 0;
	for (int32 Index = Chronicle.Num() - 1; Index >= 0; --Index)   // 最新的在上
	{
		const FChronicleEntry& E = Chronicle[Index];
		const XWChronicle::FKindInfo& Info = XWChronicle::GetKindInfo(E.Kind);
		if (!Group.IsEmpty() && Info.Group != Group) { continue; }
		AddRow(E.Turn, XWText::Get(*(FString(TEXT("Chronicle.Group.")) + Info.Group)), FText::GetEmpty(), FText::FromString(XWChronicle::Describe(E)), XWChronicle::GetImportance(E) >= 3);
		++Shown;
	}
	if (Shown == 0) { AddEmpty(XWText::Get(TEXT("NoticeLog.EmptyChronicle"))); }
}

FReply SXWNoticeLog::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// ⚠️ Esc 与 L 都在这里吃掉 —— ⭐ Esc 不能漏下去开暂停菜单，
	//    L 是「再按一下关掉」（面板开着时 PlayerTick 收不到键）。
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::L)
	{
		OnClose.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

