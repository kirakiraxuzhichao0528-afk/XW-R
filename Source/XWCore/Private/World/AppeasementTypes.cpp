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
FItemInstance MakeGeneric()
{
	FItemInstance Item;
	Item.DefId = FName(TEXT("Appeasement.Generic"));
	return Item;
}

// ⚠️ 2026-09-22：`MakeAbsorber` / `MakeRestorative` 随「安抚物压制失控者」删除。

// ⚠️⚠️ 2026-09-22：`MakeExpander` 删除 —— ⭐ 整套道具效果已经没有了，
//    它除了塞一条 `ReasonCapacity` 之外什么也不做。
//    ⭐⭐ 调用方（建城自带安抚物）改用 `MakeGeneric`。

} // namespace XWAppeasement
