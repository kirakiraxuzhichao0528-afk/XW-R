// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/XWDemoGameMode.h"
#include "World/ProtagonistAbilities.h"
#include "World/ModelPrompt.h"
#include "World/Replay.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/YogStart.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Core/XWData.h"
#include "CharacterMaker2D/XWAuthoredCharacterIO.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"

#include "Game/XWDemoPlayerController.h"
#include "Game/XWGameUserSettings.h"
#include "Game/XWSaveFile.h"
#include "Game/XWSessionSubsystem.h"
#include "LLM/XWLLMClient.h"
#include "Look/XWLookSubsystem.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/WorldMapBuilder.h"
#include "Render/XWMapCameraPawn.h"
#include "Render/XWMapCharacterLayer.h"
#include "Render/XWMapRenderer.h"
#include "Render/XWRenderParamTable.h"
#include "Core/XWText.h"

AXWDemoGameMode::AXWDemoGameMode()
{
	DefaultPawnClass = AXWMapCameraPawn::StaticClass();
	PlayerControllerClass = AXWDemoPlayerController::StaticClass();
}

// ⚠️ 析构写在 .cpp：TUniquePtr<FXWWorld> 需要完整类型
AXWDemoGameMode::~AXWDemoGameMode() = default;

void AXWDemoGameMode::BeginPlay()
{
	Super::BeginPlay();

	UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;

	// ⭐ MF.8：从主菜单读档进来
	FString LoadPath;
	if (Session && Session->ConsumeLoadRequest(LoadPath))
	{
		// 先读摘要，按存档里的观感搭场景 —— 免得先挂一套观感再换一套。⭐ 不改会话里的开局配置（用户定 B）
		FXWSaveSummary Summary;
		FXWNewGameConfig SceneConfig = Session->GetNewGameConfig();
		if (XWSaveFile::ReadSummary(LoadPath, Summary) && Summary.IsLoadable())
		{
			const bool bKayKit = SceneConfig.bUseKayKitMeshes;
			SceneConfig = Summary.Config;
			SceneConfig.bUseKayKitMeshes = bKayKit;
		}

		PrepareScene(SceneConfig);

		if (LoadGameFrom(LoadPath))
		{
			if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
			{
				PC->EnterGame();
			}
			return;
		}

		// 读失败：退回主菜单，带上原因（摘要判定不兼容就用那个原因，否则按损坏算）
		const FText Reason = XWSaveFile::GetCompatText(
			Summary.Compat != EXWSaveCompat::Ok ? Summary.Compat : EXWSaveCompat::Corrupt);
		Session->SetFrontEndNotice(FText::FormatNamed(XWText::Get(TEXT("Demo.LoadFailed")), TEXT("Reason"), Reason));
		ReturnToFrontEnd();
		return;
	}

	PrepareScene(Session ? Session->GetNewGameConfig() : FXWNewGameConfig());

	if (Session && Session->ConsumeSetupRequest())
	{
		// ⭐ 从主菜单来：先进开局设置，等向导点「开始游戏」
		bInSetup = true;
		UE_LOG(LogTemp, Log, TEXT("[XWDemo] Entering new-game setup"));
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->EnterSetup();
		}
		return;
	}

	// 编辑器里直接运行本关卡：按会话配置立即开局
	// ⭐ ER-6-10D D-0：这条路没经过主菜单，在这里统一检查数据表；有错带着错误列表退回主菜单
	{
		TArray<FString> DataErrors;
		if (XWData::CheckAll(DataErrors) > 0)
		{
			if (Session) { Session->SetFrontEndDataErrors(DataErrors); }
			ReturnToFrontEnd();
			return;
		}
	}
	const FXWNewGameConfig Config = Session ? Session->GetNewGameConfig() : FXWNewGameConfig();

	const double T0 = FPlatformTime::Seconds();
	TSharedPtr<FMapGenContext> Context = MakeShared<FMapGenContext>();
	const FMapGenerator Generator;
	Generator.Generate(Config.MapGen, *Context);
	UE_LOG(LogTemp, Log, TEXT("[XWDemo] Direct start: map generated in %.0f ms"), (FPlatformTime::Seconds() - T0) * 1000.0);

	StartWithContext(Context);

	if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		PC->EnterGame();
	}
}

