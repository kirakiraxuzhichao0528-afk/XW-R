// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/SXWAITreePanel.h"

#include "AITree/XWAITreeGraphIO.h"
#include "EdGraphUtilities.h"
#include "Editor.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Logging/TokenizedMessage.h"
#include "Widgets/Input/SSearchBox.h"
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
	Commands->MapAction(FGenericCommands::Get().Copy,
		FExecuteAction::CreateSP(this, &SXWAITreePanel::CopySelected),
		FCanExecuteAction::CreateSP(this, &SXWAITreePanel::CanCopySelected));
	Commands->MapAction(FGenericCommands::Get().Cut,
		FExecuteAction::CreateSP(this, &SXWAITreePanel::CutSelected),
		FCanExecuteAction::CreateSP(this, &SXWAITreePanel::CanCopySelected));
	Commands->MapAction(FGenericCommands::Get().Paste,
		FExecuteAction::CreateSP(this, &SXWAITreePanel::PasteNodes),
		FCanExecuteAction::CreateSP(this, &SXWAITreePanel::CanPasteNodes));
	Commands->MapAction(FGenericCommands::Get().Duplicate,
		FExecuteAction::CreateSP(this, &SXWAITreePanel::DuplicateSelected),
		FCanExecuteAction::CreateSP(this, &SXWAITreePanel::CanCopySelected));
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
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(220.0f)
				[
					SNew(SSearchBox)
					.HintText(FText::FromString(TEXT("找节点：叶子名或节点名")))
					.OnTextChanged(this, &SXWAITreePanel::OnSearchChanged)
					.OnTextCommitted(this, &SXWAITreePanel::OnSearchCommitted)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					if (SearchText.IsEmpty()) { return FText::GetEmpty(); }
					return FText::FromString(SearchHits.Num() == 0 ? FString(TEXT("没找到")) : FString::Printf(TEXT("%d / %d（回车下一个）"), SearchCursor + 1, SearchHits.Num()));
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(12.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("右键加节点 · Delete 删 · Ctrl+C/X/V/D · 双击组合节点改名 · Alt 点线断开 · 子节点按从左到右的序号执行")))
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
	SearchHits.Reset();
	SearchCursor = 0;

	bReadFailed = !bRead;
	if (bReadFailed)
	{
		FString Status = TEXT("读不到这棵树的文件。");
		for (const FString& E : Errors) { Status += TEXT("\n· ") + E; }
		SetStatus(Status, true);
	}
	CheckedText.Reset();   // 下一帧检查、标红（和运行时同一套检查）
}

void SXWAITreePanel::RefreshCheck()
{
	if (!Graph.IsValid() || bReadFailed) { return; }
	const XWAITreeGraphIO::FCheckResult Result = XWAITreeGraphIO::Check(Current, *Graph, File);
	for (UEdGraphNode* Raw : Graph->Nodes)
	{
		UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw);
		if (!Node) { continue; }
		const TArray<FString>* NodeErrors = Result.NodeErrors.Find(Node);
		const bool bError = NodeErrors != nullptr;
		const FString Message = bError ? FString::Join(*NodeErrors, TEXT("\n")) : FString();
		if ((bool)Node->bHasCompilerMessage == bError && Node->ErrorMsg == Message) { continue; }
		Node->bHasCompilerMessage = bError;
		Node->ErrorType = EMessageSeverity::Error;
		Node->ErrorMsg = Message;
		if (GraphEditor.IsValid()) { GraphEditor->RefreshNode(*Node); }
	}
	if (Result.Errors.Num() == 0)
	{
		SetStatus(FString::Printf(TEXT("没有错误（%d 个节点）。"), Graph->Nodes.Num()), false);
		return;
	}
	FString Status = FString::Printf(TEXT("有 %d 处错误，保存不了（有错的节点已标红，悬停看原因）："), Result.Errors.Num());
	for (const FString& E : Result.Errors) { Status += TEXT("\n· ") + E; }
	SetStatus(Status, true);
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

void SXWAITreePanel::CopySelected()
{
	if (!GraphEditor.IsValid()) { return; }
	TSet<UObject*> ToExport;
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		UEdGraphNode* Node = Cast<UEdGraphNode>(Object);
		if (!Node || !Node->CanDuplicateNode()) { continue; }   // 根不能复制
		Node->PrepareForCopying();
		ToExport.Add(Node);
	}
	if (ToExport.Num() == 0) { return; }
	FString Text;
	FEdGraphUtilities::ExportNodesToText(ToExport, Text);
	FPlatformApplicationMisc::ClipboardCopy(*Text);
}

