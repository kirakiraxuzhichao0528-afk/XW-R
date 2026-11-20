// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonFactory.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"

namespace XWPersonFactory
{
FPersonality RollPersonality(FRandomStream& Stream)
{
	// 重做落地 0a（2026-10-17）：按人群比例抽十六型，再按标准分加浮动给八维（`Entity/Personality`）。
	// 原来是随机作答 11 道占位题再套四根轴，那份问卷已删。
	return XWPersonality::Roll(Stream);
}

} // namespace XWPersonFactory
