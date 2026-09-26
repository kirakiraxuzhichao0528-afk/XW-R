// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MapGen/MapGenTypes.h"
#include "Look/XWLookSubsystem.h"
#include "Render/XWRenderParamTable.h"
#include "XWSessionSubsystem.generated.h"

/** 两张外壳关卡的路径 */
namespace XWMaps
{
	inline const TCHAR* const Front = TEXT("/Game/XW/Maps/L_XWFront");
	inline const TCHAR* const Game  = TEXT("/Game/XW/Maps/L_XWGame");

	/** ⭐ 捏人台（WS.2）—— ⚠️ 它取代了旧的 `L_XWMaker` */
	inline const TCHAR* const MakerStage = TEXT("/Game/XW/Maps/L_XWMakerStage");
}

/**
 * ============================================================================
 * 开局配置（MF.1 立骨架）
 * ============================================================================
 *
 * ⭐ demo GameMode **只从这里读开局参数**，不再写死。
 *
 *   MF.4  第一页（地图生成）填 MapGen
 *   MF.5  第三页（美术）    填 Look + Render（用户 2026-09-17 把美术挪到第三页）
 *   MF.6  第二页（规则）    填规则
 *   ⚠️ 读档**不改**这里（MF.9 用户定 B）：读出来的配置放在 AXWDemoGameMode::RunningConfig，向导永远显示上次开局用的那组
 *
 * ⚠️ MF.1 只有默认值：「照抄默认值」—— 地图就是 FMapGenParams 的默认 168×108，
 *    渲染器参数就是 AXWMapRenderer 的类默认值（水深 500、云 0）。
 *    唯一改动是 bUseKayKitMeshes：渲染器类默认关（白膜），demo 要开。
 * ============================================================================
 */
struct XW_API FXWNewGameConfig
{
	/** 地图生成参数。⚠️ MF.1 种子照抄默认值 0，每局同一张图；换种子等 MF.4 第一页 */
	FMapGenParams MapGen;

	/** 观感关卡（天空 + 光照） */
	EXWLook Look = XWLooks::Default;

	/** 3D 地图的美术参数（MF.5 开局向导第三页「美术」） */
	FXWRenderSettings Render;

	/** ⭐ demo 用 KayKit 素材画地图（渲染器类默认是白膜） */
	bool bUseKayKitMeshes = true;
};

/**
 * 跨关卡的会话状态：前端 → 游戏关卡之间传开局配置。
 * GameInstance 子系统在关卡切换时不销毁。
 */
UCLASS()
class XW_API UXWSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** MF.6：启动时读入「上次的开局设置」 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** MF.6：开局向导点「开始游戏」时存当前开局配置（用户定：只在这时存） */
	void SaveLastConfig() const;

	const FXWNewGameConfig& GetNewGameConfig() const { return NewGameConfig; }
	FXWNewGameConfig& GetNewGameConfigMutable() { return NewGameConfig; }

	/**
	 * MF.5：主菜单点「新游戏」时置位，游戏关卡据此进入「开局设置」（显示向导、先不开局）。
	 * 读一次就清掉 —— 编辑器里直接运行 L_XWGame 时没有这个标记，照旧用当前配置立即开局。
	 */
	void RequestSetup() { bSetupRequested = true; }
	bool ConsumeSetupRequest() { const bool b = bSetupRequested; bSetupRequested = false; return b; }

	/**
	 * MF.8：主菜单「继续游戏 / 读取存档」时置位，游戏关卡据此读档（不进开局设置）。读一次就清掉。
	 */
	void RequestLoad(const FString& SavePath) { PendingLoadPath = SavePath; }
	bool ConsumeLoadRequest(FString& OutSavePath)
	{
		OutSavePath = MoveTemp(PendingLoadPath);
		PendingLoadPath.Reset();
		return !OutSavePath.IsEmpty();
	}

	/** MF.8：回到主菜单时要提示的一句话（比如读档失败的原因）。读一次就清掉 */
	void SetFrontEndNotice(const FText& Notice) { FrontEndNotice = Notice; }
	FText ConsumeFrontEndNotice() { FText Out = FrontEndNotice; FrontEndNotice = FText::GetEmpty(); return Out; }

	/** ER-6-10D D-0：数据表检查出的错，回到主菜单时弹出来。读一次就清掉 */
	void SetFrontEndDataErrors(const TArray<FString>& Errors) { FrontEndDataErrors = Errors; }
	TArray<FString> ConsumeFrontEndDataErrors() { TArray<FString> Out = MoveTemp(FrontEndDataErrors); FrontEndDataErrors.Reset(); return Out; }

private:
	FXWNewGameConfig NewGameConfig;
	bool bSetupRequested = false;
	FString PendingLoadPath;
	FText FrontEndNotice;
	TArray<FString> FrontEndDataErrors;
};
