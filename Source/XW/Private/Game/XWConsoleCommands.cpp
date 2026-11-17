// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWAuthoredCharacterIO.h"
#include "Game/XWNewGameConfigIO.h"
#include "Game/XWSaveFile.h"
#include "Game/XWSessionSubsystem.h"
#include "Misc/FileHelper.h"
#include "World/PersonaTags.h"
#include "World/BuildingPosts.h"
#include "World/Gaze.h"
#include "World/Replay.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/AuthoredCharacter.h"
#include "Entity/NameTable.h"
#include "Core/XWData.h"
#include "Story/StoryTable.h"
#include "World/Experience.h"
#include "Story/StoryEngine.h"
#include "World/SignatureSkills.h"
#include "World/NeutralSkillPool.h"
#include "World/EquipmentTypes.h"
#include "Entity/PersonTemplate.h"
#include "HAL/IConsoleManager.h"
#include "LLM/XWModelDesk.h"
#include "LLM/XWLLMClient.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenBatchStats.h"
#include "MapGen/MapGenDebugImage.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "UI/XWNoticeText.h"
#include "World/CivilizationBirth.h"
#include "World/ResourceTypes.h"
#include "World/Regime.h"
#include "World/Governor.h"
#include "World/Diplomacy.h"
#include "World/Rules.h"
#include "World/Autopilot.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Observation.h"
#include "World/Pacts.h"
#include "World/Relations.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Vision/VisionTypes.h"
#include "UI/XWLeaderLines.h"
#include "World/Loyalty.h"
#include "World/Serenity.h"
#include "World/WorldMap.h"
#include "Engine/World.h"
#include "Game/XWDemoGameMode.h"
#include "World/Holdings.h"
#include "World/XWWorld.h"
#include "Entity/Personality.h"
#include "World/Bonds.h"
#include "World/Stances.h"
#include "World/Network.h"
#include "World/SimStats.h"
#include "World/ReasonPool.h"
#include "Core/XWParams.h"

/**
 * ============================================================================
 * ⭐⭐ 开发用控制台命令（S4，2026-09-20）
 * ============================================================================
 *
 * 【⚠️ 为什么需要它们】
 *   ⭐ 真开局那条路 —— 亚当降生、生人、文明诞生 —— **一条自动化测试都没有**：
 *      `InitializeNewGame` 只有 `XWDemoGameMode` 在调，
 *      而 `bHumanEmergence` 只在真开局里打开，
 *      ⚠️⚠️ 于是 `TickHumanEmergence` 在每一条测试里**第一行就 `return 0`**。
 *
 *   ⭐⭐ 这两条命令把那条路变成**跑得起来、看得见读数**的东西 ——
 *      ⚠️ 它们不是测试（不断言、不会变红），是**观测工具**。
 *
 * 【⭐ 怎么用】
 * ```
 * XW.Characters.Generate 300 [种子]    批量生成角色写进 Saved/XW/Characters.json
 * XW.Characters.Rewrite               出生池整份读进来原样写回（格式升级用，重做落地 0b）
 * XW.Sim.Run 60 [种子] [宽] [高]        无头跑一局真开局并打印统计
 * ```
 *   ⭐ 命令行里跑（⚠️⚠️ **分隔符必须是逗号**）：
 *     `UnrealEditor-Cmd.exe XW.uproject -ExecCmds="XW.Sim.Run 300,Quit" -NullRHI`
 *
 * ⚠️⚠️⚠️ **这里原先写的是分号 `;`，那是错的**（2026-09-21 查实）。
 *
 *   UE 的 `-ExecCmds` 按**逗号**拆命令，⭐ 用分号的话整串会被当成**一条**命令：
 *
 * ```
 *   -ExecCmds="XW.Sim.Run 300;Quit"
 *       → 命令 XW.Sim.Run，参数 "300;Quit"
 *       → ⚠️ ArgInt 的 IsNumeric() 不过 → **静默回退成默认 60 回合**
 *       → ⚠️⚠️ 而且 Quit 是参数的一部分，**根本不会执行**
 * ```
 *
 * ⚠️⚠️ **但逗号只修好了一半** —— 2026-09-21 实测：
 *   ⭐ 回合数对了（真的跑满 300），⚠️⚠️ 而 `Quit` **仍然不会让无头编辑器退出**，
 *   进程跑完继续挂着，一直占着 `Binaries/Win64/*.dll` —— 下一次编译直接 **LNK1104**。
 *
 *   ⭐⭐ 开发日志里反复出现的「另一会话的 UnrealEditor-Cmd 占着 DLL」
 *      和 旧 H-83 猜的「两个实例并发」，⚠️ 多半就是这么来的：
 *      ⭐⭐⭐ **不是别人没关，是这条命令行关不掉。**
 *
 *   ⏳ 暂时的办法：跑完**手动杀进程**（`Stop-Process -Name UnrealEditor-Cmd`）。
 *      🔗 旧 H-87
 *
 * 【⚠️ 它们不进正式流程】只在控制台里手动敲。
 * ============================================================================
 */

namespace
{

/** ⭐ 从参数数组里取第 N 个整数，取不到就用默认值 */
int32 ArgInt(const TArray<FString>& Args, int32 Index, int32 Fallback)
{
	if (!Args.IsValidIndex(Index)) { return Fallback; }

	const FString& Text = Args[Index];
	if (!Text.IsNumeric()) { return Fallback; }

	return FCString::Atoi(*Text);
}


// ---------------------------------------------------------------------------
// ⭐⭐ XW.Characters.Generate —— 批量生成角色
// ---------------------------------------------------------------------------

void GenerateCharacters(const TArray<FString>& Args)
{
	const int32 Count = FMath::Clamp(ArgInt(Args, 0, 300), 1, 5000);
	const int32 Seed = ArgInt(Args, 1, 20260920);

	FString Error;
	const int32 Written = XWAuthoredCharacterIO::GenerateBatch(Count, Seed, Error);

	if (Written <= 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[XW] Batch generation failed: %s"), *Error);
		return;
	}

	UE_LOG(LogTemp, Display,
		TEXT("[XW] Batch generated %d characters (seed %d) -> %s"),
		Written, Seed, *XWAuthoredCharacterIO::GetFilePath());
}


// ---------------------------------------------------------------------------
// ⭐⭐ XW.Sim.Run —— 无头跑一局真开局
// ---------------------------------------------------------------------------

/** 长跑走「先停、再补」那条路（AI 第 g2 步验证用）：回合开始停在规则之前，经大模型调度（g2 里谁都不管）再补跑规则；读数应和不开时完全一样 */
/** 长跑的最后 N 回合开着大模型真问（g5c 验证用；每回合当场等回复）。平常是 0，长跑只走规则 */
TAutoConsoleVariable<int32> CVarSimLLMTurns(TEXT("XW.Sim.LLMTurns"), 0,
	TEXT("> 0: the last this many turns of XW.Sim.Run ask the model for real (waiting for replies each turn); summarized in the \"Rule AI ... model\" lines; call log in Saved/XW/LLMLogs/sim_*.llm.jsonl"));

TAutoConsoleVariable<int32> CVarSimHoldRules(TEXT("XW.Sim.HoldRules"), 0,
	TEXT("1 = XW.Sim.Run holds before the rule AI each turn and catches up after the model schedule (g2 check; no requests are sent)"));

TAutoConsoleVariable<int32> CVarSimPersonalityProbe(TEXT("XW.Sim.PersonalityProbe"), 0,
	TEXT("After XW.Sim.Run, print the personality (type, stack, eight scores, persona text for the model) of the first N living people; no requests are sent"));

TAutoConsoleVariable<int32> CVarSimNetworkProbe(TEXT("XW.Sim.NetworkProbe"), 0,
	TEXT("After XW.Sim.Run, print the relation network summary (books, ties, bonds, average values) and the relation books of the first N living people; read-only"));

TAutoConsoleVariable<int32> CVarSimAutopilot(TEXT("XW.Sim.Autopilot"), 0,
	TEXT("1 = the next XW.Sim.Run founds the Yog civilization like a real start and plays it as the player through the rule AI (protagonist autopilot, L8c5b); not for the regression baseline"));

TAutoConsoleVariable<FString> CVarSimStoryWhy(TEXT("XW.Sim.StoryWhy"), TEXT(""),
	TEXT("After XW.Sim.Run, print XW.Story.Why for these stories (comma-separated Ids, All = every story) and XW.Story.Check for the first person"));


/** 长跑跑完以后问一次大模型（干跑，g5b 验证用）：哪个文明（-1 = 不问）、带几个城主 */
TAutoConsoleVariable<int32> CVarSimUseLastConfig(TEXT("XW.Sim.UseLastConfig"), 0,
	TEXT("1 = XW.Sim.Run uses the last new-game settings for the map (MapGen in Saved/XW/LastNewGame.json: seed, size and terrain parameters, not capped at 200); seed and size on the command line are ignored"));

TAutoConsoleVariable<FString> CVarSimSaveAt(TEXT("XW.Sim.SaveAt"), TEXT(""),
	TEXT("Turns (years) at which XW.Sim.Run / XW.Sim.RunFrom save a snapshot, separated by + because -ExecCmds splits on commas, e.g. 150+300+600; files go to Saved/XW/SimSnapshots/<XW.Sim.SaveTag>_t<turn>.xwsave (numeric tuning T1)"));

TAutoConsoleVariable<FString> CVarSimSaveTag(TEXT("XW.Sim.SaveTag"), TEXT("sim"),
	TEXT("File name prefix of the XW.Sim.SaveAt snapshots"));

TAutoConsoleVariable<FString> CVarSimReplay(TEXT("XW.Sim.Replay"), TEXT(""),
	TEXT("XW.Sim.Run does not ask the model but replays this log (*.replay.jsonl written by an XW.Sim.LLMTurns run), then compares with the command log next to it (AI g7)"));

TAutoConsoleVariable<int32> CVarSimDiploProbe(TEXT("XW.Sim.DiploProbe"), 0,
	TEXT("1 = after XW.Sim.Run, print the civilizations known to the first civilization that met another, then its opinion, intel, pacts, recent events and diplomatic orders toward the first of them, read from the rule layer ([XW.Diplo], E-4c diagnostics)"));
TAutoConsoleVariable<int32> CVarSimPostsProbe(TEXT("XW.Sim.PostsProbe"), 0,
	TEXT("1 = after XW.Sim.Run, print every building post: holders, proficiency, adepts, mentors, and a total line ([XW.Posts], 3d-4 diagnostics)"));
TAutoConsoleVariable<int32> CVarSimLedgerProbe(TEXT("XW.Sim.LedgerProbe"), 0,
	TEXT("1 = after XW.Sim.Run, print every city's gold in / out by reason for the last two full years ([XW.LedgerCity], L4 diagnostics)"));
TAutoConsoleVariable<int32> CVarSimDealProbe(TEXT("XW.Sim.DealProbe"), 0,
	TEXT("1 = after XW.Sim.Run, pick the first pair of civilizations with a trade route and print valuations, immediate answers and \"make this deal fairer\" counters for a few deals ([XW.Deal], E-4a diagnostics)"));

void RunSimBody(FXWWorld& World, int32 Turns, const FXWNewGameConfig& Config, bool bFresh);

/** 快照的文件夹（数值统一调 T1）：Saved/XW/SimSnapshots */
FString SimSnapshotDir() { return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("SimSnapshots")); }

