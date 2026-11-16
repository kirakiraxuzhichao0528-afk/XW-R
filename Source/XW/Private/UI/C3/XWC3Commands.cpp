// Copyright Epic Games, Inc. All Rights Reserved.

// C3 新界面的开发命令（规格-00-样式板 第一节）：XW.UI.Board 打开样式板（XW.UI.Board Court 第二页）；XW.UI.Show <名> 直接打开一张界面。
// 这一步只认 Board，以后每步加一张。

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWStyleBoard.h"
#include "UI/C3/SXWCourtDialogs.h"
#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWOraclePage.h"
#include "UI/C3/SXWPetitionPaper.h"
#include "UI/C3/SXWMemorialsPage.h"
#include "UI/C3/XWC3Court.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/XWWorld.h"
#include "HAL/IConsoleManager.h"

namespace XWC3Commands
{
	/** 名字 → 打开它；不认识返回 false */
	bool ShowScreen(const FString& Name)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("[XW.UI] no game viewport"));
			return true;
		}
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
		// C3 第 1 步：临世外壳与外壳之外的三张、教学（流程接上以前都由这里打开，第 91 问甲）
		if (Name.Equals(TEXT("Court"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); return true; }
		if (Name.Equals(TEXT("Guide"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(true); return true; }
		if (Name.Equals(TEXT("CourtEntry"), ESearchCase::IgnoreCase)) { Host->ClearAll(); XWC3CourtDialogs::ShowEntry(); return true; }
		if (Name.Equals(TEXT("CourtEnd"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); XWC3CourtDialogs::ShowEndConfirm(); return true; }
		if (Name.Equals(TEXT("CourtBanner"), ESearchCase::IgnoreCase)) { Host->ClearAll(); XWC3CourtDialogs::ShowBanner(); return true; }
		// C3 第 2 步：神谕页（结算再看一遍）、浮层、第二屏停在第一个亮的花色上（截图用）
		if (Name.Equals(TEXT("Oracle"), ESearchCase::IgnoreCase)) { XWC3Oracle::ResetSeen(); SXWCourtShell::Open(false); return true; }
		if (Name.Equals(TEXT("OracleCard"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); XWC3Oracle::ShowOverlay(); return true; }
		if (Name.Equals(TEXT("OracleHover"), ESearchCase::IgnoreCase)) { SXWCourtShell::Open(false); XWC3Oracle::DevHoverFirstLit(); return true; }
		// C3 第 3 步：呈册（在神谕段先走到呈册；已走过呈册打一行提示）
		if (Name.Equals(TEXT("Memorials"), ESearchCase::IgnoreCase))
		{
			SXWCourtShell::Open(false);
			const FXWWorld* W = XWC3Court::World();
			const FCourtSegmentDef* S = W ? XWCourtDay::GetCurrentSegment(*W) : nullptr;
			if (S && S->Id == FName(TEXT("Seg.Oracle"))) { FXWCommand C; C.Verb = ECommandVerb::CourtNext; XWC3Court::Issue(C); }
			else if (!S || S->Id != FName(TEXT("Seg.Memorials"))) { UE_LOG(LogTemp, Display, TEXT("[XW.UI] memorials already passed this court; open another with XW.Court open")); }
			return true;
		}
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

	void BoardCmd(const TArray<FString>& Args)
	{
		ShowScreen(Args.Num() > 0 && Args[0].Equals(TEXT("Court"), ESearchCase::IgnoreCase) ? TEXT("BoardCourt") : TEXT("Board"));
		UE_LOG(LogTemp, Display, TEXT("[XW.UI] style board opened (Esc closes the top layer; XW.UI.Show Close removes the C3 layer)"));
	}

	void ShowCmd(const TArray<FString>& Args)
	{
		if (Args.Num() > 1 && Args[0].Equals(TEXT("Petition"), ESearchCase::IgnoreCase)) { XWC3Petition::Show(FCString::Atoi(*Args[1])); return; }   // 只读奏章纸：XW.UI.Show Petition <线号>
		if (Args.Num() == 0 || !ShowScreen(Args[0]))
		{
			UE_LOG(LogTemp, Display, TEXT("[XW.UI] usage: XW.UI.Show <Board | BoardCourt | BoardMenu | Court | Oracle | OracleCard | OracleHover | Memorials | Petition <thread> | CourtEntry | CourtEnd | CourtBanner | Guide | Close>"));
		}
	}

	FAutoConsoleCommand GXWUIBoard(TEXT("XW.UI.Board"), TEXT("C3 step 0: opens the style board (every shared widget once). Usage: XW.UI.Board [Court] (Court = second page, widgets added from step 1 on)"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&BoardCmd));
	FAutoConsoleCommand GXWUIShow(TEXT("XW.UI.Show"), TEXT("C3: opens one new screen directly. Usage: XW.UI.Show <Board | BoardCourt | BoardMenu | Court | Oracle | OracleCard | OracleHover | Memorials | Petition <thread> | CourtEntry | CourtEnd | CourtBanner | Guide | Close>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&ShowCmd));
}
