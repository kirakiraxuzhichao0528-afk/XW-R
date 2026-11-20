// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Rules.h"

class FXWWorld;

/**
 * 重放（AI 第 g7 步，用户 2026-10-06 定甲）：一局里只有两样东西不能靠「同一个存档再跑一遍」得到——
 * 大模型的回答、玩家下的令；规则、随机流、世界结算都是确定的。所以重放 = 从存档出发，规则照常跑，
 * 每回合交给规则的那份（`FRuleSkip`；第 116 问甲起大模型不再挑决策，这份是空的）从回放日志读，
 * 玩家 / 开发命令（`XW.Cmd`）的令从指令日志读、在那一回合规则跑完之后照原来的先后再下一遍。
 * 只重放指令不行：规则也在掷世界的随机流（城主开国际商路时那一次、宣战时扣不扣使节），不跑规则随机流就错位。
 *
 * 回放日志 `<这一局>.replay.jsonl`（和指令日志放一起，每局都写）：一回合一行 `{"turn":N,"skip":{…}}`。
 * 旧日志 skip 里的 picks、stories、modelStories 读到了不理。
 */
namespace XWReplay
{
	/** 一回合交给规则的那份 → 一行 JSON */
	XWCORE_API FString SkipToJson(const FXWWorld& World, int32 Turn, const FRuleSkip& Skip);

	/** 读回一行；出错写 OutError（指令读不回来、字段缺） */
	XWCORE_API bool SkipFromJson(const FXWWorld& World, const FString& Line, int32& OutTurn, FRuleSkip& Out, FString& OutError);

	/** 指令日志的一行去掉序号（`Seq`：读档后从头数）后的样子，比对两份日志用；读不了原样返回 */
	XWCORE_API FString NormalizeLogLine(const FString& Line);

	/** 指令日志的一行：回合、来源中文名（「玩家」「开发命令」…）、指令 JSON；读不了返回 false */
	XWCORE_API bool ParseLogLine(const FString& Line, int32& OutTurn, FString& OutSource, FString& OutCommandJson);
}
