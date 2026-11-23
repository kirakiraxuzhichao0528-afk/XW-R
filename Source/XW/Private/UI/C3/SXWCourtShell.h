// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SBox;
namespace XWC3 { class SRack; }

/**
 * 临世外壳（规格-01 第三节 S1 ~ S11，S3b）。读真实的临世状态（`FXWWorld::Court`），按钮发指令层的动词。
 * 顶条：第 N 次临世 · 固定几段的进度 · 下一颗星 · 神谕 · 敕令与召见的次数；右边祈愿栏；左下「看地图」「敕令 剩 N」；右下主钮「继续」。
 * 中间是这一段的页：这一步是占位页，「无事」页是真的；固定的几段走完停在入口页（`SXWCourtHub`）。
 * 不改游戏流程：开发命令 XW.UI.Show Court 打开，挂在 SXWLayerHost 的整页层。
 */
class SXWCourtShell : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWCourtShell) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override;
	virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** 打开外壳（不在临世里先开一次临世）；bGuide = 不看是不是第一次临世也走教学（开发命令 XW.UI.Show Guide） */
	static void Open(bool bGuide = false);

	/** 入口页与子页切换用（SXWCourtHub 调） */
	void ShowHub();
	void EnterSegment(FName Segment);
	void TryEndCourt();
	/** 走到下一段（动词 CourtNext）；神谕页的「确认」也走这里 */
	void Continue();
	/** 开着的那一个外壳（开发命令用）；栏收 / 展（截图用） */
	static TWeakPtr<SXWCourtShell>& Current();
	static void ToggleRackForDev();
	/** 开发命令跳段以后：直接显示现在那一段（不停在入口页；固定段走进可选阶段时外壳本来会停在入口页） */
	static void ShowSegmentForDev();

private:
	bool bMapMode = false;
	bool bInHub = true;          // 可选阶段停在入口页（界面自己的状态；规则层只记现在在哪一段）
	bool bShownFixed = true;     // 上一次画的是固定的段（或刚打开）：换进可选阶段时停在入口页；可选阶段之间换段（goto）直接显示那一段
	bool IsHub() const;
	FName ShownSegment;          // 中间现在画的是哪一段（变了就重画）
	bool bShownHub = false;
	int32 ShownBook = -1;
	int32 ShownCurrent = -2;      // 批阅文书正在批的那份（栏里亮金圈，变了重画栏）
	double NextRefresh = 0.0;
	TSharedPtr<SBox> Center;
	TSharedPtr<XWC3::SRack> Rack;

	TSharedRef<SWidget> MakeTopBar();
	TSharedRef<SWidget> MakeSegProgress();
	TSharedRef<SWidget> MakeBottomLeft();
	TSharedRef<SWidget> MakeMainButton();
	void Refresh(bool bForce);
	void RebuildCenter();
};
