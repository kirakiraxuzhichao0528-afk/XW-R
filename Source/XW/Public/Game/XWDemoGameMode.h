// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/XWNoticeLog.h"
#include "Game/XWSessionSubsystem.h"
#include "LLM/XWModelTurn.h"
#include "LLM/XWModelDesk.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "XWDemoGameMode.generated.h"

class AXWMapRenderer;
struct FXWRenderSettings;

/**
 * ============================================================================
 * AXWDemoGameMode —— 正式 demo 的一局（MF.1 立，MF.5 拆成「开局设置 → 开局」两段）
 * ============================================================================
 *
 * 【⚠️ 观察者模式已删】2026-09-21（NB.3）删掉了 M8.9 的 `AXWGameModeBase` ——
 *   ⭐ 用户原话：「观察者模式可以直接删了，我们现在有的是正式开局」。
 *   ⭐⭐ 于是本类是**唯一**跑模拟的 GameMode。
 *
 * 【一局是什么】AI 自己跑、玩家看 —— 这一期没有玩家文明。
 *
 * 【⭐ 两种进场方式】
 *   1. 主菜单「新游戏」（会话里有 RequestSetup 标记）→ **开局设置**：
 *      只加载观感、摆好渲染器，不生成世界；PlayerController 挂向导。
 *      向导第三页「美术」调 RebuildPreview() 画 3D 预览；
 *      点「开始游戏」→ StartFromSetup(第一页生成好的地图) —— ⭐ 不再生成第二遍。
 *   2. 主菜单「继续游戏 / 读取存档」（会话里有读档请求，MF.8）→ 读档；读失败退回主菜单并带上原因。
 *   3. 编辑器里直接运行 L_XWGame（没有标记）→ 用会话里的开局配置**立即开局**，方便调试。
 *
 * 【⭐ 这一局的配置 RunningConfig】（MF.9，用户定 B）开局时从会话拷一份，读档时换成存档里的。
 *    存档、重画都用它；**读档不改会话里的开局配置** —— 开局向导永远显示上次开局用的那组。
 *
 * 【自动存档】MF.8：开局那一刻（第 1 回合，只限从开局设置开的局）存一次；之后每走一回合，
 *    回合数能被设置里的间隔整除就存 Auto_<回合>，只留最新 N 个（设置里的保留个数）。间隔 0 = 关闭。
 *
 * 【开局】⭐ **真开局**（`InitializeNewGame`：回合 0 地球上只有犹格和亚当，用户定）。
 * 【回合】⭐ 只有**手动单步**（用户定：不设自动推进）。
 * ============================================================================
 */
