// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Era.h"
#include "World/Modifiers.h"
#include "World/Placement.h"
#include "World/TileTypes.h"

class FXWWorld;
struct FProductionItem;

/**
 * 构筑神迹（第 6 步 6a 重做，2026-10-22 用户定；系统卡 LAND.Wonders）。
 *
 * | 规则 | 值 |
 * | --- | --- |
 * | 归属 | 每条途径 3 座（远古、古典、蒸汽各一）；只有主神是这条途径的文明能建；每座全世界一座 |
 * | 时代 | 世界到了那座的时代才能建（不看星位图） |
 * | 占格 | 占满一整格：不能工作、改良、放区域、建城 |
 * | 位置 | 离市中心 `SiteRange`（范围表，默认三环）内、本城领土内，外加各自的地形、地貌、起伏要求与位置条件（`XWPlacement`） |
 * | 抢建 | 别城在建的同一座撤下：已投生产力一半留给那城队列的下一项、一半折金币 |
 * | 扩边 | 建成后所在城的领土往外整整扩一圈（挨着领土边缘、没有主的格） |
 * | 作用 | 基本作用 + 按国教现在教义的那一份，都是效果骨架条目，由本模块登记成提供方；城的条目带 `>Civ` 的给本国每座城 |
 *
 * 神迹占哪一格记在 `FWorldMap` 上（`SetConstructedWonder`）；神迹归谁 = 那一格归哪座城。
 */

/** 一座构筑神迹 */
struct FWonderDef
{
	FName Id;
	FString DisplayName;
	/** 哪条途径的（只有主神是这条途径的文明能建） */
	FName Pathway;
	/** 哪个时代的（世界到了才能建） */
	EEra Era = EEra::Ancient;
	float ProductionCost = 0.0f;
	/** 离市中心多远能放（`Ranges.csv` 的 Id） */
	FName SiteRange;
	/** 地形、地貌、起伏要求（空 = 不限） */
	TArray<ETerrainType> Terrains;
	TArray<EFeatureType> Features;
	TArray<EElevationType> Elevations;
	/** 位置条件（`XWPlacement` 写法：挨着市中心、某区域、某资源、某改良，临河、临海……） */
	FPlacementGroups Placement;
	/** 基本作用（效果骨架条目） */
	TArray<FModifierEntry> Effects;
	/** 按国教教义的作用（`WonderDoctrineEffects.csv`：教义 → 条目） */
	TMap<FName, TArray<FModifierEntry>> DoctrineEffects;
	/** 放置要求（给人看的一句话，文字表 `Wonders.<Id>.Placement`） */
	FString PlacementText;
};

enum class EWonderResult : uint8
{
	Ok = 0,
	UnknownWonder,
	InvalidCity,
	WrongPathway,        // 不是本国主神途径的神迹
	EraNotReached,       // 世界还没到这座神迹的时代
	AlreadyBuilt,        // 世界上已经有这一座了
	AlreadyQueued,       // 本城队列里已经有了
	TooFarFromCenter,    // 离市中心超出范围
	NotOwnedByCity,      // 不在本城领土内
	TileOccupied,        // 市中心 / 区域 / 改良 / 天然神迹 / 别的构筑神迹 / 水 / 山 / 孤台
	TerrainNotAllowed,   // 不合这一座的地形、地貌要求

	Num
};

/** 构筑神迹的可调参数（数值在 `Params.csv` 的 Wonder 段） */
struct FWonderParams
{
	/** 被别城抢建时，已投生产力折成金币的比例（其余留给队列下一项；占位） */
	float LostRaceGoldShare;
};

namespace XWWonder
{
	/** 内容表（每条途径 3 座） */
	XWCORE_API const TArray<FWonderDef>& GetAll();
	XWCORE_API const FWonderDef* Find(FName Id);

	XWCORE_API const TCHAR* GetResultName(EWonderResult Result);

	/** 能不能在这座城的这一格建这一座（含途径、时代、唯一、位置、地形；不查队列） */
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

	// 保留：6c 天使晋升（查本国有没有那座构筑神迹）
	/** 这个文明有没有这一座 */
	XWCORE_API bool CivHas(const FXWWorld& World, FCivilizationHandle Civ, FName Id);
}
