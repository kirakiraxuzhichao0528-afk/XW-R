// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonFactory.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"

namespace XWPersonFactory
{
FPersonality RollPersonality(FRandomStream& Stream)
{
	// 按人群比例抽十六型，再按标准分加浮动给八维（`Entity/Personality`）。
	return XWPersonality::Roll(Stream);
}

} // namespace XWPersonFactory
