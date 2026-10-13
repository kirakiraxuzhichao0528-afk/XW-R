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
		FString Decision;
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
		if (!XWData::FindEnumByName(TypeName, &GetAITreeNodeTypeId, Node.Type))
		{
			Node.Type = EAITreeNodeType::Action;
			Node.Leaf = FString::Printf(TEXT("（不认识的类型「%s」）"), *TypeName);
		}
		Json->TryGetStringField(TEXT("Name"), Node.Name);
		if (Node.Leaf.IsEmpty()) { Json->TryGetStringField(TEXT("Leaf"), Node.Leaf); }
		Json->TryGetStringField(TEXT("Decision"), Node.Decision);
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
	FString NodeText(const UXWAITreeGraphNode& Node, int32 Depth, bool bWithPos, const FString& Path, TMap<FString, const UXWAITreeGraphNode*>* OutPaths)
	{
		if (OutPaths) { OutPaths->Add(Path, &Node); }
		const FString Type = Quote(GetAITreeNodeTypeId((EAITreeNodeType)Node.NodeType));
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
		if (Node.IsDecision()) { Fields.Add(FString::Printf(TEXT("\"Decision\": %s"), *Quote(Node.DecisionName))); }
		if (bWithPos) { Fields.Add(Pos); }
		TArray<FString> Items;
		const TArray<const UXWAITreeGraphNode*> Children = ChildrenOf(Node);
		for (int32 C = 0; C < Children.Num(); ++C)
		{
			Items.Add(Spaces(Depth + 2) + NodeText(*Children[C], Depth + 2, bWithPos, FString::Printf(TEXT("%s/%d"), *Path, C + 1), OutPaths));
		}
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

	TArray<UXWAITreeGraphNode*> Made;
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		const FReadNode& N = Nodes[I];
		UXWAITreeGraphNode* Node = NewObject<UXWAITreeGraphNode>(&Graph, NAME_None, RF_Transactional);
		Node->CreateNewGuid();
		Node->NodeType = (uint8)N.Type;
		Node->bRoot = I == 0;
		if (Node->IsComposite()) { Node->NodeName = N.Name; }
		else { Node->LeafName = N.Leaf; }
		Node->DecisionName = N.Decision;
		Node->Note = XWAITreeGraph::NoteFor((uint8)Kind, Node->NodeType, Node->LeafName, Node->DecisionName);   // 叶子、决策点的说明从注册表 / 决策表取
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

namespace
{
	/** 根（正好一个时） */
	const UXWAITreeGraphNode* FindRoot(const UXWAITreeGraph& Graph, int32& OutCount)
	{
		const UXWAITreeGraphNode* Root = nullptr;
		OutCount = 0;
		for (const UEdGraphNode* Raw : Graph.Nodes)
		{
			if (const UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw)) { if (Node->bRoot) { Root = Node; ++OutCount; } }
		}
		return OutCount == 1 ? Root : nullptr;
	}

	/** 从根往下走不到的节点 */
	TArray<const UXWAITreeGraphNode*> FindFloating(const UXWAITreeGraph& Graph, const UXWAITreeGraphNode& Root)
	{
		TSet<const UXWAITreeGraphNode*> Reached;
		TArray<const UXWAITreeGraphNode*> Stack = { &Root };
		while (Stack.Num() > 0)
		{
			const UXWAITreeGraphNode* Node = Stack.Pop();
			if (Reached.Contains(Node)) { continue; }
			Reached.Add(Node);
			Stack.Append(ChildrenOf(*Node));
		}
		TArray<const UXWAITreeGraphNode*> Out;
		for (const UEdGraphNode* Raw : Graph.Nodes)
		{
			const UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw);
			if (Node && !Reached.Contains(Node)) { Out.Add(Node); }
		}
		return Out;
	}

	FString Describe(const UXWAITreeGraphNode& Node)
	{
		return FString::Printf(TEXT("「%s」（位置 %d, %d）"), *Node.GetNodeTitle(ENodeTitleType::FullTitle).ToString(), Node.NodePosX, Node.NodePosY);
	}

	/** 从根往下写成文件文本（不管悬空节点）；`OutPaths` 记下每个节点的路径 */
	FString TreeText(const UXWAITreeGraphNode& Root, const TSharedPtr<FJsonObject>& File, bool bWithPos, TMap<FString, const UXWAITreeGraphNode*>* OutPaths)
	{
		TArray<FString> Fields;
		FString Value;
		if (File.IsValid() && File->TryGetStringField(TEXT("Name"), Value)) { Fields.Add(TEXT(" \"Name\": ") + Quote(Value)); }
		if (File.IsValid() && File->TryGetStringField(TEXT("Note"), Value)) { Fields.Add(TEXT(" \"Note\": ") + Quote(Value)); }
		Fields.Add(TEXT(" \"Root\": ") + NodeText(Root, 1, bWithPos, TEXT("Root"), OutPaths));
		return TEXT("{\n") + FString::Join(Fields, TEXT(",\n")) + TEXT("\n}\n");
	}
}