/** 这一回合在 XW.Sim.SaveAt 的清单里就存一份快照（数值统一调 T1：调后期的数从快照接着跑，不用每次从第 1 年跑） */
void SaveSnapshotIfDue(FXWWorld& World, const FXWNewGameConfig& Config)
{
	const FString At = CVarSimSaveAt.GetValueOnGameThread();
	if (At.IsEmpty()) { return; }
	TArray<FString> Parts;
	At.ParseIntoArray(Parts, TEXT("+"), true);
	const int32 Now = World.GetCurrentTurn();
	if (!Parts.ContainsByPredicate([Now](const FString& P) { return P.IsNumeric() && FCString::Atoi(*P) == Now; })) { return; }
	const FString Path = FPaths::Combine(SimSnapshotDir(), FString::Printf(TEXT("%s_t%04d.xwsave"), *CVarSimSaveTag.GetValueOnGameThread(), Now));
	const bool bOk = XWSaveFile::Save(Path, World, Config, FString::Printf(TEXT("sim t%d"), Now));
	UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Snapshot at turn %d -> %s (%s)"), Now, *FPaths::ConvertRelativePathToFull(Path), bOk ? TEXT("ok") : TEXT("FAILED"));
}

void RunSimulation(const TArray<FString>& Args)
{
	const int32 Turns  = FMath::Clamp(ArgInt(Args, 0, 60), 1, 2000);
	const int32 Seed   = ArgInt(Args, 1, 20260920);
	const int32 Width  = FMath::Clamp(ArgInt(Args, 2, 80), 8, 200);   // L9c 地图 M2：长跑图和正式开局同一个尺寸（原 60 × 40）
	const int32 Height = FMath::Clamp(ArgInt(Args, 3, 52), 8, 200);

	// --- ⭐ 造地图 ---
	FMapGenParams Params;
	Params.Seed = Seed;
	Params.HexWidth = Width;
	Params.HexHeight = Height;
	if (CVarSimUseLastConfig.GetValueOnGameThread() != 0)   // 照上一次开局的设置（2026-10-07）
	{
		FXWNewGameConfig Last;
		if (XWNewGameConfigIO::Load(Last))
		{
			Params = Last.MapGen;
			UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Map from the last new-game settings: seed %d, %d x %d"), Params.Seed, Params.HexWidth, Params.HexHeight);
		}
		else { UE_LOG(LogTemp, Warning, TEXT("[XW.Sim] Cannot read the last new-game settings (%s); using the command line parameters"), *XWNewGameConfigIO::GetFilePath()); }
	}

	FMapGenContext Context;
	{
		const FMapGenerator Generator;
		Generator.Generate(Params, Context);
	}

	// --- ⭐ 真开局 ---
	//
	//   ⚠️ 用的是与 `AXWDemoGameMode::StartWithContext` **完全同一条路** ——
	//      ⭐ 否则这条命令验证的就不是玩家会走到的那个开局。
	FXWWorld World;

	// ⭐⭐ 出生池：有 `Characters.json` 就灌进去
	{
		TArray<FAuthoredCharacter> Pool = XWAuthoredCharacterIO::LoadAll();
		if (Pool.Num() > 0)
		{
			World.SetBirthPool(MoveTemp(Pool));
		}
	}

	World.InitializeNewGame(Context);
	World.StartGame();
	FXWNewGameConfig Config;
	Config.MapGen = Params;
	RunSimBody(World, Turns, Config, true);
}

/**
 * XW.Sim.RunFrom <快照> [年数=100]（数值统一调 T1）：读 XW.Sim.SaveAt 存的快照（文件名或完整路径），接着跑 N 年，读数照 XW.Sim.Run。
 * 只改数值、不改参数结构时快照照样能读（存档的规则指纹只看参数结构的大小）；存档版本一升，旧快照就作废。
 * 统计（覆盖表、累计的账）从读档那一年重新算；世界的读数（每 50 年的 [XW.Econ]、[XW.Reason]、[XW.End]）和一直跑的同一年逐行一致。
 */
void RunSimulationFrom(const TArray<FString>& Args)
{
	if (Args.Num() == 0) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Usage: XW.Sim.RunFrom <snapshot file name or path> [turns=100]")); return; }
	FString Path = Args[0];
	if (!FPaths::FileExists(Path))
	{
		Path = FPaths::Combine(SimSnapshotDir(), Args[0]);
		if (!FPaths::FileExists(Path)) { Path += TEXT(".xwsave"); }
	}
	const int32 Turns = FMath::Clamp(ArgInt(Args, 1, 100), 1, 2000);
	FXWWorld World;
	FXWSaveSummary Summary;
	if (!XWSaveFile::Load(Path, World, Summary)) { UE_LOG(LogTemp, Error, TEXT("[XW.Sim] Cannot load the snapshot %s"), *Path); return; }
	UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Resumed from %s at turn %d; running %d more turns"), *FPaths::ConvertRelativePathToFull(Path), World.GetCurrentTurn(), Turns);
	RunSimBody(World, Turns, Summary.Config, false);
}