void AXWDemoGameMode::PrepareScene(const FXWNewGameConfig& Config)
{
	// 观感关卡先挂上：流式加载是异步的，越早开始越好
	if (UXWLookSubsystem* Looks = GetWorld()->GetSubsystem<UXWLookSubsystem>())
	{
		Looks->SetLook(Config.Look);
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Name = TEXT("XWMapRenderer");
	SpawnParams.bDeferConstruction = true;
	Renderer = GetWorld()->SpawnActor<AXWMapRenderer>(AXWMapRenderer::StaticClass(), FTransform::Identity, SpawnParams);
	if (Renderer)
	{
		Renderer->bUseKayKitMeshes = Config.bUseKayKitMeshes;
		Renderer->bSkipBeginPlayRegenerate = true;
		Renderer->FinishSpawning(FTransform::Identity);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[XWDemo] Renderer failed to spawn; the map cannot be drawn"));
	}

	// ⭐ 纸娃娃层（2026-09-21）：把地图上的人摆成真正的 2D 角色。
	// ⚠️ 生不出来不致命 —— 人仍然有白膜锥子，只是没有脸。
	{
		FActorSpawnParameters LayerParams;
		LayerParams.Name = TEXT("XWMapCharacterLayer");
		CharacterLayer = GetWorld()->SpawnActor<AXWMapCharacterLayer>(
			AXWMapCharacterLayer::StaticClass(), FTransform::Identity, LayerParams);
		if (!CharacterLayer)
		{
			UE_LOG(LogTemp, Warning, TEXT("[XWDemo] Paper-doll layer failed to spawn; people fall back to placeholder cones"));
		}
	}
}

void AXWDemoGameMode::RefreshView()
{
	if (!Renderer || !World.IsValid())
	{
		return;
	}

	// ⭐⭐ 顺序要紧：先摆纸娃娃、再刷白膜 ——
	//    ⚠️ 白膜那一层要读 `bDrawPersonMarkers`，而那个开关由纸娃娃层的结果定。
	const FCivilizationHandle FogViewer = GetFogViewer();   // 战争迷雾（E-5）
	if (CharacterLayer) { CharacterLayer->FogViewer = FogViewer; }
	Renderer->FogViewer = FogViewer;
	const bool bCharactersShown =
		CharacterLayer && CharacterLayer->RefreshFromWorld(*World, *Renderer);

	Renderer->bDrawPersonMarkers = !bCharactersShown;
	Renderer->RefreshMarkers(*World);
	Renderer->RefreshFog(*World, FogViewer);
}

FCivilizationHandle AXWDemoGameMode::GetFogViewer() const
{
	return bFogOfWar && World.IsValid() ? XWYogStart::FindYogCivilization(*World) : FCivilizationHandle();
}

void AXWDemoGameMode::RebuildPreview(const FMapGenContext& Context, const FXWRenderSettings& Settings)
{
	if (!Renderer)
	{
		return;
	}

	const double T0 = FPlatformTime::Seconds();

	FWorldGenResult Result;
	XWWorldMapBuilder::Build(Context, Result);

	Settings.ApplyTo(*Renderer);
	Renderer->BuildFromWorld(Result, &Context);

	FocusCameraOnMap();

	UE_LOG(LogTemp, Log, TEXT("[XWDemo] Rebuilt 3D preview in %.0f ms"), (FPlatformTime::Seconds() - T0) * 1000.0);
}

void AXWDemoGameMode::StartFromSetup(TSharedPtr<FMapGenContext> Context)
{
	if (!bInSetup || !Context.IsValid())
	{
		return;
	}
	bInSetup = false;

	// ⭐ MF.6：只在「开始游戏」时存上次的开局设置（用户定：没开局就返回的改动不留）
	if (UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr)
	{
		Session->SaveLastConfig();
	}
	StartWithContext(Context);

	// ⭐ MF.8：开局那一刻先自动存一次（用户定），刚开局就退出也能继续
	TryAutosave(true);
}

void AXWDemoGameMode::StartWithContext(TSharedPtr<FMapGenContext> Context)
{
	// ⭐ 这一局的配置从会话拷一份，之后与会话脱钩
	const UXWSessionSubsystem* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UXWSessionSubsystem>() : nullptr;
	RunningConfig = Session ? Session->GetNewGameConfig() : FXWNewGameConfig();

	GenContext = Context;

	// ⭐ 真开局走这条路 —— ⚠️ 开局剧本只在这里置位（NB.1）
	bFreshStart = true;
	YogStartStage = EYogStartStage::Capital;   // 开局先选首都、再让亚当孕育第一人（A-4a）

	// ⚠️ 新的一局，日志从头开始（NB.2）
	NoticeLog.Reset();
	StoryProgress = FXWStoryProgress();   // 剧情进度也从头（A-3d）

	const double T0 = FPlatformTime::Seconds();

	ModelTurn.Cancel();   // 换世界：路上的大模型回复作废（g5c）
	QueuedTurns = 0;
	World = MakeUnique<FXWWorld>();
	ChronicleNotified = 0;

	// ⚠️⚠️ 换世界先把纸娃娃全收回 —— ⭐ 句柄是「槽位 + 代次」，
	//    新世界会把槽位从头再用一遍，⚠️ 于是旧表里的句柄可能**对上另一个人**，
	//    表现为「读档后有人顶着别人的脸」。⭐ 而这不报错。
	if (CharacterLayer)
	{
		CharacterLayer->ReleaseAll();
	}

	// --- ⭐⭐ 出生池：把工坊里做好的那批人灌进去（S5）---
	//
	//   ⚠️⚠️ 必须在 `InitializeNewGame` **之前** ——
	//      ⭐ `SetBirthPool` 顺手把「亚当」从名单里挑出来，
	//      而开局造亚当就在 `InitializeNewGame` 里。
	//      ⚠️ 顺序反了的话：亚当会随机滚，而工坊里那条会被当成孩子生出来
	//      —— ⭐⭐ **两个亚当**，而且不报错。
	//
	//   ⏳ 没有 `Characters.json` 时不灌 ——
	//      ⭐ `TickHumanEmergence` 会退回随机生成，并在日志里出声。
	{
		TArray<FAuthoredCharacter> Pool = XWAuthoredCharacterIO::LoadAll();
		if (Pool.Num() > 0)
		{
			World->SetBirthPool(MoveTemp(Pool));
		}
	}

	World->InitializeNewGame(*GenContext);   // ⭐ 真开局（用户定）
	World->StartGame();

	const double T1 = FPlatformTime::Seconds();

	if (Renderer)
	{
		// ⚠️ 即使开局设置里预览过也重画一次：第三页最后一次改动可能还没来得及重建
		RunningConfig.Render.ApplyTo(*Renderer);
		Renderer->BuildFromWorld(World->GetGenResult(), GenContext.Get());
	}

	// ⭐ 白膜 + 纸娃娃一起刷（⚠️ 建图之后才刷：顶面高度要等 `BuildFromWorld` 填缓存）
	RefreshView();

	const double T2 = FPlatformTime::Seconds();

	FocusCameraOnMap();

	BeginCommandLogFile(GenContext->GetParams().Seed);

	UE_LOG(LogTemp, Log,
		TEXT("[XWDemo] New game: %dx%d seed %d | world start %.0f ms | render %.0f ms"),
		GenContext->GetParams().HexWidth, GenContext->GetParams().HexHeight, GenContext->GetParams().Seed,
		(T1 - T0) * 1000.0, (T2 - T1) * 1000.0);
}

void AXWDemoGameMode::BeginCommandLogFile(int32 Seed)
{
	CommandLogPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("CommandLogs"),
		FString::Printf(TEXT("%s_%d.jsonl"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), Seed));
	CommandLogFlushed = World.IsValid() ? World->CommandLog.Num() : 0;
	CommandLogFileStart = CommandLogFlushed;
	ModelTurn.SetLogPath(FPaths::ChangeExtension(CommandLogPath, TEXT("llm.jsonl")));   // 大模型调用日志放在指令日志旁边（g5c）
}

