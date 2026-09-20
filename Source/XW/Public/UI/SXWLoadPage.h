// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Game/XWSaveFile.h"

class SVerticalBox;

DECLARE_DELEGATE_OneParam(FOnXWLoadSave, const FString& /*SavePath*/);

/**
 * ============================================================================
 * 读档页（MF.8）—— 主菜单与暂停菜单共用（暂停菜单在 MF.9 接上）
 * ============================================================================
 *
 * 【列表】Saved/XW/Saves/ 下所有存档，新的在上。每行：名字 · 第几回合 · 文明数 · 地图尺寸与种子 · 保存时间 · 游戏版本。
 *    ⭐ 不兼容的也列出：置灰、写明原因、可以删，不能读（原因只读文件头判断，见 XWSaveFile::ReadSummary）。
 *
 * 【操作】单击选中 · 双击读取 · 「删除」二次确认 · 「返回」· 「读取」（主按钮）。
 *
 * 【Esc】宿主把 Esc 转给 HandleEscape()：删除确认在时 = 取消，否则 = 返回。
 *
 * ⚠️ 列表在 Construct 时扫一次目录；删除后重扫。页面开着时别处新存的档不会自动出现。
 * ============================================================================
 */
class XW_API SXWLoadPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWLoadPage) {}
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FOnXWLoadSave, OnLoad)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 宿主收到 Esc 时调用 */
	void HandleEscape();

	/**
	 * 存档列表的一行（读档页与存档页共用）：名字 · 回合与文明数（不兼容时换成原因）· 尺寸与种子 · 保存时间与版本。
	 * ⚠️ 用 SBorder 做而不是 SButton：SButton 会吞掉双击
	 */
	static TSharedRef<SWidget> MakeSaveRow(const FXWSaveSummary& Save, TAttribute<bool> IsSelected,
		FSimpleDelegate OnSelect, FSimpleDelegate OnActivate);

private:
	void RefreshList();
	TSharedRef<SWidget> BuildRow(int32 Index);

	const FXWSaveSummary* GetSelected() const;
	void LoadSelected();
	void DeleteSelected();

	FSimpleDelegate OnClose;
	FOnXWLoadSave OnLoad;

	TArray<FXWSaveSummary> Saves;
	int32 SelectedIndex = INDEX_NONE;
	bool bConfirmingDelete = false;

	TSharedPtr<SVerticalBox> ListBox;
};
