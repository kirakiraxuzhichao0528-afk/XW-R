// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/XWAITreeGraphIO.h"

#include "AITree/XWAITreeGraph.h"
#include "Algo/StableSort.h"
#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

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

	/** JSON 字符串转义（中文原样） */
	FString Quote(const FString& Text)
	{
		FString Out(TEXT("\""));
		for (const TCHAR C : Text)
		{
			if (C == TEXT('"')) { Out += TEXT("\\\""); }
			else if (C == TEXT('\\')) { Out += TEXT("\\\\"); }
			else if (C == TEXT('\n')) { Out += TEXT("\\n"); }
			else if (C == TEXT('\r')) { Out += TEXT("\\r"); }
			else if (C == TEXT('\t')) { Out += TEXT("\\t"); }
			else if (C < 0x20) { Out += FString::Printf(TEXT("\\u%04x"), (int32)C); }
			else { Out.AppendChar(C); }
		}
		Out += TEXT("\"");
		return Out;
	}

	FString Spaces(int32 N) { return FString::ChrN(N, TEXT(' ')); }

	/** 这个组合节点的子节点，按横向位置从左到右（同一位置保持原来的先后） */
	TArray<const UXWAITreeGraphNode*> ChildrenOf(const UXWAITreeGraphNode& Node)
	{
		TArray<const UXWAITreeGraphNode*> Out;
		if (const UEdGraphPin* Pin = Node.GetChildrenPin())
		{
			for (const UEdGraphPin* Linked : Pin->LinkedTo)
			{
				if (const UXWAITreeGraphNode* Child = Cast<UXWAITreeGraphNode>(Linked->GetOwningNode())) { Out.Add(Child); }
			}
		}
		Algo::StableSortBy(Out, [](const UXWAITreeGraphNode* C) { return C->NodePosX; });
		return Out;
	}

	/**
	 * 一个节点写成文本：叶子一行；组合节点的字段各占一行（缩进 Depth + 1），子节点缩进 Depth + 2，收尾的 } 缩进 Depth。
	 * 开头的 { 前面不加缩进（由调用方放）。字段顺序 Type / Name / Leaf / Pos / Children
	 */
	FString NodeText(const UXWAITreeGraphNode& Node, int32 Depth, bool bWithPos)
	{
		const FString Type = Quote(GetAITreeNodeTypeName((EAITreeNodeType)Node.NodeType));
		const FString Pos = FString::Printf(TEXT("\"Pos\": [%d, %d]"), Node.NodePosX, Node.NodePosY);
		if (!Node.IsComposite())
		{
			FString Line = FString::Printf(TEXT("{\"Type\": %s, \"Leaf\": %s"), *Type, *Quote(Node.LeafName));
			if (bWithPos) { Line += TEXT(", ") + Pos; }
			return Line + TEXT("}");
		}
		TArray<FString> Fields;
		Fields.Add(FString::Printf(TEXT("\"Type\": %s"), *Type));
		if (!Node.NodeName.IsEmpty()) { Fields.Add(FString::Printf(TEXT("\"Name\": %s"), *Quote(Node.NodeName))); }
		if (bWithPos) { Fields.Add(Pos); }
		TArray<FString> Items;
		for (const UXWAITreeGraphNode* Child : ChildrenOf(Node)) { Items.Add(Spaces(Depth + 2) + NodeText(*Child, Depth + 2, bWithPos)); }
		Fields.Add(TEXT("\"Children\": [\n") + FString::Join(Items, TEXT(",\n")) + TEXT("\n") + Spaces(Depth + 1) + TEXT("]"));
		FString Out(TEXT("{\n"));
		for (int32 I = 0; I < Fields.Num(); ++I) { Out += Spaces(Depth + 1) + Fields[I] + (I + 1 < Fields.Num() ? TEXT(",\n") : TEXT("\n")); }
		return Out + Spaces(Depth) + TEXT("}");
	}
}

