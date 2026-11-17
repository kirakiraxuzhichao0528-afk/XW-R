// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FXWC3Wizard;

/** 选首都那一层要宿主（局内控制器）给的几样（C3 第 24 步） */
struct FXWC3CapitalSite
{
	int32 Tile = INDEX_NONE;
	int32 Rank = 0;          // 推荐第几（1 起）
	float Score = 0.0f;
	FString Terrain, Yields, Resource, Water;
};

struct FXWC3CapitalHost
{
	TFunction<void(TArray<FXWC3CapitalSite>& Out)> GetSites;
	/** 能不能在这里以这个名字建都；空 = 能 */
	TFunction<FString(int32 Tile, const FString& Name)> WhyNot;
	TFunction<FString()> SuggestName;
	TFunction<void(int32 Tile, const FString& Name)> Found;
	TFunction<void(int32 Tile)> Focus;
	/** Esc：回地图设置（确认以后，24-6 甲） */
	TFunction<void()> BackToSetup;
};

/**
 * C3 第 24 步：开局向导（整页层左边一块面板，右边露出 3D 预览）与选首都（顶上一行说明、候选卡、键位）。规格-24，样张 c3-flow/13-开局与菜单 第二、三屏。
 * 生成、校验、重建预览由 `FXWC3Wizard`（`UI/C3/XWC3Wizard`，第 26 步从网页层搬来）驱动；这里只画，读它的话题 JSON、发它的动作。
 * 「下一步」生成世界、「在此建都」建都都照旧由游戏模式直接调（不走指令层），规则不改。
 */
namespace XWC3NewGame
{
	void Open(TSharedPtr<FXWC3Wizard> Wizard, int32 Page = 0);
	void Close();
	bool IsOpen();
	/** 开发命令：用上一次打开时的向导重开（不在开局设置里打日志） */
	void Reopen(int32 Page);
}

namespace XWC3Capital
{
	/** 进选首都：顶上说明 + 键位（候选卡在左键一处或按 1 ~ 5 时出） */
	void Begin(const FXWC3CapitalHost& Host);
	void End();
	bool IsActive();
	/** 出第 Index 处候选（0 起）的卡（镜头移过去） */
	void ShowSite(int32 Index);
	/** 地图上左键一格：是候选就出卡；不是返回 false（宿主照旧提示原因） */
	bool OnTileClicked(int32 Tile);
	/** Esc：卡开着关卡，关着问回不回地图设置；返回 true = 处理了 */
	bool HandleEscape();
}
