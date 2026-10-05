// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BehaviorTree.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"

const TCHAR* GetAITreeKindName(EAITreeKind Kind)
{
	switch (Kind)
	{
	case EAITreeKind::Person: return TEXT("普通人");
	case EAITreeKind::Dispatch: return TEXT("派人");
	case EAITreeKind::Governor: return TEXT("城主");
	case EAITreeKind::King: return TEXT("王");
	case EAITreeKind::Battle: return TEXT("交战");
	default: return TEXT("?");
	}
}

const TCHAR* GetAITreeFile(EAITreeKind Kind)
{
	switch (Kind)
	{
	case EAITreeKind::Person: return TEXT("AI/Person.json");
	case EAITreeKind::Dispatch: return TEXT("AI/Dispatch.json");
	case EAITreeKind::Governor: return TEXT("AI/Governor.json");
	case EAITreeKind::King: return TEXT("AI/King.json");
	case EAITreeKind::Battle: return TEXT("AI/Battle.json");
	default: return TEXT("");
	}
}

const TCHAR* GetAITreeNodeTypeName(EAITreeNodeType Type)
{
	switch (Type)
	{
	case EAITreeNodeType::Selector:  return TEXT("选择");
	case EAITreeNodeType::Sequence:  return TEXT("依次");
	case EAITreeNodeType::All:       return TEXT("全做");
	case EAITreeNodeType::Action:    return TEXT("动作");
	case EAITreeNodeType::Condition: return TEXT("条件");
	default: return TEXT("?");
	}
}

namespace XWAITree
{

namespace
{
	struct FLeaf
	{
		EAITreeNodeType Type = EAITreeNodeType::Action;
		FAITreeLeafFn Fn;
		FString Note;
	};

	/** 种类 → 叶子名 → 叶子（静态初始化时注册，用函数内静态避开初始化顺序） */
	TMap<FString, FLeaf>& Leaves(EAITreeKind Kind)
	{
		static TMap<FString, FLeaf> All[(int32)EAITreeKind::Num];
		return All[(int32)Kind];
	}

	/** 读进来的一个节点（整棵树摊平成数组，0 号是根） */
	struct FNode
	{
		EAITreeNodeType Type = EAITreeNodeType::Selector;
		FString Name;
		FString LeafName;
		FAITreeLeafFn Fn;
		TArray<int32> Children;
	};

	struct FTree
	{
		FString Name;
		TArray<FNode> Nodes;
		bool bLoaded = false;
		bool bValid = false;
		TArray<FString> Errors;
	};

	FTree& Tree(EAITreeKind Kind)
	{
		static FTree All[(int32)EAITreeKind::Num];
		return All[(int32)Kind];
	}

	/** 收错误：文字照旧，另外按需记下每条对应的节点路径（`Root/2/1`；g4c 编辑器拿它标红节点） */
	struct FIssueSink
	{
		TArray<FString>& Errors;
		TArray<FString>* Paths = nullptr;

		void Add(const FString& Path, const FString& Text)
		{
			Errors.Add(Text);
			if (Paths) { Paths->Add(Path); }
		}
	};

