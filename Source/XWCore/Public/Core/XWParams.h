// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 规则数值参数（ER-6-10D D-6，2026-09-27）
 * ============================================================================
 *
 * 各系统的 `F*Params` 结构的数值全在 `Content/XW/Data/Params.csv`：一行一个参数，
 * 栏是 System · Field · Value · Note。⚠️ 结构体里**不写默认值**，表是唯一来源；
 * 表里缺一行、多一行、写错一格，开局检查都会拦下（D-0）。
 *
 * 【谁拿】`FXWWorld` 构造时把每个结构从表里拷一份（`World.CombatParams` 那些），
 *   之后测试 / 命令改的是世界里那一份。`XW.Data.Reload` 之后，**下一局**才用新值。
 *   拿不到世界的地方直接 `XWParams::Get<T>()`。
 *
 * 【不在表里的】运行时开关——能否下水 / 飞行 / 涉水（按人算）、「真开局」——默认值留在代码。
 *   地图生成参数在地图生成页上调，神与途径那一块还没定型，都不在这张表。
 * ============================================================================
 */

/** 逐字段访问一个参数结构：读表和导出共用同一份字段清单 */
class XWCORE_API FXWParamVisitor
{
public:
	virtual ~FXWParamVisitor() = default;

	virtual void Field(const TCHAR* Name, float& Value) = 0;
	virtual void Field(const TCHAR* Name, int32& Value) = 0;
	virtual void Field(const TCHAR* Name, bool& Value) = 0;
	virtual void Field(const TCHAR* Name, FName& Value) = 0;
	virtual void FloatArray(const TCHAR* Name, float* Values, int32 Count) = 0;

	template <int32 N>
	void Field(const TCHAR* Name, float (&Values)[N]) { FloatArray(Name, Values, N); }
};

namespace XWParams
{
	/** 表里读出来的那一份（第一次用时读表）。只对 `ParamsContent.cpp` 里登记过的结构有定义 */
	template <typename T>
	const T& Get();

	/**
	 * 沙盘试数（数值统一调 T2）：重读 `Params.csv`，再按「System.Field → 表里的写法」盖掉几格（数组写 `1|2|3`，开关写 Yes / No）。
	 * 之后新建的世界拷这一份；试完用空表再调一次就回到表里的数。键不存在、值不对都进 OutErrors。
	 */
	XWCORE_API void ReloadWithOverrides(const TMap<FString, FString>& Overrides, TArray<FString>& OutErrors);

}

#define XW_DECLARE_PARAMS(Type) \
	struct Type; \
	namespace XWParams { template <> XWCORE_API const Type& Get<Type>(); }

XW_DECLARE_PARAMS(FCityFoundingParams)
XW_DECLARE_PARAMS(FDistrictParams)
XW_DECLARE_PARAMS(FMovementCostParams)
XW_DECLARE_PARAMS(FRegimeParams)
XW_DECLARE_PARAMS(FVisionParams)
XW_DECLARE_PARAMS(FBorderParams)
XW_DECLARE_PARAMS(FCityGrowthParams)
XW_DECLARE_PARAMS(FCivBirthParams)
XW_DECLARE_PARAMS(FCombatParams)
XW_DECLARE_PARAMS(FLoyaltyParams)
XW_DECLARE_PARAMS(FSerenityParams)
XW_DECLARE_PARAMS(FTradeParams)
XW_DECLARE_PARAMS(FUnitActionParams)
XW_DECLARE_PARAMS(FFallenLeafParams)
XW_DECLARE_PARAMS(FReasonPoolParams)
XW_DECLARE_PARAMS(FWonderParams)
XW_DECLARE_PARAMS(FSkillResearchParams)
XW_DECLARE_PARAMS(FEquipmentParams)
XW_DECLARE_PARAMS(FCraftingParams)
XW_DECLARE_PARAMS(FAppearanceParams)
XW_DECLARE_PARAMS(FMonsterParams)
XW_DECLARE_PARAMS(FFaithParams)
XW_DECLARE_PARAMS(FPromotionParams)
XW_DECLARE_PARAMS(FLandmarkParams)
XW_DECLARE_PARAMS(FExplorationParams)
XW_DECLARE_PARAMS(FPathwayHomeParams)
XW_DECLARE_PARAMS(FNyarParams)
XW_DECLARE_PARAMS(FWarScoreParams)
XW_DECLARE_PARAMS(FDiplomacyParams)
XW_DECLARE_PARAMS(FPersonMovementParams)
XW_DECLARE_PARAMS(FAIParams)
XW_DECLARE_PARAMS(FExperienceParams)
XW_DECLARE_PARAMS(FAgingParams)
XW_DECLARE_PARAMS(FEraParams)
XW_DECLARE_PARAMS(FOuterArrivalParams)
XW_DECLARE_PARAMS(FStarBattleParams)
XW_DECLARE_PARAMS(FExpeditionParams)
XW_DECLARE_PARAMS(FUltimateParams)
XW_DECLARE_PARAMS(FAuthorityParams)
XW_DECLARE_PARAMS(FEdictParams)
XW_DECLARE_PARAMS(FMemorialParams)
XW_DECLARE_PARAMS(FHoldingsParams)
XW_DECLARE_PARAMS(FErrandParams)
XW_DECLARE_PARAMS(FDocumentParams)
XW_DECLARE_PARAMS(FPersonalityParams)
XW_DECLARE_PARAMS(FNetworkParams)
XW_DECLARE_PARAMS(FBondsParams)
XW_DECLARE_PARAMS(FStancesParams)
XW_DECLARE_PARAMS(FFamilyParams)
XW_DECLARE_PARAMS(FGazeParams)
XW_DECLARE_PARAMS(FPostsParams)
XW_DECLARE_PARAMS(FLifeStageParams)
XW_DECLARE_PARAMS(FObedienceParams)
XW_DECLARE_PARAMS(FYogStartParams)
XW_DECLARE_PARAMS(FStoryParams)
XW_DECLARE_PARAMS(FDossierParams)
XW_DECLARE_PARAMS(FYogAbilityParams)
XW_DECLARE_PARAMS(FAdamParams)
