// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "World/Commands.h"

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
 * | 节点 | 选择：第一个做成的就停；依次：有一个没做成就停；全做：每个都做，有一个做成就算做成；动作 / 条件：注册好的叶子；决策：问大模型的地方（g5），有答案照答案下令，没有就跑下面挂的一个子节点（规则的默认答案） |
 * | 决策点 | 在 `Content/XW/Data/AI/Decisions.csv` 登记（属于哪棵树、名字、允许的动词、给大模型的说明）；一种树的决策点不能放进别的树，同一棵树里一个决策点只出现一次 |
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
XWCORE_API const TCHAR* GetAITreeKindId(EAITreeKind Kind);   // 英文 Id（日语版 T-1a）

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
	Decision,       // 决策：问大模型的地方（g5）；有答案照答案下令，没有就跑下面那一个子节点
	Utility,        // 效用选择（第一版落地 L8c3）：决策点（`AI/Options.csv`）的做法打分、双效用挑一个去做；没有子节点

	Num
};

/** 显示名：选择 / 依次 / 全做 / 动作 / 条件 / 决策 / 效用选择 */
XWCORE_API const TCHAR* GetAITreeNodeTypeName(EAITreeNodeType Type);
XWCORE_API const TCHAR* GetAITreeNodeTypeId(EAITreeNodeType Type);   // 英文 Id（日语版 T-1a）

/**
 * 叶子函数。`Context` 是这种树自己的上下文结构（由跑树的那段代码定义、传进来），返回「做成 / 成立」没有。
 * 一种树的叶子只会拿到这种树的上下文，所以叶子里按种类直接转型
 */
using FAITreeLeafFn = TFunction<bool(void* Context)>;

/**
 * 决策点的答案处理（g5）：这种树跑到决策点时调，`Decision` = 决策点名。这个身份在这个决策点有大模型的答案就照答案下令、返回 true；
 * 没有返回 false（接着跑决策点下面的规则）
 */
using FAITreeDecisionFn = TFunction<bool(void* Context, const FString& Decision)>;

namespace XWAITree
{
	/** 注册一个叶子（静态初始化时调；同一种树里名字不能重复）。`Type` 只能是动作或条件。`Note` 是说明的文字表键（`AITree.<树>.<叶子>`，日语版 T-5e）：登记时文字表还没读，查询时（`GetLeaves`、树的说明）才取文字 */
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

	/** 登记这种树的决策点答案处理（静态初始化时调；一种树一个） */
	XWCORE_API void RegisterDecisionHandler(EAITreeKind Kind, FAITreeDecisionFn Fn);

	// 保留：L8c4 起各棵树用 Utility 节点时登记（L8c3 只建框架）
	/** 登记这种树的「效用选择」处理（L8c3）：`Decision` = 节点写的决策点 Id；挑了一种做法、下了令就返回 true（静态初始化时调；一种树一个） */
	XWCORE_API void RegisterUtilityHandler(EAITreeKind Kind, FAITreeDecisionFn Fn);

	/** 决策表里登记的一个决策点 */
	struct FDecisionInfo
	{
		FString Name;
		/** 允许大模型用的动词 */
		TArray<ECommandVerb> Verbs;
		/** 给大模型的说明 */
		FString Note;
		/**
		 * 什么时候问（g5c 补）：不问（交给规则）/ 有候选就问 / 外交大事或定期 / 队列空或城出事 / 定期（g5d 方针）/ 交战变化（g6a 战术）/ 闲下来（g6b 精英）/ 隔回合问（同一座城隔 LLM.csv「城主隔几回合问」回合问一次，有候选才问）
		 * / 新政令（政体、槽、解锁的政令卡和上次问的时候不一样才问，2026-10-07）。
		 * 后七种由大模型调度（`XW` 的 `FXWModelTurn`）判断；「有候选就问」由出题时有没有候选决定
		 */
		FString When;
	};

	/** 「什么时候问」能填的值 */
	XWCORE_API const TArray<FString>& GetDecisionWhenValues();

	/** 这种树有哪些决策点（`AI/Decisions.csv`，按文件里的顺序） */
	XWCORE_API void GetDecisions(EAITreeKind Kind, TArray<FDecisionInfo>& Out);

	/** 这种树注册了哪些叶子：名字、类型、说明（编辑器和文档用） */
	struct FLeafInfo
	{
		FString Name;
		EAITreeNodeType Type = EAITreeNodeType::Action;
		FString Note;
	};
	XWCORE_API void GetLeaves(EAITreeKind Kind, TArray<FLeafInfo>& Out);
}