bool SXWAITreePanel::CanCopySelected() const
{
	if (!GraphEditor.IsValid()) { return false; }
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		const UEdGraphNode* Node = Cast<UEdGraphNode>(Object);
		if (Node && Node->CanDuplicateNode()) { return true; }
	}
	return false;
}

void SXWAITreePanel::CutSelected()
{
	CopySelected();
	DeleteSelected();
}

void SXWAITreePanel::PasteNodes()
{
	if (!GraphEditor.IsValid() || !Graph.IsValid()) { return; }
	FString Text;
	FPlatformApplicationMisc::ClipboardPaste(Text);
	if (!FEdGraphUtilities::CanImportNodesFromText(Graph.Get(), Text)) { return; }

	const FScopedTransaction Transaction(FText::FromString(TEXT("粘贴节点")));
	Graph->Modify();
	GraphEditor->ClearSelectionSet();
	TSet<UEdGraphNode*> Pasted;
	FEdGraphUtilities::ImportNodesFromText(Graph.Get(), Text, Pasted);
	if (Pasted.Num() == 0) { return; }

	// 摆到鼠标位置，彼此相对位置不变
	FVector2f Center(0.0f, 0.0f);
	for (const UEdGraphNode* Node : Pasted) { Center += FVector2f((float)Node->NodePosX, (float)Node->NodePosY); }
	Center /= (float)Pasted.Num();
	const FVector2f Location = GraphEditor->GetPasteLocation2f();

	// 叶子说明按这棵树的注册表重新取：别的树的叶子取不到，检查会标红
	TArray<XWAITree::FLeafInfo> Leaves;
	XWAITree::GetLeaves(Current, Leaves);
	for (UEdGraphNode* Node : Pasted)
	{
		Node->NodePosX = (int32)(Location.X + Node->NodePosX - Center.X);
		Node->NodePosY = (int32)(Location.Y + Node->NodePosY - Center.Y);
		Node->CreateNewGuid();
		if (UXWAITreeGraphNode* Tree = Cast<UXWAITreeGraphNode>(Node))
		{
			Tree->bRoot = false;
			const XWAITree::FLeafInfo* Info = Leaves.FindByPredicate([Tree](const XWAITree::FLeafInfo& L) { return L.Name == Tree->LeafName; });
			Tree->Note = Info ? Info->Note : FString();
		}
		GraphEditor->SetNodeSelection(Node, true);
	}
	Graph->NotifyGraphChanged();
}

bool SXWAITreePanel::CanPasteNodes() const
{
	if (!Graph.IsValid()) { return false; }
	FString Text;
	FPlatformApplicationMisc::ClipboardPaste(Text);
	return FEdGraphUtilities::CanImportNodesFromText(Graph.Get(), Text);
}

void SXWAITreePanel::DuplicateSelected()
{
	CopySelected();
	PasteNodes();
}

void SXWAITreePanel::OnSearchChanged(const FText& Text)
{
	SearchText = Text.ToString().TrimStartAndEnd();
	SearchHits.Reset();
	SearchCursor = 0;
	if (!GraphEditor.IsValid() || !Graph.IsValid() || SearchText.IsEmpty()) { return; }
	TArray<UXWAITreeGraphNode*> Hits;
	for (UEdGraphNode* Raw : Graph->Nodes)
	{
		UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw);
		if (Node && (Node->LeafName.Contains(SearchText) || Node->NodeName.Contains(SearchText))) { Hits.Add(Node); }
	}
	Hits.Sort([](const UXWAITreeGraphNode& A, const UXWAITreeGraphNode& B) { return A.NodePosY != B.NodePosY ? A.NodePosY < B.NodePosY : A.NodePosX < B.NodePosX; });
	GraphEditor->ClearSelectionSet();
	for (UXWAITreeGraphNode* Node : Hits)
	{
		SearchHits.Add(Node);
		GraphEditor->SetNodeSelection(Node, true);
	}
	if (Hits.Num() > 0) { GraphEditor->JumpToNode(Hits[0], /*bRequestRename*/ false, /*bSelectNode*/ false); }
}

void SXWAITreePanel::OnSearchCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType != ETextCommit::OnEnter || SearchHits.Num() == 0 || !GraphEditor.IsValid()) { return; }
	SearchCursor = (SearchCursor + 1) % SearchHits.Num();
	if (UEdGraphNode* Node = SearchHits[SearchCursor].Get()) { GraphEditor->JumpToNode(Node, /*bRequestRename*/ false, /*bSelectNode*/ false); }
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
	const FString Text = CurrentText();
	bDirty = Text != SavedText;
	if (Text != CheckedText)   // 图变了：边改边查（g4c）
	{
		CheckedText = Text;
		RefreshCheck();
	}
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
