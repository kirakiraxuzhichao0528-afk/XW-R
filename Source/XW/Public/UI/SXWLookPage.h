// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Look/XWLookSubsystem.h"

struct FXWNewGameConfig;

/**
 * ============================================================================
 * 开局向导第三页 · 美术（MF.5）—— 左侧那一条的内容
 * ============================================================================
 *
 *   光照与天空「‹ 名称 ›」—— 点了立刻切（经 OnSelectLook 交给观感子系统）
 *   24 项美术参数（XWRenderParams），分组可折叠；数值用数值框，开关 / 枚举用「‹ 值 ›」
 *
 * 【数据】直接读写会话开局配置里的 Look 与 Render。
 * 【重建】本控件只抛 OnSettingsChanged；何时重建 3D 预览由向导决定（停 0.4 s 后）。
 * ============================================================================
 */
class XW_API SXWLookPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWLookPage) : _Config(nullptr) {}
		SLATE_ARGUMENT(FXWNewGameConfig*, Config)
		/** 3D 预览状态文字（「重建中……」/ 空） */
		SLATE_ATTRIBUTE(FText, StatusText)
		SLATE_EVENT(FSimpleDelegate, OnSettingsChanged)
		SLATE_EVENT(FOnXWLookSelected, OnSelectLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeRow(int32 GroupIndex, int32 EntryIndex);
	TSharedRef<SWidget> MakeCycler(const FText& Label, TAttribute<FText> Value,
		FSimpleDelegate OnPrev, FSimpleDelegate OnNext);

	void Cycle(int32 GroupIndex, int32 EntryIndex, int32 Delta);
	void CycleLook(int32 Delta);

	FXWNewGameConfig* Config = nullptr;
	FSimpleDelegate OnSettingsChanged;
	FOnXWLookSelected OnSelectLook;
	TArray<bool> GroupExpanded;
};
