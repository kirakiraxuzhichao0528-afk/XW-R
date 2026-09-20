// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapGen/MapGenDebugImage.h"
#include "MapGen/MapGenTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class FMapGenContext;
class UTexture2D;
struct FSlateBrush;

/**
 * ============================================================================
 * 开局向导第一页 · 地图生成（MF.4）
 * ============================================================================
 *
 * 【左】参数栏：XWMapGenParams::GetGroups() 生成，分组可折叠（常用组展开、细调组折叠）；
 *       顶部「换个种子」「重新生成」。
 * 【右】视图「‹ 名称 ›」切换 · 2D 预览 · 统计 · 开局校验。
 *
 * 【⭐ 生成放后台线程】168×108 一次约 290 ms，同步做会让拖动卡顿。
 *    改动后停 0.25 s 才发起；结果带版本号，回来时不是最新版本就丢掉。
 *
 * 【⭐ 开局校验】FWorldGenResult::ValidateForNewGame()：地图成形 + 至少一块能站人的地（亚当降生）。
 *    ⚠️ 不查起始点（真开局用不上，用户 2026-09-16 定）。不通过时向导据 IsValidForStart() 把「开始游戏」置灰。
 *
 * 【数据】直接读写宿主传进来的 FMapGenParams（会话里的开局配置），不另存一份。
 * ============================================================================
 */
class XW_API SXWMapGenPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SXWMapGenPage) : _Params(nullptr) {}
		/** ⚠️ 必须比本控件活得久（会话子系统里的那份） */
		SLATE_ARGUMENT(FMapGenParams*, Params)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SXWMapGenPage() override;

	/** 最近一次生成已完成且通过校验，并且之后没有未生成的改动 */
	bool IsValidForStart() const;

	/** 不能开局的原因（可以开局时为空） */
	FText GetBlockReason() const;

	/** MF.5：最近一次生成好的地图（IsValidForStart() 为真时就是参数对应的那张） */
	TSharedPtr<FMapGenContext> GetLatestContext() const { return bHasResult ? Latest.Context : nullptr; }

	/** 最近一次结果对应的参数版本；第三页据此判断 3D 预览要不要重建 */
	int32 GetResultRevision() const { return bHasResult ? Latest.Revision : -1; }

	/**
	 * 有没发起的改动就立刻发起生成。
	 * ⚠️ 本页被折叠（切到别的页）时 Slate 不跑它的活动定时器 —— 刚改完参数就跳到第三页的话，
	 *    生成永远不会开始。第三页的向导每轮调一次这个补上。
	 */
	void FlushPendingGeneration();

private:
	struct FGenResult
	{
		TSharedPtr<FMapGenContext> Context;
		double Milliseconds = 0.0;
		bool bValid = false;
		FString Reason;
		FString Stats;
		int32 Revision = 0;
	};

	TSharedRef<SWidget> BuildParamColumn();
	TSharedRef<SWidget> BuildPreviewColumn();
	TSharedRef<SWidget> MakeParamRow(int32 GroupIndex, int32 EntryIndex);

	void MarkDirty();
	EActiveTimerReturnType TickRegenerate(double InCurrentTime, float InDeltaTime);
	void LaunchGeneration();
	void OnGenerationFinished(const FGenResult& Result);

	void CycleView(int32 Delta);
	void RefreshPreview();

	FMapGenParams* Params = nullptr;

	/** 参数每改一次 +1 */
	int32 Revision = 0;
	/** 已发起生成的版本 */
	int32 LaunchedRevision = -1;
	bool bGenerating = false;
	double LastChangeTime = 0.0;
	TSharedPtr<class FActiveTimerHandle> RegenTimer;

	FGenResult Latest;
	bool bHasResult = false;

	XWMapGenDebug::EMapGenDebugView CurrentView = XWMapGenDebug::EMapGenDebugView::HexFinal;

	TStrongObjectPtr<UTexture2D> PreviewTexture;
	TSharedPtr<FSlateBrush> PreviewBrush;

	/** 每组是否展开 */
	TArray<bool> GroupExpanded;
};
