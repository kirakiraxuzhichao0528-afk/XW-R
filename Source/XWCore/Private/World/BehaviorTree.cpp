// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BehaviorTree.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Core/XWText.h"
#include "World/AIUtility.h"

const TCHAR* GetAITreeKindName(EAITreeKind Kind)
{
	switch (Kind)
	{
	case EAITreeKind::Person: return XWText::Ptr(TEXT("Enum.EAITreeKind.Person"));
	case EAITreeKind::Dispatch: return XWText::Ptr(TEXT("Enum.EAITreeKind.Dispatch"));
	case EAITreeKind::Governor: return XWText::Ptr(TEXT("Enum.EAITreeKind.Governor"));
	case EAITreeKind::King: return XWText::Ptr(TEXT("Enum.EAITreeKind.King"));
	case EAITreeKind::Battle: return XWText::Ptr(TEXT("Enum.EAITreeKind.Battle"));
	default: return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAITreeKindName */
const TCHAR* GetAITreeKindId(EAITreeKind Value)
{
	switch (Value)
	{
	case EAITreeKind::Person: return TEXT("Person");
	case EAITreeKind::Dispatch: return TEXT("Dispatch");
	case EAITreeKind::Governor: return TEXT("Governor");
	case EAITreeKind::King: return TEXT("King");
	case EAITreeKind::Battle: return TEXT("Battle");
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
	case EAITreeNodeType::Selector:  return XWText::Ptr(TEXT("Enum.EAITreeNodeType.Selector"));
	case EAITreeNodeType::Sequence:  return XWText::Ptr(TEXT("Enum.EAITreeNodeType.Sequence"));
	case EAITreeNodeType::All:       return XWText::Ptr(TEXT("Enum.EAITreeNodeType.All"));
	case EAITreeNodeType::Action:    return XWText::Ptr(TEXT("Enum.EAITreeNodeType.Action"));
	case EAITreeNodeType::Condition: return XWText::Ptr(TEXT("Enum.EAITreeNodeType.Condition"));
	case EAITreeNodeType::Decision:  return XWText::Ptr(TEXT("Enum.EAITreeNodeType.Decision"));
	case EAITreeNodeType::Utility:   return XWText::Ptr(TEXT("Enum.EAITreeNodeType.Utility"));
	default: return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAITreeNodeTypeName */
const TCHAR* GetAITreeNodeTypeId(EAITreeNodeType Value)
{
	switch (Value)
	{
	case EAITreeNodeType::Selector: return TEXT("Selector");
	case EAITreeNodeType::Sequence: return TEXT("Sequence");
	case EAITreeNodeType::All: return TEXT("All");
	case EAITreeNodeType::Action: return TEXT("Action");
	case EAITreeNodeType::Condition: return TEXT("Condition");
	case EAITreeNodeType::Decision: return TEXT("Decision");
	case EAITreeNodeType::Utility: return TEXT("Utility");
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

	/** 种类 → 决策点答案处理（g5） */
	FAITreeDecisionFn& DecisionHandler(EAITreeKind Kind)
	{
		static FAITreeDecisionFn All[(int32)EAITreeKind::Num];
		return All[(int32)Kind];
	}

	/** 种类 → 效用选择处理（L8c3） */
	FAITreeDecisionFn& UtilityHandler(EAITreeKind Kind)
	{
		static FAITreeDecisionFn All[(int32)EAITreeKind::Num];
		return All[(int32)Kind];
	}

	// ---- 决策表（AI/Decisions.csv，g5a） ----

	const TCHAR* DecisionFile = TEXT("AI/Decisions.csv");

	/** 种类 → 决策点（按文件顺序） */
	TArray<FDecisionInfo>& DecisionTable(EAITreeKind Kind)
	{
		static TArray<FDecisionInfo> All[(int32)EAITreeKind::Num];
		return All[(int32)Kind];
	}
	bool& DecisionsLoaded() { static bool b = false; return b; }

	void LoadDecisions(TArray<FString>& OutErrors)
	{
		for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K) { DecisionTable((EAITreeKind)K).Reset(); }
		DecisionsLoaded() = true;
		static const TArray<FString> Required = { TEXT("Tree"), TEXT("Id"), TEXT("Verbs"), TEXT("Note"), TEXT("When") };
		FXWCsvTable T;
		if (!XWData::LoadCsv(DecisionFile, Required, T, OutErrors)) { return; }
		const int32 TreeCol = T.FindColumn(TEXT("Tree"));
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 VerbsCol = T.FindColumn(TEXT("Verbs"));
		const int32 NoteCol = T.FindColumn(TEXT("Note"));
		const int32 WhenCol = T.FindColumn(TEXT("When"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			EAITreeKind Kind;
			if (!XWData::FindEnumByName(T.Get(Row, TreeCol), &GetAITreeKindId, Kind))
			{
				OutErrors.Add(T.Where(Row, TEXT("Tree")) + TEXT(" unknown tree: ") + T.Get(Row, TreeCol));
				continue;
			}
			FDecisionInfo Info;
			Info.Name = T.Get(Row, IdCol).TrimStartAndEnd();
			Info.Note = T.Get(Row, NoteCol);
			Info.When = T.Get(Row, WhenCol).TrimStartAndEnd();
			if (!GetDecisionWhenValues().Contains(Info.When))
			{
				OutErrors.Add(T.Where(Row, TEXT("When")) + TEXT(" unknown: ") + Info.When + TEXT(" (") + FString::Join(GetDecisionWhenValues(), TEXT(" / ")) + TEXT(")"));
				continue;
			}
			if (Info.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" is empty")); continue; }
			if (DecisionTable(Kind).ContainsByPredicate([&Info](const FDecisionInfo& D) { return D.Name == Info.Name; }))
			{
				OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" duplicate in this tree: ") + Info.Name);
				continue;
			}
			TArray<FString> Verbs;
			XWData::SplitList(T.Get(Row, VerbsCol), Verbs);
			for (const FString& V : Verbs)
			{
				ECommandVerb Verb;
				if (XWData::FindEnumByName(V, &GetCommandVerbId, Verb)) { Info.Verbs.Add(Verb); }
				else { OutErrors.Add(T.Where(Row, TEXT("Verbs")) + TEXT(" unknown verb: ") + V); }
			}
			if (Info.Verbs.Num() == 0) { OutErrors.Add(T.Where(Row, TEXT("Verbs")) + TEXT(" has no verbs")); continue; }
			DecisionTable(Kind).Add(MoveTemp(Info));
		}
	}

	/** 决策表（第一次用时读） */
	const TArray<FDecisionInfo>& Decisions(EAITreeKind Kind)
	{
		if (!DecisionsLoaded())
		{
			TArray<FString> Errors;
			LoadDecisions(Errors);
			XWData::LogErrors(TEXT("AITree"), Errors);
		}
		return DecisionTable(Kind);
	}

	/** 读进来的一个节点（整棵树摊平成数组，0 号是根） */
	struct FNode
	{
		EAITreeNodeType Type = EAITreeNodeType::Selector;
		FString Name;
		FString LeafName;
		FString DecisionName;
		FAITreeLeafFn Fn;
		TArray<int32> Children;
	};

	struct FTree
	{
		EAITreeKind Kind = EAITreeKind::Person;
		FString Name;
		/** 这棵树里已经出现过的决策点（读的时候查重） */
		TSet<FString> UsedDecisions;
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
		if (!Json.IsValid()) { Sink.Add(Path, FString::Printf(TEXT("%s %s is not an object"), *File, *Path)); return INDEX_NONE; }
		FNode Node;
		FString TypeName;
		Json->TryGetStringField(TEXT("Type"), TypeName);
		if (!XWData::FindEnumByName(TypeName, &GetAITreeNodeTypeId, Node.Type))
		{
			Sink.Add(Path, FString::Printf(TEXT("%s %s unknown node type \"%s\" (Selector / Sequence / All / Action / Condition / Decision / Utility)"), *File, *Path, *TypeName));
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
			if (bHasChildren) { Sink.Add(Path, FString::Printf(TEXT("%s %s \"%s\" is a leaf and cannot have children"), *File, *Path, *TypeName)); }
			const FLeaf* Leaf = Leaves(Kind).Find(LeafName);
			if (LeafName.IsEmpty()) { Sink.Add(Path, FString::Printf(TEXT("%s %s missing Leaf (leaf name)"), *File, *Path)); }
			else if (!Leaf)
			{
				// 别的树的叶子放错了地方：说清楚是哪种树的
				FString Elsewhere;
				for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K)
				{
					if (K != (int32)Kind && Leaves((EAITreeKind)K).Contains(LeafName)) { Elsewhere = FString::Printf(TEXT(" (it is a leaf of the %s tree)"), GetAITreeKindId((EAITreeKind)K)); }
				}
				Sink.Add(Path, FString::Printf(TEXT("%s %s tree \"%s\" has no leaf \"%s\"%s"), *File, *Path, GetAITreeKindName(Kind), *LeafName, *Elsewhere));
			}
			else if (Leaf->Type != Node.Type)
			{
				Sink.Add(Path, FString::Printf(TEXT("%s %s leaf \"%s\" is %s, but the node is %s"), *File, *Path, *LeafName, GetAITreeNodeTypeName(Leaf->Type), *TypeName));
			}
			else
			{
				Out.Nodes[Index].Fn = Leaf->Fn;
			}
			return Index;
		}
		if (Node.Type == EAITreeNodeType::Utility)   // 效用选择（L8c3）：决策点在 AI/Options.csv，没有子节点
		{
			FString Decision;
			Json->TryGetStringField(TEXT("Decision"), Decision);
			Out.Nodes[Index].DecisionName = Decision;
			if (Decision.IsEmpty()) { Sink.Add(Path, FString::Printf(TEXT("%s %s missing Decision (decision point Id in AI/Options.csv)"), *File, *Path)); }
			else if (!XWAIUtility::HasDecision(FName(*Decision))) { Sink.Add(Path, FString::Printf(TEXT("%s %s no decision point \"%s\" in AI/Options.csv"), *File, *Path, *Decision)); }
			if (bHasChildren) { Sink.Add(Path, FString::Printf(TEXT("%s %s utility node \"%s\" cannot have children"), *File, *Path, *Decision)); }
			return Index;
		}
		if (Node.Type == EAITreeNodeType::Decision)
		{
			FString Decision;
			Json->TryGetStringField(TEXT("Decision"), Decision);
			Out.Nodes[Index].DecisionName = Decision;
			if (Decision.IsEmpty()) { Sink.Add(Path, FString::Printf(TEXT("%s %s missing Decision (decision point Id)"), *File, *Path)); }
			else if (!Decisions(Kind).ContainsByPredicate([&Decision](const FDecisionInfo& D) { return D.Name == Decision; }))
			{
				FString Elsewhere;
				for (int32 K = 0; K < (int32)EAITreeKind::Num; ++K)
				{
					if (K != (int32)Kind && Decisions((EAITreeKind)K).ContainsByPredicate([&Decision](const FDecisionInfo& D) { return D.Name == Decision; }))
					{
						Elsewhere = FString::Printf(TEXT(" (it is a decision point of the %s tree)"), GetAITreeKindId((EAITreeKind)K));
					}
				}
				Sink.Add(Path, FString::Printf(TEXT("%s %s tree \"%s\" has no decision point \"%s\"%s (decision points are registered in %s)"), *File, *Path, GetAITreeKindName(Kind), *Decision, *Elsewhere, DecisionFile));
			}
			else if (Out.UsedDecisions.Contains(Decision))
			{
				Sink.Add(Path, FString::Printf(TEXT("%s %s decision point \"%s\" appears more than once in this tree"), *File, *Path, *Decision));
			}
			Out.UsedDecisions.Add(Decision);
			const int32 ChildCount = bHasChildren ? Children->Num() : 0;
			if (ChildCount != 1)
			{
				Sink.Add(Path, FString::Printf(TEXT("%s %s decision point \"%s\" needs exactly one child (the default answer), has %d"), *File, *Path, *Decision, ChildCount));
			}
			if (!bHasChildren) { return Index; }
		}
		else if (!bHasChildren) { Sink.Add(Path, FString::Printf(TEXT("%s %s \"%s\" has no children"), *File, *Path, *TypeName)); return Index; }
		for (int32 C = 0; C < Children->Num(); ++C)
		{
			const TSharedPtr<FJsonObject>* Child = nullptr;
			const FString ChildPath = FString::Printf(TEXT("%s/%d"), *Path, C + 1);
			if (!(*Children)[C]->TryGetObject(Child)) { Sink.Add(ChildPath, FString::Printf(TEXT("%s %s is not an object"), *File, *ChildPath)); continue; }
			const int32 ChildIndex = ReadNode(Kind, *Child, ChildPath, Out, Sink);
			if (ChildIndex != INDEX_NONE) { Out.Nodes[Index].Children.Add(ChildIndex); }
		}
		return Index;
	}

	/** 一棵树的 JSON 读成摊平的节点（运行时读树和 `Validate` 共用） */
	void Parse(EAITreeKind Kind, const TSharedPtr<FJsonObject>& Json, FTree& Out, TArray<FString>& Errors, TArray<FString>* Paths = nullptr)
	{
		FIssueSink Sink{ Errors, Paths };
		Out.Kind = Kind;
		if (!Json.IsValid()) { Sink.Add(FString(), FString::Printf(TEXT("%s is not an object"), GetAITreeFile(Kind))); return; }
		Json->TryGetStringField(TEXT("Name"), Out.Name);
		const TSharedPtr<FJsonObject>* Root = nullptr;
		if (!Json->TryGetObjectField(TEXT("Root"), Root)) { Sink.Add(FString(), FString::Printf(TEXT("%s missing Root"), GetAITreeFile(Kind))); }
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
		LoadDecisions(OutErrors);   // 树要按决策表查决策点，先读它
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
		case EAITreeNodeType::Decision:
		{
			// 有大模型的答案：照答案下令，算做成；没有：跑下面那一个子节点（规则的默认答案）
			const FAITreeDecisionFn& Handler = DecisionHandler(T.Kind);
			if (Handler && Handler(Context, Node.DecisionName)) { return true; }
			return Node.Children.Num() > 0 ? RunNode(T, Node.Children[0], Context) : false;
		}
		case EAITreeNodeType::Utility:
		{
			const FAITreeDecisionFn& Handler = UtilityHandler(T.Kind);
			return Handler ? Handler(Context, Node.DecisionName) : false;
		}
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
			if (const FLeaf* Leaf = Leaves(Kind).Find(Node.LeafName)) { if (!Leaf->Note.IsEmpty()) { Line += TEXT(" —— ") + XWText::Str(*Leaf->Note); } }
		}
		if (!Node.DecisionName.IsEmpty())
		{
			Line += TEXT(" ") + Node.DecisionName;
			const FDecisionInfo* Info = Decisions(Kind).FindByPredicate([&Node](const FDecisionInfo& D) { return D.Name == Node.DecisionName; });
			if (Info && !Info->Note.IsEmpty()) { Line += TEXT(" —— ") + Info->Note; }
		}
		if (!Node.Name.IsEmpty()) { Line += FString::Printf(TEXT(" \"%s\""), *Node.Name); }
		Out.Add(Line);
		for (int32 C : Node.Children) { DescribeNode(Kind, T, C, Depth + 1, Out); }
	}
}

