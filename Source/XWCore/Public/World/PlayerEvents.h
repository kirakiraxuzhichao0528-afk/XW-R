// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/** 一种玩家事件的说明（`Content/XW/Data/PlayerEvents.csv` 的一行） */
struct FPlayerEventDef
{
	FName Kind;
	FString Name;
	/** 表里写「挡」 */
	bool bBlocks = false;
	/** 表里写「有」：处理它的界面做好了。没做好的事件只提醒、不挡（用户 2026-10-09 定甲） */
	bool bReady = false;
	/** 一句话模板：{Subject} {Count} */
	FString Text;
};

/** 一件玩家事件（现算，不存） */
struct FPlayerEvent
{
	FName Kind;
	FString Text;
	/** 真的挡回合 = 表里写挡、而且界面做好了 */
	bool bBlocking = false;
	/** 处理它的界面做好了没有 */
	bool bReady = false;
	/** 对象：镜头对到这一格（没有为 INDEX_NONE） */
	int32 Tile = INDEX_NONE;
	FPersonHandle Person;
	FCityHandle City;
	/** 对象文明（交易提议、议和提议：提议的一方；玩家介入 E-4c） */
	FCivilizationHandle Civ;
	/** 剧情待选时是哪一段 */
	FString StoryId;
	/** 能「先不管」的事件认它（倒下、别国来传教、信仰动荡；玩家介入 B-d）；空 = 不能先不管 */
	FString PutOffKey;
	/** 已经点过「先不管」或已派人去救：降成提醒 */
	bool bPutOff = false;
};

/**
 * 玩家事件（玩家介入 A-5）：犹格文明现在有哪些事要处理。从世界的现状现算，不存状态、不进存档。
 * 检测写在代码里；名字、挡不挡、界面做好没有、句子写在 `PlayerEvents.csv`。
 * 挡回合的事件处理完才能结束回合；界面还没做的那几种只提醒不挡，界面做好时把表里那一行改成「有」。
 * 开局两步（选首都、亚当之子）在表现层，由 `AXWDemoPlayerController` 用 `Make` 拼进来
 */
namespace XWPlayerEvents
{
	XWCORE_API const FPlayerEventDef* FindDef(FName Kind);

	/** 按表拼一件事件（表里没有这一种时用 Kind 当名字，不挡） */
	XWCORE_API FPlayerEvent Make(FName Kind, const FString& Subject, int32 Count = 0);

	/**
	 * 这个文明现在的事件：剧情待选 · 研究空了（有能研究的才算）· 生产队列空了 · 交战里轮到本国的人（精英除外，他们照大模型 / 规则行动）或城 ·
	 * 别国的交易提议 / 议和提议待答复 · 信仰动荡 · 能晋升 · 信条可选 · 能免费换政令卡。挡的在前，同类按对象的先后
	 */
	XWCORE_API void Collect(const FXWWorld& World, FCivilizationHandle Civ, TArray<FPlayerEvent>& Out);

	/** 现在有没有这件还挡着、能先不管的事（玩家介入 B-d） */
	XWCORE_API bool CanPutOff(const FXWWorld& World, FCivilizationHandle Civ, const FString& Key);

	/** 记下「先不管」；顺手清掉情况已经变了的旧记录 */
	XWCORE_API void PutOff(FXWWorld& World, FCivilizationHandle Civ, const FString& Key);
}
