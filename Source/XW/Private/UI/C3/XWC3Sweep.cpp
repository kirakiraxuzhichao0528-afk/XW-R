// Copyright Epic Games, Inc. All Rights Reserved.

// 界面巡检（界面偏移、重叠一次查全）：开发命令 XW.UI.Sweep <标签> [quit] [只截名字以它开头的]
// 依次打开全部 C3 界面（走 XW.UI.Show 同一套），每个界面停一会儿截一张带界面的图，
// 存到 Saved/XW/Sweep/<标签>/<序号>_<界面名>.png（标签一般写分辨率，如 1280x720）。截完可选退出。
// 只截游戏视口（FScreenshotRequest），不截桌面、不抢焦点。

#include "UI/C3/SXWLayerHost.h"
#include "Entity/EntityRegistry.h"
#include "World/XWWorld.h"
#include "UI/C3/XWC3Court.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Containers/Ticker.h"
#include "UnrealClient.h"
#include "Game/XWGameLog.h"

namespace XWC3SweepImpl
{
	struct FShot { const TCHAR* Name; const TCHAR* Command; };

	// 名字 = 文件名里的界面名；命令 = 打开它的控制台命令（空 = 只截当前，例如年里大地图）
	const FShot Shots[] = {
		{ TEXT("Board"), TEXT("XW.Inst.Found Inst.Senate|XW.UI.Show Board") },   // 议事会是固定的第三段：元老院要在进临世之前立，段才排得进去
		{ TEXT("BoardCourt"), TEXT("XW.UI.Show BoardCourt") },
		{ TEXT("BoardMenu"), TEXT("XW.UI.Show BoardMenu") },
		{ TEXT("CourtEntry"), TEXT("XW.UI.Show CourtEntry") },
		{ TEXT("CourtBanner"), TEXT("XW.UI.Show CourtBanner") },
		{ TEXT("Court"), TEXT("XW.UI.Show Court") },
		{ TEXT("Oracle"), TEXT("XW.UI.Show Oracle") },
		{ TEXT("OracleCard"), TEXT("XW.UI.Show OracleCard") },
		{ TEXT("OracleHover"), TEXT("XW.UI.Show OracleHover") },
		{ TEXT("Memorials"), TEXT("XW.Court goto Seg.Memorials|XW.UI.Show Memorials") },
		{ TEXT("Council"), TEXT("XW.UI.Show Council") },   // 固定段：要在批阅文书之前截（截文书会把固定段走完）
		{ TEXT("Docs"), TEXT("XW.UI.Show Docs") },
		{ TEXT("DocsOthers"), TEXT("XW.Court goto Seg.Docs|XW.UI.Show DocsOthers") },
		{ TEXT("DocsYear"), TEXT("XW.UI.Show DocsYear") },
		{ TEXT("Summons"), TEXT("XW.UI.Show Summons") },
		{ TEXT("SmallCouncil"), TEXT("XW.UI.Show SmallCouncil") },
		{ TEXT("Talk"), TEXT("XW.Talk open Council -|XW.UI.Show Talk") },
		{ TEXT("Edict"), TEXT("XW.UI.Show Edict") },
		{ TEXT("EdictStep2"), TEXT("XW.UI.Show Edict|XW.UI.Show EdictGate.Gate.Policy") },
		{ TEXT("SecretOrder"), TEXT("XW.Inst.Found Inst.SecretGuard|XW.UI.Show SecretOrder") },   // 密令段要先立影の聖典
		{ TEXT("GodWar"), TEXT("XW.UI.Show GodWar") },   // 神战是谕令单里的一门：临世还开着时截
		{ TEXT("CourtEnd"), TEXT("XW.UI.Show CourtEnd") },
		{ TEXT("Map"), TEXT("XW.Court end|XW.UI.Show Lens Map|XW.UI.Show Hud Full") },   // 临世结束后常驻层才在：地图、透镜图例、万门归一放到这里
		{ TEXT("MapLegend"), TEXT("XW.UI.Show LensLegend") },
		{ TEXT("MapLegendOff"), TEXT("XW.UI.Show LensLegend") },   // 再按一次收起图例，后面的截图不被它挡
		{ TEXT("AllGates"), TEXT("XW.UI.Show AllGates") },
		{ TEXT("OracleReveal"), TEXT("XW.UI.Show AllGatesCancel|XW.Court card HighPriestess Cups|XW.Court power LookPerson|XW.UI.Show OracleReveal") },   // 先换一张能用权能完成的牌、完成它
		{ TEXT("YearReport"), TEXT("XW.UI.Show YearReport") },
		{ TEXT("YearReport2"), TEXT("XW.UI.Show YearReport|XW.UI.Show YearPage.2") },
		{ TEXT("Events"), TEXT("XW.UI.Show EventCard WarOnUs") },   // 大事卡队列空时整屏没东西：截一张样例卡
		{ TEXT("Person"), TEXT("XW.UI.Show Person") },
		{ TEXT("PersonHeart"), TEXT("XW.UI.Show Person 0 Heart") },
		{ TEXT("City"), TEXT("XW.UI.Show City") },
		{ TEXT("City2"), TEXT("XW.UI.Show City 0 2") },
		{ TEXT("Regime"), TEXT("XW.UI.Show Regime") },
		{ TEXT("RegimePolicies"), TEXT("XW.UI.Show Regime Policies") },
		{ TEXT("RegimeFactions"), TEXT("XW.UI.Show Regime Factions") },
		{ TEXT("Errands"), TEXT("XW.UI.Show Errands") },
		{ TEXT("Chronicle"), TEXT("XW.UI.Show Chronicle") },
		{ TEXT("Diplomacy"), TEXT("XW.UI.Show Diplomacy") },
		{ TEXT("DiplomacyWars"), TEXT("XW.UI.Show Diplomacy Wars") },
		{ TEXT("Stars"), TEXT("XW.UI.Show Stars") },
		{ TEXT("Battle"), TEXT("XW.Battle.Sample|XW.UI.Show Battle") },   // 新开局没有仗：记一场样例仗
		{ TEXT("BattleResult"), TEXT("XW.UI.Show BattleResult") },
		{ TEXT("Market"), TEXT("XW.UI.Show Market") },
		{ TEXT("MarketAuction"), TEXT("XW.UI.Show Market Auction") },
		{ TEXT("Explore"), TEXT("XW.UI.Show Explore") },
		{ TEXT("ExploreRoot"), TEXT("XW.UI.Show Explore Root") },
		{ TEXT("Tile"), TEXT("XW.UI.Show Tile {CapitalTile}") },
		{ TEXT("EraBanner"), TEXT("XW.Era Classical|XW.UI.Show EraBanner Classical") },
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

	/** 一张截图前要跑的几条命令（「a|b」隔 0.7 秒一条，先备好状态再开界面）；{CapitalTile} 换成本国首都的格 */
	void RunAll(const FString& Commands)
	{
		FString All = Commands;
		if (All.Contains(TEXT("{CapitalTile}")))
		{
			int32 Tile = 0;
			if (const FXWWorld* W = XWC3Court::World())
			{
				TArray<FCityHandle> Cities;
				W->GetCities().GetCitiesOf(XWC3Court::YogCiv(), Cities);
				if (Cities.Num() > 0) { if (const FCity* C = W->GetCities().Find(Cities[0])) { Tile = C->CenterTile; } }
			}
			All.ReplaceInline(TEXT("{CapitalTile}"), *FString::FromInt(Tile));
		}
		TArray<FString> Parts;
		All.ParseIntoArray(Parts, TEXT("|"));
		for (int32 I = 0; I < Parts.Num(); ++I)
		{
			const FString One = Parts[I].TrimStartAndEnd();
			if (I == 0) { Run(One); continue; }
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([One](float) { Run(One); return false; }), 0.7f * I);
		}
	}

