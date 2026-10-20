// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 领地（骨架-领地，重做落地第 5 步 5-0，2026-10-21 用户定）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 是什么 | 一个组织控制的几座城：关系网络「组织的资产」模块里的「控制」（组织 → 城，标签，记事由） |
 * | 谁写 | 政体、家族等决定谁控制哪座城的系统（封建分封、贵族开城……；5e 起），一律走 `SetControl` |
 * | 谁读 | 规则代码只通过这里查，不自己翻关系簿（`C0-13`）；加成骨架登记了「同属一片领地的城」的查法，条目标「作用到领地」的就铺到整片领地 |
 * | 城没了 | 关系留着（记录），查询跳过不存在的城 |
 */
namespace XWTerritory
{
	/** 组织控制（或不再控制）这座城；事由记进关系网络。组织或城不存在返回 false */
	XWCORE_API bool SetControl(FXWWorld& World, int32 Organization, FCityHandle City, bool bOn, FName Reason);

	/** 这个组织的领地：它控制的、还存在的城（按城的注册序，确定性） */
	XWCORE_API void GetCities(const FXWWorld& World, int32 Organization, TArray<FCityHandle>& Out);

	/** 控制这座城的组织（按组织 Id 序） */
	XWCORE_API void GetControllers(const FXWWorld& World, FCityHandle City, TArray<int32>& Out);

	/** 和这座城同属某片领地的其他城（去重，不含它自己） */
	XWCORE_API void GetSharedTerritory(const FXWWorld& World, FCityHandle City, TArray<FCityHandle>& Out);
}
