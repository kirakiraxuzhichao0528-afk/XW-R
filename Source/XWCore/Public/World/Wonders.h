// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/YieldTypes.h"

class FXWWorld;
struct FProductionItem;

/**
 * 构筑神迹（2026-09-26，ER-6-9）—— 文明6 的人造奇观。
 *
 * 「神迹」专指天然奇观（规格 01）；人造的叫构筑神迹（旧 H-130）。规则核对 civilopedia「奇观」概念页：
 *
 * | 规则 | 值 |
 * | --- | --- |
 * | 占格 | 占满一整格：不能工作、不能改良、不能放区域、不能建城；地貌资源原样留 |
 * | 位置 | 市中心 3 格内（六边形格距）、本城领土内，外加各自的地形要求 |
 * | 唯一 | 全世界一座；先建成的得。别城在建的同一座撤下：已投生产力一半留给那城队列的下一项、一半折金币进国库（占位，civilopedia 没给数） |
 * | 扩边 | 建成后本城城界立刻多占 2 格 |
 * | 买 | 不能用金币买（生产队列的购买域本来就不含它） |
 *
 * 神迹占哪一格记在 `FWorldMap` 上（`SetConstructedWonder`）；神迹归谁 = 那一格归哪座城。
 */

/** 一座构筑神迹 */
struct FWonderDef
{
	FName Id;
	FString DisplayName;
	/** 文明6 原名 */
	FString Civ6Name;
	float ProductionCost = 0.0f;
	/** 自带的产出与住房（civilopedia 奇观页「特点」栏）；特殊效果在代码里 */
	FYields Yields;
	float Housing = 0.0f;
	/** 放置要求（给人看的一句话） */
	FString PlacementText;
};

enum class EWonderResult : uint8
{
	Ok = 0,
	UnknownWonder,
	InvalidCity,
	NotUnlocked,
	AlreadyBuilt,        // 世界上已经有这一座了
	AlreadyQueued,       // 本城队列里已经有了
	TooFarFromCenter,    // 离市中心超过 3 格
	NotOwnedByCity,      // 不在本城领土内
	TileOccupied,        // 市中心 / 区域 / 改良 / 天然神迹 / 别的构筑神迹 / 水 / 山 / 孤台
	TerrainNotAllowed,   // 不合这一座的地形要求

	Num
};

/** 构筑神迹的可调参数（数值在 `Params.csv` 的 Wonder 段） */
struct FWonderParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Wonder 段（ER-6-10D D-6），这里只有字段与说明

	/** 市中心几格内能放 */
	int32 MaxDistanceFromCenter;

	/** 建成后本城城界多占几格 */
	int32 BorderTilesOnComplete;

	/** 被别城抢建时，已投生产力折成金币的比例（其余留给队列下一项；civilopedia 没给数，占位） */
	float LostRaceGoldShare;

	/** 巨石阵：皈依神启每回合加的信仰度（没有巨石阵时见 FFaithParams::ConversionFaithPerTurn；重做落地 1h） */
	float StonehengeConversionFaithPerTurn;

	/** 占星台：秘藏神启的价格乘数（便宜 25%） */
	float OracleProjectCostMultiplier;
};

namespace XWWonder
{
	/** 内容表（远古 7 座） */
	XWCORE_API const TArray<FWonderDef>& GetAll();
	XWCORE_API const FWonderDef* Find(FName Id);

	XWCORE_API const TCHAR* GetResultName(EWonderResult Result);

	/** 能不能在这座城的这一格建这一座（含解锁、唯一、位置、地形；不查队列） */
	XWCORE_API EWonderResult CanPlace(const FXWWorld& World, FCityHandle City, FName Id, int32 Tile);

	/** 本城领土里第一个能放的格（按格序）；没有返回 INDEX_NONE */
	XWCORE_API int32 FindPlaceableTile(const FXWWorld& World, FCityHandle City, FName Id);

	/** 排进本城生产队列（指定格） */
	XWCORE_API EWonderResult Enqueue(FXWWorld& World, FCityHandle City, FName Id, int32 Tile);

	/** 排队的检查（不改世界；`Enqueue` 先调它，AI 第 b3 步抽出来）：`CanPlace` + 队列里已经有这座 / 这一格已经排给别的东西 */
	XWCORE_API EWonderResult CanEnqueue(const FXWWorld& World, FCityHandle City, FName Id, int32 Tile);

	/**
	 * 生产队列里一座神迹投满了 —— 由世界层调（生产队列拿不到世界）。
	 * 世界上已经有了 / 格子失效了：按补偿规则退。
	 * @return 真的建成了没有
	 */
	XWCORE_API bool OnProductionFinished(FXWWorld& World, FCityHandle City, const FProductionItem& Item);

	/** 直接建成（测试命令用；照常查 CanPlace，照常撤别城在建的、扩边） */
	XWCORE_API EWonderResult BuildNow(FXWWorld& World, FCityHandle City, FName Id, int32 Tile);

	/** 这一座现在归哪座城（那一格的主人）；没建或那一格没主返回空 */
	XWCORE_API FCityHandle GetOwnerCity(const FXWWorld& World, FName Id);

	/** 这个文明有没有这一座 */
	XWCORE_API bool CivHas(const FXWWorld& World, FCivilizationHandle Civ, FName Id);

	// --- 效果（9-b / 9-c）：各系统来问 ----------------------------------------

	/** 这座城从神迹拿到的产出：神迹自带的 + 工作格上的加成（通天塔沼泽 / 泛滥平原、洗礼池泛滥平原） */
	XWCORE_API FYields GetCityYields(const FXWWorld& World, FCityHandle City);

	/** 这座城从神迹拿到的住房（洗礼池 3 · 悬圃 2 · 月狩祠 3） */
	XWCORE_API float GetCityHousing(const FXWWorld& World, FCityHandle City);

	/** 增长倍率：本文明有悬圃 ×1.15 */
	XWCORE_API float GetGrowthMultiplier(const FXWWorld& World, FCityHandle City);

	/** 这座城从神迹拿到的安宁度：洗礼池本城 +1；月狩祠 4 格内本城的营地 / 牧场 / 种植园各 +1 */
	XWCORE_API float GetCitySerenity(const FXWWorld& World, FCityHandle City);
}
