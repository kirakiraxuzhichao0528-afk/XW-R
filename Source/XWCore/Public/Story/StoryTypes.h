// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * 剧情表的结构（玩家介入 A-3a，2026-10-08 用户定；设计见 docs/基地/3-计划/玩法流程.md 第 17 章）。
 *
 * 一段剧情 = 触发点 + 角色位 + 条件 + 只出一次 / 冷却 + 页（说话人、文字、图）+ 选项（出现条件、跳页、Action、后果）。
 * 表在 `Content/XW/Text/Story/*.json`，一章一个文件；说话人在 `_说话人.json`。文字和规则写在同一份里，世界层读规则、表现层读文字。
 */

/** 剧情的种类：决定表现层怎么显示 */
enum class EStoryKind : uint8
{
	/** 开场页：全屏，图在上文字在下，下一页 / 跳过 */
	Opening = 0,
	/** 顾问：左下角，不挡操作，点「知道了」才收，几条排队 */
	Advisor,
	/** 对话：正中，左边立绘 */
	Dialog,
	/** 布告：世界里发生的事、游戏结束这类提示（只有一页、没有选项和角色；文字里可用 {Subject} {Other} {Count} {Amount} {Turn}） */
	Notice,
	Num
};

XWCORE_API const TCHAR* GetStoryKindName(EStoryKind Kind);
XWCORE_API const TCHAR* GetStoryKindId(EStoryKind Kind);   // 英文 Id（日语版 T-1c）：剧情表里写它

/**
 * 剧情属于哪一层（第一版落地 L8a，剧情三层）：决定讲故事者管不管它。
 * 不写时按种类定：开场页、顾问、布告是提示；对话是碎片
 */
enum class EStoryLayer : uint8
{
	/** 碎片：讲故事者按张力、权重、冷却挑，一回合最多 `FStoryParams::MaxFragmentsPerTurn` 段 */
	Fragment = 0,
	/** 主干：手写的里程碑，靠 `After` 排成里程碑图；条件满足就演，不受讲故事者管 */
	Main,
	/** 提示：顾问、布告、开场与引导；不受讲故事者管 */
	Hint,
	/** 结局：主角死了按死因演（触发点 `Ending`），演完拼本朝史 */
	Ending,
	Num
};

XWCORE_API const TCHAR* GetStoryLayerId(EStoryLayer Layer);

/** 布告弹几次（剧情都是唯一的，一局只发生一次，不用这个；只有布告写 `Once`） */
enum class EStoryOnce : uint8
{
	/** 不限 */
	None = 0,
	/** 一局一次 */
	PerGame,
	Num
};

XWCORE_API const TCHAR* GetStoryOnceName(EStoryOnce Once);
XWCORE_API const TCHAR* GetStoryOnceId(EStoryOnce Once);   // 英文 Id（日语版 T-1c）

/** 角色位的人从哪来 */
enum class EStoryRoleSource : uint8
{
	/** 触发的当事人 */
	Trigger = 0,
	/** 触发的对方（救他的人、打倒他的人……） */
	TriggerOther,
	/** 从世界里挑：满足条件的人里抽一个 */
	Pick,
	/** 接前面某段剧情里演某个角色的人：`剧情.<Id>.<角色>`（序列剧情，A-3f1） */
	Story,
	Num
};

XWCORE_API const TCHAR* GetStoryRoleSourceName(EStoryRoleSource Source);
XWCORE_API const TCHAR* GetStoryRoleSourceId(EStoryRoleSource Source);   // 英文 Id（日语版 T-1c）

/** 接过来的人不在了（死了、成了怪物）怎么办：按这段剧情的性质写在角色位上 */
enum class EStoryIfGone : uint8
{
	/** 这段就不发生（默认，个人剧情） */
	Skip = 0,
	/** 从他当时所在的文明里另挑一个能演的（文明级剧情） */
	SameCiv,
	/** 从全世界另挑一个能演的 */
	Anyone,
	Num
};

XWCORE_API const TCHAR* GetStoryIfGoneName(EStoryIfGone IfGone);
XWCORE_API const TCHAR* GetStoryIfGoneId(EStoryIfGone IfGone);   // 英文 Id（日语版 T-1c）

/** 条件树的节点 */
enum class EStoryLogic : uint8
{
	/** 全部成立（空 = 成立） */
	All = 0,
	/** 任一成立 */
	Any,
	/** 唯一的子节点不成立 */
	Not,
	/** 一行「谁.字段 比较 值」 */
	Leaf,
};

/** 比较 */
enum class EStoryCompare : uint8
{
	/** 只写了字段：是（数值非 0） */
	None = 0,
	Eq,
	Ne,
	Ge,
	Le,
	Gt,
	Lt,
	/** 含（列表类字段） */
	Contains,
};

XWCORE_API const TCHAR* GetStoryCompareText(EStoryCompare Compare);

/** 字段值的类型：决定能用哪些比较、右边的字面值怎么读 */
enum class EStoryValueType : uint8
{
	/** 数（四维、年龄、神性……） */
	Number = 0,
	/** 序列：按档比大小，字面值写序列名（凡人、初阶非凡者……） */
	Rank,
	/** 文字：只能 == / != */
	Text,
	/** 是 / 否 */
	Bool,
	/** 文明：字面值写「本国」（主角色的文明）、「犹格文明」或文明名 */
	Civilization,
	/** 列表：只能「含」 */
	List,
};

