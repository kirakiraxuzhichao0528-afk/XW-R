// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 机构（2.0 落地 B7，2026-11-09；世界构造第十一节、D7-1；系统卡 COURT/制度）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 机构表 | `Institutions.csv`：12 阶（四部同一阶）；星上的机构解锁点亮了，下一回合（一年）首都的衙门建成、机构立起来；宫务大臣府开局就立 |
 * | 衙门 | 不占格、不排产（用户 11-08 定不占格；B7 实现时定成随星自动建成，见 2.0落地-B7.md） |
 * | 怎么存 | 一个机构一个关系网络的组织（种类 = 机构 Id，「隶属」本国）；官职是人对这个组织的组织关系（`XWOffices`）。不另存 |
 * | 新旧交替 | 立起来时接替表里 `Replaces` 的旧机构，旧组织结束；旧机构的官由官职那边转到新机构（`XWOffices::TickTurn`，机构不回头调官职） |
 * | 每年办事 | `InstitutionDuties.csv`（B7-4） |
 * | 国策槽、集权 | 立过的机构（含被接替的）各加一份（`PolicySlots`、`CentralizationAdd`）；开局的底数在 Params 的 Regime 段 |
 */
struct FInstitutionDef
{
	FName Id;
	int32 Tier = 1;
	/** 星上的机构解锁 Id（`ProgressTree.json` 里 type Institution） */
	FName Unlock;
	FName Line;
	TArray<FName> Replaces;
	bool bCourtOnly = false;
	int32 PolicySlots = 0;
	float CentralizationAdd = 0.0f;
	TArray<FName> CourtSegments;
	/** 文字表 `Institutions.<Id>.Name` */
	FString DisplayName;
};

namespace XWInstitutions
{
	XWCORE_API const TArray<FInstitutionDef>& GetAll();
	XWCORE_API const FInstitutionDef* Find(FName Id);

	/** 这个机构在本国的组织（关系网络组织 Id）；没立返回 INDEX_NONE */
	XWCORE_API int32 GetOrganization(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	XWCORE_API bool IsFounded(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	/** 立过（现在立着，或被一个立着的机构接替了） */
	XWCORE_API bool WasFounded(const FXWWorld& World, FCivilizationHandle Civ, FName Institution);
	/** 星上的解锁点亮了没有 */
	XWCORE_API bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FInstitutionDef& Def);

	/** 立一个机构（建组织、接替旧机构、记编年史）；已经立了或被接替了返回 false */
	XWCORE_API bool Found(FXWWorld& World, FCivilizationHandle Civ, FName Institution, FName Reason);

	/** 本国的集权：Params 的底数 + 立过的机构各加的 */
	XWCORE_API float GetCentralization(const FXWWorld& World, FCivilizationHandle Civ);
	/** 立过的机构加的国策槽（底数另算） */
	XWCORE_API int32 GetExtraPolicySlots(const FXWWorld& World, FCivilizationHandle Civ);

	/** 每回合：解锁了、没立、没被接替的机构立起来（衙门随星建成）；本国朝廷的组织补上 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