void AXWDemoGameMode::FlushCommandLog()
{
	if (!World.IsValid() || CommandLogPath.IsEmpty() || CommandLogFlushed >= World->CommandLog.Num())
	{
		return;
	}
	FString Lines;
	for (int32 I = CommandLogFlushed; I < World->CommandLog.Num(); ++I)
	{
		Lines += XWCommand::LogEntryToJson(World->CommandLog[I]);
		Lines += TEXT("\n");
	}
	if (FFileHelper::SaveStringToFile(Lines, *CommandLogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		&IFileManager::Get(), FILEWRITE_Append))
	{
		CommandLogFlushed = World->CommandLog.Num();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[XWDemo] Cannot write command log %s"), *CommandLogPath);
	}
}

void AXWDemoGameMode::FocusCameraOnMap()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXWMapCameraPawn* Pawn = PC ? Cast<AXWMapCameraPawn>(PC->GetPawn()) : nullptr;
	if (!Pawn)
	{
		return;
	}

	Pawn->UpdateMapBounds();
	// 只在第一次对中：之后玩家可能已经把镜头挪到想看的地方了
	if (!bCameraFocused)
	{
		Pawn->FocusOnMapCenter();
		bCameraFocused = true;
	}
}

bool AXWDemoGameMode::IsModelThinking() const
{
	return ModelTurn.IsRunning() || (World.IsValid() && World->bRuleAIPending);
}

