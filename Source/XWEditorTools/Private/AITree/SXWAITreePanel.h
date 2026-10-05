// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AITree/XWAITreeGraph.h"
#include "Dom/JsonObject.h"
#include "EditorUndoClient.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "World/BehaviorTree.h"

class FUICommandList;
class SGraphEditor;
class SBox;
class STextBlock;

/**
 * 「虚无之前：AI 行为树」面板（AI 第 g4 步）。
 * 顶上：选哪棵树、重新读取、保存、有没有未保存的修改；中间：图；底下：错误（和运行时同一套检查）。
 *
 * | 操作 | 怎么做 |
 * | --- | --- |
 * | 加节点 | 空白处右键，或从引脚拖到空白处松手（自动连上） |
 * | 删节点 | 选中按 Delete（根不能删） |
 * | 连 / 断线 | 从父节点下方拖到子节点上方；Alt 点线断开 |
 * | 改名字 | 双击组合节点（叶子不改名） |
 * | 撤销 / 重做 | Ctrl+Z / Ctrl+Y |
 * | 复制 / 剪切 / 粘贴 / 原地复制 | Ctrl+C / Ctrl+X / Ctrl+V / Ctrl+D（根不能复制；粘到鼠标位置，连到外面的线不带） |
 * | 找节点 | 顶上的搜索框：叶子名或节点名，匹配的都选中、跳到第一个；回车跳下一个 |
 * | 标红 | 边改边查：有错的节点标题变红、上面出现错误条，悬停看原因；底下列出全部错误 |
 * | 保存 | 「保存」按钮或 Ctrl+S；有错不保存 |
 */
class SXWAITreePanel : public SCompoundWidget, public FSelfRegisteringEditorUndoClient
{
public:
	SLATE_BEGIN_ARGS(SXWAITreePanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 关面板前问：有未保存的修改就弹窗，返回 false = 不关 */
	bool CanClose();

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	/**
	 * 撤销 / 重做以后：清掉选中、通知图编辑器图变了（照引擎行为树编辑器 `FAIGraphEditor::PostUndo`）。
	 * 不通知的话界面还画着被撤销掉的节点，节点被回收后一刷新引脚颜色就崩（2026-10-06 用户实机碰到）
	 */
	virtual void PostUndo(bool bSuccess) override;
	virtual void PostRedo(bool bSuccess) override { PostUndo(bSuccess); }

private:
	/** 读这种树进图、换上新的图编辑器（不问未保存的修改，调用方先问） */
	void ShowKind(EAITreeKind Kind);

	/** 有未保存的修改时弹窗问「丢掉修改吗？」：没有修改或选了丢掉返回 true */
	bool ConfirmDiscard();

	void Save();
	void DeleteSelected();
	bool CanDeleteSelected() const;
	void CopySelected();
	bool CanCopySelected() const;
	void CutSelected();
	void PasteNodes();
	bool CanPasteNodes() const;
	void DuplicateSelected();

	/** 重新检查整张图：标红有错的节点、更新底下的错误列表（图变了才跑） */
	void RefreshCheck();

	void OnSearchChanged(const FText& Text);
	void OnSearchCommitted(const FText& Text, ETextCommit::Type CommitType);
	void OnNodeDoubleClicked(UEdGraphNode* Node);
	void OnNodeTitleCommitted(const FText& NewText, ETextCommit::Type CommitType, UEdGraphNode* Node);

	/** 现在的图写成文本（带位置；写不出来返回空串），用来判断有没有改过 */
	FString CurrentText() const;
	void SetStatus(const FString& Text, bool bError);

	TSharedRef<SWidget> MakeKindItem(TSharedPtr<int32> Item) const;
	FText GetCurrentKindText() const;

	EAITreeKind Current = EAITreeKind::Person;
	TArray<TSharedPtr<int32>> KindOptions;
	TStrongObjectPtr<UXWAITreeGraph> Graph;
	/** 这棵树的整个文件（保存时保留开头的 Name、Note） */
	TSharedPtr<FJsonObject> File;
	/** 读进来或上次保存时的文本：和它不一样就是有未保存的修改 */
	FString SavedText;
	bool bDirty = false;
	/** 上次检查时的文本：图变了才重新检查 */
	FString CheckedText;
	/** 读不到文件：底下一直显示这个，不让检查结果盖掉 */
	bool bReadFailed = false;

	/** 搜索：匹配的节点（从上到下、从左到右）、回车跳到第几个 */
	FString SearchText;
	TArray<TWeakObjectPtr<UEdGraphNode>> SearchHits;
	int32 SearchCursor = 0;

	TSharedPtr<FUICommandList> Commands;
	TSharedPtr<SBox> GraphHost;
	TSharedPtr<SGraphEditor> GraphEditor;
	TSharedPtr<STextBlock> StatusText;
};
