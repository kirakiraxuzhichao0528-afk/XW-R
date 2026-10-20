// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FActiveProject;

/**
 * ============================================================================
 * 装备打造（ER-6-11c c，规格 08「图纸与打造场所」）
 * ============================================================================
 *
 * 区域项目「打造」（`Projects.csv` 的 Craft，结果 `Equipment`）挂在有打造楼的区域上（远古：英灵场 · 远古密修所）。
 * 挂的时候指定：打哪件、用哪几件安抚物、用哪种奇珍、战略资源用哪几种（空 = 从存量最多的依次扣）。
 *
 *   挂上时检查   图纸已解锁；件数 / 份数够；安抚物最多高出这栋楼的保底**一档**
 *   结算         满回合后一次性扣材料与金币（金币 = 装备表 GoldCost）；不够就等
 *   品级         = 楼的保底档（`MaxCraftTier`，远古密修所 = 普通）。越级只让属性更高，品级不升
 *   越级         每件高出保底一档的安抚物：成功率 −OvertierFailPerPiece，成功时加值 ×(1 + OvertierBonusPerPiece × 件数)
 *   失败         材料与金币全没，安抚物的理性还给犹格
 *   成功         装备进首都库；用掉的安抚物的理性**转进装备**（守恒）；套 = 奇珍所属改良的套
 *   加值         每一维：基础 × 品级倍率 × (1 + 倾向%，只那一维) × 越级奖励 × (1 ± 区间内均匀)，保留一位小数；负的同样算
 * ============================================================================
 */

/** 越级打造的可调参数（数值在 `Params.csv` 的 Crafting 段） */
struct FCraftingParams
{
	float OvertierFailPerPiece;
	float OvertierBonusPerPiece;
	/** 工匠区岗位上有熟手铁匠时，每件越级的失败率乘这个（第 4 步 4d-2，几位熟手不叠加） */
	float AdeptSmithFailFactor;
};

/** 挂「打造」时给的单子（存在 `FActiveProject` 上） */
struct FCraftOrder
{
	FName Equipment;
	TArray<FItemHandle> Appeasements;
	FName Luxury;
	/** 空 = 从存量最多的依次扣 */
	TArray<FName> Strategics;
};

enum class ECraftCheck : uint8
{
	Ok = 0,
	UnknownEquipment,
	NotUnlocked,         // 星位图还没解锁这张图纸
	NoCraftBuilding,     // 这个区域上没有能打造的楼
	WrongAppeasementCount,
	BadAppeasement,      // 不是本文明首都库里的安抚物，或重复
	TierTooHigh,         // 高出保底不止一档
	WrongAppeasementKind, // 安抚物的首项属性对不上装备的属性标签（不看顺序；第 4 步 4c）
	BadLuxury,           // 不是奇珍，或没有套
	NotEnoughLuxury,
	BadStrategic,        // 指定的不是战略资源
	NotEnoughStrategic,
	NoSmith,             // 打造所在的工匠区岗位上没人（第 4 步 4d-2，用户定：打造要有铁匠在岗）

	Num
};

namespace XWCrafting
{
	XWCORE_API const TCHAR* GetCheckName(ECraftCheck Result);

	/** 项目结果 Id（`Projects.csv` 的 ResultId） */
	XWCORE_API extern const FName EquipmentResultId;

	/** 这个区域上的楼能保底打到第几档（0 起：0 = 普通）；不能打造返回 INDEX_NONE */
	XWCORE_API int32 GetBaseTier(const FXWWorld& World, FDistrictHandle District);

	XWCORE_API ECraftCheck Check(const FXWWorld& World, FCityHandle City, FDistrictHandle District, const FCraftOrder& Order);

	/** 这张单子有几件越级安抚物 → 成功率（1 = 必成） */
	XWCORE_API float GetSuccessChance(const FXWWorld& World, FDistrictHandle District, const FCraftOrder& Order);

	/** 打这件要多少金币（装备表 GoldCost） */
	XWCORE_API float GetGoldCost(FName Equipment);

	/**
	 * 结算：材料不够返回 false（等着，不扣）；够了就扣材料、掷成败，返回 true（金币由项目系统扣）。
	 * @param OutMade 成功时新装备的句柄；失败时无效
	 */
	XWCORE_API bool Settle(FXWWorld& World, FCityHandle City, const FActiveProject& Project, FItemHandle& OutMade);
}