/** 长跑的回合循环与读数（XW.Sim.Run、XW.Sim.RunFrom 共用；bFresh = 真开局，托管主角只在真开局开） */
void RunSimBody(FXWWorld& World, const int32 Turns, const FXWNewGameConfig& Config, const bool bFresh)
{
	XWSimStats::Begin(World);   // 长跑统计：计时、经济快照、覆盖表、分叉量尺（第一版落地 L8c1）
	const bool bAutopilot = bFresh && CVarSimAutopilot.GetValueOnGameThread() != 0 && XWAutopilot::Begin(World);   // 主角托管长跑（第一版落地 L8c5b）：建首都、生亚当之子，之后每回合替玩家走一遍

	// --- ⭐ 跑回合 ---
	// 开局那一回合照常跑完；之后按开关走「先停、再补」（g2）。长跑平常不真的问大模型；XW.Sim.LLMTurns > 0 时最后几回合真问（g5c）
	const bool bHoldRules = CVarSimHoldRules.GetValueOnGameThread() != 0;
	const int32 LLMTurns = FMath::Clamp(CVarSimLLMTurns.GetValueOnGameThread(), 0, Turns);
	FXWModelDesk ModelDesk;   // 决策框架的大模型调度（L8b-2）
	if (bHoldRules) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Rules held, then caught up (g2)")); }
	// 重放（g7）：真问的那局把每回合交给规则的那份写进回放日志、指令全写进指令日志；XW.Sim.Replay 照回放日志离线重跑
	FString RecordBase;   // 不带扩展名
	if (LLMTurns > 0)
	{
		RecordBase = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("LLMLogs"), FString::Printf(TEXT("sim_%s"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"))));
		const FString ModelLogPath = RecordBase + TEXT(".llm.jsonl");
		ModelDesk.SetLogPath(ModelLogPath);
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] The last %d turns ask the model for real (g5c), call log %s, replay log %s.replay.jsonl"), LLMTurns, *FPaths::ConvertRelativePathToFull(ModelLogPath), *FPaths::ConvertRelativePathToFull(RecordBase));
	}
	const FString ReplayPath = CVarSimReplay.GetValueOnGameThread();
	TMap<int32, FString> ReplaySkips;
	if (!ReplayPath.IsEmpty())
	{
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *ReplayPath)) { UE_LOG(LogTemp, Error, TEXT("[XW.Sim] Cannot read the replay log: %s"), *ReplayPath); return; }
		for (const FString& Line : Lines)
		{
			int32 Turn = 0;
			FRuleSkip Ignored;
			FString Error;
			if (!Line.TrimStartAndEnd().IsEmpty() && XWReplay::SkipFromJson(World, Line, Turn, Ignored, Error)) { ReplaySkips.Add(Turn, Line); }
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Replaying from the log (g7): %d turns recorded (%s)"), ReplaySkips.Num(), *ReplayPath);
	}
	FString ReplayRecord;
	int32 TotalBorn = 0;
	for (int32 Turn = 0; Turn < Turns; ++Turn)
	{
		const int32 Before = World.GetEntities().GetPersonCount();
		const bool bAsk = ReplayPath.IsEmpty() && Turn >= Turns - LLMTurns;
		World.bHoldRuleAI = bHoldRules || bAsk || !ReplayPath.IsEmpty();
		if (bAutopilot) { XWAutopilot::RunTurn(World); }
		World.AdvanceTurn();
		if (World.bRuleAIPending && !ReplayPath.IsEmpty())   // 重放：答案从回放日志读，不问大模型
		{
			FRuleSkip Skip;
			int32 LineTurn = 0;
			FString Error;
			if (const FString* Line = ReplaySkips.Find(World.GetCurrentTurn())) { XWReplay::SkipFromJson(World, *Line, LineTurn, Skip, Error); }
			World.RunHeldRules(Skip);
		}
		else if (World.bRuleAIPending)
		{
			FRuleSkip Full;   // 「先停再补」不问时是空的：长跑不变
			if (bAsk)
			{
				ModelDesk.WaitBlocking(XWLLM::GetConfig().WaitBudgetSeconds);   // 上回合末提前问的（L8b-2）
				ModelDesk.Fill(Full, World.GetCurrentTurn());
				ReplayRecord += XWReplay::SkipToJson(World, World.GetCurrentTurn(), Full) + TEXT("\n");
			}
			World.RunHeldRules(Full);
		}
		if (ReplayPath.IsEmpty() && Turn + 1 >= Turns - LLMTurns && LLMTurns > 0) { ModelDesk.AskAhead(World); ModelDesk.WriteMemorials(World); }   // 下一回合要真问：提前问（L8b-2）；托管长跑的犹格文明有奏章，交模型改写（L8b-4）
		TotalBorn += FMath::Max(0, World.GetEntities().GetPersonCount() - Before);
		XWSimStats::OnTurnEnd(World);
		SaveSnapshotIfDue(World, Config);   // 数值统一调 T1
		if (World.bGameOver) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Turn %d: the protagonist died, game over"), World.GetCurrentTurn()); break; }   // 无头没有犹格文明，走不到（A-2b）
	}

	// --- ⭐⭐ 读数 ---
	//
	//   ⚠️ 这一段是这条命令**存在的全部理由** —— ⭐ 跑完不打读数，
	//      与没跑过没有区别。

	// 亚当在哪
	{
		const FPerson* Adam = World.GetEntities().FindPerson(World.Adam);
		if (Adam)
		{
			const FTile& Tile = World.GetMap().GetTile(Adam->TileIndex);
			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] Adam: tile %d (%d, %d) | terrain %d | ocean %s | water %s | movement %.0f"),
				Adam->TileIndex,
				Adam->TileIndex % World.GetGrid().GetWidth(),
				Adam->TileIndex / World.GetGrid().GetWidth(),
				(int32)Tile.Terrain,
				Tile.Terrain == ETerrainType::Ocean ? TEXT("yes") : TEXT("NO"),
				Tile.IsWater() ? TEXT("yes") : TEXT("NO"),
				Adam->MaxMovement);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[XW.Sim] Adam does not exist; he was not born."));
		}
	}

	// ⭐ 人散得开不开 —— ⚠️ 「投放到世界各处」成不成立就看这个
	{
		TSet<int32> Tiles;
		int32 OnMap = 0;

		World.GetEntities().ForEachPerson(
			[&](FPersonHandle, const FPerson& Person)
			{
				if (!Person.IsOnMap() || Person.TileIndex == INDEX_NONE || Person.IsMonster()) { return; }   // 怪物另算（d4-a）
				++OnMap;
				Tiles.Add(Person.TileIndex);
			});

		UE_LOG(LogTemp, Display,
			TEXT("[XW.Sim] Ran %d turns | %d people on the map on %d distinct tiles | %d added in total"),
			Turns, OnMap, Tiles.Num(), TotalBorn);
	}

	// --- ⭐⭐ 资源投放读数（2026-09-21）---
	//
	//   ⚠️⚠️ 这一行防的是一个**静默**的坑：`WorldContentPasses.cpp` 里的
	//      `ClassDensity[]` 按 `EResourceClass::Num` **定长** ——
	//      ⭐ 往枚举里加一类而忘了往数组里加一行，**不会编译错**，
	//      ⭐⭐ 只会让那一类**一个点位都不投放**，而且没有任何地方会报出来。
	//
	//   ⭐ 加奇珍（2026-09-21）时就差点踩上，⚠️ 于是把每一类的数目打出来：
	//      只要哪一类是 0，一眼就看得见。
	{
		int32 ByClass[(int32)EResourceClass::Num] = {};
		const FWorldMap& Map = World.GetMap();
		for (int32 Index = 0; Index < Map.GetTileCount(); ++Index)
		{
			const FResourceId ResourceId = Map.GetTile(Index).Resource;
			if (!ResourceId.IsValid()) { continue; }
			if (const FResourceDefinition* Def = XWResources::Find(ResourceId))
			{
				++ByClass[(int32)Def->Class];
			}
		}
		UE_LOG(LogTemp, Display,
			TEXT("[XW.Sim] Resources | bonus %d | appeasement %d | strategic %d | luxury %d"),
			ByClass[(int32)EResourceClass::Bonus],
			ByClass[(int32)EResourceClass::Appeasement],
			ByClass[(int32)EResourceClass::Strategic],
			ByClass[(int32)EResourceClass::Luxury]);
	}

	// --- ⭐⭐ 理性守恒审计---
	//
	//   ⚠️⚠️ 这一行是这条命令第二个存在理由。
	//      ⭐ `XW.Core.ReasonConservation` 走的是**直开局**，
	//      而直开局**不把任何文明绑到犹格上** ——
	//      ⭐⭐ 而犹格的理性**就是那个池子**、审计是跳过他的。
	//      ⚠️ 所以那条测试绿，**证明不了“有文明信犹格时账还对不对”**。
	//      ⭐ 真开局里 AI 会把犹格抢走，正好是那个局面。
	{
		const float Error = World.GetReasonPool().AuditConservation(
			World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);

		// ⚠️ 阈值照搬 `XW.Core.ReasonConservation` 的 0.5 ——
		//    ⭐ 上百回合的浮点累加会有零头，
		//    ⭐⭐ 而真正的漏账是几十上百的量级。
		if (Error < 0.5f)
		{
			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] Reason conservation holds: error %.4f"), Error);
		}
		else
		{
			UE_LOG(LogTemp, Error,
				TEXT("[XW.Sim] REASON CONSERVATION BROKEN: error %.4f. Check whether a civilization is bound to Yog."), Error);
		}
	}
	// 进各时代的年份（数值统一调 T3 的多种子汇总读；-1 = 没进；前缀不是 [XW.Sim]，不进基线比对）
	for (int32 E = 1; E < (int32)EEra::Num; ++E)
	{
		UE_LOG(LogTemp, Display, TEXT("[XW.Era] %s entered turn %d"), GetEraId((EEra)E), World.Era.EnteredTurn[E]);
	}

	// --- ⭐⭐ 犹格的清醒度（2026-09-20，🔗 旧 H-54 / Q-032）---
	//
	//   ⚠️⚠️ 这条读数**专门盯一件事**：犹格的理性有没有跟上池子。
	//      ⭐ 他的 `Reason` 是池余额的一份镜像（`SyncPlayerGodReason`），
	//         ⚠️ 同步一旦掉了，清醒度会变成 `0 / 9000 = 0` ——
	//         ⭐⭐ 而那**不会报任何错**，只是玩家自己的神悄悄变成了嘶吼的旧日。
	//
	//   ⭐ 顺便它就是「文明越繁盛，犹格越疯」那条曲线的读数：
	//      ⚠️ 比值跌破 1.0 = 玩家的神跌出古神。
	{
		TArray<FGodHandle> AllGods;
		World.GetGods().GetAllGods(AllGods);

		for (FGodHandle Handle : AllGods)
		{
			const FGod* God = World.GetGods().Find(Handle);
			if (!God || !God->bIsPlayerGod) { continue; }

			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] Yog: reason %.0f (= pool balance) | divinity %.0f | above sanity line %.0f%s"),
				God->Reason, God->Divinity, God->Reason - XWParams::Get<FReasonPoolParams>().SanityLine,
				!God->IsLucid(XWParams::Get<FReasonPoolParams>().SanityLine)
					? TEXT("  BELOW THE SANITY LINE: Yog has lost his mind")
					: TEXT(""));
		}
	}

	// --- ⭐ 哪些神被信奉了 ---
	{
		TArray<FGodHandle> AllGods;
		World.GetGods().GetAllGods(AllGods);

		for (FGodHandle Handle : AllGods)
		{
			const FGod* God = World.GetGods().Find(Handle);
			if (!God || !God->PrimaryBeliever.IsSet()) { continue; }

			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] Worshipped: %s%s | reason %.0f | divinity %.0f"),
				*God->Name,
				God->bIsPlayerGod ? TEXT(" (player god)") : TEXT(""),
				God->Reason, God->Divinity);
		}
	}

	// --- ⭐⭐ 逐文明明细 —— ⚠️ 只报个总数等于什么都没说 ---
	//
	//   ⚠️ 用户 2026-09-20 问「文明 4 / 城 4 究竟是个什么」——
	//      ⭐ 一个总数回答不了“谁信什么神、有多少人、城在哪儿”。
	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		for (FCivilizationHandle CivHandle : Civs)
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
			if (!Civ) { continue; }

			const FGod* God = World.GetGods().Find(Civ->PrimaryGod);

			// 这个文明有几个人（分成地图上 / 城里）
			int32 OnMapCount = 0;
			int32 InCityCount = 0;
			World.GetEntities().ForEachPerson(
				[&](FPersonHandle, const FPerson& Person)
				{
					if (Person.Civilization != CivHandle) { return; }
					if (Person.IsOnMap()) { ++OnMapCount; } else { ++InCityCount; }
				});

			TArray<FCityHandle> CityHandles;
			World.GetCities().GetCitiesOf(CivHandle, CityHandles);

			FString CityText;
			for (FCityHandle CityHandle : CityHandles)
			{
				const FCity* City = World.GetCities().Find(CityHandle);
				if (!City) { continue; }

				// 民心读数（1e-1）：民心、档位、立场与心境的贡献、设施来源 / 需要
				const FCitySerenity Serenity =
					XWSerenity::ComputeCitySerenity(CityHandle, World);
				const FCityMorale Morale = XWSerenity::ComputeCityMorale(CityHandle, World);

				// ⭐ 城主读数（Q-064）—— ⚠️ 空缺是合法状态，要能一眼看出来
				const FPerson* Governor =
					World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *City));

				CityText += FString::Printf(
					TEXT("%s%s(pop %d @ %d,%d | morale %.1f %s stances %+.1f moods %+.1f amenities %.0f/%.0f | lord %s)"),
					CityText.IsEmpty() ? TEXT("") : TEXT(" "),
					*City->Name, City->GetPopulation(),
					City->CenterTile % World.GetGrid().GetWidth(),
					City->CenterTile / World.GetGrid().GetWidth(),
					Morale.Value, GetSerenityLevelId(Morale.Level), Morale.FromStances, Morale.FromMoods,
					Serenity.GetTotal(), Serenity.Required,
					Governor ? *Governor->Name
						: (XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity)
							? TEXT("VACANT") : TEXT("(no governor before Code of Laws)")));

				// 倒戈读数（重做落地 1e-2b）：票最多的外国与票占比、本国照料（每年认同 +几）
				const FDefectionPoll Poll = XWLoyalty::Poll(CityHandle, World);
				const FCivilization* LeaningTo = World.GetEntities().FindCivilization(Poll.LeaningTo);
				const FCityCare Care = XWLoyalty::GetCityCare(CityHandle, World);
				const FCityGarrison Garrison = XWLoyalty::GetGarrison(CityHandle, World);   // 驻军与抵抗（1e-2c）
				CityText += FString::Printf(TEXT("(defect %.0f%%%s%s | care%+.1f | leaning %d resisting %d garrison %.1f)"),
					Poll.Share * 100.0f, LeaningTo ? TEXT(" to ") : TEXT(""), LeaningTo ? *LeaningTo->Name : TEXT(""), Care.GetTotal(),
					Garrison.Leaning, Garrison.Resisters, Garrison.Strength);
			}

			// ⭐ 体制读数（5b：没有政体 = 律令前，还不能建第二座城）
			const FRegimeDef* Polity = XWRegime::GetCurrent(World, CivHandle, ERegimeKind::Polity);

			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] Civilization %s | believes %s%s | polity %s%s | people %d (in cities %d / on map %d) | cities: %s"),
				*Civ->Name,
				God ? *God->Name : TEXT("NO GOD"),
				(God && God->bIsPlayerGod) ? TEXT(" (player god)") : TEXT(""),
				Polity ? *Polity->Id.ToString() : TEXT("none"),
				Polity ? TEXT("") : TEXT(" (before Code of Laws, no second city)"),
				OnMapCount + InCityCount, InCityCount, OnMapCount,
				CityText.IsEmpty() ? TEXT("none") : *CityText);
		}

		// ⭐ 还在漫游的（没文明、不算亚当）
		{
			int32 Wandering = 0;
			int32 Believers = 0;
			int32 Whispered = 0;   // ⭐ XY-6：被呓语影响过、还没信的（这些人在朝核心区走）
			int32 Founders = 0;    // ⭐ XY-7：正在赶去城址的开国者
			int32 Heading = 0;     // ⭐ XY-9：看见了城、正往城境走
			int32 Queued = 0;      // ⭐ XY-9：已入队、不在地图上
			int32 Monsters = 0;    // ER-6-11d d4：中立怪物
			World.GetEntities().ForEachPerson(
				[&](FPersonHandle Handle, const FPerson& Person)
				{
					if (Handle == World.Adam) { return; }
					if (Person.Civilization.IsSet()) { return; }
					if (Person.IsMonster()) { ++Monsters; return; }   // 怪物不是人（d4-a）
					++Wandering;
					if (Person.FounderSite != INDEX_NONE) { ++Founders; }
					if (Person.MainGod.IsSet()) { ++Believers; }
				});

			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] Unaffiliated people %d (believers without a state %d | touched by murmurs, not yet believing %d | founders on the way %d | heading to a city %d | queueing %d) | Adam not counted"),
				Wandering, Believers, Whispered, Founders, Heading, Queued);
			UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Monsters %d"), Monsters);
		}
	}

	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		UE_LOG(LogTemp, Display,
			TEXT("[XW.Sim] Birth pool left %d | reason pool %.0f | civilizations %d | cities %d"),
			World.GetBirthPoolRemaining(),
			World.GetReasonPool().GetAvailable(),
			Civs.Num(),
			World.GetCities().Num());

		// 规则兜底的统计（AI 第 c 步）：放在「商路」那行之前——长跑脚本看到商路那行就收工
		TArray<FString> RuleLines;
		XWRules::DescribeStats(World, RuleLines);
		for (const FString& Line : RuleLines) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] %s"), *Line); }

		// 编年史各类几条（编年史重构 C1）：前缀不是 [XW.Sim]，不进长跑基线的比较
		{
			TArray<FString> Parts;
			for (int32 K = 0; K < (int32)EChronicleKind::Num; ++K)
			{
				const int32 N = World.GetChronicle().CountOf((EChronicleKind)K);
				if (N > 0) { Parts.Add(FString::Printf(TEXT("%s %d"), GetChronicleKindName((EChronicleKind)K), N)); }
			}
			UE_LOG(LogTemp, Display, TEXT("[XW.Chronicle] %d entries: %s"), World.GetChronicle().Num(), *FString::Join(Parts, TEXT(", ")));
		}

		// 神注视（重做落地 3c-2a）：前缀不是 [XW.Sim]，不进长跑基线的比较
		{
			TArray<FString> GazeLines;
			XWGaze::DescribeStats(World, GazeLines);
			for (const FString& Line : GazeLines) { UE_LOG(LogTemp, Display, TEXT("[XW.Gaze] %s"), *Line); }
		}

		// 重放（g7）：真问的那局写下回放日志和指令日志；照回放日志重跑的那局和旁边的指令日志逐条比对
		if (!RecordBase.IsEmpty())
		{
			FString CommandLines;
			for (const FCommandLogEntry& E : World.CommandLog) { CommandLines += XWCommand::LogEntryToJson(E) + TEXT("\n"); }
			FFileHelper::SaveStringToFile(ReplayRecord, *(RecordBase + TEXT(".replay.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			FFileHelper::SaveStringToFile(CommandLines, *(RecordBase + TEXT(".jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		if (!ReplayPath.IsEmpty())
		{
			FString Expected = ReplayPath;
			Expected.RemoveFromEnd(TEXT(".replay.jsonl"));
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *(Expected + TEXT(".jsonl")));
			Lines.RemoveAll([](const FString& L) { return L.TrimStartAndEnd().IsEmpty(); });
			int32 Diff = INDEX_NONE;
			for (int32 I = 0; I < FMath::Max(Lines.Num(), World.CommandLog.Num()); ++I)
			{
				const FString Got = World.CommandLog.IsValidIndex(I) ? XWReplay::NormalizeLogLine(XWCommand::LogEntryToJson(World.CommandLog[I])) : FString();
				const FString Want = Lines.IsValidIndex(I) ? XWReplay::NormalizeLogLine(Lines[I]) : FString();
				if (Got != Want) { Diff = I; UE_LOG(LogTemp, Display, TEXT("[XW.Sim]   original: %s\n[XW.Sim]   replayed: %s"), *Want, *Got); break; }
			}
			if (Diff == INDEX_NONE) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Replay: command log matches one by one (%d)"), Lines.Num()); }
			else { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Replay: mismatch from command %d (original %d, replayed %d)"), Diff + 1, Lines.Num(), World.CommandLog.Num()); }
		}

		// 剧情的解释（A-3a 验证用）：放在「商路」那行之前，等着这行的脚本才看得到；不开就什么都不打
		if (const FString StoryIds = CVarSimStoryWhy.GetValueOnGameThread(); !StoryIds.IsEmpty())
		{
			TArray<FString> Ids;
			StoryIds.ParseIntoArray(Ids, TEXT(","));
			if (StoryIds == TEXT("All")) { Ids.Reset(); for (const FStoryDef& S : XWStory::GetStories()) { Ids.Add(S.Id); } }
			for (const FString& Id : Ids)
			{
				const FStoryDef* Story = XWStory::FindStory(Id.TrimStartAndEnd());
				if (!Story) { UE_LOG(LogTemp, Display, TEXT("[XW.Story] No story %s"), *Id); continue; }
				TArray<FString> Lines;
				XWStory::Explain(World, *Story, FPersonHandle(), Lines);
				for (const FString& Line : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Story] %s"), *Line); }
			}
			TArray<FPersonHandle> People;
			World.GetEntities().GetAllPeople(People);
			if (People.Num() > 0)
			{
				TArray<FString> Lines;
				XWStory::ListRoles(World, People[0], Lines);
				for (const FString& Line : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Story] %s"), *Line); }
			}
			{
				TArray<FString> Records;   // 碎片剧情的记录（A-3f1）
				XWStoryEngine::DescribeRecords(World, 30, Records);
				for (const FString& Line : Records) { UE_LOG(LogTemp, Display, TEXT("[XW.Story] %s"), *Line); }
				TArray<FString> Lines;   // 经历账本的分布（A-3e），再把段最多的那个人的账本整本打出来
				XWExperience::DescribeWorld(World, Lines);
				FPersonHandle Richest;
				int32 Most = 0;
				World.GetEntities().ForEachPerson([&Richest, &Most](FPersonHandle H, const FPerson& P) { if (P.Experiences.Segments.Num() > Most) { Most = P.Experiences.Segments.Num(); Richest = H; } });
				if (Richest.IsSet()) { XWExperience::Describe(World, Richest, Lines); }
				for (const FString& Line : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Story] %s"), *Line); }
			}
		}

		// ⭐ 2026-09-26：商路系统本身不打日志，长跑里一度被误判成「一条没开」—— 这里补一行读数
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Oracles: dealt %d, fulfilled %d, expired %d, backlash %d"), World.GetChronicle().CountOf(EChronicleKind::OracleDealt),   // 玩家介入 D-3b / D-3c
			World.GetChronicle().CountOf(EChronicleKind::OracleFulfilled), World.GetChronicle().CountOf(EChronicleKind::OracleExpired), World.GetChronicle().CountOf(EChronicleKind::OracleBacklash));
		{   // 角色词条分布（2.0 落地 B3-9）：单独一个前缀，不进 [XW.Sim] 的逐行比对
			TArray<FString> Lines;
			XWPersonaTags::DescribeWorld(World, Lines);
			for (const FString& Line : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Persona] %s"), *Line); }
		}
		XWSimStats::PrintSummary(World);   // 放在「商路」那行之前：长跑脚本看到那行就收（L8c1）
		XWAutopilot::Report(World);   // 主角托管长跑（L8c5b）：[XW.Auto] 一段
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] Trade routes %d"), World.TradeRoutes.Num());

		// 性格诊断（重做落地 0c）：前 N 个活人的类型、功能栈、八维与给大模型的那段性格；只读，不联网
		if (const int32 ProbeCount = CVarSimPersonalityProbe.GetValueOnGameThread(); ProbeCount > 0)
		{
			int32 Shown = 0;
			World.GetEntities().ForEachPerson([&Shown, ProbeCount](FPersonHandle, const FPerson& P)
			{
				if (Shown >= ProbeCount || P.IsMonster()) { return; }
				++Shown;
				FString Scores;
				for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F)
				{
					Scores += FString::Printf(TEXT("%s%s %.0f"), F > 0 ? TEXT(" ") : TEXT(""), GetCognitiveFunctionId((ECognitiveFunction)F), P.Personality.Functions[F]);
				}
				UE_LOG(LogTemp, Display, TEXT("[XW.Personality] %s | %s | %s"), *P.Name, *P.Personality.GetLetters(), *Scores);
				UE_LOG(LogTemp, Display, TEXT("[XW.Personality]   %s"), *XWPersonality::DescribeForPrompt(P.Personality));
			});
		}

		// 关系网络诊断（重做落地 1b）：总量、各身份几对、各种数值的平均；再打前 N 个活人的关系簿。只读
		if (const int32 NetProbe = CVarSimNetworkProbe.GetValueOnGameThread(); NetProbe > 0)
		{
			TArray<FString> Lines;
			XWBonds::DescribeWorld(World, Lines);
			TArray<FString> Mismatch;
			const int32 BadBelief = XWStances::CountBeliefMismatches(World, Mismatch);   // 主信缓存 MainGod 与信仰度是否一致（应当永远是 0）
			Lines.Add(FString::Printf(TEXT("Belief by faith vs MainGod: %d mismatches"), BadBelief));
			Lines.Append(Mismatch);
			{
				// 认同的去向与来源（重做落地 1e-2）：对别国的认同有几条、最高多少；各事由写过的人数
				int32 Foreign = 0;
				float ForeignMax = 0.0f;
				TMap<FName, int32> ByReason;
				const FName Identity(TEXT("Identification"));
				World.GetEntities().ForEachPerson([&World, &Foreign, &ForeignMax, &ByReason, &Identity](FPersonHandle H, const FPerson& P)
				{
					const FRelationBook* Book = P.IsMonster() ? nullptr : XWNetwork::FindBook(World, FNetNode::Of(H));
					if (!Book) { return; }
					for (const FRelationTie& Tie : Book->Ties)
					{
						if (Tie.Target.Kind != ENetNodeKind::Civilization) { continue; }
						const float V = Tie.Get(Identity);
						if (Tie.Target.AsCivilization() != P.Civilization && V > 0.0f) { ++Foreign; ForeignMax = FMath::Max(ForeignMax, V); }
						for (const FRelationSource& S : Tie.Recent) { if (S.Kind == Identity) { ++ByReason.FindOrAdd(S.Reason); } }
					}
				});
				ByReason.KeySort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
				FString Reasons;
				for (const TPair<FName, int32>& R : ByReason) { Reasons += FString::Printf(TEXT(" %s %d"), *R.Key.ToString(), R.Value); }
				Lines.Add(FString::Printf(TEXT("Identification toward other civilizations: %d (max %.1f) | sources:%s"), Foreign, ForeignMax, *Reasons));
			}
			int32 Shown = 0;
			World.GetEntities().ForEachPerson([&World, &Lines, &Shown, NetProbe](FPersonHandle H, const FPerson& P)
			{
				if (Shown >= NetProbe || P.IsMonster()) { return; }
				++Shown;
				XWNetwork::Describe(World, FNetNode::Of(H), Lines);
			});
			for (const FString& Line : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Network] %s"), *Line); }
		}

		// 城持有诊断（第一版落地 L4）：只读
		if (CVarSimLedgerProbe.GetValueOnGameThread() > 0)
		{
			int32 Last = 0;
			XWHoldings::ForEachEntry(World, [&Last](const FLedgerEntry& E) { Last = FMath::Max(Last, E.Year); });
			for (int32 Y = Last - 2; Y < Last; ++Y)
			{
				TArray<FString> Lines;
				XWHoldings::DescribeCities(World, Y, Lines);
				for (const FString& Line : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.LedgerCity] %s"), *Line); }
			}
		}

		// 建筑岗位诊断（3d-4）：只读
		if (CVarSimPostsProbe.GetValueOnGameThread() > 0)
		{
			TArray<FString> PostLines;
			XWBuildingPosts::Describe(World, PostLines);
			for (const FString& Line : PostLines) { UE_LOG(LogTemp, Display, TEXT("[XW.Posts] %s"), *Line); }
		}

		// 外交诊断（玩家介入 E-4c）：第一个认识别国的文明看到的各国一行，对其中第一国的关系、情报、盟约、最近的事与外交指令能不能下；
		// C3 第 26 步起不经旧外交面板，直接读规则层（观察、关系值、指令检查）；只读，不改世界
		if (CVarSimDiploProbe.GetValueOnGameThread() > 0)
		{
			TArray<FCivilizationHandle> ProbeCivs;
			World.GetEntities().GetAllCivilizations(ProbeCivs);
			FCivObservation ProbeObs;
			int32 Viewer = 0;   // 挑第一个认识别国的文明
			for (; Viewer < ProbeCivs.Num(); ++Viewer)
			{
				ProbeObs = XWObserve::ObserveCivilization(World, ProbeCivs[Viewer]);
				ProbeObs.Others.RemoveAll([&World](const FObservedCiv& O) { return World.GetEntities().FindCivilization(O.Handle) == nullptr; });
				if (ProbeObs.Others.Num() > 0) { break; }
			}
			if (ProbeCivs.IsValidIndex(Viewer))
			{
				const FCivilizationHandle ViewerCiv = ProbeCivs[Viewer];
				const FCivilization* V = World.GetEntities().FindCivilization(ViewerCiv);
				const FDiplomacyParams& DP = World.DiplomacyParams;
				auto KingName = [&World](FCivilizationHandle Civ) -> FString
				{
					const FPerson* King = World.GetEntities().FindPerson(World.GetKingOf(Civ));
					return King ? King->Name : FString(TEXT("vacant"));
				};
				auto Initial = [&World](FCivilizationHandle Civ) -> FString
				{
					const FPerson* King = World.GetEntities().FindPerson(World.GetKingOf(Civ));
					const FCivilization* C = World.GetEntities().FindCivilization(Civ);
					const FString Name = King ? King->Name : C ? C->Name : FString();
					return Name.IsEmpty() ? FString(TEXT("?")) : Name.Left(1);
				};
				UE_LOG(LogTemp, Display, TEXT("[XW.Diplo] %s leader strip: %d"), V ? *V->Name : TEXT("?"), ProbeObs.Others.Num());
				for (const FObservedCiv& O : ProbeObs.Others)
				{
					const FCivilization* C = World.GetEntities().FindCivilization(O.Handle);
					FDealOffer PendingOffer;
					const bool bPending = O.bTheyOfferPeace || XWDiplomacy::FindDealOffer(World, O.Handle, ViewerCiv, PendingOffer);
					const FString Tip = FString::Printf(TEXT("%s | king %s | %s | opinion %+.0f (%s)%s"), *C->Name, *KingName(O.Handle), GetDiplomaticStateName((EDiplomaticState)O.State),
						O.MyOpinion.Total, XWDiplomacy::GetOpinionLevelName(World, O.MyOpinion.Total), bPending ? TEXT(" | pending offer") : TEXT(""));
					UE_LOG(LogTemp, Display, TEXT("[XW.Diplo]   %s (initial %s)"), *Tip, *Initial(O.Handle));
				}

				// 对第一国：照旧面板的各行
				const FObservedCiv& O = ProbeObs.Others[0];
				const FCivilizationHandle Target = O.Handle;
				const FCivilization* Them = World.GetEntities().FindCivilization(Target);
				const FGod* God = World.GetGods().Find(World.FindGodOf(Target));
				const EDiplomaticState State = XWRelations::GetState(World, ViewerCiv, Target);
				TArray<FString> Rows;
				const FString Truce = O.TruceUntil != INDEX_NONE ? FString::Printf(TEXT(", truce %d turns"), FMath::Max(0, O.TruceUntil - World.GetCurrentTurn())) : FString();
				Rows.Add(FString::Printf(TEXT("%s | king %s, god %s, %s%s"), *Them->Name, *KingName(Target), God ? *God->Name : TEXT("none"), GetDiplomaticStateName(State), *Truce));
				auto OpinionRow = [&World](const TCHAR* Who, const FOpinionBreakdown& B)
				{
					TArray<FString> Parts;
					if (B.Goodwill >= 0.5f) { Parts.Add(FString::Printf(TEXT("goodwill %+.0f"), B.Goodwill)); }
					if (B.Grievance >= 0.5f) { Parts.Add(FString::Printf(TEXT("grievance %+.0f"), -B.Grievance)); }
					for (int32 I = 0; I < (int32)EOpinionSource::Num; ++I)
					{
						if (FMath::Abs(B.Contributions[I]) >= 0.5f) { Parts.Add(FString::Printf(TEXT("%s %+.0f"), GetOpinionSourceName((EOpinionSource)I), B.Contributions[I])); }
					}
					return FString::Printf(TEXT("%s %+.0f (%s)%s"), Who, B.Total, XWDiplomacy::GetOpinionLevelName(World, B.Total), Parts.Num() > 0 ? *(TEXT(": ") + FString::Join(Parts, TEXT(" / "))) : TEXT(""));
				};
				Rows.Add(OpinionRow(TEXT("they to us"), XWDiplomacy::ComputeOpinion(World, Target, ViewerCiv)));
				Rows.Add(OpinionRow(TEXT("us to them"), XWDiplomacy::ComputeOpinion(World, ViewerCiv, Target)));
				Rows.Add(FString::Printf(TEXT("intel %s"), GetIntelLayerName(XWDiplomacy::GetIntelLevel(World, ViewerCiv, Target))));
				Rows.Add(FString::Printf(TEXT("faith friction ours %.1f, theirs %.1f (guard line %.0f, holy war line %.0f)"),
					XWDiplomacy::GetFaithFriction(World, ViewerCiv, Target), XWDiplomacy::GetFaithFriction(World, Target, ViewerCiv), DP.FrictionGuardLine, DP.FrictionHolyWarLine));
				Rows.Add(FString::Printf(TEXT("delegation sent %s, received %s, trade route %s"), O.bDelegationSent ? TEXT("yes") : TEXT("no"), O.bDelegationReceived ? TEXT("yes") : TEXT("no"), O.bTradeRoute ? TEXT("yes") : TEXT("no")));
				{
					TArray<FString> Pacts;
					if (XWPacts::AreAllies(World, ViewerCiv, Target)) { Pacts.Add(TEXT("allies")); }
					if (XWPacts::GetSuzerain(World, Target) == ViewerCiv) { Pacts.Add(TEXT("our vassal")); }
					if (XWPacts::GetSuzerain(World, ViewerCiv) == Target) { Pacts.Add(TEXT("our suzerain")); }
					if (XWPacts::IsEmbargoed(World, ViewerCiv, Target)) { Pacts.Add(TEXT("embargo")); }
					if (XWNetwork::GetCount(World, FNetNode::Of(ViewerCiv), FNetNode::Of(Target), TEXT("PactMarket")) > World.GetCurrentTurn()) { Pacts.Add(TEXT("open market")); }
					if (const int32 Owed = XWNetwork::GetCount(World, FNetNode::Of(ViewerCiv), FNetNode::Of(Target), TEXT("LoanOwed")); Owed > 0) { Pacts.Add(FString::Printf(TEXT("loan owed %d gold"), Owed)); }
					for (const FWarRecord* War : { XWPacts::FindWar(World, ViewerCiv, Target), XWPacts::FindWar(World, Target, ViewerCiv) })
					{
						if (!War || War->Kind >= (uint8)EWarGoalKind::Num) { continue; }
						Pacts.Add(FString::Printf(TEXT("%s war goal %s, score %d"), War->By == ViewerCiv ? TEXT("our") : TEXT("their"), GetWarGoalKindId((EWarGoalKind)War->Kind), FMath::RoundToInt(XWPacts::GetWarScore(World, War->By, War->Target))));
					}
					if (Pacts.Num() > 0) { Rows.Add(TEXT("pacts: ") + FString::Join(Pacts, TEXT(", "))); }
				}
				const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();   // 最近的事：编年史里两国之间的
				for (int32 I = Entries.Num() - 1, Shown = 0; I >= 0 && Shown < 5; --I)
				{
					const FChronicleEntry& E = Entries[I];
					if ((E.Civ == Target && E.OtherCiv == ViewerCiv) || (E.Civ == ViewerCiv && E.OtherCiv == Target))
					{
						Rows.Add(FString::Printf(TEXT("recent: turn %d %s"), E.Turn, *XWChronicle::Describe(E)));
						++Shown;
					}
				}
				// 外交指令：关系不对、对方没提的不列，其余问指令层；三种宣战要先确认
				int32 Button = 0;
				auto Order = [&World, &Rows, ViewerCiv, Target](ECommandVerb Verb, int32 Index, const TCHAR* Group, bool bHideWrongState, bool bConfirm) -> bool
				{
					FXWCommand C;
					C.Verb = Verb;
					C.Issuer = World.GetKingOf(ViewerCiv);
					C.Source = ECommandSource::Player;
					C.TargetCiv = Target;
					const FCommandResult R = XWCommand::Check(World, C);
					if (!R.bOk && bHideWrongState && (R.Code == TEXT("WrongState") || R.Code == TEXT("NoOffer"))) { return false; }
					Rows.Add(FString::Printf(TEXT("%s (%d) %s%s%s"), Group, Index, GetCommandVerbName(Verb), R.bOk ? TEXT(" | on") : *FString::Printf(TEXT(" | off: %s %s"), *R.Code, *R.Text), bConfirm ? TEXT(" | confirm first") : TEXT("")));
					return true;
				};
				for (const ECommandVerb Verb : { ECommandVerb::Guard, ECommandVerb::LiftGuard, ECommandVerb::FormalWar, ECommandVerb::SurpriseWar, ECommandVerb::HolyWar, ECommandVerb::ProposePeace, ECommandVerb::SendDelegation })
				{
					const bool bWar = Verb == ECommandVerb::FormalWar || Verb == ECommandVerb::SurpriseWar || Verb == ECommandVerb::HolyWar;
					if (Order(Verb, Button, TEXT("button"), true, bWar)) { ++Button; }
				}
				{
					// 交易、索要：没有商路的不能；索要还要关系值到敌视
					const bool bRoute = XWDiplomacy::HasTradeRouteBetween(World, ViewerCiv, Target);
					const float Opinion = XWDiplomacy::GetOpinion(World, ViewerCiv, Target);
					Rows.Add(FString::Printf(TEXT("button (%d) deal%s"), Button++, bRoute ? TEXT(" | on") : TEXT(" | off: no trade route")));
					const FString DemandWhy = !bRoute ? FString(TEXT("no trade route")) : FString::Printf(TEXT("opinion %.0f above the hostile line %.0f"), Opinion, DP.OpinionHostileLine);
					Rows.Add(FString::Printf(TEXT("button (%d) demand%s"), Button++, bRoute && Opinion <= DP.OpinionHostileLine ? TEXT(" | on") : *(TEXT(" | off: ") + DemandWhy)));
				}
				if (O.bTheyOfferPeace)   // 它的议和提议
				{
					Order(ECommandVerb::AcceptPeace, 100, TEXT("peace"), false, false);
					Order(ECommandVerb::RejectPeace, 101, TEXT("peace"), false, false);
				}
				FDealOffer TheirOffer;   // 它的交易提议：清单与我的估价
				if (XWDiplomacy::FindDealOffer(World, Target, ViewerCiv, TheirOffer))
				{
					TArray<FString> G, W;
					for (const FDealItem& D : TheirOffer.Gives) { G.Add(XWDiplomacy::DescribeDealItem(World, D)); }
					for (const FDealItem& D : TheirOffer.Wants) { W.Add(XWDiplomacy::DescribeDealItem(World, D)); }
					Rows.Add(FString::Printf(TEXT("deal: incoming %s (turn %d)"), TheirOffer.bDemand ? TEXT("demand") : TEXT("deal"), TheirOffer.Turn));
					if (!TheirOffer.bDemand) { Rows.Add(TEXT("deal: they give ") + (G.Num() > 0 ? FString::Join(G, TEXT(", ")) : FString(TEXT("nothing")))); }
					Rows.Add(TEXT("deal: they want ") + (W.Num() > 0 ? FString::Join(W, TEXT(", ")) : FString(TEXT("nothing"))));
					const FDealValuation DV = XWDiplomacy::EvaluateDeal(World, ViewerCiv, Target, TheirOffer.Gives, TheirOffer.Wants, false);
					Rows.Add(FString::Printf(TEXT("deal: value received %.0f, given %.0f (%s %.0f)"), DV.Received, DV.Given, DV.Received >= DV.Given ? TEXT("gain") : TEXT("loss"), FMath::Abs(DV.Received - DV.Given)));
					Rows.Add(TEXT("deal (200) view deal | on"));
				}
				for (const FString& R : Rows) { UE_LOG(LogTemp, Display, TEXT("[XW.Diplo] %s"), *R); }
			}
		}

		// 交易估价诊断（玩家介入 E-4a）：挑第一对有商路的文明，打出几份交易的估价、当场答复、还价；用 [XW.Deal]，不进长跑读数
		if (CVarSimDealProbe.GetValueOnGameThread() > 0)
		{
			TArray<FCivilizationHandle> DealCivs;
			World.GetEntities().GetAllCivilizations(DealCivs);
			FCivilizationHandle A, B;
			bool bFoundLux = false;
			for (int32 I = 0; I < DealCivs.Num() && !bFoundLux; ++I)
			{
				for (int32 J = 0; J < DealCivs.Num(); ++J)
				{
					if (I == J || !XWDiplomacy::HasTradeRouteBetween(World, DealCivs[I], DealCivs[J])) { continue; }
					const FCivilization* Owner = World.GetEntities().FindCivilization(DealCivs[J]);   // 挑对方手里有奇珍的一对
					bool bLux = false;
					for (const TPair<FName, float>& S : Owner->ResourceStockpile) { const FResourceDefinition* R = XWResources::Find(S.Key); bLux |= R && R->Class == EResourceClass::Luxury && S.Value >= 1.0f; }
					if (bLux || !A.IsSet()) { A = DealCivs[I]; B = DealCivs[J]; }
					if (bLux) { bFoundLux = true; break; }
				}
			}
			const FCivilization* CA = World.GetEntities().FindCivilization(A);
			const FCivilization* CB = World.GetEntities().FindCivilization(B);
			if (!CA || !CB) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal] No two civilizations with a trade route")); }
			else
			{
				UE_LOG(LogTemp, Display, TEXT("[XW.Deal] %s proposes to %s; their opinion of it %.0f; %s gold %.0f"), *CA->Name, *CB->Name, XWDiplomacy::GetOpinion(World, B, A), *CA->Name, XWHoldings::Get(World, FHolder::Treasury(A), EYieldType::Gold));
				FName Lux;
				TArray<FName> Keys;
				CB->ResourceStockpile.GetKeys(Keys);
				Keys.Sort([](const FName& X, const FName& Y) { return X.LexicalLess(Y); });
				for (const FName& K : Keys) { const FResourceDefinition* R = XWResources::Find(K); if (R && R->Class == EResourceClass::Luxury && CB->ResourceStockpile.FindRef(K) >= 1.0f) { Lux = K; break; } }
				auto Gold = [](float N) { FDealItem D; D.Kind = (uint8)EDealItemKind::Gold; D.Amount = N; return D; };
				auto Res = [](FName Id) { FDealItem D; D.Kind = (uint8)EDealItemKind::Resource; D.Id = Id; D.Amount = 1.0f; return D; };
				auto Show = [&World, A, B](const TCHAR* Title, const TArray<FDealItem>& G, const TArray<FDealItem>& W, bool bDemand)
				{
					const FDealValuation V = XWDiplomacy::EvaluateDeal(World, B, A, G, W, bDemand);
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] %s: %s | %s"), Title, V.bAccept ? TEXT("accept") : TEXT("refuse"), *V.Why);
					for (const FString& L : V.Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal]     %s"), *L); }
					TArray<FDealItem> G2, W2;
					FString Why;
					const bool bOk = XWDiplomacy::MakeFairer(World, B, A, G, W, bDemand, G2, W2, Why);
					TArray<FString> GN, WN;
					for (const FDealItem& D : G2) { GN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
					for (const FDealItem& D : W2) { WN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal]   fairer: %s | %s | give %s | want %s"), bOk ? TEXT("counter-offer") : TEXT("cannot meet"), *Why, *FString::Join(GN, TEXT(", ")), *FString::Join(WN, TEXT(", ")));
				};
				TArray<FDealItem> None;
				if (!Lux.IsNone())
				{
					Show(TEXT("(1) give 30 gold, want 1 luxury"), { Gold(30.0f) }, { Res(Lux) }, false);
					Show(TEXT("(2) give 5 gold, want 1 luxury"), { Gold(5.0f) }, { Res(Lux) }, false);
					Show(TEXT("(3) demand 1 luxury"), None, { Res(Lux) }, true);
				}
				const float Half = FMath::FloorToFloat(XWHoldings::Get(World, FHolder::Treasury(B), EYieldType::Gold) * 0.5f);
				if (Half >= 2.0f) { Show(*FString::Printf(TEXT("(4) give 1 gold, want %.0f gold (half of their treasury)"), Half), { Gold(1.0f) }, { Gold(Half) }, false); }
				Show(TEXT("(5) gift 20 gold"), { Gold(20.0f) }, None, false);
				// 摆一份交易走一遍（E-4d；C3 第 26 步起不经旧谈判桌，直接读规则层）：从能放的里摆一份（它的一份奇珍、我们的 10 金），看态度、还价和对方的话
				{
					auto IsAmount = [](const FDealItem& D) { const EDealItemKind K = (EDealItemKind)D.Kind; return K == EDealItemKind::Gold || K == EDealItemKind::GoldPerTurn || K == EDealItemKind::Resource; };
					const FCivObservation DealObs = XWObserve::ObserveCivilization(World, A);
					const FDealParts* Parts = DealObs.DealParts.FindByPredicate([B](const FDealParts& P) { return P.Partner == B; });
					TArray<FDealItem> Theirs, Mine;   // 能放的：拿不出的不列
					if (Parts)
					{
						for (const FDealItem& D : Parts->CanAsk) { if (!IsAmount(D) || D.Amount != 0.0f) { Theirs.Add(D); } }
						for (const FDealItem& D : Parts->CanGive) { if (!IsAmount(D) || D.Amount != 0.0f) { Mine.Add(D); } }
					}
					TArray<FDealItem> Gives, Wants;
					auto Place = [](const FDealItem& P, float Step, TArray<FDealItem>& Side)   // 摆一步：金 10、其余 1，不超过拿得出的
					{
						FDealItem D = P;
						D.Amount = P.Amount >= 0.0f ? FMath::Min(Step, FMath::FloorToFloat(P.Amount)) : Step;
						if (D.Amount > 0.0f) { Side.Add(D); }
					};
					const int32 LuxRow = Theirs.IndexOfByPredicate([](const FDealItem& D) { const FResourceDefinition* R = (EDealItemKind)D.Kind == EDealItemKind::Resource ? XWResources::Find(D.Id) : nullptr; return R && R->Class == EResourceClass::Luxury; });
					const int32 GoldRow = Mine.IndexOfByPredicate([](const FDealItem& D) { return (EDealItemKind)D.Kind == EDealItemKind::Gold; });
					if (LuxRow != INDEX_NONE) { Place(Theirs[LuxRow], 1.0f, Wants); }
					if (GoldRow != INDEX_NONE) { Place(Mine[GoldRow], 10.0f, Gives); }
					auto Attitude = [&World, A, B](const TArray<FDealItem>& G, const TArray<FDealItem>& W, FString* OutWhyNot) -> FString
					{
						if (G.Num() == 0 && W.Num() == 0) { if (OutWhyNot) { *OutWhyNot = TEXT("table empty"); } return TEXT("table empty"); }
						const EDealResult R = XWDiplomacy::CanProposeDeal(World, A, B, G, W, false);
						if (R != EDealResult::Ok) { if (OutWhyNot) { *OutWhyNot = GetDealResultName(R); } return FString::Printf(TEXT("cannot propose: %s"), GetDealResultName(R)); }
						const FDealValuation V = XWDiplomacy::EvaluateDeal(World, B, A, G, W, false);
						if (V.bAccept) { return TEXT("will accept"); }
						return V.Shortfall() <= FMath::Max(10.0f, 0.25f * FMath::Max(V.Given, V.Received)) ? TEXT("short a little") : TEXT("short a lot");
					};
					auto PoolLabel = [&World](const FDealItem& D) -> FString
					{
						switch ((EDealItemKind)D.Kind)
						{
						case EDealItemKind::Gold:        return D.Amount < 0.0f ? FString(TEXT("gold (amount unknown)")) : FString::Printf(TEXT("gold (have %.0f)"), D.Amount);
						case EDealItemKind::GoldPerTurn: return D.Amount < 0.0f ? FString(TEXT("gold per turn (amount unknown)")) : FString::Printf(TEXT("gold per turn (have %.0f)"), D.Amount);
						case EDealItemKind::Resource:    { FDealItem One = D; One.Amount = 1.0f; return FString::Printf(TEXT("%s (have %.0f)"), *XWDiplomacy::DescribeDealItem(World, One), D.Amount); }
						default:                         return XWDiplomacy::DescribeDealItem(World, D);
						}
					};
					auto StepOf = [](const FDealItem& D) -> const TCHAR*
					{
						switch ((EDealItemKind)D.Kind)
						{
						case EDealItemKind::Gold:        return TEXT("+10");
						case EDealItemKind::GoldPerTurn: return TEXT("+1");
						case EDealItemKind::Resource:    return TEXT("+1 unit");
						default:                         return TEXT("place");
						}
					};
					FString WhyNot;
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] table deal with %s | %s"), *CB->Name, *Attitude(Gives, Wants, &WhyNot));
					for (int32 I = 0; I < Gives.Num(); ++I) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal] table table/give[%d] %s"), I, *XWDiplomacy::DescribeDealItem(World, Gives[I])); }
					for (int32 I = 0; I < Wants.Num(); ++I) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal] table table/want[%d] %s"), I, *XWDiplomacy::DescribeDealItem(World, Wants[I])); }
					for (int32 I = 0; I < Mine.Num(); ++I) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal] table pool/give[%d] %s (%s)"), I, *PoolLabel(Mine[I]), StepOf(Mine[I])); }
					for (int32 I = 0; I < Theirs.Num(); ++I) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal] table pool/want[%d] %s (%s)"), I, *PoolLabel(Theirs[I]), StepOf(Theirs[I])); }
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] table submit: %s"), WhyNot.IsEmpty() ? TEXT("on") : *(TEXT("off: ") + WhyNot));
					TArray<FDealItem> G2, W2;
					FString Why;
					if (XWDiplomacy::MakeFairer(World, B, A, Gives, Wants, false, G2, W2, Why)) { Gives = G2; Wants = W2; }
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] table counter: %s -> attitude %s"), *Why, *Attitude(Gives, Wants, nullptr));
					for (const TCHAR* Moment : { TEXT("Greeting"), TEXT("FirstMeet"), TEXT("TheyDeclaredWar"), TEXT("WeDeclaredWar"), TEXT("Deal.Accept"), TEXT("Deal.Reject"), TEXT("Deal.Counter"), TEXT("Deal.CannotMeet"), TEXT("Reply.Accept"), TEXT("Reply.Reject") })
					{
						UE_LOG(LogTemp, Display, TEXT("[XW.Deal] line %s: %s"), Moment, *XWLeaderLines::Pick(World, Moment, B, A));
					}
				}
				// 当场答复走一遍（提议 → 规则按估价答）
				if (!Lux.IsNone() && XWDiplomacy::ProposeDeal(World, A, B, { Gold(30.0f) }, { Res(Lux) }, false) == EDealResult::Ok)
				{
					FDealValuation V;
					const FCommandResult R = XWRules::AnswerDealNow(World, B, A, V);
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] answer to (1): %s (%s)"), *R.Text, *V.Why);
				}
			}
		}
	}
}


