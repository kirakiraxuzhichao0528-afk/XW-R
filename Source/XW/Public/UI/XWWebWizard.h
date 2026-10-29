// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "MapGen/MapGenDebugImage.h"

class FMapGenContext;
struct FXWNewGameConfig;
struct FXWRenderSettings;

/**
 * ============================================================================
 * 开局向导的网页话题 `wizard`（第一版落地 L9a-15 O1，用户定 2 甲；界面卡 UI.NewGameWizard）
 * ============================================================================
 *
 * 照批三样张「主菜单」右边的开局向导：左参数、右预览。两页：
 *
 * | 页 | 内容 |
 * | --- | --- |
 * | 地图 | 常用几项在上（种子、尺寸、陆地、山与丘陵、河、资源）；其余照参数表的分组折进「细调」；藏起来的（细调组里给开发调的、过期的）不出，控制台变量 `xw.WizardAllParams 1` 时也列出来；右边 2D 预览（视图可切）、统计、能不能开局 |
 * | 美术 | 光照与天空、美术参数（藏起来的同上）；右边露出 3D 地图（参数停 0.4 秒后重建） |
 *
 * 生成放后台线程（同 Slate 第一页：改完停 0.25 秒才发起，结果带版本号，回来时不是最新的就丢）；预览转成 PNG 推给网页。
 * 网页点了回 `wizard.*`（见 `HandleAction`）。Slate 向导（`SXWNewGameWizard`）在网页层关着时照旧用，L9a-16 删。
 * ============================================================================
 */
struct FXWWebWizardHost
{
	TFunction<void()> Back;
	TFunction<void(TSharedPtr<FMapGenContext>)> Start;
	TFunction<void(TSharedPtr<FMapGenContext>, const FXWRenderSettings&)> RebuildPreview;
	TFunction<void(int32 Look)> SelectLook;
	TFunction<void(int32 Page)> PageChanged;
};

class XW_API FXWWebWizard : public TSharedFromThis<FXWWebWizard>
{
public:
	/** Config：会话子系统里的开局配置，⚠️ 必须比向导活得久 */
	FXWWebWizard(FXWNewGameConfig* InConfig, FXWWebWizardHost InHost) : Config(InConfig), Host(MoveTemp(InHost)) {}

	TSharedPtr<FJsonObject> BuildTopic() const;
	bool HandleAction(const FString& Name, const FString& Arg);
	/** 发起生成、重建 3D 预览（宿主每帧调） */
	void Tick();

	static constexpr int32 PageMap = 0;
	static constexpr int32 PageLook = 1;

	/** 玩家看不到的参数（开发调的、过期的）：开局向导与网页都不列 */
	static bool IsHiddenMapParam(FName Key, bool bGroupExpandedByDefault);
	static bool IsHiddenRenderParam(FName Key);

private:
	struct FResult
	{
		TSharedPtr<FMapGenContext> Context;
		bool bValid = false;
		FString Reason;
		FString Stats;
		int32 Revision = 0;
	};

	void MarkDirty();
	void Launch();
	void OnFinished(const FResult& Result);
	void RefreshPreview();
	bool IsValidForStart() const;
	FString BlockReason() const;

	FXWNewGameConfig* Config = nullptr;
	FXWWebWizardHost Host;
	int32 Page = PageMap;

	int32 Revision = 0;
	int32 LaunchedRevision = -1;
	bool bGenerating = false;
	double LastChange = 0.0;
	FResult Latest;
	bool bHasResult = false;
	XWMapGenDebug::EMapGenDebugView View = XWMapGenDebug::EMapGenDebugView::HexFinal;
	FString PreviewPng;

	// 美术页 3D 预览
	int32 RenderRevision = 0;
	int32 BuiltRenderRevision = -1;
	int32 BuiltMapRevision = -1;
	double LastRenderChange = 0.0;
	bool bRebuildPending = false;
};
