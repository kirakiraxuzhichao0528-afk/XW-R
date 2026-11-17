// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 21 步：布告卡（规格-21 三之二 B1 ~ B5）。模态层正中一张面板：红缎带标题、正文、底行「第 n / m 条」+「关闭」，Enter 关。
 * 队列仍在控制器（`NoticeQueue`、`NoticeBatchTotal`）：新常驻层开着时 `ShowNextNotice` 出这张，「关闭」回到 `DismissCurrentNotice`（21-6 甲）。
 */
namespace XWC3Notice
{
	/** 出一条（已有一张就换内容）；Index / Total 从 1 数，Total ≤ 1 不写条数 */
	void Show(const FText& Title, const FText& Body, int32 Index, int32 Total, FSimpleDelegate OnClose);
	/** 收起（不回调） */
	void Close();
	bool IsOpen();
	/** 开发命令：XW.UI.Show Notice <布告 Id>：照剧情表那一段走控制器的布告队列（占位符填演示值） */
	void ShowDev(const FString& NoticeId);
	/** 开发命令：XW.UI.Show Story <剧情 Id>：控制器预览这一段（不进记录、不管触发与条件） */
	void ShowStoryDev(const FString& StoryId);
}
