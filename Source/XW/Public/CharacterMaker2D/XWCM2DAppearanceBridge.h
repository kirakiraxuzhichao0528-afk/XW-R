// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AppearanceTypes.h"
#include "CharacterMaker2D/XWCM2DTypes.h"

class UDataTable;
class UXWCM2DCharacterComponent;   // ⚠️ 必须在命名空间**外**声明

/**
 * ============================================================================
 * 外观桥：`XWCore` 的部件名 ←→ `XW` 的部件下标（2026-09-19，重构日志 旧 H-12）
 * ============================================================================
 *
 * 【⚠️⚠️ 为什么需要这一层】
 *
 *   ⭐ `XWCore` 存的是**部件名**（`Body_Eye_001`），因为它不依赖 Paper2D，
 *      看不见 sprite；⚠️ 而 `XW` 的部件表 `DT_CM2D_Parts` 存的是
 *      **按下标排列的 sprite 数组，一个名字都没有**。
 *
 *   ⚠️ 于是两边对不上 —— ⭐ 这一层就是那座桥。
 *
 * 【⭐ 桥怎么搭：靠资产命名约定】
 *
 *   ```
 *   部件名             Body_Eye_001
 *   sprite 资产名  SPR_CM2D_Body_Eye_001
 *                  └────────┘
 *                  固定前缀
 *   ```
 *
 *   ⚠️⚠️ **这是一条约定，不是一条保证** —— ⭐ 所以有一条测试
 *      （`XW.CM2D.AppearanceBridge`）逐条验证 `XWCore` 目录里的
 *      **每一个名字都能解析到资产**。⚠️ 哪天导入脚本改了命名，测试当场红，
 *      而不是等到画面上有人穿错衣服。
 *
 * 【⭐ 两个枚举必须逐项对齐】
 *   `EAppearanceSlot`（XWCore）与 `EXWCM2DPartsType`（XW）是**平行定义**的。
 *   ⚠️ 本文件底部有 `static_assert` 逐项比对 —— ⭐ 谁改了顺序**编译期就炸**。
 * ============================================================================
 */
namespace XWCM2DAppearance
{
	/** ⭐ sprite 资产名的固定前缀 */
	inline const TCHAR* SpritePrefix = TEXT("SPR_CM2D_");

	/**
	 * ⭐ 部件名 → 该类别里的下标。
	 *
	 * @return 找不到时返回 `INDEX_NONE`（⚠️ 调用方要当成"这个槽空着"处理，
	 *         ⭐ 别退回下标 0 —— 那会把"找不到"伪装成"戴了第一件"）
	 */
	XW_API int32 FindPartIndex(const UDataTable* PartsTable,
		EAppearanceSlot Slot, FName PartName);

	/** ⭐ 反过来：下标 → 部件名。⚠️ 越界返回 `NAME_None` */
	XW_API FName FindPartName(const UDataTable* PartsTable,
		EAppearanceSlot Slot, int32 Index);

	/**
	 * ⭐⭐ 把一套 `XWCore` 的外观套到角色组件上。
	 *
	 * ⚠️ 解析不到的部件**当成空槽**，⭐ 并且**出声**（Warning）——
	 *    ⚠️ 静默跳过的话，「目录和资产错开了」会表现为
	 *       "这批人怎么都不戴头盔"，查不到这儿来。
	 *
	 * @return 有几个槽没解析出来（0 = 全都对上了）
	 */
	XW_API int32 ApplyToCharacter(UXWCM2DCharacterComponent* Character,
		const FAppearance& Appearance);
}


// ---------------------------------------------------------------------------
// ⭐⭐ 两个平行枚举的逐项比对 —— ⚠️ 谁改了顺序，这里编译期就炸
// ---------------------------------------------------------------------------
#define XW_CHECK_SLOT(Name) \
	static_assert((int32)EAppearanceSlot::Name == (int32)EXWCM2DPartsType::Name, \
		"EAppearanceSlot and EXWCM2DPartsType disagree on " #Name ": " \
		"the two enums must match item by item, or every appearance shifts")

XW_CHECK_SLOT(Eye);
XW_CHECK_SLOT(Hair);
XW_CHECK_SLOT(Helmet);
XW_CHECK_SLOT(Beard);
XW_CHECK_SLOT(Chest);
XW_CHECK_SLOT(Sword);
XW_CHECK_SLOT(Axe);
XW_CHECK_SLOT(Bow);
XW_CHECK_SLOT(Shield);
XW_CHECK_SLOT(Wand);
XW_CHECK_SLOT(Staff);
XW_CHECK_SLOT(Spear);
XW_CHECK_SLOT(Blunt);
XW_CHECK_SLOT(Crossbow);
XW_CHECK_SLOT(SubItem);
XW_CHECK_SLOT(Arrow);
XW_CHECK_SLOT(HelmetHair);
XW_CHECK_SLOT(Skin);

static_assert((int32)EAppearanceSlot::Num == (int32)EXWCM2DPartsType::Count,
	"slot counts differ: a slot was added on one side only");

static_assert((int32)EAppearanceColor::Num == (int32)EXWCM2DColorTarget::Count,
	"dye target counts differ");

#undef XW_CHECK_SLOT
