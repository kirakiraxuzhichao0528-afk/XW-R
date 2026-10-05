// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/SXWAITreePanel.h"

#include "AITree/XWAITreeGraph.h"
#include "AITree/XWAITreeGraphIO.h"
#include "GraphEditor.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void SXWAITreePanel::Construct(const FArguments& InArgs)
{
	for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K) { KindOptions.Add(MakeShared<int32>(K)); }

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("哪棵树")))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SComboBox<TSharedPtr<int32>>)
				.OptionsSource(&KindOptions)
				.OnGenerateWidget(this, &SXWAITreePanel::MakeKindItem)
				.OnSelectionChanged_Lambda([this](TSharedPtr<int32> Item, ESelectInfo::Type)
				{
					if (Item.IsValid()) { ShowKind((EAITreeKind)*Item); }
				})
				[
					SNew(STextBlock).Text(this, &SXWAITreePanel::GetCurrentKindText)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
			[
				SNew(SButton)
				.Text(FText::FromString(TEXT("重新读取")))
				.ToolTipText(FText::FromString(TEXT("从 Content/XW/Data/AI/ 重新读这棵树（文件在外面改过时用）")))
				.OnClicked_Lambda([this]() { ShowKind(Current); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(12.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("只读（g4a）：子节点按从左到右的序号执行；悬停看节点说明")))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SAssignNew(GraphHost, SBox)
		]
		+ SVerticalBox::Slot().AutoHeight().MaxHeight(160.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(6.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(StatusText, STextBlock).AutoWrapText(true)
				]
			]
		]
	];

	ShowKind(EAITreeKind::Person);
}

void SXWAITreePanel::ShowKind(EAITreeKind Kind)
{
	Current = Kind;
	Graph.Reset(NewObject<UXWAITreeGraph>(GetTransientPackage(), NAME_None, RF_Transactional));
	Graph->Schema = UXWAITreeGraphSchema::StaticClass();

	TArray<FString> Errors;
	const bool bRead = XWAITreeGraphIO::Load(Kind, *Graph, Errors);

	FGraphAppearanceInfo Appearance;
	Appearance.CornerText = FText::FromString(FString::Printf(TEXT("%s · %s"), GetAITreeKindName(Kind), GetAITreeFile(Kind)));
	GraphHost->SetContent(
		SAssignNew(GraphEditor, SGraphEditor)
		.GraphToEdit(Graph.Get())
		.IsEditable(false)
		.Appearance(Appearance)
		.ShowGraphStateOverlay(false));
	GraphEditor->ZoomToFit(false);

	FString Status;
	if (!bRead) { Status = TEXT("读不到这棵树的文件。"); }
	else if (Errors.Num() == 0) { Status = FString::Printf(TEXT("没有错误（%d 个节点）。"), Graph->Nodes.Num()); }
	else { Status = FString::Printf(TEXT("有 %d 处错误，运行时这棵树不跑："), Errors.Num()); }
	for (const FString& E : Errors) { Status += TEXT("\n· ") + E; }
	StatusText->SetText(FText::FromString(Status));
	StatusText->SetColorAndOpacity(Errors.Num() == 0 && bRead ? FSlateColor::UseForeground() : FSlateColor(FLinearColor(1.0f, 0.35f, 0.3f)));
}

TSharedRef<SWidget> SXWAITreePanel::MakeKindItem(TSharedPtr<int32> Item) const
{
	const EAITreeKind Kind = (EAITreeKind)*Item;
	return SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s（%s）"), GetAITreeKindName(Kind), GetAITreeFile(Kind))));
}

FText SXWAITreePanel::GetCurrentKindText() const
{
	return FText::FromString(GetAITreeKindName(Current));
}