FString ToText(const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File, bool bWithPos, TArray<FString>& OutErrors)
{
	int32 RootCount = 0;
	const UXWAITreeGraphNode* Root = FindRoot(Graph, RootCount);
	if (!Root) { OutErrors.Add(FString::Printf(TEXT("needs exactly one root, has %d"), RootCount)); return FString(); }
	const TArray<const UXWAITreeGraphNode*> Floating = FindFloating(Graph, *Root);
	if (Floating.Num() > 0)
	{
		TArray<FString> Names;
		for (const UXWAITreeGraphNode* Node : Floating) { Names.Add(Describe(*Node)); }
		OutErrors.Add(FString::Printf(TEXT("%d nodes are not connected to the tree: %s"), Floating.Num(), *FString::Join(Names, TEXT(", "))));
		return FString();
	}
	return TreeText(*Root, File, bWithPos, nullptr);
}

FCheckResult Check(EAITreeKind Kind, const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File)
{
	FCheckResult Result;
	int32 RootCount = 0;
	const UXWAITreeGraphNode* Root = FindRoot(Graph, RootCount);
	if (!Root) { Result.Errors.Add(FString::Printf(TEXT("needs exactly one root, has %d"), RootCount)); return Result; }

	const TArray<const UXWAITreeGraphNode*> Floating = FindFloating(Graph, *Root);
	if (Floating.Num() > 0)
	{
		TArray<FString> Names;
		for (const UXWAITreeGraphNode* Node : Floating)
		{
			Names.Add(Describe(*Node));
			Result.NodeErrors.FindOrAdd(Node).Add(TEXT("没连到树上：从根往下走不到它，保存不了"));
		}
		Result.Errors.Add(FString::Printf(TEXT("%d nodes are not connected to the tree: %s"), Floating.Num(), *FString::Join(Names, TEXT(", "))));
	}

	// 连在树上的部分过一遍运行时同一套检查，按节点路径对回节点
	TMap<FString, const UXWAITreeGraphNode*> Paths;
	const FString Text = TreeText(*Root, File, /*bWithPos*/ false, &Paths);
	TSharedPtr<FJsonObject> Json;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid()) { Result.Errors.Add(TEXT("written text cannot be read back (editor bug, please report)")); return Result; }
	TArray<FString> Errors, ErrorPaths;
	XWAITree::Validate(Kind, Json, Errors, &ErrorPaths);
	for (int32 I = 0; I < Errors.Num(); ++I)
	{
		Result.Errors.Add(Errors[I]);
		const UXWAITreeGraphNode* const* Node = ErrorPaths.IsValidIndex(I) ? Paths.Find(ErrorPaths[I]) : nullptr;
		if (Node) { Result.NodeErrors.FindOrAdd(*Node).Add(Errors[I]); }
	}
	return Result;
}

