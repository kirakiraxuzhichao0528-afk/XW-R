// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "UI/C3/XWC3Widgets.h"

class FXWWorld;

/**
 * C3 只读面板共用的几样（第 14、15 步起，系统梳理 4）：
 *   框（主会话 11-17 定：left 112、top 134、1366 × 740，警报行下面让出一排）、人名 / 城名链接与它们的右键菜单、红点、表格的一行。
 * 局内只读：菜单里只有看、听心声（权能，照第 3 步呈册的同一张）、在地图上显示；没有改世界的项。
 */
namespace XWC3Read
{
	/** 只读面板：压暗的地图上一块 P1 面板（带状标题 Title），右上关闭钮；Content 填满里面 */
	TSharedRef<SWidget> Frame(const FText& Title, const TSharedRef<SWidget>& Content, FSimpleDelegate OnClose);

	/** 人名（王加称号的那套显示名）；没有这人返回「无」 */
	FText PersonName(const FXWWorld& World, FPersonHandle Person);
	FText CityName(const FXWWorld& World, FCityHandle City);
	/** 回合 → 第几年 */
	int32 YearOf(const FXWWorld& World, int32 Turn);

	/** 人名链接：左键选中他（旧人物面板，第 12 步换新的）；右键人的菜单 */
	TSharedRef<SWidget> PersonLink(FPersonHandle Person, const FSlateFontInfo& Font);
	/** 城名链接：左键选中城（旧城市面板，第 13 步换新的）；右键城的菜单 */
	TSharedRef<SWidget> CityLink(FCityHandle City, const FSlateFontInfo& Font);
	TSharedRef<SWidget> PersonMenu(FPersonHandle Person);
	TSharedRef<SWidget> CityMenu(FCityHandle City);
	void SelectPerson(FPersonHandle Person);
	void SelectCity(FCityHandle City);

	/** 块标题前的红点（U10） */
	TSharedRef<SWidget> Dot(bool bOn);
	/** 一句悬停 */
	XWC3::FTipFactory Tip(const FText& Title, const TArray<FText>& Lines, const FText& Flavor = FText::GetEmpty());
	/** 表格一行：各格宽度 Widths（最后一格可以 0 = 填满）；bHead = 表头（暗字），下面一道 Line3 */
	TSharedRef<SWidget> TableRow(const TArray<TSharedRef<SWidget>>& Cells, const TArray<float>& Widths, bool bHead = false);
	/** 一段功能字（黑体） */
	TSharedRef<SWidget> Plain(const FText& Text, const FLinearColor& Color, bool bBold = false);
}