UCLASS()
class XW_API AXWDemoGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AXWDemoGameMode();
	virtual ~AXWDemoGameMode() override;

	virtual void BeginPlay() override;

	/** 正在「开局设置」（向导还开着，世界没建） */
	bool IsInSetup() const { return bInSetup; }

	/** 开局设置第三页：按给定地图与美术参数重建 3D 预览（⚠️ 同步，约 0.3 s） */
	void RebuildPreview(const FMapGenContext& Context, const FXWRenderSettings& Settings);

	/** 开局设置结束：用第一页生成好的地图真开局 */
	void StartFromSetup(TSharedPtr<FMapGenContext> Context);

	/**
	 * 走一回合并刷新画面。世界没建好时什么都不做。
	 * 开着大模型时（AI 第 g2 步）：回合开始停在规则之前，等大模型下完令再补跑规则、刷新画面；等的时候再调这里不理会，只提示「思考中」
	 */
	void StepTurn();

	/** 大模型这回合还没下完（规则还没补跑）：这时不让存档、不推进回合 */
	bool IsModelThinking() const;

	/** 等大模型时：发了几个请求、回来了几个（A-5 回合条显示「其他文明正在行动」） */
	bool GetModelProgress(int32& OutDone, int32& OutTotal) const { return ModelTurn.GetProgress(OutDone, OutTotal); }

	/** 连走 N 回合（`XW.Turn N`）：开着大模型时等每回合的回复回来再走下一回合（g5c） */
	void StepTurns(int32 Count);

	/** 大模型的调度（`XW.LLM.Mind` 看心理活动） */
	const FXWModelTurn& GetModelTurn() const { return ModelTurn; }

	int32 GetCurrentTurn() const;

	/** 上一次 StepTurn 的耗时（毫秒） */
	double GetLastTurnMs() const { return LastTurnMs; }

	bool IsWorldReady() const { return World.IsValid(); }

	/**
	 * ⭐⭐ 这一局是**真开局**还是**读档进来的**（NB.1）。
	 *
	 * ⚠️⚠️ 开局剧本（屏障那条）只能在真开局播 ——
	 *    ⭐ `EnterGame()` 读档进来**也会调**（本文件 `BeginPlay` 里读档那条分支），
	 *    ⚠️ 不分辨的话每次读档都会把它重弹一遍。
	 *
	 * ⭐ `StartWithContext()` 是真开局的**唯一漏斗**（向导与直接运行关卡都走它）。
	 */
	bool IsFreshStart() const { return bFreshStart; }

	/**
	 * 开局还差哪一步（玩家介入 A-4a）：真开局从「选首都」开始，建好首都是「亚当之子」，生下来就完了。
	 * 差着的时候不让结束回合、不让存档。不进存档：读档进来就是完了的
	 */
	enum class EYogStartStage : uint8 { None, Capital, Child };
	EYogStartStage GetYogStartStage() const { return YogStartStage; }
	bool IsYogStartPending() const { return YogStartStage != EYogStartStage::None; }

	/** 选首都：犹格文明诞生（`XWYogStart::Found`），弹布告「犹格文明诞生」，进入「亚当之子」 */
	EYogStartResult FoundYogCapital(int32 Tile, const FString& CityName);

	/** 亚当孕育第一人：生下第 Index 个候选（`XWYogStart::BirthChild`），开局完了 */
	EYogStartResult BirthAdamChild(int32 Index, const FString& Name, FPersonHandle* OutPerson = nullptr);

	// --- ⭐⭐ 布告日志（NB.2）------------------------------------------
	//
	//   ⚠️ 为什么在这里而不在 PlayerController：
	//   ⭐ 队列是**界面状态**（屏幕上排着几张卡），留在 PC；
	//   ⭐⭐ 日志是**这一局的状态**，与 `World` / `RunningConfig` 同级，
	//      ⚠️ 而且 `XWSaveFile::Save()` 根本看不见 PlayerController。

	void AddNoticeRecord(const FXWNoticeRecord& Record) { NoticeLog.Add(Record); }

	const TArray<FXWNoticeRecord>& GetNoticeLog() const { return NoticeLog; }

	/** ⭐⭐ `Once` 问的就是这一句 —— ⚠️ 日志跟着存档走，所以读档后仍然算数 */
	bool HasShownNotice(const FString& NoticeId) const;

	/** 剧情的表现层进度（玩家介入 A-3d）：新手指引开关、播过的「一局一次」剧情；跟着存档走 */
	bool IsTutorialOn() const { return StoryProgress.bTutorial; }
	void SetTutorialOn(bool bOn) { StoryProgress.bTutorial = bOn; }
	bool HasSeenStory(const FString& StoryId) const { return StoryProgress.Seen.Contains(StoryId); }
	void MarkStorySeen(const FString& StoryId) { StoryProgress.Seen.AddUnique(StoryId); }

	/**
	 * ⭐ 这一局的模拟世界（只读）。表现层（屏幕叠加层）要读地块产出。
	 * ⚠️ 名字不能叫 `GetWorld` —— 那个是 `AActor` 的，返回的是关卡 `UWorld`。
	 * ⚠️ 读档会**换掉整个世界对象**，所以调用方每次现取，别把指针存下来。
	 */
	const FXWWorld* GetSimWorld() const { return World.Get(); }

	/** 开发用控制台命令改世界用（2026-09-26，ER-6-7 · `XWDevCommands.cpp`）。改完调 `RefreshViewForDev` */
	FXWWorld* GetSimWorldForDev() { return World.Get(); }

	/** 战争迷雾（玩家介入 E-5）：开着时按犹格文明的认知盖雾、藏迷雾里的别人；选首都时（还没有犹格文明）自然不盖。`XW.Fog 开 / 关` 切 */
	bool IsFogOfWarOn() const { return bFogOfWar; }
	void SetFogOfWar(bool bOn) { bFogOfWar = bOn; RefreshView(); }
	/** 迷雾按谁的认知：开着且有犹格文明时是犹格文明，否则空（全图） */
	FCivilizationHandle GetFogViewer() const;
	void RefreshViewForDev() { RefreshView(); }

	/** ⭐ 地图渲染器。⚠️ 同样别存 —— 重开 / 读档可能换 Actor */
	AXWMapRenderer* GetMapRenderer() const { return Renderer; }

	/** MF.7：把当前这一局存到 Path。Name 是列表上显示的名字（空 = 按槽名显示）。开局设置里（还没有世界）返回 false */
	bool SaveGameTo(const FString& Path, const FString& Name = FString());

	/**
	 * 玩家下令（玩家介入 A-3f2 起）：来源记「玩家」，下令的人不填时用玩家操控的文明的王；走 `XWCommand::Issue`（检查、执行、进指令日志，重放时照样补上）。
	 * Civ = 哪个文明的王下（文明动词）
	 */
	struct FCommandResult IssuePlayerCommand(struct FXWCommand Command, FCivilizationHandle Civ);

	/** MF.9：手动存档。ExistingPath 为空 = 新建一份（文件名取保存时间），否则覆盖那一份 */
	bool SaveManual(const FString& ExistingPath, const FString& Name);

	/** 这一局的配置（见类注释） */
	const FXWNewGameConfig& GetRunningConfig() const { return RunningConfig; }

	/** 暂停菜单切换光照与天空：切观感，并记进这一局的配置（之后存档带上） */
	void SetRunningLook(EXWLook Look);

	/**
	 * MF.7：读档替换当前这一局 —— 世界换成存档里的，光照 / 美术参数换成存档里的，
	 * 用存档里的地图参数重新生成上下文画 3D 高度。失败时当前这一局保持不变。
	 */
	bool LoadGameFrom(const FString& Path);


	/** 回主菜单 */
	void ReturnToFrontEnd();

