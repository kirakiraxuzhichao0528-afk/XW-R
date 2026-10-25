// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

struct FCivilizationProgress;

class FXWWorld;
struct FImprovementDef;

/**
 * ============================================================================
 * 派人去建改良设施（M5.2）
 * ============================================================================
 *
 * 【⭐ 流程】（第一版落地 L2a-5b，地块经营）
 *
 *     有人站在领土内的一块地上下令 → 付这一档的金币、开一桩差事（`TileWork<档>`）→
 *     ⚠️ **他得一直待在那儿** → 差事办成（按他的力量、耐力推进度）→ 改良设施出现
 *
 *   人离开那一格（或这一格已经建不了）就放弃，钱不退。砍伐、清沼泽、收获走同一套（`TileWorkQuick`，见 `UnitActions`）。
 *
 * 【⭐ 谁能建：文明级解锁】（2026-09-01 用户修订）
 *   通用技能挂在树上，解锁之后**所有人**都会。
 *   ⚠️ 所以这里查的是「这个文明研出这种改良了没有」（EUnlockType::Improvement），
 *      不是「这个人会不会」。
 *
 *   ⚠️⚠️ Improvement 是**最后一条接上的解锁**：
 *      在此之前它和 District/Building/BuildTrack 一样，
 *      在整个代码库里除了取名字之外一次都没被查过。
 * ============================================================================
 */

/** 开工失败的原因 —— ⭐ 每一条都要说得出人话 */
enum class EImproveResult : uint8
{
	Ok = 0,
	InvalidPerson,
	NotOnMap,           // 人不在地图上
	OutsideTerritory,   // ⚠️ 不在自己文明的领土内
	UnknownImprovement, // 没有这种改良设施
	NotUnlocked,        // ⚠️ 这个**文明**还没研出它
	WrongTerrain,       // 地形不对
	AlreadyImproved,    // 这块地已经有改良了
	OccupiedByDistrict, // ⚠️ 这块地上有区域
	TileReserved,       // 这块地排给了在建的区域或构筑神迹（在建占格，2026-10-07）

	NotEnoughGold,      // 国库金币不够（按改良的档，`District.ImprovementGoldTier<档>`）
	WrongDoctrine,      // 教义场所：国教现在的教义不是这一种（第 5 步 5j）
	BadPlacement,       // 位置条件不合（`Placement` 列，5j）
	Busy,               // 这个人正在办别的差事（L2a-5b）
	TileBeingWorked,    // 这一格已经有人在修（L2a-5b）

	Num
};

XWCORE_API const TCHAR* GetImproveResultName(EImproveResult Result);

/** 修复排不进队列的原因（d4-c2） */
enum class ERepairResult : uint8
{
	Ok = 0,
	NoCity,
	NotOwnedByCity,   // 这一格不是这座城的领地
	NotPillaged,      // 这一格没有已破坏的改良
	AlreadyQueued,    // 已经排着修这一格

	Num
};

XWCORE_API const TCHAR* GetRepairResultName(ERepairResult Result);

struct FProductionItem;



namespace XWImprove
{
	/** 把一格的改良标成「已破坏」（产出归零，修一次恢复；怪物、焚炉都调它，2026-10-26 拆环，从怪物挪来）。没有改良或已破坏返回 false */
	XWCORE_API bool Pillage(FXWWorld& World, int32 Tile, FPersonHandle By = FPersonHandle());

	/** 这个文明能不能在这一格建这种改良（不看人；派人找目标格用，`CanStart` 也调它；AI 第 d2 步抽出来） */
	XWCORE_API EImproveResult CanBuildAt(const FXWWorld& World, FCivilizationHandle Civ, int32 TileIndex, FName ImprovementId);

	/** 这一格合不合这种改良的位置条件（`Placement` 列；不看地形、领土、解锁） */
	XWCORE_API bool CheckPlacement(const FXWWorld& World, const FImprovementDef& Def, int32 TileIndex);

	/** 在这一格建这种改良算不算改建（教义场所换成国教现在那种，不花金币，5j） */
	XWCORE_API bool IsDoctrineConversion(const FXWWorld& World, int32 TileIndex, FName ImprovementId);

