// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "XWArtStyleLevelCommandlet.generated.h"

/**
 * 生成画风对比小样关卡 /Game/XW/Maps/L_XWArtStyle（2026-10-18，计划 `DevDocs/5-Flow/Plans/画风对比小样.md` R-1）。
 *
 * 照美术测试关卡（XWArtTestLevelCommandlet）摆：AXWArtStyleSample、会投影的太阳 + 不投影的补光、
 * 游戏角度的相机（俯角 55°、Yaw 90°、距离 1200、FOV 90）、固定曝光的全局后期。已有同名关卡会被覆盖。
 *
 * UnrealEditor-Cmd.exe XW.uproject -run=XWArtStyleLevel
 */
UCLASS()
class UXWArtStyleLevelCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UXWArtStyleLevelCommandlet();

	virtual int32 Main(const FString& Params) override;
};
