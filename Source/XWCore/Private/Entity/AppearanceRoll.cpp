// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/AppearanceTypes.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Algo/AllOf.h"
#include "Core/XWText.h"

const TCHAR* GetAppearanceSlotId(EAppearanceSlot Slot)
{
	switch (Slot)
	{
	case EAppearanceSlot::Eye:        return TEXT("Eye");
	case EAppearanceSlot::Hair:       return TEXT("Hair");
	case EAppearanceSlot::Helmet:     return TEXT("Helmet");
	case EAppearanceSlot::Beard:      return TEXT("Beard");
	case EAppearanceSlot::Chest:      return TEXT("Chest");
	case EAppearanceSlot::Sword:      return TEXT("Sword");
	case EAppearanceSlot::Axe:        return TEXT("Axe");
	case EAppearanceSlot::Bow:        return TEXT("Bow");
	case EAppearanceSlot::Shield:     return TEXT("Shield");
	case EAppearanceSlot::Wand:       return TEXT("Wand");
	case EAppearanceSlot::Staff:      return TEXT("Staff");
	case EAppearanceSlot::Spear:      return TEXT("Spear");
	case EAppearanceSlot::Blunt:      return TEXT("Blunt");
	case EAppearanceSlot::Crossbow:   return TEXT("Crossbow");
	case EAppearanceSlot::SubItem:    return TEXT("SubItem");
	case EAppearanceSlot::Arrow:      return TEXT("Arrow");
	case EAppearanceSlot::HelmetHair: return TEXT("HelmetHair");
	case EAppearanceSlot::Skin:       return TEXT("Skin");
	default:                          return TEXT("Unknown");
	}
}

const TCHAR* GetAppearanceSlotName(EAppearanceSlot Slot)
{
	switch (Slot)
	{
	case EAppearanceSlot::Eye:        return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Eye"));
	case EAppearanceSlot::Hair:       return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Hair"));
	case EAppearanceSlot::Helmet:     return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Helmet"));
	case EAppearanceSlot::Beard:      return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Beard"));
	case EAppearanceSlot::Chest:      return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Chest"));
	case EAppearanceSlot::Sword:      return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Sword"));
	case EAppearanceSlot::Axe:        return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Axe"));
	case EAppearanceSlot::Bow:        return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Bow"));
	case EAppearanceSlot::Shield:     return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Shield"));
	case EAppearanceSlot::Wand:       return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Wand"));
	case EAppearanceSlot::Staff:      return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Staff"));
	case EAppearanceSlot::Spear:      return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Spear"));
	case EAppearanceSlot::Blunt:      return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Blunt"));
	case EAppearanceSlot::Crossbow:   return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Crossbow"));
	case EAppearanceSlot::SubItem:    return XWText::Ptr(TEXT("Enum.EAppearanceSlot.SubItem"));
	case EAppearanceSlot::Arrow:      return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Arrow"));
	case EAppearanceSlot::HelmetHair: return XWText::Ptr(TEXT("Enum.EAppearanceSlot.HelmetHair"));
	case EAppearanceSlot::Skin:       return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Skin"));
	default:                          return XWText::Ptr(TEXT("Enum.EAppearanceSlot.Default"));
	}
}

