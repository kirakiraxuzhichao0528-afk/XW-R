// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/XWAITreeGraph.h"

#include "Algo/StableSort.h"
#include "ScopedTransaction.h"
#include "World/BehaviorTree.h"

const FName UXWAITreeGraphSchema::PinCategory(TEXT("XWAITree"));

namespace
{
	const FName ParentPinName(TEXT("父节点"));
	const FName ChildrenPinName(TEXT("子节点"));
}

bool UXWAITreeGraphNode::IsComposite() const
{
	const EAITreeNodeType Type = (EAITreeNodeType)NodeType;
	return Type == EAITreeNodeType::Selector || Type == EAITreeNodeType::Sequence || Type == EAITreeNodeType::All;
}

UEdGraphPin* UXWAITreeGraphNode::GetParentPin() const
{
	return FindPin(ParentPinName, EGPD_Input);
}

UEdGraphPin* UXWAITreeGraphNode::GetChildrenPin() const
{
	return FindPin(ChildrenPinName, EGPD_Output);
}

void UXWAITreeGraphNode::AllocateDefaultPins()
{
	if (!bRoot) { CreatePin(EGPD_Input, UXWAITreeGraphSchema::PinCategory, ParentPinName); }
	if (IsComposite()) { CreatePin(EGPD_Output, UXWAITreeGraphSchema::PinCategory, ChildrenPinName); }
}

void UXWAITreeGraphNode::OnRenameNode(const FString& NewName)
{
	Modify();
	NodeName = NewName.TrimStartAndEnd();
}

FText UXWAITreeGraphNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (TitleType == ENodeTitleType::EditableTitle) { return FText::FromString(NodeName); }   // 双击改名时编辑框里只放名字
	const FString Order = OrderIndex > 0 ? FString::Printf(TEXT("%d. "), OrderIndex) : FString();
	const FString TypeName = GetAITreeNodeTypeName((EAITreeNodeType)NodeType);
	FString Body;
	if (IsComposite()) { Body = NodeName.IsEmpty() ? TypeName : FString::Printf(TEXT("%s「%s」"), *TypeName, *NodeName); }
	else { Body = FString::Printf(TEXT("%s %s"), *TypeName, LeafName.IsEmpty() ? TEXT("（没填叶子）") : *LeafName); }
	return FText::FromString(Order + Body);
}

FText UXWAITreeGraphNode::GetTooltipText() const
{
	if (IsComposite())
	{
		switch ((EAITreeNodeType)NodeType)
		{
		case EAITreeNodeType::Selector: return FText::FromString(TEXT("选择：从左到右，第一个做成的就停；都没做成 = 没做成"));
		case EAITreeNodeType::Sequence: return FText::FromString(TEXT("依次：从左到右，有一个没做成就停；都做成 = 做成"));
		case EAITreeNodeType::All:      return FText::FromString(TEXT("全做：从左到右每个都做，有一个做成就算做成"));
		default: break;
		}
	}
	return FText::FromString(Note.IsEmpty() ? TEXT("（这种树里没有注册这个叶子）") : Note);
}

FLinearColor UXWAITreeGraphNode::GetNodeTitleColor() const
{
	if (bHasCompilerMessage) { return FLinearColor(0.75f, 0.12f, 0.10f); }   // 有错标红（g4c）
	switch ((EAITreeNodeType)NodeType)
	{
	case EAITreeNodeType::Selector:  return FLinearColor(0.15f, 0.35f, 0.75f);
	case EAITreeNodeType::Sequence:  return FLinearColor(0.15f, 0.55f, 0.35f);
	case EAITreeNodeType::All:       return FLinearColor(0.45f, 0.30f, 0.65f);
	case EAITreeNodeType::Condition: return FLinearColor(0.70f, 0.55f, 0.15f);
	default:                         return FLinearColor(0.35f, 0.35f, 0.35f);   // 动作
	}
}

const FPinConnectionResponse UXWAITreeGraphSchema::CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const
{
	if (!A || !B || A->GetOwningNode() == B->GetOwningNode()) { return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, TEXT("不能连自己")); }
	const UEdGraphPin* Out = A->Direction == EGPD_Output ? A : B;
	const UEdGraphPin* In = A->Direction == EGPD_Output ? B : A;
	if (Out->Direction != EGPD_Output || In->Direction != EGPD_Input) { return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, TEXT("从父节点下方连到子节点上方")); }

	// 不能连成环：从父节点往上找，找到子节点就是环
	const UEdGraphNode* Child = In->GetOwningNode();
	for (const UEdGraphNode* Walk = Out->GetOwningNode(); Walk; )
	{
		if (Walk == Child) { return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, TEXT("会连成环")); }
		const UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Walk);
		const UEdGraphPin* Up = Node ? Node->GetParentPin() : nullptr;
		Walk = Up && Up->LinkedTo.Num() > 0 ? Up->LinkedTo[0]->GetOwningNode() : nullptr;
	}
	// 一个节点只有一个父节点：换父节点时断开原来的
	return In->LinkedTo.Num() > 0
		? FPinConnectionResponse(CONNECT_RESPONSE_BREAK_OTHERS_B, TEXT("换一个父节点"))
		: FPinConnectionResponse(CONNECT_RESPONSE_MAKE, TEXT(""));
}