	void Step(int32 Index, FString Tag, bool bQuit, FString Only)
	{
		const int32 Count = UE_ARRAY_COUNT(Shots);
		while (Index < Count && !Only.IsEmpty() && !FString(Shots[Index].Name).StartsWith(Only)) { ++Index; }   // 只截名字以 Only 开头的几张（补截用）
		if (Index >= Count)
		{
			UE_LOG(LogXW, Display, TEXT("[XW.UI.Sweep] done %d shots -> Saved/XW/Sweep/%s"), Count, *Tag);
			if (bQuit) { FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { Run(TEXT("quit")); return false; }), 3.f); }
			return;
		}
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ClearAll(); }   // 上一个界面关掉（常驻层留着）
		const FShot& S = Shots[Index];
		RunAll(S.Command);
		UE_LOG(LogXW, Display, TEXT("[XW.UI.Sweep] %d/%d %s: %s"), Index + 1, Count, S.Name, S.Command);
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("Sweep") / Tag / FString::Printf(TEXT("%02d_%s.png"), Index + 1, S.Name));
		const float Wait = OpenWait + 0.7f * FString(S.Command).Len() / 1000.f + (FString(S.Command).Contains(TEXT("|")) ? 1.5f : 0.f);   // 多条命令的多等一会儿
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([File, Index, Tag, bQuit, Only](float)
		{
			FScreenshotRequest::RequestScreenshot(File, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Index, Tag, bQuit, Only](float) { Step(Index + 1, Tag, bQuit, Only); return false; }), ShotWait);
			return false;
		}), Wait);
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