// ---------------------------------------------------------------------------
// ⭐ XW.Text.Reload —— 重读剧情表（布告也在里面）
// ---------------------------------------------------------------------------
//
//   文案写在 `Content/XW/Text/Story/` 里，改一个字不应该要重编译。
//   顺带把校验错误打出来：写错 Id 的表现是「那段话不弹」，不当场报的话查起来最费时间。

void ReloadNoticeText()
{
	TArray<FString> StoryErrors;
	const bool bStoryOk = XWStory::Reload(StoryErrors);
	XWData::LogErrors(TEXT("Story"), StoryErrors);
	FXWNoticeText& Notices = FXWNoticeText::Get();   // 剧情表换过会自己重建
	UE_LOG(LogTemp, Display, TEXT("[XW.Text] Story table%s: %d stories, %d notices (%s)"),
		bStoryOk ? TEXT("reloaded") : TEXT("errors (see above; bad stories are left out, and a previously loaded table is kept as a whole)"),
		XWStory::GetStories().Num(), Notices.Num(), *XWStory::GetStoryDir());
}

/**
 * ⭐ 让**正在跑的这一局**往前走几回合（2026-09-21）。
 *
 * ⚠️⚠️ 与 `XW.Sim.Run` 不是一回事：那条自己另起一个世界、跑完就扔，
 *    ⭐ **碰不到**渲染器与纸娃娃层。⚠️ 而「投放的角色在地图上看不看得见」
 *    只有在真的这一局里才验得了 —— ⭐⭐ 亚当那 50 个人是**第一回合**才投放的，
 *    在那之前地图上只有他自己（而他在海底）。
 *
 * ⚠️ 只在游戏关卡里有效（开局设置里没有世界），没世界时出声不静默。
 */
