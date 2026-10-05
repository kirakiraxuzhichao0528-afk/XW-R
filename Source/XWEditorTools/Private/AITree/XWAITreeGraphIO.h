// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "World/BehaviorTree.h"

class UXWAITreeGraph;
class UXWAITreeGraphNode;

/** 行为树 JSON 和编辑器里的图互转（AI 第 g4 步） */
namespace XWAITreeGraphIO
{
	/**
	 * 把 `Content/XW/Data/AI/` 里这种树的文件读进图（先清空图）。
	 * 节点都有 `Pos` 就照着摆，有一个没有就整棵自动排版（从上到下，子节点从左到右）。
	 * 树有错也尽量画出来，错误写进 `OutErrors`（和运行时同一套检查）。`OutFile` = 整个文件（保存时保留开头的 Name、Note）。
	 * 读不到文件返回 false
	 */
	bool Load(EAITreeKind Kind, UXWAITreeGraph& Graph, TSharedPtr<FJsonObject>& OutFile, TArray<FString>& OutErrors);

	/**
	 * 图写成文件文本，格式和手写的一样：缩进一个空格，叶子一个占一行，字段顺序 Type / Name / Leaf / Pos / Children。
	 * `File` 提供开头的 Name、Note。`bWithPos` = 写不写节点位置（往返检查时不写）。
	 * 只有一个根、没有悬空节点才写得出来；否则返回空串，错误写进 `OutErrors`（点名是哪几个节点）
	 */
	FString ToText(const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File, bool bWithPos, TArray<FString>& OutErrors);

	/** 检查整张图的结果（g4c 边改边查、标红节点用） */
	struct FCheckResult
	{
		/** 全部错误（底下的列表） */
		TArray<FString> Errors;
		/** 每个节点自己的错误（标红用）：悬空、运行时检查按节点路径对上的 */
		TMap<const UXWAITreeGraphNode*, TArray<FString>> NodeErrors;
	};

	/**
	 * 检查整张图：根要正好一个、没有悬空节点（逐个标出），连在树上的部分写成文本过一遍运行时同一套检查，
	 * 按错误的节点路径（`Root/2/1`）对回节点
	 */
	FCheckResult Check(EAITreeKind Kind, const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File);

	/**
	 * 保存：写成文本 → 再读回来用运行时同一套检查 → 没错才写文件，写完重新读所有树（热重载）。
	 * 有错返回 false、不写文件
	 */
	bool Save(EAITreeKind Kind, const UXWAITreeGraph& Graph, const TSharedPtr<FJsonObject>& File, TArray<FString>& OutErrors);
}
