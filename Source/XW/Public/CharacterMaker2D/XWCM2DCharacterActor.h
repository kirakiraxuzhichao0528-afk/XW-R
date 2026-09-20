// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XWCM2DCharacterActor.generated.h"

class UXWCM2DCharacterComponent;

/**
 * 只包着一个 CM2D 组件的薄 Actor —— 为了能往关卡里摆一个、以及给验证脚本一个落脚点。
 *
 * ⚠️ 这不是「2D 角色在《虚无之前》里的最终形态」。朝向相机、与体素地图的尺寸对齐、
 * 捏人界面的预览，都是 S5 的事。这里只保证「能摆出来、能换装」。
 */
UCLASS()
class XW_API AXWCM2DCharacterActor : public AActor
{
	GENERATED_BODY()

public:
	AXWCM2DCharacterActor();

	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CM2D")
	TObjectPtr<UXWCM2DCharacterComponent> Character;

	/**
	 * 进游戏时自动建骨架。
	 * ⚠️ 必须有：`BuildRig` 建的是**运行时组件**，不会存进关卡 ——
	 * 编辑器里点按钮建好的那一套，PIE 一启动关卡重载就没了。
	 * 关掉的话要自己找时机调 `BuildRig`。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D")
	bool bBuildOnBeginPlay = true;

	/**
	 * 非空则进游戏后自动播这个片段（`Idle` / `Walk` / `Run` …）。
	 * ⭐ 纯粹为了「拖进关卡按下 PIE 就能看见动起来」，不然还得写蓝图去调 PlayAnimation。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D")
	FName AutoPlayClip;
};
