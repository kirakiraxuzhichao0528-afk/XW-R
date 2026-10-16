// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/AttributeTypes.h"   // ⭐ EGender
#include "Math/RandomStream.h"

/**
 * ============================================================================
 * 外观（2026-09-19，重构日志 旧 H-12）
 * ============================================================================
 *
 * 【⭐⭐ 为什么外观要在 `XWCore` 里有一份】
 *
 *   ⚠️ 部件资产（448 个 `PaperSprite`）在 `XW` 模块，依赖 Paper2D ——
 *      ⭐ 而 `XWCore` 不依赖 Engine，看不见它们。
 *
 *   ⚠️⚠️ 于是有过一个很自然但**错的**想法：「外观归表现层，模拟层不管」。
 *      ⭐ 错在两处：
 *        1. **程序生成的 NPC 也得有脸** —— 而人是在 `XWCore` 里生的。
 *           外观若只在表现层滚，同一个人每次显示都可能换张脸，⚠️ 也进不了存档。
 *        2. **作者预设角色要进游戏世界**（被 AI 文明用），
 *           ⭐ 那它必须是 `XWCore` 读得懂的数据。
 *
 *   ⭐⭐ 解法：**`XWCore` 存名字，`XW` 负责翻译。**
 *
 *   ```
 *   XWCore                              XW 模块
 *     FAppearance                       部件名 → PaperSprite
 *       Parts[18]  ← 部件名（FName）  ─→  查 DT_CM2D_Parts
 *       Colors[4]  ← 染色
 *   ```
 *
 *   ⚠️ 代价是两边的名字表要**保持同步** —— ⭐ 所以 `XW` 侧有一条测试：
 *      `XWCore` 目录里每个名字都要能解析到资产，对不上当场红。
 *
 * 【⚠️ 槽位序号必须与 `EXWCM2DPartsType` 一致】
 *   ⭐ 那个枚举的序号是钉死在 Unity 原包上的（预设里存的是序号，没有名字）。
 *   ⚠️ 这里是**平行定义**的一份 —— `XW` 模块里有 `static_assert` 逐项比对，
 *      ⭐ 谁改了顺序**编译期就炸**，不会等到画面上穿错装备才发现。
 * ============================================================================
 */

/** 部件槽。⚠️ 序号与 `EXWCM2DPartsType` 逐一对应，不可改动、不可插入。 */
enum class EAppearanceSlot : uint8
{
	Eye = 0,
	Hair,
	Helmet,
	Beard,
	Chest,
	Sword,
	Axe,
	Bow,
	Shield,
	Wand,
	Staff,
	Spear,
	Blunt,
	Crossbow,
	SubItem,
	Arrow,

	/**
	 * ⚠️⚠️ **这一槽永远留空** —— ⭐ 它是完全派生的：
	 *   ⭐ 索引由头发决定，可见性由「有没有头发 × 有没有头盔」的三态联动决定。
	 *
	 * ⚠️ 往里写值的后果已经踩过：**给头发染色会多出一层头发贴图**
	 *    （`docs/踩坑日志.md` 2026-09-19）。
	 *
	 * ⏳ 枚举项保留是因为与 `EXWCM2DPartsType` 有逐项 `static_assert`，
	 *    删一项会让后面的整体错位。
	 */
	HelmetHair,
	Skin,

	Num
};

XWCORE_API const TCHAR* GetAppearanceSlotName(EAppearanceSlot Slot);
XWCORE_API const TCHAR* GetAppearanceSlotId(EAppearanceSlot Slot);   // 英文 Id（日志用，日语版 T-5d）


/** 染色目标。⚠️ 序号与 `EXWCM2DColorTarget` 一致。 */
enum class EAppearanceColor : uint8
{
	Skin = 0,
	Hair,
	Eye,
	Beard,

	Num
};

XWCORE_API const TCHAR* GetAppearanceColorName(EAppearanceColor Target);
XWCORE_API const TCHAR* GetAppearanceColorId(EAppearanceColor Target);   // 英文 Id（日语版 T-1a）


/**
 * ⭐ 界面分组 —— ⚠️⚠️ **它不只是界面的事，滚外观时也要靠它**。
 *
 *   原包里右手那一组（剑 / 斧 / 弓 / 杖 / 法杖 / 矛 / 钝器 / 弩）**共用一只手**，
 *   ⚠️ 逐槽独立滚的话会滚出一个同时握着剑、斧、弓和弩的人。
 *   ⭐ 所以 `HandRight` / `HandLeft` 两组**每组最多选一件**。
 */
enum class EAppearanceGroup : uint8
{
	Hair = 0,
	Eye,
	Beard,
	Skin,
	Helmet,
	Chest,
	HandRight,
	HandLeft,

	/** ⚠️ 不进界面、也不独立滚：箭跟着弓/弩，盔下发跟着头盔 */
	Follower,

	Num
};


/**
 * 一个人的外观。
 *
 * ⚠️ 空的 `FName` = **这个槽什么都不戴**（合法状态：没戴头盔、没拿武器）。
 */
struct XWCORE_API FAppearance
{
	/** 每个槽戴什么。⚠️ `NAME_None` = 空着 */
	FName Parts[(int32)EAppearanceSlot::Num];

