// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Game/XWSaveFile.h"

class SEditableTextBox;
class SVerticalBox;

/** ExistingPath 为空 = 新建；返回是否存成功 */
DECLARE_DELEGATE_RetVal_TwoParams(bool, FOnXWSaveGame, const FString& /*ExistingPath*/, const FString& /*Name*/);

/**
 * ============================================================================
 * 存档页（MF.9，用户定 B）—— 暂停菜单里的「保存游戏」
 * ============================================================================
 *
 * 【布局】标题 · 存档名输入框 · 列表（第一行「新建存档」，下面是已有的**手动存档**，新的在上）· 删除 / 返回 / 保存。
 *
 * 【操作】
 *   选「新建存档」   名字默认「第 N 回合」，可改；「保存」存一份新档
 *   选一份旧档       名字填成它的名字；按钮变「覆盖」，二次确认后覆盖它
 *   输入框里回车     等同点「保存 / 覆盖」
 *   名字清空了       按默认名存
 *
 * 【只列手动存档】快速存档、自动存档不在这里覆盖（它们有自己的入口与轮换）。
 *
 * 【Esc】宿主转给 HandleEscape()：确认框在时 = 取消，否则 = 返回。
 * ============================================================================
 */
class XW_API SXWSavePage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWSavePage) {}
		/** 当前回合（默认名用） */
		SLATE_ARGUMENT(int32, CurrentTurn)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		/** 存成功后宿主负责关页与提示；失败时页面自己显示一行错误 */
		SLATE_EVENT(FOnXWSaveGame, OnSave)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 宿主收到 Esc 时调用 */
	void HandleEscape();

private:
	enum class EConfirm : uint8 { None, Overwrite, Delete };

	void RefreshList();
	void SelectNew();
	void SelectExisting(int32 Index);

	const FXWSaveSummary* GetSelected() const;
	FString GetDefaultName() const;
	FString GetEnteredName() const;

	/** 「保存 / 覆盖」：覆盖先弹确认 */
	void RequestSave();
	void DoSave();
	void DeleteSelected();

	FSimpleDelegate OnClose;
	FOnXWSaveGame OnSave;
	int32 CurrentTurn = 0;

	TArray<FXWSaveSummary> Saves;
	/** INDEX_NONE = 「新建存档」 */
	int32 SelectedIndex = INDEX_NONE;
	EConfirm Confirm = EConfirm::None;
	FText ErrorText;

	TSharedPtr<SEditableTextBox> NameBox;
	TSharedPtr<SVerticalBox> ListBox;
};
