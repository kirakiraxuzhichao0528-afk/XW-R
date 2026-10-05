// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/SXWAITreePanel.h"

#include "AITree/XWAITreeGraphIO.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Commands/UICommandList.h"
#include "GraphEditor.h"
#include "Misc/MessageDialog.h"
#include "ScopedTransaction.h"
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

	Commands = MakeShared<FUICommandList>();
	Commands->MapAction(FGenericCommands::Get().Delete,
		FExecuteAction::CreateSP(this, &SXWAITreePanel::DeleteSelected),
		FCanExecuteAction::CreateSP(this, &SXWAITreePanel::CanDeleteSelected));
	Commands->MapAction(FGenericCommands::Get().Undo, FExecuteAction::CreateLambda([]() { if (GEditor) { GEditor->UndoTransaction(); } }));
	Commands->MapAction(FGenericCommands::Get().Redo, FExecuteAction::CreateLambda([]() { if (GEditor) { GEditor->RedoTransaction(); } }));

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
					if (Item.IsValid() && (EAITreeKind)*Item != Current && ConfirmDiscard()) { ShowKind((EAITreeKind)*Item); }
				})
				[
					SNew(STextBlock).Text(this, &SXWAITreePanel::GetCurrentKindText)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.Text(FText::FromString(TEXT("重新读取")))
				.ToolTipText(FText::FromString(TEXT("从 Content/XW/Data/AI/ 重新读这棵树（文件在外面改过时用）")))
				.OnClicked_Lambda([this]() { if (ConfirmDiscard()) { ShowKind(Current); } return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.Text(FText::FromString(TEXT("保存")))
				.ToolTipText(FText::FromString(TEXT("写回 JSON 并热重载（Ctrl+S）；有错不保存")))
				.OnClicked_Lambda([this]() { Save(); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return FText::FromString(bDirty ? TEXT("● 有未保存的修改") : TEXT("")); })
				.ColorAndOpacity(FLinearColor(1.0f, 0.75f, 0.2f))
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(12.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("右键加节点 · Delete 删 · 双击组合节点改名 · Alt 点线断开 · 子节点按从左到右的序号执行")))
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
	File.Reset();
	const bool bRead = XWAITreeGraphIO::Load(Kind, *Graph, File, Errors);

	SGraphEditor::FGraphEditorEvents Events;
	Events.OnNodeDoubleClicked = FSingleNodeEvent::CreateSP(this, &SXWAITreePanel::OnNodeDoubleClicked);
	Events.OnTextCommitted = FOnNodeTextCommitted::CreateSP(this, &SXWAITreePanel::OnNodeTitleCommitted);

	FGraphAppearanceInfo Appearance;
	Appearance.CornerText = FText::FromString(FString::Printf(TEXT("%s · %s"), GetAITreeKindName(Kind), GetAITreeFile(Kind)));
	GraphHost->SetContent(
		SAssignNew(GraphEditor, SGraphEditor)
		.GraphToEdit(Graph.Get())
		.IsEditable(true)
		.AdditionalCommands(Commands)
		.GraphEvents(Events)
		.Appearance(Appearance)
		.ShowGraphStateOverlay(false));
	GraphEditor->ZoomToFit(false);

	SavedText = CurrentText();
	bDirty = false;

	FString Status;
	if (!bRead) { Status = TEXT("读不到这棵树的文件。"); }
	else if (Errors.Num() == 0) { Status = FString::Printf(TEXT("没有错误（%d 个节点）。"), Graph->Nodes.Num()); }
	else { Status = FString::Printf(TEXT("有 %d 处错误，运行时这棵树不跑："), Errors.Num()); }
	for (const FString& E : Errors) { Status += TEXT("\n· ") + E; }
	SetStatus(Status, !bRead || Errors.Num() > 0);
}

bool SXWAITreePanel::ConfirmDiscard()
{
	if (!bDirty) { return true; }
	const FText Message = FText::FromString(FString::Printf(TEXT("「%s」那棵树有未保存的修改，丢掉修改吗？"), GetAITreeKindName(Current)));
	return FMessageDialog::Open(EAppMsgType::YesNo, Message) == EAppReturnType::Yes;
}

bool SXWAITreePanel::CanClose()
{
	return ConfirmDiscard();
}

void SXWAITreePanel::Save()
{
	if (!Graph.IsValid()) { return; }
	TArray<FString> Errors;
	if (!XWAITreeGraphIO::Save(Current, *Graph, File, Errors))
	{
		FString Status = FString::Printf(TEXT("没保存：有 %d 处错误"), Errors.Num());
		for (const FString& E : Errors) { Status += TEXT("\n· ") + E; }
		SetStatus(Status, true);
		return;
	}
	SavedText = CurrentText();
	bDirty = false;
	SetStatus(FString::Printf(TEXT("已保存到 %s，并重新读了所有树（%d 个节点）。"), GetAITreeFile(Current), Graph->Nodes.Num()), false);
}

void SXWAITreePanel::DeleteSelected()
{
	if (!GraphEditor.IsValid() || !Graph.IsValid()) { return; }
	const FScopedTransaction Transaction(FText::FromString(TEXT("删节点")));
	Graph->Modify();
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		UEdGraphNode* Node = Cast<UEdGraphNode>(Object);
		if (!Node || !Node->CanUserDeleteNode()) { continue; }
		Node->Modify();
		Node->DestroyNode();
	}
	GraphEditor->ClearSelectionSet();
}

