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
 * 【界面】右下角版本号（MF.1）+ 底部主菜单（MF.2，SXWMainMenu）。
 * 【读档】MF.8：读档请求放进会话，切到 L_XWGame 后由游戏模式读；读失败退回这里并在主菜单下方提示原因。
 * 【没有 Pawn】前端不需要任何可操控的东西。
 * 【网页主菜单】第一版落地 L9a-15（用户定 1 甲）：这里也建网页层（`index.html?ingame&front`，话题 `shell` / `prefs`，`FXWWebShell`）；
 *    网页第一次起来要一两秒，这段时间 Slate 主菜单先顶着，网页报 `shell.ready` 后收起；「工坊」还是 Slate（不重做），回到主页时网页接回去。
 *    控制台变量 `xw.WebLayer 0` 时不建，照旧 Slate。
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

	/** 建主菜单并挂到视口（BeginPlay 与切语言后重建共用） */
	void BuildMenu();

	TSharedPtr<SWidget> RootWidget;
	TSharedPtr<class SXWMainMenu> MainMenu;

	/** 网页主菜单（L9a-15） */
	void StartWeb();
	void HandleWebAction(const FString& Name, const FString& Arg);
	/** 网页起来了且不在工坊：收起 Slate 主菜单、键盘给网页 */
	void ShowWebMenu();
	TSharedPtr<class FXWWebUI> WebUI;
	TSharedPtr<class FXWWebShell> WebShell;
	bool bWebReady = false;
	bool bInWorkshop = false;
	bool bStarting = false;
	/** 建主菜单时文字表的修订号：变了（切语言、重读表）就重建（日语版 T-3） */
	uint32 BuiltTextRevision = 0;

	float CurrentYaw = 0.0f;
};
