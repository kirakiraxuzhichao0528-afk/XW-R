// Copyright Epic Games, Inc. All Rights Reserved.

// C3 新界面的开发命令（规格-00-样式板 第一节）：XW.UI.Board 打开样式板（XW.UI.Board Court 第二页）；XW.UI.Show <名> 直接打开一张界面。
// 这一步只认 Board，以后每步加一张。

#include "UI/C3/SXWLayerHost.h"
#include "Game/XWDemoPlayerController.h"
#include "Game/XWGameUserSettings.h"
#include "Engine/World.h"
#include "UI/C3/SXWLensBox.h"
#include "UI/C3/SXWStyleBoard.h"
#include "UI/C3/SXWCourtDialogs.h"
#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWOraclePage.h"
#include "UI/C3/SXWPetitionPaper.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/SXWDocsPage.h"
#include "UI/C3/SXWBattleView.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/SXWEraBanner.h"
#include "UI/C3/SXWNoticeCard.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWAllGates.h"
#include "UI/C3/SXWEdictSheet.h"
#include "UI/C3/XWC3Menus.h"
#include "UI/C3/SXWEventCards.h"
#include "UI/C3/SXWHud.h"
#include "UI/C3/SXWOracleReveal.h"
#include "UI/C3/SXWYearReport.h"
#include "UI/C3/SXWRegimePanel.h"
#include "UI/C3/SXWShellPages.h"
#include "UI/C3/SXWNewGamePage.h"
#include "UI/C3/SXWEnding.h"
#include "UI/C3/SXWErrandsPanel.h"
#include "UI/C3/SXWTalkWindow.h"
#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWMarketPanel.h"
#include "UI/C3/SXWExplorePanel.h"
#include "UI/C3/SXWTileCard.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Stars.h"
#include "UI/C3/XWC3Person.h"
#include "Core/XWText.h"
#include "Internationalization/Internationalization.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/XWWorld.h"
#include "HAL/IConsoleManager.h"
#include "Game/XWGameLog.h"

namespace XWC3Commands
{
	/** 开发命令在局内开主菜单、暂停、结局：先登记外壳宿主，和正式流程一样（否则截图里这几项是假灰） */
	void DevRegisterShellHost()
	{
		UWorld* Wd = GWorld;
		if (AXWDemoPlayerController* PC = Wd ? Cast<AXWDemoPlayerController>(Wd->GetFirstPlayerController()) : nullptr) { PC->RegisterShellHost(); }
	}

	// 样式板两页与样式板上的右键菜单；认得返回 true
	static bool ShowBoardScreen(const TSharedPtr<SXWLayerHost>& Host, const FString& Name)
	{
		if (Name.Equals(TEXT("Board"), ESearchCase::IgnoreCase))
		{
			Host->ClearAll();
			Host->Push(SXWLayerHost::ELayer::Page, SNew(SXWStyleBoard));
			return true;
		}
		if (Name.Equals(TEXT("BoardCourt"), ESearchCase::IgnoreCase))   // 样式板第二页：C3 各步新加的部件
		{
			Host->ClearAll();
			Host->Push(SXWLayerHost::ELayer::Page, SNew(SXWStyleBoard).bCourtPage(true));
			return true;
		}
		if (Name.Equals(TEXT("BoardMenu"), ESearchCase::IgnoreCase))   // 在样式板的「卡丽丝」上出右键菜单（截图核对用）
		{
			Host->ShowMenuAtDesign(SXWStyleBoard::MakeMenu(), FVector2D(240.0, 656.0));
			return true;
		}
		return false;
	}

