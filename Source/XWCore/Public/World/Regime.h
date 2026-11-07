// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/RegimeTypes.h"

class FXWWorld;

/**
 * ============================================================================
 * 体制的规则（重做落地第 5 步 5b，2026-10-21 用户定；政体卡、宗教体制卡）
 * ============================================================================
 *
 * | 规则 | 内容 |
 * | --- | --- |
 * | 固定一套（2.0 落地 D2-7） | 政体不能选、不能换、没有冷却；表里只留一行，各国都是它（B7 换成机构 12 阶） |
 * | 组织 | 体制的组织（王庭）在文明结算里补建（`EnsureOrganization`），记成关系网络「组织 → 文明」的「隶属」；一国一个 |
 * | 君主 | 坐镇首都：首都城主就是君主（关系网络职守「君主」，由 `XWGovernor` 随首都城主写） |
 */
namespace XWRegime
{
	// --- 表 ---

	XWCORE_API const TArray<FRegimeDef>& GetAll();
	XWCORE_API const FRegimeDef* Find(FName Id);
	/** 这个体制这个座位的职位；没有返回 nullptr */
	/** 这个体制的某个职位；没有返回 nullptr */
	XWCORE_API const FRegimeOfficeDef* FindOffice(FName Regime, FName Office);
	/** 这个体制的全部职位，表序（一级在前） */
	XWCORE_API void GetOffices(FName Regime, TArray<const FRegimeOfficeDef*>& Out);

	// --- 读 ---

	/** 现在的体制：各国都是表里那唯一一套（2.0 落地 D2-7）；文明不存在返回 nullptr */
	XWCORE_API const FRegimeDef* GetCurrent(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind);

	/** 政体维度（第一版落地 L3d-1）：国策槽几个（政体表 + 王庭楼的 `PolicySlots`）、谋划同时能开几个（政体表 + `SchemeSlots`，主角主教以上的那一个在敕令里加）、集权 0 ~ 1；没有政体看 Params */
	XWCORE_API int32 GetPolicySlots(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API int32 GetSchemeSlots(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API float GetCentralization(const FXWWorld& World, FCivilizationHandle Civ);

	/** 这个文明的这种组织（关系网络的组织 Id）；没有返回 INDEX_NONE */
	XWCORE_API int32 GetOrganization(const FXWWorld& World, FCivilizationHandle Civ, FName OrganizationKind);

	/** 这个文明还没有体制的组织就建一个（文明结算里每回合调，2.0 落地 D2-7 起取代「采用体制时建」） */
	XWCORE_API void EnsureOrganization(FXWWorld& World, FCivilizationHandle Civ);
}
