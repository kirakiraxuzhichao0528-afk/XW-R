// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphSchema.h"
#include "XWAITreeGraph.generated.h"

/**
 * 可视化行为树的图（AI 第 g4 步）。只在编辑器里用；运行时读的是 JSON（`XWCore` 的 `XWAITree`）。
 *
 * | 类 | 是什么 |
 * | --- | --- |
 * | `UXWAITreeGraph` | 一棵树（记着是哪种树） |
 * | `UXWAITreeGraphNode` | 一个节点：组合节点（选择 / 依次 / 全做）有下方的「子节点」引脚；除根以外都有上方的「父节点」引脚 |
 * | `UXWAITreeGraphSchema` | 连线规则：只能从父节点的下方连到子节点的上方，一个节点只有一个父节点，不能连成环 |
 */

UCLASS()
class UXWAITreeGraph : public UEdGraph
{
	GENERATED_BODY()

public:
	/** 哪种树（`EAITreeKind`） */
	UPROPERTY()
	uint8 Kind = 0;
};

UCLASS()
class UXWAITreeGraphNode : public UEdGraphNode
{
	GENERATED_BODY()

public:
	/** 节点类型（`EAITreeNodeType`） */
	UPROPERTY()
	uint8 NodeType = 0;

	/** 组合节点的名字（可空） */
	UPROPERTY()
	FString NodeName;

	/** 叶子名（动作 / 条件） */
	UPROPERTY()
	FString LeafName;

	/** 决策点名（决策节点，g5a） */
	UPROPERTY()
	FString DecisionName;

	/** 叶子 / 决策点说明（从 `XWCore` 注册表、决策表取，悬停显示） */
	UPROPERTY()
	FString Note;

	/** 是不是根（根没有父节点引脚） */
	UPROPERTY()
	bool bRoot = false;

	/** 在兄弟节点里排第几（从 1 数，按横向位置从左到右；0 = 根或没有父节点） */
	int32 OrderIndex = 0;

	/** 有子节点引脚的：选择 / 依次 / 全做 / 决策 */
	bool IsComposite() const;
	bool IsDecision() const;
	UEdGraphPin* GetParentPin() const;
	UEdGraphPin* GetChildrenPin() const;

	virtual void AllocateDefaultPins() override;
	virtual bool CanUserDeleteNode() const override { return !bRoot; }
	virtual bool CanDuplicateNode() const override { return !bRoot; }   // 根不能复制（g4c）
	/** 组合节点能改名（双击标题）；叶子名就是 C++ 注册名，不改 */
	virtual bool GetCanRenameNode() const override { return IsComposite() && !IsDecision(); }   // 决策节点的名字就是决策点名
	virtual void OnRenameNode(const FString& NewName) override;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;
	virtual FLinearColor GetNodeTitleColor() const override;
};

UCLASS()
class UXWAITreeGraphSchema : public UEdGraphSchema
{
	GENERATED_BODY()

public:
	/** 引脚的种类名（只有一种） */
	static const FName PinCategory;

	virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const override;
	/** 右键菜单：组合（选择 / 依次 / 全做）、动作、条件（这种树注册过的叶子）；从引脚拖出来时只列连得上的 */
	virtual void GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const override;
	virtual FLinearColor GetPinTypeColor(const FEdGraphPinType& PinType) const override { return FLinearColor(0.8f, 0.8f, 0.8f); }
};

/** 右键菜单里「加一个节点」：放到点的位置，从引脚拖出来的就自动连上 */
USTRUCT()
struct FXWAITreeAddNodeAction : public FEdGraphSchemaAction
{
	GENERATED_BODY()

	uint8 NodeType = 0;
	FString LeafName;
	FString DecisionName;
	FString Note;

	FXWAITreeAddNodeAction() {}
	FXWAITreeAddNodeAction(const FText& Category, const FText& Desc, const FText& Tooltip)
		: FEdGraphSchemaAction(Category, Desc, Tooltip, 0) {}

	virtual UEdGraphNode* PerformAction(UEdGraph* ParentGraph, UEdGraphPin* FromPin, const FVector2f& Location, bool bSelectNewNode = true) override;
};

namespace XWAITreeGraph
{
	/** 按横向位置重新给每个组合节点的子节点排序号（从左到右，从 1 数） */
	void RefreshOrder(UXWAITreeGraph& Graph);

	/** 节点的悬停说明：叶子取注册说明，决策点取决策表的说明和允许的动词；这种树里没有就空 */
	FString NoteFor(uint8 Kind, uint8 NodeType, const FString& LeafName, const FString& DecisionName);
}
