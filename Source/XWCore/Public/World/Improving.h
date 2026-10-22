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
 * 【⭐ 流程】
 *
 *     有人站在领土内的一块地上 → 开工 → ⚠️ **他得一直待在那儿** →
 *     攒够回合数 → 改良设施出现
 *
 * 【⚠️⚠️ 人走了就停，而且进度**留在地块上**】
 *
 *   这是它与生产队列最大的差别：队列的进度属于城市，
 *   而改良的进度属于**那块地**。
 *
 *   ⭐ 于是"派人去建到一半、被打断、后来换个人接着建"是成立的，
 *      而"人带着进度跑到别处去建"不成立。
 *   ⚠️ 后者听起来荒唐，但如果把进度挂在人身上就会自然发生 ——
 *      所以这里刻意挂在地块上。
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

	NotEnoughGold,      // 国库金币不够（玩家介入 A-7b：建一次花 `District.ImprovementGoldCost`）
	WrongDoctrine,      // 教义场所：国教现在的教义不是这一种（第 5 步 5j）
	BadPlacement,       // 位置条件不合（`Placement` 列，5j）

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
	/** 这个文明能不能在这一格建这种改良（不看人；派人找目标格用，`CanStart` 也调它；AI 第 d2 步抽出来） */
	XWCORE_API EImproveResult CanBuildAt(const FXWWorld& World, FCivilizationHandle Civ, int32 TileIndex, FName ImprovementId);

	/** 这一格合不合这种改良的位置条件（`Placement` 列；不看地形、领土、解锁） */
	XWCORE_API bool CheckPlacement(const FXWWorld& World, const FImprovementDef& Def, int32 TileIndex);

	/** 在这一格建这种改良算不算改建（教义场所换成国教现在那种，不花金币，5j） */
	XWCORE_API bool IsDoctrineConversion(const FXWWorld& World, int32 TileIndex, FName ImprovementId);

	/** 建一次改良花多少金币（`District.ImprovementGoldCost`，玩家介入 A-7b） */
	XWCORE_API float GetGoldCost(const FXWWorld& World);

	/** 能不能在这个人脚下开工 —— ⭐ 失败时说得出**具体**哪一条不满足；最后查国库金币够不够（`CanBuildAt` 不查钱，AI 找目标格用它） */
	XWCORE_API EImproveResult CanStart(FPersonHandle Person, FName ImprovementId,
		const FXWWorld& World);

	/** 建改良：瞬间建好（2026-10-04 用户定），建完这个人这回合的移动力用完，所在文明的国库扣 `GetGoldCost`（A-7b） */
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
}
