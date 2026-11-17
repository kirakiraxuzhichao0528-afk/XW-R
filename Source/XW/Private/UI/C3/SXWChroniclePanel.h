// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

/**
 * C3 第 16 步：编年史（规格-16，样张 c3-flow/27-编年史 第四版）。只读面板（面板层，框 left 112 · top 134 · 1366 × 740）：
 *   红缎带「编年史」、氛围句、关闭；不分页签。左边筛选（全部 · 国 · 人物 · 世界 · 神 · 战事 · 剧情 · 仅显示 ◆◆◆，各带条数，
 *   带对象时最上面「只看 某某 ×」）；右边按临世分组、组里按年折叠，一条一行（分组图标 · 句子，国名是链接 · 重要度菱形，悬停出数）。
 *   只拼展开了的年（16-8 甲）。规格第九节 16-1 ~ 16-8 全部照甲。局内只读。
 */
namespace XWC3Chronicle
{
	enum class EFilter : uint8 { All, Civ, Person, World, God, War, Story, Top, Keep };

	/** 只看某个对象（16-3 甲）：两国一对（这场仗）、一国、一个人、一座城；都空 = 不按对象 */
	struct FFocus
	{
		FCivilizationHandle CivA;
		FCivilizationHandle CivB;
		FPersonHandle Person;
		FCityHandle City;
	};

	/** 打开编年史：Filter = Keep 用上次的（第一次是全部）；Turn 设了就展开那一年 */
	void Open(EFilter Filter = EFilter::Keep, const FFocus& Focus = FFocus(), int32 Turn = INDEX_NONE);
	/** 开发命令：XW.UI.Show Chronicle [筛选] [回合] */
	void OpenDev(const FString& Filter, int32 Turn);
}