	// 临世外壳、神谕、呈册、批阅文书、议事会与召见；认得返回 true
	static bool ShowCourtScreen(const TSharedPtr<SXWLayerHost>& Host, const FString& Name)
	{
		// 临世外壳与外壳之外的三张、教学（流程接上以前都由这里打开）
		if (Name.Equals(TEXT("Court"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); return true; }
		if (Name.Equals(TEXT("Guide"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(true); return true; }
		if (Name.Equals(TEXT("CourtEntry"), ESearchCase::IgnoreCase)) { Host->ClearAll(); XWC3CourtDialogs::ShowEntry(); return true; }
		if (Name.Equals(TEXT("CourtEnd"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); XWC3CourtDialogs::ShowEndConfirm(); return true; }
		if (Name.Equals(TEXT("CourtBanner"), ESearchCase::IgnoreCase)) { Host->ClearAll(); XWC3CourtDialogs::ShowBanner(); return true; }
		// 神谕页（结算再看一遍）、浮层、第二屏停在第一个亮的花色上（截图用）
		if (Name.Equals(TEXT("Oracle"), ESearchCase::IgnoreCase)) { XWC3Oracle::ResetSeen(); SXWCourtShell::Open(false); return true; }
		if (Name.Equals(TEXT("OracleCard"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); XWC3Oracle::ShowOverlay(); return true; }
		if (Name.Equals(TEXT("OracleHover"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); XWC3Oracle::DevHoverFirstLit(); return true; }
		// 呈册（在神谕段先走到呈册；已走过呈册打一行提示）
		if (Name.Equals(TEXT("Memorials"), ESearchCase::IgnoreCase))
		{
			SXWCourtShell::Open(false);
			const FXWWorld* W = XWC3Court::World();
			const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
			if (S && S->Id == FName(TEXT("Seg.Oracle"))) { FXWCommand C; C.Verb = ECommandVerb::CourtNext; XWC3Court::Issue(C); }
			else if (!S || S->Id != FName(TEXT("Seg.Memorials"))) { UE_LOG(LogXW, Display, TEXT("[XW.UI] memorials already passed this court; open another with XW.Court open")); }
			return true;
		}
		// 批阅文书（开临世、走完固定段、去批阅文书）；截图用：停在一枚印上、拿起一枚印、展开其他处理
		if (Name.Equals(TEXT("Docs"), ESearchCase::IgnoreCase))
		{
			SXWCourtShell::Open(false);
			const FXWWorld* W = XWC3Court::World();
			for (int32 Guard = 0; W && Guard < 8; ++Guard)
			{
				const FCourtSegmentDef* S = XWCourtDay::GetCurrentSegment(*W);
				if (!S || !S->bFixed) { break; }
				FXWCommand C; C.Verb = ECommandVerb::CourtNext; XWC3Court::Issue(C);
			}
			FXWCommand G; G.Verb = ECommandVerb::CourtGoTo; G.Id = TEXT("Seg.Docs");
			XWC3Court::Issue(G);
			SXWCourtShell::ShowSegmentForDev();
			return true;
		}
		if (Name.StartsWith(TEXT("DocsHover."), ESearchCase::IgnoreCase)) { XWC3Docs::DevHover(FName(*Name.RightChop(10))); return true; }   // DocsHover.Act.Approve
		if (Name.StartsWith(TEXT("DocsPick."), ESearchCase::IgnoreCase)) { XWC3Docs::DevPick(FName(*Name.RightChop(9))); return true; }
		if (Name.Equals(TEXT("DocsOthers"), ESearchCase::IgnoreCase)) { XWC3Docs::DevOthers(); return true; }
		if (Name.Equals(TEXT("DocsStamp"), ESearchCase::IgnoreCase)) { XWC3Docs::DevStamp(); return true; }
		// 议事会（开临世走到议事会段）、召见 / 密室小议（走完固定段去那一段）、开着的群聊；截图用的几样
		if (Name.Equals(TEXT("Council"), ESearchCase::IgnoreCase) || Name.Equals(TEXT("Summons"), ESearchCase::IgnoreCase) || Name.Equals(TEXT("SmallCouncil"), ESearchCase::IgnoreCase))
		{
			SXWCourtShell::Open(false);
			const FXWWorld* W = XWC3Court::World();
			const FName Want = FName(*(TEXT("Seg.") + Name));
			for (int32 Guard = 0; W && Guard < 8; ++Guard)
			{
				const FCourtSegmentDef* S = XWCourtDay::GetCurrentSegment(*W);
				if (!S || !S->bFixed || S->Id == Want) { break; }
				FXWCommand C; C.Verb = ECommandVerb::CourtNext; XWC3Court::Issue(C);
			}
			const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
			if (S && S->Id != Want) { FXWCommand G; G.Verb = ECommandVerb::CourtGoTo; G.Id = Want; XWC3Court::Issue(G); }
			SXWCourtShell::ShowSegmentForDev();
			return true;
		}
		return false;
	}

	// 议事截图用的几步、谕令单与密令；认得返回 true
	static bool ShowTalkEdictScreen(const FString& Name)
	{
		if (Name.Equals(TEXT("Talk"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); return true; }
		if (Name.StartsWith(TEXT("TalkMenu."), ESearchCase::IgnoreCase)) { XWC3Talk::DevMenuOnLine(FCString::Atoi(*Name.RightChop(9))); return true; }
		if (Name.StartsWith(TEXT("TalkPick."), ESearchCase::IgnoreCase)) { XWC3Talk::DevPick(FCString::Atoi(*Name.RightChop(9))); return true; }
		if (Name.StartsWith(TEXT("TalkStep."), ESearchCase::IgnoreCase)) { XWC3Talk::DevStep(FCString::Atoi(*Name.RightChop(9))); return true; }
		if (Name.Equals(TEXT("CouncilOpen"), ESearchCase::IgnoreCase)) { XWC3Talk::DevOpenCouncil(); return true; }
		// 谕令单完整版第一步、密令（走完固定段去密令段）；截图用：跳步、选一门、选一道
		if (Name.Equals(TEXT("Edict"), ESearchCase::IgnoreCase))   // 临世里：开外壳再开谕令单；临世之间只开谕令单（开外壳会真的开一次临世、判上一张神谕）
		{
			const FXWWorld* W = XWC3Court::World();
			if (W && W->Court.Segment != INDEX_NONE) { SXWCourtShell::Open(false); }
			XWC3Edict::OpenFull();
			return true;
		}
		if (Name.Equals(TEXT("SecretOrder"), ESearchCase::IgnoreCase))
		{
			SXWCourtShell::Open(false);
			const FXWWorld* W = XWC3Court::World();
			for (int32 Guard = 0; W && Guard < 8; ++Guard)
			{
				const FCourtSegmentDef* S = XWCourtDay::GetCurrentSegment(*W);
				if (!S || !S->bFixed) { break; }
				FXWCommand C; C.Verb = ECommandVerb::CourtNext; XWC3Court::Issue(C);
			}
			FXWCommand G; G.Verb = ECommandVerb::CourtGoTo; G.Id = TEXT("Seg.SecretOrder");
			const FCommandResult R = XWC3Court::Issue(G);
			if (!R.bOk) { UE_LOG(LogXW, Display, TEXT("[XW.UI] secret order segment: %s %s"), *R.Code, *R.Text); }
			SXWCourtShell::ShowSegmentForDev();
			return true;
		}
		return false;
	}

	// 局内各面板、主菜单与存读档、常驻层、年报与神谕揭晓、关闭；认得返回 true
	static bool ShowPanelScreen(const TSharedPtr<SXWLayerHost>& Host, const FString& Name)
	{
		if (Name.Equals(TEXT("RegimeClose"), ESearchCase::IgnoreCase)) { XWC3Regime::Close(); return true; }
		if (Name.Equals(TEXT("Market"), ESearchCase::IgnoreCase)) { XWC3Market::Open(0); return true; }   // 集市（货单）
		if (Name.Equals(TEXT("Explore"), ESearchCase::IgnoreCase)) { XWC3Explore::Open(); return true; }   // 探索点与神迹
		if (Name.Equals(TEXT("TileClose"), ESearchCase::IgnoreCase)) { XWC3Tile::Close(); return true; }
		if (Name.Equals(TEXT("City"), ESearchCase::IgnoreCase)) { XWC3City::OpenIndex(INDEX_NONE, INDEX_NONE); return true; }   // 城市面板（本国首都）
		// 主菜单（压在当前关卡上，截图用）、暂停、设置、存档、读档、制作人员
		if (Name.Equals(TEXT("MainMenu"), ESearchCase::IgnoreCase)) { DevRegisterShellHost(); XWC3ShellPages::OpenMainMenu(); return true; }
		if (Name.Equals(TEXT("Pause"), ESearchCase::IgnoreCase)) { DevRegisterShellHost(); XWC3ShellPages::OpenPause(); return true; }
		if (Name.Equals(TEXT("Save"), ESearchCase::IgnoreCase)) { XWC3ShellPages::OpenSaves(true); return true; }
		if (Name.Equals(TEXT("Load"), ESearchCase::IgnoreCase)) { XWC3ShellPages::OpenSaves(false); return true; }
		if (Name.Equals(TEXT("Credits"), ESearchCase::IgnoreCase)) { XWC3ShellPages::OpenCredits(); return true; }
		if (Name.Equals(TEXT("Hud"), ESearchCase::IgnoreCase)) { XWC3Hud::Open(); return true; }   // 常驻层（页头与警报行）
		if (Name.Equals(TEXT("LensLegend"), ESearchCase::IgnoreCase)) { XWC3Lens::DevLegend(); return true; }   // 展开图例
		if (Name.Equals(TEXT("AllGates"), ESearchCase::IgnoreCase)) { XWC3AllGates::Begin(); return true; }   // 万门归一第一步
		if (Name.Equals(TEXT("AllGatesCancel"), ESearchCase::IgnoreCase)) { XWC3AllGates::Cancel(); return true; }   // 截完选片退出来，后面几屏不再停在「选片中」
		if (Name.Equals(TEXT("Events"), ESearchCase::IgnoreCase)) { XWC3EventCards::Show(); return true; }   // 上一回合的大事卡队列
		if (Name.Equals(TEXT("HudClose"), ESearchCase::IgnoreCase)) { XWC3Hud::Close(); return true; }
		if (Name.Equals(TEXT("YearReport"), ESearchCase::IgnoreCase)) { XWC3YearReport::Open(); return true; }   // 上一年的年报
		if (Name.StartsWith(TEXT("YearPage."), ESearchCase::IgnoreCase)) { XWC3YearReport::DevPage(FCString::Atoi(*Name.RightChop(9))); return true; }
		if (Name.Equals(TEXT("OracleRevealFlip"), ESearchCase::IgnoreCase)) { XWC3OracleReveal::DevFlip(); return true; }
		if (Name.Equals(TEXT("OracleReveal"), ESearchCase::IgnoreCase)) { XWC3OracleReveal::ShowForDev(); return true; }   // 手上那张已完成的牌照实数演一次
		if (Name.StartsWith(TEXT("EdictStep."), ESearchCase::IgnoreCase)) { XWC3Edict::DevStep(FCString::Atoi(*Name.RightChop(10))); return true; }
		if (Name.StartsWith(TEXT("EdictGate."), ESearchCase::IgnoreCase)) { XWC3Edict::DevGate(FName(*Name.RightChop(10))); return true; }   // EdictGate.Gate.Military
		if (Name.StartsWith(TEXT("EdictPick."), ESearchCase::IgnoreCase)) { XWC3Edict::DevPick(FName(*Name.RightChop(10))); return true; }   // EdictPick.SendExpedition
		if (Name.Equals(TEXT("DocsYear"), ESearchCase::IgnoreCase)) { XWC3Docs::OpenYear(); return true; }   // 年里的突发（不在临世里）
		if (Name.Equals(TEXT("MemorialsHover"), ESearchCase::IgnoreCase)) { XWC3Memorials::DevHoverFirst(); return true; }   // 截图用：停在第一份上
		if (Name.Equals(TEXT("RackFold"), ESearchCase::IgnoreCase)) { SXWCourtShell::ToggleRackForDev(); return true; }      // 截图用：栏收 / 展
		if (Name.Equals(TEXT("Petition"), ESearchCase::IgnoreCase))   // 不带线号：第一份
		{
			TArray<const FDocCase*> Book;
			XWC3Court::Book(Book);
			if (Book.Num() > 0) { XWC3Petition::Show(Book[0]->Thread); }
			return true;
		}
		if (Name.Equals(TEXT("Close"), ESearchCase::IgnoreCase))
		{
			Host->ClearAll();
			SXWLayerHost::Remove();
			return true;
		}
		return false;
	}

	/** 名字 → 打开它；不认识返回 false */
	bool ShowScreen(const FString& Name)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid())
		{
			UE_LOG(LogXW, Warning, TEXT("[XW.UI] no game viewport"));
			return true;
		}
		if (ShowBoardScreen(Host, Name)) { return true; }
		if (ShowCourtScreen(Host, Name)) { return true; }
		if (ShowTalkEdictScreen(Name)) { return true; }
		if (ShowPanelScreen(Host, Name)) { return true; }
		return false;
	}

	void BoardCmd(const TArray<FString>& Args)
	{
		ShowScreen(Args.Num() > 0 && Args[0].Equals(TEXT("Court"), ESearchCase::IgnoreCase) ? TEXT("BoardCourt") : TEXT("Board"));
		UE_LOG(LogXW, Display, TEXT("[XW.UI] style board opened (Esc closes the top layer; XW.UI.Show Close removes the C3 layer)"));
	}

	// XW.UI.Show 带参数的一批（星位图到城市面板）；认得返回 true
	static bool ShowCmdPeopleAndPlaces(const TArray<FString>& Args)
	{
		if (XWC3Stars::DevShow(Args)) { return true; }   // 星位图 XW.UI.Show Stars [星 Id 或 阶] · StarsCourt [星 Id]
		if (Args.Num() > 0 && Args[0].Equals(TEXT("EraBanner"), ESearchCase::IgnoreCase)) { XWC3EraBanner::ShowDev(Args.Num() > 1 ? Args[1] : FString()); return true; }
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Notice"), ESearchCase::IgnoreCase)) { XWC3Notice::ShowDev(Args[1]); return true; }   // XW.UI.Show Notice <布告 Id>（走控制器的布告队列）
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Story"), ESearchCase::IgnoreCase))   // XW.UI.Show Story <剧情 Id>：走控制器的预览（同 XW.Story.Play），不进记录
		{
			if (Args.Num() < 2) { UE_LOG(LogXW, Display, TEXT("[XW.UI] usage: XW.UI.Show Story <story Id>")); return true; }
			XWC3Notice::ShowStoryDev(Args[1]);
			return true;
		}
		if (XWC3Person::DevShow(Args)) { return true; }   // 人物面板 XW.UI.Show Person [人] [Heart] · Family <人>
		if (Args.Num() > 0 && (Args[0].Equals(TEXT("Battle"), ESearchCase::IgnoreCase) || Args[0].Equals(TEXT("BattleResult"), ESearchCase::IgnoreCase)))   // XW.UI.Show Battle / BattleResult [序号]
		{
			const int32 Index = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
			if (Args[0].Equals(TEXT("Battle"), ESearchCase::IgnoreCase)) { XWC3Battle::Open(Index); } else { XWC3Battle::OpenResult(Index); }
			return true;
		}
		if (Args.Num() > 0 && (Args[0].Equals(TEXT("GodWar"), ESearchCase::IgnoreCase) || Args[0].Equals(TEXT("GodWarSend"), ESearchCase::IgnoreCase)))   // XW.UI.Show GodWar [神] / GodWarSend
		{
			XWC3Edict::DevGodWar(Args.Num() > 1 ? Args[1] : FString(), Args[0].Equals(TEXT("GodWarSend"), ESearchCase::IgnoreCase));
			return true;
		}
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Market"), ESearchCase::IgnoreCase))   // 集市：XW.UI.Show Market <Goods | Auction> [拍品 Id]
		{
			XWC3Market::Open(Args[1].Equals(TEXT("Auction"), ESearchCase::IgnoreCase) ? 1 : 0, Args.Num() > 2 ? FCString::Atoi(*Args[2]) : INDEX_NONE);
			return true;
		}
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Explore"), ESearchCase::IgnoreCase))   // 探索点：XW.UI.Show Explore <探索点 Id | Leaf <格> | Root>
		{
			if (Args[1].Equals(TEXT("Root"), ESearchCase::IgnoreCase)) { XWC3Explore::OpenRoot(); }
			else if (Args[1].Equals(TEXT("Leaf"), ESearchCase::IgnoreCase) && Args.Num() > 2) { XWC3Explore::OpenLeaf(FCString::Atoi(*Args[2])); }
			else { XWC3Explore::Open(FCString::Atoi(*Args[1])); }
			return true;
		}
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Tile"), ESearchCase::IgnoreCase)) { XWC3Tile::Open(FCString::Atoi(*Args[1]), Args.Num() > 2 && Args[2].Equals(TEXT("Omni"), ESearchCase::IgnoreCase)); return true; }   // 地块小卡：XW.UI.Show Tile <格> [Omni]
		if (Args.Num() > 1 && Args[0].Equals(TEXT("City"), ESearchCase::IgnoreCase)) { XWC3City::OpenIndex(FCString::Atoi(*Args[1]), Args.Num() > 2 ? FCString::Atoi(*Args[2]) : INDEX_NONE); return true; }   // 城市面板：XW.UI.Show City <城序号> [页 1 ~ 3]
		if (Args.Num() > 1 && Args[0].Equals(TEXT("CityBlock"), ESearchCase::IgnoreCase)) { XWC3City::DevBlock(Args[1]); return true; }   // 开着的城市面板只展开一块（截图用）
		return false;
	}

	// XW.UI.Show 带参数的另一批（编年史到教廷）；认得返回 true
	static bool ShowCmdRecordsAndShell(const TArray<FString>& Args)
	{
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Chronicle"), ESearchCase::IgnoreCase))   // XW.UI.Show Chronicle [All|Civ|Person|World|God|War|Story|Top] [回合]
		{
			FString Filter = TEXT("All");
			int32 Turn = INDEX_NONE;
			for (int32 i = 1; i < Args.Num(); ++i) { if (Args[i].IsNumeric()) { Turn = FCString::Atoi(*Args[i]); } else { Filter = Args[i]; } }
			XWC3Chronicle::OpenDev(Filter, Turn);
			return true;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Diplomacy"), ESearchCase::IgnoreCase))   // XW.UI.Show Diplomacy [Nations | Wars] [文明序号]
		{
			XWC3Diplomacy::ETab Tab = XWC3Diplomacy::ETab::Nations;
			int32 Civ = INDEX_NONE;
			for (int32 i = 1; i < Args.Num(); ++i)
			{
				if (Args[i].Equals(TEXT("Wars"), ESearchCase::IgnoreCase)) { Tab = XWC3Diplomacy::ETab::Wars; }
				else if (Args[i].IsNumeric()) { Civ = FCString::Atoi(*Args[i]); }
			}
			XWC3Diplomacy::OpenDev(Tab, Civ);
			return true;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("DiplomacyTip"), ESearchCase::IgnoreCase)) { XWC3Diplomacy::DevHoverWar(); return true; }
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Petition"), ESearchCase::IgnoreCase)) { XWC3Petition::Show(FCString::Atoi(*Args[1])); return true; }   // 只读奏章纸：XW.UI.Show Petition <线号>
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Docs"), ESearchCase::IgnoreCase)) { XWC3Docs::Carry(FCString::Atoi(*Args[1])); ShowScreen(TEXT("Docs")); return true; }   // 批阅文书停在这一份
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Lens"), ESearchCase::IgnoreCase)) { XWC3Lens::DevSet(Args[1]); return true; }   // XW.UI.Show Lens <Map | Improve | Faith | Work>
		if (Args.Num() > 1 && Args[0].Equals(TEXT("MapMenu"), ESearchCase::IgnoreCase)) { XWC3Menus::ShowForTile(FCString::Atoi(*Args[1]), FVector2D(800.0, 450.0)); return true; }   // XW.UI.Show MapMenu <格>
		if (Args.Num() > 1 && Args[0].Equals(TEXT("AllGates"), ESearchCase::IgnoreCase)) { XWC3AllGates::DevOpen(FCString::Atoi(*Args[1]), Args.Num() > 2 ? FCString::Atoi(*Args[2]) : INDEX_NONE); return true; }   // XW.UI.Show AllGates <甲> [乙]
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Events"), ESearchCase::IgnoreCase)) { XWC3EventCards::Show(FCString::Atoi(*Args[1])); return true; }   // XW.UI.Show Events <回合>
		if (Args.Num() > 1 && Args[0].Equals(TEXT("EventCard"), ESearchCase::IgnoreCase)) { XWC3EventCards::ShowOne(FName(*Args[1])); return true; }   // XW.UI.Show EventCard <CityLost | OuterLanded | WarOnUs | ...>
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Hud"), ESearchCase::IgnoreCase))   // 页头固定成四格 / 两格（截图用）：XW.UI.Show Hud Compact | Report | Full | Auto
		{
			const FString M = Args[1];
			XWC3Hud::Open(M.Equals(TEXT("Compact"), ESearchCase::IgnoreCase) ? XWC3Hud::EMode::Compact : M.Equals(TEXT("Report"), ESearchCase::IgnoreCase) ? XWC3Hud::EMode::Report : M.Equals(TEXT("Full"), ESearchCase::IgnoreCase) ? XWC3Hud::EMode::Full : XWC3Hud::EMode::Auto);
			return true;
		}
		if (Args.Num() > 1 && Args[0].Equals(TEXT("YearReport"), ESearchCase::IgnoreCase)) { XWC3YearReport::Open(FCString::Atoi(*Args[1])); return true; }   // 年报：XW.UI.Show YearReport <回合>
		if (Args.Num() > 1 && Args[0].Equals(TEXT("EdictBrief"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); XWC3Edict::OpenBrief(FName(*Args[1]), FXWCommand(), XWC3Edict::EReason::Self); return true; }   // 谕令单简版：XW.UI.Show EdictBrief <敕令 Id>
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Ending"), ESearchCase::IgnoreCase))   // XW.UI.Show Ending [Cause] [History]
		{
			DevRegisterShellHost();   // 局内开结局：先登记外壳宿主（同正式结局）
			XWC3Ending::Open(Args.Num() > 1 && !Args[1].Equals(TEXT("History"), ESearchCase::IgnoreCase) ? FName(*Args[1]) : NAME_None, Args.Num() > 1 && Args.Last().Equals(TEXT("History"), ESearchCase::IgnoreCase));
			return true;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("NewGame"), ESearchCase::IgnoreCase)) { XWC3NewGame::Reopen(Args.Num() > 1 && Args[1].Equals(TEXT("Look"), ESearchCase::IgnoreCase) ? 1 : 0); return true; }
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Capital"), ESearchCase::IgnoreCase))   // XW.UI.Show Capital [1 ~ 5]
		{
			if (!XWC3Capital::IsActive()) { UE_LOG(LogXW, Display, TEXT("[XW.UI] capital: not picking")); return true; }
			XWC3Capital::ShowSite(FMath::Max(0, (Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1) - 1));
			return true;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Settings"), ESearchCase::IgnoreCase))   // XW.UI.Show Settings [Display | Interface | Game | Model | Keys]
		{
			const FString Tb = Args.Num() > 1 ? Args[1] : FString();
			const TCHAR* Names[] = { TEXT("Display"), TEXT("Interface"), TEXT("Game"), TEXT("Model"), TEXT("Keys") };
			int32 Tab = 0;
			for (int32 I = 0; I < 5; ++I) { if (Tb.Equals(Names[I], ESearchCase::IgnoreCase)) { Tab = I; } }
			if (Tb.IsNumeric()) { Tab = FMath::Clamp(FCString::Atoi(*Tb), 0, 4); }   // 也认页号 0 ~ 4
			XWC3ShellPages::OpenSettings(Tab);
			return true;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Errands"), ESearchCase::IgnoreCase)) { XWC3Errands::Open(Args.Num() > 1 ? FCString::Atoi(*Args[1]) : INDEX_NONE); return true; }   // 差事 XW.UI.Show Errands [差事 Id]
		if (Args.Num() > 0 && Args[0].Equals(TEXT("Regime"), ESearchCase::IgnoreCase))   // 教廷 XW.UI.Show Regime [Institutions | Policies | Factions] [机构 Id]
		{
			const FString Pg = Args.Num() > 1 ? Args[1] : FString();
			XWC3Regime::Open(Pg.Equals(TEXT("Policies"), ESearchCase::IgnoreCase) ? 1 : Pg.Equals(TEXT("Factions"), ESearchCase::IgnoreCase) ? 2 : 0, Args.Num() > 2 ? FName(*Args[2]) : NAME_None);
			return true;
		}
		return false;
	}

	void ShowCmd(const TArray<FString>& Args)
	{
		if (ShowCmdPeopleAndPlaces(Args)) { return; }
		if (ShowCmdRecordsAndShell(Args)) { return; }
		if (Args.Num() == 0 || !ShowScreen(Args[0]))
		{
			UE_LOG(LogXW, Display, TEXT("[XW.UI] usage: XW.UI.Show <Board | BoardCourt | BoardMenu | Court | Oracle | OracleCard | OracleHover | Memorials | Petition <thread> | Docs [thread] | DocsHover.<Act> | DocsPick.<Act> | DocsOthers | DocsYear | Council | Summons | SmallCouncil | Talk | TalkMenu.<n> | TalkPick.<n> | TalkStep.<n> | CouncilOpen | Hud [Compact|Report|Full] | HudClose | Events [turn] | MapMenu <tile> | Lens <name> | LensLegend | AllGates [a] [b] | EventCard <kind> | YearReport [turn] | YearPage.<n> | OracleReveal | OracleRevealFlip | Diplomacy [Nations|Wars] [civ] | DiplomacyTip | Chronicle [filter] [turn] | EraBanner [era] | Notice <id> | Story <id> | GodWar [god] | GodWarSend | Battle [n] | BattleResult [n] | Edict | EdictBrief <Id> | EdictStep.<n> | EdictGate.<Gate> | EdictPick.<Id> | SecretOrder | CourtEntry | CourtEnd | CourtBanner | Regime [Institutions|Policies|Factions] [inst] | Errands [id] | MainMenu | Pause | Settings [tab] | Save | Load | Credits | NewGame [Map|Look] | Capital [n] | Ending [cause] [History] | City [index] [page] | CityBlock <block> | Market [Goods|Auction] [lot] | Explore [id|Leaf <tile>|Root] | Tile <tile> [Omni] | TileClose | Guide | Close>"));
		}
	}

	FAutoConsoleCommand GXWUIBoard(TEXT("XW.UI.Board"), TEXT("C3 step 0: opens the style board (every shared widget once). Usage: XW.UI.Board [Court] (Court = second page, widgets added from step 1 on)"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&BoardCmd));
	/** XW.UI.Lang <zh-Hans | ja>：文字表与字体的语言一起切（编辑器里也切当前文化，子字体才跟着换）；开着的新界面关了再开才换字 */
	void LangCmd(const TArray<FString>& Args)
	{
		if (Args.Num() == 0) { UE_LOG(LogXW, Display, TEXT("[XW.UI] usage: XW.UI.Lang <zh-Hans | ja> (now %s)"), *XWText::GetLanguage()); return; }
		if (UXWGameUserSettings* S = UXWGameUserSettings::Get()) { S->SetLanguage(Args[0]); }   // 设置页读这个：不同步的话界面日文、设置里仍选中文，点「应用」又切回去（先写设置，再换显示）
		XWText::SetLanguage(Args[0]);
		FInternationalization::Get().SetCurrentLanguage(Args[0]);
		UE_LOG(LogXW, Display, TEXT("[XW.UI] language %s (reopen the C3 screens to see the new font)"), *Args[0]);
	}
	FAutoConsoleCommand GXWUILang(TEXT("XW.UI.Lang"), TEXT("C3 step 22: switch the UI text table and the font culture together. Usage: XW.UI.Lang <zh-Hans | ja>"), FConsoleCommandWithArgsDelegate::CreateStatic(&LangCmd));

	FAutoConsoleCommand GXWUIShow(TEXT("XW.UI.Show"), TEXT("C3: opens one new screen directly. Usage: XW.UI.Show <Board | BoardCourt | BoardMenu | Court | Oracle | OracleCard | OracleHover | Memorials | Petition <thread> | Docs [thread] | DocsHover.<Act> | DocsPick.<Act> | DocsOthers | DocsYear | Council | Summons | SmallCouncil | Talk | TalkMenu.<n> | TalkPick.<n> | TalkStep.<n> | CouncilOpen | Hud [Compact|Report|Full] | HudClose | Events [turn] | MapMenu <tile> | Lens <name> | LensLegend | AllGates [a] [b] | EventCard <kind> | YearReport [turn] | YearPage.<n> | OracleReveal | OracleRevealFlip | Edict | EdictBrief <Id> | EdictStep.<n> | EdictGate.<Gate> | EdictPick.<Id> | SecretOrder | CourtEntry | CourtEnd | CourtBanner | Regime [Institutions|Policies|Factions] [inst] | Errands [id] | MainMenu | Pause | Settings [tab] | Save | Load | Credits | NewGame [Map|Look] | Capital [n] | Ending [cause] [History] | City [index] [page] | CityBlock <block> | Market [Goods|Auction] [lot] | Explore [id|Leaf <tile>|Root] | Tile <tile> [Omni] | TileClose | Guide | Close>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&ShowCmd));
}
