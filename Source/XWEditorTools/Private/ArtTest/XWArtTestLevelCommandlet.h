// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "XWArtTestLevelCommandlet.generated.h"

/**
 * 生成美术测试关卡 /Game/XW/Maps/L_XWArtTest（2026-10-14，计划 `3-计划/美术测试关卡.md` A-4）。
 *
 * 关卡里放：AXWArtTestHex、平行光、按游戏角度（俯角 55°、Yaw 90°、距离 1200）摆的相机、
 * 一个全局后期盒（固定曝光、关掉色调曲线等，让不受光的贴图显示原画颜色）。
 * 已有同名关卡会被覆盖。
 *
 * UnrealEditor-Cmd.exe XW.uproject -run=XWArtTestLevel -ImageDir="<贴图目录>"
 */
UCLASS()
class UXWArtTestLevelCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UXWArtTestLevelCommandlet();

	virtual int32 Main(const FString& Params) override;
};