	/** 读一个节点（递归），返回它在数组里的下标；出错往 Sink 里记，带节点路径 */
	int32 ReadNode(EAITreeKind Kind, const TSharedPtr<FJsonObject>& Json, const FString& Path, FTree& Out, FIssueSink& Sink)
	{
		const FString File = GetAITreeFile(Kind);
		if (!Json.IsValid()) { Sink.Add(Path, FString::Printf(TEXT("%s %s 不是对象"), *File, *Path)); return INDEX_NONE; }
		FNode Node;
		FString TypeName;
		Json->TryGetStringField(TEXT("Type"), TypeName);
		if (!XWData::FindEnumByName(TypeName, &GetAITreeNodeTypeName, Node.Type))
		{
			Sink.Add(Path, FString::Printf(TEXT("%s %s 不认识的节点类型「%s」（选择 / 依次 / 全做 / 动作 / 条件）"), *File, *Path, *TypeName));
			return INDEX_NONE;
		}
		Json->TryGetStringField(TEXT("Name"), Node.Name);
		const int32 Index = Out.Nodes.Num();
		Out.Nodes.Add(Node);

		const bool bLeaf = Node.Type == EAITreeNodeType::Action || Node.Type == EAITreeNodeType::Condition;
		const TArray<TSharedPtr<FJsonValue>>* Children = nullptr;
		const bool bHasChildren = Json->TryGetArrayField(TEXT("Children"), Children) && Children->Num() > 0;
		if (bLeaf)
		{
			FString LeafName;
			Json->TryGetStringField(TEXT("Leaf"), LeafName);
			Out.Nodes[Index].LeafName = LeafName;   // 写错了也留着名字，打印时看得出是哪个
			if (bHasChildren) { Sink.Add(Path, FString::Printf(TEXT("%s %s「%s」是叶子，不能有子节点"), *File, *Path, *TypeName)); }
			const FLeaf* Leaf = Leaves(Kind).Find(LeafName);
			if (LeafName.IsEmpty()) { Sink.Add(Path, FString::Printf(TEXT("%s %s 缺 Leaf（叶子名）"), *File, *Path)); }
			else if (!Leaf)
			{
				// 别的树的叶子放错了地方：说清楚是哪种树的
				FString Elsewhere;
				for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K)
				{
					if (K != (int32)Kind && Leaves((EAITreeKind)K).Contains(LeafName)) { Elsewhere = FString::Printf(TEXT("（它是「%s」树的叶子）"), GetAITreeKindName((EAITreeKind)K)); }
				}
				Sink.Add(Path, FString::Printf(TEXT("%s %s「%s」树里没有叶子「%s」%s"), *File, *Path, GetAITreeKindName(Kind), *LeafName, *Elsewhere));
			}
			else if (Leaf->Type != Node.Type)
			{
				Sink.Add(Path, FString::Printf(TEXT("%s %s 叶子「%s」是%s，节点写成了%s"), *File, *Path, *LeafName, GetAITreeNodeTypeName(Leaf->Type), *TypeName));
			}
			else
			{
				Out.Nodes[Index].Fn = Leaf->Fn;
			}
			return Index;
		}
		if (!bHasChildren) { Sink.Add(Path, FString::Printf(TEXT("%s %s「%s」没有子节点"), *File, *Path, *TypeName)); return Index; }
		for (int32 C = 0; C < Children->Num(); ++C)
		{
			const TSharedPtr<FJsonObject>* Child = nullptr;
			const FString ChildPath = FString::Printf(TEXT("%s/%d"), *Path, C + 1);
			if (!(*Children)[C]->TryGetObject(Child)) { Sink.Add(ChildPath, FString::Printf(TEXT("%s %s 不是对象"), *File, *ChildPath)); continue; }
			const int32 ChildIndex = ReadNode(Kind, *Child, ChildPath, Out, Sink);
			if (ChildIndex != INDEX_NONE) { Out.Nodes[Index].Children.Add(ChildIndex); }
		}
		return Index;
	}

	/** 一棵树的 JSON 读成摊平的节点（运行时读树和 `Validate` 共用） */
	void Parse(EAITreeKind Kind, const TSharedPtr<FJsonObject>& Json, FTree& Out, TArray<FString>& Errors, TArray<FString>* Paths = nullptr)
	{
		FIssueSink Sink{ Errors, Paths };
		if (!Json.IsValid()) { Sink.Add(FString(), FString::Printf(TEXT("%s 不是对象"), GetAITreeFile(Kind))); return; }
		Json->TryGetStringField(TEXT("Name"), Out.Name);
		const TSharedPtr<FJsonObject>* Root = nullptr;
		if (!Json->TryGetObjectField(TEXT("Root"), Root)) { Sink.Add(FString(), FString::Printf(TEXT("%s 缺 Root"), GetAITreeFile(Kind))); }
		else { ReadNode(Kind, *Root, TEXT("Root"), Out, Sink); }
	}

	void Load(EAITreeKind Kind, TArray<FString>& OutErrors)
	{
		FTree Out;
		Out.bLoaded = true;
		TSharedPtr<FJsonObject> Json;
		TArray<FString> Errors;
		if (XWData::LoadJson(GetAITreeFile(Kind), Json, Errors)) { Parse(Kind, Json, Out, Errors); }
		Out.bValid = Errors.Num() == 0;
		Out.Errors = Errors;
		OutErrors.Append(Errors);
		Tree(Kind) = MoveTemp(Out);
	}

