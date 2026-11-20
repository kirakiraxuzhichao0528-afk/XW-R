// Copyright Epic Games, Inc. All Rights Reserved.

// C3 巡检（2026-11-20，主会话转用户：界面偏移、重叠一次查全）：开发命令 XW.UI.Sweep <标签> [quit] [只截名字以它开头的]
// 依次打开全部 C3 界面（走 XW.UI.Show 同一套），每个界面停一会儿截一张带界面的图，
// 存到 Saved/XW/Sweep/<标签>/<序号>_<界面名>.png（标签一般写分辨率，如 1280x720）。截完可选退出。
// 只截游戏视口（FScreenshotRequest），不截桌面、不抢焦点。

#include "UI/C3/SXWLayerHost.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Containers/Ticker.h"
#include "UnrealClient.h"

namespace XWC3SweepImpl
{
	struct FShot { const TCHAR* Name; const TCHAR* Command; };

	// 名字 = 文件名里的界面名；命令 = 打开它的控制台命令（空 = 只截当前，例如年里大地图）
	const FShot Shots[] = {
		{ TEXT("Board"), TEXT("XW.UI.Show Board") },
		{ TEXT("BoardCourt"), TEXT("XW.UI.Show BoardCourt") },
		{ TEXT("BoardMenu"), TEXT("XW.UI.Show BoardMenu") },
		{ TEXT("CourtEntry"), TEXT("XW.UI.Show CourtEntry") },
		{ TEXT("CourtBanner"), TEXT("XW.UI.Show CourtBanner") },
		{ TEXT("Court"), TEXT("XW.UI.Show Court") },
		{ TEXT("Oracle"), TEXT("XW.UI.Show Oracle") },
		{ TEXT("OracleCard"), TEXT("XW.UI.Show OracleCard") },
		{ TEXT("OracleHover"), TEXT("XW.UI.Show OracleHover") },
		{ TEXT("Memorials"), TEXT("XW.UI.Show Memorials") },
		{ TEXT("Docs"), TEXT("XW.UI.Show Docs") },
		{ TEXT("DocsOthers"), TEXT("XW.UI.Show DocsOthers") },
		{ TEXT("DocsYear"), TEXT("XW.UI.Show DocsYear") },
		{ TEXT("Council"), TEXT("XW.UI.Show Council") },
		{ TEXT("Summons"), TEXT("XW.UI.Show Summons") },
		{ TEXT("SmallCouncil"), TEXT("XW.UI.Show SmallCouncil") },
		{ TEXT("Talk"), TEXT("XW.UI.Show Talk") },
		{ TEXT("Edict"), TEXT("XW.UI.Show Edict") },
		{ TEXT("EdictStep2"), TEXT("XW.UI.Show EdictStep.2") },
		{ TEXT("SecretOrder"), TEXT("XW.UI.Show SecretOrder") },
		{ TEXT("CourtEnd"), TEXT("XW.UI.Show CourtEnd") },
		{ TEXT("Map"), TEXT("XW.UI.Show Hud Full") },   // 临世结束后常驻层才在：地图、透镜图例、万门归一放到这里
		{ TEXT("MapLegend"), TEXT("XW.UI.Show LensLegend") },
		{ TEXT("MapLegendOff"), TEXT("XW.UI.Show LensLegend") },   // 再按一次收起图例，后面的截图不被它挡
		{ TEXT("AllGates"), TEXT("XW.UI.Show AllGates") },
		{ TEXT("OracleReveal"), TEXT("XW.UI.Show OracleReveal") },
		{ TEXT("YearReport"), TEXT("XW.UI.Show YearReport") },
		{ TEXT("YearReport2"), TEXT("XW.UI.Show YearPage.2") },
		{ TEXT("Events"), TEXT("XW.UI.Show Events") },
		{ TEXT("Person"), TEXT("XW.UI.Show Person") },
		{ TEXT("PersonHeart"), TEXT("XW.UI.Show Person 0 Heart") },
		{ TEXT("City"), TEXT("XW.UI.Show City") },
		{ TEXT("City2"), TEXT("XW.UI.Show City 0 1") },
		{ TEXT("Regime"), TEXT("XW.UI.Show Regime") },
		{ TEXT("RegimePolicies"), TEXT("XW.UI.Show Regime Policies") },
		{ TEXT("RegimeFactions"), TEXT("XW.UI.Show Regime Factions") },
		{ TEXT("Errands"), TEXT("XW.UI.Show Errands") },
		{ TEXT("Chronicle"), TEXT("XW.UI.Show Chronicle") },
		{ TEXT("Diplomacy"), TEXT("XW.UI.Show Diplomacy") },
		{ TEXT("DiplomacyWars"), TEXT("XW.UI.Show Diplomacy Wars") },
		{ TEXT("Stars"), TEXT("XW.UI.Show Stars") },
		{ TEXT("GodWar"), TEXT("XW.UI.Show GodWar") },
		{ TEXT("Battle"), TEXT("XW.UI.Show Battle") },
		{ TEXT("BattleResult"), TEXT("XW.UI.Show BattleResult") },
		{ TEXT("Market"), TEXT("XW.UI.Show Market") },
		{ TEXT("MarketAuction"), TEXT("XW.UI.Show Market Auction") },
		{ TEXT("Explore"), TEXT("XW.UI.Show Explore") },
		{ TEXT("ExploreRoot"), TEXT("XW.UI.Show Explore Root") },
		{ TEXT("Tile"), TEXT("XW.UI.Show Tile 0") },
		{ TEXT("EraBanner"), TEXT("XW.UI.Show EraBanner") },
		{ TEXT("MainMenu"), TEXT("XW.UI.Show MainMenu") },
		{ TEXT("Pause"), TEXT("XW.UI.Show Pause") },
		{ TEXT("Settings0"), TEXT("XW.UI.Show Settings Display") },
		{ TEXT("Settings1"), TEXT("XW.UI.Show Settings Interface") },
		{ TEXT("Settings2"), TEXT("XW.UI.Show Settings Game") },
		{ TEXT("Settings3"), TEXT("XW.UI.Show Settings Model") },
		{ TEXT("Settings4"), TEXT("XW.UI.Show Settings Keys") },
		{ TEXT("Save"), TEXT("XW.UI.Show Save") },
		{ TEXT("Load"), TEXT("XW.UI.Show Load") },
		{ TEXT("Credits"), TEXT("XW.UI.Show Credits") },
		{ TEXT("NewGame"), TEXT("XW.UI.Show NewGame Map") },
		{ TEXT("NewGameLook"), TEXT("XW.UI.Show NewGame Look") },
		{ TEXT("Capital"), TEXT("XW.UI.Show Capital") },
		{ TEXT("Ending"), TEXT("XW.UI.Show Ending") },
		{ TEXT("EndingHistory"), TEXT("XW.UI.Show Ending Other History") },
	};
	constexpr float OpenWait = 2.5f;   // 打开后等几秒再截（一句一句放、淡入）
	constexpr float ShotWait = 1.0f;   // 截完等几秒再开下一个（截图写盘）

