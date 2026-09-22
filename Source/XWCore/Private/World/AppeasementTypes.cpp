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

// ⚠️ 2026-09-22：`MakeAbsorber` / `MakeRestorative` 随「安抚物压制失控者」删除。

// **人的理性容量**，⚠️ 不是城市的神性载量。
// ⭐⭐ 两个都能叫"扩容"，⚠️ 但一个撑城、一个撑人，发错对象整条晋升链不动。
FItemInstance MakeExpander(float CapacityBonus)
{
	FItemInstance Item = MakeGeneric();
	Item.Effects.Add({ EItemEffect::ReasonCapacity, CapacityBonus, NAME_None });
	return Item;
}

} // namespace XWAppeasement
