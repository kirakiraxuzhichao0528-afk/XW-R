// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/ProjectTypes.h"

class FXWWorld;
struct FCraftOrder;

/**
 * 区域项目的规则（2026-09-26，ER-6-6）。说明见 `World/ProjectTypes.h`。
 */
namespace XWProject
{
	/** 项目内容表（远古：祭祀、秘藏神启） */
	XWCORE_API const TArray<FProjectDef>& GetAll();
	XWCORE_API const FProjectDef* Find(FName Id);

	XWCORE_API const TCHAR* GetResultName(EProjectResult Result);

	/** 能不能在这座城挂这个项目；成功时给出挂在哪个区域上 */
	XWCORE_API EProjectResult CanStart(const FXWWorld& World, FCityHandle City, FName ProjectId,
		FDistrictHandle* OutDistrict = nullptr);

	/** @param Order 打造（结果 Equipment）必须给；别的项目不看 */
	XWCORE_API EProjectResult Start(FXWWorld& World, FCityHandle City, FName ProjectId, const FCraftOrder* Order = nullptr);

	/** 撤下。⚠️ 有结果型撤下时已挂的回合作废，没扣过钱所以不用退 */
	XWCORE_API bool Stop(FXWWorld& World, FCityHandle City, FName ProjectId);

	/** 每回合：持续型换一次、有结果型走一回合；区域或前置建筑没了的项目自动撤下 */
	XWCORE_API void TickProjects(FXWWorld& World);

	/** 有结果型在这座城要挂几回合：表里的回合（凝固理性再加本国的 `CondenseTurns`，L9c 增强挂星），这座城每位 PostCraft 熟手在岗少 `Posts.ProjectTurnsPerAdept`，最少 `Posts.ProjectMinTurns`（L2a-5c） */
	XWCORE_API int32 GetTurns(const FXWWorld& World, FCityHandle City, const FProjectDef& Def);

	/** 这个文明挂这个项目实际要付多少（2026-09-26，ER-6-9 · 用户定） */
	XWCORE_API float GetCostAmount(const FXWWorld& World, FCivilizationHandle Civ, const FProjectDef& Def);

	/** 招叶一次落几处：`Exploration.CondensePieces`（底子 1）+ 点了禁 3「唤叶之仪」的 `LeafCallBonusSites`（2.0 落地 B6-12；原凝固理性一次几件） */
	XWCORE_API int32 GetCondensePieces(const FXWWorld& World, FCivilizationHandle Civ);

	/** 抄录图纸（L9c T1）：这座城能不能抄这一张（本国解开了、不是全局唯一那几级）；挂上与结算都查 */
	XWCORE_API EProjectResult CheckCopy(const FXWWorld& World, FCityHandle City, FName Skill);
}
