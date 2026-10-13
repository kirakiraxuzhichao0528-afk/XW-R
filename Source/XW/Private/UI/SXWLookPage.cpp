// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWLookPage.h"

#include "Styling/SlateStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Game/XWSessionSubsystem.h"
#include "Render/XWRenderParamTable.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"
#include "Core/XWText.h"


namespace
{
	constexpr float ValueWidth = 150.0f;
}

void SXWLookPage::Construct(const FArguments& InArgs)
{
	Config = InArgs._Config;
	check(Config);
	OnSettingsChanged = InArgs._OnSettingsChanged;
	OnSelectLook = InArgs._OnSelectLook;

	const TArray<FXWRenderParamGroup>& Groups = XWRenderParams::GetGroups();
	GroupExpanded.Reset();
	for (const FXWRenderParamGroup& Group : Groups)
	{
		GroupExpanded.Add(Group.bExpandedByDefault);
	}

	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);

	for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); ++GroupIndex)
	{
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		for (int32 EntryIndex = 0; EntryIndex < Groups[GroupIndex].Entries.Num(); ++EntryIndex)
		{
			Body->AddSlot().AutoHeight().Padding(18.0f, 3.0f, 4.0f, 3.0f)
			[
				MakeRow(GroupIndex, EntryIndex)
			];
		}

		const FText Title = Groups[GroupIndex].Title;
		Scroll->AddSlot()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SXWButton)
				.Kind(EXWButtonKind::ListItem)
				.HAlign(HAlign_Left)
				.FontSize(EXWFontSize::Subtitle)
				.Text_Lambda([this, GroupIndex, Title]()
				{
					return FText::FormatNamed(XWText::Get(TEXT("LookPage.GroupFmt")),
						TEXT("Arrow"), FText::FromString(GroupExpanded[GroupIndex] ? TEXT("▾") : TEXT("▸")),
						TEXT("Title"), Title);
				})
				.OnClicked_Lambda([this, GroupIndex]() { GroupExpanded[GroupIndex] = !GroupExpanded[GroupIndex]; })
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.Visibility_Lambda([this, GroupIndex]()
				{
					return GroupExpanded[GroupIndex] ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					Body
				]
			]
		];
	}

	ChildSlot
	[
		SNew(SVerticalBox)

		// MF.6：恢复默认 —— 只恢复本页（光照与天空 + 17 项美术参数）
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Right)
		.Padding(0.0f, 0.0f, 0.0f, 10.0f)
		[
			SNew(SXWButton)
			.Text(XWText::Get(TEXT("LookPage.ResetDefaults")))
			.MinWidth(150.0f)
			.OnClicked_Lambda([this]()
			{
				Config->Render = FXWRenderSettings();
				Config->Look = XWLooks::Default;
				OnSelectLook.ExecuteIfBound(Config->Look);
				OnSettingsChanged.ExecuteIfBound();
			})
		]

		// 光照与天空
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeCycler(XWText::Get(TEXT("LookPage.Look")),
				TAttribute<FText>::CreateLambda([this]() { return XWLooks::GetInfo(Config->Look).DisplayName; }),
				FSimpleDelegate::CreateLambda([this]() { CycleLook(-1); }),
				FSimpleDelegate::CreateLambda([this]() { CycleLook(+1); }))
		]

		// 3D 预览状态
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 2.0f, 0.0f, 8.0f)
		[
			SNew(STextBlock)
			.Text(InArgs._StatusText)
			.Font(FXWStyle::Font(EXWFontSize::Caption))
			.ColorAndOpacity(XWColors::PaperDim)
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 10.0f)
		[
			SNew(SBox)
			.HeightOverride(1.0f)
			[
				SNew(SImage)
				.Image(FXWStyle::Get().GetBrush(FXWStyle::BrushWhite))
				.ColorAndOpacity(XWColors::GoldDim)
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			Scroll
		]
	];
}

TSharedRef<SWidget> SXWLookPage::MakeCycler(const FText& Label, TAttribute<FText> Value,
	FSimpleDelegate OnPrev, FSimpleDelegate OnNext)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Label)
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::Paper)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SXWButton)
			.Text(FText::FromString(TEXT("‹")))
			.MinWidth(36.0f)
			.OnClicked(OnPrev)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(ValueWidth)
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(Value)
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(XWColors::GoldHi)
			]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SXWButton)
			.Text(FText::FromString(TEXT("›")))
			.MinWidth(36.0f)
			.OnClicked(OnNext)
		];
}

