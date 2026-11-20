// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Entity/EntityHandles.h"
#include "UI/XWNoticeText.h"
#include "Story/StoryTable.h"
#include "World/PlayerEvents.h"
#include "UI/SXWMapLabelLayer.h"
#include "World/Commands.h"
#include "UI/XWLens.h"
#include "XWDemoPlayerController.generated.h"

class SXWTileYieldLayer;
class SXWTileResourceLayer;
class SXWTileHighlightLayer;
class SXWVoiceBubbles;
class FXWC3Wizard;
struct FXWMapHighlights;
class SWidget;
class AXWDemoGameMode;

/**
 * demo 关卡的 PlayerController：挂地图上的几层、收快捷键。面板、常驻层、布告卡、剧情页、暂停菜单、开局向导、结局都是 C3 的页（`UI/C3/`）。
 *
 * 【两个状态】由 AXWDemoGameMode 在决定进场方式后通知（⚠️ 不在自己 BeginPlay 里猜，
 *  PlayerController 与 GameMode 谁先 BeginPlay 没有保证）：
 *
 *   EnterSetup()  开局设置（MF.5）：挂开局向导（C3 第 24 步）；Esc = 回主菜单；→ 不推进回合
 *   EnterGame()   一局进行中（MF.1）：搭地图上的几层；Esc 打开暂停菜单（C3 第 23 步）；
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
	/** 外壳的宿主（读档、存档、回主菜单、退出……）：暂停菜单、结局页都要（巡检：结局页的读档、返回主菜单原来灰着） */
	void RegisterShellHost();
	void ClosePauseMenu();
	bool IsPauseMenuOpen() const { return bPauseMenuOpen; }

	/** 屏幕上方中间显示一行提示，几秒后消失；bError 用朱砂色 */
	void ShowToast(const FText& Text, bool bError = false);

	// --- ⭐⭐ 事件布告（NB.1）------------------------------------------
	//
	//   ⚠️ 与 `ShowToast` 的分工：**toast 管系统提示**（存档成功失败），
	//      ⭐⭐ **布告管世界事件** —— C3 布告卡（第 21 步），要点确认。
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

	/** 点了地图上的一格（左键）；参数 = 格。选首都、选人、C3 常驻层（第 11 步权能选目标）从这里接 */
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

	// --- 选首都（玩家介入 A-4c；说明、候选卡、键位是 C3 第 24 步 XWC3Capital）--------------

	/** 正在选首都（开场播完、开局还差「选首都」时自动进入；建好首都退出） */
	bool IsPickingCapital() const { return bCapitalPicking; }

	/** 「下一个推荐」：镜头轮流对到推荐城址 */
	void FocusNextCapitalSite();

	/** 镜头移到一格（C3 年报一行左键，第 8 步） */
	void FocusTileForUI(int32 Tile) { FocusCameraOnTile(Tile); }

	/** 地图高亮（C3 第 11 步：权能选目标、万门归一的圈画在这里） */
	TSharedPtr<FXWMapHighlights> GetMapHighlightsPtr() const { return MapHighlights; }

	/** C3 第 9 步常驻层开着时调（原来藏旧顶栏；旧顶栏第 26 步已删，只留这个开关给常驻层） */
	void SetLegacyTopBarHidden(bool bHide) { bLegacyTopBarHidden = bHide; }
	bool IsLegacyTopBarHidden() const { return bLegacyTopBarHidden; }

	/** 当作在选首都时点了这一格（开发命令验证用；同左键：是候选就出 C3 候选卡） */
	void ClickCapitalTile(int32 Tile) { OnCapitalTileClicked(Tile); }

	/** 当作在上一次出卡的那处候选点了「在此建都」（开发命令验证用）；Name 空 = 用建议的名字 */
	void ConfirmCapitalForDev(const FString& Name);

	// --- 剧情（玩家介入 A-3c）---------------------------------------------

	/**
	 * 播一段剧情：布告走 `ShowNotice`；开场页、对话排进剧情队列（一次一段，挡操作）；顾问排进顾问队列。都画成 C3 剧情页（第 21 步）。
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

	/** 回车：等大模型时不动；开局还有挡的事件就跳到第一件；C3 常驻层开着走「结束这一年」；不然结束回合 */
	void PressTurnButton();
	/** 快捷键（E-8b）：T 星位图 · P / R 教廷 · K 外交（C3 的页）· C 首都 · N 下一个没命令的人。返回做了什么（不成写原因），开发命令 `XW.Dev.Key` 也走这里 */
	FString HandleHotkey(FName Key, bool& bOutOk);
	/** 结局开着或在选首都：快捷键不触发 */
	bool IsHotkeyBlocked() const;

	// --- 选人与移动（玩家介入 A-6a）-------------------------------------------

	/** 选中一个人（空句柄 = 取消）：金色选中描边、这回合走得到的格（青蓝） */
	void SelectPerson(FPersonHandle Person);
	FPersonHandle GetSelectedPerson() const { return SelectedPerson; }

	/** 让选中的人走到这一格（同右键单击）：格上是敌人或敌城就「攻击」（A-6b），这回合走得到下「移动」，到不了下「前往」 */
	struct FCommandResult OrderSelectedTo(int32 Tile);

	/** 空格：选中的人交战里空过（A-6b），平时待命（A-7c） */
	struct FCommandResult PassSelected();

	/** 透镜（玩家介入 E-1）：切到哪一种（关 = None）；C3 透镜盒（第 26 步）、开发命令 `XW.Lens` 也用 */
	void SetLens(EXWLens InLens);
	/** 开发用：格子上的产出、资源图标两层一起切显隐（玩家没有入口，2026-11-07 用户定）；返回切完是否显示 */
	bool ToggleTileIcons();
	EXWLens GetLens() const { return Lens; }
	/** 透镜现在画了什么（开发命令打印） */
	FString DescribeLensForDev();

	/** 结局（E-9；C3 第 25 步 XWC3Ending）：GameMode 结算出覆灭时调。bAwakening 留着给调用方，结局页不再分画面 */
	void OpenGameOver(bool bAwakening);

	/** 选中一座城（A-6c：市中心金色描边、领土细轮廓、横幅描金边）；空句柄 = 取消。开城市面板走 C3 的右键菜单与城名链接（第 13 步） */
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

	/** ⭐ 布告 / 剧情关掉之后恢复镜头与回合输入 */
	void RestoreInputAfterNotice();

	/** L 键：开编年史（C3 第 16 步；原布告日志页随网页层删了） */
	void ToggleNoticeLog();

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
	/** 已经排进队列、还没提交的世界剧情 */
	TSet<FString> QueuedWorldStories;
	bool bStoryOpen = false;
	/** 局内界面搭好了没 */
	bool bGameHudBuilt = false;
	bool bLegacyTopBarHidden = false;

	/** 地图心声气泡（L9a-2）：心声打开那一下、开着时每回合开始飘一阵 */
	TSharedPtr<SXWVoiceBubbles> VoiceBubbles;
	TSharedPtr<SWidget> VoiceRoot;
	bool bVoiceWasOn = false;
	int32 VoiceBurstTurn = -1;
	/** 开局向导（C3 第 24 步，`XWDemoPlayerControllerShell.cpp`）：开局设置时建，进局时拆 */
	void StartSetupWizard();
	TSharedPtr<FXWC3Wizard> Wizard;
	/** 神迹的低语（R-8）：点了带低语的格，字浮在模型头顶，淡入、停一会、淡出（同 Scripts/three/showcase.html 的 #whisper） */
	TSharedPtr<SWidget> WhisperRoot;
	FText WhisperText;
	FVector WhisperAt = FVector::ZeroVector;
	double WhisperStart = -100.0;
	/** 建 HUD 时文字表的修订号：变了（切语言、重读表）就重建（日语版 T-3） */
	uint32 BuiltTextRevision = 0;
	/** EnterGame 里纯建界面的那部分：地图层、低语、提示条、心声气泡 */
	void BuildGameHud();
	void RemoveGameHud();
	/** 拆掉地图上的几层再建；暂停菜单开着就重新打开 */
	void RebuildForLanguage();
	TSharedPtr<SWidget> ToastRoot;

	/** ⭐ 地块产出图标层（开发命令 XW.TileIcons 切显隐）。⚠️ 两个指针指的是同一个控件 */
	TSharedPtr<SWidget> YieldLayerRoot;
	TSharedPtr<SXWTileYieldLayer> YieldLayer;

	/** 地块资源标记（2026-09-26，资源显示）。与产出层一起切 */
	TSharedPtr<SWidget> ResourceLayerRoot;
	TSharedPtr<SXWTileResourceLayer> ResourceLayer;

	/** 地图高亮层（A-4b）与它照着画的数据 */
	TSharedPtr<SWidget> HighlightLayerRoot;
	TSharedPtr<FXWMapHighlights> MapHighlights;

	/** 每帧：鼠标下是哪一格（悬停）、左键点格（选中并广播） */
	void UpdateMapPointer();

	// 选首都（A-4c；C3 第 24 步）
	/** 一格能不能建都、是什么样（候选卡、不能建的提示用） */
	struct FCapitalTileInfo
	{
		int32 Tile = INDEX_NONE;
		/** 「平原 · 丘陵 · 森林」这样的一行 */
		FString Terrain;
		/** 产出（看不见的资源不算） */
		FString Yields;
		/** 看得见的资源；没有为空 */
		FString Resource;
		/** 临淡水 / 临海 */
		FString Water;
		float Score = 0.0f;
		/** 推荐城址的名次（1 起；不是推荐为 0） */
		int32 Rank = 0;
		/** 不能建的原因；能建为空 */
		FString WhyNot;
	};
	bool bCapitalPicking = false;
	TArray<int32> CapitalSites;
	int32 CapitalSiteCursor = 0;
	/** 上一次左键出了候选卡的那一格（开发命令「建城」用） */
	int32 CapitalPickedTile = INDEX_NONE;
	FDelegateHandle CapitalClickHandle;
	void TickCapitalPick();
	void BeginCapitalPick();
	void EndCapitalPick();
	void OnCapitalTileClicked(int32 Tile);
	void FocusCameraOnTile(int32 Tile);
	FCapitalTileInfo DescribeTileForCapital(int32 Tile) const;

	// 选人与移动（A-6a）
	FPersonHandle SelectedPerson;
	int32 PathPreviewTile = INDEX_NONE;
	int32 PrevHoverTile = INDEX_NONE;
	int32 RightPressTile = INDEX_NONE;
	float RightDrag = 0.0f;
	double SelectionRefreshedAt = 0.0;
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

	/** 亲临那一片现在亮着的中心格（跟世界里的不一样就重设高亮；L9a-14） */
	int32 PresenceLitTile = INDEX_NONE;
	/** 亲临的那一片（`IsPresentAt`）这一回合亮起 */
	void TickPresenceHighlight();

	/** 王的指令（第一版落地 L3a）：现在只有 V 键的心声开关；bFlag = 开 */
	void IssueKingCommand(ECommandVerb Verb, bool bFlag);

	// 透镜（玩家介入 E-1）
	EXWLens Lens = EXWLens::None;
	FXWLensData LensData;
	double LensAt = -1.0;
	uint32 LensStamp = 0;
	TArray<FName> LensRingIds;
	void RefreshLens(bool bForce);
	/** 把透镜画到地图高亮上（选首都时不画，它自己占着） */
	void ApplyLens();
	void ClearLensDrawing();

	/** 研究完成弹布告（犹格文明的「研究完成」事件，看过的不再弹） */
	TSet<FString> SeenResearchDone;
	const class FXWWorld* LastResearchWorld = nullptr;
	void TickResearchNotices();

	/**
	 * 世界戳（2026-11-02 用户定：只在世界变了时重算）：回合、指令条数、大模型在不在答、选中的人与城、开着的透镜拼成一个数。透镜的 RefreshLens(false) 戳没变就不重算
	 */
	uint32 GetPanelStamp() const;
	/** 攻击范围、交战区域（A-6b） */
	void RefreshBattleHighlights(const class FXWWorld& World, const struct FPerson& Me);

	// 结局（E-9；C3 第 25 步）
	bool bGameOverOpen = false;

	// 事件队列（A-5）
	void GoToEvent(const struct FPlayerEvent& Event);
	/** 事件列表（快捷键 N、回车用） */
	mutable TArray<struct FPlayerEvent> CachedEvents;
	mutable double CachedEventsAt = -1.0;

	/** 鼠标在地图上（不在界面面板上） */
	bool IsCursorOverMap() const;
	/** 屏幕上一点（桌面绝对坐标）在地图上，不在界面面板上 */
	bool IsScreenPointOverMap(const FVector2D& AbsolutePos) const;
	/** `SimulatePointer` 设的悬停：真鼠标动之前不被每帧的拾取盖掉（截图验证用） */
	bool bSimulatedPointer = false;
	FVector2D SimulatedFromMouse = FVector2D::ZeroVector;

	/** ⭐ 当前视角。⚠️ 未设 = 自由视角，⭐ 开局默认就是它 */
	FCivilizationHandle ViewpointCiv;

	FText ToastText;
	bool bToastError = false;
	double ToastUntil = 0.0;

	// --- ⭐ 布告队列（NB.1）---------------------------------------------
	//
	// ⭐ 第一版就放在这里，跟 `ToastText` 同一层；画面是 C3 布告卡（第 21 步）。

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

	bool bNoticeOpen = false;

	bool bInSetup = false;
	bool bPauseMenuOpen = false;
};
