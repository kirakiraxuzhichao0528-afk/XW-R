// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWAuthoredCharacterIO.h"
#include "Game/XWNewGameConfigIO.h"
#include "Misc/FileHelper.h"
#include "World/ModelPrompt.h"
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
#include "LLM/XWLLMAsk.h"
#include "LLM/XWModelTurn.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "UI/XWNoticeText.h"
#include "World/CivilizationBirth.h"
#include "World/ResourceTypes.h"
#include "Progress/PolicyContent.h"
#include "World/Governor.h"
#include "World/Diplomacy.h"
#include "World/Rules.h"
#include "UI/SXWDiploPanel.h"
#include "UI/SXWDealTable.h"
#include "UI/XWLeaderLines.h"
#include "World/Loyalty.h"
#include "World/Serenity.h"
#include "World/WorldMap.h"
#include "Engine/World.h"
#include "Game/XWDemoGameMode.h"
#include "World/XWWorld.h"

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
 *      和 H-83 猜的「两个实例并发」，⚠️ 多半就是这么来的：
 *      ⭐⭐⭐ **不是别人没关，是这条命令行关不掉。**
 *
 *   ⏳ 暂时的办法：跑完**手动杀进程**（`Stop-Process -Name UnrealEditor-Cmd`）。
 *      🔗 H-87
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
		UE_LOG(LogTemp, Error, TEXT("[XW] ⚠️ 批量生成失败：%s"), *Error);
		return;
	}

	UE_LOG(LogTemp, Display,
		TEXT("[XW] ⭐ 批量生成 %d 个角色（种子 %d）→ %s"),
		Written, Seed, *XWAuthoredCharacterIO::GetFilePath());
}


// ---------------------------------------------------------------------------
// ⭐⭐ XW.Sim.Run —— 无头跑一局真开局
// ---------------------------------------------------------------------------

/** 长跑走「先停、再补」那条路（AI 第 g2 步验证用）：回合开始停在规则之前，经大模型调度（g2 里谁都不管）再补跑规则；读数应和不开时完全一样 */
/** 长跑的最后 N 回合开着大模型真问（g5c 验证用；每回合当场等回复）。平常是 0，长跑只走规则 */
TAutoConsoleVariable<int32> CVarSimLLMTurns(TEXT("XW.Sim.LLMTurns"), 0,
	TEXT("> 0：XW.Sim.Run 的最后这么多回合开着大模型真问（每回合等回复），汇总在「规则兜底…大模型」那几行；调用日志写 Saved/XW/LLMLogs/sim_*.llm.jsonl"));

TAutoConsoleVariable<int32> CVarSimHoldRules(TEXT("XW.Sim.HoldRules"), 0,
	TEXT("1 = XW.Sim.Run 每回合先停在规则兜底之前、经大模型调度再补跑（g2 验证用；调度里不发请求）"));

TAutoConsoleVariable<FString> CVarSimStoryWhy(TEXT("XW.Sim.StoryWhy"), TEXT(""),
	TEXT("After XW.Sim.Run, print XW.Story.Why for these stories (comma-separated Ids, All = every story) and XW.Story.Check for the first person"));


/** 长跑跑完以后问一次大模型（干跑，g5b 验证用）：哪个文明（-1 = 不问）、带几个城主 */
TAutoConsoleVariable<int32> CVarSimUseLastConfig(TEXT("XW.Sim.UseLastConfig"), 0,
	TEXT("1 = XW.Sim.Run 的地图照上一次开局的设置（Saved/XW/LastNewGame.json 的 MapGen：种子、尺寸、地形参数都用它，不受 200 的上限），命令里的种子和尺寸不管（2026-10-07）"));

TAutoConsoleVariable<FString> CVarSimReplay(TEXT("XW.Sim.Replay"), TEXT(""),
	TEXT("XW.Sim.Run 不问大模型，照这份回放日志（*.replay.jsonl，XW.Sim.LLMTurns 那局写下的）重跑同一局，跑完和旁边的指令日志逐条比对（AI g7）"));

TAutoConsoleVariable<int32> CVarSimAskCiv(TEXT("XW.Sim.AskCiv"), -1,
	TEXT(">= 0：XW.Sim.Run 跑完以后，给这个序号的文明组请求、真问一次大模型、打印答案（不下令）；-1 = 不问"));
