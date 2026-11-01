// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Entity/EntityHandles.h"
#include "UI/XWNoticeText.h"
#include "Story/StoryTable.h"
#include "UI/SXWCapitalPicker.h"
#include "World/PlayerEvents.h"
#include "UI/SXWBattleBar.h"
#include "UI/SXWMapLabelLayer.h"
#include "UI/SXWPersonPanel.h"
#include "World/Commands.h"
#include "UI/SXWCityPanel.h"
#include "UI/SXWTopBar.h"
#include "UI/SXWStarChart.h"
#include "UI/SXWOraclePanel.h"
#include "UI/SXWPolicyPanel.h"
#include "UI/SXWDiploPanel.h"
#include "UI/SXWDealTable.h"
#include "UI/SXWBargainCard.h"
#include "UI/SXWPromotePanel.h"
#include "UI/SXWTrialPanel.h"
#include "UI/SXWCraftPanel.h"
#include "UI/SXWAdamChildPicker.h"
#include "UI/SXWGameOverPanel.h"
#include "UI/XWLens.h"
#include "UI/SXWNotifyBar.h"
#include "XWDemoPlayerController.generated.h"

class SXWPauseMenu;
class SXWNewGameWizard;
class SXWTileYieldLayer;
class SXWTileResourceLayer;
class SXWTileHighlightLayer;
struct FXWMapHighlights;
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
	//   ⭐ 句子全在剧情表（`Content/XW/Text/Story/`，种类「布告」）里，这里只传 Id。

	/** ⚠️ Id 是文本表里的键；⭐ 查不到会在屏幕上报错（不是默默不弹） */
	void ShowNotice(const FString& NoticeId, const FXWNoticeArgs& Args = FXWNoticeArgs());

	/**
	 * 弹一条编年史大事（编年史重构 C2）：剧情表里有触发点「编年史.<种类>」的布告就用它（占位符填这条记录的参数），
	 * 没有就用通用的 `Notice.Chronicle`（标题 = 种类名，正文 = 编年史文本表那一句）
	 */
	void ShowChronicleNotice(const struct FChronicleEntry& Entry);

	/**
	 * 表现层的触发点（「开局」这类，A-3d）：按剧情表里的先后，把这个触发点上的剧情都播一遍——布告弹布告，其余走 `PlayStory`。
	 * 整段的条件只能看「世界」的字段（没有角色），不满足的不播
	 */
	void PlayTriggerStories(const FString& Trigger);

	bool IsNoticeOpen() const { return bNoticeOpen; }

	// --- 鼠标选格与地图高亮（玩家介入 A-4b）---------------------------------

	/** 点了地图上的一格（左键）；参数 = 格。A-4c 选首都、A-6 选人从这里接 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnXWTileClicked, int32);
	FOnXWTileClicked OnTileClicked;

	/** 地图高亮：悬停、选中、范围、逐格上色（高亮层每帧照它画） */
	FXWMapHighlights& GetMapHighlights() { return *MapHighlights; }

	/** 屏幕上某个位置（视口像素）对着哪一格；打不到返回 INDEX_NONE */
	int32 PickTileAtScreen(const FVector2D& ScreenPx) const;

	/** 当作鼠标在那个位置（开发命令验证用）：设悬停，bClick 时再当作点了一下 */
	int32 SimulatePointer(const FVector2D& ScreenPx, bool bClick);

	/** 开发：鼠标下换格时打一行日志（`XW.Tile.Hover`） */
	bool bLogHoverTile = false;

	/** 开发：为什么拾取不到（`XW.Tile.WhyNoPick`）：挡住拾取的开关、那个点从外到里的控件、算不算在地图上；ViewportPx 空 = 现在的鼠标 */
	FString DescribePointerAt(const FVector2D* ViewportPx) const;

	// --- 选首都（玩家介入 A-4c）---------------------------------------------

	/** 正在选首都（开场播完、开局还差「选首都」时自动进入；建好首都退出） */
	bool IsPickingCapital() const { return bCapitalPicking; }

	/** 「下一个推荐」：镜头轮流对到推荐城址 */
	void FocusNextCapitalSite();

	/** 当作在选首都时点了这一格（开发命令验证用；同左键） */
	void ClickCapitalTile(int32 Tile) { OnCapitalTileClicked(Tile); }

	/** 确认卡开着时当作点了「建城」（开发命令验证用）；Name 空 = 用建议的名字 */
	void ConfirmCapitalForDev(const FString& Name);

	// --- 亚当孕育第一人（玩家介入 A-4d）---------------------------------------

	/** 选人卡开着时当作选了第几个 / 点了「就是他了」（开发命令验证用）；返回卡开没开着 */
	bool PickChildForDev(int32 Index);
	bool ConfirmChildForDev(const FString& Name);

	/** ⭐ 布告日志面板（NB.2）—— ⚠️ 入口只有 **L 键**，暂停菜单不动 */
	void ToggleNoticeLog();

	/** 开发命令用：日志面板下次打开停在第几页（0 布告 / 1 编年史 / 2 剧情） */
	void SetNoticeLogTab(int32 Tab) { NoticeLogTab = Tab; }

	// --- 剧情（玩家介入 A-3c）---------------------------------------------

	/**
	 * 播一段剧情：布告走 `ShowNotice`；开场页、对话排进剧情队列（一次一段，压暗、挡操作）；顾问排进顾问队列（左侧小卡，不挡操作）。
	 * 不看触发点和条件（那是调用方的事）。剧情都是唯一的：这局播过的不再播（bPreview = 开发命令预览，不受限、也不记）。Binding 里没绑的角色，文字里显示「？」
	 */
	void PlayStory(const FString& StoryId, const FStoryBinding& Binding = FStoryBinding(), bool bPreview = false, bool bWorldChoice = false);

	/**
	 * 世界里等玩家选的碎片剧情（A-3f2）：还没排上的按发生的先后排进队列播。玩家走完整段后，选择路径作为指令「剧情选择」提交给世界；
	 * 没选完就结束回合，世界替选第一项。回合走完、读档后都调
	 */
	void ShowAwaitingStories();

	// --- 事件队列（玩家介入 A-5）--------------------------------------------

	/** 犹格文明现在的事件（开局两步 + `XWPlayerEvents::Collect`）；挡的在前 */
	void CollectPlayerEvents(TArray<struct FPlayerEvent>& Out) const;

	/** 回合条按钮 / 回车：等大模型时不动；有挡的事件就跳到第一件；没有就结束回合 */
	void PressTurnButton();
	/** 快捷键（E-8b）：T 星位图 · P 政令 · R 信条 · K 外交 · C 首都 · N 下一个没命令的人。返回做了什么（不成写原因），开发命令 `XW.Dev.Key` 也走这里 */
	FString HandleHotkey(FName Key, bool& bOutOk);
	/** 有面板、弹窗或选格模式开着：快捷键不触发 */
	bool IsHotkeyBlocked() const;

	// --- 选人与移动（玩家介入 A-6a）-------------------------------------------

	/** 选中一个人（空句柄 = 取消）：金色选中描边、这回合走得到的格（青蓝） */
	void SelectPerson(FPersonHandle Person);
	FPersonHandle GetSelectedPerson() const { return SelectedPerson; }

	/** 让选中的人走到这一格（同右键单击）：格上是敌人或敌城就「攻击」（A-6b），这回合走得到下「移动」，到不了下「前往」 */
	struct FCommandResult OrderSelectedTo(int32 Tile);

	/** 空格：选中的人交战里空过（A-6b），平时待命（A-7c） */
	struct FCommandResult PassSelected();

	/** 人物面板现在显示的内容（开发命令 `XW.Unit.Panel`，A-7a）；先按世界重算一遍 */
	FString DescribePersonPanel();
	/** 当作点了人物面板上的第几个按钮（从 0 数；开发命令用） */
	void PressPersonPanelAction(int32 Index) { OnPersonPanelAction(Index); }

	/** 城市面板现在显示的内容（开发命令 `XW.City.Panel`，A-8a）；先按世界重算一遍 */
	FString DescribeCityPanel();
	/** 星位图：打开 / 当作点了某个节点 / 打出内容（开发命令 `XW.Star.*`，A-9b） */
	void OpenStarChartForDev() { OpenStarChart(3); }
	/** 地图右键菜单（L9a-14）：开发命令 `XW.Map.Menu` 在这一格开菜单（画在视口中间偏右下），Pick 就当作点了第一项 */
	bool OpenMapMenuForDev(int32 Tile, bool bPick, FName Item = NAME_None);
	/** 右键菜单现在列的几项（开发命令打出来看） */
	TArray<FXWMapMenuItem> GetMapMenuItemsForDev() const { return MapLabels.IsValid() ? MapLabels->MenuItems : TArray<FXWMapMenuItem>(); }
	/** 献祭与神谕面板（玩家介入 D-6b）：开发命令 `XW.Oracle 开` 用 */
	void OpenOraclePanel();
	/** 体制面板（玩家介入 E-3b；5b 起）：Page 0 政体 · 1 宗教体制 · 2 信条（E-3c）；开发命令 `XW.Policy open` 也用 */
	void OpenPolicyPanel(int32 Page = 0);
	/** 开发命令照面板操作（E-3b）：切页、点第几个槽、点哪张神令 / 哪个政体（Id 或名字） */
	void SetPolicyPageForDev(int32 Page) { OnPolicyPage(Page); }
	bool ClickPolicyChoiceForDev(const FString& IdOrName);
	/** 面板现在的内容写成几行（开发命令 `XW.Policy` 打印） */
	FString DescribePolicyPanelForDev();
	/** 人物面板的装备 / 术式槽操作（E-6a，代码见 `FOnXWPanelSlot`）；开发命令也用 */
	void OnPersonPanelSlot(int32 Code, int32 Index);
	/** 晋升弹窗（E-6b）：人物面板「晋升…」、提醒「能晋升」、开发命令 `XW.Unit.Promote` 都走这里 */
	void OpenPromote(FPersonHandle Person);
	/** 照弹窗操作（代码见 `FOnXWPromoteAction`）、打出弹窗内容（开发命令用） */
	void OnPromoteAction(int32 Code, int32 Index);
	FString DescribePromoteForDev();
	/** 外交面板（玩家介入 E-4c）：领袖条、事件、点别国城横幅、开发命令 `XW.Diplo.Panel` 都走这里；Moment = 对方说哪一类话（`XWLeaderLines`，E-4d） */
	void OpenDiploPanel(FCivilizationHandle Target, const FString& Moment = TEXT("Greeting"));
	/** 谈判桌（玩家介入 E-4d）：我方提交易 / 索要；看别国提来的那份 */
	void OpenDealTable(FCivilizationHandle Partner, bool bDemand);
	void OpenIncomingDeal(FCivilizationHandle Partner);
	/** 开发命令照桌子操作（代码见 `FOnXWDealAction`）、打出桌面 */
	void DealActionForDev(int32 Code, int32 Index) { RefreshDealTable(true); OnDealAction(Code, Index); }
	FString DescribeDealTableForDev();
	/** 开发命令照面板操作：点第几个按钮（0.. 外交指令，100.. 议和答复，200.. 交易答复） */
	void ClickDiploForDev(int32 Index) { RefreshDiploPanel(true); OnDiploAction(Index); }
	/** 领袖条、面板、头像的情况写成几行（开发命令 `XW.Diplo.Panel` 打印） */
	FString DescribeDiploPanelForDev();
	/** 透镜（玩家介入 E-1）：切到哪一种（关 = None）；开发命令 `XW.Lens` 也用 */
	void SetLens(EXWLens InLens);
	EXWLens GetLens() const { return Lens; }
	/** 透镜现在画了什么（开发命令打印） */
	FString DescribeLensForDev();
	/** 开发命令照面板操作（D-6c 验收）：点第几行的第几个按钮、选主持者、勾奇珍 */
	void ClickOracleForDev(int32 VictimIndex, int32 OptionIndex) { RefreshOraclePanel(true); OnOracleIssue(VictimIndex, OptionIndex); }
	void PickOracleHostForDev(int32 VictimIndex, int32 HostIndex) { RefreshOraclePanel(true); if (OracleData.Victims.IsValidIndex(VictimIndex)) { OnOracleHost(OracleData.Victims[VictimIndex].Key, HostIndex); } }
	void ToggleOracleLuxuryForDev(FName Id) { OnOracleLuxury(Id); }
	/** 开着的确认框当作点了确认（开发命令 `XW.Oracle 确认`）。返回有没有确认框 */
	bool ConfirmPendingForDev() { if (!PendingConfirm) { return false; } TFunction<void()> F = MoveTemp(PendingConfirm); ClosePlaceConfirm(); F(); return true; }
	/** 传教（E-6c1，开发命令 `XW.Unit.Preach`）：Op = 城（按第 N 个「传教：城名…」，打出确认卡）/ 中止 / 确认（点确认卡）；空 = 打出面板 */
	FString PreachForDev(const FString& Op, int32 N);
	/** 闯关弹窗（E-6c2）：人物面板「闯关：神迹名…」、开发命令 `XW.Unit.Trial` 都走这里 */
	void OpenTrial(FPersonHandle Person, FName Landmark);
	/** 照闯关弹窗操作（代码见 `FOnXWTrialAction`）；开发命令：Op = 开（按第 N 个「闯关：…」）/ 人（勾 / 取消第 N 个候选）/ 确认（闯这一关）；空 = 打出弹窗 */
	void OnTrialAction(int32 Code, int32 Index);
	FString TrialForDev(const FString& Op, int32 N);
	/** 打造弹窗（E-7f）：城市面板「挂：打造…」、开发命令 `XW.City.Craft` 都走这里 */
	void OpenCraft(FCityHandle City);
	/** 照打造弹窗操作（代码见 `FOnXWCraftAction`）；开发命令：Op = 开 / 装备 n / 换 n / 选 n / 奇珍 n / 确认；空 = 打出弹窗 */
	void OnCraftAction(int32 Code, int32 Index);
	FString CraftForDev(const FString& Op, int32 N);
	/** 失败画面（E-9）：bAwakening = 阿撒托斯苏醒，否则犹格文明覆灭。GameMode 结算出覆灭时调，开发命令 `XW.Dev.GameOver` 也走这里（只弹画面，不改世界） */
	void OpenGameOver(bool bAwakening);
	void CloseGameOver();
	FString DescribeGameOverForDev() const { return bGameOverOpen ? XWGameOver::Describe(GameOverData) : FString(TEXT("game over screen is not open")); }
	/** 打开暂停菜单并翻到读档页 */
	void OpenLoadPage();
	/** 面板现在的内容写成几行（开发命令 `XW.Oracle` 打印：行号、主持者、按钮号与能不能点） */
	FString DescribeOraclePanelForDev();
	void PickStarForDev(FName NodeId) { OnStarPick(NodeId); }
	FString DescribeStarChart();
	/** 当作点了城市面板上的第几项（从 0 数；开发命令用） */
	void PressCityPanelEntry(int32 Index) { OnCityPanelEntry(Index); }
	/** 城市面板换到第几页（0 产出 · 1 购买 · 2 人 · 3 城防；开发命令 `XW.City.Tab`，截图验收用） */
	/** 没选城时先选犹格的首都（验收用） */
	void OpenCityTabForDev(int32 Tab);
	/** 人物面板切页签（0 概况、1 关系；截图用，重做落地 1f） */
	void SetPersonTabForDev(int32 Tab) { if (PersonPanelWidget.IsValid()) { PersonPanelWidget->SetTab(Tab); } }
	/** 放置模式里当作点了一格；bConfirm = 弹了确认框就当作点了「排下」（开发命令 `XW.City.PlaceAt`，A-8b）。返回现在的状态一句话 */
	FString PlaceAtForDev(int32 Tile, bool bConfirm);

	/** 选中一座城（A-6c：市中心金色描边、领土细轮廓、横幅描金边；城市面板在 A-8）；空句柄 = 取消 */
	void SelectCity(FCityHandle City);

	bool IsStoryOpen() const { return bStoryOpen; }

	/** 开发命令用：当作点了正在播的那一页的第几个选项（-1 = 继续）；bAdvisor = 顾问那一张 */
	void ChooseStoryOption(int32 VisibleIndex, bool bAdvisor = false) { OnStoryChoose(bAdvisor, VisibleIndex); }

	/** 开发命令用：关掉排着的全部布告 */
	void CloseAllNotices() { NoticeQueue.SetNum(FMath::Min(NoticeQueue.Num(), 1)); DismissCurrentNotice(); }

	// --- ⭐ 视角（2026-09-20 用户定）--------------------------------------
	//
	//   自由视角（句柄未设）  看全世界的产出
	//   某个文明             按该文明的认知过滤：没探索过的格不画产出
	//
	// ⚠️ 状态放在这里而不是放在某个控件里：视角比产出图标大，
	//    ⭐ 以后地形迷雾、单位可见性都要读同一个。
	// ⚠️⚠️ 现在切到文明视角**只有产出图标会消失，地形仍然全看得见** ——
	//    `ApplyFog()` 全工程零调用，地图没有战争迷雾（挂起 旧 H-76）。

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

	/** 正在播的一段剧情 */
	struct FStorySession
	{
		FString Id;
		FStoryBinding Binding;
		int32 Page = 0;
		/** 这一页显示出来的选项是表里的第几个 */
		TArray<int32> Visible;
		/** 开发命令预览：不看、不记「播过」 */
		bool bPreview = false;
		/** 世界里等玩家选的碎片剧情：选择不在这里生效，走完整段后提交「剧情选择」（A-3f2） */
		bool bWorldChoice = false;
		/** 一路选过的（每次抉择选了那一页的第几个选项，从 1 数） */
		TArray<int32> Path;
	};

	/** 把队头那段的当前页挂上去（bAdvisor = 顾问队列） */
	void ShowStoryPage(bool bAdvisor);
	/** 点了第几个显示出来的选项（-1 = 继续 / 知道了） */
	void OnStoryChoose(bool bAdvisor, int32 VisibleIndex);
	/** 收掉队头那段；后面还排着就接着播 */
	void EndStory(bool bAdvisor);

	/** 队头就是正在播的 */
	TArray<FStorySession> StoryQueue;
	TArray<FStorySession> AdvisorQueue;
	TSharedPtr<SWidget> StoryRoot;
	TSharedPtr<SWidget> AdvisorRoot;
	/** 已经排进队列、还没提交的世界剧情 */
	TSet<FString> QueuedWorldStories;
	bool bStoryOpen = false;
	/** 网页剧情页（L9a-13）：当前这一页，给本局话题 story；空 = 没有在播 */
	TSharedPtr<class FJsonObject> WebStory;
	/** 网页顾问卡、布告卡这一张（L9a-16）：话题 advisor / notice */
	TSharedPtr<class FJsonObject> WebAdvisor;
	TSharedPtr<class FJsonObject> WebNotice;
	/** 局内界面搭好了没（L9a-16 起替代原来拿回合条控件判断） */
	bool bGameHudBuilt = false;
	/** 网页确认框（L9a-16，原 SXWConfirmDialog）：标题、按钮字；正文与回调在 PendingConfirmText / PendingConfirm */
	bool bConfirmOpen = false;
	FString ConfirmTitle;
	FString ConfirmOkText;
	/** 放置模式顶上的提示（L9a-16 起给网页话题 place） */
	FText GetPlacePromptText() const;
	int32 WebStorySerial = 0;
	/** 网页结局（L9a-13）：每开一次失败画面加一，网页按它决定要不要从本朝史翻起 */
	int32 GameOverSerial = 0;

	TSharedPtr<SWidget> WizardRoot;
	TSharedPtr<SWidget> TurnBarRoot;
	/** 右侧朝政入口、回合横幅（地图美术重做 R-9） */
	TSharedPtr<SWidget> CourtNavRoot;
	TSharedPtr<SWidget> TurnBannerRoot;
	/** 网页界面层与数据桥（第一版落地 L9a-1）：随局内界面建、拆；是唯一的界面（L9a-16），没有开关 */
	TSharedPtr<class FXWWebUI> WebUI;
	/** 地图心声气泡（L9a-2）：心声打开那一下、开着时每回合开始飘一阵 */
	TSharedPtr<class SXWVoiceBubbles> VoiceBubbles;
	TSharedPtr<SWidget> VoiceRoot;
	bool bVoiceWasOn = false;
	int32 VoiceBurstTurn = -1;
	/** 网页界面层的「界面动作」（L9a-2）：开 Slate 面板、点通知、结束回合按钮 */
	void HandleWebAction(const FString& Name, const FString& Arg);
	/** 网页现在开着哪个整页面板（空 = 没有；L9a-3 起奏章） */
	FString WebPage;
	/** 集市页挑的买家（L9c 界面统一更新 U6）：王、主角或神授的人；空 = 王 */
	FPersonHandle MarketBuyer;
	/** 网页主界面要的局内界面状态（话题 hud） */
	TSharedPtr<class FJsonObject> BuildWebHud() const;
	/** 网页人物卡与人物页看的那个人（L9a-6）：选中的本国人；没选人时是点到的别国的人（只看、看面板、送礼，不能下令） */
	FPersonHandle ViewedPerson;
	FPersonHandle GetWebPerson() const { return SelectedPerson.IsSet() ? SelectedPerson : ViewedPerson; }
	/** 点到的格上看得见的别国的人（网页层开着时用；没有返回空） */
	FPersonHandle FindVisibleOtherAt(int32 Tile) const;
	/** 外壳与弹窗的网页话题与动作（L9a-15，`XWDemoPlayerControllerShell.cpp`）：晋升、打造、选首都、选人卡 */
	void RegisterShellWebTopics();
	bool HandleShellWebAction(const FString& Name, const FString& Arg);
	/** 网页选人卡的候选（Slate 选人卡自己存一份）与开发命令挑的第几个 */
	TArray<FXWChildCandidate> WebChildCandidates;
	int32 WebChildPick = -1;
	/** 网页选首都的确认卡摆在哪（点那一下鼠标的位置，视口比例） */
	FVector2D WebCapitalAt = FVector2D(0.5, 0.5);
	/** 网页暂停菜单（话题 shell，L9a-15）：存读档、设置、光照与天空；菜单状态比局内界面活得久（切语言、读档重建界面时不丢） */
	TSharedPtr<class FXWWebShell> WebShell;
	bool bWebPause = false;
	/** 网页层在时打开 / 关上网页暂停菜单；不在返回 false（照旧用 Slate） */
	bool OpenWebPause(const FString& View = TEXT("main"));
	bool CloseWebPause();
	/** 网页开局向导（话题 wizard，L9a-15）：开局设置时就建网页层（`index.html?ingame&setup`），网页起来了撤掉 Slate 向导；进局时拆掉、局内界面另建 */
	void StartSetupWeb();
	TSharedPtr<class FXWWebWizard> WebWizard;
	/** 神迹的低语（R-8）：点了带低语的格，字浮在模型头顶，淡入、停一会、淡出（同 Scripts/three/showcase.html 的 #whisper） */
	TSharedPtr<SWidget> WhisperRoot;
	FText WhisperText;
	FVector WhisperAt = FVector::ZeroVector;
	double WhisperStart = -100.0;
	/** 建 HUD 时文字表的修订号：变了（切语言、重读表）就重建（日语版 T-3） */
	uint32 BuiltTextRevision = 0;
	/** EnterGame 里纯建界面的那部分：地图层、面板外框、顶栏、视角条、回合条、提示条、暂停菜单 */
	void BuildGameHud();
	void RemoveGameHud();
	/** 关掉按需打开的面板，拆掉 HUD 再建；暂停菜单开着就重新打开并翻回设置页 */
	void RebuildForLanguage();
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

	/** 地图高亮层（A-4b）与它照着画的数据 */
	TSharedPtr<SWidget> HighlightLayerRoot;
	TSharedPtr<FXWMapHighlights> MapHighlights;

	/** 每帧：鼠标下是哪一格（悬停）、左键点格（选中并广播） */
	void UpdateMapPointer();

	// 选首都（A-4c）
	bool bCapitalPicking = false;
	bool bCapitalConfirmOpen = false;
	TArray<int32> CapitalSites;
	int32 CapitalSiteCursor = 0;
	FXWTileInfo HoverInfo;
	FXWTileInfo ConfirmInfo;
	TSharedPtr<SWidget> CapitalBannerRoot;
	TSharedPtr<SWidget> CapitalCardRoot;
	TSharedPtr<SWidget> CapitalCard;
	TSharedPtr<SWidget> CapitalConfirmRoot;
	TSharedPtr<class SXWCapitalConfirm> CapitalConfirm;
	FDelegateHandle CapitalClickHandle;
	void TickCapitalPick();
	void BeginCapitalPick();
	void EndCapitalPick();
	void OnCapitalTileClicked(int32 Tile);
	void CloseCapitalConfirm();
	void FocusCameraOnTile(int32 Tile);
	/** 一格的信息（悬停卡片、确认卡用） */
	FXWTileInfo DescribeTileForCapital(int32 Tile) const;

	// 选人与移动（A-6a）
	FPersonHandle SelectedPerson;
	int32 PathPreviewTile = INDEX_NONE;
	int32 PrevHoverTile = INDEX_NONE;
	int32 RightPressTile = INDEX_NONE;
	float RightDrag = 0.0f;
	double SelectionRefreshedAt = 0.0;
	/** 人物面板点了「移动」/「攻击」后的选目标：0 = 没有，1 = 移动，2 = 攻击；下一次左键点格就下令，右键或 Esc 取消，换人也取消 */
	uint8 PersonAim = 0;
	FPersonHandle FindOwnPersonAt(int32 Tile) const;
	void RefreshSelectionHighlights();
	void UpdatePathPreview();
	void OnMapTileClicked(int32 Tile);
	void TickUnitControl(float DeltaTime);

	// 横幅与飘字（A-6c）
	TSharedPtr<SWidget> MapLabelRoot;
	TSharedPtr<SWidget> MapBannerRoot;
	TSharedPtr<FXWMapLabels> MapLabels;
	TMap<FString, float> SeenEventAmounts;
	const class FXWWorld* LastLabelWorld = nullptr;
	void TickMapLabels();
	/** 这一格上有选中的人能打的目标：站着的敌人，或敌城的市中心（A-6b 右键攻击、A-6 验收：停在上面不画路径） */
	bool IsEnemyTargetTile(int32 Tile) const;
	/** 鼠标下是哪块城市横幅 */
	FCityHandle FindBannerAtMouse() const;

	// 地图右键菜单与亲临（第一版落地 L9a-14，用户定 C4 甲）
	/** 菜单开在第几回合（过了回合就收） */
	int32 MapMenuTurn = INDEX_NONE;
	/** 亲临那一片现在亮着的中心格（跟世界里的不一样就重设高亮） */
	int32 PresenceLitTile = INDEX_NONE;
	/** 没选人时右键单击一格：开菜单（亲临 · 看这一格 · 派人去）；bSend = 开「派人去」那一层。开不了返回 false */
	bool OpenMapMenu(int32 Tile, const FVector2f* At = nullptr, bool bSend = false);
	/** 「派人去」那一层（L9a-14 补，用户定 2 甲）：这一格合适的差遣敕令；每项打开敕令页时带的拟令（JSON）记在 MapMenuDispatch */
	void BuildSendMenu(const FXWWorld& World, int32 Tile, TArray<FXWMapMenuItem>& OutItems);
	TMap<FName, FString> MapMenuDispatch;
	/** 「看这一格」的小卡（L9a-14 补，用户定 1 甲）：看哪一格、卡开在哪（视口里的比例）；没开为 INDEX_NONE */
	int32 LookTile = INDEX_NONE;
	FVector2f LookAt = FVector2f::ZeroVector;
	void CloseMapMenu();
	/** 点中了菜单的一项（菜单已收）：派人去再开一层、看这一格开小卡、别的照 RunMapMenuItem；At = 菜单开在哪（Slate 单位） */
	void PickMapMenuItem(FName Id, int32 Tile, FVector2f At);
	/** 菜单开着时这一下左键归菜单：点中能用的一项就执行；不管点没点中都收菜单、吃掉这一下 */
	bool HandleMapMenuClick();
	/** 执行菜单的一项（点中了或开发命令） */
	void RunMapMenuItem(FName Id, int32 Tile);
	/** 亲临的那一片（`IsPresentAt`）这一回合亮起 */
	void TickPresenceHighlight();

	// 交战（A-6b）
	TSharedPtr<SWidget> BattleQueueRoot;
	FString BattleQueueSignature;
	TSharedPtr<SWidget> BattleNoteRoot;

	// 顶栏（A-9a）
	TSharedPtr<SWidget> TopBarRoot;
	FXWTopBarData TopBarData;
	double TopBarAt = -1.0;
	void RefreshTopBar();
	/** 打开星位图（Tree = Num 不指定；A-9b） */
	void OpenStarChart(int32 Tree);

	// 通知栏（A-9c）
	/** 一件这几回合发生的大事（研究完成、尤里卡、有人诞生、构筑神迹建成），3 回合后自动消失 */
	struct FXWHappening
	{
		FString Key;
		FString Text;
		int32 Turn = 0;
		int32 Tile = INDEX_NONE;
		FPersonHandle Person;
		FCityHandle City;
		bool bStar = false;
	};
	TSharedPtr<SWidget> NotifyRoot;
	TArray<FXWNotifyEntry> NotifyEntries;
	TArray<TFunction<void()>> NotifyActions;
	TArray<FXWHappening> Happenings;
	/** 划掉的（键 → 划掉的回合）；那一条不再出现时清掉 */
	TMap<FString, int32> NotifyDismissed;
	TSet<FPersonHandle> NotifyKnownPeople;
	TSet<FName> NotifyKnownBoosts;
	TSet<FString> NotifySeenWonders;
	/** 哨石场报信（L9a-14）：上一次在本国哨石场几步内的敌人（新出现的才发一条） */
	TSet<FPersonHandle> NotifyWatchedEnemies;
	const class FXWWorld* LastNotifyWorld = nullptr;
	double NotifyAt = -1.0;
	void AddHappening(FXWHappening Happening);
	void TickNotifications();
	/** 通知栏条目 Key → 事件的「先不管」key（玩家介入 B-d） */
	TMap<FString, FString> NotifyPutOffKeys;
	/** 对一件挡回合的事件点「先不管」：下 PutOff 指令（B-d） */
	void PutOffEvent(const FString& PutOffKey);
	/** 顶栏的王的指令（第一版落地 L3a）：透支开关（bFlag = 开）、传颂王 */
	void IssueKingCommand(ECommandVerb Verb, bool bFlag);

	// 星位图（A-9b）
	TSharedPtr<SWidget> StarChartRoot;
	FXWStarChartData StarChartData;

	// 透镜（玩家介入 E-1）
	EXWLens Lens = EXWLens::None;
	FXWLensData LensData;
	double LensAt = -1.0;
	TArray<FName> LensRingIds;
	void RefreshLens(bool bForce);
	/** 把透镜画到地图高亮上（放置模式、选首都时不画，它们自己占着） */
	void ApplyLens();
	void ClearLensDrawing();
	bool bStarChartOpen = false;
	double StarChartAt = -1.0;
	void RefreshStarChart(bool bForce);
	void CloseStarChart();

	// 献祭与神谕面板（玩家介入 D-6b）
	TSharedPtr<SWidget> OracleRoot;
	FXWOraclePanelData OracleData;
	bool bOracleOpen = false;
	double OracleAt = -1.0;
	/** 玩家在面板上选的主持者、勾的奇珍（D-6c） */
	FXWOracleSelection OracleSel;
	void RefreshOraclePanel(bool bForce);
	void CloseOraclePanel();
	void OnOracleHost(const FString& Key, int32 HostIndex);
	void OnOracleLuxury(FName Id);
	void OnOracleIssue(int32 VictimIndex, int32 OptionIndex);
	void IssueOracleCommand(const struct FXWCommand& Command, const FString& What);
	// 领袖条与外交面板（玩家介入 E-4c）
	TSharedPtr<SWidget> LeaderBarRoot;
	FXWLeaderBarData LeaderBarData;
	TSharedPtr<SWidget> DiploRoot;
	FXWDiploPanelData DiploData;
	bool bDiploOpen = false;
	double DiploAt = -1.0;
	FCivilizationHandle DiploCiv;
	/** 纸娃娃头像的摄影棚（第一次要头像时放进场景） */
	UPROPERTY(Transient)
	TObjectPtr<class AXWPortraitStudio> PortraitStudio;
	const FSlateBrush* GetPortraitBrush(FPersonHandle Person);
	void RefreshLeaderBar();
	void RefreshDiploPanel(bool bForce);
	void CloseDiploPanel();
	void OnDiploAction(int32 Index);
	void IssueDiploCommand(const struct FXWCommand& Command, const FString& What);
	/** 对方的王说的话（按时机挑好，面板显示，E-4d） */
	FString DiploLine;
	// 晋升弹窗（玩家介入 E-6b）
	TSharedPtr<SWidget> PromoteRoot;
	FXWPromoteState PromoteState;
	FXWPromoteData PromoteData;
	bool bPromoteOpen = false;
	void ClosePromote();
	void RefreshPromote();
	void IssuePromote(const struct FXWCommand& Command);
	// 失败画面（玩家介入 E-9）
	TSharedPtr<SWidget> GameOverRoot;
	FXWGameOverData GameOverData;
	bool bGameOverOpen = false;
	/** 犹格文明的句柄：覆灭后文明就删了，失败画面要靠这里记着的筛编年史 */
	FCivilizationHandle KnownYogCiv;
	// 打造弹窗（玩家介入 E-7f）
	TSharedPtr<SWidget> CraftRoot;
	FXWCraftState CraftState;
	FXWCraftData CraftData;
	bool bCraftOpen = false;
	FString LastCraftResult;
	void CloseCraft();
	void RefreshCraft();
	// 闯关弹窗（玩家介入 E-6c2）
	TSharedPtr<SWidget> TrialRoot;
	FXWTrialState TrialState;
	FXWTrialData TrialData;
	bool bTrialOpen = false;
	/** 上一次闯关的结果（飘字那句，开发命令打出来看） */
	FString LastTrialResult;
	void CloseTrial();
	void RefreshTrial();
	/** 人物面板展开着的「换…」列表（E-6a）：1 装备 · 2 术式（0 没展开）、哪一槽 */
	int32 PersonChooserKind = 0;
	int32 PersonChooserSlot = INDEX_NONE;
	// 讨价还价卡（重做落地 1f-3）：本国这回合有人开条件就弹，答复后关
	TSharedPtr<SWidget> BargainRoot;
	FXWBargainCardData BargainData;
	bool bBargainOpen = false;
	void TickBargain();
	void AnswerBargain(bool bAccept);
	void CloseBargain();
	// 谈判桌（玩家介入 E-4d）
	TSharedPtr<SWidget> DealRoot;
	FXWDealTableState DealState;
	FXWDealTableData DealData;
	bool bDealOpen = false;
	double DealAt = -1.0;
	void ShowDealTable();
	void CloseDealTable();
	void RefreshDealTable(bool bForce);
	void OnDealAction(int32 Code, int32 Index);
	/** 初次认识、被宣战：自动打开外交面板（E-4d）；读档 / 重开时现有的当见过 */
	const FXWWorld* LeaderWorld = nullptr;
	TSet<FCivilizationHandle> KnownLeaderCivs;
	int32 SeenChronicle = 0;
	void CheckLeaderMoments(const FXWWorld& World, FCivilizationHandle Yog);
	// 政令面板（玩家介入 E-3b）
	TSharedPtr<SWidget> PolicyRoot;
	FXWPolicyPanelData PolicyData;
	bool bPolicyOpen = false;
	double PolicyAt = -1.0;
	FXWPolicySelection PolicySel;
	void RefreshPolicyPanel(bool bForce);
	void ClosePolicyPanel();
	void OnPolicyPage(int32 Page);
	void OnPolicyRegime(int32 Index);
	/** 选信条：选定不能换，每次都先确认（E-3c） */
	void OnPolicyMethod(int32 Layer, int32 Index);
	/** 政体页手动任命（5l）：点某个职位的「换人」、点候选的「任命」 */
	void OnPolicyOfficer(int32 Index);
	void OnPolicyCandidate(int32 Index);
	/** 奏章页（第一版落地 L3c）：第几本 · 0 准或阅 / 1 驳 / 2 留中 / 3 看心声 */
	void OnPolicyMemorial(int32 Index, int32 Action);
	void IssuePolicyCommand(const struct FXWCommand& Command, const FString& What);
	void OnStarPick(FName NodeId);
	/** 研究完成弹布告（犹格文明的「研究完成」事件，看过的不再弹） */
	TSet<FString> SeenResearchDone;
	const class FXWWorld* LastResearchWorld = nullptr;
	void TickResearchNotices();

	// 放置区域、构筑神迹（A-8b）
	bool bPlacing = false;
	FXWCityPanelEntry PlaceEntry;
	TSharedPtr<SWidget> PlacePromptRoot;
	TSharedPtr<SWidget> PlaceConfirmRoot;
	int32 PlaceConfirmTile = INDEX_NONE;
	void BeginPlacement(const FXWCityPanelEntry& Entry);
	void EndPlacement();
	void OnPlacementClick(int32 Tile);
	void IssuePlacement(int32 Tile);
	void ClosePlaceConfirm();
	/** 放在这一格会有什么后果（有改良会被拆、有人在耕会停产）；没有为空 */
	TArray<FString> PlacementWarnings(int32 Tile) const;
	/** 鼠标停的格：能放写相邻加成明细与后果，不能放（工作范围内）写原因 */
	void FillPlacementLines();

	// 城市面板（A-8a）
	TSharedPtr<SWidget> CityPanelRoot;
	FXWCityPanelData CityPanelData;
	double CityPanelAt = -1.0;
	/** 按世界重算城市面板（城主观察层，较重：选城、点了之后立刻算，平时每秒一次） */
	void RefreshCityPanel(bool bForce);
	void OnCityPanelEntry(int32 Index);
	/** 点「下一个事件」跳到城：打开哪一页（A-8e） */
	int32 CityTabRequest = -1;
	/** 城市面板库页展开着的那一件、是哪座城的（E-7c） */
	FItemHandle CityLibraryOpen;
	FCityHandle CityLibraryCity;
	int32 CityTabSerial = 0;
	/** 确认框点了「确定」做什么（杀光 / 迁徙，A-8e） */
	TFunction<void()> PendingConfirm;
	/** 确认框的正文（开发命令打出来看） */
	FString PendingConfirmText;
	/** 传教确认卡（E-6c1）：人物面板「传教：城名…」点了先弹这个，确认了才下指令 */
	void OpenPreachConfirm(const struct FXWPanelAction& Action);
	void OpenConfirm(const FText& Title, const FString& Message, const FText& OkText, TFunction<void()> OnOk);

	// 人物面板（A-7a）
	TSharedPtr<SWidget> PersonPanelRoot;
	TSharedPtr<SXWPersonPanel> PersonPanelWidget;
	FXWPersonPanelData PersonPanelData;
	double PersonPanelAt = -1.0;
	/** 按世界重算面板；bForce = 不管上次什么时候算的（选人、下令之后） */
	void RefreshPersonPanel(bool bForce);
	void OnPersonPanelAction(int32 Index);
	TSharedPtr<SWidget> BattleNote;
	TArray<FString> BattlePreviewLines;
	void RefreshBattleHighlights(const class FXWWorld& World, const struct FPerson& Me);
	void ShowBattleQueue(const TArray<FXWQueueEntry>& Entries);
	void UpdateBattlePreview();
	/** 把一张跟鼠标走的卡摆到鼠标右下方（贴边翻到另一侧）；鼠标不在窗口里返回 false */
	bool PlaceAtPointer(const TSharedPtr<SWidget>& Card, const FVector2f& CardSize);

	// 事件队列（A-5）
	FText GetTurnButtonText() const;
	void GoToEvent(const struct FPlayerEvent& Event);
	/** 按钮上的字每帧要用：事件列表隔一会儿才重算一次 */
	mutable TArray<struct FPlayerEvent> CachedEvents;
	mutable double CachedEventsAt = -1.0;

	// 亚当孕育第一人（A-4d）
	bool bAdamSpoke = false;
	bool bChildPickOpen = false;
	/** 选人卡是开局之后的孕育机会打开的（能「以后再说」，开局流程不收它；C-4） */
	bool bLaterChildPick = false;
	/** 看孕育机会有没有变多（变多了亚当说一句，C-4） */
	int32 LastAdamOffers = 0;
	const class FXWWorld* LastAdamWorld = nullptr;
	TSharedPtr<SWidget> ChildPickerRoot;
	TSharedPtr<class SXWAdamChildPicker> ChildPicker;
	void TickChildPick();
	void OpenChildPicker(bool bLater = false);
	void CloseChildPicker();
	void OnChildConfirmed(int32 Index, const FString& Name);
	/** 鼠标在地图上（不在界面面板上） */
	bool IsCursorOverMap() const;
	/** 屏幕上一点（桌面绝对坐标）在地图上，不在界面面板上 */
	bool IsScreenPointOverMap(const FVector2D& AbsolutePos) const;
	/** `SimulatePointer` 设的悬停：真鼠标动之前不被每帧的拾取盖掉（截图验证用） */
	bool bSimulatedPointer = false;
	FVector2D SimulatedFromMouse = FVector2D::ZeroVector;
	/** 模拟的鼠标在屏幕哪里（选首都的悬停卡片跟着它摆） */
	FVector2D SimulatedCardAnchor = FVector2D::ZeroVector;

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