static void StepTurns(const TArray<FString>& Args)
{
	const int32 Turns = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 1, 1000) : 1;

	UWorld* World = GWorld;
	AXWDemoGameMode* Mode = World ? World->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
	if (!Mode)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XW.Turn] No XWDemoGameMode in this level; this command only works in the game level"));
		return;
	}

	Mode->StepTurns(Turns);   // 开着大模型时等每回合的回复回来再走下一回合（g5c）

	UE_LOG(LogTemp, Display, TEXT("[XW.Turn] Queued %d turns (with the model on, each turn waits for replies), now turn %d"),
		Turns, Mode->GetCurrentTurn());
}

} // namespace


/** ⭐ XW.Data.Reload —— 重读全部数据表（旧 H-13，2026-09-26）。改完 `Content/XW/Data/` 里的表不用重新编译 */
static void ReloadDataTables()
{
	TArray<FString> Names;
	XWData::GetTableNames(Names);
	TArray<FString> Errors;
	const int32 Count = XWData::CheckAll(Errors);   // 与开局前的检查同一道（ER-6-10D D-0）
	UE_LOG(LogTemp, Display, TEXT("[XW.Data] Reloaded %d tables (%s): %s"), Names.Num(), *FString::Join(Names, TEXT(", ")),
		Count == 0 ? TEXT("no errors") : *FString::Printf(TEXT("%d errors, see the Error lines above"), Count));
}