void AXWDemoGameMode::StepTurn()
{
	if (!World.IsValid())
	{
		return;
	}
	if (World->bGameOver)   // 玩家操控的犹格文明覆灭（A-2）：不再结束回合，再弹一次失败画面（E-9）
	{
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->OpenGameOver(/*bAwakening*/ false);   // 失败画面（E-9）；苏醒随 F-1 接
		}
		return;
	}
	if (IsYogStartPending())   // 开局还没选首都 / 亚当之子还没生（A-4a）：先做完
	{
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->ShowToast(YogStartStage == EYogStartStage::Capital ? XWText::Get(TEXT("Demo.YogStartCapital")) : XWText::Get(TEXT("Demo.YogStartChild")), true);
		}
		QueuedTurns = 0;
		return;
	}
	if (IsModelThinking())
	{
		UE_LOG(LogTemp, Display, TEXT("[XWDemo] Model is thinking, turn %d not finished yet"), World->GetCurrentTurn());
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->ShowToast(XWText::Get(TEXT("Demo.ModelThinking")));
		}
		return;
	}

	const double T0 = FPlatformTime::Seconds();
	// 开着大模型：回合开始先停在规则之前（g2）；关着照旧一口气跑完
	if (bReplaying) { StepReplayTurn(); return; }   // 重放（g7）：不问大模型，答案从回放日志读

	World->bHoldRuleAI = XWLLM::IsEnabled();
	World->AdvanceTurn();
	if (!World->bRuleAIPending)
	{
		WriteReplayLine(World->GetCurrentTurn(), FRuleSkip());   // 规则当场跑完：这回合没有大模型的答案（g7 回放日志照样一行）
		FinishTurn(T0);
		return;
	}
	TWeakObjectPtr<AXWDemoGameMode> WeakThis(this);
	const FXWWorld* WorldAtStart = World.Get();
	ModelTurn.Begin(*World, /*bAsk*/ true, [WeakThis, WorldAtStart, T0](const FRuleSkip& Skip)
	{
		AXWDemoGameMode* Mode = WeakThis.Get();
		if (!Mode || Mode->World.Get() != WorldAtStart) { return; }   // 等的时候关卡没了或世界被换掉（读档、重开）
		Mode->WriteReplayLine(Mode->World->GetCurrentTurn(), Skip);   // g7：这回合交给规则的那份进回放日志
		Mode->World->RunHeldRules(Skip);
		Mode->FinishTurn(T0);
		Mode->PumpTurns();
	});
	if (ModelTurn.IsRunning())   // 真在等：只在开始时提示一次（用户 2026-10-06 定乙）
	{
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->ShowToast(XWText::Get(TEXT("Demo.ModelThinkingStart")));
		}
	}
}

void AXWDemoGameMode::StepTurns(int32 Count)
{
	QueuedTurns += FMath::Max(0, Count);
	PumpTurns();
}

EYogStartResult AXWDemoGameMode::FoundYogCapital(int32 Tile, const FString& CityName)
{
	if (!World.IsValid()) { return EYogStartResult::NoCivilization; }
	if (YogStartStage != EYogStartStage::Capital) { return EYogStartResult::AlreadyFounded; }
	const EYogStartResult Result = XWYogStart::Found(*World, Tile, CityName);
	if (Result != EYogStartResult::Ok) { return Result; }
	YogStartStage = EYogStartStage::Child;
	RefreshView();
	// 镜头对到首都（之后亚当之子也站在这一带）
	APlayerController* FirstPC = GetWorld()->GetFirstPlayerController();
	if (AXWMapCameraPawn* Pawn = FirstPC ? Cast<AXWMapCameraPawn>(FirstPC->GetPawn()) : nullptr; Pawn && Renderer)
	{
		Pawn->SetFocusLocation(Renderer->GetTileWorldLocation(Tile, World->GetGrid().GetWidth(), World->GetGrid().GetHeight()));
	}
	if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		FXWNoticeArgs Args;
		Args.Subject = CityName.TrimStartAndEnd();
		PC->ShowNotice(TEXT("Notice.YogBorn"), Args);
	}
	return Result;
}

EYogStartResult AXWDemoGameMode::BirthAdamChild(int32 Index, const FString& Name, FPersonHandle* OutPerson)
{
	if (!World.IsValid()) { return EYogStartResult::NoCivilization; }
	if (YogStartStage == EYogStartStage::Capital) { return EYogStartResult::NoCivilization; }
	const bool bOpening = YogStartStage == EYogStartStage::Child;
	const EYogStartResult Result = XWYogStart::BirthChild(*World, Index, Name, OutPerson);
	if (Result != EYogStartResult::Ok) { return Result; }
	YogStartStage = EYogStartStage::None;
	RefreshView();
	if (bOpening) { TakeTurnSnapshot(); }   // 开局定下来了：第一回合的快照（C-1h）；后来几次孕育在回合中间，不重拍（C-4）
	return Result;
}

void AXWDemoGameMode::PumpTurns()
{
	while (QueuedTurns > 0 && World.IsValid() && !IsModelThinking())
	{
		const AXWDemoPlayerController* StoryPC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController());
		if (StoryPC && StoryPC->IsStoryOpen()) { QueuedTurns = 0; break; }   // 弹了要玩家选的剧情：连走几回合停下（A-3f2；正式的挡回合在 A-5）
		--QueuedTurns;
		StepTurn();
	}
}

void AXWDemoGameMode::FinishTurn(double StartSeconds)
{
	const double T0 = StartSeconds;
	FlushCommandLog();
	const double T1 = FPlatformTime::Seconds();

	RefreshView();
	NotifyChronicle();
	if (AXWDemoPlayerController* StoryPC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		StoryPC->ShowAwaitingStories();   // 这回合发生的、等玩家选的剧情（A-3f2）
	}
	if (World->bGameOver)   // 这回合犹格文明覆灭了（A-2）
	{
		QueuedTurns = 0;
		if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->OpenGameOver(/*bAwakening*/ false);   // 失败画面（E-9）；苏醒随 F-1 接
		}
	}

	const double T2 = FPlatformTime::Seconds();
	LastTurnMs = (T2 - T0) * 1000.0;

	UE_LOG(LogTemp, Log, TEXT("[XWDemo] Turn %d | simulate %.1f ms | refresh markers %.1f ms"),
		World->GetCurrentTurn(), (T1 - T0) * 1000.0, (T2 - T1) * 1000.0);

	TryAutosave();
	TakeTurnSnapshot();   // 轮到玩家这一回合开始了：拍快照（C-1h）
}

