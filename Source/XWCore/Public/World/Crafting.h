// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/EquipmentTypes.h"

class FXWWorld;
struct FActiveProject;
struct FItemLocation;

/**
 * ============================================================================
 * 装备打造（ER-6-11c c；装备重核 6g-1，2026-10-22 用户定）
 * ============================================================================
 *
 * 区域项目「打造」（`Projects.csv` 的 Craft，结果 `Equipment`）挂在能打造的楼上（效果「能打造」`Craft`：工匠区的铁匠铺一类）。
 * 挂的时候指定：打哪件、用哪几件安抚物、用哪种奇珍、战略资源用哪几种（空 = 从存量最多的依次扣）。
 *
 *   挂上时检查   图纸已解锁；铁匠在岗；件数 / 份数够；安抚物的首项属性对上装备的标签；**两件安抚物同在一档**
 *   结算         满回合后一次性扣材料与金币（金币 = 装备表 GoldCost）；不够就等；每次都成功
 *   品级         = 安抚物那一档：普通 / 优秀 → 凡品，无暇 / 完美 → 完美，传说 / 神话 → 神话（`GetGearTierOf`）
 *   加值         每一维：底值 × 两件安抚物品级倍率的平均；主属性再加铁匠加成（城的效果 CraftBonus + 熟手铁匠在岗），保留一位小数；负的同样算
 *   理性         用掉的安抚物的理性**转进装备**（守恒）
 *   词条         完美从这件装备的二级池抽一条，神话再从三级池抽一条（打造的随机流；6g-2）
 * ============================================================================
 */

/** 打造的可调参数（数值在 `Params.csv` 的 Crafting 段） */
struct FCraftingParams
{
	/** 工匠区岗位上有熟手铁匠时，主属性加几点（装备重核 6g-1，几位熟手不叠加） */
	float AdeptSmithBonus;
	/** 凡品（普通、优秀档的安抚物打的）的料单（L9c 货物流通收拢 G8，用户定）：几件安抚物、几份战略资源、几份奇珍；完美、神话照装备表 */
	int32 CommonAppeasements = 1;
	int32 CommonStrategicUnits = 3;
	int32 CommonLuxuryUnits = 1;
};

/** 一件装备照这一档要的料 */
struct FCraftRecipe
{
	int32 Appeasements = 0;
	int32 StrategicUnits = 0;
	int32 LuxuryUnits = 0;
};

/** 挂「打造」时给的单子（存在 `FActiveProject` 上） */
struct FCraftOrder
{
	FName Equipment;
	TArray<FItemHandle> Appeasements;
	FName Luxury;
	/** 空 = 从存量最多的依次扣 */
	TArray<FName> Strategics;
	/** 出钱的人（个人持有，第一版落地 L8c6-6）：空 = 城的库；打成的装备带在他身上 */
	FPersonHandle Patron;
};

enum class ECraftCheck : uint8
{
	Ok = 0,
	UnknownEquipment,
	NotUnlocked,         // 星位图还没解锁这张图纸
	NoCraftBuilding,     // 这个区域上没有能打造的楼
	WrongAppeasementCount,
	BadAppeasement,      // 不是本文明首都库里的安抚物，或重复
	MixedTiers,          // 两件安抚物不在同一档（装备重核 6g-1：普通 / 优秀、无暇 / 完美、传说 / 神话）
	WrongAppeasementKind, // 安抚物的首项属性对不上装备的属性标签（不看顺序；第 4 步 4c）
	BadLuxury,           // 不是奇珍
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

	/** 这个区域所在的城能不能打造（效果「能打造」`Craft`） */
	XWCORE_API bool CanCraftAt(const FXWWorld& World, FDistrictHandle District);

	/** 铁匠加成：打出来的装备主属性加几点（城的效果 CraftBonus + 岗位上有熟手铁匠时 AdeptSmithBonus） */
	XWCORE_API float GetSmithBonus(const FXWWorld& World, FDistrictHandle District);

	/** 这一档的料单：凡品照 `Crafting.Common*`，别的照装备表 */
	XWCORE_API FCraftRecipe GetRecipe(const FXWWorld& World, const FEquipmentDef& Def, EGearTier Tier);
	XWCORE_API ECraftCheck Check(const FXWWorld& World, FCityHandle City, FDistrictHandle District, const FCraftOrder& Order);

	/** 这张单子打出来是哪一档（按第一件安抚物；两件不同档时 `Check` 会拒）；没有安抚物返回 Num */
	XWCORE_API EGearTier GetGearTier(const FXWWorld& World, const FCraftOrder& Order);

	/** 这张单子打出来的四维（面板预计与结算共用）；按 EAttribute 下标 */
	XWCORE_API void ComputeBonus(const FXWWorld& World, FDistrictHandle District, const FCraftOrder& Order, float (&Out)[(int32)EAttribute::Num]);

	/** 打这件要多少金币（装备表 GoldCost） */
	XWCORE_API float GetGoldCost(FName Equipment);

	/**
	 * 结算：材料不够返回 false（等着，不扣）；够了就扣材料、造装备，返回 true（金币由项目系统扣）。
	 * @param OutMade 新装备的句柄
	 */
	/**
	 * 个人出钱打造照首都集市当场买料（L9c 交易第二轮）：集市登记价钱与付钱，打造不回头调集市（拆环）。
	 * Item 有 = 那件道具；没有 = 资源 Resource 一份
	 */
	using FPatronPriceFn = float (*)(const FXWWorld& World, FCityHandle Market, FPersonHandle Buyer, FItemHandle Item, FName Resource);
	using FPatronPayFn = void (*)(FXWWorld& World, FPersonHandle Buyer, FCityHandle Market, float Gold, FItemHandle Item, FName Resource);
	XWCORE_API void SetPatronMarket(FPatronPriceFn Price, FPatronPayFn Pay);

	/** 个人出钱打造（L9c 交易第二轮）：首都库里的安抚物、自己身上不够的奇珍、战略资源照首都集市当场买，要花多少（不含打造的金币） */
	XWCORE_API float GetPatronPurchaseCost(const FXWWorld& World, FCityHandle City, const FCraftOrder& Order);

	XWCORE_API bool Settle(FXWWorld& World, FCityHandle City, const FActiveProject& Project, FItemHandle& OutMade);
	/** 挂着的这件打造现在料还齐不齐（结算前看；不齐就撤，L9c 货物流通收拢 G7） */
	XWCORE_API bool CanSettle(const FXWWorld& World, FCityHandle City, const FActiveProject& Project);

	/**
	 * 神谕的奖励（第一版落地 L5b）：不打造，直接从本国已解锁的图纸里抽一件，按「两件这一档安抚物」造出来（加值照打造算、没有铁匠加成，
	 * 词条照打造抽），凝固的理性从犹格池划两件安抚物的量（守恒）。没有解锁的图纸返回空
	 */
	XWCORE_API FItemHandle MakeGift(FXWWorld& World, FCivilizationHandle Civ, EAppeasementTier Tier, const FItemLocation& Where);
}