static FAutoConsoleCommand GXWReloadDataTables(
	TEXT("XW.Data.Reload"),
	TEXT("Reloads every table under Content/XW/Data/ and prints errors. Usage: XW.Data.Reload"),
	FConsoleCommandDelegate::CreateStatic(&ReloadDataTables));

/** XW.Skill.List 中立 [品级] —— 中立构筑池（ER-6-11a） */
static void ListNeutralSkills(const TArray<FString>& Args)
{
	const TArray<FNeutralSkillDef>& All = XWNeutralSkills::GetAll();
	int32 Shown = 0;
	for (const FNeutralSkillDef& Def : All)
	{
		if (Args.Num() > 1 && Args[1] != GetSkillGradeId(Def.Grade)) { continue; }
		++Shown;
		if (!Def.IsConverted())
		{
			UE_LOG(LogTemp, Display, TEXT("[XW.Skill] %s %s | %s | not converted"), GetSkillGradeName(Def.Grade), *Def.Name, *Def.Id.ToString());
			continue;
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.Skill] %s %s (%s) | %s | %s, range %s, %s, %s | %s | %s"),
			GetSkillGradeName(Def.Grade), *Def.Name, *Def.School.ToString(), *Def.Id.ToString(), GetSkillKindName(Def.Kind),
			Def.Range == INDEX_NONE ? TEXT("—") : *FString::FromInt(Def.Range),
			*Def.Target, *Def.Chance, *Def.Effect, *Def.Scaling);
	}
	UE_LOG(LogTemp, Display, TEXT("[XW.Skill] Neutral pool %d, showing %d"), All.Num(), Shown);
}

