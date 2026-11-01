// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

struct FXWTileInfo;
struct FXWChildCandidate;

/**
 * 开局两步的话题 `capital` / `child`（第一版落地 L9a-15 O3；界面卡 UI.CapitalPicker、UI.AdamChildPicker，数据桥见 `UI/XWWebUI.h`）。
 * 选首都、选人卡的状态在控制器手里，由控制器登记成本局话题。跟着鼠标的悬停卡片仍是 Slate（每帧挪）；网页只画左上的说明与「下一个推荐」、点了一格后的确认卡、选人卡。
 * 网页点了回：`capital.next`、`capital.confirm 城名`、`capital.cancel`；`child.confirm 序号|名字`、`child.cancel`（只在开局以后的孕育有）。
 */
namespace XWWebOpeningTopic
{
	/** 城名、亚当之子名字最多几个字（L9a-16 从 Slate 卡挪来） */
	constexpr int32 MaxCityName = 12;
	constexpr int32 MaxChildName = 12;

	/** bConfirm 时带确认卡：这一格的摘要、建议城名、卡放在哪（视口比例，点的那一下鼠标的位置） */
	XW_API TSharedPtr<FJsonObject> BuildCapital(bool bPicking, const FString& NextText, bool bConfirm, const FXWTileInfo& Info, const FString& DefaultName, const FVector2D& At, const FXWTileInfo& Hover, const FVector2D& HoverAt);
	/** Pick：开发命令挑的第几个（网页跟着换） */
	XW_API TSharedPtr<FJsonObject> BuildChild(bool bOpen, bool bLater, const TArray<FXWChildCandidate>& Candidates, int32 Pick);
}
