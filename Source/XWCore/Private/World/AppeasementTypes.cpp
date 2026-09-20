// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AppeasementTypes.h"

namespace XWAppeasement
{

/**
 * ⭐ 占位构造 —— ⚠️ 它们产出的是**道具实例** `FItemInstance`。
 *
 * ⭐ 调用方拿到之后自己决定放在哪（`World.Items.Add` + 设 `Where`，
 *    或者走 `XWItems::PlaceInstance`）。
 */
static FItemInstance MakeGeneric()
{
	FItemInstance Item;
	Item.DefId = FName(TEXT("Appeasement.Generic"));
	return Item;
}

FItemInstance MakeAbsorber(float Absorption)
{
	FItemInstance Item = MakeGeneric();
	Item.Effects.Add({ EItemEffect::DivinityAbsorption, Absorption, NAME_None });
	// ⚠️ 占位：吸收型的顺手也撑一点设施载量 —— ⭐ 与旧实现保持一致
	Item.Effects.Add({ EItemEffect::DivinityCapacity, Absorption, NAME_None });
	return Item;
}

FItemInstance MakeRestorative(float RecoveryBonus)
{
	FItemInstance Item = MakeGeneric();
	Item.Effects.Add({ EItemEffect::ReasonRecovery, RecoveryBonus, NAME_None });
	return Item;
}

// ⚠️⚠️ **名字容易咬人**（2026-09-09）：⭐ 它给的是 `ReasonCapacity` ——
// **人的理性容量**，⚠️ 不是城市的神性载量（那是 `MakeAbsorber` 的第二个效果）。
// ⭐⭐ 两个都能叫"扩容"，⚠️ 但一个撑城、一个撑人，发错对象整条晋升链不动。
FItemInstance MakeExpander(float CapacityBonus)
{
	FItemInstance Item = MakeGeneric();
	Item.Effects.Add({ EItemEffect::ReasonCapacity, CapacityBonus, NAME_None });
	return Item;
}

} // namespace XWAppeasement
