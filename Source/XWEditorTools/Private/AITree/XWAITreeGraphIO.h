// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/BehaviorTree.h"

class UXWAITreeGraph;

/** 行为树 JSON 和编辑器里的图互转（AI 第 g4 步）。g4a 只有读；写回在 g4b */
namespace XWAITreeGraphIO
{
	/**
	 * 把 `Content/XW/Data/AI/` 里这种树的文件读进图（先清空图）。
	 * 节点都有 `Pos` 就照着摆，有一个没有就整棵自动排版（从上到下，子节点从左到右）。
	 * 树有错也尽量画出来，错误写进 `OutErrors`（和运行时同一套检查）。读不到文件返回 false
	 */
	bool Load(EAITreeKind Kind, UXWAITreeGraph& Graph, TArray<FString>& OutErrors);
}
