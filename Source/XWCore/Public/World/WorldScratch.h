// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/AuthorityScratch.h"
#include "World/BattleLogScratch.h"
#include "World/DevModifierScratch.h"
#include "World/ItemsScratch.h"
#include "World/RulesScratch.h"

/**
 * 世界持有的临时块：各系统跨回合复用、但不进存档的缓存放这里（代码规范 CS-11-01）。
 *
 * 跟着世界走：换一个世界（场景测试一个进程连开很多个）就是一份新的，不会读到上一个世界留下的东西；
 * 读档时整块清空（`FXWWorld::SerializeState`），缓存再按需重建。
 * 缓存自己还要带回合戳或在改动处作废，这一块只管「属于哪个世界」。
 *
 * 加一个系统的缓存：在那个系统旁边建一个小头（`World/<系统>Scratch.h`，只放这个结构，别带重头），
 * 结构名 `F<系统>Scratch`，在下面 include 并加一个成员。成员不进存档、不参与世界比较。
 */
struct FWorldScratch
{
	FAuthorityScratch Authority;
	FBattleLogScratch BattleLog;
	FDevModifierScratch DevModifiers;   // XW.Mod.Add 的调试修改器（开发命令）
	FItemsScratch Items;
	FRulesScratch Rules;
};
