// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 单位地块动作（M3.1，2026-09-11）
 * ============================================================================
 *
 * 【⭐⭐ 一个人站在一格上，对这一格做一件事】
 *
 *   ⚠️⚠️ 在此之前这类动作是**各写各的**：采集在 `Gathering`，
 *      改良在 `Improving`，建城在 `FXWWorld::FoundCityAt` ——
 *      ⭐ 三处各有一套"能不能做"的判断，⚠️ 而"这个人现在能做什么"
 *      这个问题**没有任何地方能回答**：面板要列动作、AI 要挑动作，
 *      都只能挨个去问那三个函数，⚠️ 漏问一个就等于那个动作不存在。
 *
 *   ⭐ 用户 2026-09-11 定：「砍伐和采集应该都在一个系统里」。
 *
 * 【⭐ 解锁走树，解锁即全民会】（用户 2026-09-11 定）
 *
 *   > 「可以走按照科技树文化树解锁那一条链条，解锁后，给每个单位都上能力」
 *
 *   ⚠️ 所以这里**不查"这个人会不会"**，只查"这个文明研出来没有" ——
 *      ⭐ 与采集 2026-09-01 那次修订完全同构（那次把按人存的技能改成了树上的解锁）。
 *      ⭐⭐ 好处是概率型的初始化不会再造出"个别种子开局就废"的局面，
 *         而决策回到了树上：先研哪一支是一个真取舍。
 *
 * 【⚠️ 文明6 真数据，2026-09-11 上网查证】
 *
 * ```
 * 砍伐森林   采矿        →  一次性生产力，地块变回基础地形
 * 砍伐雨林   青铜铸造    →  一次性**食物 + 生产力**（基数 50）
 * 排干沼泽   灌溉        →  一次性食物
 * ```
 *
 * 【2026-09-26 用户定（ER-6-8 6-c）】
 *
 *   在哪做：只能在本文明领土内，产出交给这一格所属的城（照文明6；原来是「领土外也能做、交给最近的城」）
 *   代价：  做一次耗尽这个人本回合的移动力；第一版落地 L2a-5b 起开一桩差事（`TileWorkQuick`，一个普通人一回合），
 *           他要待在那一格，办成时才给产出、拿掉地貌或资源（同修改良，见 `Improving`）
 *   收获：  civilopedia「资源」页 —— 收获加成资源 → 移除资源、给格子所属城一次性产出。
 *           本作按资源自己的产出类型给：食物进城、生产力进在建项目、金币进国库；
 *           量与砍伐同一条（文明6 的数值页上没有，未核实）
 *
 *   ⭐ 三者的产出在文明6 里都**随进度递增**（越晚砍给得越多），
 *      ⚠️ 这一条不能省：省了的话"留着以后砍"就永远是错的选择。
 *
 * ⏳ 种树（二代林）在文明6 里由保护主义市政解锁 —— ⭐ **用户定：不做**。
 * ============================================================================
 */

/** 一个人能对脚下这格做的事 */
enum class EUnitAction : uint8
{
	// ⚠️⚠️ 2026-09-22：`Gather`（采集）**整套删除**（用户定「挖宝完全替换采集」）。
	//   ⭐ 它原本是 0 号，⚠️ 删了之后后面每一项的数值都 −1 —— `SaveStateVersion` 已 +1。

	/** ⭐ 砍伐森林 —— 科技树·采矿 */
	ClearWoods = 0,

	/** ⭐ 砍伐雨林 —— 科技树·青铜铸造 */
	ClearRainforest,

	/** ⭐ 排干沼泽 —— 科技树·灌溉 */
	DrainMarsh,

	// --- 收获（2026-09-26，ER-6-8 6-c）：移除加成资源，换一次性产出 ---

	/** 收获铜 —— 星位图·矿业 */
	HarvestCopper,

	/** 收获石材 —— 星位图·垒石 */
	HarvestStone,

	/** 收获农场上的加成资源（小麦 · 稻米 · 玉米）—— 星位图·制陶 */
	HarvestFarmBonus,

	Num
};

/** 动作失败的原因 —— ⭐ 每一条都要能说出人话 */
enum class EUnitActionResult : uint8
{
	Ok = 0,
	InvalidPerson,
	NotOnMap,          // 人还在城里当市民，没站在地图上
	NotUnlocked,       // ⚠️ 这个**文明**还没研出这个动作
	WrongTileHere,     // 脚下这一格没有可做的对象（没林子 / 没沼泽 / 没资源 / 资源还看不见）
	NotInTerritory,    // 不在本文明领土内（2026-09-26 统一照文明6）
	NoMovementLeft,    // 本回合移动力已经用光（做一次耗尽移动力）
	Busy,              // 这个人正在办别的差事（L2a-5b）
	TileBeingWorked,   // 这一格已经有人在做（L2a-5b）