TAutoConsoleVariable<int32> CVarSimAskGovernors(TEXT("XW.Sim.AskGovernors"), 2,
	TEXT("XW.Sim.AskCiv 问的时候带几个城主"));
TAutoConsoleVariable<int32> CVarSimDiploProbe(TEXT("XW.Sim.DiploProbe"), 0,
	TEXT("1 = XW.Sim.Run 跑完以后，站在第一个认识别国的文明的角度打出领袖条和它对第一个认识的文明的外交面板（[XW.Diplo]，玩家介入 E-4c 诊断用）"));
TAutoConsoleVariable<int32> CVarSimDealProbe(TEXT("XW.Sim.DealProbe"), 0,
	TEXT("1 = XW.Sim.Run 跑完以后挑第一对有商路的文明，打出几份交易的估价、当场答复和「让这一交易更公平」的还价（[XW.Deal]，玩家介入 E-4a 诊断用）"));

void RunSimulation(const TArray<FString>& Args)
{
	const int32 Turns  = FMath::Clamp(ArgInt(Args, 0, 60), 1, 2000);
	const int32 Seed   = ArgInt(Args, 1, 20260920);
	const int32 Width  = FMath::Clamp(ArgInt(Args, 2, 60), 8, 200);
	const int32 Height = FMath::Clamp(ArgInt(Args, 3, 40), 8, 200);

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
			UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 地图照上一次开局的设置：种子 %d、%d × %d"), Params.Seed, Params.HexWidth, Params.HexHeight);
		}
		else { UE_LOG(LogTemp, Warning, TEXT("[XW.Sim] 读不到上一次开局的设置（%s），照命令里的参数"), *XWNewGameConfigIO::GetFilePath()); }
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

	// --- ⭐ 跑回合 ---
	// 开局那一回合照常跑完；之后按开关走「先停、再补」（g2）。长跑平常不真的问大模型；XW.Sim.LLMTurns > 0 时最后几回合真问（g5c）
	const bool bHoldRules = CVarSimHoldRules.GetValueOnGameThread() != 0;
	const int32 LLMTurns = FMath::Clamp(CVarSimLLMTurns.GetValueOnGameThread(), 0, Turns);
	FXWModelTurn ModelTurn;
	if (bHoldRules) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 规则先停再补（g2）")); }
	// 重放（g7）：真问的那局把每回合交给规则的那份写进回放日志、指令全写进指令日志；XW.Sim.Replay 照回放日志离线重跑
	FString RecordBase;   // 不带扩展名
	if (LLMTurns > 0)
	{
		RecordBase = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("XW"), TEXT("LLMLogs"), FString::Printf(TEXT("sim_%s"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"))));
		const FString ModelLogPath = RecordBase + TEXT(".llm.jsonl");
		ModelTurn.SetLogPath(ModelLogPath);
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 最后 %d 回合开着大模型真问（g5c），调用日志 %s，回放日志 %s.replay.jsonl"), LLMTurns, *FPaths::ConvertRelativePathToFull(ModelLogPath), *FPaths::ConvertRelativePathToFull(RecordBase));
	}
	const FString ReplayPath = CVarSimReplay.GetValueOnGameThread();
	TMap<int32, FString> ReplaySkips;
	if (!ReplayPath.IsEmpty())
	{
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *ReplayPath)) { UE_LOG(LogTemp, Error, TEXT("[XW.Sim] 回放日志读不到：%s"), *ReplayPath); return; }
		for (const FString& Line : Lines)
		{
			int32 Turn = 0;
			FRuleSkip Ignored;
			FString Error;
			if (!Line.TrimStartAndEnd().IsEmpty() && XWReplay::SkipFromJson(World, Line, Turn, Ignored, Error)) { ReplaySkips.Add(Turn, Line); }
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 照回放日志重跑（g7）：%d 回合有记录（%s）"), ReplaySkips.Num(), *ReplayPath);
	}
	FString ReplayRecord;
	int32 TotalBorn = 0;
	for (int32 Turn = 0; Turn < Turns; ++Turn)
	{
		const int32 Before = World.GetEntities().GetPersonCount();
		const bool bAsk = ReplayPath.IsEmpty() && Turn >= Turns - LLMTurns;
		World.bHoldRuleAI = bHoldRules || bAsk || !ReplayPath.IsEmpty();
		World.AdvanceTurn();
		if (World.bRuleAIPending && !ReplayPath.IsEmpty())   // 重放：答案从回放日志读，不问大模型
		{
			FRuleSkip Skip;
			int32 LineTurn = 0;
			FString Error;
			if (const FString* Line = ReplaySkips.Find(World.GetCurrentTurn())) { XWReplay::SkipFromJson(World, *Line, LineTurn, Skip, Error); }
			XWModelPrompt::ApplyMemory(World, Skip.MemoryWrites);
			World.RunHeldRules(Skip);
		}
		else if (World.bRuleAIPending)
		{
			ModelTurn.Begin(World, bAsk, [&World, &ReplayRecord, bAsk](const FRuleSkip& Skip)
			{
				if (bAsk) { ReplayRecord += XWReplay::SkipToJson(World, World.GetCurrentTurn(), Skip) + TEXT("\n"); }
				World.RunHeldRules(Skip);
			});
			ModelTurn.WaitBlocking();   // 不问的时候当场就结束了
			if (World.bRuleAIPending) { UE_LOG(LogTemp, Error, TEXT("[XW.Sim] 第 %d 回合调度没有结束，规则没补跑"), World.GetCurrentTurn()); }
		}
		TotalBorn += FMath::Max(0, World.GetEntities().GetPersonCount() - Before);
		if (World.bGameOver) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 第 %d 回合犹格文明覆灭，游戏结束"), World.GetCurrentTurn()); break; }   // 无头没有犹格文明，走不到（A-2b）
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
				TEXT("[XW.Sim] 亚当：地块 %d（%d, %d）｜地形码 %d｜是大洋 %s｜是水域 %s｜移动力 %.0f"),
				Adam->TileIndex,
				Adam->TileIndex % World.GetGrid().GetWidth(),
				Adam->TileIndex / World.GetGrid().GetWidth(),
				(int32)Tile.Terrain,
				Tile.Terrain == ETerrainType::Ocean ? TEXT("是") : TEXT("⚠️ 否"),
				Tile.IsWater() ? TEXT("是") : TEXT("⚠️ 否"),
				Adam->MaxMovement);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[XW.Sim] ⚠️⚠️ 亚当不存在 —— 他没降生。"));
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
			TEXT("[XW.Sim] 跑了 %d 回合｜地图上 %d 人，占 %d 个不同地块｜累计新增 %d"),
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
			TEXT("[XW.Sim] 资源点位｜奖励 %d｜安抚物 %d｜战略 %d｜⭐奇珍 %d"),
			ByClass[(int32)EResourceClass::Bonus],
			ByClass[(int32)EResourceClass::Appeasement],
			ByClass[(int32)EResourceClass::Strategic],
			ByClass[(int32)EResourceClass::Luxury]);
	}

	// --- ⭐⭐ 理性守恒审计（H-32）---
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
				TEXT("[XW.Sim] ⭐⭐ 理性守恒成立：误差 %.4f"), Error);
		}
		else
		{
			UE_LOG(LogTemp, Error,
				TEXT("[XW.Sim] ⚠️⚠️ **理性守恒破了**：误差 %.4f —— "
					 "检查是不是有文明绑到了犹格上（H-32）。"), Error);
		}
	}

	// --- ⭐⭐ 犹格的清醒度（2026-09-20，🔗 H-54 / H-81）---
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
				TEXT("[XW.Sim] ⭐ 犹格：理性 %.0f（= 池余额）｜神性 %.0f｜"
					 "清醒度 %.2f%s"),
				God->Reason, God->Divinity, God->GetLucidity(),
				God->GetLucidity() < 1.0f
					? TEXT("  ⚠️⚠️ **跌出古神** —— 池子被抽干了")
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
				TEXT("[XW.Sim] 被信奉：%s%s｜理性 %.0f｜神性 %.0f"),
				*God->Name,
				God->bIsPlayerGod ? TEXT("（⭐ 玩家的神）") : TEXT(""),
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

				// ⭐ 安宁度读数（H-98 步骤 2a）—— ⚠️ 此时**只算不接**，
				//    产出与增长还没被它影响，打出来是为了先验公式对不对。
				const FCitySerenity Serenity =
					XWSerenity::ComputeCitySerenity(CityHandle, World);

				// ⭐ 城主读数（H-99）—— ⚠️ 空缺是合法状态，要能一眼看出来
				const FPerson* Governor =
					World.GetEntities().FindPerson(City->Governor);

				CityText += FString::Printf(
					TEXT("%s%s(人口 %d @ %d,%d｜安宁 %.0f/%.0f=%+.0f %s｜%s %s)"),
					CityText.IsEmpty() ? TEXT("") : TEXT(" "),
					*City->Name, City->GetPopulation(),
					City->CenterTile % World.GetGrid().GetWidth(),
					City->CenterTile / World.GetGrid().GetWidth(),
					Serenity.GetTotal(), Serenity.Required, Serenity.GetSurplus(),
					GetSerenityLevelName(Serenity.GetLevel()),
					*XWGovernor::GetLordTitle(CityHandle, World),
					Governor ? *Governor->Name
						: (XWGovernor::GetGovernmentOf(City->Civilization, World)
							? TEXT("⚠️空缺") : TEXT("（律令前无城主）")));

				// ⭐ 忠诚度读数（H-98 步骤 5）
				//   ⚠️⚠️ 逐项打出来，**不只打总值** —— ⭐ 忠诚度顶在 100 时，
				//      光看总值**分不出"压力源生效了"和"压力源没接上"**。
				const FLoyaltyBreakdown Pressure = XWLoyalty::Compute(CityHandle, World);
				CityText += FString::Printf(
					TEXT("(忠诚 %.0f %s｜公民%+.1f 安宁%+.0f 城主%+.0f 信仰%+.0f 建筑%+.0f 政体%+.1f)"),
					City->Loyalty,
					GetLoyaltyLevelName(GetLoyaltyLevel(City->Loyalty)),
					Pressure.Contributions[(int32)ELoyaltyPressure::CitizenPressure],
					Pressure.Contributions[(int32)ELoyaltyPressure::Serenity],
					Pressure.Contributions[(int32)ELoyaltyPressure::Governor],
					Pressure.Contributions[(int32)ELoyaltyPressure::FaithBalance],
					Pressure.Contributions[(int32)ELoyaltyPressure::Buildings],
					Pressure.Contributions[(int32)ELoyaltyPressure::Governance]);
			}

			// ⭐ 政体读数（2026-09-26：没有政体 = 律令前，还不能建第二座城）
			const FGovernmentDef* Gov =
				XWPolicy::FindGovernment(Civ->Policies.Government);

			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] 文明「%s」｜信 %s%s｜政体 %s%s｜人 %d（城里 %d / 地图上 %d）｜城：%s"),
				*Civ->Name,
				God ? *God->Name : TEXT("⚠️ 无神"),
				(God && God->bIsPlayerGod) ? TEXT("（⭐ 玩家的神）") : TEXT(""),
				Gov ? *Gov->DisplayName : TEXT("无"),
				Gov ? TEXT("") : TEXT("（律令前，不能建第二座城）"),
				OnMapCount + InCityCount, InCityCount, OnMapCount,
				CityText.IsEmpty() ? TEXT("无") : *CityText);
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
					if (Person.ImmigrantCity.IsSet())
					{
						if (Person.IsOnMap()) { ++Heading; } else { ++Queued; }
					}
					if (Person.BelievedGod.IsSet()) { ++Believers; }
					else if (Person.WhisperSource.IsSet()) { ++Whispered; }
				});

			UE_LOG(LogTemp, Display,
				TEXT("[XW.Sim] 无文明的人 %d（其中已有信仰但未建国 %d｜被呓语影响、还没信 %d｜开国者在路上 %d｜赶往城 %d｜排队中 %d）｜亚当不算在内"),
				Wandering, Believers, Whispered, Founders, Heading, Queued);
			UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 怪物 %d 只"), Monsters);
		}
	}

	{
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);

		UE_LOG(LogTemp, Display,
			TEXT("[XW.Sim] 出生池还剩 %d 个｜理性池余额 %.0f｜文明 %d 个｜城 %d 座"),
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
			UE_LOG(LogTemp, Display, TEXT("[XW.Chronicle] 共 %d 条：%s"), World.GetChronicle().Num(), *FString::Join(Parts, TEXT("、")));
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
				if (Got != Want) { Diff = I; UE_LOG(LogTemp, Display, TEXT("[XW.Sim]   原来：%s\n[XW.Sim]   重放：%s"), *Want, *Got); break; }
			}
			if (Diff == INDEX_NONE) { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 重放：指令日志逐条一致（%d 条）"), Lines.Num()); }
			else { UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 重放：第 %d 条起对不上（原来 %d 条、重放 %d 条）"), Diff + 1, Lines.Num(), World.CommandLog.Num()); }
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
				if (!Story) { UE_LOG(LogTemp, Display, TEXT("[XW.Story] 没有剧情「%s」"), *Id); continue; }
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
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 神谕：降下 %d · 完成 %d · 到期 %d · 反噬 %d"), World.GetChronicle().CountOf(EChronicleKind::OracleDealt),   // 玩家介入 D-3b / D-3c
			World.GetChronicle().CountOf(EChronicleKind::OracleFulfilled), World.GetChronicle().CountOf(EChronicleKind::OracleExpired), World.GetChronicle().CountOf(EChronicleKind::OracleBacklash));
		UE_LOG(LogTemp, Display, TEXT("[XW.Sim] 商路 %d 条"), World.TradeRoutes.Num());

		// 干跑问一次大模型（g5b）：放在「商路」那行之后，不影响长跑读数
		if (const int32 AskCiv = CVarSimAskCiv.GetValueOnGameThread(); AskCiv >= 0)
		{
			XWLLMAsk::Run(World, AskCiv, CVarSimAskGovernors.GetValueOnGameThread(), /*bBlocking*/ true, [&World]() -> const FXWWorld* { return &World; });
		}

		// 外交面板诊断（玩家介入 E-4c）：第 0 个文明的领袖条和面板；只读，不改世界
		if (CVarSimDiploProbe.GetValueOnGameThread() > 0)
		{
			TArray<FCivilizationHandle> ProbeCivs;
			World.GetEntities().GetAllCivilizations(ProbeCivs);
			FXWLeaderBarData Bar;
			int32 Viewer = 0;   // 挑第一个认识别国的文明
			for (; Viewer < ProbeCivs.Num(); ++Viewer)
			{
				XWDiploPanel::BuildLeaderBar(World, ProbeCivs[Viewer], Bar);
				if (Bar.Entries.Num() > 0) { break; }
			}
			if (ProbeCivs.IsValidIndex(Viewer))
			{
				const FCivilization* V = World.GetEntities().FindCivilization(ProbeCivs[Viewer]);
				UE_LOG(LogTemp, Display, TEXT("[XW.Diplo] 「%s」的领袖条 %d 个"), V ? *V->Name : TEXT("?"), Bar.Entries.Num());
				for (const FXWLeaderEntry& E : Bar.Entries) { UE_LOG(LogTemp, Display, TEXT("[XW.Diplo]   %s（首字 %s）"), *E.Tooltip, *E.Initial); }
				if (Bar.Entries.Num() > 0)
				{
					FXWDiploPanelData Panel;
					XWDiploPanel::Build(World, ProbeCivs[Viewer], Bar.Entries[0].Civ, Panel);
					TArray<FString> Lines;
					XWDiploPanel::Describe(Panel).ParseIntoArrayLines(Lines);
					for (const FString& L : Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Diplo] %s"), *L); }
				}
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
			if (!CA || !CB) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal] 没有有商路的两个文明")); }
			else
			{
				UE_LOG(LogTemp, Display, TEXT("[XW.Deal] 「%s」提给「%s」；对方对它的关系值 %.0f；「%s」金币 %.0f"), *CA->Name, *CB->Name, XWDiplomacy::GetOpinion(World, B, A), *CA->Name, CA->Treasury.Get(EYieldType::Gold));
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
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] %s：%s｜%s"), Title, V.bAccept ? TEXT("接受") : TEXT("不接受"), *V.Why);
					for (const FString& L : V.Lines) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal]     %s"), *L); }
					TArray<FDealItem> G2, W2;
					FString Why;
					const bool bOk = XWDiplomacy::MakeFairer(World, B, A, G, W, bDemand, G2, W2, Why);
					TArray<FString> GN, WN;
					for (const FDealItem& D : G2) { GN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
					for (const FDealItem& D : W2) { WN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal]   更公平：%s｜%s｜给 %s｜要 %s"), bOk ? TEXT("有还价") : TEXT("凑不出"), *Why, *FString::Join(GN, TEXT("、")), *FString::Join(WN, TEXT("、")));
				};
				TArray<FDealItem> None;
				if (!Lux.IsNone())
				{
					Show(TEXT("① 给 30 金币、要 1 份奇珍"), { Gold(30.0f) }, { Res(Lux) }, false);
					Show(TEXT("② 给 5 金币、要 1 份奇珍"), { Gold(5.0f) }, { Res(Lux) }, false);
					Show(TEXT("③ 索要 1 份奇珍"), None, { Res(Lux) }, true);
				}
				const float Half = FMath::FloorToFloat(CB->Treasury.Get(EYieldType::Gold) * 0.5f);
				if (Half >= 2.0f) { Show(*FString::Printf(TEXT("④ 给 1 金币、要 %.0f 金币（对方国库的一半）"), Half), { Gold(1.0f) }, { Gold(Half) }, false); }
				Show(TEXT("⑤ 白送 20 金币"), { Gold(20.0f) }, None, false);
				// 谈判桌的数据层走一遍（E-4d）：从能放的里摆一份，看态度、还价、提交后的答复和对方的话
				{
					FXWDealTableState State;
					State.Partner = B;
					TArray<FDealItem> Theirs, Mine;
					XWDealTable::GetPool(World, A, B, false, Theirs);
					XWDealTable::GetPool(World, A, B, true, Mine);
					const int32 LuxRow = Theirs.IndexOfByPredicate([](const FDealItem& D) { const FResourceDefinition* R = (EDealItemKind)D.Kind == EDealItemKind::Resource ? XWResources::Find(D.Id) : nullptr; return R && R->Class == EResourceClass::Luxury; });
					const int32 GoldRow = Mine.IndexOfByPredicate([](const FDealItem& D) { return (EDealItemKind)D.Kind == EDealItemKind::Gold; });
					if (LuxRow != INDEX_NONE) { XWDealTable::AddFromPool(World, A, State, false, LuxRow); }
					if (GoldRow != INDEX_NONE) { XWDealTable::AddFromPool(World, A, State, true, GoldRow); }
					FXWDealTableData Table;
					XWDealTable::Build(World, A, State, Table);
					TArray<FString> TableLines;
					XWDealTable::Describe(Table).ParseIntoArrayLines(TableLines);
					for (const FString& L : TableLines) { UE_LOG(LogTemp, Display, TEXT("[XW.Deal] 桌 %s"), *L); }
					TArray<FDealItem> G2, W2;
					FString Why;
					if (XWDiplomacy::MakeFairer(World, B, A, State.Gives, State.Wants, false, G2, W2, Why)) { State.Gives = G2; State.Wants = W2; }
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] 桌 还价：%s → 态度「%s」"), *Why, *XWDealTable::Attitude(World, A, State));
					for (const TCHAR* Moment : { TEXT("Greeting"), TEXT("FirstMeet"), TEXT("TheyDeclaredWar"), TEXT("WeDeclaredWar"), TEXT("Deal.Accept"), TEXT("Deal.Reject"), TEXT("Deal.Counter"), TEXT("Deal.CannotMeet"), TEXT("Reply.Accept"), TEXT("Reply.Reject") })
					{
						UE_LOG(LogTemp, Display, TEXT("[XW.Deal] 说话 %s：%s"), Moment, *XWLeaderLines::Pick(World, Moment, B, A));
					}
				}
				// 当场答复走一遍（提议 → 规则按估价答）
				if (!Lux.IsNone() && XWDiplomacy::ProposeDeal(World, A, B, { Gold(30.0f) }, { Res(Lux) }, false) == EDealResult::Ok)
				{
					FDealValuation V;
					const FCommandResult R = XWRules::AnswerDealNow(World, B, A, V);
					UE_LOG(LogTemp, Display, TEXT("[XW.Deal] 提 ① 后当场答：%s（%s）"), *R.Text, *V.Why);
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
	UE_LOG(LogTemp, Display, TEXT("[XW.Text] 剧情表%s：%d 段，其中布告 %d 条（%s）"),
		bStoryOk ? TEXT("重读完成") : TEXT("有错（见上，有错的段不进表；之前读过的话整份不换）"),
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
			TEXT("[XW.Turn] ⚠️ 当前关卡没有 XWDemoGameMode —— 这条命令只在游戏关卡里有用"));
		return;
	}

	Mode->StepTurns(Turns);   // 开着大模型时等每回合的回复回来再走下一回合（g5c）

	UE_LOG(LogTemp, Display, TEXT("[XW.Turn] 排了 %d 回合（开着大模型时等每回合的回复，边等边走），现在是第 %d 回合"),
		Turns, Mode->GetCurrentTurn());
}

} // namespace


