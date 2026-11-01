// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SVerticalBox;

/** 通知栏的一条（玩家介入 A-9c） */
struct FXWNotifyEntry
{
	/** 0 挡回合的事件 · 1 只提醒的事件 · 2 这几回合发生的大事 */
	int32 Kind = 0;
	FString Text;
	/** 能不能划掉（挡回合的不能） */
	bool bDismissable = false;
	/** 宿主认它（点了跳哪、划掉记哪） */
	FString Key;
	/** 挡回合但能「先不管」的事件：划掉的按钮写「先不管」，交给宿主下指令（玩家介入 B-d） */
	bool bPutOff = false;
};

DECLARE_DELEGATE_OneParam(FOnXWNotify, int32 /*Index*/);

