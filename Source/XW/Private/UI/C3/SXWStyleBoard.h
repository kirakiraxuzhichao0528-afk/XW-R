// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

/**
 * C3 第 0 步：样式板（规格-00-样式板 第一节）。一整屏摆出每样部件各一个：颜色、两套字、面板、带状标题、
 * 按钮四种、页签、折叠块、条与对比条、引文、悬停与名词虚线（两层、可钉住）、链接与右键菜单、警报行、
 * 页头格、印与奖章、人物框、键位提示。演示数据照 c3-flow/10、20 页；文字一律走文字表 UI.Board.*。
 * 开发命令 XW.UI.Board 打开（挂在 SXWLayerHost 的整页层）。
 * 第二页 XW.UI.Board Court：C3 各步新加的部件（第 1 步起；第一页满了，主会话 11-17 定以后都放这一页）。
 */
class SXWStyleBoard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWStyleBoard) : _bCourtPage(false) {}
		SLATE_ARGUMENT(bool, bCourtPage)   // 第二页：C3 各步新加的部件
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	/** 右键「卡丽丝」出的那张菜单（开发命令 XW.UI.Show BoardMenu 截图用） */
	static TSharedRef<SWidget> MakeMenu();

private:
	int32 Tab = 3;
	TSharedRef<SWidget> MakeTopRow();
	TSharedRef<SWidget> MakeColumnA();
	TSharedRef<SWidget> MakeColumnB();
	TSharedRef<SWidget> MakeColumnC();
	TSharedRef<SWidget> MakeCourtPage();   // 第二页
	TSharedRef<SWidget> MakeOracleColumn();   // 第二页第三栏：神谕的牌与花色（C3 第 2 步）
	void OpenConfirm();
};
