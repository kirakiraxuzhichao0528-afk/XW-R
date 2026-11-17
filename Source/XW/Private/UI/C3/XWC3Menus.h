// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * C3 第 11 步：右键菜单的内容（规格-11 三之二，界面风格卡 U13）。地图上右键一个人、一座城、一格地，出同一套菜单：
 *   头一行名字与身份；查看 → 权能 → 跳转；权能那几项右边紫色小字写花费，做不了的灰着写原因（原因一律用指令层检查给的文字）。
 *   一格上有人又有城时出人的（人 > 城 > 地块，11-1 甲），最后一组多跳转项。第 12 步起各面板直接调这里的 Person / City。
 * 查看人物 / 城市 / 地块 / 探索点由那一步的面板登记打开法（`SetOpener`）；没登记的灰着写「第 N 步」。
 */
namespace XWC3Menus
{
	/** 鼠标下这一格：人 > 城 > 地块 */
	void ShowForTile(int32 Tile, const FVector2D& ScreenPos);
	void ShowPerson(FPersonHandle Person, const FVector2D& ScreenPos);
	void ShowCity(FCityHandle City, const FVector2D& ScreenPos);

	/** 面板那一步登记：Kind = Person · City · Tile · Explore */
	void SetPersonOpener(TFunction<void(FPersonHandle)> Open);
	void SetCityOpener(TFunction<void(FCityHandle)> Open);
	void SetTileOpener(FName Kind, TFunction<void(int32)> Open);
}
