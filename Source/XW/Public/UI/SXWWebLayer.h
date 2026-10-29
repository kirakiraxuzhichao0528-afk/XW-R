// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "UObject/StrongObjectPtr.h"

class SWebBrowserView;
class SCanvas;
class UXWWebBridge;

/**
 * ============================================================================
 * 网页界面层（L9a 试验 2026-10-25；L9a-1 转正 2026-10-29，界面卡 UI.WebLayer）
 * ============================================================================
 *
 * 技术路线乙（用户定 2026-10-26）：面板走网页，和样张 1 : 1；顶栏、战斗这类高频刷新的留 Slate。这一层把整张网页
 * （UE 自带的网页控件，Chromium 内核）透明地叠在地图和 Slate 界面上面。
 *
 * 【点击穿透】UE 的网页控件透明的地方也会吞掉鼠标。做法（L9a-1 起同步判断）：
 *   - 网页在布局变化时把可点区域（按视口比例的矩形）报给游戏（`Rects`）；
 *   - Slate 的输入预处理（`IInputProcessor`）每次鼠标移动按这些矩形同步判断：在里面 → 网页控件可点（Visible），
 *     不在 → 整层不接鼠标（命中路径里没有它，地图和下面的 Slate 界面照常点），鼠标移动截一份转给网页（悬停效果要用）；
 *   - 试验时网页按 elementFromPoint 异步报回来，刚移进界面就点会落到地图，这一版不再有这个时差。
 *
 * 【毛玻璃】网页的 backdrop-filter 只糊网页自己，看不到下面的游戏画面：网页报要垫模糊的面板矩形，这一层在网页下面
 * 对应位置垫 `SBackgroundBlur`。
 *
 * 【文件】`https://xwui.local/<路径>` 读 `Content/XW/Web/<路径>`（打包时作为非资产目录带上）；
 * `https://xwui.local/proto/<路径>` 读 `RawAssets/UIProto/<路径>`（网页样张，只在开发机上有）。
 */
class XW_API SXWWebLayer : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWWebLayer) : _LegacyHover(false) {}
		SLATE_ARGUMENT(FString, Url)
		/** 试验页（旧的异步穿透判断）：网页自己报鼠标在不在界面上 */
		SLATE_ARGUMENT(bool, LegacyHover)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SXWWebLayer() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** 注册 `xwui.local` 的文件协议（只注册一次） */
	static bool RegisterScheme();
	static FString MakeUrl(const FString& Page);

	UXWWebBridge* GetBridge() const { return Bridge.Get(); }
	void ExecuteJavascript(const FString& Script);
	void Reload();
	/** 键盘焦点给网页（网页开了带输入框的卡、要直接打字时：`action('focus')`，L9a-15） */
	void FocusView();

	/** 鼠标在地图上时由输入预处理调：同步判断在不在界面上、把移动转给网页 */
	void HandleMouseMove(const FPointerEvent& MouseEvent);
	bool IsOverUI() const { return bOverUI; }
	/** 最近一次判断时光标在这一层里的位置（按比例；开发命令看） */
	FVector2D GetLastCursor() const { return LastCursor; }

	/** 网页报来的可点区域与模糊区域（按视口比例） */
	void SetRects(const TArray<FSlateRect>& InHit, const TArray<FSlateRect>& InBlur);
	int32 CountHitRects() const { return HitRects.Num(); }

private:
	void SetOverUI(bool bOver);
	/** 按可点区域判断这个桌面坐标在不在界面上 */
	void UpdateHover(const FGeometry& Geo, const FVector2D& ScreenPos);
	void RebuildBlur(const FVector2D& Size);

	TSharedPtr<SWebBrowserView> View;
	TSharedPtr<SCanvas> BlurCanvas;
	TStrongObjectPtr<UXWWebBridge> Bridge;
	TSharedPtr<class IInputProcessor> MoveForwarder;
	TArray<FSlateRect> HitRects;
	TArray<FSlateRect> BlurRects;
	FVector2D BlurBuiltFor = FVector2D::ZeroVector;
	bool bBlurDirty = false;
	bool bLegacyHover = false;
	bool bOverUI = false;
	FVector2D LastCursor = FVector2D(-1.0, -1.0);
	/** 上一帧 Tick 给的几何（GetTickSpaceGeometry 在这一层上是空的，L9a-1 游戏里验收查出） */
	FGeometry LastGeometry;
};
