// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/**
 * 弹过的布告（NB.2；冗余审计第 152 问 S5-87 缩成 Id 集合）
 *
 * 只记「这一局弹过哪些布告」（文字表的键），给 `Once` 的布告问「本局弹过没有」：读档后仍然算数，屏障那条不重弹。
 * 原来整条记下回合、对象、数目，给网页层的布告日志页看；那一页随网页层删了，读方只剩 `HasShownNotice`，就只存 Id。
 * 放在存档摘要里（`ShownNotices` 字符串数组），不升 `FileVersion`：缺字段 = 什么都没弹过；更早的存档只有 `NoticeLog`
 * （每条一个对象），读的时候取各条的 `Id`。住在 GameMode（这一局的状态），`XWSaveFile::Save()` 看不见 PlayerController。
 */
namespace XWNoticeLog
{
	/** 往摘要 JSON 里写 `ShownNotices`；空的不写（与旧存档一样） */
	XW_API void ToJson(const TArray<FString>& Shown, FJsonObject& OutRoot);

	/** 从摘要 JSON 读回来：先读 `ShownNotices`，没有就读旧的 `NoticeLog` 各条的 `Id`；都没有 = 空，不是错误。去重、保持先后 */
	XW_API void FromJson(const FJsonObject& Root, TArray<FString>& OutShown);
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