	/** 派人修这种改良开工时付多少金币（按档，`District.ImprovementGoldTier<档>`；改建教义场所另算不花钱） */
	XWCORE_API float GetGoldCost(const FXWWorld& World, FName ImprovementId);

	/** 这一格有没有人正在修（地块经营的差事还没结束） */
	XWCORE_API bool IsTileBeingWorked(const FXWWorld& World, int32 TileIndex);

	/** 地块经营的差事种类：改良按档 `TileWork1~3`，砍伐、清沼泽、收获 `TileWorkQuick` */
	XWCORE_API FName GetTileWorkKind(int32 Tier);
	XWCORE_API FName GetQuickWorkKind();
	XWCORE_API bool IsTileWorkKind(FName Kind);

	/** 开一桩地块经营的差事（期限 = 默认回合 × `District.TileWorkDeadlineFactor`）；开不了返回 false */
	XWCORE_API bool StartTileWork(FXWWorld& World, FPersonHandle Person, FName Kind, FName Goal);

	/** 每回合（差事推进之前）：修的人离开那一格、或这一格已经建不了的，放弃（钱不退） */
	XWCORE_API void TickTileWorks(FXWWorld& World);

	/** 能不能在这个人脚下开工 —— ⭐ 失败时说得出**具体**哪一条不满足；最后查国库金币够不够（`CanBuildAt` 不查钱，AI 找目标格用它） */
	XWCORE_API EImproveResult CanStart(FPersonHandle Person, FName ImprovementId,
		const FXWWorld& World);

	/** 开工：国库扣 `GetGoldCost`、开一桩 `TileWork<档>` 差事，这个人这回合的移动力用完；差事办成时建好（L2a-5b） */
	XWCORE_API EImproveResult Start(FPersonHandle Person, FName ImprovementId,
		FXWWorld& World);

	/**
	 * ⭐ 这块地**现在**建的是哪一种改良，最自然的选择是什么。
	 *
	 * 有资源就配那个资源的改良；没有资源就看地形能建什么。
	 * ⏳ AI 用；⚠️ 真正的取舍在 M8。
	 */
	XWCORE_API FName SuggestImprovement(int32 TileIndex, const FXWWorld& World,
		const FCivilizationProgress* Viewer = nullptr);

	

	/**
	 * 把修复一块已破坏的改良排进城的生产队列（ER-6-11d d4-c2）：只能修本城领地里的，同一格不能重复排；
	 * 花 `District.ImprovementRepairCost` 生产力（一律 20，占位）。
	 */
	XWCORE_API ERepairResult EnqueueRepair(FXWWorld& World, FCityHandle City, int32 Tile);

	/** 排修复的检查（不改世界；`EnqueueRepair` 先调它，AI 第 b3 步抽出来） */
	XWCORE_API ERepairResult CanEnqueueRepair(const FXWWorld& World, FCityHandle City, int32 Tile);

	/** 这座城修一块改良要多少生产力：`District.ImprovementRepairCost` × (1 + 信条 · 换皮 %)（ER-6-11f b2） */
	XWCORE_API float GetRepairCost(const FXWWorld& World, FCityHandle City);

	/** 修复投满：这一格还归本城、改良还是已破坏就恢复；否则作废（生产力不退）。@return 修好了没有 */
	XWCORE_API bool OnRepairFinished(FXWWorld& World, FCityHandle City, const FProductionItem& Item);

	/**
	 * 别的模块挂进来的两处（神的特色 L9b 登记，改良不回头调它）：改良刚建成（`SetImprovement` 之后）；
	 * 国境外的这一格能不能建这种改良（不在本国领土时问；没登记 = 不能）
	 */
	using FBuiltHook = void (*)(FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FName ImprovementId);
	using FOutsideCheck = bool (*)(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FName ImprovementId);
	XWCORE_API void SetHooks(FBuiltHook OnBuilt, FOutsideCheck CanBuildOutside);
}

/** 在 .cpp 里用：`static FXWImprovementHooksRegistrar GHooks(&OnBuilt, &CanBuildOutside);` */
struct XWCORE_API FXWImprovementHooksRegistrar
{
	FXWImprovementHooksRegistrar(XWImprove::FBuiltHook OnBuilt, XWImprove::FOutsideCheck CanBuildOutside) { XWImprove::SetHooks(OnBuilt, CanBuildOutside); }
};
