// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "XWFrontGameMode.generated.h"

class ACameraActor;
class SWidget;

/**
 * ============================================================================
 * 前端关卡 L_XWFront（MF.1）
 * ============================================================================
 *
 * 【背景】加载默认观感关卡，镜头看天空盒，⭐ 每秒水平转 0.5°（用户定）。
 * 【界面】右下角版本号（MF.1）+ C3 主菜单（第 23 步，`XWC3ShellPages::OpenMainMenu`，宿主 `FXWC3ShellHost`）。
 *    「工坊」不重做（23-11 甲）：主菜单把 `SXWWorkshopPage` 推到整页层，关掉时重开主菜单。
 * 【读档】MF.8：读档请求放进会话，切到 L_XWGame 后由游戏模式读；读失败退回这里（原因现在只进日志）。
 * 【没有 Pawn】前端不需要任何可操控的东西。
 * ============================================================================
 */
UCLASS()
class XW_API AXWFrontGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AXWFrontGameMode();

	virtual void BeginPlay() override;
};

UCLASS()
class XW_API AXWFrontPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AXWFrontPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 背景镜头每秒转多少度 */
	UPROPERTY(EditAnywhere, Category = "XW|Front")
	float YawDegreesPerSecond = 0.5f;

	/** 镜头仰角（正值抬头看天） */
	UPROPERTY(EditAnywhere, Category = "XW|Front")
	float CameraPitch = 8.0f;

	UPROPERTY(EditAnywhere, Category = "XW|Front")
	float CameraHeight = 300.0f;

	/** 主菜单点了「新游戏」：置「开局设置」标记 → 显示「正在进入」→ 下一帧切到 L_XWGame（MF.5 起向导在那边） */
	void StartNewGame();

	/** MF.8：「继续游戏」或读档页选了存档：置读档请求 → 显示「正在读取」→ 下一帧切到 L_XWGame */
	void LoadGame(const FString& SavePath);

	/**
	 * ⭐ WS.3：工坊里点了「角色制作」—— 切到捏人台 `L_XWMakerStage`。
	 *
	 * ⚠️ 与「新游戏」不同：它**不置任何会话标记** ——
	 *    ⭐ 捏人台与一局游戏无关，不生成世界、不跑回合。
	 */
	void OpenCharacterMaker();

private:
	/** 显示遮罩，下一帧切到指定关卡 */
	void OpenLevelDeferred(const TCHAR* LevelName, const FText& LoadingText);

	/** 显示遮罩，下一帧切到游戏关卡 */
	void OpenGameLevel(const FText& LoadingText);

	UPROPERTY()
	TObjectPtr<ACameraActor> BackgroundCamera;

	/** 建版本号并挂到视口（BeginPlay 与切语言后重建共用） */
	void BuildVersionLabel();

	TSharedPtr<SWidget> RootWidget;

	/** C3 主菜单（第 23 步）：设宿主、开整页主菜单 */
	void OpenMenu();
	/** 工坊（23-11 甲）：Slate 工坊页推到 C3 整页层 */
	void OpenWorkshop();
	bool bStarting = false;
	/** 建版本号时文字表的修订号：变了（切语言、重读表）就重建（日语版 T-3） */
	uint32 BuiltTextRevision = 0;

	float CurrentYaw = 0.0f;
};
