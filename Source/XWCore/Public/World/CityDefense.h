// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FBattleResult;

/**
 * ============================================================================
 * ⭐⭐ 城市攻防（L5-2，M7.4）
 * ============================================================================
 *
 * 【⭐⭐ 与文明6 **刻意不同**】（已查证文明6 真规则）
 *
 *   | | 文明6 | ⭐ 本作（用户定） |
 *   | 城池血量 | 固定 200，与守军无关 | ⭐⭐ **就是三个守军的血** |
 *   | 战斗力   | 取自最强单位（可不在场） | ⭐ 实际在守的那几个人 |
 *   | 城墙     | **独立外层血条** 300 | ⭐ 防御加值 + **空城时**的血 |
 *   | 城破     | 城内战斗单位**直接消灭** | ⭐⭐ **跟着城易主，可以被处置** |
 *
 *   ⭐⭐ 偏离都指向同一件事 —— **统一实体**（架构原则 6）：
 *      **城池不是一个有血条的建筑，城池就是一支守军。**
 *      ⚠️ 于是攻城 = **杀穿它的守护者**，而「派谁守城」是个真决策。
 *
 * 【⭐ 两条血，不是一条】（用户定）
 *
 *   ```
 *   有守军  →  打的是**守军的血**（⭐ 城墙给防御加值）
 *   无守军  →  打的是**城墙的血**（⭐ 打光 = 城破，⚠️ 但一个人都没死）
 *   ```
 *
 * 【⭐⭐ 城破之后：**跟着城易主，可以被处置**】（用户定）
 *
 *   ```
 *   城防打光  →  进攻方占**城市中心格**  →  占领全城
 *             →  ⭐ 城里的人（含重伤的守军）**换了主人**
 *             →  ⚠️ 他们仍然是重伤 —— ⭐ 新主人可以救，也可以处决
 *   ```
 *
 *   ⭐⭐ 这一条把两个现成系统缝在了一起：易主用 `ReassignPerson`，
 *      处置用 `XWCombat::Execute` —— ⚠️ 一行新规则都没有发明。
 *   ⭐ 而且它很克苏鲁：**你没被杀死，你换了一个神。**
 *
 * ============================================================================
 */


/** ⭐ 一座城此刻的城防面板 —— ⚠️ 从建筑现算，不缓存 */
struct FCityDefenseStats
{
	/** ⭐ 空城时的最大血量（⚠️ 没有城墙也有兜底值） */
	float MaxWallHealth = 0.0f;

	/** ⭐ 守军吃到的防御加值 */
	float DefenseMultiplier = 1.0f;

	/** ⭐ 最好的那一级城墙叫什么（⏳ 面板用） */
	FName BestWall;

	bool HasWall() const { return !BestWall.IsNone(); }
};


/** ⏳ 城防的可调参数 —— 全是占位数值 */
struct FCityDefenseParams
{
	/**
	 * ⚠️⚠️ **没有城墙的城也有一点血**（用户定：防止被秒占领）。
	 *
	 * ⭐ 没有这一条，一座刚建好的城会被路过的任何人**一击拿下**。
	 */
	float BareCityHealth = 20.0f;

	/** ⭐ 守军名额（⚠️ 与 `TileStackLimit` 同一个数） */
	int32 GarrisonLimit = 3;

	/** ⏳ 城墙每回合自修多少（占位：最大值的比例） */
	float WallRepairRate = 0.02f;

	/** ⭐ 最小版驻防的总开关 */
	bool bAutoGarrison = true;
};


/** ⭐ 一次攻城的结果 */
struct FAssaultResult
{
	bool bResolved = false;

	FCityHandle City;
	int32 AttackerTile = INDEX_NONE;

	/** ⭐⭐ 打的是守军还是城墙 */
	bool bAgainstGarrison = false;

	/** ⚠️ 只在打城墙时有意义 */
	float WallDamage = 0.0f;

	float WallHealthLeft = 0.0f;

	/** ⭐⭐ 城防打光了 —— ⚠️ 这一刻这座城**可以被占领** */
	bool bDefenseBroken = false;

	/** ⭐ 真的占下来了（进攻方站进了中心格） */
	bool bCaptured = false;

	/** ⭐ 这一回合倒下的守军 */
	int32 GarrisonDowned = 0;

	/** ⭐⭐ 这一回合打了几个守军编队（M7.4-R）—— ⚠️ 赢一队才轮到下一队 */
	int32 SquadsFought = 0;

	/**
	 * ⭐⭐⭐ **打平了**（M7.4-R，2026-09-08 用户定）。
	 *
	 * ⚠️ 8 个战斗回合打完，双方都还站着 —— ⭐ 本世界回合到此为止。
	 *    ⭐⭐ AI 可以撤退；⚠️ 还想打，等下一个世界回合（血量往下带）。
	 */
	bool bStalemate = false;
};


/** ⭐ 这一回合城防干了什么 —— ⚠️ 观测层用 */
struct FCityDefenseTurnReport
{
	int32 Assaults = 0;
	int32 CitiesBroken = 0;
	int32 CitiesCaptured = 0;
	int32 GarrisonAssigned = 0;