bool Save(EAITreeKind Kind, const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File, TArray<FString>& OutErrors)
{
	const FString Text = ToText(Graph, File, /*bWithPos*/ true, OutErrors);
	if (Text.IsEmpty()) { return false; }
	TSharedPtr<FJsonObject> Json;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid()) { OutErrors.Add(TEXT("written text cannot be read back (editor bug, please report)")); return false; }
	if (!XWAITree::Validate(Kind, Json, OutErrors)) { return false; }
	const FString Path = XWData::GetDataDir() / GetAITreeFile(Kind);
	if (!FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutErrors.Add(FString::Printf(TEXT("cannot write the file (%s): is it read-only?"), *Path));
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
				UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] %s: cannot read"), GetAITreeKindName(Kind));
				continue;
			}
			const FString Plain = ToText(*Graph, File, /*bWithPos*/ false, Errors);
			const FString WithPos = ToText(*Graph, File, /*bWithPos*/ true, Errors);
			TSharedPtr<FJsonObject> Json;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(WithPos);
			const bool bParsed = FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid();
			if (bParsed) { XWAITree::Validate(Kind, Json, Errors); }
			const FCheckResult Checked = Check(Kind, *Graph, File);   // 编辑器的整图检查（g4c）也要没错
			Errors.Append(Checked.Errors);
			if (Plain == Original && bParsed && Errors.Num() == 0)
			{
				UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] %s: identical (%d nodes; output with positions also passes the runtime check)"), GetAITreeKindName(Kind), Graph->Nodes.Num());
				continue;
			}
			++Bad;
			TArray<FString> A, B;
			Original.ParseIntoArray(A, TEXT("\n"), false);
			Plain.ParseIntoArray(B, TEXT("\n"), false);
			int32 Line = 0;
			while (Line < A.Num() && Line < B.Num() && A[Line] == B[Line]) { ++Line; }
			UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] %s: differs from line %d | original: %s | written: %s | %d errors%s"), GetAITreeKindName(Kind), Line + 1,
				A.IsValidIndex(Line) ? *A[Line] : TEXT("(none)"), B.IsValidIndex(Line) ? *B[Line] : TEXT("(none)"),
				Errors.Num(), Errors.Num() > 0 ? *(TEXT(": ") + Errors[0]) : TEXT(""));
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] Done: %d identical, %d different"), (int32)EAITreeKind::Num - Bad, Bad);

		// 标红能不能对上节点（g4c）：只在内存里把普通人那棵树的第一个叶子名改错，看错误是不是记在这个节点上；不写文件
		{
			UXWAITreeGraph* Graph = NewObject<UXWAITreeGraph>(GetTransientPackage());
			Graph->Schema = UXWAITreeGraphSchema::StaticClass();
			TSharedPtr<FJsonObject> File;
			TArray<FString> Errors;
			UXWAITreeGraphNode* Victim = nullptr;
			if (Load(EAITreeKind::Person, *Graph, File, Errors))
			{
				for (UEdGraphNode* Raw : Graph->Nodes)
				{
					UXWAITreeGraphNode* Node = Cast<UXWAITreeGraphNode>(Raw);
					if (Node && !Node->IsComposite() && (!Victim || Node->OrderIndex < Victim->OrderIndex)) { Victim = Node; }
				}
			}
			if (Victim)
			{
				const FString Was = Victim->LeafName;
				Victim->LeafName = TEXT("不存在的叶子");
				const FCheckResult Checked = Check(EAITreeKind::Person, *Graph, File);
				const TArray<FString>* OnVictim = Checked.NodeErrors.Find(Victim);
				UE_LOG(LogTemp, Display, TEXT("[XW.AI.Tree.RoundTrip] Error marking: renamed \"%s\" to a missing leaf -> %d errors, %d on this node%s"),
					*Was, Checked.Errors.Num(), OnVictim ? OnVictim->Num() : 0, OnVictim && OnVictim->Num() > 0 ? *(TEXT(": ") + (*OnVictim)[0]) : TEXT(" (mismatch)"));
			}
		}
	}

	FAutoConsoleCommand GXWAITreeRoundTrip(TEXT("XW.AI.Tree.RoundTrip"),
		TEXT("五棵行为树读进编辑器的图再写回，和原文件比较（不算位置），检查编辑器读写有没有写坏"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RoundTrip));
}

} // namespace XWAITreeGraphIO
