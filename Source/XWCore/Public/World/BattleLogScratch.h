// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 观战记录放在世界临时块里的东西（`FWorldScratch::BattleLog`；不进存档，读档清空）。只放结构，别带重头。

#include "CoreMinimal.h"

namespace XWBattleLog { struct FLog; }

struct FBattleLogScratch
{
	/** 这个世界最近两年的观战记录（`BattleLog.cpp` 第一次用时建）；记录类型重，这里只放共享指针，头里不用知道它长什么样 */
	TSharedPtr<XWBattleLog::FLog> Log;
};
