// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Modifiers.h"

class FXWWorld;

/** 角色词条的数值（`Params.csv` 的 PersonaTags 段；2.0 落地 B3-9，占位） */
struct FPersonaTagParams
{
	/** 三档抽的权重：普通 / 少见 / 稀有（同类梯度平缓，相邻 1.5 倍） */
	float WeightCommon = 2.25f;
	float WeightUncommon = 1.5f;
	float WeightRare = 1.0f;
	/** 随机词条抽几条 */
	int32 RandomCount = 2;
	/** 出身「商人之家」：父或母私囊里的金币过这条线 */
	float RichGold = 300.0f;
};

enum class EPersonaTagKind : uint8 { Origin = 0, Random, Acquired, Num };

/** 一条角色词条（`PersonaTags.csv` 的一行） */
struct FPersonaTagDef
{
	FName Id;
	EPersonaTagKind Kind = EPersonaTagKind::Origin;
	float Weight = 1.0f;
	FName Polarity;
	/** 条件（出身、后天用）：种类 + 参数；`Pending` 是来源还没接 */
	FName Condition;
	FName ConditionArg;
	int32 ConditionCount = 0;
	TArray<FModifierEntry> Effects;
	/** 得到时寿命加减几岁 */
	float Lifespan = 0.0f;
	FString Name;
};

/**
 * 角色词条（2.0 落地 B3-9，世界构造第七节「词条」；卡片 SOCIETY 角色词条）：一个人身上几张短词条，让人一眼读得懂，
 * 也给剧情筛人、规则兜底、大模型当参数。
 *   写入型  12 岁那年（开局就成年的人第一个年头）抽：出身 1 条（读他这时的家庭）+ 随机 2 条；后天的每个年头按经历判，到了就得、一直在。
 *           存在 `FPerson::PersonaTags`，效果走效果骨架（来源「词条」）。
 *   现算型  恩赐、熟手、异化（B3-10）：照旧存在原处，只在面板上当词条显示。
 * 随机走自己的随机流（`EXWRandom::PersonaTags`，排在最后，`C0-04`）。
 */
namespace XWPersonaTags
{
	XWCORE_API const TArray<FPersonaTagDef>& GetAll();
	XWCORE_API const FPersonaTagDef* Find(FName Id);
	XWCORE_API const TCHAR* GetKindId(EPersonaTagKind Kind);

	/** 年头调（在长岁之后）：该抽的抽、后天的判 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 面板上的一条词条（写入型 + 现算型） */
	struct FDisplayedTag
	{
		FName Id;            // 写入型的 Id；现算型写 Adept / Mutation / Boon / Gazed
		FString Name;
		FName Polarity;      // Good / Bad / Mixed
		bool bHidden = false;   // 藏着的（恩赐、被注视）：只有无所不知看得见
	};

	/** 一个人要显示的词条（B3-10）：写入型，加上现算的熟手（某行熟手）、异化、恩赐、被某神注视；`bShowHidden` 关着时不给藏着的 */
	XWCORE_API void GetDisplayed(const FXWWorld& World, FPersonHandle Person, bool bShowHidden, TArray<FDisplayedTag>& Out);

	/** 开发命令用：全世界各条写入型词条有几个人 */
	XWCORE_API void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines);

	/** 给一个人加一条写入型词条（已经有就不加）；寿命效果当场写进折寿。返回加没加 */
	XWCORE_API bool Grant(FXWWorld& World, FPersonHandle Person, FName Tag);
	/** 洗词条（神谕的新道具，内容审核第 3 批）：去掉出身与随机那几条，按 12 岁那套重抽；后天得的不动。没定型的人不洗 */
	XWCORE_API void Reroll(FXWWorld& World, FPersonHandle Person);
	/** 心情加的时候乘多少（内容审核第 6 批）：悲痛乘 1 + (悲痛 + 心情波动)%，愤怒、惊惧乘 1 + 心情波动%；别的 1 */
	XWCORE_API float MoodFactor(const FXWWorld& World, FPersonHandle Person, FName Kind);
}
