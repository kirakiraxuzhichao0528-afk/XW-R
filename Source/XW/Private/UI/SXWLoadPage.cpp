// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWLoadPage.h"

#include "Styling/SlateStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "Core/XWText.h"


namespace
{
	constexpr float LoadListHeight = 400.0f;

	/** 单行里一格文字 */
	TSharedRef<SWidget> MakeCell(const FText& Text, EXWFontSize Size, const FLinearColor& Color)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FXWStyle::Font(Size))
			.ColorAndOpacity(Color);
	}
}

void SXWLoadPage::Construct(const FArguments& InArgs)
{
	OnClose = InArgs._OnClose;
	OnLoad = InArgs._OnLoad;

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
					.Text(XWText::Get(TEXT("LoadPage.Title")))
					.Font(FXWStyle::Font(EXWFontSize::Title, true))
					.ColorAndOpacity(XWColors::GoldHi)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 16.0f, 0.0f, 8.0f)
				[
					XWMakeDivider()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(LoadListHeight)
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
					XWMakeDivider()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Text(XWText::Get(TEXT("LoadPage.Delete")))
						.MinWidth(150.0f)
						.IsEnabled_Lambda([this]() { return GetSelected() != nullptr; })
						.OnClicked_Lambda([this]() { bConfirmingDelete = true; })
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 16.0f, 0.0f)
					[
						SNew(SXWButton)
						.Text(XWText::Get(TEXT("LoadPage.Back")))
						.MinWidth(150.0f)
						.OnClicked(OnClose)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SXWButton)
						.Text(XWText::Get(TEXT("LoadPage.Load")))
						.Kind(EXWButtonKind::Primary)
						.MinWidth(150.0f)
						.IsEnabled_Lambda([this]()
						{
							const FXWSaveSummary* Selected = GetSelected();
							return Selected && Selected->IsLoadable();
						})
						.OnClicked_Lambda([this]() { LoadSelected(); })
					]
				]
			]
		]

		// --- 删除确认 ------------------------------------------------------------
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return bConfirmingDelete ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SXWConfirmDialog)
				.Title(XWText::Get(TEXT("LoadPage.DeleteTitle")))
				.Message_Lambda([this]()
				{
					const FXWSaveSummary* Selected = GetSelected();
					return Selected
						? FText::FormatNamed(XWText::Get(TEXT("LoadPage.DeleteMsg")),
							TEXT("Name"), XWSaveFile::GetDisplayName(*Selected),
							TEXT("Turn"), FText::AsNumber(Selected->Turn))
						: FText::GetEmpty();
				})
				.ConfirmText(XWText::Get(TEXT("LoadPage.DeleteConfirm")))
				.OnConfirm_Lambda([this]() { DeleteSelected(); })
				.OnCancel_Lambda([this]() { bConfirmingDelete = false; })
			]
		]
	];

	RefreshList();
}

void SXWLoadPage::RefreshList()
{
	XWSaveFile::ListSaves(Saves);

	// 默认选中最上面一个能读的
	SelectedIndex = Saves.IndexOfByPredicate([](const FXWSaveSummary& S) { return S.IsLoadable(); });

	ListBox->ClearChildren();

	if (Saves.IsEmpty())
	{
		ListBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 24.0f)
		.HAlign(HAlign_Center)
		[
			MakeCell(XWText::Get(TEXT("LoadPage.Empty")), EXWFontSize::Body, XWColors::PaperDim)
		];
		return;
	}

	for (int32 i = 0; i < Saves.Num(); ++i)
	{
		ListBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 2.0f)
		[
			BuildRow(i)
		];
	}
}

TSharedRef<SWidget> SXWLoadPage::BuildRow(int32 Index)
{
	return MakeSaveRow(Saves[Index],
		TAttribute<bool>::CreateLambda([this, Index]() { return Index == SelectedIndex; }),
		FSimpleDelegate::CreateLambda([this, Index]() { SelectedIndex = Index; }),
		FSimpleDelegate::CreateLambda([this, Index]() { SelectedIndex = Index; LoadSelected(); }));
}