	/**
	 * ⚠️⚠️ **城防打光了、却走不进中心格**的次数（M8.3 查出来的）。
	 *
	 * ⭐ M7.4 定的是「城防打光 → 占中心格 → 占领全城」，
	 *    ⚠️ 而 `城防被打破` 在 M8.3 之前恒为 0 —— ⭐⭐ 这条路**一次都没跑过**。
	 *    ⚠️ 一跑起来就发现：**中心格上还站着防守方的人**，异文明不能同格。
	 */
	int32 CaptureBlocked = 0;

	/** ⚠️ 进不去的两种含义之一：**格子上还站着人** */
	int32 CaptureBlockedByFoes = 0;

	/** ⚠️ 另一种：**没人可派 / 移动力不够** —— ⭐ 两种要分开数 */
	int32 CaptureBlockedByMove = 0;
	float WallDamage = 0.0f;

	/**
	 * ⭐⭐ **谁被打了**（M8.3 修正）。
	 *
	 * ⚠️⚠️ 上面那些是**全局计数** —— ⭐ M8.2 的战略打分直接读了它们，
	 *    于是「本回合被攻」对所有文明给出同一个值：**隔壁挨打，我也加分**。
	 * ⭐ 效用打分读世界状态时，每一项都要问一句「这是**谁的**状态」。
	 */
	TSet<FCivilizationHandle> AttackedCivs;
	TSet<FCivilizationHandle> BrokenCivs;
	TSet<FCivilizationHandle> CapturedCivs;

	void Reset() { *this = FCityDefenseTurnReport(); }

	/** MF.7 存档：同上，AI 战略层读上一回合这份 */
	friend FArchive& operator<<(FArchive& Ar, FCityDefenseTurnReport& R)
	{
		Ar << R.Assaults << R.CitiesBroken << R.CitiesCaptured
		   << R.GarrisonAssigned << R.CaptureBlocked << R.CaptureBlockedByFoes << R.CaptureBlockedByMove
		   << R.WallDamage;
		XWArchive::SerializeSorted(Ar, R.AttackedCivs);
		XWArchive::SerializeSorted(Ar, R.BrokenCivs);
		XWArchive::SerializeSorted(Ar, R.CapturedCivs);
		return Ar;
	}
};


namespace XWCityDefense
{
	/** ⭐ 这座城此刻的城防面板 —— ⚠️ 从它的建筑现算（取最好的，不累加） */
	XWCORE_API FCityDefenseStats GetStats(const FXWWorld& World, FCityHandle City);

	/** ⭐ 把 `WallHealth` 补齐（⚠️ -1 = 还没初始化） */
	XWCORE_API void EnsureWallHealth(FXWWorld& World, FCityHandle City);

	/** ⭐ 这座城的城防此刻还剩多少（有守军 = 守军的血，无守军 = 城墙的血） */
	XWCORE_API float GetDefenseHealth(const FXWWorld& World, FCityHandle City);

	// --- ⭐ 守军 ---------------------------------------------------------

	/**
	 * ⭐ 把一个人编进守军。
	 * ⚠️ 他必须是**这座城的市民**（用户定：守军是城里的人）。
	 */
	XWCORE_API bool AddToGarrison(FXWWorld& World, FCityHandle City, FPersonHandle Person);

	XWCORE_API bool RemoveFromGarrison(FXWWorld& World, FCityHandle City, FPersonHandle Person);

	/** ⭐ 这座城还站得起来的守军（⚠️ 重伤的不算） */
	XWCORE_API void GetStandingGarrison(const FXWWorld& World, FCityHandle City,
		TArray<FPersonHandle>& Out);

	// --- ⭐⭐ 攻城 -------------------------------------------------------

	/**
	 * ⭐⭐ 从 `AttackerTile` 打这座城。
	 *
	 * ```
	 * 有守军  →  ⭐ 走 M7.3 的演算器，⚠️ 和野外三人编队**没区别**
	 *            （只多了城墙的防御加值）
	 * 无守军  →  ⭐ 打**城墙的血**，⚠️ 打光 = 城破，但一个人都没死
	 * ```
	 */
	XWCORE_API FAssaultResult Assault(FXWWorld& World, int32 AttackerTile,
		FCityHandle City);

	/**
	 * ⭐⭐ 占领这座城（用户定：进攻方占中心格 → 占领全城）。
	 *
	 * ⚠️ 城里的人（**含重伤的守军**）**跟着城易主** ——
	 *    ⭐ 他们仍然是重伤，⚠️ 新主人可以救，也可以 `Execute` 处决。
	 */
	XWCORE_API bool Capture(FXWWorld& World, FCityHandle City,
		FCivilizationHandle NewOwner);

	// --- ⭐ 每回合 -------------------------------------------------------

	/** ⭐ 城墙自修 */
	XWCORE_API void TickWallRepair(FXWWorld& World);

	// ⚠️⚠️ **没有任何东西会往城里派守军** —— ⭐ 长跑里每座城都是空城，
	//    ⚠️ 城防永远只走「城墙的血」那一条分支。🔗 H-53。

	/** ⭐ 这一回合的城防总结算 */
	XWCORE_API void TickCityDefense(FXWWorld& World);
}