/** ⭐ XW.Data.Reload —— 重读全部数据表（H-13，2026-09-26）。改完 `Content/XW/Data/` 里的表不用重新编译 */
static void ReloadDataTables()
{
	TArray<FString> Names;
	XWData::GetTableNames(Names);
	TArray<FString> Errors;
	const int32 Count = XWData::CheckAll(Errors);   // 与开局前的检查同一道（ER-6-10D D-0）
	UE_LOG(LogTemp, Display, TEXT("[XW.Data] 重读 %d 张表（%s）：%s"), Names.Num(), *FString::Join(Names, TEXT("、")),
		Count == 0 ? TEXT("没有错") : *FString::Printf(TEXT("⚠️ %d 处错，见上面的 Error"), Count));
}

static FAutoConsoleCommand GXWReloadDataTables(
	TEXT("XW.Data.Reload"),
	TEXT("重读 Content/XW/Data/ 下全部数据表并打印错误。用法：XW.Data.Reload"),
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
			UE_LOG(LogTemp, Display, TEXT("[XW.Skill] %s %s｜%s｜未换算"), GetSkillGradeName(Def.Grade), *Def.Name, *Def.Id.ToString());
			continue;
		}
		FString Weapons;
		for (ESkillWeapon W : Def.Weapons)
		{
			if (!Weapons.IsEmpty()) { Weapons += TEXT(" | "); }
			Weapons += GetSkillWeaponName(W);
		}
		UE_LOG(LogTemp, Display, TEXT("[XW.Skill] %s %s（%s）｜%s｜%s · %s · 距离 %s · %s · %s｜%s｜%s"),
			GetSkillGradeName(Def.Grade), *Def.Name, *Def.SourceName, *Def.Id.ToString(), GetSkillKindName(Def.Kind),
			*Weapons, Def.Range == INDEX_NONE ? TEXT("—") : *FString::FromInt(Def.Range),
			*Def.Target, *Def.Chance, *Def.Effect, *Def.Scaling);
	}
	UE_LOG(LogTemp, Display, TEXT("[XW.Skill] 中立构筑池 %d 条，显示 %d 条"), All.Num(), Shown);
}