private:
	/** 各种进场方式共用：按给定配置挂观感、生成渲染器（不画地图） */
	void PrepareScene(const FXWNewGameConfig& Config);

	/** 真开局 + 画地图 + 标记 + 镜头对中 */
	void StartWithContext(TSharedPtr<FMapGenContext> Context);

	void FocusCameraOnMap();

	/**
	 * ⭐⭐ 表现层刷新的**唯一入口**：白膜四层 + 纸娃娃层。
	 *
	 * ⚠️⚠️ 三处（开局 / 每回合 / 读档）必须走同一个函数 ——
	 *    ⭐ 分开写的话，漏掉一处的症状是「这条路径进去人就不见了」，
	 *    ⚠️ 而它**不报错**，正是这个工程犯过很多次的那个形状。
	 *
	 * ⚠️ 纸娃娃摆不出来（素材缺失 / 撞上限）时白膜层会被**开回来**。
	 */
	void RefreshView();

	/**
	 * 回合数到了间隔就自动存档（MF.8）。
	 * @param bOpening 开局那一刻：不看间隔直接存（⚠️ 开局是第 1 回合，按间隔整除永远轮不到）；自动存档关闭时照样不存
	 */
	void TryAutosave(bool bOpening = false);

	/** 指令日志写文件（AI 第 a 步）：开局 / 读档时定路径，每回合把 `FXWWorld::CommandLog` 里新的几条追加进去（一行一条 JSON） */
	void BeginCommandLogFile(int32 Seed);
	void FlushCommandLog();

	/** 一回合的收尾：规则都跑完以后写指令日志、刷新画面、记耗时、自动存档 */
	void FinishTurn(double StartSeconds);

	/** 读档的公共部分 */
	bool LoadWorldFromBytes(const TArray<uint8>& Bytes, const FString& What);

	/** 这回合新记的编年史里，犹格文明看得见、该弹的，交给 PlayerController 弹（编年史重构 C2） */
	void NotifyChronicle();

	// ---- 重放（AI g7）----
	/** 这回合交给规则的那份写进回放日志（每回合一行，每局都写） */
	void WriteReplayLine(int32 Turn, const FRuleSkip& Skip);
	/** 重放模式下走一回合：不问大模型，答案从回放日志读，规则跑完再照原样下玩家 / 开发命令的令 */
	void StepReplayTurn();
	/** 把这一回合记下的玩家 / 开发命令的令再下一遍 */
	void IssueReplayCommands(int32 Turn);
	/** 走完了：比对重放时写的指令日志和原来的，报告一致与否，退出重放模式 */
	void FinishReplay();

