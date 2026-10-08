// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FJsonObject;
struct FXWNoticeArgs;

/**
 * ============================================================================
 * ⭐⭐ 布告日志（NB.2）—— **玩家能翻回去看的那一份**
 * ============================================================================
 *
 * 【⭐ 用户原话】「……并且**保留日志**」（2026-09-20）
 *
 * 【⚠️⚠️ 存 Id + 参数，不存拼好的句子】
 *
 *   ⭐ 与编年史同一条原则（M8.5）：⚠️ 存成品句子的话，
 *      ⭐⭐ 改一个字，**旧存档里的那句话永远是旧的**。
 *   ⭐ 存 Id 之后，文案改完旧存档跟着改。
 *
 *   ⚠️ 代价说清楚：⭐⭐ 把某条**从表里删掉**之后，旧存档里那条渲染不出来 ——
 *      ⭐ 面板会显示「（文本已不存在：<Id>）」，⚠️ 不是崩，也不是空白。
 *
 * 【⭐ 它住在 GameMode，不住在 PlayerController】
 *
 *   ⚠️ 队列是**界面状态**（现在屏幕上排着几张卡）→ 留在 PlayerController。
 *   ⭐⭐ 日志是**这一局的状态**，与 `World` / `RunningConfig` 同级 → 归 GameMode，
 *      ⚠️ 而且 `XWSaveFile::Save()` 根本看不见 PlayerController。
 *
 * 【⭐⭐ `Once` 靠它才真正成立】
 *
 *   ⚠️ NB.1 的「弹过没有」记在进程内的一个 `TSet` 里 —— ⭐ 读档后就忘了，
 *      ⚠️⚠️ 于是**屏障会再弹一次**。
 *   ⭐⭐ 日志进存档之后，`Once` 问的是「**这一局**里弹过没有」，读档后仍然算数。
 *
 * 【位置】⭐ 写在存档的**摘要 JSON** 里，⚠️ **不升 `FileVersion`** ——
 *   摘要的设计就是「缺字段取默认值」（见 `XWSaveFile.h`），旧存档照样读得了。
 * ============================================================================
 */
struct FXWNoticeRecord
{
	/** ⭐ 第几回合弹的 */
	int32 Turn = 0;

	/** ⚠️ 文本表里的键 —— ⭐ 句子不存在这儿 */
	FString NoticeId;

	// --- ⭐ 占位符的值；⚠️ 字段名与 `FChronicleEntry` / `FXWNoticeArgs` 对齐 ---
	FString Subject;
	FString Other;
	float   Amount = 0.0f;
	int32   Count  = 0;
};


namespace XWNoticeLog
{
	/** ⭐ 记录 → 占位符实参（面板拼句子时用） */
	XW_API FXWNoticeArgs ToArgs(const FXWNoticeRecord& Record);

	/**
	 * ⭐ 往摘要 JSON 里写一个 `NoticeLog` 数组。
	 * ⚠️ 日志为空时**不写这个字段** —— 旧存档与空日志的表现一致。
	 */
	XW_API void ToJson(const TArray<FXWNoticeRecord>& Log, FJsonObject& OutRoot);

	/**
	 * ⭐ 从摘要 JSON 里读回来。
	 * ⚠️ 没有这个字段 = 空日志（⭐ 旧存档走的就是这条），**不是错误**。
	 */
	XW_API void FromJson(const FJsonObject& Root, TArray<FXWNoticeRecord>& OutLog);
}

/**
 * 剧情的表现层进度（玩家介入 A-3d）：这一局的新手指引开关、播过的「一局一次」剧情。
 * 和布告日志一样放在存档摘要里，不升 `FileVersion`；旧存档缺字段 = 指引开、什么都没播过
 */
struct FXWStoryProgress
{
	/** 新手指引开着（开场最后一页问；点「跳过」时保持开） */
	bool bTutorial = true;
	/** 播过的「一局一次」剧情 Id */
	TArray<FString> Seen;
};
