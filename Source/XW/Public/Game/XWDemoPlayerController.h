// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Entity/EntityHandles.h"
#include "UI/XWNoticeText.h"
#include "XWDemoPlayerController.generated.h"

class SXWPauseMenu;
class SXWNewGameWizard;
class SXWTileYieldLayer;
class SXWTileResourceLayer;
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

	// --- ⭐⭐ 事件布告（NB.1）------------------------------------------
	//
	//   ⚠️ 与 `ShowToast` 的分工：**toast 管系统提示**（存档成功失败），
	//      ⭐⭐ **布告管世界事件** —— 屏幕正中、压暗背景、要点确认。
	//   ⭐ 句子全在 `Content/XW/Text/Notices.json` 里，这里只传 Id。

	/** ⚠️ Id 是文本表里的键；⭐ 查不到会在屏幕上报错（不是默默不弹） */
	void ShowNotice(const FString& NoticeId, const FXWNoticeArgs& Args = FXWNoticeArgs());

	/**
	 * 弹一条编年史大事（编年史重构 C2）：`Notices.json` 里有 `When` = `Chronicle.<种类>` 的布告就用它（占位符填这条记录的参数），
	 * 没有就用通用的 `Notice.Chronicle`（标题 = 种类名，正文 = 编年史文本表那一句）
	 */
	void ShowChronicleNotice(const struct FChronicleEntry& Entry);

	/** ⭐ 按顺序播一段剧本（文本表 `Scripts` 里的一段，例如 `Opening`） */
	void PlayNoticeScript(const FString& ScriptName);

	bool IsNoticeOpen() const { return bNoticeOpen; }

	/** ⭐ 布告日志面板（NB.2）—— ⚠️ 入口只有 **L 键**，暂停菜单不动 */
	void ToggleNoticeLog();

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

	/** ⭐ 把队列头那一条挂上去 */
	void ShowNextNotice();
	/** ⭐ 关掉当前这条；⚠️ 后面还排着就接着弹 */
	void DismissCurrentNotice();

	/** ⭐ 布告 / 日志关掉之后恢复镜头与回合输入 */
	void RestoreInputAfterNotice();

	TSharedPtr<SWidget> WizardRoot;
	TSharedPtr<SWidget> TurnBarRoot;
	TSharedPtr<SWidget> PauseMenuRoot;
	TSharedPtr<SWidget> ToastRoot;

	/** ⭐ 地块产出图标层（Y 键切显隐）。⚠️ 两个指针指的是同一个控件 */
	TSharedPtr<SWidget> YieldLayerRoot;
	TSharedPtr<SXWTileYieldLayer> YieldLayer;

	/** 地块资源标记（2026-09-26，资源显示）。与产出层同一个 Y 键 */
	TSharedPtr<SWidget> ResourceLayerRoot;
	TSharedPtr<SXWTileResourceLayer> ResourceLayer;

	/** ⭐ 左上角的视角切换条 */
	TSharedPtr<SWidget> ViewpointBarRoot;

	/** ⭐ 当前视角。⚠️ 未设 = 自由视角，⭐ 开局默认就是它 */
	FCivilizationHandle ViewpointCiv;

	FText ToastText;
	bool bToastError = false;
	double ToastUntil = 0.0;

	// --- ⭐ 布告队列（NB.1）---------------------------------------------
	//
	// ⭐ 第一版就放在这里，跟 `ToastText` 同一层 ——
	//    ⚠️ 不单独抽类；NB.2 做日志时再看要不要拆。

	struct FPendingNotice
	{
		FText Title;
		FText Body;
	};

	/** ⚠️ 队头就是正在显示的那一条 */
	TArray<FPendingNotice> NoticeQueue;

	/** ⭐ 本批一共几条（右下角那个「1 / 3」）；队空了归零 */
	int32 NoticeBatchTotal = 0;

	// ⭐⭐ NB.2：「弹过没有」搬进了 GameMode 的**布告日志**（进存档）——
	//    ⚠️ NB.1 时它是这里一个进程内的 `TSet`，读档后就忘了，
	//    ⭐ 于是屏障那条会重弹。现在问的是 `Mode->HasShownNotice()`。

	TSharedPtr<SWidget> NoticeRoot;
	bool bNoticeOpen = false;

	/** ⭐ 日志面板（L 键）—— ⚠️ 每次打开现建 */
	TSharedPtr<SWidget> NoticeLogRoot;
	bool bNoticeLogOpen = false;
	/** 日志面板上次停在哪一页（0 布告 / 1 编年史；只在内存里，C2） */
	int32 NoticeLogTab = 0;
	TSharedPtr<SXWPauseMenu> PauseMenu;

	bool bInSetup = false;
	bool bPauseMenuOpen = false;
};
