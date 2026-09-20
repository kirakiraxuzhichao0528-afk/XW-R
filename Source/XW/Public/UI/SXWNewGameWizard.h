// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Look/XWLookSubsystem.h"

class FMapGenContext;
class SWidgetSwitcher;
class SXWMapGenPage;
struct FXWNewGameConfig;

DECLARE_DELEGATE_OneParam(FOnXWMapContext, TSharedPtr<FMapGenContext>);
DECLARE_DELEGATE_OneParam(FOnXWWizardPage, int32);

/**
 * ============================================================================
 * 开局向导（MF.2 立外框；MF.5 搬进游戏关卡、页序改为 地图 · 规则 · 美术）
 * ============================================================================
 *
 * 【宿主】L_XWGame 的「开局设置」状态（AXWDemoPlayerController 挂上来）。
 *    向导本身不认识关卡与 GameMode，只抛事件。
 *
 * 【页序】（用户 2026-09-17：美术放第三页，前两页就能用同一套 UI）
 *   一 地图   整块面板 —— SXWMapGenPage（MF.4）
 *   二 规则   整块面板 —— ⏳ 占位（MF.6）
 *   三 美术   ⭐ 左侧一条（宽 520）+ 窗口上下两条细条，右边露出 3D 地图 —— SXWLookPage（MF.5）
 *
 * 【第三页的 3D 预览】进页时、或美术参数改完停 0.4 s 后，发 OnRebuildPreview(第一页的地图)；
 *    第一页的结果版本与美术参数版本都没变就不重建。重建是同步的（约 0.3 s），
 *    所以先让「重建中……」画出一帧再发。
 *
 * 【开始游戏】第一页地图生成完且通过开局校验才能点；发 OnStart(第一页的地图)。
 * ============================================================================
 */
class XW_API SXWNewGameWizard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWNewGameWizard) : _Config(nullptr) {}
		/** ⚠️ 会话子系统里的开局配置，必须比向导活得久 */
		SLATE_ARGUMENT(FXWNewGameConfig*, Config)
		SLATE_EVENT(FSimpleDelegate, OnBack)
		SLATE_EVENT(FOnXWMapContext, OnStart)
		SLATE_EVENT(FOnXWMapContext, OnRebuildPreview)
		SLATE_EVENT(FOnXWLookSelected, OnSelectLook)
		SLATE_EVENT(FOnXWWizardPage, OnPageChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	static constexpr int32 PageCount = 3;
	static constexpr int32 PageMap = 0;
	static constexpr int32 PageRules = 1;
	static constexpr int32 PageLook = 2;

	int32 GetPage() const { return Page; }
	void SetPage(int32 NewPage);

private:
	TSharedRef<SWidget> BuildStepHeader();
	TSharedRef<SWidget> BuildFooter();
	TSharedRef<SWidget> BuildRulesPlaceholder() const;

	bool CanStart() const;
	FText GetStartBlockReason() const;

	void MarkPreviewDirty();
	void EnsurePreviewTimer();
	EActiveTimerReturnType TickPreview(double InCurrentTime, float InDeltaTime);
	FText GetPreviewStatus() const;

	FXWNewGameConfig* Config = nullptr;
	FSimpleDelegate OnBack;
	FOnXWMapContext OnStart;
	FOnXWMapContext OnRebuildPreview;
	FOnXWLookSelected OnSelectLook;
	FOnXWWizardPage OnPageChanged;

	int32 Page = 0;
	TSharedPtr<SWidgetSwitcher> Switcher;
	TSharedPtr<SXWMapGenPage> MapPage;

	// --- 第三页 3D 预览 ---
	int32 SettingsRevision = 0;
	int32 BuiltSettingsRevision = -1;
	int32 BuiltMapRevision = -1;
	double LastSettingsChange = 0.0;
	bool bRebuildPending = false;
	TSharedPtr<class FActiveTimerHandle> PreviewTimer;
};