bool Load(EAITreeKind Kind, UXWAITreeGraph& Graph, TSharedPtr<FJsonObject>& OutFile, TArray<FString>& OutErrors)
{
	// 清空
	for (UEdGraphNode* Node : TArray<UEdGraphNode*>(Graph.Nodes)) { Graph.RemoveNode(Node); }
	Graph.Kind = (uint8)Kind;

	TSharedPtr<FJsonObject> Json;
	if (!XWData::LoadJson(GetAITreeFile(Kind), Json, OutErrors)) { return false; }
	OutFile = Json;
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

FString ToText(const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File, bool bWithPos, TArray<FString>& OutErrors)
{
	// 只能有一个根
	TArray<const UXWAITreeGraphNode*> Roots;
	for (const UEdGraphNode* Raw : Graph.Nodes)
	{
		if (const UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw)) { if (Node->bRoot) { Roots.Add(Node); } }
	}
	if (Roots.Num() != 1) { OutErrors.Add(FString::Printf(TEXT("要正好一个根，现在有 %d 个"), Roots.Num())); return FString(); }

	// 没有悬空节点：从根往下走一遍，走不到的点名
	TSet<const UXWAITreeGraphNode*> Reached;
	TArray<const UXWAITreeGraphNode*> Stack = { Roots[0] };
	while (Stack.Num() > 0)
	{
		const UXWAITreeGraphNode* Node = Stack.Pop();
		if (Reached.Contains(Node)) { continue; }
		Reached.Add(Node);
		Stack.Append(ChildrenOf(*Node));
	}
	TArray<FString> Floating;
	for (const UEdGraphNode* Raw : Graph.Nodes)
	{
		const UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw);
		if (Node && !Reached.Contains(Node))
		{
			Floating.Add(FString::Printf(TEXT("「%s」（位置 %d, %d）"), *Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString(), Node->NodePosX, Node->NodePosY));
		}
	}
	if (Floating.Num() > 0)
	{
		OutErrors.Add(FString::Printf(TEXT("有 %d 个节点没连到树上：%s"), Floating.Num(), *FString::Join(Floating, TEXT("、"))));
		return FString();
	}

	TArray<FString> Fields;
	FString Value;
	if (File.IsValid() && File->TryGetStringField(TEXT("Name"), Value)) { Fields.Add(TEXT(" \"Name\": ") + Quote(Value)); }
	if (File.IsValid() && File->TryGetStringField(TEXT("Note"), Value)) { Fields.Add(TEXT(" \"Note\": ") + Quote(Value)); }
	Fields.Add(TEXT(" \"Root\": ") + NodeText(*Roots[0], 1, bWithPos));
	return TEXT("{\n") + FString::Join(Fields, TEXT(",\n")) + TEXT("\n}\n");
}

bool Save(EAITreeKind Kind, const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File, TArray<FString>& OutErrors)
{
	const FString Text = ToText(Graph, File, /*bWithPos*/ true, OutErrors);
	if (Text.IsEmpty()) { return false; }
	TSharedPtr<FJsonObject> Json;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid()) { OutErrors.Add(TEXT("写出来的文本读不回来（编辑器的毛病，请报告）")); return false; }
	if (!XWAITree::Validate(Kind, Json, OutErrors)) { return false; }
	const FString Path = XWData::GetDataDir() / GetAITreeFile(Kind);
	if (!FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutErrors.Add(FString::Printf(TEXT("写不进文件（%s）：是不是只读？"), *Path));
		return false;
	}
	TArray<FString> ReloadErrors;   // 热重载：编辑器里正在跑的一局下回合就用新树
	XWAITree::ReloadAll(ReloadErrors);
	XWData::LogErrors(TEXT("AITree"), ReloadErrors);
	return true;
}

namespace
{
	/** XW.AI.Tree.RoundTrip：五棵树读进图再写回（不带位置），和原文件逐字比较；再带位置写一遍，过一遍运行时检查 */
	void RoundTrip(const TArray<FString>&)
	{
		int32 Bad = 0;
		for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K)
		{
			const EAITreeKind Kind = (EAITreeKind)K;
			UXWAITreeGraph* Graph = NewObject<UXWAITreeGraph>(GetTransientPackage());
			Graph->Schema = UXWAITreeGraphSchema::StaticClass();
			TSharedPtr<FJsonObject> File;
			TArray<FString> Errors;
			FString Original;
			FFileHelper::LoadFileToString(Original, *(XWData::GetDataDir() / GetAITreeFile(Kind)));
			Original.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
			if (!Load(Kind, *Graph, File, Errors))
			{
				++Bad;
				UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] %s：读不到"), GetAITreeKindName(Kind));
				continue;
			}
			const FString Plain = ToText(*Graph, File, /*bWithPos*/ false, Errors);
			const FString WithPos = ToText(*Graph, File, /*bWithPos*/ true, Errors);
			TSharedPtr<FJsonObject> Json;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(WithPos);
			const bool bParsed = FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid();
			if (bParsed) { XWAITree::Validate(Kind, Json, Errors); }
			if (Plain == Original && bParsed && Errors.Num() == 0)
			{
				UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] %s：一致（%d 个节点；带位置写出也通过运行时检查）"), GetAITreeKindName(Kind), Graph->Nodes.Num());
				continue;
			}
			++Bad;
			TArray<FString> A, B;
			Original.ParseIntoArray(A, TEXT("\n"), false);
			Plain.ParseIntoArray(B, TEXT("\n"), false);
			int32 Line = 0;
			while (Line < A.Num() && Line < B.Num() && A[Line] == B[Line]) { ++Line; }
			UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] %s：不一致，第 %d 行起不同｜原文件：%s｜写回：%s｜错误 %d 条%s"), GetAITreeKindName(Kind), Line + 1,
				A.IsValidIndex(Line) ? *A[Line] : TEXT("（没有）"), B.IsValidIndex(Line) ? *B[Line] : TEXT("（没有）"),
				Errors.Num(), Errors.Num() > 0 ? *(TEXT("：") + Errors[0]) : TEXT(""));
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] 完：%d 棵一致，%d 棵不一致"), (int32)EAITreeKind::Num - Bad, Bad);
	}

	FAutoConsoleCommand GXWAITreeRoundTrip(TEXT("XW.AI.Tree.RoundTrip"),
		TEXT("五棵行为树读进编辑器的图再写回，和原文件比较（不算位置），检查编辑器读写有没有写坏"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RoundTrip));
}

} // namespace XWAITreeGraphIO
