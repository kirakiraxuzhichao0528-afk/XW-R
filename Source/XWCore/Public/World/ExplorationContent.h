// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "Entity/PersonTypes.h"
#include "World/Exploration.h"
#include "World/Errands.h"

/**
 * 探索的内容表（第一版落地 L5d）：模板、章节、选择、奖池。规则在 `World/Exploration`。
 *
 * - `ExploreTemplates.csv`：一套章节一行（种类、配哪座神迹或哪一类、难度、守卫、奖池标签）
 * - `ExploreChapters.csv`：一章一行（第几章、可怕程度、是不是关键处）；文字在文字表 `Explore.Chapter.<模板>.<章>`
 * - `ExploreChoices.csv`：一个选择一行（考哪几项四维、加减、打不打、出现的条件、队长的性格倾向）；文字 `Explore.Choice.<Id>`
 * 奖池用差事骨架的 `RewardPools.csv`（标签 `Explore.<种类>`，按标签抽，`C0-12`）
 * 章节文字是预先写好的占位（公版作品改写），先只写中文（AGENTS 第五节例外）
 */

/** 选择出现的条件（FTL 的蓝色选项）：满足才列出来 */
enum class EExploreCondition : uint8
{
	None = 0,
	Pathway,   // 队里有走这条途径的超凡者（Value = 途径 Id）
	Faith,     // 队里有主信这位神的人（Value = 神的 Id；Site = 在这里低语的那位）
	Gazed,     // 队里有被神注视的人（Value 空 = 哪位都行；Site = 在这里低语的那位）
	Rank,      // 队里有序列到这一阶的人（Value = 序列 Id）
	Axis,      // 队里有性格轴过线的人（Value = 轴 Id，Threshold 正 = 至少，负 = 至多）
	Num
};

XWCORE_API const TCHAR* GetExploreConditionId(EExploreCondition Condition);

struct FExploreTemplateDef
{
	FName Id;
	FString DisplayName;
	EExploreSiteKind Kind = EExploreSiteKind::Wonder;
	/** 神迹：配哪一座（神迹表 Id）或哪一类（ELandmarkClass Id）；空 = 这一种的通用模板 */
	FName Match;
	int32 Difficulty = 1;
	/** 打的章刷哪几种守卫（怪物表 Id；按难度从里面挑档对得上的，没有就挑出没「守卫」那一档的） */
	TArray<FName> Guardians;
	/** 办成后从奖池抽带这个标签的条目 */
	FName RewardTag;
};

struct FExploreChapterDef
{
	FName Template;
	/** 第几章（1 起） */
	int32 Chapter = 1;
	/** 可怕程度 0 ~ 3：读到这一章全队恐惧 + 可怕程度 × DreadTerror */
	int32 Dread = 0;
	/** 关键处：队长递请示，玩家朱批 */
	bool bKey = false;
	FString Text;
};

/** 队长挑选择时看的一项性格倾向（权重 × 他那一项的值，加起来最高的那个选择） */
struct FExploreLean
{
	/** 轴 Id 或性格特质 Id（EPersonalityAxis / EPersonalityTrait） */
	FName Key;
	float Weight = 0.0f;
};

struct FExploreChoiceDef
{
	FName Id;
	FName Template;
	int32 Chapter = 1;
	FString Text;
	/** 不打：判定看队里这几项四维的平均 */
	TArray<EAttribute> Attributes;
	/** 判定加减 */
	float Modifier = 0.0f;
	/** 打：在旁边刷守卫真打，打赢算突破 */
	bool bCombat = false;
	EExploreCondition Condition = EExploreCondition::None;
	FName ConditionValue;
	float Threshold = 0.0f;
	TArray<FExploreLean> Leans;
};

namespace XWExploreContent
{
	XWCORE_API const FExploreTemplateDef* FindTemplate(FName Id);
	/** 这一种、配这个的模板：先找写了这座神迹的，再找写了这一类的，最后用通用的 */
	XWCORE_API const FExploreTemplateDef* PickTemplate(EExploreSiteKind Kind, FName Landmark, FName LandmarkClass, int32 Salt);
	XWCORE_API int32 GetChapterCount(FName Template);
	XWCORE_API const FExploreChapterDef* FindChapter(FName Template, int32 Chapter);
	/** 这一章的全部选择（表序） */
	XWCORE_API void GetChoices(FName Template, int32 Chapter, TArray<const FExploreChoiceDef*>& Out);
	XWCORE_API const FExploreChoiceDef* FindChoice(FName Id);
}