void AXWDemoGameMode::WriteReplayLine(int32 Turn, const FRuleSkip& Skip)
{
	if (!World.IsValid() || CommandLogPath.IsEmpty()) { return; }
	const FString Path = FPaths::ChangeExtension(CommandLogPath, TEXT("replay.jsonl"));
	FFileHelper::SaveStringToFile(XWReplay::SkipToJson(*World, Turn, Skip) + TEXT("\n"), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		&IFileManager::Get(), FILEWRITE_Append);
}

bool AXWDemoGameMode::StartReplay(const FString& SlotName, FString& OutError)
{
	if (IsModelThinking()) { OutError = TEXT("The model is thinking; replay after this turn finishes"); return false; }
	const FString SavePath = XWSaveFile::GetSlotPath(SlotName);
	FXWSaveSummary Summary;
	if (!XWSaveFile::ReadSummary(SavePath, Summary) || !Summary.IsLoadable()) { OutError = TEXT("Cannot read this save: ") + SavePath; return false; }
	if (Summary.CommandLog.IsEmpty()) { OutError = TEXT("This save has no command log (saved before g7); cannot replay"); return false; }
	const FString LogDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("CommandLogs"));
	const FString SourceLogPath = FPaths::Combine(LogDir, Summary.CommandLog);
	TArray<FString> LogLines, ReplayLines;
	if (!FFileHelper::LoadFileToStringArray(LogLines, *SourceLogPath)) { OutError = TEXT("Cannot read command log: ") + SourceLogPath; return false; }
	FFileHelper::LoadFileToStringArray(ReplayLines, *FPaths::ChangeExtension(SourceLogPath, TEXT("replay.jsonl")));   // 没有 = 每回合都是空的

	if (!LoadGameFrom(SavePath)) { OutError = TEXT("Load failed: ") + SavePath; return false; }
	const int32 SaveTurn = World->GetCurrentTurn();

	ReplaySkips.Reset();
	ReplayCommands.Reset();
	ReplayExpected.Reset();
	ReplayEndTurn = SaveTurn;
	for (const FString& Line : ReplayLines)
	{
		int32 Turn = 0;
		FRuleSkip Ignored;
		FString Error;
		if (Line.TrimStartAndEnd().IsEmpty() || !XWReplay::SkipFromJson(*World, Line, Turn, Ignored, Error)) { continue; }
		if (Turn > SaveTurn) { ReplaySkips.Add(Turn, Line); ReplayEndTurn = FMath::Max(ReplayEndTurn, Turn); }
	}
	for (int32 I = FMath::Max(0, Summary.CommandLogLines); I < LogLines.Num(); ++I)
	{
		if (LogLines[I].TrimStartAndEnd().IsEmpty()) { continue; }
		int32 Turn = 0;
		FString Source, Json;
		if (!XWReplay::ParseLogLine(LogLines[I], Turn, Source, Json)) { continue; }
		ReplayExpected.Add(XWReplay::NormalizeLogLine(LogLines[I]));
		if (Source == GetCommandSourceId(ECommandSource::Player) || Source == GetCommandSourceId(ECommandSource::Dev)) { ReplayCommands.FindOrAdd(Turn).Add(Json); }
		ReplayEndTurn = FMath::Max(ReplayEndTurn, Turn);
	}
	if (ReplayEndTurn <= SaveTurn && !ReplayCommands.Contains(SaveTurn)) { OutError = TEXT("Nothing to replay in the log after this save"); return false; }

	bReplaying = true;
	ReplayLogStart = World->CommandLog.Num();
	UE_LOG(LogTemp, Display, TEXT("[XW.Replay] Replaying turn %d to turn %d: replay log %d turns, original commands %d (%s)"),
		SaveTurn, ReplayEndTurn, ReplaySkips.Num(), ReplayExpected.Num(), *Summary.CommandLog);
	IssueReplayCommands(SaveTurn);   // 存档之后、同一回合里下的令
	if (ReplayEndTurn <= SaveTurn) { FinishReplay(); return true; }
	StepTurns(ReplayEndTurn - SaveTurn);
	return true;
}

void AXWDemoGameMode::StepReplayTurn()
{
	const double T0 = FPlatformTime::Seconds();
	World->bHoldRuleAI = true;   // 先停再补（g2 的长跑验证过：和不停逐行一致）
	World->AdvanceTurn();
	const int32 Turn = World->GetCurrentTurn();
	FRuleSkip Skip;
	if (const FString* Line = ReplaySkips.Find(Turn))
	{
		int32 LineTurn = 0;
		FString Error;
		if (!XWReplay::SkipFromJson(*World, *Line, LineTurn, Skip, Error))
		{
			UE_LOG(LogTemp, Warning, TEXT("[XW.Replay] Turn %d replay log cannot be read: %s (running this turn without answers)"), Turn, *Error);
			Skip = FRuleSkip();
		}
	}
	XWModelPrompt::ApplyMemory(*World, Skip.MemoryWrites);   // 原来记忆是在补跑规则之前写的
	WriteReplayLine(Turn, Skip);
	if (World->bRuleAIPending) { World->RunHeldRules(Skip); }
	IssueReplayCommands(Turn);
	FinishTurn(T0);
	if (Turn >= ReplayEndTurn) { FinishReplay(); }
}

