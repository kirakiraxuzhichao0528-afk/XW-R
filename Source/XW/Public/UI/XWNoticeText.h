// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 布告视图（NB.0 起；2026-10-08 玩家介入 A-3b 起内容并进剧情表）。
 *
 * 布告写在剧情表 `Content/XW/Text/Story/*.json` 里，种类为「布告」的那些段（规格 12「剧情表」）：
 * 只有一页、没有选项和角色。这里把它们整理成弹布告用的样子（Id、触发点、轻重、只弹一次、标题、正文），
 * 调用方（弹布告、编年史布告、布告日志面板）只认这里。剧情表重读后自动重建。
 *
 * 触发点用剧情表的名字：「开局」（新开一局进地图时按表里的先后弹）、「手动」（代码按 Id 弹）、「编年史.<种类>」。
 * 占位符 `{Subject}` `{Other}` `{Count}` `{Amount}` `{Turn}`，字段名同 `FChronicleEntry`。
 */

/** 布告有多重 */
enum class EXWNoticeLevel : uint8
{
	/** 屏幕正中模态卡片，压暗背景、要点确认（剧情表写「弹窗」） */
	Modal = 0,

	/** 屏幕上方一行，几秒后消失（「一行」） */
	Toast,

	/** 不弹，只进日志（「只进日志」） */
	Silent,
};

XW_API const TCHAR* GetXWNoticeLevelName(EXWNoticeLevel Level);


/** 一条布告 */
struct FXWNoticeDef
{
	/** 剧情 Id，例如 `Notice.Opening.Barrier` */
	FString Id;

	/** 剧情表的触发点 */
	FString When;

	EXWNoticeLevel Level = EXWNoticeLevel::Modal;

	/** 一局只弹一次（剧情表 `Once` = 一局一次）。「弹过没有」记在布告日志里，跟着存档走 */
	bool bOnce = false;

	FText Title;
	FText Body;
};


/** 填进占位符的值（字段名与 `FChronicleEntry` 对齐） */
struct FXWNoticeArgs
{
	FString Subject;
	FString Other;
	int32   Count  = 0;
	float   Amount = 0.0f;
	int32   Turn   = 0;
};


/** 布告视图：从剧情表取种类为「布告」的段 */
class XW_API FXWNoticeText
{
public:
	/** 剧情表换过就先重建 */
	static FXWNoticeText& Get();

	/** 剧情表的目录 */
	static FString GetFilePath();

	/** 照剧情表现在的内容重建（不重读剧情表；`XW.Text.Reload` 先重读剧情表再调它） */
	bool Reload();

	int32 Num() const { return Defs.Num(); }

	/** 找不到返回 nullptr（调用方要出声：写错 Id 是最常见的错） */
	const FXWNoticeDef* Find(const FString& Id) const;

	/** 某个触发点上的全部布告，按剧情表里的先后 */
	void FindByWhen(const FString& When, TArray<const FXWNoticeDef*>& Out) const;

	/** 把 `{Subject}` 这类占位符换成实际值 */
	static FText Format(const FText& Template, const FXWNoticeArgs& Args);

private:
	TArray<FXWNoticeDef> Defs;
	TMap<FString, int32> IdToIndex;
	/** 照剧情表的第几版建的 */
	int32 BuiltGeneration = -1;
};