void UXWAITreeGraphSchema::GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const
{
	const UXWAITreeGraph* Graph = Cast<UXWAITreeGraph>(ContextMenuBuilder.CurrentGraph);
	if (!Graph) { return; }
	const UEdGraphPin* FromPin = ContextMenuBuilder.FromPin;
	// 从子节点的上方引脚往上拖：新节点要当它的父节点，只能是组合节点
	const bool bOnlyComposite = FromPin && FromPin->Direction == EGPD_Input;

	auto AddOne = [&ContextMenuBuilder](const TCHAR* Category, EAITreeNodeType Type, const FString& Leaf, const FString& Desc, const FString& Tooltip)
	{
		TSharedPtr<FXWAITreeAddNodeAction> Action = MakeShared<FXWAITreeAddNodeAction>(FText::FromString(Category), FText::FromString(Desc), FText::FromString(Tooltip));
		Action->NodeType = (uint8)Type;
		Action->LeafName = Leaf;
		Action->Note = Tooltip;
		ContextMenuBuilder.AddAction(Action);
	};
	AddOne(TEXT("组合"), EAITreeNodeType::Selector, FString(), TEXT("选择"), TEXT("从左到右，第一个做成的就停；都没做成 = 没做成"));
	AddOne(TEXT("组合"), EAITreeNodeType::Sequence, FString(), TEXT("依次"), TEXT("从左到右，有一个没做成就停；都做成 = 做成"));
	AddOne(TEXT("组合"), EAITreeNodeType::All, FString(), TEXT("全做"), TEXT("从左到右每个都做，有一个做成就算做成"));
	if (bOnlyComposite) { return; }

	TArray<XWAITree::FLeafInfo> Leaves;
	XWAITree::GetLeaves((EAITreeKind)Graph->Kind, Leaves);
	for (const XWAITree::FLeafInfo& Leaf : Leaves)
	{
		AddOne(Leaf.Type == EAITreeNodeType::Condition ? TEXT("条件") : TEXT("动作"), Leaf.Type, Leaf.Name, Leaf.Name, Leaf.Note);
	}
}

UEdGraphNode* FXWAITreeAddNodeAction::PerformAction(UEdGraph* ParentGraph, UEdGraphPin* FromPin, const FVector2f& Location, bool bSelectNewNode)
{
	if (!ParentGraph) { return nullptr; }
	const FScopedTransaction Transaction(FText::FromString(TEXT("加节点")));
	ParentGraph->Modify();
	if (FromPin) { FromPin->Modify(); }

	UXWAITreeGraphNode* Node = NewObject<UXWAITreeGraphNode>(ParentGraph, NAME_None, RF_Transactional);
	Node->CreateNewGuid();
	Node->NodeType = NodeType;
	Node->LeafName = LeafName;
	Node->Note = Node->IsComposite() ? FString() : Note;
	Node->NodePosX = (int32)Location.X;
	Node->NodePosY = (int32)Location.Y;
	ParentGraph->AddNode(Node, /*bFromUI*/ true, bSelectNewNode);
	Node->AllocateDefaultPins();

	if (FromPin)
	{
		const UEdGraphSchema* Schema = ParentGraph->GetSchema();
		if (FromPin->Direction == EGPD_Output && Node->GetParentPin()) { Schema->TryCreateConnection(FromPin, Node->GetParentPin()); }
		else if (FromPin->Direction == EGPD_Input && Node->GetChildrenPin()) { Schema->TryCreateConnection(Node->GetChildrenPin(), FromPin); }
	}
	return Node;
}

namespace XWAITreeGraph
{
	void RefreshOrder(UXWAITreeGraph& Graph)
	{
		for (UEdGraphNode* Raw : Graph.Nodes)
		{
			if (UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw)) { Node->OrderIndex = 0; }
		}
		for (UEdGraphNode* Raw : Graph.Nodes)
		{
			const UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw);
			const UEdGraphPin* Pin = Node ? Node->GetChildrenPin() : nullptr;
			if (!Pin) { continue; }
			TArray<UXWAITreeGraphNode*> Children;
			for (const UEdGraphPin* Linked : Pin->LinkedTo)
			{
				if (UXWAITreeGraphNode* Child = Cast<UXWAITreeGraphNode>(Linked->GetOwningNode())) { Children.Add(Child); }
			}
			Algo::StableSortBy(Children, [](const UXWAITreeGraphNode* C) { return C->NodePosX; });
			for (int32 I = 0; I < Children.Num(); ++I) { Children[I]->OrderIndex = I + 1; }
		}
	}
}
