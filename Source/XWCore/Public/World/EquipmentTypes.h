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
 *   `Equipment.csv`      9 件：6 武器 · 3 防具（槽位、距离档、属性标签、加值、材料；第 4 步 4c）
 *   `EquipmentSets.csv`  7 套：一种改良一套（倾向、区间）
 *   `Params.csv`         Equipment.TierMultiplier（品级倍率）
 *
 * 加值是**最终值、不乘成长**（谁穿都一样），所以绝不走 `FAttributes::AddBonus`。
 * 武器一格、防具一格，任何武器都能穿任何防具（4c 用户定乙），重甲靠减敏捷平衡。
 * ============================================================================
 */

enum class EEquipSlot : uint8 { Weapon = 0, Armor, Num };   // 武器 · 防具（第 4 步 4c：原主手 · 副手 · 防具）

XWCORE_API const TCHAR* GetEquipSlotName(EEquipSlot Slot);
XWCORE_API const TCHAR* GetEquipSlotId(EEquipSlot Slot);   // 英文 Id（日语版 T-1a）

/** 装备品级倍率的可调参数（数值在 `Params.csv` 的 Equipment 段） */
struct FEquipmentParams
{
	/** 普通 / 优秀 / 无暇 / 完美 / 传说 / 神话（与安抚物品级同序） */
	float TierMultiplier[6];

};

/** 一件装备的定义 */
struct FEquipmentDef
{
	FName Id;
	FString Name;
	EEquipSlot Slot = EEquipSlot::Weapon;

	/** 距离档（1 / 2 / 3，只给武器；按断崖距离算，第 4 步 4b / 4c） */
	int32 Range = 0;

	/** 属性标签（第 4 步 4c）：打造要的安抚物按它要——第一件的首项属性对上第一个标签、第二件对上第二个，只有一个标签的都对上它 */
	TArray<EAttribute> Tags;

	/** 普通品级的加值（最终值），按 EAttribute 下标 */
	float Bonus[(int32)EAttribute::Num] = {};

	// --- 材料 ---
	int32 Appeasements = 0;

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

	/**
	 * 打造的第 Piece 件安抚物要什么首项属性（第 4 步 4c，用户定甲）：第一件对上第一个标签、第二件对上第二个，
	 * 标签不够的按最后一个；没有标签返回 Num
	 */
	XWCORE_API EAttribute GetPieceAttribute(const FEquipmentDef& Def, int32 Piece);

	/** 每件要的首项属性显示名，用 Sep 连起来（面板、观察层、大模型用） */
	XWCORE_API FString DescribePieces(const FEquipmentDef& Def, const FString& Sep);

	/** 这件安抚物的首项属性（安抚物种类表的四维排序第一项）；不是安抚物返回 Num */
	XWCORE_API EAttribute GetLeadAttribute(FName AppeasementKindId);

	/** 这种奇珍属于哪一套 = 配它的那种改良的套（开局检查保证正好一种） */
	XWCORE_API const FEquipmentSetDef* FindSetForResource(FName Resource);
}
