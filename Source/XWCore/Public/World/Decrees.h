// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Progress/PolicyTypes.h"

class FXWWorld;

/**
 * 神令（玩家介入 E-3a，规格 11「神权政体与神令」，数据在 `Content/XW/Data/DivineDecrees.csv`）。
 *
 * 犹格文明的神权政体用神令取代王令和城令：主角（门之钥，准神位格）颁布，作用于唯一的城和全体国民。
 * 分三类（工农 / 科文 / 秘仪），槽按类给（`FGovernmentDef::SlotCounts`）；效果按**主角**的四维缩放
 * （公式同政令 `XWCombatStats::GetAttributeScale`），主角不在世时不生效。百分比类效果合计封顶 −50%。
 * 解锁挂在星位图节点上（解锁种类「神令」）。插卡走指令「插政令」，免费窗口与换卡花费照政令。
 */

/** 神令按主角哪一维缩放 */
enum class EDecreeScale : uint8 { Strength = 0, Endurance, Intelligence, Average, Num };

XWCORE_API const TCHAR* GetDecreeScaleName(EDecreeScale Scale);
XWCORE_API const TCHAR* GetDecreeScaleId(EDecreeScale Scale);   // 英文 Id（日语版 T-1a）

/** 一张神令（CSV 一行） */
struct FDecreeDef
{
	FName Id;
	FString Name;
	/** 工农 / 科文 / 秘仪 */
	EPolicySlotType Category = EPolicySlotType::Agrarian;
	/** 效果与底数（`|` 分隔可写多个），实际值 = 底数 × 缩放 */
	TArray<FName> Effects;
	TArray<float> Values;
	EDecreeScale ScaleBy = EDecreeScale::Average;
	/** 给人看的一句话（写底数） */
	FString Text;
};

namespace XWDecrees
{
	/** 百分比类效果（名字以 Percent 结尾）的合计下限 */
	constexpr float PercentFloor = -50.0f;

	XWCORE_API const TArray<FDecreeDef>& GetAll();
	/** 按 Id 或名字找 */
	XWCORE_API const FDecreeDef* Find(FName IdOrName);

	/** 这个文明的主角按这一维的缩放；文明没有在世的主角 → 0 */
	XWCORE_API float GetScale(const FXWWorld& World, FCivilizationHandle Civ, EDecreeScale ScaleBy);

	/**
	 * 这个文明插着的神令里带这个效果的合计（底数 × 主角缩放；百分比类封顶 −50%）；没插 → 0。
	 * 效果名：信条已接的那些（CityFood · CityProduction · GrowthFoodPercent …，经 `XWCreeds::GetEffect` 合并，接信条的地方自动带上），
	 * 以及神令自己的：CapitalDivinity 首都 +神性 · BelieverProduction 城里每个信本国主神的市民 +生产力 · BelieverDivinity 同上 +神性 ·
	 * RitualCostPercent 献祭仪式每回合国库神性 ±% · OracleDeadlineBonus 神谕期限 +回合（四舍五入）· OracleRewardPercent 神谕的国库神性与在研推进奖励 ±% ·
	 * AbilityCooldownDelta 主角能力冷却 ±回合（向零取整，冷却最少 1）
	 */
	XWCORE_API float GetEffect(const FXWWorld& World, FCivilizationHandle Civ, FName Effect);

	/** 这座城里信本国主神的市民人数 */
	XWCORE_API int32 CountBelievers(const FXWWorld& World, FCityHandle City);
}
