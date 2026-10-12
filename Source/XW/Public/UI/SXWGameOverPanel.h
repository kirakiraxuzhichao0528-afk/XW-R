// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FXWWorld;

/** 失败画面的内容（玩家介入 E-9）：由 `XWGameOver::Build` 按世界现算，界面只照着画 */
struct FXWGameOverData
{
	bool bValid = false;
	/** 标题与犹格的一句话（剧情表 `Notice.GameOver.YogFallen` / `Notice.GameOver.Awakening`） */
	FString Title;
	FString Message;
	/** 「从第 a 回合建起『门扉』，到第 b 回合」 */
	FString TurnLine;
	/** 犹格看得见的编年史最近 8 条（旧的在上） */
	TArray<FString> Events;
	/** 几项计数：晋升 · 神迹通关 · 构筑神迹建成 · 从门后归来 */
	FString Counts;
};

namespace XWGameOver
{
	/** 现算失败画面。Viewer = 犹格文明（覆灭之后文明已经删了，由宿主记着那个句柄传进来）；bAwakening = 阿撒托斯苏醒，否则是覆灭 */
	XW_API void Build(const FXWWorld& World, FCivilizationHandle Viewer, bool bAwakening, FXWGameOverData& Out);
	XW_API FString Describe(const FXWGameOverData& Data);
}

/**
 * 失败画面（玩家介入 E-9）：全屏压暗。标题、犹格的一句话、坚持了几回合、最近 8 条大事、几项计数；
 * 按钮：读档 · 回主菜单 · 留下来看地图（能看、不能再过回合）。Esc = 留下来看地图
 */
class XW_API SXWGameOverPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWGameOverPanel) {}
		SLATE_ARGUMENT(FXWGameOverData, Data)
		SLATE_EVENT(FSimpleDelegate, OnLoad)
		SLATE_EVENT(FSimpleDelegate, OnMainMenu)
		SLATE_EVENT(FSimpleDelegate, OnStay)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	FSimpleDelegate OnStay;
};
