// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "World/Modifiers.h"

/** 开发命令 `XW.Mod.Add` 挂上的一条调试修改器：读哪个对象、给什么 */
struct FDevModifier
{
	FModifierTarget Target;
	FModifierHit Hit;
};

/**
 * 开发命令挂的调试修改器（`XW.Mod.Add` 加、`XW.Mod.Clear` 清，`Game/XWDevCommandsCity.cpp` 的提供方读）。
 * 放在世界的临时块里：只对挂上它的那个世界生效，读档、换一局就没了；不进存档。
 */
struct FDevModifierScratch
{
	TArray<FDevModifier> Entries;
};
