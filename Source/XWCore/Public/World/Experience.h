// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/ExperienceTypes.h"
#include "World/WorldEvents.h"

class FXWWorld;

/** 经历的数值（`Params.csv` 的 Experience 段） */
struct FExperienceParams
{
	/** 每人每种经历最多留几段：满了丢最旧的，第一段永远留 */
	int32 MaxSegmentsPerKind = 64;
};

/** 经历记在谁身上 */
enum class EExperienceWho : uint8
{
	/** 事件的当事人（`FWorldEvent::Person`） */
	Subject = 0,
	/** 事件的对方（`FWorldEvent::Other`） */
	Other,
	/** 事件那座城里的人（`FWorldEvent::City` 的市民） */
	CityPeople,
};

/** `Experiences.csv` 的一行 */
struct FExperienceDef
{
	FName Id;
	/** 中文名：剧情条件里写这个（`经历.倒下过`） */
	FString Name;
	/** 来源：世界事件；或编年史某类大事（`bChronicle` + `ChronicleKind`）；或怪物被打死（`bMonsterSlain`） */
	EWorldEventKind Event = EWorldEventKind::Attacked;
	bool bChronicle = false;
	uint8 ChronicleKind = 0;
	bool bMonsterSlain = false;
	EExperienceWho Who = EExperienceWho::Subject;
	/** 事件的 Count 要满足的比较（空 = 不看）：`=` `>=` `<=` `>` `<` */
	FString CountOp;
	int32 CountValue = 0;
	/** 离这种经历的最后一段不超过几回合就并进去（0 = 从不合并） */
	int32 MergeTurns = 0;
	/** 合并时还要对方相同 */
	bool bMergeByOther = false;
	FString Note;
};

/**
 * 经历账本（玩家介入 A-3e）：按 `Content/XW/Data/Experiences.csv` 在各个时刻给人记经历。
 * 挂在 `XWEvents::Note` 上（世界事件、编年史大事）和怪物被打死的地方（`XWMonsters::ResolveDeaths`）。只记账，不影响规则
 */
namespace XWExperience
{
	XWCORE_API const TArray<FExperienceDef>& GetDefs();
	XWCORE_API const FExperienceDef* FindById(FName Id);
	/** 按中文名找（剧情条件用） */
	XWCORE_API const FExperienceDef* FindByName(const FString& Name);

	/** 世界事件来了：按表给相关的人记（`XWEvents::Note` 调） */
	XWCORE_API void OnEvent(FXWWorld& World, const FWorldEvent& Event);

	/** 怪物被打死：给出手的人记（`XWMonsters::ResolveDeaths` 调） */
	XWCORE_API void OnMonsterSlain(FXWWorld& World, FPersonHandle Monster, FPersonHandle Killer);

	/** 给一个人记一次（合并、段数上限都在这里）。剧情的后果（A-3g）也走它 */
	XWCORE_API void Record(FXWWorld& World, FPersonHandle Person, const FExperienceDef& Def, FPersonHandle Other, FCityHandle City, FCivilizationHandle Civ);

	/** 一个人的账本写成几行人话（`XW.Person.Exp`） */
	XWCORE_API void Describe(const FXWWorld& World, FPersonHandle Person, TArray<FString>& OutLines);

	/** 全世界活着的人按种类合计：总次数、总段数、有过的人数（无头长跑看分布用） */
	XWCORE_API void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines);
}
