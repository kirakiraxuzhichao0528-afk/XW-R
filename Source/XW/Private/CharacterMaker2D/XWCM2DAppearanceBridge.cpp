// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWCM2DAppearanceBridge.h"

#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Engine/DataTable.h"
#include "PaperSprite.h"
#include "Game/XWGameLog.h"

namespace XWCM2DAppearance
{
namespace
{
	/**
	 * ⭐ 类别行的行名就是类型名（Eye / Hair / …）——
	 * ⚠️ 见 `FXWCM2DPartCategoryRow` 的注释：「行名用类型名」。
	 */
	const FXWCM2DPartCategoryRow* FindRow(const UDataTable* PartsTable,
		EAppearanceSlot Slot)
	{
		if (!PartsTable) { return nullptr; }

		const FXWCM2DPartCategoryRow* Found = nullptr;
		PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D AppearanceBridge"),
			[&Found, Slot](const FName&, const FXWCM2DPartCategoryRow& Row)
			{
				if (!Found && (int32)Row.Type == (int32)Slot) { Found = &Row; }
			});
		return Found;
	}

	/**
	 * ⭐ 从 sprite 的软引用里抠出部件名。
	 *
	 * ```
	 * /Game/.../SPR_CM2D_Body_Eye_001.SPR_CM2D_Body_Eye_001
	 *                    └──────────┘
	 * ```
	 * ⚠️ 这是**命名约定**不是保证 —— ⭐ `XW.CM2D.AppearanceBridge` 那条测试
	 *    会逐条验证目录里每个名字都解析得到。
	 */
	FName NameOfSprite(const TSoftObjectPtr<UPaperSprite>& Sprite)
	{
		if (Sprite.IsNull()) { return NAME_None; }

		FString Asset = Sprite.GetAssetName();
		if (!Asset.StartsWith(SpritePrefix)) { return NAME_None; }

		return FName(*Asset.RightChop(FCString::Strlen(SpritePrefix)));
	}

	/**
	 * ⭐ 一个类别可能有好几个渲染器（弓 = 弓身 + 两条弦），
	 * ⚠️ **只有一个渲染器的图带着"这是哪一件"的身份** ——
	 *    ⭐ 后面那些是跟着走的固定装饰件（长度可能只有 1）。
	 */
	const TArray<TSoftObjectPtr<UPaperSprite>>* PrimarySprites(
		const FXWCM2DPartCategoryRow& Row)
	{
		// ⚠️⚠️ 取**图最多**的那个，不是“第一个有图的” ——
		//    ⭐ 弩的两条固定弦排在前面，按顺序取只会拿到 1 件。
		//    ⭐ 这条判据与 `gen_appearance_catalogue.py` **必须一致**。
		const TArray<TSoftObjectPtr<UPaperSprite>>* Best = nullptr;
		for (const FXWCM2DRendererSlot& Renderer : Row.Renderers)
		{
			if (!Best || Renderer.Sprites.Num() > Best->Num())
			{
				Best = &Renderer.Sprites;
			}
		}
		return (Best && Best->Num() > 0) ? Best : nullptr;
	}
}


int32 FindPartIndex(const UDataTable* PartsTable, EAppearanceSlot Slot, FName PartName)
{
	if (PartName.IsNone()) { return INDEX_NONE; }

	const FXWCM2DPartCategoryRow* Row = FindRow(PartsTable, Slot);
	if (!Row) { return INDEX_NONE; }

	const TArray<TSoftObjectPtr<UPaperSprite>>* Sprites = PrimarySprites(*Row);
	if (!Sprites) { return INDEX_NONE; }

	for (int32 Index = 0; Index < Sprites->Num(); ++Index)
	{
		if (NameOfSprite((*Sprites)[Index]) == PartName) { return Index; }
	}

	return INDEX_NONE;
}


FName FindPartName(const UDataTable* PartsTable, EAppearanceSlot Slot, int32 Index)
{
	const FXWCM2DPartCategoryRow* Row = FindRow(PartsTable, Slot);
	if (!Row) { return NAME_None; }

	const TArray<TSoftObjectPtr<UPaperSprite>>* Sprites = PrimarySprites(*Row);
	if (!Sprites || !Sprites->IsValidIndex(Index)) { return NAME_None; }

	return NameOfSprite((*Sprites)[Index]);
}


