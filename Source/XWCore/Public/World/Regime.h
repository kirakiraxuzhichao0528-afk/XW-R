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
 * | 解锁 | 星位图有节点解锁它就要研完那个节点；没有节点提到的按时代开放（世界到了它的时代） |
 * | 同一脉 | 直接换 |
 * | 换到另一脉 | 先换成那一脉的入口（`bEntry`），满冷却才能换成那一脉的别的 |
 * | 冷却（用户定甲 + 乙） | 换体制后 `SwitchCooldownTurns` 回合内不能再换、这一种体制的加成停掉；初次采用不算 |
 * | 组织 | 采用时建体制的组织（元老院、王庭、神选者会……），记成关系网络「组织 → 文明」的「隶属」；同种组织一国一个，换体制时延续 |
 * | 君主 | 坐镇首都：首都城主就是君主（关系网络职守「君主」，由 `XWGovernor` 随首都城主写） |
 * | AI | 新体制可选时按君主的四维与性格打分（`AIRules.csv` 的 RegimeLean）；只换到更晚时代的体制，没有就留着。圣训与国策由王树的决策点挑（规则兜底按 `AIWeight`，5c、L3d-2） |
 * | 圣训的加成 | 选了的那几条的 `Effects` 由这里登记成效果骨架的提供方，给本文明的格、城、文明、人（5c）；方略 L3d-2 起并进国策（`World/Policies`） |
 * | 玩家 | 第一个解锁的体制自动换上，以后玩家用指令「换体制」自己换 |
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
	// 保留：5d 方略页列出可选的方略与教义
	XWCORE_API const TArray<FRegimeMethodDef>& GetMethods();
	XWCORE_API const FRegimeMethodDef* FindMethod(FName Id);

	// --- 读 ---

	/** 现在的体制（冷却中也算）；没有返回 nullptr */
	XWCORE_API const FRegimeDef* GetCurrent(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind);

	/** 换体制的冷却还剩几回合（0 = 没在冷却） */
	XWCORE_API int32 GetCooldownLeft(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind);

	/** 加成生效的体制：冷却中返回 nullptr（加成停掉） */
	XWCORE_API const FRegimeDef* GetActive(const FXWWorld& World, FCivilizationHandle Civ, ERegimeKind Kind);

	/** 政体维度（第一版落地 L3d-1）：国策槽几个（政体表 + 王庭楼的 `PolicySlots`）、谋划同时能开几个（政体表 + `SchemeSlots`，主角主教以上的那一个在敕令里加）、集权 0 ~ 1；没有政体看 Params */
	XWCORE_API int32 GetPolicySlots(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API int32 GetSchemeSlots(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API float GetCentralization(const FXWWorld& World, FCivilizationHandle Civ);

	/** 政体不许再建新城（禅让制：开国首都以外不能新建，换政体冷却里照样不许；5d-1） */
	XWCORE_API bool ForbidsNewCity(const FXWWorld& World, FCivilizationHandle Civ);

	/** 建新城时政体送的楼（长老议事制：旧日方尖碑，本国主神有替换的给替换的；冷却里不送）；没有返回 NAME_None */
	XWCORE_API FName GetNewCityBuilding(const FXWWorld& World, FCivilizationHandle Civ);


	/** 这个文明解锁了它没有（解锁它的星点亮了没有，L2a） */
	XWCORE_API bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Def);

	/** 这个文明的这种组织（关系网络的组织 Id）；没有返回 INDEX_NONE */
	XWCORE_API int32 GetOrganization(const FXWWorld& World, FCivilizationHandle Civ, FName OrganizationKind);

	// --- 换 ---

	XWCORE_API ERegimeChangeResult CanAdopt(const FXWWorld& World, FCivilizationHandle Civ, FName Id);

	/** 换成这个体制：记冷却、建组织；不收费（用户定甲 + 乙：代价是冷却里加成停掉） */
	XWCORE_API ERegimeChangeResult Adopt(FXWWorld& World, FCivilizationHandle Civ, FName Id);

	// --- 方略与教义 ---

	/** 能不能选这条：有这一种体制、体制与主神的途径对得上、世界到了它的时代；同组空着，或选过的那条是更早时代的 */
	XWCORE_API ERegimeMethodResult CanChooseMethod(const FXWWorld& World, FCivilizationHandle Civ, FName Method);
	/** 选定（同组同时代原来那条换掉） */
	XWCORE_API ERegimeMethodResult ChooseMethod(FXWWorld& World, FCivilizationHandle Civ, FName Method);
	/** 这一条所在的组（同种类、同时代）这个文明选了哪条；没选返回 nullptr */
	XWCORE_API const FRegimeMethodDef* GetChosenInGroup(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeMethodDef& Method);
	/** 文明主神的途径；没有主神返回 NAME_None */
	XWCORE_API FName GetGodPathwayOf(const FXWWorld& World, FCivilizationHandle Civ);

	// --- AI ---

	/** AI 给这个体制打的分：君主（律令前是首都的开国者）的四维、性格 × `AIRules.csv` 的 RegimeLean 权重 */
	XWCORE_API float ScoreForAI(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Def);
	/** 规则兜底登记的加减分（第一版落地 L8c5：不能新建城的政体按王的野心、胆量扣分，B1）；政体不回头调规则兜底 */
	using FAIScoreAdjust = float (*)(const FXWWorld& World, FCivilizationHandle Civ, const FRegimeDef& Def);
	XWCORE_API void SetAIScoreAdjust(FAIScoreAdjust Adjust);

	/**
	 * 研究结算之后调：AI 的文明按分挑体制（方略与教义归王树，5c）；
	 * 玩家的文明只在这一种还空着时自动换上第一个解锁的（以后由玩家自己换）。
	 * @return 这一回合换了几种体制
	 */
	XWCORE_API int32 TickChoices(FXWWorld& World, FCivilizationHandle Civ);
}
