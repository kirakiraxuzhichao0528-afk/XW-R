// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 塔罗（第一版落地 L8c5t，2026-10-27 用户定；方案 Plans/方案草稿/神谕-塔罗.md）：
 * 神谕的类是大阿卡纳（`OracleArcana.csv`），办法是小阿卡纳——一道敕令是一张：
 * 花色 = 它花的那类精力（内政星币、外交宝剑、军事权杖、神事圣杯），点数 = 力度，宫廷牌 = 谁去办（敕令表 `Rank`）。
 */
enum class ETarotSuit : uint8 { Wands = 0, Cups, Swords, Pentacles, Num };
XWCORE_API const TCHAR* GetTarotSuitId(ETarotSuit Suit);

/** 王牌 ~ 十是力度，侍从（凡人）、骑士（承办人带队）、王后（近臣）、国王（王亲自）是谁去办 */
enum class ETarotRank : uint8 { Ace = 0, Two, Three, Four, Five, Six, Seven, Eight, Nine, Ten, Page, Knight, Queen, King, Num };
XWCORE_API const TCHAR* GetTarotRankId(ETarotRank Rank);
