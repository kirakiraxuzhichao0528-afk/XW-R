// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "XWWebBridge.generated.h"

/**
 * 网页界面 → 游戏的 JS 桥（L9a 试验，2026-10-25）
 *
 * `SXWWebLayer` 用 `SWebBrowserView::BindUObject("xw", …)` 把它挂到网页里：
 * 网页里调 `window.ue.xw.sethover(true)`（UE 把函数名转成小写），这里收到。
 * 以后观察层的数据（顶栏、奏章……）也从这条桥走：游戏 → 网页用 `ExecuteJavascript`，网页 → 游戏调这里的函数。
 */
UCLASS()
class XW_API UXWWebBridge : public UObject
{
	GENERATED_BODY()

public:
	/** 鼠标下面是不是界面（网页按 elementFromPoint 判断；不是界面 = 地图，点击放给游戏） */
	UFUNCTION()
	void SetHover(bool bOverUI);

	/** 网页往游戏日志里写一行（试验记录用） */
	UFUNCTION()
	void Log(const FString& Text);

	TFunction<void(bool)> OnHover;
};
