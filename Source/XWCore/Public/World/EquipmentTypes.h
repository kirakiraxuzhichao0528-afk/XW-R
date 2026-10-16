// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "World/SignatureSkills.h"

/**
 * ============================================================================
 * 装备（ER-6-11c，Q-066）
 * ============================================================================
 *
 * 规格 `docs/基地/1-规格/08-装备与安抚物.md`。内容全在数据文件：
 *
 *   `Equipment.csv`      17 件：9 主手 · 3 副手 · 5 防具（槽位、手数、兵种、射程、防具档、加值、材料）
 *   `EquipmentSets.csv`  7 套：一种改良一套（倾向、区间）
 *   `Params.csv`         Equipment.TierMultiplier（品级倍率）
 *
 * 加值是**最终值、不乘成长**（谁穿都一样），所以绝不走 `FAttributes::AddBonus`。
 * 主手能配的防具 = 防具的 ArmorTier ≤ 主手的 MaxArmorTier（射程越远能穿的越少）。
 * ============================================================================
 */

enum class EEquipSlot : uint8 { MainHand = 0, OffHand, Armor, Num };   // 主手 · 副手 · 防具

XWCORE_API const TCHAR* GetEquipSlotName(EEquipSlot Slot);
XWCORE_API const TCHAR* GetEquipSlotId(EEquipSlot Slot);   // 英文 Id（日语版 T-1a）

/** 装备品级倍率的可调参数（数值在 `Params.csv` 的 Equipment 段） */
struct FEquipmentParams
{
	/** 普通 / 优秀 / 无暇 / 完美 / 传说 / 神话（与安抚物品级同序） */
	float TierMultiplier[6];

	/** 各序列最多穿到第几档（0 = 普通），按 ESequenceRank：凡人 · 初阶 · 中阶 · 高阶 · 圣徒 · 天使 · 准神 · 神 */
	float MaxTierByRank[8];

	/** 空手时能配到第几档防具（空手按射程 1 算） */
	int32 UnarmedMaxArmorTier;
};

/** 一件装备的定义 */
struct FEquipmentDef
{
	FName Id;
	FString Name;
	EEquipSlot Slot = EEquipSlot::MainHand;

	// --- 只给主手 ---
	bool bTwoHanded = false;
	ESkillWeapon Weapon = ESkillWeapon::Num;   // 兵种（突袭 / 阵战 / 远射）
	int32 Range = 0;
	int32 MaxArmorTier = 0;

	// --- 只给防具 ---
	int32 ArmorTier = 0;

	/** 普通品级的加值（最终值），按 EAttribute 下标 */
	float Bonus[(int32)EAttribute::Num] = {};

	// --- 材料 ---
	int32 Appeasements = 0;

	/** 要的安抚物种类 Id（件数 = `Appeasements`；不看顺序；ER-6-11g pre-3）。表里写种类 Id（日语版 T-1b），比对都用它 */
	TArray<FName> AppeasementKindIds;
	/** 同上的显示名（读表时按 Id 查种类表填上，只给人看、给大模型看） */
	TArray<FString> AppeasementKinds;
	int32 StrategicUnits = 0;
	int32 LuxuryUnits = 0;

	/** 打一件要的金币（打造项目结算时扣） */
	float GoldCost = 0.0f;
};

/** 一套：奇珍属于哪种改良，装备就是哪一套 */
struct FEquipmentSetDef
{
	/** 改良 Id（`Improvements.csv`） */
	FName Improvement;
	FString Name;
	/** Num = 无倾向 */
	EAttribute BiasAttribute = EAttribute::Num;
	float BiasPercent = 0.0f;
	float SpreadPercent = 0.0f;
};

namespace XWEquipment
{
	XWCORE_API const TArray<FEquipmentDef>& GetAll();
	XWCORE_API const FEquipmentDef* Find(FName Id);

	XWCORE_API const TArray<FEquipmentSetDef>& GetSets();
	/** 按改良 Id 找套 */
	XWCORE_API const FEquipmentSetDef* FindSet(FName Improvement);

	/** 这种奇珍属于哪一套 = 配它的那种改良的套（开局检查保证正好一种） */
	XWCORE_API const FEquipmentSetDef* FindSetForResource(FName Resource);
}
