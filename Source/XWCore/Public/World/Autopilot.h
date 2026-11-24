// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWWorld;

/**
 * ============================================================================
 * 主角托管长跑（方案 Plans/方案草稿/L8c-规则兜底-完整版.md 第十八节）
 * ============================================================================
 *
 * 只给开发命令 `XW.Sim.Run` 的 `XW.Sim.Autopilot 1`：开局照真开局走到犹格文明（首都建在推荐的第一格），
 * 之后每回合结束前替玩家把主角那一国走一遍——照的是玩家那条路（令以主角的名义、来源「玩家」下：过敕令关卡、判听令）：
 *   · 剧情、开局一律第一项
 *   · 王树、朝廷（外交态度、朱批全部奏章、敕令）照规则兜底；讨价还价照 `King.Bargain` 答
 *   · 犹格文明的人、首都城主、交战照别国跑（`FXWWorld::bRulesRunPlayerCiv`）
 *   · 玩家替身：心声常开、每年看最不信的官的面板、对探索的队伍亲临、对最险的差事拨动命运；每年把例行、表、差事三组交最信任的近臣代批
 *   · 挡回合的玩家事件逐种处理，处理不掉的记「卡住」——这是这一局要找的东西
 * 读数在 `[XW.Auto]`，不进回归基线。
 * ============================================================================
 */
namespace XWAutopilot
{
	/** 开局：在推荐的第一格建首都，打开 `bRulesRunPlayerCiv` 与 `bPlayerStandIn`；成了返回 true */
	XWCORE_API bool Begin(FXWWorld& World);

	/**
	 * 每回合结束前（`AdvanceTurn` 之前）替玩家走一遍。
	 * bInGame：正式游戏里用（主角不亲自操作）。玩家替身那几样主角要折寿的能力不替他用
	 */
	XWCORE_API void RunTurn(FXWWorld& World, bool bInGame = false);
	/** 正式游戏每年替主角办的杂事：选剧情、年头代批、挡回合的玩家事件（饿死选谁、先不管的……）；不走临世、不办突发、不答议和与交易、不补研究，都留给玩家。不看替身开关 */
	XWCORE_API void RunChores(FXWWorld& World);

	/** 跑完打 `[XW.Auto]` 一段 */
	XWCORE_API void Report(const FXWWorld& World);
}