/** ⭐ XW.Skill.List —— 看自带术式表读进来的样子（ER-6-10）。可带品级过滤：XW.Skill.List S；第一个参数写「中立」改列中立构筑池 */
static void ListSignatureSkills(const TArray<FString>& Args)
{
	if (Args.Num() > 0 && Args[0] == TEXT("中立")) { ListNeutralSkills(Args); return; }

	const TArray<FSignatureSkillDef>& All = XWSignatureSkills::GetAll();
	int32 Shown = 0;
	for (const FSignatureSkillDef& Def : All)
	{
		if (Args.Num() > 0 && Args[0] != GetSkillGradeId(Def.Grade)) { continue; }
		++Shown;
		UE_LOG(LogTemp, Display, TEXT("[XW.Skill] %s %s（%s）｜%s%s · %s · 距离 %s · %s · %s｜%s｜%s%s"),
			GetSkillGradeName(Def.Grade), *Def.Name, *Def.SourceName, GetSkillKindName(Def.Kind),
			Def.Duration == INDEX_NONE ? TEXT("") : *FString::Printf(TEXT("（%d 回合）"), Def.Duration),
			GetSkillWeaponName(Def.Weapon), Def.Range == INDEX_NONE ? TEXT("—") : *FString::FromInt(Def.Range),
			*Def.Target, *Def.Chance, *Def.Effect, *Def.Scaling,
			Def.IsReservedForPathway() ? *FString::Printf(TEXT("｜神赐：%s"), *Def.Pathway.ToString()) : TEXT(""));
	}
	UE_LOG(LogTemp, Display, TEXT("[XW.Skill] 自带术式表 %d 条，显示 %d 条"), All.Num(), Shown);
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
		const FString Shape = D.Slot == EEquipSlot::MainHand
			? FString::Printf(TEXT("%s手 · %s · 射程 %d · 防具最多 %d 档"), D.bTwoHanded ? TEXT("双") : TEXT("单"), GetSkillWeaponName(D.Weapon), D.Range, D.MaxArmorTier)
			: (D.Slot == EEquipSlot::Armor ? FString::Printf(TEXT("第 %d 档"), D.ArmorTier) : FString());
		UE_LOG(LogTemp, Display, TEXT("[XW.Equip] %s %s（%s）｜%s｜%s｜料 安抚物 %d · 战略 %d · 奇珍 %d · 金 %.0f"),
			GetEquipSlotName(D.Slot), *D.Name, *D.Id.ToString(), *Shape, *Bonus, D.Appeasements, D.StrategicUnits, D.LuxuryUnits, D.GoldCost);
	}
	for (const FEquipmentSetDef& S : XWEquipment::GetSets())
	{
		UE_LOG(LogTemp, Display, TEXT("[XW.Equip] 套 %s ← %s｜倾向 %s %+.0f%%｜区间 ±%.0f%%"), *S.Name, *S.Improvement.ToString(),
			S.BiasAttribute == EAttribute::Num ? TEXT("无") : GetAttributeName(S.BiasAttribute), S.BiasPercent, S.SpreadPercent);
	}
	UE_LOG(LogTemp, Display, TEXT("[XW.Equip] 装备表 %d 件，显示 %d 件；套 %d 种"), XWEquipment::GetAll().Num(), Shown, XWEquipment::GetSets().Num());
}

