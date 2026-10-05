// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/XWAITreeGraphIO.h"

#include "AITree/XWAITreeGraph.h"
#include "Core/XWData.h"
#include "Dom/JsonObject.h"

namespace XWAITreeGraphIO
{

namespace
{
	/** 自动排版的格距 */
	constexpr int32 SpacingX = 300;
	constexpr int32 SpacingY = 180;

	/** 读进来的一个节点（还没放进图） */
	struct FReadNode
	{
		EAITreeNodeType Type = EAITreeNodeType::Action;
		FString Name;
		FString Leaf;
		bool bHasPos = false;
		int32 X = 0;
		int32 Y = 0;
		TArray<int32> Children;
	};

	/** 递归读一个节点；写错的地方尽量照样画出来（检查交给 `XWAITree::Validate`） */
	int32 ReadNode(const TSharedPtr<FJsonObject>& Json, TArray<FReadNode>& Out)
	{
		FReadNode Node;
		FString TypeName;
		Json->TryGetStringField(TEXT("Type"), TypeName);
		if (!XWData::FindEnumByName(TypeName, &GetAITreeNodeTypeName, Node.Type))
		{
			Node.Type = EAITreeNodeType::Action;
			Node.Leaf = FString::Printf(TEXT("（不认识的类型「%s」）"), *TypeName);
		}
		Json->TryGetStringField(TEXT("Name"), Node.Name);
		if (Node.Leaf.IsEmpty()) { Json->TryGetStringField(TEXT("Leaf"), Node.Leaf); }
		const TArray<TSharedPtr<FJsonValue>>* Pos = nullptr;
		if (Json->TryGetArrayField(TEXT("Pos"), Pos) && Pos->Num() == 2)
		{
			Node.bHasPos = true;
			Node.X = (int32)(*Pos)[0]->AsNumber();
			Node.Y = (int32)(*Pos)[1]->AsNumber();
		}
		const int32 Index = Out.Num();
		Out.Add(Node);
		const TArray<TSharedPtr<FJsonValue>>* Children = nullptr;
		if (Json->TryGetArrayField(TEXT("Children"), Children))
		{
			for (const TSharedPtr<FJsonValue>& V : *Children)
			{
				const TSharedPtr<FJsonObject>* Child = nullptr;
				if (V->TryGetObject(Child)) { const int32 C = ReadNode(*Child, Out); Out[Index].Children.Add(C); }
			}
		}
		return Index;
	}

	/** 自动排版：叶子按顺序一个一格往右排，组合节点摆在第一个和最后一个子节点中间；深一层往下一行 */
	void Layout(TArray<FReadNode>& Nodes, int32 Index, int32 Depth, int32& Cursor)
	{
		FReadNode& Node = Nodes[Index];
		Node.Y = Depth * SpacingY;
		if (Node.Children.Num() == 0)
		{
			Node.X = Cursor * SpacingX;
			++Cursor;
			return;
		}
		for (int32 C : Node.Children) { Layout(Nodes, C, Depth + 1, Cursor); }
		Nodes[Index].X = (Nodes[Node.Children[0]].X + Nodes[Node.Children.Last()].X) / 2;
	}
}

bool Load(EAITreeKind Kind, UXWAITreeGraph& Graph, TArray<FString>& OutErrors)
{
	// 清空
	for (UEdGraphNode* Node : TArray<UEdGraphNode*>(Graph.Nodes)) { Graph.RemoveNode(Node); }
	Graph.Kind = (uint8)Kind;

	TSharedPtr<FJsonObject> Json;
	if (!XWData::LoadJson(GetAITreeFile(Kind), Json, OutErrors)) { return false; }
	XWAITree::Validate(Kind, Json, OutErrors);

	const TSharedPtr<FJsonObject>* Root = nullptr;
	if (!Json->TryGetObjectField(TEXT("Root"), Root)) { return true; }
	TArray<FReadNode> Nodes;
	ReadNode(*Root, Nodes);

	bool bAllPos = true;
	for (const FReadNode& N : Nodes) { bAllPos &= N.bHasPos; }
	if (!bAllPos)
	{
		int32 Cursor = 0;
		Layout(Nodes, 0, 0, Cursor);
	}

	// 叶子说明从注册表取
	TArray<XWAITree::FLeafInfo> Leaves;
	XWAITree::GetLeaves(Kind, Leaves);

	TArray<UXWAITreeGraphNode*> Made;
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		const FReadNode& N = Nodes[I];
		UXWAITreeGraphNode* Node = NewObject<UXWAITreeGraphNode>(&Graph, NAME_None, RF_Transactional);
		Node->CreateNewGuid();
		Node->NodeType = (uint8)N.Type;
		Node->bRoot = I == 0;
		if (Node->IsComposite()) { Node->NodeName = N.Name; }
		else
		{
			Node->LeafName = N.Leaf;
			if (const XWAITree::FLeafInfo* Info = Leaves.FindByPredicate([&N](const XWAITree::FLeafInfo& L) { return L.Name == N.Leaf; })) { Node->Note = Info->Note; }
		}
		Node->NodePosX = N.X;
		Node->NodePosY = N.Y;
		Graph.AddNode(Node, /*bFromUI*/ false, /*bSelectNewNode*/ false);
		Node->AllocateDefaultPins();
		Made.Add(Node);
	}
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		UEdGraphPin* Out = Made[I]->GetChildrenPin();
		if (!Out) { continue; }   // 叶子写了子节点：检查已经报错，这里不画连线
		for (int32 C : Nodes[I].Children)
		{
			if (UEdGraphPin* In = Made[C]->GetParentPin()) { Out->MakeLinkTo(In); }
		}
	}
	XWAITreeGraph::RefreshOrder(Graph);
	return true;
}

} // namespace XWAITreeGraphIO
