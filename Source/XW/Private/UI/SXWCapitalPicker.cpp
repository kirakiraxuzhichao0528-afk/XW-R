// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWCapitalPicker.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


namespace
{
	/** 卡片上的一行小字：标签 + 内容；内容空就不占位 */
	TSharedRef<SWidget> InfoLine(const FText& Label, TFunction<FString()> Value)
	{
		return SNew(SHorizontalBox)
			.Visibility_Lambda([Value]() { return Value().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 10.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::PaperDim)
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([Value]() { return FText::FromString(Value()); })
				.Font(FXWStyle::Font(EXWFontSize::Caption))
				.ColorAndOpacity(XWColors::Paper)
				.AutoWrapText(true)
			];
	}

	/** 一格信息的几行（悬停卡片、确认卡共用）；Get 现取 */
	TSharedRef<SWidget> InfoBlock(TFunction<const FXWTileInfo*()> Get)
	{
		auto Field = [Get](TFunction<FString(const FXWTileInfo&)> F) { return [Get, F]() { const FXWTileInfo* I = Get(); return I ? F(*I) : FString(); }; };
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Terrain")), Field([](const FXWTileInfo& I) { return I.Terrain; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Yields")), Field([](const FXWTileInfo& I) { return I.Yields.IsEmpty() ? XWText::Str(TEXT("CapitalPicker.None")) : I.Yields; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Resource")), Field([](const FXWTileInfo& I) { return I.Resource; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Water")), Field([](const FXWTileInfo& I) { return I.Water; })) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[ InfoLine(XWText::Get(TEXT("CapitalPicker.Score")), Field([](const FXWTileInfo& I)
				{
					if (!I.WhyNot.IsEmpty()) { return FString(); }
					return I.Rank > 0 ? XWText::Fmt(TEXT("CapitalPicker.ScoreRank"), TEXT("Score"), XWText::Num(I.Score), TEXT("Rank"), XWText::Int(I.Rank)) : FString::Printf(TEXT("%.0f"), I.Score);
				})) ];
	}
}

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------

