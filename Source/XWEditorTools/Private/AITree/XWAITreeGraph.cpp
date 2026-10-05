// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/XWAITreeGraph.h"

#include "Algo/StableSort.h"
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

FText UXWAITreeGraphNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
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
