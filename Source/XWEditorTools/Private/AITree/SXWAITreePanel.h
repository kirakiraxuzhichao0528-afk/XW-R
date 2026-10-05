// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AITree/XWAITreeGraph.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "World/BehaviorTree.h"

class SGraphEditor;
class SBox;
class STextBlock;

/**
 * 「虚无之前：AI 行为树」面板（AI 第 g4 步）。
 * 顶上：选哪棵树、重新读取；中间：图；底下：这棵树的错误（和运行时同一套检查）。g4a 只读，g4b 起能编辑、保存
 */
class SXWAITreePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWAITreePanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	/** 读这种树进图、换上新的图编辑器 */
	void ShowKind(EAITreeKind Kind);

	TSharedRef<SWidget> MakeKindItem(TSharedPtr<int32> Item) const;
	FText GetCurrentKindText() const;

	EAITreeKind Current = EAITreeKind::Person;
	TArray<TSharedPtr<int32>> KindOptions;
	TStrongObjectPtr<UXWAITreeGraph> Graph;
	TSharedPtr<SBox> GraphHost;
	TSharedPtr<SGraphEditor> GraphEditor;
	TSharedPtr<STextBlock> StatusText;
};
