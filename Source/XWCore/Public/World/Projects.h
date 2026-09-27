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
	/** 项目内容表（远古：祭祀、秘藏神谕） */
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

	/**
	 * 皈依神谕（2026-09-26）：研出「ConvertFaithless」的文明，城里**没有信仰**的人在圣地当专家，
	 * 每回合 +1，满 `FProjectParams::ConversionTurnsNeeded` 回合改信本文明的神。
	 * @return 这一回合皈依了几个人
	 */
	XWCORE_API int32 TickConversion(FXWWorld& World);

	/** 这个文明皈依要几回合：有巨石阵用 `FWonderParams::StonehengeConversionTurns`（2026-09-26，ER-6-9 · 用户定） */
	XWCORE_API int32 GetConversionTurnsNeeded(const FXWWorld& World, FCivilizationHandle Civ);

	/** 这个文明挂这个项目实际要付多少：有占星台时秘藏神谕乘 `FWonderParams::OracleProjectCostMultiplier`（2026-09-26，ER-6-9 · 用户定） */
	XWCORE_API float GetCostAmount(const FXWWorld& World, FCivilizationHandle Civ, const FProjectDef& Def);
}
