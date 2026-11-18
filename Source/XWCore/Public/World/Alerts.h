// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 警报（C3 第 9 步，规格-09 T7；只读、按回合现拼、不存档）
 * ============================================================================
 *
 * 常驻层页头下的警报行与各面板的红点同一个来源。一类一行，一行里一件一项（给界面拼句子的参数，规则层不写字）。
 *
 * | 类（Kind） | 色 | 来源 |
 * | --- | --- | --- |
 * | War 交战 | 红 | 与本国 `EDiplomaticState::War` 的文明 |
 * | Siege 城被围 | 红 | 本国城 `SiegeStartTurn` 设着（正在被攻，第 102 问甲） |
 * | Starving 饿死人 | 红 | 本国城 `bStarving`（存粮见底、要饿死一个人） |
 * | ErrandExposed 差事败露 | 红 | 本国在办、`Exposures > 0` 的差事（9-9 甲：都报） |
 * | Volcano 火山活跃 | 红 | 有火山瞭望塔的本国城三格内有活跃的火山（同年报紧急事项） |
 * | OuterOmen 外神征兆 | 红 | `XWOuterGods::GetOmenTile` 有格（下一位外神要落的那一格） |
 * | OracleBacklash 神谕反噬将至 | 红 | `XWOracles::WillBacklash`（9-1 甲） |
 * | Arrears 欠俸 | 金 | 关系网络计数 `Arrears`（人 → 城） |
 * | FactionDiscontent 朋党不满将满 | 金 | 本国派系不满到四等分的最后一档（9-10 甲，同第 14 步 14-2） |
 * | GraftExposed 贪墨被揭发 | 金 | `XWRevenue::GetExposed` > 0 的本国人 |
 * | Captives 俘虏待处置 | 金 | 本国城里关着的人 |
 * | HeadVacant 主事空缺 | 金 | 立了的机构没有主事 |
 * | Outbid 出价被压过 | 金 | 本国人的出价低于同一件的最高价 |
 * | Promotable 可晋升 | 金 | 本国人下一阶的关卡全满足（`XWSequence::GetPromotionGates`，同人物面板「晋升」块）；名单按世界、国、回合缓存 1 秒 |
 */

/** 一件 */
struct FAlertItem
{
	FPersonHandle Person;
	FCityHandle City;
	FCivilizationHandle Civ;
	int32 Errand = INDEX_NONE;
	int32 Org = INDEX_NONE;
	int32 Lot = INDEX_NONE;
	int32 Tile = INDEX_NONE;
	FName Id;
	int32 Count = 0;
	float Amount = 0.0f;
};

/** 一类 */
struct FAlertLine
{
	FName Kind;
	bool bRed = false;
	TArray<FAlertItem> Items;
};

namespace XWAlerts
{
	/** 这一国现在的警报：红在前、金在后（同色照上表次序）；没有的类不出 */
	XWCORE_API void Collect(const FXWWorld& World, FCivilizationHandle Civ, TArray<FAlertLine>& Out);
}
