// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/AppearanceTypes.h"

const TCHAR* GetAppearanceSlotName(EAppearanceSlot Slot)
{
	switch (Slot)
	{
	case EAppearanceSlot::Eye:        return TEXT("眼睛");
	case EAppearanceSlot::Hair:       return TEXT("头发");
	case EAppearanceSlot::Helmet:     return TEXT("头盔");
	case EAppearanceSlot::Beard:      return TEXT("胡须");
	case EAppearanceSlot::Chest:      return TEXT("上身");
	case EAppearanceSlot::Sword:      return TEXT("剑");
	case EAppearanceSlot::Axe:        return TEXT("斧");
	case EAppearanceSlot::Bow:        return TEXT("弓");
	case EAppearanceSlot::Shield:     return TEXT("盾");
	case EAppearanceSlot::Wand:       return TEXT("短杖");
	case EAppearanceSlot::Staff:      return TEXT("法杖");
	case EAppearanceSlot::Spear:      return TEXT("矛");
	case EAppearanceSlot::Blunt:      return TEXT("钝器");
	case EAppearanceSlot::Crossbow:   return TEXT("弩");
	case EAppearanceSlot::SubItem:    return TEXT("副手物件");
	case EAppearanceSlot::Arrow:      return TEXT("箭");
	case EAppearanceSlot::HelmetHair: return TEXT("盔下发");
	case EAppearanceSlot::Skin:       return TEXT("肤色");
	default:                          return TEXT("未知槽位");
	}
}

const TCHAR* GetAppearanceColorName(EAppearanceColor Target)
{
	switch (Target)
	{
	case EAppearanceColor::Skin:  return TEXT("肤色");
	case EAppearanceColor::Hair:  return TEXT("发色");
	case EAppearanceColor::Eye:   return TEXT("瞳色");
	case EAppearanceColor::Beard: return TEXT("须色");
	default:                      return TEXT("未知染色目标");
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
	return Parts_.Num() > 0 ? FString::Join(Parts_, TEXT(" ")) : TEXT("（空外观）");
}


namespace XWAppearance
{
namespace
{
	/** ⏳ 占位概率：一个能空着的槽，有多大机会真的空着 */
	constexpr float EmptyChance = 0.35f;

	/**
	 * ⭐ 左手（盾 / 副手物件）空着的概率。
	 *
	 * ⚠️⚠️ **右手不再走这个数** —— 用户 2026-09-19 定「右手必有」：
	 *    ⭐ 这套美术的手基本是握持物撑起来的，⚠️ 空着两只手的人看着很怪，
	 *    ⭐⭐ 而旧值 0.70 会让**七成的人两手空空**。
	 */
	constexpr float LeftHandEmptyChance = 0.70f;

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
	//   ⏳ 这四张表是**占位的合理值**，不是美术定稿；
	//      ⭐ 数据外置到 `Data/` 那一整块挂在重构日志 H-13。

	/** 肤色：由浅到深 */
	constexpr FColor SkinTones[] = {
		FColor(255, 228, 196), FColor(245, 210, 172), FColor(232, 190, 148),
		FColor(214, 167, 121), FColor(193, 143,  95), FColor(166, 116,  72),
		FColor(134,  90,  55), FColor(105,  68,  42), FColor( 80,  51,  32),
	};

	/** ⭐ 深肤色的分界下标 —— ⚠️ 用来限制发色，见下 */
	constexpr int32 DarkSkinFrom = 5;

	/** 发色：前六个是深色系，后四个是浅色系 */
	constexpr FColor HairTones[] = {
		FColor( 28,  22,  20),  // 黑
		FColor( 52,  36,  26),  // 深褐
		FColor( 82,  54,  34),  // 褐
		FColor(120,  78,  44),  // 红褐
		FColor(138, 132, 126),  // 灰
		FColor(220, 216, 208),  // 白
		FColor(150, 104,  60),  // 浅褐
		FColor(186, 146,  90),  // 亚麻
		FColor(216, 180, 108),  // 金
		FColor(164,  74,  38),  // 红
	};
	constexpr int32 DarkHairCount = 6;

	// ⏳ **没有瞳色表** —— ⭐ 瞳孔预设自带颜色，不参与染色。
	//    ⚠️ 要接上的话四处一起：一张瞳色表 + `GetColorPalette` 的分支
	//    + `RollColors` 的那一行 + `XWCM2DCharacterComponent::BuildColorTargets`。

	template <int32 N>
	FColor Pick(const FColor (&Table)[N], FRandomStream& Stream, int32 Count = N)
	{
		return Table[Stream.RandRange(0, FMath::Clamp(Count, 1, N) - 1)];
	}

	/**
	 * ⭐⭐ 滚一套颜色（四个目标一起滚）。
	 *
	 * ⚠️⚠️ **不能逐个独立滚** —— 这是它不写成四次调用的原因：
	 *   ⭐ 胡须和头发不同色的人是很少数，而独立滚会让**一半的人**都那样；
	 *   ⭐ 深肤色 + 金发同理。
	 */
	void RollColors(FAppearance& Out, FRandomStream& Stream)
	{
		const int32 SkinIndex = Stream.RandRange(0, UE_ARRAY_COUNT(SkinTones) - 1);
		Out.Colors[(int32)EAppearanceColor::Skin] = SkinTones[SkinIndex];

		// ⭐ 深肤色只从**深色发**里挑 —— ⚠️ 只是个粗略的合理性约束，
		//    ⏳ 真要做地域/血统关联，那是文明与人口那一层的事。
		const int32 HairLimit = (SkinIndex >= DarkSkinFrom)
			? DarkHairCount : UE_ARRAY_COUNT(HairTones);
		const FColor Hair = Pick(HairTones, Stream, HairLimit);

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


TArrayView<const FColor> GetColorPalette(EAppearanceColor Target)
{
	switch (Target)
	{
	case EAppearanceColor::Skin:  return MakeArrayView(SkinTones, UE_ARRAY_COUNT(SkinTones));

	// ⚠️⚠️ 瞳色**停用** —— ⭐ 返回空表，界面据此不显示色板。
	//    ⭐⭐ 返回一张用不上的表比返回空更糟：界面会照着画出来，
	//    而点了没有任何效果（`BuildColorTargets` 已经不认这个目标了）。
	case EAppearanceColor::Eye:   return TArrayView<const FColor>();

	// ⭐ 发与须同一张表 —— ⚠️ 滚的时候须色**等于**发色，
	//    手调时给的选择范围也该是同一批，否则会出现"手调不出随机生成的那个组合"。
	case EAppearanceColor::Hair:
	case EAppearanceColor::Beard:
	default:                      return MakeArrayView(HairTones, UE_ARRAY_COUNT(HairTones));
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
	if (Stream.FRand() >= EmptyChance)
	{
		Out.Set(EAppearanceSlot::Helmet, PickFrom(EAppearanceSlot::Helmet, Stream));
	}

	// --- ⭐⭐ 胡子：**女性不滚** ---
	//
	//   ⚠️ 用户 2026-09-19：「女性不该有胡子」。
	//   ⭐ 这里是**整段跳过**而不是滚完再清 —— 见头文件里关于"流会被推一格"的那段。
	if (Gender != EGender::Female && Stream.FRand() >= EmptyChance)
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
			RollOneOfGroup(Out, EAppearanceGroup::HandLeft, LeftHandEmptyChance, Stream);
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
