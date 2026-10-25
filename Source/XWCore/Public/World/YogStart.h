// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FPerson;

/** 主角（代行者本人）的固定数据（`Content/XW/Data/Protagonist.json`；玩家介入 A-4a，2026-10-09 用户定：名字先占位「代行者」） */
struct FProtagonistDef
{
	FString Name = TEXT("Protagonist");   // 读表失败时的占位；名字在 Protagonist.json
	EGender Gender = EGender::Male;
	int32 Age = 20;
	float Growth[(int32)EAttribute::Num] = { 3.0f, 3.0f, 3.0f, 3.0f };
	float ReasonCapacity = 2800.0f;
};

/** 开局的数值（`Params.csv` 的 YogStart 段） */
struct FYogStartParams
{
	/** 亚当孕育第一人时给几个候选（用户 2026-10-09 定 3） */
	int32 ChildCandidates = 3;
	/** 选首都时标几个推荐城址（用户 2026-10-09 定 5） */
	int32 RecommendedSites = 5;
	/** 开局宽限（第一版落地 L8a，用户定乙）：前几回合别国不对犹格文明宣战、巢穴的斥候不盯犹格的城 */
	int32 GraceTurns = 20;
};

/** 开局这几步的结果 */
enum class EYogStartResult : uint8
{
	Ok = 0,
	/** 犹格文明已经有了 */
	AlreadyFounded,
	/** 神谱里没有犹格 */
	NoPlayerGod,
	/** 这一格不能建城（同普通建城的判定），或站不了人 */
	BadSite,
	/** 城名是空的 */
	EmptyName,
	/** 还没有犹格文明（先选首都） */
	NoCivilization,
	/** 亚当之子已经生过了 */
	ChildBorn,
	/** 没有这个候选 */
	BadIndex,
	/** 首都旁边找不到能站的空格 */
	NoRoom,
	Num
};

XWCORE_API const TCHAR* GetYogStartResultName(EYogStartResult Result);
XWCORE_API const TCHAR* GetYogStartResultId(EYogStartResult Result);   // 英文 Id（日语版 T-1e）

/**
 * 开局：犹格文明诞生（玩家介入 A-4a，设计见 docs/基地/3-计划/玩法流程.md 第 1 章）。
 *
 * 第一回合、亚当投人之前：玩家选一格建首都 → 主角（代行者）建犹格文明（文明名 = 首都名）、入城，
 * 当场就是王和城主（犹格文明不等律令，用户 2026-10-09 定甲）→ 亚当孕育第一人：按模板「亚当之子」滚几个候选，
 * 玩家选一个（可改名），他站到首都旁边的空格。两个人的理性都从犹格池划走。
 * 候选用按地图种子定的独立随机流，不动世界的随机流；同一张图滚出来的永远一样
 */
namespace XWYogStart
{
	XWCORE_API const FProtagonistDef& GetProtagonist();

	/** 世界里的犹格文明（没有为空） */
	XWCORE_API FCivilizationHandle FindYogCivilization(const FXWWorld& World);

	/**
	 * 这一格为什么不能建首都（玩家介入 A-4c，悬停卡片和点格提示用）；能建返回空。
	 * 和建首都同一套判定（普通建城的合法判定 + 站得住 + 没人），只是把原因说出来
	 */
	XWCORE_API FString WhyNotSite(const FXWWorld& World, int32 Tile);

	/** 建议的城名：犹格那条途径的神话古文明名（同别的文明首都的起名法；玩家可以改） */
	XWCORE_API FString SuggestCityName(const FXWWorld& World);

	/** 能不能在这一格建首都（不改世界） */
	XWCORE_API EYogStartResult CheckFound(const FXWWorld& World, int32 Tile, const FString& CityName);

	/** 建首都：造主角、建犹格文明、主角在这一格建城入城 */
	XWCORE_API EYogStartResult Found(FXWWorld& World, int32 Tile, const FString& CityName, FCivilizationHandle* OutCiv = nullptr);

	/**
	 * 推荐城址：能建首都的格子里按城址分（`XWCivBirth::ScoreCitySite`）从高到低挑，同分按格子序；
	 * 后挑的要离已挑的至少建城最小间距（`MinDistanceBetweenCities`）——不然分数最高的几格总是挨在一起（A-4c 实测）
	 */
	XWCORE_API void RecommendSites(const FXWWorld& World, int32 Count, TArray<int32>& OutTiles);

	/** 亚当之子的候选（还没进世界、没划理性），个数见 `FYogStartParams::ChildCandidates` */
	XWCORE_API void RollChildren(const FXWWorld& World, TArray<FPerson>& Out);

	/** 生下第 Index 个候选（从 0 数）：Name 不空就改名；放到首都旁边的空格，属于犹格文明 */
	XWCORE_API EYogStartResult BirthChild(FXWWorld& World, int32 Index, const FString& Name, FPersonHandle* OutPerson = nullptr);


	/** 亚当给一次孕育机会（这个时代给过就不再给；C-4）。返回给没给 */
	XWCORE_API bool OfferAdamChild(FXWWorld& World, int32 Era);
}
