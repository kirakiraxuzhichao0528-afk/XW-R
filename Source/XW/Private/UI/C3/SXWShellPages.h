// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 主菜单（整页层）、暂停菜单（面板层）、设置 · 存档 · 读档 · 制作人员（弹卡层）、确认框（模态）。规格-23，样张 c3-flow/13-开局与菜单。
 * 主菜单与暂停菜单是一个写法两种样子；设置五个页签（画面 · 界面 · 游戏 · 大模型 · 按键）；存与读是一个控件两种样子。
 * 宿主（开局、读档、存档、回主菜单、退出）见 `XWC3Shell::SetHost`。Esc 一层层退（SXWLayerHost）。
 */
namespace XWC3ShellPages
{
	/** 前台：整页主菜单（工坊回来、语言切了也调它重开） */
	void OpenMainMenu();
	void CloseMainMenu();
	/** 局内：暂停菜单（面板层，压暗地图） */
	void OpenPause();
	void ClosePause();
	/** 暂停菜单还在不在（Esc 被层宿主关掉时局内控制器靠它收尾） */
	bool IsPauseOpen();
	/** 0 画面 · 1 界面 · 2 游戏 · 3 大模型 · 4 按键 */
	void OpenSettings(int32 Tab = 0);
	void OpenSaves(bool bSave);
	/** 关掉开着的存档 / 读档页（读档成功后由局内控制器调） */
	void CloseSaves();
	void OpenCredits();
}
