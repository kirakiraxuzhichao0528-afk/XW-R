// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

/** 出手队列里的一个（玩家介入 A-6b） */
struct FXWQueueEntry
{
	FString Name;
	/** 0 = 自己人 · 1 = 敌人 · 2 = 别的（中立、不敌对） */
	int32 Side = 2;
	/** 正轮到 */
	bool bCurrent = false;
	/** 这一轮已经动过 */
	bool bDone = false;
	/** 是城 */
	bool bCity = false;
	/** 心气 0~1（城、读不到的为负，不画条；第一版落地 L9a-12） */
	float Morale = -1.0f;
	/** 头上的标：崩溃那一种或振奋（空 = 没有） */
	FString Mark;
	bool bInspired = false;
	/** 自己人里规则兜底在打的（只能看，不能点） */
	bool bAuto = false;
};

/**
 * 出手队列条（玩家介入 A-6b）：选中的人在交战里时，屏幕上方居中一条，按出手顺序列名字；
 * 自己人金、敌人朱砂、别的灰；正轮到的加框，已经动过的变暗。内容变了由宿主整条重建
 */
class XW_API SXWBattleQueueBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWBattleQueueBar) {}
		SLATE_ARGUMENT(TArray<FXWQueueEntry>, Entries)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/** 跟着鼠标的一张小卡（战斗预览用）：几行字，第一行醒目；文字照取值函数现取 */
class XW_API SXWPointerNote : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWPointerNote) {}
		SLATE_ARGUMENT(TFunction<TArray<FString>()>, LinesGetter)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