/** ⭐ XW.Skill.List —— 看自带术式表读进来的样子（ER-6-10）。可带品级过滤：XW.Skill.List S；第一个参数写「中立」改列中立构筑池 */
static void ListSignatureSkills(const TArray<FString>& Args)
{
	if (Args.Num() > 0 && Args[0] == TEXT("neutral")) { ListNeutralSkills(Args); return; }

	const TArray<FSignatureSkillDef>& All = XWSignatureSkills::GetAll();
	int32 Shown = 0;
	for (const FSignatureSkillDef& Def : All)
	{
		if (Args.Num() > 0 && Args[0] != GetSkillGradeId(Def.Grade)) { continue; }
		++Shown;
		UE_LOG(LogTemp, Display, TEXT("[XW.Skill] %s %s (%s) | %s%s, range %s, %s, %s | %s | %s%s"),
			GetSkillGradeName(Def.Grade), *Def.Name, *Def.School.ToString(), GetSkillKindName(Def.Kind),
			Def.Duration == INDEX_NONE ? TEXT("") : *FString::Printf(TEXT(" (%d turns)"), Def.Duration),
			Def.Range == INDEX_NONE ? TEXT("—") : *FString::FromInt(Def.Range),
			*Def.Target, *Def.Chance, *Def.Effect, *Def.Scaling,
			Def.IsReservedForPathway() ? *FString::Printf(TEXT(" | god skill: %s"), *Def.Pathway.ToString()) : TEXT(""));
	}
	UE_LOG(LogTemp, Display, TEXT("[XW.Skill] Signature skills %d, showing %d"), All.Num(), Shown);
}

