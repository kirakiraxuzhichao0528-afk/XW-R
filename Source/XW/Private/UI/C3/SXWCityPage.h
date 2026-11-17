// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * C3 第 13 步：城市面板（规格-13，样张 c3-flow/21-城市面板 第四版）。面板层，压暗的大地图上一块 P1 面板
 * （只读面板统一框：left 112、top 134、1366 × 740）：
 *   页头（城名、归属、城主、人口 / 住房 · 民心 · 城库三个读数）+ 三个页签（产出与营建 · 城中人与民心 · 城防与灾害）+ 十块折叠块 + 底行味道句与关闭。
 *   城名链接换成那座城（压一层，Esc 回来）；人名左键开人物面板（第 12 步之前开旧的），右键出菜单；权能项灰着写「第 11 步」。
 *   别国的城也开这一张，按情报层裁剪（13-1 甲）。每页展开了哪几块、上次停哪页记在本机界面设置（13-8 甲）。局内只读。
 * 游戏流程没接：地图上左键城照旧开旧网页城页；这一张只在开发命令打开（10b 接流程或第 26 步换入口）。
 */
namespace XWC3City
{
	/** 打开一座城（空 = 本国首都）；Page 0 ~ 2（INDEX_NONE = 上次停的那页）。已开着一张城市面板时压一层（Esc 回到原来那座城） */
	void Open(FCityHandle City = FCityHandle(), int32 Page = INDEX_NONE);
	/** 开发命令：序号同 XW.City.Select（INDEX_NONE = 本国首都）；Page 1 ~ 3 */
	void OpenIndex(int32 CityIndex, int32 Page);
	/** 开发命令（截图用）：开着的这一张只展开某一块（Sources、Ledger、Improvements、Buildings、Morale、Work、Food、Captives、Disasters、Defense、Captured） */
	void DevBlock(const FString& Block);
}
