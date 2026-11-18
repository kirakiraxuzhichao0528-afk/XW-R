// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/ExperienceTypes.h"

class FXWWorld;

/** 经历的数值（`Params.csv` 的 Experience 段） */
struct FExperienceParams
{
	/** 每人每种经历最多留几段：满了丢最旧的，第一段永远留 */
	int32 MaxSegmentsPerKind = 64;
};

/** 一种经历（N18，第一版落地 L8a 起写在人际事件表 `RelationEvents.csv` 里：Kind 写 `Experience.<Id>` 的行，谁记、什么时候记都在那一行） */
struct FExperienceDef
{
	FName Id;
	/** 显示名（文字表 `Experiences.<Id>.Name`） */
	FString Name;
	/** 离这种经历的最后一段不超过几回合就并进去（0 = 从不合并；取这种经历第一行的 MergeTurns） */
	int32 MergeTurns = 0;
};

/**
 * 经历账本（玩家介入 A-3e）：给人记经历。哪件事给谁记由人际事件表决定（N18，L8a 起两张表、两套分发合一：
 * 人际听世界事件、死亡、信号，同一件事先写关系、再记经历；怪物被杀走死亡通知），这里只管种类、合并与段数上限。只记账，不影响规则（规则 AI 挑个人目标时的考量 `Exp.<Id>` 读它，第 112 问甲第 3 条）
 */
namespace XWExperience
{
	XWCORE_API const TArray<FExperienceDef>& GetDefs();
	XWCORE_API const FExperienceDef* FindById(FName Id);
	/** 按显示名找 */
	XWCORE_API const FExperienceDef* FindByName(const FString& Name);

	/** 给一个人记一次（合并、段数上限都在这里）。人际事件表的经历行（L8a）、剧情的后果（A-3g）都走它 */
	XWCORE_API void Record(FXWWorld& World, FPersonHandle Person, const FExperienceDef& Def, FPersonHandle Other, FCityHandle City, FCivilizationHandle Civ);

	/** 一个人的账本写成几行人话（`XW.Person.Exp`） */
	XWCORE_API void Describe(const FXWWorld& World, FPersonHandle Person, TArray<FString>& OutLines);

	/** 这个人算不算「重要的人」（汇总第 20 条甲）：是王、是城主、有官职、主教以上、在编年史里出现过（爵位等 B7 接上再加） */
	XWCORE_API bool IsNotable(const FXWWorld& World, FPersonHandle Person);

	/** 人死之前调（`KillPerson` 最前面）：重要的人把一生记录存进世界的故人一段 */
	XWCORE_API void OnDying(FXWWorld& World, FPersonHandle Person, FName Cause);

	/** 故人（死了的重要的人）的记录；没有返回 nullptr */
	XWCORE_API const FDeceasedRecord* FindDeceased(const FXWWorld& World, FPersonHandle Person);   // 保留：C3 人物面板翻故人

	/** 全世界活着的人按种类合计：总次数、总段数、有过的人数（无头长跑看分布用） */
	XWCORE_API void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines);
}