void RegisterDecisionHandler(EAITreeKind Kind, FAITreeDecisionFn Fn)
{
	check(!DecisionHandler(Kind));
	DecisionHandler(Kind) = MoveTemp(Fn);
}

void RegisterUtilityHandler(EAITreeKind Kind, FAITreeDecisionFn Fn)
{
	check(!UtilityHandler(Kind));
	UtilityHandler(Kind) = MoveTemp(Fn);
}

const TArray<FString>& GetDecisionWhenValues()
{
	static const TArray<FString> Values = { TEXT("Never"), TEXT("HasCandidates"), TEXT("DiplomacyEventOrPeriodic"), TEXT("QueueEmptyOrCityEvent"), TEXT("Periodic"), TEXT("BattleChanged"), TEXT("Idle"), TEXT("EveryFewTurns"), TEXT("HasStory") };
	return Values;
}

void GetDecisions(EAITreeKind Kind, TArray<FDecisionInfo>& Out)
{
	Out.Append(Decisions(Kind));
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
	OutLines.Add(FString::Printf(TEXT("%s (%s)%s"), GetAITreeKindName(Kind), GetAITreeFile(Kind), T.bValid ? TEXT("") : TEXT(" has errors; this tree does not run")));
	for (const FString& E : T.Errors) { OutLines.Add(TEXT("  error: ") + E); }
	if (T.Nodes.Num() > 0) { DescribeNode(Kind, T, 0, 1, OutLines); }
}

void GetLeaves(EAITreeKind Kind, TArray<FLeafInfo>& Out)
{
	for (const TPair<FString, FLeaf>& L : Leaves(Kind)) { Out.Add({ L.Key, L.Value.Type, L.Value.Note.IsEmpty() ? FString() : XWText::Str(*L.Value.Note) }); }
	Out.Sort([](const FLeafInfo& A, const FLeafInfo& B) { return A.Name < B.Name; });
}

} // namespace XWAITree
