// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWNoticeCard.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


void SXWNoticeCard::Construct(const FArguments& InArgs)
{
	Index = InArgs._Index;
	Total = InArgs._Total;
	OnDismiss = InArgs._OnDismiss;

	ChildSlot
	[
		SNew(SOverlay)

		// --- 全屏压暗 ---
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim))
		]

		// --- 居中的卡片 ---
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(620.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(40.0f, 32.0f))
				[
					SNew(SVerticalBox)

					// 标题
					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(InArgs._Title)
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
						// ⚠️ 标题可以空（Toast 档的条目没有标题）—— ⭐ 空的时候不占位
						.Visibility_Lambda([Title = InArgs._Title]()
						{
							return Title.Get().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
						})
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 14.0f, 0.0f, 14.0f)
					[
						XWMakeDivider()
					]

					// 正文
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 6.0f, 0.0f, 28.0f)
					[
						SNew(STextBlock)
						.Text(InArgs._Body)
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::Paper)
						// ⭐ 正文可能有好几行（表里用 \n 换行），⚠️ 也可能很长
						.AutoWrapText(true)
						.Justification(ETextJustify::Center)
						.LineHeightPercentage(1.35f)
					]

					// 「知道了」+ 右下角的「1 / 3」
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SOverlay)

						+ SOverlay::Slot()
						.HAlign(HAlign_Center)
						[
							SNew(SXWButton)
							.Text(XWText::Get(TEXT("NoticeCard.Dismiss")))
							.Kind(EXWButtonKind::Primary)
							.MinWidth(180.0f)
							.OnClicked(OnDismiss)
						]

						// ⚠️ 只有排着队的时候才出现 —— ⭐ 只有一条时「1 / 1」是噪音
						+ SOverlay::Slot()
						.HAlign(HAlign_Right)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(FXWStyle::Font(EXWFontSize::Caption))
							.ColorAndOpacity(XWColors::PaperDim)
							.Visibility_Lambda([this]()
							{
								return (Total.Get(0) > 1) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
							})
							.Text_Lambda([this]()
							{
								return FText::FormatNamed(XWText::Get(TEXT("NoticeCard.Progress")),
									TEXT("Index"), FText::AsNumber(Index.Get(0)),
									TEXT("Total"), FText::AsNumber(Total.Get(0)));
							})
						]
					]
				]
			]
		]
	];
}

FReply SXWNoticeCard::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// ⚠️⚠️ Esc **在这里被吃掉** —— ⭐ 不能让它掉进暂停菜单：
	//    玩家按 Esc 的意思是「关掉眼前这个」，不是「打开另一个」。
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Escape)
	{
		OnDismiss.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

