// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Entity/EntityHandles.h"
#include "XWDemoPlayerController.generated.h"

class SXWPauseMenu;
class SXWNewGameWizard;
class SXWTileYieldLayer;
class SXWViewpointBar;
class SWidget;
class AXWDemoGameMode;

/**
 * demo 关卡的 PlayerController：挂界面、收快捷键。
 *
 * 【两个状态】由 AXWDemoGameMode 在决定进场方式后通知（⚠️ 不在自己 BeginPlay 里猜，
 *  PlayerController 与 GameMode 谁先 BeginPlay 没有保证）：
 *
 *   EnterSetup()  开局设置（MF.5）：挂开局向导；Esc = 回主菜单；→ 不推进回合；
 *                 镜头只在第三页「美术」可操作
 *   EnterGame()   一局进行中（MF.1）：挂回合条；→ 下一回合；Esc 打开 / 关闭暂停菜单；
 *                 F5 快速存档 / F9 快速读档（MF.7 加，MF.8 用户定保留）
 *
 * 【提示条】ShowToast()：屏幕上方中间一行字，停留几秒（自动存档、快速存读档的结果）。
 *
 * ⚠️ 打开暂停菜单时**不做引擎级暂停**：画面、天空照常渲染，只停回合输入、锁镜头（用户定）。
 * ⚠️ PIE 视口里 Esc 会被编辑器拿去停止运行，暂停菜单要在独立窗口里测（或改掉编辑器的停止快捷键）。
 */
UCLASS()
class XW_API AXWDemoPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AXWDemoPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;

	void EnterSetup();
	void EnterGame();

	void OpenPauseMenu();
	void ClosePauseMenu();
	bool IsPauseMenuOpen() const { return bPauseMenuOpen; }

	/** 屏幕上方中间显示一行提示，几秒后消失；bError 用朱砂色 */
	void ShowToast(const FText& Text, bool bError = false);

	// --- ⭐ 视角（2026-09-20 用户定）--------------------------------------
	//
	//   自由视角（句柄未设）  看全世界的产出
	//   某个文明             按该文明的认知过滤：没探索过的格不画产出
	//
	// ⚠️ 状态放在这里而不是放在某个控件里：视角比产出图标大，
	//    ⭐ 以后地形迷雾、单位可见性都要读同一个。
	// ⚠️⚠️ 现在切到文明视角**只有产出图标会消失，地形仍然全看得见** ——
	//    `ApplyFog()` 全工程零调用，地图没有战争迷雾（挂起 H-76）。

	/** ⭐ 未设 = 自由视角 */
	FCivilizationHandle GetViewpointCivilization() const { return ViewpointCiv; }

	void SetViewpointCivilization(FCivilizationHandle Civ) { ViewpointCiv = Civ; }

private:
	AXWDemoGameMode* GetDemoMode() const;
	void SetGameInputMode();
	void SetCameraLocked(bool bLocked);
	void RemoveWidget(TSharedPtr<SWidget>& Widget);

	TSharedPtr<SWidget> WizardRoot;
	TSharedPtr<SWidget> TurnBarRoot;
	TSharedPtr<SWidget> PauseMenuRoot;
	TSharedPtr<SWidget> ToastRoot;

	/** ⭐ 地块产出图标层（Y 键切显隐）。⚠️ 两个指针指的是同一个控件 */
	TSharedPtr<SWidget> YieldLayerRoot;
	TSharedPtr<SXWTileYieldLayer> YieldLayer;

	/** ⭐ 左上角的视角切换条 */
	TSharedPtr<SWidget> ViewpointBarRoot;

	/** ⭐ 当前视角。⚠️ 未设 = 自由视角，⭐ 开局默认就是它 */
	FCivilizationHandle ViewpointCiv;

	FText ToastText;
	bool bToastError = false;
	double ToastUntil = 0.0;
	TSharedPtr<SXWPauseMenu> PauseMenu;

	bool bInSetup = false;
	bool bPauseMenuOpen = false;
};
