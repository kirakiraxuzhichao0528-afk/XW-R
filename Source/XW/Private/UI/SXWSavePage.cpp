// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWSavePage.h"

#include "Styling/SlateStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "UI/SXWLoadPage.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#define LOCTEXT_NAMESPACE "XWSavePage"

namespace
{
	constexpr float ListHeight = 340.0f;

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

void SXWSavePage::Construct(const FArguments& InArgs)
{
	OnClose = InArgs._OnClose;
	OnSave = InArgs._OnSave;
	CurrentTurn = InArgs._CurrentTurn;

	ChildSlot
	[
		SNew(SOverlay)

		+ SOverlay::Slot()
		[
			SNew(SXWPanel)
			.Padding(FMargin(40.0f, 28.0f))
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Title", "保存游戏"))
					.Font(FXWStyle::Font(EXWFontSize::Title, true))
					.ColorAndOpacity(XWColors::GoldHi)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 16.0f, 0.0f, 16.0f)
				[
					MakeDivider()
				]

				// --- 存档名 ----------------------------------------------------------
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("NameLabel", "存档名"))
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::Paper)
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SAssignNew(NameBox, SEditableTextBox)
						.Style(&FXWStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(FXWStyle::EditableTextBox))
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.SelectAllTextWhenFocused(true)
						.HintText_Lambda([this]() { return FText::FromString(GetDefaultName()); })
						.OnTextChanged_Lambda([this](const FText& Text)
						{
							// 超长就截断
							if (Text.ToString().Len() > XWSaveFile::MaxNameLength)
							{
								NameBox->SetText(FText::FromString(Text.ToString().Left(XWSaveFile::MaxNameLength)));
							}
							ErrorText = FText::GetEmpty();
						})
						.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type CommitType)
						{
							if (CommitType == ETextCommit::OnEnter)
							{
								RequestSave();
							}
						})
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 16.0f, 0.0f, 8.0f)
				[
					MakeDivider()
				]

				// --- 列表 ------------------------------------------------------------
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(ListHeight)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(ListBox, SVerticalBox)
						]
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 8.0f, 0.0f, 16.0f)
				[
					MakeDivider()
				]

				// --- 按钮 ------------------------------------------------------------
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Text(LOCTEXT("Delete", "删除"))
						.MinWidth(150.0f)
						.IsEnabled_Lambda([this]() { return GetSelected() != nullptr; })
						.OnClicked_Lambda([this]() { Confirm = EConfirm::Delete; })
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([this]() { return ErrorText; })
						.Font(FXWStyle::Font(EXWFontSize::Body))
						.ColorAndOpacity(XWColors::CinnabarHi)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(SXWButton)
						.Text(LOCTEXT("Back", "返回"))
						.MinWidth(150.0f)
						.OnClicked(OnClose)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Text_Lambda([this]()
						{
							return GetSelected() ? LOCTEXT("Overwrite", "覆盖") : LOCTEXT("Save", "保存");
						})
						.Kind(EXWButtonKind::Primary)
						.MinWidth(150.0f)
						.OnClicked_Lambda([this]() { RequestSave(); })
					]
				]
			]
		]

		// --- 覆盖 / 删除确认 --------------------------------------------------------
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return Confirm != EConfirm::None ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SXWConfirmDialog)
				.Title(LOCTEXT("ConfirmTitle", "确认"))
				.Message_Lambda([this]()
				{
					const FXWSaveSummary* Selected = GetSelected();
					if (!Selected)
					{
						return FText::GetEmpty();
					}
					const FText Target = FText::Format(LOCTEXT("Target", "{0} · 第 {1} 回合"),
						XWSaveFile::GetDisplayName(*Selected), FText::AsNumber(Selected->Turn));
					return Confirm == EConfirm::Delete
						? FText::Format(LOCTEXT("DeleteMsg", "删除「{0}」？删除后无法恢复。"), Target)
						: FText::Format(LOCTEXT("OverwriteMsg", "用当前进度覆盖「{0}」？"), Target);
				})
				.ConfirmText(LOCTEXT("ConfirmOk", "确定"))
				.OnConfirm_Lambda([this]()
				{
					const EConfirm Was = Confirm;
					Confirm = EConfirm::None;
					if (Was == EConfirm::Delete)
					{
						DeleteSelected();
					}
					else
					{
						DoSave();
					}
				})
				.OnCancel_Lambda([this]() { Confirm = EConfirm::None; })
			]
		]
	];

	RefreshList();
}