void AXWDemoGameMode::IssueReplayCommands(int32 Turn)
{
	const TArray<FString>* Commands = ReplayCommands.Find(Turn);
	if (!Commands) { return; }
	for (const FString& Json : *Commands)
	{
		FXWCommand Command;
		FString Error;
		if (!XWCommand::FromJson(*World, Json, Command, Error)) { UE_LOG(LogTemp, Warning, TEXT("[XW.Replay] Turn %d has a command that cannot be read: %s"), Turn, *Error); continue; }
		XWCommand::Issue(*World, Command);
	}
}

void AXWDemoGameMode::FinishReplay()
{
	bReplaying = false;
	QueuedTurns = 0;
	FlushCommandLog();
	TArray<FString> Got;
	for (int32 I = ReplayLogStart; I < World->CommandLog.Num(); ++I) { Got.Add(XWReplay::NormalizeLogLine(XWCommand::LogEntryToJson(World->CommandLog[I]))); }
	int32 Diff = INDEX_NONE;
	for (int32 I = 0; I < FMath::Max(Got.Num(), ReplayExpected.Num()); ++I)
	{
		if (!Got.IsValidIndex(I) || !ReplayExpected.IsValidIndex(I) || Got[I] != ReplayExpected[I]) { Diff = I; break; }
	}
	FText Toast;
	if (Diff == INDEX_NONE)
	{
		UE_LOG(LogTemp, Display, TEXT("[XW.Replay] Replayed to turn %d: commands match one by one (%d)"), World->GetCurrentTurn(), Got.Num());
		Toast = FText::FormatNamed(XWText::Get(TEXT("Demo.ReplayOk")), TEXT("Turn"), FText::AsNumber(World->GetCurrentTurn()), TEXT("Count"), FText::AsNumber(Got.Num()));
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW.Replay] Mismatch from command %d (replayed %d, original %d)\n  original: %s\n  replayed: %s"), Diff + 1, Got.Num(), ReplayExpected.Num(),
			ReplayExpected.IsValidIndex(Diff) ? *ReplayExpected[Diff] : TEXT("(none)"), Got.IsValidIndex(Diff) ? *Got[Diff] : TEXT("(none)"));
		Toast = FText::FormatNamed(XWText::Get(TEXT("Demo.ReplayDiff")), TEXT("Index"), FText::AsNumber(Diff + 1));
	}
	if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController())) { PC->ShowToast(Toast, Diff != INDEX_NONE); }
	ReplaySkips.Reset();
	ReplayCommands.Reset();
	ReplayExpected.Reset();
}

void AXWDemoGameMode::NotifyChronicle()
{
	if (!World.IsValid()) { return; }
	const TArray<FChronicleEntry>& Entries = World->GetChronicle().GetEntries();
	const int32 From = FMath::Clamp(ChronicleNotified, 0, Entries.Num());
	ChronicleNotified = Entries.Num();
	if (bInSetup || bReplaying) { return; }   // 开局准备时记的不弹；重放时原来弹过了，不再弹（g7）
	AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!PC) { return; }
	const FCivilizationHandle Viewer = XWChronicle::FindPlayerCiv(*World);   // 玩家是犹格的文明（用户 2026-10-06）
	for (int32 I = From; I < Entries.Num(); ++I)
	{
		const FChronicleEntry& E = Entries[I];
		if (XWChronicle::ShouldNotice(E) && XWChronicle::IsVisibleTo(E, Viewer)) { PC->ShowChronicleNotice(E); }
	}
}

void AXWDemoGameMode::TryAutosave(bool bOpening)
{
	const UXWGameUserSettings* Settings = UXWGameUserSettings::Get();
	const int32 Interval = Settings ? Settings->GetAutosaveIntervalTurns() : 0;
	if (Interval <= 0 || !World.IsValid() || bInSetup || bReplaying)   // 重放时不自动存档（g7）
	{
		return;
	}

	const int32 Turn = World->GetCurrentTurn();
	if (!bOpening && Turn % Interval != 0)
	{
		return;
	}

	// ⚠️ 同步存在游戏线程上；耗时见 [XWSave] 日志，太慢再挪后台
	const bool bOk = SaveGameTo(XWSaveFile::GetSlotPath(XWSaveFile::GetAutosaveSlotName(Turn)));
	if (bOk)
	{
		XWSaveFile::PruneAutosaves(Settings->GetAutosaveKeepCount());
	}

	if (AXWDemoPlayerController* PC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		PC->ShowToast(bOk
			? FText::FormatNamed(XWText::Get(TEXT("Demo.Autosaved")), TEXT("Turn"), FText::AsNumber(Turn))
			: XWText::Get(TEXT("Demo.AutosaveFailed")), !bOk);
	}
}