	void LoadAll(TArray<FString>& OutErrors)
	{
		for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K) { Load((EAITreeKind)K, OutErrors); }
	}

	FXWDataTableRegistrar GTable(TEXT("AITree"), [](TArray<FString>& OutErrors) { LoadAll(OutErrors); });

	const FTree& Get(EAITreeKind Kind)
	{
		if (!Tree(Kind).bLoaded)
		{
			TArray<FString> Errors;
			Load(Kind, Errors);
			XWData::LogErrors(TEXT("AITree"), Errors);
		}
		return Tree(Kind);
	}

	bool RunNode(const FTree& T, int32 Index, void* Context)
	{
		const FNode& Node = T.Nodes[Index];
		switch (Node.Type)
		{
		case EAITreeNodeType::Selector:
			for (int32 C : Node.Children) { if (RunNode(T, C, Context)) { return true; } }
			return false;
		case EAITreeNodeType::Sequence:
			for (int32 C : Node.Children) { if (!RunNode(T, C, Context)) { return false; } }
			return true;
		case EAITreeNodeType::All:
		{
			bool bAny = false;
			for (int32 C : Node.Children) { bAny |= RunNode(T, C, Context); }
			return bAny;
		}
		case EAITreeNodeType::Action:
		case EAITreeNodeType::Condition:
			return Node.Fn ? Node.Fn(Context) : false;
		default:
			return false;
		}
	}

	void DescribeNode(EAITreeKind Kind, const FTree& T, int32 Index, int32 Depth, TArray<FString>& Out)
	{
		const FNode& Node = T.Nodes[Index];
		FString Line = FString::ChrN(Depth * 2, TEXT(' ')) + GetAITreeNodeTypeName(Node.Type);
		if (!Node.LeafName.IsEmpty())
		{
			Line += TEXT(" ") + Node.LeafName;
			if (const FLeaf* Leaf = Leaves(Kind).Find(Node.LeafName)) { if (!Leaf->Note.IsEmpty()) { Line += TEXT(" —— ") + Leaf->Note; } }
		}
		if (!Node.Name.IsEmpty()) { Line += FString::Printf(TEXT("「%s」"), *Node.Name); }
		Out.Add(Line);
		for (int32 C : Node.Children) { DescribeNode(Kind, T, C, Depth + 1, Out); }
	}
}

void RegisterLeaf(EAITreeKind Kind, const FString& Name, EAITreeNodeType Type, FAITreeLeafFn Fn, const FString& Note)
{
	check(Type == EAITreeNodeType::Action || Type == EAITreeNodeType::Condition);
	check(!Leaves(Kind).Contains(Name));
	Leaves(Kind).Add(Name, { Type, MoveTemp(Fn), Note });
}

bool Run(EAITreeKind Kind, void* Context)
{
	const FTree& T = Get(Kind);
	if (!T.bValid || T.Nodes.Num() == 0) { return false; }
	return RunNode(T, 0, Context);
}

void ReloadAll(TArray<FString>& OutErrors)
{
	LoadAll(OutErrors);
}

bool IsValid(EAITreeKind Kind)
{
	return Get(Kind).bValid;
}

bool Validate(EAITreeKind Kind, const TSharedPtr<FJsonObject>& Json, TArray<FString>& OutErrors, TArray<FString>* OutPaths)
{
	FTree Scratch;
	TArray<FString> Errors;
	Parse(Kind, Json, Scratch, Errors, OutPaths);
	OutErrors.Append(Errors);
	return Errors.Num() == 0;
}

void Describe(EAITreeKind Kind, TArray<FString>& OutLines)
{
	const FTree& T = Get(Kind);
	OutLines.Add(FString::Printf(TEXT("%s（%s）%s"), GetAITreeKindName(Kind), GetAITreeFile(Kind), T.bValid ? TEXT("") : TEXT("⚠️ 有错，这棵树不跑")));
	for (const FString& E : T.Errors) { OutLines.Add(TEXT("  错：") + E); }
	if (T.Nodes.Num() > 0) { DescribeNode(Kind, T, 0, 1, OutLines); }
}

void GetLeaves(EAITreeKind Kind, TArray<FLeafInfo>& Out)
{
	for (const TPair<FString, FLeaf>& L : Leaves(Kind)) { Out.Add({ L.Key, L.Value.Type, L.Value.Note }); }
	Out.Sort([](const FLeafInfo& A, const FLeafInfo& B) { return A.Name < B.Name; });
}

} // namespace XWAITree