TSharedRef<SWidget> SXWLoadPage::MakeSaveRow(const FXWSaveSummary& Save, TAttribute<bool> IsSelected,
	FSimpleDelegate OnSelect, FSimpleDelegate OnActivate)
{
	const bool bLoadable = Save.IsLoadable();
	const FLinearColor NameColor = bLoadable ? XWColors::Paper : XWColors::PaperDim;
	const FLinearColor InfoColor = XWColors::PaperDim;

	// 第二列：回合 · 文明；不兼容时换成原因
	FText Info;
	FText MapInfo;
	if (Save.Compat == EXWSaveCompat::Corrupt || Save.Compat == EXWSaveCompat::FileVersion)
	{
		// 摘要读不出，没有回合与地图信息
		Info = XWSaveFile::GetCompatText(Save.Compat);
	}
	else
	{
		Info = bLoadable
			? FText::FormatNamed(XWText::Get(TEXT("LoadPage.TurnInfo")),
				TEXT("Turn"), FText::AsNumber(Save.Turn),
				TEXT("Civs"), FText::AsNumber(Save.CivilizationCount))
			: FText::FormatNamed(XWText::Get(TEXT("LoadPage.TurnInfoIncompatible")),
				TEXT("Turn"), FText::AsNumber(Save.Turn),
				TEXT("Compat"), XWSaveFile::GetCompatText(Save.Compat));
		MapInfo = FText::FormatNamed(XWText::Get(TEXT("LoadPage.MapInfo")),
			TEXT("Width"), FText::AsNumber(Save.Config.MapGen.HexWidth),
			TEXT("Height"), FText::AsNumber(Save.Config.MapGen.HexHeight),
			TEXT("Seed"), FText::AsNumber(Save.Config.MapGen.Seed, &FNumberFormattingOptions::DefaultNoGrouping()));
	}

	const FText TimeText = FText::FromString(Save.SavedAt.ToString(TEXT("%Y-%m-%d %H:%M")));
	const FText VersionText = Save.GameVersion.IsEmpty() ? FText::GetEmpty() : FText::FromString(TEXT("v") + Save.GameVersion);

	return SNew(SBorder)
		.BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
		.Padding(FMargin(14.0f, 10.0f))
		.BorderBackgroundColor_Lambda([IsSelected]()
		{
			return FSlateColor(IsSelected.Get() ? XWColors::GoldFaint : FLinearColor::Transparent);
		})
		.OnMouseButtonDown_Lambda([OnSelect](const FGeometry&, const FPointerEvent&)
		{
			OnSelect.ExecuteIfBound();
			return FReply::Handled();
		})
		.OnMouseDoubleClick_Lambda([OnActivate](const FGeometry&, const FPointerEvent&)
		{
			OnActivate.ExecuteIfBound();
			return FReply::Handled();
		})
		[
			SNew(SHorizontalBox)

			// 选中标记：左侧一粒朱砂（同列表项按钮）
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
					.ColorAndOpacity_Lambda([IsSelected]()
					{
						return IsSelected.Get() ? XWColors::CinnabarHi : FLinearColor::Transparent;
					})
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.22f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(XWSaveFile::GetDisplayName(Save))
				.Font(FXWStyle::Font(EXWFontSize::Body, true))
				.ColorAndOpacity_Lambda([IsSelected, NameColor, bLoadable]()
				{
					return FSlateColor(IsSelected.Get() && bLoadable ? XWColors::GoldHi : NameColor);
				})
			]
			+ SHorizontalBox::Slot()
			.FillWidth(0.30f)
			.VAlign(VAlign_Center)
			[
				MakeCell(Info, EXWFontSize::Body, bLoadable ? XWColors::Paper : XWColors::Cinnabar)
			]
			+ SHorizontalBox::Slot()
			.FillWidth(0.22f)
			.VAlign(VAlign_Center)
			[
				MakeCell(MapInfo, EXWFontSize::Caption, InfoColor)
			]
			+ SHorizontalBox::Slot()
			.FillWidth(0.26f)
			.VAlign(VAlign_Center)
			.HAlign(HAlign_Right)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				[
					MakeCell(TimeText, EXWFontSize::Caption, InfoColor)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				[
					MakeCell(VersionText, EXWFontSize::Caption, InfoColor)
				]
			]
		];
}

const FXWSaveSummary* SXWLoadPage::GetSelected() const
{
	return Saves.IsValidIndex(SelectedIndex) ? &Saves[SelectedIndex] : nullptr;
}

void SXWLoadPage::LoadSelected()
{
	const FXWSaveSummary* Selected = GetSelected();
	if (Selected && Selected->IsLoadable() && !bConfirmingDelete)
	{
		OnLoad.ExecuteIfBound(Selected->Path);
	}
}

void SXWLoadPage::DeleteSelected()
{
	bConfirmingDelete = false;
	if (const FXWSaveSummary* Selected = GetSelected())
	{
		XWSaveFile::DeleteSave(Selected->Path);
	}
	RefreshList();
}

void SXWLoadPage::HandleEscape()
{
	if (bConfirmingDelete)
	{
		bConfirmingDelete = false;
		return;
	}
	OnClose.ExecuteIfBound();
}