	/** 四个染色目标 */
	FColor Colors[(int32)EAppearanceColor::Num] = {};

	FName Get(EAppearanceSlot Slot) const { return Parts[(int32)Slot]; }
	void Set(EAppearanceSlot Slot, FName Part) { Parts[(int32)Slot] = Part; }

	FColor GetColor(EAppearanceColor Target) const { return Colors[(int32)Target]; }

	/** ⭐ 一个槽都没填 = 还没滚过。⚠️ 与「全都空着」不是一回事，但实践中够用 */
	bool IsEmpty() const
	{
		for (const FName& Part : Parts)
		{
			if (!Part.IsNone()) { return false; }
		}
		return true;
	}

	FString ToString() const;

	friend FArchive& operator<<(FArchive& Ar, FAppearance& A)
	{
		for (FName& Part : A.Parts) { Ar << Part; }
		for (FColor& Color : A.Colors) { Ar << Color; }
		return Ar;
	}
};


/**
 * ============================================================================
 * 部件目录
 * ============================================================================
 *
 * ⚠️⚠️ **`AppearanceContent.cpp` 是生成出来的，不要手改。**
 *    ⭐ 由 `Scripts/gen_appearance_catalogue.py` 从
 *       `RawAssets/2DMinimal-CharacterMaker/_parsed/parts.json` 生成 ——
 *       ⭐⭐ 那份 JSON 同时也是 `XW` 侧资产的来源，**两边同源**。
 *    ⚠️ 手改的话两边会悄悄错开，而症状是"某个人穿了件不存在的衣服"。
 * ============================================================================
 */
/** 色板的一条（`Content/XW/Data/Palettes.csv`） */
struct FAppearancePaletteEntry
{
	FColor Color;
	/** 给人看的名字，可以空 */
	FString Name;
	/** 深色：肤色表里标了的，发色只从发色表里标了的挑 */
	bool bDark = false;
};

/** 随机外观的概率 */
struct FAppearanceParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 Appearance 段（ER-6-10D D-7），这里只有字段与说明

	/** 头盔、胡须这类能空着的槽，有多大机会真的空着（占位） */
	float EmptyChance;

	/**
	 * 左手（盾 / 副手物件）空着的概率。
	 * ⚠️ 右手不走这个数 —— 用户 2026-09-19 定「右手必有」：空着两只手的人看着很怪。
	 */
	float LeftHandEmptyChance;
};

namespace XWAppearance
{
	/** 一个槽里能戴的所有部件名 */
	XWCORE_API TArrayView<const FName> GetParts(EAppearanceSlot Slot);

	/** 这个槽属于哪个界面分组 */
	XWCORE_API EAppearanceGroup GetGroup(EAppearanceSlot Slot);

	/** ⭐ 这个槽能不能空着。⚠️ 眼睛和皮肤不能 */
	XWCORE_API bool CanBeEmpty(EAppearanceSlot Slot);

	/** ⭐ 这个槽能不能染色 */
	XWCORE_API bool CanChangeColor(EAppearanceSlot Slot);

	/** 目录里一共几件（测试与面板用） */
	XWCORE_API int32 GetTotalPartCount();

	/**
	 * ⭐⭐ 滚一套外观。
	 *
	 * ⚠️ 它做了一串逐槽独立滚**做不到**的事：
	 *   1. 右手 / 左手两组**每组最多一件** —— 否则会出现同时拿四种武器的人
	 *   2. **箭跟着弓弩、盔下发跟着头盔** —— 没弓就不该背箭
	 *   3. **眼睛 / 头发 / 衣服 / 右手武器必填**，头盔与左手按概率空着
	 *   4. **女性不滚胡子**
	 *   5. **右手是弓或弩时左手强制空** —— 那是双手武器
	 *
	 * ⚠️⚠️ **性别是参数而不是事后擦除** —— ⭐ 事后把女性的胡子槽清掉的话，
	 *    那一次 `RandRange` 已经把流推了一格，⭐⭐ **同一个种子对男女会长出
	 *    完全不同的两张脸**，而那种不一致查起来像"随机数坏了"。
	 *
	 * ⚠️ 走传入的流 —— ⭐ 同种子 + 同性别必出同一张脸。
	 */
	XWCORE_API FAppearance Roll(FRandomStream& Stream, EGender Gender);

	/**
	 * ⭐⭐ 某个染色目标的色板。
	 *
	 * ⚠️⚠️ 界面**必须读这一份** —— ⭐ 自己再列一张的话就是两份数，
	 *    ⚠️ 而两份色板对不上的表现是"随机生成的人和我手调的颜色不是一个色系"，
	 *    ⭐⭐ 那种不一致没人会怀疑到代码里有两张表。
	 *
	 * ⚠️ 须色没有自己的表 —— 它跟着发色走，所以这里返回发色那张。
	 */
	XWCORE_API TArrayView<const FColor> GetColorPalette(EAppearanceColor Target);

	/** 色板条目（带名字与深色标记）；瞳色没有表，返回空 */
	XWCORE_API TArrayView<const FAppearancePaletteEntry> GetPaletteEntries(EAppearanceColor Target);

	/** ⭐ 目录是空的吗 —— ⚠️ 生成脚本没跑过时会是空的，要看得出来 */
	XWCORE_API bool IsCatalogueLoaded();
}