static FAutoConsoleCommand GXWListEquipment(
	TEXT("XW.Equip.List"),
	TEXT("列装备表（Equipment.csv）与七套（EquipmentSets.csv）。用法：XW.Equip.List [主手 | 副手 | 防具]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ListEquipment));

static FAutoConsoleCommand GXWListSignatureSkills(
	TEXT("XW.Skill.List"),
	TEXT("列自带术式表（SignatureSkills.csv）或中立构筑池（NeutralSkills.csv）。用法：XW.Skill.List [品级] | XW.Skill.List 中立 [品级]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ListSignatureSkills));

static FAutoConsoleCommand GXWReloadNoticeText(
	TEXT("XW.Text.Reload"),
	TEXT("重读剧情表 Content/XW/Text/Story/（布告也在里面）并打印校验结果。用法：XW.Text.Reload"),
	FConsoleCommandDelegate::CreateStatic(&ReloadNoticeText));

static FAutoConsoleCommand GXWGenerateCharacters(
	TEXT("XW.Characters.Generate"),
	TEXT("批量生成角色写进 Saved/XW/Characters.json。用法：XW.Characters.Generate [个数=300] [种子]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&GenerateCharacters));

static FAutoConsoleCommand GXWRunSimulation(
	TEXT("XW.Sim.Run"),
	TEXT("无头跑一局真开局并打印统计。用法：XW.Sim.Run [回合=60] [种子] [宽] [高]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RunSimulation));

/** XW.Replay <存档名>（AI g7）：读档，照存档时那份指令日志和回放日志往下走到日志末尾，报告和原来是否逐条一致 */
static void ReplayFromSave(const TArray<FString>& Args)
{
	UWorld* World = GWorld;
	AXWDemoGameMode* Mode = World ? World->GetAuthGameMode<AXWDemoGameMode>() : nullptr;
	if (!Mode) { UE_LOG(LogTemp, Warning, TEXT("[XW.Replay] ⚠️ 当前关卡没有 XWDemoGameMode —— 只在游戏关卡里有用")); return; }
	if (Args.Num() == 0) { UE_LOG(LogTemp, Display, TEXT("[XW.Replay] 用法：XW.Replay <存档名>（存档目录里的文件名，不带扩展名，例如 Quick、Auto_0010）")); return; }
	FString Error;
	if (!Mode->StartReplay(Args[0], Error)) { UE_LOG(LogTemp, Warning, TEXT("[XW.Replay] %s"), *Error); }
}

static FAutoConsoleCommand GXWReplay(
	TEXT("XW.Replay"),
	TEXT("从存档重放（AI g7）：读档，大模型的答案和玩家的令照日志来，走到日志末尾停下并比对指令。用法：XW.Replay <存档名>"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ReplayFromSave));

static FAutoConsoleCommand GXWStepTurns(
	TEXT("XW.Turn.Step"),
	TEXT("让正在跑的这一局往前走几回合（⚠️ 只在游戏关卡里有效）。用法：XW.Turn.Step [回合=1]"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&StepTurns));
