// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * C3 第 21 步：剧情界面外壳（规格-21 三之三 S1 ~ S8）。模态层全屏，两种版式：开场页（上图下文）与对话（左立绘、下文字框）。
 * 文字框：名牌（说话人；没有写「旁白」）、段标（主线 · 结局）与标题、正文、第 n / m 页；选项一列（键帽数字）或主钮「继续 / 关闭 / 开始」；右上「跳过」。
 * 说话人是犹格时不出大立绘，名牌左边用犹格的脸（S8）。只是壳：内容、页序、选择都由控制器的剧情会话管（`ShowStoryPage` / `OnStoryChoose` / `EndStory`），
 * 剧情引擎默认关着，正式游戏里现在不会出现；顾问种类也走对话版式（21-4 甲）。
 */
namespace XWC3Story
{
	struct FPageView
	{
		bool bOpening = false;
		bool bMain = false;
		bool bEnding = false;
		bool bYog = false;
		FText Title;
		FText Speaker;
		FText Body;
		TArray<FText> Options;
		/** 没有选项时主钮的字（继续 / 关闭 / 开始） */
		FText Continue;
		/** 开场页的图或对话的立绘：`Content/XW/Text/Story/` 下的相对路径（有图读图，没有画剪影；21-7 甲） */
		FString Image;
		int32 Page = 1;
		int32 Total = 1;
	};

	/** 出一页（已开着就换内容）；OnChoose(第几个可见选项，-1 = 继续)，OnSkip = 跳过 */
	void Show(const FPageView& View, TFunction<void(int32)> OnChoose, FSimpleDelegate OnSkip);
	void Close();
	bool IsOpen();
}
