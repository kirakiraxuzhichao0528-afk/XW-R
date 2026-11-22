// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 神的状态机的可调参数。⏳ 全是占位数值 */
struct FDivineStateParams
{
	/**
	 * ⭐ 一位神晋升古神时分化出几份特质。
	 *
	 * ⏳ 占位 **1**（2026-09-04 用户改：2 → 1）——
	 * ⭐ 于是「准神上限 = 已成为古神的神的数量」是**精确的 1 : 1**。
	 */
	int32 TraitsPerGod = 1;

};