bool SXWAITreePanel::CanDeleteSelected() const
{
	if (!GraphEditor.IsValid()) { return false; }
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		const UEdGraphNode* Node = Cast<UEdGraphNode>(Object);
		if (Node && Node->CanUserDeleteNode()) { return true; }
	}
	return false;
}

void SXWAITreePanel::OnNodeDoubleClicked(UEdGraphNode* Node)
{
	if (Node && Node->GetCanRenameNode() && GraphEditor.IsValid()) { GraphEditor->IsNodeTitleVisible(Node, /*bRequestRename*/ true); }
}

void SXWAITreePanel::OnNodeTitleCommitted(const FText& NewText, ETextCommit::Type CommitType, UEdGraphNode* Node)
{
	if (!Node || !Node->GetCanRenameNode()) { return; }
	const FScopedTransaction Transaction(FText::FromString(TEXT("改名字")));
	Node->OnRenameNode(NewText.ToString());
}

FString SXWAITreePanel::CurrentText() const
{
	if (!Graph.IsValid()) { return FString(); }
	TArray<FString> Ignored;
	FString Text = XWAITreeGraphIO::ToText(*Graph, File, /*bWithPos*/ true, Ignored);
	// 写不出来（悬空节点等）时也要能判断改过没有：拼上节点数和各节点的位置、连线数
	if (Text.IsEmpty())
	{
		for (const UEdGraphNode* Node : Graph->Nodes)
		{
			int32 Links = 0;
			for (const UEdGraphPin* Pin : Node->Pins) { Links += Pin->LinkedTo.Num(); }
			Text += FString::Printf(TEXT("%s|%d|%d|%d;"), *Node->NodeGuid.ToString(), Node->NodePosX, Node->NodePosY, Links);
		}
	}
	return Text;
}

void SXWAITreePanel::SetStatus(const FString& Text, bool bError)
{
	StatusText->SetText(FText::FromString(Text));
	StatusText->SetColorAndOpacity(bError ? FSlateColor(FLinearColor(1.0f, 0.35f, 0.3f)) : FSlateColor::UseForeground());
}

void SXWAITreePanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!Graph.IsValid()) { return; }
	// 拖动、加删、连线、撤销以后：序号按新的左右位置马上重排，并看有没有改过（树就几十个节点，每帧算一次没负担）
	XWAITreeGraph::RefreshOrder(*Graph);
	bDirty = CurrentText() != SavedText;
}

void SXWAITreePanel::PostUndo(bool bSuccess)
{
	if (!bSuccess || !GraphEditor.IsValid()) { return; }
	GraphEditor->ClearSelectionSet();
	GraphEditor->NotifyGraphChanged();
	FSlateApplication::Get().DismissAllMenus();
}

FReply SXWAITreePanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::S && InKeyEvent.IsControlDown())
	{
		Save();
		return FReply::Handled();
	}
	if (Commands.IsValid() && Commands->ProcessCommandBindings(InKeyEvent)) { return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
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