	Num
};

XWCORE_API const TCHAR* GetUnitActionName(EUnitAction Action);
XWCORE_API const TCHAR* GetUnitActionId(EUnitAction Action);   // 英文 Id（日语版 T-1a）
XWCORE_API const TCHAR* GetUnitActionResultName(EUnitActionResult Result);


/** 一次动作实际产生了什么 —— ⭐ 面板与测试要能看见，不能只有"成功了" */
struct FUnitActionOutcome
{
	EUnitActionResult Result = EUnitActionResult::Ok;

	/** ⭐ 收下这笔一次性产出的城 = 这一格所属的城 */
	FCityHandle ReceivingCity;

	float ProductionGranted = 0.0f;
	float FoodGranted = 0.0f;
	/** 金币进文明国库（收获铜、玉米） */
	float GoldGranted = 0.0f;

	bool IsOk() const { return Result == EUnitActionResult::Ok; }
};


/** 单位动作的可调参数。⏳ 数值是占位的，形状照文明6 */
struct FUnitActionParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 UnitAction 段（ER-6-10D D-6），这里只有字段与说明

	/**
	 * ⭐⭐ 一次性产出的**基数**与**每个时代的增量**。
	 *
	 * ⚠️⚠️ 文明6 里砍伐的收益**随进度递增**，这一条必须有 ——
	 *    ⭐ 没有它的话「留着以后再砍」永远是亏的，
	 *       而"什么时候砍"本来是这套动作里唯一的决策。
	 *
	 * ⏳ 具体数值是占位的：文明6 标准速度下雨林基数 50，
	 *    ⚠️ 但那是它自己的生产力量级，直接搬过来不对，等平衡时再校。
	 */
	float ClearBaseYield;

	/**
	 * ⭐ 雨林同时给食物与生产力（文明6 真行为），森林只给生产力。
	 * ⚠️ 这里是雨林那份**食物**占基数的比例。
	 */
	float RainforestFoodShare;

	/** ⭐ 排干沼泽只给食物 */
	float MarshFoodScale;
};


namespace XWUnitAction
{
	/** ⭐ 这个动作挂在树上的解锁 id（`EUnlockType::Other`） */
	XWCORE_API FName GetUnlockId(EUnitAction Action);

	/** ⭐ 这个**文明**研出这个动作没有。⚠️ 不问"这个人会不会" */
	XWCORE_API bool IsUnlocked(EUnitAction Action, FCivilizationHandle Civ,
		const FXWWorld& World);

	/** 这个人现在能不能做这件事 */
	XWCORE_API EUnitActionResult CanDo(FPersonHandle Person, EUnitAction Action,
		const FXWWorld& World);

	/** 这个文明能不能在这一格做这件事（不看人：解锁、领土、脚下有没有对象；差事办成时再查一次） */
	XWCORE_API EUnitActionResult CanDoAt(FCivilizationHandle Civ, int32 TileIndex, EUnitAction Action,
		const FXWWorld& World);

	/**
	 * ⭐⭐ **这个人站在这一格，现在能做哪些事** —— 这一层存在的理由。
	 *
	 * ⚠️ 面板列动作、AI 挑动作都走它，⭐ 于是新增一个动作只要改这个文件。
	 */
	XWCORE_API void GetAvailable(FPersonHandle Person, const FXWWorld& World,
		TArray<EUnitAction>& OutActions);

	/** 开工：开一桩 `TileWorkQuick` 差事、这个人这回合的移动力用完；产出在差事办成时给（这里返回的产出都是 0）。⚠️ 失败时世界不变 */
	XWCORE_API FUnitActionOutcome Perform(FPersonHandle Person, EUnitAction Action,
		FXWWorld& World);

	/** 这一格的森林 / 雨林 / 沼泽当场砍掉，照砍伐给这一格所属的本国城一次性产出（火耕田建在树林上，L9b）；没有这些地貌什么都不做 */
	XWCORE_API FUnitActionOutcome ClearFeatureAt(FXWWorld& World, FCivilizationHandle Civ, int32 TileIndex);
}
