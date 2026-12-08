// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class SWidget;
struct FSlateBrush;

/**
 * 界面上画人的头像：纸娃娃头肩（`AXWPortraitStudio` 拍的），拿不到时退回剪影。
 *
 * | 项 | 做法 |
 * | --- | --- |
 * | 取图 | 每次绘制向拍照间要这个人的画刷；还没拍好就先画剪影，拍好那一帧换上（一帧拍一张，几十人的列表半秒内补齐） |
 * | 不拍 | 没有渲染（无头）、纸娃娃建不起来、没成年（外观是成人的身形，孩子仍画剪影）、查不到这个人 |
 * | 拍照间 | 第一次要头像时在当前游戏世界里生成一个，之后复用；换了世界（读档、回标题）重新生成 |
 */
namespace XWC3Portrait
{
	/** 这个人的头像画刷；拿不到返回空（调用方画剪影） */
	const FSlateBrush* Brush(FPersonHandle Person);

	/** 带框的头像：框 + 纸娃娃头肩，拿不到时同 `XWC3::Portrait` 的剪影。bDim：灰着画（死了、不在场） */
	TSharedRef<SWidget> Make(FPersonHandle Person, const FString& Frame, const FLinearColor& Face, float Size, bool bDim = false);

	/** 圆章里的人：纸娃娃头肩（取内切的方块），拿不到时画「人」图标（IconPad 是图标离圆章边的距离）。只给圆章里面那一层，圆章框由调用方画 */
	TSharedRef<SWidget> InRing(FPersonHandle Person, float Size, float IconPad);

	/** 拍照间现状（开发命令 XW.Portrait） */
	FString Describe();
}
