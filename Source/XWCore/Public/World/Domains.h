// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FNeutralSkillDef;

/**
 * ============================================================================
 * 领域（第 4 步 4e-2a，2026-10-20 用户定；规则见术式卡「新设计 · 领域」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 展开 / 收起 | 现算、不存档：槽里放的是领域、人站在地图上、在交战中、交战回合不超过能维持的回合数（`Duration` 与 `Combat.DomainMaxRounds` 取小的，4e-2b2）→ 展开着。进入交战时展开，脱离交战或到回合数收起 |
 * | 范围 | 表里的距离（1 / 2 / 3），以展开的人为中心，按空间骨架的断崖距离 |
 * | 常驻效果 | 加属性、加减伤、改距离、挂在别人身上的触发器：按当前站位实时算（回合开始、每次出手前、展开收起时重算），走出范围就没了 |
 * | 一次性效果 | 带回合数的状态、伤害、恢复等：展开那一刻对范围内施加，照常到期 |
 * | 自己的触发器 | 展开时装上，收起时卸下；触发时按当时的范围挑人 |
 * | 人数 | 原文「N 个友方 / 敌人」一律范围内全部（用户定）：效果执行器挑人时认领域（`XWEffectExec::ResolveTargets`） |
 * | 收起时 | 展开的人挂出去的常驻效果、「叠到收起」的效果、他自己的触发器一起去掉；带回合数的照常到期 |
 * | 几个（第 4 步 4f-3） | 神赐领域（神赐槽）与构筑领域（构筑槽，B 级起、主教以上能装）可以同时有，一人最多 3 个；每个各自展开、各自算回合、各自收起 |
 */
namespace XWDomains
{
	/** 这个人槽里的领域（神赐领域、构筑领域都算；第 4 步 4f-3 起可以有几个），按槽序 */
	XWCORE_API void GetDomainsOf(const FXWWorld& World, FPersonHandle Person, TArray<const FNeutralSkillDef*>& Out);

	/** 这个领域能维持几个交战回合（自带池的 `Duration` 与 `Combat.DomainMaxRounds` 取小的；构筑领域没有 `Duration`；INDEX_NONE = 一直到收起） */
	XWCORE_API int32 GetMaxRounds(const FXWWorld& World, const FNeutralSkillDef& Domain);

	/** 这个人的这个领域现在展开着吗（槽里得有它） */
	XWCORE_API bool IsDeployed(const FXWWorld& World, FPersonHandle Person, FName DomainId);

	/** 回合开始（分战斗区域之前）：交战回合超过能维持回合数的收起，再重算常驻效果 */
	XWCORE_API void BeginRound(FXWWorld& World);

	/** 按现在的站位重算全部常驻效果（每次出手前也叫）；持有人槽里已经没有这个领域的（改信掉阶卸下，4e-3）先收起 */
	XWCORE_API void Refresh(FXWWorld& World);
}