	void Run(const FString& Command)
	{
		if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->ConsoleCommand(Command); }
	}

	void Step(int32 Index, FString Tag, bool bQuit, FString Only)
	{
		const int32 Count = UE_ARRAY_COUNT(Shots);
		while (Index < Count && !Only.IsEmpty() && !FString(Shots[Index].Name).StartsWith(Only)) { ++Index; }   // 只截名字以 Only 开头的几张（补截用）
		if (Index >= Count)
		{
			UE_LOG(LogTemp, Display, TEXT("[XW.UI.Sweep] done %d shots -> Saved/XW/Sweep/%s"), Count, *Tag);
			if (bQuit) { FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { Run(TEXT("quit")); return false; }), 3.f); }
			return;
		}
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ClearAll(); }   // 上一个界面关掉（常驻层留着）
		const FShot& S = Shots[Index];
		Run(S.Command);
		UE_LOG(LogTemp, Display, TEXT("[XW.UI.Sweep] %d/%d %s: %s"), Index + 1, Count, S.Name, S.Command);
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("Sweep") / Tag / FString::Printf(TEXT("%02d_%s.png"), Index + 1, S.Name));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([File, Index, Tag, bQuit, Only](float)
		{
			FScreenshotRequest::RequestScreenshot(File, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Index, Tag, bQuit, Only](float) { Step(Index + 1, Tag, bQuit, Only); return false; }), ShotWait);
			return false;
		}), OpenWait);
	}

	FAutoConsoleCommand GXWUISweep(TEXT("XW.UI.Sweep"),
		TEXT("C3: open every screen in turn and take a screenshot with UI of each (layout check). Usage: XW.UI.Sweep <tag, e.g. 1280x720> [quit | -] [only screens whose name starts with this]. Files: Saved/XW/Sweep/<tag>/<nn>_<screen>.png"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Tag = Args.Num() > 0 ? Args[0] : FString(TEXT("default"));
			const bool bQuit = Args.Num() > 1 && Args[1].Equals(TEXT("quit"), ESearchCase::IgnoreCase);
			Step(0, Tag, bQuit, Args.Num() > 2 ? Args[2] : FString());
		}));
}
