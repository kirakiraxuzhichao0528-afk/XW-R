// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;
struct FXWCommand;

/**
 * C3 第 19 步：神战编队、远征莎布（规格-19 三之一 F1 ~ F9，样张 c3-flow/29）。不是独立页：谕令单（第 6 步）选了「神战」「远征莎布」后，
 * 第三步换成「对象与编队」（这里的 TeamScreen），第四步左边几栏、右边「预计 · 击败之后 · 未能击败」由这里给内容，框与托盘照谕令单。
 * 草稿就是谕令单那一份指令：神战 `Tile` = 神落地那一格、`People` = 编队；远征 `People` = 编队（化身、亚当锁在前两格）。
 * 19-3 甲：形势按编队神性合计对神的血，≥ 1.2 倍占优、0.8 ~ 1.2 势均力敌、< 0.8 劣势（只是显示分界）；19-4 甲：在办差事的照样能编入，行尾提醒；
 * 19-5 甲：不写「领队」，编队按神性从高到低排；19-6 甲：不画小地图，一位神一行，「在地图上显示」移镜头。
 */
namespace XWC3GodWar
{
	/** 这一道是不是编队类（神战、远征莎布） */
	bool IsTeamEdict(FName EdictId);
	/** 第二步那张卡：能不能选；Sub = 卡上的小字（地上的神 N 位 / 花国库神性 N / 需要：……） */
	bool CardState(FName EdictId, FText& OutSub);
	/** 选定时的草稿：神战选第一位能打的神；远征先放化身、亚当；bAuto = 再照规则兜底的挑法（按神性从高到低）凑满（截图命令用） */
	void InitDraft(FXWCommand& Draft, FName EdictId, bool bAuto);
	/** 开发命令：神战选中这位神（Id 是神名或 OuterId；空 = 第一位） */
	void PickGod(FXWCommand& Draft, const FString& God);

	/** 第三步：对象与编队；OnBack 回第二步，OnNext 到第四步，OnChanged 草稿变了要重画 */
	TSharedRef<SWidget> TeamScreen(FXWCommand& Draft, FName EdictId, FSimpleDelegate OnChanged, FSimpleDelegate OnBack, FSimpleDelegate OnNext);
	/** 第三步能不能往下走（不能就给原因） */
	bool CanProceed(const FXWCommand& Draft, FName EdictId, FText* OutWhy = nullptr);

	/** 第四步左边几栏的值：目标 · 编队 · 期限 · 花费 */
	FText TargetValue(const FXWCommand& Draft, FName EdictId);
	FText TeamValue(const FXWCommand& Draft);
	FText TermValue();
	FText CostValue(FName EdictId);
	/** 第四步右边：预计（形势一词悬停约数 + 一年几轮最多几年 + 仅为估计）· 击败之后 · 未能击败 */
	TSharedRef<SWidget> Forecast(const FXWCommand& Draft, FName EdictId);
	TSharedRef<SWidget> IfWin(const FXWCommand& Draft, FName EdictId);
	TSharedRef<SWidget> IfLose(const FXWCommand& Draft, FName EdictId);
}
