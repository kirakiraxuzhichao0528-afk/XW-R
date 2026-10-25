// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "UObject/StrongObjectPtr.h"

class SWebBrowserView;
class UXWWebBridge;

/**
 * ============================================================================
 * 网页界面层（L9a 试验，2026-10-25）
 * ============================================================================
 *
 * 用户定（L9a 第二轮 N6 甲）：游戏直接跑同一份网页，做到和网页样张 1 : 1。这一层把整张网页（UE 自带的
 * 网页控件，Chromium 内核）透明地叠在地图上，开发命令 `XW.Web` 开关。
 *
 * 【点击穿透】UE 的网页控件透明的地方也会吞掉鼠标。这里的做法：
 *   - 网页每次鼠标移动用 elementFromPoint 判断下面是不是界面，变了就经 JS 桥告诉游戏（`UXWWebBridge::SetHover`）；
 *   - 在界面上：网页控件可点（Visible），点击、滚轮、键盘照常进网页；
 *   - 在地图上：整层都不接鼠标（命中路径里没有它，游戏的「光标在不在地图上」照常判），鼠标移动由 Slate 的输入预处理
 *     （`IInputProcessor`）截一份转给网页（悬停状态、判断回到界面要用），不吃掉，地图照常点、拖、滚。
 *   同级的 Slate 控件收不到冒泡，所以打开这一层时撤掉游戏原来的 Slate 界面（试验用，关掉要重开游戏）。
 *
 * 【文件】网页从 `https://xwui.local/<路径>` 读，路径对到 `RawAssets/UIProto/`（自定义协议：同源，ES 模块能 import）。
 */
class XW_API SXWWebLayer : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWWebLayer) {}
		SLATE_ARGUMENT(FString, Url)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SXWWebLayer() override;

	/** 鼠标在地图上时由输入预处理调：把移动转给网页 */
	void ForwardMouseMove(const FPointerEvent& MouseEvent);

	void ExecuteJavascript(const FString& Script);
	bool IsOverUI() const { return bOverUI; }

private:
	TSharedPtr<SWebBrowserView> View;
	TStrongObjectPtr<UXWWebBridge> Bridge;
	TSharedPtr<class IInputProcessor> MoveForwarder;
	bool bOverUI = false;
};