int32 AXWDemoGameMode::GetCurrentTurn() const
{
	return World.IsValid() ? World->GetCurrentTurn() : 0;
}

void AXWDemoGameMode::ReturnToFrontEnd()
{
	UGameplayStatics::OpenLevel(this, FName(XWMaps::Front));
}

// ---------------------------------------------------------------------------
// 存读档（MF.7）
// ---------------------------------------------------------------------------

bool AXWDemoGameMode::SaveGameTo(const FString& Path, const FString& Name)
{
	if (!World.IsValid() || bInSetup)
	{
		return false;
	}
	if (IsModelThinking())   // 这回合的规则还没补跑：存下来读档后就少了这一步（g2 用户定甲）
	{
		UE_LOG(LogTemp, Display, TEXT("[XWDemo] Model is thinking; cannot save"));
		return false;
	}
	if (IsYogStartPending())   // 开局没做完（A-4a）：存档不记这一步，读回来就接不上
	{
		UE_LOG(LogTemp, Display, TEXT("[XWDemo] Capital not chosen / Adam child not born yet; cannot save"));
		return false;
	}
	FlushCommandLog();   // g7：存档里记下指令日志写到第几行，重放从这一行往后读
	return XWSaveFile::Save(Path, *World, RunningConfig, Name, NoticeLog, FPaths::GetCleanFilename(CommandLogPath), CommandLogFlushed - CommandLogFileStart, StoryProgress);
}

FCommandResult AXWDemoGameMode::IssuePlayerCommand(FXWCommand Command, FCivilizationHandle Civ)
{
	if (!World.IsValid()) { FCommandResult R; R.Code = TEXT("NoWorld"); R.Text = XWText::Str(TEXT("Demo.NoWorld")); return R; }
	Command.Source = ECommandSource::Player;
	if (!Command.Issuer.IsSet()) { Command.Issuer = XWDiplomacy::GetKing(*World, Civ); }
	const FCommandResult Result = XWCommand::Issue(*World, Command);
	UE_LOG(LogTemp, Log, TEXT("[XWDemo] Player command %s: %s"), GetCommandVerbName(Command.Verb), *Result.Text);
	return Result;
}

bool AXWDemoGameMode::HasShownNotice(const FString& NoticeId) const
{
	for (const FXWNoticeRecord& Record : NoticeLog)
	{
		if (Record.NoticeId == NoticeId)
		{
			return true;
		}
	}
	return false;
}

bool AXWDemoGameMode::SaveManual(const FString& ExistingPath, const FString& Name)
{
	const FString Path = ExistingPath.IsEmpty()
		? XWSaveFile::GetSlotPath(XWSaveFile::MakeManualSlotName())
		: ExistingPath;
	return SaveGameTo(Path, Name);
}

void AXWDemoGameMode::SetRunningLook(EXWLook Look)
{
	RunningConfig.Look = Look;
	if (UXWLookSubsystem* Looks = GetWorld()->GetSubsystem<UXWLookSubsystem>())
	{
		Looks->SetLook(Look);
	}
}

bool AXWDemoGameMode::LoadGameFrom(const FString& Path)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("[XWSave] Save not found: %s"), *Path);
		return false;
	}
	if (!LoadWorldFromBytes(Bytes, Path, /*bRewind*/ false)) { return false; }
	TakeTurnSnapshot();   // 读档之后就是这一回合的开头（C-1h）
	return true;
}

void AXWDemoGameMode::TakeTurnSnapshot()
{
	TurnSnapshot.Reset();
	TurnSnapshotTurn = INDEX_NONE;
	if (!World.IsValid() || World->bGameOver || !XWProtagonist::FindProtagonist(*World).IsSet()) { return; }   // 没有主角就用不了回溯
	if (XWSaveFile::SaveToBytes(TurnSnapshot, *World, RunningConfig, NoticeLog, StoryProgress)) { TurnSnapshotTurn = World->GetCurrentTurn(); }
	else { TurnSnapshot.Reset(); }
}

bool AXWDemoGameMode::HasTurnSnapshot() const
{
	return World.IsValid() && TurnSnapshot.Num() > 0 && TurnSnapshotTurn == World->GetCurrentTurn();
}

