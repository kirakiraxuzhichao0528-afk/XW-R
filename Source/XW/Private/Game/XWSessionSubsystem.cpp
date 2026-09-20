// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWSessionSubsystem.h"

#include "Game/XWNewGameConfigIO.h"

void UXWSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// ⭐ 没有文件或读不了就保持默认值 —— 下次点「新游戏」就是上次开局时的参数
	XWNewGameConfigIO::Load(NewGameConfig);
}

void UXWSessionSubsystem::SaveLastConfig() const
{
	XWNewGameConfigIO::Save(NewGameConfig);
}
