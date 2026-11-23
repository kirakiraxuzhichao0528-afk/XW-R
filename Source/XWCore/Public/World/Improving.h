// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

struct FCivilizationProgress;

class FXWWorld;
struct FImprovementDef;

/**
 * ============================================================================
 * 派人去建改良设施
 * ============================================================================
 *
 * 【流程】（地块经营）
 *
 *     有人站在领土内的一块地上下令 → 付金币、开一桩差事（`TileWork`）→
 *     **他得一直待在那儿** → 差事办成（按他的力量、耐力推进度）→ 改良设施出现
 *
 *   人离开那一格（或这一格已经建不了）就放弃，钱不退。砍伐、清沼泽、收获走同一套（`TileWorkQuick`，见 `UnitActions`）。
 *
 * 【谁能建：文明级解锁】
 *   通用技能挂在树上，解锁之后**所有人**都会。
 *   所以这里查的是「这个文明研出这种改良了没有」（EUnlockType::Improvement），
 *      不是「这个人会不会」。
 * ============================================================================
 */

/** 开工失败的原因 —— 每一条都要说得出人话 */
enum class EImproveResult : uint8
{
	Ok = 0,
	InvalidPerson,
	NotOnMap,           // 人不在地图上
	OutsideTerritory,   // 不在自己文明的领土内
	UnknownImprovement, // 没有这种改良设施
	NotUnlocked,        // 这个**文明**还没研出它
	WrongTerrain,       // 地形不对
	AlreadyImproved,    // 这块地已经有改良了
	OccupiedByDistrict, // 这块地上有区域
	TileReserved,       // 这块地排给了在建的区域或构筑神迹（在建占格）

	NotEnoughGold,      // 国库金币不够（一个价，`District.ImprovementGold`）
	BadPlacement,       // 位置条件不合（`Placement` 列）
	Busy,               // 这个人正在办别的差事
	TileBeingWorked,    // 这一格已经有人在修

	Num
};

XWCORE_API const TCHAR* GetImproveResultName(EImproveResult Result);

struct FProductionItem;



namespace XWImprove
{
	/** 把一格的改良标成「已破坏」（产出归零，修一次恢复；怪物、焚炉都调它）。没有改良或已破坏返回 false */
	XWCORE_API bool Pillage(FXWWorld& World, int32 Tile, FPersonHandle By = FPersonHandle());

	/** 这个文明能不能在这一格建这种改良（不看人；派人找目标格用，`CanStart` 也调它） */
	XWCORE_API EImproveResult CanBuildAt(const FXWWorld& World, FCivilizationHandle Civ, int32 TileIndex, FName ImprovementId);

	/** 这一格合不合这种改良的位置条件（`Placement` 列；不看地形、领土、解锁） */
	XWCORE_API bool CheckPlacement(const FXWWorld& World, const FImprovementDef& Def, int32 TileIndex);


	/** 派人修这种改良开工时付多少金币（新修、修复被毁的都是一个价 `District.ImprovementGold`） */
	XWCORE_API float GetGoldCost(const FXWWorld& World, FName ImprovementId);

	/** 这一格有没有人正在修（地块经营的差事还没结束） */
	XWCORE_API bool IsTileBeingWorked(const FXWWorld& World, int32 TileIndex);

	/** 地块经营的差事种类：修改良（新修或修复）`TileWork`，砍伐、清沼泽、收获 `TileWorkQuick` */
	XWCORE_API FName GetTileWorkKind();
	XWCORE_API FName GetQuickWorkKind();
	XWCORE_API bool IsTileWorkKind(FName Kind);

	/** 开一桩地块经营的差事（期限 = 默认回合 × `District.TileWorkDeadlineFactor`）；开不了返回 false */
	XWCORE_API bool StartTileWork(FXWWorld& World, FPersonHandle Person, FName Kind, FName Goal);

	/** 每回合（差事推进之前）：修的人离开那一格、或这一格已经建不了的，放弃（钱不退） */
	XWCORE_API void TickTileWorks(FXWWorld& World);

	/** 能不能在这个人脚下开工 —— 失败时说得出**具体**哪一条不满足；最后查国库金币够不够（`CanBuildAt` 不查钱，AI 找目标格用它） */
	XWCORE_API EImproveResult CanStart(FPersonHandle Person, FName ImprovementId,
		const FXWWorld& World);

	/** 开工：国库扣 `GetGoldCost`、开一桩 `TileWork` 差事，这个人这回合的移动力用完；差事办成时建好 */
	XWCORE_API EImproveResult Start(FPersonHandle Person, FName ImprovementId,
		FXWWorld& World);

	/** 这座城修复一块被毁的改良要多少金币：`District.ImprovementGold`（灾害估赈济也读） */
	XWCORE_API float GetRepairCost(const FXWWorld& World, FCityHandle City);

}
