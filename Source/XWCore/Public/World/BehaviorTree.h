// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * ============================================================================
 * 规则兜底的行为树（AI 第 g3 步，2026-10-05）
 * ============================================================================
 *
 * 规则兜底的「结构」（先做什么后做什么、哪一步做不做、以后决策点插在哪）从 C++ 搬进 JSON 树，
 * 「每一步里面怎么算」留在 C++ 叶子函数里，数值还在 `AIRules.csv`。
 *
 * | 项 | 定案 |
 * | --- | --- |
 * | 树放哪 | `Content/XW/Data/AI/<文件>.json`，一种身份一棵（见 `EAITreeKind`） |
 * | 格式 | 字段名英文、值中文：`{"Name": "普通人", "Root": {"Type": "选择", "Name": "…", "Children": [{"Type": "动作", "Leaf": "处决"}, …]}}` |
 * | 节点 | 选择：第一个做成的就停；依次：有一个没做成就停；全做：每个都做，有一个做成就算做成；动作 / 条件：注册好的叶子 |
 * | 叶子 | C++ 里注册（`RegisterLeaf`），按树的种类分组：一种树的叶子不能放进别的树 |
 * | 写错了 | 照数据表规矩硬失败：逐条报 Error（文件 · 节点路径），这棵树不跑，不退回代码里的老逻辑 |
 * | 改完 | `XW.Data.Reload` 热重载；`XW.AI.Tree` 打印 |
 * ============================================================================
 */

/** 一棵树给谁用（g3 逐步加：g3a 普通人、g3b 派人、g3c 城主、g3d 王、g3e 交战） */
enum class EAITreeKind : uint8
{
	Person = 0,   // 普通人：地图上的人这回合做什么（`DecidePerson`）
	Dispatch,     // 派人：每个文明这回合派哪些工作、城里的人做什么（`RunPeople` 开头）
	Governor,     // 城主：一座城这回合下什么令（`DecideGovernor`）
	King,         // 王：一个文明这回合下什么令（`DecideKing`）
	Battle,       // 交战：交战中轮到一个人时做什么（`ActInBattle`）

	Num
};

/** 中文名，例如「普通人」 */
XWCORE_API const TCHAR* GetAITreeKindName(EAITreeKind Kind);

/** 树文件，相对 `Content/XW/Data/`，例如 `AI/Person.json` */
XWCORE_API const TCHAR* GetAITreeFile(EAITreeKind Kind);

/** 节点类型 */
enum class EAITreeNodeType : uint8
{
	Selector = 0,   // 选择：从上往下，第一个做成的就停（做成）；都没做成 = 没做成
	Sequence,       // 依次：从上往下，有一个没做成就停（没做成）；都做成 = 做成
	All,            // 全做：每个都做，不管成没成；有一个做成就算做成
	Action,         // 动作：叶子，做一步规则
	Condition,      // 条件：叶子，只判断不动手

	Num
};

/** 中文名：选择 / 依次 / 全做 / 动作 / 条件 */
XWCORE_API const TCHAR* GetAITreeNodeTypeName(EAITreeNodeType Type);

/**
 * 叶子函数。`Context` 是这种树自己的上下文结构（由跑树的那段代码定义、传进来），返回「做成 / 成立」没有。
 * 一种树的叶子只会拿到这种树的上下文，所以叶子里按种类直接转型
 */
using FAITreeLeafFn = TFunction<bool(void* Context)>;

namespace XWAITree
{
	/** 注册一个叶子（静态初始化时调；同一种树里名字不能重复）。`Type` 只能是动作或条件 */
	XWCORE_API void RegisterLeaf(EAITreeKind Kind, const FString& Name, EAITreeNodeType Type, FAITreeLeafFn Fn, const FString& Note);

	/** 跑这种树（第一次用时读文件）。树有错或没读到：什么都不做，返回 false */
	XWCORE_API bool Run(EAITreeKind Kind, void* Context);

	/** 重新读所有树（g4 编辑器保存后热重载用；和 `XW.Data.Reload` 里的「AITree」同一件事）。错误写进 `OutErrors` */
	XWCORE_API void ReloadAll(TArray<FString>& OutErrors);

	/** 这种树读进来了、没有错 */
	XWCORE_API bool IsValid(EAITreeKind Kind);

	/**
	 * 检查一棵树的 JSON（和运行时读树同一套检查；g4 编辑器保存前也用它）：
	 * 节点类型、叶子有没有注册在这种树里、动作 / 条件写反、组合节点没有子节点、叶子带子节点、缺 Root。没错返回 true。
	 * `OutPaths` 给了就逐条记下错误对应的节点路径（和 `OutErrors` 一一对应：`Root`、`Root/2`、`Root/2/1`……，子节点从 1 数；整个文件的错是空串）
	 */
	XWCORE_API bool Validate(EAITreeKind Kind, const TSharedPtr<FJsonObject>& Json, TArray<FString>& OutErrors, TArray<FString>* OutPaths = nullptr);

	/** 把树缩进着写成几行（`XW.AI.Tree` 用）；树有错时写错误 */
	XWCORE_API void Describe(EAITreeKind Kind, TArray<FString>& OutLines);

	/** 这种树注册了哪些叶子：名字、类型、说明（编辑器和文档用） */
	struct FLeafInfo
	{
		FString Name;
		EAITreeNodeType Type = EAITreeNodeType::Action;
		FString Note;
	};
	XWCORE_API void GetLeaves(EAITreeKind Kind, TArray<FLeafInfo>& Out);
}
