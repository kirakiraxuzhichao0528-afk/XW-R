// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FXWNoticeRecord;
struct FXWGameOverData;

/**
 * 日志页的话题 `log`（第一版落地 L9a-13；界面卡 UI.LogPanel，数据桥见 `UI/XWWebUI.h`）。
 * 布告记录在游戏模式手里（不进世界），所以由控制器登记成本局话题，网页开着日志页时才拼。
 * 四页：布告（文本表现拼）· 编年史（玩家视角，带分组）· 剧情（全部文明，标主线）· 战报（编年史里战斗类的条目，L9b 定）。
 * 每页最新的在前，最多各 300 条。
 */
namespace XWWebLogTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, const TArray<FXWNoticeRecord>& Notices);
}

/**
 * 结局的话题 `ending`（第一版落地 L9a-13；界面卡 UI.GameOver）。用户定 C3：本朝史纸面一段一页；之后是结束画面。
 * 失败画面开着（`bGameOverOpen`）时 valid：本朝史段落（`FStoryState::ReignHistory`）、细分死因（`FStoryState::EndingCause`，
 * 文字 `Web.Ending.Cause.<Id>`）、`XWGameOver::Build` 算好的标题 / 一句话 / 回合 / 最后的大事 / 计数。
 * `storyOpen`：结局那一段剧情还在演，网页等它演完再翻本朝史。`serial`：每开一次失败画面加一。
 */
namespace XWWebEndingTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, const FXWGameOverData& Data, bool bOpen, bool bStoryOpen, int32 Serial);
}