FString AXWDemoGameMode::RewindTurn()
{
	if (!World.IsValid()) { return XWText::Str(TEXT("Demo.RewindNoGame")); }
	if (IsModelThinking()) { return XWText::Str(TEXT("Demo.RewindThinking")); }
	if (!HasTurnSnapshot()) { return XWText::Str(TEXT("Demo.RewindNoSnapshot")); }
	if (const FString Why = XWProtagonist::GetNotReadyReason(*World, TEXT("Ability.Rewind")); !Why.IsEmpty()) { return Why; }
	const FPerson* Hero = World->GetEntities().FindPerson(XWProtagonist::FindProtagonist(*World));
	if (!Hero) { return XWText::Str(TEXT("Demo.RewindNoHero")); }

	// 不跟着退的：冷却、这回合攒下的「主角」响动、回溯次数、主角花掉的神性
	const TMap<FName, int32> Cooldowns = World->ProtagonistCooldowns;
	const float PendingClamor = World->PendingProtagonistClamor;
	const TArray<int32> RewindTurns = World->ProtagonistRewindTurns;
	const float HeldBefore = Hero->GetHeldDivinity();
	const float Cost = XWProtagonist::GetRewindCost(*World);

	const TArray<uint8> Snapshot = TurnSnapshot;
	if (!LoadWorldFromBytes(Snapshot, TEXT("turn-start snapshot"), /*bRewind*/ true)) { return XWText::Str(TEXT("Demo.RewindLoadFailed")); }

	World->ProtagonistCooldowns = Cooldowns;
	World->PendingProtagonistClamor = PendingClamor;
	World->ProtagonistRewindTurns = RewindTurns;
	XWProtagonist::RecordRewind(*World, HeldBefore, Cost);
	RefreshView();
	return FString();
}

bool AXWDemoGameMode::LoadWorldFromBytes(const TArray<uint8>& Bytes, const FString& What, bool bRewind)
{
	// ⚠️ 先读进一个全新的世界，成功了再换：读坏了当前这一局不受影响
	TUniquePtr<FXWWorld> Loaded = MakeUnique<FXWWorld>();
	FXWSaveSummary Summary;
	if (!XWSaveFile::LoadFromBytes(Bytes, What, *Loaded, Summary))
	{
		return false;
	}

	const double T0 = FPlatformTime::Seconds();

	// ⭐ 这一局的配置换成存档里的（光照 / 美术 / 地图参数）；会话里的开局配置不动（用户定 B）
	const bool bKayKit = Renderer ? Renderer->bUseKayKitMeshes : RunningConfig.bUseKayKitMeshes;
	RunningConfig = Summary.Config;
	RunningConfig.bUseKayKitMeshes = bKayKit;

	// ⭐ 生成上下文不在存档里：按存档的地图参数重新生成，只用来画高度（生成器是确定性的）
	TSharedPtr<FMapGenContext> Context = MakeShared<FMapGenContext>();
	const FMapGenerator Generator;
	Generator.Generate(RunningConfig.MapGen, *Context);

	ModelTurn.Cancel();   // 读档：路上的大模型回复作废（g5c）
	QueuedTurns = 0;
	World = MoveTemp(Loaded);
	ChronicleNotified = World->GetChronicle().Num();   // 读档：存档里的旧事不再弹（C2）
	if (!bRewind) { BeginCommandLogFile(RunningConfig.MapGen.Seed); }   // 读档：日志不进存档，从这里另起一个文件（回溯接着写原来那个）

	// ⚠️⚠️ 换世界先把纸娃娃全收回 —— ⭐ 句柄是「槽位 + 代次」，
	//    新世界会把槽位从头再用一遍，⚠️ 于是旧表里的句柄可能**对上另一个人**，
	//    表现为「读档后有人顶着别人的脸」。⭐ 而这不报错。
	if (CharacterLayer)
	{
		CharacterLayer->ReleaseAll();
	}
	GenContext = Context;
	bInSetup = false;

	// ⚠️⚠️ 读档不是真开局 —— ⭐ 不该再把开局剧本弹一遍（NB.1）
	bFreshStart = false;
	YogStartStage = EYogStartStage::None;   // 存档都是开局完了以后的（A-4a：差着的时候不让存）

	// ⭐⭐ 日志换成存档里那份（NB.2）——
	//    ⚠️ `Once` 靠它才能在读档后仍然拦住屏障那条
	NoticeLog = Summary.NoticeLog;
	StoryProgress = Summary.Story;   // 新手指引开关、播过的剧情（A-3d）
	if (AXWDemoPlayerController* StoryPC = Cast<AXWDemoPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		StoryPC->ShowAwaitingStories();   // 存档里还在等玩家选的剧情：重新弹（A-3f2）
	}

	if (UXWLookSubsystem* Looks = GetWorld()->GetSubsystem<UXWLookSubsystem>())
	{
		Looks->SetLook(RunningConfig.Look);
	}

	if (Renderer)
	{
		RunningConfig.Render.ApplyTo(*Renderer);
		Renderer->BuildFromWorld(World->GetGenResult(), GenContext.Get());
	}

	// ⭐ 白膜 + 纸娃娃一起刷（⚠️ 建图之后才刷：顶面高度要等 `BuildFromWorld` 填缓存）
	RefreshView();

	if (!bRewind) { FocusCameraOnMap(); }   // 回溯不挪镜头（C-1h）

	UE_LOG(LogTemp, Log, TEXT("[XWDemo] Load complete: turn %d | rebuild context and render %.0f ms"),
		World->GetCurrentTurn(), (FPlatformTime::Seconds() - T0) * 1000.0);
	return true;
}
