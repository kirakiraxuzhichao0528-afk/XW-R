// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Story/StoryTypes.h"

class FXWWorld;

/** 条件求值的结果：角色还没定时是「未定」 */
enum class EStoryTruth : uint8
{
	False = 0,
	True,
	Unknown,
};

/** 求值时角色绑到了谁 */
struct FStoryBinding
{
	/** 角色名 → 人；没绑的角色在条件里算「未定」 */
	TMap<FString, FPersonHandle> Roles;
	/** 主角色名（「本国」= 他的文明） */
	FString MainRole;
};

/**
 * 剧情表（玩家介入 A-3a）：读 `Content/XW/Text/Story/*.json`、校验、热重载（登记为数据表「Story」，开局前的检查与 `XW.Data.Reload` 都会读）；
 * 条件的解析与求值。字段、触发点、Action、后果的名字都在 StoryTable.cpp 里登记，表里写了没登记的名字加载时报错
 */
namespace XWStory
{
	/** `Content/XW/Text/Story/` */
	XWCORE_API FString GetStoryDir();

	/** 重读（文件按名字排序读，确定）。出错写进 OutErrors，有错时整份不换 */
	XWCORE_API bool Reload(TArray<FString>& OutErrors);

	/** 表换过几次（每次成功重读 +1）：缓存了剧情内容的地方（布告视图）看它变了就重建 */
	XWCORE_API int32 GetGeneration();

	/** 第一次用时读 */
	XWCORE_API const TArray<FStoryDef>& GetStories();
	XWCORE_API const FStoryDef* FindStory(const FString& Id);
	XWCORE_API const TArray<FStorySpeaker>& GetSpeakers();
	XWCORE_API const FStorySpeaker* FindSpeaker(const FString& Id);
	/** 某个触发点上的剧情（按表里的先后） */
	XWCORE_API void GetStoriesByTrigger(const FString& Trigger, TArray<const FStoryDef*>& Out);

	XWCORE_API const TArray<FStoryTriggerDef>& GetTriggers();
	/** 登记过的触发点（含「编年史.<种类>」）；没有返回 nullptr */
	XWCORE_API const FStoryTriggerDef* FindTrigger(const FString& Name);

	/** 字段名列表（`XW.Story.List` 打印用）：「名字（人 / 世界，类型，接了没有）」 */
	XWCORE_API void DescribeFields(TArray<FString>& OutLines);

	/**
	 * 求一棵条件树。OutTrace 不空时逐条写下叶子的结果（「✓ / ✗ / ？/ 占位」+ 原文 + 当时的值），缩进表示层次
	 */
	XWCORE_API EStoryTruth Evaluate(const FXWWorld& World, const FStoryCondition& Condition, const FStoryBinding& Binding, TArray<FString>* OutTrace = nullptr);

	/** 这个人能不能演这一段的这个角色位：只绑他一个，别的角色未定 */
	XWCORE_API EStoryTruth CanPlay(const FXWWorld& World, const FStoryDef& Story, const FStoryRole& Role, FPersonHandle Person, TArray<FString>* OutTrace = nullptr);

	/**
	 * 写剧情的人用（`XW.Story.Why`）：一段剧情现在为什么满足 / 不满足。Main 给了就让他演主角色，否则数一数现在有几人能演、按第一个往下看；
	 * 其余「挑」的角色数一数有几人能演（一个人不演两个角色），触发来的写「要等触发」；最后是整段的条件。逐条写出叶子的结果
	 */
	XWCORE_API void Explain(const FXWWorld& World, const FStoryDef& Story, FPersonHandle Main, TArray<FString>& OutLines);

	/** 写剧情的人用（`XW.Story.Check`）：这个人现在能演哪些剧情的哪个角色位（满足的、和还看别的角色的） */
	XWCORE_API void ListRoles(const FXWWorld& World, FPersonHandle Person, TArray<FString>& OutLines);
}