TSharedRef<SWidget> SXWLookPage::MakeRow(int32 GroupIndex, int32 EntryIndex)
{
	const FXWRenderParamEntry& Entry = XWRenderParams::GetGroups()[GroupIndex].Entries[EntryIndex];

	if (Entry.Kind == EXWRenderParamKind::Bool || Entry.Kind == EXWRenderParamKind::Enum)
	{
		return MakeCycler(Entry.Label,
			TAttribute<FText>::CreateLambda([this, GroupIndex, EntryIndex]()
			{
				const FXWRenderParamEntry& E = XWRenderParams::GetGroups()[GroupIndex].Entries[EntryIndex];
				const int32 Index = FMath::RoundToInt(E.Get(Config->Render));
				if (E.Kind == EXWRenderParamKind::Bool)
				{
					return Index != 0 ? XWText::Get(TEXT("LookPage.On")) : XWText::Get(TEXT("LookPage.Off"));
				}
				return E.Options.IsValidIndex(Index) ? E.Options[Index] : FText::AsNumber(Index);
			}),
			FSimpleDelegate::CreateLambda([this, GroupIndex, EntryIndex]() { Cycle(GroupIndex, EntryIndex, -1); }),
			FSimpleDelegate::CreateLambda([this, GroupIndex, EntryIndex]() { Cycle(GroupIndex, EntryIndex, +1); }));
	}

	const bool bIsInteger = Entry.Kind == EXWRenderParamKind::Int;

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Entry.Label)
			.Font(FXWStyle::Font(EXWFontSize::Body))
			.ColorAndOpacity(XWColors::Paper)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(36.0f, 0.0f, 36.0f, 0.0f)   // 与切换行的「‹ ›」对齐
		[
			SNew(SBox)
			.WidthOverride(ValueWidth)
			[
				SNew(SSpinBox<float>)
				.Style(&FXWStyle::Get().GetWidgetStyle<FSpinBoxStyle>(FXWStyle::SpinBox))
				.Font(FXWStyle::Font(EXWFontSize::Body))
				.MinValue(Entry.Min)
				.MaxValue(Entry.Max)
				.MinSliderValue(Entry.Min)
				.MaxSliderValue(Entry.Max)
				.Delta(bIsInteger ? 1.0f : 0.0f)
				.MinFractionalDigits(bIsInteger ? 0 : 2)
				.MaxFractionalDigits(bIsInteger ? 0 : 3)
				.Justification(ETextJustify::Right)
				.Value_Lambda([this, GroupIndex, EntryIndex]()
				{
					return XWRenderParams::GetGroups()[GroupIndex].Entries[EntryIndex].Get(Config->Render);
				})
				.OnValueChanged_Lambda([this, GroupIndex, EntryIndex](float NewValue)
				{
					const FXWRenderParamEntry& E = XWRenderParams::GetGroups()[GroupIndex].Entries[EntryIndex];
					if (!FMath::IsNearlyEqual(E.Get(Config->Render), NewValue))
					{
						E.Set(Config->Render, NewValue);
						OnSettingsChanged.ExecuteIfBound();
					}
				})
			]
		];
}

void SXWLookPage::Cycle(int32 GroupIndex, int32 EntryIndex, int32 Delta)
{
	const FXWRenderParamEntry& E = XWRenderParams::GetGroups()[GroupIndex].Entries[EntryIndex];
	const int32 Count = E.Kind == EXWRenderParamKind::Bool ? 2 : FMath::Max(1, E.Options.Num());
	const int32 Current = FMath::RoundToInt(E.Get(Config->Render));
	E.Set(Config->Render, (float)((Current + Delta + Count) % Count));
	OnSettingsChanged.ExecuteIfBound();
}

void SXWLookPage::CycleLook(int32 Delta)
{
	const TConstArrayView<FXWLookInfo> All = XWLooks::GetAll();
	int32 Index = 0;
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Look == Config->Look) { Index = i; }
	}
	Config->Look = All[(Index + Delta + All.Num()) % All.Num()].Look;

	// ⭐ 光照与天空点了立刻切，不走 0.4 s 的重建
	OnSelectLook.ExecuteIfBound(Config->Look);
}

