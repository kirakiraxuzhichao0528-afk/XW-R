// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWWorkshopPage.h"

#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#define LOCTEXT_NAMESPACE "XWWorkshop"

namespace
{
	/** ⭐ 左侧竖排的宽度。⚠️ 与开局向导美术页那条（520）不是一回事，那是内容条 */
	constexpr float SidebarWidth = 220.0f;

	TSharedRef<SWidget> MakeDivider()
	{
		return SNew(SBox)
			.HeightOverride(1.0f)
			[
				SNew(SImage)
				.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
				.ColorAndOpacity(XWColors::GoldDim)
			];
	}
}


void SXWWorkshopPage::Construct(const FArguments& InArgs)
{
	OnOpenCharacterMaker = InArgs._OnOpenCharacterMaker;
	OnClose = InArgs._OnClose;

	ChildSlot
	[
		SNew(SXWPanel)
		[
			SNew(SVerticalBox)

			// --- 标题 ---
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Title", "工坊"))
				.Font(FXWStyle::Font(EXWFontSize::Title, /*bBold*/ true))
				.ColorAndOpacity(XWColors::Gold)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 12.0f, 0.0f, 16.0f)
			[
				MakeDivider()
			]

			// --- ⭐ 左侧竖排 + 右侧内容 ---
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(SidebarWidth)
					[
						BuildSidebar()
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(20.0f, 0.0f)
				[
					SNew(SBox)
					.WidthOverride(1.0f)
					[
						SNew(SImage)
						.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
						.ColorAndOpacity(XWColors::GoldFaint)
					]
				]

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SAssignNew(ContentHost, SBox)
				]
			]

			// --- 返回 ---
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 20.0f, 0.0f, 0.0f)
			.HAlign(HAlign_Left)
			[
				SNew(SXWButton)
				.Text(LOCTEXT("Back", "返回"))
				.MinWidth(120.0f)
				.OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
			]
		]
	];

	SelectEntry(EEntry::CharacterMaker);
}


TSharedRef<SWidget> SXWWorkshopPage::BuildSidebar()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SXWButton)
			.Text(LOCTEXT("CharacterMaker", "角色制作"))
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Subtitle)
			.HAlign(HAlign_Left)
			.bSelected_Lambda([this]() { return Selected == EEntry::CharacterMaker; })
			.OnClicked_Lambda([this]() { SelectEntry(EEntry::CharacterMaker); })
		]

		// --- ⭐⭐ 后续内容用**一行注脚**交代 ---
		//
		//   ⚠️⚠️ **不摆一列点不动的置灰按钮。** 这个工程里反复出现同一条判断：
		//      ⭐ 「一个永远不成立的东西比没有更误导人」。
		//      ⚠️ 一排灰按钮会让人反复去点、去猜哪个能用。
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.VAlign(VAlign_Bottom)
		.Padding(8.0f, 24.0f, 8.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("MoreComing", "更多内容开发中"))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		];
}


TSharedRef<SWidget> SXWWorkshopPage::BuildContent() const
{
	// ⏳ 现在只有一条内容。⚠️ 加条目时这里改成 switch。
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("MakerTitle", "角色制作"))
			.Font(FXWStyle::Font(EXWFontSize::Subtitle, /*bBold*/ true))
			.ColorAndOpacity(XWColors::Gold)
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 14.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("MakerDesc",
				"随机生成一批角色挑一个留下，或者从头自由设定一个。\n"
				"捏好的角色存下来，之后可以读回来接着改。"))
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::Paper)
			.AutoWrapText(true)
		]

		// ⚠️ 说清楚它会换场景 —— ⭐ 点下去画面会整个变，不打招呼会像卡了
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("MakerNotice", "⚠️ 进入后会切换到角色制作，当前界面会关闭。"))
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
			.AutoWrapText(true)
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 26.0f, 0.0f, 0.0f)
		.HAlign(HAlign_Left)
		[
			SNew(SXWButton)
			.Text(LOCTEXT("Enter", "进入角色制作"))
			.Kind(EXWButtonKind::Primary)
			.FontSize(EXWFontSize::Subtitle)
			.MinWidth(200.0f)
			.OnClicked_Lambda([this]() { OnOpenCharacterMaker.ExecuteIfBound(); })
		];
}


void SXWWorkshopPage::SelectEntry(EEntry Entry)
{
	Selected = Entry;
	if (ContentHost.IsValid())
	{
		ContentHost->SetContent(BuildContent());
	}
}


FReply SXWWorkshopPage::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// ⭐ Esc 退回主菜单 —— ⚠️ 与设置页、读档页一致
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		OnClose.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

#undef LOCTEXT_NAMESPACE
