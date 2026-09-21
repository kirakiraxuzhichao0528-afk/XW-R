// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWNoticeLog.h"

#include "UI/XWNoticeText.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWNoticeLog"

namespace
{

/** ⭐ 一条记录 → 标题与正文；⚠️ 文案被删掉时不留空白 */
void ResolveNoticeRow(const FXWNoticeRecord& Record, FText& OutTitle, FText& OutBody)
{
	const FXWNoticeDef* Def = FXWNoticeText::Get().Find(Record.NoticeId);
	if (Def == nullptr)
	{
		OutTitle = FText::GetEmpty();
		OutBody = FText::Format(
			LOCTEXT("MissingText", "（文本已不存在：{0}）"), FText::FromString(Record.NoticeId));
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

	TSharedRef<SScrollBox> List = SNew(SScrollBox);

	const TArray<FXWNoticeRecord>& Records = InArgs._Records;

	if (Records.Num() == 0)
	{
		List->AddSlot()
		.Padding(0.0f, 24.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("Empty", "还没有布告。"))
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::PaperDim)
			.Justification(ETextJustify::Center)
		];
	}

	// ⭐ 倒序：最新的在上
	for (int32 Index = Records.Num() - 1; Index >= 0; --Index)
	{
		const FXWNoticeRecord& Record = Records[Index];

		FText Title;
		FText Body;
		ResolveNoticeRow(Record, Title, Body);

		List->AddSlot()
		.Padding(0.0f, 0.0f, 12.0f, 18.0f)
		[
			SNew(SVerticalBox)

			// 第 N 回合 · 标题
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 14.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("TurnLabel", "第 {0} 回合"),
						FText::AsNumber(Record.Turn, &FNumberFormattingOptions::DefaultNoGrouping())))
					.Font(FXWStyle::Font(EXWFontSize::Caption))
					.ColorAndOpacity(XWColors::PaperDim)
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
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::Paper)
				.AutoWrapText(true)
			]
		];
	}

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
						SNew(STextBlock)
						.Text(LOCTEXT("Title", "布告"))
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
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
							List
						]
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					.Padding(0.0f, 22.0f, 0.0f, 0.0f)
					[
						SNew(SXWButton)
						.Text(LOCTEXT("Close", "关闭（L）"))
						.Kind(EXWButtonKind::Secondary)
						.MinWidth(180.0f)
						.OnClicked(OnClose)
					]
				]
			]
		]
	];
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

#undef LOCTEXT_NAMESPACE