int32 ApplyToCharacter(UXWCM2DCharacterComponent* Character, const FAppearance& Appearance)
{
	if (!Character || !Character->PartsTable) { return (int32)EAppearanceSlot::Num; }

	int32 Unresolved = 0;

	// =====================================================================
	// ⚠️⚠️ 跟随件（箭 / 盔下发）**不能当普通槽装**（2026-09-19 修）
	// =====================================================================
	//
	//   ⭐⭐ 症状：给头发染色之后**多出一层头发贴图**，再点一次头发就好了。
	//
	//   ⭐ 经过：染色本身只改 RGB，没问题；出事的是染色之后
	//      `PushAppearanceToCharacter` 把 18 个槽整套重推了一遍。
	//      走到 `HelmetHair` 时 `EquipPart` 里这一段：
	//      ```
	//      if (Row->bCanToggle && !Visibility.FindRef(Type))   // 之前被卸下过就恢复可见
	//      { Visibility.Add(Type, true); SetCategoryVisible(*Row, true); }
	//      ```
	//      ⚠️⚠️ 把盔下发**硬显示出来**了，而 `SyncHelmetHairVisibility()`
	//      **只在 `Type == Helmet || Type == Hair` 时才调** —— 没人来纠正它。
	//      结果头发和盔下发同时可见 = 两层。
	//      再点一次头发走的是 `EquipPart(Hair)`，联动跑了，才把它藏回去。
	//
	//   ⭐⭐ 根因：**跟随件的状态是推导出来的，不是存出来的**。
	//      - 盔下发的**索引**由头发决定（`EquipPart` 里「换发型时头盔版头发要换成同一款」），
	//        **可见性**由 `SyncHelmetHairVisibility` 按「有没有头发 × 有没有头盔」三态决定。
	//      - 箭的**可见性**由 `SyncArrowVisibility` 按弓 / 弩决定。
	//      ⚠️ 桥接层再照着 `FAppearance` 里存的那份去装，就是拿一份**冗余且可能过期**
	//         的数据去覆盖推导结果。
	//
	//   ⚠️ 反方向同样坏：`Parts[HelmetHair]` 是空而角色戴着头盔时，
	//      原来的 `UnequipPart` 会把盔下发藏掉 —— **戴盔变秃**。
	//
	//   ⭐ 箭**挪到最前面**装：只为了把索引摆对（哪一款箭）。
	//      后面循环里装 / 卸八个右手武器槽时一定会调 `SyncArrowVisibility()`，
	//      可见性由它说了算，这里强行显示出来也会被纠正回去。
	//   ⭐ 盔下发**整个跳过**：索引和可见性都由组件自己推，碰它只会帮倒忙。
	{
		const FName ArrowName = Appearance.Get(EAppearanceSlot::Arrow);
		if (!ArrowName.IsNone())
		{
			const int32 ArrowIndex = FindPartIndex(
				Character->PartsTable, EAppearanceSlot::Arrow, ArrowName);
			if (ArrowIndex != INDEX_NONE)
			{
				Character->EquipPart(EXWCM2DPartsType::Arrow, ArrowIndex);
			}
		}
	}

	for (int32 SlotIndex = 0; SlotIndex < (int32)EAppearanceSlot::Num; ++SlotIndex)
	{
		const EAppearanceSlot Slot = (EAppearanceSlot)SlotIndex;
		const EXWCM2DPartsType Type = (EXWCM2DPartsType)SlotIndex;

		// ⚠️ 两个跟随件都不在这个循环里处理 —— 理由见上面那段
		if (Slot == EAppearanceSlot::Arrow || Slot == EAppearanceSlot::HelmetHair)
		{
			continue;
		}

		const FName PartName = Appearance.Get(Slot);

		// ⭐ 空槽就是空槽 —— 这是合法状态（没戴头盔、手上没东西）
		if (PartName.IsNone())
		{
			Character->UnequipPart(Type);
			continue;
		}

		const int32 Index = FindPartIndex(Character->PartsTable, Slot, PartName);
		if (Index == INDEX_NONE)
		{
			// ⚠️⚠️ **要出声**：静默跳过的话，「目录和资产错开了」
			//    会表现为"这批人怎么都不戴头盔"，⭐ 查不到这儿来。
			UE_LOG(LogXW, Warning,
				TEXT("[XW.CM2DAppearanceBridge] Appearance bridge cannot resolve part %s in slot %s; treated as empty. Are the XWCore catalog and the asset table out of sync?"),
				GetAppearanceSlotId(Slot), *PartName.ToString());

			Character->UnequipPart(Type);
			++Unresolved;
			continue;
		}

		Character->EquipPart(Type, Index);
	}

	// --- ⭐ 四个染色目标 ---
	for (int32 ColorIndex = 0; ColorIndex < (int32)EAppearanceColor::Num; ++ColorIndex)
	{
		Character->SetColorTarget((EXWCM2DColorTarget)ColorIndex,
			FLinearColor(Appearance.Colors[ColorIndex]));
	}

	return Unresolved;
}

} // namespace XWCM2DAppearance