public:
	/** 大模型调度（L8b-8 开发命令）：最近第 Back 次请求的提示与回答；作废这回合提前问的、按现在的局面重问 */
	FString DescribeModelTrace(int32 Back) const { return ModelDesk.DescribeTrace(Back); }
	int32 NumModelTraces() const { return ModelDesk.NumTraces(); }
	void ReaskModel();
	/** `XW.Replay <存档名>`：读档，照存档时那份指令日志和回放日志往下走到日志末尾，然后停下（用户 2026-10-06 定甲）。出错返回 false 并写原因 */
	bool StartReplay(const FString& SlotName, FString& OutError);
	bool IsReplaying() const { return bReplaying; }

private:

	TUniquePtr<FXWWorld> World;

	/** 这一回合的大模型调度（g2；g5c 起真问） */
	FXWModelTurn ModelTurn;
	/** 决策框架的大模型调度（第一版落地 L8b-2）：玩家这一回合开始时提前问，规则跑之前把答案放进 Skip */
	FXWModelDesk ModelDesk;

	/** `StepTurns` 还剩几回合要走 */
	int32 QueuedTurns = 0;

	/** 重放读档时不算回溯（第一版落地 L5f：一局进行中读档才是主角的回溯） */
	bool bReplayLoading = false;

	/** 没在等大模型时把排着的回合走掉 */
	void PumpTurns();

	/** 这一局的指令日志文件：`Saved/XW/CommandLogs/<开局时间>_<种子>.jsonl` */
	FString CommandLogPath;
	/** 内存日志里已经写进文件的条数 */
	int32 CommandLogFlushed = 0;
	FXWNewGameConfig RunningConfig;
	TSharedPtr<FMapGenContext> GenContext;

	UPROPERTY()
	TObjectPtr<AXWMapRenderer> Renderer;

	/** ⭐ 纸娃娃层（2026-09-21）。⚠️ 与渲染器同生同灭，由 `PrepareScene` 生成 */
	UPROPERTY()
	TObjectPtr<class AXWMapCharacterLayer> CharacterLayer;

	bool bInSetup = false;

	/** ⭐ 真开局 = true；⚠️ 读档换掉世界时置 false（NB.1） */
	bool bFreshStart = false;

	/** 开局还差哪一步（A-4a）：真开局置「选首都」，读档置「完了」 */
	EYogStartStage YogStartStage = EYogStartStage::None;

	/** ⭐ 本局弹过的布告（NB.2）—— ⚠️ 真开局清空，读档从摘要里换上 */
	TArray<FXWNoticeRecord> NoticeLog;

	/** 剧情的表现层进度（A-3d）：真开局重置，读档从摘要里换上 */
	FXWStoryProgress StoryProgress;
	bool bCameraFocused = false;
	double LastTurnMs = 0.0;

	/** 编年史已经看过（弹过或不用弹）的条数：换世界、读档时对齐到当时的条数，免得把旧事重弹一遍（C2） */
	int32 ChronicleNotified = 0;

	/** 这份指令日志文件开头对应 `World->CommandLog` 的第几条（存档时算「写到第几行」用，g7） */
	int32 CommandLogFileStart = 0;
	/** 重放（g7）：在不在重放、每回合的答案（回放日志原文）、每回合要再下的玩家 / 开发命令（指令 JSON）、原来那份日志（去掉序号）、走到哪一回合停、重放开始时 `World->CommandLog` 的条数 */
	bool bReplaying = false;
	TMap<int32, FString> ReplaySkips;
	TMap<int32, TArray<FString>> ReplayCommands;
	TArray<FString> ReplayExpected;
	int32 ReplayEndTurn = 0;
	int32 ReplayLogStart = 0;

	/** 战争迷雾开关（E-5，默认开，不进存档） */
	bool bFogOfWar = true;
};