/** 条件一边：`谁.字段[.参数]`，或一个字面值 */
struct FStoryOperand
{
	/** 是「谁.字段」（否则是字面值） */
	bool bField = false;
	/** 角色名，或「世界」 */
	FString Who;
	/** 登记的字段名 */
	FString Field;
	/** 带参数的字段的参数（`经历.倒下过` 的「倒下过」） */
	FString Param;
	/** 字面值原文 */
	FString Literal;
};

/** 条件树 */
struct FStoryCondition
{
	EStoryLogic Logic = EStoryLogic::All;
	TArray<FStoryCondition> Children;

	/** 叶子：原文（报错、解释用） */
	FString Text;
	FStoryOperand Left;
	EStoryCompare Compare = EStoryCompare::None;
	FStoryOperand Right;

	/** 没写条件（= 成立） */
	bool IsEmpty() const { return Logic == EStoryLogic::All && Children.Num() == 0; }
};

/** 角色位 */
struct FStoryRole
{
	FString Name;
	EStoryRoleSource Source = EStoryRoleSource::Pick;
	/** Source = Story：接哪段剧情的哪个角色 */
	FString SourceStory;
	FString SourceRole;
	EStoryIfGone IfGone = EStoryIfGone::Skip;
	FStoryCondition Condition;
};

/** 一条后果：`谁.后果名 参数…`（执行在 A-3g） */
struct FStoryEffect
{
	FString Text;
	FString Who;
	FString Name;
	TArray<FString> Args;
};

/** 选项 */
struct FStoryOption
{
	FString Text;
	/** 出现条件（空 = 总出现） */
	FStoryCondition Condition;
	/** 跳到本段的哪一页（页 Id；空 = 不跳） */
	FString Goto;
	/** 交给表现层办的事（关闭、跳过开场、打开捏人界面……；空 = 无） */
	FString Action;
	TArray<FStoryEffect> Effects;
	/**
	 * 别国（AI）走剧情时这个选项的权（第 112 问甲第 5 条，照 CK3 事件选项的 ai_chance）：权 = AIWeight × 各条考量（`AI/Considerations.csv`）相乘；
	 * 考量的「他」是剧情的主角色，候选对象是第二个绑上的角色（没有就不带对象）。一页里只要有一个看得见的选项写了这两栏之一，
	 * AI 就在看得见的选项里按权抽（去掉低于最好那个 KeepRatio 的）；都没写照旧取第一个看得见的。玩家的剧情不读它们。
	 * 剧情表里可选两栏，例：
	 *   { "Text": "...", "Goto": "Revenge", "AIWeight": 2, "AIConsiders": ["Goal.Vengeance", "Goal.Anger"] }
	 */
	float AIWeight = 1.0f;
	TArray<FName> AIConsiders;
	/** 写了 AIWeight 或 AIConsiders */
	bool bAIWeighted = false;
};

/** 一页 */
struct FStoryPage
{
	/** 页 Id（选项跳页用；可空） */
	FString Id;
	/** 说话人：角色名，或 `_说话人.json` 里的 Id；空 = 旁白 */
	FString Speaker;
	FString Text;
	/** 图：相对 `Content/XW/Text/Story/` 的路径；空 = 没图 */
	FString Image;
	TArray<FStoryOption> Options;
};

/** 一段剧情 */
struct FStoryDef
{
	FString Id;
	/** 来自哪个文件（报错用） */
	FString File;
	EStoryKind Kind = EStoryKind::Dialog;
	/** 触发点（登记过的名字，或「编年史.<种类>」） */
	FString Trigger;
	/** 角色位，按表里的先后；第一个是主角色 */
	TArray<FStoryRole> Roles;
	FStoryCondition Condition;
	/** 前置（`After`）：「A」= A 发生过，「A.2」= A 第一次抉择选了第 2 项；已并进 `Condition`，这里留原文给人看 */
	TArray<FString> After;
	/** 布告弹几次（剧情一局只发生一次，不看它） */
	EStoryOnce Once = EStoryOnce::None;
	/** 一句话摘要（记录、日志页签、报纸用；可空 = 用第一页的文字）；可以写 `{谁.字段}` */
	FString Summary;
	/** 属于新手指引：指引关掉时不出现 */
	bool bTutorial = false;
	/** 布告的轻重：弹窗 / 一行 / 只进日志（只有布告用） */
	FString Level;
	/** 标题（布告弹窗的标题；可空） */
	FString Title;
	TArray<FStoryPage> Pages;
	/** 哪一层（L8a） */
	EStoryLayer Layer = EStoryLayer::Fragment;
	/** 碎片的类（同一类有冷却 `FStoryParams::CategoryCooldown`；空 = 不算冷却） */
	FString Category;
	/** 碎片的权重（讲故事者在满足条件、方向对的里面按它抽；默认 1） */
	float Weight = 1.0f;
	/** 碎片的张力 −2 ~ +2：坏事加压、好事放松（讲故事者按它和节奏曲线挑） */
	int32 Tension = 0;

	const FStoryRole* FindRole(const FString& Name) const { return Roles.FindByPredicate([&Name](const FStoryRole& R) { return R.Name == Name; }); }
};

/** 说话人 */
struct FStorySpeaker
{
	FString Id;
	FString Name;
	/** 立绘：相对 `Content/XW/Text/Story/` 的路径；空 = 名字牌 */
	FString Portrait;
};

/** 登记的触发点 */
struct FStoryTriggerDef
{
	FString Name;
	/** 由世界层报（否则由表现层报，不改世界） */
	bool bWorld = true;
	/** 有当事人（角色位能写「触发」） */
	bool bSubject = false;
	/** 有对方（角色位能写「触发.对方」） */
	bool bOther = false;
	FString Note;
};