void SXWSavePage::RefreshList()
{
	XWSaveFile::ListSaves(Saves, XWSaveFile::ManualPrefix);

	ListBox->ClearChildren();

	// 第一行：新建存档
	ListBox->AddSlot()
	.AutoHeight()
	.Padding(0.0f, 2.0f)
	[
		SNew(SBorder)
		.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
		.Padding(FMargin(14.0f, 12.0f))
		.BorderBackgroundColor_Lambda([this]()
		{
			return FSlateColor(SelectedIndex == INDEX_NONE ? XWColors::GoldFaint : FLinearColor::Transparent);
		})
		.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent&)
		{
			SelectNew();
			return FReply::Handled();
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 12.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(6.0f)
				.HeightOverride(6.0f)
				[
					SNew(SImage)
					.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
					.ColorAndOpacity_Lambda([this]()
					{
						return SelectedIndex == INDEX_NONE ? XWColors::CinnabarHi : FLinearColor::Transparent;
					})
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("NewSave", "＋ 新建存档"))
				.Font(FXWStyle::Font(EXWFontSize::Body, true))
				.ColorAndOpacity_Lambda([this]()
				{
					return FSlateColor(SelectedIndex == INDEX_NONE ? XWColors::GoldHi : XWColors::Paper);
				})
			]
		]
	];

	for (int32 i = 0; i < Saves.Num(); ++i)
	{
		ListBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 2.0f)
		[
			SXWLoadPage::MakeSaveRow(Saves[i],
				TAttribute<bool>::CreateLambda([this, i]() { return SelectedIndex == i; }),
				FSimpleDelegate::CreateLambda([this, i]() { SelectExisting(i); }),
				FSimpleDelegate::CreateLambda([this, i]() { SelectExisting(i); RequestSave(); }))
		];
	}

	SelectNew();
}

void SXWSavePage::SelectNew()
{
	SelectedIndex = INDEX_NONE;
	ErrorText = FText::GetEmpty();
	if (NameBox.IsValid())
	{
		NameBox->SetText(FText::FromString(GetDefaultName()));
	}
}

void SXWSavePage::SelectExisting(int32 Index)
{
	if (!Saves.IsValidIndex(Index))
	{
		return;
	}
	SelectedIndex = Index;
	ErrorText = FText::GetEmpty();
	if (NameBox.IsValid())
	{
		NameBox->SetText(XWSaveFile::GetDisplayName(Saves[Index]));
	}
}

const FXWSaveSummary* SXWSavePage::GetSelected() const
{
	return Saves.IsValidIndex(SelectedIndex) ? &Saves[SelectedIndex] : nullptr;
}

FString SXWSavePage::GetDefaultName() const
{
	return FText::Format(LOCTEXT("DefaultName", "第 {0} 回合"), FText::AsNumber(CurrentTurn)).ToString();
}

FString SXWSavePage::GetEnteredName() const
{
	FString Name = NameBox.IsValid() ? NameBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (Name.IsEmpty())
	{
		Name = GetDefaultName();
	}
	return Name.Left(XWSaveFile::MaxNameLength);
}

void SXWSavePage::RequestSave()
{
	if (Confirm != EConfirm::None)
	{
		return;
	}
	if (GetSelected())
	{
		Confirm = EConfirm::Overwrite;
		return;
	}
	DoSave();
}

void SXWSavePage::DoSave()
{
	const FXWSaveSummary* Selected = GetSelected();
	const FString ExistingPath = Selected ? Selected->Path : FString();

	const bool bOk = OnSave.IsBound() && OnSave.Execute(ExistingPath, GetEnteredName());
	if (!bOk)
	{
		ErrorText = LOCTEXT("SaveFailed", "保存失败");
	}
}

void SXWSavePage::DeleteSelected()
{
	if (const FXWSaveSummary* Selected = GetSelected())
	{
		XWSaveFile::DeleteSave(Selected->Path);
	}
	RefreshList();
}

void SXWSavePage::HandleEscape()
{
	if (Confirm != EConfirm::None)
	{
		Confirm = EConfirm::None;
		return;
	}
	OnClose.ExecuteIfBound();
}

#undef LOCTEXT_NAMESPACE