const TCHAR* GetAppearanceColorName(EAppearanceColor Target)
{
	switch (Target)
	{
	case EAppearanceColor::Skin:  return XWText::Ptr(TEXT("Enum.EAppearanceColor.Skin"));
	case EAppearanceColor::Hair:  return XWText::Ptr(TEXT("Enum.EAppearanceColor.Hair"));
	case EAppearanceColor::Eye:   return XWText::Ptr(TEXT("Enum.EAppearanceColor.Eye"));
	case EAppearanceColor::Beard: return XWText::Ptr(TEXT("Enum.EAppearanceColor.Beard"));
	default:                      return XWText::Ptr(TEXT("Enum.EAppearanceColor.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetAppearanceColorName */
const TCHAR* GetAppearanceColorId(EAppearanceColor Value)
{
	switch (Value)
	{
	case EAppearanceColor::Skin: return TEXT("Skin");
	case EAppearanceColor::Hair: return TEXT("Hair");
	case EAppearanceColor::Eye: return TEXT("Eye");
	case EAppearanceColor::Beard: return TEXT("Beard");
	default: return TEXT("?");
	}
}

FString FAppearance::ToString() const
{
	TArray<FString> Parts_;
	for (int32 Index = 0; Index < (int32)EAppearanceSlot::Num; ++Index)
	{
		if (Parts[Index].IsNone()) { continue; }   // ⭐ 空槽不占篇幅
		Parts_.Add(FString::Printf(TEXT("%s=%s"),
			GetAppearanceSlotName((EAppearanceSlot)Index), *Parts[Index].ToString()));
	}
	return Parts_.Num() > 0 ? FString::Join(Parts_, TEXT(" ")) : TEXT("(no appearance)");
}


namespace XWAppearance
{
namespace
{
	FName PickFrom(EAppearanceSlot Slot, FRandomStream& Stream)
	{
		const TArrayView<const FName> Pool = GetParts(Slot);
		if (Pool.Num() == 0) { return NAME_None; }
		return Pool[Stream.RandRange(0, Pool.Num() - 1)];
	}

	// ------------------------------------------------------------------
	// ⭐⭐ 四张色板（2026-09-19）
	// ------------------------------------------------------------------
	//
	//   ⚠️⚠️ 之前这儿是**纯随机 RGB 40~235** ——
	//      ⭐ 当时的想法是“滚出绿皮肤蓝胡子，正好让人一眼看出没配色板”；
	//      ⚠️ 实机上的效果是用户以为**染色系统根本没接上**。
	//      ⭐⭐ 教训：“故意做得难看”和“坟了”在画面上长得一模一样。
	//
	//   ⏳ 色板是**占位的合理值**，不是美术定稿；
	//      ⭐ 2026-09-27 起在 `Content/XW/Data/Palettes.csv`（ER-6-10D D-7）。

	/** 一张色板：条目 + 只有颜色的一份（给 `GetColorPalette`） */
	struct FPalette
	{
		TArray<FAppearancePaletteEntry> Entries;
		TArray<FColor> Colors;
	};

	const TCHAR* PaletteFile = TEXT("Palettes.csv");

	FPalette& SkinPalette() { static FPalette P; return P; }
	FPalette& HairPalette() { static FPalette P; return P; }
	bool& PaletteLoaded() { static bool b = false; return b; }

	/**
	 * 读 `Palettes.csv`（2026-09-27 起数据驱动，ER-6-10D D-7；原来写死在这个文件里，靠 Git 兜底）。
	 * 表中顺序就是抽签顺序；肤色标「深色」的只配发色里标「深色」的那几条。
	 */
	void LoadPalettes(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Palette"), TEXT("Color"), TEXT("Dark") };   // 颜色名在文字表 Palettes.<Palette>.<RRGGBB>.Name（日语版 T-7）
		FPalette Skin, Hair;
		FXWCsvTable T;
		XWData::LoadCsv(PaletteFile, Required, T, OutErrors);

		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString& Which = T.Get(Row, T.FindColumn(TEXT("Palette")));
			FPalette* Target = Which == GetAppearanceColorId(EAppearanceColor::Skin) ? &Skin
				: Which == GetAppearanceColorId(EAppearanceColor::Hair) ? &Hair : nullptr;
			if (!Target)
			{
				OutErrors.Add(FString::Printf(TEXT("%s must be Skin / Hair, got \"%s\""), *T.Where(Row, TEXT("Palette")), *Which));
				continue;
			}

			const FString& Text = T.Get(Row, T.FindColumn(TEXT("Color")));
			const bool bHexOk = Text.Len() == 7 && Text[0] == TCHAR('#')
				&& Algo::AllOf(Text.RightChop(1), [](TCHAR C) { return FChar::IsHexDigit(C); });
			if (!bHexOk)
			{
				OutErrors.Add(FString::Printf(TEXT("%s must be #RRGGBB, got \"%s\""), *T.Where(Row, TEXT("Color")), *Text));
				continue;
			}

			FAppearancePaletteEntry Entry;
			Entry.Color = FColor::FromHex(Text);
			Entry.Name = XWData::Text(TEXT("Palettes"), Which + TEXT(".") + Text.RightChop(1).ToUpper(), TEXT("Name"));
			if (!XWData::ParseBoolCell(T, Row, T.FindColumn(TEXT("Dark")), Entry.bDark, OutErrors)) { continue; }
			Target->Colors.Add(Entry.Color);
			Target->Entries.Add(MoveTemp(Entry));
		}

		if (Skin.Entries.Num() == 0) { OutErrors.Add(FString::Printf(TEXT("%s has no skin color"), PaletteFile)); }
		if (Hair.Entries.Num() == 0) { OutErrors.Add(FString::Printf(TEXT("%s has no hair color"), PaletteFile)); }
		const bool bAnyDarkSkin = Skin.Entries.ContainsByPredicate([](const FAppearancePaletteEntry& E) { return E.bDark; });
		const bool bAnyDarkHair = Hair.Entries.ContainsByPredicate([](const FAppearancePaletteEntry& E) { return E.bDark; });
		if (bAnyDarkSkin && !bAnyDarkHair)
		{
			OutErrors.Add(FString::Printf(TEXT("%s has dark skin colors but no hair color marked dark (dark skin only picks dark hair)"), PaletteFile));
		}
		// 出错时留空表：RollColors 见空表就不染色，开局检查已经拦下
		if (bAnyDarkSkin && !bAnyDarkHair) { Skin = FPalette(); Hair = FPalette(); }

		SkinPalette() = MoveTemp(Skin);
		HairPalette() = MoveTemp(Hair);
		PaletteLoaded() = true;
	}

	FXWDataTableRegistrar GPaletteTable(TEXT("Palettes"), [](TArray<FString>& OutErrors) { LoadPalettes(OutErrors); });
	FXWTextRefreshRegistrar GPaletteText([]()
	{
		auto Refill = [](FPalette& P, EAppearanceColor Which)
		{
			for (FAppearancePaletteEntry& E : P.Entries) { E.Name = XWData::Text(TEXT("Palettes"), FString(GetAppearanceColorId(Which)) + FString::Printf(TEXT(".%02X%02X%02X"), E.Color.R, E.Color.G, E.Color.B), TEXT("Name")); }
		};
		Refill(SkinPalette(), EAppearanceColor::Skin);
		Refill(HairPalette(), EAppearanceColor::Hair);
	});   // 切语言时重填显示文字（日语版 T-7）

	void EnsurePalettes()
	{
		if (PaletteLoaded()) { return; }
		TArray<FString> Errors;
		LoadPalettes(Errors);
		XWData::LogErrors(TEXT("Palettes"), Errors);
	}

	// ⏳ **没有瞳色表** —— ⭐ 瞳孔预设自带颜色，不参与染色。
	//    ⚠️ 要接上的话四处一起：一张瞳色表 + `GetColorPalette` 的分支
	//    + `RollColors` 的那一行 + `XWCM2DCharacterComponent::BuildColorTargets`。


	/**
	 * ⭐⭐ 滚一套颜色（四个目标一起滚）。
	 *
	 * ⚠️⚠️ **不能逐个独立滚** —— 这是它不写成四次调用的原因：
	 *   ⭐ 胡须和头发不同色的人是很少数，而独立滚会让**一半的人**都那样；
	 *   ⭐ 深肤色 + 金发同理。
	 */
	void RollColors(FAppearance& Out, FRandomStream& Stream)
	{
		EnsurePalettes();
		const FPalette& Skin = SkinPalette();
		const FPalette& HairTable = HairPalette();
		if (Skin.Colors.Num() == 0 || HairTable.Colors.Num() == 0) { return; }

		const int32 SkinIndex = Stream.RandRange(0, Skin.Colors.Num() - 1);
		Out.Colors[(int32)EAppearanceColor::Skin] = Skin.Colors[SkinIndex];

		// ⭐ 深肤色只从**深色发**里挑（色板里标「深色」的那几条，按表中顺序）——
		//    ⚠️ 只是个粗略的合理性约束，⏳ 真要做地域/血统关联，那是文明与人口那一层的事。
		FColor Hair;
		if (Skin.Entries[SkinIndex].bDark)
		{
			TArray<FColor, TInlineAllocator<16>> Dark;
			for (const FAppearancePaletteEntry& Entry : HairTable.Entries) { if (Entry.bDark) { Dark.Add(Entry.Color); } }
			Hair = Dark[Stream.RandRange(0, Dark.Num() - 1)];
		}
		else
		{
			Hair = HairTable.Colors[Stream.RandRange(0, HairTable.Colors.Num() - 1)];
		}

		Out.Colors[(int32)EAppearanceColor::Hair]  = Hair;

		// --- ⚠️⚠️ 瞳色：**停用**（用户 2026-09-19）---
		//
		//   ⭐ 20 个瞳孔预设本来就各自带颜色，再叠一层染色是多的。
		//   ⭐⭐ 源包里 Eye 的 `canChangeColor` 本来就是 **0** ——
		//      开染色是 2026-09-18 的一个**决定**，现在撤回，等于回到源数据的意思。
		//
		//   ⚠️ 置白 = **不上色**（`SetColorTarget` 乘上去的是白就等于原样），
		//      ⭐ 而不是"滚了一个白色的瞳孔"。
		//   ⚠️⚠️ 枚举项 `EAppearanceColor::Eye` **保留不删** ——
		//      它与 CM2D 的 `EXWCM2DColorTarget` 有逐项 `static_assert`，
		//      删掉会让后面的须色整体错位。这里是**停用，不是删除**。
		Out.Colors[(int32)EAppearanceColor::Eye]   = FColor::White;

		// ⭐ 须色跟着发色走。⚠️ 不跟的话会滚出黑发金胡子。
		Out.Colors[(int32)EAppearanceColor::Beard] = Hair;
	}

	/** 某个分组里都有哪些槽 */
	void CollectSlotsOfGroup(EAppearanceGroup Group, TArray<EAppearanceSlot>& Out)
	{
		Out.Reset();
		for (int32 Index = 0; Index < (int32)EAppearanceSlot::Num; ++Index)
		{
			const EAppearanceSlot Slot = (EAppearanceSlot)Index;
			if (GetGroup(Slot) == Group && GetParts(Slot).Num() > 0)
			{
				Out.Add(Slot);
			}
		}
	}

	/**
	 * ⭐⭐ 一只手上**最多挂一件**。
	 *
	 * ⚠️⚠️ 这是逐槽独立滚做不到的那条：右手那一组有八个槽
	 *    （剑/斧/弓/短杖/法杖/矛/钝器/弩），⭐ 各滚各的就会滚出
	 *    一个同时握着四种武器的人 —— 而画面上那**看着像美术穿帮**，
	 *    查不到这里来。
	 */
	void RollOneOfGroup(FAppearance& Out, EAppearanceGroup Group,
		float ChanceEmpty, FRandomStream& Stream)
	{
		// ⚠️ 不叫 `Slots`：`AppearanceContent.cpp` 里有一张同名的命名空间级数组，
		//    ⭐⭐ unity build 把两个文件并进同一个编译单元时 C4459 直接报错（NB.0 碰到）。
		TArray<EAppearanceSlot> GroupSlots;
		CollectSlotsOfGroup(Group, GroupSlots);
		if (GroupSlots.Num() == 0) { return; }

		if (ChanceEmpty > 0.0f && Stream.FRand() < ChanceEmpty)
		{
			return;   // ⭐ 空着手
		}

		const EAppearanceSlot Chosen = GroupSlots[Stream.RandRange(0, GroupSlots.Num() - 1)];
		Out.Set(Chosen, PickFrom(Chosen, Stream));
	}
}


TArrayView<const FAppearancePaletteEntry> GetPaletteEntries(EAppearanceColor Target)
{
	EnsurePalettes();
	switch (Target)
	{
	case EAppearanceColor::Skin: return SkinPalette().Entries;
	case EAppearanceColor::Eye:  return TArrayView<const FAppearancePaletteEntry>();
	default:                     return HairPalette().Entries;
	}
}

TArrayView<const FColor> GetColorPalette(EAppearanceColor Target)
{
	switch (Target)
	{
	case EAppearanceColor::Skin:  EnsurePalettes(); return SkinPalette().Colors;

	// ⚠️⚠️ 瞳色**停用** —— ⭐ 返回空表，界面据此不显示色板。
	//    ⭐⭐ 返回一张用不上的表比返回空更糟：界面会照着画出来，
	//    而点了没有任何效果（`BuildColorTargets` 已经不认这个目标了）。
	case EAppearanceColor::Eye:   return TArrayView<const FColor>();

	// ⭐ 发与须同一张表 —— ⚠️ 滚的时候须色**等于**发色，
	//    手调时给的选择范围也该是同一批，否则会出现"手调不出随机生成的那个组合"。
	case EAppearanceColor::Hair:
	case EAppearanceColor::Beard:
	default:                      EnsurePalettes(); return HairPalette().Colors;
	}
}


FAppearance Roll(FRandomStream& Stream, EGender Gender)
{
	FAppearance Out;

	// ⚠️ 目录没生成过的话直接返回空的 —— ⭐ 别硬编一套假外观，
	//    那会让「脚本没跑」伪装成「这个人长得很朴素」。
	if (!IsCatalogueLoaded())
	{
		return Out;
	}

	// --- ⭐⭐ 必填：眼睛 / 头发 / 衣服（用户 2026-09-19 定）---
	//
	//   ⚠️ 原包里眼睛与皮肤 `canToggle = false` —— 人不能没有眼睛。
	//   ⭐ 皮肤那一槽**没有部件**（`n = 0`），它只承载颜色。
	//
	//   ⚠️⚠️ 头发与衣服原来是**可空**的（35% 概率），
	//      ⭐ 于是滚出来一堆光头裸上身的人。用户实机后定成必填。
	for (EAppearanceSlot Slot : { EAppearanceSlot::Eye, EAppearanceSlot::Hair,
		EAppearanceSlot::Chest })
	{
		Out.Set(Slot, PickFrom(Slot, Stream));
	}

	// --- ⭐ 头盔：不强制 ---
	if (Stream.FRand() >= XWParams::Get<FAppearanceParams>().EmptyChance)
	{
		Out.Set(EAppearanceSlot::Helmet, PickFrom(EAppearanceSlot::Helmet, Stream));
	}

	// --- ⭐⭐ 胡子：**女性不滚** ---
	//
	//   ⚠️ 用户 2026-09-19：「女性不该有胡子」。
	//   ⭐ 这里是**整段跳过**而不是滚完再清 —— 见头文件里关于"流会被推一格"的那段。
	if (Gender != EGender::Female && Stream.FRand() >= XWParams::Get<FAppearanceParams>().EmptyChance)
	{
		Out.Set(EAppearanceSlot::Beard, PickFrom(EAppearanceSlot::Beard, Stream));
	}

	// --- ⭐⭐ 两只手，每只最多一件 ---
	//
	//   ⚠️⚠️ **右手必出**（ChanceEmpty = 0）—— 用户定：
	//      ⭐ 这套美术的手基本是握持物撑起来的，两手空空看着很怪。
	RollOneOfGroup(Out, EAppearanceGroup::HandRight, 0.0f, Stream);

	//   ⭐⭐ **弓 / 弩是双手武器** —— ⚠️ 右手拿弓、左手再挂个盾，
	//      画面上是明显的穿帮，而它看着像美术问题，查不到这里来。
	{
		const bool bTwoHanded =
			!Out.Get(EAppearanceSlot::Bow).IsNone()
			|| !Out.Get(EAppearanceSlot::Crossbow).IsNone();

		if (!bTwoHanded)
		{
			RollOneOfGroup(Out, EAppearanceGroup::HandLeft, XWParams::Get<FAppearanceParams>().LeftHandEmptyChance, Stream);
		}
	}

	// --- ⭐⭐ 跟随件 ---
	//
	//   ⚠️ 箭跟着弓弩 —— ⭐ 没弓的人背一壶箭是穿帮。
	//      ⭐ 箭的**款式是真的要选的**（10 种），所以它该存。
	{
		const bool bHasRangedWeapon =
			!Out.Get(EAppearanceSlot::Bow).IsNone()
			|| !Out.Get(EAppearanceSlot::Crossbow).IsNone();

		if (bHasRangedWeapon)
		{
			Out.Set(EAppearanceSlot::Arrow, PickFrom(EAppearanceSlot::Arrow, Stream));
		}
	}

	// --- ⚠️⚠️ 盔下发**一律不滚**（2026-09-19 修 bug 时定）---
	//
	//   ⭐⭐ 它是**完全派生**的，存下来只会害人：
	//      - **索引**由头发决定（`EquipPart` 里「换发型时头盔版头发要换成同一款」）
	//      - **可见性**由「有没有头发 × 有没有头盔」的三态联动决定
	//
	//   ⚠️⚠️ 存过一次的代价是真的踩到了：桥接层照着这份冗余数据去装，
	//      `EquipPart` 的"卸下过就恢复可见"分支把盔下发硬显示出来，
	//      而联动只在装头发 / 头盔时才跑 —— ⭐ 结果**给头发染色会多出一层头发贴图**。
	//      经过在 `docs/踩坑日志.md` 2026-09-19 那条。
	//
	//   ⏳ 这里留成空槽而不是把枚举项删掉：⚠️ `EAppearanceSlot` 与
	//      `EXWCM2DPartsType` 有逐项 `static_assert`，删一项会让后面的整体错位。

	// --- ⭐ 四个染色目标（一起滚，互相约束）---
	RollColors(Out, Stream);

	return Out;
}

} // namespace XWAppearance
