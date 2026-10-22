// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 教义场所（系统卡 YOG.DoctrineSites；第 5 步 5j，2026-10-22 用户定）
 * ============================================================================
 *
 * 每种教义一栋建筑（圣地的宗教格）、一种改良（`Buildings.csv` 的 `SlotFor`、`Improvements.csv` 的 `Doctrine`）。
 * 能不能建由建筑、改良各自的门槛管（`XWOffices::AllowsSlotBuilding`、`XWImprove::CanBuildAt`）；这里管：
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 引导 | 每年年头：每栋建筑、每个改良（没被破坏的）按自己的 `Nudge` 给所在城里信国教主神的人加一次关系网络数值 |
 * | 改建建筑 | 国教的教义换了：城里那栋别种教义的建筑可以改建成现在那种，不花金币，`Church.SiteConvertTurns` 回合后换好；改好之前旧的照常起作用。AI 自动改 |
 * | 改建改良 | 派人在别种教义的改良上直接建现在那种（`XWImprove`，不花金币） |
 *
 * 不被政体、王与城主、教会回头调用：只由世界的回合、指令、开发命令调。
 */

/** 改建教义建筑的结果 */
enum class EConvertSiteResult : uint8
{
	Ok = 0,
	NoCity,
	NoChurch,           // 还没有国教（或国教还没有派）
	NothingToConvert,   // 这座城没有别种教义的建筑
	AlreadyConverting,  // 已经在改建了

	Num
};

XWCORE_API const TCHAR* GetConvertSiteResultName(EConvertSiteResult Result);

namespace XWDoctrineSites
{
	/** 能不能改建这座城的教义建筑 */
	XWCORE_API EConvertSiteResult CanConvert(const FXWWorld& World, FCityHandle City);

	/** 开始改建：`SiteConvertTurns` 回合后换成国教现在教义的那一栋 */
	XWCORE_API EConvertSiteResult Convert(FXWWorld& World, FCityHandle City);

	/** 每回合：到点的改建换好；AI 的城自动开始改建 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 每年年头：建筑、改良的引导 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 开发命令 `XW.Church.PlaceStats`：每座城每种教义改良现在能建几格（地形与位置都合、不看教义与改良占没占）、按不相邻最多能建几个，末行是各种的平均 */
	XWCORE_API void DescribePlaceStats(const FXWWorld& World, TArray<FString>& OutLines);
}
