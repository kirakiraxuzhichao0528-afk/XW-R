// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "XWWebBridge.generated.h"

/**
 * 网页界面 → 游戏的 JS 桥（L9a 试验 2026-10-25，L9a-1 转正 2026-10-29）
 *
 * `SXWWebLayer` 用 `SWebBrowserView::BindUObject("xw", …)` 把它挂到网页里，网页调 `window.ue.xw.<函数名小写>(…)`。
 * 有返回值的调用在网页那边是异步的（JS Future），所以这里一律不返回值：游戏要回的东西用 `ExecuteJavascript` 推回去。
 * 网页那一头的封装在 `Content/XW/Web/xw.mjs`。
 *
 * | 函数 | 网页什么时候调 | 游戏做什么 |
 * | --- | --- | --- |
 * | Hello | 页面起来、桥连上 | 推 meta（回合、语言、心声开关），重推已订阅的话题 |
 * | Subscribe / Unsubscribe | 面板打开 / 关上 | 这个话题的快照变了就推（`XWWebUI`） |
 * | Text | 模块要用的文字键 | 按当前语言查文字表推回去 |
 * | Command | 点了按钮 | JSON → 指令（`XWCommand::FromJson`），走指令层，结果推回去 |
 * | Rects | 布局变了 | 可点区域（同步判断鼠标在不在界面上）、要垫模糊的面板矩形 |
 * | Action | 点了只改界面、不改世界的东西（开某个 Slate 面板、点通知、结束回合按钮） | 交给控制器 |
 * | Log | 调试 | 写游戏日志 |
 * | SetHover | 只有试验页（`index.html?ingame`）还在用 | 旧的异步穿透判断 |
 */
UCLASS()
class XW_API UXWWebBridge : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void Hello();

	UFUNCTION()
	void Subscribe(const FString& Topic);

	UFUNCTION()
	void Unsubscribe(const FString& Topic);

	/** Keys：JSON 数组（文字键） */
	UFUNCTION()
	void Text(const FString& Keys);

	/** Json：一条指令（字段同 `XW.Cmd`）；Tag：网页自己的编号，结果带回去 */
	UFUNCTION()
	void Command(const FString& Json, const FString& Tag);

	/** Json：{"hit":[[x,y,w,h]…],"blur":[[x,y,w,h]…]}，都按网页视口的比例（0 ~ 1） */
	UFUNCTION()
	void Rects(const FString& Json);

	/** Name：动作名；Arg：参数（字符串，没有就空） */
	UFUNCTION()
	void Action(const FString& Name, const FString& Arg);

	UFUNCTION()
	void Log(const FString& Text);

	/** 试验页的旧穿透判断（鼠标下面是不是界面） */
	UFUNCTION()
	void SetHover(bool bOverUI);

	TFunction<void()> OnHello;
	TFunction<void(const FString&, bool)> OnSubscribe;
	TFunction<void(const FString&)> OnText;
	TFunction<void(const FString&, const FString&)> OnCommand;
	TFunction<void(const FString&)> OnRects;
	TFunction<void(const FString&, const FString&)> OnAction;
	TFunction<void(bool)> OnHover;
};
