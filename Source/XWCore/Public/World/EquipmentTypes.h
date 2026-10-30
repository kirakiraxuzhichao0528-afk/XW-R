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
 *   `Params.csv`         Equipment.TierMultiplier（安抚物六档的倍率，打造时两件取平均）
 *
 * 品级三档（装备重核 6g-1，2026-10-22 用户定）：凡品 · 完美 · 神话，对照率土宝物的精品 · 罕俦 · 稀世；
 * 有就能穿，不看序列。词条：凡品只有一级（四维）；完美再从二级池抽一条，神话再从三级池抽一条（6g-2）。
 *
 * 加值是**最终值、不乘成长**（谁穿都一样），所以绝不走 `FAttributes::AddBonus`。
 * 武器一格、防具一格，任何武器都能穿任何防具（4c 用户定乙），重甲靠减敏捷平衡。
 * ============================================================================
 */

enum class EEquipSlot : uint8 { Weapon = 0, Armor, Num };   // 武器 · 防具（第 4 步 4c：原主手 · 副手 · 防具）

XWCORE_API const TCHAR* GetEquipSlotName(EEquipSlot Slot);
XWCORE_API const TCHAR* GetEquipSlotId(EEquipSlot Slot);   // 英文 Id（日语版 T-1a）

enum class EAppeasementTier : uint8;

/**
 * 装备类别（L9c 装备适性，用户定 1）：武器五类 · 甲三种；人对每一类一档适性（`World/Aptitude`）。
 * 刀剑 Blade（匕首）· 盾 Shield（剑盾）· 长兵 Polearm（长枪）· 弓弩 Bow（弓）· 法器 Focus（魔晶、法杖）· 重甲 Heavy · 中甲 Medium（轻甲）· 轻甲 Light（布甲）
 */
enum class EGearClass : uint8 { Blade = 0, Shield, Polearm, Bow, Focus, Heavy, Medium, Light, Num };

XWCORE_API const TCHAR* GetGearClassName(EGearClass Class);
XWCORE_API const TCHAR* GetGearClassId(EGearClass Class);
inline bool IsArmorClass(EGearClass Class) { return Class >= EGearClass::Heavy && Class < EGearClass::Num; }

/** 装备品级（装备重核 6g-1）：凡品 · 完美 · 神话；道具实例的 `Tier` 对装备存的是这个 */
enum class EGearTier : uint8 { Common = 0, Perfect, Mythic, Num };

XWCORE_API const TCHAR* GetGearTierName(EGearTier Tier);
XWCORE_API const TCHAR* GetGearTierId(EGearTier Tier);   // 英文 Id
/** 安抚物品级落在装备的哪一档：普通 / 优秀 → 凡品，无暇 / 完美 → 完美，传说 / 神话 → 神话 */
XWCORE_API EGearTier GetGearTierOf(EAppeasementTier Tier);

/** 装备品级倍率的可调参数（数值在 `Params.csv` 的 Equipment 段） */
struct FEquipmentParams
{
	/** 按安抚物品级：普通 / 优秀 / 无暇 / 完美 / 传说 / 神话；打造时两件取平均 */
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

	/** 类别（L9c 装备适性）：人的适性按它查 */
	EGearClass GearClass = EGearClass::Blade;

	/** 底值（一级词条：一主一副，最终值），打造时乘两件安抚物品级倍率的平均；按 EAttribute 下标 */
	float Bonus[(int32)EAttribute::Num] = {};

	// --- 材料 ---
	int32 Appeasements = 0;

	int32 StrategicUnits = 0;
	int32 LuxuryUnits = 0;

	/** 打一件要的金币（打造项目结算时扣） */
	float GoldCost = 0.0f;

	/** 词条池（装备重核 6g-2）：完美抽一条二级，神话再抽一条三级；写 `SkillEffects.json` 的 `Affix.*` */
	TArray<FName> AffixPool2;
	TArray<FName> AffixPool3;
};

namespace XWEquipment
{
	XWCORE_API const TArray<FEquipmentDef>& GetAll();
	XWCORE_API const FEquipmentDef* Find(FName Id);

	/**
	 * 打造的第 Piece 件安抚物要什么首项属性（第 4 步 4c，用户定甲）：第一件对上第一个标签、第二件对上第二个，
	 * 标签不够的按最后一个；没有标签返回 Num
	 */
	XWCORE_API EAttribute GetPieceAttribute(const FEquipmentDef& Def, int32 Piece);

	/** 每件要的首项属性显示名，用 Sep 连起来（面板、观察层、大模型用） */
	XWCORE_API FString DescribePieces(const FEquipmentDef& Def, const FString& Sep);

	/** 这件安抚物的首项属性（安抚物种类表的四维排序第一项）；不是安抚物返回 Num */
	XWCORE_API EAttribute GetLeadAttribute(FName AppeasementKindId);

	/** 主属性 = 第一个属性标签（铁匠加成加在它上面，装备重核 6g-1）；没有标签返回 Num */
	XWCORE_API EAttribute GetMainAttribute(const FEquipmentDef& Def);
}