/** XW.Equip.List [槽] —— 看装备表读进来的样子（ER-6-11c） */
static void ListEquipment(const TArray<FString>& Args)
{
	int32 Shown = 0;
	for (const FEquipmentDef& D : XWEquipment::GetAll())
	{
		if (Args.Num() > 0 && Args[0] != GetEquipSlotId(D.Slot)) { continue; }
		++Shown;
		FString Bonus;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			if (D.Bonus[A] != 0.0f) { Bonus += FString::Printf(TEXT("%s %.1f "), GetAttributeName((EAttribute)A), D.Bonus[A]); }
		}
		FString Shape = D.Slot == EEquipSlot::Weapon ? FString::Printf(TEXT("range %d, tags"), D.Range) : FString(TEXT("tags"));
		for (EAttribute A : D.Tags) { Shape += TEXT(" ") + FString(GetAttributeId(A)); }
		UE_LOG(LogTemp, Display, TEXT("[XW.Equip] %s %s (%s) | %s | %s | cost appeasements %d, strategic %d, luxury %d, gold %.0f"),
			GetEquipSlotName(D.Slot), *D.Name, *D.Id.ToString(), *Shape, *Bonus, D.Appeasements, D.StrategicUnits, D.LuxuryUnits, D.GoldCost);
	}
	UE_LOG(LogTemp, Display, TEXT("[XW.Equip] Equipment %d, showing %d"), XWEquipment::GetAll().Num(), Shown);
}

/**
 * 地图生成批量统计（L9c 地图 M1）：XW.MapGen.Batch [张数=50] [宽=80] [高=52] [起始种子=1] [old] [novalley]
 * novalley = 关掉台地工序的河谷（2026-11-01，对比用）；old = 关掉地形混合与山的新参数（温度降水噪声、分档抖动、丘陵度、脊线与孤山、大平原、台地），近似原来的做法，拿来对比；第一张图的调试图写进 Saved/XW/MapGenBatch/
 */
static void RunMapGenBatch(const TArray<FString>& Args)
{
	const int32 Count = FMath::Clamp(ArgInt(Args, 0, 50), 1, 1000);
	const int32 Width = FMath::Clamp(ArgInt(Args, 1, 80), 8, 400);
	const int32 Height = FMath::Clamp(ArgInt(Args, 2, 52), 8, 400);
	const int32 FirstSeed = ArgInt(Args, 3, 1);
	const bool bOld = Args.ContainsByPredicate([](const FString& A) { return A.Equals(TEXT("old"), ESearchCase::IgnoreCase); });
	const bool bNoValley = Args.ContainsByPredicate([](const FString& A) { return A.Equals(TEXT("novalley"), ESearchCase::IgnoreCase); });
	FMapGenBatchStats Stats;
	for (int32 I = 0; I < Count; ++I)
	{
		FMapGenParams Params;
		Params.Seed = FirstSeed + I;
		Params.HexWidth = Width;
		Params.HexHeight = Height;
		if (bNoValley) { Params.TerraceRiverValley = 0; }
		if (bOld)
		{
			Params.TempNoiseAmp = Params.TempDetailAmp = Params.RainNoiseAmp = 0.0f;
			Params.BandJitterTemp = Params.BandJitterRain = 0.0f;
			Params.HillHeightWeight = 1.0f; Params.HillReliefWeight = Params.HillNoiseWeight = 0.0f;
			Params.MountainRidgeShare = Params.MountainLoneShare = 0.0f;
			Params.MountainBlobNeighbors = 7;
			Params.BasinLandShare = 0.0f;
			Params.MesaPerLand = 0.0f;
			Params.ContinentalityStrength = 0.0f;
		}
		FMapGenContext Context;
		const double Start = FPlatformTime::Seconds();
		FMapGenerator().Generate(Params, Context);
		XWMapGenBatch::Accumulate(Context, (FPlatformTime::Seconds() - Start) * 1000.0, Stats);
		if (I == 0)
		{
			XWMapGenDebug::DumpAll(Context, FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("MapGenBatch"), FString::Printf(TEXT("%dx%d_seed%d%s"), Width, Height, Params.Seed, bOld ? TEXT("_old") : TEXT(""))));
		}
	}
	TArray<FString> Lines;
	Stats.ToReport().ParseIntoArrayLines(Lines, false);
	for (const FString& Line : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.MapGenBatch] %s"), *Line); }
}

static FAutoConsoleCommand GXWMapGenBatch(
	TEXT("XW.MapGen.Batch"),
	TEXT("Generates maps in a batch and prints statistics. Usage: XW.MapGen.Batch [count=50] [width=80] [height=52] [first seed=1] [old] [novalley]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RunMapGenBatch));

static FAutoConsoleCommand GXWListEquipment(
	TEXT("XW.Equip.List"),
	TEXT("Lists equipment (Equipment.csv). Usage: XW.Equip.List [Weapon | Armor]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ListEquipment));

static FAutoConsoleCommand GXWListSignatureSkills(
	TEXT("XW.Skill.List"),
	TEXT("Lists signature skills (SignatureSkills.csv) or the neutral pool (NeutralSkills.csv). Usage: XW.Skill.List [grade] | XW.Skill.List neutral [grade]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ListSignatureSkills));

static FAutoConsoleCommand GXWReloadNoticeText(
	TEXT("XW.Text.Reload"),
	TEXT("Reloads the story table Content/XW/Text/Story/ (notices included) and prints the check results. Usage: XW.Text.Reload"),
	FConsoleCommandDelegate::CreateStatic(&ReloadNoticeText));

static FAutoConsoleCommand GXWGenerateCharacters(
	TEXT("XW.Characters.Generate"),
	TEXT("Batch-generates characters into Saved/XW/Characters.json. Usage: XW.Characters.Generate [count=300] [seed]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&GenerateCharacters));

/** XW.Characters.Rewrite（重做落地 0b）：出生池整份读进来原样写回，顺序不变；旧格式的人读的时候已经补齐 */
static void RewriteCharacters()
{
	FString Error;
	const int32 Written = XWAuthoredCharacterIO::RewriteAll(Error);
	if (Written < 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[XW] Characters rewrite failed: %s"), *Error);
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("[XW] Characters rewritten: %d -> %s"), Written, *XWAuthoredCharacterIO::GetFilePath());
}

static FAutoConsoleCommand GXWRewriteCharacters(
	TEXT("XW.Characters.Rewrite"),
	TEXT("Reads Saved/XW/Characters.json and writes it back in the current format, keeping the order. Usage: XW.Characters.Rewrite"),
	FConsoleCommandDelegate::CreateStatic(&RewriteCharacters));

static FAutoConsoleCommand GXWRunSimulation(
	TEXT("XW.Sim.Run"),
	TEXT("Runs a headless game from a real start and prints statistics. Usage: XW.Sim.Run [turns=60] [seed] [width] [height]; XW.Sim.SaveAt 150+300+600 saves snapshots on the way"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RunSimulation));

static FAutoConsoleCommand GXWRunSimulationFrom(
	TEXT("XW.Sim.RunFrom"),
	TEXT("Loads a snapshot saved by XW.Sim.SaveAt and runs N more turns with the same statistics as XW.Sim.Run. Usage: XW.Sim.RunFrom <snapshot> [turns=100]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RunSimulationFrom));

/** XW.Replay <存档名>（AI g7）：读档，照存档时那份指令日志和回放日志往下走到日志末尾，报告和原来是否逐条一致 */
static void ReplayFromSave(const TArray<FString>& Args)
{
	UWorld* World = GWorld;
	AXWDemoGameMode* Mode = World ? World->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
	if (!Mode) { UE_LOG(LogTemp, Warning, TEXT("[XW.Replay] No XWDemoGameMode in this level; only works in the game level")); return; }
	if (Args.Num() == 0) { UE_LOG(LogTemp, Display, TEXT("[XW.Replay] Usage: XW.Replay <save name> (file name in the save folder without extension, e.g. Quick, Auto_0010)")); return; }
	FString Error;
	if (!Mode->StartReplay(Args[0], Error)) { UE_LOG(LogTemp, Warning, TEXT("[XW.Replay] %s"), *Error); }
}

static FAutoConsoleCommand GXWReplay(
	TEXT("XW.Replay"),
	TEXT("Replays from a save (AI g7): loads it, takes model answers and player orders from the log, stops at the end and compares commands. Usage: XW.Replay <save name>"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ReplayFromSave));

static FAutoConsoleCommand GXWStepTurns(
	TEXT("XW.Turn.Step"),
	TEXT("Advances the running game by some turns (game level only). Usage: XW.Turn.Step [turns=1]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&StepTurns));
